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
        Write-Host 'Quit the game and work on a copy of one player save. See the enclosed README.'
        $InputPath = (Read-Host 'Path to the copied .sav file (you can drag it here)').Trim().Trim('"')
    }
    if (-not $InputPath) { throw 'Pass -InputPath with the path to one copied player .sav file.' }
    if (-not $Interactive -and [bool]$OutputPath -ne [bool]$Apply) {
        throw 'Preview is the default. To write a new copy, pass both -Apply and -OutputPath.'
    }
    $source = Get-Item -LiteralPath $InputPath
    if ($source -isnot [IO.FileInfo] -or $source.Extension -ne '.sav') {
        throw 'Choose one player .sav file.'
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

    if ($Interactive) {
        $action = Read-Host 'Type WRITE to create a cleaned copy, or press Enter to finish the preview'
        if ($action -ceq 'WRITE') {
            $Apply = $true
            $OutputPath = (Read-Host 'New .sav path in an existing folder outside the game or cloud directories').Trim().Trim('"')
            if (-not $OutputPath) { throw 'No output path provided.' }
        }
    }
    if ($Apply) {
        $output = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputPath)
        [SecondOverclock.SaveCleanup]::WriteNew($result, $output)
        Write-Host ('Cleaned copy written and verified: {0}' -f $output)
    } else {
        Write-Host 'Preview finished. No file written.'
    }
} catch {
    Write-Host ('Stopped: {0}' -f $_.Exception.GetBaseException().Message) -ForegroundColor Red
    exit 1
}
