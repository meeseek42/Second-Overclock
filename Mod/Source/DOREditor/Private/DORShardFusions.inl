namespace DORShard
{
const TCHAR* AliasPath = TEXT("/Game/DORShardCompileOnly/BP_DOR_ReflectionSignals");
const FName HealSignal(TEXT("OnPlayerHealHit"));
const FName HealHandler(TEXT("DOR_ShardHealHit"));
const FName BindHandler(TEXT("DOR_ShardBind"));
const FName UnbindHandler(TEXT("DOR_ShardUnbind"));
const FName StepHandler(TEXT("DOR_ShardStep"));
const FName RestoreHandler(TEXT("DOR_ShardRestore"));
const TCHAR* WeaponVar = TEXT("ShardWeapon");
const TCHAR* ScanVar = TEXT("ShardBoundScanner");
const TCHAR* BaseRadialVar = TEXT("ShardBaseRadial");
const TCHAR* WrittenRadialVar = TEXT("ShardWrittenRadial");
const TCHAR* OwnsRadialVar = TEXT("ShardOwnsRadial");

// The S7 template lacks the second Multi delegate and both beam arrays.
// The cooked mirror verifies and redirects these private signature imports
// to the two Shipping classes without replacing the stock scanner or weapon.
UBlueprint* MakePrismSignature(UClass* Multi)
{
    auto* BP = CreateObjectBlueprint(TEXT("/Game/DORShardCompileOnly/BP_DOR_PrismSignals"), TEXT("BP_DOR_PrismSignals"), Multi);
    if (!BP) return nullptr;
    const FName Signal(TEXT("CosmeticOnHit"));
    auto* Graph = FBlueprintEditorUtils::CreateNewGraph(BP, Signal, UEdGraph::StaticClass(), UEdGraphSchema_K2::StaticClass());
    FBlueprintEditorUtils::CreateFunctionGraph(BP, Graph, true, static_cast<UFunction*>(nullptr));
    for (auto* Node : Graph->Nodes)
    {
        auto* Entry = Cast<UK2Node_FunctionEntry>(Node);
        if (!Entry) continue;
        auto HitType = MakeStructPinType(TBaseStructure<FHitResult>::Get());
        HitType.bIsConst = HitType.bIsReference = true;
        Entry->CreateUserDefinedPin(TEXT("Hit"), HitType, EGPD_Output);
        Entry->CreateUserDefinedPin(TEXT("alwaysPenetrate"), MakeBoolPinType(), EGPD_Output);
    }
    BP->DelegateSignatureGraphs.Add(Graph);
    FEdGraphPinType Type;
    Type.PinCategory = UEdGraphSchema_K2::PC_MCDelegate;
    if (!AddTypedVariable(BP, Signal, Type)) return nullptr;
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
    if (!SaveBlueprint(BP) || !FindFProperty<FMulticastDelegateProperty>(BP->GeneratedClass, Signal)) return nullptr;
    return BP;
}

UBlueprint* MakeBeamSignature(UClass* Weapon)
{
    auto* BP = CreateObjectBlueprint(TEXT("/Game/DORShardCompileOnly/BP_DOR_PrismBeams"), TEXT("BP_DOR_PrismBeams"), Weapon);
    auto* FP = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.FirstPersonNiagaraComponent"));
    auto* TP = LoadObject<UClass>(nullptr, TEXT("/Script/Niagara.NiagaraComponent"));
    if (!BP || !FP || !TP ||
        !AddTypedVariable(BP, TEXT("FirstPersonShotgunBeams"), MakeObjectPinType(FP, true)) ||
        !AddTypedVariable(BP, TEXT("ThirdPersonShotgunBeams"), MakeObjectPinType(TP, true)) ||
        // Shipping +8E0 is an array. Avoid the template's inherited scalar.
        !AddTypedVariable(BP, TEXT("DOR_ImpactSlots"), MakeObjectPinType(TP, true)) ||
        !SaveBlueprint(BP)) return nullptr;
    return BP;
}

UBlueprint* MakeReflectionSignature(UClass* Reflection)
{
    auto* BP = CreateObjectBlueprint(AliasPath, TEXT("BP_DOR_ReflectionSignals"), Reflection);
    if (!BP) return nullptr;
    for (FName Signal : {HealSignal, FName(TEXT("OnOverhealEffect"))})
    {
        auto* Graph = FBlueprintEditorUtils::CreateNewGraph(BP, Signal, UEdGraph::StaticClass(), UEdGraphSchema_K2::StaticClass());
        FBlueprintEditorUtils::CreateFunctionGraph(BP, Graph, true, static_cast<UFunction*>(nullptr));
        for (auto* Node : Graph->Nodes)
        {
            auto* Entry = Cast<UK2Node_FunctionEntry>(Node);
            if (!Entry) continue;
            Entry->CreateUserDefinedPin(TEXT("Location"), MakeStructPinType(TBaseStructure<FVector>::Get()), EGPD_Output);
            Entry->CreateUserDefinedPin(TEXT("Actor"), MakeObjectPinType(AActor::StaticClass()), EGPD_Output);
        }
        BP->DelegateSignatureGraphs.Add(Graph);
        FEdGraphPinType Type;
        Type.PinCategory = UEdGraphSchema_K2::PC_MCDelegate;
        if (!AddTypedVariable(BP, Signal, Type)) return nullptr;
    }
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
    if (!SaveBlueprint(BP) || !FindFProperty<FMulticastDelegateProperty>(BP->GeneratedClass, HealSignal) ||
        !FindFProperty<FMulticastDelegateProperty>(BP->GeneratedClass, TEXT("OnOverhealEffect"))) return nullptr;
    return BP;
}

void ChangeBinding(FDOROrdinaryGraph& F, UClass* Alias, UEdGraphPin* Scanner, bool bRemove,
                   FName Signal = HealSignal, FName Handler = HealHandler)
{
    auto* Property = FindFProperty<FMulticastDelegateProperty>(Alias, Signal);
    UK2Node_BaseMCDelegate* Node = bRemove
        ? static_cast<UK2Node_BaseMCDelegate*>(AddNode<UK2Node_RemoveDelegate>(F.G, 0, 0))
        : static_cast<UK2Node_BaseMCDelegate*>(AddNode<UK2Node_AddDelegate>(F.G, 0, 0));
    Node->SetFromProperty(Property, false, Alias);
    Node->AllocateDefaultPins();
    auto* Delegate = AddNode<UK2Node_CreateDelegate>(F.G, 0, 0);
    Delegate->AllocateDefaultPins();
    Delegate->SetFunction(Handler);
    Connect(SelfPin(F.G, 0, 0), Delegate->GetObjectInPin());
    Connect(Delegate->GetDelegateOutPin(), Node->GetDelegatePin());
    Connect(Scanner, FindPin(Node, UEdGraphSchema_K2::PN_Self));
    F.Run(Node);
}

void Heal(FDOROrdinaryGraph& F, UClass* Health, UEdGraphPin* Target, UEdGraphPin* Amount)
{
    auto* Component = F.Cache(TEXT("Health"), F.Component(Target, Health));
    F.QuietRequire(F.IsValid(Component));
    auto* Base = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.HealthComponentBase"));
    F.QuietRequire(F.Not(F.Read(Base, TEXT("IsDead"), Component)));
    F.QuietRequire(F.Math(TEXT("Less_FloatFloat"), F.Read(Health, TEXT("GetArmorPct"), Component), F.Float(1.f)));
    auto* Call = F.Call(Health, TEXT("HealArmor"));
    Connect(Component, FindPin(Call, UEdGraphSchema_K2::PN_Self));
    Connect(Amount, FindPin(Call, TEXT("amount")));
}

bool AddEvents(UBlueprint* BP, bool bBooster)
{
    auto* Graph = FBlueprintEditorUtils::FindEventGraph(BP);
    auto Route = [&](const TCHAR* EventName, FName Name) {
        auto* Event = AddNode<UK2Node_Event>(Graph, 0, 0);
        Event->EventReference.SetExternalMember(EventName, UActorComponent::StaticClass());
        Event->bOverrideFunction = true;
        Event->AllocateDefaultPins();
        auto* Next = AddSelfCall(Graph, Name, 320, 0);
        Connect(FindPin(Event, UEdGraphSchema_K2::PN_Then), Next->GetExecPin());
        return TPair<UK2Node_Event*, UK2Node_CallFunction*>(Event, Next);
    };
    const auto Tick = Route(TEXT("ReceiveTick"), StepHandler);
    if (!Connect(FindPin(Tick.Key, TEXT("DeltaSeconds")), FindPin(Tick.Value, TEXT("Step")))) return false;
    const auto End = Route(TEXT("ReceiveEndPlay"), UnbindHandler);
    if (bBooster)
    {
        auto* Restore = AddSelfCall(Graph, RestoreHandler, 640, 0);
        Connect(End.Value->GetThenPin(), Restore->GetExecPin());
    }
    return true;
}

bool BuildObserver(UClass* Master, UClass* Weapon, UClass* Damage, UClass* Health,
                   UClass* Alias, const FString& Name, bool bBooster, float StockHeal, float Boost)
{
    auto* BP = CreateObjectBlueprint(FString(RuntimeRoot) / TEXT("AdaptedComponents/HeavyParticleCannon") / Name,
        *Name, UActorComponent::StaticClass());
    if (!BP) return false;
    AddTypedVariable(BP, WeaponVar, MakeObjectPinType(Weapon));
    AddTypedVariable(BP, ScanVar, MakeObjectPinType(Alias));
    AddTypedVariable(BP, BaseRadialVar, MakeFloatPinType());
    if (bBooster)
    {
        AddTypedVariable(BP, WrittenRadialVar, MakeFloatPinType());
        AddTypedVariable(BP, OwnsRadialVar, MakeBoolPinType());
    }
    FKismetEditorUtilities::CompileBlueprint(BP);
    if (BP->Status == BS_Error) return false;

    {
        FDOROrdinaryGraph F(BP, HealHandler, Master);
        F.VoidResult = true;
        F.Input(TEXT("Location"), MakeStructPinType(TBaseStructure<FVector>::Get()));
        auto* Target = F.Input(TEXT("Actor"), MakeObjectPinType(AActor::StaticClass()));
        auto* Live = F.Get(WeaponVar);
        F.QuietRequire(F.IsValid(Live));
        F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Live));
        auto* Player = F.Field(Live, AItem::StaticClass(), TEXT("Character"));
        F.QuietRequire(F.And(F.IsValid(Target), F.Not(F.Same(Target, Player))));
        UEdGraphPin* Extra = nullptr;
        if (bBooster)
        {
            F.QuietRequire(F.Field(Live, Weapon, TEXT("BoostActive")));
            F.QuietRequire(F.Field(Live, Weapon, TEXT("bIsBeamActive")));
            Extra = F.Float(StockHeal * (Boost - 1.f));
        }
        else
        {
            auto* Radial = F.Field(Live, Weapon, TEXT("Damage"));
            auto* Base = F.Get(BaseRadialVar);
            F.QuietRequire(F.And(F.IsValid(Radial), F.Math(TEXT("Greater_FloatFloat"), Base, F.Float(0.f))));
            auto* Current = F.Field(Radial, Damage, TEXT("RadialDamage"));
            auto* Growth = F.Math(TEXT("Subtract_FloatFloat"), Current, Base);
            Extra = F.Math(TEXT("Multiply_FloatFloat"), F.Float(StockHeal), F.Math(TEXT("Divide_FloatFloat"), Growth, Base));
        }
        F.QuietRequire(F.Math(TEXT("Greater_FloatFloat"), Extra, F.Float(0.f)));
        Heal(F, Health, Target, Extra);
        F.Done();
        if (!F.VerifyForwardCall(TEXT("HealArmor"))) return false;
        F.Compile();
    }

    {
        FDOROrdinaryGraph F(BP, UnbindHandler, Master);
        F.VoidResult = true;
        auto* Previous = F.Get(ScanVar);
        F.QuietRequire(F.IsValid(Previous));
        ChangeBinding(F, Alias, Previous, true);
        F.Set(ScanVar, nullptr);
        F.Done();
        F.Compile();
    }
    {
        FDOROrdinaryGraph F(BP, BindHandler, Master);
        F.VoidResult = true;
        auto* Scanner = F.Cache(TEXT("CurrentScan"), F.Cast(F.Field(F.Get(WeaponVar), Weapon, TEXT("HitscanComponent")), Alias));
        F.QuietRequire(F.Not(F.Same(Scanner, F.Get(ScanVar))));
        F.Self(UnbindHandler);
        F.QuietRequire(F.IsValid(Scanner));
        F.Set(ScanVar, Scanner);
        ChangeBinding(F, Alias, F.Get(ScanVar), false);
        F.Done();
        F.Compile();
    }
    if (bBooster)
    {
        FDOROrdinaryGraph F(BP, RestoreHandler, Master);
        F.VoidResult = true;
        F.QuietRequire(F.Get(OwnsRadialVar));
        F.Set(OwnsRadialVar, nullptr, TEXT("false"));
        auto* Live = F.Get(WeaponVar);
        F.QuietRequire(F.IsValid(Live));
        auto* Radial = F.Field(Live, Weapon, TEXT("Damage"));
        F.QuietRequire(F.IsValid(Radial));
        F.QuietRequire(F.Eq(F.Field(Radial, Damage, TEXT("RadialDamage")), F.Get(WrittenRadialVar), TEXT("EqualEqual_FloatFloat")));
        F.Put(Radial, Damage, TEXT("RadialDamage"), F.Get(BaseRadialVar));
        F.Done();
        F.Compile();
    }
    {
        FDOROrdinaryGraph F(BP, StepHandler, Master);
        F.VoidResult = true;
        auto* Step = F.Input(TEXT("Step"), MakeFloatPinType());
        F.Set(WeaponVar, F.Cast(F.Read(UActorComponent::StaticClass(), TEXT("GetOwner"), SelfPin(F.G, 0, 0)), Weapon));
        auto* Live = F.Get(WeaponVar);
        F.QuietRequire(F.IsValid(Live));
        F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Live));
        F.Self(BindHandler);
        auto* Radial = F.Field(Live, Weapon, TEXT("Damage"));
        F.QuietRequire(F.IsValid(Radial));
        auto* Beam = F.Field(Live, Weapon, TEXT("bIsBeamActive"));
        auto* Current = F.Field(Radial, Damage, TEXT("RadialDamage"));

        if (!bBooster)
        {
            F.QuietRequire(F.Not(Beam));
            F.Set(BaseRadialVar, Current);
        }
        else
        {
            auto* On = F.Branch(F.And(Beam, F.Field(Live, Weapon, TEXT("BoostActive"))));
            auto* Active = F.Tail;
            F.Tail = On->GetElsePin();
            F.Self(RestoreHandler);
            F.Done();
            F.Tail = Active;
            auto* Retain = F.And(F.Get(OwnsRadialVar),
                F.Eq(Current, F.Get(WrittenRadialVar), TEXT("EqualEqual_FloatFloat")));
            auto* Refresh = F.Branch(F.Not(Retain));
            F.Set(BaseRadialVar, Current);
            F.Set(WrittenRadialVar, F.Math(TEXT("Multiply_FloatFloat"), F.Get(BaseRadialVar), F.Float(Boost)));
            F.Put(Radial, Damage, TEXT("RadialDamage"), F.Get(WrittenRadialVar));
            F.Set(OwnsRadialVar, nullptr, TEXT("true"));
            F.Merge(Refresh->GetElsePin());

            auto* Player = F.Field(Live, AItem::StaticClass(), TEXT("Character"));
            F.QuietRequire(F.IsValid(Player));
            F.QuietRequire(F.Same(Live, F.Read(APlayerCharacter::StaticClass(), TEXT("GetEquippedItem"), Player)));
            auto* AmmoWeapon = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.AmmoDrivenWeapon"));
            auto* Cycle = F.Field(Live, AmmoWeapon, TEXT("BurstCycleTime"));
            F.QuietRequire(F.Math(TEXT("Greater_FloatFloat"), Cycle, F.Float(0.f)));
            Heal(F, Health, Player, F.Math(TEXT("Multiply_FloatFloat"), F.Float(StockHeal * .25f),
                F.Math(TEXT("Divide_FloatFloat"), Step, Cycle)));
        }
        F.Done();
        if (bBooster && !F.VerifyForwardCall(TEXT("HealArmor"))) return false;
        F.Compile();
    }
    if (!AddEvents(BP, bBooster)) return false;
    FKismetEditorUtilities::CompileBlueprint(BP);
    if (BP->Status == BS_Error) return false;
    auto* CDO = CastChecked<UActorComponent>(BP->GeneratedClass->GetDefaultObject());
    CDO->SetIsReplicated(false);
    CDO->PrimaryComponentTick.bCanEverTick = true;
    CDO->PrimaryComponentTick.bStartWithTickEnabled = true;
    return SaveBlueprint(BP);
}

bool AddUpgrade(const FString& LeafPackage, UClass* Component, bool bServerOnly = true)
{
    auto* Upgrade = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.AddComponentUpgrade"));
    auto* ComponentClass = Upgrade ? FindFProperty<FClassProperty>(Upgrade, TEXT("ComponentClass")) : nullptr;
    auto* ServerOnly = Upgrade ? FindFProperty<FBoolProperty>(Upgrade, TEXT("ServerOnly")) : nullptr;
    if (!ComponentClass || !ServerOnly || !Component->IsChildOf(ComponentClass->MetaClass)) return false;
    DeleteGeneratedFile(LeafPackage);
    auto* Package = CreatePackage(*LeafPackage);
    auto* Leaf = NewObject<UItemUpgrade>(Package, Upgrade, FName(*FPackageName::GetShortName(LeafPackage)), RF_Public | RF_Standalone);
    if (!Leaf) return false;
    ComponentClass->SetObjectPropertyValue_InContainer(Leaf, Component);
    ServerOnly->SetPropertyValue_InContainer(Leaf, bServerOnly);
    FAssetRegistryModule::AssetCreated(Leaf);
    return SaveAsset(Package, Leaf);
}

#include "DORShardAdvanced.inl"

bool Build(UClass* Master, const TArray<TSharedPtr<FJsonObject>>& Pairs)
{
    UBlueprint* Signature = nullptr;
    UBlueprint* Prism = nullptr;
    UBlueprint* Beams = nullptr;
    for (const auto& Row : Pairs)
    {
        const TSharedPtr<FJsonObject>* Spec = nullptr;
        if (!Row->TryGetObjectField(TEXT("shardShield"), Spec)) continue;
        const auto Mode = (*Spec)->GetStringField(TEXT("mode"));
        const bool bSimple = Mode == TEXT("feedback") || Mode == TEXT("boost");
        const bool bPrism = Mode == TEXT("platform") || Mode == TEXT("support") || Mode == TEXT("prismMagma");
        if (!bSimple && !bPrism && Mode != TEXT("relay") && Mode != TEXT("magma"))
            return false;
        auto* Weapon = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.HeavyParticleCannon"));
        auto* Reflection = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.ReflectionHitscanComponent"));
        auto* Damage = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.DamageComponent"));
        auto* Health = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.HealthComponent"));
        if (!Weapon || !Reflection || !Damage || !Health) return false;
        if (!Signature) Signature = MakeReflectionSignature(Reflection);
        if (!Signature) return false;
        if (bPrism && !Prism) Prism = MakePrismSignature(Native(TEXT("MultiHitscanComponent")));
        const bool bDraw = Mode == TEXT("support") || Mode == TEXT("platform");
        if (bDraw && !Beams) Beams = MakeBeamSignature(Weapon);
        if ((bPrism && !Prism) || (bDraw && !Beams)) return false;
        const auto Index = Row->GetIntegerField(TEXT("testIndex"));
        const FString Name = FString::Printf(TEXT("BP_DOR%lld_ShardShield"), Index);
        const bool bReady = bSimple
            ? BuildObserver(Master, Weapon, Damage, Health, Signature->GeneratedClass, Name, Mode == TEXT("boost"), 1.f, 2.5f)
            : BuildAdvanced(Master, Weapon, Damage, bPrism ? Prism->GeneratedClass : Signature->GeneratedClass,
                            Name, Mode, Beams ? Beams->GeneratedClass : nullptr);
        if (!bReady) return false;
        auto* Observer = LoadObject<UBlueprint>(nullptr,
            *(FString(RuntimeRoot) / TEXT("AdaptedComponents/HeavyParticleCannon") / Name + TEXT(".") + Name));
        const auto Leaf = FPackageName::ObjectPathToPackageName((*Spec)->GetStringField(TEXT("leafObjectPath")));
        if (!Observer || !AddUpgrade(Leaf, Observer->GeneratedClass, !bDraw)) return false;
    }
    return true;
}
}
