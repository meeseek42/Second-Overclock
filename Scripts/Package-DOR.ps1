param([string]$PreparedInputs,[string]$OutputDirectory,[string]$StagingDirectory,[string]$EvidenceDirectory)
. (Join-Path $PSScriptRoot 'DOR-Paths.ps1')

if($PreparedInputs){
    . (Join-Path $PSScriptRoot 'DOR-Prepared.ps1')
    $null=Assert-DORPreparedInputs -Receipt $PreparedInputs
}else{ & (Join-Path $PSScriptRoot 'Assert-DORGameBuild.ps1') }

Assert-DORPath -LiteralPath $script:UnrealPak -Description 'UnrealPak'
Assert-DORPath -LiteralPath $script:CookedDORContent -Description 'Cooked DOR content'
Assert-DORPath -LiteralPath $script:CookedAssetRegistry -Description 'Cooked asset registry'

$staging = if($StagingDirectory){[IO.Path]::GetFullPath($StagingDirectory)}else{Join-Path $script:DORRoot 'Mod\Staging'}
$builds = if($OutputDirectory){[IO.Path]::GetFullPath($OutputDirectory)}else{Join-Path $script:DORRoot 'Builds'}
$responseFile = Join-Path $staging 'DOR-pak-response.txt'
# Historical diagnostics artifact is retained and must never be overwritten: DualOverclockReward-alpha86-apply001-diagnostics.pak
$buildTag='0.93.15-alpha172-fast-build-nonrelease'
$pakFile = Join-Path $builds 'SecondOverclock-alpha172-fast-build-nonrelease-final.pak'
New-Item -ItemType Directory -Path $staging -Force | Out-Null
New-Item -ItemType Directory -Path $builds -Force | Out-Null
if (Test-Path -LiteralPath $pakFile) {
    throw "Refusing to overwrite existing DOR pak: $pakFile"
}

$lines = @(
    '"{0}" "../../../FSD/AssetRegistry.bin"' -f $script:CookedAssetRegistry
)
$lines += foreach ($file in Get-ChildItem -LiteralPath $script:CookedDORContent -Recurse -File | Sort-Object FullName) {
    $relative = $file.FullName.Substring($script:CookedDORContent.Length).TrimStart('\').Replace('\', '/')
    '"{0}" "../../../FSD/Content/DualOverclockReward/{1}"' -f $file.FullName, $relative
}
if ($lines.Count -le 1) {
    throw 'No cooked DOR files were found.'
}
$lines | Set-Content -LiteralPath $responseFile -Encoding utf8

& $script:UnrealPak $pakFile "-create=$responseFile" -compress
if ($LASTEXITCODE -ne 0) {
    throw "UnrealPak failed with exit code $LASTEXITCODE"
}
Assert-DORPath -LiteralPath $pakFile -Description 'DOR pak'
if(-not $EvidenceDirectory){$EvidenceDirectory=$staging}
New-Item -ItemType Directory -Path $EvidenceDirectory -Force | Out-Null
Copy-Item -LiteralPath $responseFile -Destination (Join-Path $EvidenceDirectory 'pak-response.txt')
foreach($action in @('Test','List')){
    & $script:UnrealPak $pakFile "-$action" *> (Join-Path $EvidenceDirectory "pak-$($action.ToLowerInvariant()).log")
    if($LASTEXITCODE -ne 0){throw "UnrealPak $action failed with exit code $LASTEXITCODE"}
}
& $script:NodeExecutable (Join-Path $PSScriptRoot 'Check-DORPackage.mjs') $pakFile $EvidenceDirectory $buildTag
if($LASTEXITCODE -ne 0){throw 'Package member/build identity validation failed.'}
Write-Host "SecondOverclock pak created and checked: $pakFile"
