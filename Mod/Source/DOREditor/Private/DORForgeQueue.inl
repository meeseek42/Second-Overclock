// Compile-only stock signature. Package-DOR includes only /Game/DualOverclockReward;
// this class must resolve to the installed stock widget in Shipping.
UWidgetBlueprint* CreateForgeListCompileStub()
{
    const FString Path=TEXT("/Game/UI/HUD_SpaceRig/Forge/UI_Forge_SchematicList");
    DeleteGeneratedFile(Path);
    auto* Package=CreatePackage(nullptr,*Path);
    auto* B=Cast<UWidgetBlueprint>(FKismetEditorUtilities::CreateBlueprint(
        UUserWidget::StaticClass(),Package,TEXT("UI_Forge_SchematicList"),BPTYPE_Normal,
        UWidgetBlueprint::StaticClass(),UWidgetBlueprintGeneratedClass::StaticClass(),
        FName(TEXT("DORForgeCompileStub"))));
    if(!B)return nullptr;
    const TMap<FName,FEdGraphPinType> Fields={
        {TEXT("Schematics"),MakeObjectPinType(USchematic::StaticClass(),true)},
        {TEXT("Index"),MakeIntPinType()}, {TEXT("ShowHistory"),MakeBoolPinType()},
        {TEXT("NextTimer"),MakeStructPinType(FTimerHandle::StaticStruct())},
        {TEXT("SchematicsBox"),MakeObjectPinType(UVerticalBox::StaticClass())},
        {TEXT("ContentSwitcher"),MakeObjectPinType(UWidgetSwitcher::StaticClass())},
        {TEXT("EmptyOverlay"),MakeObjectPinType(UOverlay::StaticClass())}};
    for(const auto& P:Fields)if(!AddTypedVariable(B,P.Key,P.Value))return nullptr;
    FAssetRegistryModule::AssetCreated(B);
    FKismetEditorUtilities::CompileBlueprint(B);
    return B->Status!=BS_Error&&SaveAsset(Package,B)?B:nullptr;
}

bool BuildDORForgeQueue(UBlueprint* Rig,UBlueprint* Safety)
{
    struct FGraph:FDORNormalGraph
    {
        using FDORNormalGraph::FDORNormalGraph;
        using FDORNormalGraph::Cache;
        UEdGraphPin* Empty(const TCHAR* Label,const FEdGraphPinType& Type)
        {
            const FName N(*FString::Printf(TEXT("%s_%s_%d"),*G->GetName(),Label,++Serial));
            AddTypedVariable(BP,N,Type);auto* A=Get(N);Array(TEXT("Array_Clear"),A);return A;
        }
    };
    auto* Stub=CreateForgeListCompileStub();
    if(!Stub)return false;
    UClass* ListClass=Stub->GeneratedClass;
    const auto Schematics=MakeObjectPinType(USchematic::StaticClass(),true);
    const auto Guid=MakeStructPinType(TBaseStructure<FGuid>::Get());
    auto Whitelist=MakeObjectPinType(USchematic::StaticClass());
    Whitelist.ContainerType=EPinContainerType::Map;
    Whitelist.PinValueType.TerminalCategory=Guid.PinCategory;
    Whitelist.PinValueType.TerminalSubCategoryObject=Guid.PinSubCategoryObject;
    auto Ints=MakeIntPinType();Ints.ContainerType=EPinContainerType::Array;
    if(!AddTypedVariable(Rig,TEXT("DOR_ForgeWhitelist"),Whitelist)||
        !AddTypedVariable(Rig,TEXT("DOR_ForgeNextScan"),MakeFloatPinType()))return false;

    // Hash lookup by the exact generated schematic object, followed by its reviewed
    // GUID, with the exact registration set used to populate the map.
    {
        FGraph F(Rig,TEXT("DOR_ForgeCanSkip"));
        auto* S=F.Input(TEXT("Schematic"),MakeObjectPinType(USchematic::StaticClass()));
        auto* W=F.Input(TEXT("Widget"),MakeObjectPinType(ListClass));
        F.QuietRequire(F.IsValid(S));
        auto* Find=F.Call(UBlueprintMapLibrary::StaticClass(),TEXT("Map_Find"));
        ForcePinType(FindPin(Find,TEXT("TargetMap")),Whitelist);
        ForcePinType(FindPin(Find,TEXT("Key")),S->PinType);
        ForcePinType(FindPin(Find,TEXT("Value")),Guid);
        Connect(F.Get(TEXT("DOR_ForgeWhitelist")),FindPin(Find,TEXT("TargetMap")));
        Connect(S,FindPin(Find,TEXT("Key")));
        F.QuietRequire(Find->GetReturnValuePin());
        auto* ID=F.Read(LoadObject<UClass>(nullptr,TEXT("/Script/FSD.SavableDataAsset")),TEXT("GetSavegameID"),S);
        F.QuietRequire(F.Eq(ID,FindPin(Find,TEXT("Value")),TEXT("EqualEqual_GuidGuid")));
        auto* State=F.Call(USchematic::StaticClass(),TEXT("GetSchematicState"));
        Connect(S,FindPin(State,UEdGraphSchema_K2::PN_Self));
        Connect(W,FindPin(State,TEXT("WorldContext")));
        auto* Number=F.Call(UKismetMathLibrary::StaticClass(),TEXT("Conv_ByteToInt"));
        Connect(State->GetReturnValuePin(),FindPin(Number,TEXT("InByte")));
        F.Return(F.Eq(Number->GetReturnValuePin(),F.Int(2)));F.Compile();
    }
    {
        FGraph F(Rig,TEXT("DOR_ForgeCompactList"));
        auto* W=F.Input(TEXT("Widget"),MakeObjectPinType(ListClass));
        F.QuietRequire(F.IsValid(W));
        // History is deliberately untouched, including invisible history widgets.
        F.QuietRequire(F.Not(F.Field(W,ListClass,TEXT("ShowHistory"))));
        auto* Cursor=F.Cache(TEXT("Cursor"),F.Field(W,ListClass,TEXT("Index")));
        auto* Live=F.Field(W,ListClass,TEXT("Schematics"));
        auto* Before=F.Cache(TEXT("Before"),F.Count(Live));
        F.QuietRequire(F.And(F.LTE(F.Int(0),Cursor),F.Greater(Before,Cursor)));
        auto* Removed=F.Empty(TEXT("Removed"),Ints);
        auto* Scan=F.Range(Cursor,F.Minus(Before,F.Int(1)));
        auto* I=FindPin(Scan,TEXT("Index"));
        auto* CanSkip=F.Self(TEXT("DOR_ForgeCanSkip"));
        Connect(F.At(Live,I),FindPin(CanSkip,TEXT("Schematic")));
        Connect(W,FindPin(CanSkip,TEXT("Widget")));
        auto* Skip=F.Branch(CanSkip->GetReturnValuePin());F.Add(Removed,I);
        F.Merge(Skip->GetElsePin());F.Tail=FindPin(Scan,TEXT("Completed"));
        auto* RemovedCount=F.Cache(TEXT("RemovedCount"),F.Count(Removed));
        F.QuietRequire(F.Greater(RemovedCount,F.Int(0)));

        // No array copy/allocation for an unchanged vanilla queue. Copy once only
        // after finding removals; timers cannot interleave on this synchronous stack.
        auto* Snapshot=F.Cache(TEXT("Snapshot"),Live);
        auto* Output=F.Empty(TEXT("Output"),Schematics);
        auto* R=F.Cache(TEXT("RemovalCursor"),F.Int(0));
        auto* Copy=F.Each(Snapshot);auto* J=FindPin(Copy,TEXT("Array Index"));
        auto* HaveRemoval=F.Branch(F.Greater(RemovedCount,R));
        auto* Remove=F.Branch(F.Eq(J,F.At(Removed,R)));
        F.Set(F.Variable(R),F.Plus(R,F.Int(1)));auto* RemovedTail=F.Tail;
        F.Tail=Remove->GetElsePin();F.Merge(HaveRemoval->GetElsePin());
        F.Add(Output,FindPin(Copy,TEXT("Array Element")));F.Merge(RemovedTail);
        F.Tail=FindPin(Copy,TEXT("Completed"));
        F.Put(W,ListClass,TEXT("Schematics"),Output);
        // Leave Index, NextTimer and all existing rows intact. Native AddNext owns
        // continuation. Repair the empty overlay when no pending/visible row remains.
        auto* Box=F.Field(W,ListClass,TEXT("SchematicsBox"));
        auto* Children=F.Cache(TEXT("Children"),F.Read(UPanelWidget::StaticClass(),TEXT("GetChildrenCount"),Box));
        auto* Empty=F.Branch(F.And(F.Eq(F.Count(Output),Cursor),F.Eq(Children,F.Int(0))));
        auto* Switch=F.Call(UWidgetSwitcher::StaticClass(),TEXT("SetActiveWidget"));
        Connect(F.Field(W,ListClass,TEXT("ContentSwitcher")),FindPin(Switch,UEdGraphSchema_K2::PN_Self));
        Connect(F.Field(W,ListClass,TEXT("EmptyOverlay")),FindPin(Switch,TEXT("Widget")));
        F.Merge(Empty->GetElsePin());
        auto* Line=F.Join(F.Str(TEXT("[DOR]|event=FORGE_QUEUE|stage=compacted|history=false|widget=")),F.Path(W));
        for(const auto& P:{TPair<const TCHAR*,UEdGraphPin*>(TEXT("|before="),Before),
            TPair<const TCHAR*,UEdGraphPin*>(TEXT("|index="),Cursor),
            TPair<const TCHAR*,UEdGraphPin*>(TEXT("|removed="),RemovedCount),
            TPair<const TCHAR*,UEdGraphPin*>(TEXT("|pending="),F.Minus(F.Count(Output),Cursor)),
            TPair<const TCHAR*,UEdGraphPin*>(TEXT("|children="),Children)})
            Line=F.Join(F.Join(Line,F.Str(P.Key)),F.Number(P.Value));
        DORNormalReceipt(F,Line,true,true);F.Done();F.Compile();
    }
    {
        FGraph F(Rig,TEXT("DOR_ForgeScan"));
        auto* Now=F.Cache(TEXT("Now"),F.RealNow());
        F.QuietRequire(F.Bin(TEXT("GreaterEqual_FloatFloat"),Now,F.Get(TEXT("DOR_ForgeNextScan"))));
        F.Set(TEXT("DOR_ForgeNextScan"),F.Bin(TEXT("Add_FloatFloat"),Now,F.Float(0.5f)));
        auto* Lists=F.Call(UWidgetBlueprintLibrary::StaticClass(),TEXT("GetAllWidgetsOfClass"));
        FindPin(Lists,TEXT("WidgetClass"))->DefaultObject=ListClass;
        FindPin(Lists,TEXT("TopLevelOnly"))->DefaultValue=TEXT("false");
        ForcePinType(FindPin(Lists,TEXT("FoundWidgets")),MakeObjectPinType(ListClass,true));
        auto* Each=F.Each(FindPin(Lists,TEXT("FoundWidgets")));
        auto* Compact=F.Self(TEXT("DOR_ForgeCompactList"));
        Connect(FindPin(Each,TEXT("Array Element")),FindPin(Compact,TEXT("Widget")));
        F.Tail=FindPin(Each,TEXT("Completed"));F.Done();F.Compile();
    }
    // Reuse the established 0.10s local UI timer; Forge work has its own 0.50s gate.
    auto* Hide=FindFunctionGraph(Rig,TEXT("DOR_HideFusionOverclockCards"));
    if(!Hide)return false;
    auto* Entry=FindFunctionEntry(Hide);auto* Out=Entry->FindPin(UEdGraphSchema_K2::PN_Then);
    DOROrdinaryInsert(Out,nullptr,TEXT("DOR_ForgeScan"));
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Rig);
    FKismetEditorUtilities::CompileBlueprint(Rig);
    if(Rig->Status==BS_Error)return false;

    // Reuse the already validated supported registration identities, with
    // exact object/GUID bindings. No save, registration or stock asset is modified.
    auto* In=FindFProperty<FArrayProperty>(Safety->GeneratedClass,TEXT("DOR_RewardSchematics"));
    auto* IDs=FindFProperty<FArrayProperty>(Safety->GeneratedClass,TEXT("DOR_RewardSchematicIds"));
    auto* Map=FindFProperty<FMapProperty>(Rig->GeneratedClass,TEXT("DOR_ForgeWhitelist"));
    if(!In||!IDs||!Map)return false;
    auto* Source=Safety->GeneratedClass->GetDefaultObject();auto* CDO=Rig->GeneratedClass->GetDefaultObject();
    FScriptArrayHelper Values(In,In->ContainerPtrToValuePtr<void>(Source));
    FScriptArrayHelper Guids(IDs,IDs->ContainerPtrToValuePtr<void>(Source));
    if(Values.Num()!=DORSupportedPairTestIndices().Num()||Guids.Num()!=Values.Num())return false;
    FScriptMapHelper Dest(Map,Map->ContainerPtrToValuePtr<void>(CDO));Dest.EmptyValues();
    for(int32 I=0;I<Values.Num();++I)
        Dest.AddPair(Values.GetRawPtr(I),Guids.GetRawPtr(I));
    UE_LOG(LogDORGenerateAssets,Display,TEXT("DOR-FORGE-QUEUE whitelist=%d pollSeconds=0.50 history=untouched"),Dest.Num());
    return Dest.Num()==Values.Num();
}
