// One additional non-replicating AddComponentUpgrade per affected fusion.
// WPN graphs check literal stock OC roots. Restore only their cosmetic writes
// on each local weapon replica, including instances already equipped at attach.
namespace
{
namespace DORPresentation
{
using namespace DORShard;

UClass* Signature(bool bSine)
{
    const FString Name = bSine ? TEXT("WPN_MicrowaveGun") : TEXT("WPN_HeavyParticleCannon");
    auto* Base = Native(bSine ? TEXT("MicrowaveWeapon") : TEXT("HeavyParticleCannon"));
    auto* BP = CreateObjectBlueprint(TEXT("/Game/DORPresentationCompileOnly/") + Name, Name, Base);
    if (!BP) return nullptr;
    if (bSine)
    {
        if (!AddTypedVariable(BP, TEXT("AC_ChargeLevel"), MakeObjectPinType(UAudioComponent::StaticClass()))) return nullptr;
    }
    else
    {
        if (!AddTypedVariable(BP, TEXT("FireStartAndLoop"), MakeObjectPinType(Native(TEXT("FSDAudioComponent")))) ||
            !AddTypedVariable(BP, TEXT("MuzzleLight"), MakeObjectPinType(Native(TEXT("FirstPersonPointLightComponent"))))) return nullptr;
        for (auto Key : {TEXT("PointLight1"), TEXT("PointLight2")})
            if (!AddTypedVariable(BP, Key, MakeObjectPinType(UPointLightComponent::StaticClass()))) return nullptr;
    }
    return SaveBlueprint(BP) ? BP->GeneratedClass : nullptr;
}

// The stock WPN already references these assets. Only resolve on setup or
// equip, never per shot. Absent assets must not erase working stock fields.
Pin Asset(GraphBuilder& F, const FString& Package, UClass* Type)
{
    auto* Path = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("MakeSoftObjectPath"));
    FindPin(Path, TEXT("PathString"))->DefaultValue = Package + TEXT(".") + FPaths::GetCleanFilename(Package);
    auto* Ref = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("Conv_SoftObjPathToSoftObjRef"));
    Connect(Path->GetReturnValuePin(), FindPin(Ref, TEXT("SoftObjectPath")));
    auto* Load = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("LoadAsset_Blocking"));
    Connect(Ref->GetReturnValuePin(), FindPin(Load, TEXT("Asset")));
    return F.Cache(TEXT("Visual"), F.Cast(Load->GetReturnValuePin(), Type));
}

void Assign(GraphBuilder& F, Pin Gun, UClass* Base, const TCHAR* Key, const FString& Package, UClass* Type)
{
    auto* Loaded = Asset(F, Package, Type);
    auto* Have = F.Branch(F.IsValid(Loaded));
    F.Put(Gun, Base, Key, Loaded);
    F.Merge(Have->GetElsePin());
}

void SetBeam(GraphBuilder& F, Pin Component, Pin System, bool bPrism)
{
    auto* Live = F.Branch(F.IsValid(Component));
    auto* Change = F.Branch(F.Not(F.Same(F.Read(Niagara(), TEXT("GetAsset"), Component), System)));
    auto* Set = F.Call(Niagara(), TEXT("SetAsset"));
    Connect(Component, FindPin(Set, UEdGraphSchema_K2::PN_Self));
    Connect(System, FindPin(Set, TEXT("InAsset")));
    FindPin(Set, TEXT("bResetExistingOverrideParameters"))->DefaultValue = bPrism ? TEXT("true") : TEXT("false");
    F.Merge(Change->GetElsePin());
    F.Merge(Live->GetElsePin());
}

void Shard(GraphBuilder& F, Pin Gun, UClass* WPN, UClass* Arrays, bool bPrism, bool bShield)
{
    auto* Cannon = Native(TEXT("HeavyParticleCannon"));
    const FString Shield = TEXT("/Game/WeaponsNTools/HeavyParticleCannon/Overclocks/ShieldTransferModule_Assets/");
    if (bShield)
    {
        for (bool First : {true, false})
        {
            auto* Mat = Asset(F, Shield + (First ? TEXT("M_ShieldTransfer_HPC_2") : TEXT("M_ShieldTransfer_HPC_02")),
                UMaterialInterface::StaticClass());
            auto* Have = F.Branch(F.IsValid(Mat));
            for (auto Key : {TEXT("FPMesh"), TEXT("TPMesh")})
            {
                auto* Mesh = F.Field(Gun, Native(TEXT("AnimatedItem")), Key);
                auto* Live = F.Branch(F.IsValid(Mesh));
                auto* Set = F.Call(UMeshComponent::StaticClass(), TEXT("SetMaterialByName"));
                Connect(Mesh, FindPin(Set, UEdGraphSchema_K2::PN_Self));
                FindPin(Set, TEXT("MaterialSlotName"))->DefaultValue =
                    First ? TEXT("M_FixedWeaponMaterial_01") : TEXT("M_FixedWeaponMaterial_02");
                Connect(Mat, FindPin(Set, TEXT("Material")));
                F.Merge(Live->GetElsePin());
            }
            F.Merge(Have->GetElsePin());
        }
        for (auto Key : {TEXT("PointLight1"), TEXT("PointLight2"), TEXT("MuzzleLight")})
        {
            auto* Light = F.Field(Gun, WPN, Key);
            auto* Live = F.Branch(F.IsValid(Light));
            auto* Set = F.Call(ULightComponent::StaticClass(), TEXT("SetLightColor"));
            Connect(Light, FindPin(Set, UEdGraphSchema_K2::PN_Self));
            FindPin(Set, TEXT("NewLightColor"))->DefaultValue = TEXT("(R=0.0,G=0.391643,B=1.0,A=1.0)");
            FindPin(Set, TEXT("bSRGB"))->DefaultValue = TEXT("true");
            F.Merge(Live->GetElsePin());
        }
        Assign(F, Gun, Native(TEXT("AmmoDrivenWeapon")), TEXT("WPN_Fire"),
            Shield + TEXT("WP_ANIM_HeavyLow_ParticleCannon_Shoot_A_Montage_ShieldTransfer"), UAnimMontage::StaticClass());
        for (bool Long : {true, false})
        {
            const auto* Key = Long ? TEXT("ImpactDecal_LongTime") : TEXT("ImpactDecal_ShortTime");
            auto* Mat = Asset(F, Shield + (Long ? TEXT("M_Decal_ShieldTransferModule_LaserScorchedEarth") :
                TEXT("M_Decal_ShieldTransferModule_LaserHotGlow")), UMaterialInterface::StaticClass());
            auto* Have = F.Branch(F.IsValid(Mat));
            auto* Struct = FindFProperty<FStructProperty>(Cannon, Key)->Struct;
            auto* Patched = F.Patch(F.Field(Gun, Cannon, Key), Struct, {{TEXT("DecalMaterial"), Mat}});
            F.Put(Gun, Cannon, Key, Patched);
            if (bPrism && !Long)
            {
                auto* Scan = F.Field(Gun, Cannon, TEXT("HitscanComponent"));
                auto* Valid = F.Branch(F.IsValid(Scan));
                SetBlueDecal(F, Scan, F.Field(Gun, Cannon, Key));
                F.Merge(Valid->GetElsePin());
            }
            F.Merge(Have->GetElsePin());
        }
        Assign(F, Gun, Cannon, TEXT("ReflectedBeam"), Shield + TEXT("NS_ShieldTransfer_BeamReflected_HPC"), SystemClass());
        Assign(F, Gun, Cannon, TEXT("ImpactParticle"), Shield + TEXT("NS_HPC_ShieldTransfer_Impact"), SystemClass());
        // Match stock VM 123 on the reflection component. The older editor
        // template lacks this flag. Keep the prism damage scanner untouched.
        auto* Scanner = F.Field(Gun, Cannon, TEXT("HitscanComponent"));
        auto* Have = F.Branch(F.IsValid(Scanner));
        auto* Flag = F.Call(UKismetSystemLibrary::StaticClass(), TEXT("SetBoolPropertyByName"));
        Connect(Scanner, FindPin(Flag, TEXT("Object")));
        FindPin(Flag, TEXT("PropertyName"))->DefaultValue = TEXT("SpawnGroundHitParticles");
        FindPin(Flag, TEXT("Value"))->DefaultValue = TEXT("false");
        F.Merge(Have->GetElsePin());
    }
    if (bPrism)
    {
        auto* Loop = F.Field(Gun, WPN, TEXT("FireStartAndLoop"));
        auto* Sound = Asset(F, TEXT("/Game/Audio/SFX/WeaponsNTools/WPN_HeavyParticleCannon/FIX_HeavyParticleCannonPrismaticLensStartFire_Cue"),
                            USoundBase::StaticClass());
        auto* Have = F.Branch(F.And(F.IsValid(Sound), F.IsValid(Loop)));
        auto* Change = F.Branch(F.Not(F.Same(Sound, F.Field(Loop, UAudioComponent::StaticClass(), TEXT("Sound")))));
        auto* Set = F.Call(UAudioComponent::StaticClass(), TEXT("SetSound"));
        Connect(Loop, FindPin(Set, UEdGraphSchema_K2::PN_Self));
        Connect(Sound, FindPin(Set, TEXT("NewSound")));
        F.Merge(Change->GetElsePin());
        F.Merge(Have->GetElsePin());
    }
    // BluePrism has the prism cue and the shield artwork. Never reset blue
    // parameters to the regular prism defaults, including on re-equip.
    auto* System = Asset(F, bShield ? Shield + TEXT("NS_ShieldTransferBeam_HPC") :
        FString(TEXT("/Game/WeaponsNTools/HeavyParticleCannon/Overclocks/PrismaticLens_Assets/NS_PrismaticLens_Beam_HPC")),
        SystemClass());
    F.QuietRequire(F.IsValid(System));
    for (auto Key : {TEXT("FirstPersonBeam"), TEXT("ThirdPersonBeam")})
        SetBeam(F, F.Field(Gun, Cannon, Key), System, !bShield);
    if (!bPrism) return;
    // Instances can already exist on an active, late-relevant replica.
    auto* Owner = F.Read(UActorComponent::StaticClass(), TEXT("GetOwner"), SelfPin(F.G, 0, 0));
    auto* Multi = F.Cache(TEXT("Multi"), F.Cast(Owner, Arrays));
    F.QuietRequire(F.IsValid(Multi));
    for (auto Key : {TEXT("FirstPersonShotgunBeams"), TEXT("ThirdPersonShotgunBeams")})
    {
        auto* Loop = F.Each(F.Field(Multi, Arrays, Key));
        SetBeam(F, FindPin(Loop, TEXT("Array Element")), System, !bShield);
        F.Tail = FindPin(Loop, TEXT("Completed"));
    }
}

bool Component(UClass* Master, const FString& Folder, const FString& Style, UClass* WPN, UClass* Arrays)
{
    const bool Sine = Style == TEXT("Sine");
    const bool Heavy = Style == TEXT("Heavy");
    const FString Name = TEXT("BP_DOR_") + Style + TEXT("Presentation");
    auto* BP = CreateObjectBlueprint(FString(RuntimeRoot) / TEXT("AdaptedComponents") / Folder / Name,
        Name, UActorComponent::StaticClass());
    if (!BP || !WPN) return false;
    const auto Owner = [&](GraphBuilder& F) {
        auto* Actor = F.Read(UActorComponent::StaticClass(), TEXT("GetOwner"), SelfPin(F.G, 0, 0));
        auto* Gun = F.Cache(TEXT("Weapon"), F.Cast(Actor, WPN));
        F.QuietRequire(F.IsValid(Gun));
        return Gun;
    };
    {
        GraphBuilder F(BP, TEXT("DOR_PresentWeapon"), Master);
        F.VoidResult = true;
        auto* Gun = Owner(F);
        if (Heavy)
        {
            Assign(F, Gun, Native(TEXT("AmmoDrivenWeapon")), TEXT("FP_FireAnimation"),
                TEXT("/Game/CharacterStructure/Gear_DualPistol/FP/FP_ANIM_DualPistol_Shoot_HighCaliberRounds_Montage"),
                UAnimMontage::StaticClass());
        }
        else if (Sine)
        {
            const FString Path = TEXT("/Game/WeaponsNTools/MicrowaveGun/Particles/");
            Assign(F, Gun, Native(TEXT("MicrowaveWeapon")), TEXT("ImpactParticleEnemies"),
                Path + TEXT("NS_MicrowaveGun_Impact_Cheap_Sinusoidal"), SystemClass());
            Assign(F, Gun, Native(TEXT("MicrowaveWeapon")), TEXT("ImpactParticleTerrain"),
                Path + TEXT("NS_MicrowaveGun_Terrain_Impact_Cheap_Sinusoidal"), SystemClass());
            // Native SinusValueUpdated still drives pitch. The stock graph
            // fades on unequip and stops at EndPlay. No second audio source.
            F.QuietRequire(F.Field(Gun, AItem::StaticClass(), TEXT("IsEquipped")));
            F.QuietRequire(F.Read(AItem::StaticClass(), TEXT("IsLocallyControlled"), Gun));
            auto* ChargeAudio = F.Field(Gun, WPN, TEXT("AC_ChargeLevel"));
            F.QuietRequire(F.IsValid(ChargeAudio));
            F.QuietRequire(F.Not(F.Read(UAudioComponent::StaticClass(), TEXT("IsPlaying"), ChargeAudio)));
            auto* Fade = F.Call(UAudioComponent::StaticClass(), TEXT("FadeIn"));
            Connect(ChargeAudio, FindPin(Fade, UEdGraphSchema_K2::PN_Self));
            FindPin(Fade, TEXT("FadeInDuration"))->DefaultValue = TEXT("0.1");
            FindPin(Fade, TEXT("FadeVolumeLevel"))->DefaultValue = TEXT("1.0");
        }
        else Shard(F, Gun, WPN, Arrays, Style != TEXT("Shield"), Style != TEXT("Prism"));
        Finish(F);
    }
    for (bool Remove : {false, true})
    {
        const auto* Method = Remove ? TEXT("DOR_RemovePresentation") : TEXT("DOR_AttachPresentation");
        GraphBuilder F(BP, Method, Master);
        F.VoidResult = true;
        auto* Gun = Owner(F);
        DOR164Bind(F, AItem::StaticClass(), TEXT("OnEqipped"), Gun, TEXT("DOR_PresentWeapon"), Remove);
        if (!Remove) F.Self(TEXT("DOR_PresentWeapon"));
        Finish(F);
        if (!DOR578Event(BP, UActorComponent::StaticClass(),
                Remove ? TEXT("ReceiveEndPlay") : TEXT("ReceiveBeginPlay"), Method)) return false;
    }
    FKismetEditorUtilities::CompileBlueprint(BP);
    if (BP->Status == BS_Error) return false;
    auto* CDO = CastChecked<UActorComponent>(BP->GeneratedClass->GetDefaultObject());
    CDO->SetIsReplicated(false);
    CDO->PrimaryComponentTick.bCanEverTick = false;
    CDO->PrimaryComponentTick.bStartWithTickEnabled = false;
    return SaveBlueprint(BP) && AddUpgrade(LeafPackage(Folder, Style), BP->GeneratedClass, false);
}

bool Build(UClass* Master, const TArray<TSharedPtr<FJsonObject>>& Pairs)
{
    UClass *Sine = nullptr, *Cannon = nullptr;
    auto* Arrays = FindObject<UClass>(nullptr, TEXT("/Game/DORShardCompileOnly/BP_DOR_PrismBeams.BP_DOR_PrismBeams_C"));
    TSet<FString> Built;
    int32 Count = 0;
    for (const auto& Pair : Pairs)
    {
        const FString Style = Mode(Pair);
        if (Style.IsEmpty()) continue;
        ++Count;
        if (Built.Contains(Style)) continue;
        const FString Folder = Pair->GetStringField(TEXT("weaponFolder"));
        UClass* Weapon = nullptr;
        if (Style == TEXT("Heavy")) Weapon = Native(TEXT("DualMachinePistols"));
        else if (Style == TEXT("Sine"))
        {
            if (!Sine) Sine = Signature(true);
            Weapon = Sine;
        }
        else
        {
            if (!Cannon) Cannon = Signature(false);
            if (Style != TEXT("Shield") && !Arrays) return false;
            Weapon = Cannon;
        }
        if (!Component(Master, Folder, Style, Weapon, Arrays)) return false;
        Built.Add(Style);
    }
    UE_LOG(LogDORGenerateAssets, Display, TEXT("DOR-PRESENTATION pairs=%d styles=%d"), Count, Built.Num());
    return true;
}
}
}
