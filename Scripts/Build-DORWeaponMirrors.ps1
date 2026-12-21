param([string]$PreparedInputs)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'DOR-Paths.ps1')
. (Join-Path $PSScriptRoot 'DOR-Prepared.ps1')

$dotnet = $script:DotnetExecutable
$toolProject = Join-Path $script:DORRoot 'Analysis\tools\CookedWeaponMirror\CookedWeaponMirror.csproj'
$toolDll = Join-Path $script:DORRoot 'Analysis\tools\CookedWeaponMirror\bin\Release\net8.0\CookedWeaponMirror.dll'
$config = Join-Path $script:DORRoot 'Analysis\config\weapon-mirrors.vertical.json'
$sourceWeapon = Join-Path $script:DORRoot 'Analysis\.cache\CurrentBuildMirrorSourceCL148500\FSD\Content\WeaponsNTools\PlasmaCarbine\WPN_PlasmaCarbine.uasset'
$sourceBank = Join-Path $script:DORRoot 'Analysis\.cache\ExtractedAssets\FSD\Content\WeaponsNTools\PlasmaCarbine\Overclocks\OSB_PlasmaCarbine.uasset'
$sourceItemId = Join-Path $script:DORRoot 'Analysis\.cache\CurrentBuildMirrorSourceCL148500\FSD\Content\WeaponsNTools\PlasmaCarbine\ID_PlasmaCarbine.uasset'
if($PreparedInputs){
    $preparedRoot=Assert-DORPreparedInputs -Receipt $PreparedInputs
    $sourceWeapon=Join-Path $preparedRoot 'Content/WeaponsNTools/PlasmaCarbine/WPN_PlasmaCarbine.uasset'
    $sourceBank=Join-Path $preparedRoot 'Content/WeaponsNTools/PlasmaCarbine/Overclocks/OSB_PlasmaCarbine.uasset'
    $sourceItemId=Join-Path $preparedRoot 'Content/WeaponsNTools/PlasmaCarbine/ID_PlasmaCarbine.uasset'
}
$cookedContent = Split-Path -Parent $script:CookedDORContent
$result = Join-Path $script:DORRoot 'Analysis\data\derived\weapon-mirror-manifest.vertical.json'

if (-not (Get-Command $dotnet -ErrorAction SilentlyContinue)) { throw "Configured .NET executable not found: $dotnet" }
Assert-DORPath -LiteralPath $toolProject -Description 'CookedWeaponMirror project'
Assert-DORPath -LiteralPath $config -Description 'Vertical mirror configuration'
Assert-DORPath -LiteralPath $sourceWeapon -Description 'Audited DRAK source weapon'
Assert-DORPath -LiteralPath $sourceBank -Description 'Audited DRAK source overclock bank'
Assert-DORPath -LiteralPath $sourceItemId -Description 'Audited DRAK source ItemID'
Assert-DORPath -LiteralPath $script:CookedDORContent -Description 'Cooked DOR placeholder content'

$previousDotnetHome = $env:DOTNET_CLI_HOME
$previousNugetPackages = $env:NUGET_PACKAGES
try {
    $env:DOTNET_CLI_HOME = Join-Path $script:DORRoot '.local/dotnet-home'
    $env:NUGET_PACKAGES = Join-Path $script:DORRoot '.local/nuget/packages'
    & $dotnet build --no-restore $toolProject --configuration Release
    if ($LASTEXITCODE -ne 0) {
        throw "CookedWeaponMirror build failed with exit code $LASTEXITCODE"
    }
    & $dotnet $toolDll mirror `
        --config $config `
        --source-weapon $sourceWeapon `
        --source-bank $sourceBank `
        --source-item-id $sourceItemId `
        --cooked-content $cookedContent `
        --result $result
    if ($LASTEXITCODE -ne 0) {
        throw "CookedWeaponMirror failed with exit code $LASTEXITCODE"
    }
    if ($PreparedInputs) {
        $runtime = Read-DORJsonFile -LiteralPath (Join-Path $preparedRoot 'authoring/runtime-pairs.json') -Description 'prepared runtime catalog'
        $fields = @($runtime.pairs | Where-Object { $_.PSObject.Properties['supercellRadiation'] })
        if ($fields.Count -gt 0) {
            if ($fields.Count -ne 1 -or $fields[0].testIndex -ne 578 -or $fields[0].pairId -ne 'b0675dd415b1b3dc') {
                throw 'Unexpected Supercell radiation pair identity.'
            }
            & $dotnet $toolDll field-parent $cookedContent (Join-Path $preparedRoot 'Content')
            if ($LASTEXITCODE -ne 0) { throw 'Private electric-field parent redirect or reload failed.' }
        }
        $manualFields = @($runtime.pairs | Where-Object { $_.PSObject.Properties['supercellManual'] })
        if ($manualFields.Count -gt 0) {
            if ($manualFields.Count -ne 1 -or $manualFields[0].testIndex -ne 579 -or $manualFields[0].pairId -ne '22ec7f29311ba788') {
                throw 'Unexpected Supercell manual pair identity.'
            }
            & $dotnet $toolDll manual-field-parent $cookedContent (Join-Path $preparedRoot 'Content')
            if ($LASTEXITCODE -ne 0) { throw 'Private manual electric-field imports failed to redirect or reload.' }
        }
        $hyperFields = @($runtime.pairs | Where-Object { $_.PSObject.Properties['supercellHyper'] })
        if ($hyperFields.Count -gt 0) {
            if ($hyperFields.Count -ne 1 -or $hyperFields[0].testIndex -ne 580 -or $hyperFields[0].pairId -ne 'a55a08db6cfe4043') {
                throw 'Unexpected Hyper electric-field pair identity.'
            }
            & $dotnet $toolDll hyper-field-parents $cookedContent (Join-Path $preparedRoot 'Content')
            if ($LASTEXITCODE -ne 0) { throw 'Private Hyper projectile or field import readback failed.' }
        }
        $privateProjectiles = @(
            @{ Property='manualFatBoy'; Index=581; PairId='4cbf17a6c042e966'; Command='manual-fat-boy-parent' },
            @{ Property='manualHyper'; Index=582; PairId='8917692f98ed1aca'; Command='manual-hyper-parent' },
            @{ Property='smartClusterRJ'; Index=583; PairId='9f2c87b6063179b9'; Command='smart-cluster-rj-parent' },
            @{ Property='smartClusterManual'; Index=584; PairId='faf015ad0a9229da'; Command='smart-cluster-manual-parent' },
            @{ Property='smartClusterHyper'; Index=585; PairId='981194b39b2cec03'; Command='smart-cluster-hyper-parent' },
            @{ Property='smartClusterSupercell'; Index=586; PairId='95f8d74f14bf17ae'; Command='smart-cluster-supercell-parents' },
            @{ Property='smartClusterFatBoy'; Index=587; PairId='8caa1adbc1baf59c'; Command='smart-cluster-fat-boy-parents' }
        )
        foreach ($contract in $privateProjectiles) {
            $rows = @($runtime.pairs | Where-Object { $_.PSObject.Properties[$contract.Property] })
            if ($rows.Count -eq 0) { continue }
            if ($rows.Count -ne 1 -or $rows[0].testIndex -ne $contract.Index -or $rows[0].pairId -ne $contract.PairId) {
                throw "Unexpected projectile identity for $($contract.Property)."
            }
            & $dotnet $toolDll $contract.Command $cookedContent (Join-Path $preparedRoot 'Content')
            if ($LASTEXITCODE -ne 0) { throw "Private projectile parent redirect failed for $($contract.Property)." }
        }
        $cutterBoomstickRows = @(
            @{ Property='spinningDeathMotion'; Mode='velocity'; Index=588; PairId='ba00c460400786fa' },
            @{ Property='spinningDeathMotion'; Mode='steering'; Index=300; PairId='d64b7266c5d8d016' },
            @{ Property='shockwaveFusion'; Mode='stuffed'; Index=589; PairId='f0ef9fc5417cf390' },
            @{ Property='shockwaveFusion'; Mode='narrow'; Index=599; PairId='a1b036bb9642ca87' },
            @{ Property='shockwaveFusion'; Mode='electric'; Index=600; PairId='57b8bbbe45cdb099' }
        )
        foreach ($contract in $cutterBoomstickRows) {
            $rows = @($runtime.pairs | Where-Object {
                $_.PSObject.Properties[$contract.Property] -and $_.($contract.Property).mode -eq $contract.Mode
            })
            if ($rows.Count -eq 0) { continue }
            if ($rows.Count -ne 1 -or $rows[0].testIndex -ne $contract.Index -or $rows[0].pairId -ne $contract.PairId) {
                throw "Unexpected identity for private projectile mode $($contract.Mode)."
            }
            & $dotnet $toolDll cutter-boomstick-parent $cookedContent (Join-Path $preparedRoot 'Content') $contract.Mode $contract.Index
            if ($LASTEXITCODE -ne 0) { throw "Private projectile parent redirect failed for $($contract.Mode)." }
        }
        foreach ($row in @($runtime.pairs | Where-Object { $_.PSObject.Properties['coilTrailFusion'] })) {
            $mode = $row.coilTrailFusion.mode
            if ($row.weaponFolder -ne 'CoilGun' -or
                !(($mode -eq 'deflection' -and $row.testIndex -eq 601 -and $row.pairId -eq '25215db7b8c33e2a') -or
                  ($mode -eq 'discharge' -and $row.testIndex -eq 602 -and $row.pairId -eq 'e936b9ead961ff54'))) {
                throw "Unexpected Coil Gun trail contract for runtime code $($row.testIndex)."
            }
            & $dotnet $toolDll coil-trail-parent $cookedContent (Join-Path $preparedRoot 'Content') $mode $row.testIndex
            if ($LASTEXITCODE -ne 0) { throw "Private Coil Gun trail parent redirect failed for $mode." }
        }
        & $dotnet $toolDll presentation $cookedContent (Join-Path $preparedRoot 'Content')
        if ($LASTEXITCODE -ne 0) { throw 'Weapon presentation import or client component validation failed.' }
        & $dotnet $toolDll sine $cookedContent (Join-Path $preparedRoot 'authoring/runtime-pairs.json')
        if ($LASTEXITCODE -ne 0) { throw 'Microwave authority leaf, phase import or ordered pair validation failed.' }
        foreach ($row in @($runtime.pairs | Where-Object { $_.PSObject.Properties['shardShield'] })) {
            if ($row.shardShield.mode -in @('platform','support','prismMagma')) {
                & $dotnet $toolDll shard-prism-signal $cookedContent $row.shardShield.mode $row.testIndex (Join-Path $preparedRoot 'Content')
                if ($LASTEXITCODE -ne 0) { throw "Shard prism signal redirect failed for $($row.testIndex)." }
                continue
            }
            if ($row.weaponFolder -ne 'HeavyParticleCannon' -or $row.shardShield.mode -notin @('feedback','boost','relay','magma')) {
                throw "Unexpected Shard shield contract for runtime code $($row.testIndex)."
            }
            & $dotnet $toolDll shard-reflection-signal $cookedContent $row.shardShield.mode $row.testIndex
            if ($LASTEXITCODE -ne 0) { throw "Shard reflection signal redirect failed for $($row.testIndex)." }
        }
        $neuroRows = @($runtime.pairs | Where-Object { $_.PSObject.Properties['neuroLassoOnHit'] })
        if ($neuroRows.Count -gt 0) {
            if ($neuroRows.Count -ne 1 -or $neuroRows[0].testIndex -ne 303 -or
                $neuroRows[0].pairId -ne '9148c82f03e3ff31') {
                throw 'Unexpected Neuro Lasso pair identity.'
            }
            & $dotnet $toolDll verify-neuro-lasso $cookedContent
            if ($LASTEXITCODE -ne 0) { throw 'Private Neuro Lasso upgrade readback failed.' }
        }
    }
}
finally {
    $env:DOTNET_CLI_HOME = $previousDotnetHome
    $env:NUGET_PACKAGES = $previousNugetPackages
}

Assert-DORPath -LiteralPath $result -Description 'Weapon mirror manifest'
Write-Host "DRAK vertical mirror created and verified: $result"
