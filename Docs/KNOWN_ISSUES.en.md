# Known issues, technical boundaries, and custom combinations (v0.93.16)

[Back to README](../README.en.md) · [中文](KNOWN_ISSUES.zh-CN.md)

## Confirmed bugs

| Issue | Behavior and current workaround |
| --- | --- |
| `!dor clear` debug command fails | It may fail to remove an active fusion, and application failures have been recorded after a failed clear. Do not use this command; use the Space Rig's `Maintenance` page for uninstall cleanup. |
| Handshake messages in chat | By default, you may see messages beginning with `D4:` when joining, reconnecting or recovering from a failed silent handshake. On map changes and between Deep Dive stages, the mod first tries to reconnect silently if the same network connection is still active. |
| LOK-1 lock display mismatch | Smart Trigger OS + Executioner has an actual maximum of 1 lock, while the UI may still show 3 segments. The underlying mechanism works; the display issue is deferred. |
| Projectiles missing for unmodded spectators | With a host using Cluster Charges + Salvo Module, a client without this mod loaded cannot see some charged Salvo projectiles. This is a visual issue for unmodded clients. |

## Current architectural and feature boundaries

- **Matching builds:** Host and client must use the same build for client fusion effects and the draft UI. With only the host modded, unmodded clients receive resupply during squad reward rounds.
- **Private lobbies** — Hosts can enable “I confirm everyone has the same Mod version” in ModHub’s advanced settings on the Space Rig. This option defaults to off and persists across lobbies. It skips chat discovery even on timeout. Players with missing or mismatched versions may disconnect. Turn it off before hosting a public game.
- **Promotion requirement:** An unpromoted class cannot receive a fusion; its automatic reward becomes resupply. A promoted class not owning a particular original Overclock is not itself a reason for rejection.
- **Automatic drafts versus manual loadouts:** Automatic drafts build fusion candidates from weapons with a base Overclock equipped, with resupply when candidates are insufficient. The host can manually assign a combination even without a base Overclock equipped.
- **AI suspension and protection:** Late-join catch-up in ordinary missions protects only the recipient. Squad-draft AI suspension covers objects managed by this mod; native environmental and other mods' logic may continue.
- **Reconnects and channel lifetime:** Deep Dives retain native joining restrictions: same-stage reconnects and restoration across stages are supported, not unrestricted late joining. Communication channels are rebuilt between the Space Rig and missions, and between Deep Dive stages.
- **High-load combination filter:** The default-off list of 37 combinations is AI-assisted and based on mechanisms such as multiple projectiles and persistent effects. It is precautionary filtering, not a per-combination performance benchmark.

## Custom combinations

Version 0.93.16 includes 35 custom combinations among the 604 supported pairs, including all eight previously deferred pairs. Hosts can disable these combinations in ModHub’s advanced settings. They are enabled by default. The setting affects future drafts and manual assignments and leaves active pairs intact.

## Older-save residue (fixed in 0.93.14)

Older versions could allow fusion combinations into the native Overclock reward pool: portraitless choices appeared during blank Matrix Core infusion, or fusion entries appeared in the Forge. **0.93.14** now fills qualifications on the Space Rig and completes saving and readback verification before publishing blueprints. Mission applications no longer temporarily grant qualifications or add unregistered blueprints to the native catalog.

If an older save still shows these symptoms:

1. Record the actual loaded mod version, entry name, and affected screen. Keep a copy of the current save first.
2. Update to the current release and use `ModHub → Maintenance → Clean and Disable` on the Space Rig to remove the mod's records. Do not repeatedly forge the affected entries as an experiment.
3. Send the before/after observations, logs, and a relevant save copy to the author.

If the game or ModHub will not open, use the [Windows offline save cleanup tool](../Tools/OfflineSaveCleanup/README.en.md) to preview the affected slot and create a cleaned copy.
