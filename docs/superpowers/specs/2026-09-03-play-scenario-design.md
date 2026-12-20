# Play scenario + sandbox cheat

Date: 2026-09-03
Status: ready for review

Skip the melee build order. Launch Lost Temple already at a dragoon-move test: 8 o'clock main with extra pylons, gateways, and two squads of dragoons. After spawn, play is the existing UI. Optional F9 sandbox (minerals/gas/supply).

## Decisions (locked)

- Spawn only. No auto-move to 12 o'clock.
- Keep melee nexus + 4 probes. Add scenario units beside them.
- No opponent. Melee victory trigger off so a solo game does not end on frame 0.
- 24 dragoons, 3 gateways, 8 pylons (supply 73 available vs 52 used, slack 21).
- Layout is offsets from the player's start, rotated toward map center. No hardcoded Lost Temple pixels.
- Default `.\run-lost-temple.cmd` unchanged. Scenario is an opt-in flag.

## Architecture

Scenario data lives in overlay. The engine gets three small hooks.

| Piece | Role |
|---|---|
| `overlay/play_scenario.h` | Scenario id, counts, local-space layout, clock-start pick. No engine types. |
| `overlay/tests/test_play_scenario.cpp` | Supply math, no building overlap, pylons power gateways, dragoon grid clear of buildings, unknown id → empty. |
| `overlay/run-lost-temple.ps1` | `--scenario 8to12` → env `BW_PATHING_SCENARIO=8to12`, runtime ini `enemy_count=0`. |
| `BWData.cpp` load setup | If env set: `victory_condition=0`, `starting_units=2`, `prefer_start_clock=8`. |
| `bwgame.h` load | After start locations exist, swap the human slot onto the start closest to that clock hour. ~15 lines, generic. |
| `PathOverlay` | After melee start units exist, spawn layout via `Broodwar->createUnit` (`trigger_create_unit`). Pylons first; gateways and dragoons on the next `onFrame` so pylon `InitializePsiProvider` has run (otherwise gateway placement fails psi). |
| `bwgame.h` cheat | `st.cheat_sandbox`. F9 in play UI toggles it. |

`bwgame.h` does not contain pylon/gateway/dragoon coordinates.

## Data flow

```
.\run-lost-temple.cmd --scenario 8to12
  → env BW_PATHING_SCENARIO=8to12
  → copy overlay ini, set enemy_count=0
  → load: victory_condition=0 (no melee TRIG), start snapped to 8 o'clock
  → melee nexus + 4 probes at that start
  → PathOverlay::onStart: 8 pylons
  → next onFrame: 3 gateways (now powered) + 24 dragoons
  → camera already on player start; user issues move
```

Unknown or empty scenario id: no extra units, no start swap, melee victory stays on (normal launch).

## Layout

Local space: origin = start pixel (nexus center). `+y` = inward (toward map center). `+x` = right when facing inward.

Inward is the vector from start to map center, snapped to one cardinal axis (`|dx|>=|dy|` → ±X else ±Y). Right = 90° clockwise on screen (`(x,y) → (-y, x)`).

Map pixel = start + right * local_x + inward * local_y.

Building offsets are multiples of 32. Spawn order: pylons, gateways, dragoons.

### Nexus (already there)

AABB relative to start: `(-64,-48)–(63,47)` (4×3 tiles). Scenario buildings stay at `local_y >= 80`.

### Gateways (3), 4×3, centers

| id | local |
|---|---|
| GW0 | (-160, 128) |
| GW1 | (0, 128) |
| GW2 | (160, 128) |

One-tile gap from nexus and between gateways.

### Pylons (8), 2×2, centers

| id | local |
|---|---|
| P0–P4 | x = -192, -96, 0, 96, 192 at y = 240 (inward of gateways) |
| P5 | (-256, 128) west of GW0 |
| P6 | (256, 128) east of GW2 |
| P7 | (-256, 240) west-inward corner |

Psi field is `|dx|<256`, `|dy|<160` with `psi_field_mask`. Each gateway center is inside at least one of those pylons.

### Dragoons (24), 6×4 grid, 48px spacing

```
x = -120 + col * 48    col 0..5
y =  320 + row * 48    row 0..3
```

Inward of the pylon row so they sit toward the main exit (12 o'clock from a south start).

### 8 o'clock start

Clock hour `h` direction in y-down pixels: `dir = (sin(h*30°), -cos(h*30°))`. Hour 8 → about `(-0.87, 0.5)` (down-left).

Among `start_locations[0..11]` that are on-map (non-zero and inside map bounds), pick the one maximizing `dot(start - map_center, dir)`. Swap that xy with `start_locations[local_player_id]` **after** UNIT parse and **before** `create_starting_units`. `local_player_id` is the OpenBW local slot (`vars.local_player_id`). If it is unset, use the first occupied player.

On 4-player Lost Temple (starts at N/E/S/W) hour 8 selects the **west** start (9 o'clock): `dot(west, dir8) > dot(south, dir8)`. If a south-west start exists, that wins instead. 12 o'clock is the north start; the user walks there.

## Launch

```
.\run-lost-temple.cmd --scenario 8to12
```

`run-lost-temple.ps1` accepts `--scenario <id>`, sets `BW_PATHING_SCENARIO`, and does not forward that flag to `BWAPILauncher`. After copying `bwapi-overlay.ini.example` into `bwapi-run` (not git), if a scenario is set, write `enemy_count=0`.

`PathOverlay` and `BWData` read the same env. No second committed ini.

## Sandbox cheat

- **F9** toggles `st.cheat_sandbox`. Default **off**.
- HUD next to the existing F7/F8 line: `F9 CHEAT` / `F9 CHEAT ON`.
- While on, each frame set `current_minerals` and `current_gas` of occupied players to at least 10000.
- `has_available_supply_for` returns true (including the 200 cap). Supply used still increments; the HUD may show over-cap. That is intended.
- Resource cost checks stay as they are; the refill covers minerals/gas.
- Toggle does not change unit command handling. Play after spawn is the existing loop.

Not in scope: invincibility, Operation Cwal, fog, other BW cheat strings.

## Error handling

- `createUnit` / `trigger_create_unit` failure (blocked, unbuildable, overlap, unpowered): skip that unit, continue the rest. No abort.
- If start location list is empty, skip the clock swap; spawn at whatever melee assigned.
- If `Broodwar->self()` is null, skip spawn.
- Scenario apply is one-shot (`applied` flag). It does not re-spawn if units die.
- Layout tests fail the build if pylons do not cover gateways or footprints overlap in local space. They do not load a map.

## Testing

`overlay/tests/test_play_scenario.cpp` linked into `PathOverlayTests` (engine-free):

1. `8to12` emits 8 pylons + 3 gateways + 24 dragoons.
2. Supply: nexus 9 + 8×8 = 73; used 24×2+4 = 52.
3. No two building AABBs overlap (pylon 2×2, gateway 4×3, nexus AABB as above).
4. Each gateway center is in psi range of at least one pylon (same mask as the engine).
5. No dragoon point inside a building AABB.
6. Empty/unknown id → 0 entries.
7. Clock helper: four points at N/E/S/W of center, hour 8 selects **west**. A fifth SW point beats west.

No new map files. No MPQ in git.

## Out of scope

- Auto-issuing Move to 12 o'clock.
- Removing melee nexus/probes.
- A computer opponent.
- Extra scenarios beyond `8to12` (the table can grow later).
- Saving/loading a replay as the scenario.
- Changing PathOverlay's role beyond this one-shot spawn (commands stay in OpenBW UI).
