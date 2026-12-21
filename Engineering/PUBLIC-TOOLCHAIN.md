# Public prepared authoring route

T1 compiles public authored data into generator contracts and runtime inputs. T2 prepares current original source data using an explicit versioned expectation profile. The public route does not read historical private catalogs, parsed indexes, implementation snapshots or research files. Legacy mode retains its existing byte pins and semantics.

## Source compatibility and evidence

Whole PAK/Shipping EXE fingerprints are **informational provenance**. Admission checks the actual consumed target exports: source class, serialized fields and serialized archetype chain, root GUID/order/category, component ownership and carrier relationships. A historical member hash difference triggers semantic validation; it is not an automatic rejection. The pinned DRAK mirror triple retains its six serialization hashes because the mirror tool depends on those exact bytes.

Absent fields retain their established recipe expectations and provenance with explicit pending loaded-UObject equality checks. The 309 formerly blocked leaf entries represent 29 class/field/value groups; the 112 historically supported entries represent four groups. They are not independent current Shipping observations. Preparation and editor checks do **not** certify current Shipping constructor behavior. Existing C++ loaded-object checks remain mandatory and stop on a disagreement.

The actual fresh local run prepared 5,828 packages / 11,725 original Content members / 255,956,592 bytes, using 47 inspector batches. It verified 491 source records,160 roots and carrier facts, retaining422 pending loaded-object field checks. This is the observed transitive hard-import closure, **not a minimality claim**. Audio, UI and character dependencies are included where hard imports require them. The source expectations did not need reclassification. The clean contributor editor/build route is validated below; Shipping gameplay and constructor behavior are not certified by that evidence.

## Commands

From this source snapshot, use independently obtained tools and originals:

```powershell
.\Scripts\Prepare-DORNativeInputs.ps1 -GamePak <original.pak> -ShippingExe <original-Shipping.exe> -UnrealPak <UnrealPak.exe> -Dotnet <dotnet.exe> -Inspector <built-UAssetInspector.dll> -OutputDirectory .local/prepared/current
.\Scripts\Build-DORAuthoring.ps1 -SourceReceipt .local/prepared/current/source-receipt.json
```

Fresh preparation hashes actual originals, passes one disposable PAK copy to `UnrealPak -Extract <directory>`, and selects original roots/leaves plus maintained authoring/template/component/carrier/static dependencies. It expands actual hard package imports and preserves existing companions. UObject identities use case-insensitive lookup while maintained authored paths stay fixed. Missing required packages identify their consumer. Receipts use canonical package/member identities and are written last.

Ten explicit ownership entries prevent generated stubs, validator test literals and the runtime-only DropPod soft-class expectation from becoming original package seeds. Dynamic authoring selectors use the same ownership rules. The dependency inventory distinguishes these expectations from staged originals and marks the mirror source triple.

### Shared native cache

Use the same command with a **new, empty output directory** for each batch. By default the CLI shares `.local/native-cache` across batches. Use `-CacheDirectory <private directory>` to choose another location. Keep this directory separate from outputs. Retain the first successful output for each source version. The cache records its absolute source receipt path and a copy of the matching profile. Every use verifies the receipt, profile, actual PAK and Shipping EXE hashes and the complete prepared member closure. Each output still has independent Content files, native facts and inventories, so a finished build can be verified without the cache.

To start with an existing verified preparation, register it **before changing its profile**. Registration reads the completed receipt and its members. It does not extract the PAK, copy Content or adopt historical Inspector JSON files.

```powershell
node Scripts/Prepare-DORNativeInputs.mjs --register-source --reuse-receipt .local/prepared/current/source-receipt.json
```

Add `--reuse-profile <exact original profile file>` if the maintained profile has already changed, and `--cache-directory <directory>` for a custom cache. Register again if the retained output moves. A stale record stops preparation. For damaged inspection records, select a clean cache directory and register the verified source there.

Automatic reuse recomputes the dependency closure and semantic facts for the current recipes and profile. A package needs inspection only when its cached record is absent or its identity, original members (including companions), Inspector build, dependencies, host or parser options differ. Compressed records are checksummed against those cache keys. The CLI reports hits and misses. Raw JSON is transient for one batch of at most 128 packages. Use `-KeepInspection` with a registered source or explicit receipt for a full research capture. This reruns the Inspector and keeps the raw output in that batch.

A new PAK or Shipping EXE selects a separate source record. Byte-identical packages with matching identities and tools can still reuse inspection results. If a recipe needs a package outside the retained closure, rerun with `-FreshExtraction` to refresh the reference from the actual original. Extraction uses a disposable copy and temporary unpacking. Both are discarded on normal completion or handled failure. An interrupted process may leave private scratch under the output directory.

For explicit reuse, `-ReuseReceipt <completed source-receipt.json>` alone retains strict same-profile, same-validator, same-Inspector fact reuse. Add `-ReuseProfile <profile matching the receipt>` to revalidate packages after a profile or validator update. A mismatch with the supplied original files or a changed prepared member stops explicit reuse.

## Compare native overclocks across game versions

Run the comparison before updating maintained expectations or preparing the new build. Use a separate, complete original `FSD/Content` extraction for each version. For a version you still have in PAK form, run `UnrealPak.exe <disposable-original-pak-copy> -Extract <private-extraction-directory>` and pass the resulting `FSD/Content` directory. A historical full `extraction/unpacked/FSD/Content` can supply the baseline. New preparations discard this temporary extraction. The prepared `Content` subset may omit assets outside its selected dependency inventory.

```powershell
dotnet build Analysis/tools/UAssetInspector -c Release
node Scripts/Compare-DORSeason.mjs capture "D:/OriginalGame/previous/FSD/Content" .local/season-diff/previous --label previous
node Scripts/Compare-DORSeason.mjs capture "D:/OriginalGame/current/FSD/Content" .local/season-diff/current --label current
node Scripts/Compare-DORSeason.mjs compare .local/season-diff/previous/snapshot.json .local/season-diff/current/snapshot.json .local/season-diff/report
```

Reuse the same UE4.27 inspector build for both captures. Supply `--inspector <UAssetInspector.dll>` and `--dotnet <dotnet.exe>` for tool binaries in another location. Add `--shipping-exe <original-Shipping.exe>` to include its SHA256 as provenance. Each command writes to a new private directory.

Open `summary.md` for counts and `report.json` for exact field changes, affected pair IDs, test indices and existing GUIDs. Inventory comes from serialized weapon-bank ownership and root references. The comparison matches unique original save GUIDs, then exact case-insensitive object paths, and leaves ambiguous or incomplete inventory for review. Theoretical candidates pair each newly observed root with the other observed roots in its weapon bank. Candidates require compatibility assessment before receiving any mod IDs or authoring entries.

The report covers ordered leaves, decoded fields, serialized base classes, archetypes, generated-class defaults and component templates, up to two external reference hops, plus the native leaf and carrier paths used by existing pairs. It compares original package-member hashes in that scope. Presentation fields and cosmetic dependency traversal are outside the comparison scope. An omitted serialized field has no observed value at that export. A hash change without decoded differences can still reflect a behavior change. Shipping constructor defaults, native code and Blueprint bytecode behavior require separate evidence.

## Supported author edit

The first supported surface is optional `outputOverride` on an existing emitted numeric leaf. For GF02 code1 in `Authoring/recipes/gf02.json`:

```json
"outputOverride": { "value": 5, "reason": "contributor balance experiment" }
```

The adapter retains native amounts3/1 and computed selection4, then emits effective float32 Amount5. Do not manually update selections, serialized results, source amounts, IDs, GUIDs, paths or order. GF03 operation/generated-leaf duplicates join by output path. Integer/preservation operations, unsupported fields/classes, nonfinite/overflowing values and negative percentage factors reject. Removing the override reproduces the baseline.

`runtime-base.json` retains all456 ordered descriptors, including seven non-recipe rows and259 mechanism metadata. Recipe numeric arrays are rebuilt through the existing overlays. The authoring receipt binds actual inputs, prepared source receipt, contracts/evidence, runtime outputs and generator/adapter source. Native evidence distinguishes actual EXE provenance from the recipe's historical expectation basis. Neither value is substituted for the other.

Generate, Cook, Mirror and Build-Mod accept explicit `-PreparedInputs <.../authoring/prepared-inputs.json>`. Generate uses the prepared contracts/evidence/runtime, and Generate/Cook stage only phase-selected inventoried native files with conflict refusal and cleanup of newly staged files. The full original provenance cache is retained. Mirror uses the prepared DRAK triple. Prepared inputs are verified once per PowerShell invocation and shared by its stages; direct stage calls verify at their own boundary. Actual loaded-object semantic guards remain. Both Generate and Cook retain `-DOR165AmmoAuthoring`; all23 world/Actor fixtures remain skipped.

## Clean build and maintained evidence route

The independently fetched `DRG-Modding/FSD-Template` commit `15fef14b2c20ce25d11b60346f0b7f8db500d7e3`, tree `7b3fae7864fa2186057ef8790f122553d34dcc84`, contains8,850 tracked Source/Plugins entries and no tracked Content. DOREditor-only project/target integration compiles with UE4.27.2 and the installed C++ toolchain. Both public .NET tools build. No old local template binary/content or unrelated TBBREditor module is required.

```powershell
# Obtain the upstream checkout independently, at the exact commit above.
.\Scripts\Initialize-DORBuildTemplate.ps1 -TemplateDirectory <template> -ReceiptPath .local/template-receipt.json
.\Scripts\Build-DORMod.ps1 -PreparedInputs <prepared/authoring/prepared-inputs.json> -EvidenceDirectory .local/build/<unique-run> -StartAt Generate
# Resume the same successful generation:
.\Scripts\Build-DORMod.ps1 -PreparedInputs <prepared/authoring/prepared-inputs.json> -EvidenceDirectory .local/build/<unique-run>
# Package only; this never calls Generate, Cook or Mirror:
.\Scripts\Build-DORMod.ps1 -PreparedInputs <prepared/authoring/prepared-inputs.json> -EvidenceDirectory .local/build/<unique-run> -StartAt Package
```

Configure the same template with Setup-DORTools. Initialization verifies pinned source/plugin inputs and DOREditor-only integration. Reuse permits only declared compiler-generated Win64 editor binary/module/target overlays, whose identities are recorded; other tracked changes reject. Build-DORMod requires PreparedInputs. Individual legacy stage scripts remain available for their existing input layout.

`Authoring/native-editor-staging.json` assigns canonical packages to Generate, Cook, mirror-only, runtime-reference-only or provenance-only ownership. The observed preparation retained5,828 packages /11,725 original members. Generate selects833 packages /1,666 members; Cook selects71 /142. This reproduces the editor consumers without mounting the entire cooked hard-import closure. Eight MicroMissile projectile/curve seeds and explicit copied Cryo particle/audio dependencies remain. Runtime VFX imports/assets are not rewritten, substituted or generically filtered by extension. All selected bytes are receipt-backed originals. Missing Niagara warnings can occur as in the established editor route; the resulting Hurricane children retain their original superclass/CDO and copied movement fields. Readback additionally compares those serialized parent identities and copied component templates, including Cryo.

Prepared authoring includes the maintained `display-overrides.json` beside its manifest; receipt and early preflight verify exact source bytes. The static generator input inventory found12 required prepared inputs and no other adjacent configuration input. Generation and Cook both retain `-DOR165AmmoAuthoring`; all23 world/Actor fixtures remain skipped.

Build-DORMod defaults to **Cook → Mirror → Package** from matching saved assets. A new source batch requires explicit `-StartAt Generate` and a fresh evidence directory. The generation success record (`pre-cook-inputs.json`) freezes generator/runtime identities and the saved output inventory immediately after generation. It also records successful Cook/Mirror input and output identities. Resume validates applicable inputs once at entry; missing or stale prerequisites stop with a named action. It never generates or cooks as a fallback. A successful version is frozen: report/validation repairs resume from it, and nonfatal source issues wait for the next functional batch and a new build tag.

The default route omits whole-project saved/cooked readback, containment baseline comparisons, historical Node test sweeps, normal-sink VM fixtures and whole-PAK copy/extract byte comparisons. Actual C++/Blueprint compilation, saving, Cook errors, the two known Cook reference checks, UnrealPak create/test/list, required entries, the current cooked build literal and final PAK SHA256 remain. Timing output is informational; historical compile/save counts are not acceptance gates.

Graph builders publish skeleton signatures for later graphs; full owner/phase compilation remains before executable/CDO use, generated-class parent creation and final serialization. External field/call pin allocation uses current signatures while preserving generated-class/member identities. Skeleton publication counts/time are separate from full compile timing. Alpha172 generation passed locally in 397.06 commandlet seconds (434.35 wrapper seconds): 437 full compiles / 311.39 seconds and 860 skeleton publications / 7.34 seconds. Cook also passed once, including the two narrow reference checks, in 49.13 wrapper seconds. These observed timings are not a controlled benchmark; generation and Cook do not establish runtime equivalence.

Deep serialized inspection remains explicit and standalone:

```powershell
.\Scripts\Read-DORBuild.ps1 -AssetRoot <saved-or-cooked-DualOverclockReward> -EvidenceDirectory <inspection-output> -BuildTag <build> -Kind saved
node Scripts/Check-DORBuildReadback.mjs saved <inspection-output/saved-inspect> <build> <inspection-output> <prepared/authoring/prepared-inputs.json>
```

Use `-Kind cooked` and `cooked` for cooked output. The Node checker optionally accepts the same-kind baseline directory, baseline build tag and baseline manifest hash as its final three arguments. This inspection is not a normal build prerequisite.

## Observed nonrelease proof

The public candidate `0.93.14-alpha170-contributor-reviewed16-nonrelease` completed the maintained route using the installed-source receipt and independently pinned template. Full generation measured1,337.376557s, with1,295 explicit compile calls /1,232.267786s: Master443 and Safety185, matching the reviewed nine-plus-seven deferrals from452/192. All1,672 saves and three retained audits passed. Clean C++ compilation had passed separately; this generation's incremental UBT measured3.22s. These are observed timings, not a controlled attribution of elapsed-time improvement to the16 deferrals.

Saved and cooked readbacks each cover1,203 assets and ten containment groups, with1,050 saved /1,067 cooked emitted functions. They match preserved accepted169 semantics after the stated decoding and explicit version/manifest/Amount5 differences. The GF02 code1 `DORMerged_8798251d6822b038_01` reads Amount5 in both kinds; native3/1 and computed4 remain, and all other455 runtime rows are unchanged. Cook/reference checks measured72.3096823s; Mirror8.1899575s. Final package verification covers2,407 exact members and extracted-copy bytes. The test PAK is3,752,714 bytes, SHA256 `df34299503b4a42468a46a3a11eec796393c55cbc58d3537cb540670e8f60780`; it is a local nonrelease experiment, excluded from the public payload. No mod.io ZIP or publication was made.

The delivered public recipe has the override removed and baseline authoring rebuilt. That restored baseline was not regenerated again within the Alpha170 experiment. Editor/build evidence does not claim Shipping gameplay execution. No game test is needed solely for compile-scheduling equivalence.

## Current source batch

The current source tag is `0.93.15-alpha172-fast-build-nonrelease`. Alpha171 committed source and its existing PAK remain frozen. The active local saved/cooked trees now contain Alpha172 outputs; the older assets cannot satisfy the new source identity. See [storage boundaries and migration](STORAGE-NAMESPACE.md) for the Alpha171 behavior, still awaiting game testing. Alpha170 timings above remain historical evidence. After a failed attempt exposed a missing Safety owner compile barrier, the corrected Alpha172 generation and one Cook passed on 2026-11-30. Successful generation is frozen. No Mirror, Package, deep readback or gameplay test was run for this batch.
