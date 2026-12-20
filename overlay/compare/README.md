# path-follow compare harness

Spec: `pathfollow_compare_spec.md` (repo root). Do not add Navmesh / WHCA* / Continuum / flow split.

## Matrix (fixed names)

| cell | PREPROCESS | FOLLOWER |
|------|------------|----------|
| A | off | original |
| B | on | original |
| C | off | orca |
| D | on | orca |

Pipeline: `SlotAssigner` → `HighLevelPlanner` → `LocalFollower` → `Engine.apply_motion`.

## Implementation order (do not skip)

1. Slots + logging + S1 original / preprocess off  
2. clearance + portal width dump  
3. HighLevelPlanner OFF/ON (`usable(u,e)` one function)  
4. original follows waypoint chain only (re-order period ≥ 8 frames)  
5. ORCA (`SET_VELOCITY`, fail → 0, no silent heuristic)  
6. S2/S3 × 4 cells × 5 repeats → JSON+CSV

## S1 step-1 gate

12 units, unique slots, all arrive in `T_max` (2880 frames). Two units sharing a slot = fail.

Assigner: `greedy_nearest` (logged).
