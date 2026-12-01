function Get-SteamRoots {
    foreach ($key in @(
        'HKCU:\Software\Valve\Steam',
        'HKLM:\SOFTWARE\Valve\Steam',
        'HKLM:\SOFTWARE\WOW6432Node\Valve\Steam'
    )) {
        $steam = Get-ItemProperty -LiteralPath $key -ErrorAction SilentlyContinue
        if ($steam.SteamPath) { $steam.SteamPath }
        if ($steam.InstallPath) { $steam.InstallPath }
    }
}

function Read-SteamVdf([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf -ErrorAction SilentlyContinue)) { return }
    try {
        $text = Get-Content -LiteralPath $Path -Raw -Encoding UTF8 -ErrorAction Stop
        $tokens = [regex]::Matches($text, '\G(?:\s+|//[^\r\n]*|(?<quoted>"(?:\\.|[^"\\])*")|(?<brace>[{}]))')
        $root = @{}
        $object = $root
        $parents = [Collections.Generic.Stack[hashtable]]::new()
        $key = $null
        $length = 0
        foreach ($token in $tokens) {
            $length += $token.Length
            if ($token.Groups['quoted'].Success) {
                $word = $token.Value.Substring(1, $token.Length - 2) -replace '\\(["\\])', '$1'
                if ($null -eq $key) {
                    if ($object.ContainsKey($word)) { throw 'Duplicate Steam metadata key.' }
                    $key = $word
                } else {
                    $object[$key] = $word
                    $key = $null
                }
            } elseif ($token.Value -eq '{' -and $null -ne $key) {
                $child = @{}
                $object[$key] = $child
                $parents.Push($object)
                $object = $child
                $key = $null
            } elseif ($token.Value -eq '}' -and $null -eq $key -and $parents.Count -gt 0) {
                $object = $parents.Pop()
            } elseif ($token.Groups['brace'].Success) {
                throw 'Invalid Steam metadata nesting.'
            }
        }
        if ($length -ne $text.Length -or $parents.Count -ne 0 -or $null -ne $key) {
            throw 'Incomplete Steam metadata.'
        }
        $root
    } catch {
        Write-Verbose ('Could not read Steam metadata at {0}: {1}' -f $Path, $_.Exception.Message)
    }
}

function Get-SteamLibraryPaths([string[]]$SteamRoots) {
    $paths = foreach ($root in $SteamRoots) {
        if ($root -notmatch '^[A-Za-z]:[\\/]') { continue }
        $root
        $metadata = Read-SteamVdf ([IO.Path]::Combine($root, 'steamapps', 'libraryfolders.vdf'))
        if (-not $metadata) { continue }
        $folders = $metadata['libraryfolders']
        if ($folders -isnot [hashtable]) { continue }
        foreach ($index in $folders.Keys) {
            if ($index -notmatch '^\d+$') { continue }
            $entry = $folders[$index]
            if ($entry -is [hashtable]) { $entry['path'] }
            elseif ($entry -is [string]) { $entry }
        }
    }
    foreach ($path in $paths) {
        if ($path -notmatch '^[A-Za-z]:[\\/]') { continue }
        try {
            $fullPath = [IO.Path]::GetFullPath($path)
            if ($fullPath.Length -gt 3) { $fullPath.TrimEnd('\') }
            else { $fullPath }
        }
        catch { Write-Verbose ('Invalid Steam library path: {0}' -f $path) }
    }
}

function Find-SteamPlayerSaves {
    param([string[]]$SteamRoots = @(Get-SteamRoots))

    $slots = foreach ($library in (Get-SteamLibraryPaths $SteamRoots | Sort-Object -Unique)) {
        $steamapps = [IO.Path]::Combine($library, 'steamapps')
        $metadata = Read-SteamVdf ([IO.Path]::Combine($steamapps, 'appmanifest_548430.acf'))
        if (-not $metadata -or $metadata['AppState'] -isnot [hashtable]) { continue }
        $app = $metadata['AppState']
        $install = $app['installdir']
        if ($app['appid'] -ne '548430' -or $install -isnot [string] -or -not $install -or
            $install.IndexOfAny([IO.Path]::GetInvalidFileNameChars()) -ge 0 -or
            $install -ne $install.Trim().TrimEnd('.')) { continue }
        $directory = [IO.Path]::Combine($steamapps, ('common\{0}\FSD\Saved\SaveGames' -f $install))
        $folder = Get-Item -LiteralPath $directory -ErrorAction SilentlyContinue
        if ($folder -isnot [IO.DirectoryInfo] -or $folder.Attributes.HasFlag([IO.FileAttributes]::ReparsePoint)) { continue }
        Get-ChildItem -LiteralPath $directory -File -Filter '*.sav' -ErrorAction SilentlyContinue |
            Where-Object {
                $_.Name -match '^[0-9]{17}_Player(?:_Slot_[A-Za-z0-9-]+)?\.sav$' -and
                -not $_.Attributes.HasFlag([IO.FileAttributes]::ReparsePoint)
            }
    }
    $slots | Sort-Object @{ Expression = 'LastWriteTimeUtc'; Descending = $true }, FullName
}
