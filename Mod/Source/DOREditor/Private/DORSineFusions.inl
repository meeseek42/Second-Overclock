// Generated server-only leaves for the verified Steam 27284476 pairs.
// Share the stock server oscillator. Nothing below deals damage or rolls RNG.
namespace DORSine
{
using namespace DORShard;
using Graph = FDOROrdinaryGraph;
const TCHAR* GunVar = TEXT("DOR_SineGun");
const TCHAR* Slot = TEXT("DOR_SineSlot");
const TCHAR* Own = TEXT("DOR_SineOwn");
const TCHAR* Before = TEXT("DOR_SineBase");
const TCHAR* Last = TEXT("DOR_SineLast");
const TCHAR* DamageVar = TEXT("DOR_SineMainDamage");
const TCHAR* StatusVar = TEXT("DOR_DiffusionClass");
const TCHAR* SpeedVar = TEXT("DOR_MoveSpeed");
const TCHAR* ResistVar = TEXT("DOR_RadiationStat");
const TCHAR* Sync = TEXT("DOR_SineSync");
const TCHAR* Restore = TEXT("DOR_SineRestore");

UClass* Signature()
{
    // Only the reflected signature is used. The cooked mirror redirects the
    // receiver, field owner and calls to /Script/FSD.MicrowaveWeapon.
    auto* BP = CreateObjectBlueprint(TEXT("/Game/DORSineCompileOnly/BP_DOR_SinePhase"),
        TEXT("BP_DOR_SinePhase"), Native(TEXT("MicrowaveWeapon")));
    if (!BP || !AddTypedVariable(BP, TEXT("MindControlChance"), MakeFloatPinType())) return nullptr;
    for (bool Phase : {false, true})
    {
        Graph F(BP, Phase ? TEXT("GetSinusValue") : TEXT("HasSinusoidalUpgrade"), nullptr);
        if (Phase) F.Return(F.Float(0.f));
        else F.Return();
        F.Compile();
    }
    if (!SaveBlueprint(BP)) return nullptr;
    UClass* C = BP->GeneratedClass;
    auto* Has = C->FindFunctionByName(TEXT("HasSinusoidalUpgrade"));
    auto* Get = C->FindFunctionByName(TEXT("GetSinusValue"));
    return Has && Get && Has->NumParms == 1 && Get->NumParms == 1 &&
        CastField<FBoolProperty>(Has->GetReturnProperty()) && CastField<FFloatProperty>(Get->GetReturnProperty()) &&
        FindFProperty<FFloatProperty>(C, TEXT("MindControlChance")) ? C : nullptr;
}

UBlueprint* Make(const FString& Name)
{
    return CreateObjectBlueprint(FString(RuntimeRoot) / TEXT("AdaptedComponents/MicrowaveGun") / Name,
        *Name, UActorComponent::StaticClass());
}

bool Save(UBlueprint* BP, bool Tick)
{
    FKismetEditorUtilities::CompileBlueprint(BP);
    if (BP->Status == BS_Error) return false;
    auto* CDO = CastChecked<UActorComponent>(BP->GeneratedClass->GetDefaultObject());
    CDO->SetIsReplicated(false);
    CDO->PrimaryComponentTick.bCanEverTick = Tick;
    CDO->PrimaryComponentTick.bStartWithTickEnabled = Tick;
    CDO->PrimaryComponentTick.TickGroup = TG_PrePhysics;
    return SaveBlueprint(BP);
}

Pin Owner(Graph& F, Pin Component = nullptr)
{
    return F.Read(UActorComponent::StaticClass(), TEXT("GetOwner"), Component ? Component : SelfPin(F.G, 0, 0));
}

Pin Exact(Graph& F, Pin A, float B)
{
    return F.Eq(A, F.Float(B), TEXT("EqualEqual_FloatFloat"));
}

Pin ZeroEnum(Graph& F, Pin Value)
{
    auto* Test = F.Call(UKismetMathLibrary::StaticClass(), TEXT("EqualEqual_ByteByte"));
    Connect(Value, FindPin(Test, TEXT("A")));
    FindPin(Test, TEXT("B"))->DefaultValue = TEXT("0");
    return Test->GetReturnValuePin();
}

Pin ClassPath(Graph& F, Pin Value, const TCHAR* Expected)
{
    auto* Soft = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("Conv_ClassToSoftClassReference"));
    Connect(Value, FindPin(Soft, TEXT("Class")));
    auto* Name = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("Conv_SoftClassReferenceToString"));
    Connect(Soft->GetReturnValuePin(), FindPin(Name, TEXT("SoftClassReference")));
    return F.Eq(Name->GetReturnValuePin(), F.Str(Expected), TEXT("EqualEqual_StrStr"));
}

Pin OwnedBy(Graph& F, Pin Object, Pin Parent)
{
    auto* Outer = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("GetOuterObject"));
    Connect(Object, FindPin(Outer, TEXT("Object")));
    return F.Same(Outer->GetReturnValuePin(), Parent);
}

Pin ExactType(Graph& F, Pin Object, UClass* Type)
{
    auto* Class = F.Call(UGameplayStatics::StaticClass(), TEXT("GetObjectClass"));
    Connect(Object, FindPin(Class, TEXT("Object")));
    auto* Check = F.Call(UKismetMathLibrary::StaticClass(), TEXT("EqualEqual_ClassClass"));
    Connect(Class->GetReturnValuePin(), FindPin(Check, TEXT("A")));
    FindPin(Check, TEXT("B"))->DefaultObject = Type;
    return Check->GetReturnValuePin();
}

Pin PhaseValue(Graph& F, UClass* Alias, Pin Gun)
{
    F.QuietRequire(F.IsValid(Gun));
    F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Gun));
    F.QuietRequire(F.Read(Alias, TEXT("HasSinusoidalUpgrade"), Gun));
    auto* Phase = F.Cache(TEXT("Phase"), F.Read(Alias, TEXT("GetSinusValue"), Gun));
    F.QuietRequire(F.And(F.Math(TEXT("GreaterEqual_FloatFloat"), Phase, F.Float(0.f)),
                         F.Math(TEXT("LessEqual_FloatFloat"), Phase, F.Float(1.f))));
    return Phase;
}

const TCHAR* Entries(int32 Code) { return Code == 539 ? TEXT("DamageModifiers") : TEXT("DamageBonuses"); }
UClass* EntryType(int32 Code)
{
    return Native(Code == 539 ? TEXT("DamageModifier") : TEXT("PushStatusEffectDamageBonus"));
}

UScriptStruct* LensItem()
{
    auto* Array = FindFProperty<FArrayProperty>(EntryType(539), TEXT("Modifiers"));
    auto* Value = Array ? CastField<FStructProperty>(Array->Inner) : nullptr;
    return Value ? Value->Struct : nullptr;
}

// 1416F2261 assigns the modifier outer to the main DamageComponent.
// Match the duplicated stock condition and single damage row. The actual
// range comparison and the subsequent additive sine hit stay entirely native.
Pin LensValue(Graph& F, Pin Entry)
{
    auto* Rows = F.Field(Entry, EntryType(539), TEXT("Modifiers"));
    F.QuietRequire(F.Eq(F.Count(Rows), F.Int(1)));
    auto* Row = F.Break(F.At(Rows, F.Int(0)), LensItem());
    F.QuietRequire(ZeroEnum(F, FindPin(Row, TEXT("DamageUpgrade"))));
    F.QuietRequire(Exact(F, FindPin(Row, TEXT("Additive")), 0.f));
    return FindPin(Row, TEXT("Multiplicative"));
}

void SlotMatcher(UBlueprint* BP, int32 Code)
{
    auto* Type = EntryType(Code);
    auto* Damage = Native(TEXT("DamageComponent"));
    const FName Match(TEXT("DOR_SineMatch"));
    {
        Graph F(BP, Match, nullptr);
        auto* Entry = F.Input(TEXT("Candidate"), MakeObjectPinType(Type));
        F.QuietRequire(F.IsValid(Entry));
        F.QuietRequire(ExactType(F, Entry, Type));
        F.QuietRequire(OwnedBy(F, Entry, F.Get(DamageVar)));
        if (Code == 539)
        {
            auto* Distance = Native(TEXT("DistanceToTargetDamageCondition"));
            auto* Rule = F.Cache(TEXT("Rule"), F.Cast(F.Field(Entry, Type, TEXT("Condition")), Distance));
            F.QuietRequire(F.IsValid(Rule));
            F.QuietRequire(ExactType(F, Rule, Distance));
            F.QuietRequire(OwnedBy(F, Rule, Entry));
            F.QuietRequire(F.Field(Rule, Distance, TEXT("TestMaxDistance")));
            F.QuietRequire(Exact(F, F.Field(Rule, Distance, TEXT("MaxDistance")), 400.f));
            F.QuietRequire(Exact(F, LensValue(F, Entry), 1.5f));
        }
        else
        {
            F.QuietRequire(ClassPath(F, F.Field(Entry, Type, TEXT("StatusEffect")), Code == 535 ?
                TEXT("/Game/WeaponsNTools/MicrowaveGun/STE/STE_Diffusion_MicrowaveGun.STE_Diffusion_MicrowaveGun_C") :
                TEXT("/Game/WeaponsNTools/MicrowaveGun/STE/STE_RadiationEnemy_MicrowaveGun.STE_RadiationEnemy_MicrowaveGun_C")));
            if (Code == 535)
            {
                F.QuietRequire(F.Field(Entry, Type, TEXT("IgnoreArmorHit")));
                F.QuietRequire(Exact(F, F.Field(Entry, Type, TEXT("Chance")), 1.f));
            }
        }
        Finish(F);
    }
    {
        Graph F(BP, TEXT("DOR_SineResolve"), nullptr);
        auto* Gun = F.Get(GunVar);
        F.Set(Slot, nullptr);
        F.Set(DamageVar, F.Field(Gun, Native(TEXT("MicrowaveWeapon")), TEXT("DamageComp")));
        auto* Main = F.Get(DamageVar);
        F.QuietRequire(F.IsValid(Main));
        F.QuietRequire(F.Same(Owner(F, Main), Gun));
        auto* List = F.Field(Main, Damage, Entries(Code));
        F.Set(TEXT("DOR_SineSize"), F.Count(List));
        // Only on attachment, equip or a changed array. No per-frame search.
        auto* Loop = F.Each(List);
        auto* Object = FindPin(Loop, TEXT("Array Element"));
        if (Code != 539) Object = F.Cast(Object, Type);
        auto* Test = F.Self(Match);
        Connect(Object, FindPin(Test, TEXT("Candidate")));
        F.Branch(Test->GetReturnValuePin());
        auto* Duplicate = F.Branch(F.IsValid(F.Get(Slot)));
        F.Set(Slot, nullptr);
        F.Return();
        F.Tail = Duplicate->GetElsePin();
        F.Set(Slot, Object);
        F.Set(TEXT("DOR_SineIndex"), FindPin(Loop, TEXT("Array Index")));
        F.Tail = FindPin(Loop, TEXT("Completed"));
        F.Return(F.IsValid(F.Get(Slot)));
        F.Compile();
    }
}

Pin Value(Graph& F, UClass* Alias, int32 Code)
{
    if (Code == 532) return F.Field(F.Get(GunVar), Alias, TEXT("MindControlChance"));
    if (Code == 534) return F.Field(F.Get(GunVar), Native(TEXT("MicrowaveWeapon")), TEXT("BlisteringNecrosisChance"));
    auto* Entry = F.Get(Slot);
    F.QuietRequire(F.IsValid(Entry));
    F.QuietRequire(OwnedBy(F, Entry, F.Get(DamageVar)));
    return Code == 539 ? LensValue(F, Entry) : F.Field(Entry, EntryType(Code), TEXT("Chance"));
}

void Write(Graph& F, UClass* Alias, int32 Code, Pin Amount)
{
    if (Code == 532) F.Put(F.Get(GunVar), Alias, TEXT("MindControlChance"), Amount);
    else if (Code == 534) F.Put(F.Get(GunVar), Native(TEXT("MicrowaveWeapon")), TEXT("BlisteringNecrosisChance"), Amount);
    else if (Code == 537) F.Put(F.Get(Slot), EntryType(Code), TEXT("Chance"), Amount);
    else
    {
        auto* Rows = F.Field(F.Get(Slot), EntryType(Code), TEXT("Modifiers"));
        auto* Patched = F.Patch(F.At(Rows, F.Int(0)), LensItem(), {{TEXT("Multiplicative"), Amount}});
        auto* Set = F.Array(TEXT("Array_Set"), Rows);
        Connect(F.Int(0), FindPin(Set, TEXT("Index")));
        Connect(Patched, FindPin(Set, TEXT("Item")));
    }
}

void Scalar(UBlueprint* BP, UClass* Alias, int32 Code)
{
    const float Contribution = Code == 532 ? .06f : Code == 534 ? .1f : Code == 537 ? .25f : .5f;
    {
        Graph F(BP, Restore, nullptr);
        F.VoidResult = true;
        F.QuietRequire(F.Get(Own));
        F.Set(Own, nullptr, TEXT("false"));
        F.QuietRequire(F.IsValid(F.Get(GunVar)));
        F.QuietRequire(F.Eq(Value(F, Alias, Code), F.Get(Last), TEXT("EqualEqual_FloatFloat")));
        Write(F, Alias, Code, F.Get(Before));
        Finish(F);
    }
    {
        Graph F(BP, TEXT("DOR_SineApply"), nullptr);
        auto* Gun = F.Get(GunVar);
        F.QuietRequire(F.IsValid(Gun));
        F.QuietRequire(F.Field(Gun, AItem::StaticClass(), TEXT("IsEquipped")));
        F.QuietRequire(F.Not(F.Get(TEXT("DOR_External"))));
        auto* Phase = PhaseValue(F, Alias, Gun);
        if (Code >= 537)
        {
            auto* Main = F.Field(Gun, Native(TEXT("MicrowaveWeapon")), TEXT("DamageComp"));
            F.QuietRequire(F.IsValid(Main));
            auto* List = F.Field(Main, Native(TEXT("DamageComponent")), Entries(Code));
            auto* Changed = F.Branch(F.Or(F.Not(F.Same(Main, F.Get(DamageVar))),
                F.Not(F.Eq(F.Count(List), F.Get(TEXT("DOR_SineSize"))))));
            F.Self(Restore);
            F.QuietRequire(F.Self(TEXT("DOR_SineResolve"))->GetReturnValuePin());
            F.Merge(Changed->GetElsePin());
            F.QuietRequire(F.IsValid(F.Get(Slot)));
            F.QuietRequire(F.Same(F.At(List, F.Get(TEXT("DOR_SineIndex"))), F.Get(Slot)));
        }
        auto* Current = F.Cache(TEXT("Current"), Value(F, Alias, Code));
        auto* Fresh = F.Branch(F.Not(F.Get(Own)));
        if (Code == 537) F.QuietRequire(F.Math(TEXT("GreaterEqual_FloatFloat"), Current, F.Float(.25f)));
        else F.QuietRequire(Exact(F, Current, Code == 539 ? 1.5f : Contribution));
        F.Set(Before, Current);
        auto* Captured = F.Tail;
        F.Tail = Fresh->GetElsePin();
        // Never infer a new baseline from a modified value or reclaim an
        // externally edited slot during this helper's lifetime.
        auto* External = F.Branch(F.Not(F.Eq(Current, F.Get(Last), TEXT("EqualEqual_FloatFloat"))));
        F.Set(TEXT("DOR_External"), nullptr, TEXT("true"));
        F.Return();
        F.Tail = External->GetElsePin();
        F.Merge(Captured);
        auto* Delta = Mul(F, F.Float(Contribution), Sub(F, Phase, F.Float(.5f)));
        F.Set(Last, Add(F, F.Get(Before), Delta));
        Write(F, Alias, Code, F.Get(Last));
        F.Set(Own, nullptr, TEXT("true"));
        Finish(F);
    }
    {
        Graph F(BP, Sync, nullptr);
        F.VoidResult = true;
        auto* Applied = F.Self(TEXT("DOR_SineApply"));
        F.QuietRequire(F.Not(Applied->GetReturnValuePin()));
        F.Self(Restore);
        Finish(F);
    }
    if (Code >= 537)
    {
        Graph F(BP, TEXT("DOR_SineEquip"), nullptr);
        F.VoidResult = true;
        F.Self(Restore);
        F.Self(TEXT("DOR_SineResolve"));
        F.Self(Sync);
        Finish(F);
    }
}

// Keep the native one-second bank, refresh, armor handling and tier-three
// slow intact. There is only one correction component on a target, including
// when two #535 shooters alternate. Never push, pop or edit a status effect.
const TCHAR* Source = TEXT("DOR_DiffusionSource");
const TCHAR* Bank = TEXT("DOR_StatusBank");
const TCHAR* Stats = TEXT("DOR_PawnStats");
const TCHAR* Refresh = TEXT("DOR_DiffusionRefresh");
const TCHAR* Update = TEXT("DOR_DiffusionUpdate");
const TCHAR* Hit = TEXT("DOR_DiffusionHit");

Pin SingleOwner(Graph& F, Pin Effects, Pin Class, Pin WeaponActor)
{
    auto Stack = [&](bool AllSources) {
        auto* Node = F.Call(Native(TEXT("StatusEffectsComponent")), AllSources ? TEXT("GetFullStackAmount") : TEXT("GetStackAmount"));
        Connect(Effects, FindPin(Node, UEdGraphSchema_K2::PN_Self));
        Connect(Class, FindPin(Node, TEXT("StatusEffect")));
        if (!AllSources) Connect(WeaponActor, FindPin(Node, TEXT("Owner")));
        return F.Eq(Node->GetReturnValuePin(), F.Int(1));
    };
    return F.And(Stack(true), Stack(false));
}

void Modifier(Graph& F, const TCHAR* Method, Pin Next = nullptr)
{
    auto* Node = F.Call(Native(TEXT("PawnStatsComponent")), Method);
    Connect(F.Get(Stats), FindPin(Node, UEdGraphSchema_K2::PN_Self));
    Connect(F.Get(SpeedVar), FindPin(Node, TEXT("Stat")));
    if (auto* Old = Node->FindPin(TEXT("CurrentValue")))
    {
        Connect(F.Get(Last), Old);
        Connect(Next, FindPin(Node, TEXT("NewValue")));
    }
    else Connect(Next ? Next : F.Get(Last), FindPin(Node, TEXT("Value")));
}

UClass* Observer(UClass* Alias)
{
    auto* BP = Make(TEXT("BP_DOR535_DiffusionTarget"));
    auto* Actor = AActor::StaticClass();
    auto* Comp = UActorComponent::StaticClass();
    auto* PawnStats = Native(TEXT("PawnStatsComponent"));
    auto* Effects = Native(TEXT("StatusEffectsComponent"));
    auto* Stat = Native(TEXT("PawnStat"));
    if (!BP || !AddTypedVariable(BP, GunVar, MakeObjectPinType(Alias)) ||
        !AddTypedVariable(BP, Source, MakeObjectPinType(Comp)) ||
        !AddTypedVariable(BP, StatusVar, MakeClassPinType(Native(TEXT("StatusEffect")))) ||
        !AddTypedVariable(BP, Stats, MakeObjectPinType(PawnStats)) ||
        !AddTypedVariable(BP, Bank, MakeObjectPinType(Effects)) ||
        !AddTypedVariable(BP, SpeedVar, MakeObjectPinType(Stat)) ||
        !AddTypedVariable(BP, ResistVar, MakeObjectPinType(Stat)) ||
        !AddTypedVariable(BP, Own, MakeBoolPinType()) ||
        !AddTypedVariable(BP, Last, MakeFloatPinType()) ||
        !AddTypedVariable(BP, Before, MakeFloatPinType()) ||
        !AddTypedVariable(BP, TEXT("DOR_Recorded"), MakeBoolPinType()) ||
        !AddTypedVariable(BP, TEXT("DOR_UnstableResistance"), MakeBoolPinType())) return nullptr;
    {
        Graph F(BP, Restore, nullptr);
        F.VoidResult = true;
        F.QuietRequire(F.Get(Own));
        F.Set(Own, nullptr, TEXT("false"));
        F.QuietRequire(F.And(F.IsValid(F.Get(Stats)), F.IsValid(F.Get(SpeedVar))));
        Modifier(F, TEXT("RemoveModifier"));
        Finish(F);
    }
    {
        Graph F(BP, TEXT("DOR_DiffusionApply"), nullptr);
        auto* Target = Owner(F);
        F.QuietRequire(F.IsValid(Target));
        F.QuietRequire(F.Read(Actor, TEXT("HasAuthority"), Target));
        auto* Gun = F.Get(GunVar);
        auto* Relay = F.Get(Source);
        F.QuietRequire(F.And(F.IsValid(Relay), F.IsValid(Gun)));
        F.QuietRequire(F.And(F.Read(Comp, TEXT("IsActive"), Relay), F.Same(Owner(F, Relay), Gun)));
        auto* Active = F.Get(Bank);
        auto* Values = F.Get(Stats);
        F.QuietRequire(F.And(F.IsValid(Active), F.IsValid(Values)));
        F.QuietRequire(F.And(F.Same(Owner(F, Active), Target), F.Same(Owner(F, Values), Target)));
        F.QuietRequire(SingleOwner(F, Active, F.Get(StatusVar), Gun));
        auto* Suspended = F.Branch(F.Get(TEXT("DOR_UnstableResistance")));
        F.Done();
        F.Tail = Suspended->GetElsePin();
        F.QuietRequire(F.And(F.IsValid(F.Get(SpeedVar)), F.IsValid(F.Get(ResistVar))));
        auto* Read = F.Call(PawnStats, TEXT("GetStatValue"));
        Connect(Values, FindPin(Read, UEdGraphSchema_K2::PN_Self));
        Connect(F.Get(ResistVar), FindPin(Read, TEXT("Stat")));
        auto* Resistance = F.Cache(TEXT("Resistance"), Read->GetReturnValuePin());
        auto* First = F.Branch(F.Not(F.Get(TEXT("DOR_Recorded"))));
        F.Set(Before, Resistance);
        F.Set(TEXT("DOR_Recorded"), nullptr, TEXT("true"));
        F.Merge(First->GetElsePin());
        // Native application-time resistance cannot be recovered on refresh.
        // On a change stay neutral until this bank expires, even across hits.
        auto* Stable = F.Branch(F.And(F.Eq(Resistance, F.Get(Before), TEXT("EqualEqual_FloatFloat")),
            F.Math(TEXT("LessEqual_FloatFloat"), Resistance, F.Float(1.f))));
        auto* Good = F.Tail;
        F.Tail = Stable->GetElsePin();
        F.Set(TEXT("DOR_UnstableResistance"), nullptr, TEXT("true"));
        F.Self(Restore);
        F.Done();
        F.Tail = Good;
        auto* Phase = PhaseValue(F, Alias, Gun);
        auto* R = F.Math(TEXT("FMax"), Resistance, F.Float(0.f));
        // Center the expression so midpoint and base are bit-identical.
        auto* S = Sub(F, F.Float(.8f), Mul(F, F.Float(.2f), Sub(F, Phase, F.Float(.5f))));
        auto* Desired = Add(F, S, Mul(F, Sub(F, F.Float(1.f), S), R));
        auto* Base = Add(F, F.Float(.8f), Mul(F, Sub(F, F.Float(1.f), F.Float(.8f)), R));
        auto* Ratio = F.Cache(TEXT("Ratio"), F.Math(TEXT("Divide_FloatFloat"), Desired, Base));
        auto* Neutral = F.Branch(Exact(F, Ratio, 1.f));
        F.Self(Restore);
        F.Done();
        F.Tail = Neutral->GetElsePin();
        auto* Existing = F.Branch(F.Get(Own));
        auto* NoChange = F.Branch(F.Eq(Ratio, F.Get(Last), TEXT("EqualEqual_FloatFloat")));
        F.Done();
        F.Tail = NoChange->GetElsePin();
        Modifier(F, TEXT("ChangeModifier"), Ratio);
        auto* Changed = F.Tail;
        F.Tail = Existing->GetElsePin();
        Modifier(F, TEXT("AddModifier"), Ratio);
        F.Set(Own, nullptr, TEXT("true"));
        F.Merge(Changed);
        F.Set(Last, Ratio);
        Finish(F);
    }
    {
        Graph F(BP, Update, nullptr);
        F.VoidResult = true;
        F.QuietRequire(F.Not(F.Self(TEXT("DOR_DiffusionApply"))->GetReturnValuePin()));
        F.Self(Restore);
        F.Call(Comp, TEXT("K2_DestroyComponent"));
        Finish(F);
    }
    {
        Graph F(BP, Refresh, nullptr);
        F.VoidResult = true;
        auto* Incoming = F.Input(TEXT("Relay"), MakeObjectPinType(Comp));
        F.QuietRequire(F.IsValid(Incoming));
        auto* Next = F.Branch(F.Not(F.Same(Incoming, F.Get(Source))));
        F.Self(Restore);
        F.Set(Source, Incoming);
        F.Set(GunVar, F.Cast(Owner(F, Incoming), Alias));
        F.Set(StatusVar, F.Input(TEXT("Status"), MakeClassPinType(Native(TEXT("StatusEffect")))));
        F.Set(Bank, F.Input(TEXT("Effects"), MakeObjectPinType(Effects)));
        F.Set(SpeedVar, F.Input(TEXT("Speed"), MakeObjectPinType(Stat)));
        F.Set(ResistVar, F.Input(TEXT("Radiation"), MakeObjectPinType(Stat)));
        F.Set(Stats, F.Component(Owner(F), PawnStats));
        F.Merge(Next->GetElsePin());
        F.Self(Update);
        Finish(F);
    }
    if (!DOR578Event(BP, Comp, TEXT("ReceiveTick"), Update) ||
        !DOR578Event(BP, Comp, TEXT("ReceiveEndPlay"), Restore) || !Save(BP, true)) return nullptr;
    return BP->GeneratedClass;
}

void Diffusion(UBlueprint* BP, UClass* Watch)
{
    auto* Comp = UActorComponent::StaticClass();
    auto* Damage = Native(TEXT("DamageComponent"));
    auto* HealthType = Native(TEXT("HealthComponentBase"));
    {
        Graph F(BP, Hit, nullptr);
        F.VoidResult = true;
        F.Entry->AddExtraFlags(FUNC_BlueprintAuthorityOnly);
        auto* Health = F.Input(TEXT("Health"), MakeObjectPinType(HealthType));
        F.Input(TEXT("amount"), MakeFloatPinType());
        F.Input(TEXT("Component"), MakeObjectPinType(UPrimitiveComponent::StaticClass()));
        F.Input(TEXT("PhysicalMaterial"), MakeObjectPinType(Native(TEXT("FSDPhysicalMaterial"))));
        auto* Gun = F.Get(GunVar);
        F.QuietRequire(F.And(F.IsValid(Health), F.IsValid(Gun)));
        F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Gun));
        F.QuietRequire(F.Same(F.Get(DamageVar), F.Field(Gun, Native(TEXT("MicrowaveWeapon")), TEXT("DamageComp"))));
        F.QuietRequire(F.Not(F.Read(HealthType, TEXT("IsDead"), Health)));
        auto* Target = Owner(F, Health);
        F.QuietRequire(F.IsValid(Target));
        F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Target));
        auto* Effects = F.Cache(TEXT("Effects"), F.Component(Target, Native(TEXT("StatusEffectsComponent"))));
        F.QuietRequire(F.IsValid(Effects));
        auto* Owned = F.Branch(SingleOwner(F, Effects, F.Get(StatusVar), Gun));
        auto* Live = F.Cache(TEXT("Live"), F.Component(Target, Watch));
        auto* New = F.Branch(F.Not(F.IsValid(Live)));
        F.Set(F.Variable(Live), DOR165Component(F, Target, Watch));
        F.Merge(New->GetElsePin());
        auto* Ready = F.Branch(F.IsValid(Live));
        auto* Call = F.Call(Watch, Refresh);
        Connect(Live, FindPin(Call, UEdGraphSchema_K2::PN_Self));
        Connect(SelfPin(F.G, 0, 0), FindPin(Call, TEXT("Relay")));
        Connect(Effects, FindPin(Call, TEXT("Effects")));
        Connect(F.Get(StatusVar), FindPin(Call, TEXT("Status")));
        Connect(F.Get(SpeedVar), FindPin(Call, TEXT("Speed")));
        Connect(F.Get(ResistVar), FindPin(Call, TEXT("Radiation")));
        // The helper's Cache fields are persistent. Don't retain enemies.
        F.Set(F.Variable(Live), nullptr);
        F.Merge(Ready->GetElsePin());
        F.Merge(Owned->GetElsePin());
        F.Set(F.Variable(Effects), nullptr);
        Finish(F);
    }
    {
        Graph F(BP, Restore, nullptr);
        F.VoidResult = true;
        F.Call(Comp, TEXT("Deactivate"));
        F.QuietRequire(F.IsValid(F.Get(DamageVar)));
        DOR164Bind(F, Damage, TEXT("OnTargetDamagedEvent"), F.Get(DamageVar), Hit, true);
        Finish(F);
    }
    {
        Graph F(BP, Sync, nullptr);
        F.VoidResult = true;
        F.Self(Restore);
        F.QuietRequire(F.Self(TEXT("DOR_SineResolve"))->GetReturnValuePin());
        F.Set(StatusVar, F.Field(F.Get(Slot), EntryType(535), TEXT("StatusEffect")));
        auto* Stat = Native(TEXT("PawnStat"));
        F.Set(SpeedVar, F.Load(TEXT("/Game/GameElements/PawnStats/PST_MovementSpeed.PST_MovementSpeed"), Stat));
        F.QuietRequire(F.IsValid(F.Get(SpeedVar)));
        for (auto* Key : {TEXT("PawnStatType"), TEXT("ValueModificationType")})
            F.QuietRequire(ZeroEnum(F, F.Field(F.Get(SpeedVar), Stat, Key)));
        auto* Kind = Native(TEXT("DamageClass"));
        auto* Radiation = F.Cache(TEXT("Radiation"), F.Load(TEXT("/Game/GameElements/Damage/DMG_Radiation.DMG_Radiation"), Kind));
        F.QuietRequire(F.IsValid(Radiation));
        F.Set(ResistVar, F.Field(Radiation, Kind, TEXT("ResistanceStat")));
        F.QuietRequire(F.IsValid(F.Get(ResistVar)));
        F.Call(Comp, TEXT("Activate"));
        DOR164Bind(F, Damage, TEXT("OnTargetDamagedEvent"), F.Get(DamageVar), Hit);
        Finish(F);
    }
}

bool Component(UClass* Alias, int32 Code, UClass* Watch)
{
    auto* BP = Make(FString::Printf(TEXT("BP_DOR%d_Sine"), Code));
    if (!BP || !AddTypedVariable(BP, GunVar, MakeObjectPinType(Alias))) return false;
    if (Code >= 535)
    {
        if (!AddTypedVariable(BP, DamageVar, MakeObjectPinType(Native(TEXT("DamageComponent")))) ||
            !AddTypedVariable(BP, Slot, MakeObjectPinType(EntryType(Code))) ||
            !AddTypedVariable(BP, TEXT("DOR_SineIndex"), MakeIntPinType()) ||
            !AddTypedVariable(BP, TEXT("DOR_SineSize"), MakeIntPinType())) return false;
        SlotMatcher(BP, Code);
    }
    if (Code == 535)
    {
        if (!Watch || !AddTypedVariable(BP, StatusVar, MakeClassPinType(Native(TEXT("StatusEffect")))) ||
            !AddTypedVariable(BP, SpeedVar, MakeObjectPinType(Native(TEXT("PawnStat")))) ||
            !AddTypedVariable(BP, ResistVar, MakeObjectPinType(Native(TEXT("PawnStat"))))) return false;
        Diffusion(BP, Watch);
    }
    else
    {
        if (!AddTypedVariable(BP, Own, MakeBoolPinType()) ||
            !AddTypedVariable(BP, Before, MakeFloatPinType()) ||
            !AddTypedVariable(BP, Last, MakeFloatPinType()) ||
            !AddTypedVariable(BP, TEXT("DOR_External"), MakeBoolPinType())) return false;
        Scalar(BP, Alias, Code);
        if (!DOR578Event(BP, UActorComponent::StaticClass(), TEXT("ReceiveTick"), Sync)) return false;
    }
    for (bool End : {false, true})
    {
        const TCHAR* Method = End ? TEXT("DOR_SineDetach") : TEXT("DOR_SineAttach");
        const TCHAR* Equip = Code >= 537 ? TEXT("DOR_SineEquip") : Sync;
        Graph F(BP, Method, nullptr);
        F.VoidResult = true;
        if (End) F.Self(Restore);
        else F.Set(GunVar, F.Cast(Owner(F), Alias));
        auto* Gun = F.Get(GunVar);
        F.QuietRequire(F.IsValid(Gun));
        F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Gun));
        DOR164Bind(F, AItem::StaticClass(), TEXT("OnEqipped"), Gun, Equip, End);
        if (Code != 535) DOR164Bind(F, AItem::StaticClass(), TEXT("OnUnEquipped"), Gun, Restore, End);
        auto* Gear = F.Field(Gun, AItem::StaticClass(), TEXT("UpgradableItem"));
        auto* Live = F.Branch(F.IsValid(Gear));
        DOR164Bind(F, Native(TEXT("UpgradableGearComponent")), TEXT("OnUpgradesAddedToItem"), Gear, Equip, End);
        F.Merge(Live->GetElsePin());
        if (!End) F.Self(Equip);
        Finish(F);
        if (!DOR578Event(BP, UActorComponent::StaticClass(), End ? TEXT("ReceiveEndPlay") : TEXT("ReceiveBeginPlay"), Method))
            return false;
    }
    return Save(BP, Code != 535) && AddUpgrade(DORPresentation::SineLeaf(Code), BP->GeneratedClass, true);
}

bool Build(const TArray<TSharedPtr<FJsonObject>>& Pairs)
{
    UClass* Alias = nullptr;
    for (const auto& Link : DORPresentation::SineLinks)
    {
        auto* Row = Pairs.FindByPredicate([&](const TSharedPtr<FJsonObject>& Pair) {
            return Pair->GetIntegerField(TEXT("testIndex")) == Link.Code;
        });
        if (!Row) continue;
        if (!DORPresentation::MatchesSine(*Row, Link)) return false;
        if (!Alias) Alias = Signature();
        if (!Alias || (Link.Code == 539 && !LensItem()) ||
            !Component(Alias, Link.Code, Link.Code == 535 ? Observer(Alias) : nullptr)) return false;
    }
    return true;
}
}
