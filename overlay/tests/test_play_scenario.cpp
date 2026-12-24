#include "play_scenario.h"
#include "play_reclick.h"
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

  if (play_scenario_squads(nullptr) != 2 || play_scenario_squads("") != 2) fail("squads: two when not given");
  if (play_scenario_squads("1") != 1 || play_scenario_squads("8") != 8) fail("squads: one to eight");
  if (play_scenario_squads("0") != 2 || play_scenario_squads("9") != 2 || play_scenario_squads("12") != 2) fail("squads: out of range");

  if (play_reclick_parse(nullptr).who || play_reclick_parse("").who || play_reclick_parse("all").who || play_reclick_parse("all:0").who || play_reclick_parse("some:48").who) fail("reclick: nobody");
  const PlayReclick all = play_reclick_parse("all:48"), stuck = play_reclick_parse("stuck:24");
  if (all.who != 1 || all.every != 48 || stuck.who != 2 || stuck.every != 24) fail("reclick: who and how often");
  if (play_reclick_due(all, 0) || play_reclick_due(all, 47) || !play_reclick_due(all, 48) || !play_reclick_due(all, 96) || play_reclick_due(PlayReclick{}, 48)) fail("reclick: when");
  if (!play_reclick_wants(all, 999, 5) || play_reclick_wants(stuck, 30, 5) || !play_reclick_wants(stuck, 29, 5)) fail("reclick: whom");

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

  PlayScenarioSpawn sp[40];
  n = play_scenario_layout(PLAY_SCENARIO_NONE, 100, 100, 4096, 4096, sp, 40);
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
  return g_scen_fails;
}
