namespace DORNeuroLasso
{
const TCHAR* Folder = TEXT("/Game/DualOverclockReward/AdaptedComponents/LockOnRifle/");
const FName BoundDamage(TEXT("NeuroBoundDamage"));
const FName BindHandler(TEXT("DOR_NeuroBind"));
const FName UnbindHandler(TEXT("DOR_NeuroUnbind"));
const FName HitHandler(TEXT("DOR_NeuroHit"));

UClass* BuildSlow()
{
    auto* Status = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.StatusEffect"));
    auto* StatChange = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.StatChangeStatusEffectItem"));
    auto* Affliction = LoadObject<UObject>(nullptr, TEXT("/Game/GameElements/PawnAffliction/PAF_NeuroLassoSlowed_Enemies.PAF_NeuroLassoSlowed_Enemies"));
    auto* Stat = LoadObject<UObject>(nullptr, TEXT("/Game/GameElements/PawnStats/PST_MovementSpeedPenalty.PST_MovementSpeedPenalty"));
    auto* DamageClass = LoadObject<UObject>(nullptr, TEXT("/Game/GameElements/Damage/DMG_Electric.DMG_Electric"));
    if (!Status || !StatChange || !Affliction || !Stat || !DamageClass) return nullptr;

    const FString Name = TEXT("STE_DOR303_NeuroLasso");
    auto* BP = CreateObjectBlueprint(FString(Folder) + Name, Name, Status);
    if (!BP || !BP->GeneratedClass || BP->Status == BS_Error) return nullptr;
    auto* Defaults = BP->GeneratedClass->GetDefaultObject();
    auto* AfflictionField = FindFProperty<FObjectProperty>(Status, TEXT("PawnAffliction"));
    auto* DamageClassField = FindFProperty<FObjectProperty>(Status, TEXT("DamageClass"));
    auto* CanStack = FindFProperty<FBoolProperty>(Status, TEXT("CanStack"));
    auto* MaxStack = FindFProperty<FIntProperty>(Status, TEXT("MaxStack"));
    auto* Duration = FindFProperty<FFloatProperty>(Status, TEXT("Duration"));
    auto* Refresh = FindFProperty<FBoolProperty>(Status, TEXT("RefreshDurationOnApplication"));
    auto* AfterPop = FindFProperty<FBoolProperty>(Status, TEXT("ApplyDurationAfterPop"));
    auto* RemoveOnDeath = FindFProperty<FBoolProperty>(Status, TEXT("RemoveOnDeath"));
    auto* Effects = FindFProperty<FArrayProperty>(Status, TEXT("StatusEffects"));
    auto* Effect = Effects ? CastField<FObjectProperty>(Effects->Inner) : nullptr;
    auto* StatField = FindFProperty<FObjectProperty>(StatChange, TEXT("Stat"));
    auto* Change = FindFProperty<FFloatProperty>(StatChange, TEXT("StatChange"));
    if (!AfflictionField || !DamageClassField || !CanStack || !MaxStack || !Duration ||
        !Refresh || !AfterPop || !RemoveOnDeath || !Effect || !StatField || !Change ||
        !Affliction->IsA(AfflictionField->PropertyClass) || !DamageClass->IsA(DamageClassField->PropertyClass) ||
        !Stat->IsA(StatField->PropertyClass) || !StatChange->IsChildOf(Effect->PropertyClass))
        return nullptr;

    auto* Item = NewObject<UObject>(Defaults, StatChange, TEXT("MovementSpeedPerStack"), RF_Transactional);
    StatField->SetObjectPropertyValue_InContainer(Item, Stat);
    Change->SetPropertyValue_InContainer(Item, .88f);
    AfflictionField->SetObjectPropertyValue_InContainer(Defaults, Affliction);
    DamageClassField->SetObjectPropertyValue_InContainer(Defaults, DamageClass);
    CanStack->SetPropertyValue_InContainer(Defaults, true);
    MaxStack->SetPropertyValue_InContainer(Defaults, 16);
    Duration->SetPropertyValue_InContainer(Defaults, 3.5f);
    Refresh->SetPropertyValue_InContainer(Defaults, true);
    AfterPop->SetPropertyValue_InContainer(Defaults, false);
    RemoveOnDeath->SetPropertyValue_InContainer(Defaults, true);
    FScriptArrayHelper Items(Effects, Effects->ContainerPtrToValuePtr<void>(Defaults));
    Items.Resize(1);
    Effect->SetObjectPropertyValue(Items.GetRawPtr(0), Item);
    return SaveAsset(BP->GetOutermost(), BP) ? BP->GeneratedClass : nullptr;
}

void ChangeBinding(FDOROrdinaryGraph& Graph, UClass* Damage, FMulticastDelegateProperty* Signal, bool bRemove)
{
    UK2Node_BaseMCDelegate* Node = bRemove
        ? static_cast<UK2Node_BaseMCDelegate*>(AddNode<UK2Node_RemoveDelegate>(Graph.G, 0, 0))
        : static_cast<UK2Node_BaseMCDelegate*>(AddNode<UK2Node_AddDelegate>(Graph.G, 0, 0));
    Node->SetFromProperty(Signal, false, Damage);
    Node->AllocateDefaultPins();
    auto* Callback = AddNode<UK2Node_CreateDelegate>(Graph.G, 0, 0);
    Callback->AllocateDefaultPins();
    Callback->SetFunction(HitHandler);
    Connect(SelfPin(Graph.G, 0, 0), Callback->GetObjectInPin());
    Connect(Callback->GetDelegateOutPin(), Node->GetDelegatePin());
    Connect(Graph.Get(BoundDamage), FindPin(Node, UEdGraphSchema_K2::PN_Self));
    Graph.Run(Node);
}

UClass* BuildObserver(UClass* Master, UClass* Slow)
{
    auto* Weapon = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.LockOnWeapon"));
    auto* Damage = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.DamageComponent"));
    auto* Health = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.HealthComponentBase"));
    auto* Material = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.FSDPhysicalMaterial"));
    auto* Enemy = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.EnemyComponent"));
    auto* Effects = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.StatusEffectsComponent"));
    auto* Signal = Damage ? FindFProperty<FMulticastDelegateProperty>(Damage, TEXT("OnTargetDamagedEvent")) : nullptr;
    if (!Weapon || !Damage || !Health || !Material || !Enemy || !Effects || !Signal ||
        !FindFProperty<FBoolProperty>(Weapon, TEXT("LastShotWasLockedOn")) ||
        !FindFProperty<FObjectProperty>(Weapon, TEXT("DamageComponent")) ||
        !Effects->FindFunctionByName(TEXT("TryPushActiveStatusEffect")))
        return nullptr;

    const FString Name = TEXT("BP_DOR303_NeuroLasso");
    auto* BP = CreateObjectBlueprint(FString(Folder) + Name, Name, UActorComponent::StaticClass());
    if (!BP || !AddTypedVariable(BP, BoundDamage, MakeObjectPinType(Damage))) return nullptr;
    FKismetEditorUtilities::CompileBlueprint(BP);
    if (BP->Status == BS_Error) return nullptr;

    {
        FDOROrdinaryGraph Graph(BP, HitHandler, Master);
        Graph.VoidResult = true;
        Graph.Entry->AddExtraFlags(FUNC_BlueprintAuthorityOnly);
        auto* VictimHealth = Graph.Input(TEXT("Health"), MakeObjectPinType(Health));
        Graph.Input(TEXT("amount"), MakeFloatPinType());
        Graph.Input(TEXT("Component"), MakeObjectPinType(UPrimitiveComponent::StaticClass()));
        Graph.Input(TEXT("PhysicalMaterial"), MakeObjectPinType(Material));
        auto* Live = Graph.Cache(TEXT("FiringWeapon"), Graph.Cast(Graph.Read(UActorComponent::StaticClass(),
            TEXT("GetOwner"), SelfPin(Graph.G, 0, 0)), Weapon));
        Graph.QuietRequire(Graph.IsValid(Live));
        Graph.QuietRequire(Graph.Read(AActor::StaticClass(), TEXT("HasAuthority"), Live));
        Graph.QuietRequire(Graph.Field(Live, Weapon, TEXT("LastShotWasLockedOn")));
        Graph.QuietRequire(Graph.IsValid(VictimHealth));
        Graph.QuietRequire(Graph.Not(Graph.Read(Health, TEXT("IsDead"), VictimHealth)));
        auto* Target = Graph.Cache(TEXT("Target"), Graph.Read(UActorComponent::StaticClass(), TEXT("GetOwner"), VictimHealth));
        Graph.QuietRequire(Graph.IsValid(Target));
        Graph.QuietRequire(Graph.IsValid(Graph.Component(Target, Enemy)));
        auto* Shooter = Graph.Field(Live, AItem::StaticClass(), TEXT("Character"));
        Graph.QuietRequire(Graph.IsValid(Shooter));
        auto* Apply = Graph.Call(Effects, TEXT("TryPushActiveStatusEffect"));
        FindPin(Apply, TEXT("StatusEffect"))->DefaultObject = Slow;
        Connect(Target, FindPin(Apply, TEXT("Target")));
        Connect(Shooter, FindPin(Apply, TEXT("Owner")));
        Graph.Done();
        if (!Graph.VerifyForwardCall(TEXT("TryPushActiveStatusEffect"))) return nullptr;
        Graph.Compile();
    }
    {
        FDOROrdinaryGraph Graph(BP, UnbindHandler, Master);
        Graph.VoidResult = true;
        Graph.QuietRequire(Graph.IsValid(Graph.Get(BoundDamage)));
        ChangeBinding(Graph, Damage, Signal, true);
        Graph.Set(BoundDamage, nullptr);
        Graph.Done();
        Graph.Compile();
    }
    {
        FDOROrdinaryGraph Graph(BP, BindHandler, Master);
        Graph.VoidResult = true;
        auto* Live = Graph.Cache(TEXT("OwningWeapon"), Graph.Cast(Graph.Read(UActorComponent::StaticClass(),
            TEXT("GetOwner"), SelfPin(Graph.G, 0, 0)), Weapon));
        Graph.QuietRequire(Graph.IsValid(Live));
        Graph.QuietRequire(Graph.Read(AActor::StaticClass(), TEXT("HasAuthority"), Live));
        auto* Current = Graph.Cache(TEXT("CurrentDamage"), Graph.Field(Live, Weapon, TEXT("DamageComponent")));
        Graph.QuietRequire(Graph.Not(Graph.Same(Current, Graph.Get(BoundDamage))));
        Graph.Self(UnbindHandler);
        Graph.QuietRequire(Graph.IsValid(Current));
        Graph.Set(BoundDamage, Current);
        ChangeBinding(Graph, Damage, Signal, false);
        Graph.Done();
        Graph.Compile();
    }

    auto* Events = FBlueprintEditorUtils::FindEventGraph(BP);
    for (const auto& Route : {TPair<const TCHAR*, FName>(TEXT("ReceiveBeginPlay"), BindHandler),
                            TPair<const TCHAR*, FName>(TEXT("ReceiveEndPlay"), UnbindHandler)})
    {
        auto* Event = AddNode<UK2Node_Event>(Events, 0, 0);
        Event->EventReference.SetExternalMember(Route.Key, UActorComponent::StaticClass());
        Event->bOverrideFunction = true;
        Event->AllocateDefaultPins();
        auto* Call = AddSelfCall(Events, Route.Value, 320, 0);
        Connect(FindPin(Event, UEdGraphSchema_K2::PN_Then), Call->GetExecPin());
    }
    FKismetEditorUtilities::CompileBlueprint(BP);
    if (BP->Status == BS_Error) return nullptr;
    auto* Defaults = CastChecked<UActorComponent>(BP->GeneratedClass->GetDefaultObject());
    Defaults->SetIsReplicated(false);
    Defaults->PrimaryComponentTick.bCanEverTick = false;
    Defaults->PrimaryComponentTick.bStartWithTickEnabled = false;
    return SaveBlueprint(BP) ? BP->GeneratedClass : nullptr;
}

bool Build(UClass* Master, const TArray<TSharedPtr<FJsonObject>>& Pairs)
{
    for (const auto& Row : Pairs)
    {
        const TSharedPtr<FJsonObject>* Spec = nullptr;
        if (!Row->TryGetObjectField(TEXT("neuroLassoOnHit"), Spec)) continue;
        if (Row->GetIntegerField(TEXT("testIndex")) != 303 ||
            Row->GetStringField(TEXT("pairId")) != TEXT("9148c82f03e3ff31"))
            return false;
        auto* Slow = BuildSlow();
        auto* Observer = Slow ? BuildObserver(Master, Slow) : nullptr;
        const FString Leaf = FPackageName::ObjectPathToPackageName((*Spec)->GetStringField(TEXT("leafObjectPath")));
        if (!Observer || !DORShard::AddUpgrade(Leaf, Observer)) return false;
    }
    return true;
}
}
