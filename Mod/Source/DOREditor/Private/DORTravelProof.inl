#include "Engine/GameInstance.h"
#include "Curves/CurveFloat.h"

// One reusable slot per simultaneous remote player. No world or transport ownership.
// All temporary references in these three helper methods must stay on the VM stack.
UBlueprint* DORBuildTravelProof()
{
    auto* B=CreateObjectBlueprint(FString(RuntimeRoot)/TEXT("Blueprints/BP_DOR_TravelProof"),TEXT("BP_DOR_TravelProof"),UObject::StaticClass());
    if(!B)return nullptr;
    const auto OT=MakeObjectPinType(UObject::StaticClass());
    auto Weak=OT;Weak.bIsWeakPointer=true;
    AddTypedVariable(B,TEXT("Transport"),Weak);
    // UE4.27 AddMemberVariable resets the weak bit. Restore it before publishing any graph.
    B->NewVariables[FBlueprintEditorUtils::FindNewVariableIndex(B,TEXT("Transport"))].VarType.bIsWeakPointer=true;
    for(const TCHAR* N:{TEXT("HostKey"),TEXT("PeerKey"),TEXT("BuildTag")})AddTypedVariable(B,N,MakeStringPinType());
    for(auto& V:B->NewVariables){V.PropertyFlags|=CPF_Transient;V.PropertyFlags&=~(CPF_SaveGame|CPF_Net);}
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(B);
    auto* GIC=UGameInstance::StaticClass();
    auto* List=FindFProperty<FArrayProperty>(GIC,TEXT("ReferencedObjects"));
    if(!List||!CastField<FObjectProperty>(List->Inner))return nullptr;
    {
        FDORConnectionGraph F(B,TEXT("DOR_Remember"),nullptr);
        auto* Object=F.Input(TEXT("Candidate"),OT);
        F.Set(TEXT("Transport"),Object);
        F.Return(F.Same(F.Get(TEXT("Transport")),Object));F.Compile();
    }
    {
        FDORConnectionGraph F(B,TEXT("DOR_SameTransport"),nullptr);
        auto* Object=F.Input(TEXT("Candidate"),OT);
        F.Return(F.And(F.IsValid(Object),F.Same(F.Get(TEXT("Transport")),Object)));F.Compile();
    }
    {
        FDORConnectionGraph F(B,TEXT("DOR_RegisterProof"),nullptr);
        auto* Instance=F.Input(TEXT("Instance"),MakeObjectPinType(GIC));
        F.QuietRequire(F.IsValid(Instance));
        auto* Self=SelfPin(F.G,0,0);
        auto* Outer=F.Call(UKismetSystemLibrary::StaticClass(),TEXT("GetOuterObject"));
        Connect(Self,FindPin(Outer,TEXT("Object")));F.QuietRequire(F.Same(Outer->GetReturnValuePin(),Instance));
        auto* Add=F.Array(TEXT("Array_AddUnique"),F.Field(Instance,GIC,TEXT("ReferencedObjects")));
        Connect(Self,FindPin(Add,TEXT("NewItem")));
        F.Return(F.Contains(F.Field(Instance,GIC,TEXT("ReferencedObjects")),Self));F.Compile();
    }
    if(!SaveBlueprint(B))return nullptr;
    UClass* C=B->GeneratedClass;
    auto* Property=FindFProperty<FWeakObjectProperty>(C,TEXT("Transport"));
    if(!Property||!Property->HasAnyPropertyFlags(CPF_Transient)){UE_LOG(LogTemp,Error,TEXT("DOR186 missing weak or transient field weak=%d"),Property!=nullptr);return nullptr;}

    // Run before manifest processing, while there are no in-progress generated objects.
    // A plain transient GameInstance is never initialized and has no World.
    auto* GI=NewObject<UGameInstance>();GI->AddToRoot();
    auto* Other=NewObject<UCurveFloat>();GI->RegisterReferencedObject(Other);
    auto* Slot=NewObject<UObject>(GI,C);
    auto* Value=NewObject<UCurveFloat>();
    TWeakObjectPtr<UObject> Held(Slot),Expired(Value),Unrelated(Other);
    auto Invoke=[&](const TCHAR* Name,UObject* Arg){
        auto* Fn=C->FindFunctionByName(Name);if(!Fn)return false;
        FStructOnScope Params(Fn);
        auto* In=FindFProperty<FObjectProperty>(Fn,FString(Name)==TEXT("DOR_RegisterProof")?TEXT("Instance"):TEXT("Candidate"));
        auto* Out=FindFProperty<FBoolProperty>(Fn,TEXT("ReturnValue"));
        if(!In||!Out)return false;
        In->SetObjectPropertyValue_InContainer(Params.GetStructMemory(),Arg);
        Slot->ProcessEvent(Fn,Params.GetStructMemory());
        return Out->GetPropertyValue_InContainer(Params.GetStructMemory());
    };
    const bool Registered=Invoke(TEXT("DOR_RegisterProof"),GI)&&Invoke(TEXT("DOR_RegisterProof"),GI);
    const bool Stored=Invoke(TEXT("DOR_Remember"),Value)&&Property->GetObjectPropertyValue_InContainer(Slot)==Value;
    const bool Same=Invoke(TEXT("DOR_SameTransport"),Value)&&!Invoke(TEXT("DOR_SameTransport"),Other);
    CollectGarbage(RF_Standalone,true);
    const auto& Refs=*List->ContainerPtrToValuePtr<TArray<UObject*>>(GI);
    const bool Retained=Held.IsValid()&&Unrelated.IsValid()&&Refs.Num()==2&&Refs[0]==Other&&Refs[1]==Slot;
    const bool Released=Retained&&!Expired.IsValid()&&!Property->GetObjectPropertyValue_InContainer(Slot)&&!Invoke(TEXT("DOR_SameTransport"),Other);
    GI->RemoveFromRoot();
    UE_LOG(LogTemp,Display,TEXT("DOR186 generated-proof registered=%d weakStored=%d sameAndDifferent=%d retainedAndUnique=%d expiredAfterGC=%d"),Registered,Stored,Same,Retained,Released);
    return Registered&&Stored&&Same&&Retained&&Released?B:nullptr;
}

bool DORBuildTravelDecision(UBlueprint* Safety,UClass* MT,UClass* Proof)
{
    FDORConnectionGraph F(Safety,TEXT("DOR_ConnectionTravelProof"),MT);
    auto* I=F.Input(TEXT("Index"),MakeIntPinType());
    auto* Save=F.Input(TEXT("Remember"),MakeBoolPinType());
    auto* Valid=F.Self(TEXT("DOR_ConnectionRowValid"));Connect(I,FindPin(Valid,TEXT("Index")));F.QuietRequire(Valid->GetReturnValuePin());
    auto* GI=F.Cache(TEXT("Instance"),F.Call(UGameplayStatics::StaticClass(),TEXT("GetGameInstance"))->GetReturnValuePin());
    F.QuietRequire(F.IsValid(GI));
    auto* Net=F.At(F.Get(TEXT("ConnectionNets")),I);
    F.QuietRequire(F.IsValid(Net));
    auto* Host=F.NativeKey(F.Get(TEXT("ConnectionHost")));
    auto* Peer=F.At(F.Get(TEXT("ConnectionKeys")),I);
    auto* Version=F.Str(DORResearchBuildTag);
    auto* Free=F.Cache(TEXT("Slot"),nullptr,TEXT(""),MakeObjectPinType(Proof));
    auto* Yes=F.Eq(F.Int(1),F.Int(1));auto* No=F.Not(Yes);
    auto* Match=F.Cache(TEXT("Match"),No);auto* Seen=F.Cache(TEXT("Seen"),No);
    auto* Live=F.Cache(TEXT("Live"),No);auto* Equal=F.Cache(TEXT("Equal"),No);
    auto* Identity=F.Cache(TEXT("Identity"),No);
    auto* Loop=F.Each(F.Field(GI,UGameInstance::StaticClass(),TEXT("ReferencedObjects")));
    auto* Candidate=F.Cast(FindPin(Loop,TEXT("Array Element")),Proof);
    F.Branch(F.IsValid(Candidate));
    auto* Class=F.Call(UGameplayStatics::StaticClass(),TEXT("GetObjectClass"));
    Connect(Candidate,FindPin(Class,TEXT("Object")));
    auto* Exact=F.Call(UKismetMathLibrary::StaticClass(),TEXT("EqualEqual_ClassClass"));
    Connect(Class->GetReturnValuePin(),FindPin(Exact,TEXT("A")));FindPin(Exact,TEXT("B"))->DefaultObject=Proof;
    F.Branch(Exact->GetReturnValuePin());
    auto* Outer=F.Call(UKismetSystemLibrary::StaticClass(),TEXT("GetOuterObject"));
    Connect(Candidate,FindPin(Outer,TEXT("Object")));F.Branch(F.Same(Outer->GetReturnValuePin(),GI));
    auto* Same=F.Call(Proof,TEXT("DOR_SameTransport"));Connect(Candidate,FindPin(Same,UEdGraphSchema_K2::PN_Self));Connect(Net,FindPin(Same,TEXT("Candidate")));
    auto* SamePeer=F.TextEq(F.Field(Candidate,Proof,TEXT("PeerKey")),Peer);
    auto* Relevant=F.Branch(F.Or(SamePeer,Same->GetReturnValuePin()));
    F.Set(F.Variable(Seen),Yes);
    F.Set(F.Variable(Live),F.IsValid(F.Field(Candidate,Proof,TEXT("Transport"))));
    F.Set(F.Variable(Equal),Same->GetReturnValuePin());
    F.Set(F.Variable(Identity),F.And(SamePeer,F.And(F.TextEq(F.Field(Candidate,Proof,TEXT("HostKey")),Host),F.TextEq(F.Field(Candidate,Proof,TEXT("BuildTag")),Version))));
    F.Set(F.Variable(Match),F.And(Identity,F.And(Live,Equal)));
    // Consume before spawning, including when replacing a superseded identity.
    auto* Clear=F.Call(Proof,TEXT("DOR_Remember"));Connect(Candidate,FindPin(Clear,UEdGraphSchema_K2::PN_Self));
    F.Put(Candidate,Proof,TEXT("PeerKey"),F.Str(TEXT("")));
    F.Merge(Relevant->GetElsePin());
    F.Branch(F.Not(F.IsValid(F.Field(Candidate,Proof,TEXT("Transport")))));
    F.Set(F.Variable(Free),Candidate);
    F.Tail=FindPin(Loop,TEXT("Completed"));

    auto* Remember=F.Branch(Save);
    F.QuietRequire(F.At(F.Get(TEXT("ConnectionReady")),I));
    auto* Create=F.Branch(F.Not(F.IsValid(Free)));
    auto* New=AddNode<UK2Node_GenericCreateObject>(F.G,0,0);New->AllocateDefaultPins();New->GetClassPin()->DefaultObject=Proof;New->ReconstructNode();
    Connect(GI,New->GetOuterPin());F.Run(New);F.Set(F.Variable(Free),New->GetResultPin());F.QuietRequire(F.IsValid(Free));
    auto* Register=F.Call(Proof,TEXT("DOR_RegisterProof"));Connect(Free,FindPin(Register,UEdGraphSchema_K2::PN_Self));Connect(GI,FindPin(Register,TEXT("Instance")));
    F.QuietRequire(Register->GetReturnValuePin());F.Merge(Create->GetElsePin());
    F.Put(Free,Proof,TEXT("HostKey"),Host);F.Put(Free,Proof,TEXT("PeerKey"),Peer);F.Put(Free,Proof,TEXT("BuildTag"),Version);
    auto* Store=F.Call(Proof,TEXT("DOR_Remember"));Connect(Free,FindPin(Store,UEdGraphSchema_K2::PN_Self));Connect(Net,FindPin(Store,TEXT("Candidate")));
    F.Return(Store->GetReturnValuePin());
    F.Tail=Remember->GetElsePin();
    auto* Level=F.Call(UGameplayStatics::StaticClass(),TEXT("GetCurrentLevelName"));
    auto* Line=F.Join(F.Str(TEXT("[DOR-CONNECTION]|stage=travel-decision|level=")),Level->GetReturnValuePin());
    Line=F.Join(F.Join(Line,F.Str(TEXT("|key="))),Peer);
    auto Add=[&](const TCHAR* Name,UEdGraphPin* Value){Line=F.Join(F.Join(Line,F.Str(Name)),F.Text(Value,TEXT("Conv_BoolToString")));};
    Add(TEXT("|seen="),Seen);Add(TEXT("|live="),Live);Add(TEXT("|sameNet="),Equal);Add(TEXT("|identity="),Identity);
    Add(TEXT("|trust="),F.Get(TEXT("ConnectionTrustPeers")));Add(TEXT("|direct="),F.Or(Match,F.Get(TEXT("ConnectionTrustPeers"))));
    DORNormalReceipt(F,Line,true);
    F.Return(Match);F.Compile();return Safety->Status!=BS_Error;
}
