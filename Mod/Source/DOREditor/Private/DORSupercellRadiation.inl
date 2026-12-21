// The stock spawner initializes the damage channels before FinishSpawningActor.
// Only this pair's field changes those sampled values. The stock impact graph
// still owns trail cleanup, hit FX, direct hits and field positioning.
namespace
{
const TCHAR* DOR578Folder = TEXT("/Game/DualOverclockReward/AdaptedComponents/GrenadeLauncher/");
const TCHAR* DOR578Leaf = TEXT("/Game/DualOverclockReward/AdaptedLeaves/GrenadeLauncher/UPG_DOR578_Field");
const TCHAR* DOR579Leaf = TEXT("/Game/DualOverclockReward/AdaptedLeaves/GrenadeLauncher/UPG_DOR579_Field");
const TCHAR* DOR578CompileParent = TEXT("/Game/DORFieldCompileOnly/BP_SupercellPayload_ElectricField");
const TCHAR* DOR578Projectile = TEXT("/Game/WeaponsNTools/GrenadeLauncher/PRJ_GrenadeLauncher.PRJ_GrenadeLauncher_C");

UEdGraphPin* DOR578ClassPath(FDOROrdinaryGraph& F, UEdGraphPin* Object)
{
    auto* Class = F.Call(UGameplayStatics::StaticClass(), TEXT("GetObjectClass"));
    Connect(Object, FindPin(Class,TEXT("Object")));
    auto* Soft = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("Conv_ClassToSoftClassReference"));
    Connect(Class->GetReturnValuePin(),FindPin(Soft,TEXT("Class")));
    auto* Path = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("Conv_SoftClassReferenceToString"));
    Connect(Soft->GetReturnValuePin(),FindPin(Path,TEXT("SoftClassReference")));
    return Path->GetReturnValuePin();
}

UEdGraphPin* DOR578LoadStockClass(FDOROrdinaryGraph& F, const TCHAR* Path)
{
    auto* Make = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("MakeSoftClassPath"));
    FindPin(Make,TEXT("PathString"))->DefaultValue = Path;
    auto* Ref = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("Conv_SoftClassPathToSoftClassRef"));
    Connect(Make->GetReturnValuePin(),FindPin(Ref,TEXT("SoftClassPath")));
    auto* Load = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("LoadClassAsset_Blocking"));
    Connect(Ref->GetReturnValuePin(),FindPin(Load,TEXT("AssetClass")));
    return Load->GetReturnValuePin();
}

void DOR578SetFieldClass(FDOROrdinaryGraph& F, UEdGraphPin* Shot, UClass* FieldClass, UEdGraphPin* LoadedClass = nullptr)
{
    auto* Components = F.Call(AActor::StaticClass(), TEXT("K2_GetComponentsByClass"));
    Connect(Shot, FindPin(Components, UEdGraphSchema_K2::PN_Self));
    FindPin(Components, TEXT("ComponentClass"))->DefaultObject = UActorComponent::StaticClass();
    auto* Loop = F.Each(Components->GetReturnValuePin());
    auto* Component = FindPin(Loop, TEXT("Array Element"));
    F.Branch(F.Eq(DOR578ClassPath(F,Component), F.Str(TEXT("/Script/FSD.ElectricFieldSpawner")), TEXT("EqualEqual_StrStr")));
    auto* Set = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("SetClassPropertyByName"));
    Connect(Component, FindPin(Set,TEXT("Object")));
    FindPin(Set,TEXT("PropertyName"))->DefaultValue = TEXT("ElectricFieldClass");
    if (LoadedClass) Connect(LoadedClass, FindPin(Set,TEXT("Value")));
    else FindPin(Set,TEXT("Value"))->DefaultObject = FieldClass;
    F.Tail = FindPin(Loop, TEXT("Completed"));
}

bool DOR578Event(UBlueprint* BP, UClass* Owner, FName EventName, FName Function)
{
    auto* G = FBlueprintEditorUtils::FindEventGraph(BP);
    auto* Event = AddNode<UK2Node_Event>(G, 0, 0);
    Event->EventReference.SetExternalMember(EventName, Owner);
    Event->bOverrideFunction = true;
    Event->AllocateDefaultPins();
    return Connect(FindPin(Event, UEdGraphSchema_K2::PN_Then), AddSelfCall(G, Function, 320, 0)->GetExecPin());
}

#include "DORManualReticle.inl"

UBlueprint* DORSupercellCompileParent()
{
    // The pinned editor predates ElectricField. The surrogate is outside the
    // shipped content root. Mirror resolves only the generated child's parent.
    auto* Parent = CreateObjectBlueprint(DOR578CompileParent, TEXT("BP_SupercellPayload_ElectricField"), AActor::StaticClass());
    if (!Parent) return nullptr;
    // The real stock field inherits these two events directly from Actor.
    // A locally emitted parent function would be an invalid cooked import.
    if (auto* UCS = FindFunctionGraph(Parent,TEXT("UserConstructionScript")))
        FBlueprintEditorUtils::RemoveGraph(Parent,UCS,EGraphRemoveFlags::MarkTransient);
    if (auto* EventGraph = FBlueprintEditorUtils::FindEventGraph(Parent))
        FBlueprintEditorUtils::RemoveGraph(Parent,EventGraph,EGraphRemoveFlags::MarkTransient);
    for (FName N : {FName(TEXT("FieldDuration")), FName(TEXT("DamageTickInterval")), FName(TEXT("ElectricDamagePerTick")), FName(TEXT("HeatDamagePerTick")), FName(TEXT("FieldRadius"))})
        AddTypedVariable(Parent, N, MakeFloatPinType());
    if (!SaveBlueprint(Parent)) return nullptr;
    for (FName N : {FName(TEXT("UserConstructionScript")), FName(TEXT("ReceiveBeginPlay"))})
        if (Parent->GeneratedClass->FindFunctionByName(N) != AActor::StaticClass()->FindFunctionByName(N)) return nullptr;

    return Parent;
}

UBlueprint* DOR578Field(UClass* Master, UBlueprint* Parent)
{
    const FString Name = TEXT("BP_DOR578_Field");
    auto* BP = CreateObjectBlueprint(FString(DOR578Folder) + Name, Name, Parent->GeneratedClass);
    if (!BP || !FindFunctionGraph(BP, TEXT("UserConstructionScript"))) return nullptr;
    {
        FDOROrdinaryGraph F(BP, TEXT("UserConstructionScript"), Master);
        F.VoidResult = true;
        // 578 only. Stock activation forwards FieldRadius to Niagara's Radius
        // input. Match the independent 8 m cloud before activation on each peer.
        F.Set(TEXT("FieldRadius"), F.Float(800.f));
        F.Set(TEXT("FieldDuration"), nullptr, TEXT("15.0"));
        // 30 due times before expiry; neither #30 nor #31 coincides with it.
        F.Set(TEXT("DamageTickInterval"), F.Float(15.f / 30.5f));
        auto* Self = SelfPin(F.G, 0, 100);
        F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Self));
        auto* Collider = F.Component(Self, USphereComponent::StaticClass());
        auto* HaveCollider = F.Branch(F.IsValid(Collider));
        auto* Resize = F.Call(USphereComponent::StaticClass(), TEXT("SetSphereRadius"));
        Connect(Collider, FindPin(Resize, UEdGraphSchema_K2::PN_Self));
        Connect(F.Get(TEXT("FieldRadius")), FindPin(Resize, TEXT("InSphereRadius")));
        FindPin(Resize, TEXT("bUpdateOverlaps"))->DefaultValue = TEXT("true");
        F.Merge(HaveCollider->GetElsePin());
        // Match the nominal ten stock doses from 5 s at 0.5 s per tick.
        constexpr float StockDosePerExtendedTick = 10.f / 30.f;
        for (FName N : {FName(TEXT("ElectricDamagePerTick")), FName(TEXT("HeatDamagePerTick"))})
            F.Set(N, F.Math(TEXT("Multiply_FloatFloat"), F.Get(N), F.Float(StockDosePerExtendedTick)));
        F.Done();
        F.Compile();
    }
    {
        FDOROrdinaryGraph F(BP, TEXT("DOR_SpawnRadiation"), Master);
        F.VoidResult = true;
        auto* Self = SelfPin(F.G, 0, 100);
        F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Self));
        auto* Projectile = F.Read(AActor::StaticClass(), TEXT("GetOwner"), Self);
        F.QuietRequire(F.IsValid(Projectile));
        // Return the emitting projectile to its stock field class after this
        // deferred spawn; no class-default object is touched.
        auto* Original = DOR578LoadStockClass(F, TEXT("/Game/WeaponsNTools/GrenadeLauncher/BP_SupercellPayload_ElectricField.BP_SupercellPayload_ElectricField_C"));
        DOR578SetFieldClass(F, Projectile, nullptr, Original);
        // Soft-load the unmodified stock cloud so the editor need not construct it.
        auto* Class = DOR578LoadStockClass(F, TEXT("/Game/WeaponsNTools/GrenadeLauncher/BP_MiniNuke_RadiationCloud.BP_MiniNuke_RadiationCloud_C"));
        auto* ActorClass = AddNode<UK2Node_ClassDynamicCast>(F.G, 240, 100);
        ActorClass->TargetType = AActor::StaticClass();
        ActorClass->SetPurity(true);
        ActorClass->AllocateDefaultPins();
        if (!Connect(Class,ActorClass->GetCastSourcePin())) return nullptr;
        auto* Transform = F.Call(UKismetMathLibrary::StaticClass(), TEXT("MakeTransform"));
        Connect(F.Read(AActor::StaticClass(), TEXT("K2_GetActorLocation"), Self), FindPin(Transform, TEXT("Location")));
        auto* Spawn = F.Call(UGameplayStatics::StaticClass(), TEXT("BeginDeferredActorSpawnFromClass"));
        Connect(ActorClass->GetCastResultPin(), FindPin(Spawn, TEXT("ActorClass")));
        Connect(Transform->GetReturnValuePin(), FindPin(Spawn, TEXT("SpawnTransform")));
        Connect(F.Read(AActor::StaticClass(), TEXT("GetOwner"), Projectile), FindPin(Spawn, TEXT("Owner")));
        FindPin(Spawn,TEXT("CollisionHandlingOverride"))->DefaultValue = TEXT("AlwaysSpawn");
        F.QuietRequire(F.IsValid(Spawn->GetReturnValuePin()));
        auto* Instigator = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("SetObjectPropertyByName"));
        Connect(Spawn->GetReturnValuePin(), FindPin(Instigator,TEXT("Object")));
        FindPin(Instigator,TEXT("PropertyName"))->DefaultValue = TEXT("Instigator");
        Connect(F.Read(AActor::StaticClass(), TEXT("GetInstigator"), Projectile), FindPin(Instigator,TEXT("Value")));
        auto* Finish = F.Call(UGameplayStatics::StaticClass(), TEXT("FinishSpawningActor"));
        Connect(Spawn->GetReturnValuePin(), FindPin(Finish, TEXT("Actor")));
        Connect(Transform->GetReturnValuePin(), FindPin(Finish, TEXT("SpawnTransform")));
        F.Done();
        F.Compile();
    }
    if (!DOR578Event(BP, AActor::StaticClass(), TEXT("ReceiveBeginPlay"), TEXT("DOR_SpawnRadiation")) || !SaveBlueprint(BP)) return nullptr;
    return BP;
}

bool DORBuildSupercellLauncher(UClass* Master, UClass* Field, const FString& Name, const FString& LeafPath)
{
    auto* Launcher = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.ProjectileLauncherBaseComponent"));
    auto* Projectile = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.ProjectileBase"));
    auto* Upgrade = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.AddComponentUpgrade"));
    if (!Launcher || !Projectile || !Upgrade) return false;
    auto* BP = CreateObjectBlueprint(FString(DOR578Folder) + Name, Name, UActorComponent::StaticClass());
    if (!BP) return false;
    AddTypedVariable(BP, TEXT("PairLauncher"), MakeObjectPinType(Launcher));
    const bool bManual = LeafPath == DOR579Leaf;
    if (bManual && !DORManualReticle::Add(BP, Master, true)) return false;
    FKismetEditorUtilities::CompileBlueprint(BP);
    {
        FDOROrdinaryGraph F(BP, TEXT("DOR_ConfigureProjectile"), Master);
        F.VoidResult = true;
        auto* Shot = F.Input(TEXT("Projectile"), MakeObjectPinType(Projectile));
        F.QuietRequire(F.IsValid(Shot));
        F.QuietRequire(F.Eq(DOR578ClassPath(F,Shot), F.Str(DOR578Projectile), TEXT("EqualEqual_StrStr")));
        if (bManual)
        {
            auto* Self = SelfPin(F.G, 0, 0);
            auto* Gun = F.Cast(F.Read(UActorComponent::StaticClass(), TEXT("GetOwner"), Self), AItem::StaticClass());
            auto* Owner = F.Branch(F.Read(AItem::StaticClass(), TEXT("IsLocallyControlled"), Gun));
            F.Set(DORManualReticle::Observed, Shot);
            F.Set(DORManualReticle::Tracking, nullptr, TEXT("true"));
            auto* Tick = F.Call(UActorComponent::StaticClass(), TEXT("SetComponentTickEnabled"));
            Connect(Self, FindPin(Tick, UEdGraphSchema_K2::PN_Self));
            FindPin(Tick, TEXT("bEnabled"))->DefaultValue = TEXT("true");
            F.Merge(Owner->GetElsePin());
        }
        F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Shot));
        DOR578SetFieldClass(F, Shot, Field);
        F.Done();
        F.Compile();
    }
    for (bool bEnd : {false, true})
    {
        const FName Method = bEnd ? TEXT("DOR_Unbind") : TEXT("DOR_Bind");
        FDOROrdinaryGraph F(BP, Method, Master);
        F.VoidResult = true;
        if (!bEnd)
        {
            auto* Weapon = F.Read(UActorComponent::StaticClass(), TEXT("GetOwner"), SelfPin(F.G, 0, 100));
            F.QuietRequire(F.IsValid(Weapon));
            if (!bManual) F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Weapon));
            F.Set(TEXT("PairLauncher"), F.Component(Weapon, Launcher));
        }
        F.QuietRequire(F.IsValid(F.Get(TEXT("PairLauncher"))));
        DOR164Bind(F, Launcher, TEXT("OnProjectileSpawned"), F.Get(TEXT("PairLauncher")), TEXT("DOR_ConfigureProjectile"), bEnd);
        F.Done();
        F.Compile();
        if (!DOR578Event(BP, UActorComponent::StaticClass(), bEnd ? TEXT("ReceiveEndPlay") : TEXT("ReceiveBeginPlay"), Method)) return false;
    }
    if (bManual)
    {
        FKismetEditorUtilities::CompileBlueprint(BP);
        if (BP->Status == BS_Error) return false;
        auto* Defaults = CastChecked<UActorComponent>(BP->GeneratedClass->GetDefaultObject());
        Defaults->PrimaryComponentTick.bCanEverTick = true;
        Defaults->PrimaryComponentTick.bStartWithTickEnabled = false;
        if (!SaveAsset(BP->GetOutermost(), BP)) return false;
    }
    else if (!SaveBlueprint(BP)) return false;
    DeleteGeneratedFile(LeafPath);
    auto* Package = CreatePackage(*LeafPath);
    const FName LeafName(*FPackageName::GetShortName(LeafPath));
    auto* Leaf = NewObject<UItemUpgrade>(Package, Upgrade, LeafName, RF_Public|RF_Standalone);
    auto* Component = FindFProperty<FClassProperty>(Upgrade,TEXT("ComponentClass"));
    auto* Server = FindFProperty<FBoolProperty>(Upgrade,TEXT("ServerOnly"));
    if (!Component || !Server || !Leaf) return false;
    Component->SetObjectPropertyValue_InContainer(Leaf,BP->GeneratedClass);
    Server->SetPropertyValue_InContainer(Leaf,!bManual);
    FAssetRegistryModule::AssetCreated(Leaf);
    return SaveAsset(Package,Leaf);
}

UBlueprint* DOR579Field(UClass* Master, UBlueprint* Parent)
{
    auto* Damage = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.DamageComponent"));
    if (!Damage) return nullptr;
    // Mirror resolves this signature's call and field path against the stock
    // projectile Blueprint. The launcher always fires the stock class.
    auto* Signature = CreateObjectBlueprint(TEXT("/Game/DORFieldCompileOnly/PRJ_GrenadeLauncher"), TEXT("PRJ_GrenadeLauncher"), AActor::StaticClass());
    if (!Signature) return nullptr;
    AddTypedVariable(Signature, TEXT("Damage"), MakeObjectPinType(Damage));
    const FName StageMethod(TEXT("SetDamageBonusForManualDetonation"));
    {
        FDOROrdinaryGraph F(Signature, StageMethod, Master);
        F.VoidResult = true;
        F.Done();
        F.Compile();
    }
    if (!SaveBlueprint(Signature) || !Signature->GeneratedClass->FindFunctionByName(StageMethod)) return nullptr;

    const FString Name = TEXT("BP_DOR579_Field");
    auto* BP = CreateObjectBlueprint(FString(DOR578Folder) + Name, Name, Parent->GeneratedClass);
    if (!BP || !FindFunctionGraph(BP, TEXT("UserConstructionScript"))) return nullptr;
    {
        FDOROrdinaryGraph F(BP, TEXT("UserConstructionScript"), Master);
        F.VoidResult = true;
        auto* Self = SelfPin(F.G, 0, 100);
        F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Self));
        auto* Owner = F.Read(AActor::StaticClass(), TEXT("GetOwner"), Self);
        auto* Shot = F.Cast(Owner, Signature->GeneratedClass);
        F.QuietRequire(F.IsValid(Shot));
        auto* LiveDamage = F.Cache(TEXT("Damage"), F.Field(Shot, Signature->GeneratedClass, TEXT("Damage")));
        F.QuietRequire(F.IsValid(LiveDamage));
        const FName Radial(TEXT("RadialDamage")), Radius(TEXT("DamageRadius"));
        auto* InitialDamage = F.Cache(TEXT("InitialDamage"), F.Field(LiveDamage, Damage, Radial));
        auto* InitialRadius = F.Cache(TEXT("InitialRadius"), F.Field(LiveDamage, Damage, Radius));
        auto* Stage = F.Call(Signature->GeneratedClass, StageMethod);
        if (!Connect(Shot, FindPin(Stage, UEdGraphSchema_K2::PN_Self))) return nullptr;
        auto* DamageIncrease = F.Cache(TEXT("DamageIncrease"), F.Math(TEXT("Subtract_FloatFloat"), F.Field(LiveDamage, Damage, Radial), InitialDamage));
        auto* StagedRadius = F.Cache(TEXT("StagedRadius"), F.Field(LiveDamage, Damage, Radius));
        F.Put(LiveDamage, Damage, Radial, InitialDamage);
        F.Put(LiveDamage, Damage, Radius, InitialRadius);

        // The stock spawner is linear in the live radius and radial input.
        // Rescale this one native draw after applying the approved stage order.
        auto* RadiusPositive = F.Branch(F.Math(TEXT("Greater_FloatFloat"), InitialRadius, F.Float(0.f)));
        auto* RadiusScale = F.Math(TEXT("Divide_FloatFloat"), StagedRadius, InitialRadius);
        F.Set(TEXT("FieldRadius"), F.Math(TEXT("Multiply_FloatFloat"), F.Get(TEXT("FieldRadius")), RadiusScale));
        F.Merge(RadiusPositive->GetElsePin());
        F.QuietRequire(F.Math(TEXT("Greater_FloatFloat"), InitialDamage, F.Float(0.f)));
        auto* StagedDamage = F.Math(TEXT("Add_FloatFloat"), InitialDamage, F.Math(TEXT("Multiply_FloatFloat"), DamageIncrease, F.Float(0.35f)));
        auto* DamageScale = F.Math(TEXT("Divide_FloatFloat"), StagedDamage, InitialDamage);
        for (FName Channel : {FName(TEXT("ElectricDamagePerTick")), FName(TEXT("HeatDamagePerTick"))})
            F.Set(Channel, F.Math(TEXT("Multiply_FloatFloat"), F.Get(Channel), DamageScale));
        F.Done();
        F.Compile();
    }
    return SaveBlueprint(BP) ? BP : nullptr;
}

#include "DORHyperSupercell.inl"
#include "DORManualFinalImpact.inl"
#include "DORSmartCluster.inl"

bool BuildDORSupercellFields(UBlueprint* Master, const TArray<TSharedPtr<FJsonObject>>& Pairs, UBlueprint*& FieldParent)
{
    const auto* Radiation = Pairs.FindByPredicate([](const TSharedPtr<FJsonObject>& Row){return Row->HasField(TEXT("supercellRadiation"));});
    const auto* Manual = Pairs.FindByPredicate([](const TSharedPtr<FJsonObject>& Row){return Row->HasField(TEXT("supercellManual"));});
    const auto* Hyper = Pairs.FindByPredicate([](const TSharedPtr<FJsonObject>& Row){return Row->HasField(TEXT("supercellHyper"));});
    const bool bSmartSupercell = Pairs.ContainsByPredicate([](const TSharedPtr<FJsonObject>& Row){return Row->HasField(TEXT("smartClusterSupercell"));});
    if (!Radiation && !Manual && !Hyper && !bSmartSupercell) return true;
    auto* Parent = DORSupercellCompileParent();
    if (!Parent) return false;
    FieldParent = Parent;
    if (Radiation)
    {
        if ((*Radiation)->GetIntegerField(TEXT("testIndex")) != 578 || (*Radiation)->GetStringField(TEXT("pairId")) != TEXT("b0675dd415b1b3dc") ||
            (*Radiation)->GetObjectField(TEXT("supercellRadiation"))->GetStringField(TEXT("leafObjectPath")) != FString(DOR578Leaf) + TEXT(".UPG_DOR578_Field")) return false;
        auto* Field = DOR578Field(Master->GeneratedClass, Parent);
        if (!Field || !DORBuildSupercellLauncher(Master->GeneratedClass, Field->GeneratedClass, TEXT("BP_DOR578_Launcher"), DOR578Leaf)) return false;
    }
    if (Manual)
    {
        if ((*Manual)->GetIntegerField(TEXT("testIndex")) != 579 || (*Manual)->GetStringField(TEXT("pairId")) != TEXT("22ec7f29311ba788") ||
            (*Manual)->GetObjectField(TEXT("supercellManual"))->GetStringField(TEXT("leafObjectPath")) != FString(DOR579Leaf) + TEXT(".UPG_DOR579_Field")) return false;
        auto* Field = DOR579Field(Master->GeneratedClass, Parent);
        if (!Field || !DORBuildSupercellLauncher(Master->GeneratedClass, Field->GeneratedClass, TEXT("BP_DOR579_Launcher"), DOR579Leaf)) return false;
    }
    if (Hyper)
    {
        if ((*Hyper)->GetIntegerField(TEXT("testIndex")) != 580 || (*Hyper)->GetStringField(TEXT("pairId")) != TEXT("a55a08db6cfe4043") ||
            (*Hyper)->GetObjectField(TEXT("supercellHyper"))->GetStringField(TEXT("leafObjectPath")) != FString(DOR580Leaf) + TEXT(".UPG_DOR580_Projectile") ||
            !BuildDOR580(Master->GeneratedClass, Parent)) return false;
    }
    return true;
}
}
