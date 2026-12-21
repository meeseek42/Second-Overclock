// The launcher enumerates its child projectiles, checks CanCluster and
// dispatches SpawnClusters virtually on a Cluster descendant. The only
// moving actor in this pair is a real Plasma Burster. The relay never fires,
// collides, takes an ammo slot or receives a second split request.
namespace DORPlasmaCluster
{
using Graph = FDOROrdinaryGraph;
using DORShard::Native;
using DORShard::Finish;
using DORHurricaneMine::Override;
using DORHurricaneMine::ParentCall;
using DORHurricaneMine::MakeProjectile;
using DORHurricaneMine::StockClass;
const FName MotherRef(TEXT("DOR_Plasma"));
const FName RelayRef(TEXT("DOR_ClusterRelay"));
const FName Spent(TEXT("DOR_SplitClaimed"));
const FName Split(TEXT("SpawnClusters"));
const FName Init(TEXT("OnInitialized"));
const FName Impact(TEXT("OnImpacted"));
const FName Arm(TEXT("DOR_ArmCluster"));
const FName Cancel(TEXT("DOR_CancelCluster"));
const FName Ready(TEXT("DOR_ClaimCluster"));
const FName Silent(TEXT("DOR_DisableFlight"));
const FName Indicator(TEXT("DOR_ClusterIndicator"));
const FName Aim(TEXT("DOR_ClusterAim"));
const FName StopAim(TEXT("DOR_StopClusterAim"));
const FName Notify(TEXT("DOR_AllClusterSeparation"));

UEdGraphPin* PresentationAsset(Graph& F, const TCHAR* Asset, UClass* Type)
{
    auto* Path = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("MakeSoftObjectPath"));
    FindPin(Path, TEXT("PathString"))->DefaultValue =
        FString(DORHurricaneMine::NativeRoot) + Asset + TEXT(".") + FPaths::GetCleanFilename(Asset);
    auto* Ref = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("Conv_SoftObjPathToSoftObjRef"));
    Connect(Path->GetReturnValuePin(), FindPin(Ref, TEXT("SoftObjectPath")));
    auto* Load = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("LoadAsset_Blocking"));
    Connect(Ref->GetReturnValuePin(), FindPin(Load, TEXT("Asset")));
    return F.Cast(Load->GetReturnValuePin(), Type);
}

bool BuildIndicator(UBlueprint* BP, UClass* Projectile);

// A shared signature on the real Plasma mother avoids a hard class cycle
// with its non-replicating relay. Only the parent Cluster releases children.
UClass* CueParent(UClass* Plasma, UClass* Projectile)
{
    auto* BP = MakeProjectile(TEXT("PRJ_DOR_PlasmaCue"), Plasma);
    auto* Library = LoadObject<UClass>(nullptr, TEXT("/Script/Niagara.NiagaraFunctionLibrary"));
    if (!BP || !Library || !DORShard::SystemClass() || !BP->SimpleConstructionScript ||
        !BuildIndicator(BP, Projectile)) return nullptr;
    const FName Show(TEXT("DOR_RemoteClusterSeparation"));
    auto Rotation = MakeStructPinType(TBaseStructure<FRotator>::Get());
    {
        Graph F(BP, Show, nullptr);
        F.VoidResult = true;
        auto* Location = F.Input(TEXT("Origin"), DORShard::VectorType());
        auto* Facing = F.Input(TEXT("Facing"), Rotation);
        F.Self(StopAim);
        // The original Cluster graph already plays the server copy.
        F.QuietRequire(F.Not(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), SelfPin(F.G, 0, 0))));
        auto* NS = PresentationAsset(F, TEXT("Particles/NS_MicroMissile_ClusterSeparation"), DORShard::SystemClass());
        F.QuietRequire(F.IsValid(NS));
        auto* FX = F.Call(Library, TEXT("SpawnSystemAtLocation"));
        Connect(NS, FindPin(FX, TEXT("SystemTemplate")));
        Connect(Location, FindPin(FX, TEXT("Location")));
        Connect(Facing, FindPin(FX, TEXT("Rotation")));
        FindPin(FX, TEXT("bAutoDestroy"))->DefaultValue = TEXT("true");
        FindPin(FX, TEXT("bAutoActivate"))->DefaultValue = TEXT("true");
        Finish(F);
    }
    auto* G = FBlueprintEditorUtils::FindEventGraph(BP);
    auto* Event = AddCustomEvent(G, Notify, FUNC_Net | FUNC_NetReliable | FUNC_NetMulticast | FUNC_BlueprintCallable, 0, 0);
    Event->CreateUserDefinedPin(TEXT("Origin"), DORShard::VectorType(), EGPD_Output);
    Event->CreateUserDefinedPin(TEXT("Facing"), Rotation, EGPD_Output);
    Event->ReconstructNode();
    auto* Call = AddSelfCall(G, Show, 300, 0);
    if (!Connect(FindPin(Event, UEdGraphSchema_K2::PN_Then), Call->GetExecPin()) ||
        !Connect(FindPin(Event, TEXT("Origin")), FindPin(Call, TEXT("Origin"))) ||
        !Connect(FindPin(Event, TEXT("Facing")), FindPin(Call, TEXT("Facing"))) || !SaveBlueprint(BP)) return nullptr;
    auto* RPC = BP->GeneratedClass->FindFunctionByName(Notify);
    return RPC && RPC->HasAllFunctionFlags(FUNC_Net | FUNC_NetMulticast | FUNC_NetReliable) ? BP->GeneratedClass : nullptr;
}

bool BuildIndicator(UBlueprint* BP, UClass* Projectile)
{
    auto* Node = BP->SimpleConstructionScript->CreateNode(UStaticMeshComponent::StaticClass(), Indicator);
    auto* Mesh = Node ? Cast<UStaticMeshComponent>(Node->ComponentTemplate) : nullptr;
    if (!Mesh) return false;
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetGenerateOverlapEvents(false);
    Mesh->SetAbsolute(false, true, false);
    Mesh->SetRelativeScale3D(FVector(6.f));
    Mesh->SetVisibility(false);
    Mesh->SetCastShadow(false);
    BP->SimpleConstructionScript->AddNode(Node);
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
    {
        Graph F(BP, StopAim, nullptr);
        F.VoidResult = true;
        auto* Stop = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("K2_ClearTimer"));
        Connect(SelfPin(F.G, 0, 0), FindPin(Stop, TEXT("Object")));
        FindPin(Stop, TEXT("FunctionName"))->DefaultValue = Aim.ToString();
        F.QuietRequire(F.IsValid(F.Get(Indicator)));
        auto* Hide = F.Call(USceneComponent::StaticClass(), TEXT("SetVisibility"));
        Connect(F.Get(Indicator), FindPin(Hide, UEdGraphSchema_K2::PN_Self));
        FindPin(Hide, TEXT("bNewVisibility"))->DefaultValue = TEXT("false");
        Finish(F);
    }
    {
        Graph F(BP, Aim, nullptr);
        F.VoidResult = true;
        auto* Self = SelfPin(F.G, 0, 0);
        auto* Movement = F.Field(Self, Projectile, TEXT("MovementComponent"));
        F.QuietRequire(F.IsValid(Movement));
        auto* Speed = F.Read(UMovementComponent::StaticClass(), TEXT("GetMaxSpeed"), Movement);
        auto* Forward = F.Read(AActor::StaticClass(), TEXT("GetActorForwardVector"), Self);
        auto* Inherit = DORShard::Scale(F, F.Field(Movement, UMovementComponent::StaticClass(), TEXT("Velocity")), F.Float(.0014f));
        auto* Direction = DORShard::Number(F, TEXT("Normal"), DORShard::Plus(F, Forward, Inherit));
        // CalculateClusterTrajectory uses eleven 0.1 s semi-implicit steps.
        // The analytic predictor needs half a step of gravity in initial Z.
        auto* Correction = F.Call(UKismetMathLibrary::StaticClass(), TEXT("MakeVector"));
        FindPin(Correction, TEXT("Z"))->DefaultValue = TEXT("-98");
        auto* Trace = F.Call(UGameplayStatics::StaticClass(), TEXT("Blueprint_PredictProjectilePath_ByTraceChannel"));
        Connect(DORShard::Location(F, Self), FindPin(Trace, TEXT("StartPos")));
        Connect(DORShard::Plus(F, DORShard::Scale(F, Direction, Speed), Correction->GetReturnValuePin()), FindPin(Trace, TEXT("LaunchVelocity")));
        FindPin(Trace, TEXT("TraceChannel"))->DefaultValue = TEXT("ECC_Visibility");
        FindPin(Trace, TEXT("bTracePath"))->DefaultValue = TEXT("true");
        FindPin(Trace, TEXT("DrawDebugType"))->DefaultValue = TEXT("None");
        FindPin(Trace, TEXT("SimFrequency"))->DefaultValue = TEXT("10");
        FindPin(Trace, TEXT("MaxSimTime"))->DefaultValue = TEXT("1.1");
        FindPin(Trace, TEXT("OverrideGravityZ"))->DefaultValue = TEXT("-1960");
        auto* Visibility = F.Call(USceneComponent::StaticClass(), TEXT("SetVisibility"));
        Connect(F.Get(Indicator), FindPin(Visibility, UEdGraphSchema_K2::PN_Self));
        Connect(Trace->GetReturnValuePin(), FindPin(Visibility, TEXT("bNewVisibility")));
        F.QuietRequire(Trace->GetReturnValuePin());
        auto* Hit = DORHurricaneMine::BreakHit(F, FindPin(Trace, TEXT("OutHit")));
        auto* Move = F.Call(USceneComponent::StaticClass(), TEXT("K2_SetWorldLocation"));
        Connect(F.Get(Indicator), FindPin(Move, UEdGraphSchema_K2::PN_Self));
        Connect(FindPin(Hit, TEXT("ImpactPoint")), FindPin(Move, TEXT("NewLocation")));
        Finish(F);
    }
    Graph F(BP, TEXT("DOR_StartClusterAim"), nullptr);
    F.VoidResult = true;
    auto* Self = SelfPin(F.G, 0, 0);
    auto* Shooter = F.Read(AActor::StaticClass(), TEXT("GetInstigator"), Self);
    F.QuietRequire(F.IsValid(Shooter));
    F.QuietRequire(F.Read(APawn::StaticClass(), TEXT("IsLocallyControlled"), Shooter));
    auto* Shape = PresentationAsset(F, TEXT("SM_MicroMissile_RangeIndicator"), UStaticMesh::StaticClass());
    auto* Material = PresentationAsset(F, TEXT("M_RangeIndicator_ClusterMissiles"), UMaterialInterface::StaticClass());
    F.QuietRequire(F.And(F.IsValid(Shape), F.IsValid(Material)));
    auto* SetMesh = F.Call(UStaticMeshComponent::StaticClass(), TEXT("SetStaticMesh"));
    Connect(F.Get(Indicator), FindPin(SetMesh, UEdGraphSchema_K2::PN_Self));
    Connect(Shape, FindPin(SetMesh, TEXT("NewMesh")));
    auto* SetMat = F.Call(UPrimitiveComponent::StaticClass(), TEXT("SetMaterial"));
    Connect(F.Get(Indicator), FindPin(SetMat, UEdGraphSchema_K2::PN_Self));
    Connect(Material, FindPin(SetMat, TEXT("Material")));
    auto* Timer = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("K2_SetTimer"));
    Connect(Self, FindPin(Timer, TEXT("Object")));
    FindPin(Timer, TEXT("FunctionName"))->DefaultValue = Aim.ToString();
    FindPin(Timer, TEXT("Time"))->DefaultValue = TEXT("0.02");
    FindPin(Timer, TEXT("bLooping"))->DefaultValue = TEXT("true");
    Finish(F);
    return BP->Status != BS_Error;
}

void Disable(Graph& F, UEdGraphPin* Target, UClass* Projectile)
{
    auto* Collision = F.Call(AActor::StaticClass(), TEXT("SetActorEnableCollision"));
    Connect(Target, FindPin(Collision, UEdGraphSchema_K2::PN_Self));
    FindPin(Collision, TEXT("bNewActorEnableCollision"))->DefaultValue = TEXT("false");
    auto* Hide = F.Call(AActor::StaticClass(), TEXT("SetActorHiddenInGame"));
    Connect(Target, FindPin(Hide, UEdGraphSchema_K2::PN_Self));
    FindPin(Hide, TEXT("bNewHidden"))->DefaultValue = TEXT("true");
    auto* Motion = F.Field(Target, Projectile, TEXT("MovementComponent"));
    auto* Deactivate = F.Call(UActorComponent::StaticClass(), TEXT("Deactivate"));
    Connect(Motion, FindPin(Deactivate, UEdGraphSchema_K2::PN_Self));
}

UBlueprint* MakeRelay(UClass* Cluster, UClass* Plasma, UClass* Standard, UClass* Projectile, UClass* Base, UClass* Cue)
{
    auto* BP = MakeProjectile(TEXT("PRJ_DOR_ClusterRelay"), Cluster);
    if (!BP || !AddTypedVariable(BP, MotherRef, MakeObjectPinType(Cue)) ||
        !AddTypedVariable(BP, Spent, MakeBoolPinType())) return nullptr;
    {
        Graph F(BP, Silent, nullptr);
        F.VoidResult = true;
        auto* Self = SelfPin(F.G, 0, 0);
        Disable(F, Self, Projectile);
        F.Put(Self, Cluster, TEXT("CanCluster"), nullptr, TEXT("false"));
        Finish(F);
    }
    // No Cluster initialization, homing, indicator timer or impact damage
    // on this auxiliary actor. Its inherited physical spawner stays intact.
    if (!DOR578Event(BP, Base, Init, Silent) || !DOR578Event(BP, Base, Impact, Silent)) return nullptr;
    {
        Graph F(BP, Ready, nullptr);
        auto* Delay = F.Input(TEXT("ReleaseDelay"), MakeFloatPinType());
        auto* Self = SelfPin(F.G, 0, 0);
        auto* Actor = AActor::StaticClass();
        F.QuietRequire(F.Read(Actor, TEXT("HasAuthority"), Self));
        F.QuietRequire(F.Not(F.Get(Spent)));
        F.QuietRequire(F.Field(Self, Cluster, TEXT("CanCluster")));
        auto* Mother = F.Get(MotherRef);
        F.QuietRequire(F.IsValid(Mother));
        F.QuietRequire(F.Field(Mother, Standard, TEXT("IsAlive")));
        F.QuietRequire(F.Not(F.Field(Mother, Base, TEXT("Exploded"))));
        F.QuietRequire(F.Greater(F.Field(Mother, Plasma, TEXT("MaxPawnImpacts")), F.Int(0)));
        F.QuietRequire(F.Math(TEXT("Less_FloatFloat"), F.Read(Base, TEXT("GetGameTimeSinceActivation"), Mother),
            F.Field(Mother, Standard, TEXT("MaxLifetime"))));
        F.Set(Spent, nullptr, TEXT("true"));
        F.Put(Self, Cluster, TEXT("CanCluster"), nullptr, TEXT("false"));
        // ReleaseCluster reads its owner's forward vector and current
        // MovementComponent.Velocity. Freeze both at the accepted input.
        auto* Move = F.Call(Actor, TEXT("K2_SetActorLocationAndRotation"));
        Connect(Self, FindPin(Move, UEdGraphSchema_K2::PN_Self));
        Connect(DORShard::Location(F, Mother), FindPin(Move, TEXT("NewLocation")));
        Connect(F.Read(Actor, TEXT("K2_GetActorRotation"), Mother), FindPin(Move, TEXT("NewRotation")));
        FindPin(Move, TEXT("bTeleport"))->DefaultValue = TEXT("true");
        auto* Motion = UMovementComponent::StaticClass();
        F.Put(F.Field(Self, Projectile, TEXT("MovementComponent")), Motion, TEXT("Velocity"),
            F.Field(F.Field(Mother, Projectile, TEXT("MovementComponent")), Motion, TEXT("Velocity")));
        Disable(F, Mother, Projectile);
        // WPN recalculates GetActiveProjectiles for each loop index.
        // Keep the array stable until this synchronous iteration ends.
        auto* Retire = F.Call(Actor, TEXT("SetLifeSpan"));
        Connect(Mother, FindPin(Retire, UEdGraphSchema_K2::PN_Self));
        Connect(DORShard::Add(F, Delay, F.Float(.1f)), FindPin(Retire, TEXT("InLifespan")));
        Finish(F);
    }
    // Stock SpawnClusters invokes CleanUp virtually immediately after its
    // delayed ReleaseCluster. Send the frozen relay transform at that point.
    {
        Graph F(BP, TEXT("DOR_SendClusterFX"), nullptr);
        F.VoidResult = true;
        auto* Self = SelfPin(F.G, 0, 0);
        F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Self));
        F.QuietRequire(F.And(F.Get(Spent), F.IsValid(F.Get(MotherRef))));
        auto* Send = F.Call(Cue, Notify);
        Connect(F.Get(MotherRef), FindPin(Send, UEdGraphSchema_K2::PN_Self));
        Connect(DORShard::Location(F, Self), FindPin(Send, TEXT("Origin")));
        Connect(F.Read(AActor::StaticClass(), TEXT("K2_GetActorRotation"), Self), FindPin(Send, TEXT("Facing")));
        F.Set(MotherRef, nullptr);
        Finish(F);
    }
    auto* Cleanup = Override(BP, Cluster, TEXT("CleanUp"));
    auto* SendFX = AddSelfCall(Cleanup->GetGraph(), TEXT("DOR_SendClusterFX"), 300, 0);
    auto* Close = ParentCall(Cleanup->GetGraph(), Cluster, TEXT("CleanUp"));
    if (!Close || !Connect(FindPin(Cleanup, UEdGraphSchema_K2::PN_Then), SendFX->GetExecPin()) ||
        !Connect(SendFX->GetThenPin(), Close->GetExecPin())) return nullptr;
    auto* Event = Override(BP, Cluster, Split);
    auto* G = Event->GetGraph();
    auto* Claim = AddSelfCall(G, Ready, 240, 0);
    auto* Branch = AddNode<UK2Node_IfThenElse>(G, 480, 0);
    Branch->AllocateDefaultPins();
    auto* Original = ParentCall(G, Cluster, Split);
    if (!Original || !Connect(FindPin(Event, UEdGraphSchema_K2::PN_Then), Claim->GetExecPin()) ||
        !Connect(FindPin(Event, TEXT("ClusterDelay")), FindPin(Claim, TEXT("ReleaseDelay"))) ||
        !Connect(Claim->GetThenPin(), Branch->GetExecPin()) ||
        !Connect(Claim->GetReturnValuePin(), Branch->GetConditionPin()) ||
        !Connect(Branch->GetThenPin(), Original->GetExecPin()) ||
        !Connect(FindPin(Event, TEXT("InVector")), FindPin(Original, TEXT("InVector"))) ||
        !Connect(FindPin(Event, TEXT("ClusterDelay")), FindPin(Original, TEXT("ClusterDelay")))) return nullptr;
    FKismetEditorUtilities::CompileBlueprint(BP);
    if (BP->Status == BS_Error) return nullptr;
    auto* Defaults = CastChecked<AActor>(BP->GeneratedClass->GetDefaultObject());
    Defaults->SetReplicates(false);
    Defaults->SetActorEnableCollision(false);
    Defaults->SetActorHiddenInGame(true);
    return SaveAsset(BP->GetOutermost(), BP) ? BP : nullptr;
}

UBlueprint* MakeMother(UClass* Plasma, UClass* Relay, UClass* Cluster, UClass* Projectile, UClass* Base, UClass* Cue)
{
    auto* BP = MakeProjectile(TEXT("PRJ_DOR_PlasmaCluster"), Cue);
    if (!BP || !AddTypedVariable(BP, RelayRef, MakeObjectPinType(Relay))) return nullptr;
    {
        Graph F(BP, Arm, nullptr);
        F.VoidResult = true;
        F.Self(TEXT("DOR_StartClusterAim"));
        auto* Self = SelfPin(F.G, 0, 0);
        F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Self));
        F.QuietRequire(F.Not(F.IsValid(F.Get(RelayRef))));
        auto* Spawn = F.Call(Projectile, TEXT("SpawnProjectileFromSelf"));
        Connect(Self, FindPin(Spawn, UEdGraphSchema_K2::PN_Self));
        if (auto* Context = Spawn->FindPin(TEXT("WorldContextObject"))) Connect(Self, Context);
        FindPin(Spawn, TEXT("ProjectileClass"))->DefaultObject = Relay;
        Connect(DORShard::Location(F, Self), FindPin(Spawn, TEXT("Origin")));
        Connect(F.Read(AActor::StaticClass(), TEXT("K2_GetActorRotation"), Self), FindPin(Spawn, TEXT("velocityDirection")));
        F.Set(RelayRef, F.Cast(Spawn->GetReturnValuePin(), Relay));
        F.QuietRequire(F.IsValid(F.Get(RelayRef)));
        F.Put(F.Get(RelayRef), Relay, MotherRef, Self);
        F.Put(F.Get(RelayRef), Cluster, TEXT("CanCluster"), nullptr, TEXT("true"));
        Finish(F);
    }
    {
        Graph F(BP, Cancel, nullptr);
        F.Self(StopAim);
        auto* Proxy = F.Get(RelayRef);
        auto* Present = F.Branch(F.IsValid(Proxy));
        // The consumed relay owns the delayed release, even after its
        // mother has ended play. Never permit an extra late impact.
        F.QuietRequire(F.Not(F.Field(Proxy, Relay, Spent)));
        F.Put(Proxy, Cluster, TEXT("CanCluster"), nullptr, TEXT("false"));
        auto* Destroy = F.Call(AActor::StaticClass(), TEXT("K2_DestroyActor"));
        Connect(Proxy, FindPin(Destroy, UEdGraphSchema_K2::PN_Self));
        F.Set(RelayRef, nullptr);
        F.Merge(Present->GetElsePin());
        Finish(F);
    }
    auto* G = FBlueprintEditorUtils::FindEventGraph(BP);
    auto* Start = Override(BP, Base, Init);
    auto* Original = ParentCall(G, Plasma, Init);
    auto* End = Override(BP, Base, Impact);
    auto* Terminal = ParentCall(G, Plasma, Impact);
    auto* Stop = AddSelfCall(G, Cancel, 240, 0);
    auto* Branch = AddNode<UK2Node_IfThenElse>(G, 480, 0);
    Branch->AllocateDefaultPins();
    if (!Original || !Terminal ||
        !Connect(FindPin(Start, UEdGraphSchema_K2::PN_Then), Original->GetExecPin()) ||
        !Connect(Original->GetThenPin(), AddSelfCall(G, Arm, 500, 0)->GetExecPin()) ||
        !Connect(FindPin(End, UEdGraphSchema_K2::PN_Then), Stop->GetExecPin()) ||
        !Connect(Stop->GetThenPin(), Branch->GetExecPin()) ||
        !Connect(Stop->GetReturnValuePin(), Branch->GetConditionPin()) ||
        !Connect(Branch->GetThenPin(), Terminal->GetExecPin()) ||
        !Connect(FindPin(End, TEXT("PredictedImpact")), FindPin(Terminal, TEXT("PredictedImpact"))) ||
        !Connect(FindPin(End, TEXT("HitResult")), FindPin(Terminal, TEXT("HitResult"))) ||
        !DOR578Event(BP, AActor::StaticClass(), TEXT("ReceiveEndPlay"), Cancel)) return nullptr;
    return SaveBlueprint(BP) ? BP : nullptr;
}

// Keep the stock Cluster leaves active for the stock children. Scope
// Plasma's five projectile adjustments to this pair's flying mother.
bool MotherLeaf(const TSharedPtr<FJsonObject>& Spec, UClass* Mother, UClass* Standard)
{
    auto* Source = LoadObject<UItemUpgrade>(nullptr, *Spec->GetStringField(TEXT("sourceObjectPath")));
    if (!Source) return false;
    auto* Type = Source->GetClass();
    const bool bDamage = Type == Native(TEXT("DamageUpgrade"));
    if (!bDamage && Type != Native(TEXT("ProjectileUpgrade"))) return false;
    auto* Filter = FindFProperty<FClassProperty>(Type, bDamage ? TEXT("RequiredClass") : TEXT("ProjectileClass"));
    auto* Amount = FindFProperty<FFloatProperty>(Type, TEXT("Amount"));
    auto* Scale = FindFProperty<FBoolProperty>(Type, TEXT("IsPercentage"));
    auto* Channel = FindFProperty<FProperty>(Type, TEXT("UpgradeType"));
    if (!Filter || !Amount || !Scale || !Channel || Filter->GetObjectPropertyValue_InContainer(Source) != Standard ||
        !Mother->IsChildOf(Filter->MetaClass) || !Scale->GetPropertyValue_InContainer(Source) ||
        Amount->GetPropertyValue_InContainer(Source) != static_cast<float>(Spec->GetNumberField(TEXT("amount")))) return false;
    const auto Path = FPackageName::ObjectPathToPackageName(Spec->GetStringField(TEXT("leafObjectPath")));
    DeleteGeneratedFile(Path);
    auto* Package = CreatePackage(*Path);
    auto* Leaf = NewObject<UItemUpgrade>(Package, Type, *FPackageName::GetShortName(Path), RF_Public | RF_Standalone);
    Filter->SetObjectPropertyValue_InContainer(Leaf, Mother);
    Amount->CopyCompleteValue_InContainer(Leaf, Source);
    Scale->SetPropertyValue_InContainer(Leaf, true);
    Channel->CopyCompleteValue_InContainer(Leaf, Source);
    FAssetRegistryModule::AssetCreated(Leaf);
    return SaveAsset(Package, Leaf);
}

bool Build(const TArray<TSharedPtr<FJsonObject>>& Rows)
{
    for (const auto& Row : Rows)
    {
        const TSharedPtr<FJsonObject>* Spec = nullptr;
        if (!Row->TryGetObjectField(TEXT("plasmaClusterFusion"), Spec)) continue;
        if (Row->GetStringField(TEXT("pairId")) != TEXT("bcb0ac9904f94af0")) return false;
        auto* Base = Native(TEXT("ProjectileBase"));
        auto* Projectile = Native(TEXT("Projectile"));
        auto* Standard = StockClass(TEXT("PRJ_MicroMissile"));
        auto* Plasma = StockClass(TEXT("PRJ_MicroMissile_PlasmaBurster"));
        auto* Cluster = StockClass(TEXT("PRJ_MicroMissile_Cluster"));
        if (!Base || !Projectile || !Standard || !Plasma || !Cluster) return false;
        auto* Count = FindFProperty<FIntProperty>(Plasma, TEXT("MaxPawnImpacts"));
        auto* Life = FindFProperty<FFloatProperty>(Plasma, TEXT("MaxLifetime"));
        if (!Count || !Life || Count->GetPropertyValue_InContainer(Plasma->GetDefaultObject()) != 7 ||
            Life->GetPropertyValue_InContainer(Plasma->GetDefaultObject()) != 20.f) return false;
        auto* Cue = CueParent(Plasma, Projectile);
        auto* Relay = Cue ? MakeRelay(Cluster, Plasma, Standard, Projectile, Base, Cue) : nullptr;
        auto* Mother = Relay ? MakeMother(Plasma, Relay->GeneratedClass, Cluster, Projectile, Base, Cue) : nullptr;
        if (!Mother) return false;
        for (const auto& Leaf : (*Spec)->GetArrayField(TEXT("plasmaLeaves")))
            if (!MotherLeaf(Leaf->AsObject(), Mother->GeneratedClass, Standard)) return false;
        if (!DORBuildPGLProjectileSwitch(*FPackageName::ObjectPathToPackageName((*Spec)->GetStringField(TEXT("leafObjectPath"))),
            Mother->GeneratedClass)) return false;
    }
    return true;
}
}
