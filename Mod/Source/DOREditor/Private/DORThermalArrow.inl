// Normal and special arrows take separate native paths. Only the normal
// projectile and the crossbow's normal stuck-actor slot are replaced here.
namespace DORThermalArrow
{
using Graph = FDOROrdinaryGraph;
using DORShard::Native;
using DORShard::Finish;
const TCHAR* Directory = TEXT("AdaptedProjectiles/Crossbow");
const FName Begin(TEXT("DOR_ArrowBegin"));
const FName Installed(TEXT("DOR_InstalledStuck"));
const FName Before(TEXT("DOR_PreviousStuck"));
const FName StuckSlot(TEXT("BasicSpawnableStuckProjectile"));
// Absolute times from each application keep a late frame from shifting later pulses.
constexpr float PulseAges[] = {1.00f, 2.10f, 3.30f, 4.60f, 6.00f, 7.50f};

UBlueprint* Make(const TCHAR* Name, UClass* Parent)
{
    auto* BP = CreateObjectBlueprint(FString(RuntimeRoot) / Directory / Name, Name, Parent);
    if (BP && Parent->IsChildOf(AActor::StaticClass()))
        if (auto* Construction = FindFunctionGraph(BP, TEXT("UserConstructionScript")))
            FBlueprintEditorUtils::RemoveGraph(BP, Construction, EGraphRemoveFlags::MarkTransient);
    return BP;
}

// Keep the normal projectile's own flight trail. The two extra root-mounted
// flying systems stretch across the launch camera. Keep both stuck systems.
bool StuckVisuals(Graph& F)
{
    auto* Library = LoadObject<UClass>(nullptr, TEXT("/Script/Niagara.NiagaraFunctionLibrary"));
    auto* System = LoadObject<UClass>(nullptr, TEXT("/Script/Niagara.NiagaraSystem"));
    if (!Library || !System) return false;
    for (auto* Kind : {TEXT("Frost"), TEXT("Fire")})
    {
        const auto Name = FString::Printf(TEXT("NS_%s_Arrow_Stuck"), Kind);
        auto* Path = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("MakeSoftObjectPath"));
        FindPin(Path, TEXT("PathString"))->DefaultValue = TEXT("/Game/WeaponsNTools/Crossbow/Particles/") + Name + TEXT(".") + Name;
        auto* Ref = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("Conv_SoftObjPathToSoftObjRef"));
        Connect(Path->GetReturnValuePin(), FindPin(Ref, TEXT("SoftObjectPath")));
        auto* Load = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("LoadAsset_Blocking"));
        Connect(Ref->GetReturnValuePin(), FindPin(Load, TEXT("Asset")));
        auto* Effect = F.Cast(Load->GetReturnValuePin(), System);
        auto* Valid = F.Branch(F.IsValid(Effect));
        auto* NS = F.Call(Library, TEXT("SpawnSystemAttached"));
        Connect(Effect, FindPin(NS, TEXT("SystemTemplate")));
        Connect(F.Read(AActor::StaticClass(), TEXT("K2_GetRootComponent"), SelfPin(F.G, 0, 0)), FindPin(NS, TEXT("AttachToComponent")));
        FindPin(NS, TEXT("LocationType"))->DefaultValue = TEXT("KeepRelativeOffset");
        FindPin(NS, TEXT("bAutoDestroy"))->DefaultValue = TEXT("true");
        FindPin(NS, TEXT("bAutoActivate"))->DefaultValue = TEXT("true");
        F.Merge(Valid->GetElsePin());
    }
    return true;
}

// In 27284476, stack pushes on a non-instanced effect run item +270
// (14182A411..470, 141807555) before appending their source. The native
// AddComponent item registers a fresh component and passes that exact
// EffectOwner via IStatusAddedComponent (141806CD5..D03). Never share a
// timer or an instigator between direct hits, nearby hits, or shooters.
UClass* PulseClock(bool bDirect, UObject* Shock)
{
    auto* Component = UActorComponent::StaticClass();
    auto* Actor = AActor::StaticClass();
    auto* Interface = Native(TEXT("StatusAddedComponent"));
    auto* Health = Native(TEXT("HealthComponentBase"));
    auto* Temperature = Native(TEXT("TemperatureComponent"));
    const FName Sensor(TEXT("DOR_Temperature"));
    const FName Armed(TEXT("DOR_Armed"));
    const FName Sample(TEXT("DOR_CheckTemperature"));
    auto* BP = Make(bDirect ? TEXT("BP_DOR603_DirectClock") : TEXT("BP_DOR603_RadianceClock"), Component);
    if (!Interface || !Health || !Temperature || !BP ||
        !AddTypedVariable(BP, Sensor, MakeObjectPinType(Temperature)) ||
        !AddTypedVariable(BP, Armed, MakeBoolPinType()) ||
        !AddTypedVariable(BP, TEXT("DOR_Source"), MakeObjectPinType(Actor)) ||
        !AddTypedVariable(BP, TEXT("DOR_Instigator"), MakeObjectPinType(APawn::StaticClass()))) return nullptr;
    FBlueprintEditorUtils::ImplementNewInterface(BP, Interface->GetFName());
    // Direct and radiance each receive their own component at status application.
    // Once disarmed this clock never resumes, even on a return to zero.
    auto Influenced = [&](Graph& F, bool Initial) {
        auto* Body = F.Get(Sensor);
        auto* Value = DORShard::Number(F, TEXT("Abs"), F.Read(Temperature, TEXT("GetCurrentTemperature"), Body));
        auto* Offset = Initial ? DORShard::Above(F, Value, 0.f) :
            F.Math(TEXT("GreaterEqual_FloatFloat"), Value, F.Float(.1f));
        return F.Or(Offset, F.Or(F.Read(Temperature, TEXT("IsFrozen"), Body), F.Read(Temperature, TEXT("IsOnFire"), Body)));
    };
    {
        Graph F(BP, Sample, nullptr);
        F.VoidResult = true;
        F.QuietRequire(F.Get(Armed));
        auto* Target = F.Read(Component, TEXT("GetOwner"), SelfPin(F.G, 0, 0));
        F.QuietRequire(F.IsValid(Target));
        F.QuietRequire(F.Read(Actor, TEXT("HasAuthority"), Target));
        F.QuietRequire(F.IsValid(F.Get(Sensor)));
        F.QuietRequire(Influenced(F, false));
        F.Set(Armed, nullptr, TEXT("false"));
        FindPin(F.Call(Component, TEXT("SetComponentTickEnabled")), TEXT("bEnabled"))->DefaultValue = TEXT("false");
        Finish(F);
    }
    const FName Pulse(TEXT("DOR_ShockPulse"));
    {
        Graph F(BP, Pulse, nullptr);
        F.VoidResult = true;
        auto* Target = F.Read(Component, TEXT("GetOwner"), SelfPin(F.G, 0, 0));
        F.QuietRequire(F.IsValid(Target));
        F.QuietRequire(F.Read(Actor, TEXT("HasAuthority"), Target));
        F.Self(Sample);
        F.QuietRequire(F.Get(Armed));
        auto* Body = F.Cache(TEXT("Health"), F.Component(Target, Health));
        F.QuietRequire(F.IsValid(Body));
        F.QuietRequire(F.Not(F.Read(Health, TEXT("IsDead"), Body)));
        auto* Causer = F.Cache(TEXT("Credit"), F.Get(TEXT("DOR_Source")));
        auto* Expired = F.Branch(F.Not(F.IsValid(Causer)));
        F.Set(F.Variable(Causer), F.Get(TEXT("DOR_Instigator")));
        F.Merge(Expired->GetElsePin());
        auto* Hit = F.Call(Health, TEXT("TakeDamageSimple"));
        Connect(Body, FindPin(Hit, UEdGraphSchema_K2::PN_Self));
        Connect(Causer, FindPin(Hit, TEXT("DamageCauser")));
        FindPin(Hit, TEXT("DamageClass"))->DefaultObject = Shock;
        Connect(F.Float(bDirect ? 170.f : 200.f), FindPin(Hit, TEXT("damageAmount")));
        Finish(F);
    }
    const FName Init(TEXT("DOR_ArmShock"));
    {
        Graph F(BP, Init, nullptr);
        F.VoidResult = true;
        auto* Source = F.Input(TEXT("Source"), MakeObjectPinType(Actor));
        auto* Self = SelfPin(F.G, 0, 0);
        auto* Target = F.Read(Component, TEXT("GetOwner"), Self);
        F.QuietRequire(F.IsValid(Target));
        F.QuietRequire(F.Read(Actor, TEXT("HasAuthority"), Target));
        F.Set(Sensor, F.Component(Target, Temperature));
        auto* Monitored = F.Branch(F.IsValid(F.Get(Sensor)));
        auto* Rejected = F.Branch(Influenced(F, true));
        F.Call(Component, TEXT("K2_DestroyComponent"));
        F.Done();
        F.Tail = Rejected->GetElsePin();
        FindPin(F.Call(Component, TEXT("SetComponentTickEnabled")), TEXT("bEnabled"))->DefaultValue = TEXT("true");
        F.Merge(Monitored->GetElsePin());
        F.Set(Armed, nullptr, TEXT("true"));
        F.Set(TEXT("DOR_Source"), Source);
        auto* Credit = F.Branch(F.IsValid(Source));
        F.Set(TEXT("DOR_Instigator"), F.Read(Actor, TEXT("GetInstigator"), Source));
        F.Merge(Credit->GetElsePin());
        for (int32 I = 0; I < UE_ARRAY_COUNT(PulseAges); ++I)
        {
            const FName Tick(*FString::Printf(TEXT("DOR_Shock%d"), I + 1));
            Graph Callback(BP, Tick, nullptr);
            Callback.VoidResult = true;
            Callback.Self(Pulse);
            if (I == UE_ARRAY_COUNT(PulseAges) - 1)
                Callback.Call(Component, TEXT("K2_DestroyComponent"));
            Finish(Callback);
            auto* Timer = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("K2_SetTimer"));
            Connect(Self, FindPin(Timer, TEXT("Object")));
            FindPin(Timer, TEXT("FunctionName"))->DefaultValue = Tick.ToString();
            Connect(F.Float(PulseAges[I]), FindPin(Timer, TEXT("Time")));
            FindPin(Timer, TEXT("bLooping"))->DefaultValue = TEXT("false");
        }
        Finish(F);
    }
    auto* G = FBlueprintEditorUtils::FindEventGraph(BP);
    auto* Event = AddNode<UK2Node_Event>(G, 0, 0);
    Event->EventReference.SetExternalMember(TEXT("InitializeEffect"), Interface);
    Event->bOverrideFunction = true;
    Event->AllocateDefaultPins();
    auto* Arm = AddSelfCall(G, Init, 320, 0);
    if (!Connect(Event->FindPin(UEdGraphSchema_K2::PN_Then), Arm->GetExecPin()) ||
        !Connect(FindPin(Event, TEXT("EffectOwner")), FindPin(Arm, TEXT("Source"))) ||
        !DOR578Event(BP, Component, TEXT("ReceiveTick"), Sample)) return nullptr;
    FKismetEditorUtilities::CompileBlueprint(BP);
    if (BP->Status == BS_Error || !BP->GeneratedClass->ImplementsInterface(Interface)) return nullptr;
    auto* Defaults = CastChecked<UActorComponent>(BP->GeneratedClass->GetDefaultObject());
    Defaults->PrimaryComponentTick.bCanEverTick = true;
    Defaults->PrimaryComponentTick.bStartWithTickEnabled = false;
    if (!SaveAsset(BP->GetOutermost(), BP)) return nullptr;
    return BP->GeneratedClass;
}

// Keep the stock receiver's per-arrow exclusion list, including the
// attached pawn. An otherwise inert status owns registration and filters.
UClass* ShockEffect(bool bDirect)
{
    auto* Status = Native(TEXT("StatusEffect"));
    auto* Attach = Native(TEXT("AddComponentStatusEffectItem"));
    auto* Shock = LoadObject<UObject>(nullptr, TEXT("/Game/GameElements/Damage/DMG_Disintegrate.DMG_Disintegrate"));
    if (!Status || !Attach || !Shock) return nullptr;
    auto* Clock = PulseClock(bDirect, Shock);
    auto* Class = FindFProperty<FClassProperty>(Attach, TEXT("ComponentClass"));
    auto* Refresh = FindFProperty<FBoolProperty>(Status, TEXT("RefreshDurationOnApplication"));
    auto* Limit = FindFProperty<FIntProperty>(Status, TEXT("MaxStack"));
    if (!Clock || !Class || !Clock->IsChildOf(Class->MetaClass) || !Refresh || !Limit) return nullptr;
    auto* BP = Make(bDirect ? TEXT("STE_DOR603_Direct") : TEXT("STE_DOR603_Radiance"), Status);
    if (!BP || !BP->GeneratedClass || BP->Status == BS_Error) return nullptr;
    auto* Defaults = BP->GeneratedClass->GetDefaultObject();
    auto* Type = FindFProperty<FObjectProperty>(Status, TEXT("DamageClass"));
    auto* Stack = FindFProperty<FBoolProperty>(Status, TEXT("CanStack"));
    auto* Duration = FindFProperty<FFloatProperty>(Status, TEXT("Duration"));
    auto* Exclude = FindFProperty<FStructProperty>(Status, TEXT("ExcludeTargetsWithTags"));
    auto* Effects = FindFProperty<FArrayProperty>(Status, TEXT("StatusEffects"));
    auto* Inner = Effects ? CastField<FObjectProperty>(Effects->Inner) : nullptr;
    const auto Dwarf = FGameplayTag::RequestGameplayTag(TEXT("Creatures.Humanoids.Dwarves"), false);
    if (!Type || !Shock->IsA(Type->PropertyClass) || !Stack || !Duration || !Dwarf.IsValid() ||
        !Exclude || Exclude->Struct != FGameplayTagContainer::StaticStruct() ||
        !Inner || !Attach->IsChildOf(Inner->PropertyClass)) return nullptr;
    Type->SetObjectPropertyValue_InContainer(Defaults, Shock);
    Stack->SetPropertyValue_InContainer(Defaults, true);
    Limit->SetPropertyValue_InContainer(Defaults, -1);
    Refresh->SetPropertyValue_InContainer(Defaults, true);
    // Retain the 150 ms cleanup margin after the last pulse, independent of search time.
    Duration->SetPropertyValue_InContainer(Defaults, PulseAges[UE_ARRAY_COUNT(PulseAges) - 1] + .15f);
    Exclude->ContainerPtrToValuePtr<FGameplayTagContainer>(Defaults)->AddTag(Dwarf);
    auto* Item = NewObject<UObject>(Defaults, Attach, TEXT("ThermalShockClock"), RF_Transactional);
    if (!Item || !DORSmartFatBoy::SetRange(Defaults, TEXT("ApplyEffectsInterval"), -1.f, -1.f)) return nullptr;
    Class->SetObjectPropertyValue_InContainer(Item, Clock);
    FScriptArrayHelper Items(Effects, Effects->ContainerPtrToValuePtr<void>(Defaults));
    Items.Resize(1);
    Inner->SetObjectPropertyValue(Items.GetRawPtr(0), Item);
    return SaveAsset(BP->GetOutermost(), BP) ? BP->GeneratedClass : nullptr;
}

UBlueprint* Impact(UClass* Parent, UClass* Radiance)
{
    auto* BP = Make(TEXT("BP_DOR_ThermalStuck"), Parent);
    auto* Application = Native(TEXT("CrossbowStuckProjectileEffectApplication"));
    auto* Applied = FindFProperty<FClassProperty>(Parent, TEXT("AppliedEffect"));
    if (!BP || !BP->SimpleConstructionScript || !Application || !Applied || !Radiance->IsChildOf(Applied->MetaClass)) return nullptr;
    // Steam 27284476: 0x14189B592 samples AppliedEffect's interval once
    // when installing the native search timer. Every new target separately
    // rereads the actor's current class at 0x141889880. Use an inert clock
    // during setup and hand off to the pulse status before the first search.
    constexpr float SearchInterval = .1f;
    auto* Clock = Make(TEXT("STE_DOR603_SearchClock"), Native(TEXT("StatusEffect")));
    if (!Clock || !Clock->GeneratedClass || Clock->Status == BS_Error ||
        !DORSmartFatBoy::SetRange(Clock->GeneratedClass->GetDefaultObject(), TEXT("ApplyEffectsInterval"),
            SearchInterval, SearchInterval) || !SaveAsset(Clock->GetOutermost(), Clock)) return nullptr;
    auto* Size = FindFProperty<FFloatProperty>(Application, TEXT("SearchSphereSize"));
    auto* Time = FindFProperty<FFloatProperty>(Application, TEXT("SearchTime"));
    auto* Node = BP->SimpleConstructionScript->CreateNode(Application, TEXT("CrossbowStuckProjectileEffectApplication"));
    if (!Node || !Node->ComponentTemplate || !Size || !Time) return nullptr;
    Size->SetPropertyValue_InContainer(Node->ComponentTemplate, 200.f);
    Time->SetPropertyValue_InContainer(Node->ComponentTemplate, 6.f);
    BP->SimpleConstructionScript->AddNode(Node);
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
    if (!AddTypedVariable(BP, TEXT("DOR_Radiance"), MakeClassPinType(Applied->MetaClass))) return nullptr;
    const FName InstallEffect(TEXT("DOR_UseRadianceStatus"));
    {
        Graph Swap(BP, InstallEffect, nullptr);
        Swap.VoidResult = true;
        Swap.Set(TEXT("AppliedEffect"), Swap.Get(TEXT("DOR_Radiance")));
        Finish(Swap);
    }
    Graph F(BP, Begin, nullptr);
    F.VoidResult = true;
    auto* Timer = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("K2_SetTimer"));
    Connect(SelfPin(F.G, 0, 0), FindPin(Timer, TEXT("Object")));
    FindPin(Timer, TEXT("FunctionName"))->DefaultValue = InstallEffect.ToString();
    Connect(F.Float(SearchInterval * .5f), FindPin(Timer, TEXT("Time")));
    FindPin(Timer, TEXT("bLooping"))->DefaultValue = TEXT("false");
    if (!StuckVisuals(F)) return nullptr;
    Finish(F);
    if (!DOR578Event(BP, AActor::StaticClass(), TEXT("ReceiveBeginPlay"), Begin)) return nullptr;
    FKismetEditorUtilities::CompileBlueprint(BP);
    if (BP->Status == BS_Error) return nullptr;
    auto* Slot = FindFProperty<FClassProperty>(BP->GeneratedClass, TEXT("DOR_Radiance"));
    if (!Slot || !Clock->GeneratedClass->IsChildOf(Applied->MetaClass)) return nullptr;
    Slot->SetObjectPropertyValue_InContainer(BP->GeneratedClass->GetDefaultObject(), Radiance);
    Applied->SetObjectPropertyValue_InContainer(BP->GeneratedClass->GetDefaultObject(), Clock->GeneratedClass);
    return SaveAsset(BP->GetOutermost(), BP) ? BP : nullptr;
}

UClass* Install(UClass* Stuck)
{
    auto* Weapon = Native(TEXT("Crossbow"));
    auto* Base = Native(TEXT("CrossbowProjectileStuck"));
    auto* BP = Make(TEXT("BP_DOR_ThermalInstall"), UActorComponent::StaticClass());
    if (!BP || !Weapon || !Base || !FindFProperty<FClassProperty>(Weapon, StuckSlot) ||
        !AddTypedVariable(BP, Installed, MakeClassPinType(Base)) ||
        !AddTypedVariable(BP, Before, MakeClassPinType(Base))) return nullptr;
    // Native initialization replaces SpawnableStuckProjectile from the
    // weapon for default arrows only. Restore only our own installation.
    for (bool bEnd : {false, true})
    {
        const FName Fn = bEnd ? FName(TEXT("DOR_ArrowEnd")) : Begin;
        Graph F(BP, Fn, nullptr);
        F.VoidResult = true;
        auto* Owner = F.Read(UActorComponent::StaticClass(), TEXT("GetOwner"), SelfPin(F.G, 0, 0));
        auto* Bow = F.Cache(TEXT("Bow"), F.Cast(Owner, Weapon));
        F.QuietRequire(F.IsValid(Bow));
        auto* Current = F.Field(Bow, Weapon, StuckSlot);
        if (bEnd) F.QuietRequire(F.Eq(Current, F.Get(Installed), TEXT("EqualEqual_ClassClass")));
        else F.Set(Before, Current);
        F.Put(Bow, Weapon, StuckSlot, F.Get(bEnd ? Before : Installed));
        Finish(F);
        if (!DOR578Event(BP, UActorComponent::StaticClass(), bEnd ? TEXT("ReceiveEndPlay") : TEXT("ReceiveBeginPlay"), Fn)) return nullptr;
    }
    FKismetEditorUtilities::CompileBlueprint(BP);
    if (BP->Status == BS_Error) return nullptr;
    auto* Class = FindFProperty<FClassProperty>(BP->GeneratedClass, Installed);
    if (!Class || !Stuck->IsChildOf(Class->MetaClass)) return nullptr;
    Class->SetObjectPropertyValue_InContainer(BP->GeneratedClass->GetDefaultObject(), Stuck);
    return SaveAsset(BP->GetOutermost(), BP) ? BP->GeneratedClass : nullptr;
}

bool Build(const TArray<TSharedPtr<FJsonObject>>& Rows)
{
    for (const auto& Row : Rows)
    {
        const TSharedPtr<FJsonObject>* Spec = nullptr;
        if (!Row->TryGetObjectField(TEXT("thermalArrowFusion"), Spec)) continue;
        if (Row->GetStringField(TEXT("pairId")) != TEXT("71b1dd3faca3d85f")) return false;
        auto* Parent = LoadObject<UClass>(nullptr, TEXT("/Game/WeaponsNTools/Crossbow/Projectiles/PRJ_Crossbow_Projectile.PRJ_Crossbow_Projectile_C"));
        auto* DefaultStuck = LoadObject<UClass>(nullptr, TEXT("/Game/WeaponsNTools/Crossbow/Projectiles/BP_Crossbow_Projectile_Stuck.BP_Crossbow_Projectile_Stuck_C"));
        auto* DirectEffect = ShockEffect(true);
        auto* Radiance = ShockEffect(false);
        auto* Stuck = DefaultStuck && Radiance ? Impact(DefaultStuck, Radiance) : nullptr;
        auto* Installer = Stuck ? Install(Stuck->GeneratedClass) : nullptr;
        if (!Parent || !Installer) return false;
        auto* Arrow = Make(TEXT("PRJ_DOR_ThermalArrow"), Parent);
        if (!Arrow) return false;
        FKismetEditorUtilities::CompileBlueprint(Arrow);
        if (Arrow->Status == BS_Error) return false;
        auto* Damage = DORHurricaneMine::OverrideComponent(Arrow, Parent, TEXT("MainDamage"));
        auto* Direct = Damage ? FindFProperty<FFloatProperty>(Damage->GetClass(), TEXT("Damage")) : nullptr;
        auto* Radial = Damage ? FindFProperty<FFloatProperty>(Damage->GetClass(), TEXT("RadialDamage")) : nullptr;
        auto* Pickup = FindFProperty<FBoolProperty>(Parent, TEXT("CanEverBePickedUp"));
        auto* Priority = FindFProperty<FByteProperty>(Parent, TEXT("SelectionPriority"));
        auto* SpawnClass = FindFProperty<FClassProperty>(Parent, TEXT("SpawnableStuckProjectile"));
        auto* OnDamage = FindFProperty<FClassProperty>(Parent, TEXT("OnDamageEffect"));
        if (!OnDamage || !DirectEffect || !DirectEffect->IsChildOf(OnDamage->MetaClass)) return false;
        auto* Defaults = Arrow->GeneratedClass->GetDefaultObject();
        if (!Pickup || !Priority || !SpawnClass || !Direct || !Radial ||
            Direct->GetPropertyValue_InContainer(Damage) != 105.f ||
            Radial->GetPropertyValue_InContainer(Damage) != 60.f) return false;
        // Both distinct -25 stock leaves serialize DamageDefault. Applying
        // all four occurrences to that one channel would debit it by 100.
        Direct->SetPropertyValue_InContainer(Damage, 105.f - 50.f);
        Radial->SetPropertyValue_InContainer(Damage, 60.f - 50.f);
        Pickup->SetPropertyValue_InContainer(Defaults, false);
        Priority->SetPropertyValue_InContainer(Defaults, 1);
        SpawnClass->SetObjectPropertyValue_InContainer(Defaults, Stuck->GeneratedClass);
        OnDamage->SetObjectPropertyValue_InContainer(Defaults, DirectEffect);
        if (!SaveAsset(Arrow->GetOutermost(), Arrow) ||
            !DORBuildPGLProjectileSwitch(*FPackageName::ObjectPathToPackageName((*Spec)->GetStringField(TEXT("leafObjectPath"))), Arrow->GeneratedClass) ||
            !DORShard::AddUpgrade(FPackageName::ObjectPathToPackageName((*Spec)->GetStringField(TEXT("installLeafObjectPath"))), Installer)) return false;
    }
    return true;
}
}
