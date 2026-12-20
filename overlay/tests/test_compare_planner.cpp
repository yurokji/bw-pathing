#include "compare/clearance.h"
#include "compare/highlevel_planner.h"
#include "compare/original_follower.h"

#include <cstdio>

static int g_cmp_fails = 0;
static void cfail(const char* w) {
  std::printf("FAIL: %s\n", w);
  ++g_cmp_fails;
}

int run_compare_planner_tests() {
  g_cmp_fails = 0;

  enum { W = 16, H = 8 };
  unsigned char walk[W * H];
  int rid[W * H];
  for (int i = 0; i < W * H; ++i) {
    walk[i] = 1;
    rid[i] = 0;
  }
  // Vertical wall with a 1-tile gap (choke) at x=7, y=3..4 left region 0, right 1.
  for (int ty = 0; ty < H; ++ty) {
    walk[ty * W + 7] = 0;
    rid[ty * W + 7] = -1;
  }
  walk[3 * W + 7] = 1;
  walk[4 * W + 7] = 1;
  rid[3 * W + 7] = 0;
  rid[4 * W + 7] = 0;
  for (int ty = 0; ty < H; ++ty) {
    for (int tx = 8; tx < W; ++tx) {
      rid[ty * W + tx] = 1;
    }
  }
  rid[3 * W + 7] = 0;
  rid[4 * W + 7] = 1;

  CompareWalkGrid wg;
  wg.tile_w = W;
  wg.tile_h = H;
  wg.stride = W;
  wg.walkable = walk;
  unsigned char clr[W * H];
  compare_clearance_compute(&wg, clr, W * H);
  if (compare_clearance_at(clr, W, H, 7, 0) != 0) {
    cfail("wall clearance 0");
  }
  if (compare_clearance_at(clr, W, H, 0, 0) < compare_clearance_at(clr, W, H, 6, 3)) {
    cfail("open corner should be at least as open as beside choke");
  }
  if (compare_clearance_at(clr, W, H, 6, 3) >= compare_clearance_at(clr, W, H, 2, 3) &&
      compare_clearance_at(clr, W, H, 6, 3) > 2) {
    cfail("choke-adjacent clearance should be small");
  }

  CompareRegionGrid rg;
  rg.tile_w = W;
  rg.tile_h = H;
  rg.stride = W;
  rg.region_id = rid;
  ComparePortal portals[16];
  const int pn = compare_portals_build(&wg, &rg, clr, portals, 16);
  if (pn < 1) {
    cfail("expected a portal at the gap");
  }

  CompareVec start;
  start.x = 2 * 8 + 4;
  start.y = 3 * 8 + 4;
  CompareVec slot;
  slot.x = 12 * 8 + 4;
  slot.y = 3 * 8 + 4;
  const int r_px = 12;
  ComparePath off = compare_highlevel_path(ComparePreOff, r_px, start, slot, &rg, portals, pn);
  if (off.unreachable || off.n < 1) {
    cfail("OFF should find a path");
  }
  ComparePath on = compare_highlevel_path(ComparePreOn, r_px, start, slot, &rg, portals, pn);
  // r_tiles(12)=2, need width >= 3. Gap clearance is ~1 so ON may be unreachable.
  if (!on.unreachable) {
    if (on.n > off.n) {
      cfail("ON must not add edges vs OFF");
    }
  }

  ComparePortal wide = portals[0];
  wide.width_tiles = 8;
  if (!compare_portal_usable(12, &wide)) {
    cfail("wide portal usable");
  }
  ComparePortal ramp = portals[0];
  ramp.width_tiles = 2;
  if (!compare_portal_usable(16, &ramp)) {
    cfail("ramp clearance 2 is wide enough for a dragoon");
  }
  ComparePortal narrow = portals[0];
  narrow.width_tiles = 1;
  if (compare_portal_usable(16, &narrow)) {
    cfail("1-tile hole is not usable for a dragoon");
  }

  ComparePath local;
  local.n = 1;
  local.unreachable = 0;
  local.waypoints[0].x = 100;
  local.waypoints[0].y = 0;
  CompareOriginalState st;
  compare_original_reset(&st);
  CompareVec pos;
  pos.x = 0;
  pos.y = 0;
  CompareMotionCommand c0 = compare_original_step(&st, &local, pos, 12, 0, 5);
  if (c0.kind != CompareMotionCommand::MoveTo || c0.x != 100) {
    cfail("original first command MOVE_TO waypoint");
  }
  CompareMotionCommand c1 = compare_original_step(&st, &local, pos, 12, 1, 5);
  if (c1.kind != CompareMotionCommand::Stop) {
    cfail("original must not re-command before 8 frames");
  }
  CompareMotionCommand c8 = compare_original_step(&st, &local, pos, 12, 8, 5);
  if (c8.kind != CompareMotionCommand::MoveTo) {
    cfail("original re-command on frame 8");
  }

  return g_cmp_fails;
}
