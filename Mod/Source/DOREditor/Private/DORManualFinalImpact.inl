const TCHAR* DOR581Leaf = TEXT("/Game/DualOverclockReward/AdaptedLeaves/GrenadeLauncher/UPG_DOR581_Projectile");
const TCHAR* DOR581SpeedLeaf = TEXT("/Game/DualOverclockReward/AdaptedLeaves/GrenadeLauncher/UPG_DOR581_Speed");
const TCHAR* DOR582Leaf = TEXT("/Game/DualOverclockReward/AdaptedLeaves/GrenadeLauncher/UPG_DOR582_Projectile");
const TCHAR* DORManualImpactCompileParent = TEXT("/Game/DORManualImpactCompileOnly/PRJ_GrenadeLauncher");
const TCHAR* DORMiniNukeCloud = TEXT("/Game/WeaponsNTools/GrenadeLauncher/BP_MiniNuke_RadiationCloud.BP_MiniNuke_RadiationCloud_C");
const FName DOR581Notify(TEXT("DOR_AllManualNuke"));

UBlueprint* DORManualImpactParent(UClass* Master, UScriptStruct* StuckImpact)
{
    auto* Projectile = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.Projectile"));
    auto* ProjectileBase = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.ProjectileBase"));
    auto* Damage = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.DamageComponent"));
    if (!Projectile || !ProjectileBase || !Damage || !Projectile->IsChildOf(ProjectileBase)) return nullptr;
    auto* Parent = CreateObjectBlueprint(DORManualImpactCompileParent, TEXT("PRJ_GrenadeLauncher"), Projectile);
    if (!Parent) return nullptr;
    if (auto* UCS = FindFunctionGraph(Parent, TEXT("UserConstructionScript")))
        FBlueprintEditorUtils::RemoveGraph(Parent, UCS, EGraphRemoveFlags::MarkTransient);
    AddTypedVariable(Parent, TEXT("Damage"), MakeObjectPinType(Damage));
    AddTypedVariable(Parent, TEXT("IsManualDetonationType"), MakeBoolPinType());
    auto* Explosion = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.ProjectileExplosion"));
    if (!Explosion) return nullptr;
    AddTypedVariable(Parent, TEXT("ProjectileExplosionMiniNuke"), MakeObjectPinType(Explosion));
    for (auto Key : {TEXT("ManualDetonationDamageTime"), TEXT("ManualDetonationDamageBonus"), TEXT("ManualDetonationRadiusBonus")})
        AddTypedVariable(Parent, Key, MakeFloatPinType());
    if (StuckImpact)
    {
        AddTypedVariable(Parent, TEXT("IsHyper"), MakeBoolPinType());
        AddTypedVariable(Parent, TEXT("StuckImpact"), MakeStructPinType(StuckImpact));
    }
    for (const FName Name : {FName(TEXT("DOR_CompileImpactSignature")), FName(TEXT("SetDamageBonusForManualDetonation"))})
    {
        FDOROrdinaryGraph F(Parent, Name, Master);
        F.VoidResult = true;
        F.Done();
        F.Compile();
    }
    if (!DOR578Event(Parent, ProjectileBase, TEXT("OnImpacted"), TEXT("DOR_CompileImpactSignature")) ||
        !SaveBlueprint(Parent)) return nullptr;
    auto* Stage = Parent->GeneratedClass->FindFunctionByName(TEXT("SetDamageBonusForManualDetonation"));
    return Stage && !Stage->HasAnyFunctionFlags(FUNC_Final | FUNC_Static | FUNC_Native) ? Parent : nullptr;
}

UEdGraphPin* DORFindRadiationClouds(FDOROrdinaryGraph& F)
{
    auto* ActorClass = AddNode<UK2Node_ClassDynamicCast>(F.G, 0, 0);
    ActorClass->TargetType = AActor::StaticClass();
    ActorClass->SetPurity(true);
    ActorClass->AllocateDefaultPins();
    Connect(DOR578LoadStockClass(F, DORMiniNukeCloud), ActorClass->GetCastSourcePin());
    auto* All = F.Call(UGameplayStatics::StaticClass(), TEXT("GetAllActorsOfClass"));
    Connect(ActorClass->GetCastResultPin(), FindPin(All, TEXT("ActorClass")));
    return FindPin(All, TEXT("OutActors"));
}

bool DORManualFinalPrep(UBlueprint* BP, UClass* Master, UClass* Damage, bool bNuke)
{
    if (!bNuke && !DORManualReticle::Add(BP, Master, false)) return false;
    const FName Radius(TEXT("DamageRadius"));
    FDOROrdinaryGraph F(BP, TEXT("DOR_PrepareManualFinalImpact"), Master);
    F.Input(TEXT("Hit"), MakeStructPinType(TBaseStructure<FHitResult>::Get()));
    auto* Self = SelfPin(F.G, 0, 100);
    if (!bNuke)
    {
        auto* Manual = F.Branch(F.Get(TEXT("IsManualDetonationType")));
        F.Tail = Manual->GetElsePin();
        F.Return(nullptr, TEXT("true"));
        F.Tail = Manual->GetThenPin();
    }
    // A real stick returns before this event. Both tap impacts and synthetic
    // releases are terminal. Consume once on each local projectile instance.
    F.QuietRequire(F.Not(F.Get(TEXT("ManualFinalConsumed"))));
    F.Set(TEXT("ManualFinalConsumed"), nullptr, TEXT("true"));
    F.Self(DORManualReticle::Reset);
    auto* Authority = F.Branch(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Self));
    F.Tail = Authority->GetElsePin();
    F.Return(nullptr, bNuke ? TEXT("false") : TEXT("true"));
    F.Tail = Authority->GetThenPin();
    auto* LiveDamage = F.Get(TEXT("Damage"));
    if (bNuke)
    {
        F.Set(TEXT("RadiationRadiusScale"), F.Float(1.f));
        F.Set(TEXT("TerminalRadius"), F.Float(0.f));
    }
    auto* CanStage = F.Branch(bNuke ? F.IsValid(LiveDamage) : F.And(F.IsValid(LiveDamage), F.Get(TEXT("IsHyper"))));
    F.Tail = CanStage->GetElsePin();
    F.Return(nullptr, TEXT("true"));
    F.Tail = CanStage->GetThenPin();

    const FName Radial(TEXT("RadialDamage"));
    auto* Original = F.Cache(TEXT("UnstagedValue"), F.Field(LiveDamage, Damage, Radial));
    if (bNuke)
    {
        // Terminal dispatch and the reticle use the same activation clock.
        // Match the stock <= one interval, < two intervals, >= two branches.
        // The nuke branch bypasses the ordinary grenade's bonus function.
        auto* Base = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.ProjectileBase"));
        auto* Age = F.Cache(TEXT("ReleaseAge"), F.Read(Base, TEXT("GetGameTimeSinceActivation"), Self));
        auto* Interval = F.Get(TEXT("ManualDetonationDamageTime"));
        auto* Steps = F.Cache(TEXT("Steps"), F.Float(0.f));
        auto* Hold = F.Branch(F.And(F.Math(TEXT("Greater_FloatFloat"), Interval, F.Float(0.f)),
            F.Math(TEXT("Greater_FloatFloat"), Age, Interval)));
        F.Set(F.Variable(Steps), F.Float(1.f));
        auto* Full = F.Branch(F.Math(TEXT("GreaterEqual_FloatFloat"), Age,
            F.Math(TEXT("Multiply_FloatFloat"), Interval, F.Float(2.f))));
        F.Set(F.Variable(Steps), F.Float(2.f));
        F.Merge(Full->GetElsePin());
        F.Merge(Hold->GetElsePin());
        auto* Start = F.Cache(TEXT("BaseRadius"), F.Field(LiveDamage, Damage, Radius));
        auto Staged = [&](UEdGraphPin* Value, FName Key) {
            return F.Math(TEXT("Add_FloatFloat"), Value, F.Math(TEXT("Multiply_FloatFloat"), Steps, F.Get(Key)));
        };
        F.Put(LiveDamage, Damage, Radial, Staged(Original, TEXT("ManualDetonationDamageBonus")));
        F.Put(LiveDamage, Damage, Radius, Staged(Start, TEXT("ManualDetonationRadiusBonus")));
        F.Set(TEXT("TerminalRadius"), F.Field(LiveDamage, Damage, Radius));
        auto* Positive = F.Branch(F.Math(TEXT("Greater_FloatFloat"), Start, F.Float(0.f)));
        F.Set(TEXT("RadiationRadiusScale"), F.Math(TEXT("Divide_FloatFloat"), F.Field(LiveDamage, Damage, Radius), Start));
        F.Merge(Positive->GetElsePin());
    }
    else
    {
        F.Self(TEXT("SetDamageBonusForManualDetonation"));
        auto* StagedValue = F.Field(LiveDamage, Damage, Radial);
        // The stock stage adds 70 radial damage per step. Use the exact
        // resulting stage from the authority's native impact clock.
        auto* Delta = F.Math(TEXT("Subtract_FloatFloat"), StagedValue, Original);
        auto* Scale = F.Math(TEXT("Add_FloatFloat"), F.Float(1.f),
            F.Math(TEXT("Multiply_FloatFloat"), Delta, F.Float(0.35f / 70.f)));
        F.Set(TEXT("FinalDirectScale"), Scale);
    }
    F.Return(nullptr, TEXT("true"));
    F.Compile();
    return BP->Status != BS_Error;
}



#include "DORManualRadiationEdge.inl"

bool DOR581DefineCloudScale(UBlueprint* BP, UClass* Master)
{
    auto* Dust = DOR581CreateSparkles();
    if (!Dust) return false;

    {
        // Both views receive the same terminal hit and ratio before the
        // parent's single SpawnEffects. Neither carve nor sound is scaled.
        FDOROrdinaryGraph F(BP, TEXT("DOR_SizeManualNuke"), Master);
        auto* Hit = F.Input(TEXT("Hit"), MakeStructPinType(TBaseStructure<FHitResult>::Get()));
        auto* Ratio = F.Input(TEXT("Ratio"), MakeFloatPinType());
        auto* Radius = F.Input(TEXT("BlastRadius"), MakeFloatPinType());
        F.QuietRequire(F.Not(F.Get(TEXT("NukePlayed"))));
        F.Set(TEXT("NukePlayed"), nullptr, TEXT("true"));
        F.Set(TEXT("DoOnImpact"), nullptr, TEXT("true"));
        F.Self(DORManualReticle::Reset);
        F.Set(TEXT("RadiationRadiusScale"), Ratio);
        F.Set(TEXT("TerminalRadius"), Radius);
        auto* Break = F.Call(UGameplayStatics::StaticClass(), TEXT("BreakHitResult"));
        Connect(Hit, FindPin(Break, TEXT("Hit")));
        F.Set(TEXT("ReleaseLocation"), FindPin(Break, TEXT("Location")));
        auto* Explosion = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.ProjectileExplosion"));
        auto* Scaled = LoadObject<UScriptStruct>(nullptr, TEXT("/Script/FSD.ScaledEffect"));
        auto* Cascade = LoadObject<UClass>(nullptr, TEXT("/Script/Engine.ParticleSystem"));
        auto* FX = LoadObject<UClass>(nullptr, TEXT("/Script/Engine.FXSystemComponent"));
        if (!Explosion || !Scaled || !Cascade || !FX) return false;
        auto* Flash = F.Get(TEXT("ProjectileExplosionMiniNuke"));
        F.Set(TEXT("BlastEmitterReady"), nullptr, TEXT("false"));
        F.Set(TEXT("BlastScale"), F.Float(0.f));
        auto* Have = F.Branch(F.IsValid(Flash));
        auto* Effect = F.Field(Flash, Explosion, TEXT("ExplosionEffect"));
        auto* Parts = F.Break(Effect, Scaled);
        auto* Asset = F.Cast(FindPin(Parts, TEXT("ParticleSystem")), Cascade);
        F.Set(TEXT("BlastScale"), FindPin(Parts, TEXT("Scale")));
        // Stock SpawnEffects sets scale after autoactivation. Give charged
        // Cascade bursts their transform and radius before their first tick.
        auto* Charged = F.Branch(F.And(F.IsValid(Asset), F.Math(TEXT("Greater_FloatFloat"), Ratio, F.Float(1.f))));
        auto* Size = F.Cache(TEXT("InitialSize"), F.Math(TEXT("Multiply_FloatFloat"), F.Get(TEXT("BlastScale")), Ratio));
        auto* Uniform = F.Call(UKismetMathLibrary::StaticClass(), TEXT("MakeVector"));
        for (auto Axis : {TEXT("X"), TEXT("Y"), TEXT("Z")}) Connect(Size, FindPin(Uniform, Axis));
        auto* Up = F.Call(UKismetMathLibrary::StaticClass(), TEXT("MakeRotator"));
        FindPin(Up, TEXT("Pitch"))->DefaultValue = TEXT("90");
        auto* Spawn = F.Call(UGameplayStatics::StaticClass(), TEXT("SpawnEmitterAtLocation"));
        if (!Connect(Asset, FindPin(Spawn, TEXT("EmitterTemplate"))) ||
            !Connect(F.Get(TEXT("ReleaseLocation")), FindPin(Spawn, TEXT("Location"))) ||
            !Connect(Up->GetReturnValuePin(), FindPin(Spawn, TEXT("Rotation"))) ||
            !Connect(Uniform->GetReturnValuePin(), FindPin(Spawn, TEXT("Scale")))) return false;
        FindPin(Spawn, TEXT("bAutoActivateSystem"))->DefaultValue = TEXT("false");
        FindPin(Spawn, TEXT("bAutoDestroy"))->DefaultValue = TEXT("true");
        auto* Emitter = Spawn->GetReturnValuePin();
        auto* Valid = F.Branch(F.IsValid(Emitter));
        auto* SetRadius = F.Call(FX, TEXT("SetFloatParameter"));
        if (!Connect(Emitter, FindPin(SetRadius, UEdGraphSchema_K2::PN_Self)) ||
            !Connect(Radius, FindPin(SetRadius, TEXT("Param")))) return false;
        FindPin(SetRadius, TEXT("ParameterName"))->DefaultValue = TEXT("ExplosionRadius");
        auto* Activate = F.Call(UActorComponent::StaticClass(), TEXT("Activate"));
        if (!Connect(Emitter, FindPin(Activate, UEdGraphSchema_K2::PN_Self))) return false;
        F.Set(TEXT("BlastEmitterReady"), nullptr, TEXT("true"));
        F.Set(TEXT("BlastScale"), Size);
        // Only this instance relinquishes the particle. The stock impact
        // still handles sound, carve, gameplay payload and the cloud once.
        auto* Empty = F.Cache(TEXT("EmptyEmitter"), nullptr, TEXT(""), MakeObjectPinType(Cascade));
        F.Put(Flash, Explosion, TEXT("ExplosionEffect"), F.Patch(Effect, Scaled, {{TEXT("ParticleSystem"), Empty}}));
        F.Merge(Valid->GetElsePin());
        F.Merge(Charged->GetElsePin());
        F.Merge(Have->GetElsePin());
        F.Set(TEXT("PreviousClouds"), DORFindRadiationClouds(F));
        F.Done();
        F.Compile();
    }
    FDOROrdinaryGraph F(BP, TEXT("DOR_ScaleManualRadiation"), Master);
    F.VoidResult = true;
    auto* Self = SelfPin(F.G, 0, 100);
    auto* MatchCount = F.Cache(TEXT("MatchCount"), F.Int(0));
    auto* CloudActor = F.Cache(TEXT("CloudActor"), nullptr, TEXT(""), MakeObjectPinType(AActor::StaticClass()));
    auto* Before = F.Get(TEXT("PreviousClouds"));
    auto* Loop = F.Each(DORFindRadiationClouds(F));
    auto* Candidate = FindPin(Loop, TEXT("Array Element"));
    auto* SameLocation = F.Call(UKismetMathLibrary::StaticClass(), TEXT("EqualEqual_VectorVector"));
    Connect(F.Get(TEXT("ReleaseLocation")), FindPin(SameLocation, TEXT("A")));
    Connect(F.Read(AActor::StaticClass(), TEXT("K2_GetActorLocation"), Candidate), FindPin(SameLocation, TEXT("B")));
    FindPin(SameLocation, TEXT("ErrorTolerance"))->DefaultValue = TEXT("1");
    auto* SameOwner = F.Same(F.Read(AActor::StaticClass(), TEXT("GetOwner"), Self),
        F.Read(AActor::StaticClass(), TEXT("GetOwner"), Candidate));
    auto* SameInstigator = F.Same(F.Read(AActor::StaticClass(), TEXT("GetInstigator"), Self),
        F.Read(AActor::StaticClass(), TEXT("GetInstigator"), Candidate));
    auto* Match = F.Branch(F.And(F.IsValid(Candidate), F.And(F.Not(F.Contains(Before, Candidate)),
        F.And(SameLocation->GetReturnValuePin(), F.And(SameOwner, SameInstigator)))));
    F.Set(F.Variable(MatchCount), F.Math(TEXT("Add_IntInt"), MatchCount, F.Int(1)));
    F.Set(F.Variable(CloudActor), Candidate);
    F.Merge(Match->GetElsePin());
    F.Tail = FindPin(Loop, TEXT("Completed"));
    F.Array(TEXT("Array_Clear"), Before);
    auto* Found = F.Branch(F.And(F.Eq(MatchCount, F.Int(1)), F.IsValid(CloudActor)));
    // Uniform root scale preserves the original timeline's sphere sizes,
    // native overlaps, lifetime, and initial replicated actor transform.
    auto* Scale = F.Math(TEXT("Multiply_VectorFloat"),
        F.Read(AActor::StaticClass(), TEXT("GetActorScale3D"), CloudActor), F.Get(TEXT("RadiationRadiusScale")));
    auto* SetScale = F.Call(AActor::StaticClass(), TEXT("SetActorScale3D"));
    if (!Connect(CloudActor, FindPin(SetScale, UEdGraphSchema_K2::PN_Self)) ||
        !Connect(Scale, FindPin(SetScale, TEXT("NewScale3D")))) return false;
    auto* Root = F.Read(AActor::StaticClass(), TEXT("K2_GetRootComponent"), CloudActor);
    auto* Server = F.Branch(F.And(F.IsValid(Root), F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Self)));
    auto* Net = F.Call(UActorComponent::StaticClass(), TEXT("SetIsReplicated"));
    Connect(Root, FindPin(Net, UEdGraphSchema_K2::PN_Self));
    FindPin(Net, TEXT("ShouldReplicate"))->DefaultValue = TEXT("true");
    auto* Update = F.Call(AActor::StaticClass(), TEXT("ForceNetUpdate"));
    Connect(CloudActor, FindPin(Update, UEdGraphSchema_K2::PN_Self));
    F.Merge(Server->GetElsePin());
    auto* Sphere = F.Component(CloudActor, USphereComponent::StaticClass());
    auto* Have = F.Branch(F.IsValid(Sphere));
    DOR581UseSparkles(F, Dust, CloudActor, F.Get(TEXT("RadiationRadiusScale")));
    F.Merge(Have->GetElsePin());
    F.Merge(Found->GetElsePin());
    F.Set(F.Variable(CloudActor), nullptr);
    F.Done();
    F.Compile();
    return BP->Status != BS_Error;
}

bool DORManualImpactOverride(UBlueprint* BP, UBlueprint* Parent, FName After, bool bHyper)
{
    const FName ImpactName(TEXT("OnImpacted"));
    auto* ParentImpact = Parent->GeneratedClass->FindFunctionByName(ImpactName);
    if (!ParentImpact || ParentImpact->GetOuter() != Parent->GeneratedClass) return false;
    auto* G = FBlueprintEditorUtils::FindEventGraph(BP);
    UK2Node_CustomEvent* Nuke = nullptr;
    if (!bHyper)
    {
        Nuke = AddCustomEvent(G, DOR581Notify, FUNC_Net | FUNC_NetReliable | FUNC_NetMulticast | FUNC_BlueprintCallable, 0, 360);
        Nuke->CreateUserDefinedPin(TEXT("TerminalHit"), MakeStructPinType(TBaseStructure<FHitResult>::Get()), EGPD_Output);
        Nuke->CreateUserDefinedPin(TEXT("Predicted"), MakeBoolPinType(), EGPD_Output);
        Nuke->CreateUserDefinedPin(TEXT("Ratio"), MakeFloatPinType(), EGPD_Output);
        Nuke->CreateUserDefinedPin(TEXT("BlastRadius"), MakeFloatPinType(), EGPD_Output);
        Nuke->ReconstructNode();
        DORPublishSignature(BP);
    }
    auto* Event = AddNode<UK2Node_Event>(G, 0, 0);
    Event->EventReference.SetExternalMember(ImpactName, Parent->GeneratedClass);
    Event->bOverrideFunction = true;
    Event->AllocateDefaultPins();
    auto* Prep = AddSelfCall(G, TEXT("DOR_PrepareManualFinalImpact"), 320, 0);
    auto* Gate = AddNode<UK2Node_IfThenElse>(G, 640, 0);
    Gate->AllocateDefaultPins();
    auto* Original = AddNode<UK2Node_CallParentFunction>(G, 960, 0);
    Original->SetFromFunction(ParentImpact);
    Original->AllocateDefaultPins();
    if (!Connect(FindPin(Event, UEdGraphSchema_K2::PN_Then), Prep->GetExecPin()) ||
        !Connect(FindPin(Event, TEXT("HitResult")), FindPin(Prep, TEXT("Hit"))) ||
        !Connect(Prep->GetThenPin(), Gate->GetExecPin()) ||
        !Connect(Prep->GetReturnValuePin(), Gate->GetConditionPin())) return false;
    auto* Hit = FindPin(Event, TEXT("HitResult"));
    auto* Predicted = FindPin(Event, TEXT("PredictedImpact"));
    auto* Next = Gate->GetThenPin();
    if (bHyper)
    {
        auto* Restore = AddSelfCall(G, TEXT("DOR_RestoreHyperHit"), 880, 0);
        if (!Connect(Next, Restore->GetExecPin()) || !Connect(Hit, FindPin(Restore, TEXT("ReleaseHit"))))
            return false;
        Hit = Restore->GetReturnValuePin();
        Next = Restore->GetThenPin();
    }
    else
    {
        auto* Send = AddSelfCall(G, DOR581Notify, 960, 0);
        auto* Ratio = AddVariableGet(G, TEXT("RadiationRadiusScale"), 640, 180);
        auto* Radius = AddVariableGet(G, TEXT("TerminalRadius"), 640, 240);
        if (!Connect(Next, Send->GetExecPin()) || !Connect(Hit, FindPin(Send, TEXT("TerminalHit"))) ||
            !Connect(Predicted, FindPin(Send, TEXT("Predicted"))) ||
            !Connect(Radius->GetValuePin(), FindPin(Send, TEXT("BlastRadius"))) ||
            !Connect(Ratio->GetValuePin(), FindPin(Send, TEXT("Ratio")))) return false;
        Hit = FindPin(Nuke, TEXT("TerminalHit"));
        Predicted = FindPin(Nuke, TEXT("Predicted"));
        auto* Size = AddSelfCall(G, TEXT("DOR_SizeManualNuke"), 320, 360);
        auto* Once = AddNode<UK2Node_IfThenElse>(G, 640, 360);
        Once->AllocateDefaultPins();
        if (!Connect(FindPin(Nuke, UEdGraphSchema_K2::PN_Then), Size->GetExecPin()) ||
            !Connect(FindPin(Nuke, TEXT("BlastRadius")), FindPin(Size, TEXT("BlastRadius"))) ||
            !Connect(Hit, FindPin(Size, TEXT("Hit"))) || !Connect(FindPin(Nuke, TEXT("Ratio")), FindPin(Size, TEXT("Ratio"))) ||
            !Connect(Size->GetThenPin(), Once->GetExecPin()) || !Connect(Size->GetReturnValuePin(), Once->GetConditionPin())) return false;
        Next = Once->GetThenPin();
    }
    return Connect(Predicted, FindPin(Original, TEXT("PredictedImpact"))) &&
        Connect(Next, Original->GetExecPin()) && Connect(Hit, FindPin(Original, TEXT("HitResult"))) &&
        (After.IsNone() || Connect(Original->GetThenPin(), AddSelfCall(G, After, 1280, 0)->GetExecPin()));
}

bool DOR581BuildSecondSpeedContribution()
{
    // Fat Boy and Manual Detonator point to the same stock x0.7 leaf.
    // Emit a distinct native velocity upgrade for the second contribution.
    auto* Type = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.ProjectileUpgrade"));
    auto* Amount = Type ? FindFProperty<FFloatProperty>(Type, TEXT("Amount")) : nullptr;
    auto* Percentage = Type ? FindFProperty<FBoolProperty>(Type, TEXT("IsPercentage")) : nullptr;
    auto* Target = Type ? FindFProperty<FEnumProperty>(Type, TEXT("UpgradeType")) : nullptr;
    if (!Amount || !Percentage || !Target) return false;
    const int64 Velocity = Target->GetEnum()->GetValueByNameString(TEXT("EProjectileUpgrade::Velocity"));
    if (Velocity != 0) return false;
    DeleteGeneratedFile(DOR581SpeedLeaf);
    auto* Package = CreatePackage(DOR581SpeedLeaf);
    auto* Leaf = NewObject<UItemUpgrade>(Package, Type, TEXT("UPG_DOR581_Speed"), RF_Public | RF_Standalone);
    if (!Leaf) return false;
    Amount->SetPropertyValue_InContainer(Leaf, 0.7f);
    Percentage->SetPropertyValue_InContainer(Leaf, true);
    Target->GetUnderlyingProperty()->SetIntPropertyValue(Target->ContainerPtrToValuePtr<void>(Leaf), Velocity);
    FAssetRegistryModule::AssetCreated(Leaf);
    return SaveAsset(Package, Leaf);
}

bool BuildDOR581(UClass* Master, UBlueprint* Parent)
{
    auto* Damage = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.DamageComponent"));
    const FString Name = TEXT("PRJ_DOR581_ManualFatBoy");
    auto* BP = CreateObjectBlueprint(FString(RuntimeRoot) / TEXT("AdaptedProjectiles/GrenadeLauncher") / Name, Name, Parent->GeneratedClass);
    if (!BP || !Damage) return false;
    if (auto* UCS = FindFunctionGraph(BP, TEXT("UserConstructionScript")))
        FBlueprintEditorUtils::RemoveGraph(BP, UCS, EGraphRemoveFlags::MarkTransient);
    auto ActorArray = MakeObjectPinType(AActor::StaticClass());
    ActorArray.ContainerType = EPinContainerType::Array;
    AddTypedVariable(BP, TEXT("PreviousClouds"), ActorArray);
    AddTypedVariable(BP, TEXT("ManualFinalConsumed"), MakeBoolPinType());
    AddTypedVariable(BP, TEXT("NukePlayed"), MakeBoolPinType());
    AddTypedVariable(BP, TEXT("BlastEmitterReady"), MakeBoolPinType());
    AddTypedVariable(BP, TEXT("BlastScale"), MakeFloatPinType());
    AddTypedVariable(BP, TEXT("TerminalRadius"), MakeFloatPinType());
    AddTypedVariable(BP, TEXT("RadiationRadiusScale"), MakeFloatPinType());
    AddTypedVariable(BP, TEXT("ReleaseLocation"), MakeStructPinType(TBaseStructure<FVector>::Get()));
    FKismetEditorUtilities::CompileBlueprint(BP);
    return DORManualReticle::Add(BP, Master, false) && DOR581DefineCloudScale(BP, Master) &&
        DORManualFinalPrep(BP, Master, Damage, true) &&
        DORManualImpactOverride(BP, Parent, TEXT("DOR_ScaleManualRadiation"), false) && SaveBlueprint(BP) &&
        DORBuildPGLProjectileSwitch(DOR581Leaf, BP->GeneratedClass) && DOR581BuildSecondSpeedContribution();
}

bool DOR582DefineReleaseHit(UBlueprint* BP, UClass* Master, UClass* Damage, UScriptStruct* StuckImpact)
{
    auto* Health = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.HealthComponentBase"));
    auto* EnemyHealth = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.EnemyHealthComponent"));
    if (!Health || !EnemyHealth || !EnemyHealth->IsChildOf(Health)) return false;
    const auto HitType = MakeStructPinType(TBaseStructure<FHitResult>::Get());
    FDOROrdinaryGraph F(BP, TEXT("DOR_RestoreHyperHit"), Master);
    auto* ReleaseHit = F.Input(TEXT("ReleaseHit"), HitType);
    auto* Self = SelfPin(F.G, 0, 100);
    auto ReturnReleaseUnless = [&](UEdGraphPin* Condition)
    {
        auto* Check = F.Branch(Condition);
        F.Tail = Check->GetElsePin();
        F.Return(ReleaseHit);
        F.Tail = Check->GetThenPin();
    };
    ReturnReleaseUnless(F.And(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Self),
        F.Get(TEXT("HasDirectSnapshot"))));
    auto* LiveDamage = F.Get(TEXT("Damage"));
    ReturnReleaseUnless(F.IsValid(LiveDamage));
    ReturnReleaseUnless(F.Get(TEXT("IsHyper")));

    auto* Break = F.Call(UGameplayStatics::StaticClass(), TEXT("BreakHitResult"));
    if (!Connect(ReleaseHit, FindPin(Break, TEXT("Hit")))) return false;
    auto* Tap = F.Branch(FindPin(Break, TEXT("bBlockingHit")));
    F.Put(LiveDamage, Damage, TEXT("Damage"), F.Get(TEXT("UnstagedDirectDamage")));
    F.Return(ReleaseHit);
    F.Tail = Tap->GetElsePin();

    // The native authority stick handler owns this once-only snapshot and
    // records the original component, PhysMat, and skeletal bone index.
    auto* Stored = F.Break(F.Get(TEXT("StuckImpact")), StuckImpact);
    auto* Actor = FindPin(Stored, TEXT("Actor"));
    auto* Component = FindPin(Stored, TEXT("Component"));
    auto* BoneIndex = FindPin(Stored, TEXT("BoneIndex"));
    auto* PhysMat = FindPin(Stored, TEXT("PhysMat"));
    if (!Actor || !Component || !BoneIndex || !PhysMat) return false;
    ReturnReleaseUnless(F.And(F.IsValid(Actor), F.IsValid(Component)));
    ReturnReleaseUnless(F.Same(Actor, F.Read(UActorComponent::StaticClass(), TEXT("GetOwner"), Component)));
    auto* LiveHealth = F.Cache(TEXT("LiveHealth"), F.Component(Actor, EnemyHealth));
    ReturnReleaseUnless(F.IsValid(LiveHealth));
    ReturnReleaseUnless(F.Read(Health, TEXT("IsAlive"), LiveHealth));

    FEdGraphPinType BoneType;
    BoneType.PinCategory = UEdGraphSchema_K2::PC_Name;
    auto* Bone = F.Cache(TEXT("BoneName"), nullptr, TEXT("None"), BoneType);
    auto* HasBone = F.Branch(F.Greater(BoneIndex, F.Int(-1)));
    auto* Mesh = F.Cast(Component, USkinnedMeshComponent::StaticClass());
    ReturnReleaseUnless(F.IsValid(Mesh));
    auto* GetBone = F.Call(USkinnedMeshComponent::StaticClass(), TEXT("GetBoneName"));
    Connect(Mesh, FindPin(GetBone, UEdGraphSchema_K2::PN_Self));
    Connect(BoneIndex, FindPin(GetBone, TEXT("BoneIndex")));
    F.Set(F.Variable(Bone), GetBone->GetReturnValuePin());
    auto* None = F.Call(UKismetMathLibrary::StaticClass(), TEXT("NotEqual_NameName"));
    Connect(Bone, FindPin(None, TEXT("A")));
    FindPin(None, TEXT("B"))->DefaultValue = TEXT("None");
    ReturnReleaseUnless(None->GetReturnValuePin());
    F.Merge(HasBone->GetElsePin());

    auto* Restore = F.Call(UGameplayStatics::StaticClass(), TEXT("MakeHitResult"));
    for (FName Pin : {FName(TEXT("Location")), FName(TEXT("ImpactPoint")), FName(TEXT("Normal")),
                      FName(TEXT("ImpactNormal")), FName(TEXT("TraceStart")), FName(TEXT("TraceEnd"))})
        if (!Connect(FindPin(Break, Pin), FindPin(Restore, Pin))) return false;
    if (!Connect(Actor, FindPin(Restore, TEXT("HitActor"))) ||
        !Connect(Component, FindPin(Restore, TEXT("HitComponent"))) ||
        !Connect(PhysMat, FindPin(Restore, TEXT("PhysMat"))) ||
        !Connect(Bone, FindPin(Restore, TEXT("HitBoneName")))) return false;
    F.Put(LiveDamage, Damage, TEXT("Damage"),
        F.Math(TEXT("Multiply_FloatFloat"), F.Get(TEXT("UnstagedDirectDamage")), F.Get(TEXT("FinalDirectScale"))));
    F.Return(Restore->GetReturnValuePin());
    F.Compile();
    return BP->Status != BS_Error;
}

bool BuildDOR582(UClass* Master, UBlueprint* Parent, UScriptStruct* StuckImpact)
{
    auto* Damage = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.DamageComponent"));
    auto* ProjectileBase = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.ProjectileBase"));
    const FString Name = TEXT("PRJ_DOR582_ManualHyper");
    auto* BP = CreateObjectBlueprint(FString(RuntimeRoot) / TEXT("AdaptedProjectiles/GrenadeLauncher") / Name, Name, Parent->GeneratedClass);
    if (!BP || !Damage || !ProjectileBase) return false;
    if (auto* UCS = FindFunctionGraph(BP, TEXT("UserConstructionScript")))
        FBlueprintEditorUtils::RemoveGraph(BP, UCS, EGraphRemoveFlags::MarkTransient);
    for (FName Flag : {FName(TEXT("ManualFinalConsumed")), FName(TEXT("HasDirectSnapshot"))})
        AddTypedVariable(BP, Flag, MakeBoolPinType());
    for (FName Number : {FName(TEXT("UnstagedDirectDamage")), FName(TEXT("FinalDirectScale"))})
        AddTypedVariable(BP, Number, MakeFloatPinType());
    FKismetEditorUtilities::CompileBlueprint(BP);
    {
        FDOROrdinaryGraph F(BP, TEXT("DOR_SuppressInitialDirectDamage"), Master);
        F.VoidResult = true;
        F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), SelfPin(F.G, 0, 100)));
        F.QuietRequire(F.Not(F.Get(TEXT("HasDirectSnapshot"))));
        auto* LiveDamage = F.Get(TEXT("Damage"));
        F.QuietRequire(F.IsValid(LiveDamage));
        F.Set(TEXT("UnstagedDirectDamage"), F.Field(LiveDamage, Damage, TEXT("Damage")));
        F.Set(TEXT("HasDirectSnapshot"), nullptr, TEXT("true"));
        F.Put(LiveDamage, Damage, TEXT("Damage"), nullptr, TEXT("0"));
        F.Done();
        F.Compile();
    }
    return DOR578Event(BP, ProjectileBase, TEXT("OnInitialized"), TEXT("DOR_SuppressInitialDirectDamage")) &&
        DORManualFinalPrep(BP, Master, Damage, false) && DOR582DefineReleaseHit(BP, Master, Damage, StuckImpact) &&
        DORManualImpactOverride(BP, Parent, NAME_None, true) && SaveBlueprint(BP) &&
        DORBuildPGLProjectileSwitch(DOR582Leaf, BP->GeneratedClass);
}

bool BuildDORManualImpactProjectiles(UBlueprint* Master, const TArray<TSharedPtr<FJsonObject>>& Pairs)
{
    const auto* Nuke = Pairs.FindByPredicate([](const TSharedPtr<FJsonObject>& Row){ return Row->HasField(TEXT("manualFatBoy")); });
    const auto* Hyper = Pairs.FindByPredicate([](const TSharedPtr<FJsonObject>& Row){ return Row->HasField(TEXT("manualHyper")); });
    if (!Nuke && !Hyper) return true;
    auto* StuckImpact = Hyper ? FindObject<UScriptStruct>(nullptr, TEXT("/Script/FSD.ProjectileImpact")) : nullptr;
    if (Hyper && !StuckImpact) return false;
    auto* Parent = DORManualImpactParent(Master->GeneratedClass, StuckImpact);
    if (!Parent) return false;
    if (Nuke && ((*Nuke)->GetIntegerField(TEXT("testIndex")) != 581 || (*Nuke)->GetStringField(TEXT("pairId")) != TEXT("4cbf17a6c042e966") ||
        (*Nuke)->GetObjectField(TEXT("manualFatBoy"))->GetStringField(TEXT("leafObjectPath")) !=
            FString(DOR581Leaf) + TEXT(".UPG_DOR581_Projectile") ||
        (*Nuke)->GetObjectField(TEXT("manualFatBoy"))->GetStringField(TEXT("speedLeafObjectPath")) !=
            FString(DOR581SpeedLeaf) + TEXT(".UPG_DOR581_Speed") || !BuildDOR581(Master->GeneratedClass, Parent))) return false;
    if (Hyper && ((*Hyper)->GetIntegerField(TEXT("testIndex")) != 582 || (*Hyper)->GetStringField(TEXT("pairId")) != TEXT("8917692f98ed1aca") ||
        (*Hyper)->GetObjectField(TEXT("manualHyper"))->GetStringField(TEXT("leafObjectPath")) !=
            FString(DOR582Leaf) + TEXT(".UPG_DOR582_Projectile") || !BuildDOR582(Master->GeneratedClass, Parent, StuckImpact))) return false;
    return true;
}
