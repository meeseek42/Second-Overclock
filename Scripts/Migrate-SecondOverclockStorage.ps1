[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$GameRoot,
    [switch]$Execute
)
$ErrorActionPreference = 'Stop'
# Optional offline maintenance; ordinary subscribers need no script.
# Runtime automatically migrates small typed saves and retains old full backups.
# Deployment order: install/use alpha171 or later, stop the game, preview, execute,
# then launch the new build. Launching alpha169 after moving its first backup can
# create another legacy first backup. This utility is not needed by the runtime.
function Assert-StoppedGame {
    if (@(Get-Process -ErrorAction Stop | Where-Object { $_.ProcessName -match '^FSD(?:-|$)' }).Count) {
        throw 'STAGE=process-guard: Stop Deep Rock Galactic (FSD) before preview or execution.'
    }
}
function Assert-NoReparse([string]$Path) {
    $cursor = [IO.Path]::GetFullPath($Path)
    while ($cursor) {
        if (Test-Path -LiteralPath $cursor) {
            if ((Get-Item -LiteralPath $cursor -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) {
                throw "STAGE=path-guard: Reparse point is not allowed: $cursor"
            }
        }
        $parent = Split-Path -Parent $cursor
        if ($parent -eq $cursor) { break }
        $cursor = $parent
    }
}
function Assert-ChildPath([string]$Root,[string]$Path) {
    $prefix = [IO.Path]::GetFullPath($Root).TrimEnd('\','/') + [IO.Path]::DirectorySeparatorChar
    $full = [IO.Path]::GetFullPath($Path)
    if (-not $full.StartsWith($prefix,[StringComparison]::OrdinalIgnoreCase)) { throw "STAGE=path-guard: Path escapes root: $full" }
    Assert-NoReparse $full
    return $full
}
function Get-ByteIdentity([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) { throw "STAGE=identity: Expected regular file: $Path" }
    $file = Get-Item -LiteralPath $Path -Force
    if ($file.Length -eq 0) { throw "STAGE=identity: Empty auxiliary file preserved: $Path" }
    [pscustomobject]@{ bytes=$file.Length; sha256=(Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant() }
}
Assert-StoppedGame
$game = (Resolve-Path -LiteralPath $GameRoot).ProviderPath
Assert-NoReparse $game
$mods = Assert-ChildPath $game (Join-Path $game 'FSD/Saved/SaveGames/Mods')
if (-not (Test-Path -LiteralPath $mods -PathType Container)) { throw "STAGE=path-guard: Missing mod-save root: $mods" }
$target = Assert-ChildPath $mods (Join-Path $mods 'SecondOverclock')
if ((Test-Path -LiteralPath $target) -and -not (Test-Path -LiteralPath $target -PathType Container)) { throw "STAGE=path-guard: Destination is not a directory: $target" }
$plan = @(foreach ($file in Get-ChildItem -LiteralPath $mods -File -Force) {
    $newName = $null
    if ($file.Name -ceq 'DOR_LocalPreferences.sav') { $newName='LocalPreferences.sav' }
    elseif ($file.Name -ceq 'DOR_DeepDiveRun.sav') { $newName='DeepDiveRun.sav' }
    elseif ($file.Name -cmatch '^DOR_(FirstInstallBackup|TransactionV2|Disabled|Manual)_([^<>:"/\\|?*]+)\.sav$') {
        $newName=$file.Name.Substring(4)
    }
    if (-not $newName) { continue }
    $source=Assert-ChildPath $mods $file.FullName
    $destination=Assert-ChildPath $target (Join-Path $target $newName)
    $identity=Get-ByteIdentity $source
    $state='copy-verify-retire'
    if (Test-Path -LiteralPath $destination) {
        $other=Get-ByteIdentity $destination
        $state=if($identity.bytes -eq $other.bytes -and $identity.sha256 -ceq $other.sha256){'identical-retire-legacy'}else{'conflict-preserve-both'}
    }
    [pscustomobject]@{ source=$source; destination=$destination; bytes=$identity.bytes; sha256=$identity.sha256; action=$state }
})
if (-not $Execute) {
    [pscustomobject]@{mode='preview';gameStopped=$true;files=$plan;note='Install/use alpha171+, stop game, execute this plan, then launch only the new build. No player slots or historical logs are selected.'} | ConvertTo-Json -Depth 5
    return
}
if (@($plan | Where-Object action -eq 'conflict-preserve-both').Count) { throw 'STAGE=preflight-conflict: Different destination bytes; all originals and destinations preserved. No file moved. Preview lists paths.' }
Assert-StoppedGame
if ($plan.Count) { $null=New-Item -ItemType Directory -Path $target -Force }
foreach ($item in $plan) {
    Assert-StoppedGame
    $null=Assert-ChildPath $mods $item.source
    $null=Assert-ChildPath $target $item.destination
    # Permit our checked retirement while the read handle blocks other writers.
    $inputStream=[IO.File]::Open($item.source,[IO.FileMode]::Open,[IO.FileAccess]::Read,([IO.FileShare]::Read -bor [IO.FileShare]::Delete))
    $temp=$null
    try {
        $sha=[Security.Cryptography.SHA256]::Create()
        try { $currentHash=([BitConverter]::ToString($sha.ComputeHash($inputStream))).Replace('-','').ToLowerInvariant() } finally { $sha.Dispose() }
        if ($inputStream.Length -ne $item.bytes -or $currentHash -cne $item.sha256) { throw "STAGE=source-changed: Source preserved: $($item.source)" }
        if (-not (Test-Path -LiteralPath $item.destination)) {
            $temp=Assert-ChildPath $target ($item.destination+'.migration-'+[Guid]::NewGuid().ToString('N')+'.tmp')
            $outputStream=[IO.File]::Open($temp,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::None)
            try { $inputStream.Position=0; $inputStream.CopyTo($outputStream); $outputStream.Flush($true) } finally { $outputStream.Dispose() }
            $copied=Get-ByteIdentity $temp
            if ($copied.bytes -ne $item.bytes -or $copied.sha256 -cne $item.sha256) { throw "STAGE=temp-readback: Original preserved; inspect $temp" }
            # No overwrite. A concurrently created destination is a finite failure.
            [IO.File]::Move($temp,$item.destination)
        }
        $verified=Get-ByteIdentity $item.destination
        if ($verified.bytes -ne $item.bytes -or $verified.sha256 -cne $item.sha256) { throw "STAGE=destination-readback: Both paths preserved: $($item.source), $($item.destination)" }
        Assert-StoppedGame
        Remove-Item -LiteralPath $item.source -ErrorAction Stop
        if (Test-Path -LiteralPath $item.source) { throw "STAGE=retirement: Legacy path still exists: $($item.source)" }
        $item.action='verified-retired'
    }
    catch { throw "STAGE=migration: $($_.Exception.Message) Original is never removed before verified destination bytes. Temporary copy (if any): $temp" }
    finally { $inputStream.Dispose() }
}
[pscustomobject]@{mode='executed';gameStopped=$true;files=$plan} | ConvertTo-Json -Depth 5
