// High Caliber + Embedded Detonators. The generated component inherits the
// stock counter and its instanced effect. Only the child effect's damage changes.
namespace
{
constexpr const TCHAR* DOR577Parent = TEXT("/Game/WeaponsNTools/DualMachinePistols/Overclocks/OC_BonusesAndPenalties/BP_ExplosiveReloadComponent_DualMP.BP_ExplosiveReloadComponent_DualMP_C");
constexpr const TCHAR* DOR577Source = TEXT("/Game/WeaponsNTools/DualMachinePistols/Overclocks/OC_BonusesAndPenalties/Bonus_ExplosiveReload_DualMP.Bonus_ExplosiveReload_DualMP");
constexpr const TCHAR* DOR577Leaf = TEXT("/Game/DualOverclockReward/AdaptedLeaves/DualMachinePistols/UPG_DOR577_EmbeddedDetonators.UPG_DOR577_EmbeddedDetonators");
constexpr const TCHAR* DOR577Class = TEXT("/Game/DualOverclockReward/AdaptedComponents/DualMachinePistols/BP_DOR577_EmbeddedDetonators.BP_DOR577_EmbeddedDetonators_C");

bool DOR577CheckEffect(UClass* Parent, UClass* Child, bool bWrite)
{
    if (!Parent || !Child || Child->GetSuperClass()!=Parent || Child->GetPathName()!=DOR577Class ||
        Parent->GetPathName()!=DOR577Parent) return false;
    auto* Effect = FindFProperty<FObjectPropertyBase>(Parent,TEXT("HitEffect"));
    auto* Original = Effect ? Effect->GetObjectPropertyValue_InContainer(Parent->GetDefaultObject()) : nullptr;
    auto* Owned = Effect ? Effect->GetObjectPropertyValue_InContainer(Child->GetDefaultObject()) : nullptr;
    if (!Original || !Owned || Owned==Original || Owned->GetOuter()!=Child->GetDefaultObject() ||
        Original->GetOuter()!=Parent->GetDefaultObject() || Owned->GetArchetype()!=Original ||
        Owned->GetClass()!=Original->GetClass() || Original->GetClass()->GetPathName()!=TEXT("/Script/FSD.DamageHitCountEffect"))
    {
        UE_LOG(LogDORGenerateAssets,Error,TEXT("DOR577 HitEffect ownership mismatch parent=%s child=%s archetype=%s"),
            *GetPathNameSafe(Original),*GetPathNameSafe(Owned),*GetPathNameSafe(Owned?Owned->GetArchetype():nullptr));
        return false;
    }
    auto* Damage = FindFProperty<FFloatProperty>(Original->GetClass(),TEXT("DamagePerHit"));
    if (!Damage || Damage->GetPropertyValue_InContainer(Original)!=38.f ||
        Damage->GetPropertyValue_InContainer(Owned)!=(bWrite?38.f:46.f)) return false;
    for (const FName Field : {FName(TEXT("DamageClass")),FName(TEXT("DamageParticle")),FName(TEXT("DamageSound")),FName(TEXT("DeadBugWalkingSTE"))})
    {
        auto* Ref = FindFProperty<FObjectPropertyBase>(Original->GetClass(),Field);
        if (!Ref || !Ref->GetObjectPropertyValue_InContainer(Original))
        {
            UE_LOG(LogDORGenerateAssets,Error,TEXT("DOR577 missing original HitEffect reference %s"),*Field.ToString());
            return false;
        }
    }
    for (TFieldIterator<FProperty> P(Original->GetClass()); P; ++P)
        if (*P!=Damage && !P->Identical_InContainer(Original,Owned)) return false;
    if (bWrite) Damage->SetPropertyValue_InContainer(Owned,46.f);
    return Damage->GetPropertyValue_InContainer(Original)==38.f && Damage->GetPropertyValue_InContainer(Owned)==46.f;
}

bool DOR577AdaptCounter(UItemUpgrade* Source,UItemUpgrade* Clone,const TSharedPtr<FJsonObject>& Write)
{
    if (Source->GetPathName()!=DOR577Source || Clone->GetPathName()!=DOR577Leaf ||
        Source->GetClass()->GetPathName()!=TEXT("/Script/FSD.WeaponHitCounterUpgrade") ||
        Write->GetStringField(TEXT("expected"))!=DOR577Parent || Write->GetStringField(TEXT("value"))!=DOR577Class ||
        Write->GetNumberField(TEXT("damagePerHit"))!=46.) return false;
    auto* Field = FindFProperty<FClassProperty>(Source->GetClass(),TEXT("ComponentClass"));
    auto* Parent = Field ? Cast<UClass>(Field->GetObjectPropertyValue_InContainer(Source)) : nullptr;
    if (!Parent || Parent->GetPathName()!=DOR577Parent || Field->GetObjectPropertyValue_InContainer(Clone)!=Parent) return false;
    const FString PackageName = FPackageName::ObjectPathToPackageName(FString(DOR577Class));
    const FString Name = FPackageName::GetLongPackageAssetName(PackageName);
    DeleteGeneratedFile(PackageName);
    auto* BP = FKismetEditorUtilities::CreateBlueprint(Parent,CreatePackage(*PackageName),FName(*Name),BPTYPE_Normal,
        UBlueprint::StaticClass(),UBlueprintGeneratedClass::StaticClass(),TEXT("DOR577EmbeddedDetonators"));
    if (!BP) return false;
    FKismetEditorUtilities::CompileBlueprint(BP);
    if (BP->Status==BS_Error || !DOR577CheckEffect(Parent,BP->GeneratedClass,true)) return false;
    FAssetRegistryModule::AssetCreated(BP);
    if (!SaveBlueprint(BP) || !DOR577CheckEffect(Parent,BP->GeneratedClass,false) ||
        !BP->GeneratedClass->IsChildOf(Field->MetaClass)) return false;
    Field->SetObjectPropertyValue_InContainer(Clone,BP->GeneratedClass);
    return Field->GetObjectPropertyValue_InContainer(Source)==Parent && Field->GetObjectPropertyValue_InContainer(Clone)==BP->GeneratedClass;
}

bool DOR577VerifyReload()
{
    auto* Source = LoadObject<UItemUpgrade>(nullptr,DOR577Source);
    auto* Clone = LoadObject<UItemUpgrade>(nullptr,DOR577Leaf);
    if (!Source || !Clone || Source->GetClass()!=Clone->GetClass()) return false;
    auto* Field = FindFProperty<FClassProperty>(Source->GetClass(),TEXT("ComponentClass"));
    return Field && DOR577CheckEffect(Cast<UClass>(Field->GetObjectPropertyValue_InContainer(Source)),
        Cast<UClass>(Field->GetObjectPropertyValue_InContainer(Clone)),false);
}
}
