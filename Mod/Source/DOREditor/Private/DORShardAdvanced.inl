// Included inside DORShard. All state belongs to the equipped weapon's helper.
const FName OverSignal(TEXT("OnOverhealEffect"));
const FName OverHandler(TEXT("DOR_ShardOverheal"));
const FName HitHandler(TEXT("DOR_ShardRay"));
const FName FinishHandler(TEXT("DOR_ShardVolley"));
const TCHAR* Clock = TEXT("ShardExposure");
const TCHAR* Subject = TEXT("ShardSubject");
const TCHAR* Surface = TEXT("ShardTerrain");
const TCHAR* Contact = TEXT("ShardLastContact");
const TCHAR* Shell = TEXT("ShardExplosion");
const TCHAR* Payload = TEXT("ShardBlastDamage");
const TCHAR* Shots = TEXT("ShardShots");
const TCHAR* ActiveHold = TEXT("ShardRecording");
const TCHAR* Pending = TEXT("ShardAwaiting");
const TCHAR* Submitted = TEXT("ShardSubmitted");
const TCHAR* InputHits = TEXT("ShardInputHits");
const TCHAR* Firing = TEXT("DOR_ShardFire");
const TCHAR* FlushBatch = TEXT("DOR_ShardFlush");
const TCHAR* SilentDamage = TEXT("ShardTraceOnlyDamage");
const TCHAR* SavedDamage = TEXT("ShardSavedDamage");

using Pin = UEdGraphPin*;
using GraphBuilder = FDOROrdinaryGraph;
UClass* Native(const TCHAR* Name)
{
    return LoadObject<UClass>(nullptr, *(FString(TEXT("/Script/FSD.")) + Name));
}
FEdGraphPinType VectorType() { return MakeStructPinType(TBaseStructure<FVector>::Get()); }
FEdGraphPinType ListOf(FEdGraphPinType Type)
{
    Type.ContainerType = EPinContainerType::Array;
    return Type;
}
Pin Location(GraphBuilder& F, Pin Actor)
{
    return F.Read(AActor::StaticClass(), TEXT("K2_GetActorLocation"), Actor);
}
Pin Now(GraphBuilder& F)
{
    return F.Call(UGameplayStatics::StaticClass(), TEXT("GetTimeSeconds"))->GetReturnValuePin();
}
Pin Cycle(GraphBuilder& F)
{
    return F.Field(F.Get(WeaponVar), Native(TEXT("AmmoDrivenWeapon")), TEXT("BurstCycleTime"));
}
Pin Add(GraphBuilder& F, Pin A, Pin B) { return F.Math(TEXT("Add_FloatFloat"), A, B); }
Pin Sub(GraphBuilder& F, Pin A, Pin B) { return F.Math(TEXT("Subtract_FloatFloat"), A, B); }
Pin Mul(GraphBuilder& F, Pin A, Pin B) { return F.Math(TEXT("Multiply_FloatFloat"), A, B); }
Pin Above(GraphBuilder& F, Pin A, float Limit) { return F.Math(TEXT("Greater_FloatFloat"), A, F.Float(Limit)); }
Pin Plus(GraphBuilder& F, Pin A, Pin B) { return F.Math(TEXT("Add_VectorVector"), A, B); }
Pin Minus(GraphBuilder& F, Pin A, Pin B) { return F.Math(TEXT("Subtract_VectorVector"), A, B); }
Pin Scale(GraphBuilder& F, Pin A, Pin B) { return F.Math(TEXT("Multiply_VectorFloat"), A, B); }
Pin Number(GraphBuilder& F, const TCHAR* Name, Pin Input, const TCHAR* Label = TEXT("A"))
{
    auto* Node = F.Call(UKismetMathLibrary::StaticClass(), Name);
    Connect(Input, FindPin(Node, Label));
    return Node->GetReturnValuePin();
}
Pin Distance(GraphBuilder& F, Pin A, Pin B, bool Flat = false)
{
    auto* Node = F.Call(UKismetMathLibrary::StaticClass(), Flat ? TEXT("Vector_Distance2D") : TEXT("Vector_Distance"));
    Connect(A, FindPin(Node, TEXT("V1")));
    Connect(B, FindPin(Node, TEXT("V2")));
    return Node->GetReturnValuePin();
}
Pin Actors(GraphBuilder& F, UClass* Type)
{
    auto* Node = F.Call(UGameplayStatics::StaticClass(), TEXT("GetAllActorsOfClass"));
    FindPin(Node, TEXT("ActorClass"))->DefaultObject = Type;
    return FindPin(Node, TEXT("OutActors"));
}
void WriteIndex(GraphBuilder& F, const TCHAR* ArrayName, Pin Index, Pin Value)
{
    auto* Node = F.Array(TEXT("Array_Set"), F.Get(ArrayName));
    Connect(Index, FindPin(Node, TEXT("Index")));
    Connect(Value, FindPin(Node, TEXT("Item")));
}
void Finish(GraphBuilder& F) { F.Done(); F.Compile(); }
void Inc(GraphBuilder& F, const TCHAR* Key)
{
    F.Set(Key, F.Math(TEXT("Add_IntInt"), F.Get(Key), F.Int(1)));
}
Pin Authority(GraphBuilder& F)
{
    return F.Read(AActor::StaticClass(), TEXT("HasAuthority"), F.Get(WeaponVar));
}
Pin Local(GraphBuilder& F)
{
    return F.Read(AItem::StaticClass(), TEXT("IsLocallyControlled"), F.Get(WeaponVar));
}
void CheckOwner(GraphBuilder& F)
{
    auto* Live = F.Get(WeaponVar);
    F.QuietRequire(F.IsValid(Live));
    F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Live));
    F.QuietRequire(Above(F, Cycle(F), 0.f));
}
void FindWorld(GraphBuilder& F)
{
    auto* Missing = F.Branch(F.Not(F.IsValid(F.Get(Surface))));
    auto* Node = F.Call(UGameplayStatics::StaticClass(), TEXT("GetActorOfClass"));
    auto* World = Native(TEXT("DeepCSGWorld"));
    FindPin(Node, TEXT("ActorClass"))->DefaultObject = World;
    F.Set(Surface, F.Cast(Node->GetReturnValuePin(), World));
    F.Merge(Missing->GetElsePin());
    F.QuietRequire(F.IsValid(F.Get(Surface)));
}
UK2Node_BreakStruct* TerrainHit(GraphBuilder& F, Pin Start, Pin End)
{
    auto* CastNode = F.Call(Native(TEXT("DeepCSGWorld")), TEXT("Linecast"));
    Connect(F.Get(Surface), FindPin(CastNode, UEdGraphSchema_K2::PN_Self));
    Connect(Start, FindPin(CastNode, TEXT("Start")));
    Connect(End, FindPin(CastNode, TEXT("End")));
    FindPin(CastNode, TEXT("Filter"))->DefaultValue = TEXT("ELandscapeCellFilter::Collidable");
    F.QuietRequire(CastNode->GetReturnValuePin());
    auto* Info = F.Cache(TEXT("SurfaceInfo"), FindPin(CastNode, TEXT("HitInfo")));
    return F.Break(Info, LoadObject<UScriptStruct>(nullptr, TEXT("/Script/FSD.CSGRaycastHitInfo")));
}

const TCHAR* PlayerBlast = TEXT("ShardPlayerBlast");

void AddRelayFriendlies(UBlueprint* BP, UClass* Master)
{
    auto* Health = Native(TEXT("HealthComponentBase"));
    auto* Damage = Native(TEXT("DamageComponent"));
    GraphBuilder F(BP, TEXT("DOR_ShardRelayFriendlies"), Master);
    F.VoidResult = true;
    auto* Receiver = F.Input(TEXT("Receiver"), MakeObjectPinType(AActor::StaticClass()));
    auto* Center = F.Input(TEXT("Center"), VectorType());
    CheckOwner(F);
    auto* Weapon = F.Get(WeaponVar);
    auto* Shooter = F.Field(Weapon, AItem::StaticClass(), TEXT("Character"));
    F.QuietRequire(F.IsValid(Shooter));
    auto* Controller = F.Read(APawn::StaticClass(), TEXT("GetController"), Shooter);
    F.QuietRequire(F.IsValid(Controller));
    auto Field = [&](const TCHAR* Name) { return F.Field(F.Get(Payload), Damage, Name); };
    F.QuietRequire(F.Not(Field(TEXT("NoFriendlyFireFromRadial"))));
    auto* Radius = Field(TEXT("DamageRadius"));
    // SphereOverlapActors returns unique actors, even for multiple shapes.
    auto* Loop = F.Each(DORBoomstick::Candidates(F, Center, Radius));
    auto* Pawn = F.Cache(TEXT("Dwarf"), F.Cast(FindPin(Loop, TEXT("Array Element")), APlayerCharacter::StaticClass()));
    F.Branch(F.IsValid(Pawn));
    F.Branch(F.Not(F.Same(Pawn, Receiver)));
    auto* Vital = F.Cache(TEXT("Vital"), F.Component(Pawn, Health));
    F.Branch(F.IsValid(Vital));
    F.Branch(F.Not(F.Read(Health, TEXT("IsDead"), Vital)));
    auto* Amount = F.Cache(TEXT("Friendly"), Mul(F, Field(TEXT("RadialDamage")), Field(TEXT("FriendlyFireModifier"))));
    auto* SelfHit = F.Branch(F.Same(Pawn, Shooter));
    F.Set(F.Variable(Amount), Mul(F, Amount, Field(TEXT("SelfFriendlyFireMultiplier"))));
    F.Merge(SelfHit->GetElsePin());
    F.Branch(Above(F, Amount, 0.f));

    // The reflected native thunk consumes a mutable FDamageData reference.
    // UE4 exposes this as an output. Initialize its local storage immediately
    // before each call, including the instigator, causer and radial flags.
    auto* DataType = LoadObject<UScriptStruct>(nullptr, TEXT("/Script/FSD.DamageData"));
    auto* Make = AddNode<UK2Node_MakeStruct>(F.G, 0, 0);
    Make->StructType = DataType;
    Make->bMadeAfterOverridePinRemoval = true;
    Make->AllocateDefaultPins();
    Connect(Field(TEXT("RadialDamageClass")), FindPin(Make, TEXT("DamageClass")));
    Connect(Weapon, FindPin(Make, TEXT("DamageCauser")));
    Connect(Controller, FindPin(Make, TEXT("Instigator")));
    Connect(Location(F, Pawn), FindPin(Make, TEXT("HitLocation")));
    Connect(F.Component(Pawn, UPrimitiveComponent::StaticClass()), FindPin(Make, TEXT("Component")));
    FindPin(Make, TEXT("DamageModifier"))->DefaultValue = TEXT("1.0");
    FindPin(Make, TEXT("BoneIndex"))->DefaultValue = TEXT("-1");
    FindPin(Make, TEXT("IsRadial"))->DefaultValue = TEXT("true");
    FindPin(Make, TEXT("IsFriendlyFire"))->DefaultValue = TEXT("true");
    auto* Apply = AddCall(F.G, Health, TEXT("TakeRadialDamage"), 0, 0);
    auto* Argument = FindPin(Apply, TEXT("DamageData"));
    auto* Init = AddNode<UK2Node_AssignmentStatement>(F.G, 0, 0);
    Init->AllocateDefaultPins();
    auto DataPin = MakeStructPinType(DataType);
    ForcePinType(FindPin(Init, TEXT("Variable")), DataPin);
    ForcePinType(FindPin(Init, TEXT("Value")), DataPin);
    Connect(Argument, FindPin(Init, TEXT("Variable")));
    Connect(FindStructOutputPin(Make), FindPin(Init, TEXT("Value")));
    F.Run(Init);
    Connect(Vital, FindPin(Apply, UEdGraphSchema_K2::PN_Self));
    Connect(Amount, FindPin(Apply, TEXT("damageAmount")));
    Connect(Center, FindPin(Apply, TEXT("BlastCenter")));
    Connect(Radius, FindPin(Apply, TEXT("BlastRadius")));
    for (auto Name : {TEXT("MaxDamageRadius"), TEXT("MinDamagePct")}) Connect(Field(Name), FindPin(Apply, Name));
    F.Run(Apply);
    F.Tail = FindPin(Loop, TEXT("Completed"));
    Finish(F);
}

// Only the SCS component named ExplosionDamage has the stock platform payload.
// The primary Damage component also lives on this weapon and must never be used here.
void Relay(GraphBuilder& F, Pin Actor, Pin Point, UClass* CannonBP)
{
    auto* Live = F.Get(WeaponVar);
    auto* Gap = F.Math(TEXT("Greater_FloatFloat"), Sub(F, Now(F), F.Get(Contact)), Mul(F, Cycle(F), F.Float(1.5f)));
    auto* Changed = F.Branch(F.Or(Gap, F.Not(F.Same(Actor, F.Get(Subject)))));
    F.Set(Clock, F.Float(0.f));
    F.Set(Subject, Actor);
    F.Merge(Changed->GetElsePin());
    F.Set(Contact, Now(F));
    F.Set(Clock, Add(F, F.Get(Clock), Cycle(F)));
    F.QuietRequire(Above(F, F.Get(Clock), 1.199999f));
    F.Set(Clock, Sub(F, F.Get(Clock), F.Float(1.2f)));
    auto* Need = F.Branch(F.Not(F.IsValid(F.Get(Payload))));
    auto* Damage = Native(TEXT("DamageComponent"));
    F.Set(Shell, F.Component(Live, Native(TEXT("ExplosionComponent"))));
    auto* Components = F.Call(AActor::StaticClass(), TEXT("K2_GetComponentsByClass"));
    Connect(Live, FindPin(Components, UEdGraphSchema_K2::PN_Self));
    FindPin(Components, TEXT("ComponentClass"))->DefaultObject = Damage;
    auto* Each = F.Each(Components->GetReturnValuePin());
    auto* Item = FindPin(Each, TEXT("Array Element"));
    auto* ObjectName = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("GetObjectName"));
    Connect(Item, FindPin(ObjectName, TEXT("Object")));
    F.Branch(F.Eq(ObjectName->GetReturnValuePin(), F.Str(TEXT("ExplosionDamage")), TEXT("EqualEqual_StrStr")));
    F.Set(Payload, F.Cast(Item, Damage));
    F.Tail = FindPin(Each, TEXT("Completed"));
    F.Merge(Need->GetElsePin());
    auto* Body = F.Cache(TEXT("Body"), F.Component(Actor, UPrimitiveComponent::StaticClass()));
    F.QuietRequire(F.And(F.IsValid(Body), F.And(F.IsValid(F.Get(Payload)), F.IsValid(F.Get(Shell)))));
    auto* Selected = F.Cache(TEXT("Blast"), F.Get(Payload));
    auto* Dwarf = F.Cache(TEXT("PlayerRelay"), F.IsValid(F.Cast(Actor, APlayerCharacter::StaticClass())));
    auto* Player = F.Branch(Dwarf);
    // The native sphere is asynchronous and ignores the damage component
    // owner (the weapon). A Target primitive alone cannot exclude a dwarf.
    // Keep a separate weapon-owned payload for player relays. Never change
    // the platform/turret payload while a query might still reference it.
    auto* Create = F.Branch(F.Not(F.IsValid(F.Get(PlayerBlast))));
    F.Set(PlayerBlast, DOR165Component(F, Live, Damage));
    F.Merge(Create->GetElsePin());
    F.QuietRequire(F.IsValid(F.Get(PlayerBlast)));
    for (auto Name : {TEXT("DamageComponentType"), TEXT("Damage"), TEXT("DamageClass"), TEXT("armorDamageMultiplier"),
        TEXT("ArmorPenetration"), TEXT("DamageImpulse"), TEXT("FearFactor"), TEXT("DamageBonuses"),
        TEXT("DamageModifiers"), TEXT("damageTags"), TEXT("UseAreaOfEffect"), TEXT("RadialDamage"),
        TEXT("RadialDamageClass"), TEXT("DamageRadius"), TEXT("MaxDamageRadius"), TEXT("MinDamagePct")})
        F.Put(F.Get(PlayerBlast), Damage, Name, F.Field(F.Get(Payload), Damage, Name));
    F.Put(F.Get(PlayerBlast), Damage, TEXT("NoFriendlyFireFromRadial"), nullptr, TEXT("true"));
    F.Set(F.Variable(Selected), F.Get(PlayerBlast));
    F.Set(F.Variable(Body), nullptr);
    F.Merge(Player->GetElsePin());
    auto* Blast = F.Call(Native(TEXT("ExplosionBaseComponent")), TEXT("DamageOnly"));
    Connect(F.Get(Shell), FindPin(Blast, UEdGraphSchema_K2::PN_Self));
    Connect(Point, FindPin(Blast, TEXT("Location")));
    Connect(Body, FindPin(Blast, TEXT("Target")));
    Connect(Selected, FindPin(Blast, TEXT("DamageComponent")));
    auto* RestoreFriendly = F.Branch(Dwarf);
    auto* Others = F.Self(TEXT("DOR_ShardRelayFriendlies"));
    Connect(Actor, FindPin(Others, TEXT("Receiver")));
    Connect(Point, FindPin(Others, TEXT("Center")));
    F.Merge(RestoreFriendly->GetElsePin());
    auto* Cannon = F.Cast(Live, CannonBP);
    F.QuietRequire(F.IsValid(Cannon));
    // This reliable multicast owns just the stock flash, sound and debris.
    // Calling Server_ExplodePlatform here would apply a second hit and carve.
    auto* FX = F.Call(CannonBP, TEXT("All_ExplodePlatform"));
    Connect(Cannon, FindPin(FX, UEdGraphSchema_K2::PN_Self));
    Connect(Point, FindPin(FX, TEXT("Location")));
}

void AddMagma(UBlueprint* BP, UClass* Master)
{
    AddTypedVariable(BP, TEXT("ShardLaid"), MakeBoolPinType());
    AddTypedVariable(BP, TEXT("ShardField"), MakeObjectPinType(AActor::StaticClass()));
    AddTypedVariable(BP, TEXT("ShardCollider"), MakeObjectPinType(USphereComponent::StaticClass()));
    {
        GraphBuilder F(BP, TEXT("DOR_ShardHeat"), Master);
        F.VoidResult = true;
        auto* Enemy = F.Input(TEXT("Enemy"), MakeObjectPinType(AActor::StaticClass()));
        auto* Temp = F.Cache(TEXT("HeatReceiver"), F.Component(Enemy, Native(TEXT("EnemyTemperatureComponent"))));
        F.QuietRequire(F.IsValid(Temp));
        auto* Heat = F.Call(Native(TEXT("TemperatureComponent")), TEXT("ChangeTemperature"));
        Connect(Temp, FindPin(Heat, UEdGraphSchema_K2::PN_Self));
        Connect(Mul(F, F.Float(20.f), Cycle(F)), FindPin(Heat, TEXT("Degrees")));
        Connect(F.Get(WeaponVar), FindPin(Heat, TEXT("Source")));
        Finish(F);
    }
    {
        GraphBuilder F(BP, TEXT("DOR_ShardSurface"), Master);
        F.VoidResult = true;
        auto* Center = F.Input(TEXT("Center"), VectorType());
        auto* Radius = F.Input(TEXT("Radius"), MakeFloatPinType());
        F.QuietRequire(F.Not(F.Get(TEXT("ShardLaid"))));
        // Isotropic parallel-line sampling: draw an offset uniformly on the projected
        // disk. A random direction gives every surface orientation equal mean weight.
        auto Axis = [&]() { return F.Call(UKismetMathLibrary::StaticClass(), TEXT("RandomUnitVector"))->GetReturnValuePin(); };
        auto* Direction = F.Cache(TEXT("Axis"), Axis());
        auto* Perp = Number(F, TEXT("Normal"), F.Math(TEXT("Cross_VectorVector"), Direction, Axis()), TEXT("A"));
        auto* R = F.Call(UKismetMathLibrary::StaticClass(), TEXT("RandomFloat"))->GetReturnValuePin();
        auto* Origin = F.Cache(TEXT("Disk"), Plus(F, Center, Scale(F, Perp, Mul(F, Radius, Number(F, TEXT("Sqrt"), R)))));
        auto* Delta = Scale(F, Direction, Radius);
        auto* Hit = TerrainHit(F, Minus(F, Origin, Delta), Plus(F, Origin, Delta));
        auto* Point = FindPin(Hit, TEXT("Position"));
        auto* Normal = FindPin(Hit, TEXT("Normal"));
        F.QuietRequire(F.Math(TEXT("LessEqual_FloatFloat"), Distance(F, Point, Center), Radius));
        auto* Parts = F.Call(UKismetMathLibrary::StaticClass(), TEXT("BreakVector"));
        Connect(Normal, FindPin(Parts, TEXT("InVec")));
        F.QuietRequire(Above(F, FindPin(Parts, TEXT("Z")), -.5f));
        auto* Spawner = F.Field(F.Get(WeaponVar), Native(TEXT("HeavyParticleCannon")), TEXT("StickyFlamesSpawner"));
        F.QuietRequire(F.IsValid(Spawner));
        // All candidates share one native spawn budget and its spacing/lifetime rules.
        auto* Spawn = F.Call(Native(TEXT("StickyFlameSpawner")), TEXT("TrySpawnStickyFlame"));
        Connect(Spawner, FindPin(Spawn, UEdGraphSchema_K2::PN_Self));
        Connect(Point, FindPin(Spawn, TEXT("Location")));
        Connect(Normal, FindPin(Spawn, TEXT("Normal")));
        F.Set(TEXT("ShardLaid"), Spawn->GetReturnValuePin());
        Finish(F);
    }
    {
        GraphBuilder F(BP, TEXT("DOR_ShardFieldPulse"), Master);
        F.VoidResult = true;
        auto* Target = F.Input(TEXT("Receiver"), MakeObjectPinType(AActor::StaticClass()));
        auto* Field = F.Get(TEXT("ShardField"));
        auto* Sphere = F.Get(TEXT("ShardCollider"));
        auto* Need = F.Branch(F.Or(F.Not(F.Same(F.Get(Subject), Target)), F.Not(F.IsValid(Sphere))));
        F.Set(Subject, Target);
        F.Set(TEXT("ShardField"), nullptr);
        F.Set(TEXT("ShardCollider"), nullptr);
        auto* Type = AddNode<UK2Node_ClassDynamicCast>(F.G, 0, 0);
        Type->TargetType = AActor::StaticClass();
        Type->SetPurity(true);
        Type->AllocateDefaultPins();
        Connect(DOR578LoadStockClass(F, TEXT("/Game/WeaponsNTools/HeavyParticleCannon/Overclocks/OC_BonussesAndPenalties/BP_ShieldTransferModule.BP_ShieldTransferModule_C")), Type->GetCastSourcePin());
        auto* All = F.Call(UGameplayStatics::StaticClass(), TEXT("GetAllActorsOfClass"));
        Connect(Type->GetCastResultPin(), FindPin(All, TEXT("ActorClass")));
        auto* Loop = F.Each(FindPin(All, TEXT("OutActors")));
        auto* Candidate = FindPin(Loop, TEXT("Array Element"));
        auto* Attached = F.Same(F.Read(AActor::StaticClass(), TEXT("GetAttachParentActor"), Candidate), Target);
        auto* Owned = F.Same(F.Read(AActor::StaticClass(), TEXT("GetOwner"), Candidate), Target);
        F.Branch(F.Or(F.Or(Owned, Attached), F.Not(Above(F, Distance(F, Location(F, Candidate), Location(F, Target)), 5.f))));
        F.Set(TEXT("ShardField"), Candidate);
        F.Set(TEXT("ShardCollider"), F.Component(Candidate, USphereComponent::StaticClass()));
        F.Tail = FindPin(Loop, TEXT("Completed"));
        F.Merge(Need->GetElsePin());
        F.QuietRequire(F.And(F.IsValid(Field), F.IsValid(Sphere)));
        auto* Radius = F.Cache(TEXT("Radius"), F.Read(USphereComponent::StaticClass(), TEXT("GetScaledSphereRadius"), Sphere));
        F.QuietRequire(Above(F, Radius, 0.f));
        auto* Overlaps = F.Call(UPrimitiveComponent::StaticClass(), TEXT("GetOverlappingActors"));
        Connect(Sphere, FindPin(Overlaps, UEdGraphSchema_K2::PN_Self));
        auto* Enemies = F.Each(F.Cache(TEXT("Overlaps"), FindPin(Overlaps, TEXT("OverlappingActors"))));
        Connect(FindPin(Enemies, TEXT("Array Element")), FindPin(F.Self(TEXT("DOR_ShardHeat")), TEXT("Enemy")));
        F.Tail = FindPin(Enemies, TEXT("Completed"));
        FindWorld(F);
        F.Set(TEXT("ShardLaid"), nullptr, TEXT("false"));
        for (int i=0; i<12; ++i)
        {
            auto* Try = F.Self(TEXT("DOR_ShardSurface"));
            Connect(Location(F, Field), FindPin(Try, TEXT("Center")));
            Connect(Radius, FindPin(Try, TEXT("Radius")));
        }
        Finish(F);
    }
}

const TCHAR* Ignore = TEXT("ShardIgnored");
const TCHAR* Eye = TEXT("ShardEye");
const TCHAR* Traces = TEXT("ShardNativeHits");
const TCHAR* Free = TEXT("ShardFreeTerrain");
const TCHAR* Fields = TEXT("ShardFields");
const TCHAR* Touched = TEXT("ShardFieldContact");
const TCHAR* Forward = TEXT("ShardAim");
const TCHAR* Right = TEXT("ShardRight");
const TCHAR* Up = TEXT("ShardUp");
const TCHAR* Origins = TEXT("ShardShotOrigins");
const TCHAR* Rotations = TEXT("ShardShotAngles");
Pin Trace(GraphBuilder& F, Pin End);
#include "DORShardVisuals.inl"

// One FIFO entry per submission, including a miss. The async contact
// callbacks lack the transform. Remote +B8 Location is not an aim point.
void CaptureView(GraphBuilder& F)
{
    auto* Player = F.Field(F.Get(WeaponVar), AItem::StaticClass(), TEXT("Character"));
    F.QuietRequire(F.IsValid(Player));
    auto* Camera = F.Field(Player, APlayerCharacter::StaticClass(), TEXT("FirstPersonCamera"));
    auto* Own = F.Branch(F.And(Local(F), F.IsValid(Camera)));
    F.Append(F.Get(Origins), F.Read(USceneComponent::StaticClass(), TEXT("K2_GetComponentLocation"), Camera));
    F.Append(F.Get(Rotations), F.Read(USceneComponent::StaticClass(), TEXT("K2_GetComponentRotation"), Camera));
    auto* Captured = F.Tail;
    F.Tail = Own->GetElsePin();
    auto* Eyes = F.Call(AActor::StaticClass(), TEXT("GetActorEyesViewPoint"));
    Connect(Player, FindPin(Eyes, UEdGraphSchema_K2::PN_Self));
    F.Append(F.Get(Origins), FindPin(Eyes, TEXT("OutLocation")));
    F.Append(F.Get(Rotations), F.Read(APlayerCharacter::StaticClass(), TEXT("GetAimRotation"), Player));
    F.Merge(Captured);
}

void ConsumeView(GraphBuilder& F)
{
    auto* Weapon = F.Get(WeaponVar);
    F.Array(TEXT("Array_Clear"), F.Get(Ignore));
    F.Append(F.Get(Ignore), F.Field(Weapon, AItem::StaticClass(), TEXT("Character")));
    F.Append(F.Get(Ignore), Weapon);
    F.Set(Eye, F.At(F.Get(Origins), F.Int(0)));
    auto* Aim = F.At(F.Get(Rotations), F.Int(0));
    F.Set(Forward, Number(F, TEXT("GetForwardVector"), Aim, TEXT("InRot")));
    F.Set(Right, Number(F, TEXT("GetRightVector"), Aim, TEXT("InRot")));
    F.Set(Up, Number(F, TEXT("GetUpVector"), Aim, TEXT("InRot")));
    for (auto Name : {Origins, Rotations})
        Connect(F.Int(0), FindPin(F.Array(TEXT("Array_Remove"), F.Get(Name)), TEXT("IndexToRemove")));
    auto SetSlope = [&](const TCHAR* Name, const TCHAR* Maximum) {
        auto* Max = F.Field(F.Get(ScanVar), Native(TEXT("HitscanBaseComponent")), Maximum);
        auto* Positive = F.Branch(Above(F, Max, 0.f));
        F.Set(Name, Mul(F, F.Float(1.5f), Number(F, TEXT("DegTan"), Mul(F, Max, F.Float(.5f)))));
        auto* Live = F.Tail;
        F.Tail = Positive->GetElsePin();
        F.Set(Name, F.Float(1.5f * FMath::Tan(FMath::DegreesToRadians(10.f))));
        F.Merge(Live);
    };
    SetSlope(HorizontalSlope, TEXT("MaxHorizontalSpread"));
    SetSlope(VerticalSlope, TEXT("MaxVerticalSpread"));
}

Pin RequireInCone(GraphBuilder& F, Pin Offset)
{
    auto* Depth = F.Cache(TEXT("Depth"), F.Math(TEXT("Dot_VectorVector"), Offset, F.Get(Forward)));
    F.QuietRequire(Above(F, Depth, 0.f));
    auto Term = [&](const TCHAR* Axis, const TCHAR* Slope) {
        auto* Lateral = F.Math(TEXT("Dot_VectorVector"), Offset, F.Get(Axis));
        auto* Unit = F.Math(TEXT("Divide_FloatFloat"), Lateral, F.Get(Slope));
        return Mul(F, Unit, Unit);
    };
    auto* Square = Mul(F, Depth, Depth);
    auto* Radial = Add(F, Term(Right, HorizontalSlope), Term(Up, VerticalSlope));
    F.QuietRequire(F.Math(TEXT("LessEqual_FloatFloat"), Radial, Square));
    return F.Math(TEXT("Divide_FloatFloat"), Radial, Square);
}

// Persistent entries represent platform patches. Keep the first anchor while lit instead
// of moving it with each ray. A patch disappears from the active set on the first empty volley.
const TCHAR* Patches = TEXT("ShardPatches");
const TCHAR* Charge = TEXT("ShardCharge");
const TCHAR* BeamHits = TEXT("ShardPlatformRays");
const TCHAR* Burnt = TEXT("ShardSpent");
const TCHAR* Assigned = TEXT("ShardPatchAssigned");
const TCHAR* Anchor = TEXT("ShardAnchor");
const TCHAR* ChosenAnchor = TEXT("ShardChosenAnchor");
const TCHAR* FoundSecond = TEXT("ShardSecondFound");
const TCHAR* Preferred = TEXT("ShardPreferred");
const TCHAR* Alternate = TEXT("ShardAlternate");
const TCHAR* PlatformFace = TEXT("ShardPlatformFace");
const TCHAR* ScoreBest = TEXT("ShardPlatformScore");
const TCHAR* Remember = TEXT("ShardRemember");
const TCHAR* ContactPoints = TEXT("ShardPlatformPoints");
const TCHAR* ContactPatches = TEXT("ShardContactPatches");
const TCHAR* ContactIndices = TEXT("ShardContactIndices");

Pin Vertical(GraphBuilder& F, Pin Vector)
{
    auto* Out = F.Call(UKismetMathLibrary::StaticClass(), TEXT("BreakVector"));
    Connect(Vector, FindPin(Out, TEXT("InVec")));
    return FindPin(Out, TEXT("Z"));
}
Pin SamePlatform(GraphBuilder& F, Pin A, Pin B)
{
    // Platforms are CSG terrain, not separate actors. Keep stacked layers separate.
    auto* Height = Number(F, TEXT("Abs"), Vertical(F, Minus(F, A, B)));
    return F.Not(F.Or(Above(F, Height, 48.f), Above(F, Distance(F, A, B, true), 200.f)));
}
void AddPlatform(UBlueprint* BP, UClass* Master, UClass* Beams, UClass* Section)
{
    auto HitType = MakeStructPinType(TBaseStructure<FHitResult>::Get());
    AddTypedVariable(BP, Traces, ListOf(HitType));
    AddTypedVariable(BP, Free, MakeIntPinType(true));
    AddTypedVariable(BP, PlatformFace, MakeIntPinType());
    for (auto Name : {ContactPatches, ContactIndices}) AddTypedVariable(BP, Name, MakeIntPinType(true));
    for (auto Name : {Preferred, Alternate}) AddTypedVariable(BP, Name, HitType);
    AddTypedVariable(BP, ScoreBest, MakeFloatPinType());
    AddTypedVariable(BP, Remember, MakeBoolPinType());
    AddTypedVariable(BP, ContactPoints, ListOf(VectorType()));
    AddVisuals(BP, Master, Beams, false);
    AddTypedVariable(BP, Patches, ListOf(VectorType()));
    AddTypedVariable(BP, Charge, ListOf(MakeFloatPinType()));
    AddTypedVariable(BP, BeamHits, MakeIntPinType(true));
    AddTypedVariable(BP, Burnt, ListOf(VectorType()));
    AddTypedVariable(BP, Assigned, MakeBoolPinType());
    AddTypedVariable(BP, Anchor, VectorType());
    AddTypedVariable(BP, ChosenAnchor, VectorType());
    AddTypedVariable(BP, FoundSecond, MakeBoolPinType());
    // Horizontal sections of isolated platform pieces are approximately circular.
    // The midpoints of the two opposing chords recover a stable centre even when
    // rays strike opposite rims. Ignore obstructed axes and merged long chords.
    {
        GraphBuilder F(BP, TEXT("DOR_ShardChord"), Master);
        F.VoidResult = true;
        auto* Origin = F.Input(TEXT("Origin"), VectorType());
        auto* Axis = F.Input(TEXT("Axis"), VectorType());
        auto* Handle = F.Input(TEXT("Handle"), MakeIntPinType());
        auto* Delta = Scale(F, Axis, F.Float(420.f));
        auto* Low = TerrainHit(F, Minus(F, Origin, Delta), Origin);
        auto* High = TerrainHit(F, Plus(F, Origin, Delta), Origin);
        for (auto* Boundary : {Low, High}) F.QuietRequire(F.Eq(Handle, FindPin(Boundary, TEXT("Material"))));
        auto* A = FindPin(Low, TEXT("Position"));
        auto* B = FindPin(High, TEXT("Position"));
        auto* Width = F.Math(TEXT("Dot_VectorVector"), Minus(F, B, A), Axis);
        F.QuietRequire(F.And(Above(F, Width, 20.f), F.Not(Above(F, Width, 410.f))));
        auto* Midpoint = Scale(F, Plus(F, A, B), F.Float(.5f));
        auto* Shift = F.Math(TEXT("Dot_VectorVector"), Minus(F, Midpoint, F.Get(Anchor)), Axis);
        F.Set(Anchor, Plus(F, F.Get(Anchor), Scale(F, Axis, Shift)));
        Finish(F);
    }
    {
        GraphBuilder F(BP, TEXT("DOR_ShardCenter"), Master);
        F.VoidResult = true;
        auto* Impact = F.Input(TEXT("Point"), VectorType());
        auto* Normal = F.Input(TEXT("Normal"), VectorType());
        auto* Handle = F.Input(TEXT("Handle"), MakeIntPinType());
        auto* Step = Scale(F, Normal, F.Float(12.f));
        F.Set(Anchor, Impact);
        for (auto Axis : {TEXT("X"), TEXT("Y")})
        {
            auto* Direction = F.Call(UKismetMathLibrary::StaticClass(), TEXT("MakeVector"));
            FindPin(Direction, Axis)->DefaultValue = TEXT("1.0");
            auto* Chord = F.Self(TEXT("DOR_ShardChord"));
            Connect(Minus(F, Impact, Step), FindPin(Chord, TEXT("Origin")));
            Connect(Direction->GetReturnValuePin(), FindPin(Chord, TEXT("Axis")));
            Connect(Handle, FindPin(Chord, TEXT("Handle")));
        }
        Finish(F);
    }
    auto Locate = [](GraphBuilder& F, Pin Point, Pin Normal, Pin Handle) {
        auto* Center = F.Self(TEXT("DOR_ShardCenter"));
        Connect(Point, FindPin(Center, TEXT("Point")));
        Connect(Normal, FindPin(Center, TEXT("Normal")));
        Connect(Handle, FindPin(Center, TEXT("Handle")));
    };
    {
        GraphBuilder F(BP, TEXT("DOR_ShardGuideRay"), Master);
        F.VoidResult = true;
        auto* Slot = F.Input(TEXT("Patch"), MakeIntPinType());
        auto* Sample = F.Input(TEXT("Sample"), HitType);
        auto* Count = F.Cache(TEXT("Existing"), F.At(F.Get(BeamHits), Slot));
        F.QuietRequire(F.Greater(F.Int(2), Count));
        auto* Missing = F.Branch(F.Greater(F.Int(8), F.Count(F.Get(Traces))));
        F.Append(F.Get(Traces), Sample);
        auto* Added = F.Tail;
        F.Tail = Missing->GetElsePin();
        // No ray IDs survive the scan. Only displace proven, non-platform
        // terrain, never a unit, an unknown contact or another lit patch.
        F.QuietRequire(F.Greater(F.Count(F.Get(Free)), F.Int(0)));
        auto* LastIndex = F.Cache(TEXT("FreeSlot"), F.Math(TEXT("Subtract_IntInt"), F.Count(F.Get(Free)), F.Int(1)));
        WriteIndex(F, Traces, F.At(F.Get(Free), LastIndex), Sample);
        Connect(LastIndex, FindPin(F.Array(TEXT("Array_Remove"), F.Get(Free)), TEXT("IndexToRemove")));
        F.Merge(Added);
        WriteIndex(F, BeamHits, Slot, F.Math(TEXT("Add_IntInt"), Count, F.Int(1)));
        Finish(F);
    }
    {
        GraphBuilder F(BP, TEXT("DOR_ShardPatch"), Master);
        F.VoidResult = true;
        auto* Hit = F.Input(TEXT("Sample"), HitType);
        auto* Aimed = F.Input(TEXT("Aimed"), MakeBoolPinType());
        auto* Handle = F.Input(TEXT("Handle"), MakeIntPinType());
        auto* Split = F.Call(UGameplayStatics::StaticClass(), TEXT("BreakHitResult"));
        Connect(Hit, FindPin(Split, TEXT("Hit")));
        auto* Impact = FindPin(Split, TEXT("ImpactPoint"));
        auto* Material = F.Call(Native(TEXT("DeepCSGWorld")), TEXT("BPGetTerrainMaterial"));
        Connect(F.Get(Surface), FindPin(Material, UEdGraphSchema_K2::PN_Self));
        Connect(Handle, FindPin(Material, TEXT("Handle")));
        auto* Mat = F.Cache(TEXT("Mat"), Material->GetReturnValuePin());
        F.QuietRequire(F.IsValid(Mat));
        auto* Platform = F.Field(F.Get(WeaponVar), Native(TEXT("HeavyParticleCannon")), TEXT("PlatformTerrainType"));
        F.QuietRequire(F.IsValid(Platform));
        auto* Other = F.Branch(F.Not(F.Same(F.Field(Mat, Native(TEXT("TerrainMaterial")), TEXT("TerrainType")), Platform)));
        F.QuietRequire(F.Not(Aimed));
        auto* Actor = FindPin(Split, TEXT("HitActor"));
        auto* Known = F.Branch(F.IsValid(Actor));
        F.QuietRequire(F.Not(F.IsValid(F.Component(Actor, Native(TEXT("HealthComponentBase"))))));
        F.Merge(Known->GetElsePin());
        // Penetration may produce more contacts than visible slots.
        F.QuietRequire(F.Greater(F.Int(9), F.Count(F.Get(Traces))));
        F.Append(F.Get(Free), F.Math(TEXT("Subtract_IntInt"), F.Count(F.Get(Traces)), F.Int(1)));
        F.Done();
        F.Tail = Other->GetElsePin();
        Locate(F, Impact, FindPin(Split, TEXT("ImpactNormal")), Handle);
        auto* Point = F.Get(Anchor);
        F.Set(Assigned, nullptr, TEXT("false"));
        auto* Used = F.Each(F.Get(Burnt));
        F.Branch(SamePlatform(F, FindPin(Used, TEXT("Array Element")), Point));
        F.Set(Assigned, nullptr, TEXT("true"));
        F.Tail = FindPin(Used, TEXT("Completed"));
        F.QuietRequire(F.Not(F.Get(Assigned)));
        auto* Slot = F.Cache(TEXT("PatchIndex"), F.Count(F.Get(Patches)));
        auto* Loop = F.Each(F.Get(Patches));
        F.Branch(F.And(F.Not(F.Get(Assigned)), SamePlatform(F, FindPin(Loop, TEXT("Array Element")), Point)));
        F.Set(F.Variable(Slot), FindPin(Loop, TEXT("Array Index")));
        F.Set(Assigned, nullptr, TEXT("true"));
        F.Tail = FindPin(Loop, TEXT("Completed"));
        auto* New = F.Branch(F.Not(F.Get(Assigned)));
        F.Append(F.Get(Patches), Point);
        F.Append(F.Get(Charge), F.Float(0.f));
        F.Append(F.Get(BeamHits), F.Int(0));
        F.Merge(New->GetElsePin());
        auto* Guide = F.Branch(Aimed);
        // Re-aim up to two already occupied terrain slots on this patch.
        // Their charge is already booked. Replace in place, once, so
        // the actual payload and its presentation share one location.
        auto* Redirected = F.Cache(TEXT("Redirected"), F.Int(0));
        auto* Existing = F.Each(F.Get(ContactPatches));
        F.Branch(F.And(F.Eq(FindPin(Existing, TEXT("Array Element")), Slot), F.Greater(F.Int(2), Redirected)));
        auto* Index = F.At(F.Get(ContactIndices), FindPin(Existing, TEXT("Array Index")));
        F.Branch(F.Greater(F.Int(8), Index));
        auto* First = F.Branch(F.Eq(Redirected, F.Int(0)));
        WriteIndex(F, Traces, Index, Hit);
        auto* Placed = F.Tail;
        F.Tail = First->GetElsePin();
        WriteIndex(F, Traces, Index, F.Get(Alternate));
        F.Merge(Placed);
        F.Set(F.Variable(Redirected), F.Math(TEXT("Add_IntInt"), Redirected, F.Int(1)));
        F.Tail = FindPin(Existing, TEXT("Completed"));
        auto* Both = F.Branch(F.Eq(F.At(F.Get(BeamHits), Slot), F.Int(0)));
        {
            auto* Try = F.Self(TEXT("DOR_ShardGuideRay"));
            Connect(Slot, FindPin(Try, TEXT("Patch")));
            Connect(Hit, FindPin(Try, TEXT("Sample")));
        }
        F.Merge(Both->GetElsePin());
        auto* Second = F.Self(TEXT("DOR_ShardGuideRay"));
        Connect(Slot, FindPin(Second, TEXT("Patch")));
        Connect(F.Get(Alternate), FindPin(Second, TEXT("Sample")));
        F.Done();
        F.Tail = Guide->GetElsePin();
        F.Append(F.Get(ContactPoints), Impact);
        F.Append(F.Get(ContactPatches), Slot);
        F.Append(F.Get(ContactIndices), F.Math(TEXT("Subtract_IntInt"), F.Count(F.Get(Traces)), F.Int(1)));
        WriteIndex(F, BeamHits, Slot, F.Math(TEXT("Add_IntInt"), F.At(F.Get(BeamHits), Slot), F.Int(1)));
        Finish(F);
    }
    {
        GraphBuilder F(BP, TEXT("DOR_ShardProcessRay"), Master);
        F.VoidResult = true;
        auto* Hit = F.Input(TEXT("Hit"), HitType);
        F.Append(F.Get(Traces), Hit);
        auto* Split = F.Call(UGameplayStatics::StaticClass(), TEXT("BreakHitResult"));
        Connect(Hit, FindPin(Split, TEXT("Hit")));
        // Compact remote terrain hits may lack the actor. Never convert
        // a known unit or prop into movable terrain near the CSG surface.
        auto* Actor = FindPin(Split, TEXT("HitActor"));
        FindWorld(F);
        // Shipping terrain meshes belong to FSDEngine sections, independent
        // of the FSD world service used to query their terrain materials.
        auto* Compact = F.Branch(F.Not(F.IsValid(Actor)));
        auto* NoActor = F.Tail;
        F.Tail = Compact->GetElsePin();
        auto* Mesh = F.Branch(F.IsValid(F.Cast(Actor, Section)));
        auto* Accepted = F.Tail;
        F.Tail = Mesh->GetElsePin();
        auto* Other = F.Branch(F.Not(F.Same(Actor, F.Get(Surface))));
        F.Done();
        F.Tail = Other->GetElsePin();
        F.Merge(Accepted);
        F.Merge(NoActor);
        auto* Impact = FindPin(Split, TEXT("ImpactPoint"));
        auto* Normal = FindPin(Split, TEXT("ImpactNormal"));
        auto* Step = Scale(F, Normal, F.Float(12.f));
        auto* Terrain = TerrainHit(F, Plus(F, Impact, Step), Minus(F, Impact, Step));
        F.QuietRequire(Above(F, F.Math(TEXT("Dot_VectorVector"), FindPin(Terrain, TEXT("Normal")), Normal), 0.f));
        auto* Patch = F.Self(TEXT("DOR_ShardPatch"));
        Connect(Hit, FindPin(Patch, TEXT("Sample")));
        Connect(FindPin(Terrain, TEXT("Material")), FindPin(Patch, TEXT("Handle")));
        Finish(F);
    }
    {
        // One independent cast per direction. Missing terrain exits only
        // this probe. No candidate evaluation can charge or consume a ray.
        GraphBuilder F(BP, TEXT("DOR_ShardProbe"), Master);
        F.VoidResult = true;
        auto* Offset = F.Input(TEXT("Offset"), VectorType());
        auto* Second = F.Input(TEXT("Second"), MakeBoolPinType());
        auto* Score = F.Cache(TEXT("Score"), RequireInCone(F, Offset));
        F.QuietRequire(F.Or(F.And(Second, F.Not(F.Get(FoundSecond))),
            F.And(F.Not(Second), F.Math(TEXT("Less_FloatFloat"), Score, F.Get(ScoreBest)))));
        auto* Axis = Number(F, TEXT("Normal"), Offset);
        auto* Terrain = TerrainHit(F, F.Get(Eye), Plus(F, F.Get(Eye), Scale(F, Axis, F.Float(50000.f))));
        auto* Point = FindPin(Terrain, TEXT("Position"));
        auto* Normal = FindPin(Terrain, TEXT("Normal"));
        auto* Handle = FindPin(Terrain, TEXT("Material"));
        auto* Material = F.Call(Native(TEXT("DeepCSGWorld")), TEXT("BPGetTerrainMaterial"));
        Connect(F.Get(Surface), FindPin(Material, UEdGraphSchema_K2::PN_Self));
        Connect(Handle, FindPin(Material, TEXT("Handle")));
        auto* Mat = F.Cache(TEXT("Mat"), Material->GetReturnValuePin());
        F.QuietRequire(F.IsValid(Mat));
        auto* Platform = F.Field(F.Get(WeaponVar), Native(TEXT("HeavyParticleCannon")), TEXT("PlatformTerrainType"));
        F.QuietRequire(F.IsValid(Platform));
        F.QuietRequire(F.Same(F.Field(Mat, Native(TEXT("TerrainMaterial")), TEXT("TerrainType")), Platform));
        auto* Blocker = F.Call(UGameplayStatics::StaticClass(), TEXT("BreakHitResult"));
        Connect(Trace(F, Point), FindPin(Blocker, TEXT("Hit")));
        auto* Obstacle = FindPin(Blocker, TEXT("HitActor"));
        auto* TerrainActor = F.Or(F.Same(Obstacle, F.Get(Surface)), F.IsValid(F.Cast(Obstacle, Section)));
        auto* Terminal = F.And(TerrainActor,
            F.Not(Above(F, Distance(F, FindPin(Blocker, TEXT("ImpactPoint")), Point), 12.f)));
        auto* Blocked = F.Branch(F.And(FindPin(Blocker, TEXT("bBlockingHit")), F.Not(Terminal)));
        F.Done();
        F.Tail = Blocked->GetElsePin();
        Locate(F, Point, Normal, Handle);
        auto* Used = F.Each(F.Get(Burnt));
        F.Branch(SamePlatform(F, FindPin(Used, TEXT("Array Element")), F.Get(Anchor)));
        F.Done();
        F.Tail = FindPin(Used, TEXT("Completed"));
        auto* Hit = F.Call(UGameplayStatics::StaticClass(), TEXT("MakeHitResult"));
        FindPin(Hit, TEXT("bBlockingHit"))->DefaultValue = TEXT("true");
        Connect(F.Get(Eye), FindPin(Hit, TEXT("TraceStart")));
        for (auto Name : {TEXT("Location"), TEXT("ImpactPoint"), TEXT("TraceEnd")}) Connect(Point, FindPin(Hit, Name));
        for (auto Name : {TEXT("Normal"), TEXT("ImpactNormal")}) Connect(Normal, FindPin(Hit, Name));
        auto* Other = F.Branch(Second);
        F.QuietRequire(F.Eq(Handle, F.Get(PlatformFace)));
        F.QuietRequire(SamePlatform(F, F.Get(ChosenAnchor), F.Get(Anchor)));
        F.Set(Alternate, Hit->GetReturnValuePin());
        F.Set(FoundSecond, nullptr, TEXT("true"));
        F.Done();
        F.Tail = Other->GetElsePin();
        F.Set(Preferred, Hit->GetReturnValuePin());
        F.Set(ChosenAnchor, F.Get(Anchor));
        F.Set(PlatformFace, Handle);
        F.Set(ScoreBest, Score);
        Finish(F);
    }
    {
        GraphBuilder F(BP, TEXT("DOR_ShardAimPlatform"), Master);
        F.VoidResult = true;
        auto* Gun = F.Get(WeaponVar);
        auto* Player = F.Field(Gun, AItem::StaticClass(), TEXT("Character"));
        F.QuietRequire(F.IsValid(Player));
        F.QuietRequire(F.Same(Gun, F.Read(APlayerCharacter::StaticClass(), TEXT("GetEquippedItem"), Player)));
        FindWorld(F);
        auto Probe = [&](Pin Direction, bool Second = false) {
            auto* Try = F.Self(TEXT("DOR_ShardProbe"));
            Connect(Direction, FindPin(Try, TEXT("Offset")));
            if (Second) FindPin(Try, TEXT("Second"))->DefaultValue = TEXT("true");
        };
        auto Offset = [&](Pin Point) { return Minus(F, Point, F.Get(Eye)); };
        auto PreferredDirection = [&]() {
            auto* Split = F.Call(UGameplayStatics::StaticClass(), TEXT("BreakHitResult"));
            Connect(F.Get(Preferred), FindPin(Split, TEXT("Hit")));
            return Offset(FindPin(Split, TEXT("ImpactPoint")));
        };
        auto* Previous = F.Cache(TEXT("Held"), PreferredDirection());
        F.Set(ScoreBest, F.Float(2.f));
        Probe(F.Get(Forward));
        auto* Held = F.Branch(F.Get(Remember));
        Probe(Previous);
        F.Merge(Held->GetElsePin());
        auto* ActualPoints = F.Each(F.Get(ContactPoints));
        Probe(Offset(FindPin(ActualPoints, TEXT("Array Element"))));
        F.Tail = FindPin(ActualPoints, TEXT("Completed"));
        // Search two elliptical rings only if neither the reticle, a
        // revalidated lock nor an actual contact provided a visible point.
        auto* Search = F.Branch(Above(F, F.Get(ScoreBest), 1.f));
        for (float Radius : {.38f, .82f})
        {
            for (int i = 0; i < 8; ++i)
            {
                const float Angle = i * PI / 4.f;
                auto* X = Scale(F, F.Get(Right), Mul(F, F.Get(HorizontalSlope), F.Float(Radius * FMath::Cos(Angle))));
                auto* Y = Scale(F, F.Get(Up), Mul(F, F.Get(VerticalSlope), F.Float(Radius * FMath::Sin(Angle))));
                Probe(Plus(F, F.Get(Forward), Plus(F, X, Y)));
            }
        }
        F.Merge(Search->GetElsePin());
        F.Set(Remember, F.Not(Above(F, F.Get(ScoreBest), 1.f)));
        F.QuietRequire(F.Get(Remember));
        F.Set(Alternate, F.Get(Preferred));
        F.Set(FoundSecond, nullptr, TEXT("false"));
        for (auto Axis : {Right, Up})
            for (float Side : {24.f, -24.f})
                Probe(Plus(F, PreferredDirection(), Scale(F, F.Get(Axis), F.Float(Side))), true);
        auto* Patch = F.Self(TEXT("DOR_ShardPatch"));
        Connect(F.Get(Preferred), FindPin(Patch, TEXT("Sample")));
        Connect(F.Get(PlatformFace), FindPin(Patch, TEXT("Handle")));
        FindPin(Patch, TEXT("Aimed"))->DefaultValue = TEXT("true");
        Finish(F);
    }
    {
        GraphBuilder F(BP, FinishHandler, Master);
        F.VoidResult = true;
        // The firing delegate, including a genuine miss, is the only source
        // of a volley. Resolve guidance after counting all real contacts.
        F.Self(TEXT("DOR_ShardAimPlatform"));
        F.Array(TEXT("Array_Clear"), F.Get(Ends));
        auto* Rays = F.Each(F.Get(Traces));
        auto* Ray = FindPin(Rays, TEXT("Array Element"));
        auto* Split = F.Call(UGameplayStatics::StaticClass(), TEXT("BreakHitResult"));
        Connect(Ray, FindPin(Split, TEXT("Hit")));
        F.Append(F.Get(Ends), FindPin(Split, TEXT("ImpactPoint")));
        F.Branch(Authority(F));
        auto* Saved = F.Get(SavedDamage);
        F.Branch(F.And(F.IsValid(Saved), F.IsValid(F.Get(SilentDamage))));
        F.Branch(F.Same(F.Field(F.Get(ScanVar), Native(TEXT("HitscanBaseComponent")), TEXT("DamageComponent")), F.Get(SilentDamage)));
        auto* Impact = F.Call(Native(TEXT("DamageComponent")), TEXT("DamageTargetFromHit"));
        Connect(Saved, FindPin(Impact, UEdGraphSchema_K2::PN_Self));
        Connect(Ray, FindPin(Impact, TEXT("HitResult")));
        F.Tail = FindPin(Rays, TEXT("Completed"));
        for (auto List : {Traces, Free, ContactPoints, ContactPatches, ContactIndices}) F.Array(TEXT("Array_Clear"), F.Get(List));
        F.Set(HasEndpoints, nullptr, TEXT("true"));
        // Reverse indices allow in-place retirement without skipping a surviving slot.
        auto* Snapshot = F.Cache(TEXT("Snapshot"), F.Get(Patches));
        auto* Loop = F.Each(Snapshot);
        auto* Index = F.Cache(TEXT("Index"), F.Math(TEXT("Subtract_IntInt"),
            F.Math(TEXT("Subtract_IntInt"), F.Count(Snapshot), F.Int(1)), FindPin(Loop, TEXT("Array Index"))));
        auto* Count = F.Cache(TEXT("Count"), F.At(F.Get(BeamHits), Index));
        auto* Lit = F.Branch(F.Greater(Count, F.Int(0)));
        auto* Seconds = Mul(F, Cycle(F), Mul(F, F.Float(.4f), Number(F, TEXT("Conv_IntToFloat"), Count, TEXT("InInt"))));
        auto* Total = F.Cache(TEXT("Total"), Add(F, F.At(F.Get(Charge), Index), Seconds));
        WriteIndex(F, Charge, Index, Total);
        WriteIndex(F, BeamHits, Index, F.Int(0));
        F.Branch(Above(F, Total, 1.199999f));
        auto* Point = F.Cache(TEXT("Point"), F.At(Snapshot, Index));
        F.Append(F.Get(Burnt), Point);
        auto* Host = F.Branch(Authority(F));
        auto* Fire = F.Call(Native(TEXT("HeavyParticleCannon")), TEXT("Server_ExplodePlatform"));
        Connect(F.Get(WeaponVar), FindPin(Fire, UEdGraphSchema_K2::PN_Self));
        Connect(Point, FindPin(Fire, TEXT("Location")));
        F.Merge(Host->GetElsePin());
        F.Merge(Lit->GetElsePin());
        for (auto Name : {Patches, Charge, BeamHits})
            Connect(Index, FindPin(F.Array(TEXT("Array_Remove"), F.Get(Name)), TEXT("IndexToRemove")));
        F.Tail = FindPin(Loop, TEXT("Completed"));
        Finish(F);
    }
}

const TCHAR* Wounded = TEXT("ShardMissingShield");
const TCHAR* Full = TEXT("ShardFullShield");
const TCHAR* Enemies = TEXT("ShardEnemySamples");
const TCHAR* Eligible = TEXT("ShardEligibleEnemies");
const TCHAR* Locked = TEXT("ShardLocks");
const TCHAR* HitOwners = TEXT("ShardNativeHitActors");
const TCHAR* Seen = TEXT("ShardSeen");
const TCHAR* Since = TEXT("ShardSince");
const TCHAR* Last = TEXT("ShardSeenAt");
const TCHAR* StartTime = TEXT("ShardGrowthStart");

Pin Trace(GraphBuilder& F, Pin End)
{
    auto* Node = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("LineTraceSingle"));
    Connect(F.Get(Eye), FindPin(Node, TEXT("Start")));
    Connect(End, FindPin(Node, TEXT("End")));
    Connect(F.Get(Ignore), FindPin(Node, TEXT("ActorsToIgnore")));
    FindPin(Node, TEXT("TraceChannel"))->DefaultValue = StaticEnum<ETraceTypeQuery>()->GetNameStringByValue(
        UEngineTypes::ConvertToTraceType(ECC_GameTraceChannel3));
    FindPin(Node, TEXT("bTraceComplex"))->DefaultValue = TEXT("true");
    return FindPin(Node, TEXT("OutHit"));
}
Pin TargetOf(GraphBuilder& F, Pin Hit)
{
    auto* Split = F.Call(UGameplayStatics::StaticClass(), TEXT("BreakHitResult"));
    Connect(Hit, FindPin(Split, TEXT("Hit")));
    return FindPin(Split, TEXT("HitActor"));
}
Pin Age(GraphBuilder& F, Pin Target, const TCHAR* Keys, const TCHAR* Began, const TCHAR* Recent)
{
    auto* Index = F.Cache(TEXT("Slot"), F.Find(F.Get(Keys), Target));
    auto* Missing = F.Branch(F.Eq(Index, F.Int(-1)));
    F.Set(F.Variable(Index), F.Count(F.Get(Keys)));
    F.Append(F.Get(Keys), Target);
    F.Append(F.Get(Began), Now(F));
    F.Append(F.Get(Recent), Now(F));
    F.Merge(Missing->GetElsePin());
    auto* Expired = F.Branch(Above(F, Sub(F, Now(F), F.At(F.Get(Recent), Index)), .25f));
    WriteIndex(F, Began, Index, Now(F));
    F.Merge(Expired->GetElsePin());
    WriteIndex(F, Recent, Index, Now(F));
    return F.Cache(TEXT("Age"), Sub(F, Now(F), F.At(F.Get(Began), Index)));
}


void AddPrismHit(UBlueprint* BP, UClass* Master)
{
    auto* Health = Native(TEXT("HealthComponent"));
    auto* Damage = Native(TEXT("DamageComponent"));
    auto* Base = Native(TEXT("HealthComponentBase"));
    auto* Sentry = Native(TEXT("RedeployableSentryGun"));
    {
        GraphBuilder F(BP, TEXT("DOR_ShardSupportImpact"), Master);
        F.VoidResult = true;
        auto* Hit = F.Input(TEXT("Result"), MakeStructPinType(TBaseStructure<FHitResult>::Get()));
        auto* Guide = F.Input(TEXT("Guide"), MakeObjectPinType(AActor::StaticClass()));
        auto* Target = F.Cache(TEXT("HitTarget"), TargetOf(F, Hit));
        // A sentry may ignore HitScan. A guided ray to its collision centre
        // is valid if unobstructed, or when the first blocker is the sentry.
        auto* Guided = F.Branch(F.IsValid(Guide));
        F.Set(F.Variable(Target), Guide);
        auto* Aim = AimPoint(F, Guide);
        F.Append(F.Get(Ends), Aim);
        auto* GuidedEnd = F.Tail;
        F.Tail = Guided->GetElsePin();
        auto* Split = F.Call(UGameplayStatics::StaticClass(), TEXT("BreakHitResult"));
        Connect(Hit, FindPin(Split, TEXT("Hit")));
        F.Append(F.Get(Ends), FindPin(Split, TEXT("ImpactPoint")));
        F.Merge(GuidedEnd);
        auto* Player = F.IsValid(F.Cast(Target, APlayerCharacter::StaticClass()));
        auto* Turret = F.Cache(TEXT("Sentry"), F.Cast(Target, Sentry));
        auto* PayloadComponent = F.Field(F.Get(WeaponVar), Native(TEXT("HeavyParticleCannon")), TEXT("Damage"));
        F.QuietRequire(F.IsValid(PayloadComponent));
        auto* Friendly = F.Branch(F.Or(Player, F.IsValid(Turret)));
        auto* FriendlyPath = F.Tail;
        F.Tail = Friendly->GetElsePin();
        F.QuietRequire(Authority(F));
        F.QuietRequire(F.IsValid(F.Get(SilentDamage)));
        F.QuietRequire(F.Same(F.Field(F.Get(ScanVar), Native(TEXT("HitscanBaseComponent")), TEXT("DamageComponent")), F.Get(SilentDamage)));
        auto* Direct = F.Call(Damage, TEXT("DamageTargetFromHit"));
        Connect(PayloadComponent, FindPin(Direct, UEdGraphSchema_K2::PN_Self));
        Connect(Hit, FindPin(Direct, TEXT("HitResult")));
        F.Done();
        F.Tail = FriendlyPath;
        F.QuietRequire(F.Not(F.Same(Target, F.Field(F.Get(WeaponVar), AItem::StaticClass(), TEXT("Character")))));
        auto* IsPlayer = F.Branch(Player);
        auto* Receiver = F.Cache(TEXT("Receiver"), F.Component(Target, Health));
        F.QuietRequire(F.IsValid(Receiver));
        F.QuietRequire(F.Not(F.Read(Base, TEXT("IsDead"), Receiver)));
        auto* Needs = F.Branch(F.And(Authority(F),
            F.Math(TEXT("Less_FloatFloat"), F.Read(Health, TEXT("GetArmorPct"), Receiver), F.Float(1.f))));
        auto* Restore = F.Call(Health, TEXT("HealArmor"));
        Connect(Receiver, FindPin(Restore, UEdGraphSchema_K2::PN_Self));
        Connect(F.Float(.3f), FindPin(Restore, TEXT("amount")));
        F.Merge(Needs->GetElsePin());
        F.QuietRequire(F.Not(F.Math(TEXT("Less_FloatFloat"), F.Read(Health, TEXT("GetArmorPct"), Receiver), F.Float(1.f))));
        auto* FullPlayer = F.Tail;
        F.Tail = IsPlayer->GetElsePin();
        F.QuietRequire(F.Read(Sentry, TEXT("GetIsDeployed"), Turret));
        F.Merge(FullPlayer);

        // One growth clock per receiver, regardless of the number of rays on this shot.
        // Prism field grows to the live beam radius plus the scaled bonus.
        auto* FieldEmitter = F.Cache(TEXT("Emitter"), F.Component(F.Get(WeaponVar), Native(TEXT("ExplosionComponent"))));
        F.QuietRequire(F.IsValid(FieldEmitter));
        auto* Elapsed = Add(F, Age(F, Target, Fields, StartTime, Touched), Cycle(F));
        auto* Radius = F.Cache(TEXT("OldRadius"), F.Field(PayloadComponent, Damage, TEXT("DamageRadius")));
        auto* Inner = F.Cache(TEXT("OldInner"), F.Field(PayloadComponent, Damage, TEXT("MaxDamageRadius")));
        auto* Ramp = F.Math(TEXT("FMin"), F.Float(1.f), Mul(F, Elapsed, F.Float(10.f)));
        auto* Growth = F.Math(TEXT("FMax"), F.Float(0.f), F.Math(TEXT("FMin"), F.Float(1.f),
            Mul(F, Sub(F, Elapsed, F.Float(.1f)), F.Float(1.f / .65f))));
        auto* GrowthLeft = F.Cache(TEXT("Remaining"), Sub(F, F.Float(1.f), Growth));
        auto* Progress = Sub(F, F.Float(1.f), Mul(F, GrowthLeft, Mul(F, GrowthLeft, GrowthLeft)));
        auto* Range = F.Cache(TEXT("FieldRange"), Add(F, Mul(F, Radius, Ramp), Mul(F, Progress, F.Float(135.f))));
        F.QuietRequire(Above(F, Radius, 0.f));
        auto* Visual = F.Self(TEXT("DOR_ShardHalo"));
        Connect(Target, FindPin(Visual, TEXT("Receiver")));
        Connect(Range, FindPin(Visual, TEXT("Radius")));
        Connect(Add(F, Radius, F.Float(135.f)), FindPin(Visual, TEXT("FinalRadius")));
        F.QuietRequire(Authority(F));
        F.Put(PayloadComponent, Damage, TEXT("DamageRadius"), Range);
        F.Put(PayloadComponent, Damage, TEXT("MaxDamageRadius"), Mul(F, Range, F.Math(TEXT("Divide_FloatFloat"), Inner, Radius)));
        // Null direct target. The original NoFriendlyFireFromRadial and radial channel
        // remain on the live component, including both stock 1.2 and 0.3 leaves.
        auto* Pulse = F.Call(Native(TEXT("ExplosionBaseComponent")), TEXT("DamageOnly"));
        Connect(FieldEmitter, FindPin(Pulse, UEdGraphSchema_K2::PN_Self));
        Connect(Location(F, Target), FindPin(Pulse, TEXT("Location")));
        Connect(PayloadComponent, FindPin(Pulse, TEXT("DamageComponent")));
        F.Put(PayloadComponent, Damage, TEXT("MaxDamageRadius"), Inner);
        F.Put(PayloadComponent, Damage, TEXT("DamageRadius"), Radius);
        Finish(F);
    }
    {
        GraphBuilder F(BP, TEXT("DOR_ShardCandidate"), Master);
        F.VoidResult = true;
        auto* Candidate = F.Input(TEXT("Candidate"), MakeObjectPinType(AActor::StaticClass()));
        F.QuietRequire(F.IsValid(Candidate));
        F.QuietRequire(F.Not(F.Contains(F.Get(Ignore), Candidate)));
        auto* Center = F.Cache(TEXT("Center"), AimPoint(F, Candidate));
        auto* Path = F.Cache(TEXT("Relative"), Minus(F, Center, F.Get(Eye)));
        RequireInCone(F, Path);
        // Only a new ally/sentry guide could bypass the native trace reach.
        F.QuietRequire(F.Or(F.Contains(F.Get(HitOwners), Candidate),
            F.Not(Above(F, Distance(F, Center, F.Get(Eye)), 50000.f))));
        auto* Check = F.Call(UGameplayStatics::StaticClass(), TEXT("BreakHitResult"));
        Connect(Trace(F, Center), FindPin(Check, TEXT("Hit")));
        F.QuietRequire(F.Or(F.Not(FindPin(Check, TEXT("bBlockingHit"))), F.Same(Candidate, FindPin(Check, TEXT("HitActor")))));
        F.QuietRequire(Above(F, Age(F, Candidate, Seen, Since, Last), .099999f));
        auto* Hostile = F.Branch(F.Contains(F.Get(Enemies), Candidate));
        F.Append(F.Get(Eligible), Candidate);
        F.Done();
        F.Tail = Hostile->GetElsePin();
        auto* Player = F.Branch(F.IsValid(F.Cast(Candidate, APlayerCharacter::StaticClass())));
        auto* Receiver = F.Cache(TEXT("Receiver"), F.Component(Candidate, Health));
        F.QuietRequire(F.IsValid(Receiver));
        F.QuietRequire(F.Not(F.Read(Base, TEXT("IsDead"), Receiver)));
        auto* Needs = F.Branch(F.Math(TEXT("Less_FloatFloat"), F.Read(Health, TEXT("GetArmorPct"), Receiver), F.Float(1.f)));
        F.Append(F.Get(Wounded), Candidate);
        F.Done();
        F.Tail = Needs->GetElsePin();
        auto* FullPlayer = F.Tail;
        F.Tail = Player->GetElsePin();
        auto* Turret = F.Cache(TEXT("Turret"), F.Cast(Candidate, Sentry));
        F.QuietRequire(F.IsValid(Turret));
        F.QuietRequire(F.Read(Sentry, TEXT("GetIsDeployed"), Turret));
        F.Merge(FullPlayer);
        // Full players and deployed sentries share a tier. Prefer the center
        // of the sight instead of preferring the class enumerated first.
        auto Alignment = [&](Pin Offset) {
            return F.Math(TEXT("Dot_VectorVector"), Number(F, TEXT("Normal"), Offset), F.Get(Forward));
        };
        auto* Score = F.Cache(TEXT("Alignment"), Alignment(Path));
        auto* Rank = F.Cache(TEXT("Rank"), F.Int(0));
        auto* Others = F.Each(F.Get(Full));
        auto* Other = FindPin(Others, TEXT("Array Element"));
        F.Branch(F.Math(TEXT("GreaterEqual_FloatFloat"), Alignment(Minus(F, AimPoint(F, Other), F.Get(Eye))), Score));
        F.Set(F.Variable(Rank), F.Math(TEXT("Add_IntInt"), Rank, F.Int(1)));
        F.Tail = FindPin(Others, TEXT("Completed"));
        auto* Insert = F.Array(TEXT("Array_Insert"), F.Get(Full));
        Connect(Candidate, FindPin(Insert, TEXT("NewItem")));
        Connect(Rank, FindPin(Insert, TEXT("Index")));
        Finish(F);
    }

    {
        GraphBuilder F(BP, TEXT("DOR_ShardResolveRay"), Master);
        F.VoidResult = true;
        auto* Ray = F.Input(TEXT("Ray"), MakeIntPinType());
        auto* Index = F.Cache(TEXT("FreeIndex"), F.Math(TEXT("Subtract_IntInt"), Ray, F.Count(F.Get(Locked))));
        F.QuietRequire(F.Greater(Index, F.Int(-1)));
        // A native miss must stay a miss. Only a qualified lock can take an
        // empty slot. Do not reroll uncaptured free rays against the world.
        F.QuietRequire(F.Greater(F.Count(F.Get(Traces)), Index));
        auto* Sample = F.At(F.Get(Traces), Index);
        Connect(Sample, FindPin(F.Self(TEXT("DOR_ShardSupportImpact")), TEXT("Result")));
        Finish(F);
    }
    {
        GraphBuilder F(BP, TEXT("DOR_ShardProcessRay"), Master);
        F.VoidResult = true;
        auto* Hit = F.Input(TEXT("Hit"), MakeStructPinType(TBaseStructure<FHitResult>::Get()));
        F.QuietRequire(F.Greater(F.Int(8), F.Count(F.Get(Traces))));
        F.Append(F.Get(Traces), Hit);
        auto* Actor = F.Cache(TEXT("Candidate"), TargetOf(F, Hit));
        F.Append(F.Get(HitOwners), Actor);
        F.QuietRequire(F.IsValid(Actor));
        F.QuietRequire(F.Not(F.Or(F.IsValid(F.Cast(Actor, APlayerCharacter::StaticClass())), F.IsValid(F.Cast(Actor, Sentry)))));
        auto* Vital = F.Cache(TEXT("Health"), F.Component(Actor, Base));
        F.QuietRequire(F.IsValid(Vital));
        F.QuietRequire(F.Not(F.Read(Base, TEXT("IsDead"), Vital)));
        F.QuietRequire(F.Not(F.Contains(F.Get(Enemies), Actor)));
        F.Append(F.Get(Enemies), Actor);
        Finish(F);
    }
    {
        GraphBuilder F(BP, FinishHandler, Master);
        F.VoidResult = true;
        auto* Weapon = F.Get(WeaponVar);
        auto* Player = F.Field(Weapon, AItem::StaticClass(), TEXT("Character"));
        F.QuietRequire(F.IsValid(Player));
        for (auto List : {Wounded, Full, Eligible, Locked, Ends}) F.Array(TEXT("Array_Clear"), F.Get(List));
        for (auto* Class : {APlayerCharacter::StaticClass(), Sentry})
        {
            auto* Loop = F.Each(Actors(F, Class));
            Connect(FindPin(Loop, TEXT("Array Element")), FindPin(F.Self(TEXT("DOR_ShardCandidate")), TEXT("Candidate")));
            F.Tail = FindPin(Loop, TEXT("Completed"));
        }
        auto* Hostiles = F.Each(F.Get(Enemies));
        Connect(FindPin(Hostiles, TEXT("Array Element")), FindPin(F.Self(TEXT("DOR_ShardCandidate")), TEXT("Candidate")));
        F.Tail = FindPin(Hostiles, TEXT("Completed"));
        for (auto Group : {Wounded, Full, Eligible})
        {
            auto* Loop = F.Each(F.Get(Group));
            auto* Actor = FindPin(Loop, TEXT("Array Element"));
            F.Branch(F.And(F.Greater(F.Int(5), F.Count(F.Get(Locked))), F.Not(F.Contains(F.Get(Locked), Actor))));
            F.Append(F.Get(Locked), Actor);
            F.Tail = FindPin(Loop, TEXT("Completed"));
        }
        auto RemoveHit = [&](Pin Index) {
            for (auto List : {HitOwners, Traces})
                Connect(Index, FindPin(F.Array(TEXT("Array_Remove"), F.Get(List)), TEXT("IndexToRemove")));
        };
        // A native contact supplies at most one occupied slot. Any further
        // contacts on that same unit remain real free-ray hits.
        auto* Slots = F.Each(F.Get(Locked));
        auto* Unit = FindPin(Slots, TEXT("Array Element"));
        auto* Match = F.Cache(TEXT("Match"), F.Find(F.Get(HitOwners), Unit));
        auto* Found = F.Branch(F.Greater(Match, F.Int(-1)));
        auto* Actual = F.At(F.Get(Traces), Match);
        auto* RealEnemy = F.Branch(F.Contains(F.Get(Enemies), Unit));
        Connect(Actual, FindPin(F.Self(TEXT("DOR_ShardSupportImpact")), TEXT("Result")));
        auto* Kept = F.Tail;
        F.Tail = RealEnemy->GetElsePin();
        auto* Matched = F.Self(TEXT("DOR_ShardSupportImpact"));
        Connect(Actual, FindPin(Matched, TEXT("Result")));
        Connect(Unit, FindPin(Matched, TEXT("Guide")));
        F.Merge(Kept);
        RemoveHit(Match);
        F.Tail = Found->GetElsePin();
        F.Branch(F.IsValid(Unit));
        // Eligible enemies came from actual hits above. Only a newly
        // selected ally or sentry may redirect a previously free slot.
        F.Branch(F.Not(F.Contains(F.Get(Enemies), Unit)));
        auto* Guided = Trace(F, AimPoint(F, Unit));
        auto* Visible = F.Call(UGameplayStatics::StaticClass(), TEXT("BreakHitResult"));
        Connect(Guided, FindPin(Visible, TEXT("Hit")));
        F.Branch(F.Or(F.Not(FindPin(Visible, TEXT("bBlockingHit"))), F.Same(Unit, FindPin(Visible, TEXT("HitActor")))));
        auto* Process = F.Self(TEXT("DOR_ShardSupportImpact"));
        Connect(Guided, FindPin(Process, TEXT("Result")));
        Connect(Unit, FindPin(Process, TEXT("Guide")));
        F.Tail = FindPin(Slots, TEXT("Completed"));
        // OnHit lacks beam indices. Only displace a sample when the new
        // locks exceed the eight-ray budget, and only once per old candidate.
        auto* Capacity = F.Cache(TEXT("Capacity"), F.Math(TEXT("Subtract_IntInt"), F.Int(8), F.Count(F.Get(Locked))));
        auto* Previous = F.Each(F.Get(Eligible));
        auto* Enemy = FindPin(Previous, TEXT("Array Element"));
        F.Branch(F.And(F.Greater(F.Count(F.Get(Traces)), Capacity),
            F.And(F.Greater(F.Int(5), FindPin(Previous, TEXT("Array Index"))), F.Not(F.Contains(F.Get(Locked), Enemy)))));
        auto* Displaced = F.Cache(TEXT("Displaced"), F.Find(F.Get(HitOwners), Enemy));
        F.Branch(F.Greater(Displaced, F.Int(-1)));
        RemoveHit(Displaced);
        F.Tail = FindPin(Previous, TEXT("Completed"));
        for (int i = 0; i < 8; ++i)
            Connect(F.Int(i), FindPin(F.Self(TEXT("DOR_ShardResolveRay")), TEXT("Ray")));
        for (auto List : {Traces, HitOwners, Enemies}) F.Array(TEXT("Array_Clear"), F.Get(List));
        F.Set(HasEndpoints, nullptr, TEXT("true"));
        F.Set(Contact, Now(F));
        Finish(F);
    }
}

void AddSupport(UBlueprint* BP, UClass* Master, UClass* Beams)
{
    for (auto Name : {Wounded, Full, Enemies, Eligible, Locked, Seen, Fields, HitOwners})
        AddTypedVariable(BP, Name, MakeObjectPinType(AActor::StaticClass(), true));
    for (auto Name : {Since, Last, StartTime, Touched}) AddTypedVariable(BP, Name, ListOf(MakeFloatPinType()));
    AddTypedVariable(BP, Traces, MakeStructPinType(TBaseStructure<FHitResult>::Get(), true));
    AddVisuals(BP, Master, Beams, true);
    AddPrismHit(BP, Master);
}

#include "DORShardFeed.inl"

bool BuildAdvanced(UClass* Master, UClass* Weapon, UClass* Damage, UClass* Alias, const FString& Name, const FString& Mode, UClass* Beams)
{
    const bool bRelay = Mode == TEXT("relay"), bMagma = Mode == TEXT("magma");
    const bool bPlatform = Mode == TEXT("platform"), bSupport = Mode == TEXT("support");
    const bool bPrismMagma = Mode == TEXT("prismMagma");
    const bool bDraw = bPlatform || bSupport;
    const bool bPrism = bDraw || bPrismMagma;
    auto* Multi = Native(TEXT("MultiHitscanComponent"));
    auto* ScanBase = Native(TEXT("HitscanBaseComponent"));
    auto* ScanClass = Alias;
    if (!ScanBase || !ScanClass) return false;
    auto* CannonBP = bRelay ? LoadObject<UClass>(nullptr,
        TEXT("/Game/WeaponsNTools/HeavyParticleCannon/WPN_HeavyParticleCannon.WPN_HeavyParticleCannon_C")) : nullptr;
    if (bRelay)
    {
        auto* FX = CannonBP ? CannonBP->FindFunctionByName(TEXT("All_ExplodePlatform")) : nullptr;
        auto* LocationParam = FX ? FindFProperty<FStructProperty>(FX, TEXT("Location")) : nullptr;
        if (!FX || FX->NumParms != 1 || !LocationParam || LocationParam->Struct != TBaseStructure<FVector>::Get() ||
            !FX->HasAllFunctionFlags(FUNC_NetMulticast | FUNC_NetReliable | FUNC_BlueprintCallable)) return false;
        // The cooked WPN has no editor ClassGeneratedBy. Compile against a
        // private signature and redirect only this class import after cook.
        auto* Proxy = CreateObjectBlueprint(TEXT("/Game/DORShardCompileOnly/WPN_HeavyParticleCannon"),
            TEXT("WPN_HeavyParticleCannon"), Weapon);
        if (!Proxy) return false;
        GraphBuilder Visual(Proxy, TEXT("All_ExplodePlatform"), Master);
        Visual.VoidResult = true;
        Visual.Input(TEXT("Location"), VectorType());
        Finish(Visual);
        if (!SaveBlueprint(Proxy)) return false;
        CannonBP = Proxy->GeneratedClass;
    }
    auto* BP = CreateObjectBlueprint(FString(RuntimeRoot) / TEXT("AdaptedComponents/HeavyParticleCannon") / Name,
        *Name, UActorComponent::StaticClass());
    if (!BP) return false;
    AddTypedVariable(BP, WeaponVar, MakeObjectPinType(Weapon));
    AddTypedVariable(BP, ScanVar, MakeObjectPinType(ScanClass));
    AddTypedVariable(BP, Contact, MakeFloatPinType());
    if (!bPrism) AddTypedVariable(BP, Subject, MakeObjectPinType(AActor::StaticClass()));
    if (bPlatform || bMagma || bPrismMagma) AddTypedVariable(BP, Surface, MakeObjectPinType(Native(TEXT("DeepCSGWorld"))));
    if (bDraw)
    {
        if (UEngineTypes::ConvertToTraceType(ECC_GameTraceChannel3) == TraceTypeQuery_MAX) return false;
        for (auto Key : {HorizontalSlope, VerticalSlope}) AddTypedVariable(BP, Key, MakeFloatPinType());
        for (auto Key : {Eye, Forward, Right, Up}) AddTypedVariable(BP, Key, VectorType());
        AddTypedVariable(BP, Origins, ListOf(VectorType()));
        AddTypedVariable(BP, Rotations, ListOf(MakeStructPinType(TBaseStructure<FRotator>::Get())));
        AddTypedVariable(BP, Ignore, MakeObjectPinType(AActor::StaticClass(), true));
        AddTypedVariable(BP, SilentDamage, MakeObjectPinType(Damage));
        AddTypedVariable(BP, SavedDamage, MakeObjectPinType(Damage));
    }
    if (bPrism || bRelay)
    {
        if (bSupport) AddTypedVariable(BP, Shots, MakeIntPinType());
        AddTypedVariable(BP, ActiveHold, MakeBoolPinType());
    }
    if (bRelay)
    {
        AddTypedVariable(BP, Shell, MakeObjectPinType(Native(TEXT("ExplosionComponent"))));
        AddTypedVariable(BP, Payload, MakeObjectPinType(Damage));
        AddTypedVariable(BP, PlayerBlast, MakeObjectPinType(Damage));
        AddTypedVariable(BP, Clock, MakeFloatPinType());
    }
    FKismetEditorUtilities::CompileBlueprint(BP);
    if (BP->Status == BS_Error) return false;
    if (bRelay) AddRelayFriendlies(BP, Master);
    if (bMagma) AddMagma(BP, Master);
    if (bPlatform)
    {
        auto* Section = LoadObject<UClass>(nullptr, TEXT("/Script/FSDEngine.DeepCSGSection"));
        if (!Section || !Section->IsChildOf(AActor::StaticClass())) return false;
        AddPlatform(BP, Master, Beams, Section);
    }
    if (bSupport) AddSupport(BP, Master, Beams);
    if (bPrismMagma) AddPrismMagma(BP, Master);
    if (bPrism) AddFeed(BP, Master, bPrismMagma, bSupport);
    if ((bPrism || bRelay) && !bDraw) AddReport(BP, Master, Name);
    if (!bPrism)
    {
        for (auto Handler : {HealHandler, OverHandler})
        {
            if (bMagma && Handler == HealHandler) continue;
            GraphBuilder F(BP, Handler, Master);
            F.VoidResult = true;
            auto* Point = F.Input(TEXT("Location"), VectorType());
            auto* Actor = F.Input(TEXT("Actor"), MakeObjectPinType(AActor::StaticClass()));
            CheckOwner(F);
            auto* Owner = F.Field(F.Get(WeaponVar), AItem::StaticClass(), TEXT("Character"));
            F.QuietRequire(F.And(F.IsValid(Actor), F.Not(F.Same(Actor, Owner))));
            if (bRelay)
            {
                // A full player emits both signals. Only the first signal advances that clock.
                if (Handler == OverHandler) F.QuietRequire(F.Not(F.IsValid(F.Cast(Actor, APlayerCharacter::StaticClass()))));
                Relay(F, Actor, Point, CannonBP);
            }
            else Connect(Actor, FindPin(F.Self(TEXT("DOR_ShardFieldPulse")), TEXT("Receiver")));
            Finish(F);
        }
    }
    for (bool Remove : {true, false})
    {
        GraphBuilder F(BP, Remove ? UnbindHandler : BindHandler, Master);
        F.VoidResult = true;
        if (Remove && bDraw)
        {
            F.Set(HasEndpoints, nullptr, TEXT("false"));
            F.Self(TEXT("DOR_ShardRestoreTicks"));
        }
        if (Remove && bSupport)
            FindPin(F.Self(TEXT("DOR_ShardFade")), TEXT("All"))->DefaultValue = TEXT("true");
        if (!Remove)
        {
            auto* Current = bPrism ? F.Field(F.Get(WeaponVar), Native(TEXT("AmmoDrivenWeapon")), TEXT("WeaponFire"))
                                   : F.Field(F.Get(WeaponVar), Weapon, TEXT("HitscanComponent"));
            auto* Scan = F.Cache(TEXT("CurrentScan"), F.Cast(Current, ScanClass));
            F.QuietRequire(F.Not(F.Same(Scan, F.Get(ScanVar))));
            F.Self(UnbindHandler);
            F.QuietRequire(F.IsValid(Scan));
            if (bDraw)
            {
                auto* Host = F.Branch(Authority(F));
                F.QuietRequire(F.IsValid(F.Field(Scan, ScanBase, TEXT("DamageComponent"))));
                F.Merge(Host->GetElsePin());
            }
            F.Set(ScanVar, Scan);
        }
        auto* Scanner = F.Get(ScanVar);
        F.QuietRequire(F.IsValid(Scanner));
        if (bPrism)
        {
            ChangeBinding(F, Multi, Scanner, Remove, TEXT("OnHit"), HitHandler);
            ChangeBinding(F, Alias, Scanner, Remove, TEXT("CosmeticOnHit"), RemoteHit);
            ChangeBinding(F, Native(TEXT("WeaponFireComponent")), Scanner, Remove, TEXT("OnWeaponFired"), Firing);
            auto* Tick = F.Call(UActorComponent::StaticClass(), Remove ?
                TEXT("RemoveTickPrerequisiteComponent") : TEXT("AddTickPrerequisiteComponent"));
            Connect(Scanner, FindPin(Tick, TEXT("PrerequisiteComponent")));
            auto* GunTick = F.Call(UActorComponent::StaticClass(), Remove ?
                TEXT("RemoveTickPrerequisiteActor") : TEXT("AddTickPrerequisiteActor"));
            Connect(F.Get(WeaponVar), FindPin(GunTick, TEXT("PrerequisiteActor")));
            F.Array(TEXT("Array_Clear"), F.Get(InputHits));
            F.Set(Pending, F.Int(0));
            F.Set(Submitted, F.Int(0));
            if (bPrismMagma)
            {
                F.Array(TEXT("Array_Clear"), F.Get(MagmaQueue));
                F.Set(MagmaSpent, F.Int(0));
                F.Set(MagmaClip, F.Int(0));
            }
            if (bDraw)
            {
                for (auto Key : {Origins, Rotations}) F.Array(TEXT("Array_Clear"), F.Get(Key));
                ScannerDamage(F, Damage, ScanBase, Scanner, Remove);
                if (!Remove && bSupport)
                {
                    LoadSystem(F, BlueBeam, TEXT("NS_ShieldTransferBeam_HPC"));
                    LoadSystem(F, BlueImpact, TEXT("NS_HPC_ShieldTransfer_Impact"));
                    LoadSystem(F, ShieldDecal, TEXT("M_Decal_ShieldTransferModule_LaserHotGlow"), UMaterialInterface::StaticClass());
                    ApplyPrismDecal(F);
                    auto* Flag = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("SetBoolPropertyByName"));
                    Connect(Scanner, FindPin(Flag, TEXT("Object")));
                    FindPin(Flag, TEXT("PropertyName"))->DefaultValue = TEXT("SpawnGroundHitParticles");
                    FindPin(Flag, TEXT("Value"))->DefaultValue = TEXT("false");
                    LoadSystem(F, HaloPlayer, TEXT("ExplosionAssets/NS_ShieldTransferShield_Player"));
                    LoadSystem(F, HaloTurret, TEXT("ExplosionAssets/NS_ShieldTransferShield_Turret"));
                }
            }
        }
        else
        {
            if (bRelay) ChangeBinding(F, Alias, Scanner, Remove);
            ChangeBinding(F, Alias, Scanner, Remove, OverSignal, OverHandler);
        }
        if (Remove) F.Set(ScanVar, nullptr);
        Finish(F);
    }
    {
        GraphBuilder F(BP, StepHandler, Master);
        F.VoidResult = true;
        F.Input(TEXT("Step"), MakeFloatPinType());
        F.Set(WeaponVar, F.Cast(F.Read(UActorComponent::StaticClass(), TEXT("GetOwner"), SelfPin(F.G, 0, 0)), Weapon));
        if (bDraw)
        {
            F.QuietRequire(F.IsValid(F.Get(WeaponVar)));
            F.QuietRequire(Above(F, Cycle(F), 0.f));
        }
        else CheckOwner(F);
        F.Self(BindHandler);
        auto* Beam = F.Field(F.Get(WeaponVar), Weapon, TEXT("bIsBeamActive"));
        if (bPrismMagma)
        {
            // Keep the last shot's queued eligibility across async release.
            auto* Reload = F.Field(F.Get(WeaponVar), Native(TEXT("AmmoDrivenWeapon")), TEXT("ReloadTimeLeft"));
            auto* Equipped = F.Field(F.Get(WeaponVar), AItem::StaticClass(), TEXT("IsEquipped"));
            auto* End = F.Branch(F.Or(F.Not(Beam), F.Or(F.Not(Equipped), Above(F, Reload, 0.f))));
            F.Set(MagmaSpent, F.Int(0));
            F.Merge(End->GetElsePin());
            F.Set(MagmaClip, Clip(F));
        }
        if (bPrism || bRelay)
        {
            auto* Lit = F.Branch(Beam);
            F.Set(ActiveHold, nullptr, TEXT("true"));
            F.Merge(Lit->GetElsePin());
            F.QuietRequire(F.Get(ActiveHold));
        }
        if (bPrism)
        {
            // The scanner tick consumes the prior frame's async handles.
            // Carry submission counts, not hit counts, across the boundary.
            auto* Owner = F.Branch(Local(F));
            auto* SameFrame = F.Branch(F.And(F.Eq(F.Get(Pending), F.Int(0)),
                F.Greater(F.Count(F.Get(InputHits)), F.Int(0))));
            F.Set(Pending, F.Get(Submitted));
            F.Set(Submitted, F.Int(0));
            F.Merge(SameFrame->GetElsePin());
            F.Self(FlushBatch);
            F.Set(Pending, F.Get(Submitted));
            F.Set(Submitted, F.Int(0));
            F.Merge(Owner->GetElsePin());
            if (bDraw)
            {
                auto* Draw = F.Branch(F.And(Beam, F.Get(HasEndpoints)));
                F.Self(TEXT("DOR_ShardDraw"));
                F.Merge(Draw->GetElsePin());
                if (bSupport) F.Self(TEXT("DOR_ShardFade"));
            }
            F.QuietRequire(F.Eq(F.Get(Pending), F.Int(0)));
        }
        F.QuietRequire(F.Not(Beam));
        if (bRelay) F.Set(Subject, nullptr);
        if (bDraw) F.Set(HasEndpoints, nullptr, TEXT("false"));
        if (bPlatform)
        {
            F.Set(Remember, nullptr, TEXT("false"));
            for (auto List : {Patches, Charge, BeamHits, Burnt, Traces, Free, ContactPoints, ContactPatches, ContactIndices, Ends})
                F.Array(TEXT("Array_Clear"), F.Get(List));
        }
        if (bSupport)
        {
            F.QuietRequire(Above(F, Sub(F, Now(F), F.Get(Contact)), .25f));
            FindPin(F.Self(TEXT("DOR_ShardFade")), TEXT("All"))->DefaultValue = TEXT("true");
            for (auto List : {Traces, HitOwners, Enemies, Seen, Since, Last, Fields, StartTime, Touched, Halo, Ends})
                F.Array(TEXT("Array_Clear"), F.Get(List));
        }
        if (bPrism || bRelay)
        {
            if (!bDraw) F.Self(TEXT("DOR_ShardReport"));
            F.Set(ActiveHold, nullptr, TEXT("false"));
            if (bSupport) F.Set(Shots, F.Int(0));
        }
        Finish(F);
    }
    if (!AddEvents(BP, false)) return false;
    FKismetEditorUtilities::CompileBlueprint(BP);
    if (BP->Status == BS_Error) return false;
    auto* CDO = CastChecked<UActorComponent>(BP->GeneratedClass->GetDefaultObject());
    CDO->SetIsReplicated(false);
    CDO->PrimaryComponentTick.bCanEverTick = true;
    CDO->PrimaryComponentTick.bStartWithTickEnabled = true;
    if (bPrism) CDO->PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
    return SaveBlueprint(BP);
}
