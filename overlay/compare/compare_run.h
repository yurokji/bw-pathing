#pragma once

#include "highlevel_planner.h"
#include "original_follower.h"
#include "scenarios.h"
#include "slot_assigner.h"

#include <cstdio>

struct CompareRun {
  CompareScenario sc;
  CompareCellId cell;
  CompareUnitDesc units[CompareMaxUnits];
  ComparePath paths[CompareMaxUnits];
  CompareOriginalState orig[CompareMaxUnits];
  CompareVec slots[CompareMaxUnits];
  int n;
  int frame;
  int cmd_count;
  const char* assigner_name;
};

inline void compare_run_init(CompareRun* run, CompareScenarioId sid, CompareCellId cell) {
  run->sc = compare_scenario(sid);
  run->cell = cell;
  run->n = 0;
  run->frame = 0;
  run->cmd_count = 0;
  run->assigner_name = "greedy_nearest";
}

inline int compare_run_set_units_from_grid(CompareRun* run, CompareVec start, int n_small, int n_large) {
  run->n = 0;
  const int pitch = run->sc.spawn_pitch_px;
  const int n = n_small + n_large;
  for (int i = 0; i < n && run->n < CompareMaxUnits; ++i) {
    CompareUnitDesc* u = &run->units[run->n];
    u->id = i;
    const int large = i >= n_small;
    u->r_px = large ? run->sc.large_r_px : run->sc.small_r_px;
    u->half_w_px = u->r_px;
    u->half_h_px = u->r_px;
    u->v_max_px = large ? run->sc.large_v_max : run->sc.small_v_max;
    u->pos.x = start.x + run->sc.spawn_offset.x + (i % 4) * pitch - 72;
    u->pos.y = start.y + run->sc.spawn_offset.y + (i / 4) * pitch;
    compare_original_reset(&run->orig[run->n]);
    ++run->n;
  }
  return run->n;
}

inline CompareVec compare_run_g(const CompareRun* run, CompareVec start) {
  if (run->sc.use_abs_g) {
    return run->sc.g_px;
  }
  CompareVec g;
  g.x = start.x + run->sc.g_px.x;
  g.y = start.y + run->sc.g_px.y;
  return g;
}

inline int compare_run_plan(CompareRun* run, const CompareWalkGrid* walk, CompareVec g,
                            const CompareRegionGrid* regions, const ComparePortal* portals,
                            int portal_n) {
  const char* an = nullptr;
  const int ns = compare_slot_assign(walk, g, run->units, run->n, run->slots, CompareMaxUnits, &an);
  run->assigner_name = an ? an : "greedy_nearest";
  if (ns != run->n) {
    return 0;
  }
  const ComparePreprocess pre = compare_cell_preprocess(run->cell);
  for (int i = 0; i < run->n; ++i) {
    if (regions && regions->region_id) {
      run->paths[i] = compare_highlevel_path(pre, run->units[i].r_px, run->units[i].pos, run->slots[i],
                                             regions, portals, portal_n);
    } else {
      run->paths[i].n = 1;
      run->paths[i].unreachable = 0;
      run->paths[i].waypoints[0] = run->slots[i];
    }
  }
  return 1;
}

inline CompareMotionCommand compare_run_step_unit(CompareRun* run, int i, CompareVec pos, int speed_px) {
  run->units[i].pos = pos;
  if (compare_cell_follower(run->cell) != CompareFollowOriginal) {
    CompareMotionCommand c;
    c.kind = CompareMotionCommand::Stop;
    c.x = pos.x;
    c.y = pos.y;
    c.vx = 0;
    c.vy = 0;
    c.velocity_demoted = 0;
    return c;
  }
  CompareMotionCommand c =
      compare_original_step(&run->orig[i], &run->paths[i], pos, run->units[i].r_px, run->frame, speed_px);
  if (c.kind == CompareMotionCommand::MoveTo) {
    ++run->cmd_count;
  }
  return c;
}

inline int compare_run_success_count(const CompareRun* run) {
  int n = 0;
  for (int i = 0; i < run->n; ++i) {
    n += run->orig[i].arrived ? 1 : 0;
  }
  return n;
}

inline void compare_run_write_json(const CompareRun* run, const char* path, const char* status) {
  FILE* f = std::fopen(path, "w");
  if (!f) {
    return;
  }
  const int succ = compare_run_success_count(run);
  std::fprintf(f,
               "{\"scenario\":\"%s\",\"cell_id\":\"%s\",\"preprocess\":\"%s\",\"follower\":\"%s\","
               "\"repeat\":0,\"n_units\":%d,\"success_count\":%d,\"status\":\"%s\","
               "\"frames\":%d,\"assigner\":\"%s\",\"cmd_count\":%d}\n",
               run->sc.name, compare_cell_name(run->cell),
               compare_cell_preprocess(run->cell) == ComparePreOn ? "on" : "off",
               compare_cell_follower(run->cell) == CompareFollowOrca ? "orca" : "original", run->n, succ,
               status, run->frame, run->assigner_name ? run->assigner_name : "", run->cmd_count);
  std::fclose(f);
}
