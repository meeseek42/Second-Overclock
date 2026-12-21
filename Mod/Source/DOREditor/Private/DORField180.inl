// Per-weapon callbacks only. These bindings die with the actual launcher.
// No new component participates in the protected weapon fingerprint.
bool BuildDORField180(UBlueprint* Master)
{
    using Graph = FDOROrdinaryGraph;
    UClass* MT = Master->GeneratedClass;
    auto* Launcher = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.ProjectileLauncherBaseComponent"));
    auto* Base = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.ProjectileBase"));
    auto* Cutter = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.LineCutterProjectile"));
    auto* Goo = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.GooGun"));
    auto* Actor = AActor::StaticClass();
    auto* Move = UProjectileMovementComponent::StaticClass();
    if (!Launcher || !Base || !Cutter || !Goo) return false;
    // Both persistent branches finish spawning at the charged projectile transform.
    // Bind only the 495 launcher, then inspect the one terminal event on this peer.
    auto* Dust = DOR581CreateSparkles(true);
    if (!Dust || !UActorComponent::StaticClass()->FindFunctionByName(TEXT("Deactivate"))) return false;
    // Editor signature only. The game supplies the real class outside the mod root.
    const FString CloudPath = TEXT("/Game/Enemies/BaseItems/BP_Damage_Cloud_Base");
    UClass* CloudClass = nullptr;
    if (FPaths::FileExists(PackageFilename(CloudPath)))
        CloudClass = LoadObject<UClass>(nullptr, *(CloudPath + TEXT(".BP_Damage_Cloud_Base_C")));
    else
    {
        auto* Signature = CreateObjectBlueprint(CloudPath, TEXT("BP_Damage_Cloud_Base"), Actor);
        if (!Signature) return false;
        AddTypedVariable(Signature, TEXT("Lifetime"), MakeFloatPinType());
        AddTypedVariable(Signature, TEXT("ParticleDeactivationAdvance"), MakeFloatPinType());
        if (!SaveBlueprint(Signature)) return false;
        CloudClass = Signature->GeneratedClass;
    }
    if (!CloudClass) return false;
    AddTypedVariable(Master, TEXT("DOR495Point"), MakeStructPinType(TBaseStructure<FVector>::Get()));
    AddTypedVariable(Master, TEXT("DOR495Last"), MakeObjectPinType(Actor));
    {
        Graph F(Master, TEXT("DOR495Coverage"), MT);
        F.VoidResult = true;
        auto* Type = AddNode<UK2Node_ClassDynamicCast>(F.G, 0, 0);
        Type->TargetType = Actor;
        Type->SetPurity(true);
        Type->AllocateDefaultPins();
        Connect(DOR578LoadStockClass(F, TEXT("/Game/WeaponsNTools/ChargeBlaster/BP_PersistentExplosionEffect_EPC.BP_PersistentExplosionEffect_EPC_C")), Type->GetCastSourcePin());
        auto* All = F.Call(UGameplayStatics::StaticClass(), TEXT("GetAllActorsOfClass"));
        Connect(Type->GetCastResultPin(), FindPin(All, TEXT("ActorClass")));
        auto* Count = F.Cache(TEXT("Matches"), F.Int(0));
        auto* Cloud = F.Cache(TEXT("Cloud"), nullptr, TEXT(""), MakeObjectPinType(Actor));
        auto* Loop = F.Each(FindPin(All, TEXT("OutActors")));
        auto* A = FindPin(Loop, TEXT("Array Element"));
        F.Branch(F.Math(TEXT("Less_FloatFloat"), F.Read(Actor, TEXT("GetGameTimeSinceCreation"), A), F.Float(.45f)));
        F.Branch(F.Not(F.Same(A, F.Get(TEXT("DOR495Last")))));
        auto* SameLocation = F.Call(UKismetMathLibrary::StaticClass(), TEXT("EqualEqual_VectorVector"));
        Connect(F.Get(TEXT("DOR495Point")), FindPin(SameLocation, TEXT("A")));
        Connect(F.Read(Actor, TEXT("K2_GetActorLocation"), A), FindPin(SameLocation, TEXT("B")));
        FindPin(SameLocation, TEXT("ErrorTolerance"))->DefaultValue = TEXT("150");
        F.Branch(SameLocation->GetReturnValuePin());
        F.Set(F.Variable(Count), F.Math(TEXT("Add_IntInt"), Count, F.Int(1)));
        F.Set(F.Variable(Cloud), A);
        F.Tail = FindPin(Loop, TEXT("Completed"));
        auto* Radius = F.Cache(TEXT("DustRadius"), F.Float(0.f));
        auto* Found = F.Branch(F.Eq(Count, F.Int(1)));
        auto* Scale = F.Call(UKismetMathLibrary::StaticClass(), TEXT("BreakVector"));
        Connect(F.Read(Actor, TEXT("GetActorScale3D"), Cloud), FindPin(Scale, TEXT("InVec")));
        F.Set(F.Variable(Radius), F.Math(TEXT("Multiply_FloatFloat"), FindPin(Scale, TEXT("X")), F.Float(300.f)));
        auto* Have = F.Branch(F.Math(TEXT("Greater_FloatFloat"), Radius, F.Float(300.f)));
        auto* Material = F.Load(TEXT("/Game/LevelElements/RoomObjects/Hazards/ElectricPlant/Particles/Materials/MI_dynDust2.MI_dynDust2"), UMaterialInterface::StaticClass());
        auto* Ready = F.Branch(F.IsValid(Material));
        auto* BaseCloud = F.Cast(Cloud, CloudClass);
        auto* ValidCloud = F.Branch(F.IsValid(BaseCloud));
        auto* StopAt = F.Math(TEXT("Subtract_FloatFloat"), F.Field(BaseCloud, CloudClass, TEXT("Lifetime")),
            F.Field(BaseCloud, CloudClass, TEXT("ParticleDeactivationAdvance")));
        auto* Remaining = F.Cache(TEXT("EmissionRemaining"), F.Math(TEXT("Subtract_FloatFloat"), StopAt,
            F.Read(Actor, TEXT("GetGameTimeSinceCreation"), Cloud)));
        auto* Active = F.Branch(F.Math(TEXT("Greater_FloatFloat"), Remaining, F.Float(0.f)));
        auto* Spawn = F.Call(UGameplayStatics::StaticClass(), TEXT("SpawnEmitterAtLocation"));
        FindPin(Spawn, TEXT("EmitterTemplate"))->DefaultObject = Dust;
        FindPin(Spawn, TEXT("bAutoDestroy"))->DefaultValue = TEXT("true");
        FindPin(Spawn, TEXT("bAutoActivateSystem"))->DefaultValue = TEXT("false");
        Connect(F.Read(Actor, TEXT("K2_GetActorLocation"), Cloud), FindPin(Spawn, TEXT("Location")));
        auto* Emitter = Spawn->GetReturnValuePin();
        auto* Spawned = F.Branch(F.IsValid(Emitter));
        F.Set(TEXT("DOR495Last"), Cloud);
        auto* Assign = F.Call(UPrimitiveComponent::StaticClass(), TEXT("SetMaterial"));
        Connect(Emitter, FindPin(Assign, UEdGraphSchema_K2::PN_Self));
        Connect(Material, FindPin(Assign, TEXT("Material")));
        auto* Parameter = F.Call(UFXSystemComponent::StaticClass(), TEXT("SetFloatParameter"));
        Connect(Emitter, FindPin(Parameter, UEdGraphSchema_K2::PN_Self));
        FindPin(Parameter, TEXT("ParameterName"))->DefaultValue = TEXT("CloudRadius");
        Connect(Radius, FindPin(Parameter, TEXT("Param")));
        auto* Activate = F.Call(UActorComponent::StaticClass(), TEXT("Activate"));
        Connect(Emitter, FindPin(Activate, UEdGraphSchema_K2::PN_Self));
        FindPin(Activate, TEXT("bReset"))->DefaultValue = TEXT("true");
        // Stop per component even if the matched actor disappears.
        auto* Stop = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("K2_SetTimer"));
        Connect(Emitter, FindPin(Stop, TEXT("Object")));
        FindPin(Stop, TEXT("FunctionName"))->DefaultValue = TEXT("Deactivate");
        FindPin(Stop, TEXT("bLooping"))->DefaultValue = TEXT("false");
        Connect(Remaining, FindPin(Stop, TEXT("Time")));
        F.Merge(Spawned->GetElsePin());
        F.Merge(Active->GetElsePin());
        F.Merge(ValidCloud->GetElsePin());
        F.Merge(Ready->GetElsePin());
        F.Merge(Have->GetElsePin());
        F.Merge(Found->GetElsePin());
        F.Done();
        F.Compile();
    }
    {
        Graph F(Master, TEXT("DOR495Terminal"), MT);
        F.VoidResult = true;
        auto* Shot = F.Input(TEXT("DestroyedActor"), MakeObjectPinType(Actor));
        F.Set(TEXT("DOR495Point"), F.Read(Actor, TEXT("K2_GetActorLocation"), Shot));
        auto* T = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("K2_SetTimer"));
        Connect(SelfPin(F.G, 0, 0), FindPin(T, TEXT("Object")));
        FindPin(T, TEXT("FunctionName"))->DefaultValue = TEXT("DOR495Coverage");
        Connect(F.Float(.04f), FindPin(T, TEXT("Time")));
        F.Done();
        F.Compile();
    }
    {
        Graph F(Master, TEXT("DOR495Launch"), MT);
        F.VoidResult = true;
        auto* Shot = F.Input(TEXT("Projectile"), MakeObjectPinType(Base));
        F.QuietRequire(F.IsValid(Shot));
        F.QuietRequire(F.Eq(DOR578ClassPath(F, Shot), F.Str(TEXT("/Game/WeaponsNTools/ChargeBlaster/PRJ_ChargedBlasterShot.PRJ_ChargedBlasterShot_C")), TEXT("EqualEqual_StrStr")));
        DOR164Bind(F, Actor, TEXT("OnDestroyed"), Shot, TEXT("DOR495Terminal"), true);
        DOR164Bind(F, Actor, TEXT("OnDestroyed"), Shot, TEXT("DOR495Terminal"));
        F.Done();
        F.Compile();
    }
    const FName SpreadDone(TEXT("DOR594Adjusted"));
    AddTypedVariable(Master, SpreadDone, MakeObjectPinType(Goo, true));
    {
        Graph F(Master, TEXT("DOR528Steer"), MT);
        F.VoidResult = true;
        auto* Shot = F.Cast(F.Input(TEXT("Projectile"), MakeObjectPinType(Base)), Cutter);
        F.QuietRequire(F.IsValid(Shot));
        auto* Movement = F.Component(Shot, Move);
        F.QuietRequire(F.IsValid(Movement));
        auto* Speed = F.Call(UKismetMathLibrary::StaticClass(), TEXT("VSize"));
        Connect(F.Field(Movement, UMovementComponent::StaticClass(), TEXT("Velocity")), FindPin(Speed, TEXT("A")));
        auto* Ratio = F.Math(TEXT("Divide_FloatFloat"), Speed->GetReturnValuePin(), F.Float(1000.f));
        F.QuietRequire(F.Math(TEXT("Greater_FloatFloat"), Ratio, F.Float(1.f)));
        F.Put(Shot, Cutter, TEXT("RotationSpeed"), F.Math(TEXT("Multiply_FloatFloat"), F.Float(1200.f), Ratio));
        F.Done();
        F.Compile();
    }
    {
        Graph F(Master, TEXT("DOR180Settled"), MT);
        F.VoidResult = true;
        auto* W = F.Input(TEXT("Weapon"), MakeObjectPinType(AItem::StaticClass()));
        auto* Code = F.Input(TEXT("PairCode"), MakeIntPinType());
        auto* Op = F.Input(TEXT("Operation"), MakeIntPinType());
        F.QuietRequire(F.Eq(Op, F.Int(0)));
        F.QuietRequire(F.IsValid(W));
        auto* Spread = F.Branch(F.Eq(Code, F.Int(594)));
        auto* Shotgun = F.Cast(W, Goo);
        F.QuietRequire(F.IsValid(Shotgun));
        F.QuietRequire(F.Not(F.Contains(F.Get(SpreadDone), Shotgun)));
        F.Append(F.Get(SpreadDone), Shotgun);
        for (auto Key : {TEXT("BuckShotSpreadV"), TEXT("BuckShotSpreadH")})
            F.Put(Shotgun, Goo, Key, F.Math(TEXT("Multiply_FloatFloat"), F.Field(Shotgun, Goo, Key), F.Float(3.f)));
        F.Done();
        F.Tail = Spread->GetElsePin();
        auto Bind = [&](int32 Index, const TCHAR* Fn)
        {
            auto* Pair = F.Branch(F.Eq(Code, F.Int(Index)));
            auto* L = F.Component(W, Launcher);
            F.QuietRequire(F.IsValid(L));
            DOR164Bind(F, Launcher, TEXT("OnProjectileSpawned"), L, Fn, true);
            DOR164Bind(F, Launcher, TEXT("OnProjectileSpawned"), L, Fn);
            F.Done();
            F.Tail = Pair->GetElsePin();
        };
        Bind(495, TEXT("DOR495Launch"));
        Bind(528, TEXT("DOR528Steer"));
        F.Done();
        F.Compile();
    }
    return Master->Status != BS_Error;
}
