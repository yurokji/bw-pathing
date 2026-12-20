# T3 report — build / train / control groups

## Done

Mode machine and packets live in `openbw/ui/play_input.h`; OpenBW UI wiring is in `openbw/ui/ui.h`. Tables stay in `overlay/play_commands.*`.

| Goal | Behavior |
|------|----------|
| B / V | Worker `BuildBasic`/`BuildAdvanced` → `PlayMode::BuildMenu`. Card + hotkeys use `play_build_button(s)_for_hotkey`. Probe **P** in the menu is Pylon, not Patrol. Drone has no V menu. |
| Place | Building key/card → `PlayMode::Place`. Ghost rectangle on cursor (tile-centered, engine `placement_size`). Map left-click → `MakeBuilding` **0x0C** (order 30 terran / 31 protoss / 25 zerg). Stays in Place for repeat clicks. Esc → BuildMenu; Esc again or right-click → Idle. |
| Train | Idle card/hotkey `PlayCmdKind::Train` → **0x1F**. Nexus **E** Probe, Gateway **D** Dragoon, Barracks **M** Marine. |
| Rally | Factory / Hatch / Gateway **R** → Target; click packs **0x15** `RallyPointTile` (40) or `RallyPointUnit` (39). |
| Groups | **0x13**: Ctrl+1–0 assign sub=0, 1–0 recall sub=1, Shift+1–0 add sub=2. Key `1` → `group_n` 0, key `0` → 9. Double-tap (≤400ms) or Alt+digit centers camera. Ctrl+C / Alt+C center on current selection. Visual selection updates on non-empty recall. |

## Verify

```
overlay/build/PathOverlayTests.exe          → PathOverlayTests: all passed
bwapi/build/bin/PathOverlayTests.exe        → PathOverlayTests: all passed
PATH=C:\msys64\mingw64\bin;C:\msys64\usr\bin
cmake --build bwapi/build                   → OpenBWData, libBWAPI, BWAPILauncher (Release, OPENBW_ENABLE_UI=1)
```

No `BWAPI::UnitInterface` virtuals added. No mpq/scm committed.

## Remaining vs play-ui.md (not T3)

- Addon / Nydus exit / Land still `Other` on the idle card; not Place/0x0C PlaceAddon.
- Drone basic menu has 11 buildings; 3×3 card shows the first 9 (H/E/C/S/V/D/I/Q/N). U/F still work as keys.
- Larva morph, building morph, research/upgrade, Select Larva: no packets yet.
- Carrier interceptor / Reaver scarab are `Train` in the table so they would send 0x1F, not 0x27.
- Gather/Repair/Load/Ability enter Target but still pack Move (except Rally).
- Idle Esc does not CancelConstruction/CancelTrain (0x18/0x20).
- F2–F4 camera bookmarks, Space last-alert, Tab minimap terrain, production-queue click-cancel, portrait grid: not built.
- T4 specials: Siege E, Stim T, Burrow U, Cloak C, spells, path overlay.
