const TCHAR* DORSmartCompileParent = TEXT("/Game/DORSmartClusterCompileOnly/PRJ_GrenadeLauncher");
const TCHAR* DORSmartVariantCompileParent = TEXT("/Game/DORSmartClusterVariantCompileOnly/PRJ_GrenadeLauncher");
const FName DORSmartClampName(TEXT("ClampDownwardVelocity"));
const FName DORSmartSpawnName(TEXT("SpawnCluster"));
const FName DORSmartStageName(TEXT("SetDamageBonusForManualDetonation"));
const FName DORSmartManualName(TEXT("OnManualDetonationUpgrade"));

UBlueprint* DORSmartClusterParent(UClass* Master, UClass* Projectile, UClass* ProjectileBase,
                                 UClass* Damage, bool bManual, bool bEarlySplit, bool bSupercell = false,
                                 const TCHAR* CompilePath = nullptr)
{
    auto* Parent = CreateObjectBlueprint(CompilePath ? CompilePath :
        (bEarlySplit ? DORSmartVariantCompileParent : DORSmartCompileParent),
        TEXT("PRJ_GrenadeLauncher"), Projectile);
    if (!Parent) return nullptr;
    if (auto* UCS = FindFunctionGraph(Parent, TEXT("UserConstructionScript")))
        FBlueprintEditorUtils::RemoveGraph(Parent, UCS, EGraphRemoveFlags::MarkTransient);
    AddTypedVariable(Parent, TEXT("Damage"), MakeObjectPinType(Damage));
    if (!CompilePath) AddTypedVariable(Parent, TEXT("SmartClusterAim"), MakeObjectPinType(UActorComponent::StaticClass()));
    AddTypedVariable(Parent, TEXT("ForcePush"), MakeFloatPinType());
    if (bSupercell)
        AddTypedVariable(Parent, TEXT("IsSupercellPayloadType"), MakeBoolPinType());
    const auto Vector = MakeStructPinType(TBaseStructure<FVector>::Get());
    if (bEarlySplit)
    {
        AddTypedVariable(Parent, TEXT("ClusterHandle"), MakeStructPinType(FTimerHandle::StaticStruct()));
        AddTypedVariable(Parent, TEXT("IsSmartClusterType"), MakeBoolPinType());
        AddTypedVariable(Parent, TEXT("IsProximityType"), MakeBoolPinType());
        AddTypedVariable(Parent, TEXT("HitDirection"), Vector);
        AddTypedVariable(Parent, TEXT("HitNormal"), Vector);
        FDOROrdinaryGraph F(Parent, TEXT("DOR_CompileImpactSignature"), Master);
        F.VoidResult = true;
        F.Done();
        F.Compile();
        if (!DOR578Event(Parent, ProjectileBase, TEXT("OnImpacted"), TEXT("DOR_CompileImpactSignature"))) return nullptr;
    }
    if (bManual)
    {
        AddTypedVariable(Parent, TEXT("ClusterCount"), MakeIntPinType());
        AddTypedVariable(Parent, TEXT("HasExploded"), MakeBoolPinType());
        AddTypedVariable(Parent, TEXT("IsManualDetonationType"), MakeBoolPinType());
        AddTypedVariable(Parent, TEXT("ManualDetonationDamageBonus"), MakeFloatPinType());
        auto* Stored = FindObject<UScriptStruct>(nullptr, TEXT("/Script/FSD.ProjectileImpact"));
        if (!Stored) return nullptr;
        AddTypedVariable(Parent, TEXT("StuckImpact"), MakeStructPinType(Stored));
    }
    {
        FDOROrdinaryGraph F(Parent, DORSmartClampName, Master);
        F.VoidResult = true;
        F.Input(TEXT("Projectile"), MakeObjectPinType(Projectile));
        F.Input(TEXT("MaxVelocityDown"), MakeFloatPinType());
        F.Done();
        F.Compile();
    }
    if (bManual || bEarlySplit)
    {
        FDOROrdinaryGraph F(Parent, DORSmartSpawnName, Master);
        F.VoidResult = true;
        F.Input(TEXT("InDirection"), Vector);
        F.Input(TEXT("IsImpact"), MakeBoolPinType());
        F.Input(TEXT("ImpactNormal"), Vector);
        F.Done();
        F.Compile();
    }
    if (bManual)
    {
        // Shipping exposes this event on Projectile. The stock grenade
        // implements it, including the manual mesh and impact policy.
        FDOROrdinaryGraph F(Parent, DORSmartManualName, Master);
        F.VoidResult = true;
        for (auto Key : {TEXT("DamagePerStage"), TEXT("TimeBetweenStages"), TEXT("RadiusPerStage")})
            F.Input(Key, MakeFloatPinType());
        F.Done();
        F.Compile();
    }
    if (bManual)
    {
        FDOROrdinaryGraph F(Parent, DORSmartStageName, Master);
        F.VoidResult = true;
        F.Done();
        F.Compile();
    }
    if (!SaveBlueprint(Parent)) return nullptr;
    auto* Clamp = Parent->GeneratedClass->FindFunctionByName(DORSmartClampName);
    return Clamp && Clamp->GetOuter() == Parent->GeneratedClass &&
        !Clamp->HasAnyFunctionFlags(FUNC_Final | FUNC_Static | FUNC_Native) ? Parent : nullptr;
}

bool DORSmartClusterClampOverride(UBlueprint* BP, UBlueprint* Parent, UClass* Master,
                                  UClass* ProjectileBase, UClass* Damage, bool bManual)
{
    auto* Signature = Parent->GeneratedClass->FindFunctionByName(DORSmartClampName);
    if (!Signature || !FindFProperty<FBoolProperty>(ProjectileBase, TEXT("DoOnImpact2"))) return false;
    auto* Graph = FBlueprintEditorUtils::CreateNewGraph(BP, DORSmartClampName,
        UEdGraph::StaticClass(), UEdGraphSchema_K2::StaticClass());
    FBlueprintEditorUtils::AddFunctionGraph<UClass>(BP, Graph, false, Parent->GeneratedClass);
    FDOROrdinaryGraph F(BP, DORSmartClampName, Master);
    F.VoidResult = true;
    auto* Projectile = F.Entry->FindPin(TEXT("Projectile"));
    auto* MaxDown = F.Entry->FindPin(TEXT("MaxVelocityDown"));
    auto* Original = AddNode<UK2Node_CallParentFunction>(F.G, 160, 0);
    Original->SetFromFunction(Signature);
    Original->AllocateDefaultPins();
    if (!Connect(Projectile, FindPin(Original, TEXT("Projectile"))) ||
        !Connect(MaxDown, FindPin(Original, TEXT("MaxVelocityDown")))) return false;
    F.Run(Original);

    // Both the ring and the hard-coded center child reach this virtual call
    // from stock SpawnCluster before AimClusters consumes either projectile.
    F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), SelfPin(F.G, 0, 100)));
    auto* Child = F.Cast(Projectile, Parent->GeneratedClass);
    F.QuietRequire(F.IsValid(Child));
    auto* ParentDamage = F.Get(TEXT("Damage"));
    auto* ChildDamage = F.Field(Child, Parent->GeneratedClass, TEXT("Damage"));
    F.QuietRequire(F.And(F.IsValid(ParentDamage), F.IsValid(ChildDamage)));
    for (const auto& Scale : {TPair<const TCHAR*, float>(TEXT("RadialDamage"), 0.25f),
                             TPair<const TCHAR*, float>(TEXT("DamageRadius"), 0.5f)})
        F.Put(ChildDamage, Damage, Scale.Key,
            F.Math(TEXT("Multiply_FloatFloat"), F.Field(ParentDamage, Damage, Scale.Key), F.Float(Scale.Value)));
    F.Put(ChildDamage, Damage, TEXT("SelfFriendlyFireMultiplier"),
        F.Field(ParentDamage, Damage, TEXT("SelfFriendlyFireMultiplier")));
    if (!bManual)
    {
        // Each child uses the original overlap, distance curve, state change
        // and impulse. Its magnitude reads this independently scaled input.
        F.Put(Child, Parent->GeneratedClass, TEXT("ForcePush"), F.Math(TEXT("Multiply_FloatFloat"),
            F.Field(Child, Parent->GeneratedClass, TEXT("ForcePush")), F.Float(0.5f)));
        F.Put(Child, ProjectileBase, TEXT("DoOnImpact2"), nullptr, TEXT("true"));
    }
    F.Done();
    F.Compile();
    return BP->Status != BS_Error;
}

bool DORSmartClusterManualRelease(UBlueprint* BP, UClass* Master, UClass* ProjectileBase, UClass* Damage)
{
    if (!DORManualReticle::Add(BP, Master, false)) return false;
    {
        FDOROrdinaryGraph F(BP, TEXT("DOR_SuppressManualClusterContact"), Master);
        F.VoidResult = true;
        // #584 omits the shared manual leaf. Only this mother receives
        // the stock upgrade event before the launcher's spawn notification.
        auto* Manual = F.Self(DORSmartManualName);
        FindPin(Manual, TEXT("DamagePerStage"))->DefaultValue = TEXT("70");
        FindPin(Manual, TEXT("TimeBetweenStages"))->DefaultValue = TEXT("1");
        FindPin(Manual, TEXT("RadiusPerStage"))->DefaultValue = TEXT("65");
        F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), SelfPin(F.G, 0, 100)));
        auto* LiveDamage = F.Get(TEXT("Damage"));
        F.QuietRequire(F.IsValid(LiveDamage));
        // Native sticking can apply direct damage before OnImpacted.
        // Keep the separate native fear path and stick snapshot.
        F.Put(LiveDamage, Damage, TEXT("Damage"), nullptr, TEXT("0"));
        F.Done();
        F.Compile();
    }
    if (!DOR578Event(BP, ProjectileBase, TEXT("OnInitialized"), TEXT("DOR_SuppressManualClusterContact"))) return false;
    {
        FDOROrdinaryGraph F(BP, TEXT("DOR_ReleaseManualCluster"), Master);
        F.VoidResult = true;
        auto* Hit = F.Input(TEXT("Hit"), MakeStructPinType(TBaseStructure<FHitResult>::Get()));
        auto* Self = SelfPin(F.G, 0, 100);
        F.Self(DORManualReticle::Reset);
        F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Self));
        F.QuietRequire(F.And(F.Get(TEXT("IsManualDetonationType")), F.Not(F.Get(TEXT("HasExploded")))));
        auto* BreakHit = F.Call(UGameplayStatics::StaticClass(), TEXT("BreakHitResult"));
        if (!Connect(Hit, FindPin(BreakHit, TEXT("Hit")))) return false;
        // A real stick exits the native impact handler before OnImpacted.
        // A blocking event here is the terminal contact of a tapped shot.
        auto* Blocking = FindPin(BreakHit, TEXT("bBlockingHit"));
        auto* Stored = F.Break(F.Get(TEXT("StuckImpact")), FindObject<UScriptStruct>(nullptr, TEXT("/Script/FSD.ProjectileImpact")));
        auto* Pick = F.Call(UKismetMathLibrary::StaticClass(), TEXT("SelectVector"));
        if (!Connect(Blocking, FindPin(Pick, TEXT("bPickA"))) ||
            !Connect(FindPin(BreakHit, TEXT("ImpactNormal")), FindPin(Pick, TEXT("A"))) ||
            !Connect(FindPin(Stored, TEXT("Normal")), FindPin(Pick, TEXT("B")))) return false;
        auto* Unit = F.Call(UKismetMathLibrary::StaticClass(), TEXT("Normal"));
        Connect(Pick->GetReturnValuePin(), FindPin(Unit, TEXT("A")));
        auto* Normal = F.Cache(TEXT("SurfaceNormal"), Unit->GetReturnValuePin());
        auto* HasSurface = F.Cache(TEXT("Surface"), F.Math(TEXT("Greater_FloatFloat"),
            F.Math(TEXT("Dot_VectorVector"), Normal, Normal), F.Float(.5f)));
        auto* LiveDamage = F.Get(TEXT("Damage"));
        F.QuietRequire(F.IsValid(LiveDamage));
        auto* Bonus = F.Get(TEXT("ManualDetonationDamageBonus"));
        F.QuietRequire(F.Math(TEXT("Greater_FloatFloat"), Bonus, F.Float(0.f)));
        F.Set(TEXT("HasExploded"), nullptr, TEXT("true"));
        auto* Original = F.Cache(TEXT("PreStageRadial"), F.Field(LiveDamage, Damage, TEXT("RadialDamage")));
        F.Self(DORSmartStageName);
        auto* Delta = F.Math(TEXT("Subtract_FloatFloat"), F.Field(LiveDamage, Damage, TEXT("RadialDamage")), Original);
        auto* Round = F.Call(UKismetMathLibrary::StaticClass(), TEXT("Round"));
        if (!Connect(F.Math(TEXT("Divide_FloatFloat"), Delta, Bonus), FindPin(Round, TEXT("A")))) return false;
        auto* Clamp = F.Call(UKismetMathLibrary::StaticClass(), TEXT("Clamp"));
        if (!Connect(Round->GetReturnValuePin(), FindPin(Clamp, TEXT("Value")))) return false;
        FindPin(Clamp, TEXT("Min"))->DefaultValue = TEXT("0");
        FindPin(Clamp, TEXT("Max"))->DefaultValue = TEXT("2");
        // Stock air splitting adds one center child. Impact mode omits it.
        F.Set(TEXT("ClusterCount"), F.Math(TEXT("Add_IntInt"), F.Int(3),
            F.Math(TEXT("Multiply_IntInt"), F.Int(2), Clamp->GetReturnValuePin())));
        auto* Direction = F.Cache(TEXT("ReleaseDirection"), F.Read(AActor::StaticClass(), TEXT("GetVelocity"), Self));
        auto* Surface = F.Branch(HasSurface);
        F.Set(TEXT("ClusterCount"), F.Math(TEXT("Add_IntInt"), F.Get(TEXT("ClusterCount")), F.Int(1)));
        // SpawnCluster reflects the incident vector, blends with the normal
        // and offsets 20 cm. Feed the inward axis even on a moving host.
        F.Set(F.Variable(Direction), F.Math(TEXT("Multiply_VectorFloat"), Normal, F.Float(-1.f)));
        F.Merge(Surface->GetElsePin());
        auto* SpeedSquared = F.Call(UKismetMathLibrary::StaticClass(), TEXT("VSizeSquared"));
        if (!Connect(Direction, FindPin(SpeedSquared, TEXT("A")))) return false;
        auto* Stopped = F.Branch(F.And(F.Not(HasSurface),
            F.Math(TEXT("LessEqual_FloatFloat"), SpeedSquared->GetReturnValuePin(), F.Float(1.f))));
        F.Set(F.Variable(Direction), F.Read(AActor::StaticClass(), TEXT("GetActorForwardVector"), Self));
        F.Merge(Stopped->GetElsePin());
        auto* DisableCollision = F.Call(AActor::StaticClass(), TEXT("SetActorEnableCollision"));
        if (!Connect(Self, FindPin(DisableCollision, UEdGraphSchema_K2::PN_Self))) return false;
        FindPin(DisableCollision, TEXT("bNewActorEnableCollision"))->DefaultValue = TEXT("false");
        auto* Spawn = F.Self(DORSmartSpawnName);
        if (!Connect(Direction, FindPin(Spawn, TEXT("InDirection")))) return false;
        if (!Connect(HasSurface, FindPin(Spawn, TEXT("IsImpact"))) ||
            !Connect(Normal, FindPin(Spawn, TEXT("ImpactNormal")))) return false;
        // Use the stock air-split retirement delay so the split FX can send
        // before this projectile is removed.
        auto* Retire = F.Call(AActor::StaticClass(), TEXT("SetLifeSpan"));
        if (!Connect(Self, FindPin(Retire, UEdGraphSchema_K2::PN_Self))) return false;
        FindPin(Retire, TEXT("InLifespan"))->DefaultValue = TEXT("0.1");
        F.Done();
        F.Compile();
    }
    auto* G = FBlueprintEditorUtils::FindEventGraph(BP);
    auto* Event = AddNode<UK2Node_Event>(G, 0, 0);
    Event->EventReference.SetExternalMember(TEXT("OnImpacted"), ProjectileBase);
    Event->bOverrideFunction = true;
    Event->AllocateDefaultPins();
    auto* Release = AddSelfCall(G, TEXT("DOR_ReleaseManualCluster"), 320, 0);
    return Connect(FindPin(Event, UEdGraphSchema_K2::PN_Then), Release->GetExecPin()) &&
        Connect(FindPin(Event, TEXT("HitResult")), FindPin(Release, TEXT("Hit")));
}

#include "DORSmartClusterVariants.inl"
#include "DORSmartClusterSupercell.inl"
#include "DORSmartClusterFatBoy.inl"

bool BuildDORSmartClusterProjectiles(UBlueprint* Master, const TArray<TSharedPtr<FJsonObject>>& Pairs,
                                     UBlueprint* FieldParent)
{
    const auto* RJ = Pairs.FindByPredicate([](const TSharedPtr<FJsonObject>& Row){ return Row->HasField(TEXT("smartClusterRJ")); });
    const auto* Manual = Pairs.FindByPredicate([](const TSharedPtr<FJsonObject>& Row){ return Row->HasField(TEXT("smartClusterManual")); });
    const auto* Hyper = Pairs.FindByPredicate([](const TSharedPtr<FJsonObject>& Row){ return Row->HasField(TEXT("smartClusterHyper")); });
    const auto* Supercell = Pairs.FindByPredicate([](const TSharedPtr<FJsonObject>& Row){ return Row->HasField(TEXT("smartClusterSupercell")); });
    const auto* FatBoy = Pairs.FindByPredicate([](const TSharedPtr<FJsonObject>& Row){ return Row->HasField(TEXT("smartClusterFatBoy")); });
    if (!RJ && !Manual && !Hyper && !Supercell && !FatBoy) return true;
    auto* Projectile = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.Projectile"));
    auto* ProjectileBase = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.ProjectileBase"));
    auto* Damage = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.DamageComponent"));
    if (!Projectile || !ProjectileBase || !Damage || !Projectile->IsChildOf(ProjectileBase)) return false;
    auto* Parent = (RJ || Manual) ? DORSmartClusterParent(Master->GeneratedClass, Projectile, ProjectileBase,
        Damage, Manual != nullptr, false) : nullptr;
    if ((RJ || Manual) && !Parent) return false;
    for (const bool bManual : {false, true})
    {
        const auto* Row = bManual ? Manual : RJ;
        if (!Row) continue;
        const int32 Index = bManual ? 584 : 583;
        const TCHAR* PairId = bManual ? TEXT("faf015ad0a9229da") : TEXT("9f2c87b6063179b9");
        const TCHAR* Contract = bManual ? TEXT("smartClusterManual") : TEXT("smartClusterRJ");
        const FString LeafName = FString::Printf(TEXT("UPG_DOR%d_Projectile"), Index);
        const FString LeafPackage = FString(RuntimeRoot) / TEXT("AdaptedLeaves/GrenadeLauncher") / LeafName;
        if ((*Row)->GetIntegerField(TEXT("testIndex")) != Index ||
            (*Row)->GetStringField(TEXT("pairId")) != PairId ||
            (*Row)->GetObjectField(Contract)->GetStringField(TEXT("leafObjectPath")) != LeafPackage + TEXT(".") + LeafName)
            return false;
        const FString Name = bManual ? TEXT("PRJ_DOR584_SmartClusterManual") : TEXT("PRJ_DOR583_SmartClusterRJ");
        auto* BP = CreateObjectBlueprint(FString(RuntimeRoot) / TEXT("AdaptedProjectiles/GrenadeLauncher") / Name,
            Name, Parent->GeneratedClass);
        if (!BP) return false;
        if (auto* UCS = FindFunctionGraph(BP, TEXT("UserConstructionScript")))
            FBlueprintEditorUtils::RemoveGraph(BP, UCS, EGraphRemoveFlags::MarkTransient);
        if (!DORSmartClusterClampOverride(BP, Parent, Master->GeneratedClass, ProjectileBase, Damage, bManual) ||
            (bManual && !DORSmartClusterManualRelease(BP, Master->GeneratedClass, ProjectileBase, Damage)) ||
            !SaveBlueprint(BP) || !DORBuildPGLProjectileSwitch(*LeafPackage, BP->GeneratedClass)) return false;
    }
    if (FatBoy && ((*FatBoy)->GetIntegerField(TEXT("testIndex")) != 587 ||
        (*FatBoy)->GetStringField(TEXT("pairId")) != TEXT("8caa1adbc1baf59c") ||
        (*FatBoy)->GetObjectField(TEXT("smartClusterFatBoy"))->GetStringField(TEXT("leafObjectPath")) !=
            TEXT("/Game/DualOverclockReward/AdaptedLeaves/GrenadeLauncher/UPG_DOR587_Projectile.UPG_DOR587_Projectile") ||
        !DORSmartFatBoy::Build(Master->GeneratedClass, Projectile, ProjectileBase, Damage))) return false;
    if (!Hyper && !Supercell) return true;
    auto* VariantParent = DORSmartClusterParent(Master->GeneratedClass, Projectile, ProjectileBase,
        Damage, false, true, Supercell != nullptr);
    return VariantParent &&
        (!Hyper || BuildDOR585SmartHyper(*Hyper, VariantParent, Master->GeneratedClass, Projectile, ProjectileBase, Damage)) &&
        (!Supercell || BuildDOR586SmartSupercell(*Supercell, VariantParent, Master->GeneratedClass, Projectile, Damage, FieldParent));
}
