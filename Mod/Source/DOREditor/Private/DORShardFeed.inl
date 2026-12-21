// Owner: WeaponFired precedes async ray collection. For non-owners the
// server's All_ShowHit broadcasts CosmeticOnHit per reconstructed hit,
// *then* WeaponFired, even for a miss (27284476 0x14190542B..5647).
const FName RemoteHit(TEXT("DOR_ShardRemoteRay"));

const TCHAR* MagmaCursor = TEXT("ShardTerrainSlot");
const TCHAR* MagmaTime = TEXT("ShardFlameTimes");
const TCHAR* MagmaPoint = TEXT("ShardFlamePositions");
const TCHAR* MagmaSpent = TEXT("ShardHoldCost");
const TCHAR* MagmaClip = TEXT("ShardPreviousClip");
const TCHAR* MagmaQueue = TEXT("ShardShotCosts");
const TCHAR* MagmaReady = TEXT("ShardMagmaReady");

Pin Clip(GraphBuilder& F)
{
    return F.Field(F.Get(WeaponVar), Native(TEXT("AmmoDrivenWeapon")), TEXT("ClipCount"));
}

void RecordSpend(GraphBuilder& F)
{
    // WeaponFired follows the native debit, even on a miss. Only the local
    // clip is synchronous. A guest's aggregate can precede clip replication.
    auto* Cost = F.Cache(TEXT("Paid"), F.Field(F.Get(WeaponVar), Native(TEXT("AmmoDrivenWeapon")), TEXT("ShotCost")));
    auto* Known = F.Branch(F.And(Local(F), F.Greater(F.Get(MagmaClip), F.Int(0))));
    auto* Delta = F.Math(TEXT("Subtract_IntInt"), F.Get(MagmaClip), Clip(F));
    F.Set(F.Variable(Cost), F.Math(TEXT("Min"), Cost, F.Math(TEXT("Max"), F.Int(0), Delta)));
    F.Merge(Known->GetElsePin());
    F.Set(MagmaClip, Clip(F));
    F.Set(MagmaSpent, F.Math(TEXT("Add_IntInt"), F.Get(MagmaSpent), Cost));
    F.Append(F.Get(MagmaQueue), F.Get(MagmaSpent));
}

void AddPrismMagma(UBlueprint* BP, UClass* Master)
{
    AddTypedVariable(BP, MagmaCursor, MakeIntPinType());
    for (auto Name : {MagmaSpent, MagmaClip}) AddTypedVariable(BP, Name, MakeIntPinType());
    AddTypedVariable(BP, MagmaQueue, MakeIntPinType(true));
    AddTypedVariable(BP, MagmaReady, MakeBoolPinType());
    AddTypedVariable(BP, MagmaTime, ListOf(MakeFloatPinType()));
    AddTypedVariable(BP, MagmaPoint, ListOf(VectorType()));
    GraphBuilder F(BP, TEXT("DOR_ShardProcessRay"), Master);
    F.VoidResult = true;
    auto* Hit = F.Input(TEXT("Hit"), MakeStructPinType(TBaseStructure<FHitResult>::Get()));
    CheckOwner(F);
    F.QuietRequire(F.Get(MagmaReady));
    auto* Weapon = Native(TEXT("HeavyParticleCannon"));
    F.QuietRequire(F.Field(F.Get(WeaponVar), Weapon, TEXT("BulkyBeam")));
    auto* Split = F.Call(UGameplayStatics::StaticClass(), TEXT("BreakHitResult"));
    Connect(Hit, FindPin(Split, TEXT("Hit")));
    // The multicast omits the terrain actor. Verify collidable CSG at
    // the reported surface on both feeds. Never use the shooter's aim.
    auto* Actor = FindPin(Split, TEXT("HitActor"));
    F.QuietRequire(F.Not(F.IsValid(F.Cast(Actor, APawn::StaticClass()))));
    auto* Point = FindPin(Split, TEXT("ImpactPoint"));
    auto* Normal = FindPin(Split, TEXT("ImpactNormal"));
    auto* Step = Scale(F, Normal, F.Float(8.f));
    FindWorld(F);
    auto* Face = TerrainHit(F, Plus(F, Point, Step), Minus(F, Point, Step));
    F.QuietRequire(Above(F, F.Math(TEXT("Dot_VectorVector"), FindPin(Face, TEXT("Normal")), Normal), 0.f));
    auto* Spawner = F.Field(F.Get(WeaponVar), Weapon, TEXT("StickyFlamesSpawner"));
    F.QuietRequire(F.IsValid(Spawner));
    // The native gate stores both its timestamp and its position on the
    // spawner. Use accepted terrain order, since misses have no callback.
    auto* Slot = F.Cache(TEXT("Channel"), F.Get(MagmaCursor));
    F.QuietRequire(F.Greater(F.Int(8), Slot));
    Inc(F, MagmaCursor);
    auto* Class = Native(TEXT("StickyFlameSpawner"));
    const TCHAR* Time = TEXT("StickyFlameLastTime");
    const TCHAR* Position = TEXT("StickyFlameLastLocation");
    auto* SharedTime = F.Cache(TEXT("SharedTime"), F.Field(Spawner, Class, Time));
    auto* SharedPoint = F.Cache(TEXT("SharedPosition"), F.Field(Spawner, Class, Position));
    auto* New = F.Branch(F.Eq(F.Count(F.Get(MagmaTime)), F.Int(0)));
    for (int i = 0; i < 8; ++i)
    {
        F.Append(F.Get(MagmaTime), SharedTime);
        F.Append(F.Get(MagmaPoint), SharedPoint);
    }
    F.Merge(New->GetElsePin());
    F.Put(Spawner, Class, Time, F.At(F.Get(MagmaTime), Slot));
    F.Put(Spawner, Class, Position, F.At(F.Get(MagmaPoint), Slot));
    auto* Spawn = F.Call(Class, TEXT("TrySpawnStickyFlame"));
    Connect(Spawner, FindPin(Spawn, UEdGraphSchema_K2::PN_Self));
    Connect(Point, FindPin(Spawn, TEXT("Location")));
    Connect(Normal, FindPin(Spawn, TEXT("Normal")));
    WriteIndex(F, MagmaTime, Slot, F.Field(Spawner, Class, Time));
    WriteIndex(F, MagmaPoint, Slot, F.Field(Spawner, Class, Position));
    F.Put(Spawner, Class, Time, SharedTime);
    F.Put(Spawner, Class, Position, SharedPoint);
    F.QuietRequire(Spawn->GetReturnValuePin());
    Finish(F);
}

void AddFeed(UBlueprint* BP, UClass* Master, bool bMagma, bool bSupport)
{
    for (auto Name : {Pending, Submitted}) AddTypedVariable(BP, Name, MakeIntPinType());
    AddTypedVariable(BP, InputHits, MakeStructPinType(TBaseStructure<FHitResult>::Get(), true));
    for (bool Remote : {false, true})
    {
        GraphBuilder F(BP, Remote ? RemoteHit : HitHandler, Master);
        F.VoidResult = true;
        auto Type = MakeStructPinType(TBaseStructure<FHitResult>::Get());
        Type.bIsConst = Type.bIsReference = true;
        auto* Hit = F.Input(TEXT("Hit"), Type);
        F.Input(TEXT("alwaysPenetrate"), MakeBoolPinType());
        F.QuietRequire(F.IsValid(F.Get(WeaponVar)));
        auto* Owner = Local(F);
        F.QuietRequire(Remote ? F.Not(Owner) : Owner);
        F.Append(F.Get(InputHits), Hit);
        Finish(F);
    }
    {
        GraphBuilder F(BP, FlushBatch, Master);
        F.VoidResult = true;
        F.QuietRequire(F.Greater(F.Get(Pending), F.Int(0)));
        auto* Batches = AddNode<UK2Node_MacroInstance>(F.G, 0, 0);
        Batches->SetMacroGraph(FindStandardMacroGraph(TEXT("ForLoop")));
        Batches->AllocateDefaultPins();
        Connect(F.Int(0), FindPin(Batches, TEXT("FirstIndex")));
        auto* LastBatch = F.Math(TEXT("Subtract_IntInt"), F.Get(Pending), F.Int(1));
        Connect(LastBatch, FindPin(Batches, TEXT("LastIndex")));
        Connect(F.Tail, FindPin(Batches, TEXT("execute")));
        F.Tail = FindPin(Batches, TEXT("LoopBody"));
        // The callback has no beam index. Keep encounter order across a
        // catch-up tick. Resolve empty final volleys too, without ever
        // synthesizing damage from a missing native free-ray result.
        auto* Batch = FindPin(Batches, TEXT("Index"));
        if (bMagma)
        {
            F.Set(MagmaCursor, F.Int(0));
            F.Set(MagmaReady, F.Greater(F.At(F.Get(MagmaQueue), F.Int(0)), F.Int(4)));
            Connect(F.Int(0), FindPin(F.Array(TEXT("Array_Remove"), F.Get(MagmaQueue)), TEXT("IndexToRemove")));
        }
        else ConsumeView(F);
        auto* Loop = F.Each(F.Get(InputHits));
        auto* Group = F.Math(TEXT("Divide_IntInt"), FindPin(Loop, TEXT("Array Index")), F.Int(8));
        F.Branch(F.Eq(Batch, F.Math(TEXT("Min"), Group, LastBatch)));
        Connect(FindPin(Loop, TEXT("Array Element")), FindPin(F.Self(TEXT("DOR_ShardProcessRay")), TEXT("Hit")));
        F.Tail = FindPin(Loop, TEXT("Completed"));
        if (!bMagma) F.Self(FinishHandler);
        F.Tail = FindPin(Batches, TEXT("Completed"));
        F.Array(TEXT("Array_Clear"), F.Get(InputHits));
        F.Set(Pending, F.Int(0));
        Finish(F);
    }
    {
        GraphBuilder F(BP, Firing, Master);
        F.VoidResult = true;
        auto Type = VectorType();
        Type.bIsConst = Type.bIsReference = true;
        F.Input(TEXT("Location"), Type);
        F.QuietRequire(F.IsValid(F.Get(WeaponVar)));
        if (bMagma) RecordSpend(F);
        else CaptureView(F);
        if (bSupport)
        {
            auto* First = F.Branch(F.Eq(F.Get(Shots), F.Int(0)));
            ApplyPrismDecal(F);
            F.Merge(First->GetElsePin());
        }
        F.Set(ActiveHold, nullptr, TEXT("true"));
        if (bSupport) Inc(F, Shots);
        auto* Owner = F.Branch(Local(F));
        Inc(F, Submitted);
        F.Done();
        F.Tail = Owner->GetElsePin();
        F.Set(Pending, F.Int(1));
        F.Self(FlushBatch);
        Finish(F);
    }
}

void ScannerDamage(GraphBuilder& F, UClass* Damage, UClass* ScanBase, Pin Scanner, bool Remove)
{
    // Multi::Server_RegisterHit dereferences +170, not the scalar Damage
    // or UseDamageComponent. Give just this scanner an inert component.
    // Keep the upgraded weapon payload for the single resolved damage pass.
    auto* Stock = F.Field(Scanner, ScanBase, TEXT("DamageComponent"));
    auto* Muted = F.Get(SilentDamage);
    auto* Host = F.Branch(Authority(F));
    if (Remove)
    {
        auto* Owns = F.Branch(F.And(F.Same(Stock, Muted), F.IsValid(F.Get(SavedDamage))));
        F.Put(Scanner, ScanBase, TEXT("DamageComponent"), F.Get(SavedDamage));
        F.Merge(Owns->GetElsePin());
        F.Set(SavedDamage, nullptr);
    }
    else
    {
        auto* Need = F.Branch(F.Not(F.IsValid(Muted)));
        F.Set(SilentDamage, DOR165Component(F, F.Get(WeaponVar), Damage));
        F.Merge(Need->GetElsePin());
        F.QuietRequire(F.And(F.IsValid(Muted), F.IsValid(Stock)));
        F.Set(SavedDamage, Stock);
        F.Put(Muted, Damage, TEXT("DamageClass"), F.Field(Stock, Damage, TEXT("DamageClass")));
        for (auto Field : {TEXT("Damage"), TEXT("RadialDamage"), TEXT("FearFactor"), TEXT("armorDamageMultiplier"), TEXT("ArmorPenetration")})
            F.Put(Muted, Damage, Field, F.Float(0.f));
        F.Put(Muted, Damage, TEXT("UseAreaOfEffect"), nullptr, TEXT("false"));
        F.Put(Scanner, ScanBase, TEXT("DamageComponent"), Muted);
    }
    F.Merge(Host->GetElsePin());
}

void AddReport(UBlueprint* BP, UClass* Master, const FString& Name)
{
    GraphBuilder F(BP, TEXT("DOR_ShardReport"), Master);
    F.VoidResult = true;
    auto* Find = F.Call(UGameplayStatics::StaticClass(), TEXT("GetActorOfClass"));
    FindPin(Find, TEXT("ActorClass"))->DefaultObject = Master;
    auto* M = F.Cache(TEXT("DiagnosticMaster"), F.Cast(Find->GetReturnValuePin(), Master));
    F.QuietRequire(F.IsValid(M));
    auto* Enabled = F.Call(Master, TEXT("DOR_DetailedDiagnosticsEnabled"));
    Connect(M, FindPin(Enabled, UEdGraphSchema_K2::PN_Self));
    F.QuietRequire(Enabled->GetReturnValuePin());
    FDORNativeProbeLine D(F, TEXT("FieldSummary"), *(TEXT("[DOR-SHARD]|component=") + Name));
    D.Add(TEXT("authority"), Authority(F));
    D.Add(TEXT("local"), Local(F));
    D.Add(TEXT("scanner"), F.Path(F.Get(ScanVar)), NAME_None);
    auto* Record = F.Call(Master, TEXT("DOR_DiagnosticRecordOnly"));
    Connect(M, FindPin(Record, UEdGraphSchema_K2::PN_Self));
    Connect(D.Line, FindPin(Record, TEXT("Message")));
    Finish(F);
}
