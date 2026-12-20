#include "compare/slot_assigner.h"
#include "compare/scenarios.h"

#include <cstdio>
#include <cstring>

static int g_slot_fails = 0;
static void sfail(const char* w) {
  std::printf("FAIL: %s\n", w);
  ++g_slot_fails;
}

int run_slot_assigner_tests() {
  g_slot_fails = 0;

  enum { W = 64, H = 64 };
  unsigned char walk[W * H];
  for (int i = 0; i < W * H; ++i) {
    walk[i] = 1;
  }
  CompareWalkGrid g;
  g.tile_w = W;
  g.tile_h = H;
  g.stride = W;
  g.walkable = walk;

  CompareVec G;
  G.x = 32 * 8 + 4;
  G.y = 32 * 8 + 4;

  CompareUnitDesc u[12];
  for (int i = 0; i < 12; ++i) {
    u[i].id = i;
    u[i].r_px = CompareZealotRPx;
    u[i].half_w_px = CompareZealotRPx;
    u[i].half_h_px = CompareZealotRPx;
    u[i].v_max_px = CompareZealotVMax;
    u[i].pos.x = G.x - 80 + (i % 4) * 48;
    u[i].pos.y = G.y + 80 + (i / 4) * 48;
  }

  CompareVec slots[12];
  const char* name = nullptr;
  const int n = compare_slot_assign(&g, G, u, 12, slots, 12, &name);
  if (n != 12) {
    std::printf("FAIL: assigned %d want 12\n", n);
    ++g_slot_fails;
  }
  if (!name || std::strcmp(name, "greedy_nearest") != 0) {
    sfail("assigner name greedy_nearest");
  }

  const int min_sep = 2 * CompareZealotRPx + 2;
  const int min_sep2 = min_sep * min_sep;
  for (int i = 0; i < n; ++i) {
    for (int j = i + 1; j < n; ++j) {
      if (compare_px_dist2(slots[i], slots[j]) < min_sep2) {
        sfail("two slots closer than 2*r_px+2");
      }
      if (slots[i].x == slots[j].x && slots[i].y == slots[j].y) {
        sfail("duplicate slot");
      }
    }
  }

  CompareScenario s1 = compare_scenario(CompareS1OpenRally);
  if (compare_scenario_n_units(&s1) != 12) {
    sfail("S1 is 12 units");
  }
  if (s1.use_abs_g) {
    sfail("S1 rally is relative to start (open main)");
  }
  if (compare_cell_navmesh(CompareCellA) || !compare_cell_navmesh(CompareCellB)) {
    sfail("cell A is orig, cell B is navmesh");
  }
  if (compare_cell_follower(CompareCellA) != CompareFollowOriginal ||
      compare_cell_follower(CompareCellB) != CompareFollowOriginal) {
    sfail("both cells keep the original walker");
  }
  if (CompareTMaxFrames != 2880) {
    sfail("T_max 2880 frames");
  }
  if (compare_env_flag_on(nullptr) || compare_env_flag_on("") || compare_env_flag_on("0")) {
    sfail("empty/0 compare env is off");
  }
  if (!compare_env_flag_on("1") || !compare_env_flag_on("A")) {
    sfail("nonzero compare env is on");
  }
  if (compare_watch_leaves_game(0) != 1 || compare_watch_uses_fast_speed(0) != 1) {
    sfail("batch compare leaves and fast-forwards");
  }
  if (compare_watch_leaves_game(1) != 0 || compare_watch_uses_fast_speed(1) != 0) {
    sfail("watch compare keeps the window at normal speed");
  }
  if (CompareWatchUnits != 96 || CompareWatchSquads != 4 || CompareWatchSquadSize != 24) {
    sfail("watch starts as four groups of 24");
  }
  {
    int ax = 0, ay = 0, bx = 0, by = 0, cx = 0, cy = 0;
    compare_watch_unit_pos(0, 0, 0, 1, 1, &ax, &ay);
    compare_watch_unit_pos(24, 0, 0, 1, 1, &bx, &by);
    compare_watch_unit_pos(48, 0, 0, 1, 1, &cx, &cy);
    if (bx - ax != CompareWatchSquadGapPx) {
      sfail("squad 2 is offset in x by the squad gap");
    }
    if (cy - ay != CompareWatchSquadGapPx) {
      sfail("squad 3 is offset in y by the squad gap");
    }
  }

  return g_slot_fails;
}
