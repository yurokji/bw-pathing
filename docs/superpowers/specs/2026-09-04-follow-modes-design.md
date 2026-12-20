# Path-follow modes (selectable sets)

Date: 2026-09-04
Status: **superseded** by [2026-12-20-flow-follow-design.md](2026-12-20-flow-follow-design.md)

> 이 문서는 지나간 설계다. 모드는 이제 Original과 Flow 둘뿐이고, 여기 적힌 9개 모드와 `overlay/follow/follow_*.h` 구현, `FollowPerfTests`는 저장소에서 지웠다. 기록으로만 남긴다.

Compare path-**follow** algorithms on the same Lost Temple dragoon scenario. Search (region A* + contour A*) stays original. Only the body that chases `short_path` / handles local crowding is swappable. Original Brood War FollowPath remains the default and the YouTube baseline.

## Locked decisions

- Layer: **follow + local collision reaction only**. Do not replace `pathfinder_find_long_path` / `pathfinder_find_short_path`.
- Ranking dumb → smart is the menu order (ids 0..8).
- UI: **C** — global default + per-selection override. Unassigned units use the global default (initially Original).
- Same math lives in **one** header. No second waypoint cursor, no second VO half-plane, no second copy of FollowPath.
- Correctness tests and performance tests are **separate binaries**. PathOverlayTests never times loops.

## Modes (id = menu order)

| Id | Name | File (owner) | Behavior |
|---|---|---|---|
| 0 | Straight | `overlay/follow/follow_straight.h` | Ignore polyline. Walk toward `move_target`. No wait/slide FSM. |
| 1 | Waypoint | `overlay/follow/follow_waypoint.h` | Chase next `short_path` vertex via shared cursor. No wait/slide FSM. |
| 2 | Original | `overlay/follow/follow_original.h` | Delegate to existing `UM_FollowPath` / `UM_FixCollision`. **Do not reimplement.** |
| 3 | OriginalSkip | same original file + `follow_common` skip | Original, but cursor skips vertices closer than arrival radius. |
| 4 | Carrot | `overlay/follow/follow_carrot.h` | Pure pursuit / carrot on the polyline (lookahead along shared cursor). Collision FSM = original. |
| 5 | OriginalBlockMovers | original file | Original follow; when choosing the next step, walking allies count as blockers (local only, no new A*). |
| 6 | Separate | `overlay/follow/follow_separate.h` | Seek along polyline + Reynolds separation from neighbors. |
| 7 | RVO | `overlay/follow/follow_rvo.h` | Reciprocal velocity obstacle using **shared** `follow_vo.h`. |
| 8 | ORCA | `overlay/follow/follow_orca.h` | ORCA linear-program step using **shared** `follow_vo.h`. |

Default unit mode = 2 (Original). Default global = 2.

## Shared contract (single source)

All steppers use these types. Engine-free. No `unit_t*`.

```cpp
enum FollowMode {
  FollowStraight = 0,
  FollowWaypoint = 1,
  FollowOriginal = 2,
  FollowOriginalSkip = 3,
  FollowCarrot = 4,
  FollowOriginalBlockMovers = 5,
  FollowSeparate = 6,
  FollowRvo = 7,
  FollowOrca = 8
};

struct FollowVec { int x; int y; };

struct FollowNeighbor {
  FollowVec pos;
  FollowVec vel;      // pixels / frame, integer
  int radius;         // collision radius px
  int moving;         // 1 if walking
};

struct FollowInput {
  FollowMode mode;
  FollowVec pos;
  FollowVec vel;
  FollowVec move_target;
  int radius;
  int speed;          // desired px/frame (integer; dragoon ~5)
  const FollowVec* waypoints; // short_path remaining, may be null
  int waypoint_n;
  int waypoint_i;     // current index
  const FollowNeighbor* neighbors;
  int neighbor_n;
  int collision_counter;
};

enum FollowAct {
  FollowActStep = 0,      // apply desired_vel / desired_pos
  FollowActOriginal = 1,  // engine must run UM_FollowPath this frame
  FollowActWait = 2,
  FollowActStop = 3
};

struct FollowOutput {
  FollowAct act;
  FollowVec desired_vel;
  FollowVec desired_pos;  // next waypoint or carrot point (debug)
  int waypoint_i;         // possibly advanced
};
```

Dispatch:

```cpp
FollowOutput follow_step(const FollowInput& in);
```

Implemented in `overlay/follow/follow_dispatch.h` as a switch. Algorithm files only export `follow_step_<name>(const FollowInput&)`. Dispatch is the only switch. Algorithm workers do not add a second switch.

### Shared helpers (nobody reimplements)

| Helper | File | Who may edit after T0 |
|---|---|---|
| `follow_cursor_next`, skip-near, arrival test | `follow_common.h` | T0 only, unless a bugfix task |
| AABB / radius overlap | `follow_common.h` | T0 |
| Neighbor list packing (engine adapter) | `follow_bind.h` | engine-hook task |
| VO cone, half-plane, closest-feasible velocity | `follow_vo.h` | T0; RVO/ORCA **call** it, do not copy |
| Mode names / colors for HUD | `follow_mode.h` | T0 |

RVO and ORCA **must** call `follow_vo.h`. If a helper is missing, add it to `follow_vo.h` (one place), do not paste a private VO.

Original FollowPath **must** return `FollowActOriginal` so `bwgame.h` runs the existing state machine. Modes 3 and 5 may adjust `waypoint_i` or neighbor flags then still return `FollowActOriginal` or a documented local tweak — they still must not paste UM_FixCollision.

## File ownership (anti-tangle)

| Path | Owner task | Others |
|---|---|---|
| `docs/superpowers/specs/2026-09-04-follow-modes-design.md` | coordinator (this file) | read-only |
| `overlay/follow/follow_mode.h` | T0 scaffold | read-only after |
| `overlay/follow/follow_types.h` | T0 | read-only after |
| `overlay/follow/follow_common.h` | T0 | read-only after |
| `overlay/follow/follow_vo.h` | T0 | RVO/ORCA include only |
| `overlay/follow/follow_dispatch.h` | T0 creates switch; each algo task adds **one** case line if stub missing | no second dispatch |
| `overlay/follow/follow_straight.h` | straight task | only this file |
| `overlay/follow/follow_waypoint.h` | waypoint task | only this file |
| `overlay/follow/follow_original.h` | original task | skip + block-movers live here |
| `overlay/follow/follow_carrot.h` | carrot task | only this file |
| `overlay/follow/follow_separate.h` | separate task | only this file |
| `overlay/follow/follow_rvo.h` | rvo task | only this file |
| `overlay/follow/follow_orca.h` | orca task | only this file |
| `overlay/follow/follow_bind.h` | engine-hook task | maps `unit_t` → FollowInput |
| `overlay/tests/test_follow.cpp` | T0 + each algo appends **its** tests at the bottom | do not rewrite others' tests |
| `overlay/tests/test_follow_perf.cpp` | perf task | not linked into PathOverlayTests |
| `overlay/CMakeLists.txt` | T0 adds FollowPerfTests target (optional exe) | later tasks append sources if needed |
| `openbw/bwgame.h` | engine-hook task only | `follow_mode` on unit or side table |
| `openbw/ui/play_input.h` + `ui.h` | ui task | global default + selection override |

If two tasks would edit the same function, stop and use T0's file.

## Engine hook (small)

On `unit_t` (or a side array keyed by unit index, if adding a field to `unit_t` is too invasive): `FollowMode follow_mode`. Copy with `copy_state` if it lives on the unit.

In `execute_movement`, when the unit would enter/run `UM_FollowPath`:

1. Build `FollowInput` via `follow_bind`.
2. `out = follow_step(in)`.
3. If `FollowActOriginal` → existing FollowPath/FixCollision unchanged.
4. If `FollowActStep` → apply `desired_vel` through existing flingy update (do not invent a second integrator). Terrain collision still uses existing `check_unit_movement_terrain_collision`.
5. If `FollowActWait` / `Stop` → existing wait/stop helpers.

Do not duplicate `update_unit_movement_values`.

## UI C

- **Global default** `play.follow_default` (HUD, keys `[` / `]` or a small mode cycle next to F7/F8/F9 — pick keys that do not collide; **F6 cycle global**).
- **Selection override:** with units selected, **Shift+F6** (or HUD click) sets those units' `follow_mode` to the current global (or a picker). Display per-unit badge on the path overlay using `follow_mode_color(mode)`.
- Units never assigned keep `FollowOriginal` until the global is applied to them explicitly, **or** they inherit global each order. Locked rule: **inherit global at order issue time** (right-click / attack-move). After that the unit keeps that mode until the player overrides. Changing global does not rewrite units already walking unless they are selected and the player applies.

HUD: `F6 FOLLOW orig` and if selection mixed `F6 FOLLOW mixed`.

## Tests

### Correctness — `PathOverlayTests` via `test_follow.cpp`

Engine-free. No clocks.

- Dispatch: unknown mode → Original act.
- Straight: desired_vel points at `move_target`.
- Waypoint: advances index when within arrival (8px).
- Cursor skip: OriginalSkip jumps a vertex 4px away.
- Carrot: lookahead point lies on the segment (or at end).
- Separate: two overlapping neighbors produce a vel with a component away from the other.
- VO: a head-on neighbor yields a feasible vel that is not the colliding straight vel (`follow_vo` test, not duplicated in RVO and ORCA files).
- RVO/ORCA: call `follow_vo`; test file asserts they differ on a known two-agent case (ORCA more symmetric).

### Performance — `FollowPerfTests` (`test_follow_perf.cpp`)

Not part of the default test exe. Measures:

- 24 agents × 8×8 neighbors × N steps, wall time.
- No correctness asserts beyond “finished”.
- Print `mode, agents, ns/step` so later sessions compare.

Env `FOLLOW_PERF=1` or running the extra target.

### Bug / scenario (later, not T0)

`--scenario 8to12` + assign half Original / half ORCA. Manual + overlay colors. Not a gate for algorithm unit tests.

## Out of scope

- Replacing region/contour search.
- Flow fields (search layer).
- Auto-move to 12 o'clock.
- Invincibility / other cheats.
- Reimplementing `UM_FixCollision` in overlay.

## Orchestration waves

0. Scaffold: types, common, vo, dispatch stubs, correctness+perf harnesses.
1. Parallel algorithms (one file each). Depend on wave 0. Original owns modes 2/3/5.
2. Engine bind + UI C. Depend on wave 1.
3. Docs (`overlay/README.md`, `docs/PLAN.md`). Depend on wave 2.
