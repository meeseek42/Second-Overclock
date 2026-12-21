// These signatures are only used by manual fusions whose terminal branches
// bypass the PGL's normal dot reset. Mirror checks both stock imports.
namespace DORManualReticle
{
const FName Reset(TEXT("DOR_ResetManualDot"));
const FName Restored(TEXT("DOR_DotRestored"));
const FName Observed(TEXT("DOR_TrackedPGL"));
const FName Tracking(TEXT("DOR_TrackingPGL"));
const FName White(TEXT("ChangeColorOfDot"));

bool Signatures(UClass* Master, UClass*& Weapon, UClass*& Widget)
{
    const FString Folder = TEXT("/Game/DORManualImpactCompileOnly/");
    const FString HUD = TEXT("HUD_CroNewGrenadeLauncher");
    const FString WPN = TEXT("WPN_GrenadeLauncher");
    auto* Dot = FindObject<UWidgetBlueprint>(nullptr, *(Folder + HUD + TEXT(".") + HUD));
    auto* Gun = FindObject<UBlueprint>(nullptr, *(Folder + WPN + TEXT(".") + WPN));
    if (!Dot)
    {
        DeleteGeneratedFile(Folder + HUD);
        Dot = Cast<UWidgetBlueprint>(FKismetEditorUtilities::CreateBlueprint(
            UUserWidget::StaticClass(), CreatePackage(*(Folder + HUD)), *HUD, BPTYPE_Normal,
            UWidgetBlueprint::StaticClass(), UWidgetBlueprintGeneratedClass::StaticClass(), TEXT("DORManualDot")));
        if (!Dot || !Dot->WidgetTree) return false;
        FAssetRegistryModule::AssetCreated(Dot);
        FDOROrdinaryGraph Color(Dot, White, Master);
        Color.VoidResult = true;
        Color.Input(TEXT("NewColor"), MakeStructPinType(TBaseStructure<FColor>::Get()));
        Color.Done();
        Color.Compile();
        if (!SaveBlueprint(Dot)) return false;
    }
    if (!Gun)
    {
        Gun = CreateObjectBlueprint(Folder + WPN, WPN, AItem::StaticClass());
        auto* Base = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.ProjectileBase"));
        if (!Gun || !Base || !AddTypedVariable(Gun, TEXT("LatestProjectile"), MakeObjectPinType(Base)) ||
            !SaveBlueprint(Gun)) return false;
    }
    Widget = Dot->GeneratedClass;
    Weapon = Gun->GeneratedClass;
    return Widget && Weapon && Widget->FindFunctionByName(White);
}

bool Add(UBlueprint* BP, UClass* Master, bool bLauncher)
{
    UClass *Weapon = nullptr, *Widget = nullptr;
    auto* Aggregator = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.CrosshairAggregator"));
    auto* Projectile = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.ProjectileBase"));
    if (!Aggregator || !Projectile || !Signatures(Master, Weapon, Widget)) return false;
    if (bLauncher)
    {
        AddTypedVariable(BP, Observed, MakeObjectPinType(Projectile));
        AddTypedVariable(BP, Tracking, MakeBoolPinType());
    }
    else AddTypedVariable(BP, Restored, MakeBoolPinType());
    {
        FDOROrdinaryGraph F(BP, Reset, Master);
        F.VoidResult = true;
        auto* Self = SelfPin(F.G, 0, 0);
        auto* Shot = bLauncher ? F.Get(Observed) : Self;
        if (!bLauncher)
        {
            F.QuietRequire(F.And(F.Get(TEXT("IsManualDetonationType")), F.Not(F.Get(Restored))));
        }
        auto* Owner = F.Read(bLauncher ? UActorComponent::StaticClass() : AActor::StaticClass(), TEXT("GetOwner"), Self);
        auto* Gun = F.Cache(TEXT("PGL"), F.Cast(Owner, Weapon));
        if (!bLauncher)
        {
            auto* Missing = F.Branch(F.Not(F.IsValid(Gun)));
            auto* Shooter = F.Cast(F.Read(AActor::StaticClass(), TEXT("GetInstigator"), Self), APlayerCharacter::StaticClass());
            F.QuietRequire(F.IsValid(Shooter));
            F.Set(F.Variable(Gun), F.Cast(F.Read(APlayerCharacter::StaticClass(), TEXT("GetEquippedItem"), Shooter), Weapon));
            F.Merge(Missing->GetElsePin());
        }
        F.QuietRequire(F.IsValid(Gun));
        F.QuietRequire(F.Read(AItem::StaticClass(), TEXT("IsLocallyControlled"), Gun));
        F.QuietRequire(F.Same(F.Field(Gun, Weapon, TEXT("LatestProjectile")), Shot));
        auto* Crosshair = F.Cache(TEXT("Aggregator"), F.Component(Gun, Aggregator));
        F.QuietRequire(F.IsValid(Crosshair));
        auto* Dot = F.Cast(F.Field(Crosshair, Aggregator, TEXT("CrosshairWidget")), Widget);
        F.QuietRequire(F.IsValid(Dot));
        auto* Color = F.Call(Widget, White);
        if (!Connect(Dot, FindPin(Color, UEdGraphSchema_K2::PN_Self))) return false;
        FindPin(Color, TEXT("NewColor"))->DefaultValue = TEXT("(B=255,G=255,R=255,A=179)");
        if (!bLauncher) F.Set(Restored, nullptr, TEXT("true"));
        F.Done();
        F.Compile();
    }
    if (!bLauncher)
        return DOR578Event(BP, AActor::StaticClass(), TEXT("ReceiveEndPlay"), Reset);
    // #579 retains the unmodified stock projectile. Observe only the newest
    // owner shot and stop observing it as soon as it explodes or is removed.
    FDOROrdinaryGraph F(BP, TEXT("DOR_CheckManualDot"), Master);
    F.VoidResult = true;
    auto* Self = SelfPin(F.G, 0, 0);
    auto* Shot = F.Get(Observed);
    auto* Pending = F.Branch(F.Get(Tracking));
    auto* Live = F.Branch(F.IsValid(Shot));
    F.QuietRequire(F.Field(Shot, Projectile, TEXT("Exploded")));
    F.Merge(Live->GetElsePin());
    F.Self(Reset);
    F.Set(Observed, nullptr);
    F.Set(Tracking, nullptr, TEXT("false"));
    F.Merge(Pending->GetElsePin());
    auto* Stop = F.Call(UActorComponent::StaticClass(), TEXT("SetComponentTickEnabled"));
    Connect(Self, FindPin(Stop, UEdGraphSchema_K2::PN_Self));
    FindPin(Stop, TEXT("bEnabled"))->DefaultValue = TEXT("false");
    F.Done();
    F.Compile();
    return DOR578Event(BP, UActorComponent::StaticClass(), TEXT("ReceiveTick"), TEXT("DOR_CheckManualDot"));
}
}
