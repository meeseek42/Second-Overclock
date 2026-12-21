namespace DORBoomstick
{
const TCHAR* CompileParent = TEXT("/Game/DORBoomstickCompileOnly/PRJ_HighPressureRounds");
const FName Initialized(TEXT("OnInitialized"));
const FName ScaleDamage(TEXT("DOR_ScaleStuffedShockwave"));
const FName Explode(TEXT("Explode"));
const FName Contact(TEXT("OnPenetrated"));
const FName Sweep(TEXT("DOR_SweepNarrowWave"));
const FName Damaged(TEXT("DOR_NarrowVictims"));
const FName BeginNarrow(TEXT("DOR_BeginNarrowWave"));
const FName BeginElectric(TEXT("DOR_BeginElectricWave"));
const FName EndWave(TEXT("DOR_EndWave"));
const FName ContactGate(TEXT("DOR_AcceptNarrowContact"));
const FName FieldRef(TEXT("DOR_Ellipse"));
const FName ShotRotation(TEXT("DOR_ShotRotation"));
using Graph = FDOROrdinaryGraph;
using Pin = UEdGraphPin*;

UBlueprint* MakeCompileParent(UClass* Master, UClass* Projectile, UClass* ProjectileBase, UClass* Damage)
{
    auto* BP = CreateObjectBlueprint(CompileParent, TEXT("PRJ_HighPressureRounds"), Projectile);
    if (!BP) return nullptr;
    AddTypedVariable(BP, TEXT("ExplosionDamage"), MakeObjectPinType(Damage));
    AddTypedVariable(BP, TEXT("Damage"), MakeObjectPinType(Damage));
    auto* Niagara = LoadObject<UClass>(nullptr, TEXT("/Script/Niagara.NiagaraComponent"));
    if (!Niagara) return nullptr;
    AddTypedVariable(BP, TEXT("NS_HighPressure_Proj"), MakeObjectPinType(Niagara));
    AddTypedVariable(BP, TEXT("MeshOuter"), MakeObjectPinType(UStaticMeshComponent::StaticClass()));
    AddTypedVariable(BP, TEXT("MeshInner"), MakeObjectPinType(UStaticMeshComponent::StaticClass()));
    AddTypedVariable(BP, TEXT("LastLocation"), MakeStructPinType(TBaseStructure<FVector>::Get()));
    AddTypedVariable(BP, TEXT("SweepActive"), MakeBoolPinType());
    for (auto Name : {TEXT("PulseTick"), TEXT("PulsePhase"), TEXT("BlockingRadius")})
        AddTypedVariable(BP, Name, MakeFloatPinType());
    // All three stock termination sites and the penetration handler use local
    // virtual dispatch. Keep parameter names, types and order identical.
    {
        Graph End(BP, Explode, Master);
        End.VoidResult = true;
        End.Input(TEXT("Location"), MakeStructPinType(TBaseStructure<FVector>::Get()));
        End.Input(TEXT("Normal"), MakeStructPinType(TBaseStructure<FVector>::Get()));
        End.Done();
        End.Compile();
    }
    const FName Empty(TEXT("DOR_ShockwaveInitSignature"));
    FDOROrdinaryGraph F(BP, Empty, Master);
    F.VoidResult = true;
    F.Done();
    F.Compile();
    if (!DOR578Event(BP, ProjectileBase, Initialized, Empty) ||
        !DOR578Event(BP, ProjectileBase, Contact, Empty)) return nullptr;
    return SaveBlueprint(BP) ? BP : nullptr;
}

bool CallAfterInitialization(UBlueprint* Child, UBlueprint* Parent, FName Function)
{
    auto* Signature = Parent->GeneratedClass->FindFunctionByName(Initialized);
    if (!Signature || Signature->GetOuter() != Parent->GeneratedClass) return false;
    auto* G = FBlueprintEditorUtils::FindEventGraph(Child);
    auto* Event = AddNode<UK2Node_Event>(G, 0, 0);
    Event->EventReference.SetExternalMember(Initialized, Parent->GeneratedClass);
    Event->bOverrideFunction = true;
    Event->AllocateDefaultPins();
    auto* Super = AddNode<UK2Node_CallParentFunction>(G, 320, 0);
    Super->SetFromFunction(Signature);
    Super->AllocateDefaultPins();
    auto* Update = AddSelfCall(G, Function, 640, 0);
    return Connect(FindPin(Event, UEdGraphSchema_K2::PN_Then), Super->GetExecPin()) &&
        Connect(Super->GetThenPin(), Update->GetExecPin());
}

bool AddStuffedScale(UBlueprint* BP, UClass* Master, UClass* Weapon, UClass* Damage, UItemUpgrade* LoadedShells)
{
    FDOROrdinaryGraph F(BP, ScaleDamage, Master);
    F.VoidResult = true;
    auto* Self = SelfPin(F.G, 0, 100);
    F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Self));
    auto* Shooter = F.Cache(TEXT("Shooter"), F.Cast(F.Read(AActor::StaticClass(), TEXT("GetInstigator"), Self), APlayerCharacter::StaticClass()));
    F.QuietRequire(F.IsValid(Shooter));
    auto* Source = F.Cache(TEXT("Source"), F.Cast(F.Read(AActor::StaticClass(), TEXT("GetOwner"), Self), Weapon));
    auto* NeedWeapon = F.Branch(F.Not(F.IsValid(Source)));
    F.Set(F.Variable(Source), F.Cast(F.Read(APlayerCharacter::StaticClass(), TEXT("GetEquippedItem"), Shooter), Weapon));
    F.Merge(NeedWeapon->GetElsePin());
    F.QuietRequire(F.IsValid(Source));

    auto* Blast = F.Get(TEXT("ExplosionDamage"));
    auto* Primary = F.Field(Source, Weapon, TEXT("DamageComponent"));
    auto* Secondary = F.Field(Source, Weapon, TEXT("ShockWaveDamageComponent"));
    F.QuietRequire(F.And(F.IsValid(Blast), F.And(F.IsValid(Primary), F.IsValid(Secondary))));
    auto* State = F.Cache(TEXT("State"), F.Read(APlayerCharacter::StaticClass(), TEXT("GetPlayerState"), Shooter));
    F.QuietRequire(F.IsValid(State));
    auto* Class = F.Call(UGameplayStatics::StaticClass(), TEXT("GetObjectClass"));
    Connect(Source, FindPin(Class, TEXT("Object")));
    auto* ActorClass = AddNode<UK2Node_ClassDynamicCast>(F.G, 0, 0);
    ActorClass->TargetType = AActor::StaticClass();
    ActorClass->SetPurity(true);
    ActorClass->AllocateDefaultPins();
    ForcePinType(ActorClass->GetCastSourcePin(), MakeClassPinType(UObject::StaticClass()));
    if (!Connect(Class->GetReturnValuePin(), ActorClass->GetCastSourcePin())) return false;
    auto* Equipped = F.Call(UUpgradableGearComponent::StaticClass(), TEXT("GetEquippedUpgrades"));
    if (!Connect(ActorClass->GetCastResultPin(), FindPin(Equipped, TEXT("itemClass")))) return false;
    Connect(State, FindPin(Equipped, TEXT("Player")));
    auto* Contains = F.Array(TEXT("Array_Contains"), Equipped->GetReturnValuePin());
    FindPin(Contains, TEXT("ItemToFind"))->DefaultObject = LoadedShells;
    auto* PelletCount = F.Call(UKismetMathLibrary::StaticClass(), TEXT("SelectFloat"));
    FindPin(PelletCount, TEXT("A"))->DefaultValue = TEXT("11");
    FindPin(PelletCount, TEXT("B"))->DefaultValue = TEXT("8");
    Connect(Contains->GetReturnValuePin(), FindPin(PelletCount, TEXT("bPickA")));

    // The physical pellet upgrades were replaced with this ratio. Use the
    // unmodified-by-Stuffed live primary damage and the stock equipped mod.
    auto* Pellets = F.Cache(TEXT("Pellets"), PelletCount->GetReturnValuePin());
    auto* PelletDamage = F.Cache(TEXT("PelletDamage"), F.Field(Primary, Damage, TEXT("Damage")));
    F.QuietRequire(F.Math(TEXT("Greater_FloatFloat"), PelletDamage, F.Float(0.f)));
    auto* Base = F.Math(TEXT("Multiply_FloatFloat"), Pellets, PelletDamage);
    auto* Packed = F.Math(TEXT("Multiply_FloatFloat"), F.Math(TEXT("Add_FloatFloat"), Pellets, F.Float(1.f)),
        F.Math(TEXT("Add_FloatFloat"), PelletDamage, F.Float(1.f)));
    auto* Ratio = F.Math(TEXT("Divide_FloatFloat"), Packed, Base);
    F.Put(Blast, Damage, TEXT("RadialDamage"), F.Math(TEXT("Multiply_FloatFloat"),
        F.Field(Secondary, Damage, TEXT("RadialDamage")), Ratio));
    F.Done();
    F.Compile();
    return BP->Status != BS_Error;
}

bool BuildLauncher(const FString& LeafPackage, UClass* ChildProjectile, const FString& Variant)
{
    auto* LauncherType = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.ProjectileLauncherComponent"));
    auto* UpgradeType = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.WeaponFireComponentUpgrade"));
    auto* Projectile = LauncherType ? FindFProperty<FClassProperty>(LauncherType, TEXT("ProjectileClass")) : nullptr;
    auto* FireComponent = UpgradeType ? FindFProperty<FClassProperty>(UpgradeType, TEXT("WeaponFireComponentClass")) : nullptr;
    if (!Projectile || !FireComponent || !ChildProjectile->IsChildOf(Projectile->MetaClass)) return false;

    const FString Name = TEXT("BP_DOR_ShockwaveLauncher_") + Variant;
    auto* Launcher = CreateObjectBlueprint(FString(RuntimeRoot) / TEXT("AdaptedComponents/SawedOffShotgun") / Name, *Name, LauncherType);
    if (!Launcher) return false;
    FKismetEditorUtilities::CompileBlueprint(Launcher);
    if (Launcher->Status == BS_Error || !Launcher->GeneratedClass->IsChildOf(FireComponent->MetaClass)) return false;
    Projectile->SetObjectPropertyValue_InContainer(Launcher->GeneratedClass->GetDefaultObject(), ChildProjectile);
    if (!SaveAsset(Launcher->GetOutermost(), Launcher)) return false;

    DeleteGeneratedFile(LeafPackage);
    auto* Package = CreatePackage(*LeafPackage);
    const FName LeafName(*FPackageName::GetShortName(LeafPackage));
    auto* Leaf = NewObject<UItemUpgrade>(Package, UpgradeType, LeafName, RF_Public | RF_Standalone);
    if (!Leaf) return false;
    FireComponent->SetObjectPropertyValue_InContainer(Leaf, Launcher->GeneratedClass);
    FAssetRegistryModule::AssetCreated(Leaf);
    return SaveAsset(Package, Leaf);
}

Pin Position(Graph& F, Pin Actor)
{
    return F.Read(AActor::StaticClass(), TEXT("K2_GetActorLocation"), Actor);
}

Pin Square(Graph& F, Pin Value)
{
    return F.Math(TEXT("Multiply_FloatFloat"), Value, Value);
}

// Local X follows the shot. Reweight only Y. The stock penetration sweep has
// already tested X along its path, so its cross-section uses just Y and Z.
Pin DistanceSquared(Graph& F, Pin Center, Pin Point, Pin Rotation, float Width, bool bSwept = false)
{
    auto* Local = F.Call(UKismetMathLibrary::StaticClass(), TEXT("LessLess_VectorRotator"));
    Connect(F.Math(TEXT("Subtract_VectorVector"), Point, Center), FindPin(Local, TEXT("A")));
    Connect(Rotation, FindPin(Local, TEXT("B")));
    auto* XYZ = F.Call(UKismetMathLibrary::StaticClass(), TEXT("BreakVector"));
    Connect(Local->GetReturnValuePin(), FindPin(XYZ, TEXT("InVec")));
    auto* Side = F.Math(TEXT("Multiply_FloatFloat"), FindPin(XYZ, TEXT("Y")), F.Float(1.f / Width));
    auto* Cross = F.Math(TEXT("Add_FloatFloat"), Square(F, Side), Square(F, FindPin(XYZ, TEXT("Z"))));
    return bSwept ? Cross : F.Math(TEXT("Add_FloatFloat"), Cross, Square(F, FindPin(XYZ, TEXT("X"))));
}

// Resolve the custom AIPawn channel through the project's collision profile
// at generation time. Shared by sphere overlaps and full-span sweeps.
void TargetObjectTypes(Graph& F, Pin Types, bool bTerrain = false)
{
    auto ArrayType = Types->PinType;
    ArrayType.bIsReference = ArrayType.bIsConst = false;
    auto ItemType = ArrayType;
    ItemType.ContainerType = EPinContainerType::None;
    // The original blocking sweep uses ObjectTypeQuery1 and 5.
    const TArray<ECollisionChannel> Channels = bTerrain ? TArray<ECollisionChannel>{ECC_WorldStatic, ECC_Vehicle}
        : TArray<ECollisionChannel>{ECC_Pawn, ECC_GameTraceChannel4, ECC_WorldDynamic,
        ECC_PhysicsBody, ECC_Destructible, ECC_Vehicle, ECC_WorldStatic};
    auto* Values = AddNode<UK2Node_MakeArray>(F.G, 0, 0);
    Values->NumInputs = Channels.Num();
    Values->AllocateDefaultPins();
    ForcePinType(Values->GetOutputPin(), ArrayType);
    Connect(Values->GetOutputPin(), Types);
    for (int32 I = 0; I < Channels.Num(); ++I)
    {
        auto* Item = FindPin(Values, *FString::Printf(TEXT("[%d]"), I));
        ForcePinType(Item, ItemType);
        Item->DefaultValue = StaticEnum<EObjectTypeQuery>()->GetNameStringByValue(UEngineTypes::ConvertToObjectType(Channels[I]));
    }
}

Pin Candidates(Graph& F, Pin Center, Pin Radius)
{
    auto* Query = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("SphereOverlapActors"));
    Connect(Center, FindPin(Query, TEXT("SpherePos")));
    Connect(Radius, FindPin(Query, TEXT("SphereRadius")));
    TargetObjectTypes(F, FindPin(Query, TEXT("ObjectTypes")));
    return FindPin(Query, TEXT("OutActors"));
}

void CaptureDirection(Graph& F, Pin Self)
{
    auto* Velocity = F.Read(AActor::StaticClass(), TEXT("GetVelocity"), Self);
    auto* Speed = F.Call(UKismetMathLibrary::StaticClass(), TEXT("VSizeSquared"));
    Connect(Velocity, FindPin(Speed, TEXT("A")));
    auto* Moving = F.Branch(F.Math(TEXT("Greater_FloatFloat"), Speed->GetReturnValuePin(), F.Float(1.f)));
    auto* Aim = F.Call(UKismetMathLibrary::StaticClass(), TEXT("MakeRotFromX"));
    Connect(Velocity, FindPin(Aim, TEXT("X")));
    F.Set(ShotRotation, Aim->GetReturnValuePin());
    auto* Ready = F.Tail;
    F.Tail = Moving->GetElsePin();
    F.Set(ShotRotation, F.Read(AActor::StaticClass(), TEXT("K2_GetActorRotation"), Self));
    F.Merge(Ready);
}

// Large bodies may intersect the wave even when their pivots lie above or
// below it. Prefer the actual collision surface where simple geometry exists.
Pin BodyPoint(Graph& F, Pin Center, Pin Target, Pin Component, Pin Fallback = nullptr)
{
    auto* Point = F.Cache(TEXT("BodyPoint"), Fallback ? Fallback : Position(F, Target));
    auto* Valid = F.Branch(F.IsValid(Component));
    auto* Nearest = F.Call(UPrimitiveComponent::StaticClass(), TEXT("GetClosestPointOnCollision"));
    Connect(Component, FindPin(Nearest, UEdGraphSchema_K2::PN_Self));
    Connect(Center, FindPin(Nearest, TEXT("Point")));
    auto* Surface = F.Branch(F.Math(TEXT("Greater_FloatFloat"), Nearest->GetReturnValuePin(), F.Float(0.f)));
    F.Set(F.Variable(Point), FindPin(Nearest, TEXT("OutPointOnBody")));
    F.Merge(Surface->GetElsePin());
    F.Merge(Valid->GetElsePin());
    return Point;
}

// Gate the complete penetration event. The stock graph independently calls
// DoDamageLogic and DoPenetrateLogic, then sets bCancelPenetration.
bool AddNarrowMotion(UBlueprint* BP, UClass* Master)
{
    UClass* Parent = BP->ParentClass;
    auto* Signature = Parent->FindFunctionByName(Contact);
    if (!Signature || Signature->GetOuter() != Parent) return false;
    auto* G = FBlueprintEditorUtils::FindEventGraph(BP);
    auto* Event = AddNode<UK2Node_Event>(G, 0, 0);
    Event->EventReference.SetExternalMember(Contact, Parent);
    Event->bOverrideFunction = true;
    Event->AllocateDefaultPins();
    auto* Check = AddSelfCall(G, ContactGate, 300, 0);
    auto* Accept = AddNode<UK2Node_IfThenElse>(G, 600, 0);
    Accept->AllocateDefaultPins();
    auto* Original = AddNode<UK2Node_CallParentFunction>(G, 900, 0);
    Original->SetFromFunction(Signature);
    Original->AllocateDefaultPins();
    if (!Connect(FindPin(Event, UEdGraphSchema_K2::PN_Then), Check->GetExecPin()) ||
        !Connect(FindPin(Event, TEXT("HitResult")), FindPin(Check, TEXT("Hit"))) ||
        !Connect(Check->GetThenPin(), Accept->GetExecPin()) ||
        !Connect(Check->GetReturnValuePin(), Accept->GetConditionPin()) ||
        !Connect(Accept->GetThenPin(), Original->GetExecPin())) return false;
    for (auto Name : {TEXT("PredictedPenetration"), TEXT("HitResult")})
        if (!Connect(FindPin(Event, Name), FindPin(Original, Name))) return false;

    Graph F(BP, Sweep, Master);
    F.VoidResult = true;
    auto* Step = F.Input(TEXT("Step"), MakeFloatPinType());
    auto* Self = SelfPin(F.G, 0, 0);
    F.QuietRequire(F.Not(F.Get(TEXT("DOR_Ended"))));
    // Stock Tick writes the inner pulse every frame. Keep its phase and
    // the independent PRJ_Grow timeline, compress only local Y.
    auto* Phase = F.Get(TEXT("PulsePhase"));
    F.Set(TEXT("PulseTick"), F.Math(TEXT("Percent_FloatFloat"),
        F.Math(TEXT("Add_FloatFloat"), Step, F.Get(TEXT("PulseTick"))), Phase));
    auto* Size = F.Math(TEXT("Divide_FloatFloat"), F.Get(TEXT("PulseTick")), Phase);
    auto* Scale = F.Call(UKismetMathLibrary::StaticClass(), TEXT("MakeVector"));
    for (auto Axis : {TEXT("X"), TEXT("Z")}) Connect(Size, FindPin(Scale, Axis));
    Connect(F.Math(TEXT("Multiply_FloatFloat"), Size, F.Float(.5f)), FindPin(Scale, TEXT("Y")));
    auto* Inner = F.Call(USceneComponent::StaticClass(), TEXT("SetRelativeScale3D"));
    Connect(F.Get(TEXT("MeshInner")), FindPin(Inner, UEdGraphSchema_K2::PN_Self));
    Connect(Scale->GetReturnValuePin(), FindPin(Inner, TEXT("NewScale3D")));
    F.QuietRequire(F.Get(TEXT("SweepActive")));
    auto* Radius = F.Get(TEXT("BlockingRadius"));
    auto* Probe = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("SphereTraceMultiForObjects"));
    Connect(F.Get(TEXT("LastLocation")), FindPin(Probe, TEXT("Start")));
    Connect(Position(F, Self), FindPin(Probe, TEXT("End")));
    Connect(Radius, FindPin(Probe, TEXT("Radius")));
    TargetObjectTypes(F, FindPin(Probe, TEXT("ObjectTypes")), true);
    FindPin(Probe, TEXT("DrawDebugType"))->DefaultValue = TEXT("None");
    FindPin(Probe, TEXT("bIgnoreSelf"))->DefaultValue = TEXT("true");
    F.Set(TEXT("LastLocation"), Position(F, Self));
    // A rejected side contact must not hide a later accepted terrain hit.
    auto* Loop = F.Each(FindPin(Probe, TEXT("OutHits")));
    auto* Hit = F.Call(UGameplayStatics::StaticClass(), TEXT("BreakHitResult"));
    Connect(FindPin(Loop, TEXT("Array Element")), FindPin(Hit, TEXT("Hit")));
    auto* Center = FindPin(Hit, TEXT("Location"));
    auto* Point = F.Cache(TEXT("TerrainPoint"), FindPin(Hit, TEXT("ImpactPoint")));
    // A rejected side plane may be an initial overlap on the following
    // frame, whose ImpactPoint equals Location. Use the actual nearest
    // surface, or the separation normal on complex terrain without one.
    auto* Inside = F.Branch(FindPin(Hit, TEXT("bInitialOverlap")));
    auto* Boundary = F.Math(TEXT("Subtract_VectorVector"), Center,
        F.Math(TEXT("Multiply_VectorFloat"), FindPin(Hit, TEXT("Normal")), Radius));
    F.Set(F.Variable(Point), BodyPoint(F, Center, FindPin(Hit, TEXT("HitActor")),
        FindPin(Hit, TEXT("HitComponent")), Boundary));
    F.Merge(Inside->GetElsePin());
    auto* Cross = DistanceSquared(F, Center, Point, F.Get(ShotRotation), .5f, true);
    F.Branch(F.And(F.Not(F.Get(TEXT("DOR_Ended"))), F.Math(TEXT("LessEqual_FloatFloat"), Cross, Square(F, Radius))));
    auto* Move = F.Call(AActor::StaticClass(), TEXT("K2_SetActorLocation"));
    Connect(Self, FindPin(Move, UEdGraphSchema_K2::PN_Self));
    Connect(Center, FindPin(Move, TEXT("NewLocation")));
    auto* End = F.Self(Explode);
    Connect(Center, FindPin(End, TEXT("Location")));
    Connect(FindPin(Hit, TEXT("Normal")), FindPin(End, TEXT("Normal")));
    F.Tail = FindPin(Loop, TEXT("Completed"));
    F.Done();
    F.Compile();
    auto* Tick = AddNode<UK2Node_Event>(G, 0, 320);
    Tick->EventReference.SetExternalMember(TEXT("ReceiveTick"), AActor::StaticClass());
    Tick->bOverrideFunction = true;
    Tick->AllocateDefaultPins();
    auto* Update = AddSelfCall(G, Sweep, 320, 320);
    return Connect(FindPin(Tick, UEdGraphSchema_K2::PN_Then), Update->GetExecPin()) &&
        Connect(FindPin(Tick, TEXT("DeltaSeconds")), FindPin(Update, TEXT("Step")));
}

bool AddNarrow(UBlueprint* BP, UClass* Master, UClass* Damage, UClass* Weapon)
{
    auto* Health = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.HealthComponentBase"));
    if (!Health) return false;
    AddTypedVariable(BP, TEXT("DOR_BlastInput"), MakeFloatPinType());
    AddTypedVariable(BP, TEXT("DOR_BaseContact"), MakeFloatPinType());
    AddTypedVariable(BP, TEXT("DOR_HasContactBase"), MakeBoolPinType());
    AddTypedVariable(BP, Damaged, MakeObjectPinType(AActor::StaticClass(), true));
    FKismetEditorUtilities::CompileBlueprint(BP);
    {
        Graph F(BP, BeginNarrow, Master);
        F.VoidResult = true;
        auto* Self = SelfPin(F.G, 0, 0);
        CaptureDirection(F, Self);
        F.Set(TEXT("DOR_Ended"), nullptr, TEXT("false"));
        for (auto* Name : {TEXT("MeshOuter"), TEXT("MeshInner"), TEXT("NS_HighPressure_Proj")})
        {
            auto* Scale = F.Call(USceneComponent::StaticClass(), TEXT("SetRelativeScale3D"));
            Connect(F.Get(Name), FindPin(Scale, UEdGraphSchema_K2::PN_Self));
            FindPin(Scale, TEXT("NewScale3D"))->DefaultValue = TEXT("1,0.5,1");
        }
        F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Self));
        auto* Direct = F.Get(TEXT("Damage"));
        auto* First = F.Branch(F.Not(F.Get(TEXT("DOR_HasContactBase"))));
        F.Set(TEXT("DOR_BaseContact"), F.Field(Direct, Damage, TEXT("Damage")));
        F.Set(TEXT("DOR_HasContactBase"), nullptr, TEXT("true"));
        F.Merge(First->GetElsePin());
        F.Put(Direct, Damage, TEXT("Damage"), F.Math(TEXT("Multiply_FloatFloat"), F.Get(TEXT("DOR_BaseContact")), F.Float(2.f)));
        auto* Blast = F.Get(TEXT("ExplosionDamage"));
        auto* Source = F.Cache(TEXT("Source"), F.Cast(F.Read(AActor::StaticClass(), TEXT("GetOwner"), Self), Weapon));
        auto* NeedWeapon = F.Branch(F.Not(F.IsValid(Source)));
        auto* Player = F.Cast(F.Read(AActor::StaticClass(), TEXT("GetInstigator"), Self), APlayerCharacter::StaticClass());
        auto* Shooter = F.Branch(F.IsValid(Player));
        F.Set(F.Variable(Source), F.Cast(F.Read(APlayerCharacter::StaticClass(), TEXT("GetEquippedItem"), Player), Weapon));
        F.Merge(Shooter->GetElsePin());
        F.Merge(NeedWeapon->GetElsePin());
        F.Set(TEXT("DOR_BlastInput"), F.Field(Blast, Damage, TEXT("RadialDamage")));
        auto* ValidWeapon = F.Branch(F.IsValid(Source));
        auto* Secondary = F.Field(Source, Weapon, TEXT("ShockWaveDamageComponent"));
        auto* ValidSecondary = F.Branch(F.IsValid(Secondary));
        F.Set(TEXT("DOR_BlastInput"), F.Field(Secondary, Damage, TEXT("RadialDamage")));
        F.Merge(ValidSecondary->GetElsePin());
        F.Merge(ValidWeapon->GetElsePin());
        F.Set(TEXT("DOR_BlastInput"), F.Math(TEXT("Multiply_FloatFloat"), F.Get(TEXT("DOR_BlastInput")), F.Float(2.f)));
        F.Done();
        F.Compile();
    }
    {
        Graph F(BP, ContactGate, Master);
        auto* Hit = F.Input(TEXT("Hit"), MakeStructPinType(TBaseStructure<FHitResult>::Get()));
        F.QuietRequire(F.Not(F.Get(TEXT("DOR_Ended"))));
        auto* Split = F.Call(UGameplayStatics::StaticClass(), TEXT("BreakHitResult"));
        Connect(Hit, FindPin(Split, TEXT("Hit")));
        auto* Target = FindPin(Split, TEXT("HitActor"));
        F.QuietRequire(F.IsValid(Target));
        auto* Radius = F.Read(USphereComponent::StaticClass(), TEXT("GetScaledSphereRadius"), F.Get(TEXT("CollisionComponent")));
        auto* Center = FindPin(Split, TEXT("Location"));
        auto* Point = F.Cache(TEXT("ContactPoint"), FindPin(Split, TEXT("ImpactPoint")));
        auto* Overlap = F.Branch(FindPin(Split, TEXT("bInitialOverlap")));
        F.Set(F.Variable(Point), BodyPoint(F, Center, Target, FindPin(Split, TEXT("HitComponent"))));
        F.Merge(Overlap->GetElsePin());
        auto* Cross = DistanceSquared(F, Center, Point, F.Get(ShotRotation), .5f, true);
        F.Return(F.Math(TEXT("LessEqual_FloatFloat"), Cross, Square(F, Radius)));
        F.Compile();
    }
    {
        Graph F(BP, TEXT("DOR_NarrowBlastTarget"), Master);
        F.VoidResult = true;
        auto* Body = F.Input(TEXT("Body"), MakeObjectPinType(UPrimitiveComponent::StaticClass()));
        auto* Center = F.Input(TEXT("Center"), MakeStructPinType(TBaseStructure<FVector>::Get()));
        F.QuietRequire(F.IsValid(Body));
        auto* Response = F.Call(UPrimitiveComponent::StaticClass(), TEXT("GetCollisionResponseToChannel"));
        Connect(Body, FindPin(Response, UEdGraphSchema_K2::PN_Self));
        FindPin(Response, TEXT("Channel"))->DefaultValue = TEXT("ECC_GameTraceChannel8"); // RadialCheck
        auto* Eligible = F.Call(UKismetMathLibrary::StaticClass(), TEXT("NotEqual_ByteByte"));
        if (!Connect(Response->GetReturnValuePin(), FindPin(Eligible, TEXT("A")))) return false;
        FindPin(Eligible, TEXT("B"))->DefaultValue = FString::FromInt(ECR_Ignore);
        F.QuietRequire(Eligible->GetReturnValuePin());
        auto* Target = F.Read(UActorComponent::StaticClass(), TEXT("GetOwner"), Body);
        F.QuietRequire(F.IsValid(Target));
        F.QuietRequire(F.Not(F.Contains(F.Get(Damaged), Target)));
        // Stock ExplosionDamage has zero friendly and self modifiers.
        F.QuietRequire(F.Not(F.IsValid(F.Cast(Target, APlayerCharacter::StaticClass()))));
        auto* HP = F.Cache(TEXT("HP"), F.Component(Target, Health));
        F.QuietRequire(F.IsValid(HP));
        F.QuietRequire(F.Read(Health, TEXT("IsAlive"), HP));
        auto* Blast = F.Get(TEXT("ExplosionDamage"));
        auto* Radius = F.Field(Blast, Damage, TEXT("DamageRadius"));
        auto* Point = BodyPoint(F, Center, Target, Body);
        auto* Dist = F.Cache(TEXT("Metric"), DistanceSquared(F, Center, Point, F.Get(ShotRotation), .5f));
        F.QuietRequire(F.Math(TEXT("LessEqual_FloatFloat"), Dist, Square(F, Radius)));
        // Use the same physical blockers as the flying wave. Exclude an
        // accepted body only after it passes occlusion, so a different
        // exposed part of a large actor can still receive the blast once.
        auto* Cover = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("LineTraceSingleForObjects"));
        Connect(Center, FindPin(Cover, TEXT("Start")));
        Connect(Point, FindPin(Cover, TEXT("End")));
        TargetObjectTypes(F, FindPin(Cover, TEXT("ObjectTypes")), true);
        FindPin(Cover, TEXT("bIgnoreSelf"))->DefaultValue = TEXT("true");
        FindPin(Cover, TEXT("DrawDebugType"))->DefaultValue = TEXT("None");
        auto* Split = F.Call(UGameplayStatics::StaticClass(), TEXT("BreakHitResult"));
        Connect(FindPin(Cover, TEXT("OutHit")), FindPin(Split, TEXT("Hit")));
        F.QuietRequire(F.Or(F.Not(Cover->GetReturnValuePin()), F.Same(FindPin(Split, TEXT("HitActor")), Target)));
        F.Append(F.Get(Damaged), Target);
        auto* Root = F.Call(UKismetMathLibrary::StaticClass(), TEXT("Sqrt"));
        Connect(Dist, FindPin(Root, TEXT("A")));
        auto* Scale = F.Call(UKismetMathLibrary::StaticClass(), TEXT("MapRangeClamped"));
        Connect(Root->GetReturnValuePin(), FindPin(Scale, TEXT("Value")));
        Connect(F.Field(Blast, Damage, TEXT("MaxDamageRadius")), FindPin(Scale, TEXT("InRangeA")));
        Connect(Radius, FindPin(Scale, TEXT("InRangeB")));
        FindPin(Scale, TEXT("OutRangeA"))->DefaultValue = TEXT("1");
        Connect(F.Field(Blast, Damage, TEXT("MinDamagePct")), FindPin(Scale, TEXT("OutRangeB")));
        F.Put(Blast, Damage, TEXT("Damage"), F.Math(TEXT("Multiply_FloatFloat"), F.Get(TEXT("DOR_BlastInput")), Scale->GetReturnValuePin()));
        auto* Hit = F.Call(Damage, TEXT("DamageTarget"));
        Connect(Blast, FindPin(Hit, UEdGraphSchema_K2::PN_Self));
        Connect(Target, FindPin(Hit, TEXT("Target")));
        Connect(Center, FindPin(Hit, TEXT("Location")));
        Connect(Body, FindPin(Hit, TEXT("HitComponent")));
        FindPin(Hit, TEXT("BoneIndex"))->DefaultValue = TEXT("-1");
        F.Done();
        F.Compile();
    }
    {
        Graph F(BP, EndWave, Master);
        F.VoidResult = true;
        auto* Center = F.Input(TEXT("Center"), MakeStructPinType(TBaseStructure<FVector>::Get()));
        F.QuietRequire(F.Not(F.Get(TEXT("DOR_Ended"))));
        F.Set(TEXT("DOR_Ended"), nullptr, TEXT("true"));
        auto* Blast = F.Get(TEXT("ExplosionDamage"));
        // DamageOnly has no target whitelist. Suppress the spherical query on
        // this shot and use its own component for each accepted actor. Leave
        // effects, timer shutdown and disposal to the original Explode.
        F.Put(Blast, Damage, TEXT("UseAreaOfEffect"), nullptr, TEXT("false"));
        F.Put(Blast, Damage, TEXT("RadialDamage"), F.Float(0.f));
        F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), SelfPin(F.G, 0, 0)));
        F.Put(Blast, Damage, TEXT("DamageClass"), F.Field(Blast, Damage, TEXT("RadialDamageClass")));
        F.Array(TEXT("Array_Clear"), F.Get(Damaged));
        auto* Query = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("SphereOverlapComponents"));
        Connect(Center, FindPin(Query, TEXT("SpherePos")));
        Connect(F.Field(Blast, Damage, TEXT("DamageRadius")), FindPin(Query, TEXT("SphereRadius")));
        TargetObjectTypes(F, FindPin(Query, TEXT("ObjectTypes")));
        auto* Loop = F.Each(FindPin(Query, TEXT("OutComponents")));
        auto* Apply = F.Self(TEXT("DOR_NarrowBlastTarget"));
        Connect(FindPin(Loop, TEXT("Array Element")), FindPin(Apply, TEXT("Body")));
        Connect(Center, FindPin(Apply, TEXT("Center")));
        F.Tail = FindPin(Loop, TEXT("Completed"));
        F.Put(Blast, Damage, TEXT("Damage"), F.Float(0.f));
        F.Done();
        F.Compile();
    }
    return BP->Status != BS_Error;
}

const FName WaveRef(TEXT("DOR_Wave"));
const FName Previous(TEXT("DOR_Inside"));
const FName Current(TEXT("DOR_NextInside"));
const FName Definition(TEXT("DOR_ShellEffect"));
const FName Sample(TEXT("DOR_SampleEllipse"));
const FName Settle(TEXT("DOR_SettleEllipse"));

void Relocate(Graph& F, Pin Center)
{
    auto* Move = F.Call(AActor::StaticClass(), TEXT("K2_SetActorLocation"));
    Connect(SelfPin(F.G, 0, 0), FindPin(Move, UEdGraphSchema_K2::PN_Self));
    Connect(Center, FindPin(Move, TEXT("NewLocation")));
    FindPin(Move, TEXT("bTeleport"))->DefaultValue = TEXT("true");
}

void Life(Graph& F, float Seconds)
{
    auto* Timer = F.Call(AActor::StaticClass(), TEXT("SetLifeSpan"));
    Connect(SelfPin(F.G, 0, 0), FindPin(Timer, UEdGraphSchema_K2::PN_Self));
    Connect(F.Float(Seconds), FindPin(Timer, TEXT("InLifespan")));
}

bool AddVisual(UBlueprint* BP, UClass* Master)
{
    auto* Library = LoadObject<UClass>(nullptr, TEXT("/Script/Niagara.NiagaraFunctionLibrary"));
    auto* System = LoadObject<UClass>(nullptr, TEXT("/Script/Niagara.NiagaraSystem"));
    if (!Library || !System) return false;
    Graph F(BP, TEXT("DOR_EllipseVisual"), Master);
    F.VoidResult = true;
    auto* Path = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("MakeSoftObjectPath"));
    FindPin(Path, TEXT("PathString"))->DefaultValue =
        TEXT("/Game/WeaponsNTools/SawedOffShotgun/Overclocks/ShellShockerAssets/NS_ShellShocker_Area.NS_ShellShocker_Area");
    auto* Ref = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("Conv_SoftObjPathToSoftObjRef"));
    Connect(Path->GetReturnValuePin(), FindPin(Ref, TEXT("SoftObjectPath")));
    auto* Load = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("LoadAsset_Blocking"));
    Connect(Ref->GetReturnValuePin(), FindPin(Load, TEXT("Asset")));
    auto* Effect = F.Cast(Load->GetReturnValuePin(), System);
    F.QuietRequire(F.IsValid(Effect));
    auto* NS = F.Call(Library, TEXT("SpawnSystemAttached"));
    Connect(Effect, FindPin(NS, TEXT("SystemTemplate")));
    Connect(F.Read(AActor::StaticClass(), TEXT("K2_GetRootComponent"), SelfPin(F.G, 0, 0)), FindPin(NS, TEXT("AttachToComponent")));
    FindPin(NS, TEXT("LocationType"))->DefaultValue = TEXT("KeepRelativeOffset");
    FindPin(NS, TEXT("bAutoDestroy"))->DefaultValue = TEXT("true");
    FindPin(NS, TEXT("bAutoActivate"))->DefaultValue = TEXT("false");
    F.QuietRequire(F.IsValid(NS->GetReturnValuePin()));
    auto* Scale = F.Call(USceneComponent::StaticClass(), TEXT("SetRelativeScale3D"));
    Connect(NS->GetReturnValuePin(), FindPin(Scale, UEdGraphSchema_K2::PN_Self));
    FindPin(Scale, TEXT("NewScale3D"))->DefaultValue = TEXT("1,2.5,1");
    auto* Niagara = LoadObject<UClass>(nullptr, TEXT("/Script/Niagara.NiagaraComponent"));
    if (!Niagara) return false;
    for (const auto& Param : {TPair<const TCHAR*, float>(TEXT("User.Lifetime"), 5.4f),
                              TPair<const TCHAR*, float>(TEXT("User.Radius"), 1.f)})
    {
        auto* Write = F.Call(Niagara, TEXT("SetVariableFloat"));
        Connect(NS->GetReturnValuePin(), FindPin(Write, UEdGraphSchema_K2::PN_Self));
        FindPin(Write, TEXT("InVariableName"))->DefaultValue = Param.Key;
        Connect(F.Float(Param.Value), FindPin(Write, TEXT("InValue")));
    }
    auto* Start = F.Call(UActorComponent::StaticClass(), TEXT("Activate"));
    Connect(NS->GetReturnValuePin(), FindPin(Start, UEdGraphSchema_K2::PN_Self));
    F.Done();
    F.Compile();
    return BP->Status != BS_Error;
}

UBlueprint* BuildEllipse(UClass* Master)
{
    auto* Effects = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.StatusEffectsComponent"));
    auto* Status = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.StatusEffect"));
    if (!Effects || !Status) return nullptr;
    const FString Name = TEXT("BP_DOR_ShellEllipse");
    auto* Actor = AActor::StaticClass();
    auto* BP = CreateActorBlueprint(FString(RuntimeRoot) / TEXT("AdaptedComponents/SawedOffShotgun") / Name, Name, Actor, true, false);
    if (!BP) return nullptr;
    AddTypedVariable(BP, WaveRef, MakeObjectPinType(Actor));
    AddTypedVariable(BP, Definition, MakeClassPinType(Status));
    for (auto N : {Previous, Current}) AddTypedVariable(BP, N, MakeObjectPinType(Actor, true));
    FKismetEditorUtilities::CompileBlueprint(BP);
    if (!AddVisual(BP, Master)) return nullptr;
    {
        Graph F(BP, TEXT("DOR_EnterEllipse"), Master);
        F.VoidResult = true;
        auto* Target = F.Input(TEXT("Candidate"), MakeObjectPinType(Actor));
        auto* Self = SelfPin(F.G, 0, 0);
        F.QuietRequire(F.IsValid(Target));
        F.QuietRequire(F.IsValid(F.Component(Target, Effects)));
        auto* Distance = DistanceSquared(F, Position(F, Self), Position(F, Target),
            F.Read(Actor, TEXT("K2_GetActorRotation"), Self), 2.5f);
        F.QuietRequire(F.Math(TEXT("LessEqual_FloatFloat"), Distance, F.Float(200.f * 200.f)));
        auto* Enter = F.Branch(F.Not(F.Contains(F.Get(Previous), Target)));
        auto* Push = F.Call(Effects, TEXT("TryPushActiveStatusEffect"));
        Connect(F.Get(Definition), FindPin(Push, TEXT("StatusEffect")));
        Connect(Target, FindPin(Push, TEXT("Target")));
        Connect(Self, FindPin(Push, TEXT("Owner")));
        F.QuietRequire(Push->GetReturnValuePin());
        F.Merge(Enter->GetElsePin());
        F.Append(F.Get(Current), Target);
        F.Done();
        F.Compile();
    }
    {
        // The two buffers are never mutated while enumerating them. A target
        // present on both sides of the endpoint keeps its existing STE clock.
        Graph F(BP, TEXT("DOR_ExitEllipse"), Master);
        F.VoidResult = true;
        auto* Loop = F.Each(F.Get(Previous));
        auto* Target = FindPin(Loop, TEXT("Array Element"));
        F.Branch(F.And(F.IsValid(Target), F.Not(F.Contains(F.Get(Current), Target))));
        auto* Pop = F.Call(Effects, TEXT("TryPopActiveStatusEffect"));
        Connect(F.Get(Definition), FindPin(Pop, TEXT("StatusEffect")));
        Connect(Target, FindPin(Pop, TEXT("Target")));
        Connect(SelfPin(F.G, 0, 0), FindPin(Pop, TEXT("Owner")));
        F.Tail = FindPin(Loop, TEXT("Completed"));
        F.Set(Previous, F.Get(Current));
        F.Array(TEXT("Array_Clear"), F.Get(Current));
        F.Done();
        F.Compile();
    }
    {
        Graph F(BP, Sample, Master);
        F.VoidResult = true;
        auto* Self = SelfPin(F.G, 0, 0);
        F.QuietRequire(F.Read(Actor, TEXT("HasAuthority"), Self));
        auto* Valid = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("IsValidClass"));
        Connect(F.Get(Definition), FindPin(Valid, TEXT("Class")));
        F.QuietRequire(Valid->GetReturnValuePin());
        auto* Flying = F.Branch(F.IsValid(F.Get(WaveRef)));
        Relocate(F, Position(F, F.Get(WaveRef)));
        F.Merge(Flying->GetElsePin());
        auto* Loop = F.Each(Candidates(F, Position(F, Self), F.Float(500.f)));
        Connect(FindPin(Loop, TEXT("Array Element")), FindPin(F.Self(TEXT("DOR_EnterEllipse")), TEXT("Candidate")));
        F.Tail = FindPin(Loop, TEXT("Completed"));
        F.Self(TEXT("DOR_ExitEllipse"));
        F.Done();
        F.Compile();
    }
    {
        Graph F(BP, Settle, Master);
        F.VoidResult = true;
        auto* Center = F.Input(TEXT("Center"), MakeStructPinType(TBaseStructure<FVector>::Get()));
        F.Set(WaveRef, nullptr);
        Relocate(F, Center);
        Life(F, 5.f);
        auto* Rate = F.Call(Actor, TEXT("SetActorTickInterval"));
        Connect(SelfPin(F.G, 0, 0), FindPin(Rate, UEdGraphSchema_K2::PN_Self));
        Connect(F.Float(.05f), FindPin(Rate, TEXT("TickInterval")));
        F.Self(Sample);
        F.Done();
        F.Compile();
    }
    {
        Graph F(BP, TEXT("DOR_OpenEllipse"), Master);
        F.VoidResult = true;
        F.Self(TEXT("DOR_EllipseVisual"));
        F.QuietRequire(F.Read(Actor, TEXT("HasAuthority"), SelfPin(F.G, 0, 0)));
        Life(F, 5.4f); // upper bound if the source disappears without Explode
        auto* Type = AddNode<UK2Node_ClassDynamicCast>(F.G, 0, 0);
        Type->TargetType = Status;
        Type->SetPurity(true);
        Type->AllocateDefaultPins();
        Connect(DOR578LoadStockClass(F,
            TEXT("/Game/WeaponsNTools/SawedOffShotgun/Overclocks/STEs/STE_ShellShocker_SawedOff.STE_ShellShocker_SawedOff_C")),
            Type->GetCastSourcePin());
        F.Set(Definition, Type->GetCastResultPin());
        F.Self(Sample);
        F.Done();
        F.Compile();
    }
    if (!DOR578Event(BP, Actor, TEXT("ReceiveBeginPlay"), TEXT("DOR_OpenEllipse")) ||
        !DOR578Event(BP, Actor, TEXT("ReceiveTick"), Sample) ||
        !DOR578Event(BP, Actor, TEXT("ReceiveEndPlay"), TEXT("DOR_ExitEllipse"))) return nullptr;
    FKismetEditorUtilities::CompileBlueprint(BP);
    if (BP->Status == BS_Error) return nullptr;
    auto* Defaults = CastChecked<AActor>(BP->GeneratedClass->GetDefaultObject());
    Defaults->SetReplicates(true);
    Defaults->SetReplicateMovement(true);
    return SaveAsset(BP->GetOutermost(), BP) ? BP : nullptr;
}

bool AddElectric(UBlueprint* BP, UClass* Master, UClass* Field)
{
    auto* Actor = AActor::StaticClass();
    AddTypedVariable(BP, FieldRef, MakeObjectPinType(Field));
    FKismetEditorUtilities::CompileBlueprint(BP);
    {
        Graph F(BP, BeginElectric, Master);
        F.VoidResult = true;
        auto* Self = SelfPin(F.G, 0, 0);
        F.QuietRequire(F.Read(Actor, TEXT("HasAuthority"), Self));
        F.QuietRequire(F.Not(F.IsValid(F.Get(FieldRef))));
        CaptureDirection(F, Self);
        auto* Make = F.Call(UKismetMathLibrary::StaticClass(), TEXT("MakeTransform"));
        Connect(Position(F, Self), FindPin(Make, TEXT("Location")));
        Connect(F.Get(ShotRotation), FindPin(Make, TEXT("Rotation")));
        auto* Pose = F.Cache(TEXT("Pose"), Make->GetReturnValuePin());
        auto* Spawn = F.Call(UGameplayStatics::StaticClass(), TEXT("BeginDeferredActorSpawnFromClass"));
        FindPin(Spawn, TEXT("ActorClass"))->DefaultObject = Field;
        FindPin(Spawn, TEXT("CollisionHandlingOverride"))->DefaultValue = TEXT("AlwaysSpawn");
        Connect(Pose, FindPin(Spawn, TEXT("SpawnTransform")));
        auto* Shooter = F.Read(Actor, TEXT("GetInstigator"), Self);
        Connect(Shooter, FindPin(Spawn, TEXT("Owner")));
        F.QuietRequire(F.IsValid(Spawn->GetReturnValuePin()));
        F.Set(FieldRef, F.Cast(Spawn->GetReturnValuePin(), Field));
        F.Put(F.Get(FieldRef), Field, WaveRef, Self);
        auto* Credit = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("SetObjectPropertyByName"));
        FindPin(Credit, TEXT("PropertyName"))->DefaultValue = TEXT("Instigator");
        Connect(F.Get(FieldRef), FindPin(Credit, TEXT("Object")));
        Connect(Shooter, FindPin(Credit, TEXT("Value")));
        auto* Finish = F.Call(UGameplayStatics::StaticClass(), TEXT("FinishSpawningActor"));
        Connect(F.Get(FieldRef), FindPin(Finish, TEXT("Actor")));
        Connect(Pose, FindPin(Finish, TEXT("SpawnTransform")));
        F.Done();
        F.Compile();
    }
    {
        Graph F(BP, EndWave, Master);
        F.VoidResult = true;
        auto* Center = F.Input(TEXT("Center"), MakeStructPinType(TBaseStructure<FVector>::Get()));
        F.QuietRequire(F.IsValid(F.Get(FieldRef)));
        auto* Stop = F.Call(Field, Settle);
        Connect(F.Get(FieldRef), FindPin(Stop, UEdGraphSchema_K2::PN_Self));
        Connect(Center, FindPin(Stop, TEXT("Center")));
        F.Set(FieldRef, nullptr);
        F.Done();
        F.Compile();
    }
    return BP->Status != BS_Error;
}

bool OverrideWaveEvent(UBlueprint* BP, UClass* Parent, UClass* Master)
{
    const FName Function = Explode;
    auto* Signature = Parent->FindFunctionByName(Function);
    if (!Signature || Signature->GetOuter() != Parent || Signature->HasAnyFunctionFlags(FUNC_Final)) return false;
    auto* G = FBlueprintEditorUtils::CreateNewGraph(BP, Function, UEdGraph::StaticClass(), UEdGraphSchema_K2::StaticClass());
    FBlueprintEditorUtils::AddFunctionGraph<UClass>(BP, G, false, Parent);
    Graph F(BP, Function, Master);
    F.VoidResult = true;
    auto* Work = F.Self(EndWave);
    if (!Connect(F.Entry->FindPin(TEXT("Location")), FindPin(Work, TEXT("Center")))) return false;
    auto* Original = AddNode<UK2Node_CallParentFunction>(F.G, 960, 0);
    Original->SetFromFunction(Signature);
    Original->AllocateDefaultPins();
    for (auto* Param : {TEXT("Location"), TEXT("Normal")})
        if (!Connect(F.Entry->FindPin(Param), FindPin(Original, Param))) return false;
    F.Run(Original);
    F.Done();
    F.Compile();
    return BP->Status != BS_Error;
}

bool Build(UClass* Master, const TArray<TSharedPtr<FJsonObject>>& Pairs)
{
    UBlueprint* Parent = nullptr;
    for (const auto& Row : Pairs)
    {
        const TSharedPtr<FJsonObject>* Spec = nullptr;
        if (!Row->TryGetObjectField(TEXT("shockwaveFusion"), Spec)) continue;
        const FString Mode = (*Spec)->GetStringField(TEXT("mode"));
        const bool bNarrow = Mode == TEXT("narrow");
        const bool bElectric = Mode == TEXT("electric");
        if (!bNarrow && !bElectric && Mode != TEXT("stuffed")) return false;
        auto* Projectile = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.Projectile"));
        auto* ProjectileBase = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.ProjectileBase"));
        auto* Weapon = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.SawedOffShotgun"));
        auto* Damage = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.DamageComponent"));
        if (!Projectile || !ProjectileBase || !Weapon || !Damage) return false;
        if (!Parent) Parent = MakeCompileParent(Master, Projectile, ProjectileBase, Damage);
        if (!Parent) return false;
        const FString Variant = bNarrow ? TEXT("Narrow") : bElectric ? TEXT("Electric") : TEXT("Stuffed");
        const FString Name = TEXT("PRJ_DOR_") + Variant + TEXT("Shockwave");
        auto* Child = CreateObjectBlueprint(FString(RuntimeRoot) / TEXT("AdaptedProjectiles/SawedOffShotgun") / Name,
            Name, Parent->GeneratedClass);
        if (!Child) return false;
        if (auto* UCS = FindFunctionGraph(Child, TEXT("UserConstructionScript")))
            FBlueprintEditorUtils::RemoveGraph(Child, UCS, EGraphRemoveFlags::MarkTransient);
        if (bNarrow || bElectric)
        {
            AddTypedVariable(Child, ShotRotation, MakeStructPinType(TBaseStructure<FRotator>::Get()));
            if (bNarrow)
            {
                AddTypedVariable(Child, TEXT("DOR_Ended"), MakeBoolPinType());
                if (!AddNarrow(Child, Master, Damage, Weapon)) return false;
            }
            else
            {
                auto* Field = BuildEllipse(Master);
                if (!Field || !AddElectric(Child, Master, Field->GeneratedClass)) return false;
            }
            if (!OverrideWaveEvent(Child, Parent->GeneratedClass, Master) ||
                (bNarrow && !AddNarrowMotion(Child, Master))) return false;
        }
        else
        {
            auto* LoadedShells = LoadObject<UItemUpgrade>(nullptr,
                TEXT("/Game/WeaponsNTools/SawedOffShotgun/UPG_SawedOff_C_LoadedShells.UPG_SawedOff_C_LoadedShells"));
            if (!LoadedShells || !AddStuffedScale(Child, Master, Weapon, Damage, LoadedShells)) return false;
        }
        const auto Leaf = FPackageName::ObjectPathToPackageName((*Spec)->GetStringField(TEXT("leafObjectPath")));
        if (!CallAfterInitialization(Child, Parent, bNarrow ? BeginNarrow : bElectric ? BeginElectric : ScaleDamage) ||
            !SaveBlueprint(Child) || !BuildLauncher(Leaf, Child->GeneratedClass, Variant)) return false;
    }
    return true;
}
}
