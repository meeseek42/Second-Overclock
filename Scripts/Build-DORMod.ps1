param([string]$PreparedInputs,[string]$EvidenceDirectory,[string]$OutputDirectory,[ValidateSet('Generate','Cook','Package')][string]$StartAt='Cook')
$ErrorActionPreference = 'Stop'
if(-not $PreparedInputs){throw 'PreparedInputs is required. Use -PreparedInputs <authoring/prepared-inputs.json>; new source batches require explicit -StartAt Generate.'}
. (Join-Path $PSScriptRoot 'DOR-Paths.ps1')
# Shared only for this invocation; standalone stages verify their own inputs.
$DORVerifiedPreparedInputs=@{}
. (Join-Path $PSScriptRoot 'DOR-Prepared.ps1')
. (Join-Path $PSScriptRoot 'DOR-BuildEvidence.ps1')
$PreparedInputs=[IO.Path]::GetFullPath($PreparedInputs)
$preparedRoot=Assert-DORPreparedInputs -Receipt $PreparedInputs
$script:Manifest=Join-Path $preparedRoot 'authoring/runtime-pairs.json'
$script:RuntimeCsv=Join-Path $preparedRoot 'authoring/runtime-pairs.csv'
$identityModule=(Join-Path $script:DORRoot 'Analysis/tests/validation/current-artifact-identity.mjs').Replace('\','/')
$buildTag=& $script:NodeExecutable --input-type=module -e 'import {pathToFileURL} from "node:url"; console.log((await import(pathToFileURL(process.argv[1]))).ACCEPTED_BUILD_TAG);' $identityModule
if($LASTEXITCODE -ne 0 -or -not $buildTag){throw 'Build identity lookup failed.'}
if(-not $EvidenceDirectory){$EvidenceDirectory=Join-Path $script:DORRoot ('.local/build/'+$buildTag)}
$EvidenceDirectory=[IO.Path]::GetFullPath($EvidenceDirectory)
if(-not $OutputDirectory){$OutputDirectory=Join-Path $EvidenceDirectory 'artifacts'}
$frozen=Join-Path $EvidenceDirectory 'pre-cook-inputs.json'
# Check once before any stage mutates outputs. No implicit Generate or Cook.
if($StartAt -ne 'Generate'){
    $candidate=Assert-DORFrozenBuildInputs -Filename $frozen -PreparedInputs $PreparedInputs -BuildTag $buildTag -RequireCooked:($StartAt -eq 'Package')
}else{
    if(Test-Path -LiteralPath $frozen){throw "Generation already succeeded; resume at Cook or Package: $frozen"}
    if(Test-Path -LiteralPath $EvidenceDirectory){throw 'Use a fresh evidence directory for a new source batch.'}
}
New-Item -ItemType Directory -Path $EvidenceDirectory -Force | Out-Null
$timings=[System.Collections.Generic.List[object]]::new()
$timesFile=Join-Path $EvidenceDirectory 'stage-times.json'
if(Test-Path -LiteralPath $timesFile){foreach($row in @(Read-DORJsonFile -LiteralPath $timesFile -Description 'prior stage timings')){$timings.Add($row)}}
function Invoke-DORStage([string]$Name,[scriptblock]$Action){
    $timer=[Diagnostics.Stopwatch]::StartNew()
    try{& $Action}finally{$timer.Stop();$timings.Add([pscustomobject]@{stage=$Name;seconds=$timer.Elapsed.TotalSeconds});$timings | ConvertTo-Json | Set-Content -LiteralPath $timesFile -Encoding utf8}
}
if($StartAt -eq 'Generate'){
    & (Join-Path $PSScriptRoot 'Initialize-DORBuildTemplate.ps1') -TemplateDirectory $script:FSDTemplate -ReceiptPath (Join-Path $EvidenceDirectory 'template-receipt.json')
    Invoke-DORStage 'Generate' {& (Join-Path $PSScriptRoot 'Generate-DORAssets.ps1') -PreparedInputs $PreparedInputs -TimeBlueprintBuild *> (Join-Path $EvidenceDirectory 'generate.log')}
    # Freeze immediately after successful generation; optional reports cannot invalidate it.
    $candidate=Write-DORFrozenBuildInputs -Filename $frozen -PreparedInputs $PreparedInputs -BuildTag $buildTag
    Copy-Item -LiteralPath (Join-Path $script:FSDTemplate 'Saved/DORGraphAudit.json') -Destination (Join-Path $EvidenceDirectory 'DORGraphAudit.json')
    & $script:NodeExecutable (Join-Path $PSScriptRoot 'Check-DORGeneration.mjs') $EvidenceDirectory $buildTag
    if($LASTEXITCODE -ne 0){throw 'Generation report failed; assets are frozen. Repair the report and resume at Cook.'}
}
if($StartAt -in @('Generate','Cook')){
    # A failed Cook/Mirror must not leave an old cooked success marker.
    $candidate.cooked=$null
    $candidate | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $frozen -Encoding utf8
    Invoke-DORStage 'Cook' {& (Join-Path $PSScriptRoot 'Cook-DORAssets.ps1') -PreparedInputs $PreparedInputs -ReferenceEvidenceRoot (Join-Path $EvidenceDirectory 'cook-reference') *> (Join-Path $EvidenceDirectory 'cook.log')}
    Invoke-DORStage 'Mirror' {& (Join-Path $PSScriptRoot 'Build-DORWeaponMirrors.ps1') -PreparedInputs $PreparedInputs *> (Join-Path $EvidenceDirectory 'mirror.log')}
    Write-DORCookedBuildOutputs -Filename $frozen -Candidate $candidate
}
Invoke-DORStage 'Package' {
    & (Join-Path $PSScriptRoot 'Package-DOR.ps1') -PreparedInputs $PreparedInputs -OutputDirectory $OutputDirectory -StagingDirectory (Join-Path $EvidenceDirectory 'staging') -EvidenceDirectory $EvidenceDirectory *> (Join-Path $EvidenceDirectory 'pak-create.log')
}
