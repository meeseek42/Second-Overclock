bool DORSmartPrepareEarlySplit(UBlueprint* BP, UClass* Master)
{
    {
        FDOROrdinaryGraph F(BP, TEXT("DOR_CaptureEarlyCluster"), Master);
        F.VoidResult = true;
        auto* Self = SelfPin(F.G, 0, 100);
        F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Self));
        F.QuietRequire(F.Not(F.Get(TEXT("EarlyClusterConsumed"))));
        auto* Active = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("K2_IsTimerActiveHandle"));
        if (!Connect(F.Get(TEXT("ClusterHandle")), FindPin(Active, TEXT("Handle")))) return false;
        auto* Proximity = F.And(F.Get(TEXT("IsSmartClusterType")), F.Get(TEXT("IsProximityType")));
        F.QuietRequire(F.Or(Active->GetReturnValuePin(), Proximity));
        // 586's stock parent dispatches through its own spawner on
        // impact only. Leave timer-driven air splits untouched.
        if (BP->GetName() == TEXT("PRJ_DOR586_SmartClusterSupercell"))
            F.Set(TEXT("IsSupercellPayloadType"), nullptr, TEXT("true"));
        F.Set(TEXT("EarlyClusterPending"), nullptr, TEXT("true"));
        F.Set(TEXT("EarlyClusterConsumed"), nullptr, TEXT("true"));
        auto* Clear = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("K2_ClearAndInvalidateTimerHandle"));
        if (!Connect(F.Get(TEXT("ClusterHandle")), FindPin(Clear, TEXT("Handle")))) return false;
        F.Done();
        F.Compile();
    }
    {
        FDOROrdinaryGraph F(BP, TEXT("DOR_SpawnEarlyCluster"), Master);
        F.VoidResult = true;
        F.QuietRequire(F.Get(TEXT("EarlyClusterPending")));
        F.Set(TEXT("EarlyClusterPending"), nullptr, TEXT("false"));
        auto* Spawn = F.Self(DORSmartSpawnName);
        FindPin(Spawn, TEXT("IsImpact"))->DefaultValue = TEXT("true");
        if (!Connect(F.Get(TEXT("HitDirection")), FindPin(Spawn, TEXT("InDirection"))) ||
            !Connect(F.Get(TEXT("HitNormal")), FindPin(Spawn, TEXT("ImpactNormal")))) return false;
        F.Done();
        F.Compile();
    }
    return BP->Status != BS_Error;
}

bool DORSmartEarlyImpact(UBlueprint* BP, UBlueprint* Parent)
{
    auto* Stock = Parent->GeneratedClass->FindFunctionByName(TEXT("OnImpacted"));
    if (!Stock || Stock->GetOuter() != Parent->GeneratedClass) return false;
    auto* Graph = FBlueprintEditorUtils::FindEventGraph(BP);
    auto* Event = AddNode<UK2Node_Event>(Graph, 0, 0);
    Event->EventReference.SetExternalMember(TEXT("OnImpacted"), Parent->GeneratedClass);
    Event->bOverrideFunction = true;
    Event->AllocateDefaultPins();
    auto* Capture = AddSelfCall(Graph, TEXT("DOR_CaptureEarlyCluster"), 320, 0);
    auto* Original = AddNode<UK2Node_CallParentFunction>(Graph, 640, 0);
    Original->SetFromFunction(Stock);
    Original->AllocateDefaultPins();
    auto* Spawn = AddSelfCall(Graph, TEXT("DOR_SpawnEarlyCluster"), 960, 0);
    return Connect(FindPin(Event, UEdGraphSchema_K2::PN_Then), Capture->GetExecPin()) &&
        Connect(Capture->GetThenPin(), Original->GetExecPin()) &&
        Connect(FindPin(Event, TEXT("PredictedImpact")), FindPin(Original, TEXT("PredictedImpact"))) &&
        Connect(FindPin(Event, TEXT("HitResult")), FindPin(Original, TEXT("HitResult"))) &&
        Connect(Original->GetThenPin(), Spawn->GetExecPin());
}

bool DORSmartConfigureHyper(UBlueprint* BP, UBlueprint* Parent, UClass* Master,
                            UClass* Projectile, UClass* ProjectileBase, UClass* Damage)
{
    auto* MovementType = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.FSDProjectileMovementComponent"));
    auto* Bonus = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.DamageBonusBase"));
    auto* Conversion = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.DamageConversionBonus"));
    auto* DamageClass = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.DamageClass"));
    if (!MovementType || !Bonus || !Conversion || !DamageClass || !Conversion->IsChildOf(Bonus)) return false;
    FDOROrdinaryGraph F(BP, TEXT("DOR_ConfigureHyperClusterChild"), Master);
    F.VoidResult = true;
    auto* Child = F.Cast(F.Input(TEXT("Projectile"), MakeObjectPinType(Projectile)), Parent->GeneratedClass);
    F.QuietRequire(F.IsValid(Child));
    F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Child));
    auto* ParentDamage = F.Get(TEXT("Damage"));
    auto* ChildDamage = F.Field(Child, Parent->GeneratedClass, TEXT("Damage"));
    auto* Movement = F.Component(Child, MovementType);
    F.QuietRequire(F.And(F.IsValid(ParentDamage), F.And(F.IsValid(ChildDamage), F.IsValid(Movement))));

    auto* Existing = F.Field(ParentDamage, Damage, TEXT("DamageBonuses"));
    auto* Source = F.Cache(TEXT("HyperConversion"), nullptr, TEXT(""), MakeObjectPinType(Conversion));
    auto* Loop = F.Each(Existing);
    auto* Candidate = F.Cast(FindPin(Loop, TEXT("Array Element")), Conversion);
    auto* Have = F.Branch(F.IsValid(Candidate));
    auto* SourceClass = F.Field(Candidate, Conversion, TEXT("DamageClass"));
    auto* Exact = F.Branch(F.Eq(F.Path(SourceClass),
        F.Str(TEXT("/Game/GameElements/Damage/DMG_Disintegrate.DMG_Disintegrate")), TEXT("EqualEqual_StrStr")));
    F.Set(F.Variable(Source), Candidate);
    F.Merge(Exact->GetElsePin());
    F.Merge(Have->GetElsePin());
    F.Tail = FindPin(Loop, TEXT("Completed"));
    F.QuietRequire(F.IsValid(Source));
    auto* Add = F.Call(Bonus, TEXT("AddDamageBonusToComponent"));
    FindPin(Add, TEXT("damageBonusClass"))->DefaultObject = Conversion;
    if (!Connect(ChildDamage, FindPin(Add, TEXT("DamageComponent")))) return false;
    auto* New = F.Cast(Add->GetReturnValuePin(), Conversion);
    F.QuietRequire(F.IsValid(New));
    for (FName Field : {FName(TEXT("DamageClass")), FName(TEXT("ConversionPercentage")), FName(TEXT("DamageIsAdded"))})
        F.Put(New, Conversion, Field, F.Field(Source, Conversion, Field));
    F.Put(New, Bonus, TEXT("UseBaseDamage"), F.Field(Source, Bonus, TEXT("UseBaseDamage")));
    F.Set(F.Variable(Source), nullptr);

    for (const auto& Scale : {TPair<const TCHAR*, float>(TEXT("Damage"), 0.3f),
                             TPair<const TCHAR*, float>(TEXT("RadialDamage"), 0.25f),
                             TPair<const TCHAR*, float>(TEXT("DamageRadius"), 0.5f)})
        F.Put(ChildDamage, Damage, Scale.Key,
            F.Math(TEXT("Multiply_FloatFloat"), F.Field(ParentDamage, Damage, Scale.Key), F.Float(Scale.Value)));
    for (FName Field : {FName(TEXT("SelfFriendlyFireMultiplier")), FName(TEXT("ArmorPenetration")),
                        FName(TEXT("armorDamageMultiplier")), FName(TEXT("ArmorDamageType")),
                        FName(TEXT("ShattersArmor")), FName(TEXT("WeakpointDamageMultiplier"))})
        F.Put(ChildDamage, Damage, Field, F.Field(ParentDamage, Damage, Field));

    // Native Hyper already sets velocity, initial and cap to 6300 before this callback.
    // This is the original Blueprint event used by Bonus_HyperImpact. It
    // selects both the native Hyper impact branch and the existing trail.
    auto* Hyper = F.Call(ProjectileBase, TEXT("DoOnSpawn"));
    if (!Connect(Child, FindPin(Hyper, UEdGraphSchema_K2::PN_Self))) return false;
    F.Done();
    F.Compile();
    return BP->Status != BS_Error;
}

bool DORSmartVariantClamp(UBlueprint* BP, UBlueprint* Parent, UClass* Master, FName ConfigureName)
{
    auto* Signature = Parent->GeneratedClass->FindFunctionByName(DORSmartClampName);
    if (!Signature) return false;
    auto* Graph = FBlueprintEditorUtils::CreateNewGraph(BP, DORSmartClampName,
        UEdGraph::StaticClass(), UEdGraphSchema_K2::StaticClass());
    FBlueprintEditorUtils::AddFunctionGraph<UClass>(BP, Graph, false, Parent->GeneratedClass);
    FDOROrdinaryGraph F(BP, DORSmartClampName, Master);
    F.VoidResult = true;
    auto* Projectile = F.Entry->FindPin(TEXT("Projectile"));
    auto* Configure = F.Self(ConfigureName);
    auto* Original = AddNode<UK2Node_CallParentFunction>(F.G, 480, 0);
    Original->SetFromFunction(Signature);
    Original->AllocateDefaultPins();
    if (!Connect(Projectile, FindPin(Configure, TEXT("Projectile"))) ||
        !Connect(Projectile, FindPin(Original, TEXT("Projectile"))) ||
        !Connect(F.Entry->FindPin(TEXT("MaxVelocityDown")), FindPin(Original, TEXT("MaxVelocityDown")))) return false;
    F.Run(Original);
    F.Done();
    F.Compile();
    return BP->Status != BS_Error;
}

bool BuildDOR585SmartHyper(const TSharedPtr<FJsonObject>& Row, UBlueprint* Parent, UClass* Master,
                          UClass* Projectile, UClass* ProjectileBase, UClass* Damage)
{
    const FString Leaf = FString(RuntimeRoot) / TEXT("AdaptedLeaves/GrenadeLauncher/UPG_DOR585_Projectile");
    if (Row->GetIntegerField(TEXT("testIndex")) != 585 || Row->GetStringField(TEXT("pairId")) != TEXT("981194b39b2cec03") ||
        Row->GetObjectField(TEXT("smartClusterHyper"))->GetStringField(TEXT("leafObjectPath")) !=
            Leaf + TEXT(".UPG_DOR585_Projectile")) return false;
    const FString Name = TEXT("PRJ_DOR585_SmartClusterHyper");
    auto* BP = CreateObjectBlueprint(FString(RuntimeRoot) / TEXT("AdaptedProjectiles/GrenadeLauncher") / Name,
        Name, Parent->GeneratedClass);
    if (!BP) return false;
    if (auto* UCS = FindFunctionGraph(BP, TEXT("UserConstructionScript")))
        FBlueprintEditorUtils::RemoveGraph(BP, UCS, EGraphRemoveFlags::MarkTransient);
    AddTypedVariable(BP, TEXT("EarlyClusterPending"), MakeBoolPinType());
    AddTypedVariable(BP, TEXT("EarlyClusterConsumed"), MakeBoolPinType());
    AddTypedVariable(BP, TEXT("DOR585DamageApplied"), MakeBoolPinType());
    FKismetEditorUtilities::CompileBlueprint(BP);
    {
        // Both split paths read these live, upgrade-adjusted mother values.
        FDOROrdinaryGraph F(BP, TEXT("DOR_DoubleHyperDamage"), Master);
        F.VoidResult = true;
        F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), SelfPin(F.G, 0, 100)));
        F.QuietRequire(F.Not(F.Get(TEXT("DOR585DamageApplied"))));
        auto* Live = F.Get(TEXT("Damage"));
        F.QuietRequire(F.IsValid(Live));
        F.Set(TEXT("DOR585DamageApplied"), nullptr, TEXT("true"));
        for (const auto* Key : {TEXT("Damage"), TEXT("RadialDamage")})
            F.Put(Live, Damage, Key, F.Math(TEXT("Multiply_FloatFloat"), F.Field(Live, Damage, Key), F.Float(2.f)));
        F.Done();
        F.Compile();
    }
    if (!DOR578Event(BP, ProjectileBase, TEXT("OnInitialized"), TEXT("DOR_DoubleHyperDamage"))) return false;
    return DORSmartConfigureHyper(BP, Parent, Master, Projectile, ProjectileBase, Damage) &&
        DORSmartVariantClamp(BP, Parent, Master, TEXT("DOR_ConfigureHyperClusterChild")) &&
        DORSmartPrepareEarlySplit(BP, Master) &&
        DORSmartEarlyImpact(BP, Parent) && SaveBlueprint(BP) && DORBuildPGLProjectileSwitch(*Leaf, BP->GeneratedClass);
}
