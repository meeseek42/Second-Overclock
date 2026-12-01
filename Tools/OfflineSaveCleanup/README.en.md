# Second Overclock offline save cleanup

[中文](README.md)

Use this tool to create a cleaned copy of a player save if the game or ModHub is unavailable. Extract the entire tool folder first. It runs locally using Windows PowerShell 5.1 and works without launching the game, installing Node.js or Unreal Engine, or uploading a save.

## Steps

1. Exit the game and double-click `Clean-SecondOverclockSave.cmd`. It uses Steam installation metadata to list player slots by last modified time, with paths and timestamps. Discovery checks only top-level player slots in the game save folder and skips backups, mod records, and Steam cloud directories.
2. Press Enter to preview the most recently modified slot, choose a slot number, or enter or drag in a specific `.sav`. You can supply a path if discovery finds no saves. Check the path and slot shown in the preview.
3. Type `WRITE` to save a dated copy under `%LOCALAPPDATA%\SecondOverclock-Recovery` or `WRITE AS` to pick a new `.sav` path. Press Enter to finish the preview. Once you see `Cleaned copy written and verified`, the window shows where to find the new file.
4. To use the cleaned copy, back up your save directory and disable or uninstall **Second Overclock** in your subscription or loader so it cannot register the fusion entries again. With the game closed and cloud sync paused, manually place the cleaned copy in the same slot under the original filename. Keep the original and first-install backup. If the game still fails to open, restore a recent known-good backup of that slot.

You can also preview or write a new copy from PowerShell.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Clean-SecondOverclockSave.ps1 -InputPath "C:\DRG-Recovery\slot-copy.sav"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Clean-SecondOverclockSave.ps1 -InputPath "C:\DRG-Recovery\slot-copy.sav" -Apply -OutputPath "C:\DRG-Recovery\slot-cleaned.sav"
```

## Coverage

- Supports the verified Windows player save format (UE 4.27.2, GVAS v2, FSD v2, save header changelist `148500`, `150580` or `158958`). The catalog covers 453 released fusions and retired fusion 300.
- Removes listed GUIDs from purchased upgrades and owned and forged schematics, clears a matching pending reward, and cleans matching equipped references in player, character, and randomized loadouts. Untargeted save data is copied byte for byte. Spending stays spent, and cleared slots are left empty.
- Writes only the new copy. Keep mod journals, first-install backups, settings, and cloud records. The tool stops at unsupported or damaged formats, known GUID conflicts, or recognized Mod GUIDs outside fields it can safely edit.
- When a base-game asset and a mod share the exact same GUID, the save alone cannot distinguish them. The tool refuses known overlaps in its catalog. Other mods and newer game versions may introduce undiscovered overlaps. If you suspect one, restore a recent known-good backup of that slot. “No supported Second Overclock references found” applies to the identities and format covered by the tool.

## Catalog maintenance

Run `node Scripts/Build-DOROfflineCleanupIds.mjs --check` to check the catalog against the registration readback, admission, and legacy identities. The 908 GUIDs had zero overlap with the 160 maintained vanilla weapon Overclock GUIDs and zero exact serialized matches across 105,847 extracted package members from base game PAK SHA-256 `3e550c7b48906cc8aaf111b814af5747b128d04daac051644de903c82bce2679`. A known native GUID hit served as the positive control. This check covers that asset input. Add independently verified overlaps as `protected`.

Before enabling a new game version, check every effective vanilla asset archive for exact GUID overlaps and verify the tagged layout, cleanup result, and preservation of unrelated bytes on copies of that version's saved slots. Record any overlaps as protected in the catalog generator before adding the new changelist in `SaveCleanup.cs`.
