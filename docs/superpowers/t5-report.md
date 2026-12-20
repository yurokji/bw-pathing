# T5 report — integration verification

Workspace: `C:\Users\yurok\dev\bw-pathing` (current worktree). No MPQ/SCM committed.

## Evidence

### 1. PathOverlayTests

```
overlay/build/PathOverlayTests.exe     → PathOverlayTests: all passed  EXIT=0
bwapi/build/bin/PathOverlayTests.exe   → PathOverlayTests: all passed  EXIT=0
```

`cmake --build overlay/build` → `ninja: no work to do`.

### 2. Release build (`OPENBW_ENABLE_UI=1`)

`bwapi/build/CMakeCache.txt`: `CMAKE_BUILD_TYPE=Release`, `OPENBW_ENABLE_UI:BOOL=1`, generator Ninja.

First `cmake --build bwapi/build --config Release` → `ninja: no work to do`.

Forced rebuild of PathOverlay + tests + launcher (PATH=`C:\msys64\mingw64\bin`): **85/85, BUILD_EXIT=0**.

After `arr/stat_txt.tbl` → `rez/stat_txt.tbl` in `openbw/ui/ui.h`: OpenBWData + launcher **4/4, BUILD_EXIT=0**.

Artifacts (MinGW PE, `MZ`):

| File | Size |
|------|------|
| `bwapi/build/bin/PathOverlay.dll` | 457272 |
| `bwapi/build/bin/PathOverlayTests.exe` | rebuilt |
| `bwapi/build/bin/BWAPILauncher.exe` | 277582 |
| `bwapi/build/bin/libOpenBWData.dll` | links `SDL2.dll` |
| `bwapi-run/bwapi-data/AI/PathOverlay.dll` | POST_BUILD copy, same size/time |

PathOverlay exports `gameInit`, `newAIModule`.

### 3. ini example

`overlay/bwapi-overlay.ini.example` keys match AutoMenuManager (`[ai] ai=`, `[auto_menu] auto_menu/map/race/enemy_count/auto_restart`). T5 set `enemy_count = 1` (and `enemy_race = Zerg`, `game_type = MELEE`): **`enemy_count = 0` ends melee immediately** (launcher prints UserInput then exit 0, no lasting window).

### 4. Lost Temple launch

`C:\Users\yurok\dev\bwapi-run\BWAPILauncher` is a **Linux ELF** (22KB, magic `7F 45`), not runnable on Windows. Use `BWAPILauncher.exe`.

Working command (cwd `bwapi-run`):

```
set PATH=C:\msys64\mingw64\bin;%PATH%
set OPENBW_MPQ_PATH=C:\Users\yurok\dev\bwapi-run
set BWAPI_CONFIG_INI=C:\Users\yurok\dev\bwapi-run\bwapi-data\bwapi-overlay.ini
BWAPILauncher.exe
```

Copy `BWAPILauncher.exe`, `libBWAPI.dll`, `libOpenBWData.dll` from `bwapi/build/bin`. SDL2/libstdc++/libgcc/libwinpthread come from mingw64 `PATH`.

First attempt crashed:

```
terminate called after throwing an instance of 'bwgame::exception'
  what():  data_files_loader: arr/stat_txt.tbl: file not found
LAUNCHER_EXIT=3
```

MPQ listfile (`Starcraft BW.txt`) has `rez\stat_txt.tbl` and `arr\images.tbl`, not `arr\stat_txt.tbl`. Fixed load path in `openbw/ui/ui.h`.

With that fix + `enemy_count = 1`: process stayed alive **40s+**, window title `OpenBW`, hwnd present. PrintWindow capture: jungle Lost Temple, mineral field + geyser, minimap (4-player temple), path-overlay legend, empty 3×3 card, resources `K:50 G:0 Z:10`. Screenshot (not in git): `C:\Users\yurok\dev\bwapi-run\t5-openbw-print.png`.

Stdout when using the `enemy_count=0` snippet:

```
Loaded the AI Module: bwapi-data/AI/PathOverlay.dll
bwapi: BWAPI 4.2.0.0 RELEASE is now live using "PathOverlay.dll".
bwapi: Enabled Flag UserInput
```

then clean exit 0.

Did **not** hand-verify dragoon walk / overlay on a moving unit in this session (window was under the IDE; no accessibility tree for SDL).

## play-ui.md must-haves vs code

Grep against `openbw/ui/play_input.h`, `openbw/ui/ui.h`, `overlay/play_commands.*`, tests.

| Must-have | Code | Tests | In-game this session |
|-----------|------|-------|----------------------|
| Select | `play_pack_select` 0x09; `play_send_select_replace` on box/click; empty ground does not deselect | `test_play_input.cpp` | Not clicked |
| Right-click move | `handle_right_click` → 0x14; minimap rclick same; pan is middle-button (`e.button == 2`) | pack 0x14 | Not clicked |
| A/S/M/H/P | `handle_key` → Attack Target / Stop 0x1A / Move Target / Hold 0x2B / Patrol Target; `+`/`-` speed; replay `p`/`a`/`z` removed under `BW_PATHING_PLAY_UI` | Dragoon A/S/H/M/P | Not pressed |
| Groups | `handle_group` 0x13 sub 0/1/2; double-tap/Alt camera; Ctrl+C/Alt+C center | pack + handle_group | Not pressed |
| Train | `PlayCmdKind::Train` → 0x1F; Nexus E Probe, Gateway D Dragoon | `test_play_commands.cpp` / `test_play_input.cpp` | Not trained |
| Path overlay | `play_draw_path_overlay` in UI; caption table `play_path.h`; key O toggles compare+legend | `test_play_path.cpp` | **Legend visible** on live window |

Also present: B/V Place 0x0C, Rally 0x15, Siege E, Stim T, Burrow U, Cloak C, HUD, `getMouseState`/`getKeyState` filled from UI thread, `PathOverlay` only `enableFlag(UserInput)`.

## Gaps (honest)

Same as T3/T4, still true after T5:

- Gather/Repair/Load/Ability (except Stim payload 0 and Rally) enter Target then pack **Move**
- Research/Upgrade/Morph/Select Larva: no packets
- Carrier interceptor / Reaver scarab table is `Train` → 0x1F, not 0x27
- Idle Esc does not CancelConstruction/CancelTrain
- Addon / Land still `Other` on idle card
- F2–F4 bookmarks, Space last-alert, Tab minimap terrain, portrait grid, production-queue click-cancel
- Most spells still not wired (Lockdown, Storm targeting packet, Yamato, …)

Launch caveats:

- Windows must use `BWAPILauncher.exe`, not the ELF `BWAPILauncher`
- `enemy_count = 0` is not a lasting session
- `rez/stat_txt.tbl` is required for HUD unit names (T4 path was wrong)

## Files touched this task

- `openbw/ui/ui.h` — load `rez/stat_txt.tbl`
- `overlay/bwapi-overlay.ini.example` — `enemy_count = 1`
- `docs/PLAN.md` — next-session checklist + Windows run
- `docs/superpowers/t5-report.md` — this file

Runtime copies (not git): `bwapi-run/BWAPILauncher.exe`, `libBWAPI.dll`, `libOpenBWData.dll`, `bwapi-data/bwapi-overlay.ini`, `bwapi-data/AI/PathOverlay.dll`.
