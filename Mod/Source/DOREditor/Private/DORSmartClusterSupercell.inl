UBlueprint* DOR586MiniField(UClass* Master, UBlueprint* Parent)
{
    if (!Parent) return nullptr;
    const FString Name = TEXT("BP_DOR586_MiniField");
    auto* BP = CreateObjectBlueprint(FString(DOR578Folder) + Name, Name, Parent->GeneratedClass);
    if (!BP || !FindFunctionGraph(BP, TEXT("UserConstructionScript"))) return nullptr;

    FDOROrdinaryGraph F(BP, TEXT("UserConstructionScript"), Master);
    F.VoidResult = true;
    F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), SelfPin(F.G, 0, 100)));
    F.Set(TEXT("FieldDuration"), F.Float(5.0f));
    F.Set(TEXT("FieldRadius"), F.Math(TEXT("Multiply_FloatFloat"), F.Get(TEXT("FieldRadius")), F.Float(0.6f)));
    // SpawnProjectileFromSelf retains owner/instigator, but the child's
    // spawner starts at the native 0.2 radial and 1.0 heat defaults. Convert
    // its one native sample to the full stock 1.2/1.2 scale before the reduction.
    const float ElectricScale = 0.7f * (1.2f / 0.2f);
    const float HeatScale = ElectricScale * 1.2f;
    for (const auto& Scale : {TPair<const TCHAR*, float>(TEXT("ElectricDamagePerTick"), ElectricScale),
                             TPair<const TCHAR*, float>(TEXT("HeatDamagePerTick"), HeatScale)})
        F.Set(Scale.Key, F.Math(TEXT("Multiply_FloatFloat"), F.Get(Scale.Key), F.Float(Scale.Value)));
    F.Done();
    F.Compile();
    return SaveBlueprint(BP) ? BP : nullptr;
}

bool DOR586ConfigureClusterChild(UBlueprint* BP, UBlueprint* Parent, UClass* Master,
                                 UClass* Projectile, UClass* Damage, UClass* Field)
{
    auto* Bonus = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.DamageBonusBase"));
    auto* Conversion = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.DamageConversionBonus"));
    auto* Random = LoadObject<UClass>(nullptr, TEXT("/Script/FSD.RandomDamageBonus"));
    if (!Bonus || !Conversion || !Random || !Conversion->IsChildOf(Bonus) || !Random->IsChildOf(Bonus)) return false;

    FDOROrdinaryGraph F(BP, TEXT("DOR_ConfigureSupercellClusterChild"), Master);
    F.VoidResult = true;
    auto* Child = F.Cast(F.Input(TEXT("Projectile"), MakeObjectPinType(Projectile)), Parent->GeneratedClass);
    F.QuietRequire(F.IsValid(Child));
    F.QuietRequire(F.Read(AActor::StaticClass(), TEXT("HasAuthority"), Child));
    auto* ParentDamage = F.Get(TEXT("Damage"));
    auto* ChildDamage = F.Field(Child, Parent->GeneratedClass, TEXT("Damage"));
    F.QuietRequire(F.And(F.IsValid(ParentDamage), F.IsValid(ChildDamage)));
    for (FName N : {FName(TEXT("RadialDamage")), FName(TEXT("DamageRadius")),
                    FName(TEXT("StaggerChance")), FName(TEXT("StaggerDuration"))})
        F.Put(ChildDamage, Damage, N, F.Field(ParentDamage, Damage, N));

    // The native field spawner checks for the Heat conversion class and
    // samples any native random bonus range. Recreate those specific inputs
    // on the child's live component with separately owned bonus objects.
    auto* Loop = F.Each(F.Field(ParentDamage, Damage, TEXT("DamageBonuses")));
    auto* Element = FindPin(Loop, TEXT("Array Element"));
    auto* Heat = F.Cast(Element, Conversion);
    auto* IsConversion = F.Branch(F.IsValid(Heat));
    auto* IsHeat = F.Branch(F.Eq(F.Path(F.Field(Heat, Conversion, TEXT("DamageClass"))),
        F.Str(TEXT("/Game/GameElements/Damage/DMG_Heat.DMG_Heat")), TEXT("EqualEqual_StrStr")));
    auto CopyBonus = [&](UClass* Type, UEdGraphPin* Source, const TArray<FName>& Fields)
    {
        auto* Add = F.Call(Bonus, TEXT("AddDamageBonusToComponent"));
        FindPin(Add, TEXT("damageBonusClass"))->DefaultObject = Type;
        if (!Connect(ChildDamage, FindPin(Add, TEXT("DamageComponent")))) return false;
        auto* Target = F.Cast(Add->GetReturnValuePin(), Type);
        auto* Created = F.Branch(F.IsValid(Target));
        for (FName Name : Fields)
            F.Put(Target, Type, Name, F.Field(Source, Type, Name));
        F.Put(Target, Bonus, TEXT("UseBaseDamage"), F.Field(Source, Bonus, TEXT("UseBaseDamage")));
        F.Merge(Created->GetElsePin());
        return true;
    };
    if (!CopyBonus(Conversion, Heat, {TEXT("DamageClass"), TEXT("ConversionPercentage"), TEXT("DamageIsAdded")})) return false;
    F.Merge(IsHeat->GetElsePin());
    auto* HeatDone = F.Tail;
    F.Tail = IsConversion->GetElsePin();
    auto* RandomBonus = F.Cast(Element, Random);
    auto* IsRandom = F.Branch(F.IsValid(RandomBonus));
    if (!CopyBonus(Random, RandomBonus, {TEXT("RandomDamageRange")})) return false;
    F.Merge(IsRandom->GetElsePin());
    F.Merge(HeatDone);
    F.Tail = FindPin(Loop, TEXT("Completed"));

    DOR578SetFieldClass(F, Child, Field);
    F.Put(Child, Parent->GeneratedClass, TEXT("IsSupercellPayloadType"), nullptr, TEXT("true"));
    F.Done();
    F.Compile();
    return BP->Status != BS_Error;
}

bool BuildDOR586SmartSupercell(const TSharedPtr<FJsonObject>& Row, UBlueprint* Parent, UClass* Master,
                              UClass* Projectile, UClass* Damage, UBlueprint* FieldParent)
{
    const FString Leaf = FString(RuntimeRoot) / TEXT("AdaptedLeaves/GrenadeLauncher/UPG_DOR586_Projectile");
    if (Row->GetIntegerField(TEXT("testIndex")) != 586 || Row->GetStringField(TEXT("pairId")) != TEXT("95f8d74f14bf17ae") ||
        Row->GetObjectField(TEXT("smartClusterSupercell"))->GetStringField(TEXT("leafObjectPath")) !=
            Leaf + TEXT(".UPG_DOR586_Projectile")) return false;
    auto* Field = DOR586MiniField(Master, FieldParent);
    if (!Field) return false;
    const FString Name = TEXT("PRJ_DOR586_SmartClusterSupercell");
    auto* BP = CreateObjectBlueprint(FString(RuntimeRoot) / TEXT("AdaptedProjectiles/GrenadeLauncher") / Name,
        Name, Parent->GeneratedClass);
    if (!BP) return false;
    if (auto* UCS = FindFunctionGraph(BP, TEXT("UserConstructionScript")))
        FBlueprintEditorUtils::RemoveGraph(BP, UCS, EGraphRemoveFlags::MarkTransient);
    AddTypedVariable(BP, TEXT("EarlyClusterPending"), MakeBoolPinType());
    AddTypedVariable(BP, TEXT("EarlyClusterConsumed"), MakeBoolPinType());
    FKismetEditorUtilities::CompileBlueprint(BP);
    return DOR586ConfigureClusterChild(BP, Parent, Master, Projectile, Damage, Field->GeneratedClass) &&
        DORSmartVariantClamp(BP, Parent, Master, TEXT("DOR_ConfigureSupercellClusterChild")) &&
        DORSmartPrepareEarlySplit(BP, Master) && DORSmartEarlyImpact(BP, Parent) &&
        SaveBlueprint(BP) && DORBuildPGLProjectileSwitch(*Leaf, BP->GeneratedClass);
}
