const TCHAR* DOR580Leaf = TEXT("/Game/DualOverclockReward/AdaptedLeaves/GrenadeLauncher/UPG_DOR580_Projectile");

UBlueprint* DOR580Field(UClass* Master, UBlueprint* Parent)
{
    auto* EnemyHealth = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.EnemyHealthComponent"));
    auto* Health = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.HealthComponentBase"));
    if (!EnemyHealth || !Health || !EnemyHealth->IsChildOf(Health) ||
        !FindFProperty<FMulticastDelegateProperty>(Health, TEXT("OnDeath")) ||
        !FindFProperty<FMulticastDelegateProperty>(AActor::StaticClass(), TEXT("OnDestroyed"))) return nullptr;
    const FString Name = TEXT("BP_DOR580_Field");
    auto* BP = CreateObjectBlueprint(FString(DOR578Folder) + Name, Name, Parent->GeneratedClass);
    if (!BP) return nullptr;
    AddTypedVariable(BP, TEXT("HostActor"), MakeObjectPinType(AActor::StaticClass()));
    AddTypedVariable(BP, TEXT("HostHealth"), MakeObjectPinType(Health));
    FKismetEditorUtilities::CompileBlueprint(BP);
    {
        FDOROrdinaryGraph F(BP, TEXT("DOR_ReleaseHost"), Master);
        F.VoidResult = true;
        auto* Self = SelfPin(F.G, 0, 100);
        F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Self));
        auto* HealthValid = F.Branch(F.IsValid(F.Get(TEXT("HostHealth"))));
        DOR164Bind(F, Health, TEXT("OnDeath"), F.Get(TEXT("HostHealth")), TEXT("DOR_HostDied"), true);
        F.Merge(HealthValid->GetElsePin());
        auto* ActorValid = F.Branch(F.IsValid(F.Get(TEXT("HostActor"))));
        DOR164Bind(F, AActor::StaticClass(), TEXT("OnDestroyed"), F.Get(TEXT("HostActor")), TEXT("DOR_HostDestroyed"), true);
        F.Merge(ActorValid->GetElsePin());
        auto* Detach = F.Call(AActor::StaticClass(), TEXT("K2_DetachFromActor"));
        Connect(Self, FindPin(Detach, UEdGraphSchema_K2::PN_Self));
        for (auto* Rule : {TEXT("LocationRule"), TEXT("RotationRule"), TEXT("ScaleRule")})
            FindPin(Detach, Rule)->DefaultValue = TEXT("KeepWorld");
        F.Set(TEXT("HostHealth"), nullptr);
        F.Set(TEXT("HostActor"), nullptr);
        F.Done();
        F.Compile();
    }
    for (bool bHealth : {true, false})
    {
        FDOROrdinaryGraph F(BP, bHealth ? TEXT("DOR_HostDied") : TEXT("DOR_HostDestroyed"), Master);
        F.VoidResult = true;
        F.Input(bHealth ? TEXT("HealthComponent") : TEXT("DestroyedActor"), MakeObjectPinType(bHealth ? Health : AActor::StaticClass()));
        F.Self(TEXT("DOR_ReleaseHost"));
        F.Done();
        F.Compile();
    }
    {
        FDOROrdinaryGraph F(BP, TEXT("DOR_FollowHost"), Master);
        F.VoidResult = true;
        auto* Self = SelfPin(F.G, 0, 100);
        auto* Actor = F.Input(TEXT("HitActor"), MakeObjectPinType(AActor::StaticClass()));
        F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Self));
        F.QuietRequire(F.IsValid(Actor));
        auto* Alive = F.Cache(TEXT("CandidateHealth"), F.Component(Actor, EnemyHealth));
        F.QuietRequire(F.IsValid(Alive));
        F.QuietRequire(F.Read(Health, TEXT("IsAlive"), Alive));
        F.QuietRequire(F.IsValid(F.Read(AActor::StaticClass(), TEXT("K2_GetRootComponent"), Actor)));
        F.Set(TEXT("HostActor"), Actor);
        F.Set(TEXT("HostHealth"), Alive);
        DOR164Bind(F, Health, TEXT("OnDeath"), F.Get(TEXT("HostHealth")), TEXT("DOR_HostDied"));
        DOR164Bind(F, AActor::StaticClass(), TEXT("OnDestroyed"), F.Get(TEXT("HostActor")), TEXT("DOR_HostDestroyed"));
        auto* Movement = F.Call(AActor::StaticClass(), TEXT("SetReplicateMovement"));
        Connect(Self, FindPin(Movement, UEdGraphSchema_K2::PN_Self));
        FindPin(Movement, TEXT("bInReplicateMovement"))->DefaultValue = TEXT("true");
        auto* Attach = F.Call(AActor::StaticClass(), TEXT("K2_AttachToActor"));
        Connect(Self, FindPin(Attach, UEdGraphSchema_K2::PN_Self));
        Connect(Actor, FindPin(Attach, TEXT("ParentActor")));
        for (auto* Rule : {TEXT("LocationRule"), TEXT("RotationRule"), TEXT("ScaleRule")})
            FindPin(Attach, Rule)->DefaultValue = TEXT("KeepWorld");
        FindPin(Attach, TEXT("bWeldSimulatedBodies"))->DefaultValue = TEXT("false");
        F.Done();
        F.Compile();
    }
    if (!DOR578Event(BP, AActor::StaticClass(), TEXT("ReceiveEndPlay"), TEXT("DOR_ReleaseHost")) || !SaveBlueprint(BP)) return nullptr;
    return BP;
}

UBlueprint* DOR580Projectile(UClass* Master, UBlueprint* Field)
{
    auto* Projectile = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.Projectile"));
    auto* ProjectileBase = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.ProjectileBase"));
    auto* Damage = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.DamageComponent"));
    if (!Projectile || !ProjectileBase || !Damage || !Projectile->IsChildOf(ProjectileBase)) return nullptr;

    // The non-final compile signature emits a name-dispatched call. Its Actor
    // result accepts the native spawner's derived ElectricField object.
    const FName SpawnName(TEXT("SpawnElectricField")), ImpactName(TEXT("OnImpacted"));
    const auto VectorType = MakeStructPinType(TBaseStructure<FVector>::Get());
    auto* Spawner = CreateObjectBlueprint(TEXT("/Game/DORHyperCompileOnly/SpawnerSignature"), TEXT("SpawnerSignature"), UActorComponent::StaticClass());
    if (!Spawner) return nullptr;
    {
        FDOROrdinaryGraph F(Spawner, SpawnName, Master);
        F.Input(TEXT("Location"), VectorType);
        F.Input(TEXT("Normal"), VectorType);
        F.ResultType = MakeObjectPinType(AActor::StaticClass());
        F.Return();
        F.Compile();
    }
    if (!SaveBlueprint(Spawner)) return nullptr;
    auto* SpawnSignature = Spawner->GeneratedClass->FindFunctionByName(SpawnName);
    if (!SpawnSignature || SpawnSignature->HasAnyFunctionFlags(FUNC_Final | FUNC_Static | FUNC_Native)) return nullptr;

    auto* Parent = CreateObjectBlueprint(TEXT("/Game/DORHyperCompileOnly/PRJ_GrenadeLauncher"), TEXT("PRJ_GrenadeLauncher"), Projectile);
    if (!Parent) return nullptr;
    if (auto* UCS = FindFunctionGraph(Parent, TEXT("UserConstructionScript")))
        FBlueprintEditorUtils::RemoveGraph(Parent, UCS, EGraphRemoveFlags::MarkTransient);
    AddTypedVariable(Parent, TEXT("Damage"), MakeObjectPinType(Damage));
    AddTypedVariable(Parent, TEXT("ElectricFieldSpawner"), MakeObjectPinType(Spawner->GeneratedClass));
    AddTypedVariable(Parent, TEXT("IsHyper"), MakeBoolPinType());
    {
        FDOROrdinaryGraph F(Parent, TEXT("DOR_CompileImpactSignature"), Master);
        F.VoidResult = true;
        F.Done();
        F.Compile();
    }
    if (!DOR578Event(Parent, ProjectileBase, ImpactName, TEXT("DOR_CompileImpactSignature")) || !SaveBlueprint(Parent)) return nullptr;
    auto* ParentImpact = Parent->GeneratedClass->FindFunctionByName(ImpactName);
    if (!ParentImpact || ParentImpact->GetOuter() != Parent->GeneratedClass) return nullptr;

    const FString Name = TEXT("PRJ_DOR580_HyperField");
    auto* BP = CreateObjectBlueprint(FString(RuntimeRoot) / TEXT("AdaptedProjectiles/GrenadeLauncher") / Name, Name, Parent->GeneratedClass);
    if (!BP) return nullptr;
    if (auto* UCS = FindFunctionGraph(BP, TEXT("UserConstructionScript")))
        FBlueprintEditorUtils::RemoveGraph(BP, UCS, EGraphRemoveFlags::MarkTransient);
    AddTypedVariable(BP, TEXT("CachedLocation"), VectorType);
    AddTypedVariable(BP, TEXT("CachedActor"), MakeObjectPinType(AActor::StaticClass()));
    AddTypedVariable(BP, TEXT("FieldDeployed"), MakeBoolPinType());
    FKismetEditorUtilities::CompileBlueprint(BP);
    {
        FDOROrdinaryGraph F(BP, TEXT("DOR_PrepareHyperImpact"), Master);
        F.VoidResult = true;
        auto* Self = SelfPin(F.G, 0, 100);
        F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Self));
        F.QuietRequire(F.Get(TEXT("IsHyper")));
        auto* Hit = F.Input(TEXT("Hit"), MakeStructPinType(TBaseStructure<FHitResult>::Get()));
        auto* Break = F.Call(UGameplayStatics::StaticClass(), TEXT("BreakHitResult"));
        Connect(Hit, FindPin(Break, TEXT("Hit")));
        F.Set(TEXT("CachedLocation"), FindPin(Break, TEXT("Location")));
        F.Set(TEXT("CachedActor"), FindPin(Break, TEXT("HitActor")));
        auto* LiveDamage = F.Get(TEXT("Damage"));
        F.QuietRequire(F.IsValid(LiveDamage));
        F.Put(LiveDamage, Damage, TEXT("UseAreaOfEffect"), nullptr, TEXT("false"));
        F.Done();
        F.Compile();
    }
    {
        FDOROrdinaryGraph F(BP, TEXT("DOR_DeployHyperField"), Master);
        F.VoidResult = true;
        F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), SelfPin(F.G, 0, 100)));
        F.QuietRequire(F.And(F.Get(TEXT("IsHyper")), F.Not(F.Get(TEXT("FieldDeployed")))));
        auto* LiveSpawner = F.Get(TEXT("ElectricFieldSpawner"));
        F.QuietRequire(F.IsValid(LiveSpawner));
        F.Set(TEXT("FieldDeployed"), nullptr, TEXT("true"));
        auto* Set = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("SetClassPropertyByName"));
        Connect(LiveSpawner, FindPin(Set, TEXT("Object")));
        FindPin(Set, TEXT("PropertyName"))->DefaultValue = TEXT("ElectricFieldClass");
        FindPin(Set, TEXT("Value"))->DefaultObject = Field->GeneratedClass;
        auto* Spawn = F.Call(Spawner->GeneratedClass, SpawnName);
        Connect(LiveSpawner, FindPin(Spawn, UEdGraphSchema_K2::PN_Self));
        Connect(F.Get(TEXT("CachedLocation")), FindPin(Spawn, TEXT("Location")));
        FindPin(Spawn, TEXT("Normal"))->DefaultValue = TEXT("0,0,0");
        auto* PrivateField = F.Cast(Spawn->GetReturnValuePin(), Field->GeneratedClass);
        F.QuietRequire(F.IsValid(PrivateField));
        auto* Attach = F.Call(Field->GeneratedClass, TEXT("DOR_FollowHost"));
        Connect(PrivateField, FindPin(Attach, UEdGraphSchema_K2::PN_Self));
        Connect(F.Get(TEXT("CachedActor")), FindPin(Attach, TEXT("HitActor")));
        F.Set(TEXT("CachedActor"), nullptr);
        F.Done();
        F.Compile();
    }
    auto* G = FBlueprintEditorUtils::FindEventGraph(BP);
    auto* Event = AddNode<UK2Node_Event>(G, 0, 0);
    Event->EventReference.SetExternalMember(ImpactName, Parent->GeneratedClass);
    Event->bOverrideFunction = true;
    Event->AllocateDefaultPins();
    auto* Before = AddSelfCall(G, TEXT("DOR_PrepareHyperImpact"), 320, 0);
    auto* Original = AddNode<UK2Node_CallParentFunction>(G, 640, 0);
    Original->SetFromFunction(ParentImpact);
    Original->AllocateDefaultPins();
    auto* After = AddSelfCall(G, TEXT("DOR_DeployHyperField"), 960, 0);
    if (!Connect(FindPin(Event, UEdGraphSchema_K2::PN_Then), Before->GetExecPin()) ||
        !Connect(FindPin(Event, TEXT("HitResult")), FindPin(Before, TEXT("Hit"))) ||
        !Connect(Before->GetThenPin(), Original->GetExecPin()) ||
        !Connect(FindPin(Event, TEXT("HitResult")), FindPin(Original, TEXT("HitResult"))) ||
        !Connect(FindPin(Event, TEXT("PredictedImpact")), FindPin(Original, TEXT("PredictedImpact"))) ||
        !Connect(Original->GetThenPin(), After->GetExecPin())) return nullptr;
    return SaveBlueprint(BP) ? BP : nullptr;
}

bool DORBuildPGLProjectileSwitch(const TCHAR* LeafPackage, UClass* ChildClass)
{
    auto* Switch = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.WeaponSwitchProjectileUpgrade"));
    auto* Spec = Switch ? FindFProperty<FStructProperty>(Switch, TEXT("Projectile")) : nullptr;
    auto* Class = Spec ? FindFProperty<FClassProperty>(Spec->Struct, TEXT("ProjectileClass")) : nullptr;
    auto* Criteria = Spec ? FindFProperty<FEnumProperty>(Spec->Struct, TEXT("CriteriaType")) : nullptr;
    if (!Class || !Criteria || Criteria->GetEnum()->GetValueByNameString(TEXT("EProjectileSwitchCriteria::None")) != 0) return false;
    if (!ChildClass || !ChildClass->IsChildOf(Class->MetaClass)) return false;
    DeleteGeneratedFile(LeafPackage);
    auto* Package = CreatePackage(LeafPackage);
    const FName LeafName(*FPackageName::GetShortName(LeafPackage));
    auto* Leaf = NewObject<UItemUpgrade>(Package, Switch, LeafName, RF_Public | RF_Standalone);
    if (!Leaf) return false;
    auto* Value = Spec->ContainerPtrToValuePtr<void>(Leaf);
    Class->SetObjectPropertyValue_InContainer(Value, ChildClass);
    Criteria->GetUnderlyingProperty()->SetIntPropertyValue(Criteria->ContainerPtrToValuePtr<void>(Value), int64(0));
    FAssetRegistryModule::AssetCreated(Leaf);
    return SaveAsset(Package, Leaf);
}

bool BuildDOR580(UClass* Master, UBlueprint* FieldParent)
{
    auto* Field = DOR580Field(Master, FieldParent);
    auto* Child = Field ? DOR580Projectile(Master, Field) : nullptr;
    return Child && DORBuildPGLProjectileSwitch(DOR580Leaf, Child->GeneratedClass);
}
