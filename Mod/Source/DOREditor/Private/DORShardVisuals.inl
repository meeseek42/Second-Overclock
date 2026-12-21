// S7's two beam systems expose the same BeamEnd, Beam_Tesselation,
// Start_Position and BeamWidth parameters. Keep the native instances,
// their transforms and native shutdown. Resolved endpoints
// are a packed visual list, independent of the native contact cursor.
const TCHAR* HorizontalSlope = TEXT("ShardHorizontalSlope");
const TCHAR* VerticalSlope = TEXT("ShardVerticalSlope");
const TCHAR* HasEndpoints = TEXT("ShardVolleyReady");
const TCHAR* BlueBeam = TEXT("ShardBlueBeam");
const TCHAR* BlueImpact = TEXT("ShardBlueImpact");
const TCHAR* Halo = TEXT("ShardHalos");
const TCHAR* HaloPlayer = TEXT("ShardPlayerSystem");
const TCHAR* HaloTurret = TEXT("ShardTurretSystem");
const TCHAR* Ends = TEXT("ShardEndpoints");
const TCHAR* LateComponents = TEXT("ShardLateComponents");
const TCHAR* PreviousTicks = TEXT("ShardPreviousTicks");
const TCHAR* ShieldDecal = TEXT("ShardShieldDecal");
UClass* Niagara() { return LoadObject<UClass>(nullptr, TEXT("/Script/Niagara.NiagaraComponent")); }
UClass* SystemClass() { return LoadObject<UClass>(nullptr, TEXT("/Script/Niagara.NiagaraSystem")); }

Pin AimPoint(GraphBuilder& F, Pin Target)
{
    auto* Bounds = F.Call(AActor::StaticClass(), TEXT("GetActorBounds"));
    Connect(Target, FindPin(Bounds, UEdGraphSchema_K2::PN_Self));
    FindPin(Bounds, TEXT("bOnlyCollidingComponents"))->DefaultValue = TEXT("true");
    return FindPin(Bounds, TEXT("Origin"));
}

void LoadSystem(GraphBuilder& F, const TCHAR* Key, const TCHAR* Name, UClass* Type = nullptr)
{
    auto* Path = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("MakeSoftObjectPath"));
    FindPin(Path, TEXT("PathString"))->DefaultValue =
        FString(TEXT("/Game/WeaponsNTools/HeavyParticleCannon/Overclocks/ShieldTransferModule_Assets/")) + Name +
        TEXT(".") + FPaths::GetCleanFilename(Name);
    auto* Ref = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("Conv_SoftObjPathToSoftObjRef"));
    Connect(Path->GetReturnValuePin(), FindPin(Ref, TEXT("SoftObjectPath")));
    auto* Load = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("LoadAsset_Blocking"));
    Connect(Ref->GetReturnValuePin(), FindPin(Load, TEXT("Asset")));
    F.Set(Key, F.Cast(Load->GetReturnValuePin(), Type ? Type : SystemClass()));
}

// S7 copies CustomImpactDecal from the original scanner into WeaponFire
// asynchronously. Both store FDecalData, absent on the pinned scanner stub.
void SetBlueDecal(GraphBuilder& F, Pin Scanner, Pin Decal)
{
    auto* Set = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("SetStructurePropertyByName"));
    Connect(Scanner, FindPin(Set, TEXT("Object")));
    FindPin(Set, TEXT("PropertyName"))->DefaultValue = TEXT("CustomImpactDecal");
    auto* Value = FindPin(Set, TEXT("Value"));
    ForcePinType(Value, Decal->PinType);
    Connect(Decal, Value);
}

void ApplyPrismDecal(GraphBuilder& F)
{
    auto* Have = F.Branch(F.And(F.IsValid(F.Get(ScanVar)), F.IsValid(F.Get(ShieldDecal))));
    auto* Class = Native(TEXT("HeavyParticleCannon"));
    const TCHAR* Key = TEXT("ImpactDecal_ShortTime");
    auto* Data = FindFProperty<FStructProperty>(Class, Key)->Struct;
    auto* Blue = F.Patch(F.Field(F.Get(WeaponVar), Class, Key), Data, {{TEXT("DecalMaterial"), F.Get(ShieldDecal)}});
    SetBlueDecal(F, F.Get(ScanVar), Blue);
    F.Merge(Have->GetElsePin());
}

// The observer draws at PostUpdateWork. Niagara's own simulation does not
// inherit that prerequisite. Place occupied systems at LastDemotable and
// remember the first setting even if the weapon subsequently changes it.
void OrderVisuals(UBlueprint* BP, UClass* Master)
{
    auto* NS = Niagara();
    AddTypedVariable(BP, LateComponents, MakeObjectPinType(NS, true));
    {
        GraphBuilder F(BP, TEXT("DOR_ShardSchedule"), Master);
        F.VoidResult = true;
        auto* Visual = F.Input(TEXT("Visual"), MakeObjectPinType(NS));
        auto* Tick = F.Read(NS, TEXT("GetTickBehavior"), Visual);
        auto Type = Tick->PinType;
        Type.bIsReference = Type.bIsConst = false;
        AddTypedVariable(BP, PreviousTicks, ListOf(Type));
        auto* Enum = CastChecked<UEnum>(Type.PinSubCategoryObject.Get());
        auto* Late = F.Call(UKismetMathLibrary::StaticClass(), TEXT("EqualEqual_ByteByte"));
        Connect(Tick, FindPin(Late, TEXT("A")));
        FindPin(Late, TEXT("B"))->DefaultValue = FString::FromInt(Enum->GetValueByNameString(TEXT("ForceTickLast")));
        auto* Change = F.Branch(F.Not(Late->GetReturnValuePin()));
        auto* New = F.Branch(F.Not(F.Contains(F.Get(LateComponents), Visual)));
        F.Append(F.Get(LateComponents), Visual);
        F.Append(F.Get(PreviousTicks), Tick);
        F.Merge(New->GetElsePin());
        auto* Set = F.Call(NS, TEXT("SetTickBehavior"));
        Connect(Visual, FindPin(Set, UEdGraphSchema_K2::PN_Self));
        FindPin(Set, TEXT("NewTickBehavior"))->DefaultValue = TEXT("ENiagaraTickBehavior::ForceTickLast");
        F.Merge(Change->GetElsePin());
        F.QuietRequire(F.Not(F.Read(UActorComponent::StaticClass(), TEXT("IsActive"), Visual)));
        Connect(Visual, FindPin(F.Call(UActorComponent::StaticClass(), TEXT("Activate")), UEdGraphSchema_K2::PN_Self));
        Finish(F);
    }
    {
        GraphBuilder F(BP, TEXT("DOR_ShardRestoreTicks"), Master);
        F.VoidResult = true;
        auto* Loop = F.Each(F.Get(LateComponents));
        auto* Visual = FindPin(Loop, TEXT("Array Element"));
        F.Branch(F.IsValid(Visual));
        auto* Set = F.Call(NS, TEXT("SetTickBehavior"));
        Connect(Visual, FindPin(Set, UEdGraphSchema_K2::PN_Self));
        Connect(F.At(F.Get(PreviousTicks), FindPin(Loop, TEXT("Array Index"))), FindPin(Set, TEXT("NewTickBehavior")));
        F.Tail = FindPin(Loop, TEXT("Completed"));
        for (auto Key : {LateComponents, PreviousTicks}) F.Array(TEXT("Array_Clear"), F.Get(Key));
        Finish(F);
    }
}

void AddVisuals(UBlueprint* BP, UClass* Master, UClass* Beams, bool bShield)
{
    auto* NS = Niagara();
    OrderVisuals(BP, Master);
    if (bShield)
    {
        AddTypedVariable(BP, ShieldDecal, MakeObjectPinType(UMaterialInterface::StaticClass()));
        for (auto Key : {BlueBeam, BlueImpact, HaloPlayer, HaloTurret}) AddTypedVariable(BP, Key, MakeObjectPinType(SystemClass()));
        AddTypedVariable(BP, Halo, MakeObjectPinType(NS, true));
        AddTypedVariable(BP, TEXT("ShardNoHalo"), MakeObjectPinType(NS));
    }
    AddTypedVariable(BP, Ends, ListOf(VectorType()));
    AddTypedVariable(BP, HasEndpoints, MakeBoolPinType());
    {
        GraphBuilder F(BP, TEXT("DOR_ShardDraw"), Master);
        F.VoidResult = true;
        auto* Gun = F.Cache(TEXT("Gun"), F.Cast(F.Get(WeaponVar), Beams));
        F.QuietRequire(F.IsValid(Gun));
        auto* First = F.Cache(TEXT("First"), F.Read(AItem::StaticClass(), TEXT("IsFirstPerson"), Gun));
        auto Range = [&](const TCHAR* Key) {
            auto* Split = F.Call(UKismetMathLibrary::StaticClass(), TEXT("BreakVector2D"));
            Connect(F.Field(Gun, Native(TEXT("HeavyParticleCannon")), Key), FindPin(Split, TEXT("InVec")));
            return Split;
        };
        auto* Distances = Range(TEXT("BeamDistanceRange"));
        auto* Levels = Range(TEXT("BeamTesselationRange"));
        for (auto Key : {TEXT("FirstPersonShotgunBeams"), TEXT("ThirdPersonShotgunBeams")})
        {
            auto* Loop = F.Each(F.Field(Gun, Beams, Key));
            auto* Beam = FindPin(Loop, TEXT("Array Element"));
            auto* Index = FindPin(Loop, TEXT("Array Index"));
            F.Branch(F.IsValid(Beam));
            auto* Selected = FCString::Strcmp(Key, TEXT("FirstPersonShotgunBeams")) == 0 ? First : F.Not(First);
            auto* Occupied = F.And(Selected, F.Greater(F.Count(F.Get(Ends)), Index));
            auto* Visibility = F.Call(USceneComponent::StaticClass(), TEXT("SetVisibility"));
            Connect(Beam, FindPin(Visibility, UEdGraphSchema_K2::PN_Self));
            Connect(Occupied, FindPin(Visibility, TEXT("bNewVisibility")));
            F.Branch(Occupied);
            if (bShield)
            {
                auto* Switch = F.Branch(F.And(F.IsValid(F.Get(BlueBeam)), F.Not(F.Same(F.Read(NS, TEXT("GetAsset"), Beam), F.Get(BlueBeam)))));
                auto* Set = F.Call(NS, TEXT("SetAsset"));
                Connect(Beam, FindPin(Set, UEdGraphSchema_K2::PN_Self));
                Connect(F.Get(BlueBeam), FindPin(Set, TEXT("InAsset")));
                FindPin(Set, TEXT("bResetExistingOverrideParameters"))->DefaultValue = TEXT("false");
                F.Merge(Switch->GetElsePin());
            }
            auto* End = F.At(F.Get(Ends), Index);
            auto* Write = F.Call(NS, TEXT("SetVariableVec3"));
            Connect(Beam, FindPin(Write, UEdGraphSchema_K2::PN_Self));
            FindPin(Write, TEXT("InVariableName"))->DefaultValue = TEXT("BeamEnd");
            Connect(End, FindPin(Write, TEXT("InValue")));
            auto* Map = F.Call(UKismetMathLibrary::StaticClass(), TEXT("MapRangeClamped"));
            auto* Origin = F.Read(USceneComponent::StaticClass(), TEXT("K2_GetComponentLocation"), Beam);
            Connect(Distance(F, Origin, End), FindPin(Map, TEXT("Value")));
            Connect(FindPin(Distances, TEXT("X")), FindPin(Map, TEXT("InRangeA")));
            Connect(FindPin(Distances, TEXT("Y")), FindPin(Map, TEXT("InRangeB")));
            Connect(FindPin(Levels, TEXT("X")), FindPin(Map, TEXT("OutRangeA")));
            Connect(FindPin(Levels, TEXT("Y")), FindPin(Map, TEXT("OutRangeB")));
            auto* Detail = F.Call(NS, TEXT("SetVariableInt"));
            Connect(Beam, FindPin(Detail, UEdGraphSchema_K2::PN_Self));
            FindPin(Detail, TEXT("InVariableName"))->DefaultValue = TEXT("Beam_Tesselation");
            Connect(Number(F, TEXT("FTrunc"), Map->GetReturnValuePin()), FindPin(Detail, TEXT("InValue")));
            Connect(Beam, FindPin(F.Self(TEXT("DOR_ShardSchedule")), TEXT("Visual")));
            F.Tail = FindPin(Loop, TEXT("Completed"));
        }
        // HPC maintains a separate, lazily allocated impact cursor. Align
        // those slots after native tick.
        auto* Impacts = F.Each(F.Field(Gun, Beams, TEXT("DOR_ImpactSlots")));
        auto* Slot = FindPin(Impacts, TEXT("Array Element"));
        auto* Index = FindPin(Impacts, TEXT("Array Index"));
        F.Branch(F.IsValid(Slot));
        auto* Used = F.Greater(F.Count(F.Get(Ends)), Index);
        auto* Show = F.Call(USceneComponent::StaticClass(), TEXT("SetVisibility"));
        Connect(Slot, FindPin(Show, UEdGraphSchema_K2::PN_Self));
        Connect(Used, FindPin(Show, TEXT("bNewVisibility")));
        F.Branch(Used);
        if (bShield)
        {
            // Only replace the normal impact, never the photosensitive one.
            auto* Normal = F.Eq(F.Path(F.Read(NS, TEXT("GetAsset"), Slot)),
                F.Str(TEXT("/Game/WeaponsNTools/HeavyParticleCannon/Particles/NS_HPC_Impact.NS_HPC_Impact")), TEXT("EqualEqual_StrStr"));
            auto* Change = F.Branch(F.And(Normal, F.IsValid(F.Get(BlueImpact))));
            auto* Set = F.Call(NS, TEXT("SetAsset"));
            Connect(Slot, FindPin(Set, UEdGraphSchema_K2::PN_Self));
            Connect(F.Get(BlueImpact), FindPin(Set, TEXT("InAsset")));
            FindPin(Set, TEXT("bResetExistingOverrideParameters"))->DefaultValue = TEXT("false");
            F.Merge(Change->GetElsePin());
        }
        auto* Move = F.Call(USceneComponent::StaticClass(), TEXT("K2_SetWorldLocation"));
        Connect(Slot, FindPin(Move, UEdGraphSchema_K2::PN_Self));
        Connect(F.At(F.Get(Ends), Index), FindPin(Move, TEXT("NewLocation")));
        Connect(Slot, FindPin(F.Self(TEXT("DOR_ShardSchedule")), TEXT("Visual")));
        F.Tail = FindPin(Impacts, TEXT("Completed"));
        Finish(F);
    }
    if (!bShield) return;
    {
        GraphBuilder F(BP, TEXT("DOR_ShardHalo"), Master);
        F.VoidResult = true;
        auto* Target = F.Input(TEXT("Receiver"), MakeObjectPinType(AActor::StaticClass()));
        auto* Radius = F.Input(TEXT("Radius"), MakeFloatPinType());
        auto* Final = F.Input(TEXT("FinalRadius"), MakeFloatPinType());
        F.QuietRequire(Above(F, Final, 0.f));
        auto* Slot = F.Cache(TEXT("Slot"), F.Find(F.Get(Fields), Target));
        F.QuietRequire(F.Greater(Slot, F.Int(-1)));
        auto* New = F.Branch(F.Not(F.Greater(F.Count(F.Get(Halo)), Slot)));
        F.Append(F.Get(Halo), F.Get(TEXT("ShardNoHalo")));
        F.Merge(New->GetElsePin());
        auto* Need = F.Branch(F.Not(F.IsValid(F.At(F.Get(Halo), Slot))));
        auto* Asset = F.Cache(TEXT("System"), F.Get(HaloPlayer));
        auto* Turret = F.Branch(F.IsValid(F.Cast(Target, Native(TEXT("RedeployableSentryGun")))));
        F.Set(F.Variable(Asset), F.Get(HaloTurret));
        F.Merge(Turret->GetElsePin());
        F.QuietRequire(F.IsValid(Asset));
        auto* Spawn = F.Call(LoadObject<UClass>(nullptr, TEXT("/Script/Niagara.NiagaraFunctionLibrary")), TEXT("SpawnSystemAttached"));
        Connect(Asset, FindPin(Spawn, TEXT("SystemTemplate")));
        Connect(F.Read(AActor::StaticClass(), TEXT("K2_GetRootComponent"), Target), FindPin(Spawn, TEXT("AttachToComponent")));
        FindPin(Spawn, TEXT("LocationType"))->DefaultValue = TEXT("KeepRelativeOffset");
        FindPin(Spawn, TEXT("bAutoDestroy"))->DefaultValue = TEXT("false");
        FindPin(Spawn, TEXT("bAutoActivate"))->DefaultValue = TEXT("false");
        WriteIndex(F, Halo, Slot, Spawn->GetReturnValuePin());
        F.Merge(Need->GetElsePin());
        auto* Visual = F.At(F.Get(Halo), Slot);
        F.QuietRequire(F.IsValid(Visual));
        auto* Set = F.Call(NS, TEXT("SetVariableFloat"));
        Connect(Visual, FindPin(Set, UEdGraphSchema_K2::PN_Self));
        FindPin(Set, TEXT("InVariableName"))->DefaultValue = TEXT("Radius");
        // ShieldDamageAndSoundActor uses a unitless radius and a separate
        // scale. Both attached systems start at unit scale. Stock MaxRadius
        // is 400 cm in 27284476, with no BP_ShieldTransferModule override.
        auto* Fraction = F.Math(TEXT("Divide_FloatFloat"), Radius, Final);
        Connect(F.Math(TEXT("FMin"), F.Float(1.f), F.Math(TEXT("FMax"), F.Float(0.f), Fraction)), FindPin(Set, TEXT("InValue")));
        auto* ScaleVector = F.Call(UKismetMathLibrary::StaticClass(), TEXT("MakeVector"));
        auto* Size = Mul(F, Final, F.Float(1.f / 400.f));
        for (auto Axis : {TEXT("X"), TEXT("Y"), TEXT("Z")}) Connect(Size, FindPin(ScaleVector, Axis));
        auto* Resize = F.Call(USceneComponent::StaticClass(), TEXT("SetRelativeScale3D"));
        Connect(Visual, FindPin(Resize, UEdGraphSchema_K2::PN_Self));
        Connect(ScaleVector->GetReturnValuePin(), FindPin(Resize, TEXT("NewScale3D")));
        F.QuietRequire(F.Not(F.Read(UActorComponent::StaticClass(), TEXT("IsActive"), Visual)));
        auto* Activate = F.Call(UActorComponent::StaticClass(), TEXT("Activate"));
        Connect(Visual, FindPin(Activate, UEdGraphSchema_K2::PN_Self));
        Finish(F);
    }
    {
        GraphBuilder F(BP, TEXT("DOR_ShardFade"), Master);
        F.VoidResult = true;
        auto* All = F.Input(TEXT("All"), MakeBoolPinType());
        auto* Loop = F.Each(F.Get(Halo));
        auto* Visual = FindPin(Loop, TEXT("Array Element"));
        auto* Index = FindPin(Loop, TEXT("Array Index"));
        F.Branch(F.IsValid(Visual));
        F.Branch(F.Or(All, Above(F, Sub(F, Now(F), F.At(F.Get(Touched), Index)), .25f)));
        auto* Auto = F.Call(NS, TEXT("SetAutoDestroy"));
        Connect(Visual, FindPin(Auto, UEdGraphSchema_K2::PN_Self));
        FindPin(Auto, TEXT("bInAutoDestroy"))->DefaultValue = TEXT("true");
        auto* Stop = F.Call(UActorComponent::StaticClass(), TEXT("Deactivate"));
        Connect(Visual, FindPin(Stop, UEdGraphSchema_K2::PN_Self));
        WriteIndex(F, Halo, Index, F.Get(TEXT("ShardNoHalo")));
        F.Tail = FindPin(Loop, TEXT("Completed"));
        Finish(F);
    }
}
