# T4 report — path overlay + remaining specials

## Done

Path overlay is drawn in OpenBW UI (`play_draw_path_overlay`) from engine `unit_t` / the same fields exposed on `BW::Unit`. Caption/color mapping is a pure function in `overlay/play_path.h`.

| Piece | Behavior |
|-------|----------|
| Collision box | State-color rectangle from unit dimensions |
| Destination | Dotted `move_target` line, small X at the end |
| short_path | Per-segment polyline with slight brightness change; past waypoints dimmer |
| Next | Largest circle + short arrow |
| S / E | Hollow `S` at source, filled `E` at destination |
| long_path | Faint diamonds at region centers; current region brighter |
| Collision # | Next to the box |
| Ghost path | On `creation_frame` change, previous snapshot as grey dashes (`s`/`e`). Key **O** toggles compare + minimap legend (default ON) |
| Bubble | Primary selected unit: symbol + Korean caption + `막힘=n  나이=t/150`. Other selected units: symbol only |
| Data | `BW::Unit` path snapshot accessors in OpenBWData. No `UnitInterface` virtuals |

Cheap specials (existing packets):

| Key | Packet |
|-----|--------|
| Tank **E** | Siege `0x26` / Unsiege `0x25` + queued |
| Marine/Firebat **T** | Stim `0x36` |
| Burrowable **U** | Burrow `0x2C` / Unburrow `0x2D` |
| Ghost/Wraith **C** | Cloak `0x21` / Decloak `0x22` |

High Templar **T** stays Storm targeting, not Stim.

## How to see the overlay

1. Copy `PathOverlay.dll` to `C:\Users\yurok\dev\bwapi-run\bwapi-data\AI\`.
2. `ai = bwapi-data/AI/PathOverlay.dll` (see `overlay/bwapi-overlay.ini.example`).
3. Run `BWAPILauncher` with cwd `bwapi-run`, Lost Temple, Protoss.
4. Select dragoons, right-click a destination. Overlay draws on the selection. **O** toggles previous-path ghost and legend.

## Skipped spells (time-boxed; still targeting/Move)

Lockdown, Nuclear Strike, Spider Mines, Defensive Matrix, EMP, Irradiate, Yamato, Restoration, Optical Flare, Scanner Sweep, Psionic Storm, Hallucination, Archon Warp, Dark Archon Meld, Feedback, Mind Control, Maelstrom, Recall, Stasis, Disruption Web, Infest, Spawn Broodling, Ensnare, Parasite, Consume, Plague, Dark Swarm, and other card `Ability` targeting.

Also still not wired: research/upgrade packets, larva/building morph, Select Larva, addon Place, Land, Load/Unload, Gather/Repair as real orders, CancelConstruction/CancelTrain, F2–F4 bookmarks, Space last-alert.

## Verify

```
overlay/build/PathOverlayTests.exe
bwapi/build PathOverlayTests + OpenBWData + BWAPILauncher (Release, OPENBW_ENABLE_UI=1)
```
