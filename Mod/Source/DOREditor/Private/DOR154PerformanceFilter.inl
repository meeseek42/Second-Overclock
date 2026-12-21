// This policy changes only new list construction. Native admission/replay and
// stored offers never consult it. Codes are resolved from reviewed pair IDs.
TArray<int32> DORHighLoadCodes;
TArray<int32> DORUnstableCodes;

bool BuildDOR154Filter(UBlueprint* Master,UBlueprint* Host,UWidgetBlueprint* Page,UBlueprint* Preferences,const FString& ManifestFilename,const TArray<TSharedPtr<FJsonObject>>& Pairs)
{
    // All 35 custom fusions in worksheet order. Resolve stable IDs against this catalog.
    const TCHAR* UnstablePairIds[]={
        TEXT("25215db7b8c33e2a"), // S7-01 #601 Trick Shot + The Mole
        TEXT("8caa1adbc1baf59c"), // S7-02 #587 Smart Cluster + Fat Boy
        TEXT("981194b39b2cec03"), // S7-03 #585 Smart Cluster + Hyper Propellant
        TEXT("faf015ad0a9229da"), // S7-04 #584 Smart Cluster + Manual Detonator
        TEXT("95f8d74f14bf17ae"), // S7-05 #586 Smart Cluster + Supercell Payload
        TEXT("22ec7f29311ba788"), // S7-06 #579 Manual Detonator + Supercell Payload
        TEXT("b0675dd415b1b3dc"), // S7-07 #578 Supercell Payload + Fat Boy
        TEXT("a55a08db6cfe4043"), // S7-08 #580 Supercell Payload + Hyper Propellant
        TEXT("3ef654fe336b9df5"), // S7-09 #597 Prismatic Lens + Plascrete Catalyst
        TEXT("f2555f9e89f7b7ac"), // S7-10 #598 Prismatic Lens + Shield Transfer Module
        TEXT("62c6059a4ec915c9"), // S7-11 #596 Shield Transfer Module + Volatile Impact Reactor
        TEXT("f75a4a723f97cc2f"), // S7-12 #590 Shield Transfer Module + Feedback Loop
        TEXT("fc2ad35f1ae19909"), // S7-13 #595 Shield Transfer Module + Plascrete Catalyst
        TEXT("1d1e19312f50a792"), // S7-14 #591 Shield Transfer Module + Overdrive Booster
        TEXT("ba00c460400786fa"), // S7-15 #588 Velocity Rounds + Spinning Death
        TEXT("a1b036bb9642ca87"), // S7-16 #599 Shockwave Amplifier + Shaped Shells
        TEXT("f0ef9fc5417cf390"), // S7-17 #589 Shockwave Amplifier + Stuffed Shells
        TEXT("57b8bbbe45cdb099"), // S7-18 #600 Shockwave Amplifier + Shell Shocker
        TEXT("68737c3be3a0f198"), // S7-19 #574 Manual Detonator + RJ250 Compound
        TEXT("e936b9ead961ff54"), // S7-20 #602 Delayed Discharge + Hellfire
        TEXT("f5f4a4db5d5786cc"), // S7-21 #575 Delayed Discharge + Backfeeding Module
        TEXT("8460777014390a01"), // S7-22 #576 Trick Shot + Re-atomizer
        TEXT("18c65276b5a8d3a4"), // S7-23 #573 High Caliber Rounds + Gas Recycling
        TEXT("a0183d0be5435ca9"), // S7-24 #577 High Caliber Rounds + Embedded Detonators
        TEXT("9f2c87b6063179b9"), // S7-25 #583 Smart Cluster + RJ250 Compound
        TEXT("4cbf17a6c042e966"), // S7-26 #581 Manual Detonator + Fat Boy
        TEXT("8917692f98ed1aca"), // S7-27 #582 Manual Detonator + Hyper Propellant
        TEXT("71b1dd3faca3d85f"), // OLD01 #603 Cryo Bolt + Fire Bolt
        TEXT("52719af9436041bb"), // OLD02 #245 Disperser Compound + Goo Bomber Special
        TEXT("5dd43c2715d8da9c"), // OLD03 #594 Goo Bomber Special + Sludge Blast
        TEXT("d64b7266c5d8d016"), // OLD04 #300 Roll Control + Spinning Death
        TEXT("9148c82f03e3ff31"), // OLD05 #303 Smart Trigger OS + Neuro-Lasso
        TEXT("61207721031e8a31"), // OLD06 #592 Minelayer System + Plasma Burster Missiles
        TEXT("5500da996ed18da2"), // OLD07 #593 Cluster Charges + Minelayer System
        TEXT("bcb0ac9904f94af0"), // OLD08 #604 Cluster Charges + Plasma Burster Missiles
    };
    static_assert(UE_ARRAY_COUNT(UnstablePairIds) == 35, "Expected 27 Season 7 and 8 legacy custom fusions");
    DORUnstableCodes.Reset();
    for(const TCHAR* Id:UnstablePairIds)
    {
        const auto* Pair=Pairs.FindByPredicate([Id](const TSharedPtr<FJsonObject>& P){return P->GetStringField(TEXT("pairId"))==Id;});
        if(!Pair||!DORIsSupportedPairTestIndex((*Pair)->GetIntegerField(TEXT("testIndex"))))
        {
            UE_LOG(LogTemp,Error,TEXT("Unknown or disabled unstable fusion %s"),Id);
            return false;
        }
        DORUnstableCodes.AddUnique((*Pair)->GetIntegerField(TEXT("testIndex")));
    }
    if(DORUnstableCodes.Num()!=int32(UE_ARRAY_COUNT(UnstablePairIds)))return false;
    FString Text;TSharedPtr<FJsonObject> Manifest;
    if(!FFileHelper::LoadFileToString(Text,*ManifestFilename)||!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Manifest))return false;
    auto Policy=Manifest->GetObjectField(TEXT("policy"))->GetObjectField(TEXT("highLoadFilter"));
    if(Policy->GetBoolField(TEXT("defaultEnabled")))return false;
    DORHighLoadCodes.Empty();
    for(auto V:Policy->GetArrayField(TEXT("exclusions"))){auto E=V->AsObject();const int32 Code=E->GetIntegerField(TEXT("runtimeCode"));if(!Pairs.IsValidIndex(Code-1)||Pairs[Code-1]->GetStringField(TEXT("pairId"))!=E->GetStringField(TEXT("pairId")))return false;DORHighLoadCodes.AddUnique(Code);}
    if(DORHighLoadCodes.Num()!=37)return false;
    {
        FDOROrdinaryGraph F(Master,TEXT("DOR_NewChoiceAllowed"),Master->GeneratedClass);
        auto* Code=F.Input(TEXT("Code"),MakeIntPinType());auto* Hide=F.Input(TEXT("HideHighLoad"),MakeBoolPinType());
        auto* HideUnstable=F.Input(TEXT("HideUnstable"),MakeBoolPinType());
        // Skip both membership chains by default. Each enabled filter may veto either sign.
        auto RejectMatches=[&](UEdGraphPin* Enabled,const TArray<int32>& Codes)
        {
            auto* Check=F.Branch(Enabled);
            auto* Abs=F.Call(UKismetMathLibrary::StaticClass(),TEXT("Abs_Int"));Connect(Code,FindPin(Abs,TEXT("A")));
            UEdGraphPin* Blocked=F.Eq(Abs->GetReturnValuePin(),F.Int(Codes[0]));
            for(int32 I=1;I<Codes.Num();++I)Blocked=F.Or(Blocked,F.Eq(Abs->GetReturnValuePin(),F.Int(Codes[I])));
            F.QuietRequire(F.Not(Blocked));
            F.Merge(Check->GetElsePin());
        };
        RejectMatches(Hide,DORHighLoadCodes);
        RejectMatches(HideUnstable,DORUnstableCodes);
        F.Done();F.Compile();
    }
    // Both signed pair contributions and the existing standalone contribution
    // retain their source/base/slot predicates; filtering precedes every append.
    auto* G=FindFunctionGraph(Master,TEXT("DOR_AddCandidatesForSlot"));int32 Gates=0;
    for(auto* N:TArray<UEdGraphNode*>(G->Nodes))if(auto* C=Cast<UK2Node_CallFunction>(N))if(C->FunctionReference.GetMemberName()==TEXT("Array_AddUnique")){
        auto* Target=FindPin(C,TEXT("TargetArray"));auto* V=Target->LinkedTo.Num()?Cast<UK2Node_VariableGet>(Target->LinkedTo[0]->GetOwningNode()):nullptr;if(!V||V->VariableReference.GetMemberName()!=TEXT("EligibleChoiceCodes"))continue;
        auto Prev=C->GetExecPin()->LinkedTo;C->GetExecPin()->BreakAllPinLinks();auto* Allowed=AddSelfCall(G,TEXT("DOR_NewChoiceAllowed"),0,0);Connect(FindPin(C,TEXT("NewItem"))->LinkedTo[0],FindPin(Allowed,TEXT("Code")));Connect(AddVariableGet(G,TEXT("ActiveHideHighLoad"),0,0)->GetValuePin(),FindPin(Allowed,TEXT("HideHighLoad")));
        Connect(AddVariableGet(G,TEXT("ActiveHideUnstable"),0,0)->GetValuePin(),FindPin(Allowed,TEXT("HideUnstable")));
        for(auto* P:Prev)Connect(P,Allowed->GetExecPin());auto* B=AddNode<UK2Node_IfThenElse>(G,0,0);B->AllocateDefaultPins();Connect(Allowed->GetThenPin(),B->GetExecPin());Connect(Allowed->GetReturnValuePin(),B->GetConditionPin());Connect(B->GetThenPin(),C->GetExecPin());++Gates;
    }
    if(Gates!=3)return false;
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Master);FKismetEditorUtilities::CompileBlueprint(Master);if(Master->Status==BS_Error)return false;
    auto BuildEffectiveFilter=[&](const TCHAR* Function,const TCHAR* Preference,const TCHAR* Active)
    {
        FDOROrdinaryGraph F(Page,Function,Master->GeneratedClass);
        auto* GS=F.Call(UGameFunctionLibrary::StaticClass(),TEXT("GetFSDGameState"));F.QuietRequire(F.IsValid(GS->GetReturnValuePin()));
        auto* Rig=F.Branch(F.Field(GS->GetReturnValuePin(),AFSDGameState::StaticClass(),TEXT("IsOnSpaceRig")));
        F.QuietRequire(F.IsValid(F.Get(TEXT("Host"))));auto* Load=F.Call(Host->GeneratedClass,TEXT("DOR_LoadPreferences"));Connect(F.Get(TEXT("Host")),FindPin(Load,UEdGraphSchema_K2::PN_Self));F.QuietRequire(Load->GetReturnValuePin());F.Return(F.Field(F.Field(F.Get(TEXT("Host")),Host->GeneratedClass,TEXT("LocalPreferences")),Preferences->GeneratedClass,Preference));
        F.Tail=Rig->GetElsePin();auto* Find=F.Call(UGameplayStatics::StaticClass(),TEXT("GetActorOfClass"));FindPin(Find,TEXT("ActorClass"))->DefaultObject=Master->GeneratedClass;auto* M=F.Cache(TEXT("Master"),F.Cast(Find->GetReturnValuePin(),Master->GeneratedClass));F.QuietRequire(F.IsValid(M));F.Return(F.Field(M,Master->GeneratedClass,Active));F.Compile();
    };
    BuildEffectiveFilter(TEXT("DOR_EffectiveHideHighLoad"),TEXT("HideHighLoad"),TEXT("ActiveHideHighLoad"));
    BuildEffectiveFilter(TEXT("DOR_EffectiveHideUnstable"),TEXT("HideUnstable"),TEXT("ActiveHideUnstable"));
    // Execute only the emitted stateless boolean predicate on its CDO. No actor,
    // world, save or native gameplay function is created or simulated here.
    auto* Fn=Master->GeneratedClass->FindFunctionByName(TEXT("DOR_NewChoiceAllowed"));int32 Checks=0;
    auto Allowed=[&](int32 Code,bool Hide,bool HideUnstable)
    {
        FStructOnScope Params(Fn);
        FindFProperty<FIntProperty>(Fn,TEXT("Code"))->SetPropertyValue_InContainer(Params.GetStructMemory(),Code);
        FindFProperty<FBoolProperty>(Fn,TEXT("HideHighLoad"))->SetPropertyValue_InContainer(Params.GetStructMemory(),Hide);
        FindFProperty<FBoolProperty>(Fn,TEXT("HideUnstable"))->SetPropertyValue_InContainer(Params.GetStructMemory(),HideUnstable);
        Master->GeneratedClass->GetDefaultObject()->ProcessEvent(Fn,Params.GetStructMemory());
        return FindFProperty<FBoolProperty>(Fn,TEXT("ReturnValue"))->GetPropertyValue_InContainer(Params.GetStructMemory());
    };
    TArray<int32> Cases={0,1,-1,1001};
    for(const auto* Codes:{&DORHighLoadCodes,&DORUnstableCodes})for(int32 Code:*Codes){Cases.Add(Code);Cases.Add(-Code);}
    for(bool Hide:{false,true})for(bool HideUnstable:{false,true})for(int32 Code:Cases){
        const bool Expected=!(Hide&&DORHighLoadCodes.Contains(FMath::Abs(Code)))&&!(HideUnstable&&DORUnstableCodes.Contains(FMath::Abs(Code)));
        if(Allowed(Code,Hide,HideUnstable)!=Expected)return false;++Checks;
    }
    TArray<int32> Pool;for(int32 Code:{343,-343,456,-456,1})if(Allowed(Code,true,false))Pool.Add(Code);if(Pool.Num()!=1||Pool[0]!=1)return false;++Checks;
    Pool.Empty();for(int32 Code:{343,-456})if(Allowed(Code,true,false))Pool.Add(Code);if(Pool.Num()!=0)return false;++Checks;
    for(const TCHAR* Name:{TEXT("HideHighLoad"),TEXT("HideUnstable")})
        if(FindFProperty<FBoolProperty>(Preferences->GeneratedClass,Name)->GetPropertyValue_InContainer(Preferences->GeneratedClass->GetDefaultObject()))return false;
    UE_LOG(LogTemp,Display,TEXT("DOR154-FILTER-VM checks=%d default=false unstableEnabled=true highLoad=%d unstable=%d scope=stateless-CDO-predicate-no-world-no-save"),Checks,DORHighLoadCodes.Num(),DORUnstableCodes.Num());
    return true;
}

bool BuildDOR154PageLifecycle(UWidgetBlueprint* Page,UClass* MasterClass)
{
    for(bool Open:{false,true}){FDOROrdinaryGraph F(Page,Open?TEXT("DOR154PageOpened"):TEXT("DOR154PageClosed"),MasterClass);F.Set(TEXT("DebugPageOpened"),nullptr,Open?TEXT("true"):TEXT("false"));if(Open)F.Self(TEXT("DOR_BatchProgressOnly"));F.Done();F.Compile();}
    auto* EG=FBlueprintEditorUtils::FindEventGraph(Page);int32 Hooks=0;
    for(auto* N:TArray<UEdGraphNode*>(EG->Nodes))if(auto* E=Cast<UK2Node_Event>(N)){auto Name=E->EventReference.GetMemberName();if(Name==TEXT("HubPageOpened")||Name==TEXT("HubPageClosed")){DOROrdinaryInsert(E->FindPin(UEdGraphSchema_K2::PN_Then),nullptr,Name==TEXT("HubPageOpened")?TEXT("DOR154PageOpened"):TEXT("DOR154PageClosed"));++Hooks;}}
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Page);FKismetEditorUtilities::CompileBlueprint(Page);return Hooks==2&&Page->Status!=BS_Error;
}
