// Both children keep the stock Trail impact, replicated shrink/retirement and puddle path.
// The charged weapon still owns shot count, direction, spread and launch speed.
namespace DORSludgeTrail
{
constexpr const TCHAR* Folder = TEXT("AdaptedProjectiles/GooCannon");
constexpr const TCHAR* TrailPath =
    TEXT("/Game/WeaponsNTools/GooCannon/PRJ_BigGooProjectile_Trail.PRJ_BigGooProjectile_Trail_C");

UBlueprint* MakeVolley()
{
    const TCHAR* Name = TEXT("BP_DOR594_TrailVolley");
    auto* BP = CreateObjectBlueprint(FString(RuntimeRoot) / Folder / Name, Name, UActorComponent::StaticClass());
    if (!BP) return nullptr;
    AddTypedVariable(BP, TEXT("DORStrata"), MakeIntPinType(true));
    AddTypedVariable(BP, TEXT("DORVolleyTime"), MakeFloatPinType());
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
    return SaveBlueprint(BP) ? BP : nullptr;
}

UEdGraphPin* FirstDelay(FDOROrdinaryGraph& F, UClass* Volley, UClass* Goo, UEdGraphPin* Self, UEdGraphPin* Period)
{
    // Per-weapon state prevents simultaneous shots by different players from sharing strata.
    auto* Weapon = F.Cache(TEXT("Gun"), F.Cast(F.Read(AActor::StaticClass(), TEXT("GetOwner"), Self), Goo));
    F.QuietRequire(F.IsValid(Weapon));
    auto* N = F.Field(Weapon, Goo, TEXT("ChargedShotCount"));
    F.QuietRequire(F.Math(TEXT("Greater_IntInt"), N, F.Int(0)));
    auto* State = F.Cache(TEXT("Volley"), F.Component(Weapon, Volley));
    auto* Missing = F.Branch(F.Not(F.IsValid(State)));
    F.Set(F.Variable(State), DOR165Component(F, Weapon, Volley));
    F.Merge(Missing->GetElsePin());
    F.QuietRequire(F.IsValid(State));
    auto* Slots = F.Field(State, Volley, TEXT("DORStrata"));
    auto* Time = F.Now();
    // Native buckshot initializes siblings synchronously. Discard unused slots on a later shot.
    auto* Fresh = F.Branch(F.Or(F.Eq(F.Count(Slots), F.Int(0)),
        F.Math(TEXT("NotEqual_FloatFloat"), Time, F.Field(State, Volley, TEXT("DORVolleyTime")))));
    F.Put(State, Volley, TEXT("DORVolleyTime"), Time);
    auto* Resize = F.Array(TEXT("Array_Resize"), Slots);
    Connect(N, FindPin(Resize, TEXT("Size")));
    auto* Loop = F.Each(Slots);
    auto* Index = FindPin(Loop, TEXT("Array Index"));
    auto* Set = F.Array(TEXT("Array_Set"), Slots);
    Connect(Index, FindPin(Set, TEXT("Index")));
    Connect(Index, FindPin(Set, TEXT("Item")));
    F.Tail = FindPin(Loop, TEXT("Completed"));
    F.Array(TEXT("Array_Shuffle"), Slots);
    F.Merge(Fresh->GetElsePin());
    auto* Last = F.Math(TEXT("Subtract_IntInt"), F.Count(Slots), F.Int(1));
    auto* Get = F.Array(TEXT("Array_Get"), Slots);
    Connect(Last, FindPin(Get, TEXT("Index")));
    auto* Slot = F.Cache(TEXT("Stratum"), FindPin(Get, TEXT("Item")));
    F.Set(TEXT("DORPhase"), F.Math(TEXT("Percent_IntInt"), Slot, F.Int(2)));
    auto* Pop = F.Array(TEXT("Array_Remove"), Slots);
    Connect(Last, FindPin(Pop, TEXT("IndexToRemove")));
    auto* Count = F.Call(UKismetMathLibrary::StaticClass(), TEXT("Conv_IntToFloat"));
    Connect(N, FindPin(Count, TEXT("InInt")));
    auto* Width = F.Math(TEXT("Divide_FloatFloat"), Period, Count->GetReturnValuePin());
    auto* Jitter = F.Call(UKismetMathLibrary::StaticClass(), TEXT("RandomFloatInRange"));
    Connect(Width, FindPin(Jitter, TEXT("Max")));
    return F.Math(TEXT("Add_FloatFloat"), F.Math(TEXT("Multiply_IntFloat"), Slot, Width), Jitter->GetReturnValuePin());
}

UBlueprint* MakeBuckDrop(UClass* Trail, UClass* Base)
{
    auto* Field = FindFProperty<FClassProperty>(Trail, TEXT("FragmentSize"));
    auto* Parent = Field ? Cast<UClass>(Field->GetObjectPropertyValue_InContainer(Trail->GetDefaultObject())) : nullptr;
    if (!Parent || Parent->GetName() != TEXT("PRJ_GooProjectile_Fragment_GooBomoberSpecial_C") ||
        !FindFProperty<FStructProperty>(Parent, TEXT("PuddleSize"))) return nullptr;
    const TCHAR* Name = TEXT("PRJ_DOR594_TrailDrop");
    auto* BP = CreateObjectBlueprint(FString(RuntimeRoot) / Folder / Name, Name, Parent);
    if (!BP) return nullptr;
    if (auto* Graph = FindFunctionGraph(BP, TEXT("UserConstructionScript")))
        FBlueprintEditorUtils::RemoveGraph(BP, Graph, EGraphRemoveFlags::MarkTransient);
    // BaseGoo passes PuddleSize to SpawnPuddle as the entire transform scale.
    // Scale all axes together so the attached sphere grows with the decal.
    FDOROrdinaryGraph F(BP, TEXT("DOR_SizePuddle"), nullptr);
    F.VoidResult = true;
    F.Set(TEXT("PuddleSize"), F.Math(TEXT("Multiply_VectorFloat"), F.Get(TEXT("PuddleSize")), F.Float(1.35f)));
    F.Done();
    F.Compile();
    auto* Event = DORHurricaneMine::Override(BP, Base, TEXT("OnInitialized"));
    auto* Original = DORHurricaneMine::ParentCall(Event->GetGraph(), Parent, TEXT("OnInitialized"));
    auto* Size = AddSelfCall(Event->GetGraph(), TEXT("DOR_SizePuddle"), 480, 0);
    if (!Original || !Connect(Event->FindPin(UEdGraphSchema_K2::PN_Then), Original->GetExecPin()) ||
        !Connect(Original->GetThenPin(), Size->GetExecPin())) return nullptr;
    return SaveBlueprint(BP) ? BP : nullptr;
}

void MakeBuckStep(UBlueprint* BP, UClass* Trail)
{
    AddTypedVariable(BP, TEXT("DORPhase"), MakeIntPinType());
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
    FDOROrdinaryGraph F(BP, TEXT("DOR_StepBuckTrail"), nullptr);
    F.VoidResult = true;
    auto* Used = F.Get(TEXT("SpawnedFragments"));
    F.QuietRequire(F.Math(TEXT("Less_IntInt"), Used, F.Get(TEXT("FragmentCount"))));
    auto* Phase = F.Math(TEXT("Percent_IntInt"), Used, F.Int(2));
    auto* Emit = F.Branch(F.Or(F.Eq(Used, F.Int(0)), F.Eq(Phase, F.Get(TEXT("DORPhase")))));
    F.Call(Trail, TEXT("SpawnFragments"));
    F.Done();
    F.Tail = Emit->GetElsePin();
    // Retire a skipped slot exactly as the parent does, including replicated shrink.
    F.Set(TEXT("SpawnedFragments"), F.Math(TEXT("Add_IntInt"), Used, F.Int(1)));
    F.Done();
    F.Compile();
}

void MakeDisperserDrop(UBlueprint* BP, UClass* Projectile)
{
    FDOROrdinaryGraph F(BP, TEXT("DOR_DropDisperser"), nullptr);
    F.VoidResult = true;
    auto* Self = SelfPin(F.G, 0, 0);
    auto* Emitted = F.Get(TEXT("SpawnedFragments"));
    F.QuietRequire(F.Math(TEXT("Less_IntInt"), Emitted, F.Get(TEXT("FragmentCount"))));
    // Match SpawnFragments' replicated setter, which also invokes the inherited OnRep.
    F.Set(TEXT("SpawnedFragments"), F.Math(TEXT("Add_IntInt"), Emitted, F.Int(1)));
    auto* Rotation = F.Read(AActor::StaticClass(), TEXT("K2_GetActorRotation"), Self);
    auto* Split = F.Call(UKismetMathLibrary::StaticClass(), TEXT("BreakRotator"));
    Connect(Rotation, FindPin(Split, TEXT("InRot")));
    auto* Heading = F.Call(UKismetMathLibrary::StaticClass(), TEXT("MakeRotator"));
    Connect(FindPin(Split, TEXT("Yaw")), FindPin(Heading, TEXT("Yaw")));
    auto* Right = F.Call(UKismetMathLibrary::StaticClass(), TEXT("GetRightVector"));
    Connect(Heading->GetReturnValuePin(), FindPin(Right, TEXT("InRot")));
    auto* Uniform = F.Call(UKismetMathLibrary::StaticClass(), TEXT("RandomFloatInRange"));
    FindPin(Uniform, TEXT("Min"))->DefaultValue = TEXT("-80");
    FindPin(Uniform, TEXT("Max"))->DefaultValue = TEXT("80");
    auto* Offset = F.Math(TEXT("Multiply_VectorFloat"), Right->GetReturnValuePin(), Uniform->GetReturnValuePin());
    auto* Lift = F.Call(UKismetMathLibrary::StaticClass(), TEXT("MakeVector"));
    FindPin(Lift, TEXT("Z"))->DefaultValue = TEXT("10");
    auto* Location = F.Read(AActor::StaticClass(), TEXT("K2_GetActorLocation"), Self);
    auto* Origin = F.Math(TEXT("Add_VectorVector"), Location, F.Math(TEXT("Add_VectorVector"), Lift->GetReturnValuePin(), Offset));
    auto* Spawn = F.Call(Projectile, TEXT("SpawnProjectileFromSelf"));
    Connect(Self, FindPin(Spawn, UEdGraphSchema_K2::PN_Self));
    if (auto* Context = Spawn->FindPin(TEXT("WorldContextObject"))) Connect(Self, Context);
    Connect(F.Get(TEXT("FragmentSize")), FindPin(Spawn, TEXT("ProjectileClass")));
    Connect(Origin, FindPin(Spawn, TEXT("Origin")));
    Connect(Rotation, FindPin(Spawn, TEXT("velocityDirection")));
    F.Done();
    F.Compile();
}

bool Build(const TArray<TSharedPtr<FJsonObject>>& Pairs)
{
    for (const auto& Pair : Pairs)
    {
        const FString Id = Pair->GetStringField(TEXT("pairId"));
        const bool bBuck = Id == TEXT("5dd43c2715d8da9c");
        if (!bBuck && Id != TEXT("52719af9436041bb")) continue;
        if (!Pair->HasField(TEXT("templateLeafClones")) || Pair->GetIntegerField(TEXT("testIndex")) != (bBuck ? 594 : 245)) return false;
        auto* Trail = LoadObject<UClass>(nullptr, TrailPath);
        auto* Base = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.ProjectileBase"));
        auto* Projectile = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.Projectile"));
        auto* Movement = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.FSDProjectileMovementComponent"));
        auto* Goo = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.GooGun"));
        auto* Damage = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.DamageComponent"));
        if (!Trail || !Base || !Projectile || !Movement || !Goo || !Damage ||
            !Trail->FindFunctionByName(TEXT("SpawnFragments")) || !Trail->FindFunctionByName(TEXT("OnRep_SpawnedFragments"))) return false;
        const TCHAR* Name = bBuck ? TEXT("PRJ_DOR594_BuckshotTrail") : TEXT("PRJ_DOR245_DisperserTrail");
        auto* BP = CreateObjectBlueprint(FString(RuntimeRoot) / Folder / Name, Name, Trail);
        auto* Volley = bBuck ? MakeVolley() : nullptr;
        if (!BP || (bBuck && !Volley)) return false;
        if (auto* Graph = FindFunctionGraph(BP, TEXT("UserConstructionScript")))
            FBlueprintEditorUtils::RemoveGraph(BP, Graph, EGraphRemoveFlags::MarkTransient);
        auto* Drop = bBuck ? MakeBuckDrop(Trail, Base) : nullptr;
        if (bBuck && !Drop) return false;
        if (bBuck) MakeBuckStep(BP, Trail);
        else MakeDisperserDrop(BP, Projectile);
        FDOROrdinaryGraph F(BP, TEXT("DOR_StartTrail"), nullptr);
        F.VoidResult = true;
        auto* Self = SelfPin(F.G, 0, 0);
        auto* Move = F.Get(TEXT("MovementComponent"));
        // Apply after ordinary upgrades on all peers. The weapon's Buckshot count query
        // must never see the Trail multiplier. Disperser adds six only after scaling.
        auto* Scaled = F.Call(UKismetMathLibrary::StaticClass(), TEXT("FTrunc"));
        Connect(F.Math(TEXT("Multiply_IntFloat"), F.Get(TEXT("FragmentCount")), F.Float(1.5f)), FindPin(Scaled, TEXT("A")));
        auto* Budget = Scaled->GetReturnValuePin();
        F.Set(TEXT("FragmentCount"), bBuck ? Budget : F.Math(TEXT("Add_IntInt"), Budget, F.Int(6)));
        if (bBuck)
        {
            auto* SetDrop = AddVariableSet(F.G, TEXT("FragmentSize"), 480, 0);
            FindPin(SetDrop, TEXT("FragmentSize"))->DefaultObject = Drop->GeneratedClass;
            F.Run(SetDrop);
            // Buckshot's collision size and splash falloff differ from Trail's.
            auto* Sphere = F.Call(USphereComponent::StaticClass(), TEXT("SetSphereRadius"));
            Connect(F.Get(TEXT("CollisionComponent")), FindPin(Sphere, UEdGraphSchema_K2::PN_Self));
            FindPin(Sphere, TEXT("InSphereRadius"))->DefaultValue = TEXT("20");
            FindPin(Sphere, TEXT("bUpdateOverlaps"))->DefaultValue = TEXT("false");
            F.Put(F.Get(TEXT("Damage")), Damage, TEXT("DamageRadius"), F.Float(100.f));
            F.Put(F.Get(TEXT("Damage")), Damage, TEXT("MaxDamageRadius"), F.Float(50.f));
            F.Put(Move, Movement, TEXT("bShouldPenetrate"), nullptr, TEXT("true"));
        }
        F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Self));
        // Stock Trail uses 0.03 + 0.00002 * MaxSpeed. Buckshot's launch boost must
        // not lengthen the reference period (unboosted Trail is 1500 cm/s).
        auto* Speed = bBuck ? F.Float(1500.f) : F.Field(Move, Movement, TEXT("MaxSpeed"));
        auto* Stock = F.Math(TEXT("Add_FloatFloat"), F.Float(.03f), F.Math(TEXT("Multiply_FloatFloat"), Speed, F.Float(.00002f)));
        auto* Period = F.Cache(TEXT("Interval"), F.Math(TEXT("Multiply_FloatFloat"), Stock, F.Float(bBuck ? 3.f : .5f)));
        auto* Delay = bBuck ? FirstDelay(F, Volley->GeneratedClass, Goo, Self, Period) : nullptr;
        auto* Timer = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("K2_SetTimer"));
        Connect(Self, FindPin(Timer, TEXT("Object")));
        FindPin(Timer, TEXT("FunctionName"))->DefaultValue = bBuck ? TEXT("DOR_StepBuckTrail") : TEXT("DOR_DropDisperser");
        FindPin(Timer, TEXT("bLooping"))->DefaultValue = TEXT("true");
        Connect(Period, FindPin(Timer, TEXT("Time")));
        // UE4.27 adds InitialStartDelay to Time, including for a looping timer.
        if (Delay) Connect(F.Math(TEXT("Subtract_FloatFloat"), Delay, Period), FindPin(Timer, TEXT("InitialStartDelay")));
        F.Set(TEXT("SpawnTimer"), Timer->GetReturnValuePin());
        if (!bBuck) F.Self(TEXT("DOR_DropDisperser")); // Stock Trail releases the first drop immediately.
        F.Done();
        F.Compile();
        auto* Event = DORHurricaneMine::Override(BP, Base, TEXT("OnInitialized"));
        auto* Start = AddSelfCall(FBlueprintEditorUtils::FindEventGraph(BP), TEXT("DOR_StartTrail"), 240, 0);
        if (!Connect(Event->FindPin(UEdGraphSchema_K2::PN_Then), Start->GetExecPin()) || !SaveBlueprint(BP)) return false;
    }
    return true;
}
}
