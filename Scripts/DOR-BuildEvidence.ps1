# One successful generation record. Deep serialized readback remains standalone.
function Get-DORGeneratorInputs {
    param([string]$PreparedInputs)
    $files=@(Get-ChildItem -LiteralPath $script:DORSource -Recurse -File)
    foreach($relative in @('Authoring/native-editor-staging.json','Scripts/Generate-DORAssets.ps1','Scripts/DOR-Paths.ps1','Scripts/DOR-Prepared.ps1','Scripts/Build-DORNativeStagePlan.mjs','Mod/Generated/display-overrides.json')){
        $files+=Get-Item -LiteralPath (Join-Path $script:DORRoot $relative)
    }
    $files+=Get-Item -LiteralPath $PreparedInputs
    return @($files | Sort-Object FullName -Unique | ForEach-Object {[pscustomobject]@{path=$_.FullName;sha256=Get-DORSha256 -LiteralPath $_.FullName}})
}
function Get-DORCookInputs {
    return @(foreach($relative in @('Scripts/Cook-DORAssets.ps1','Scripts/Assert-DORCookReferences.ps1','Scripts/Build-DORWeaponMirrors.ps1','Analysis/config/weapon-mirrors.vertical.json')){
        $file=Join-Path $script:DORRoot $relative
        [pscustomobject]@{path=$file;sha256=Get-DORSha256 -LiteralPath $file}
    })+@(Get-ChildItem -LiteralPath (Join-Path $script:DORRoot 'Analysis/tools/CookedWeaponMirror') -Recurse -File | Where-Object { $_.Extension -in @('.cs','.csproj') -and $_.FullName -notmatch '[\\/](bin|obj)[\\/]' } | Sort-Object FullName | ForEach-Object {[pscustomobject]@{path=$_.FullName;sha256=Get-DORSha256 -LiteralPath $_.FullName}})
}
function Write-DORFrozenBuildInputs {
    param([string]$Filename,[string]$PreparedInputs,[string]$BuildTag)
    if(Test-Path -LiteralPath $Filename){throw "Successful generation record already exists: $Filename"}
    $generated=@(Get-DORFileInventory -Root $script:DORContent)
    if(-not $generated.Count){throw 'Successful generation has no saved output inventory.'}
    $candidate=[pscustomobject]@{schema='dor.frozen-build-inputs.v2';build=$BuildTag;preparedInputs=$PreparedInputs;inputs=@(Get-DORGeneratorInputs $PreparedInputs);generated=$generated;cooked=$null}
    $candidate | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $Filename -Encoding utf8
    return $candidate
}
function Assert-DORFrozenBuildInputs {
    param([string]$Filename,[string]$PreparedInputs,[string]$BuildTag,[switch]$RequireCooked)
    if(-not (Test-Path -LiteralPath $Filename)){throw "Missing successful generation record: $Filename. Use explicit -StartAt Generate for a new source batch."}
    $frozen=Read-DORJsonFile -LiteralPath $Filename -Description 'successful generation record'
    if($frozen.schema -ne 'dor.frozen-build-inputs.v2' -or $frozen.build -ne $BuildTag -or $frozen.preparedInputs -ne $PreparedInputs){throw 'Generation record identity differs; current source batch requires explicit Generate in a fresh directory.'}
    if((@(Get-DORGeneratorInputs $PreparedInputs) | ConvertTo-Json -Depth 5 -Compress) -ne ($frozen.inputs | ConvertTo-Json -Depth 5 -Compress)){throw 'Generator/runtime inputs changed. Saved assets do not implement this source batch; explicit Generate in a fresh directory is required.'}
    if((@(Get-DORFileInventory -Root $script:DORContent) | ConvertTo-Json -Depth 5 -Compress) -ne ($frozen.generated | ConvertTo-Json -Depth 5 -Compress)){throw 'Saved output inventory changed; restore the last successful assets before Cook.'}
    if($RequireCooked){
        if(-not $frozen.cooked){throw 'Missing successful Cook/Mirror outputs; resume explicitly at Cook.'}
        if((@(Get-DORCookInputs) | ConvertTo-Json -Depth 5 -Compress) -ne ($frozen.cooked.inputs | ConvertTo-Json -Depth 5 -Compress)){throw 'Cook/Mirror inputs changed; resume explicitly at Cook.'}
        if((@(Get-DORFileInventory -Root $script:CookedDORContent) | ConvertTo-Json -Depth 5 -Compress) -ne ($frozen.cooked.files | ConvertTo-Json -Depth 5 -Compress) -or (Get-DORSha256 -LiteralPath $script:CookedAssetRegistry) -ne $frozen.cooked.assetRegistrySha256){throw 'Cooked outputs changed; restore successful outputs or explicitly Cook.'}
    }
    return $frozen
}
function Write-DORCookedBuildOutputs {
    param([string]$Filename,$Candidate)
    $files=@(Get-DORFileInventory -Root $script:CookedDORContent)
    if(-not $files.Count){throw 'Cook/Mirror produced no output inventory.'}
    $Candidate.cooked=[pscustomobject]@{inputs=@(Get-DORCookInputs);files=$files;assetRegistrySha256=Get-DORSha256 -LiteralPath $script:CookedAssetRegistry}
    $Candidate | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $Filename -Encoding utf8
}
