// Both fusions observe the real Server_SpawnTrail actor. Its native BeginPlay
// calls Super before copying HalfLenght and the charged flag to the actor.
// The weapon settings already hold this segment's data at that point.
namespace DORCoil
{
using Graph = FDOROrdinaryGraph;
using Pin = UEdGraphPin*;
using DORShard::Native;
using DORShard::Finish;
using DORShard::VectorType;
using DORShard::Above;
using DORShard::Distance;
using DORShard::Now;
const TCHAR* Folder = TEXT("/Game/DualOverclockReward/AdaptedComponents/CoilGun/");
const FName Stamp(TEXT("DOR_ShotTime"));
const FName Targets(TEXT("DOR_CoilTargets"));
const FName Ordinals(TEXT("DOR_CoilOrdinals"));
const FName Paid(TEXT("DOR_CoilPaid"));
const FName Count(TEXT("DOR_CoilTurns"));
const FName Axis(TEXT("DOR_CoilAxis"));
const FName Bound(TEXT("DOR_CoilPrimary"));
const FName Installed(TEXT("DOR_CoilInstalled"));
const FName Previous(TEXT("DOR_CoilOriginalTrail"));
const FName HitFn(TEXT("DOR_CoilHit"));
const FName BeginFn(TEXT("DOR_CoilBegin"));
const FName EndFn(TEXT("DOR_CoilEnd"));
const FName RegisterFn(TEXT("DOR_CoilSegment"));
const FName SettleFn(TEXT("DOR_CoilDischarge"));
const FName BurstFn(TEXT("DOR_CoilBurst"));
const FName VisualFn(TEXT("DOR_ShowCoilDischarge"));
const FName Multicast(TEXT("DOR_AllCoilDischarge"));
const FName ChargeFn(TEXT("OnLightningBoltSpanReady"));
const FName First(TEXT("DOR_Start"));
const FName Last(TEXT("DOR_End"));
const FName Relay(TEXT("DOR_Relay"));
const FName Lightning(TEXT("DOR_LightningEffect"));
const FName Duration(TEXT("DOR_TrailDuration"));
const FName WeaponRef(TEXT("DOR_SourceCoil"));

Pin Settings(Graph& F, Pin Weapon)
{
    return F.Field(Weapon, Native(TEXT("CoilGun")), TEXT("TrailSettings"));
}

Pin Setting(Graph& F, Pin Weapon, FName Property)
{
    return FindPin(F.Break(Settings(F, Weapon), LoadObject<UScriptStruct>(nullptr, TEXT("/Script/FSD.ContrailSettings"))), Property);
}

// For direct hits, mirror the primary async sweep's RadialCheck channel.
// For the burst use an object sweep, which continues past blocking contacts
// to cover both caps and the entire section between them.
void Walk(Graph& F, Pin A, Pin B, Pin Radius, FName Apply, Pin Charged = nullptr, Pin Status = nullptr)
{
    auto* Trace = F.Call(UKismetSystemLibrary::StaticClass(), Charged ? TEXT("SphereTraceMultiForObjects") : TEXT("SphereTraceMulti"));
    Connect(A, FindPin(Trace, TEXT("Start")));
    Connect(B, FindPin(Trace, TEXT("End")));
    Connect(Radius, FindPin(Trace, TEXT("Radius")));
    if (Charged) DORBoomstick::TargetObjectTypes(F, FindPin(Trace, TEXT("ObjectTypes")));
    else FindPin(Trace, TEXT("TraceChannel"))->DefaultValue = StaticEnum<ETraceTypeQuery>()->GetNameStringByValue(
        UEngineTypes::ConvertToTraceType(ECC_GameTraceChannel8));
    auto* Ignore = AddNode<UK2Node_MakeArray>(F.G, 0, 0);
    Ignore->NumInputs = 1;
    Ignore->AllocateDefaultPins();
    ForcePinType(Ignore->GetOutputPin(), MakeObjectPinType(AActor::StaticClass(), true));
    ForcePinType(FindPin(Ignore, TEXT("[0]")), MakeObjectPinType(AActor::StaticClass()));
    Connect(F.Field(F.Get(WeaponRef), AItem::StaticClass(), TEXT("Character")), FindPin(Ignore, TEXT("[0]")));
    Connect(Ignore->GetOutputPin(), FindPin(Trace, TEXT("ActorsToIgnore")));
    FindPin(Trace, TEXT("DrawDebugType"))->DefaultValue = TEXT("None");
    FindPin(Trace, TEXT("bIgnoreSelf"))->DefaultValue = TEXT("true");
    auto* Loop = F.Each(FindPin(Trace, TEXT("OutHits")));
    auto* Hit = F.Call(UGameplayStatics::StaticClass(), TEXT("BreakHitResult"));
    Connect(FindPin(Loop, TEXT("Array Element")), FindPin(Hit, TEXT("Hit")));
    auto* Submit = F.Self(Apply);
    Connect(FindPin(Hit, TEXT("HitActor")), FindPin(Submit, TEXT("Victim")));
    if (Charged) Connect(Charged, FindPin(Submit, TEXT("Charged")));
    if (Status) Connect(Status, FindPin(Submit, TEXT("Affliction")));
    F.Tail = FindPin(Loop, TEXT("Completed"));
}

void Deflection(UBlueprint* BP, UClass* Master)
{
    auto* Weapon = Native(TEXT("CoilGun"));
    auto* Damage = Native(TEXT("DamageComponent"));
    auto* Actor = AActor::StaticClass();
    auto* Health = Native(TEXT("HealthComponentBase"));
    AddTypedVariable(BP, Bound, MakeObjectPinType(Damage));
    AddTypedVariable(BP, Ordinals, MakeIntPinType(true));
    AddTypedVariable(BP, Paid, MakeObjectPinType(Actor, true));
    AddTypedVariable(BP, Axis, VectorType());
    AddTypedVariable(BP, Last, VectorType());
    AddTypedVariable(BP, Count, MakeIntPinType());
    const FName IndexFn(TEXT("DOR_CoilIndex"));
    {
        Graph F(BP, IndexFn, Master);
        F.VoidResult = true;
        auto* Victim = F.Input(TEXT("Victim"), MakeObjectPinType(Actor));
        F.QuietRequire(F.IsValid(Victim));
        F.QuietRequire(F.Not(F.Contains(F.Get(Targets), Victim)));
        // First intersection owns the hit. In particular the actor that caused
        // a turn is still on the incoming segment, even if both sweeps touch it.
        F.Append(F.Get(Targets), Victim);
        F.Append(F.Get(Ordinals), F.Get(Count));
        Finish(F);
    }
    {
        Graph F(BP, RegisterFn, Master);
        F.VoidResult = true;
        auto* A = F.Input(TEXT("From"), VectorType());
        auto* B = F.Input(TEXT("To"), VectorType());
        auto* Direction = F.Input(TEXT("Direction"), VectorType());
        auto* Live = F.Get(WeaponRef);
        F.QuietRequire(F.IsValid(Live));
        F.QuietRequire(Above(F, Distance(F, A, B), .01f));
        // Native path traversal emits all segment RPCs in one shot. A direction
        // change counts once regardless of the number of overlapping bodies.
        // Bridge adjacent endpoints across a frame boundary.
        auto* Gap = F.Math(TEXT("Subtract_FloatFloat"), Now(F), F.Get(Stamp));
        auto* Fresh = F.Branch(F.Or(Above(F, Gap, .12f),
            F.And(Above(F, Gap, 0.f), Above(F, Distance(F, A, F.Get(Last)), 10.f))));
        for (auto N : {Targets, Ordinals, Paid}) F.Array(TEXT("Array_Clear"), F.Get(N));
        F.Set(Count, F.Int(0));
        F.Set(Axis, Direction);
        F.Merge(Fresh->GetElsePin());
        F.Set(Stamp, Now(F));
        F.Set(Last, B);
        auto* Turn = F.Branch(Above(F, Distance(F, F.Get(Axis), Direction), .0001f));
        F.Set(Count, F.Math(TEXT("Add_IntInt"), F.Get(Count), F.Int(1)));
        F.Merge(Turn->GetElsePin());
        F.Set(Axis, Direction);
        auto* Radius = DORShard::Add(F, F.Field(Live, Weapon, TEXT("ShotWidth")), F.Field(Live, Weapon, TEXT("BonusShotWidth")));
        Walk(F, A, B, Radius, IndexFn);
        Finish(F);
    }
    {
        Graph F(BP, HitFn, Master);
        F.VoidResult = true;
        F.Entry->AddExtraFlags(FUNC_BlueprintAuthorityOnly);
        auto* Body = F.Input(TEXT("Health"), MakeObjectPinType(Health));
        F.Input(TEXT("amount"), MakeFloatPinType());
        auto* Primitive = F.Input(TEXT("Component"), MakeObjectPinType(UPrimitiveComponent::StaticClass()));
        auto* Material = F.Input(TEXT("PhysicalMaterial"), MakeObjectPinType(Native(TEXT("FSDPhysicalMaterial"))));
        auto* Live = F.Get(WeaponRef);
        F.QuietRequire(F.IsValid(Live));
        F.QuietRequire(F.Read(Actor, TEXT("HasAuthority"), Live));
        F.QuietRequire(F.IsValid(Body));
        auto* Victim = F.Cache(TEXT("Victim"), F.Read(UActorComponent::StaticClass(), TEXT("GetOwner"), Body));
        F.QuietRequire(F.IsValid(Victim));
        F.QuietRequire(F.Not(F.Contains(F.Get(Paid), Victim)));
        auto* Index = F.Cache(TEXT("FirstSegment"), F.Find(F.Get(Targets), Victim));
        F.QuietRequire(F.Not(Above(F, F.Math(TEXT("Subtract_FloatFloat"), Now(F), F.Get(Stamp)), .5f)));
        F.QuietRequire(F.Greater(Index, F.Int(-1)));
        F.Append(F.Get(Paid), Victim);
        auto* Turns = F.Cache(TEXT("Turns"), F.At(F.Get(Ordinals), Index));
        F.QuietRequire(F.Greater(Turns, F.Int(0)));
        // Only the native primary delegate authorizes damage. Do not synthesize
        // hits from the query or touch the primary's charge / weak-point path.
        auto* Mole = F.Cache(TEXT("Mole"), F.Field(Live, Weapon, TEXT("MoleBonusDamage")));
        F.QuietRequire(F.IsValid(Mole));
        auto* Saved = F.Cache(TEXT("Saved"), F.Field(Mole, Damage, TEXT("Damage")));
        auto* Factor = DORShard::Number(F, TEXT("Conv_IntToFloat"), Turns, TEXT("InInt"));
        F.Put(Mole, Damage, TEXT("Damage"), DORShard::Mul(F, F.Float(150.f), Factor));
        auto* Hit = F.Call(Damage, TEXT("DamageTarget"));
        Connect(Mole, FindPin(Hit, UEdGraphSchema_K2::PN_Self));
        Connect(Victim, FindPin(Hit, TEXT("Target")));
        Connect(DORShard::Location(F, Victim), FindPin(Hit, TEXT("Location")));
        Connect(Primitive, FindPin(Hit, TEXT("HitComponent")));
        Connect(Material, FindPin(Hit, TEXT("PhysMat")));
        FindPin(Hit, TEXT("BoneIndex"))->DefaultValue = TEXT("-1");
        F.Put(Mole, Damage, TEXT("Damage"), Saved);
        Finish(F);
    }
}

// Use the persistent observer on the live gun. The trail's ReceiveDestroyed
// cannot be the world context for FX, and remote age is not an expiry clock.
bool Presentation(UBlueprint* BP, UClass* Master)
{
    auto* Library = LoadObject<UClass>(nullptr, TEXT("/Script/Niagara.NiagaraFunctionLibrary"));
    auto* NS = DORShard::Niagara();
    if (!Library || !NS) return false;
    {
        Graph F(BP, VisualFn, Master);
        F.VoidResult = true;
        auto* A = F.Input(TEXT("From"), VectorType());
        auto* B = F.Input(TEXT("To"), VectorType());
        auto* Asset = DORPresentation::Asset(F,
            TEXT("/Game/WeaponsNTools/CoilGun/Assets/Particles/NS_CoilGun_LightningBolt_Explosion"), DORShard::SystemClass());
        auto* Sound = DORPresentation::Asset(F,
            TEXT("/Game/WeaponsNTools/CoilGun/OCs/Sound/CoilGun_LightningBolt_Cue"), USoundBase::StaticClass());
        auto* Camera = F.Call(UGameplayStatics::StaticClass(), TEXT("GetPlayerCameraManager"))->GetReturnValuePin();
        auto* Hear = F.Branch(F.And(F.IsValid(Camera), F.IsValid(Sound)));
        auto* Near = F.Call(UKismetMathLibrary::StaticClass(), TEXT("FindClosestPointOnSegment"));
        Connect(F.Read(APlayerCameraManager::StaticClass(), TEXT("GetCameraLocation"), Camera), FindPin(Near, TEXT("Point")));
        Connect(A, FindPin(Near, TEXT("SegmentStart")));
        Connect(B, FindPin(Near, TEXT("SegmentEnd")));
        auto* Play = F.Call(UGameplayStatics::StaticClass(), TEXT("PlaySoundAtLocation"));
        Connect(Sound, FindPin(Play, TEXT("Sound")));
        Connect(Near->GetReturnValuePin(), FindPin(Play, TEXT("Location")));
        F.Merge(Hear->GetElsePin());
        auto* Look = F.Call(UKismetMathLibrary::StaticClass(), TEXT("FindLookAtRotation"));
        Connect(A, FindPin(Look, TEXT("Start")));
        Connect(B, FindPin(Look, TEXT("Target")));
        auto* Spawn = F.Call(Library, TEXT("SpawnSystemAtLocation"));
        Connect(Asset, FindPin(Spawn, TEXT("SystemTemplate")));
        Connect(A, FindPin(Spawn, TEXT("Location")));
        Connect(Look->GetReturnValuePin(), FindPin(Spawn, TEXT("Rotation")));
        FindPin(Spawn, TEXT("Scale"))->DefaultValue = TEXT("1,1,1");
        FindPin(Spawn, TEXT("bAutoActivate"))->DefaultValue = TEXT("false");
        FindPin(Spawn, TEXT("bAutoDestroy"))->DefaultValue = TEXT("true");
        FindPin(Spawn, TEXT("bPreCullCheck"))->DefaultValue = TEXT("false");
        auto* FX = Spawn->GetReturnValuePin();
        auto* Have = F.Branch(F.IsValid(FX));
        auto* Length = Distance(F, A, B);
        auto Write = [&](const TCHAR* Name, Pin Value, bool bVector) {
            auto* Set = F.Call(NS, bVector ? TEXT("SetVariableVec3") : TEXT("SetVariableFloat"));
            Connect(FX, FindPin(Set, UEdGraphSchema_K2::PN_Self));
            FindPin(Set, TEXT("InVariableName"))->DefaultValue = Name;
            Connect(Value, FindPin(Set, TEXT("InValue")));
        };
        Write(TEXT("CylinderLength"), Length, false);
        Write(TEXT("LightBoltStart"), A, true);
        Write(TEXT("LightBoltEnd"), B, true);
        auto* Start = F.Call(UActorComponent::StaticClass(), TEXT("Activate"));
        Connect(FX, FindPin(Start, UEdGraphSchema_K2::PN_Self));
        FindPin(Start, TEXT("bReset"))->DefaultValue = TEXT("false");
        F.Merge(Have->GetElsePin());
        Finish(F);
    }
    auto* G = FBlueprintEditorUtils::FindEventGraph(BP);
    auto* Event = AddCustomEvent(G, Multicast, FUNC_Net | FUNC_NetReliable | FUNC_NetMulticast | FUNC_BlueprintCallable, 0, 0);
    for (auto Key : {TEXT("From"), TEXT("To")}) Event->CreateUserDefinedPin(Key, VectorType(), EGPD_Output);
    Event->ReconstructNode();
    auto* Show = AddSelfCall(G, VisualFn, 300, 0);
    return Connect(FindPin(Event, UEdGraphSchema_K2::PN_Then), Show->GetExecPin()) &&
        Connect(FindPin(Event, TEXT("From")), FindPin(Show, TEXT("From"))) &&
        Connect(FindPin(Event, TEXT("To")), FindPin(Show, TEXT("To")));
}

bool Discharge(UBlueprint* BP, UClass* Master)
{
    auto* Health = Native(TEXT("HealthComponentBase"));
    auto* Temperature = Native(TEXT("TemperatureComponent"));
    auto* Status = Native(TEXT("StatusEffect"));
    auto* Fire = LoadObject<UObject>(nullptr, TEXT("/Game/GameElements/Damage/DMG_Fire.DMG_Fire"));
    auto* Electric = LoadObject<UObject>(nullptr, TEXT("/Game/GameElements/Damage/DMG_Electric.DMG_Electric"));
    if (!Health || !Temperature || !Status || !Fire || !Electric) return false;
    {
        Graph F(BP, BurstFn, Master);
        F.VoidResult = true;
        auto* Victim = F.Input(TEXT("Victim"), MakeObjectPinType(AActor::StaticClass()));
        auto* Charged = F.Input(TEXT("Charged"), MakeBoolPinType());
        auto* Affliction = F.Input(TEXT("Affliction"), MakeClassPinType(Status));
        auto* Live = F.Get(WeaponRef);
        F.QuietRequire(F.IsValid(Victim));
        F.QuietRequire(F.Not(F.Contains(F.Get(Targets), Victim)));
        auto* Shooter = F.Field(Live, AItem::StaticClass(), TEXT("Character"));
        F.QuietRequire(F.Not(F.Same(Shooter, Victim)));
        auto* Body = F.Cache(TEXT("Body"), F.Component(Victim, Health));
        F.QuietRequire(F.IsValid(Body));
        F.QuietRequire(F.Not(F.Read(Health, TEXT("IsDead"), Body)));
        F.Append(F.Get(Targets), Victim);
        // Direct typed amounts avoid the trail's native, unreflected shot
        // modifier. The inherited lightning bonus supplies its status class.
        auto Apply = [&](UObject* Type, float Amount)
        {
            auto* Hit = F.Call(Health, TEXT("TakeDamageSimple"));
            Connect(Body, FindPin(Hit, UEdGraphSchema_K2::PN_Self));
            Connect(Live, FindPin(Hit, TEXT("DamageCauser")));
            FindPin(Hit, TEXT("DamageClass"))->DefaultObject = Type;
            Connect(F.Float(Amount), FindPin(Hit, TEXT("damageAmount")));
        };
        Apply(Electric, 190.f);
        auto* Push = F.Call(Native(TEXT("StatusEffectsComponent")), TEXT("TryPushActiveStatusEffect"));
        Connect(Affliction, FindPin(Push, TEXT("StatusEffect")));
        Connect(Victim, FindPin(Push, TEXT("Target")));
        Connect(Shooter, FindPin(Push, TEXT("Owner")));
        F.QuietRequire(Charged);
        Apply(Fire, 80.f);
        auto* Temp = F.Cache(TEXT("Temperature"), F.Component(Victim, Temperature));
        F.QuietRequire(F.IsValid(Temp));
        auto* Heat = F.Call(Temperature, TEXT("ChangeTemperature"));
        Connect(Temp, FindPin(Heat, UEdGraphSchema_K2::PN_Self));
        Connect(F.Float(120.f), FindPin(Heat, TEXT("Degrees")));
        Connect(Live, FindPin(Heat, TEXT("Source")));
        Finish(F);
    }
    {
        Graph F(BP, SettleFn, Master);
        F.VoidResult = true;
        auto* A = F.Input(TEXT("From"), VectorType());
        auto* B = F.Input(TEXT("To"), VectorType());
        auto* Time = F.Input(TEXT("ShotTime"), MakeFloatPinType());
        auto* Charged = F.Input(TEXT("Charged"), MakeBoolPinType());
        auto* Affliction = F.Input(TEXT("Affliction"), MakeClassPinType(Status));
        F.QuietRequire(F.IsValid(F.Get(WeaponRef)));
        F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), F.Get(WeaponRef)));
        // Multiple spans from one shot expire together. Deduplicate both
        // primitive hits and actors straddling the boundary between spans.
        auto* NewShot = F.Branch(F.Not(F.Eq(Time, F.Get(Stamp), TEXT("EqualEqual_FloatFloat"))));
        F.Array(TEXT("Array_Clear"), F.Get(Targets));
        F.Set(Stamp, Time);
        F.Merge(NewShot->GetElsePin());
        Walk(F, A, B, F.Float(120.f), BurstFn, Charged, Affliction);
        Finish(F);
    }
    return BP->Status != BS_Error;
}

UBlueprint* Observer(UClass* Master, bool bBounce, FString Variant)
{
    const FString Name = TEXT("BP_DOR_CoilObserver_") + Variant;
    auto* BP = CreateObjectBlueprint(FString(Folder) + Name, Name, UActorComponent::StaticClass());
    if (!BP) return nullptr;
    AddTypedVariable(BP, Targets, MakeObjectPinType(AActor::StaticClass(), true));
    AddTypedVariable(BP, Stamp, MakeFloatPinType());
    AddTypedVariable(BP, WeaponRef, MakeObjectPinType(Native(TEXT("CoilGun"))));
    if (bBounce) Deflection(BP, Master);
    else if (!Discharge(BP, Master) || !Presentation(BP, Master)) return nullptr;
    return SaveBlueprint(BP) ? BP : nullptr;
}

UBlueprint* ParentStub(UClass* Master)
{
    auto* Trail = Native(TEXT("CoilgunWeaponTrail"));
    auto* BP = CreateObjectBlueprint(TEXT("/Game/DORCoilCompileOnly/BP_CoilgunTrail_Burn"),
        TEXT("BP_CoilgunTrail_Burn"), Trail);
    if (!BP) return nullptr;
    if (auto* UCS = FindFunctionGraph(BP, TEXT("UserConstructionScript")))
        FBlueprintEditorUtils::RemoveGraph(BP, UCS, EGraphRemoveFlags::MarkTransient);
    for (auto Name : {ChargeFn})
    {
        Graph F(BP, Name, Master);
        F.VoidResult = true;
        auto Type = VectorType();
        Type.bIsReference = Type.bIsConst = true;
        F.Input(TEXT("startLocation"), Type);
        F.Input(TEXT("endLocation"), Type);
        Finish(F);
    }
    return SaveBlueprint(BP) ? BP : nullptr;
}

UBlueprint* Segment(UClass* Master, UClass* Parent, UClass* Handler, bool bBounce, FString Variant)
{
    const FString Name = TEXT("BP_DOR_CoilTrail_") + Variant;
    auto* BP = CreateObjectBlueprint(FString(Folder) + Name, Name, Parent);
    if (!BP) return nullptr;
    if (auto* UCS = FindFunctionGraph(BP, TEXT("UserConstructionScript")))
        FBlueprintEditorUtils::RemoveGraph(BP, UCS, EGraphRemoveFlags::MarkTransient);
    auto* Actor = AActor::StaticClass();
    auto* Trail = Native(TEXT("CoilgunWeaponTrail"));
    auto* Gun = Native(TEXT("CoilGun"));
    auto* Damage = Native(TEXT("DamageComponent"));
    auto* Bonus = Native(TEXT("PushDynamicStatusEffectDamageBonus"));
    if (!Bonus || !Damage || !Trail || !Gun) return nullptr;
    AddTypedVariable(BP, Relay, MakeObjectPinType(Handler));
    AddTypedVariable(BP, First, VectorType());
    AddTypedVariable(BP, Last, VectorType());
    AddTypedVariable(BP, Stamp, MakeFloatPinType());
    if (!bBounce)
    {
        AddTypedVariable(BP, Lightning, MakeClassPinType(Native(TEXT("StatusEffect"))));
        AddTypedVariable(BP, Duration, MakeFloatPinType());
        // Remote charge sound needs the live segment. Expiry is sent by
        // the server, so no client needs to compare shot clocks.
        for (auto Key : {First, Last, Duration})
        {
            int32 Slot = FBlueprintEditorUtils::FindNewVariableIndex(BP, Key);
            if (!BP->NewVariables.IsValidIndex(Slot)) return nullptr;
            BP->NewVariables[Slot].PropertyFlags |= CPF_Net;
        }
        FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
    }
    {
        Graph F(BP, BeginFn, Master);
        F.VoidResult = true;
        auto* Self = SelfPin(F.G, 0, 0);
        auto* Authority = F.Read(Actor, TEXT("HasAuthority"), Self);
        if (bBounce) F.QuietRequire(Authority);
        auto* Server = bBounce ? nullptr : F.Branch(Authority);
        auto* Live = F.Cache(TEXT("Source"), F.Cast(F.Read(Actor, TEXT("GetOwner"), Self), Gun));
        F.QuietRequire(F.IsValid(Live));
        F.Set(Relay, F.Component(Live, Handler));
        F.QuietRequire(F.IsValid(F.Get(Relay)));
        F.Set(Stamp, Now(F));
        auto* AxisPin = F.Read(USceneComponent::StaticClass(), TEXT("GetUpVector"), F.Field(Self, Trail, TEXT("Collision")));
        auto* Delta = DORShard::Scale(F, AxisPin, Setting(F, Live, TEXT("HalfLenght")));
        auto* Mid = DORShard::Location(F, Self);
        F.Set(First, DORShard::Minus(F, Mid, Delta));
        F.Set(Last, DORShard::Plus(F, Mid, Delta));
        if (bBounce)
        {
            auto* Capture = F.Call(Handler, RegisterFn);
            Connect(F.Get(Relay), FindPin(Capture, UEdGraphSchema_K2::PN_Self));
            Connect(F.Get(First), FindPin(Capture, TEXT("From")));
            Connect(F.Get(Last), FindPin(Capture, TEXT("To")));
            Connect(AxisPin, FindPin(Capture, TEXT("Direction")));
        }
        else
        {
            // Capture before RouteEndPlay uninitializes the native components.
            F.Set(Duration, Setting(F, Live, TEXT("LifeTime")));
            F.Merge(Server->GetElsePin());
            F.QuietRequire(Above(F, F.Get(Duration), 0.f));
            auto* Cue = F.Call(Parent, ChargeFn);
            if (!Connect(Self, FindPin(Cue, UEdGraphSchema_K2::PN_Self)) ||
                !Connect(F.Get(First), FindPin(Cue, TEXT("startLocation"))) ||
                !Connect(F.Get(Last), FindPin(Cue, TEXT("endLocation")))) return nullptr;
            F.QuietRequire(F.Read(Actor, TEXT("HasAuthority"), Self));
            auto* Payload = F.Cache(TEXT("Payload"), F.Component(Self, Damage));
            F.QuietRequire(F.IsValid(Payload));
            auto* Bonuses = F.Field(Payload, Damage, TEXT("DamageBonuses"));
            F.QuietRequire(F.Greater(F.Count(Bonuses), F.Int(0)));
            auto* Push = F.Cache(TEXT("Lightning"), F.Cast(F.At(Bonuses, F.Int(0)), Bonus));
            F.QuietRequire(F.IsValid(Push));
            F.Set(Lightning, F.Field(Push, Bonus, TEXT("BaseSTE")));
        }
        Finish(F);
    }
    if (!DOR578Event(BP, Actor, TEXT("ReceiveBeginPlay"), BeginFn)) return nullptr;
    if (!bBounce)
    {
        Graph F(BP, EndFn, Master);
        F.VoidResult = true;
        auto* Self = SelfPin(F.G, 0, 0);
        // Destroyed is raised on natural lifespan expiry, unlike EndPlay on
        // level teardown. No second lifetime timer races the native one.
        F.QuietRequire(F.Read(Actor, TEXT("HasAuthority"), Self));
        F.QuietRequire(Above(F, F.Get(Duration), 0.f));
        auto* Age = DORShard::Sub(F, Now(F), F.Get(Stamp));
        auto* Frame = F.Call(UGameplayStatics::StaticClass(), TEXT("GetWorldDeltaSeconds"))->GetReturnValuePin();
        F.QuietRequire(F.Math(TEXT("GreaterEqual_FloatFloat"), DORShard::Add(F, Age, Frame), F.Get(Duration)));
        F.Set(Duration, F.Float(0.f));
        F.QuietRequire(F.IsValid(F.Get(Relay)));
        auto* Show = F.Call(Handler, Multicast);
        if (!Connect(F.Get(Relay), FindPin(Show, UEdGraphSchema_K2::PN_Self)) ||
            !Connect(F.Get(First), FindPin(Show, TEXT("From"))) ||
            !Connect(F.Get(Last), FindPin(Show, TEXT("To")))) return nullptr;
        auto* End = F.Call(Handler, SettleFn);
        Connect(F.Get(Relay), FindPin(End, UEdGraphSchema_K2::PN_Self));
        Connect(F.Get(First), FindPin(End, TEXT("From")));
        Connect(F.Get(Last), FindPin(End, TEXT("To")));
        Connect(F.Get(Stamp), FindPin(End, TEXT("ShotTime")));
        Connect(F.Field(Self, Trail, TEXT("SpawnFireTrail")), FindPin(End, TEXT("Charged")));
        Connect(F.Get(Lightning), FindPin(End, TEXT("Affliction")));
        Finish(F);
        if (!DOR578Event(BP, Actor, TEXT("ReceiveDestroyed"), EndFn)) return nullptr;
    }
    return SaveBlueprint(BP) ? BP : nullptr;
}

UClass* Install(UClass* Master, UClass* Handler, UClass* SegmentClass, bool bBounce, FString Variant)
{
    // Keep the reference chain acyclic: installer -> trail -> observer base.
    auto* Weapon = Native(TEXT("CoilGun"));
    auto* Trail = Native(TEXT("CoilgunWeaponTrail"));
    auto* Damage = Native(TEXT("DamageComponent"));
    const FString Name = TEXT("BP_DOR_CoilInstall_") + Variant;
    auto* BP = CreateObjectBlueprint(FString(Folder) + Name, Name, Handler);
    if (!BP || !AddTypedVariable(BP, Installed, MakeClassPinType(Trail)) ||
        !AddTypedVariable(BP, Previous, MakeClassPinType(Trail))) return nullptr;
    FKismetEditorUtilities::CompileBlueprint(BP);
    if (BP->Status == BS_Error) return nullptr;
    for (bool bEnd : {false, true})
    {
        Graph F(BP, bEnd ? EndFn : BeginFn, Master);
        F.VoidResult = true;
        auto* Self = SelfPin(F.G, 0, 0);
        if (!bEnd)
            F.Set(WeaponRef, F.Cast(F.Read(UActorComponent::StaticClass(), TEXT("GetOwner"), Self), Weapon));
        if (bEnd && bBounce)
        {
            auto* Unbind = F.Branch(F.IsValid(F.Get(Bound)));
            DORShard::ChangeBinding(F, Damage, F.Get(Bound), true, TEXT("OnTargetDamagedEvent"), HitFn);
            F.Set(Bound, nullptr);
            F.Merge(Unbind->GetElsePin());
        }
        auto* Live = F.Get(WeaponRef);
        F.QuietRequire(F.IsValid(Live));
        F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Live));
        if (!bBounce && !bEnd)
        {
            // Server-created dynamic component. Replicate it with the
            // weapon, without creating another upgrade instance per client.
            auto* Net = F.Call(UActorComponent::StaticClass(), TEXT("SetIsReplicated"));
            Connect(Self, FindPin(Net, UEdGraphSchema_K2::PN_Self));
            FindPin(Net, TEXT("ShouldReplicate"))->DefaultValue = TEXT("true");
        }
        auto* Classes = F.Cache(TEXT("Classes"), F.Field(Live, Weapon, TEXT("TrailClasses")));
        F.QuietRequire(F.Greater(F.Count(Classes), F.Int(0)));
        auto* Current = F.At(Classes, F.Int(0));
        if (bEnd) F.QuietRequire(F.Eq(Current, F.Get(Installed), TEXT("EqualEqual_ClassClass")));
        else F.Set(Previous, Current);
        auto* Replace = F.Array(TEXT("Array_Set"), Classes);
        FindPin(Replace, TEXT("Index"))->DefaultValue = TEXT("0");
        Connect(F.Get(bEnd ? Previous : Installed), FindPin(Replace, TEXT("Item")));
        F.Put(Live, Weapon, TEXT("TrailClasses"), Classes);
        if (bBounce && !bEnd)
        {
            F.Set(Bound, F.Field(Live, Weapon, TEXT("DamageComponent")));
            F.QuietRequire(F.IsValid(F.Get(Bound)));
            DORShard::ChangeBinding(F, Damage, F.Get(Bound), false, TEXT("OnTargetDamagedEvent"), HitFn);
        }
        Finish(F);
    }
    if (!DOR578Event(BP, UActorComponent::StaticClass(), TEXT("ReceiveBeginPlay"), BeginFn) ||
        !DOR578Event(BP, UActorComponent::StaticClass(), TEXT("ReceiveEndPlay"), EndFn)) return nullptr;
    FKismetEditorUtilities::CompileBlueprint(BP);
    if (BP->Status == BS_Error) return nullptr;
    auto* Defaults = CastChecked<UActorComponent>(BP->GeneratedClass->GetDefaultObject());
    Defaults->PrimaryComponentTick.bCanEverTick = false;
    Defaults->PrimaryComponentTick.bStartWithTickEnabled = false;
    auto* ClassProperty = FindFProperty<FClassProperty>(BP->GeneratedClass, Installed);
    if (!ClassProperty || !SegmentClass->IsChildOf(ClassProperty->MetaClass)) return nullptr;
    ClassProperty->SetObjectPropertyValue_InContainer(Defaults, SegmentClass);
    return SaveAsset(BP->GetOutermost(), BP) ? BP->GeneratedClass : nullptr;
}

bool Build(UClass* Master, const TArray<TSharedPtr<FJsonObject>>& Pairs)
{
    UBlueprint* Parent = nullptr;
    for (const auto& Row : Pairs)
    {
        const TSharedPtr<FJsonObject>* Spec = nullptr;
        if (!Row->TryGetObjectField(TEXT("coilTrailFusion"), Spec)) continue;
        const FString Mode = (*Spec)->GetStringField(TEXT("mode"));
        const bool bBounce = Mode == TEXT("deflection");
        if ((!bBounce && Mode != TEXT("discharge")) ||
            Row->GetIntegerField(TEXT("testIndex")) != (bBounce ? 601 : 602) ||
            Row->GetStringField(TEXT("pairId")) != (bBounce ? TEXT("25215db7b8c33e2a") : TEXT("e936b9ead961ff54"))) return false;
        if (!Parent) Parent = ParentStub(Master);
        if (!Parent) return false;
        const FString Variant = bBounce ? TEXT("Deflection") : TEXT("Discharge");
        auto* Base = Observer(Master, bBounce, Variant);
        auto* Child = Base ? Segment(Master, Parent->GeneratedClass, Base->GeneratedClass, bBounce, Variant) : nullptr;
        auto* Installer = Child ? Install(Master, Base->GeneratedClass, Child->GeneratedClass, bBounce, Variant) : nullptr;
        const auto Package = FPackageName::ObjectPathToPackageName((*Spec)->GetStringField(TEXT("leafObjectPath")));
        if (!Installer || !DORShard::AddUpgrade(Package, Installer, true)) return false;
    }
    return true;
}
}
