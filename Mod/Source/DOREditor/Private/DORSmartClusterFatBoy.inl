namespace DORSmartFatBoy
{
const TCHAR* ComponentFolder = TEXT("/Game/DualOverclockReward/AdaptedComponents/GrenadeLauncher/");

bool SetRange(UObject* Object, FName Name, float Min, float Max)
{
    auto* Range = FindFProperty<FStructProperty>(Object->GetClass(), Name);
    if (!Range || Range->Struct->GetFName() != TEXT("RandRange")) return false;
    auto* MinProperty = FindFProperty<FFloatProperty>(Range->Struct, TEXT("Min"));
    auto* MaxProperty = FindFProperty<FFloatProperty>(Range->Struct, TEXT("Max"));
    if (!MinProperty || !MaxProperty) return false;
    auto* Value = Range->ContainerPtrToValuePtr<void>(Object);
    MinProperty->SetPropertyValue_InContainer(Value, Min);
    MaxProperty->SetPropertyValue_InContainer(Value, Max);
    return true;
}

UBlueprint* BuildDose(bool bFriendly)
{
    auto* Status = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.StatusEffect"));
    auto* Dot = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.DotStatusEffectItem"));
    auto* Radiation = LoadObject<UObject>(nullptr, TEXT("/Game/GameElements/Damage/DMG_Radiation.DMG_Radiation"));
    auto* Radiated = LoadObject<UObject>(nullptr, TEXT("/Game/GameElements/PawnAffliction/PAF_Radiated.PAF_Radiated"));
    if (!Status || !Dot || !Radiation || !Radiated) return nullptr;

    // Sibling classes keep the two miniature banks distinct from stock cloud
    // effects. The unoverridden native ShouldInstantiate returns false.
    const FString Name = bFriendly ? TEXT("STE_DOR587_MiniNuke_Friendly") : TEXT("STE_DOR587_MiniNuke_Enemy");
    auto* Blueprint = CreateObjectBlueprint(FString(ComponentFolder) + Name, Name, Status);
    if (!Blueprint || !Blueprint->GeneratedClass || Blueprint->Status == BS_Error) return nullptr;
    auto* Defaults = Blueprint->GeneratedClass->GetDefaultObject();
    auto* ClassProperty = FindFProperty<FObjectProperty>(Status, TEXT("DamageClass"));
    auto* AfflictionProperty = FindFProperty<FObjectProperty>(Status, TEXT("PawnAffliction"));
    auto* CanStack = FindFProperty<FBoolProperty>(Status, TEXT("CanStack"));
    auto* MaxStack = FindFProperty<FIntProperty>(Status, TEXT("MaxStack"));
    auto* TargetQuery = FindFProperty<FStructProperty>(Status, TEXT("GameplayTagQuery"));
    auto* Effects = FindFProperty<FArrayProperty>(Status, TEXT("StatusEffects"));
    auto* EffectProperty = Effects ? CastField<FObjectProperty>(Effects->Inner) : nullptr;
    if (!ClassProperty || !Radiation->IsA(ClassProperty->PropertyClass) ||
        !AfflictionProperty || !Radiated->IsA(AfflictionProperty->PropertyClass) ||
        !CanStack || !MaxStack || !TargetQuery || TargetQuery->Struct != FGameplayTagQuery::StaticStruct() ||
        !EffectProperty || !Dot->IsChildOf(EffectProperty->PropertyClass)) return nullptr;

    const FGameplayTag Friendly = FGameplayTag::RequestGameplayTag(TEXT("Attitude.Friendly"), false);
    const FGameplayTag Dwarf = FGameplayTag::RequestGameplayTag(TEXT("Creatures.Humanoids.Dwarves"), false);
    if (!Friendly.IsValid() || !Dwarf.IsValid()) return nullptr;
    FGameplayTagQueryExpression Query;
    if (bFriendly) Query.AnyTagsMatch();
    else Query.NoTagsMatch();
    Query.AddTag(Friendly).AddTag(Dwarf);
    TargetQuery->ContainerPtrToValuePtr<FGameplayTagQuery>(Defaults)->Build(Query);

    const float Dose = bFriendly ? 1.8f : 7.5f;
    auto* Item = NewObject<UObject>(Defaults, Dot, TEXT("MiniatureRadiationDose"), RF_Transactional);
    if (!Item || !SetRange(Item, TEXT("DamageAmount"), Dose, Dose) ||
        !SetRange(Defaults, TEXT("ApplyEffectsInterval"), bFriendly ? 0.5f : 0.75f, bFriendly ? 1.f : 1.25f))
        return nullptr;
    ClassProperty->SetObjectPropertyValue_InContainer(Defaults, Radiation);
    AfflictionProperty->SetObjectPropertyValue_InContainer(Defaults, Radiated);
    CanStack->SetPropertyValue_InContainer(Defaults, true);
    MaxStack->SetPropertyValue_InContainer(Defaults, -1);
    FScriptArrayHelper Items(Effects, Effects->ContainerPtrToValuePtr<void>(Defaults));
    Items.Resize(1);
    EffectProperty->SetObjectPropertyValue(Items.GetRawPtr(0), Item);
    return SaveAsset(Blueprint->GetOutermost(), Blueprint) ? Blueprint : nullptr;
}

bool BuildLiveBlast(UBlueprint* Mother, UClass* Master, UClass* StockProjectile, UClass* Damage)
{
    FDOROrdinaryGraph F(Mother, TEXT("DOR_ConfigureFatBoyClusterChild"), Master);
    F.VoidResult = true;
    auto* Child = F.Cast(F.Input(TEXT("Projectile"), MakeObjectPinType(StockProjectile->GetSuperClass())), StockProjectile);
    F.QuietRequire(F.IsValid(Child));
    F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Child));
    auto* ParentDamage = F.Get(TEXT("Damage"));
    auto* ChildDamage = F.Field(Child, StockProjectile, TEXT("Damage"));
    F.QuietRequire(F.And(F.IsValid(ParentDamage), F.IsValid(ChildDamage)));
    F.Put(ChildDamage, Damage, TEXT("RadialDamage"),
        F.Math(TEXT("Multiply_FloatFloat"), F.Field(ParentDamage, Damage, TEXT("RadialDamage")), F.Float(0.3f)));
    F.Put(ChildDamage, Damage, TEXT("DamageRadius"),
        F.Math(TEXT("Multiply_FloatFloat"), F.Field(ParentDamage, Damage, TEXT("DamageRadius")), F.Float(0.5f)));
    F.Put(ChildDamage, Damage, TEXT("MaxDamageRadius"),
        F.Math(TEXT("Multiply_FloatFloat"), F.Field(ParentDamage, Damage, TEXT("MaxDamageRadius")), F.Float(0.5f)));
    F.Put(ChildDamage, Damage, TEXT("SelfFriendlyFireMultiplier"), F.Field(ParentDamage, Damage, TEXT("SelfFriendlyFireMultiplier")));
    F.Done();
    F.Compile();
    return Mother->Status != BS_Error;
}

UBlueprint* BuildAimSignature(UClass* Master, UClass* Projectile)
{
    auto* Signature = CreateObjectBlueprint(TEXT("/Game/DORSmartFatBoyCompileOnly/AimSignature"),
        TEXT("AimSignature"), UActorComponent::StaticClass());
    if (!Signature) return nullptr;
    FDOROrdinaryGraph F(Signature, TEXT("AimClusters"), Master);
    F.VoidResult = true;
    F.Input(TEXT("Clusters"), MakeObjectPinType(Projectile, true));
    F.Done();
    F.Compile();
    // F.Compile publishes the skeleton. Validate the actual generated UFunction
    // after the normal full compile, as for the other cluster parents.
    if (!SaveBlueprint(Signature)) return nullptr;
    auto* Function = Signature->GeneratedClass->FindFunctionByName(TEXT("AimClusters"));
    return Function && Function->GetOuter() == Signature->GeneratedClass &&
        !Function->HasAnyFunctionFlags(FUNC_Final | FUNC_Static | FUNC_Native) ? Signature : nullptr;
}

bool BuildSplit(UBlueprint* Mother, UBlueprint* Stock, UClass* Master, UClass* Projectile, UClass* Child, UClass* AimSignature)
{
    auto* RangeLibrary = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.RandRangeFunctionLibrary"));
    if (!RangeLibrary || !RangeLibrary->FindFunctionByName(TEXT("GetFloatValue"))) return false;
    auto* Graph = FBlueprintEditorUtils::CreateNewGraph(Mother, DORSmartSpawnName,
        UEdGraph::StaticClass(), UEdGraphSchema_K2::StaticClass());
    FBlueprintEditorUtils::AddFunctionGraph<UClass>(Mother, Graph, false, Stock->GeneratedClass);
    FDOROrdinaryGraph F(Mother, DORSmartSpawnName, Master);
    F.VoidResult = true;
    auto* Self = SelfPin(F.G, 0, 100);
    F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Self));
    auto* Impact = F.Entry->FindPin(TEXT("IsImpact"));
    auto* Incoming = F.Entry->FindPin(TEXT("InDirection"));
    auto* ImpactNormal = F.Entry->FindPin(TEXT("ImpactNormal"));
    auto* Math = UKismetMathLibrary::StaticClass();

    auto* Normalize = F.Call(Math, TEXT("Normal"));
    auto* Reflect = F.Call(Math, TEXT("GetReflectionVector"));
    auto* Blend = F.Call(Math, TEXT("WeightedMovingAverage_FVector"));
    auto* Choose = F.Call(Math, TEXT("SelectVector"));
    if (!Connect(Incoming, FindPin(Normalize, TEXT("A"))) ||
        !Connect(Normalize->GetReturnValuePin(), FindPin(Reflect, TEXT("Direction"))) ||
        !Connect(ImpactNormal, FindPin(Reflect, TEXT("SurfaceNormal"))) ||
        !Connect(Reflect->GetReturnValuePin(), FindPin(Blend, TEXT("CurrentSample"))) ||
        !Connect(ImpactNormal, FindPin(Blend, TEXT("PreviousSample"))) ||
        !Connect(F.Get(TEXT("ClusterImpactReflectionRatio")), FindPin(Blend, TEXT("Weight"))) ||
        !Connect(Blend->GetReturnValuePin(), FindPin(Choose, TEXT("A"))) ||
        !Connect(Incoming, FindPin(Choose, TEXT("B"))) ||
        !Connect(Impact, FindPin(Choose, TEXT("bPickA")))) return false;
    auto* Direction = F.Cache(TEXT("Direction"), Choose->GetReturnValuePin());
    auto* Unit = F.Call(Math, TEXT("Normal"));
    if (!Connect(Direction, FindPin(Unit, TEXT("A")))) return false;
    auto* Offset = F.Math(TEXT("Multiply_VectorFloat"), Unit->GetReturnValuePin(), F.Float(20.f));
    auto* Origin = F.Cache(TEXT("Origin"), F.Math(TEXT("Add_VectorVector"), Offset,
        F.Read(AActor::StaticClass(), TEXT("K2_GetActorLocation"), Self)));
    auto* Random = F.Call(Math, TEXT("RandomFloatInRange"));
    FindPin(Random, TEXT("Min"))->DefaultValue = TEXT("-180");
    FindPin(Random, TEXT("Max"))->DefaultValue = TEXT("180");
    auto* StartAngle = F.Cache(TEXT("Azimuth"), Random->GetReturnValuePin());
    auto* Count = F.Get(TEXT("ClusterCount"));
    auto* RingCount = F.Call(Math, TEXT("Conv_IntToFloat"));
    if (!Connect(Count, FindPin(RingCount, TEXT("InInt")))) return false;
    auto* Step = F.Cache(TEXT("AngleStep"), F.Math(TEXT("Divide_FloatFloat"), F.Float(360.f), RingCount->GetReturnValuePin()));
    auto* Facing = F.Call(Math, TEXT("MakeRotFromX"));
    if (!Connect(Direction, FindPin(Facing, TEXT("X")))) return false;
    auto* AxisRotation = F.Cache(TEXT("AxisRotation"), Facing->GetReturnValuePin());
    auto* Children = F.Get(TEXT("MiniSpawnedChildren"));
    F.Array(TEXT("Array_Clear"), Children);

    auto Spawn = [&](UEdGraphPin* Rotation)
    {
        auto* MakeChild = F.Call(Projectile, TEXT("SpawnProjectileFromSelf"));
        FindPin(MakeChild, TEXT("ProjectileClass"))->DefaultObject = Child;
        if (!Connect(Self, FindPin(MakeChild, UEdGraphSchema_K2::PN_Self)) ||
            !Connect(Origin, FindPin(MakeChild, TEXT("Origin"))) ||
            !Connect(Rotation, FindPin(MakeChild, TEXT("velocityDirection")))) return false;
        auto* LiveChild = F.Cast(MakeChild->GetReturnValuePin(), Child);
        auto* Spawned = F.Branch(F.IsValid(LiveChild));
        auto* Configure = F.Self(TEXT("DOR_ConfigureFatBoyClusterChild"));
        auto* Clamp = F.Self(DORSmartClampName);
        if (!Connect(LiveChild, FindPin(Configure, TEXT("Projectile"))) ||
            !Connect(LiveChild, FindPin(Clamp, TEXT("Projectile"))) ||
            !Connect(F.Get(TEXT("ClusterMaxStartingVelocityDown")), FindPin(Clamp, TEXT("MaxVelocityDown")))) return false;
        F.Append(Children, LiveChild);
        F.Merge(Spawned->GetElsePin());
        return true;
    };

    auto* Ring = AddNode<UK2Node_MacroInstance>(F.G, ++F.Serial * 160, 0);
    Ring->SetMacroGraph(FindStandardMacroGraph(TEXT("ForLoop")));
    Ring->AllocateDefaultPins();
    if (!Connect(F.Tail, FindPin(Ring, TEXT("execute"))) ||
        !Connect(F.Int(0), FindPin(Ring, TEXT("FirstIndex"))) ||
        !Connect(F.Math(TEXT("Subtract_IntInt"), Count, F.Int(1)), FindPin(Ring, TEXT("LastIndex")))) return false;
    F.Tail = FindPin(Ring, TEXT("LoopBody"));
    auto* RingIndex = F.Call(Math, TEXT("Conv_IntToFloat"));
    auto* Spread = F.Call(RangeLibrary, TEXT("GetFloatValue"));
    auto* Tilt = F.Call(Math, TEXT("MakeRotator"));
    auto* Compose = F.Call(Math, TEXT("ComposeRotators"));
    auto* Forward = F.Call(Math, TEXT("Conv_RotatorToVector"));
    auto* Rotate = F.Call(Math, TEXT("RotateAngleAxis"));
    auto* RingFacing = F.Call(Math, TEXT("MakeRotFromX"));
    auto* Azimuth = F.Math(TEXT("Add_FloatFloat"), StartAngle,
        F.Math(TEXT("Multiply_FloatFloat"), Step, RingIndex->GetReturnValuePin()));
    if (!Connect(FindPin(Ring, TEXT("Index")), FindPin(RingIndex, TEXT("InInt"))) ||
        !Connect(F.Get(TEXT("ClusterSpreadAngle")), FindPin(Spread, TEXT("RandRange"))) ||
        !Connect(Spread->GetReturnValuePin(), FindPin(Tilt, TEXT("Pitch"))) ||
        !Connect(Tilt->GetReturnValuePin(), FindPin(Compose, TEXT("A"))) ||
        !Connect(AxisRotation, FindPin(Compose, TEXT("B"))) ||
        !Connect(Compose->GetReturnValuePin(), FindPin(Forward, TEXT("InRot"))) ||
        !Connect(Forward->GetReturnValuePin(), FindPin(Rotate, TEXT("InVect"))) ||
        !Connect(Azimuth, FindPin(Rotate, TEXT("AngleDeg"))) ||
        !Connect(Direction, FindPin(Rotate, TEXT("Axis"))) ||
        !Connect(Rotate->GetReturnValuePin(), FindPin(RingFacing, TEXT("X"))) ||
        !Spawn(RingFacing->GetReturnValuePin())) return false;

    F.Tail = FindPin(Ring, TEXT("Completed"));
    auto* Air = F.Branch(F.Not(Impact));
    if (!Spawn(AxisRotation)) return false;
    F.Merge(Air->GetElsePin());
    F.Self(TEXT("All_PlayClusterFX"));
    auto* Aim = F.Call(AimSignature, TEXT("AimClusters"));
    if (!Connect(F.Get(TEXT("SmartClusterAim")), FindPin(Aim, UEdGraphSchema_K2::PN_Self)) ||
        !Connect(Children, FindPin(Aim, TEXT("Clusters")))) return false;
    F.Array(TEXT("Array_Clear"), Children);
    F.Done();
    F.Compile();
    return Mother->Status != BS_Error;
}

bool CallParent(FDOROrdinaryGraph& F, UFunction* Signature)
{
    if (!Signature) return false;
    auto* Parent = AddNode<UK2Node_CallParentFunction>(F.G, ++F.Serial * 160, 0);
    Parent->SetFromFunction(Signature);
    Parent->AllocateDefaultPins();
    F.Run(Parent);
    return true;
}

bool BuildOverlapPredicate(UBlueprint* Cloud, UClass* Master)
{
    FDOROrdinaryGraph F(Cloud, TEXT("DOR_HasRadiationOverlap"), Master);
    auto* Target = F.Input(TEXT("Target"), MakeObjectPinType(AActor::StaticClass()));
    auto* Sphere = F.Get(TEXT("Sphere"));
    F.QuietRequire(F.And(F.IsValid(Target), F.IsValid(Sphere)));
    auto* Overlaps = F.Call(UPrimitiveComponent::StaticClass(), TEXT("GetOverlappingComponents"));
    if (!Connect(Sphere, FindPin(Overlaps, UEdGraphSchema_K2::PN_Self))) return false;
    auto* Components = FindPin(Overlaps, TEXT("OutOverlappingComponents"));
    if (!Components || !Components->PinType.IsArray()) return false;
    auto* Loop = F.Each(Components);
    auto* Other = FindPin(Loop, TEXT("Array Element"));
    auto* Valid = F.Branch(F.IsValid(Other));
    auto* HasTag = F.Call(UActorComponent::StaticClass(), TEXT("ComponentHasTag"));
    FindPin(HasTag, TEXT("Tag"))->DefaultValue = TEXT("IsAttack");
    if (!Connect(Other, FindPin(HasTag, UEdGraphSchema_K2::PN_Self))) return false;
    auto* Match = F.Branch(F.And(F.Not(HasTag->GetReturnValuePin()),
        F.Same(Target, F.Read(UActorComponent::StaticClass(), TEXT("GetOwner"), Other))));
    F.Return(nullptr, TEXT("true"));
    F.Tail = Match->GetElsePin();
    F.Merge(Valid->GetElsePin());
    F.Tail = FindPin(Loop, TEXT("Completed"));
    F.Return();
    F.Compile();
    return Cloud->Status != BS_Error;
}

bool BuildSourceRegistration(UBlueprint* Cloud, UClass* Master, UClass* Enemy, UClass* Friendly, bool bPush)
{
    auto* Effects = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.StatusEffectsComponent"));
    if (!Effects) return false;
    FDOROrdinaryGraph F(Cloud, bPush ? TEXT("DOR_RegisterSource") : TEXT("DOR_ReleaseSource"), Master);
    F.VoidResult = true;
    auto* Target = F.Input(TEXT("Target"), MakeObjectPinType(AActor::StaticClass()));
    auto* Self = SelfPin(F.G, 0, 100);
    F.QuietRequire(F.IsValid(Target));
    if (bPush)
    {
        auto* Inside = F.Self(TEXT("DOR_HasRadiationOverlap"));
        if (!Connect(Target, FindPin(Inside, TEXT("Target")))) return false;
        F.QuietRequire(Inside->GetReturnValuePin());
    }
    auto* Component = F.Cache(TEXT("TargetEffects"), F.Component(Target, Effects));
    F.QuietRequire(F.IsValid(Component));
    for (auto* Definition : {Enemy, Friendly})
    {
        auto* Count = F.Call(Effects, TEXT("GetStackAmount"));
        FindPin(Count, TEXT("StatusEffect"))->DefaultObject = Definition;
        if (!Connect(Component, FindPin(Count, UEdGraphSchema_K2::PN_Self)) ||
            !Connect(Self, FindPin(Count, TEXT("Owner")))) return false;
        auto* HasSource = F.Greater(Count->GetReturnValuePin(), F.Int(0));
        auto* Gate = F.Branch(bPush ? F.Not(HasSource) : HasSource);
        auto* Change = F.Call(Effects, bPush ? TEXT("PushActiveStatusEffect") : TEXT("PopActiveStatusEffect"));
        FindPin(Change, TEXT("StatusEffect"))->DefaultObject = Definition;
        if (!Connect(Component, FindPin(Change, UEdGraphSchema_K2::PN_Self)) ||
            !Connect(Self, FindPin(Change, TEXT("Owner")))) return false;
        if (bPush)
        {
            auto* Accepted = F.Branch(Change->GetReturnValuePin());
            auto* Add = F.Array(TEXT("Array_AddUnique"), F.Get(TEXT("MiniRadiationTargets")));
            if (!Connect(Target, FindPin(Add, TEXT("NewItem")))) return false;
            F.Merge(Accepted->GetElsePin());
        }
        F.Merge(Gate->GetElsePin());
    }
    F.Set(F.Variable(Component), nullptr);
    F.Done();
    F.Compile();
    return Cloud->Status != BS_Error;
}

bool BuildSphereCallback(UBlueprint* Cloud, UClass* Master, bool bBegin)
{
    auto* Primitive = UPrimitiveComponent::StaticClass();
    FDOROrdinaryGraph F(Cloud, bBegin ? TEXT("DOR_MiniRadiationEnter") : TEXT("DOR_MiniRadiationLeave"), Master);
    F.VoidResult = true;
    F.Input(TEXT("OverlappedComponent"), MakeObjectPinType(Primitive));
    auto* Target = F.Input(TEXT("OtherActor"), MakeObjectPinType(AActor::StaticClass()));
    F.Input(TEXT("OtherComp"), MakeObjectPinType(Primitive));
    F.Input(TEXT("OtherBodyIndex"), MakeIntPinType());
    if (bBegin)
    {
        F.Input(TEXT("bFromSweep"), MakeBoolPinType());
        auto HitType = MakeStructPinType(TBaseStructure<FHitResult>::Get());
        HitType.bIsReference = true;
        HitType.bIsConst = true;
        F.Input(TEXT("SweepResult"), HitType);
    }
    F.QuietRequire(F.IsValid(Target));
    if (!bBegin)
    {
        // EndComponentOverlap removes the departing component pair before
        // broadcasting. A second body keeping the actor inside still counts.
        auto* Overlap = F.Self(TEXT("DOR_HasRadiationOverlap"));
        if (!Connect(Target, FindPin(Overlap, TEXT("Target")))) return false;
        F.QuietRequire(F.Not(Overlap->GetReturnValuePin()));
    }
    auto* Change = F.Self(bBegin ? TEXT("DOR_RegisterSource") : TEXT("DOR_ReleaseSource"));
    if (!Connect(Target, FindPin(Change, TEXT("Target")))) return false;
    if (!bBegin)
    {
        auto* Remove = F.Array(TEXT("Array_RemoveItem"), F.Get(TEXT("MiniRadiationTargets")));
        if (!Connect(Target, FindPin(Remove, TEXT("Item")))) return false;
    }
    F.Done();
    F.Compile();
    return Cloud->Status != BS_Error;
}

bool BuildCloudLifecycle(UBlueprint* Cloud, UBlueprint* Stock, UClass* Master, UClass* Trigger)
{
    {
        FDOROrdinaryGraph F(Cloud, TEXT("UserConstructionScript"), Master);
        F.VoidResult = true;
        if (!CallParent(F, Stock->GeneratedClass->FindFunctionByName(TEXT("UserConstructionScript")))) return false;
        // Remove the stock doses before component BeginPlay installs overlap
        // handlers. Only this cloud's inherited trigger instance is edited.
        F.Array(TEXT("Array_Clear"), F.Field(F.Get(TEXT("StatusEffectTrigger")), Trigger, TEXT("StatusEffects")));
        F.Done();
        F.Compile();
    }
    {
        FDOROrdinaryGraph F(Cloud, TEXT("DOR_BindMiniRadiation"), Master);
        F.VoidResult = true;
        F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), SelfPin(F.G, 0, 100)));
        auto* Sphere = F.Get(TEXT("Sphere"));
        auto* Primitive = UPrimitiveComponent::StaticClass();
        F.QuietRequire(F.IsValid(Sphere));
        DOR164Bind(F, Primitive, TEXT("OnComponentBeginOverlap"), Sphere, TEXT("DOR_MiniRadiationEnter"));
        DOR164Bind(F, Primitive, TEXT("OnComponentEndOverlap"), Sphere, TEXT("DOR_MiniRadiationLeave"));
        auto* Overlaps = F.Call(Primitive, TEXT("GetOverlappingActors"));
        if (!Connect(Sphere, FindPin(Overlaps, UEdGraphSchema_K2::PN_Self))) return false;
        auto* Loop = F.Each(FindPin(Overlaps, TEXT("OverlappingActors")));
        auto* Register = F.Self(TEXT("DOR_RegisterSource"));
        if (!Connect(FindPin(Loop, TEXT("Array Element")), FindPin(Register, TEXT("Target")))) return false;
        F.Tail = FindPin(Loop, TEXT("Completed"));
        F.Done();
        F.Compile();
    }
    {
        FDOROrdinaryGraph F(Cloud, TEXT("DOR_UnbindMiniRadiation"), Master);
        F.VoidResult = true;
        F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), SelfPin(F.G, 0, 100)));
        auto* Sphere = F.Get(TEXT("Sphere"));
        auto* Bound = F.Branch(F.IsValid(Sphere));
        auto* Primitive = UPrimitiveComponent::StaticClass();
        DOR164Bind(F, Primitive, TEXT("OnComponentBeginOverlap"), Sphere, TEXT("DOR_MiniRadiationEnter"), true);
        DOR164Bind(F, Primitive, TEXT("OnComponentEndOverlap"), Sphere, TEXT("DOR_MiniRadiationLeave"), true);
        F.Merge(Bound->GetElsePin());
        auto* Targets = F.Get(TEXT("MiniRadiationTargets"));
        auto* Loop = F.Each(Targets);
        auto* Release = F.Self(TEXT("DOR_ReleaseSource"));
        if (!Connect(FindPin(Loop, TEXT("Array Element")), FindPin(Release, TEXT("Target")))) return false;
        F.Tail = FindPin(Loop, TEXT("Completed"));
        F.Array(TEXT("Array_Clear"), Targets);
        F.Done();
        F.Compile();
    }
    auto* Graph = FBlueprintEditorUtils::FindEventGraph(Cloud);
    auto* Signature = Stock->GeneratedClass->FindFunctionByName(TEXT("ReceiveBeginPlay"));
    if (!Signature || Signature->GetOuter() != Stock->GeneratedClass) return false;
    auto* Begin = AddNode<UK2Node_Event>(Graph, 0, 0);
    Begin->EventReference.SetExternalMember(TEXT("ReceiveBeginPlay"), Stock->GeneratedClass);
    Begin->bOverrideFunction = true;
    Begin->AllocateDefaultPins();
    auto* Parent = AddNode<UK2Node_CallParentFunction>(Graph, 320, 0);
    Parent->SetFromFunction(Signature);
    Parent->AllocateDefaultPins();
    auto* Bind = AddSelfCall(Graph, TEXT("DOR_BindMiniRadiation"), 640, 0);
    return Connect(FindPin(Begin, UEdGraphSchema_K2::PN_Then), Parent->GetExecPin()) &&
        Connect(Parent->GetThenPin(), Bind->GetExecPin()) &&
        DOR578Event(Cloud, AActor::StaticClass(), TEXT("ReceiveEndPlay"), TEXT("DOR_UnbindMiniRadiation"));
}

UBlueprint* BuildCloud(UClass* Master, UClass* Enemy, UClass* Friendly)
{
    const TCHAR* CloudBase = TEXT("BP_Damage_Cloud_Base");
    const TCHAR* RadiationBase = TEXT("BP_MiniNuke_RadiationCloud");
    const FString CompileFolder = TEXT("/Game/DORSmartFatBoyCompileOnly/");
    auto* Trigger = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.StatusEffectTriggerComponent"));
    auto* Sphere = LoadObject<UClass>(nullptr, TEXT("/Script/Engine.SphereComponent"));
    if (!Trigger || !Sphere) return nullptr;
    auto* Base = CreateObjectBlueprint(CompileFolder + CloudBase, CloudBase, AActor::StaticClass());
    if (!Base) return nullptr;
    AddTypedVariable(Base, TEXT("Sphere"), MakeObjectPinType(Sphere));
    AddTypedVariable(Base, TEXT("StatusEffectTrigger"), MakeObjectPinType(Trigger));
    {
        FDOROrdinaryGraph F(Base, TEXT("UserConstructionScript"), Master);
        F.VoidResult = true;
        F.Set(TEXT("Sphere"), nullptr);
        F.Done();
        F.Compile();
    }
    if (!SaveBlueprint(Base)) return nullptr;
    auto* Stock = CreateObjectBlueprint(CompileFolder + RadiationBase, RadiationBase, Base->GeneratedClass);
    if (!Stock) return nullptr;
    if (auto* UCS = FindFunctionGraph(Stock, TEXT("UserConstructionScript")))
        FBlueprintEditorUtils::RemoveGraph(Stock, UCS, EGraphRemoveFlags::MarkTransient);
    {
        FDOROrdinaryGraph F(Stock, TEXT("DOR_CompileBeginPlaySignature"), Master);
        F.VoidResult = true;
        F.Done();
        F.Compile();
    }
    if (!DOR578Event(Stock, AActor::StaticClass(), TEXT("ReceiveBeginPlay"), TEXT("DOR_CompileBeginPlaySignature")) ||
        !SaveBlueprint(Stock)) return nullptr;
    const FString Name = TEXT("BP_DOR587_MiniRadiation");
    auto* Cloud = CreateObjectBlueprint(FString(ComponentFolder) + Name, Name, Stock->GeneratedClass);
    if (!Cloud) return nullptr;
    AddTypedVariable(Cloud, TEXT("MiniRadiationTargets"), MakeObjectPinType(AActor::StaticClass(), true));
    FKismetEditorUtilities::CompileBlueprint(Cloud);
    return BuildOverlapPredicate(Cloud, Master) &&
        BuildSourceRegistration(Cloud, Master, Enemy, Friendly, true) &&
        BuildSourceRegistration(Cloud, Master, Enemy, Friendly, false) &&
        BuildSphereCallback(Cloud, Master, true) &&
        BuildSphereCallback(Cloud, Master, false) &&
        BuildCloudLifecycle(Cloud, Stock, Master, Trigger) && SaveBlueprint(Cloud) ? Cloud : nullptr;
}

bool BuildCloudSpawn(UBlueprint* Child, UClass* Master, UClass* Cloud)
{
    FDOROrdinaryGraph F(Child, TEXT("DOR_SpawnMiniRadiation"), Master);
    F.VoidResult = true;
    auto* Location = F.Input(TEXT("Location"), MakeStructPinType(TBaseStructure<FVector>::Get()));
    auto* Self = SelfPin(F.G, 0, 100);
    F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Self));
    auto* Transform = F.Call(UKismetMathLibrary::StaticClass(), TEXT("MakeTransform"));
    FindPin(Transform, TEXT("Scale"))->DefaultValue = TEXT("0.5,0.5,0.5");
    if (!Connect(Location, FindPin(Transform, TEXT("Location")))) return false;
    auto* HalfSize = F.Cache(TEXT("CloudTransform"), Transform->GetReturnValuePin());
    auto* Begin = F.Call(UGameplayStatics::StaticClass(), TEXT("BeginDeferredActorSpawnFromClass"));
    FindPin(Begin, TEXT("ActorClass"))->DefaultObject = Cloud;
    FindPin(Begin, TEXT("CollisionHandlingOverride"))->DefaultValue = TEXT("AlwaysSpawn");
    if (!Connect(HalfSize, FindPin(Begin, TEXT("SpawnTransform"))) ||
        !Connect(F.Read(AActor::StaticClass(), TEXT("GetOwner"), Self), FindPin(Begin, TEXT("Owner")))) return false;
    auto* Spawned = Begin->GetReturnValuePin();
    F.QuietRequire(F.IsValid(Spawned));
    auto* Credit = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("SetObjectPropertyByName"));
    FindPin(Credit, TEXT("PropertyName"))->DefaultValue = TEXT("Instigator");
    if (!Connect(Spawned, FindPin(Credit, TEXT("Object"))) ||
        !Connect(F.Read(AActor::StaticClass(), TEXT("GetInstigator"), Self), FindPin(Credit, TEXT("Value")))) return false;
    auto* Finish = F.Call(UGameplayStatics::StaticClass(), TEXT("FinishSpawningActor"));
    if (!Connect(Spawned, FindPin(Finish, TEXT("Actor"))) ||
        !Connect(HalfSize, FindPin(Finish, TEXT("SpawnTransform")))) return false;
    F.Done();
    F.Compile();
    return Child->Status != BS_Error;
}

bool BuildMiniImpact(UBlueprint* Child, UClass* Master, UClass* ProjectileBase, UClass* Explosion)
{
    auto* Proximity = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.ActorFunctionLibrary"));
    auto* Settings = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.FSDGameUserSettings"));
    auto* Shake = LoadClass<UObject>(nullptr, TEXT("/Game/Character/Camera/CameraShakes/CameraShake_Generic_Explosions.CameraShake_Generic_Explosions_C"));
    auto* Ringing = LoadObject<UObject>(nullptr, TEXT("/Game/Audio/SFX/WeaponsNTools/ExplosionSinus/ExplosionSinusDistant_Cue.ExplosionSinusDistant_Cue"));
    if (!Proximity || !Settings || !Shake || !Ringing) return false;
    {
        FDOROrdinaryGraph F(Child, TEXT("DOR_MiniNukeImpact"), Master);
        F.VoidResult = true;
        auto* Hit = F.Input(TEXT("Hit"), MakeStructPinType(TBaseStructure<FHitResult>::Get()));
        auto* Self = SelfPin(F.G, 0, 100);
        F.QuietRequire(F.Not(F.Get(TEXT("MiniImpactResolved"))));
        F.Set(TEXT("MiniImpactResolved"), nullptr, TEXT("true"));
        auto* BreakHit = F.Call(UGameplayStatics::StaticClass(), TEXT("BreakHitResult"));
        if (!Connect(Hit, FindPin(BreakHit, TEXT("Hit")))) return false;
        auto* Location = FindPin(BreakHit, TEXT("Location"));
        auto* Effects = F.Call(Explosion, TEXT("SpawnEffects"));
        FindPin(Effects, TEXT("Normal"))->DefaultValue = TEXT("0,0,1");
        if (!Connect(F.Get(TEXT("ProjectileExplosionMiniNuke")), FindPin(Effects, UEdGraphSchema_K2::PN_Self)) ||
            !Connect(Location, FindPin(Effects, TEXT("Location")))) return false;
        auto* Cloud = F.Self(TEXT("DOR_SpawnMiniRadiation"));
        if (!Connect(Location, FindPin(Cloud, TEXT("Location")))) return false;
        auto* Camera = F.Call(UGameplayStatics::StaticClass(), TEXT("PlayWorldCameraShake"));
        FindPin(Camera, TEXT("Shake"))->DefaultObject = Shake;
        FindPin(Camera, TEXT("InnerRadius"))->DefaultValue = TEXT("1000");
        FindPin(Camera, TEXT("OuterRadius"))->DefaultValue = TEXT("3000");
        if (!Connect(F.Read(AActor::StaticClass(), TEXT("K2_GetActorLocation"), Self), FindPin(Camera, TEXT("Epicenter"))))
            return false;
        auto* Authority = F.Branch(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Self));
        auto* Blast = F.Call(Explosion, TEXT("DamageAndCarveFromHit"));
        if (!Connect(F.Get(TEXT("ProjectileExplosionMiniNuke")), FindPin(Blast, UEdGraphSchema_K2::PN_Self)) ||
            !Connect(F.Get(TEXT("Damage")), FindPin(Blast, TEXT("DamageComponent"))) ||
            !Connect(Hit, FindPin(Blast, TEXT("HitResult")))) return false;
        F.Merge(Authority->GetElsePin());

        for (const TCHAR* Field : {TEXT("mesh_front"), TEXT("PointLight")})
        {
            auto* Hide = F.Call(USceneComponent::StaticClass(), TEXT("SetVisibility"));
            if (!Connect(F.Get(Field), FindPin(Hide, UEdGraphSchema_K2::PN_Self))) return false;
            FindPin(Hide, TEXT("bNewVisibility"))->DefaultValue = TEXT("false");
        }
        auto* Deactivate = F.Call(UActorComponent::StaticClass(), TEXT("Deactivate"));
        if (!Connect(F.Get(TEXT("P_GrenadeTrail")), FindPin(Deactivate, UEdGraphSchema_K2::PN_Self))) return false;
        auto NearPlayer = [&](const TCHAR* Distance)
        {
            auto* Near = F.Call(Proximity, TEXT("IsCloseToLocalPlayer"));
            Connect(Self, FindPin(Near, TEXT("toActor")));
            FindPin(Near, TEXT("Distance"))->DefaultValue = Distance;
            return Near->GetReturnValuePin();
        };
        auto* Local = F.Branch(NearPlayer(TEXT("800")));
        auto* Timer = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("K2_SetTimer"));
        FindPin(Timer, TEXT("FunctionName"))->DefaultValue = TEXT("DisableAndDestroy");
        FindPin(Timer, TEXT("Time"))->DefaultValue = TEXT("0.2");
        if (!Connect(Self, FindPin(Timer, TEXT("Object")))) return false;
        auto* Delayed = F.Tail;
        F.Tail = Local->GetElsePin();
        auto* Disable = F.Call(ProjectileBase, TEXT("DisableAndDestroy"));
        if (!Connect(Self, FindPin(Disable, UEdGraphSchema_K2::PN_Self))) return false;
        F.Merge(Delayed);
        F.QuietRequire(NearPlayer(TEXT("500")));
        auto* UserSettings = F.Call(Settings, TEXT("GetFSDGameUserSettings"))->GetReturnValuePin();
        F.QuietRequire(F.IsValid(UserSettings));
        F.QuietRequire(F.Not(F.Read(Settings, TEXT("GetTinnitusProtection"), UserSettings)));
        auto* Player = F.Call(UGameplayStatics::StaticClass(), TEXT("GetPlayerCharacter"))->GetReturnValuePin();
        F.QuietRequire(F.IsValid(Player));
        auto* Sound = F.Call(UGameplayStatics::StaticClass(), TEXT("PlaySoundAtLocation"));
        FindPin(Sound, TEXT("Sound"))->DefaultObject = Ringing;
        if (!Connect(F.Read(AActor::StaticClass(), TEXT("K2_GetActorLocation"), Player),
            FindPin(Sound, TEXT("Location")))) return false;
        F.Done();
        F.Compile();
    }
    auto* Graph = FBlueprintEditorUtils::FindEventGraph(Child);
    auto* Impact = AddNode<UK2Node_Event>(Graph, 0, 0);
    Impact->EventReference.SetExternalMember(TEXT("OnImpacted"), ProjectileBase);
    Impact->bOverrideFunction = true;
    Impact->AllocateDefaultPins();
    auto* Terminal = AddSelfCall(Graph, TEXT("DOR_MiniNukeImpact"), 320, 0);
    return Connect(FindPin(Impact, UEdGraphSchema_K2::PN_Then), Terminal->GetExecPin()) &&
        Connect(FindPin(Impact, TEXT("HitResult")), FindPin(Terminal, TEXT("Hit")));
}

bool Build(UClass* Master, UClass* Projectile, UClass* ProjectileBase, UClass* Damage)
{
    const FString CompileFolder = TEXT("/Game/DORSmartFatBoyCompileOnly/");
    auto* Aim = BuildAimSignature(Master, Projectile);
    auto* Explosion = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.ProjectileExplosion"));
    auto* Trail = LoadObject<UClass>(nullptr, TEXT("/Script/Engine.ParticleSystemComponent"));
    auto* Light = LoadObject<UClass>(nullptr, TEXT("/Script/Engine.PointLightComponent"));
    auto* Mesh = LoadObject<UClass>(nullptr, TEXT("/Script/Engine.StaticMeshComponent"));
    auto* Range = LoadObject<UScriptStruct>(nullptr, TEXT("/Script/FSD.RandRange"));
    if (!Aim || !Explosion || !Trail || !Light || !Mesh || !Range)
    {
        UE_LOG(LogDORGenerateAssets,Error,TEXT("587 aim signature or stock types missing: aim=%d explosion=%d trail=%d light=%d mesh=%d range=%d"),
            !!Aim, !!Explosion, !!Trail, !!Light, !!Mesh, !!Range);
        return false;
    }
    auto* Stock = DORSmartClusterParent(Master, Projectile, ProjectileBase, Damage, false, true, false,
        *(CompileFolder + TEXT("PRJ_GrenadeLauncher")));
    if (!Stock) return false;
    AddTypedVariable(Stock, TEXT("ClusterCount"), MakeIntPinType());
    AddTypedVariable(Stock, TEXT("ClusterSpreadAngle"), MakeStructPinType(Range));
    AddTypedVariable(Stock, TEXT("ClusterImpactReflectionRatio"), MakeFloatPinType());
    AddTypedVariable(Stock, TEXT("ClusterMaxStartingVelocityDown"), MakeFloatPinType());
    AddTypedVariable(Stock, TEXT("SmartClusterAim"), MakeObjectPinType(Aim->GeneratedClass));
    AddTypedVariable(Stock, TEXT("ProjectileExplosionMiniNuke"), MakeObjectPinType(Explosion));
    AddTypedVariable(Stock, TEXT("P_GrenadeTrail"), MakeObjectPinType(Trail));
    AddTypedVariable(Stock, TEXT("PointLight"), MakeObjectPinType(Light));
    AddTypedVariable(Stock, TEXT("mesh_front"), MakeObjectPinType(Mesh));
    {
        FDOROrdinaryGraph F(Stock, TEXT("All_PlayClusterFX"), Master);
        F.VoidResult = true;
        F.Done();
        F.Compile();
    }
    if (!SaveBlueprint(Stock)) return false;

    auto* Enemy = BuildDose(false);
    auto* Friendly = BuildDose(true);
    if (!Enemy || !Friendly)
    {
        UE_LOG(LogDORGenerateAssets,Error,TEXT("587 miniature dose creation failed: enemy=%d friendly=%d"), !!Enemy, !!Friendly);
        return false;
    }
    auto* Cloud = BuildCloud(Master, Enemy->GeneratedClass, Friendly->GeneratedClass);
    if (!Cloud) { UE_LOG(LogDORGenerateAssets,Error,TEXT("587 miniature cloud lifecycle failed")); return false; }
    const TCHAR* StockChildName = TEXT("PRJ_GrenadeLauncher_ClusterMunitions");
    auto* StockChild = CreateObjectBlueprint(CompileFolder + StockChildName, StockChildName, Stock->GeneratedClass);
    if (!StockChild) return false;
    if (auto* UCS = FindFunctionGraph(StockChild, TEXT("UserConstructionScript")))
        FBlueprintEditorUtils::RemoveGraph(StockChild, UCS, EGraphRemoveFlags::MarkTransient);
    if (!SaveBlueprint(StockChild)) return false;

    const FString Projectiles = FString(RuntimeRoot) / TEXT("AdaptedProjectiles/GrenadeLauncher");
    const TCHAR* ChildName = TEXT("PRJ_DOR587_MiniNuke");
    auto* Child = CreateObjectBlueprint(Projectiles / ChildName, ChildName, StockChild->GeneratedClass);
    if (!Child) return false;
    if (auto* UCS = FindFunctionGraph(Child, TEXT("UserConstructionScript")))
        FBlueprintEditorUtils::RemoveGraph(Child, UCS, EGraphRemoveFlags::MarkTransient);
    AddTypedVariable(Child, TEXT("MiniImpactResolved"), MakeBoolPinType());
    FKismetEditorUtilities::CompileBlueprint(Child);
    if (!BuildCloudSpawn(Child, Master, Cloud->GeneratedClass) ||
        !BuildMiniImpact(Child, Master, ProjectileBase, Explosion) || !SaveBlueprint(Child)) return false;

    const TCHAR* MotherName = TEXT("PRJ_DOR587_SmartClusterFatBoy");
    auto* Mother = CreateObjectBlueprint(Projectiles / MotherName, MotherName, Stock->GeneratedClass);
    if (!Mother) return false;
    if (auto* UCS = FindFunctionGraph(Mother, TEXT("UserConstructionScript")))
        FBlueprintEditorUtils::RemoveGraph(Mother, UCS, EGraphRemoveFlags::MarkTransient);
    AddTypedVariable(Mother, TEXT("EarlyClusterPending"), MakeBoolPinType());
    AddTypedVariable(Mother, TEXT("EarlyClusterConsumed"), MakeBoolPinType());
    AddTypedVariable(Mother, TEXT("MiniSpawnedChildren"), MakeObjectPinType(Projectile, true));
    FKismetEditorUtilities::CompileBlueprint(Mother);
    const FString Leaf = FString(RuntimeRoot) / TEXT("AdaptedLeaves/GrenadeLauncher/UPG_DOR587_Projectile");
    return BuildLiveBlast(Mother, Master, Stock->GeneratedClass, Damage) &&
        BuildSplit(Mother, Stock, Master, Projectile, Child->GeneratedClass, Aim->GeneratedClass) &&
        DORSmartPrepareEarlySplit(Mother, Master) && DORSmartEarlyImpact(Mother, Stock) &&
        SaveBlueprint(Mother) && DORBuildPGLProjectileSwitch(*Leaf, Mother->GeneratedClass);
}
}
