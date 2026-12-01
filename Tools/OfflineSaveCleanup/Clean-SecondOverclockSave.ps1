#requires -Version 5.1
[CmdletBinding()]
param(
    [string]$InputPath,
    [switch]$Apply,
    [string]$OutputPath,
    [switch]$Interactive
)

$ErrorActionPreference = 'Stop'
try {
    if ($Interactive) {
        if ($InputPath -or $OutputPath -or $Apply) { throw 'Use either -Interactive or explicit arguments.' }
        Write-Host 'Second Overclock offline save cleanup'
        Write-Host 'Quit the game before continuing. The tool will read one save and can create a new cleaned copy.'
        . (Join-Path $PSScriptRoot 'Find-SteamPlayerSaves.ps1')
        $saves = @(Find-SteamPlayerSaves)
        if ($saves.Count -gt 0) {
            Write-Host 'Steam player saves, newest modified first:'
            for ($i = 0; $i -lt $saves.Count; $i++) {
                Write-Host ('[{0}] {1:yyyy-MM-dd HH:mm:ss zzz}  {2}' -f ($i + 1), $saves[$i].LastWriteTime, $saves[$i].FullName)
            }
            $choice = (Read-Host 'Press Enter to preview [1], select a number, or enter a .sav path').Trim().Trim('"')
            if (-not $choice) { $choice = '1' }
            if ($choice -match '^\d+$') {
                $number = 0
                if (-not [int]::TryParse($choice, [ref]$number) -or $number -lt 1 -or $number -gt $saves.Count) {
                    throw 'Choose a listed slot number or enter a .sav path.'
                }
                $InputPath = $saves[$number - 1].FullName
            } else {
                $InputPath = $choice
            }
        } else {
            Write-Host 'No Steam player saves found.'
            $InputPath = (Read-Host 'Enter or drag in a player .sav path').Trim().Trim('"')
        }
    }
    if (-not $InputPath) { throw 'Pass -InputPath with the path to one copied player .sav file.' }
    if (-not $Interactive -and [bool]$OutputPath -ne [bool]$Apply) {
        throw 'Preview is the default. To write a new copy, pass both -Apply and -OutputPath.'
    }
    $source = Get-Item -LiteralPath $InputPath
    if ($source -isnot [IO.FileInfo] -or $source.Extension -ne '.sav') {
        throw 'Choose one player .sav file.'
    }
    if ($Interactive) {
        Write-Host ('Previewing {0:yyyy-MM-dd HH:mm:ss zzz}  {1}' -f $source.LastWriteTime, $source.FullName)
    }

    if (-not ('SecondOverclock.SaveCleanup' -as [type])) {
        Add-Type -Path (Join-Path $PSScriptRoot 'SaveCleanup.cs')
    }
    $result = [SecondOverclock.SaveCleanup]::Preview($source.FullName, (Join-Path $PSScriptRoot 'identities.txt'))
    Write-Host ('DRG GVAS v2 / FSD save v2 / engine changelist {0}' -f $result.Changelist)
    if ($result.Total -eq 0) {
        Write-Host 'No supported Second Overclock references found. No file written.'
        exit 0
    }
    foreach ($entry in $result.Removed.GetEnumerator()) {
        Write-Host ('  {0}: {1}' -f $entry.Key, $entry.Value)
    }
    Write-Host ('Total references to remove or clear: {0}' -f $result.Total)

    $createRecoveryFolder = $false
    if ($Interactive) {
        $defaultOutput = $null
        if ($env:LOCALAPPDATA -match '^[A-Za-z]:[\\/]') {
            $filename = '{0}.second-overclock-cleaned-{1:yyyyMMdd-HHmmss-fff}.sav' -f $source.BaseName, (Get-Date)
            $defaultOutput = Join-Path $env:LOCALAPPDATA ('SecondOverclock-Recovery\' + $filename)
            Write-Host ('Default output: {0}' -f $defaultOutput)
        }
        $action = (Read-Host 'Type WRITE for the default copy, WRITE AS for a custom path, or press Enter to finish').Trim()
        if ($action -ceq 'WRITE') {
            if (-not $defaultOutput) { throw 'Default recovery folder unavailable. Use WRITE AS to choose a path.' }
            $Apply = $true
            $OutputPath = $defaultOutput
            $createRecoveryFolder = $true
        } elseif ($action -ceq 'WRITE AS') {
            $Apply = $true
            $OutputPath = (Read-Host 'New .sav path in an existing folder outside the game or cloud directories').Trim().Trim('"')
            if (-not $OutputPath) { throw 'No output path provided.' }
        }
    }
    if ($Apply) {
        $output = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputPath)
        [SecondOverclock.SaveCleanup]::WriteNew($result, $output, $createRecoveryFolder)
        Write-Host ('Cleaned copy written and verified: {0}' -f $output)
    } else {
        Write-Host 'Preview finished. No file written.'
    }
} catch {
    Write-Host ('Stopped: {0}' -f $_.Exception.GetBaseException().Message) -ForegroundColor Red
    exit 1
}
