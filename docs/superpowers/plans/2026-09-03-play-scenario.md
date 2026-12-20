# Play Scenario + Sandbox Cheat Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Launch Lost Temple with `--scenario 8to12` already at an 8 o'clock Protoss main (melee nexus + probes, 8 pylons, 3 gateways, 24 dragoons) and add an F9 sandbox cheat, without putting coordinates in `bwgame.h`.

**Architecture:** Engine-free layout and clock math live in `overlay/play_scenario.h`. `PathOverlay` applies the list with `createUnit` in two frames (pylons, then gateways + dragoons). `BWData.cpp` + a short `setup_info` hook turn off melee victory and snap the human start to hour 8. F9 sets `st.cheat_sandbox` the same way F8 sets step mode.

**Tech Stack:** OpenBW + BWAPI (MinGW), overlay `PathOverlayTests` (Ninja, no engine), play UI in `openbw/ui`.

## Global Constraints

- Spec: `docs/superpowers/specs/2026-09-03-play-scenario-design.md`
- Default `.\run-lost-temple.cmd` (no `--scenario`) must behave as today: enemy_count=1, melee victory on, no extra units.
- No MPQ or maps in git. Runtime is `C:\Users\yurok\dev\bwapi-run`.
- Do not add pylon/gateway/dragoon coordinates to `bwgame.h`.
- Do not auto-issue Move to 12 o'clock.
- Do not git commit unless the user explicitly asks (user rule). Skip every Commit step.
- Rebuild after overlay/UI/engine edits: `cmake --build bwapi/build --config Release --target PathOverlayTests OpenBWData BWAPILauncher` with `PATH` including `C:\msys64\mingw64\bin`. Close the game window before relaunch.
- Overlay unit tests: `cmake --build overlay/build` then `overlay\build\PathOverlayTests.exe`.

## File map

| File | Responsibility |
|---|---|
| Create `overlay/play_scenario.h` | Scenario id, counts, clock pick, psi helper, layout |
| Create `overlay/tests/test_play_scenario.cpp` | Engine-free tests |
| Modify `overlay/CMakeLists.txt` | Add the test `.cpp` to `PathOverlayTests` |
| Modify `overlay/tests/test_play_commands.cpp` | Call `run_play_scenario_tests()` |
| Modify `overlay/run-lost-temple.ps1` | `--scenario` → env + `enemy_count=0` |
| Modify `overlay/PathOverlay.h` / `PathOverlay.cpp` | Two-phase `createUnit` |
| Modify `openbw/bwgame.h` | `prefer_start_clock`, start swap, `cheat_sandbox`, supply skip, mineral refill |
| Modify `bwapi/bwapi/OpenBWData/BW/BWData.cpp` | Read env at load; copy F9 flag each frame |
| Modify `openbw/ui/play_input.h` | `cheat_sandbox` + `handle_cheat_toggle` |
| Modify `openbw/ui/ui.h` | F9 key, HUD text |
| Modify `overlay/README.md`, `docs/PLAN.md` | How to launch |

---

### Task 1: Scenario id, counts, clock, psi

**Files:**
- Create: `overlay/play_scenario.h`
- Create: `overlay/tests/test_play_scenario.cpp`
- Modify: `overlay/CMakeLists.txt` (add `tests/test_play_scenario.cpp` to `PathOverlayTests`)
- Modify: `overlay/tests/test_play_commands.cpp` (declare and add `run_play_scenario_tests()`)

**Interfaces:**
- Consumes: nothing
- Produces:
  - `enum { PLAY_SCENARIO_NONE = 0, PLAY_SCENARIO_8TO12 = 1 };`
  - `enum { PLAY_UT_DRAGOON = 66, PLAY_UT_NEXUS = 154, PLAY_UT_PYLON = 156, PLAY_UT_GATEWAY = 160 };`
  - `int play_scenario_id_from_name(const char* name);` — `"8to12"` → 1, else 0
  - `int play_scenario_pylons(int id);` — 8 for `8to12`, else 0
  - `int play_scenario_gateways(int id);` — 3
  - `int play_scenario_dragoons(int id);` — 24
  - `void play_scenario_clock_dir(int hour, int* dx, int* dy);` — components ×1000, hour 1..12
  - `int play_scenario_pick_start_index(const int* xs, const int* ys, int n, int map_w, int map_h, int hour);`
  - `bool play_scenario_in_psi(int pylon_x, int pylon_y, int wx, int wy);`

- [ ] **Step 1: Write the failing test file**

Create `overlay/tests/test_play_scenario.cpp`:

```cpp
#include "play_scenario.h"
#include <cstdio>

static int g_scen_fails = 0;
static void fail(const char* w) {
  std::printf("FAIL: %s\n", w);
  ++g_scen_fails;
}

int run_play_scenario_tests() {
  g_scen_fails = 0;
  if (play_scenario_id_from_name("8to12") != PLAY_SCENARIO_8TO12) fail("id 8to12");
  if (play_scenario_id_from_name("nope") != PLAY_SCENARIO_NONE) fail("id unknown");
  if (play_scenario_id_from_name(nullptr) != PLAY_SCENARIO_NONE) fail("id null");
  if (play_scenario_pylons(PLAY_SCENARIO_8TO12) != 8) fail("8 pylons");
  if (play_scenario_gateways(PLAY_SCENARIO_8TO12) != 3) fail("3 gateways");
  if (play_scenario_dragoons(PLAY_SCENARIO_8TO12) != 24) fail("24 dragoons");
  if (play_scenario_pylons(PLAY_SCENARIO_NONE) != 0) fail("none pylons");

  int dx = 0, dy = 0;
  play_scenario_clock_dir(12, &dx, &dy);
  if (dx != 0 || dy != -1000) fail("clock 12 is up");
  play_scenario_clock_dir(3, &dx, &dy);
  if (dx != 1000 || dy != 0) fail("clock 3 is right");
  play_scenario_clock_dir(6, &dx, &dy);
  if (dx != 0 || dy != 1000) fail("clock 6 is down");
  play_scenario_clock_dir(9, &dx, &dy);
  if (dx != -1000 || dy != 0) fail("clock 9 is left");
  play_scenario_clock_dir(8, &dx, &dy);
  if (dx != -866 || dy != 500) fail("clock 8 down-left");

  const int cx = 2048, cy = 2048, mw = 4096, mh = 4096;
  int xs[5] = {cx, cx + 800, cx, cx - 800};
  int ys[5] = {cy - 800, cy, cy + 800, cy};
  int n = 4;
  int i8 = play_scenario_pick_start_index(xs, ys, n, mw, mh, 8);
  if (i8 != 3) fail("hour 8 picks west among NESW");
  xs[4] = cx - 800;
  ys[4] = cy + 800;
  int i8b = play_scenario_pick_start_index(xs, ys, 5, mw, mh, 8);
  if (i8b != 4) fail("hour 8 picks SW when present");

  if (!play_scenario_in_psi(0, 0, 32, 32)) fail("psi near pylon");
  if (play_scenario_in_psi(0, 0, 400, 0)) fail("psi 400px away");
  return g_scen_fails;
}
```

In `overlay/CMakeLists.txt` `add_executable(PathOverlayTests ...)` add `tests/test_play_scenario.cpp`.

In `overlay/tests/test_play_commands.cpp` add `int run_play_scenario_tests();` next to the other declarations, and `g_fails += run_play_scenario_tests();` before the final print.

- [ ] **Step 2: Run tests — they must fail to compile**

```
cmake -S overlay -B overlay/build -G Ninja
cmake --build overlay/build
```

Expected: error, `play_scenario.h` not found.

- [ ] **Step 3: Minimal `overlay/play_scenario.h`**

```cpp
#pragma once
#include <cstring>

enum { PLAY_SCENARIO_NONE = 0, PLAY_SCENARIO_8TO12 = 1 };
enum { PLAY_UT_DRAGOON = 66, PLAY_UT_NEXUS = 154, PLAY_UT_PYLON = 156, PLAY_UT_GATEWAY = 160 };

inline int play_scenario_id_from_name(const char* name) {
  if (!name) return PLAY_SCENARIO_NONE;
  if (std::strcmp(name, "8to12") == 0) return PLAY_SCENARIO_8TO12;
  return PLAY_SCENARIO_NONE;
}

inline int play_scenario_pylons(int id) { return id == PLAY_SCENARIO_8TO12 ? 8 : 0; }
inline int play_scenario_gateways(int id) { return id == PLAY_SCENARIO_8TO12 ? 3 : 0; }
inline int play_scenario_dragoons(int id) { return id == PLAY_SCENARIO_8TO12 ? 24 : 0; }

// hour 1..12, y-down pixels, components * 1000. hour 12 = (0,-1000).
inline void play_scenario_clock_dir(int hour, int* dx, int* dy) {
  static const int kdx[13] = {0, 500, 866, 1000, 866, 500, 0, -500, -866, -1000, -866, -500, 0};
  static const int kdy[13] = {0, -866, -500, 0, 500, 866, 1000, 866, 500, 0, -500, -866, -1000};
  if (hour < 1 || hour > 12) {
    if (dx) *dx = 0;
    if (dy) *dy = 0;
    return;
  }
  if (dx) *dx = kdx[hour];
  if (dy) *dy = kdy[hour];
}

inline int play_scenario_pick_start_index(const int* xs, const int* ys, int n, int map_w, int map_h,
                                          int hour) {
  if (!xs || !ys || n <= 0) return -1;
  int dx = 0, dy = 0;
  play_scenario_clock_dir(hour, &dx, &dy);
  const int cx = map_w / 2;
  const int cy = map_h / 2;
  int best = -1;
  long long best_dot = 0;
  for (int i = 0; i < n; ++i) {
    if (xs[i] <= 0 && ys[i] <= 0) continue;
    if (xs[i] < 0 || ys[i] < 0 || xs[i] >= map_w || ys[i] >= map_h) continue;
    long long vx = (long long)xs[i] - cx;
    long long vy = (long long)ys[i] - cy;
    long long dot = vx * dx + vy * dy;
    if (best < 0 || dot > best_dot) {
      best = i;
      best_dot = dot;
    }
  }
  return best;
}

inline bool play_scenario_in_psi(int pylon_x, int pylon_y, int wx, int wy) {
  int relx = wx - pylon_x;
  int rely = wy - pylon_y;
  unsigned x = relx < 0 ? (unsigned)(-relx) : (unsigned)relx;
  unsigned y = rely < 0 ? (unsigned)(-rely) : (unsigned)rely;
  if (x >= 256) return false;
  if (y >= 160) return false;
  if (relx < 0) --x;
  if (rely < 0) --y;
  static const unsigned char mask[5][8] = {
      {1, 1, 1, 1, 1, 1, 1, 1}, {1, 1, 1, 1, 1, 1, 1, 1}, {1, 1, 1, 1, 1, 1, 1, 0},
      {1, 1, 1, 1, 1, 1, 0, 0}, {1, 1, 1, 0, 0, 0, 0, 0}};
  return mask[y / 32u][x / 32u] != 0;
}
```

- [ ] **Step 4: Run tests — they must pass**

```
cmake --build overlay/build
overlay\build\PathOverlayTests.exe
```

Expected: `PathOverlayTests: all passed`

- [ ] **Step 5: Commit** — skip (user rule).

---

### Task 2: Layout in local space

**Files:**
- Modify: `overlay/play_scenario.h`
- Modify: `overlay/tests/test_play_scenario.cpp`

**Interfaces:**
- Consumes: Task 1 helpers
- Produces:
  - `struct PlayScenarioSpawn { int unit_type; int x; int y; };`
  - `int play_scenario_inward_cardinal(int start_x, int start_y, int map_w, int map_h);` — 0=N,1=E,2=S,3=W
  - `int play_scenario_layout(int id, int start_x, int start_y, int map_w, int map_h, PlayScenarioSpawn* out, int cap);` — writes pylons, then gateways, then dragoons. `8to12` returns 35.

Local space (spec): `+y` inward, `+x` right facing inward. Map = start + right*lx + inward*ly.

Pylon centers (lx,ly): `(-192,240), (-96,240), (0,240), (96,240), (192,240), (-256,128), (256,128), (-256,240)`.

Gateway centers: `(-160,128), (0,128), (160,128)`.

Dragoons: `x = -120 + col*48` (col 0..5), `y = 320 + row*48` (row 0..3).

Nexus AABB for overlap tests: `(-64,-48)–(63,47)` in local, mapped to world.

- [ ] **Step 1: Add failing layout assertions** at the end of `run_play_scenario_tests` (before `return`):

```cpp
  PlayScenarioSpawn sp[40];
  int n = play_scenario_layout(PLAY_SCENARIO_NONE, 100, 100, 4096, 4096, sp, 40);
  if (n != 0) fail("none layout empty");
  n = play_scenario_layout(PLAY_SCENARIO_8TO12, 2048, 3000, 4096, 4096, sp, 40);
  if (n != 35) fail("8to12 n=35");
  int np = 0, ng = 0, nd = 0;
  for (int i = 0; i < n; ++i) {
    if (sp[i].unit_type == PLAY_UT_PYLON) ++np;
    else if (sp[i].unit_type == PLAY_UT_GATEWAY) ++ng;
    else if (sp[i].unit_type == PLAY_UT_DRAGOON) ++nd;
  }
  if (np != 8 || ng != 3 || nd != 24) fail("type counts");
  for (int i = 0; i < 8; ++i) {
    if (sp[i].unit_type != PLAY_UT_PYLON) fail("pylons first");
  }
  for (int i = 8; i < 11; ++i) {
    if (sp[i].unit_type != PLAY_UT_GATEWAY) fail("gateways second");
  }
  if (play_scenario_inward_cardinal(2048, 3000, 4096, 4096) != 0) fail("south start inward is north");

  auto aabb = [](int cx, int cy, int hx, int hy, int* x0, int* y0, int* x1, int* y1) {
    *x0 = cx - hx; *y0 = cy - hy; *x1 = cx + hx - 1; *y1 = cy + hy - 1;
  };
  int bx0[12], by0[12], bx1[12], by1[12];
  aabb(2048, 3000, 64, 48, &bx0[0], &by0[0], &bx1[0], &by1[0]);
  int nb = 1;
  for (int i = 0; i < n; ++i) {
    if (sp[i].unit_type == PLAY_UT_DRAGOON) continue;
    int hx = (sp[i].unit_type == PLAY_UT_PYLON) ? 32 : 64;
    int hy = (sp[i].unit_type == PLAY_UT_PYLON) ? 32 : 48;
    aabb(sp[i].x, sp[i].y, hx, hy, &bx0[nb], &by0[nb], &bx1[nb], &by1[nb]);
    ++nb;
  }
  for (int a = 0; a < nb; ++a) {
    for (int b = a + 1; b < nb; ++b) {
      int ox = bx0[a] <= bx1[b] && bx0[b] <= bx1[a];
      int oy = by0[a] <= by1[b] && by0[b] <= by1[a];
      if (ox && oy) fail("building overlap");
    }
  }
  for (int g = 8; g < 11; ++g) {
    int ok = 0;
    for (int p = 0; p < 8; ++p) {
      if (play_scenario_in_psi(sp[p].x, sp[p].y, sp[g].x, sp[g].y)) ok = 1;
    }
    if (!ok) fail("gateway unpowered");
  }
  for (int i = 11; i < n; ++i) {
    for (int b = 0; b < nb; ++b) {
      if (sp[i].x >= bx0[b] && sp[i].x <= bx1[b] && sp[i].y >= by0[b] && sp[i].y <= by1[b])
        fail("dragoon in building");
    }
  }
  int used = 24 * 2 + 4;
  int avail = 9 + 8 * 8;
  if (used != 52 || avail != 73 || avail - used != 21) fail("supply 52/73");
```

- [ ] **Step 2: Build — fail on missing `play_scenario_layout`**

```
cmake --build overlay/build
```

Expected: compile error `play_scenario_layout` not found.

- [ ] **Step 3: Implement layout** at the bottom of `overlay/play_scenario.h`:

```cpp
struct PlayScenarioSpawn {
  int unit_type;
  int x;
  int y;
};

inline int play_scenario_inward_cardinal(int start_x, int start_y, int map_w, int map_h) {
  int vx = map_w / 2 - start_x;
  int vy = map_h / 2 - start_y;
  if (vx < 0) vx = -vx;
  int ay = vy < 0 ? -vy : vy;
  if (vx >= ay) return (map_w / 2 >= start_x) ? 1 : 3;
  return (map_h / 2 >= start_y) ? 2 : 0;
}

inline int play_scenario_layout(int id, int start_x, int start_y, int map_w, int map_h,
                                PlayScenarioSpawn* out, int cap) {
  if (!out || cap <= 0 || id != PLAY_SCENARIO_8TO12) return 0;
  int card = play_scenario_inward_cardinal(start_x, start_y, map_w, map_h);
  int ix = 0, iy = 0, rx = 0, ry = 0;
  if (card == 0) { iy = -1; rx = 1; }
  else if (card == 1) { ix = 1; ry = 1; }
  else if (card == 2) { iy = 1; rx = -1; }
  else { ix = -1; ry = -1; }
  auto put = [&](int type, int lx, int ly, int* n) {
    if (*n >= cap) return;
    out[*n].unit_type = type;
    out[*n].x = start_x + rx * lx + ix * ly;
    out[*n].y = start_y + ry * lx + iy * ly;
    ++(*n);
  };
  int n = 0;
  static const int px[8] = {-192, -96, 0, 96, 192, -256, 256, -256};
  static const int py[8] = {240, 240, 240, 240, 240, 128, 128, 240};
  for (int i = 0; i < 8; ++i) put(PLAY_UT_PYLON, px[i], py[i], &n);
  static const int gx[3] = {-160, 0, 160};
  for (int i = 0; i < 3; ++i) put(PLAY_UT_GATEWAY, gx[i], 128, &n);
  for (int row = 0; row < 4; ++row) {
    for (int col = 0; col < 6; ++col) {
      put(PLAY_UT_DRAGOON, -120 + col * 48, 320 + row * 48, &n);
    }
  }
  return n;
}
```

Fix inward cardinal if tests fail: south start `(2048, 3000)` on `4096×4096` has center `(2048,2048)`, vector `(0,-952)` → north = 0. `|dx|=0 < |dy|` and `map_h/2 (2048) < start_y (3000)` so `return 0`. The snippet uses `map_h / 2 >= start_y ? 2 : 0` which yields 0. Good.

- [ ] **Step 4: Run tests — pass**

```
cmake --build overlay/build
overlay\build\PathOverlayTests.exe
```

Expected: all passed. If `building overlap` fires, print the two AABBs and widen the 1-tile gaps; do not move pylons so far that psi fails.

- [ ] **Step 5: Commit** — skip.

---

### Task 3: Launch flag

**Files:**
- Modify: `overlay/run-lost-temple.ps1`

**Interfaces:**
- Consumes: scenario name `8to12`
- Produces: env `BW_PATHING_SCENARIO=<id>` for child `BWAPILauncher.exe`; runtime ini `enemy_count=0` only when a scenario is set

- [ ] **Step 1: Parse `--scenario` in the ps1**

After `$ErrorActionPreference = "Stop"` (or just before `$env:PATH = ...`), add:

```powershell
$scenario = $null
$forward = @()
for ($i = 0; $i -lt $args.Count; $i++) {
  if ($args[$i] -eq "--scenario" -and ($i + 1) -lt $args.Count) {
    $scenario = [string]$args[$i + 1]
    $i++
    continue
  }
  $forward += $args[$i]
}
if ($scenario) {
  $env:BW_PATHING_SCENARIO = $scenario
  Write-Host "scenario $scenario"
} else {
  Remove-Item Env:BW_PATHING_SCENARIO -ErrorAction SilentlyContinue
}
```

After `Copy-Item $example $ini -Force`, if `$scenario`:

```powershell
if ($scenario) {
  $txt = Get-Content -Raw $ini
  $txt = $txt -replace "enemy_count\s*=\s*\d+", "enemy_count = 0"
  Set-Content -Path $ini -Value $txt -NoNewline
  Write-Host "ini enemy_count=0 (scenario, no opponent)"
}
```

Change the launcher line from `& (Join-Path $run "BWAPILauncher.exe") @args` to `@forward`.

- [ ] **Step 2: Sanity-check the script parses**

```
powershell -NoProfile -Command "& { $null = [System.Management.Automation.Language.Parser]::ParseFile('overlay/run-lost-temple.ps1', [ref]$null, [ref]$errs); if ($errs) { $errs | ForEach-Object { $_.ToString() }; exit 1 } else { 'parse ok' } }"
```

Expected: `parse ok`

- [ ] **Step 3: Commit** — skip.

---

### Task 4: Load-time victory off + hour-8 start

**Files:**
- Modify: `openbw/bwgame.h` `setup_info_t` (~19770), reset is not needed for setup_info
- Modify: `openbw/bwgame.h` after UNIT parse / before `create_starting_units` (~21876)
- Modify: `bwapi/bwapi/OpenBWData/BW/BWData.cpp` melee setup (~535 and the multiplayer copy ~719)

**Interfaces:**
- Consumes: env `BW_PATHING_SCENARIO`; `play_scenario_id_from_name` / clock table (copy the ×1000 table inline in `bwgame.h` — do **not** `#include` overlay from `bwgame.h`)
- Produces: `setup_info.prefer_start_clock` (int, 0=off), `setup_info.local_player` (int, -1=unset). When clock is 8, human `start_locations[local]` swapped with the start that maximizes `dot(start - map_center, dir8)`.

- [ ] **Step 1: Extend `setup_info_t`**

In `openbw/bwgame.h` struct `setup_info_t`:

```cpp
int prefer_start_clock = 0;
int local_player = -1;
```

- [ ] **Step 2: Swap starts before `create_starting_units`**

Immediately after `for (int p : active_players()) { st.players[p].initially_active = true; }` and **before** the `for (size_t i = 8; i;)` loop that calls `create_starting_units`, insert:

```cpp
if (setup_info.prefer_start_clock >= 1 && setup_info.prefer_start_clock <= 12) {
  int hour = setup_info.prefer_start_clock;
  static const int kdx[13] = {0, 500, 866, 1000, 866, 500, 0, -500, -866, -1000, -866, -500, 0};
  static const int kdy[13] = {0, -866, -500, 0, 500, 866, 1000, 866, 500, 0, -500, -866, -1000};
  int dx = kdx[hour], dy = kdy[hour];
  int cx = (int)game_st.map_width / 2;
  int cy = (int)game_st.map_height / 2;
  int best = -1;
  long long best_dot = 0;
  for (int i = 0; i < 12; ++i) {
    xy p = game_st.start_locations[i];
    if (p.x <= 0 && p.y <= 0) continue;
    if (p.x < 0 || p.y < 0 || p.x >= (int)game_st.map_width || p.y >= (int)game_st.map_height) continue;
    long long dot = ((long long)p.x - cx) * dx + ((long long)p.y - cy) * dy;
    if (best < 0 || dot > best_dot) {
      best = i;
      best_dot = dot;
    }
  }
  int human = setup_info.local_player;
  if (human < 0 || human >= 8) {
    human = -1;
    for (int i = 0; i < 8; ++i) {
      if (st.players[i].controller == player_t::controller_occupied) {
        human = i;
        break;
      }
    }
  }
  if (best >= 0 && human >= 0 && best != human) {
    xy tmp = game_st.start_locations[human];
    game_st.start_locations[human] = game_st.start_locations[best];
    game_st.start_locations[best] = tmp;
  }
}
```

Keep this table identical to `play_scenario_clock_dir`.

- [ ] **Step 3: Read env in `BWData.cpp`**

`#include` is not required. In **both** melee setup blocks (`if (vars.game_type_melee) { load_funcs.setup_info.victory_condition = 1; ...}` around lines 535 and 719):

After setting the three melee fields, add:

```cpp
{
  std::string sc = env("BW_PATHING_SCENARIO", "");
  if (sc == "8to12") {
    load_funcs.setup_info.victory_condition = 0;
    load_funcs.setup_info.prefer_start_clock = 8;
  }
}
```

Inside the `while (!sync_funcs.sync_st.game_started)` loop, when `vars.local_player_id != -1`:

```cpp
load_funcs.setup_info.local_player = vars.local_player_id;
```

Do this in the single-player `create_single_player_game` path (the one `run-lost-temple` uses). Mirror it in the multiplayer melee block so the fields stay consistent.

- [ ] **Step 4: Compile engine**

```
$env:PATH = "C:\msys64\mingw64\bin;" + $env:PATH
cmake --build bwapi/build --config Release --target OpenBWData
```

Expected: success.

- [ ] **Step 5: Commit** — skip.

---

### Task 5: Two-phase spawn in PathOverlay

**Files:**
- Modify: `overlay/PathOverlay.h`
- Modify: `overlay/PathOverlay.cpp`
- Modify: `overlay/CMakeLists.txt` (PathOverlay already includes `overlay/` so `play_scenario.h` resolves)

**Interfaces:**
- Consumes: `play_scenario_id_from_name`, `play_scenario_layout`, `PlayScenarioSpawn`, `PLAY_UT_PYLON`
- Produces: on match start, pylons then (next `onFrame`) gateways + dragoons via `Broodwar->createUnit`. Failures skipped. One-shot.

- [ ] **Step 1: Extend the module**

`overlay/PathOverlay.h`:

```cpp
#pragma once
#include <BWAPI.h>
#include "play_scenario.h"

class PathOverlay : public BWAPI::AIModule
{
public:
  virtual void onStart();
  virtual void onEnd(bool isWinner);
  virtual void onFrame();

private:
  int scenario_phase_ = 0; // 0 idle, 1 wait-psi, 2 done
  PlayScenarioSpawn spawns_[40] {};
  int spawn_n_ = 0;
  int spawn_pylon_n_ = 0;
  void spawn_range(int from, int to);
};
```

`overlay/PathOverlay.cpp` full file:

```cpp
#include "PathOverlay.h"
#include <cstdlib>

void PathOverlay::spawn_range(int from, int to) {
  BWAPI::Player me = BWAPI::Broodwar->self();
  if (!me) return;
  for (int i = from; i < to; ++i) {
    BWAPI::UnitType t(spawns_[i].unit_type);
    BWAPI::Position p(spawns_[i].x, spawns_[i].y);
    BWAPI::Unit u = BWAPI::Broodwar->createUnit(me, t, p);
    (void)u;
  }
}

void PathOverlay::onStart()
{
  BWAPI::Broodwar->enableFlag(BWAPI::Flag::UserInput);
  scenario_phase_ = 0;
  spawn_n_ = 0;
  spawn_pylon_n_ = 0;
  const char* name = std::getenv("BW_PATHING_SCENARIO");
  int id = play_scenario_id_from_name(name);
  if (id == PLAY_SCENARIO_NONE) return;
  BWAPI::Player me = BWAPI::Broodwar->self();
  if (!me) return;
  BWAPI::Position origin(me->getStartLocation());
  for (auto u : me->getUnits()) {
    if (u && u->getType() == BWAPI::UnitTypes::Protoss_Nexus) {
      origin = u->getPosition();
      break;
    }
  }
  int mw = BWAPI::Broodwar->mapWidth() * 32;
  int mh = BWAPI::Broodwar->mapHeight() * 32;
  spawn_n_ = play_scenario_layout(id, origin.x, origin.y, mw, mh, spawns_, 40);
  spawn_pylon_n_ = 0;
  while (spawn_pylon_n_ < spawn_n_ && spawns_[spawn_pylon_n_].unit_type == PLAY_UT_PYLON) {
    ++spawn_pylon_n_;
  }
  spawn_range(0, spawn_pylon_n_);
  scenario_phase_ = 1;
}

void PathOverlay::onEnd(bool)
{
  scenario_phase_ = 0;
}

void PathOverlay::onFrame()
{
  if (scenario_phase_ != 1) return;
  spawn_range(spawn_pylon_n_, spawn_n_);
  scenario_phase_ = 2;
}
```

`getStartLocation()` is a `TilePosition`; `Position(TilePosition)` is top-left of the tile (`*32`). Prefer the nexus `getPosition()` (center) as the spec origin.

- [ ] **Step 2: Build PathOverlay + tests**

```
cmake --build overlay/build
overlay\build\PathOverlayTests.exe
$env:PATH = "C:\msys64\mingw64\bin;" + $env:PATH
cmake --build bwapi/build --config Release --target PathOverlay OpenBWData BWAPILauncher
```

Expected: tests pass; DLL builds. `PathOverlay` is produced by the bwapi build (`PathOverlay` target in overlay via BWAPILIB).

- [ ] **Step 3: Commit** — skip.

---

### Task 6: F9 sandbox cheat

**Files:**
- Modify: `openbw/ui/play_input.h` (`PlayAction`, `PlayInput`)
- Modify: `overlay/tests/test_play_input.cpp`
- Modify: `openbw/ui/ui.h` (F9 scancode 66, HUD)
- Modify: `openbw/bwgame.h` (`state::cheat_sandbox`, reset, `has_available_supply_for`, `process_frame`)
- Modify: `bwapi/bwapi/OpenBWData/BW/BWData.cpp` (`ui_wrapper` atomic + copy each frame)

**Interfaces:**
- Consumes: F8 atomic pattern in `ui_wrapper`
- Produces: `PlayInput::cheat_sandbox` (bool, default false), `PlayInput::handle_cheat_toggle()`, `st.cheat_sandbox`, HUD `F9 CHEAT` / `F9 CHEAT ON`

- [ ] **Step 1: Failing overlay test**

In `PlayAction` add `CheatToggle` after `StepPrev`.

In `PlayInput` add `bool cheat_sandbox = false;` next to `step_mode`.

Add:

```cpp
  PlayAction handle_cheat_toggle() {
    cheat_sandbox = !cheat_sandbox;
    return PlayAction::CheatToggle;
  }
```

In `run_play_input_tests` add:

```cpp
  {
    PlayInput p;
    expect_eq(p.cheat_sandbox ? 1 : 0, 0, "cheat default off");
    p.handle_cheat_toggle();
    expect_eq(p.cheat_sandbox ? 1 : 0, 1, "cheat toggle on");
    p.handle_cheat_toggle();
    expect_eq(p.cheat_sandbox ? 1 : 0, 0, "cheat toggle off");
  }
```

- [ ] **Step 2: Run overlay tests**

```
cmake --build overlay/build
overlay\build\PathOverlayTests.exe
```

Expected: pass after Step 1 implementation (the test is the API). If `CheatToggle` is missing, compile fails first — add the enum value.

- [ ] **Step 3: Engine flag + supply skip + refill**

`state` next to `cheat_operation_cwal`:

```cpp
bool cheat_sandbox;
```

In the state reset (~20021):

```cpp
st.cheat_sandbox = false;
```

First line of `has_available_supply_for`:

```cpp
if (st.cheat_sandbox) return true;
```

First lines of `process_frame`:

```cpp
if (st.cheat_sandbox) {
  for (int i = 0; i < 12; ++i) {
    if (st.players[i].controller != player_t::controller_occupied) continue;
    if (st.current_minerals[i] < 10000) st.current_minerals[i] = 10000;
    if (st.current_gas[i] < 10000) st.current_gas[i] = 10000;
  }
}
```

- [ ] **Step 4: UI F9 + HUD + atomic**

`ui.h` key_down next to F7 (`e.scancode == 64`):

```cpp
} else if (e.scancode == 66) {
  play.handle_cheat_toggle();
```

SDL scancode F9 = 66 (F7=64, F8=65).

HUD idle line (~2747) become one string that includes F9:

```cpp
play_draw_utf8(data, pitch, 8, 4,
  play_show_all_regions
    ? (play.cheat_sandbox ? "F8 STEP  F7 REGION ON  F9 CHEAT ON" : "F8 STEP  F7 REGION ON  F9 CHEAT")
    : (play.cheat_sandbox ? "F8 STEP  F7 REGION  F9 CHEAT ON" : "F8 STEP  F7 REGION  F9 CHEAT"),
  PLAY_PATH_COLOR_OTHER);
```

When the step bar is visible (~2743), if `play.cheat_sandbox` also draw `F9 CHEAT ON` on the line under `F7 REGION ON` (or append to that string).

`BWData.cpp` `ui_wrapper`: add `std::atomic<int> cheat_sandbox_{0};`, in the UI loop `cheat_sandbox_.store(ui.play.cheat_sandbox ? 1 : 0);`, getter `bool cheat_sandbox() const { return cheat_sandbox_.load() != 0; }`.

In `openbwapi_impl::next_frame` live/step path after `get_lock()`, before `game_setup_helper.next_frame()` / `step_forward_one`:

```cpp
impl->funcs.st.cheat_sandbox = ui->cheat_sandbox();
```

There are two `next_frame` methods (helper and impl). Put the assignment in the impl method that already copies `step_mode_` (~964), both stepping and non-stepping branches, so paused-step still refills if cheat is on.

- [ ] **Step 5: Build**

```
cmake --build overlay/build
overlay\build\PathOverlayTests.exe
$env:PATH = "C:\msys64\mingw64\bin;" + $env:PATH
cmake --build bwapi/build --config Release --target PathOverlayTests OpenBWData BWAPILauncher
```

Expected: overlay tests pass; Release build succeeds.

- [ ] **Step 6: Commit** — skip.

---

### Task 7: Docs and live check

**Files:**
- Modify: `overlay/README.md`
- Modify: `docs/PLAN.md` (next-session / how to run)

**Interfaces:** none

- [ ] **Step 1: Document launch**

In `overlay/README.md` after the existing `.\run-lost-temple.cmd` paragraph, add:

```
시나리오 (빌드오더 생략):

.\run-lost-temple.cmd --scenario 8to12

8시에 가까운 스타트(로스트템플 4스타트면 서쪽)에 넥서스·프로브 + 파일런 8·게이트 3·드라군 24. 상대 없음. 이동은 직접 우클릭. F9 = 미네랄/가스/서플라이 무제한 토글 (기본 꺼짐).
```

Same one-liner in `docs/PLAN.md` run instructions.

- [ ] **Step 2: Launch**

Close any existing game window. From repo root:

```
.\run-lost-temple.cmd --scenario 8to12
```

Check:

1. Game does not end on frame 0.
2. Camera/base is the west (or SW) start, not a random one.
3. Nexus + 4 probes still there.
4. 8 pylons, 3 powered gateways, 24 dragoons toward the exit.
5. No extra units when launching **without** `--scenario`.
6. F9 HUD flips to `CHEAT ON`; training a dragoon with full production does not fail on minerals/supply.

If a gateway is missing, it was skipped (unpowered or blocked). Fix by waiting one extra frame (`scenario_phase_ == 1` already waits one `onFrame`) or spawning pylons in `onStart` and gateways when `Broodwar->getFrameCount() >= 1`. Do not abort the scenario.

- [ ] **Step 3: Commit** — skip.

---

## Spec coverage

| Spec item | Task |
|---|---|
| overlay table, no coords in `bwgame.h` | 1–2 |
| 8 pylons, 3 gateways, 24 dragoons, pylons first | 2, 5 |
| local-space layout, cardinal inward | 2 |
| psi coverage / overlap tests | 2 |
| `--scenario 8to12`, env, enemy_count=0 | 3 |
| victory_condition=0, starting_units stay melee | 4 |
| hour-8 start swap, west on NESW | 1 tests, 4 engine |
| two-phase spawn | 5 |
| skip failed `createUnit` | 5 |
| one-shot | 5 `scenario_phase_` |
| F9, default off, minerals ≥10000, supply skip | 6 |
| default launch unchanged | 3 (env cleared), 5 (id none) |
| no auto-move, no map files | all |
| README | 7 |

## Type names (lock)

`PLAY_SCENARIO_8TO12`, `PLAY_UT_PYLON` / `PLAY_UT_GATEWAY` / `PLAY_UT_DRAGOON`, `PlayScenarioSpawn`, `play_scenario_layout`, `play_scenario_id_from_name`, `st.cheat_sandbox`, `PlayInput::cheat_sandbox`, `handle_cheat_toggle`, env `BW_PATHING_SCENARIO`.
