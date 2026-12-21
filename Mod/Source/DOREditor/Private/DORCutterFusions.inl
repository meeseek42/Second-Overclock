namespace DORCutter
{
const TCHAR* CompileParent = TEXT("/Game/DORCutterCompileOnly/PRJ_LineCutter2");
const FName Initialized(TEXT("OnInitialized"));
const FName Arm(TEXT("DOR_CutterArm"));
const FName Drive(TEXT("DOR_CutterDrive"));

UBlueprint* MakeCompileParent(UClass* Master, UClass* Cutter, UClass* ProjectileBase)
{
    auto* Parent = CreateObjectBlueprint(CompileParent, TEXT("PRJ_LineCutter2"), Cutter);
    if (!Parent) return nullptr;
    AddTypedVariable(Parent, TEXT("ProjectileSlowdown"), MakeObjectPinType(UTimelineComponent::StaticClass()));
    const FName Empty(TEXT("DOR_CutterInitSignature"));
    FDOROrdinaryGraph F(Parent, Empty, Master);
    F.VoidResult = true;
    F.Done();
    F.Compile();
    if (!DOR578Event(Parent, ProjectileBase, Initialized, Empty)) return nullptr;
    return SaveBlueprint(Parent) ? Parent : nullptr;
}

void RunOn(FDOROrdinaryGraph& F, UClass* Class, const TCHAR* Name, UEdGraphPin* Target)
{
    auto* Call = F.Call(Class, Name);
    Connect(Target, FindPin(Call, UEdGraphSchema_K2::PN_Self));
}

bool AddInitialization(UBlueprint* Child, UClass* Parent)
{
    auto* Signature = Parent->FindFunctionByName(Initialized);
    if (!Signature || Signature->GetOuter() != Parent) return false;
    auto* G = FBlueprintEditorUtils::FindEventGraph(Child);
    auto* Event = AddNode<UK2Node_Event>(G, 0, 0);
    Event->EventReference.SetExternalMember(Initialized, Parent);
    Event->bOverrideFunction = true;
    Event->AllocateDefaultPins();
    auto* Super = AddNode<UK2Node_CallParentFunction>(G, 320, 0);
    Super->SetFromFunction(Signature);
    Super->AllocateDefaultPins();
    auto* Prepare = AddSelfCall(G, Arm, 640, 0);
    auto* Tick = AddNode<UK2Node_Event>(G, 0, 320);
    Tick->EventReference.SetExternalMember(TEXT("ReceiveTick"), AActor::StaticClass());
    Tick->bOverrideFunction = true;
    Tick->AllocateDefaultPins();
    auto* Update = AddSelfCall(G, Drive, 320, 320);
    return Connect(FindPin(Event, UEdGraphSchema_K2::PN_Then), Super->GetExecPin()) &&
        Connect(Super->GetThenPin(), Prepare->GetExecPin()) &&
        Connect(FindPin(Tick, UEdGraphSchema_K2::PN_Then), Update->GetExecPin()) &&
        Connect(FindPin(Tick, TEXT("DeltaSeconds")), FindPin(Update, TEXT("Step")));
}

bool BuildVariant(UClass* Master, UBlueprint* Compile, UClass* ProjectileBase,
                  UClass* Projectile, UClass* CutterWeapon, const FString& Leaf, bool bSteering)
{
    const TCHAR* Name = bSteering ? TEXT("PRJ_DOR_SteeringSpinningDeath") : TEXT("PRJ_DOR_VelocitySpinningDeath");
    auto* BP = CreateObjectBlueprint(FString(RuntimeRoot) / TEXT("AdaptedProjectiles/LineCutter") / Name, Name, Compile->GeneratedClass);
    if (!BP) return false;
    if (auto* UCS = FindFunctionGraph(BP, TEXT("UserConstructionScript")))
        FBlueprintEditorUtils::RemoveGraph(BP, UCS, EGraphRemoveFlags::MarkTransient);
    AddTypedVariable(BP, TEXT("DOR_CutterArmed"), MakeBoolPinType());
    AddTypedVariable(BP, TEXT("DOR_CutterStopped"), MakeBoolPinType());
    if (bSteering) AddTypedVariable(BP, TEXT("DOR_SteeringWeapon"), MakeObjectPinType(CutterWeapon));
    FKismetEditorUtilities::CompileBlueprint(BP);
    if (BP->Status == BS_Error) return false;
    auto* Movement = UProjectileMovementComponent::StaticClass();
    auto* Timeline = UTimelineComponent::StaticClass();
    auto* Math = UKismetMathLibrary::StaticClass();
    const float Speed = bSteering ? 500.f : 1750.f;
    {
        FDOROrdinaryGraph F(BP, Arm, Master);
        F.VoidResult = true;
        auto* Self = SelfPin(F.G, 0, 100);
        auto* Mover = F.Get(TEXT("MovementComponent"));
        F.Set(TEXT("DOR_CutterArmed"), nullptr, TEXT("false"));
        F.Set(TEXT("DOR_CutterStopped"), nullptr, TEXT("false"));
        F.QuietRequire(F.IsValid(Mover));
        if (bSteering)
        {
            F.Set(TEXT("DOR_SteeringWeapon"), F.Cast(F.Read(AActor::StaticClass(), TEXT("GetOwner"), Self), CutterWeapon));
            auto* NeedWeapon = F.Branch(F.Not(F.IsValid(F.Get(TEXT("DOR_SteeringWeapon")))));
            auto* Player = F.Cast(F.Read(AActor::StaticClass(), TEXT("GetInstigator"), Self), APlayerCharacter::StaticClass());
            auto* HavePlayer = F.Branch(F.IsValid(Player));
            F.Set(TEXT("DOR_SteeringWeapon"), F.Cast(F.Read(APlayerCharacter::StaticClass(), TEXT("GetEquippedItem"), Player), CutterWeapon));
            F.Merge(HavePlayer->GetElsePin());
            F.Merge(NeedWeapon->GetElsePin());
        }

        // The parent owns rotation, lifetime, hit timing and all beam growth.
        // The motion component applies our speed cap after the actor's update.
        auto* Prerequisite = F.Call(UActorComponent::StaticClass(), TEXT("AddTickPrerequisiteActor"));
        Connect(Mover, FindPin(Prerequisite, UEdGraphSchema_K2::PN_Self));
        Connect(Self, FindPin(Prerequisite, TEXT("PrerequisiteActor")));
        F.Put(Mover, Movement, TEXT("MaxSpeed"), F.Float(Speed));
        F.Set(TEXT("DOR_CutterArmed"), nullptr, TEXT("true"));
        F.Done();
        if (!F.VerifyForwardCall(TEXT("AddTickPrerequisiteActor"))) return false;
        F.Compile();
    }

    {
        FDOROrdinaryGraph F(BP, Drive, Master);
        F.VoidResult = true;
        auto* Step = F.Input(TEXT("Step"), MakeFloatPinType());
        auto* Self = SelfPin(F.G, 0, 100);
        F.QuietRequire(F.Get(TEXT("DOR_CutterArmed")));
        F.QuietRequire(F.Not(F.Or(F.Get(TEXT("IsDorment")), F.Get(TEXT("IsDead")))));
        F.QuietRequire(F.Not(F.Get(TEXT("DOR_CutterStopped"))));
        auto* Mover = F.Get(TEXT("MovementComponent"));
        F.QuietRequire(F.IsValid(Mover));

        auto* Slowdown = F.Get(TEXT("ProjectileSlowdown"));
        auto* HasTimeline = F.Branch(F.IsValid(Slowdown));
        auto* Playing = F.Branch(F.Read(Timeline, TEXT("IsPlaying"), Slowdown));
        RunOn(F, Timeline, TEXT("Stop"), Slowdown);
        F.Merge(Playing->GetElsePin());
        F.Merge(HasTimeline->GetElsePin());

        UEdGraphPin* StepSpeed = F.Float(Speed);
        UEdGraphPin* Continue = nullptr;
        if (bSteering)
        {
            auto* Weapon = F.Get(TEXT("DOR_SteeringWeapon"));
            auto* HasWeapon = F.Branch(F.IsValid(Weapon));
            Continue = F.Cache(TEXT("HoldingTrigger"), F.Field(Weapon, AItem::StaticClass(), TEXT("isUsing")));
            auto* Valid = F.Tail;
            F.Tail = HasWeapon->GetElsePin();
            F.Set(F.Variable(Continue), nullptr, TEXT("false"));
            F.Merge(Valid);
        }
        else
        {
            F.QuietRequire(F.Math(TEXT("Greater_FloatFloat"), Step, F.Float(0.f)));
            auto* Age = F.Cache(TEXT("Age"), F.Read(ProjectileBase, TEXT("GetGameTimeSinceActivation"), Self));
            auto* TimeAtStart = F.Math(TEXT("FMax"), F.Float(0.f), F.Math(TEXT("Subtract_FloatFloat"), Age, Step));
            auto* Remaining = F.Math(TEXT("Subtract_FloatFloat"), F.Float(0.4f), TimeAtStart);
            auto* Fraction = F.Math(TEXT("FMin"), F.Float(1.f), F.Math(TEXT("Divide_FloatFloat"), Remaining, Step));
            Continue = F.Math(TEXT("Greater_FloatFloat"), Remaining, F.Float(0.f));
            StepSpeed = F.Math(TEXT("Multiply_FloatFloat"), F.Float(Speed), Fraction);
        }
        auto* Moving = F.Branch(Continue);
        auto* Travel = F.Tail;
        F.Tail = Moving->GetElsePin();
        if (bSteering) RunOn(F, Projectile, TEXT("DisableHoming"), Self);
        RunOn(F, UMovementComponent::StaticClass(), TEXT("StopMovementImmediately"), Mover);
        F.Set(TEXT("DOR_CutterStopped"), nullptr, TEXT("true"));
        F.Done();

        F.Tail = Travel;
        auto* Velocity = F.Field(Mover, UMovementComponent::StaticClass(), TEXT("Velocity"));
        auto* Normalize = F.Call(Math, TEXT("Normal"));
        Connect(Velocity, FindPin(Normalize, TEXT("A")));
        auto* Length = F.Call(Math, TEXT("VSizeSquared"));
        Connect(Velocity, FindPin(Length, TEXT("A")));
        auto* Heading = F.Call(Math, TEXT("SelectVector"));
        Connect(Normalize->GetReturnValuePin(), FindPin(Heading, TEXT("A")));
        Connect(F.Read(AActor::StaticClass(), TEXT("GetActorForwardVector"), Self), FindPin(Heading, TEXT("B")));
        Connect(F.Math(TEXT("Greater_FloatFloat"), Length->GetReturnValuePin(), F.Float(1.f)), FindPin(Heading, TEXT("bPickA")));
        F.Put(Mover, Movement, TEXT("MaxSpeed"), StepSpeed);
        F.Put(Mover, UMovementComponent::StaticClass(), TEXT("Velocity"), F.Math(TEXT("Multiply_VectorFloat"), Heading->GetReturnValuePin(), StepSpeed));
        F.Done();
        if (!F.VerifyForwardCall(TEXT("Stop")) || !F.VerifyForwardCall(TEXT("StopMovementImmediately")) ||
            (bSteering && !F.VerifyForwardCall(TEXT("DisableHoming")))) return false;
        F.Compile();
    }
    return AddInitialization(BP, Compile->GeneratedClass) && SaveBlueprint(BP) &&
        DORBuildPGLProjectileSwitch(*Leaf, BP->GeneratedClass);
}

bool Build(UClass* Master, const TArray<TSharedPtr<FJsonObject>>& Pairs)
{
    UBlueprint* Parent = nullptr;
    const auto Cutter = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.LineCutterProjectile"));
    const auto Projectile = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.Projectile"));
    const auto ProjectileBase = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.ProjectileBase"));
    const auto CutterWeapon = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.LineCutter"));
    for (const auto& Row : Pairs)
    {
        const TSharedPtr<FJsonObject>* Spec = nullptr;
        if (!Row->TryGetObjectField(TEXT("spinningDeathMotion"), Spec)) continue;
        if (!Cutter || !Projectile || !ProjectileBase || !CutterWeapon) return false;
        if (!Parent) Parent = MakeCompileParent(Master, Cutter, ProjectileBase);
        if (!Parent) return false;
        const auto Package = FPackageName::ObjectPathToPackageName((*Spec)->GetStringField(TEXT("leafObjectPath")));
        if (!BuildVariant(Master, Parent, ProjectileBase, Projectile, CutterWeapon, Package,
                          (*Spec)->GetStringField(TEXT("mode")) == TEXT("steering"))) return false;
    }
    return true;
}
}
