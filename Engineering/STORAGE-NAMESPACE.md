# Storage namespace candidate

Source identity: `0.93.15-alpha171-storage-namespace`. The published player release remains 0.93.14 / Alpha169. Runtime migration and multiplayer behavior await game testing. No subscriber must run a maintenance script.

New text output is under `<Game>/FSD/Mods/SecondOverclock/`. The normal ring remains 16 files of at most 1MiB each; batch/coverage files remain separate. Existing logs stay unchanged. The collector includes both namespaces with distinct source labels.

New auxiliary slots are under `<Game>/FSD/Saved/SaveGames/Mods/SecondOverclock/`: `LocalPreferences`, `FirstInstallBackup_<safe-source-slot>`, `TransactionV2_<safe-source-slot>`, `Disabled_<safe-source-slot>`, `Manual_<safe-source-slot>`, and `DeepDiveRun` (all `.sav`). Preferences remain machine-global. Per-profile suffixes are unchanged. Deep Dive state still represents one uninterrupted run.

Preferences, flat manual reservations (including legacy fields), and disable markers migrate automatically using the existing serialized class, checked save, typed field readback, then checked legacy deletion. A valid new destination is read directly; coexisting small saves must match all relevant persisted fields before legacy retirement. Unreadable/conflicting destinations stop affected writes, retain files, and emit one storage-failure diagnostic per owning object. Cleanup deletes both manual aliases; a disabled profile never imports stale manual reservations.

A legacy active WAL is recovered **in place**, with existing identity, phase, bank/source restoration and native save/readback barriers. Only after successful recovery/deletion do future transactions use the new namespace. Two active journal aliases stop new writes and preserve both. The identity-less v1 journal blockers remain unchanged. Deep Dive loads prefer an existing new slot without falling back on corruption; otherwise the legacy alias is read. Both aliases are retired together so stale run state cannot resurrect.

Existing full first-install backups are special: runtime retains and reads the original legacy file when no new backup exists. It never creates a replacement merely because the dedicated directory is empty, never reserializes/deletes the original, and never claims whole-object/byte equivalence from partial field checks. New profiles create their first backup in the dedicated directory using the established verification. Both backup aliases are preserved and writes stop if they coexist; runtime cannot prove whole-backup equivalence. Internal asset/class paths, GUIDs, HS3 protocol, `!dor` commands, SourceSlot/AnonymousID/Index and load-order suffix remain unchanged.

## Optional offline maintenance

`Scripts/Migrate-SecondOverclockStorage.ps1 -GameRoot '<Game>'` previews exact legacy auxiliary filenames only. Add `-Execute` to byte-copy through a private temporary file, flush, verify length/SHA256, and retire the original only after destination verification. Different destinations fail preflight without moving any selected file; identical destinations permit idempotent legacy retirement. Player slots and historical logs are never selected. The game must be stopped; reparse paths are refused. This utility does not decode or repair SaveGame content.

Use only with Alpha171 or later installed: stop the game, preview, optionally execute, then launch the new build. Launching an older build after moving its first backup may create a fresh legacy backup. The ordinary automatic runtime path does not depend on this utility.

## 277 assessment (complete)

Shard Diffractor Automated Beam Controller + Overdrive Booster already shares requests, owner RPC, deadlines, original-state capture, WAL, bank scope, source calls and cancellation/settlement. Its bounded owner-first orchestration and authoritative beam proof (`bReloadOnButtonRelease=false`, `bReloadBoostsBeam=true`) are intentionally retained. Owner readings remain observations. No demonstrated defect justifies changing the verified order solely for uniformity. This is an assessed retained adapter, not a claim that every preparation lane is identical; Alpha171 changes no277 gameplay.
