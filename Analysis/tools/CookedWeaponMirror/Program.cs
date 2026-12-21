using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using UAssetAPI;
using UAssetAPI.ExportTypes;
using UAssetAPI.Kismet.Bytecode;
using UAssetAPI.Kismet.Bytecode.Expressions;
using UAssetAPI.PropertyTypes.Objects;
using UAssetAPI.PropertyTypes.Structs;
using UAssetAPI.UnrealTypes;

try
{
    return Run(args);
}
catch (Exception error)
{
    Console.Error.WriteLine($"CookedWeaponMirror {args.FirstOrDefault()}: {error}");
    return 1;
}

static int Run(string[] args)
{
const string ToolSchema = "dual-overclock-reward.cooked-weapon-mirror-result.v1";

if (args.Length == 3 && args[0] is "field-parent" or "manual-field-parent")
{
    RedirectSupercellParent(Path.GetFullPath(args[1]), Path.GetFullPath(args[2]), args[0] == "manual-field-parent");
    if (args[0] == "manual-field-parent")
        RedirectManualReticle(Path.GetFullPath(args[1]), Path.GetFullPath(args[2]), "BP_DOR579_Launcher");
    return 0;
}

if (args.Length == 3 && args[0] == "hyper-field-parents")
{
    var cooked = Path.GetFullPath(args[1]);
    var source = Path.GetFullPath(args[2]);
    RedirectPGLProjectileParent(cooked, source, "PRJ_DOR580_HyperField");
    RedirectSupercellParent(cooked, source, false, true);
    return 0;
}

if (args.Length == 3 && args[0] is "manual-fat-boy-parent" or "manual-hyper-parent")
{
    RedirectPGLProjectileParent(Path.GetFullPath(args[1]), Path.GetFullPath(args[2]),
        args[0] == "manual-fat-boy-parent" ? "PRJ_DOR581_ManualFatBoy" : "PRJ_DOR582_ManualHyper");
    RedirectManualReticle(Path.GetFullPath(args[1]), Path.GetFullPath(args[2]),
        args[0] == "manual-fat-boy-parent" ? "PRJ_DOR581_ManualFatBoy" : "PRJ_DOR582_ManualHyper");
    return 0;
}

if (args.Length == 3 && args[0] is "smart-cluster-rj-parent" or "smart-cluster-manual-parent" or "smart-cluster-hyper-parent")
{
    RedirectSmartClusterParent(Path.GetFullPath(args[1]), Path.GetFullPath(args[2]),
        args[0] == "smart-cluster-manual-parent", args[0] == "smart-cluster-hyper-parent");
    if (args[0] == "smart-cluster-manual-parent")
        RedirectManualReticle(Path.GetFullPath(args[1]), Path.GetFullPath(args[2]), "PRJ_DOR584_SmartClusterManual");
    return 0;
}

if (args.Length == 3 && args[0] == "smart-cluster-supercell-parents")
{
    var cooked = Path.GetFullPath(args[1]);
    var source = Path.GetFullPath(args[2]);
    RedirectSmartClusterParent(cooked, source, false, false, supercell: true);
    RedirectSupercellParent(cooked, source, false, mini: true);
    return 0;
}

if (args.Length == 3 && args[0] == "smart-cluster-fat-boy-parents")
{
    RedirectSmartFatBoyParents(Path.GetFullPath(args[1]), Path.GetFullPath(args[2]));
    return 0;
}

if (args.Length == 5 && args[0] is "cutter-boomstick-parent" or "coil-trail-parent" && int.TryParse(args[4], out var fusionIndex))
{
    RedirectFusionParent(Path.GetFullPath(args[1]), Path.GetFullPath(args[2]), args[3], fusionIndex);
    return 0;
}

if (args.Length == 5 && args[0] == "shard-prism-signal" && int.TryParse(args[3], out var prismIndex))
{
    RedirectPrismSignal(Path.GetFullPath(args[1]), args[2], prismIndex, Path.GetFullPath(args[4]));
    return 0;
}

if (args.Length == 3 && args[0] == "sine")
{
    RedirectSine(Path.GetFullPath(args[1]), Path.GetFullPath(args[2]));
    return 0;
}

if (args.Length == 3 && args[0] == "presentation")
{
    RedirectPresentation(Path.GetFullPath(args[1]), Path.GetFullPath(args[2]));
    return 0;
}

if (args.Length == 4 && args[0] == "shard-reflection-signal" && int.TryParse(args[3], out var shardIndex))
{
    RedirectShardReflectionSignal(Path.GetFullPath(args[1]), args[2], shardIndex);
    return 0;
}

if (args.Length == 2 && args[0] == "verify-neuro-lasso")
{
    VerifyNeuroLasso(Path.GetFullPath(args[1]));
    return 0;
}

if (args.Length == 1 && args[0] == "reflect")
{
    foreach (var type in new[]
    {
        typeof(NormalExport), typeof(ObjectPropertyData), typeof(FloatPropertyData),
        typeof(BoolPropertyData), typeof(ArrayPropertyData), typeof(SoftObjectPropertyData),
        typeof(FSoftObjectPath), typeof(FTopLevelAssetPath), typeof(FPackageIndex)
    })
    {
        Console.WriteLine($"TYPE {type.FullName}");
        foreach (var constructor in type.GetConstructors())
        {
            Console.WriteLine($"CTOR {constructor}");
        }
        foreach (var property in type.GetProperties())
        {
            Console.WriteLine($"PROP {property.PropertyType.FullName} {property.Name} write={property.CanWrite}");
        }
        foreach (var field in type.GetFields())
        {
            Console.WriteLine($"FIELD {field.FieldType.FullName} {field.Name}");
        }
    }
    return 0;
}

if (args.Length == 2 && args[0] == "inspect")
{
    var inspected = new UAsset(Path.GetFullPath(args[1]), EngineVersion.VER_UE4_27);
    Console.WriteLine($"asset={Path.GetFullPath(args[1])}");
    Console.WriteLine($"exports={inspected.Exports.Count} imports={inspected.Imports.Count}");
    for (var exportIndex = 0; exportIndex < inspected.Exports.Count; exportIndex++)
    {
        var export = inspected.Exports[exportIndex];
        Console.WriteLine(
            $"export[{exportIndex}] name={export.ObjectName} class={ResolveIndex(inspected, export.ClassIndex)} " +
            $"outer={ResolveIndex(inspected, export.OuterIndex)} type={export.GetType().Name}");
        if (export is NormalExport normal)
        {
            foreach (var property in normal.Data)
            {
                PrintProperty(inspected, property, "  ");
            }
        }
    }
    return 0;
}

if (args.Length == 11 && args[0] == "override-oc")
{
    var overrideOptions = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
    for (var index = 1; index + 1 < args.Length; index += 2)
    {
        overrideOptions[args[index]] = args[index + 1];
    }
    string OverrideOption(string name) => overrideOptions.TryGetValue(name, out var value)
        ? Path.GetFullPath(value)
        : throw new ArgumentException($"Missing required option {name}.");

    var overrideConfigPath = OverrideOption("--config");
    var nativeOcPath = OverrideOption("--source-native");
    var fusionOcPath = OverrideOption("--source-fusion");
    var overrideOutputPath = OverrideOption("--output");
    var overrideResultPath = OverrideOption("--result");
    var overrideConfig = JsonSerializer.Deserialize<NativeOcOverrideConfiguration>(
        File.ReadAllText(overrideConfigPath),
        new JsonSerializerOptions { PropertyNameCaseInsensitive = true })
        ?? throw new InvalidDataException("Native OC override configuration is empty.");
    BuildNativeOcOverride(
        overrideConfig,
        nativeOcPath,
        fusionOcPath,
        overrideOutputPath,
        overrideResultPath);
    Console.WriteLine(overrideResultPath);
    return 0;
}

if (args.Length != 13 || args[0] != "mirror")
{
    Console.Error.WriteLine(
        "Usage: CookedWeaponMirror mirror --config <json> --source-weapon <uasset> " +
        "--source-bank <uasset> --source-item-id <uasset> " +
        "--cooked-content <directory> --result <json>");
    return 2;
}

var options = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
for (var index = 1; index + 1 < args.Length; index += 2)
{
    options[args[index]] = args[index + 1];
}

var configPath = RequiredOption("--config");
var sourceWeaponPath = RequiredOption("--source-weapon");
var sourceBankPath = RequiredOption("--source-bank");
var sourceItemIdPath = RequiredOption("--source-item-id");
var cookedContent = RequiredOption("--cooked-content");
var resultPath = RequiredOption("--result");

var config = JsonSerializer.Deserialize<MirrorConfiguration>(
    File.ReadAllText(configPath),
    new JsonSerializerOptions { PropertyNameCaseInsensitive = true })
    ?? throw new InvalidDataException("Mirror configuration is empty.");
if (config.VerticalOnly != true || config.Weapons is null || config.Weapons.Count != 1)
{
    throw new InvalidDataException(
        "The vertical build must contain exactly one weapon and verticalOnly=true.");
}

var weapon = config.Weapons[0];
var sourceWeaponUexp = Path.ChangeExtension(sourceWeaponPath, ".uexp");
var sourceBankUexp = Path.ChangeExtension(sourceBankPath, ".uexp");
var sourceItemIdUexp = Path.ChangeExtension(sourceItemIdPath, ".uexp");
RequireHash(sourceWeaponPath, weapon.SourceWeaponUassetSha256, "source weapon uasset");
RequireHash(sourceWeaponUexp, weapon.SourceWeaponUexpSha256, "source weapon uexp");
RequireHash(sourceBankPath, weapon.SourceBankUassetSha256, "source bank uasset");
RequireHash(sourceBankUexp, weapon.SourceBankUexpSha256, "source bank uexp");
RequireHash(sourceItemIdPath, weapon.SourceItemIdUassetSha256, "source ItemID uasset");
RequireHash(sourceItemIdUexp, weapon.SourceItemIdUexpSha256, "source ItemID uexp");

var mirrorWeaponPath = CookedPath(cookedContent, weapon.MirrorWeaponPackage);
var mirrorBankPath = CookedPath(cookedContent, weapon.MirrorBankPackage);
var mirrorItemIdPath = CookedPath(cookedContent, weapon.MirrorItemIdPackage);
Directory.CreateDirectory(Path.GetDirectoryName(mirrorWeaponPath)!);
Directory.CreateDirectory(Path.GetDirectoryName(mirrorBankPath)!);
Directory.CreateDirectory(Path.GetDirectoryName(mirrorItemIdPath)!);

Console.Error.WriteLine("[mirror] loading source weapon");
var weaponAsset = new UAsset(sourceWeaponPath, EngineVersion.VER_UE4_27);
Console.Error.WriteLine("[mirror] patching source weapon");
var originalWeaponExportCount = weaponAsset.Exports.Count;
RenameExact(
    weaponAsset,
    new Dictionary<string, string>(StringComparer.Ordinal)
    {
        [weapon.SourceWeaponPackage] = weapon.MirrorWeaponPackage,
        [$"{weapon.SourceWeaponObject}_C"] = $"{weapon.MirrorWeaponObject}_C",
        [$"Default__{weapon.SourceWeaponObject}_C"] = $"Default__{weapon.MirrorWeaponObject}_C",
        [$"ExecuteUbergraph_{weapon.SourceWeaponObject}"] = $"ExecuteUbergraph_{weapon.MirrorWeaponObject}",
        [weapon.SourceBankPackage] = weapon.MirrorBankPackage,
        [weapon.SourceBankObject] = weapon.MirrorBankObject
    });
    SetWeaponSavegameId(weaponAsset, weapon);
    var runtimeWeaponItemIdPath = string.Equals(
        weapon.WeaponItemIdMode,
        "native",
        StringComparison.OrdinalIgnoreCase)
        ? weapon.NativeItemIdPath
        : weapon.MirrorItemIdPath;
    SetWeaponItemId(weaponAsset, runtimeWeaponItemIdPath);
    ValidateWeaponItemId(weaponAsset, runtimeWeaponItemIdPath);
ValidateWeaponBankReference(weaponAsset, weapon.MirrorBankPackage, weapon.MirrorBankObject);
Console.Error.WriteLine("[mirror] writing mirror weapon");
weaponAsset.Write(mirrorWeaponPath);

Console.Error.WriteLine("[mirror] loading source ItemID");
var itemIdAsset = new UAsset(sourceItemIdPath, EngineVersion.VER_UE4_27);
var originalItemIdExportCount = itemIdAsset.Exports.Count;
RenameExact(
    itemIdAsset,
    new Dictionary<string, string>(StringComparer.Ordinal)
    {
        [weapon.SourceItemIdPackage] = weapon.MirrorItemIdPackage,
        [weapon.SourceItemIdObject] = weapon.MirrorItemIdObject,
        [$"{weapon.SourceWeaponPackage}.{weapon.SourceWeaponObject}_C"] =
            $"{weapon.MirrorWeaponPackage}.{weapon.MirrorWeaponObject}_C"
    });
SetItemIdSavegameId(itemIdAsset, weapon);
ValidateItemIdWeaponReference(itemIdAsset, weapon);
Console.Error.WriteLine("[mirror] writing mirror ItemID");
itemIdAsset.Write(mirrorItemIdPath);

Console.Error.WriteLine("[mirror] loading source bank");
var bankAsset = new UAsset(sourceBankPath, EngineVersion.VER_UE4_27);
var originalBankExportCount = bankAsset.Exports.Count;
RenameExact(
    bankAsset,
    new Dictionary<string, string>(StringComparer.Ordinal)
    {
        [weapon.SourceBankPackage] = weapon.MirrorBankPackage,
        [weapon.SourceBankObject] = weapon.MirrorBankObject
    });
AppendFusionRoot(bankAsset, weapon);
Console.Error.WriteLine("[mirror] writing mirror bank");
bankAsset.Write(mirrorBankPath);

Console.Error.WriteLine("[mirror] reloading mirrors");
var reloadedWeapon = new UAsset(mirrorWeaponPath, EngineVersion.VER_UE4_27);
var reloadedBank = new UAsset(mirrorBankPath, EngineVersion.VER_UE4_27);
var reloadedItemId = new UAsset(mirrorItemIdPath, EngineVersion.VER_UE4_27);
ValidateMirror(
    reloadedWeapon,
    reloadedBank,
    reloadedItemId,
    weapon,
    originalWeaponExportCount,
    originalBankExportCount,
    originalItemIdExportCount);

var result = new
{
    schema = ToolSchema,
    gameBuild = config.GameBuild,
    verticalOnly = true,
    testIndex = weapon.TestIndex,
    pairId = weapon.PairId,
    source = new
    {
        weaponUassetSha256 = Sha256(sourceWeaponPath),
        weaponUexpSha256 = Sha256(sourceWeaponUexp),
        bankUassetSha256 = Sha256(sourceBankPath),
        bankUexpSha256 = Sha256(sourceBankUexp),
        itemIdUassetSha256 = Sha256(sourceItemIdPath),
        itemIdUexpSha256 = Sha256(sourceItemIdUexp)
    },
    mirror = new
    {
        weaponPackage = weapon.MirrorWeaponPackage,
        weaponClassPath = $"{weapon.MirrorWeaponPackage}.{weapon.MirrorWeaponObject}_C",
        weaponSavegameId = weapon.MirrorSavegameId,
        bankPackage = weapon.MirrorBankPackage,
        fusionRootPath = weapon.FusionRootPath,
        mirrorItemIdPath = weapon.MirrorItemIdPath,
        nativeItemIdPath = weapon.NativeItemIdPath,
        weaponUassetSha256 = Sha256(mirrorWeaponPath),
        weaponUexpSha256 = Sha256(Path.ChangeExtension(mirrorWeaponPath, ".uexp")),
        bankUassetSha256 = Sha256(mirrorBankPath),
        bankUexpSha256 = Sha256(Path.ChangeExtension(mirrorBankPath, ".uexp")),
        itemIdUassetSha256 = Sha256(mirrorItemIdPath),
        itemIdUexpSha256 = Sha256(Path.ChangeExtension(mirrorItemIdPath, ".uexp")),
        weaponExportCount = reloadedWeapon.Exports.Count,
        bankExportCount = reloadedBank.Exports.Count,
        itemIdExportCount = reloadedItemId.Exports.Count,
        bankOverclockCount = GetOverclockMap(reloadedBank, weapon.MirrorBankObject).Value.Count
    }
};
Directory.CreateDirectory(Path.GetDirectoryName(resultPath)!);
File.WriteAllText(
    resultPath,
    JsonSerializer.Serialize(result, new JsonSerializerOptions { WriteIndented = true }),
    new UTF8Encoding(false));
Console.WriteLine(resultPath);
return 0;

string RequiredOption(string name)
{
    if (!options.TryGetValue(name, out var value) || string.IsNullOrWhiteSpace(value))
    {
        throw new ArgumentException($"Missing required option {name}.");
    }
    return Path.GetFullPath(value);
}

}

static string CookedPath(string cookedContent, string packagePath)
{
    const string gamePrefix = "/Game/";
    if (!packagePath.StartsWith(gamePrefix, StringComparison.Ordinal))
    {
        throw new InvalidDataException($"Not a /Game package: {packagePath}");
    }
    var relative = packagePath[gamePrefix.Length..].Replace('/', Path.DirectorySeparatorChar);
    return Path.Combine(Path.GetFullPath(cookedContent), relative + ".uasset");
}

static void RenameExact(UAsset asset, IReadOnlyDictionary<string, string> replacements)
{
    var names = asset.GetNameMapIndexList().Select(value => value.ToString()).ToArray();
    foreach (var (from, to) in replacements)
    {
        var replaced = 0;
        for (var index = 0; index < names.Length; index++)
        {
            if (!string.Equals(names[index], from, StringComparison.Ordinal))
            {
                continue;
            }
            asset.SetNameReference(index, new FString(to));
            names[index] = to;
            replaced++;
        }
        if (replaced == 0)
        {
            throw new InvalidDataException($"Expected exact name was not found: {from}");
        }
    }
}

// Cooking emits inherited component templates as imports even when the graph never
// mentions them. Match the exact stock export path and native type before redirecting.
static HashSet<string> ParentImports(UAsset child, string parent, UAsset stock)
{
    var references = new HashSet<string>();
    var type = stock.Exports.OfType<ClassExport>().Single().ObjectName.ToString();
    for (int i = 0; i < child.Imports.Count; i++)
    {
        var path = ResolveIndex(child, new FPackageIndex(-1-i));
        if (path == parent) { references.Add(parent); continue; }
        if (!path.StartsWith(parent+".", StringComparison.Ordinal)) continue;
        var local = path[(parent.Length+1)..];
        int index = Enumerable.Range(1, stock.Exports.Count)
            .SingleOrDefault(j => ResolveIndex(stock, new FPackageIndex(j)) == local);
        if (index == 0) throw new InvalidDataException($"Missing stock export for {path}.");
        var imported = child.Imports[i];
        var stockType = ResolveIndex(stock, stock.Exports[index-1].ClassIndex);
        if (stockType == type) stockType = parent+"."+type;
        if (stockType != imported.ClassPackage+"."+imported.ClassName)
            throw new InvalidDataException($"Stock type mismatch for {path}: {stockType} vs {imported.ClassPackage}.{imported.ClassName}.");
        if (local == type+".DefaultSceneRoot_GEN_VARIABLE" ||
            (type.StartsWith("PRJ_", StringComparison.Ordinal) &&
                (local == "Default__"+type+".SphereComponent" || local == "Default__"+type+".ProjectileComponent")))
            continue;
        references.Add(path);
    }
    return references;
}

static void CheckProjectileDefaults(UAsset asset, NormalExport cdo, string parentCdo, UAsset stock)
{
    var cls = asset.Exports.OfType<ClassExport>().Single();
    var components = new Dictionary<string,string>
    {
        ["MovementComponent"] = "ProjectileComponent", ["CollisionComponent"] = "SphereComponent",
        ["RootComponent"] = "SphereComponent"
    };
    foreach (var property in cdo.Data)
    {
        var name = property.Name.ToString();
        if (name == "UberGraphFrame") continue;
        if (components.Remove(name, out var component) && property is ObjectPropertyData obj && obj.Value.Index > 0)
        {
            var sub = (NormalExport)asset.Exports[obj.Value.Index-1];
            if (sub.ObjectName.ToString() == component && sub.Data.Count == 0 &&
                sub.OuterIndex.Index == asset.Exports.IndexOf(cdo)+1 &&
                ResolveIndex(asset,sub.TemplateIndex) == parentCdo+"."+component) continue;
        }
        // K2 writes identity defaults for graph-local storage. No parent fields may be shadowed.
        if (property is StructPropertyData value &&
            cls.LoadedProperties.Any(p=>p.Name.ToString()==name) &&
            !stock.Exports.OfType<ClassExport>().Single().LoadedProperties.Any(p=>p.Name.ToString()==name) &&
            LocalDefault(value)) continue;
        throw new InvalidDataException($"Unexpected {cls.ObjectName} default {name}.");
    }
    if (components.Count != 0) throw new InvalidDataException($"Incomplete native projectile chain on {cls.ObjectName}.");

    bool LocalDefault(StructPropertyData p)
    {
        // K2 SetFieldsInStruct copies the live blast into this one private
        // scratch property. Validate every field of the template's empty
        // FScaledEffect instead of treating it as a single vector/rotation.
        if (p.StructType.ToString()=="ScaledEffect")
            return cls.ObjectName.ToString()=="PRJ_DOR581_ManualFatBoy_C" &&
                p.Name.ToString().StartsWith("DOR_SizeManualNuke_StructCopy_", StringComparison.Ordinal) &&
                p.Value.Count==3 &&
                p.Value[0] is ObjectPropertyData fx && fx.Name.ToString()=="ParticleSystem" && fx.Value.Index==0 &&
                p.Value[1] is FloatPropertyData scale && scale.Name.ToString()=="Scale" && scale.Value==0f &&
                p.Value[2] is BoolPropertyData biome && biome.Name.ToString()=="SetBiomeRockMaterial" && !biome.Value;
        if (p.StructType.ToString()=="Transform")
            return p.Value.Count == 3 && p.Value.Cast<StructPropertyData>().All(v=>LocalDefault(v));
        return p.Value.SingleOrDefault() switch
        {
            VectorPropertyData v => v.Value.X == (p.Name.ToString()=="Scale3D"?1:0) &&
                v.Value.X == v.Value.Y && v.Value.Y == v.Value.Z,
            RotatorPropertyData r => r.Value.Pitch == 0 && r.Value.Yaw == 0 && r.Value.Roll == 0,
            QuatPropertyData q => q.Value.X == 0 && q.Value.Y == 0 && q.Value.Z == 0 && q.Value.W == 1,
            _ => false
        };
    }
}

// One private signature is shared by the five server leaves and the #535 target.
// UE4 imports the native scene root under the CDO. A generated default scene
// template, if present, must resolve to that same root before the alias is gone.
static void RedirectSine(string cooked, string catalog)
{
    const string root = "/Game/DualOverclockReward/";
    const string leaves = root + "AdaptedLeaves/MicrowaveGun/";
    const string helpers = root + "AdaptedComponents/MicrowaveGun/";
    const string alias = "/Game/DORSineCompileOnly/BP_DOR_SinePhase";
    const string proxy = "BP_DOR_SinePhase_C";
    const string native = "/Script/FSD.MicrowaveWeapon";
    const string phase = "GetSinusValue";
    const string enabled = "HasSinusoidalUpgrade";
    using var manifest = JsonDocument.Parse(File.ReadAllText(catalog));
    var rows = manifest.RootElement.GetProperty("pairs").EnumerateArray().ToDictionary(r => r.GetProperty("testIndex").GetInt32());
    foreach (var (code,id) in new[] {
        (532,"239b5bf7c131de59"), (534,"c082e5fee6ce0ca6"), (535,"4f986c83cee8e8f8"),
        (536,"bc867f3852429f44"), (537,"25357231bf3f3d0c"), (538,"844489924ced1aa2"), (539,"6c5d0ad6512a841b")
    })
    {
        if (!rows.TryGetValue(code, out var row)) continue;
        var pair = $"DORPair_{code}_{id}";
        var package = root + "Pairs/MicrowaveGun/" + pair;
        if (row.GetProperty("pairId").GetString() != id ||
            row.GetProperty("pairUpgradeObjectPath").GetString() != package + "." + pair)
            throw new InvalidDataException($"Sine pair identity changed for {code}.");
        var asset = new UAsset(CookedPath(cooked,package), EngineVersion.VER_UE4_27);
        var actual = asset.Exports.OfType<NormalExport>().Single(e=>e.ObjectName.ToString()==pair)
            .Data.OfType<ArrayPropertyData>().Single(p=>p.Name.ToString()=="CombinedUpgrades")
            .Value.Cast<SoftObjectPropertyData>().Select(p=>SoftObjectPath(p.Value));
        var expected = row.GetProperty("finalLeafObjectPaths").EnumerateArray().Select(p=>p.GetString()).ToList();
        expected.Add(leaves+"UPG_DOR_SinePresentation.UPG_DOR_SinePresentation");
        var name = $"UPG_DOR{code}_Sine";
        var helper = $"BP_DOR{code}_Sine";
        if (code is not (536 or 538)) expected.Add(leaves+name+"."+name);
        if (!actual.SequenceEqual(expected)) throw new InvalidDataException($"Sine leaf order changed for {code}.");
        if (code is 536 or 538) continue;

        var leaf = new UAsset(CookedPath(cooked,leaves+name), EngineVersion.VER_UE4_27);
        var upgrade = leaf.Exports.OfType<NormalExport>().Single(e=>e.ObjectName.ToString()==name);
        if (!IsServerOnlyUpgrade(leaf,upgrade) ||
            ResolveIndex(leaf,upgrade.Data.OfType<ObjectPropertyData>().Single(p=>p.Name.ToString()=="ComponentClass").Value)
                != helpers+helper+"."+helper+"_C")
            throw new InvalidDataException($"Invalid server leaf for {code}.");
        Patch(helper, code, false);
        if (code==535) Patch("BP_DOR535_DiffusionTarget", code, true);
    }

    void Patch(string name, int code, bool target)
    {
        var file = CookedPath(cooked,helpers+name);
        var child = new UAsset(file,EngineVersion.VER_UE4_27);
        void Verify(UAsset bp)
        {
            var cls = bp.Exports.OfType<ClassExport>().Single();
            var receiver = cls.LoadedProperties.OfType<UAssetAPI.FieldTypes.FObjectProperty>()
                .Single(p=>p.Name.ToString()=="DOR_SineGun");
            var names = bp.GetNameMapIndexList().Select(n=>n.ToString()).ToHashSet();
            if (ResolveIndex(bp,cls.SuperStruct)!="/Script/Engine.ActorComponent" ||
                ResolveIndex(bp,receiver.PropertyClass)!=native ||
                names.Any(n=>n.Contains("DORSineCompileOnly") || n.Contains(proxy)))
                throw new InvalidDataException("Invalid microwave signature import in "+name);
            var fields = new HashSet<string>();
            var calls = new HashSet<string>();
            foreach (var body in bp.Exports.OfType<FunctionExport>())
            {
                uint offset=0;
                foreach(var node in body.ScriptBytecode ?? Array.Empty<KismetExpression>())
                    node.Visit(bp, ref offset, (e,_)=>{
                        if (e is EX_InstanceVariable v && v.Variable.New.Path.Length==1)
                            fields.Add(ResolveIndex(bp,v.Variable.New.ResolvedOwner)+"."+v.Variable.New.Path[0]);
                        if (e is EX_VirtualFunction vf) calls.Add(vf.VirtualFunctionName.ToString());
                        if (e is EX_FinalFunction ff) calls.Add(ResolveIndex(bp,ff.StackNode).Split('.').Last());
                    });
            }
            var required = code switch {
                532 => native+".MindControlChance",
                534 => native+".BlisteringNecrosisChance",
                535 when target => "/Script/FSD.PawnStatsComponent",
                535 => "/Script/FSD.DamageComponent.OnTargetDamagedEvent",
                537 => "/Script/FSD.PushStatusEffectDamageBonus.Chance",
                539 => "/Script/FSD.DamageModifier.Modifiers",
                _ => throw new InvalidDataException("Unknown sine helper.")
            };
            if ((!target && !fields.Contains(required)) ||
                ((code!=535 || target) && (!calls.Contains(enabled) || !calls.Contains(phase))) ||
                (code==539 && !names.Contains("Multiplicative")) ||
                (code==535 && !new[]{"GetFullStackAmount","GetStackAmount"}.All(calls.Contains)) ||
                (target && !new[]{"GetStatValue","AddModifier","ChangeModifier","RemoveModifier"}.All(calls.Contains)))
                throw new InvalidDataException("Missing sine mechanism in "+name);
        }

        if (!child.Imports.Any(i=>i.ObjectName.ToString()==alias)) { Verify(child); return; }
        var type = child.Imports.Single(i=>i.ObjectName.ToString()==proxy);
        if (ResolveIndex(child,type.OuterIndex)!=alias || type.ClassName.ToString()!="BlueprintGeneratedClass")
            throw new InvalidDataException("Unknown microwave proxy in "+name);
        var map = new Dictionary<string,string> { [alias]="/Script/FSD", [proxy]="MicrowaveWeapon" };
        foreach (var entry in child.Imports.Where(i=>i.OuterIndex.Index==type.OuterIndex.Index && i!=type))
        {
            if (entry.ObjectName.ToString()!="Default__"+proxy || entry.ClassName.ToString()!=proxy ||
                entry.ClassPackage.ToString()!=alias) throw new InvalidDataException("Unexpected sine CDO.");
            map["Default__"+proxy]="Default__MicrowaveWeapon";
        }
        foreach (var entry in child.Imports.Where(i=>ResolveIndex(child,i.OuterIndex)==alias+"."+proxy))
        {
            if (entry.ClassName.ToString()=="Function" && entry.ObjectName.ToString() is phase or enabled) continue;
            if (entry.ClassName.ToString()!="SceneComponent" || entry.ObjectName.ToString()!="DefaultSceneRoot_GEN_VARIABLE")
                throw new InvalidDataException("Unexpected sine signature child "+entry.ObjectName);
            var scene = child.Imports.Single(i=>i.ObjectName.ToString()=="Root" &&
                ResolveIndex(child,i.OuterIndex)==alias+".Default__"+proxy && i.ClassName.ToString()=="SceneComponent");
            entry.OuterIndex=scene.OuterIndex;
            entry.ObjectName=scene.ObjectName;
        }
        type.ClassPackage=new FName(child,"/Script/CoreUObject");
        type.ClassName=new FName(child,"Class");
        RenameExact(child,map);
        var scratch = Path.Combine(Path.GetDirectoryName(file)!, ".sine-"+Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(scratch);
        try
        {
            var temp=Path.Combine(scratch,Path.GetFileName(file));
            child.Write(temp);
            Verify(new UAsset(temp,EngineVersion.VER_UE4_27));
            if (!File.ReadAllBytes(Path.ChangeExtension(temp,".uexp")).SequenceEqual(File.ReadAllBytes(Path.ChangeExtension(file,".uexp"))))
                throw new InvalidDataException("Sine redirect changed bytecode in "+name);
            File.Move(temp,file,true);
        }
        finally { Directory.Delete(scratch,true); }
        Console.WriteLine("Verified server sine component "+name);
    }
}

static void RedirectPresentation(string cookedContent, string sourceContent)
{
    const string root = "/Game/DualOverclockReward/";
    const string compile = "/Game/DORPresentationCompileOnly/";
    foreach (var style in new[]{"Heavy","Sine","Shield","Prism","BluePrism"})
    {
        var sine = style=="Sine";
        var heavy = style=="Heavy";
        var prism = style is "Prism" or "BluePrism";
        var shield = style is "Shield" or "BluePrism";
        var folder = heavy ? "DualMachinePistols" : sine ? "MicrowaveGun" : "HeavyParticleCannon";
        var name = "WPN_" + (heavy ? "DualMPs" : folder);
        var path = $"/Game/WeaponsNTools/{folder}/{name}";
        var stock = new UAsset(CookedPath(sourceContent,path), EngineVersion.VER_UE4_27);
        var cls = stock.Exports.OfType<ClassExport>().Single();
        if (ResolveIndex(stock,cls.SuperStruct)!="/Script/FSD."+(sine ? "MicrowaveWeapon" : folder))
            throw new InvalidDataException("Unexpected presentation base class for "+name);
        var fields = cls.LoadedProperties.OfType<UAssetAPI.FieldTypes.FObjectProperty>()
            .ToDictionary(p=>p.Name.ToString(), p=>ResolveIndex(stock,p.PropertyClass));
        var expected = new Dictionary<string,string>();
        if(sine) expected["AC_ChargeLevel"]="/Script/Engine.AudioComponent";
        if(prism) expected["FireStartAndLoop"]="/Script/FSD.FSDAudioComponent";
        if(shield)
        {
            expected["PointLight1"]=expected["PointLight2"]="/Script/Engine.PointLightComponent";
            expected["MuzzleLight"]="/Script/FSD.FirstPersonPointLightComponent";
        }
        foreach(var (field,type) in expected)
            if(fields[field]!=type) throw new InvalidDataException("Unexpected stock presentation field "+field);
        var helper = $"BP_DOR_{style}Presentation";
        var package = root+"AdaptedComponents/"+folder+"/"+helper;
        var file = CookedPath(cookedContent,package);
        var leaf = new UAsset(CookedPath(cookedContent,root+$"AdaptedLeaves/{folder}/UPG_DOR_{style}Presentation"),
            EngineVersion.VER_UE4_27);
        var upgrade = leaf.Exports.OfType<NormalExport>().Single(e=>e.ObjectName.ToString()=="UPG_DOR_"+style+"Presentation");
        if(ResolveIndex(leaf,upgrade.ClassIndex)!="/Script/FSD.AddComponentUpgrade" || IsServerOnlyUpgrade(leaf,upgrade) ||
           ResolveIndex(leaf,upgrade.Data.OfType<ObjectPropertyData>().Single(p=>p.Name.ToString()=="ComponentClass").Value)
               !=package+"."+helper+"_C")
            throw new InvalidDataException("Presentation component missing for client "+style);
        void Verify(UAsset child)
        {
            var names = child.GetNameMapIndexList().Select(n=>n.ToString()).ToHashSet();
            if(names.Any(n=>n.StartsWith(compile,StringComparison.Ordinal) || n.StartsWith("/Game/DORShardCompileOnly/",StringComparison.Ordinal)) ||
                !names.Contains("OnEqipped") || !names.Contains("DOR_PresentWeapon") ||
                (!heavy && !ParentImports(child,path,stock).Contains(path+"."+name+"_C")))
                throw new InvalidDataException("Unexpected presentation imports for "+style);
            var body = child.Exports.OfType<FunctionExport>().Single(fn=>fn.ObjectName.ToString()=="DOR_PresentWeapon");
            var properties = new HashSet<string>();
            var visuals = new HashSet<string>();
            uint offset = 0;
            foreach(var node in body.ScriptBytecode)
                node.Visit(child, ref offset, (e,_)=>{
                    if(e is EX_InstanceVariable v)
                        properties.Add(ResolveIndex(child,v.Variable.New.ResolvedOwner)+"."+v.Variable.New.Path[0]);
                    if(e is EX_StringConst s && s.Value.StartsWith("/Game/",StringComparison.Ordinal))
                        visuals.Add(s.Value);
                });
            foreach(var field in expected.Keys)
                if(!properties.Contains(path+"."+name+"_C."+field))
                    throw new InvalidDataException("Presentation lost stock field "+field);
            if(prism)
            {
                VerifyPrismTemplates(child,stock);
                foreach(var field in new[]{"FirstPersonShotgunBeams","ThirdPersonShotgunBeams"})
                    if(!properties.Contains("/Script/FSD.HeavyParticleCannon."+field))
                        throw new InvalidDataException("Presentation lost prism array "+field);
            }
            var native = Enumerable.Range(1,stock.Imports.Count).Select(i=>ResolveIndex(stock,new FPackageIndex(-i))).ToHashSet();
            if(visuals.Count!=(heavy ? 1 : sine ? 2 : shield ? (prism ? 9 : 8) : 2) ||
               !visuals.IsSubsetOf(native) ||
               (shield && !visuals.Any(p=>p.EndsWith(".NS_ShieldTransferBeam_HPC",StringComparison.Ordinal))))
                throw new InvalidDataException("Stock visual asset contract changed for "+style+": "+string.Join(", ",visuals));
        }
        var original = new UAsset(file,EngineVersion.VER_UE4_27);
        if(!heavy && original.Imports.Any(i=>i.ObjectName.ToString()==compile+name))
        {
            var replacements = new Dictionary<string,string>{{compile+name,path}};
            if(prism) RedirectShardAlias(original,replacements,"BP_DOR_PrismBeams","HeavyParticleCannon",false);
            var scratch = Path.Combine(Path.GetDirectoryName(file)!, ".visual-"+Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(scratch);
            try
            {
                var temp = Path.Combine(scratch,Path.GetFileName(file));
                RenameExact(original,replacements);
                original.Write(temp);
                Verify(new UAsset(temp,EngineVersion.VER_UE4_27));
                if(!File.ReadAllBytes(Path.ChangeExtension(temp,".uexp")).SequenceEqual(File.ReadAllBytes(Path.ChangeExtension(file,".uexp"))))
                    throw new InvalidDataException("Presentation redirect changed bytecode for "+style);
                File.Move(temp,file,true);
            }
            finally {Directory.Delete(scratch,true);}
        }
        else Verify(original);
        Console.WriteLine($"Verified {style} presentation, client upgrade, stock fields and visual assets.");
    }
}

static void RedirectManualReticle(string cookedContent, string sourceContent, string name)
{
    const string compile = "/Game/DORManualImpactCompileOnly/";
    const string weapon = "WPN_GrenadeLauncher";
    const string widget = "HUD_CroNewGrenadeLauncher";
    const string gun = "/Game/WeaponsNTools/GrenadeLauncher/" + weapon;
    const string hud = "/Game/WeaponsNTools/_Crosshairs/NewCrossHairs/" + widget;
    var launcher = name == "BP_DOR579_Launcher";
    var childPath = CookedPath(cookedContent, "/Game/DualOverclockReward/" +
        (launcher ? "AdaptedComponents" : "AdaptedProjectiles") + "/GrenadeLauncher/" + name);
    var stockGun = new UAsset(CookedPath(sourceContent, gun), EngineVersion.VER_UE4_27);
    var stockHud = new UAsset(CookedPath(sourceContent, hud), EngineVersion.VER_UE4_27);
    var latest = stockGun.Exports.OfType<ClassExport>().Single().LoadedProperties
        .OfType<UAssetAPI.FieldTypes.FObjectProperty>().Single(p => p.Name.ToString() == "LatestProjectile");
    var color = stockHud.Exports.OfType<FunctionExport>().Single(fn => fn.ObjectName.ToString() == "ChangeColorOfDot");
    if (ResolveIndex(stockGun, latest.PropertyClass) != "/Game/WeaponsNTools/GrenadeLauncher/PRJ_GrenadeLauncher.PRJ_GrenadeLauncher_C" ||
        !color.FunctionFlags.HasFlag(EFunctionFlags.FUNC_BlueprintCallable) ||
        color.LoadedProperties.Where(p => p.PropertyFlags.HasFlag(EPropertyFlags.CPF_Parm)).Single()
            is not UAssetAPI.FieldTypes.FStructProperty tint || tint.Name.ToString() != "NewColor" ||
        ResolveIndex(stockHud, tint.Struct) != "/Script/CoreUObject.Color")
        throw new InvalidDataException("Stock PGL projectile tracking or dot color signature changed.");
    void Verify(UAsset child, string weaponPath, string widgetPath)
    {
        var body = child.Exports.OfType<FunctionExport>().Single(fn => fn.ObjectName.ToString() == "DOR_ResetManualDot");
        if (!ParentImports(child, weaponPath, stockGun).Contains(weaponPath + "." + weapon + "_C") ||
            !ParentImports(child, widgetPath, stockHud).Contains(widgetPath + "." + widget + "_C") ||
            !child.GetNameMapIndexList().Any(n => n.ToString() == "LatestProjectile") ||
            !child.GetNameMapIndexList().Any(n => n.ToString() == "IsLocallyControlled") ||
            body.ScriptBytecode is not {Length: > 0})
            throw new InvalidDataException($"Missing stock PGL owner, widget or reset in {name}.");
    }
    var original = new UAsset(childPath, EngineVersion.VER_UE4_27);
    if (!original.GetNameMapIndexList().Any(n => n.ToString() == compile + weapon))
    {
        Verify(original, gun, hud);
        return;
    }
    Verify(original, compile + weapon, compile + widget);
    var scratch = Path.Combine(Path.GetDirectoryName(childPath)!, ".manual-dot-" + Guid.NewGuid().ToString("N"));
    Directory.CreateDirectory(scratch);
    try
    {
        var temp = Path.Combine(scratch, Path.GetFileName(childPath));
        RenameExact(original, new Dictionary<string,string>{{compile + weapon,gun},{compile + widget,hud}});
        original.Write(temp);
        Verify(new UAsset(temp, EngineVersion.VER_UE4_27), gun, hud);
        if (!File.ReadAllBytes(Path.ChangeExtension(temp,".uexp")).SequenceEqual(File.ReadAllBytes(Path.ChangeExtension(childPath,".uexp"))))
            throw new InvalidDataException($"PGL reticle redirect changed the export payload in {name}.");
        File.Move(temp, childPath, true);
    }
    finally { Directory.Delete(scratch, true); }
}

static void RedirectSupercellParent(string cookedContent, string sourceContent, bool manual, bool hyper = false, bool mini = false)
{
    const string parentName = "BP_SupercellPayload_ElectricField";
    const string privateParent = "/Game/DORFieldCompileOnly/" + parentName;
    const string stockParent = "/Game/WeaponsNTools/GrenadeLauncher/" + parentName;
    const string compileProjectile = "/Game/DORFieldCompileOnly/PRJ_GrenadeLauncher";
    const string stockProjectile = "/Game/WeaponsNTools/GrenadeLauncher/PRJ_GrenadeLauncher";
    const string stageMethod = "SetDamageBonusForManualDetonation";
    var childName = mini ? "BP_DOR586_MiniField" : hyper ? "BP_DOR580_Field" : manual ? "BP_DOR579_Field" : "BP_DOR578_Field";
    var childPackage = "/Game/DualOverclockReward/AdaptedComponents/GrenadeLauncher/" + childName;
    var childPath = CookedPath(cookedContent, childPackage);
    var stock = new UAsset(CookedPath(sourceContent,stockParent), EngineVersion.VER_UE4_27);
    var stockClass = stock.Exports.OfType<ClassExport>().Single(x => x.ObjectName.ToString() == parentName + "_C");
    if (ResolveIndex(stock,stockClass.SuperStruct) != "/Script/FSD.ElectricField" ||
        stock.Exports.OfType<FunctionExport>().Any(x => x.ObjectName.ToString() is "ReceiveBeginPlay" or "UserConstructionScript") ||
        !stock.Exports.OfType<FunctionExport>().Any(x => x.ObjectName.ToString() == "Receive_OnFieldActivated"))
        throw new InvalidDataException("Stock electric-field ancestry or event contract changed.");
    if (manual)
    {
        var projectile = new UAsset(CookedPath(sourceContent,stockProjectile), EngineVersion.VER_UE4_27);
        var method = projectile.Exports.OfType<FunctionExport>().Single(x => x.ObjectName.ToString() == stageMethod);
        var projectileClass = projectile.Exports.OfType<ClassExport>().Single(x => x.ObjectName.ToString() == "PRJ_GrenadeLauncher_C");
        var damage = projectileClass.LoadedProperties.OfType<UAssetAPI.FieldTypes.FObjectProperty>()
            .Single(x => x.Name.ToString() == "Damage");
        if (ResolveIndex(projectile,method.OuterIndex) != "PRJ_GrenadeLauncher_C" ||
            ResolveIndex(projectile,damage.PropertyClass) != "/Script/FSD.DamageComponent" ||
            !method.FunctionFlags.HasFlag(EFunctionFlags.FUNC_BlueprintCallable) ||
            method.LoadedProperties.Any(p => p.PropertyFlags.HasFlag(EPropertyFlags.CPF_Parm)))
            throw new InvalidDataException("Stock manual stage signature changed.");
    }

    bool HasName(UAsset a, string name) => a.GetNameMapIndexList().Any(x => x.ToString() == name);
    void Verify(UAsset a,string parent,string projectile)
    {
        var cls = a.Exports.OfType<ClassExport>().Single();
        var cdo = a.Exports.OfType<NormalExport>().Single(x => x.ObjectName.ToString() == "Default__" + childName + "_C");
        var parentClass = parent + "." + parentName + "_C";
        if (cls.ObjectName.ToString() != childName + "_C" || ResolveIndex(a,cls.SuperStruct) != parentClass ||
            ResolveIndex(a,cls.SuperIndex) != parentClass || ResolveIndex(a,cdo.TemplateIndex) != parent + ".Default__" + parentName + "_C" ||
            cdo.TemplateIndex.Index >= 0 || a.Imports[-1-cdo.TemplateIndex.Index].ClassPackage.ToString() != parent ||
            cdo.Data.Any(p => p.Name.ToString() != "UberGraphFrame") || !HasName(a,childPackage))
            throw new InvalidDataException("Unexpected private field class, CDO template, or locally overridden defaults.");
        var parentReferences = ParentImports(a,parent,stock);
        if (!parentReferences.SetEquals(new[]{parent,parentClass,parent + ".Default__" + parentName + "_C"}))
            throw new InvalidDataException("The field child imports additional objects from its compile parent.");
        var functions = a.Exports.OfType<FunctionExport>().Select(f => f.ObjectName.ToString()).ToHashSet();
        var expectedFunctions = mini ? new[]{"UserConstructionScript"} : hyper
            ? new[]{"DOR_FollowHost","DOR_HostDied","DOR_HostDestroyed","DOR_ReleaseHost","ReceiveEndPlay"}
            : manual ? new[]{"UserConstructionScript"} : new[]{"UserConstructionScript","ReceiveBeginPlay","DOR_SpawnRadiation"};
        foreach (var name in expectedFunctions)
            if (!functions.Contains(name)) throw new InvalidDataException("Missing field function " + name);
        var requiredFields = mini
            ? new[]{"FieldDuration","FieldRadius","ElectricDamagePerTick","HeatDamagePerTick"}
            : hyper ? Array.Empty<string>() : manual
            ? new[]{"FieldRadius","ElectricDamagePerTick","HeatDamagePerTick"}
            : new[]{"FieldDuration","DamageTickInterval","ElectricDamagePerTick","HeatDamagePerTick"};
        foreach (var name in requiredFields)
            if (!HasName(a,name) || cls.LoadedProperties.Any(p => p.Name.ToString() == name))
                throw new InvalidDataException("Missing or shadowed inherited field " + name);
        if (mini && (functions.Contains("ReceiveBeginPlay") || HasName(a,"DamageTickInterval")))
            throw new InvalidDataException("The mini field must retain native activation and damage cadence.");
        if (manual)
        {
            var projectileClass = projectile + ".PRJ_GrenadeLauncher_C";
            var projectileReferences = ParentImports(a,projectile,new UAsset(CookedPath(sourceContent,stockProjectile),EngineVersion.VER_UE4_27));
            projectileReferences.Remove(projectile+".Default__PRJ_GrenadeLauncher_C");
            if (!projectileReferences.Remove(projectile) || !projectileReferences.Remove(projectileClass) ||
                (projectileReferences.Count > 0 && !projectileReferences.SetEquals(new[]{projectileClass + "." + stageMethod})) ||
                !HasName(a,stageMethod) || !HasName(a,"Damage"))
                throw new InvalidDataException("Unexpected manual stage class or function imports.");
        }
    }
    var child = new UAsset(childPath, EngineVersion.VER_UE4_27);
    if (!HasName(child, privateParent))
    {
        Verify(child,stockParent,stockProjectile);
        if (manual && HasName(child,compileProjectile)) throw new InvalidDataException("Field still contains its compile projectile.");
        return;
    }
    Verify(child,privateParent,compileProjectile);
    if (HasName(child,stockParent) || (manual && HasName(child,stockProjectile)))
        throw new InvalidDataException("Field contains both compile and runtime imports.");
    var scratch = Path.Combine(Path.GetDirectoryName(childPath)!, ".field-parent-" + Guid.NewGuid().ToString("N"));
    Directory.CreateDirectory(scratch);
    try
    {
        var temp = Path.Combine(scratch, Path.GetFileName(childPath));
        var redirects = new Dictionary<string,string>{{privateParent,stockParent}};
        if (manual) redirects.Add(compileProjectile,stockProjectile);
        RenameExact(child, redirects);
        child.Write(temp);
        var reloaded = new UAsset(temp, EngineVersion.VER_UE4_27);
        Verify(reloaded,stockParent,stockProjectile);
        if (HasName(reloaded,privateParent) || (manual && HasName(reloaded,compileProjectile)) ||
            !File.ReadAllBytes(Path.ChangeExtension(temp,".uexp")).SequenceEqual(File.ReadAllBytes(Path.ChangeExtension(childPath,".uexp"))))
            throw new InvalidDataException("Parent redirect changed the field payload or retained the compile parent.");
        // All export/bytecode bytes are identical. Replace only the private header.
        File.Move(temp, childPath, true);
    }
    finally { Directory.Delete(scratch,true); }
    Console.WriteLine($"Verified {childName} runtime imports and identical export payload.");
}

static void RedirectPGLProjectileParent(string cookedContent, string sourceContent, string childName)
{
    var manual = childName != "PRJ_DOR580_HyperField";
    var manualHyper = childName == "PRJ_DOR582_ManualHyper";
    var compileParent = (manual ? "/Game/DORManualImpactCompileOnly/" : "/Game/DORHyperCompileOnly/") + "PRJ_GrenadeLauncher";
    const string stockParent = "/Game/WeaponsNTools/GrenadeLauncher/PRJ_GrenadeLauncher";
    var childPackage = "/Game/DualOverclockReward/AdaptedProjectiles/GrenadeLauncher/" + childName;
    const string parentClassName = "PRJ_GrenadeLauncher_C";
    const string parentCdoName = "Default__" + parentClassName;
    const string impactName = "OnImpacted";
    const string spawnName = "SpawnElectricField";
    const string stageName = "SetDamageBonusForManualDetonation";

    var stock = new UAsset(CookedPath(sourceContent,stockParent), EngineVersion.VER_UE4_27);
    var stockClass = stock.Exports.OfType<ClassExport>().Single(x => x.ObjectName.ToString() == parentClassName);
    var impact = stock.Exports.OfType<FunctionExport>().Single(x => x.ObjectName.ToString() == impactName);
    var parameters = impact.LoadedProperties.Where(p => p.PropertyFlags.HasFlag(EPropertyFlags.CPF_Parm))
        .Select(p => p.Name.ToString()).ToArray();
    var spawner = stockClass.LoadedProperties.OfType<UAssetAPI.FieldTypes.FObjectProperty>()
        .Single(x => x.Name.ToString() == "ElectricFieldSpawner");
    if (ResolveIndex(stock,stockClass.SuperStruct) != "/Script/FSD.Projectile" ||
        ResolveIndex(stock,impact.OuterIndex) != parentClassName ||
        !parameters.SequenceEqual(new[]{"PredictedImpact","HitResult"}) ||
        ResolveIndex(stock,spawner.PropertyClass) != "/Script/FSD.ElectricFieldSpawner")
        throw new InvalidDataException("Stock PGL projectile, impact signature, or spawner contract changed.");
    if (manual)
    {
        var stage = stock.Exports.OfType<FunctionExport>().Single(x => x.ObjectName.ToString() == stageName);
        var damage = stockClass.LoadedProperties.OfType<UAssetAPI.FieldTypes.FObjectProperty>()
            .Single(x => x.Name.ToString() == "Damage");
        if (ResolveIndex(stock,stage.OuterIndex) != parentClassName ||
            !stage.FunctionFlags.HasFlag(EFunctionFlags.FUNC_BlueprintCallable) ||
            stage.LoadedProperties.Any(p => p.PropertyFlags.HasFlag(EPropertyFlags.CPF_Parm)) ||
            ResolveIndex(stock,damage.PropertyClass) != "/Script/FSD.DamageComponent" ||
            !stockClass.LoadedProperties.Any(p => p.Name.ToString() == "IsManualDetonationType"))
            throw new InvalidDataException("Stock manual stage and projectile flag contract changed.");
    }

    bool HasName(UAsset a, string name) => a.GetNameMapIndexList().Any(x => x.ToString() == name);
    void Verify(UAsset a, string parent)
    {
        var cls = a.Exports.OfType<ClassExport>().Single();
        var cdo = a.Exports.OfType<NormalExport>().Single(x => x.ObjectName.ToString() == "Default__" + childName + "_C");
        var parentClass = parent + "." + parentClassName;
        var parentCall = parentClass + "." + impactName;
        if (cls.ObjectName.ToString() != childName + "_C" || ResolveIndex(a,cls.SuperStruct) != parentClass ||
            ResolveIndex(a,cls.SuperIndex) != parentClass || ResolveIndex(a,cdo.TemplateIndex) != parent + "." + parentCdoName ||
            cdo.TemplateIndex.Index >= 0 || a.Imports[-1-cdo.TemplateIndex.Index].ClassPackage.ToString() != parent ||
            !HasName(a,childPackage) ||
            HasName(a,"/Game/DORHyperCompileOnly/SpawnerSignature"))
            throw new InvalidDataException("Unexpected Hyper child class, private spawner class import, or CDO defaults.");
        CheckProjectileDefaults(a,cdo,parent+"."+parentCdoName,stock);
        var references = ParentImports(a,parent,stock);
        if (!references.SetEquals(new[]{parent,parentClass,parent + "." + parentCdoName,parentCall}))
            throw new InvalidDataException("Unexpected Hyper parent class, archetype, or function imports.");

        var callsToParent = 0;
        var callsToSpawner = 0;
        var callsToStage = 0;
        foreach (var function in a.Exports.OfType<FunctionExport>())
        {
            if (function.ObjectName.ToString() == "UserConstructionScript")
                throw new InvalidDataException("Hyper child overrides the stock construction script.");
            if (function.ScriptBytecode is null) continue;
            uint offset = 0;
            foreach (var expression in function.ScriptBytecode)
                expression.Visit(a, ref offset, (node,_) =>
                {
                    if (node is EX_FinalFunction final && ResolveIndex(a,final.StackNode) == parentCall &&
                        final.Parameters.Length == 2) callsToParent++;
                    if (node is EX_VirtualFunction virtualCall)
                    {
                        if (virtualCall.VirtualFunctionName.ToString() == spawnName &&
                            virtualCall.Parameters.Length == 2 && function.ObjectName.ToString() == "DOR_DeployHyperField") callsToSpawner++;
                        if (virtualCall.VirtualFunctionName.ToString() == stageName &&
                            virtualCall.Parameters.Length == 0 && function.ObjectName.ToString() == "DOR_PrepareManualFinalImpact") callsToStage++;
                    }
                });
        }
        if (callsToParent != 1 || callsToSpawner != (manual ? 0 : 1) || callsToStage != (manualHyper ? 1 : 0))
            throw new InvalidDataException("PGL child must pass both impact inputs to the actual parent and use its expected name-dispatched extension call.");
        if (manual)
        {
            var ownFunctions = a.Exports.OfType<FunctionExport>().Select(f => f.ObjectName.ToString()).ToHashSet();
            var expected = manualHyper
                ? new[]{"OnInitialized","DOR_SuppressInitialDirectDamage","DOR_RestoreHyperHit"}
                : new[]{"DOR_ScaleManualRadiation","DOR_SizeManualNuke","DOR_AllManualNuke","DOR_PrepareManualFinalImpact"};
            if (!expected.All(ownFunctions.Contains))
                throw new InvalidDataException("Manual projectile is missing its private final-impact extension.");
            var inherited = manualHyper
                ? new[]{"Damage","IsManualDetonationType","IsHyper","StuckImpact"}
                : new[]{"Damage","IsManualDetonationType","DoOnImpact","ProjectileExplosionMiniNuke",
                    "ManualDetonationDamageTime","ManualDetonationDamageBonus","ManualDetonationRadiusBonus"};
            if (!manualHyper && (!a.Exports.OfType<FunctionExport>().Single(f=>f.ObjectName.ToString()=="DOR_AllManualNuke")
                    .FunctionFlags.HasFlag(EFunctionFlags.FUNC_Net | EFunctionFlags.FUNC_NetReliable | EFunctionFlags.FUNC_NetMulticast) ||
                inherited.Where(n=>n!="DoOnImpact").Any(n=>!stockClass.LoadedProperties.Any(p=>p.Name.ToString()==n)) ||
                new[]{"DamageRadius","RadialDamage","GetGameTimeSinceActivation","SetEmitterEnable","ExplosionEffect"}
                    .Any(n=>!HasName(a,n))))
                throw new InvalidDataException("Manual Fat Boy lost its stock fields, live staging or replicated impact.");
            if (inherited.Any(name => !HasName(a,name) || cls.LoadedProperties.Any(p => p.Name.ToString() == name)))
                throw new InvalidDataException("Manual projectile has a missing or shadowed inherited member.");
        }
    }

    var childPath = CookedPath(cookedContent,childPackage);
    var child = new UAsset(childPath, EngineVersion.VER_UE4_27);
    if (!HasName(child,compileParent))
    {
        Verify(child,stockParent);
        return;
    }
    Verify(child,compileParent);
    if (HasName(child,stockParent))
        throw new InvalidDataException("Hyper child contains both compile and stock imports.");
    var scratch = Path.Combine(Path.GetDirectoryName(childPath)!, ".hyper-parent-" + Guid.NewGuid().ToString("N"));
    Directory.CreateDirectory(scratch);
    try
    {
        var temp = Path.Combine(scratch, Path.GetFileName(childPath));
        RenameExact(child,new Dictionary<string,string>{{compileParent,stockParent}});
        child.Write(temp);
        var reloaded = new UAsset(temp, EngineVersion.VER_UE4_27);
        Verify(reloaded,stockParent);
        if (HasName(reloaded,compileParent) ||
            !File.ReadAllBytes(Path.ChangeExtension(temp,".uexp")).SequenceEqual(File.ReadAllBytes(Path.ChangeExtension(childPath,".uexp"))))
            throw new InvalidDataException("PGL parent redirect changed the project's export payload.");
        File.Move(temp,childPath,true);
    }
    finally { Directory.Delete(scratch,true); }
    Console.WriteLine($"Verified {childName} projectile parent call and identical export payload.");
}

static void RedirectSmartClusterParent(string cookedContent, string sourceContent, bool manual, bool hyper,
                                       bool supercell = false)
{
    var earlySplit = hyper || supercell;
    var compileParent = (earlySplit ? "/Game/DORSmartClusterVariantCompileOnly/" : "/Game/DORSmartClusterCompileOnly/") +
        "PRJ_GrenadeLauncher";
    const string stockParent = "/Game/WeaponsNTools/GrenadeLauncher/PRJ_GrenadeLauncher";
    const string parentClass = "PRJ_GrenadeLauncher_C";
    const string clampName = "ClampDownwardVelocity";
    const string spawnName = "SpawnCluster";
    const string stageName = "SetDamageBonusForManualDetonation";
    const string manualName = "OnManualDetonationUpgrade";
    var name = supercell ? "PRJ_DOR586_SmartClusterSupercell" : hyper ? "PRJ_DOR585_SmartClusterHyper" :
        manual ? "PRJ_DOR584_SmartClusterManual" : "PRJ_DOR583_SmartClusterRJ";
    var stock = new UAsset(CookedPath(sourceContent,stockParent),EngineVersion.VER_UE4_27);
    var stockClass = stock.Exports.OfType<ClassExport>().Single(e => e.ObjectName.ToString()==parentClass);
    var stockFunctions = stock.Exports.OfType<FunctionExport>().ToDictionary(e => e.ObjectName.ToString());

    static string[] Parameters(FunctionExport fn) => fn.LoadedProperties
        .Where(p => p.PropertyFlags.HasFlag(EPropertyFlags.CPF_Parm)).Select(p => p.Name.ToString()).ToArray();

    static int CountCalls(UAsset asset, FunctionExport function, Func<KismetExpression,bool> matches)
    {
        int count = 0;
        uint offset = 0;
        foreach (var expression in function.ScriptBytecode)
            expression.Visit(asset,ref offset,(node,_) => { if (matches(node)) count++; });
        return count;
    }

    var clamp = stockFunctions[clampName];
    var spawn = stockFunctions[spawnName];
    var projectileParam = clamp.LoadedProperties.OfType<UAssetAPI.FieldTypes.FObjectProperty>()
        .Single(p => p.Name.ToString()=="Projectile");
    if (ResolveIndex(stock,stockClass.SuperStruct)!="/Script/FSD.Projectile" ||
        ResolveIndex(stock,projectileParam.PropertyClass)!="/Script/FSD.Projectile" ||
        !Parameters(clamp).SequenceEqual(new[]{"Projectile","MaxVelocityDown"}) ||
        !clamp.FunctionFlags.HasFlag(EFunctionFlags.FUNC_BlueprintEvent) ||
        (clamp.FunctionFlags & (EFunctionFlags.FUNC_Final | EFunctionFlags.FUNC_Static | EFunctionFlags.FUNC_Native)) != 0 ||
        !Parameters(spawn).SequenceEqual(new[]{"InDirection","IsImpact","ImpactNormal"}) ||
        CountCalls(stock,spawn,node => node is EX_VirtualFunction call &&
            call.VirtualFunctionName.ToString()==clampName && call.Parameters.Length==2)!=2 ||
        (manual && (Parameters(stockFunctions[stageName]).Length!=0 || stockFunctions.ContainsKey("OnInitialized") ||
            !Parameters(stockFunctions[manualName]).SequenceEqual(new[]{"DamagePerStage","TimeBetweenStages","RadiusPerStage"}))))
        throw new InvalidDataException("Stock Smart Cluster spawn, velocity hook or manual signature changed.");

    if (supercell && (!stockClass.LoadedProperties.Any(p => p.Name.ToString()=="IsSupercellPayloadType") ||
        CountCalls(stock,stockFunctions["ExecuteUbergraph_PRJ_GrenadeLauncher"],node => node is EX_FinalFunction call &&
            ResolveIndex(stock,call.StackNode).EndsWith(".SpawnElectricField",StringComparison.Ordinal))!=1))
        throw new InvalidDataException("Stock Supercell impact flag or field spawner changed.");

    bool HasName(UAsset asset, string value) => asset.GetNameMapIndexList().Any(n => n.ToString()==value);
    void Verify(UAsset asset,string parent)
    {
        var cls = asset.Exports.OfType<ClassExport>().Single();
        var cdo = asset.Exports.OfType<NormalExport>().Single(e => e.ObjectName.ToString()=="Default__"+name+"_C");
        var parentType = parent+"."+parentClass;
        var parentCdo = parent+".Default__"+parentClass;
        var parentCall = parentType+"."+clampName;
        var parentImpact = parentType+".OnImpacted";
        if (cls.ObjectName.ToString()!=name+"_C" || ResolveIndex(asset,cls.SuperStruct)!=parentType ||
            ResolveIndex(asset,cls.SuperIndex)!=parentType || ResolveIndex(asset,cdo.TemplateIndex)!=parentCdo ||
            cdo.TemplateIndex.Index>=0 || asset.Imports[-1-cdo.TemplateIndex.Index].ClassPackage.ToString()!=parent)
            throw new InvalidDataException("Unexpected Smart Cluster projectile class, parent CDO or local defaults.");
        CheckProjectileDefaults(asset,cdo,parentCdo,stock);
        var imports = ParentImports(asset,parent,stock);
        var parentImports = earlySplit
            ? new[]{parent,parentType,parentCdo,parentCall,parentImpact}
            : new[]{parent,parentType,parentCdo,parentCall};
        if (!imports.SetEquals(parentImports))
            throw new InvalidDataException("Unexpected Smart Cluster compile-parent import.");
        var functions = asset.Exports.OfType<FunctionExport>().ToDictionary(e => e.ObjectName.ToString());
        var velocityHook = functions[clampName];
        if (functions.ContainsKey("UserConstructionScript") || !Parameters(velocityHook).SequenceEqual(Parameters(clamp)) ||
            CountCalls(asset,velocityHook,node => node is EX_FinalFunction call &&
                ResolveIndex(asset,call.StackNode)==parentCall && call.Parameters.Length==2)!=1)
            throw new InvalidDataException("Smart Cluster child does not extend the original velocity hook.");
        var fields = earlySplit ? new[]{"Damage","ClusterHandle","IsSmartClusterType","IsProximityType","HitDirection","HitNormal"} : manual
            ? new[]{"Damage","ClusterCount","HasExploded","IsManualDetonationType","ManualDetonationDamageBonus","StuckImpact"}
            : new[]{"Damage","ForcePush","DoOnImpact2"};
        if (supercell) fields = fields.Append("IsSupercellPayloadType").ToArray();
        if (fields.Any(field => !HasName(asset,field) || cls.LoadedProperties.Any(p => p.Name.ToString()==field)))
            throw new InvalidDataException("Smart Cluster child is missing or shadows an inherited field.");
        if (earlySplit)
        {
            var impact = functions["OnImpacted"];
            var configure = functions[hyper ? "DOR_ConfigureHyperClusterChild" : "DOR_ConfigureSupercellClusterChild"];
            var capture = functions["DOR_CaptureEarlyCluster"];
            var earlySpawn = functions["DOR_SpawnEarlyCluster"];
            if (!Parameters(impact).SequenceEqual(Parameters(stockFunctions["OnImpacted"])) ||
                functions.Values.Where(f=>f.ScriptBytecode?.Length>0).Sum(f=>CountCalls(asset,f,
                    node=>node is EX_FinalFunction call && ResolveIndex(asset,call.StackNode)==parentImpact &&
                        call.Parameters.Length==2)) != 1 ||
                CountCalls(asset,earlySpawn,node=>node is EX_VirtualFunction call &&
                    call.VirtualFunctionName.ToString()==spawnName && call.Parameters.Length==3 &&
                    call.Parameters[1] is EX_True) != 1 ||
                CountCalls(asset,capture,node=>node is EX_FinalFunction call &&
                    ResolveIndex(asset,call.StackNode).EndsWith(".K2_ClearAndInvalidateTimerHandle",StringComparison.Ordinal)) != 1 ||
                !HasName(asset,"AddDamageBonusToComponent") ||
                configure.ScriptBytecode?.Length is not > 0)
                throw new InvalidDataException("Smart Cluster projectile lost its original impact, early split or conversion hook.");
            if (hyper && !HasName(asset,"DoOnSpawn"))
                throw new InvalidDataException("Hyper Smart Cluster lost its stock spawn event.");
            if (supercell)
            {
                const string fieldType = "/Game/DualOverclockReward/AdaptedComponents/GrenadeLauncher/BP_DOR586_MiniField.BP_DOR586_MiniField_C";
                if (functions.ContainsKey(spawnName) || !HasName(asset,"ElectricFieldClass") ||
                    !asset.Imports.Select((_,i) => ResolveIndex(asset,new FPackageIndex(-i-1))).Contains(fieldType) ||
                    CountCalls(asset,configure,node => node is EX_FinalFunction call &&
                        ResolveIndex(asset,call.StackNode).EndsWith(".SetClassPropertyByName",StringComparison.Ordinal))!=1)
                    throw new InvalidDataException("Supercell Smart Cluster lost its private field selection or overrides stock spawning.");
            }
        }
        else if (manual)
        {
            if (!functions.ContainsKey("OnInitialized") || !functions.ContainsKey("DOR_SuppressManualClusterContact") ||
                !functions.ContainsKey("OnImpacted") ||
                !Parameters(functions["OnImpacted"]).SequenceEqual(Parameters(stockFunctions["OnImpacted"])))
                throw new InvalidDataException("Manual Smart Cluster child is missing its native impact overrides.");
            var release = functions["DOR_ReleaseManualCluster"];
            bool Calls(KismetExpression node,string fn,int argc) => node is EX_VirtualFunction call &&
                call.VirtualFunctionName.ToString()==fn && call.Parameters.Length==argc;
            if (CountCalls(asset,functions["DOR_SuppressManualClusterContact"],node =>
                    Calls(node,manualName,3) && ((EX_VirtualFunction)node).Parameters.OfType<EX_FloatConst>()
                        .Select(p=>p.Value).SequenceEqual(new[]{70f,1f,65f}))!=1 ||
                CountCalls(asset,release,node => Calls(node,stageName,0))!=1 ||
                CountCalls(asset,release,node => Calls(node,spawnName,3))!=1 ||
                HasName(asset,"K2_SetTimerDelegate") || HasName(asset,"DamageAndCarveFromHit"))
                throw new InvalidDataException("Manual Smart Cluster child has an unexpected stage or explosion path.");
        }
        else if (functions.ContainsKey("OnImpacted") || !HasName(asset,"ForcePush"))
            throw new InvalidDataException("RJ250 Smart Cluster child must inherit the entire stock impact.");
    }

    var path = CookedPath(cookedContent,"/Game/DualOverclockReward/AdaptedProjectiles/GrenadeLauncher/"+name);
    var asset = new UAsset(path,EngineVersion.VER_UE4_27);
    if (!HasName(asset,compileParent))
    {
        Verify(asset,stockParent);
        return;
    }
    Verify(asset,compileParent);
    if (HasName(asset,stockParent))
        throw new InvalidDataException("Smart Cluster child contains both compile and runtime parents.");
    var scratch = Path.Combine(Path.GetDirectoryName(path)!, ".smart-parent-" + Guid.NewGuid().ToString("N"));
    Directory.CreateDirectory(scratch);
    try
    {
        var temp = Path.Combine(scratch,Path.GetFileName(path));
        RenameExact(asset,new Dictionary<string,string>{{compileParent,stockParent}});
        asset.Write(temp);
        var reloaded = new UAsset(temp,EngineVersion.VER_UE4_27);
        Verify(reloaded,stockParent);
        if (HasName(reloaded,compileParent) ||
            !File.ReadAllBytes(Path.ChangeExtension(temp,".uexp")).SequenceEqual(File.ReadAllBytes(Path.ChangeExtension(path,".uexp"))))
            throw new InvalidDataException("Smart Cluster parent redirect changed the export payload.");
        File.Move(temp,path,true);
    }
    finally { Directory.Delete(scratch,true); }
    Console.WriteLine($"Verified {name} stock projectile parent and identical export payload.");
}

// UAddComponentUpgrade defaults ServerOnly to true. The cooker omits equal values.
static bool IsServerOnlyUpgrade(UAsset asset, NormalExport upgrade) =>
    ResolveIndex(asset, upgrade.ClassIndex) == "/Script/FSD.AddComponentUpgrade" &&
    upgrade.Data.SingleOrDefault(prop => prop.Name.ToString()=="ServerOnly") is null or BoolPropertyData { Value:true };

static void VerifyNeuroLasso(string cookedContent)
{
    const string components = "/Game/DualOverclockReward/AdaptedComponents/LockOnRifle/";
    const string observerName = "BP_DOR303_NeuroLasso";
    const string slowName = "STE_DOR303_NeuroLasso";
    const string leafName = "UPG_DOR303_NeuroLasso";
    const string damageClass = "/Script/FSD.DamageComponent";
    const string signal = "OnTargetDamagedEvent";

    UAsset Load(string package) => new(CookedPath(cookedContent, package), EngineVersion.VER_UE4_27);
    static NormalExport Export(UAsset asset, string name) =>
        asset.Exports.OfType<NormalExport>().Single(exp => exp.ObjectName.ToString() == name);
    static T Field<T>(NormalExport exp, string name) where T : PropertyData =>
        exp.Data.OfType<T>().Single(field => field.Name.ToString() == name);
    static string ObjectField(UAsset asset, NormalExport exp, string name) =>
        ResolveIndex(asset, Field<ObjectPropertyData>(exp, name).Value);

    var leaf = Load("/Game/DualOverclockReward/AdaptedLeaves/LockOnRifle/" + leafName);
    var upgrade = Export(leaf, leafName);
    if (!IsServerOnlyUpgrade(leaf, upgrade) ||
        ObjectField(leaf, upgrade, "ComponentClass") != components + observerName + "." + observerName + "_C")
        throw new InvalidDataException("Neuro Lasso lost its authority-only upgrade.");

    var slow = Load(components + slowName);
    var cd = Export(slow, "Default__" + slowName + "_C");
    var items = Field<ArrayPropertyData>(cd, "StatusEffects").Value;
    var item = Export(slow, "MovementSpeedPerStack");
    if (ResolveIndex(slow, slow.Exports.OfType<ClassExport>().Single().SuperStruct) != "/Script/FSD.StatusEffect" ||
        !Field<BoolPropertyData>(cd, "CanStack").Value ||
        Field<IntPropertyData>(cd, "MaxStack").Value != 16 ||
        Field<FloatPropertyData>(cd, "Duration").Value != 3.5f ||
        !Field<BoolPropertyData>(cd, "RefreshDurationOnApplication").Value ||
        cd.Data.OfType<BoolPropertyData>().Any(field => field.Name.ToString() == "ApplyDurationAfterPop" && field.Value) ||
        items.Length != 1 || items[0] is not ObjectPropertyData statusItem || !statusItem.Value.IsExport() ||
        slow.Exports[statusItem.Value.Index - 1] != item ||
        ResolveIndex(slow, item.ClassIndex) != "/Script/FSD.StatChangeStatusEffectItem" ||
        Field<FloatPropertyData>(item, "StatChange").Value != .88f ||
        ObjectField(slow, item, "Stat") != "/Game/GameElements/PawnStats/PST_MovementSpeedPenalty.PST_MovementSpeedPenalty")
        throw new InvalidDataException("Neuro Lasso's private stack and movement data changed.");

    var observer = Load(components + observerName);
    var type = observer.Exports.OfType<ClassExport>().Single();
    var bound = type.LoadedProperties.OfType<UAssetAPI.FieldTypes.FObjectProperty>()
        .Single(prop => prop.Name.ToString() == "NeuroBoundDamage");
    if (ResolveIndex(observer, type.SuperStruct) != "/Script/Engine.ActorComponent" ||
        ResolveIndex(observer, bound.PropertyClass) != damageClass)
        throw new InvalidDataException("Neuro Lasso no longer listens to the native damage component.");

    int Count<T>(string function, Func<T, bool> matches) where T : KismetExpression
    {
        uint offset = 0;
        int count = 0;
        var body = observer.Exports.OfType<FunctionExport>().Single(fn => fn.ObjectName.ToString() == function);
        foreach (var expression in body.ScriptBytecode ?? Array.Empty<KismetExpression>())
            expression.Visit(observer, ref offset, (node, _) => { if (node is T match && matches(match)) count++; });
        return count;
    }
    bool NativeField(EX_InstanceVariable node, string name, string owner) =>
        node.Variable.New.Path.Length == 1 && node.Variable.New.Path[0].ToString() == name &&
        ResolveIndex(observer, node.Variable.New.ResolvedOwner) == owner;
    if (Count<EX_AddMulticastDelegate>("DOR_NeuroBind", _ => true) != 1 ||
        Count<EX_RemoveMulticastDelegate>("DOR_NeuroUnbind", _ => true) != 1 ||
        Count<EX_InstanceVariable>("DOR_NeuroBind", expr => NativeField(expr, signal, damageClass)) != 1 ||
        Count<EX_InstanceVariable>("DOR_NeuroUnbind", expr => NativeField(expr, signal, damageClass)) != 1 ||
        Count<EX_InstanceVariable>("DOR_NeuroHit", expr => NativeField(expr, "LastShotWasLockedOn", "/Script/FSD.LockOnWeapon")) != 1 ||
        Count<EX_FinalFunction>("DOR_NeuroHit", expr =>
            ResolveIndex(observer, expr.StackNode) == "/Script/FSD.StatusEffectsComponent.TryPushActiveStatusEffect") != 1)
        throw new InvalidDataException("Neuro Lasso no longer maps one locked-shot damage event to one status application.");
}

static void VerifyPrismTemplates(UAsset child, UAsset stock)
{
    const string type = "/Script/FSD.HeavyParticleCannon";
    const string cdo = "/Script/FSD.Default__HeavyParticleCannon";
    var templates = stock.Imports.Where(e=>ResolveIndex(stock,e.OuterIndex)==cdo)
        .ToDictionary(e=>e.ObjectName.ToString(),e=>e.ClassPackage+"."+e.ClassName);
    var roots = 0;
    foreach(var entry in child.Imports)
    {
        var outer = ResolveIndex(child,entry.OuterIndex);
        if(outer==type)
            throw new InvalidDataException("Unexpected dependency on native prism class: "+entry.ObjectName);
        if(outer!=cdo) continue;
        var name = entry.ObjectName.ToString();
        if(!templates.TryGetValue(name,out var expected) || expected!=entry.ClassPackage+"."+entry.ClassName)
            throw new InvalidDataException("Unknown native prism template: "+name);
        if(name=="Root") roots++;
    }
    if(roots!=2) throw new InvalidDataException("Missing native prism root or remapped scene template.");
}

static void RedirectShardAlias(UAsset original, Dictionary<string,string> names, string aliasName, string native, bool signal)
{
    const string compile = "/Game/DORShardCompileOnly/";
    const string fsd = "/Script/FSD";
    const string hitDelegate = "HitDelegate__DelegateSignature";
    const string aliasDelegate = "CosmeticOnHit__DelegateSignature";
    var aliasPackage = compile+aliasName;
    var aliasType = aliasName+"_C";
    var cls = original.Imports.Single(e=>e.ObjectName.ToString()==aliasType);
    var packageId = cls.OuterIndex;
    if (ResolveIndex(original,packageId)!=aliasPackage || cls.ClassName.ToString()!="BlueprintGeneratedClass")
        throw new InvalidDataException("Unknown prism signature class "+aliasType);
    var children = original.Imports.Where(e=>ResolveIndex(original,e.OuterIndex)==aliasPackage+"."+aliasType).ToArray();
    var defaults = original.Imports.Where(e=>e.OuterIndex.Index==packageId.Index && e!=cls).ToArray();
    if (children.Length!=1)
        throw new InvalidDataException("Unexpected prism helper dependency "+aliasType);
    if (signal)
    {
        var signature = children.Single();
        if (signature.ObjectName.ToString()!=aliasDelegate || signature.ClassName.ToString()!="Function")
            throw new InvalidDataException("Unexpected prism delegate contract.");
        signature.OuterIndex=packageId;
        signature.ClassName=new FName(original,"DelegateFunction");
        names.Add(aliasDelegate,hitDelegate);
    }
    else
    {
        // A Blueprint helper inherits a generated scene template. A native class
        // has no such child. Reuse the import of the native CDO's Root without
        // changing indices or renaming the stock Blueprint's own scene template.
        var scene = children.Single();
        var cdo = defaults.Single();
        var root = original.Imports.Single(e=>e.ObjectName.ToString()=="Root" &&
            ResolveIndex(original,e.OuterIndex)==aliasPackage+".Default__"+aliasType);
        if (native!="HeavyParticleCannon" || scene.ObjectName.ToString()!="DefaultSceneRoot_GEN_VARIABLE" ||
            scene.ClassPackage.ToString()!="/Script/Engine" || scene.ClassName.ToString()!="SceneComponent" ||
            root.ClassPackage.ToString()!=scene.ClassPackage.ToString() ||
            root.ClassName.ToString()!=scene.ClassName.ToString() || root.OuterIndex.Index!=-1-original.Imports.IndexOf(cdo))
            throw new InvalidDataException("Unexpected prism scene template.");
        scene.OuterIndex=root.OuterIndex;
        scene.ObjectName=root.ObjectName;
    }
    foreach (var entry in defaults)
    {
        if (entry.ObjectName.ToString()!="Default__"+aliasType || entry.ClassPackage.ToString()!=aliasPackage ||
            entry.ClassName.ToString()!=aliasType)
            throw new InvalidDataException("Unexpected prism CDO dependency.");
        names.Add("Default__"+aliasType,"Default__"+native);
    }
    cls.ClassPackage=new FName(original,"/Script/CoreUObject");
    cls.ClassName=new FName(original,"Class");
    names.Add(aliasPackage,fsd);
    names.Add(aliasType,native);
}

static void RedirectPrismSignal(string cookedContent, string mode, int index, string sourceContent)
{
    if ((mode,index) is not (("prismMagma",521) or ("platform",597) or ("support",598)))
        throw new InvalidDataException("Unexpected prism route.");
    const string root = "/Game/DualOverclockReward/";
    const string compile = "/Game/DORShardCompileOnly/";
    const string fsd = "/Script/FSD";
    const string hitDelegate = "HitDelegate__DelegateSignature";
    var helper = $"BP_DOR{index}_ShardShield";
    var package = root+"AdaptedComponents/HeavyParticleCannon/"+helper;
    var file = CookedPath(cookedContent,package);
    var leafName = $"UPG_DOR{index}_ShieldSupport";
    var leaf = new UAsset(CookedPath(cookedContent,root+"AdaptedLeaves/HeavyParticleCannon/"+leafName),EngineVersion.VER_UE4_27);
    var upgrade = leaf.Exports.OfType<NormalExport>().Single(e => e.ObjectName.ToString()==leafName);
    var drawsBeams = mode is "support" or "platform";
    if (ResolveIndex(leaf,upgrade.ClassIndex)!=fsd+".AddComponentUpgrade" || IsServerOnlyUpgrade(leaf,upgrade)==drawsBeams ||
        ResolveIndex(leaf,upgrade.Data.OfType<ObjectPropertyData>().Single(p=>p.Name.ToString()=="ComponentClass").Value)
            !=package+"."+helper+"_C")
        throw new InvalidDataException("Prism observer or client visibility changed.");
    var original = new UAsset(file,EngineVersion.VER_UE4_27);
    var names = new Dictionary<string,string>();
    void Verify(UAsset asset)
    {
        var c = asset.Exports.OfType<ClassExport>().Single();
        var scanner=c.LoadedProperties.OfType<UAssetAPI.FieldTypes.FObjectProperty>().Single(p=>p.Name.ToString()=="ShardBoundScanner");
        if (ResolveIndex(asset,c.SuperStruct)!="/Script/Engine.ActorComponent" ||
            ResolveIndex(asset,scanner.PropertyClass)!=fsd+".MultiHitscanComponent" ||
            asset.GetNameMapIndexList().Any(n=>n.ToString().StartsWith(compile,StringComparison.Ordinal)||n.ToString()=="OnFireComplete"))
            throw new InvalidDataException("Prism retained an authoring import or a non-broadcast completion delegate.");
        var functions=asset.Exports.OfType<FunctionExport>().ToDictionary(e=>e.ObjectName.ToString());
        int Count<T>(string fn,Func<T,bool> matches) where T:KismetExpression
        {
            uint offset=0;
            int count=0;
            foreach(var expression in functions[fn].ScriptBytecode)
                expression.Visit(asset,ref offset,(node,_)=>{if(node is T item && matches(item)) count++;});
            return count;
        }
        bool Field(EX_InstanceVariable node,string name,string owner) => node.Variable.New.Path.Length==1 &&
            node.Variable.New.Path[0].ToString()==name && ResolveIndex(asset,node.Variable.New.ResolvedOwner)==fsd+"."+owner;
        foreach(var fn in new[]{"DOR_ShardBind","DOR_ShardUnbind"})
        {
            var sigs=functions[fn].LoadedProperties.OfType<UAssetAPI.FieldTypes.FDelegateProperty>()
                .Select(p=>ResolveIndex(asset,p.SignatureFunction)).ToList();
            if(sigs.Count!=3 || sigs.Count(s=>s==fsd+"."+hitDelegate)!=2 ||
                !sigs.Contains(fsd+".WeaponFiredDelegate__DelegateSignature") ||
                Count<EX_InstanceVariable>(fn,x=>Field(x,"OnHit","MultiHitscanComponent"))!=1 ||
                Count<EX_InstanceVariable>(fn,x=>Field(x,"CosmeticOnHit","MultiHitscanComponent"))!=1 ||
                Count<EX_InstanceVariable>(fn,x=>Field(x,"OnWeaponFired","WeaponFireComponent"))!=1)
                throw new InvalidDataException($"Prism {fn} delegate signatures or owners changed: {string.Join(",",sigs)}");
        }
        if(Count<EX_AddMulticastDelegate>("DOR_ShardBind",_=>true)!=3 ||
           Count<EX_RemoveMulticastDelegate>("DOR_ShardUnbind",_=>true)!=3 ||
           !functions.ContainsKey("DOR_ShardFlush") || !functions.ContainsKey("DOR_ShardRemoteRay"))
            throw new InvalidDataException("Prism lost a scanner event or aggregate receiver.");
        if(drawsBeams)
        {
            VerifyPrismTemplates(asset,new UAsset(CookedPath(sourceContent,
                "/Game/WeaponsNTools/HeavyParticleCannon/WPN_HeavyParticleCannon"),EngineVersion.VER_UE4_27));
            foreach(var array in new[]{"FirstPersonShotgunBeams","ThirdPersonShotgunBeams","ImpactParticleComp"})
                if(Count<EX_InstanceVariable>("DOR_ShardDraw",x=>Field(x,array,"HeavyParticleCannon"))==0)
                    throw new InvalidDataException("Prism lost the native beam array "+array);
            if(asset.GetNameMapIndexList().Any(n=>n.ToString()=="DOR_ImpactSlots"))
                throw new InvalidDataException("Prism retained the compile-only impact array.");
        }
    }
    if(!original.Imports.Any(e=>e.ObjectName.ToString()==compile+"BP_DOR_PrismSignals"))
    {
        Verify(original);
        return;
    }
    RedirectShardAlias(original,names,"BP_DOR_PrismSignals","MultiHitscanComponent",true);
    if(drawsBeams)
    {
        RedirectShardAlias(original,names,"BP_DOR_PrismBeams","HeavyParticleCannon",false);
        names.Add("DOR_ImpactSlots","ImpactParticleComp");
    }
    var temp=Path.Combine(Path.GetDirectoryName(file)!, ".prism-"+Guid.NewGuid().ToString("N"));
    Directory.CreateDirectory(temp);
    try
    {
        var output=Path.Combine(temp,Path.GetFileName(file));
        RenameExact(original,names);
        original.Write(output);
        var checkedAsset=new UAsset(output,EngineVersion.VER_UE4_27);
        Verify(checkedAsset);
        if(checkedAsset.GetNameMapIndexList().Any(n=>names.ContainsKey(n.ToString())) ||
            !File.ReadAllBytes(Path.ChangeExtension(output,".uexp")).SequenceEqual(File.ReadAllBytes(Path.ChangeExtension(file,".uexp"))))
            throw new InvalidDataException("Prism import redirect changed bytecode or retained a stand-in.");
        File.Move(output,file,true);
    }
    finally {Directory.Delete(temp,true);}
    Console.WriteLine($"Verified {helper} native scan events, ownership and identical export bytes.");
}

static void RedirectShardReflectionSignal(string cookedContent, string mode, int index)
{
    if (mode is not ("feedback" or "boost" or "relay" or "magma"))
        throw new InvalidDataException($"Unknown Shard Shield mode {mode}.");
    const string compile = "/Game/DORShardCompileOnly/BP_DOR_ReflectionSignals";
    const string aliasClass = compile + ".BP_DOR_ReflectionSignals_C";
    const string nativeClass = "/Script/FSD.ReflectionHitscanComponent";
    const string flashCompile = "/Game/DORShardCompileOnly/WPN_HeavyParticleCannon";
    const string flashStock = "/Game/WeaponsNTools/HeavyParticleCannon/WPN_HeavyParticleCannon";
    // Steam 27284476: both 0x2A0 and 0x2D0 properties use the same native
    // signature (Location, Actor). The two multicast fields remain distinct.
    const string signature = "OverhealEffectDelegate__DelegateSignature";
    var signals = mode switch
    {
        "relay" => new[] { "OnPlayerHealHit", "OnOverhealEffect" },
        "magma" => new[] { "OnOverhealEffect" },
        _ => new[] { "OnPlayerHealHit" }
    };
    var name = $"BP_DOR{index}_ShardShield";
    var leafName = $"UPG_DOR{index}_ShieldSupport";
    var package = $"/Game/DualOverclockReward/AdaptedComponents/HeavyParticleCannon/{name}";
    var file = CookedPath(cookedContent, package);
    var leaf = new UAsset(CookedPath(cookedContent,
        $"/Game/DualOverclockReward/AdaptedLeaves/HeavyParticleCannon/{leafName}"), EngineVersion.VER_UE4_27);
    var upgrade = leaf.Exports.OfType<NormalExport>().Single(exp => exp.ObjectName.ToString() == leafName);
    if (!IsServerOnlyUpgrade(leaf, upgrade) ||
        ResolveIndex(leaf, upgrade.Data.OfType<ObjectPropertyData>().Single(prop => prop.Name.ToString() == "ComponentClass").Value)
            != package + "." + name + "_C")
        throw new InvalidDataException("Shard support lost its authority-only component leaf.");

    void Verify(UAsset asset, string classPath)
    {
        var type = asset.Exports.OfType<ClassExport>().Single();
        var scanner = type.LoadedProperties.OfType<UAssetAPI.FieldTypes.FObjectProperty>()
            .Single(prop => prop.Name.ToString() == "ShardBoundScanner");
        if (ResolveIndex(asset, type.SuperStruct) != "/Script/Engine.ActorComponent" ||
            ResolveIndex(asset, scanner.PropertyClass) != classPath)
            throw new InvalidDataException("Shard observer inheritance or receiver type changed.");
        foreach (var name in new[]{"DOR_ShardBind","DOR_ShardUnbind"})
        {
            var body = asset.Exports.OfType<FunctionExport>().Single(f => f.ObjectName.ToString()==name);
            var actual = body.LoadedProperties.OfType<UAssetAPI.FieldTypes.FDelegateProperty>()
                .Select(p => ResolveIndex(asset,p.SignatureFunction)).OrderBy(x=>x);
            var expected = signals.Select(s => classPath == nativeClass ? "/Script/FSD."+signature :
                aliasClass+"."+s+"__DelegateSignature").OrderBy(x=>x);
            if (!actual.SequenceEqual(expected))
                throw new InvalidDataException($"{name} has unexpected delegate signatures.");
        }

        int Count<T>(string function, Func<T, bool> predicate) where T : KismetExpression
        {
            uint offset = 0;
            var count = 0;
            var body = asset.Exports.OfType<FunctionExport>().Single(fn => fn.ObjectName.ToString() == function);
            foreach (var expression in body.ScriptBytecode ?? Array.Empty<KismetExpression>())
                expression.Visit(asset, ref offset, (node, _) => { if (node is T match && predicate(match)) count++; });
            return count;
        }

        int HealCalls(string function) =>
            Count<EX_FinalFunction>(function, node => ResolveIndex(asset, node.StackNode).EndsWith(".HealArmor", StringComparison.Ordinal)) +
            Count<EX_VirtualFunction>(function, node => node.VirtualFunctionName.ToString() == "HealArmor");
        if (mode=="relay")
        {
            var cannon = (classPath==nativeClass ? flashStock : flashCompile)+".WPN_HeavyParticleCannon_C";
            if (!asset.Imports.Any(entry=>entry.ObjectName.ToString()=="WPN_HeavyParticleCannon_C" &&
                ResolveIndex(asset,entry.OuterIndex)+".WPN_HeavyParticleCannon_C"==cannon))
                throw new InvalidDataException("Missing the verified stock WPN flash class.");
            foreach(var handler in new[]{"DOR_ShardHealHit","DOR_ShardOverheal"})
            {
                int Calls(string fn) => Count<EX_VirtualFunction>(handler,n=>n.VirtualFunctionName.ToString()==fn) +
                    Count<EX_FinalFunction>(handler,n=>ResolveIndex(asset,n.StackNode).EndsWith("."+fn,StringComparison.Ordinal));
                if(Calls("All_ExplodePlatform")!=1 || Calls("DamageOnly")!=1 ||
                    Calls("Server_ExplodePlatform")!=0 || Calls("DamageAndCarve")!=0)
                    throw new InvalidDataException("Actor relay lost its single damage and multicast visual.");
            }
        }
        bool NativeSignal(EX_InstanceVariable node, string signal) => node.Variable.New.Path.Length == 1 &&
            node.Variable.New.Path[0].ToString() == signal && ResolveIndex(asset, node.Variable.New.ResolvedOwner) == classPath;
        if (Count<EX_AddMulticastDelegate>("DOR_ShardBind", _ => true) != signals.Length ||
            Count<EX_RemoveMulticastDelegate>("DOR_ShardUnbind", _ => true) != signals.Length ||
            signals.Any(signal => Count<EX_InstanceVariable>("DOR_ShardBind", n => NativeSignal(n, signal)) != 1 ||
                                  Count<EX_InstanceVariable>("DOR_ShardUnbind", n => NativeSignal(n, signal)) != 1) ||
            (mode is "feedback" or "boost" && HealCalls("DOR_ShardHealHit") != 1) ||
            (mode == "boost" && HealCalls("DOR_ShardStep") != 1))
            throw new InvalidDataException("Shard support lost the original heal callback or scoped extension.");
    }

    var original = new UAsset(file, EngineVersion.VER_UE4_27);
    var aliasPackage = original.Imports.SingleOrDefault(entry => entry.ObjectName.ToString() == compile);
    if (aliasPackage is null)
    {
        Verify(original, nativeClass);
        return;
    }
    Verify(original, aliasClass);
    var alias = original.Imports.Single(entry => entry.ObjectName.ToString() == "BP_DOR_ReflectionSignals_C");
    var cdo = original.Imports.Single(entry => entry.ObjectName.ToString()=="Default__BP_DOR_ReflectionSignals_C");
    var signatures = original.Imports.Where(entry => ResolveIndex(original, entry.OuterIndex)==aliasClass).ToArray();
    if (original.Imports.Count(entry => ResolveIndex(original, entry.OuterIndex) == compile) != 2 ||
        ResolveIndex(original,alias.OuterIndex) != compile || ResolveIndex(original,cdo.OuterIndex) != compile ||
        cdo.ClassPackage.ToString()!=compile || cdo.ClassName.ToString()!=alias.ObjectName.ToString() ||
        signatures.Length != signals.Length || signatures.Any(entry => entry.ClassName.ToString()!="Function" ||
            entry.ClassPackage.ToString()!="/Script/CoreUObject" ||
            !signals.Any(signal=>entry.ObjectName.ToString()==signal+"__DelegateSignature")))
        throw new InvalidDataException("The compile signature acquired an unexpected runtime import.");

    var temporaryDirectory = Path.Combine(Path.GetDirectoryName(file)!, ".shard-signal-" + Guid.NewGuid().ToString("N"));
    Directory.CreateDirectory(temporaryDirectory);
    try
    {
        var temporary = Path.Combine(temporaryDirectory, Path.GetFileName(file));
        var replacements = new Dictionary<string,string>
        {
            [compile]="/Script/FSD", ["BP_DOR_ReflectionSignals_C"]="ReflectionHitscanComponent",
            ["Default__BP_DOR_ReflectionSignals_C"]="Default__ReflectionHitscanComponent"
        };
        if (mode=="relay") replacements.Add(flashCompile,flashStock);
        foreach (var entry in signatures)
        {
            replacements.Add(entry.ObjectName.ToString(),signature);
            entry.OuterIndex = alias.OuterIndex;
            entry.ClassName = new FName(original,"DelegateFunction");
        }
        alias.ClassPackage = new FName(original, "/Script/CoreUObject");
        alias.ClassName = new FName(original, "Class");
        RenameExact(original,replacements);
        original.Write(temporary);
        var reloaded = new UAsset(temporary, EngineVersion.VER_UE4_27);
        Verify(reloaded, nativeClass);
        if (reloaded.GetNameMapIndexList().Any(entry => replacements.ContainsKey(entry.ToString())) ||
            reloaded.Imports.Count(entry=>entry.ObjectName.ToString()==signature &&
                entry.ClassName.ToString()=="DelegateFunction" && ResolveIndex(reloaded,entry.OuterIndex)=="/Script/FSD")!=signals.Length ||
            !reloaded.Imports.Any(entry=>entry.ObjectName.ToString()=="Default__ReflectionHitscanComponent" &&
                entry.ClassName.ToString()=="ReflectionHitscanComponent" && entry.ClassPackage.ToString()=="/Script/FSD" &&
                ResolveIndex(reloaded,entry.OuterIndex)=="/Script/FSD") ||
            !File.ReadAllBytes(Path.ChangeExtension(temporary, ".uexp")).SequenceEqual(File.ReadAllBytes(Path.ChangeExtension(file, ".uexp"))))
            throw new InvalidDataException("Shard receiver redirect changed the observer export bytes.");
        File.Move(temporary, file, true);
    }
    finally
    {
        Directory.Delete(temporaryDirectory, true);
    }
}

static void RedirectFusionParent(string cookedContent, string sourceContent, string mode, int index)
{
    if (mode is "deflection" or "discharge")
    {
        var bounce = mode == "deflection";
        const string components = "/Game/DualOverclockReward/AdaptedComponents/CoilGun/";
        const string trails = "/Game/WeaponsNTools/CoilGun/Trails/";
        const string trailName = "BP_CoilgunTrail_Burn";
        const string alias = "/Game/DORCoilCompileOnly/" + trailName;
        var variant = bounce ? "Deflection" : "Discharge";
        var segment = "BP_DOR_CoilTrail_" + variant;
        var observer = "BP_DOR_CoilObserver_" + variant;
        var installer = "BP_DOR_CoilInstall_" + variant;
        var upgrade = $"UPG_DOR{index}_CoilTrail";
        var source = Load(sourceContent, trails + trailName);
        var basis = Load(sourceContent, trails + "BP_CoilgunTrail_Base");
        var install = Load(cookedContent, components + installer);
        var handler = Load(cookedContent, components + observer);
        var item = Load(cookedContent, "/Game/DualOverclockReward/AdaptedLeaves/CoilGun/" + upgrade);
        if (index != (bounce ? 601 : 602) ||
            ResolveIndex(source, Class(source).SuperStruct) != trails + "BP_CoilgunTrail_Base.BP_CoilgunTrail_Base_C" ||
            ResolveIndex(basis, Class(basis).SuperStruct) != "/Script/FSD.CoilgunWeaponTrail" ||
            ObjectField(source, "PushDynamicStatusEffectDamageBonus_0", "BaseSTE") !=
                "/Game/WeaponsNTools/CoilGun/STE_LightningBolt_Coilgun.STE_LightningBolt_Coilgun_C" ||
            !Function(source, "PlayLightningBoltExplosion").LoadedProperties.Where(p => p.PropertyFlags.HasFlag(EPropertyFlags.CPF_Parm))
                .Select(p => p.Name.ToString()).SequenceEqual(new[] { "startLocation", "endLocation" }) ||
            (!bounce && !Function(source, "OnLightningBoltSpanReady").LoadedProperties.Where(p => p.PropertyFlags.HasFlag(EPropertyFlags.CPF_Parm))
                .Select(p => p.Name.ToString()).SequenceEqual(new[] { "startLocation", "endLocation" })) ||
            ResolveIndex(item, Export(item, upgrade).ClassIndex) != "/Script/FSD.AddComponentUpgrade" ||
            ObjectField(item, upgrade, "ComponentClass") != components + installer + "." + installer + "_C" ||
            ResolveIndex(install, Class(install).SuperStruct) != components + observer + "." + observer + "_C" ||
            ObjectField(install, "Default__" + installer + "_C", "DOR_CoilInstalled") != components + segment + "." + segment + "_C")
            throw new InvalidDataException($"The {mode} coil trail registration or stock inheritance changed.");
        if (bounce
            ? Calls(handler, "DOR_CoilSegment", "SphereTraceMulti") != 1 || Calls(handler, "DOR_CoilHit", "DamageTarget") != 1
            : Calls(handler, "DOR_CoilDischarge", "SphereTraceMultiForObjects") != 1 ||
              !IsServerOnlyUpgrade(item, Export(item, upgrade)) ||
              Calls(install, "DOR_CoilBegin", "SetIsReplicated") != 1 ||
              !Function(handler, "DOR_AllCoilDischarge").FunctionFlags.HasFlag(
                  EFunctionFlags.FUNC_Net | EFunctionFlags.FUNC_NetReliable | EFunctionFlags.FUNC_NetMulticast) ||
              Calls(handler, "DOR_ShowCoilDischarge", "SpawnSystemAtLocation") != 1 ||
              Calls(handler, "DOR_ShowCoilDischarge", "SetVariableFloat") != 1 ||
              Calls(handler, "DOR_ShowCoilDischarge", "SetVariableVec3") != 2 ||
              Calls(handler, "DOR_ShowCoilDischarge", "Activate") != 1 ||
              Calls(handler, "DOR_ShowCoilDischarge", "PlaySoundAtLocation") != 1 ||
              Calls(handler, "DOR_CoilBurst", "TakeDamageSimple") != 2 ||
              Calls(handler, "DOR_CoilBurst", "ChangeTemperature") != 1 ||
              Calls(handler, "DOR_CoilBurst", "TryPushActiveStatusEffect") != 1 ||
              // Only swap the trail class. Duration is a flat recipe leaf and
              // must not be clamped again at component initialization.
              Calls(install, "DOR_CoilBegin", "Array_Set") != 1 ||
              Calls(install, "DOR_CoilEnd", "Array_Set") != 1 ||
              Calls(install, "DOR_CoilBegin", "FMax") != 0)
            throw new InvalidDataException($"The {mode} coil trail lost a damage or lifecycle operation.");
        RedirectPrivateParent(CookedPath(cookedContent, components + segment), segment, alias, trails + trailName,
            (asset, expected) =>
            {
                var path = expected + "." + trailName + "_C";
                ParentImports(asset,expected,source);
                if (ResolveIndex(asset, Class(asset).SuperStruct) != path ||
                    (!bounce && (Calls(asset, "DOR_CoilBegin", "OnLightningBoltSpanReady") != 1 ||
                        Calls(asset, "DOR_CoilEnd", "PlayLightningBoltExplosion") != 0 ||
                        Calls(asset, "DOR_CoilEnd", "DOR_AllCoilDischarge") != 1)) ||
                    ResolveIndex(asset, Class(asset).SuperIndex) != path ||
                    ResolveIndex(asset, Export(asset, "Default__" + segment + "_C").TemplateIndex) != expected + ".Default__" + trailName + "_C" ||
                    Calls(asset, bounce ? "DOR_CoilBegin" : "DOR_CoilEnd", bounce ? "DOR_CoilSegment" : "DOR_CoilDischarge") != 1)
                    throw new InvalidDataException($"The {mode} trail lost its parent class or observer dispatch.");
            });
        return;
    }
    var cutter = mode is "velocity" or "steering";
    var (folder, parentName, childName, operation) = mode switch
    {
        "velocity" => ("LineCutter", "PRJ_LineCutter2", "PRJ_DOR_VelocitySpinningDeath", "DOR_CutterDrive"),
        "steering" => ("LineCutter", "PRJ_LineCutter2", "PRJ_DOR_SteeringSpinningDeath", "DOR_CutterDrive"),
        "stuffed" => ("SawedOffShotgun", "PRJ_HighPressureRounds", "PRJ_DOR_StuffedShockwave", "DOR_ScaleStuffedShockwave"),
        "narrow" => ("SawedOffShotgun", "PRJ_HighPressureRounds", "PRJ_DOR_NarrowShockwave", "DOR_BeginNarrowWave"),
        "electric" => ("SawedOffShotgun", "PRJ_HighPressureRounds", "PRJ_DOR_ElectricShockwave", "DOR_BeginElectricWave"),
        _ => throw new InvalidDataException($"Unknown Cutter or Boomstick fusion mode {mode}.")
    };
    var compiled = (cutter ? "/Game/DORCutterCompileOnly/" : "/Game/DORBoomstickCompileOnly/") + parentName;
    var stock = $"/Game/WeaponsNTools/{folder}/" +
        (cutter ? parentName : "Overclocks/HighPressureAssets/" + parentName);
    var parentClass = parentName + "_C";
    var child = $"/Game/DualOverclockReward/AdaptedProjectiles/{folder}/{childName}";
    var childPath = CookedPath(cookedContent, child);
    var parent = Load(sourceContent, stock);
    var parentMember = cutter ? "ProjectileSlowdown" : "ExplosionDamage";
    var expectedNative = cutter ? "/Script/FSD.LineCutterProjectile" : "/Script/FSD.PelletMultiplierProjectile";
    var memberClass = cutter ? "/Script/Engine.TimelineComponent" : "/Script/FSD.DamageComponent";
    var member = Class(parent).LoadedProperties.OfType<UAssetAPI.FieldTypes.FObjectProperty>()
        .SingleOrDefault(property => property.Name.ToString() == parentMember);
    var initialize = Function(parent, "OnInitialized");
    if (ResolveIndex(parent, Class(parent).SuperStruct) != expectedNative || member is null ||
        ResolveIndex(parent, member.PropertyClass) != memberClass ||
        initialize.LoadedProperties.Any(property => property.PropertyFlags.HasFlag(EPropertyFlags.CPF_Parm)))
        throw new InvalidDataException($"Stock {parentName} inheritance, initialization or {parentMember} changed.");

    if (cutter)
    {
        if (Calls(parent, "ExecuteUbergraph_PRJ_LineCutter2", "PlayFromStart") != 1 ||
            Calls(parent, "ExecuteUbergraph_PRJ_LineCutter2", "Fire") != 1)
            throw new InvalidDataException("The Line Cutter's inherited beam and slowdown contract changed.");
    }
    else
    {
        if (Calls(parent, "ExecuteUbergraph_PRJ_HighPressureRounds", "DamageOnly") != 1 ||
            Calls(parent, "ExecuteUbergraph_PRJ_HighPressureRounds", "StopMovement") != 1)
            throw new InvalidDataException("The inherited high-pressure blast contract changed.");
        var launcherName = "BP_DOR_ShockwaveLauncher_" + char.ToUpperInvariant(mode[0]) + mode[1..];
        var launcherPackage = $"/Game/DualOverclockReward/AdaptedComponents/{folder}/{launcherName}";
        var launcher = Load(cookedContent, launcherPackage);
        var launcherClass = launcherPackage + "." + launcherName + "_C";
        var leafName = $"UPG_DOR{index}_Launcher";
        var leaf = Load(cookedContent, $"/Game/DualOverclockReward/AdaptedLeaves/{folder}/{leafName}");
        if (ResolveIndex(launcher, Class(launcher).SuperStruct) != "/Script/FSD.ProjectileLauncherComponent" ||
            ObjectField(launcher, $"Default__{launcherName}_C", "ProjectileClass") != child + "." + childName + "_C" ||
            ResolveIndex(leaf, Export(leaf, leafName).ClassIndex) != "/Script/FSD.WeaponFireComponentUpgrade" ||
            ObjectField(leaf, leafName, "WeaponFireComponentClass") != launcherClass)
            throw new InvalidDataException($"The {mode} fusion lost the private launcher and projectile chain.");
        if (mode is "narrow" or "electric")
        {
            void RequireDispatch(string name, int count, params string[] parameters)
            {
                var fn = Function(parent, name);
                if (!fn.FunctionFlags.HasFlag(EFunctionFlags.FUNC_BlueprintEvent) ||
                    (fn.FunctionFlags & (EFunctionFlags.FUNC_Final | EFunctionFlags.FUNC_Static | EFunctionFlags.FUNC_Native)) != 0 ||
                    !fn.LoadedProperties.Where(p => p.PropertyFlags.HasFlag(EPropertyFlags.CPF_Parm))
                        .Select(p => p.Name.ToString()).SequenceEqual(parameters) ||
                    Calls(parent, "ExecuteUbergraph_PRJ_HighPressureRounds", name) != count)
                    throw new InvalidDataException($"High-pressure virtual dispatch changed for {name}.");
            }
            RequireDispatch("Explode", 3, "Location", "Normal");
            if (mode == "narrow")
            {
                RequireDispatch("DoDamageLogic", 1, "PredictedPenetration", "HitResult");
                RequireDispatch("DoPenetrateLogic", 1, "HitResult", "IsBlocked");
                var direct = Class(parent).LoadedProperties.OfType<UAssetAPI.FieldTypes.FObjectProperty>()
                    .Single(p => p.Name.ToString() == "Damage");
                if (ResolveIndex(parent, direct.PropertyClass) != memberClass)
                    throw new InvalidDataException("High-pressure contact payload changed.");
            }
            else
            {
                var field = Load(cookedContent, $"/Game/DualOverclockReward/AdaptedComponents/{folder}/BP_DOR_ShellEllipse");
                if (Calls(field, "DOR_EnterEllipse", "TryPushActiveStatusEffect") != 1 ||
                    Calls(field, "DOR_ExitEllipse", "TryPopActiveStatusEffect") != 1 ||
                    Calls(field, "DOR_SampleEllipse", "SphereOverlapActors") != 1 ||
                    Calls(field, "DOR_SettleEllipse", "SetLifeSpan") != 1)
                    throw new InvalidDataException("The continuous Shell Shocker field lost a lifecycle or effect operation.");
            }
        }
    }

    void Verify(UAsset asset, string expectedParent)
    {
        var expectedClass = expectedParent + "." + parentClass;
        ParentImports(asset,expectedParent,parent);
        var type = Class(asset);
        var cdo = Export(asset, "Default__" + childName + "_C");
        if (type.ObjectName.ToString() != childName + "_C" ||
            ResolveIndex(asset, type.SuperStruct) != expectedClass ||
            ResolveIndex(asset, type.SuperIndex) != expectedClass ||
            ResolveIndex(asset, cdo.TemplateIndex) != expectedParent + ".Default__" + parentClass ||
            Function(asset, "OnInitialized").LoadedProperties.Any(property => property.PropertyFlags.HasFlag(EPropertyFlags.CPF_Parm)) ||
            asset.Exports.OfType<FunctionExport>().Any(fn => fn.ObjectName.ToString() == "UserConstructionScript") ||
            type.LoadedProperties.Any(property => property.Name.ToString() == parentMember))
            throw new InvalidDataException($"The {mode} projectile lost its private descendant or shadows inherited state.");

        var parentCalls = asset.Exports.OfType<FunctionExport>().Sum(fn =>
            Calls(asset, fn.ObjectName.ToString(), expectedClass + ".OnInitialized", qualified: true));
        if (parentCalls != 1 || (cutter
                ? Calls(asset, operation, "StopMovementImmediately") != 1 || Calls(asset, operation, "Stop") != 1 ||
                    (mode == "steering" && Calls(asset, operation, "DisableHoming") != 1) ||
                    (mode == "velocity" && Calls(asset, operation, "GetGameTimeSinceActivation") != 1)
                : mode == "stuffed"
                    ? Calls(asset, operation, "GetEquippedUpgrades") != 1 || Calls(asset, operation, "Divide_FloatFloat") != 1
                    : Calls(asset, "Explode", expectedClass + ".Explode", qualified: true) != 1 ||
                        Calls(asset, "Explode", "DOR_EndWave") != 1 ||
                        (mode == "narrow"
                            ? Calls(asset, "ExecuteUbergraph_" + childName, expectedClass + ".OnPenetrated", qualified: true) != 1 ||
                                Calls(asset, "ExecuteUbergraph_" + childName, "DOR_AcceptNarrowContact") != 1 ||
                                Calls(asset, "DOR_SweepNarrowWave", "SphereTraceMultiForObjects") != 1 ||
                                Calls(asset, "DOR_EndWave", "SphereOverlapComponents") != 1 ||
                                Calls(asset, "DOR_NarrowBlastTarget", "LineTraceSingleForObjects") != 1 ||
                                Calls(asset, "DOR_NarrowBlastTarget", "DamageTarget") != 1
                            : Calls(asset, operation, "BeginDeferredActorSpawnFromClass") != 1 ||
                                Calls(asset, "DOR_EndWave", "DOR_SettleEllipse") != 1)))
            throw new InvalidDataException($"The {mode} graph lost its native initialization, motion or damage contribution.");
    }

    RedirectPrivateParent(childPath, childName, compiled, stock, Verify);

    static void RedirectPrivateParent(string childPath, string childName, string compiled, string stock, Action<UAsset, string> Verify)
    {
        var original = new UAsset(childPath, EngineVersion.VER_UE4_27);
        if (!original.GetNameMapIndexList().Any(name => name.ToString() == compiled))
        {
            Verify(original, stock);
            return;
        }
        Verify(original, compiled);
        if (original.GetNameMapIndexList().Any(name => name.ToString() == stock))
            throw new InvalidDataException($"Mixed stock and compile parent on {childName}.");
        var scratch = Path.Combine(Path.GetDirectoryName(childPath)!, ".fusion-parent-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(scratch);
        try
        {
            var temporary = Path.Combine(scratch, Path.GetFileName(childPath));
            RenameExact(original, new Dictionary<string, string> { [compiled] = stock });
            original.Write(temporary);
            var reloaded = new UAsset(temporary, EngineVersion.VER_UE4_27);
            Verify(reloaded, stock);
            if (reloaded.GetNameMapIndexList().Any(name => name.ToString() == compiled) ||
                !File.ReadAllBytes(Path.ChangeExtension(temporary, ".uexp"))
                    .SequenceEqual(File.ReadAllBytes(Path.ChangeExtension(childPath, ".uexp"))))
                throw new InvalidDataException($"Parent redirect changed {childName} export bytes.");
            File.Move(temporary, childPath, true);
        }
        finally
        {
            Directory.Delete(scratch, true);
        }
    }

    static UAsset Load(string content, string package) => new(CookedPath(content, package), EngineVersion.VER_UE4_27);
    static ClassExport Class(UAsset asset) => asset.Exports.OfType<ClassExport>().Single();
    static NormalExport Export(UAsset asset, string name) =>
        asset.Exports.OfType<NormalExport>().Single(exp => exp.ObjectName.ToString() == name);
    static FunctionExport Function(UAsset asset, string name) =>
        asset.Exports.OfType<FunctionExport>().Single(exp => exp.ObjectName.ToString() == name);
    static string ObjectField(UAsset asset, string name, string field) => ResolveIndex(asset,
        Export(asset, name).Data.OfType<ObjectPropertyData>().Single(prop => prop.Name.ToString() == field).Value);

    static int Calls(UAsset asset, string function, string name, bool qualified = false)
    {
        uint offset = 0;
        var count = 0;
        foreach (var expression in Function(asset, function).ScriptBytecode ?? Array.Empty<KismetExpression>())
            expression.Visit(asset, ref offset, (node, _) =>
            {
                if (node is EX_FinalFunction final)
                {
                    var target = ResolveIndex(asset, final.StackNode);
                    if (qualified ? target == name : target.EndsWith("." + name, StringComparison.Ordinal) || target == name)
                        count++;
                }
                if (!qualified && node is EX_VirtualFunction call && call.VirtualFunctionName.ToString() == name)
                    count++;
            });
        return count;
    }
}

static void RedirectSmartFatBoyParents(string cookedContent, string sourceContent)
{
    const string compile = "/Game/DORSmartFatBoyCompileOnly/";
    const string stockPgl = "/Game/WeaponsNTools/GrenadeLauncher/";
    const string projectiles = "/Game/DualOverclockReward/AdaptedProjectiles/GrenadeLauncher/";
    const string components = "/Game/DualOverclockReward/AdaptedComponents/GrenadeLauncher/";
    const string launcher = "PRJ_GrenadeLauncher";
    const string cluster = "PRJ_GrenadeLauncher_ClusterMunitions";
    const string radiation = "BP_MiniNuke_RadiationCloud";
    const string cloudBase = "BP_Damage_Cloud_Base";
    const string miniNuke = "PRJ_DOR587_MiniNuke";
    const string miniCloud = "BP_DOR587_MiniRadiation";
    const string enemy = "STE_DOR587_MiniNuke_Enemy";
    const string friendly = "STE_DOR587_MiniNuke_Friendly";
    var redirects = new Dictionary<string,string>
    {
        [compile+launcher] = stockPgl+launcher,
        [compile+cluster] = stockPgl+cluster,
        [compile+radiation] = stockPgl+radiation,
        [compile+cloudBase] = "/Game/Enemies/BaseItems/"+cloudBase
    };
    var methods = new Dictionary<string, UAsset>
    {
        [launcher] = Load(sourceContent, stockPgl+launcher),
        [cluster] = Load(sourceContent, stockPgl+cluster),
        [radiation] = Load(sourceContent, stockPgl+radiation),
        [cloudBase] = Load(sourceContent, redirects[compile+cloudBase])
    };
    Assert(Calls(methods[launcher], "SpawnCluster", "SpawnProjectileFromSelf") == 2 &&
        Calls(methods[launcher], "SpawnCluster", "AimClusters") == 1 &&
        Calls(methods[launcher], "SpawnCluster", "All_PlayClusterFX") == 1 &&
        Calls(methods[launcher], "ExecuteUbergraph_PRJ_GrenadeLauncher", "BeginDeferredActorSpawnFromClass") == 1 &&
        ResolveIndex(methods[cluster], Class(methods[cluster]).SuperStruct) == stockPgl+launcher+"."+launcher+"_C" &&
        ResolveIndex(methods[radiation], Class(methods[radiation]).SuperStruct) == redirects[compile+cloudBase]+"."+cloudBase+"_C" &&
        Calls(methods[cloudBase], "UserConstructionScript", "SetSphereRadius") == 1,
        "Stock split, cloud or child contract changed.");

    VerifyDose(enemy, 7.5f, 0.75f, 1.25f, 3);
    VerifyDose(friendly, 1.8f, 0.5f, 1f, 1);
    Redirect(components+miniCloud, radiation, (asset, parent) =>
    {
        Assert(Calls(asset, "UserConstructionScript", "UserConstructionScript", owner: StockPath(asset, cloudBase)) == 1 &&
            Calls(asset, "UserConstructionScript", "Array_Clear") == 1 &&
            CallsAny(asset, "ReceiveBeginPlay", owner: parent+"."+radiation+"_C") == 1 &&
            Calls(asset, "DOR_RegisterSource", "GetStackAmount") == 2 &&
            Calls(asset, "DOR_RegisterSource", "PushActiveStatusEffect") == 2 &&
            Calls(asset, "DOR_ReleaseSource", "GetStackAmount") == 2 &&
            Calls(asset, "DOR_ReleaseSource", "PopActiveStatusEffect") == 2 &&
            // K2 evaluates the pure getter once for Length and once for each of two Get nodes.
            Calls(asset, "DOR_HasRadiationOverlap", "GetOverlappingComponents") == 3 &&
            Imports(asset).Contains(components+enemy+"."+enemy+"_C") &&
            Imports(asset).Contains(components+friendly+"."+friendly+"_C"), "Miniature radiation lost its source or parent contract.");
    });
    Redirect(projectiles+miniNuke, cluster, (asset, _) =>
    {
        Assert(SameParameters(asset, "OnImpacted", methods[launcher], "OnImpacted") &&
            Calls(asset, "DOR_MiniNukeImpact", "SpawnEffects") == 1 &&
            Calls(asset, "DOR_MiniNukeImpact", "DamageAndCarveFromHit") == 1 &&
            Calls(asset, "DOR_MiniNukeImpact", "DOR_SpawnMiniRadiation") == 1 &&
            Calls(asset, "DOR_SpawnMiniRadiation", "BeginDeferredActorSpawnFromClass",
                extra: call => call.Parameters[1] is EX_ObjectConst cls &&
                    ResolveIndex(asset, cls.Value) == components+miniCloud+"."+miniCloud+"_C") == 1 &&
            Calls(asset, "DOR_SpawnMiniRadiation", "FinishSpawningActor") == 1,
            "Miniature projectile lost its native impact or exact cloud spawn.");
    });
    Redirect(projectiles+"PRJ_DOR587_SmartClusterFatBoy", launcher, (asset, parent) =>
    {
        Assert(SameParameters(asset, "OnImpacted", methods[launcher], "OnImpacted") &&
            SameParameters(asset, "SpawnCluster", methods[launcher], "SpawnCluster") &&
            CallsAny(asset, "OnImpacted", owner: parent+"."+launcher+"_C") == 1 &&
            Calls(asset, "DOR_CaptureEarlyCluster", "K2_ClearAndInvalidateTimerHandle") == 1 &&
            Calls(asset, "DOR_SpawnEarlyCluster", "SpawnCluster") == 1 &&
            Calls(asset, "SpawnCluster", "SpawnProjectileFromSelf", extra: call =>
                call.Parameters[1] is EX_ObjectConst cls &&
                ResolveIndex(asset, cls.Value) == projectiles+miniNuke+"."+miniNuke+"_C") == 2 &&
            Calls(asset, "SpawnCluster", "ClampDownwardVelocity") == 2 &&
            Calls(asset, "SpawnCluster", "All_PlayClusterFX") == 1 &&
            Calls(asset, "SpawnCluster", "AimClusters", virtualOnly: true) == 1 &&
            !asset.GetNameMapIndexList().Any(name => name.ToString().Contains("AimSignature", StringComparison.Ordinal)),
            "Mother impact or private ring/center sequence failed readback.");
    });

    static UAsset Load(string content, string package) =>
        new(CookedPath(content,package), EngineVersion.VER_UE4_27);

    static void Assert(bool condition, string reason)
    {
        if (!condition) throw new InvalidDataException(reason);
    }

    static ClassExport Class(UAsset asset) => asset.Exports.OfType<ClassExport>().Single();

    static HashSet<string> Imports(UAsset asset) => asset.Imports.Select((_, i) =>
        ResolveIndex(asset, new FPackageIndex(-i-1))).ToHashSet(StringComparer.Ordinal);

    static FunctionExport Function(UAsset asset, string name) =>
        asset.Exports.OfType<FunctionExport>().Single(f => f.ObjectName.ToString() == name);

    static string[] Parameters(FunctionExport function) => function.LoadedProperties
        .Where(property => property.PropertyFlags.HasFlag(EPropertyFlags.CPF_Parm))
        .Select(property => property.Name.ToString()).ToArray();

    static bool SameParameters(UAsset a, string name, UAsset b, string original) =>
        Parameters(Function(a,name)).SequenceEqual(Parameters(Function(b,original)));

    static int Calls(UAsset asset, string function, string name, string? owner = null,
                     bool virtualOnly = false, Func<EX_FinalFunction,bool>? extra = null) =>
        Count(asset, Function(asset,function), name, owner, virtualOnly, extra);

    static int CallsAny(UAsset asset, string name, string owner) => asset.Exports.OfType<FunctionExport>()
        .Sum(function => Count(asset,function,name,owner,false,null));

    static int Count(UAsset asset, FunctionExport function, string name, string? owner,
                     bool virtualOnly, Func<EX_FinalFunction,bool>? extra)
    {
        uint offset = 0;
        var result = 0;
        foreach (var instruction in function.ScriptBytecode ?? Array.Empty<KismetExpression>())
        {
            instruction.Visit(asset, ref offset, (node, _) =>
            {
                if (owner is null && extra is null && node is EX_VirtualFunction call &&
                    call.VirtualFunctionName.ToString() == name) result++;
                if (!virtualOnly && node is EX_FinalFunction final)
                {
                    var target = ResolveIndex(asset, final.StackNode);
                    if (target.EndsWith("."+name,StringComparison.Ordinal) &&
                        (owner is null || target == owner+"."+name) && (extra is null || extra(final))) result++;
                }
            });
        }
        return result;
    }

    string StockPath(UAsset asset, string name)
    {
        var imported = Imports(asset);
        var compilePath = compile+name;
        return (imported.Contains(compilePath) ? compilePath : redirects[compilePath])+"."+name+"_C";
    }

    void VerifyDose(string name, float amount, float minimum, float maximum, byte queryOperator)
    {
        var asset = Load(cookedContent,components+name);
        var cdo = asset.Exports.OfType<NormalExport>().Single(e => e.ObjectName.ToString() == "Default__"+name+"_C");
        var item = asset.Exports.OfType<NormalExport>().Single(e => e.ObjectName.ToString() == "MiniatureRadiationDose");
        var properties = cdo.Data.ToDictionary(property => property.Name.ToString());
        var items = (ArrayPropertyData)properties["StatusEffects"];
        var tagQuery = (StructPropertyData)properties["GameplayTagQuery"];
        var tags = ((ArrayPropertyData)tagQuery.Value.Single(p=>p.Name.ToString()=="TagDictionary")).Value
            .Cast<StructPropertyData>().Select(tag=>((NamePropertyData)tag.Value.Single()).Value.ToString());
        var tokens = ((ArrayPropertyData)tagQuery.Value.Single(p=>p.Name.ToString()=="QueryTokenStream")).Value
            .Cast<BytePropertyData>().Select(token=>token.Value);
        Assert(ResolveIndex(asset,Class(asset).SuperStruct) == "/Script/FSD.StatusEffect" &&
            !asset.Exports.OfType<FunctionExport>().Any(f=>f.ObjectName.ToString()=="ShouldInstantiate") &&
            ((BoolPropertyData)properties["CanStack"]).Value &&
            ((IntPropertyData)properties["MaxStack"]).Value == -1 &&
            ResolveIndex(asset,((ObjectPropertyData)properties["DamageClass"]).Value) ==
                "/Game/GameElements/Damage/DMG_Radiation.DMG_Radiation" &&
            ResolveIndex(asset,((ObjectPropertyData)properties["PawnAffliction"]).Value) ==
                "/Game/GameElements/PawnAffliction/PAF_Radiated.PAF_Radiated" &&
            ResolveIndex(asset,item.ClassIndex) == "/Script/FSD.DotStatusEffectItem" &&
            item.OuterIndex.Index == asset.Exports.IndexOf(cdo)+1 &&
            items.Value.Length == 1 &&
            ((ObjectPropertyData)items.Value[0]).Value.Index == asset.Exports.IndexOf(item)+1 &&
            Range((StructPropertyData)properties["ApplyEffectsInterval"],minimum,maximum) &&
            Range(item.Data.OfType<StructPropertyData>().Single(p=>p.Name.ToString().Equals("DamageAmount",StringComparison.OrdinalIgnoreCase)),amount,amount) &&
            tags.SequenceEqual(new[]{"Attitude.Friendly","Creatures.Humanoids.Dwarves"}) &&
            tokens.SequenceEqual(new byte[]{0,1,queryOperator,2,0,1}), "Miniature radiation definition failed readback: "+name);
    }

    static bool Range(StructPropertyData pair, float minimum, float maximum)
    {
        var fields = pair.Value.OfType<FloatPropertyData>().ToDictionary(p=>p.Name.ToString(),p=>p.Value);
        return fields["Min"] == minimum && fields["Max"] == maximum;
    }

    void Redirect(string package, string parentName, Action<UAsset,string> verify)
    {
        var path = CookedPath(cookedContent,package);
        var asset = Load(cookedContent,package);
        var imports = Imports(asset);
        var parentSource = compile+parentName;
        var isCompile = imports.Contains(parentSource);
        var parent = isCompile ? parentSource : redirects[parentSource];
        void Verify(UAsset current, string expected)
        {
            var cls = Class(current);
            var cdo = current.Exports.OfType<NormalExport>().Single(e=>e.ObjectName.ToString()=="Default__"+cls.ObjectName);
            Assert(ResolveIndex(current,cls.SuperStruct) == expected+"."+parentName+"_C" &&
                ResolveIndex(current,cls.SuperIndex) == expected+"."+parentName+"_C" &&
                ResolveIndex(current,cdo.TemplateIndex) == expected+".Default__"+parentName+"_C" &&
                (parentName != radiation || cdo.Data.All(p=>p.Name.ToString()=="UberGraphFrame")) &&
                !cls.LoadedProperties.Any(p =>
                    new[]{"Damage","Sphere","StatusEffectTrigger","SmartClusterAim","ProjectileExplosionMiniNuke"}.Contains(p.Name.ToString())),
                package+" has unexpected parent, template or inherited member.");
            if (parentName != radiation) CheckProjectileDefaults(current,cdo,expected+".Default__"+parentName+"_C",methods[parentName]);
            foreach (var entry in methods)
                ParentImports(current,StockPath(current,entry.Key).Split('.')[0],entry.Value);
            verify(current,expected);
        }
        Verify(asset,parent);
        if (!isCompile) return;
        var names = redirects.Where(entry => imports.Contains(entry.Key)).ToDictionary(entry=>entry.Key,entry=>entry.Value);
        Assert(!names.Values.Any(imports.Contains), package+" contains mixed stock and compile imports.");
        var scratch = Path.Combine(Path.GetDirectoryName(path)!,".smart-fat-boy-"+Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(scratch);
        try
        {
            var temp = Path.Combine(scratch,Path.GetFileName(path));
            RenameExact(asset,names);
            asset.Write(temp);
            var reloaded = new UAsset(temp,EngineVersion.VER_UE4_27);
            Verify(reloaded,redirects[parentSource]);
            Assert(!Imports(reloaded).Any(p=>p.StartsWith(compile,StringComparison.Ordinal)) &&
                File.ReadAllBytes(Path.ChangeExtension(temp,".uexp")).SequenceEqual(
                    File.ReadAllBytes(Path.ChangeExtension(path,".uexp"))), package+" still contains compile imports or changed exports.");
            File.Move(temp,path,true);
        }
        finally { Directory.Delete(scratch,true); }
    }
    Console.WriteLine("Verified Smart Cluster Fat Boy source signatures and private class redirections.");
}

static void SetWeaponSavegameId(UAsset asset, MirrorWeapon weapon)
{
    var cdoName = $"Default__{weapon.MirrorWeaponObject}_C";
    var cdo = asset.Exports.OfType<NormalExport>()
        .Single(export => export.ObjectName.ToString() == cdoName);
    var savegame = cdo.Data.OfType<StructPropertyData>()
        .Single(property => property.Name.ToString() == "SavegameID");
    var guid = savegame.Value.OfType<GuidPropertyData>().Single();
    guid.Value = Guid.Parse(weapon.MirrorSavegameId);
}

static void SetItemIdSavegameId(UAsset asset, MirrorWeapon weapon)
{
    var itemId = asset.Exports.OfType<NormalExport>()
        .Single(export => export.ObjectName.ToString() == weapon.MirrorItemIdObject);
    var savegame = itemId.Data.OfType<StructPropertyData>()
        .Single(property => string.Equals(
            property.Name.ToString(),
            "SaveGameID",
            StringComparison.OrdinalIgnoreCase));
    savegame.Value.OfType<GuidPropertyData>().Single().Value =
        Guid.Parse(weapon.MirrorSavegameId);
}

static void ValidateItemIdWeaponReference(UAsset asset, MirrorWeapon weapon)
{
    var itemId = asset.Exports.OfType<NormalExport>()
        .Single(export => export.ObjectName.ToString() == weapon.MirrorItemIdObject);
    var item = itemId.Data.OfType<SoftObjectPropertyData>()
        .Single(property => property.Name.ToString() == "Item");
    var actual = item.Value.AssetPath.AssetName.ToString();
    var expected = $"{weapon.MirrorWeaponPackage}.{weapon.MirrorWeaponObject}_C";
    if (!string.Equals(actual, expected, StringComparison.Ordinal))
    {
        throw new InvalidDataException(
            $"Mirror ItemID weapon mismatch: expected {expected}, got {actual}.");
    }
}

static void SetWeaponItemId(UAsset asset, string itemIdPath)
{
    var cdo = asset.Exports.OfType<NormalExport>()
        .Single(export => export.ObjectName.ToString().StartsWith("Default__WPN_DOR_", StringComparison.Ordinal));
    var itemId = cdo.Data.OfType<ObjectPropertyData>()
        .Single(property => property.Name.ToString() == "ItemID");
    var runtimeItemId = AddObjectImport(asset, itemIdPath, "/Script/FSD", "ItemID");
    itemId.Value = runtimeItemId;
    cdo.CreateBeforeSerializationDependencies.Add(runtimeItemId);
}

static void ValidateWeaponItemId(UAsset asset, string expectedPath)
{
    var cdo = asset.Exports.OfType<NormalExport>()
        .Single(export => export.ObjectName.ToString().StartsWith("Default__WPN_DOR_", StringComparison.Ordinal));
    var itemId = cdo.Data.OfType<ObjectPropertyData>()
        .Single(property => property.Name.ToString() == "ItemID");
    var resolved = ResolveIndex(asset, itemId.Value);
    if (!string.Equals(resolved, expectedPath, StringComparison.Ordinal))
    {
        throw new InvalidDataException($"Mirror ItemID mismatch: expected {expectedPath}, got {resolved}.");
    }
}

static void ValidateWeaponBankReference(UAsset asset, string expectedPackage, string expectedObject)
{
    var upgradable = asset.Exports.OfType<NormalExport>()
        .Single(export => export.Data.OfType<ObjectPropertyData>()
            .Any(property => property.Name.ToString() == "OverclockBank"));
    var bank = upgradable.Data.OfType<ObjectPropertyData>()
        .Single(property => property.Name.ToString() == "OverclockBank");
    var expected = $"{expectedPackage}.{expectedObject}";
    var resolved = ResolveIndex(asset, bank.Value);
    if (!string.Equals(resolved, expected, StringComparison.Ordinal))
    {
        throw new InvalidDataException($"Mirror bank mismatch: expected {expected}, got {resolved}.");
    }
}

static void AppendFusionRoot(UAsset bank, MirrorWeapon weapon)
{
    var pair = AddObjectImport(bank, weapon.FusionRootPath, "/Script/FSD", "CombinedUpgrade");
    var schematic = AddObjectImport(bank, weapon.FusionSchematicPath, "/Script/FSD", "Schematic");
    var map = GetOverclockMap(bank, weapon.MirrorBankObject);
    if (map.Value.Any(entry => ResolveIndex(bank, ((ObjectPropertyData)entry.Key).Value) == weapon.FusionRootPath))
    {
        throw new InvalidDataException("Fusion root already exists in source bank.");
    }
    map.Value.Add(
        new ObjectPropertyData(new FName(bank, "Overclocks")) { Value = pair },
        new ObjectPropertyData(new FName(bank, "Overclocks")) { Value = schematic });

    var bankExport = bank.Exports.OfType<NormalExport>()
        .Single(export => export.ObjectName.ToString() == weapon.MirrorBankObject);
    bankExport.CreateBeforeSerializationDependencies.Add(pair);
    bankExport.CreateBeforeSerializationDependencies.Add(schematic);
}

static FPackageIndex AddObjectImport(
    UAsset asset,
    string fullObjectPath,
    string classPackage,
    string className)
{
    var dot = fullObjectPath.LastIndexOf('.');
    if (dot <= 0 || dot == fullObjectPath.Length - 1)
    {
        throw new InvalidDataException($"Object path must contain package and object: {fullObjectPath}");
    }
    var packagePath = fullObjectPath[..dot];
    var objectName = fullObjectPath[(dot + 1)..];
    var package = asset.AddImport(
        new Import("/Script/CoreUObject", "Package", new FPackageIndex(0), packagePath, false, asset));
    return asset.AddImport(
        new Import(classPackage, className, package, objectName, false, asset));
}

static MapPropertyData GetOverclockMap(UAsset asset, string bankObject)
{
    var export = asset.Exports.OfType<NormalExport>()
        .Single(item => item.ObjectName.ToString() == bankObject);
    return export.Data.OfType<MapPropertyData>()
        .Single(property => property.Name.ToString() == "Overclocks");
}

static string ResolveIndex(UAsset asset, FPackageIndex index)
{
    if (index.Index == 0)
    {
        return "None";
    }
    if (index.Index > 0)
    {
        var export = asset.Exports[index.Index - 1];
        var outer = ResolveIndex(asset, export.OuterIndex);
        return outer == "None" ? export.ObjectName.ToString() : $"{outer}.{export.ObjectName}";
    }
    var import = asset.Imports[-index.Index - 1];
    var importOuter = ResolveIndex(asset, import.OuterIndex);
    if (import.ClassName.ToString() == "Package")
    {
        return import.ObjectName.ToString();
    }
    return importOuter == "None"
        ? import.ObjectName.ToString()
        : $"{importOuter}.{import.ObjectName}";
}

static void PrintProperty(UAsset asset, PropertyData property, string indent)
{
    var prefix = $"{indent}{property.Name}:{property.GetType().Name}";
    switch (property)
    {
        case ObjectPropertyData objectProperty:
            Console.WriteLine($"{prefix}={ResolveIndex(asset, objectProperty.Value)}");
            break;
        case SoftObjectPropertyData softObjectProperty:
            Console.WriteLine($"{prefix}={softObjectProperty.Value.AssetPath.AssetName}");
            break;
        case ArrayPropertyData arrayProperty:
            Console.WriteLine($"{prefix} count={arrayProperty.Value.Count()}");
            foreach (var value in arrayProperty.Value)
            {
                PrintProperty(asset, value, indent + "  ");
            }
            break;
        case StructPropertyData structProperty:
            Console.WriteLine($"{prefix} struct={structProperty.StructType} count={structProperty.Value.Count}");
            foreach (var value in structProperty.Value)
            {
                PrintProperty(asset, value, indent + "  ");
            }
            break;
        default:
            Console.WriteLine($"{prefix}={property}");
            break;
    }
}

static void BuildNativeOcOverride(
    NativeOcOverrideConfiguration config,
    string nativeOcPath,
    string fusionOcPath,
    string outputPath,
    string resultPath)
{
    if (!config.VerticalOnly || config.TestIndex != 388)
    {
        throw new InvalidDataException("The construction-time override is restricted to vertical test 388.");
    }
    var nativeUexp = Path.ChangeExtension(nativeOcPath, ".uexp");
    var fusionUexp = Path.ChangeExtension(fusionOcPath, ".uexp");
    RequireHash(nativeOcPath, config.SourceNativeUassetSha256, "native OC uasset");
    RequireHash(nativeUexp, config.SourceNativeUexpSha256, "native OC uexp");
    if (!string.IsNullOrWhiteSpace(config.SourceFusionUassetSha256))
    {
        RequireHash(fusionOcPath, config.SourceFusionUassetSha256, "fusion OC uasset");
    }
    if (!string.IsNullOrWhiteSpace(config.SourceFusionUexpSha256))
    {
        RequireHash(fusionUexp, config.SourceFusionUexpSha256, "fusion OC uexp");
    }

    var native = new UAsset(nativeOcPath, EngineVersion.VER_UE4_27);
    var fusion = new UAsset(fusionOcPath, EngineVersion.VER_UE4_27);
    var nativeExport = native.Exports.OfType<NormalExport>()
        .Single(export => export.ObjectName.ToString() == config.NativeObject);
    var fusionExport = fusion.Exports.OfType<NormalExport>()
        .Single(export => export.ObjectName.ToString() == config.FusionObject);
    var nativeCombined = nativeExport.Data.OfType<ArrayPropertyData>()
        .Single(property => property.Name.ToString() == "CombinedUpgrades");
    var fusionCombined = fusionExport.Data.OfType<ArrayPropertyData>()
        .Single(property => property.Name.ToString() == "CombinedUpgrades");
    var nativeGuid = GetSaveGameGuid(nativeExport);
    if (nativeGuid != Guid.Parse(config.NativeSavegameId))
    {
        throw new InvalidDataException(
            $"Native OC SaveGameID mismatch: expected {config.NativeSavegameId}, got {nativeGuid}.");
    }

    var fusionLeaves = fusionCombined.Value.OfType<SoftObjectPropertyData>()
        .Select(property => SoftObjectPath(property.Value))
        .ToArray();
    if (!fusionLeaves.SequenceEqual(config.ExpectedFusionLeaves, StringComparer.Ordinal))
    {
        throw new InvalidDataException(
            "Fusion leaf order no longer matches the reviewed test388 contract. Actual: " +
            JsonSerializer.Serialize(fusionLeaves));
    }

    nativeCombined.Value = fusionCombined.Value.OfType<SoftObjectPropertyData>()
        .Select((property, index) => CloneSoftObjectProperty(native, property, index))
        .Cast<PropertyData>()
        .ToArray();

    Directory.CreateDirectory(Path.GetDirectoryName(outputPath)!);
    native.Write(outputPath);
    var reloaded = new UAsset(outputPath, EngineVersion.VER_UE4_27);
    var reloadedExport = reloaded.Exports.OfType<NormalExport>()
        .Single(export => export.ObjectName.ToString() == config.NativeObject);
    var reloadedLeaves = reloadedExport.Data.OfType<ArrayPropertyData>()
        .Single(property => property.Name.ToString() == "CombinedUpgrades")
        .Value.OfType<SoftObjectPropertyData>()
        .Select(property => SoftObjectPath(property.Value))
        .ToArray();
    if (!reloadedLeaves.SequenceEqual(config.ExpectedFusionLeaves, StringComparer.Ordinal))
    {
        throw new InvalidDataException("Reloaded native OC override did not preserve the fusion leaf order.");
    }
    if (GetSaveGameGuid(reloadedExport) != nativeGuid)
    {
        throw new InvalidDataException("Native OC SaveGameID changed while applying the construction-time override.");
    }
    if (reloaded.Exports.Count != native.Exports.Count)
    {
        throw new InvalidDataException("Native OC export count changed while applying the override.");
    }

    var result = new
    {
        schema = "dual-overclock-reward.native-oc-override-result.v1",
        config.GameBuild,
        config.TestIndex,
        config.NativePackage,
        config.NativeObject,
        nativeSavegameId = nativeGuid,
        originalLeafCount = config.OriginalLeafCount,
        fusionLeafCount = reloadedLeaves.Length,
        fusionLeaves = reloadedLeaves,
        sourceNativeUassetSha256 = Sha256(nativeOcPath),
        sourceNativeUexpSha256 = Sha256(nativeUexp),
        sourceFusionUassetSha256 = Sha256(fusionOcPath),
        sourceFusionUexpSha256 = Sha256(fusionUexp),
        outputUassetSha256 = Sha256(outputPath),
        outputUexpSha256 = Sha256(Path.ChangeExtension(outputPath, ".uexp"))
    };
    Directory.CreateDirectory(Path.GetDirectoryName(resultPath)!);
    File.WriteAllText(
        resultPath,
        JsonSerializer.Serialize(result, new JsonSerializerOptions { WriteIndented = true }),
        new UTF8Encoding(false));
}

static SoftObjectPropertyData CloneSoftObjectProperty(
    UAsset target,
    SoftObjectPropertyData source,
    int index)
{
    var packageName = source.Value.AssetPath.PackageName is null
        ? null
        : new FName(target, source.Value.AssetPath.PackageName.ToString());
    var assetName = new FName(target, source.Value.AssetPath.AssetName?.ToString() ?? "");
    return new SoftObjectPropertyData(new FName(target, index.ToString()))
    {
        Value = new FSoftObjectPath(
            new FTopLevelAssetPath(packageName!, assetName),
            new FString(source.Value.SubPathString?.ToString() ?? ""))
    };
}

static string SoftObjectPath(FSoftObjectPath value)
{
    var subPath = value.SubPathString?.ToString() ?? "";
    var packageName = value.AssetPath.PackageName?.ToString() ?? "";
    var assetName = value.AssetPath.AssetName?.ToString() ?? "";
    var objectPath = string.IsNullOrEmpty(packageName)
        ? assetName
        : $"{packageName}.{assetName}";
    return objectPath +
        (string.IsNullOrEmpty(subPath) ? "" : $":{subPath}");
}

static Guid GetSaveGameGuid(NormalExport export) => export.Data.OfType<StructPropertyData>()
    .Single(property => string.Equals(property.Name.ToString(), "SaveGameID", StringComparison.OrdinalIgnoreCase))
    .Value.OfType<GuidPropertyData>().Single().Value;

static void ValidateMirror(
    UAsset weaponAsset,
    UAsset bankAsset,
    UAsset itemIdAsset,
    MirrorWeapon weapon,
    int expectedWeaponExports,
    int expectedBankExports,
    int expectedItemIdExports)
{
    if (weaponAsset.Exports.Count != expectedWeaponExports)
    {
        throw new InvalidDataException("Weapon export count changed during mirroring.");
    }
    if (bankAsset.Exports.Count != expectedBankExports)
    {
        throw new InvalidDataException("Bank export count changed during mirroring.");
    }
    if (itemIdAsset.Exports.Count != expectedItemIdExports)
    {
        throw new InvalidDataException("ItemID export count changed during mirroring.");
    }
    _ = weaponAsset.Exports.Single(export => export.ObjectName.ToString() == $"{weapon.MirrorWeaponObject}_C");
    var expectedRuntimeItemId = string.Equals(
        weapon.WeaponItemIdMode,
        "native",
        StringComparison.OrdinalIgnoreCase)
        ? weapon.NativeItemIdPath
        : weapon.MirrorItemIdPath;
    ValidateWeaponItemId(weaponAsset, expectedRuntimeItemId);
    ValidateWeaponBankReference(weaponAsset, weapon.MirrorBankPackage, weapon.MirrorBankObject);
    ValidateItemIdWeaponReference(itemIdAsset, weapon);
    var mirrorItemId = itemIdAsset.Exports.OfType<NormalExport>()
        .Single(export => export.ObjectName.ToString() == weapon.MirrorItemIdObject);
    var actualItemIdGuid = mirrorItemId.Data.OfType<StructPropertyData>()
        .Single(property => string.Equals(
            property.Name.ToString(),
            "SaveGameID",
            StringComparison.OrdinalIgnoreCase))
        .Value.OfType<GuidPropertyData>().Single().Value;
    if (actualItemIdGuid != Guid.Parse(weapon.MirrorSavegameId))
    {
        throw new InvalidDataException("Mirror ItemID SaveGameID was not preserved after write/reload.");
    }

    var cdo = weaponAsset.Exports.OfType<NormalExport>()
        .Single(export => export.ObjectName.ToString() == $"Default__{weapon.MirrorWeaponObject}_C");
    var actualGuid = cdo.Data.OfType<StructPropertyData>()
        .Single(property => property.Name.ToString() == "SavegameID")
        .Value.OfType<GuidPropertyData>().Single().Value;
    if (actualGuid != Guid.Parse(weapon.MirrorSavegameId))
    {
        throw new InvalidDataException("Mirror SavegameID was not preserved after write/reload.");
    }

    var map = GetOverclockMap(bankAsset, weapon.MirrorBankObject);
    var pairEntry = map.Value.Single(entry =>
        ResolveIndex(bankAsset, ((ObjectPropertyData)entry.Key).Value) == weapon.FusionRootPath);
    var schematic = ResolveIndex(bankAsset, ((ObjectPropertyData)pairEntry.Value).Value);
    if (schematic != weapon.FusionSchematicPath)
    {
        throw new InvalidDataException($"Fusion schematic mismatch: {schematic}");
    }
}

static void RequireHash(string path, string expected, string label)
{
    if (!File.Exists(path))
    {
        throw new FileNotFoundException($"Missing {label}.", path);
    }
    var actual = Sha256(path);
    if (!string.Equals(actual, expected, StringComparison.OrdinalIgnoreCase))
    {
        throw new InvalidDataException(
            $"{label} hash changed. Expected {expected}, got {actual}. Re-audit the current game build.");
    }
}

static string Sha256(string path) =>
    Convert.ToHexString(SHA256.HashData(File.ReadAllBytes(path))).ToLowerInvariant();

sealed class MirrorConfiguration
{
    public string GameBuild { get; set; } = "";
    public bool VerticalOnly { get; set; }
    public List<MirrorWeapon> Weapons { get; set; } = [];
}

sealed class NativeOcOverrideConfiguration
{
    public string GameBuild { get; set; } = "";
    public bool VerticalOnly { get; set; }
    public int TestIndex { get; set; }
    public string NativePackage { get; set; } = "";
    public string NativeObject { get; set; } = "";
    public string NativeSavegameId { get; set; } = "";
    public string FusionObject { get; set; } = "";
    public int OriginalLeafCount { get; set; }
    public string SourceNativeUassetSha256 { get; set; } = "";
    public string SourceNativeUexpSha256 { get; set; } = "";
    public string SourceFusionUassetSha256 { get; set; } = "";
    public string SourceFusionUexpSha256 { get; set; } = "";
    public string[] ExpectedFusionLeaves { get; set; } = [];
}

sealed class MirrorWeapon
{
    public string Weapon { get; set; } = "";
    public int TestIndex { get; set; }
    public string PairId { get; set; } = "";
    public string SourceWeaponPackage { get; set; } = "";
    public string SourceWeaponObject { get; set; } = "";
    public string SourceWeaponUassetSha256 { get; set; } = "";
    public string SourceWeaponUexpSha256 { get; set; } = "";
    public string SourceBankPackage { get; set; } = "";
    public string SourceBankObject { get; set; } = "";
    public string SourceBankUassetSha256 { get; set; } = "";
    public string SourceBankUexpSha256 { get; set; } = "";
    public string SourceItemIdPackage { get; set; } = "";
    public string SourceItemIdObject { get; set; } = "";
    public string SourceItemIdUassetSha256 { get; set; } = "";
    public string SourceItemIdUexpSha256 { get; set; } = "";
    public string MirrorWeaponPackage { get; set; } = "";
    public string MirrorWeaponObject { get; set; } = "";
    public string MirrorBankPackage { get; set; } = "";
    public string MirrorBankObject { get; set; } = "";
    public string MirrorSavegameId { get; set; } = "";
    public string MirrorItemIdPackage { get; set; } = "";
    public string MirrorItemIdObject { get; set; } = "";
    public string MirrorItemIdPath { get; set; } = "";
    public string NativeItemIdPath { get; set; } = "";
    public string WeaponItemIdMode { get; set; } = "mirror";
    public string FusionRootPath { get; set; } = "";
    public string FusionSchematicPath { get; set; } = "";
}
