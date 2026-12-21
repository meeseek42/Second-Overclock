namespace DORHurricaneMine
{
constexpr const TCHAR* NativeRoot = TEXT("/Game/WeaponsNTools/MicroMissileLauncher/");
constexpr const TCHAR* RuntimeDirectory = TEXT("AdaptedProjectiles/MicroMissileLauncher");
constexpr const TCHAR* BounceFunction =
    TEXT("BndEvt__PRJ_MicroMissile_PlasmaBurster_MovementComponent_K2Node_ComponentBoundEvent_0_OnProjectileBounceDelegate__DelegateSignature");

UClass* StockClass(const TCHAR* Name)
{
    return LoadObject<UClass>(nullptr, *(FString(NativeRoot) + Name + TEXT(".") + Name + TEXT("_C")));
}

UBlueprint* MakeProjectile(const TCHAR* Name, UClass* Parent)
{
    auto* BP = CreateObjectBlueprint(FString(RuntimeRoot) / RuntimeDirectory / Name, Name, Parent);
    if (BP)
        if (auto* Construction = FindFunctionGraph(BP, TEXT("UserConstructionScript")))
            FBlueprintEditorUtils::RemoveGraph(BP, Construction, EGraphRemoveFlags::MarkTransient);
    return BP;
}

UActorComponent* OverrideComponent(UBlueprint* BP, UClass* Parent, FName Variable)
{
    auto* Source = Cast<UBlueprintGeneratedClass>(Parent);
    auto* Class = Cast<UBlueprintGeneratedClass>(BP->GeneratedClass);
    auto* Node = Source && Source->SimpleConstructionScript
        ? Source->SimpleConstructionScript->FindSCSNode(Variable) : nullptr;
    auto* Handler = Class ? Class->GetInheritableComponentHandler(true) : nullptr;
    if (!Node || !Handler) return nullptr;
    const FComponentKey Key(Node);
    return Key.IsValid() ? Handler->CreateOverridenComponentTemplate(Key) : nullptr;
}

UK2Node_CallFunction* BreakHit(FDOROrdinaryGraph& F, UEdGraphPin* Hit)
{
    auto* Break = F.Call(UGameplayStatics::StaticClass(), TEXT("BreakHitResult"));
    Connect(Hit, FindPin(Break, TEXT("Hit")));
    return Break;
}

UEdGraphPin* GroundContact(FDOROrdinaryGraph& F, UK2Node_CallFunction* Break, UClass* ProjectileBase)
{
    // Mine Head delegates Pawn and ProjectileBase contacts to ordinary impact.
    auto* Actor = FindPin(Break, TEXT("HitActor"));
    auto* Pawn = F.Cast(Actor, APawn::StaticClass());
    auto* Projectile = F.Cast(Actor, ProjectileBase);
    return F.And(FindPin(Break, TEXT("bBlockingHit")),
        F.And(F.Not(F.IsValid(Pawn)), F.Not(F.IsValid(Projectile))));
}

bool MakeMineFunction(UBlueprint* BP, UClass* Projectile, UClass* Base, UClass* Mine, bool bTwoMines)
{
    AddTypedVariable(BP, TEXT("DORMinesPlaced"), MakeIntPinType());
    if (bTwoMines)
    {
        AddTypedVariable(BP, TEXT("DORLastMineTime"), MakeFloatPinType());
        AddTypedVariable(BP, TEXT("DORLastMinePoint"), MakeStructPinType(TBaseStructure<FVector>::Get()));
    }
    FDOROrdinaryGraph F(BP, TEXT("DOR_PlaceTerrainMine"), nullptr);
    F.VoidResult = true;
    auto* Hit = F.Input(TEXT("Contact"), MakeStructPinType(TBaseStructure<FHitResult>::Get()));
    auto* Self = SelfPin(F.G, 0, 0);
    F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Self));
    auto* Break = BreakHit(F, Hit);
    F.QuietRequire(GroundContact(F, Break, Base));
    auto* Count = F.Get(TEXT("DORMinesPlaced"));
    F.QuietRequire(F.Math(TEXT("Less_IntInt"), Count, F.Int(bTwoMines ? 2 : 1)));
    // Only Plasma needs a second physical impact.
    auto* Normal = FindPin(Break, TEXT("ImpactNormal"));
    auto* Length = F.Call(UKismetMathLibrary::StaticClass(), TEXT("VSizeSquared"));
    Connect(Normal, FindPin(Length, TEXT("A")));
    F.QuietRequire(F.Math(TEXT("Greater_FloatFloat"), Length->GetReturnValuePin(), F.Float(.9f)));
    auto* Point = FindPin(Break, TEXT("ImpactPoint"));
    UEdGraphPin* Now = nullptr;
    if (bTwoMines)
    {
        auto* Clock = F.Call(UGameplayStatics::StaticClass(), TEXT("GetTimeSeconds"));
        if (auto* Context = Clock->FindPin(TEXT("WorldContextObject"))) Connect(Self, Context);
        Now = F.Cache(TEXT("ContactTime"), Clock->GetReturnValuePin());
        auto* Subsequent = F.Branch(F.Math(TEXT("Greater_IntInt"), Count, F.Int(0)));
        auto* Delta = F.Math(TEXT("Subtract_VectorVector"), Point, F.Get(TEXT("DORLastMinePoint")));
        auto* DistanceSq = F.Call(UKismetMathLibrary::StaticClass(), TEXT("VSizeSquared"));
        Connect(Delta, FindPin(DistanceSq, TEXT("A")));
        auto* Time = F.Math(TEXT("Subtract_FloatFloat"), Now, F.Get(TEXT("DORLastMineTime")));
        F.QuietRequire(F.And(
            F.Math(TEXT("GreaterEqual_FloatFloat"), DistanceSq->GetReturnValuePin(), F.Float(22500.f)),
            F.Math(TEXT("GreaterEqual_FloatFloat"), Time, F.Float(0.25f))));
        F.Merge(Subsequent->GetElsePin());
    }
    auto* Spawn = F.Call(Projectile, TEXT("SpawnProjectileFromSelf"));
    Connect(Self, FindPin(Spawn, UEdGraphSchema_K2::PN_Self));
    if (auto* Context = Spawn->FindPin(TEXT("WorldContextObject"))) Connect(Self, Context);
    FindPin(Spawn, TEXT("ProjectileClass"))->DefaultObject = Mine;
    auto* Offset = F.Math(TEXT("Multiply_VectorFloat"), Normal, F.Float(25.f));
    Connect(bTwoMines ? F.Math(TEXT("Add_VectorVector"), Point, Offset) : Point, FindPin(Spawn, TEXT("Origin")));
    auto* Aim = F.Call(UKismetMathLibrary::StaticClass(), TEXT("MakeRotFromX"));
    Connect(F.Math(TEXT("Multiply_VectorFloat"), Normal, F.Float(-1.f)), FindPin(Aim, TEXT("X")));
    Connect(Aim->GetReturnValuePin(), FindPin(Spawn, TEXT("velocityDirection")));
    auto* LiveMine = F.Cast(Spawn->GetReturnValuePin(), bTwoMines ? Projectile : Mine);
    F.QuietRequire(F.IsValid(LiveMine));
    F.Set(TEXT("DORMinesPlaced"), F.Math(TEXT("Add_IntInt"), Count, F.Int(1)));
    if (bTwoMines)
    {
        F.Set(TEXT("DORLastMinePoint"), Point);
        F.Set(TEXT("DORLastMineTime"), Now);
    }
    else
    {
        auto* Place = F.Call(Mine, TEXT("DOR_SeatMine"));
        Connect(LiveMine, FindPin(Place, UEdGraphSchema_K2::PN_Self));
        Connect(Hit, FindPin(Place, TEXT("Contact")));
    }
    F.Done();
    F.Compile();
    return BP->Status != BS_Error;
}

UK2Node_Event* Override(UBlueprint* BP, UClass* SignatureOwner, FName Name)
{
    auto* Graph = FBlueprintEditorUtils::FindEventGraph(BP);
    auto* Event = AddNode<UK2Node_Event>(Graph, 0, 0);
    Event->EventReference.SetExternalMember(Name, SignatureOwner);
    Event->bOverrideFunction = true;
    Event->AllocateDefaultPins();
    return Event;
}

UK2Node_CallParentFunction* ParentCall(UEdGraph* Graph, UClass* Parent, FName Name)
{
    auto* Signature = Parent->FindFunctionByName(Name);
    if (!Signature || Signature->HasAnyFunctionFlags(FUNC_Final)) return nullptr;
    auto* Call = AddNode<UK2Node_CallParentFunction>(Graph, 240, 0);
    Call->SetFromFunction(Signature);
    Call->AllocateDefaultPins();
    return Call;
}

bool AddBounce(UBlueprint* BP, UClass* Plasma)
{
    if (!Plasma->FindFunctionByName(BounceFunction)) return false;
    auto* Event = Override(BP, Plasma, BounceFunction);
    auto* Graph = Event->GetGraph();
    auto* Original = ParentCall(Graph, Plasma, BounceFunction);
    auto* Place = AddSelfCall(Graph, TEXT("DOR_PlaceTerrainMine"), 480, 0);
    return Original &&
        Connect(Event->FindPin(UEdGraphSchema_K2::PN_Then), Original->GetExecPin()) &&
        Connect(Event->FindPin(TEXT("ImpactResult")), Original->FindPin(TEXT("ImpactResult"))) &&
        Connect(Event->FindPin(TEXT("ImpactVelocity")), Original->FindPin(TEXT("ImpactVelocity"))) &&
        Connect(Original->GetThenPin(), Place->GetExecPin()) &&
        Connect(Event->FindPin(TEXT("ImpactResult")), Place->FindPin(TEXT("Contact")));
}

bool AddTerminal(UBlueprint* BP, UClass* Parent, UClass* Base, UClass* Standard, bool bClusterMother)
{
    const FName ImpactName(TEXT("OnImpacted"));
    {
        FDOROrdinaryGraph F(BP, TEXT("DOR_TerrainTerminal"), nullptr);
        auto* Hit = F.Input(TEXT("Contact"), MakeStructPinType(TBaseStructure<FHitResult>::Get()));
        F.QuietRequire(GroundContact(F, BreakHit(F, Hit), Base));
        if (bClusterMother)
        {
            // Stock release clears CanCluster before its delayed spawner runs.
            // A queued split owns retirement, including a late collision callback.
            auto* Split = F.Branch(F.Not(F.Field(SelfPin(F.G, 0, 0), Parent, TEXT("CanCluster"))));
            F.Done();
            F.Tail = Split->GetElsePin();

        }
        auto* Place = F.Self(TEXT("DOR_PlaceTerrainMine"));
        Connect(Hit, Place->FindPin(TEXT("Contact")));
        // Fall through to the original event on a failed server spawn.
        auto* Authority = F.Read(AActor::StaticClass(), TEXT("HasAuthority"), SelfPin(F.G, 0, 0));
        F.QuietRequire(F.Or(F.Not(Authority), F.Greater(F.Get(TEXT("DORMinesPlaced")), F.Int(0))));
        if (bClusterMother)
        {
            F.Put(SelfPin(F.G, 0, 0), Parent, TEXT("CanCluster"), nullptr, TEXT("false"));
            F.Call(Parent, TEXT("CleanUp"));
        }
        else
        {
            auto* Impact = F.Call(Standard, TEXT("Impact"));
            Connect(Hit, Impact->FindPin(TEXT("HitResult")));
            F.Call(Standard, TEXT("KillMissile"));
        }
        F.Done();
        F.Compile();
    }
    auto* Graph = FBlueprintEditorUtils::FindEventGraph(BP);
    auto* Original = ParentCall(Graph, Parent, ImpactName);
    if (!Original) return false;
    auto* Event = Override(BP, Base, ImpactName);
    auto* Terminal = AddSelfCall(Graph, TEXT("DOR_TerrainTerminal"), 480, 0);
    auto* Routed = AddNode<UK2Node_IfThenElse>(Graph, 720, 0);
    Routed->AllocateDefaultPins();
    auto* Hit = Event->FindPin(TEXT("HitResult"));
    return Connect(Event->FindPin(UEdGraphSchema_K2::PN_Then), Terminal->GetExecPin()) &&
        Connect(Hit, Terminal->FindPin(TEXT("Contact"))) &&
        Connect(Terminal->GetThenPin(), Routed->GetExecPin()) &&
        Connect(Terminal->GetReturnValuePin(), Routed->GetConditionPin()) &&
        Connect(Routed->GetElsePin(), Original->GetExecPin()) &&
        Connect(Event->FindPin(TEXT("PredictedImpact")), Original->FindPin(TEXT("PredictedImpact"))) &&
        Connect(Hit, Original->FindPin(TEXT("HitResult")));
}

UBlueprint* MakeSeatedMine(UClass* Mine, UClass* Base, UClass* Master, bool Mini)
{
    auto* BP = MakeProjectile(Mini ? TEXT("PRJ_DOR_ClusterMiniMine") : TEXT("PRJ_DOR_ClusterFullMine"), Mine);
    if (!BP) return nullptr;
    FKismetEditorUtilities::CompileBlueprint(BP);
    {
        FDOROrdinaryGraph F(BP, TEXT("DOR_SeatMine"), Master);
        F.VoidResult = true;
        auto* Hit = F.Input(TEXT("Contact"), MakeStructPinType(TBaseStructure<FHitResult>::Get()));
        auto* Self = SelfPin(F.G, 0, 0);
        F.Call(Base, TEXT("StopMovement"));
        auto* Root = F.Cast(F.Read(AActor::StaticClass(), TEXT("K2_GetRootComponent"), Self), UPrimitiveComponent::StaticClass());
        auto* Have = F.Branch(F.IsValid(Root));
        auto* Stop = F.Call(UPrimitiveComponent::StaticClass(), TEXT("SetCollisionEnabled"));
        Connect(Root, FindPin(Stop, UEdGraphSchema_K2::PN_Self));
        FindPin(Stop, TEXT("NewType"))->DefaultValue = TEXT("NoCollision");
        F.Merge(Have->GetElsePin());
        auto* Move = F.Call(AActor::StaticClass(), TEXT("K2_SetActorLocation"));
        Connect(FindPin(BreakHit(F, Hit), TEXT("ImpactPoint")), FindPin(Move, TEXT("NewLocation")));
        auto* Enter = F.Call(Base, TEXT("OnImpacted"));
        Connect(Hit, FindPin(Enter, TEXT("HitResult")));
        FindPin(Enter, TEXT("PredictedImpact"))->DefaultValue = TEXT("false");
        F.Done();
        F.Compile();
    }
    if (!SaveBlueprint(BP)) return nullptr;
    if (!Mini) return BP;
    auto* Trigger = Cast<USphereComponent>(OverrideComponent(BP, Mine, TEXT("Trigger_Sphere")));
    auto* Defaults = BP->GeneratedClass->GetDefaultObject();
    const TPair<const TCHAR*, float> Fields[] = {
        TPair<const TCHAR*, float>(TEXT("LifeTime"), 9.f),
        TPair<const TCHAR*, float>(TEXT("MineExplosionRadiusMultiplier"), 0.9f),
        TPair<const TCHAR*, float>(TEXT("MineExplosionDamageMultiplier"), 0.9625f),
    };
    if (!Trigger || !FMath::IsNearlyEqual(Trigger->GetUnscaledSphereRadius(), 200.f)) return nullptr;
    for (const auto& Field : Fields)
    {
        auto* Property = FindFProperty<FFloatProperty>(Mine, Field.Key);
        if (!Property) return nullptr;
        Property->SetPropertyValue_InContainer(Defaults, Field.Value);
    }
    Trigger->InitSphereRadius(120.f);
    return SaveBlueprint(BP) ? BP : nullptr;
}

bool MotherDamageLeaf(const FString& Output, const TCHAR* SourceName, UClass* Mother)
{
    const FString Source = FString(NativeRoot) / TEXT("Overclocks/OCBonusesAndPenalties") / SourceName;
    auto* Template = LoadObject<UItemUpgrade>(nullptr, *(Source + TEXT(".") + SourceName));
    auto* DamageUpgrade = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.DamageUpgrade"));
    if (!Template || !DamageUpgrade || Template->GetClass() != DamageUpgrade) return false;
    auto* Amount = FindFProperty<FFloatProperty>(DamageUpgrade, TEXT("Amount"));
    auto* Percentage = FindFProperty<FBoolProperty>(DamageUpgrade, TEXT("IsPercentage"));
    auto* Required = FindFProperty<FClassProperty>(DamageUpgrade, TEXT("RequiredClass"));
    auto* Channel = FindFProperty<FProperty>(DamageUpgrade, TEXT("UpgradeType"));
    if (!Amount || !Percentage || !Required || !Channel || !Mother->IsChildOf(Required->MetaClass) ||
        Amount->GetPropertyValue_InContainer(Template) != 2.f ||
        !Percentage->GetPropertyValue_InContainer(Template)) return false;
    const FString PackageName = FPackageName::ObjectPathToPackageName(Output);
    DeleteGeneratedFile(PackageName);
    auto* Package = CreatePackage(*PackageName);
    auto* Leaf = NewObject<UItemUpgrade>(Package, DamageUpgrade,
        *FPackageName::GetShortName(PackageName), RF_Public | RF_Standalone);
    Amount->SetPropertyValue_InContainer(Leaf, 2.f);
    Percentage->SetPropertyValue_InContainer(Leaf, true);
    Required->SetObjectPropertyValue_InContainer(Leaf, Mother);
    Channel->CopyCompleteValue_InContainer(Leaf, Template);
    FAssetRegistryModule::AssetCreated(Leaf);
    return SaveAsset(Package, Leaf);
}

bool Build(const TArray<TSharedPtr<FJsonObject>>& Pairs, UClass* Master)
{
    for (const auto& Pair : Pairs)
    {
        const TSharedPtr<FJsonObject>* Spec = nullptr;
        if (!Pair->TryGetObjectField(TEXT("hurricaneMineFusion"), Spec)) continue;
        const FString PairId = Pair->GetStringField(TEXT("pairId"));
        const bool bCluster = PairId == TEXT("5500da996ed18da2");
        if (!bCluster && PairId != TEXT("61207721031e8a31")) return false;
        auto* Base = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.ProjectileBase"));
        auto* Projectile = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.Projectile"));
        auto* Standard = StockClass(TEXT("PRJ_MicroMissile"));
        auto* Mine = StockClass(TEXT("PRJ_MicroMissile_Mine_Head"));
        auto* Parent = StockClass(bCluster ? TEXT("PRJ_MicroMissile_Cluster") : TEXT("PRJ_MicroMissile_PlasmaBurster"));
        if (!Base || !Projectile || !Standard || !Mine || !Parent) return false;
        auto* Full = bCluster ? MakeSeatedMine(Mine, Base, Master, false) : nullptr;
        if (bCluster && !Full) return false;
        auto* Mother = MakeProjectile(bCluster ? TEXT("PRJ_DOR_ClusterMineMother") : TEXT("PRJ_DOR_PlasmaMineMother"), Parent);
        if (!Mother || !MakeMineFunction(Mother, Projectile, Base, Full ? Full->GeneratedClass : Mine, !bCluster) ||
            !AddTerminal(Mother, Parent, Base, Standard, bCluster)) return false;
        if (!bCluster && !AddBounce(Mother, Parent)) return false;
        if (bCluster)
        {
            auto* Mini = MakeSeatedMine(Mine, Base, Master, true);
            auto* StockFragment = StockClass(TEXT("BP_ClusterFragment_MicroMissileLauncher"));
            auto* Fragment = StockFragment ? MakeProjectile(TEXT("PRJ_DOR_ClusterMineFragment"), StockFragment) : nullptr;
            if (!Mini || !Fragment || !MakeMineFunction(Fragment, Projectile, Base, Mini->GeneratedClass, false) ||
                !AddTerminal(Fragment, StockFragment, Base, Standard, false)) return false;
            if (!SaveBlueprint(Fragment)) return false;
            FKismetEditorUtilities::CompileBlueprint(Mother);
            auto* Spawner = OverrideComponent(Mother, Parent, TEXT("ClusterbombSpawner"));
            auto* Class = Spawner ? FindFProperty<FClassProperty>(Spawner->GetClass(), TEXT("ClusterbombClass")) : nullptr;
            auto* Count = Spawner ? FindFProperty<FIntProperty>(Spawner->GetClass(), TEXT("GrenadeFragments")) : nullptr;
            if (!Class || !Count || Count->GetPropertyValue_InContainer(Spawner) != 7 ||
                Class->GetObjectPropertyValue_InContainer(Spawner) != StockFragment ||
                !Fragment->GeneratedClass->IsChildOf(Class->MetaClass)) return false;
            // Inherited SCS template overrides can be stripped during cook.
            // Install the fragment on the actual component before stock delayed release.
            auto* Type = Spawner->GetClass();
            FDOROrdinaryGraph F(Mother, TEXT("DOR_InstallFragments"), Master);
            F.VoidResult = true;
            auto* Self = SelfPin(F.G, 0, 0);
            auto* Live = F.Cache(TEXT("LiveSpawner"), F.Component(Self, Type));
            F.QuietRequire(F.IsValid(Live));
            auto* Set = AddExternalVariableSet(F.G, TEXT("ClusterbombClass"), Type, 480, 0);
            Connect(Live, FindPin(Set, UEdGraphSchema_K2::PN_Self));
            FindPin(Set, TEXT("ClusterbombClass"))->DefaultObject = Fragment->GeneratedClass;
            F.Run(Set);
            F.Done();
            F.Compile();
            auto* Begin = Override(Mother, AActor::StaticClass(), TEXT("ReceiveBeginPlay"));
            auto* ParentBegin = ParentCall(Begin->GetGraph(), Parent, TEXT("ReceiveBeginPlay"));
            auto* Install = AddSelfCall(Begin->GetGraph(), TEXT("DOR_InstallFragments"), 480, 0);
            if (!ParentBegin || !Connect(Begin->FindPin(UEdGraphSchema_K2::PN_Then), ParentBegin->GetExecPin()) ||
                !Connect(ParentBegin->GetThenPin(), Install->GetExecPin())) return false;
        }
        if (!SaveBlueprint(Mother) ||
            !DORBuildPGLProjectileSwitch(*FPackageName::ObjectPathToPackageName((*Spec)->GetStringField(TEXT("leafObjectPath"))),
                Mother->GeneratedClass)) return false;
        if (bCluster &&
            (!MotherDamageLeaf((*Spec)->GetStringField(TEXT("radialLeafObjectPath")), TEXT("Bonus_AreaDamage_2x_MML"), Mother->GeneratedClass) ||
             !MotherDamageLeaf((*Spec)->GetStringField(TEXT("directLeafObjectPath")), TEXT("Bonus_DirectDamage_2x_MML"), Mother->GeneratedClass)))
            return false;
    }
    return true;
}
}
