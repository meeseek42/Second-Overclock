// A surface-only sprite emitter with a live radius. UE4's Cascade cylinder
// transforms spawn offsets using ToMatrixNoScale, even in world space.
UParticleSystem* DOR581CreateSparkles(bool Plasma = false)
{
    const TCHAR* Name = Plasma ? TEXT("P_DOR495_Discharge") : TEXT("P_DOR581_Dust");
    const FString PackageName = FString(Plasma ? TEXT("/Game/DualOverclockReward/AdaptedComponents/ChargeBlaster/") : DOR578Folder) + Name;
    DeleteGeneratedFile(PackageName);
    auto* Package = CreatePackage(*PackageName);
    auto* System = NewObject<UParticleSystem>(Package, Name, RF_Public | RF_Standalone);
    auto* E = NewObject<UParticleSpriteEmitter>(System);
    System->Emitters.Add(E);
    System->LODDistances.SetNumZeroed(1);
    System->LODSettings.SetNum(1);
    if (E->CreateLODLevel(0) != 0 || E->LODLevels.Num() != 1) return nullptr;
    E->SetEmitterName(Plasma ? TEXT("Discharge") : TEXT("DOR581Dust"));
    auto* L = E->LODLevels[0];
    if (!L || !L->SpawnModule || !L->RequiredModule) return nullptr;
    L->RequiredModule->EmitterDuration = 1.f;
    L->RequiredModule->EmitterLoops = 0;
    if (!Plasma)
    {
        L->RequiredModule->SubImages_Horizontal = 2;
        L->RequiredModule->SubImages_Vertical = 2;
        L->RequiredModule->InterpolationMethod = PSUVIM_Random;
    }
    auto Scalar = [](UObject* Owner, float Value)
    {
        auto* D = NewObject<UDistributionFloatConstant>(Owner);
        D->Constant = Value;
        return D;
    };
    auto Vector = [](UObject* Owner, FVector Value)
    {
        auto* D = NewObject<UDistributionVectorConstant>(Owner);
        D->Constant = Value;
        return D;
    };
    auto Range = [](UObject* Owner, float Low, float High)
    {
        auto* D = NewObject<UDistributionFloatUniform>(Owner);
        D->Min = Low;
        D->Max = High;
        return D;
    };
    auto* Lifetime = NewObject<UParticleModuleLifetime>(System);
    auto* Size = NewObject<UParticleModuleSize>(System);
    auto* Color = NewObject<UParticleModuleColorOverLife>(System);
    auto* Alpha = NewObject<UDistributionFloatConstantCurve>(Color);
    Alpha->ConstantCurve.AddPoint(0.f, 0.f);
    Alpha->ConstantCurve.AddPoint(.25f, 1.f);
    Alpha->ConstantCurve.AddPoint(Plasma ? .65f : .75f, 1.f);
    if (!Plasma)
    {
        Alpha->ConstantCurve.AddPoint(.8f, .896f);
        Alpha->ConstantCurve.AddPoint(.867f, .55f);
        Alpha->ConstantCurve.AddPoint(.933f, .176f);
    }
    Alpha->ConstantCurve.AddPoint(1.f, 0.f);
    Color->AlphaOverLife.Distribution = Alpha;
    auto* Radius = NewObject<UDistributionFloatParticleParameter>(System);
    Radius->ParameterName = TEXT("CloudRadius");
    Radius->ParamMode = DPM_Direct;
    if (Plasma)
    {
        L->SpawnModule->Rate.Distribution = Range(L->SpawnModule, 61.2f, 71.4f);
        Lifetime->Lifetime.Distribution = Range(Lifetime, 2.f, 3.f);
        auto* Shrink = NewObject<UParticleModuleSizeMultiplyLife>(System);
        auto* Curve = NewObject<UDistributionVectorConstantCurve>(Shrink);
        Curve->ConstantCurve.AddPoint(0.f, FVector(1.f));
        Curve->ConstantCurve.AddPoint(.5f, FVector(1.f));
        Curve->ConstantCurve.AddPoint(1.f, FVector(.3f));
        Shrink->LifeMultiplier.Distribution = Curve;
        Shrink->MultiplyX = Shrink->MultiplyY = Shrink->MultiplyZ = true;
        Size->StartSize.Distribution = Vector(Size, FVector(18.f));
        auto* Tint = NewObject<UDistributionVectorConstantCurve>(Color);
        Tint->ConstantCurve.AddPoint(0.f, FVector(2.f, .2f, 4.f));
        Tint->ConstantCurve.AddPoint(.58f, FVector(6.f, .45f, 12.f));
        Tint->ConstantCurve.AddPoint(1.f, FVector(4.f, .25f, 7.f));
        Color->ColorOverLife.Distribution = Tint;
        Color->bClampAlpha = false;
        for (auto& P : Alpha->ConstantCurve.Points) P.OutVal *= .55f;
        auto* Sphere = NewObject<UParticleModuleLocationPrimitiveSphere>(System);
        Sphere->StartLocation.Distribution = Vector(Sphere, FVector::ZeroVector);
        Sphere->Velocity = false;
        Sphere->SurfaceOnly = false;
        Radius->Constant = 300.f;
        Sphere->StartRadius.Distribution = Radius;
        auto* Dynamic = NewObject<UParticleModuleParameterDynamic>(System);
        Dynamic->DynamicParams.SetNum(4);
        for (int32 I = 0; I < 4; ++I)
        {
            auto& P = Dynamic->DynamicParams[I];
            P.bSpawnTimeOnly = true;
            P.ValueMethod = EDPV_UserSet;
            P.ParamValue.Distribution = I == 0 ? Range(Dynamic, 2.f, 10.f) :
                I == 3 ? Range(Dynamic, .5f, 5.f) : Range(Dynamic, 0.f, 1.f);
        }
        L->Modules = { Lifetime, Size, Shrink, Color, Sphere, Dynamic };
    }
    else
    {
        L->SpawnModule->Rate.Distribution = Scalar(L->SpawnModule, 600.f);
        Lifetime->Lifetime.Distribution = Range(Lifetime, .5f, 1.f);
        Size->StartSize.Distribution = Vector(Size, FVector(13.f));
        Color->ColorOverLife.Distribution = Vector(Color, FVector(.65f, 1.65f, .38f));
        auto* Velocity = NewObject<UParticleModuleVelocity>(System);
        Velocity->StartVelocity.Distribution = Vector(Velocity, FVector(0.f, 0.f, 23.f));
        Velocity->StartVelocityRadial.Distribution = Scalar(Velocity, 0.f);
        auto* Cylinder = NewObject<UParticleModuleLocationPrimitiveCylinder>(System);
        Cylinder->SurfaceOnly = true;
        Cylinder->Velocity = false;
        Cylinder->StartHeight.Distribution = Scalar(Cylinder, 100.f);
        Cylinder->StartLocation.Distribution = Vector(Cylinder, FVector::ZeroVector);
        Radius->Constant = 800.f;
        Cylinder->StartRadius.Distribution = Radius;
        L->Modules = { Lifetime, Size, Color, Cylinder, Velocity };
    }
    for (auto* Module : L->Modules) Module->LODValidity = 1;
    E->UpdateModuleLists();
    FAssetRegistryModule::AssetCreated(System);
    return SaveAsset(Package, System) ? System : nullptr;
}

void DOR581UseSparkles(FDOROrdinaryGraph& F, UParticleSystem* Dust, UEdGraphPin* Cloud, UEdGraphPin* Ratio)
{
    auto* PSC = UParticleSystemComponent::StaticClass();
    auto* FX = UFXSystemComponent::StaticClass();
    auto* Charged = F.Branch(F.Math(TEXT("Greater_FloatFloat"), Ratio, F.Float(1.f)));
    auto* Original = F.Cache(TEXT("OriginalDust"), F.Component(Cloud, PSC));
    auto* Material = F.Load(TEXT("/Game/Art/StarterContent/Particles/Materials/M_Dust_Particle_Emissive.M_Dust_Particle_Emissive"), UMaterialInterface::StaticClass());
    auto* Have = F.Branch(F.And(F.IsValid(Original), F.IsValid(Material)));
    auto* Add = AddNode<UK2Node_AddComponentByClass>(F.G, 0, 0);
    Add->AllocateDefaultPins();
    FindPin(Add, TEXT("Class"))->DefaultObject = PSC;
    Add->ReconstructNode();
    Connect(Cloud, FindPin(Add, UEdGraphSchema_K2::PN_Self));
    FindPin(Add, TEXT("bManualAttachment"))->DefaultValue = TEXT("false");
    F.Run(Add);
    auto* New = F.Cast(FindPin(Add, UEdGraphSchema_K2::PN_ReturnValue), PSC);
    auto* Created = F.Branch(F.IsValid(New));
    auto* Template = F.Call(PSC, TEXT("SetTemplate"));
    Connect(New, FindPin(Template, UEdGraphSchema_K2::PN_Self));
    FindPin(Template, TEXT("NewTemplate"))->DefaultObject = Dust;
    auto* Assign = F.Call(UPrimitiveComponent::StaticClass(), TEXT("SetMaterial"));
    Connect(New, FindPin(Assign, UEdGraphSchema_K2::PN_Self));
    Connect(Material, FindPin(Assign, TEXT("Material")));
    auto* Parameter = F.Call(FX, TEXT("SetFloatParameter"));
    Connect(New, FindPin(Parameter, UEdGraphSchema_K2::PN_Self));
    FindPin(Parameter, TEXT("ParameterName"))->DefaultValue = TEXT("CloudRadius");
    Connect(F.Math(TEXT("Multiply_FloatFloat"), Ratio, F.Float(800.f)), FindPin(Parameter, TEXT("Param")));
    auto* Activate = F.Call(UActorComponent::StaticClass(), TEXT("Activate"));
    Connect(New, FindPin(Activate, UEdGraphSchema_K2::PN_Self));
    FindPin(Activate, TEXT("bReset"))->DefaultValue = TEXT("true");
    auto* Disable = F.Call(FX, TEXT("SetEmitterEnable"));
    Connect(Original, FindPin(Disable, UEdGraphSchema_K2::PN_Self));
    FindPin(Disable, TEXT("EmitterName"))->DefaultValue = TEXT("Sparkles");
    FindPin(Disable, TEXT("bNewEnableState"))->DefaultValue = TEXT("false");
    F.Merge(Created->GetElsePin());
    F.Merge(Have->GetElsePin());
    F.Merge(Charged->GetElsePin());
}
