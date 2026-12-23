#include "flow/flow_detour.h"
#include "flow/flow_field.h"
#include "flow/flow_grid.h"
#include "flow/flow_steer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

// Tests for the engine-free half of flow follow mode: the standable grid,
// the cost-to-goal field and the per-frame heading choice.

static int g_flow_fails = 0;

static void flow_fail(const char* what) {
  std::printf("FAIL: flow: %s\n", what);
  ++g_flow_fails;
}

static void flow_check(bool ok, const char* what) {
  if (!ok) {
    flow_fail(what);
  }
}

// '#' = blocked, anything else = standable. One char per cell.
static FlowGrid flow_grid_from(const std::vector<std::string>& rows, int ox = 4, int oy = 4) {
  FlowGrid g;
  g.h = (int)rows.size();
  g.w = (int)rows[0].size();
  g.cell = 8;
  g.ox = ox;
  g.oy = oy;
  g.stand.assign((size_t)g.w * (size_t)g.h, 0);
  for (int y = 0; y < g.h; ++y) {
    for (int x = 0; x < g.w; ++x) {
      g.stand[(size_t)y * (size_t)g.w + (size_t)x] = rows[(size_t)y][(size_t)x] == '#' ? 0 : 1;
    }
  }
  flow_grid_finish(&g);
  return g;
}

static FlowGrid flow_open_room(int w, int h) {
  std::vector<std::string> rows((size_t)h, std::string((size_t)w, '.'));
  return flow_grid_from(rows);
}

// Walk downhill from a cell. Returns the number of steps to the goal, or -1
// when the walk stops short, climbs, or steps on a blocked cell.
static int flow_walk_down(const FlowGrid& g, const FlowField& f, int cx, int cy) {
  int steps = 0;
  uint32_t cost = flow_cost(f, cx, cy);
  if (cost == kFlowInf) {
    return -1;
  }
  while (!(cx == f.gx && cy == f.gy)) {
    int nx = 0;
    int ny = 0;
    if (!flow_descend(g, f, cx, cy, &nx, &ny)) {
      return -1;
    }
    if (!flow_stand(g, nx, ny)) {
      return -1;
    }
    const uint32_t nc = flow_cost(f, nx, ny);
    if (nc >= cost) {
      return -1;
    }
    cost = nc;
    cx = nx;
    cy = ny;
    if (++steps > g.w * g.h) {
      return -1;
    }
  }
  return steps;
}

static void flow_grid_tests() {
  // Anchors: cell (cx,cy) stands for pixel (cx*8+ox, cy*8+oy).
  {
    const FlowGrid g = flow_grid_from({"....", "....", "...."}, 7, 3);
    flow_check(flow_anchor_x(g, 2) == 23 && flow_anchor_y(g, 1) == 11, "anchor pixel uses the offset");
    flow_check(flow_cell_x(g, 23) == 2 && flow_cell_x(g, 22) == 1 && flow_cell_x(g, 30) == 2, "cell of a pixel snaps left");
    flow_check(flow_cell_y(g, 11) == 1 && flow_cell_y(g, 10) == 0, "cell of a pixel snaps up");
    flow_check(flow_cell_x(g, 6) == -1, "pixel left of the first anchor has no cell");
  }

  // A pixel is vouched for only when every anchor around it is standable.
  {
    const FlowGrid g = flow_grid_from({"..#.", "....", "...."});
    // Anchors at x = 4, 12, 20, 28; y = 4, 12, 20. Cell (2,0) is blocked.
    flow_check(flow_pixel_ok(g, 12, 4), "on a standable anchor");
    flow_check(!flow_pixel_ok(g, 20, 4), "on a blocked anchor");
    flow_check(!flow_pixel_ok(g, 15, 4), "between a standable and a blocked anchor");
    flow_check(flow_pixel_ok(g, 8, 4), "between two standable anchors");
    flow_check(!flow_pixel_ok(g, 15, 8), "inside a square with one blocked corner");
    flow_check(flow_pixel_ok(g, 15, 12), "on the row below the blocked corner");
    flow_check(flow_pixel_ok(g, 8, 8), "inside a square with four standable corners");
    flow_check(!flow_pixel_ok(g, 2, 4), "left of the grid");
  }

  // Clearance and connected components.
  {
    const FlowGrid g = flow_grid_from({
        ".....#...",
        ".....#...",
        ".....#...",
        ".....#...",
        ".....#...",
    });
    flow_check(flow_clear_at(g, 2, 2) == 3, "clearance in the middle of a 5-wide room");
    flow_check(flow_clear_at(g, 0, 0) == 1, "clearance at the map edge");
    flow_check(flow_clear_at(g, 5, 2) == 0, "clearance of a wall cell");
    flow_check(flow_comp_at(g, 0, 0) != flow_comp_at(g, 8, 0), "a wall splits the map in two components");
    flow_check(flow_comp_at(g, 0, 0) == flow_comp_at(g, 4, 4), "one room is one component");
    flow_check(flow_comp_at(g, 5, 0) == -1, "a wall cell has no component");
    flow_check(g.comp_n == 2, "two components counted");
  }

  // Two blocks touching at a corner: no diagonal squeeze between them.
  {
    const FlowGrid g = flow_grid_from({
        "..#",
        ".#.",
        "#..",
    });
    flow_check(!flow_step_ok(g, 0, 0, 1, 1), "diagonal step onto a wall");
    const FlowGrid g2 = flow_grid_from({
        ".#",
        "#.",
    });
    flow_check(!flow_step_ok(g2, 0, 0, 1, 1), "diagonal step between two corner-touching walls");
    flow_check(flow_comp_at(g2, 0, 0) != flow_comp_at(g2, 1, 1), "corner-touching walls separate components");
  }

  // Line of sight.
  {
    const FlowGrid g = flow_grid_from({
        "........",
        "...#....",
        "...#....",
        "........",
    });
    flow_check(flow_los(g, 4, 4, 60, 4), "clear line along the top row");
    flow_check(!flow_los(g, 4, 12, 60, 12), "line through a wall");
    flow_check(!flow_los(g, 4, 4, 60, 28), "diagonal line clipping the wall");
    flow_check(flow_los(g, 4, 28, 60, 28), "clear line along the bottom row");
    flow_check(flow_los(g, 12, 12, 12, 12), "zero-length line");
  }

  // A walk strays a pixel off its line, so a slanted line is tested a pixel
  // wider; a line along an axis is not, or a one-cell corridor would be shut.
  {
    const FlowGrid g = flow_grid_from({
        "........",
        "####....",
        "........",
    });
    flow_check(flow_los(g, 4, 4, 60, 4), "corridor one cell wide: the line along it is clear");
    flow_check(flow_los(g, 36, 4, 60, 20), "open side: a slanted line is clear");
    // The ideal line stays on row 4 until its last pixel, but a unit a
    // fraction of a pixel lower crosses to row 5 early, above the wall.
    flow_check(!flow_los(g, 4, 4, 36, 5), "slanted line whose neighbor pixels touch the wall");
    flow_check(flow_los(g, 4, 4, 36, 4), "the same walk along the axis is clear");
  }

  // flow_los strides over open ground. It has to agree, on every line, with
  // testing each pixel of the line one by one.
  {
    FlowGrid g;
    g.w = 96;
    g.h = 96;
    g.ox = 3;
    g.oy = 5;
    g.stand.assign((size_t)g.w * (size_t)g.h, 1);
    uint32_t r = 12345u;
    auto rnd = [&](uint32_t n) {
      r = r * 1664525u + 1013904223u;
      return (int)((r >> 8) % n);
    };
    for (int k = 0; k < 40; ++k) {
      const int bx = rnd(90), by = rnd(90), bw = 1 + rnd(6), bh = 1 + rnd(6);
      for (int y = by; y < by + bh && y < g.h; ++y) {
        for (int x = bx; x < bx + bw && x < g.w; ++x) g.stand[(size_t)y * (size_t)g.w + (size_t)x] = 0;
      }
    }
    flow_grid_finish(&g);
    auto pixel_by_pixel = [&](int x0, int y0, int x1, int y1) {
      const int len = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
      auto ok = [&](int x, int y) { return flow_pixel_ok(g, x, y); };
      for (int s = 1; s <= len; ++s) {
        if (!flow_line_ok(x0, y0, x1, y1, s, ok)) return false;
      }
      return true;
    };
    int differ = 0, yes = 0;
    for (int k = 0; k < 20000; ++k) {
      const int x0 = rnd(780) - 6, y0 = rnd(780) - 6;
      const int x1 = k % 3 ? x0 + rnd(240) - 120 : rnd(780) - 6;
      const int y1 = k % 3 ? y0 + rnd(240) - 120 : rnd(780) - 6;
      const bool a = flow_los(g, x0, y0, x1, y1);
      if (a != pixel_by_pixel(x0, y0, x1, y1)) ++differ;
      if (a) ++yes;
    }
    flow_check(differ == 0, "striding line of sight agrees with the pixel-by-pixel test");

    // The tables flow_grid_finish fills, against their definitions.
    int bad_nb = 0, bad_clear = 0;
    for (int y = 0; y < g.h; ++y) {
      for (int x = 0; x < g.w; ++x) {
        const size_t i = (size_t)y * (size_t)g.w + (size_t)x;
        for (int k = 0; k < 8; ++k) {
          const bool want = flow_stand(g, x, y) && flow_step_ok(g, x, y, kFlowDx[k], kFlowDy[k]);
          if (want != ((g.nb[i] >> k & 1) != 0)) ++bad_nb;
        }
        int want_clear = 0;
        if (flow_stand(g, x, y)) {
          for (want_clear = 1;; ++want_clear) {
            bool hit = false;
            for (int dy = -want_clear; dy <= want_clear && !hit; ++dy) {
              for (int dx = -want_clear; dx <= want_clear && !hit; ++dx) hit = !flow_stand(g, x + dx, y + dy);
            }
            if (hit || want_clear >= kFlowClearCap) break;
          }
        }
        if (std::min(want_clear, (int)kFlowClearCap) != flow_clear_at(g, x, y)) ++bad_clear;
      }
    }
    flow_check(bad_nb == 0, "allowed-step table matches flow_step_ok");
    flow_check(bad_clear == 0, "clearance table is the distance to the nearest blocked cell");
    flow_check(yes > 2000 && yes < 18000, "line of sight test set has both clear and blocked lines");
  }

  // Nearest standable cell.
  {
    const FlowGrid g = flow_grid_from({
        "####....",
        "####....",
        "####....",
    });
    int cx = -1;
    int cy = -1;
    flow_check(flow_nearest_cell(g, 4, 12, 8, -1, &cx, &cy) && cx == 4 && cy == 1, "nearest cell from inside a wall");
    flow_check(!flow_nearest_cell(g, 4, 12, 2, -1, &cx, &cy), "nothing within a small radius");
  }
}

static void flow_field_tests() {
  // Open room: zero at the goal, straight and diagonal costs, every cell
  // walks downhill to the goal.
  {
    const FlowGrid g = flow_open_room(20, 20);
    FlowField f;
    flow_field_compute(g, 10, 10, 0, &f);
    flow_check(flow_cost(f, 10, 10) == 0, "goal cell costs zero");
    flow_check(flow_cost(f, 13, 10) == 30, "three straight steps cost 30");
    flow_check(flow_cost(f, 13, 13) == 42, "three diagonal steps cost 42");
    bool all = true;
    for (int y = 0; y < g.h && all; ++y) {
      for (int x = 0; x < g.w && all; ++x) {
        if (flow_walk_down(g, f, x, y) < 0) {
          all = false;
        }
      }
    }
    flow_check(all, "every cell of an open room walks downhill to the goal");
  }

  // A wall with a gap: the walk goes through the gap and never over a wall.
  {
    const FlowGrid g = flow_grid_from({
        "................",
        "................",
        "........#.......",
        "........#.......",
        "........#.......",
        "........#.......",
        "................",
        "........#.......",
        "........#.......",
        "........#.......",
    });
    FlowField f;
    flow_field_compute(g, 14, 4, 0, &f);
    flow_check(flow_walk_down(g, f, 1, 4) > 0, "walk around a wall reaches the goal");
    flow_check(flow_cost(f, 8, 4) == kFlowInf, "a wall cell has no cost");
    flow_check(flow_cost(f, 1, 4) > 130, "the detour costs more than the straight line");
  }

  // Unreachable room.
  {
    const FlowGrid g = flow_grid_from({
        "....#....",
        "....#....",
        "....#....",
    });
    FlowField f;
    flow_field_compute(g, 7, 1, 0, &f);
    flow_check(flow_cost(f, 1, 1) == kFlowInf, "a cell behind a full wall is unreachable");
    flow_check(flow_cost(f, 5, 1) != kFlowInf, "a cell in the goal's room is reachable");
  }

  // Bounded field: nothing past the bound is stored.
  {
    const FlowGrid g = flow_open_room(60, 60);
    FlowField f;
    flow_field_compute(g, 30, 30, 100, &f);
    flow_check(flow_cost(f, 30, 30) == 0, "bounded field has the goal");
    flow_check(flow_cost(f, 38, 30) == 80, "bounded field covers cells inside the bound");
    flow_check(flow_cost(f, 45, 30) == kFlowInf, "bounded field stops at the bound");
    bool over = false;
    for (uint32_t c : f.cost) over = over || (c != kFlowInf && c > 100);
    flow_check(!over, "bounded field stores no cost past the bound");
  }

  // Wall surcharge: in a corridor the cheap line is off the wall.
  {
    std::vector<std::string> rows(9, std::string(40, '.'));
    const FlowGrid g = flow_grid_from(rows);
    FlowField f;
    flow_field_compute(g, 38, 4, 0, &f);
    flow_check(flow_cost(f, 2, 4) < flow_cost(f, 2, 0), "the middle of a corridor is cheaper than its wall");
  }

  // Cells closed on top of the grid (units standing in the way): the field
  // runs around them, and says so when they close every way.
  {
    // A wall with two gaps: one straight ahead on row 1, one far down on row 17.
    std::vector<std::string> rows(19, "..........#..........");
    rows[1] = rows[17] = ".....................";
    const FlowGrid g = flow_grid_from(rows);
    FlowField plain, around, shut;
    flow_field_compute(g, 18, 1, 0, &plain);
    std::vector<uint8_t> occ((size_t)g.w * (size_t)g.h, 0);
    occ[(size_t)1 * (size_t)g.w + 10] = 1;
    flow_field_compute(g, 18, 1, 0, &around, occ.data());
    flow_check(flow_cost(plain, 2, 1) != kFlowInf && flow_cost(around, 2, 1) != kFlowInf, "one gap closed: still a way");
    flow_check(flow_cost(around, 2, 1) >= flow_cost(plain, 2, 1) + 100, "one gap closed: the way is the long one, through the other gap");
    flow_check(flow_cost(around, 10, 1) == kFlowInf, "a closed cell has no cost");
    flow_check(flow_cost(around, 10, 17) != kFlowInf && flow_cost(around, 10, 17) < flow_cost(around, 2, 1), "the open gap is on the way");
    flow_check(flow_cost(around, 14, 1) == flow_cost(plain, 14, 1), "the goal's side of the wall is unchanged");
    occ[(size_t)17 * (size_t)g.w + 10] = 1;
    flow_field_compute(g, 18, 1, 0, &shut, occ.data());
    flow_check(flow_cost(shut, 2, 1) == kFlowInf, "both gaps closed: no way");
    flow_check(flow_cost(shut, 14, 1) == flow_cost(plain, 14, 1), "both gaps closed: the goal's side still has its costs");
    // Any value closes a cell: the caller keeps in it who closed it.
    FlowField kinds;
    std::vector<uint8_t> occ2((size_t)g.w * (size_t)g.h, 0);
    occ2[(size_t)1 * (size_t)g.w + 10] = 2;
    flow_field_compute(g, 18, 1, 0, &kinds, occ2.data());
    flow_check(kinds.cost == around.cost, "a cell is closed whatever the value that closes it");
  }
  {
    // No step cuts the corner of a closed cell.
    const FlowGrid g = flow_open_room(12, 12);
    FlowField plain, around;
    flow_field_compute(g, 6, 5, 0, &plain);
    std::vector<uint8_t> occ((size_t)g.w * (size_t)g.h, 0);
    occ[(size_t)6 * (size_t)g.w + 6] = 1;
    flow_field_compute(g, 6, 5, 0, &around, occ.data());
    flow_check(flow_cost(plain, 5, 6) == (uint32_t)kFlowDiagonal, "open room: one diagonal step to the goal");
    flow_check(flow_cost(around, 5, 6) == 2u * (uint32_t)kFlowStraight, "closed cell beside the diagonal: two straight steps instead");
  }
  {
    // Closed cells anywhere, the goal's own and the map's edge among them:
    // the costs are those of the rule read step by step (no step onto a
    // closed cell, no diagonal step past the corner of one).
    uint32_t seed = 12345;
    auto rnd = [&](int n) {
      seed = seed * 1103515245u + 12345u;
      return (int)((seed >> 16) % (uint32_t)n);
    };
    bool same = true;
    for (int round = 0; round < 60; ++round) {
      const int w = 12 + rnd(20), h = 12 + rnd(20);
      std::vector<std::string> rows((size_t)h, std::string((size_t)w, '.'));
      for (int i = 0; i < w * h / 8; ++i) rows[(size_t)rnd(h)][(size_t)rnd(w)] = '#';
      const int gx = rnd(w), gy = rnd(h);
      rows[(size_t)gy][(size_t)gx] = '.';
      const FlowGrid g = flow_grid_from(rows);
      std::vector<uint8_t> occ((size_t)w * (size_t)h, 0);
      for (int i = 0; i < w * h / 10; ++i) occ[(size_t)rnd(w * h)] = (uint8_t)(1 + rnd(2));
      FlowField f;
      flow_field_compute(g, gx, gy, 0, &f, occ.data());
      std::vector<uint32_t> want((size_t)w * (size_t)h, kFlowInf);
      want[(size_t)gy * (size_t)w + (size_t)gx] = 0;
      for (bool more = true; more;) {
        more = false;
        for (int y = 0; y < h; ++y) {
          for (int x = 0; x < w; ++x) {
            const uint32_t d = want[(size_t)y * (size_t)w + (size_t)x];
            if (d == kFlowInf) continue;
            for (int k = 0; k < 8; ++k) {
              if (!flow_step_ok(g, x, y, kFlowDx[k], kFlowDy[k])) continue;
              const size_t ni = (size_t)(y + kFlowDy[k]) * (size_t)w + (size_t)(x + kFlowDx[k]);
              if (occ[ni]) continue;
              if (k >= 4 && (occ[(size_t)y * (size_t)w + (size_t)(x + kFlowDx[k])] || occ[(size_t)(y + kFlowDy[k]) * (size_t)w + (size_t)x])) continue;
              const int sur = flow_wall_surcharge(g.clear[ni] < 4 ? g.clear[ni] : 4);
              const uint32_t nd = d + (uint32_t)(k >= 4 ? kFlowDiagonal + sur * 14 / 10 : kFlowStraight + sur);
              if (nd < want[ni]) {
                want[ni] = nd;
                more = true;
              }
            }
          }
        }
      }
      same = same && want == f.cost;
    }
    flow_check(same, "closed cells: the costs of the rule read step by step");
  }

  {
    // A unit standing on a closed cell (it stands beside the unit that closed
    // it, a little off the anchor) still gets a way out of it.
    const FlowGrid g = flow_open_room(24, 20);
    std::vector<uint8_t> occ((size_t)g.w * (size_t)g.h, 0);
    occ[(size_t)10 * (size_t)g.w + 5] = 1;
    FlowField f;
    flow_field_compute(g, 18, 10, 0, &f, occ.data());
    flow_check(flow_cost(f, 5, 10) == kFlowInf && flow_cost_near(g, f, 5, 10) != kFlowInf, "closed cell: costed by way of a neighbor");
    FlowAim aim;
    const int px = flow_anchor_x(g, 5), py = flow_anchor_y(g, 10);
    flow_check(flow_lookahead(g, f, px, py, 5, 10, flow_anchor_x(g, 18), flow_anchor_y(g, 10), 24, &aim), "closed cell: lookahead finds a way out");
    flow_check(aim.x > px && aim.cost != kFlowInf, "closed cell: the way out leads toward the goal");
  }

  // Lookahead.
  {
    const FlowGrid g = flow_open_room(30, 30);
    FlowField f;
    flow_field_compute(g, 20, 10, 0, &f);
    FlowAim aim;
    const int gx = flow_anchor_x(g, 20) + 3;
    const int gy = flow_anchor_y(g, 10) + 2;
    flow_check(flow_lookahead(g, f, 40, 44, flow_cell_x(g, 40), flow_cell_y(g, 44), gx, gy, 64, &aim), "lookahead in an open room");
    flow_check(aim.at_goal == 1 && aim.x == gx && aim.y == gy, "open room: the aim is the goal pixel itself");
  }
  {
    const FlowGrid g = flow_grid_from({
        "....................",
        "....................",
        "..........#.........",
        "..........#.........",
        "..........#.........",
        "..........#.........",
        "..........#.........",
        "..........#.........",
        "..........#.........",
        "..........#.........",
    });
    FlowField f;
    flow_field_compute(g, 16, 8, 0, &f);
    FlowAim aim;
    const int px = flow_anchor_x(g, 3);
    const int py = flow_anchor_y(g, 8);
    const bool ok = flow_lookahead(g, f, px, py, 3, 8, flow_anchor_x(g, 16), flow_anchor_y(g, 8), 24, &aim);
    flow_check(ok, "lookahead around a wall");
    flow_check(aim.at_goal == 0, "around a wall: the goal is not visible yet");
    flow_check(flow_los(g, px, py, aim.x, aim.y), "around a wall: the aim is a straight walk away");
    flow_check(aim.y < py - 16, "around a wall: the aim is pulled up toward the opening");
  }
  {
    // Standing between a standable and a blocked anchor: step onto the
    // standable one first.
    const FlowGrid g = flow_grid_from({
        "......",
        "..#...",
        "......",
    });
    FlowField f;
    flow_field_compute(g, 5, 2, 0, &f);
    FlowAim aim;
    const int px = flow_anchor_x(g, 1) + 3;
    const int py = flow_anchor_y(g, 1);
    flow_check(!flow_pixel_ok(g, px, py), "test pixel is off the vouched ground");
    flow_check(flow_lookahead(g, f, px, py, 1, 1, flow_anchor_x(g, 5), flow_anchor_y(g, 2), 24, &aim), "lookahead off the grid");
    flow_check(aim.x == flow_anchor_x(g, 1) && aim.y == flow_anchor_y(g, 1), "off the grid: the aim is the cell's own anchor");
  }
  {
    // A wall goes up across the road after the field was computed. The
    // field of the old grid leads into it, and its road ends there on a
    // cell that is not the goal: the walk says so (dead_end), and from that
    // cell there is no step. A field of the grid as it is has no such end.
    const std::vector<std::string> open = {
        "....................",
        "....................",
        "....................",
        "....................",
        "....................",
    };
    std::vector<std::string> walled = open;
    for (size_t y = 0; y < walled.size() - 1; ++y) walled[y][10] = '#';
    const FlowGrid g0 = flow_grid_from(open);
    const FlowGrid g1 = flow_grid_from(walled);
    FlowField old_f, new_f;
    flow_field_compute(g0, 17, 2, 0, &old_f);
    flow_field_compute(g1, 17, 2, 0, &new_f);
    const int gpx = flow_anchor_x(g1, 17), gpy = flow_anchor_y(g1, 2);
    FlowAim aim;
    // Seen from a few cells before the wall.
    bool ok = flow_lookahead(g1, old_f, flow_anchor_x(g1, 5), flow_anchor_y(g1, 2), 5, 2, gpx, gpy, 24, &aim);
    flow_check(ok && aim.dead_end == 1, "old field: the walk ends at the new wall and says so");
    flow_check(aim.at_goal == 0, "old field: the end of the walk is not the goal");
    // Standing at the wall, on the cell's own anchor: no step.
    ok = flow_lookahead(g1, old_f, flow_anchor_x(g1, 9), flow_anchor_y(g1, 2), 9, 2, gpx, gpy, 24, &aim);
    flow_check(!ok && aim.dead_end == 1, "old field: no step at the wall, and the walk says why");
    // The field of the grid as it is: a walk from every cell, with no end short of the goal.
    int ends = 0, stuck = 0;
    for (int y = 0; y < g1.h; ++y) {
      for (int x = 0; x < g1.w; ++x) {
        if (!flow_stand(g1, x, y) || (x == 17 && y == 2)) continue;
        const bool step = flow_lookahead(g1, new_f, flow_anchor_x(g1, x), flow_anchor_y(g1, y), x, y, gpx, gpy, 64, &aim);
        if (aim.dead_end) ++ends;
        if (!step) ++stuck;
      }
    }
    flow_check(ends == 0, "field of the grid as it is: no walk ends short of the goal");
    flow_check(stuck == 0, "field of the grid as it is: a step from every cell");
  }
}

static FlowSelf flow_self_at(float x, float y, float px, float py) {
  FlowSelf me;
  me.x = x;
  me.y = y;
  me.box = {16.0f, 16.0f, 15.0f, 15.0f};
  me.speed = 6.0f;
  me.head_x = px;
  me.head_y = py;
  me.pref_x = px;
  me.pref_y = py;
  me.side = 0;
  me.escape = 0;
  me.off_grid = 0;
  return me;
}

static FlowNeighbor flow_neighbor_at(float x, float y, float vx = 0.0f, float vy = 0.0f, float weight = 1.0f) {
  FlowNeighbor n;
  n.x = x;
  n.y = y;
  n.vx = vx;
  n.vy = vy;
  n.box = {16.0f, 16.0f, 15.0f, 15.0f};
  n.weight = weight;
  n.id = 0;
  return n;
}

// A building goes up or comes down: the grid and the fields are brought up to
// date around it, and have to end up exactly as if worked out from nothing.
static void flow_update_tests() {
  uint32_t rs = 2463534242u;
  auto rnd = [&](int n) {
    rs ^= rs << 13;
    rs ^= rs >> 17;
    rs ^= rs << 5;
    return (int)(rs % (uint32_t)n);
  };
  int bad_clear = 0, bad_nb = 0, bad_comp = 0, bad_field = 0, bad_kept = 0;
  int repaired = 0, gave_up = 0, wholes = 0, updates = 0, split_or_merge = 0, frames = 0, batch_wholes = 0, told_frames = 0;
  FlowGridScratch gs;
  FlowRepair rp;
  for (int round = 0; round < 60; ++round) {
    const int w = 40 + rnd(90), h = 40 + rnd(90);
    FlowGrid g;
    g.w = w;
    g.h = h;
    g.stand.assign((size_t)w * (size_t)h, 1);
    // Terrain: walls with gaps, and scattered blocks.
    std::vector<uint8_t> base((size_t)w * (size_t)h, 1);
    for (int k = 0; k < 6 + rnd(10); ++k) {
      const bool horiz = rnd(2) != 0;
      const int at = 4 + rnd((horiz ? h : w) - 8), from = rnd(horiz ? w : h), len = 6 + rnd(horiz ? w : h), gap = rnd(len), thick = 1 + rnd(3);
      for (int i = from; i < from + len && i < (horiz ? w : h); ++i) {
        if (i >= from + gap && i < from + gap + 3 + rnd(3)) continue;
        for (int t = 0; t < thick; ++t) {
          const int x = horiz ? i : at + t, y = horiz ? at + t : i;
          if (x < w && y < h) base[(size_t)y * (size_t)w + (size_t)x] = 0;
        }
      }
    }
    g.stand = base;
    flow_grid_finish(&g);
    // Buildings, as rectangles of cells on top of the terrain.
    std::vector<FlowCellRect> boxes;
    auto apply = [&](const FlowCellRect& b, std::vector<uint8_t>* stand) {
      for (int y = std::max(b.y0, 0); y <= std::min(b.y1, h - 1); ++y) {
        for (int x = std::max(b.x0, 0); x <= std::min(b.x1, w - 1); ++x) (*stand)[(size_t)y * (size_t)w + (size_t)x] = 0;
      }
    };
    // A few fields to keep up to date.
    std::vector<FlowField> fields;
    for (int k = 0; k < 3; ++k) {
      for (int tries = 0; tries < 50; ++tries) {
        const int gx = rnd(w), gy = rnd(h);
        if (!flow_stand(g, gx, gy)) continue;
        fields.emplace_back();
        flow_field_compute(g, gx, gy, 0, &fields.back());
        break;
      }
    }
    std::vector<std::vector<FlowCellRect>> behind(fields.size());  // changes each field has not been brought through yet
    // Every other round as the engine does it: several changes in a frame,
    // and the components, when they may have split or joined, once after
    // the last of them.
    const bool batched = (round & 1) != 0;
    const bool told = batched || (round & 2) != 0;  // (the other rounds: the update does the whole map itself)
    for (int stepn = 0; stepn < 40; ++stepn) {
      const int comp_n_before = g.comp_n;
      const int n_changes = batched ? 1 + rnd(4) : 1;
      bool comp_stale = false;
      std::vector<FlowCellRect> changed;
      for (int ci = 0; ci < n_changes; ++ci) {
      FlowCellRect b;
      const bool remove = !boxes.empty() && rnd(3) == 0;
      if (remove) {
        const size_t i = (size_t)rnd((int)boxes.size());
        b = boxes[i];
        boxes.erase(boxes.begin() + (long)i);
        for (int y = std::max(b.y0, 0); y <= std::min(b.y1, h - 1); ++y) {
          for (int x = std::max(b.x0, 0); x <= std::min(b.x1, w - 1); ++x) g.stand[(size_t)y * (size_t)w + (size_t)x] = base[(size_t)y * (size_t)w + (size_t)x];
        }
        for (const auto& o : boxes) {
          if (o.x1 >= b.x0 && o.x0 <= b.x1 && o.y1 >= b.y0 && o.y0 <= b.y1) apply(o, &g.stand);
        }
      } else {
        b.x0 = rnd(w) - 2;
        b.y0 = rnd(h) - 2;
        b.x1 = b.x0 + rnd(rnd(4) ? 8 : 30);
        b.y1 = b.y0 + rnd(rnd(4) ? 8 : 30);
        boxes.push_back(b);
        apply(b, &g.stand);
      }
      flow_grid_update(&g, b.x0, b.y0, b.x1, b.y1, &gs, told ? &comp_stale : nullptr);
      ++updates;
      changed.push_back(b);
      }
      if (comp_stale) {
        flow_grid_components(&g);
        ++wholes;
        if (batched) ++batch_wholes;
      }
      ++frames;
      if (told) ++told_frames;
      // The grid, against one finished from nothing.
      FlowGrid fresh;
      fresh.w = w;
      fresh.h = h;
      fresh.stand = g.stand;
      flow_grid_finish(&fresh);
      if (fresh.comp_n != (int)([&] {
            std::vector<int> seen;
            for (int c : g.comp) {
              if (c >= 0 && std::find(seen.begin(), seen.end(), c) == seen.end()) seen.push_back(c);
            }
            return seen.size();
          })()) ++bad_comp;
      std::vector<int> a2b((size_t)g.comp_n + 1, -1), b2a((size_t)fresh.comp_n + 1, -1);
      for (size_t i = 0; i < g.stand.size(); ++i) {
        if (g.clear[i] != fresh.clear[i]) ++bad_clear;
        if (g.nb[i] != fresh.nb[i]) ++bad_nb;
        const int ca = g.comp[i], cb = fresh.comp[i];
        if ((ca < 0) != (cb < 0)) {
          ++bad_comp;
          continue;
        }
        if (ca < 0) continue;
        if (a2b[(size_t)ca] < 0) a2b[(size_t)ca] = cb;
        if (b2a[(size_t)cb] < 0) b2a[(size_t)cb] = ca;
        if (a2b[(size_t)ca] != cb || b2a[(size_t)cb] != ca) ++bad_comp;
      }
      if (fresh.comp_n != comp_n_before) ++split_or_merge;
      // The fields. Some are brought up to date at once, some only after
      // several changes.
      for (size_t fi = 0; fi < fields.size(); ++fi) {
        behind[fi].insert(behind[fi].end(), changed.begin(), changed.end());
        if (rnd(3) == 0 && stepn != 39) continue;
        FlowField& f = fields[fi];
        const std::vector<uint32_t> before = f.cost;
        const bool tight = rnd(5) == 0;
        const bool ok = flow_field_repair(g, &f, behind[fi].data(), (int)behind[fi].size(), tight ? 30 + (size_t)rnd(200) : (size_t)w * (size_t)h * 4, &rp);
        FlowField want;
        if (flow_stand(g, f.gx, f.gy)) flow_field_compute(g, f.gx, f.gy, 0, &want);
        if (ok) {
          ++repaired;
          if (f.cost != want.cost) ++bad_field;
          behind[fi].clear();
        } else {
          ++gave_up;
          if (f.cost != before) ++bad_kept;
          if (!tight && flow_stand(g, f.gx, f.gy)) ++bad_field;  // nothing to give up for
          // As the caller does: afresh, or (the goal is built over) another goal.
          if (!flow_stand(g, f.gx, f.gy)) {
            for (int tries = 0; tries < 500; ++tries) {
              const int gx = rnd(w), gy = rnd(h);
              if (!flow_stand(g, gx, gy)) continue;
              flow_field_compute(g, gx, gy, 0, &f);
              break;
            }
          } else f = want;
          behind[fi].clear();
        }
      }
    }
  }
  flow_check(frames == 2400 && updates > 3600, "grid update test ran");
  flow_check(batch_wholes > 10, "grid update test set has frames that leave the components to the end of the frame");
  flow_check(bad_clear == 0, "clearance after a local update is the clearance of the grid worked out from nothing");
  flow_check(bad_nb == 0, "allowed steps after a local update are those of the grid worked out from nothing");
  flow_check(bad_comp == 0, "components after a local update are those of the grid worked out from nothing");
  flow_check(split_or_merge > 20, "grid update test set has changes that split or join components");
  flow_check(wholes > 0 && wholes < told_frames / 2, "most grid updates stay local");
  flow_check(bad_field == 0, "a field brought up to date is the field computed afresh");
  flow_check(bad_kept == 0, "a field whose update was given up is left as it was");
  flow_check(repaired > 2000 && gave_up > 50, "field update test set has both updates and given-up ones");
}

static void flow_steer_tests() {
  const float horizon = (float)kFlowHorizon;

  // Time to touch.
  {
    const FlowSelf me = flow_self_at(100.0f, 100.0f, 1.0f, 0.0f);
    // Boxes overlap once the centers are 31 apart, so a neighbor 61 to the
    // right is 30 pixels of gap away: 5 frames at 6 px/frame.
    const FlowNeighbor ahead = flow_neighbor_at(161.0f, 100.0f);
    const float t = flow_time_to_touch(me, ahead, 6.0f, 0.0f, horizon);
    flow_check(std::fabs(t - 5.0f) < 0.01f, "head-on time to touch");
    flow_check(flow_time_to_touch(me, ahead, -6.0f, 0.0f, horizon) > horizon, "moving away never touches");
    flow_check(flow_time_to_touch(me, ahead, 0.0f, 6.0f, horizon) > horizon, "moving sideways past a far neighbor");

    // Side by side and touching: sliding along is free, turning in is not.
    const FlowNeighbor beside = flow_neighbor_at(132.0f, 100.0f);
    flow_check(flow_time_to_touch(me, beside, 0.0f, 6.0f, horizon) > horizon, "sliding along a touching neighbor is free");
    flow_check(flow_time_to_touch(me, beside, 6.0f, 0.0f, horizon) < 1.0f, "turning into a touching neighbor hits at once");

    // Same velocity: never closes.
    const FlowNeighbor pace = flow_neighbor_at(161.0f, 100.0f, 6.0f, 0.0f);
    flow_check(flow_time_to_touch(me, pace, 6.0f, 0.0f, horizon) > horizon, "a neighbor moving at the same velocity is never hit");

    // Passing above a neighbor with room to spare.
    const FlowNeighbor low = flow_neighbor_at(161.0f, 140.0f);
    flow_check(flow_time_to_touch(me, low, 6.0f, 0.0f, horizon) > horizon, "passing beside a neighbor that is out of the lane");
  }

  const FlowGrid room = flow_open_room(60, 60);

  // Nothing in the way: straight, no dodge.
  {
    const FlowSelf me = flow_self_at(200.0f, 200.0f, 1.0f, 0.0f);
    const FlowChoice ch = flow_choose(room, me, nullptr, 0);
    flow_check(ch.wait == 0 && ch.side == 0, "free road: go straight");
    flow_check(std::fabs(ch.dx - 1.0f) < 0.001f && std::fabs(ch.dy) < 0.001f, "free road: heading is the preferred one");
  }

  // A parked unit straight ahead with room to swing out: go around it.
  {
    const FlowSelf me = flow_self_at(200.0f, 200.0f, 1.0f, 0.0f);
    const FlowNeighbor nb[1] = {flow_neighbor_at(248.0f, 200.0f)};
    const FlowChoice ch = flow_choose(room, me, nb, 1);
    flow_check(ch.wait == 0 && ch.side != 0, "parked unit ahead: dodge");
    flow_check(ch.dx > 0.1f, "parked unit ahead: still making progress");
  }

  // A parked unit right in front: step sideways rather than wait.
  {
    const FlowSelf me = flow_self_at(200.0f, 200.0f, 1.0f, 0.0f);
    const FlowNeighbor nb[1] = {flow_neighbor_at(240.0f, 200.0f)};
    const FlowChoice ch = flow_choose(room, me, nb, 1);
    flow_check(ch.wait == 0 && ch.side != 0, "parked unit right in front: sidestep");
  }

  // The side taken last time is kept while there is something to dodge.
  {
    FlowSelf me = flow_self_at(200.0f, 200.0f, 1.0f, 0.0f);
    const FlowNeighbor nb[1] = {flow_neighbor_at(240.0f, 200.0f)};
    me.side = 1;
    const FlowChoice a = flow_choose(room, me, nb, 1);
    me.side = -1;
    const FlowChoice b = flow_choose(room, me, nb, 1);
    flow_check(a.side == 1 && b.side == -1, "a symmetric dodge keeps the side taken before");
  }

  // Boxed in by parked units on every heading of the fan: wait.
  {
    const FlowSelf me = flow_self_at(200.0f, 200.0f, 1.0f, 0.0f);
    const FlowNeighbor nb[3] = {flow_neighbor_at(232.0f, 200.0f), flow_neighbor_at(200.0f, 168.0f), flow_neighbor_at(200.0f, 232.0f)};
    const FlowChoice ch = flow_choose(room, me, nb, 3);
    flow_check(ch.wait == 1, "boxed in: wait");
  }

  // A neighbor that has to give way counts for less: push on.
  {
    const FlowSelf me = flow_self_at(200.0f, 200.0f, 1.0f, 0.0f);
    const FlowNeighbor yielding[3] = {flow_neighbor_at(232.0f, 200.0f, 0.0f, 0.0f, 0.4f), flow_neighbor_at(200.0f, 168.0f),
                                      flow_neighbor_at(200.0f, 232.0f)};
    const FlowChoice ch = flow_choose(room, me, yielding, 3);
    flow_check(ch.wait == 0 && ch.side == 0, "a neighbor that gives way does not stop us");
  }

  // A wall beside the unit: the fan never offers a heading into it.
  {
    std::vector<std::string> rows(12, std::string(30, '.'));
    for (int y = 0; y < 4; ++y) {
      rows[(size_t)y] = std::string(30, '#');
    }
    const FlowGrid g = flow_grid_from(rows);
    // Standing on the first open row, heading right, parked unit ahead.
    const float y0 = (float)flow_anchor_y(g, 4);
    const FlowSelf me = flow_self_at(60.0f, y0, 1.0f, 0.0f);
    const FlowNeighbor nb[1] = {flow_neighbor_at(100.0f, y0)};
    const FlowChoice ch = flow_choose(g, me, nb, 1);
    flow_check(ch.wait == 0 && ch.dy > 0.0f, "wall on one side: dodge to the open side");
  }
}

// Follow a detour path cell by cell. True when every step is a legal grid
// step that keeps clear of the blocked cells.
static bool flow_path_is_clear(const FlowDetour& d, const FlowGrid& g) {
  for (size_t k = 0; k + 1 < d.path.size(); ++k) {
    int ax = 0, ay = 0, bx = 0, by = 0;
    flow_detour_path_cell(d, k, &ax, &ay);
    flow_detour_path_cell(d, k + 1, &bx, &by);
    if (std::abs(bx - ax) > 1 || std::abs(by - ay) > 1) {
      return false;
    }
    if (!flow_detour_step_ok(d, g, ax, ay, bx - ax, by - ay)) {
      return false;
    }
  }
  return true;
}

static void flow_detour_tests() {
  const int dims[4] = {16, 16, 15, 15};
  const FlowGrid g = flow_open_room(120, 120);
  FlowField f;
  flow_field_compute(g, 100, 60, 0, &f);

  // Blocking: a unit of our size overlaps the box on these cells and no others.
  {
    FlowDetour d;
    flow_detour_begin(&d, 60, 60);
    // A 32x32 unit centered on the anchor of cell (60,60).
    const int cx = flow_anchor_x(g, 60);
    const int cy = flow_anchor_y(g, 60);
    flow_detour_block(&d, g, dims, FlowRect{cx - 16, cy - 16, cx + 15, cy + 15});
    flow_check(flow_detour_occ(d, 60, 60), "the blocker's own cell is blocked");
    flow_check(flow_detour_occ(d, 63, 60), "a cell 24px away still overlaps a 32px box");
    flow_check(!flow_detour_occ(d, 64, 60), "a cell 32px away is side by side: free");
    flow_check(!flow_detour_occ(d, 56, 60), "a cell 32px to the left is free");
    flow_check(flow_detour_occ(d, 57, 57), "a diagonal cell that overlaps is blocked");
    flow_check(!flow_detour_occ(d, 300, 300), "outside the window counts as free");
    flow_check(!flow_detour_pixel_ok(d, g, cx + 20, cy), "a pixel next to a blocked cell is not vouched for");
    flow_check(flow_detour_pixel_ok(d, g, cx + 32, cy), "a pixel side by side is fine");
  }

  // Straight walks past a blocker are exact to the pixel.
  {
    FlowDetour d;
    flow_detour_begin(&d, 60, 60);
    const int cx = flow_anchor_x(g, 60);
    const int cy = flow_anchor_y(g, 60);
    flow_detour_block(&d, g, dims, FlowRect{cx - 16, cy - 16, cx + 15, cy + 15});
    flow_check(!flow_detour_los(d, g, cx - 60, cy, cx + 60, cy), "los: a walk through the blocker");
    flow_check(!flow_detour_los(d, g, cx - 60, cy + 31, cx + 60, cy + 31), "los: a walk that overlaps it by one pixel");
    flow_check(flow_detour_los(d, g, cx - 60, cy + 32, cx + 60, cy + 32), "los: a walk that brushes past it");
    flow_check(!flow_detour_los(d, g, cx - 60, cy - 20, cx + 20, cy + 60), "los: a slanted walk that clips its corner");
    flow_check(flow_detour_los(d, g, cx - 60, cy + 4, cx + 4, cy + 68), "los: a slanted walk that clears the corner");
    flow_check(flow_detour_los(d, g, cx + 20, cy, cx + 60, cy), "los: a walker that overlaps it already may walk out");
    flow_check(!flow_detour_los(d, g, cx + 40, cy, cx + 20, cy), "los: but not in");
  }

  // Where a plan starts. A walker beside a blocker, three pixels off the
  // anchors: the anchor of its own cell is under the blocker, so the plan
  // starts on the anchor it can walk to.
  {
    FlowDetour d;
    flow_detour_begin(&d, 60, 60);
    const int cx = flow_anchor_x(g, 60);
    const int cy = flow_anchor_y(g, 60);
    flow_detour_block(&d, g, dims, FlowRect{cx + 3 - 16, cy - 16, cx + 3 + 15, cy + 15});
    flow_check(flow_detour_occ(d, 64, 60) && !flow_detour_occ(d, 65, 60), "start: the blocker covers cell 64, not 65");
    flow_check(flow_detour_pixel_ok(d, g, cx + 35, cy), "start: the walker touches the blocker, no more");
    int sx = 0, sy = 0;
    flow_check(flow_detour_start(d, g, cx + 35, cy, &sx, &sy) && sx == 65 && sy == 60, "start: the anchor away from the blocker");
    flow_check(flow_detour_start(d, g, cx + 33, cy, &sx, &sy) && sx == 65 && sy == 60, "start: overlapping the blocker, the way out of it");
    flow_check(flow_detour_start(d, g, cx + 40, cy, &sx, &sy) && sx == 65 && sy == 60, "start: on an anchor, that cell");
    flow_check(flow_detour_start(d, g, cx + 37, cy + 5, &sx, &sy) && sx == 65 && sy == 61, "start: the nearest of the anchors around");
    // The plan from there: the first leg is that anchor, never the one
    // under the blocker.
    flow_check(flow_detour_search(
                   &d, g, 65, 60, 2500, [&](int x, int y) { return flow_octile(x - 50, y - 60); },
                   [&](int x, int y, uint32_t) { return x == 50 && y == 60; }, [](int, int, uint32_t) { return false; }),
               "start: a way round the blocker exists");
    int ax = 0, ay = 0, at_end = 0;
    flow_check(flow_detour_aim(d, g, cx + 35, cy, -1, -1, &ax, &ay, &at_end), "start: there is a first leg");
    flow_check(flow_detour_los(d, g, cx + 35, cy, ax, ay), "start: the first leg can be walked");
    flow_check(ax >= cx + 35, "start: the first leg does not lead into the blocker");
  }

  // Wedged between two blockers with a few pixels to spare, off the anchors:
  // no anchor can be walked to, and there is no plan to make.
  {
    FlowDetour d;
    flow_detour_begin(&d, 60, 60);
    const int cx = flow_anchor_x(g, 60);
    const int cy = flow_anchor_y(g, 60);
    flow_detour_block(&d, g, dims, FlowRect{cx - 30 - 16, cy - 16, cx - 30 + 15, cy + 15});
    flow_detour_block(&d, g, dims, FlowRect{cx + 37 - 16, cy - 16, cx + 37 + 15, cy + 15});
    flow_check(flow_detour_pixel_ok(d, g, cx + 3, cy), "wedged: the walker fits between them");
    int sx = 0, sy = 0;
    flow_check(!flow_detour_start(d, g, cx + 3, cy, &sx, &sy), "wedged: no anchor to start from");
  }

  // Nothing in the way: the search runs straight down the field.
  {
    FlowDetour d;
    flow_detour_begin(&d, 40, 60);
    flow_check(flow_detour_field(&d, g, f, 40, 60, 200, 2500), "open room: a detour exists");
    flow_check(d.expanded < 40, "open room: the search does not fan out");
    flow_check(d.path.size() == 21, "open room: twenty straight steps gain 200");
    int ex = 0, ey = 0;
    flow_detour_path_cell(d, d.path.size() - 1, &ex, &ey);
    flow_check(ex == 60 && ey == 60, "open room: the path ends 20 cells closer");
  }

  // A row of parked units across the straight line: go around the end.
  {
    FlowDetour d;
    flow_detour_begin(&d, 40, 60);
    for (int i = -3; i <= 3; ++i) {
      const int cx = flow_anchor_x(g, 46);
      const int cy = flow_anchor_y(g, 60 + i * 4);
      flow_detour_block(&d, g, dims, FlowRect{cx - 16, cy - 16, cx + 15, cy + 15});
    }
    flow_check(flow_detour_field(&d, g, f, 40, 60, 200, 2500), "wall of units: a detour exists");
    flow_check(flow_path_is_clear(d, g), "wall of units: the path never crosses a blocked cell");
    int ax = 0, ay = 0, at_end = 0;
    const int px = flow_anchor_x(g, 40);
    const int py = flow_anchor_y(g, 60);
    flow_check(flow_detour_aim(d, g, px, py, -1, -1, &ax, &ay, &at_end), "wall of units: there is an aim point");
    flow_check(flow_detour_los(d, g, px, py, ax, ay), "wall of units: the aim is a clear straight walk");
    flow_check(std::abs(ay - py) > 80, "wall of units: the aim swings around the end of the row");
    flow_check(at_end == 0, "wall of units: the first leg does not reach the end");
  }

  // Boxed in: no way out, the search says so.
  {
    FlowDetour d;
    flow_detour_begin(&d, 40, 60);
    const int cx = flow_anchor_x(g, 40);
    const int cy = flow_anchor_y(g, 60);
    flow_detour_block(&d, g, dims, FlowRect{cx - 48, cy - 48, cx + 47, cy - 33});
    flow_detour_block(&d, g, dims, FlowRect{cx - 48, cy + 32, cx + 47, cy + 47});
    flow_detour_block(&d, g, dims, FlowRect{cx - 48, cy - 48, cx - 33, cy + 47});
    flow_detour_block(&d, g, dims, FlowRect{cx + 32, cy - 48, cx + 47, cy + 47});
    flow_check(!flow_detour_field(&d, g, f, 40, 60, 200, 2500), "boxed in: no detour");
    flow_check(d.expanded < 50, "boxed in: the search gives up at once");
  }

  // Looking for a place to stop: the goal is taken, the nearest free cell
  // that can be reached is offered instead.
  {
    FlowDetour d;
    flow_detour_begin(&d, 40, 60);
    const int gx = 50;
    const int gy = 60;
    const int cx = flow_anchor_x(g, gx);
    const int cy = flow_anchor_y(g, gy);
    flow_detour_block(&d, g, dims, FlowRect{cx - 16, cy - 16, cx + 15, cy + 15});
    uint32_t best_h = kFlowInf;
    int bx = -1, by = -1;
    const bool found = flow_detour_search(
        &d, g, 40, 60, 1200, [&](int x, int y) { return flow_octile(x - gx, y - gy); },
        [&](int, int, uint32_t) { return false; },
        [&](int x, int y, uint32_t h) {
          if (h >= best_h) {
            return false;
          }
          best_h = h;
          bx = x;
          by = y;
          return true;
        });
    flow_check(found, "goal taken: a place to stop is found");
    flow_check(!flow_detour_occ(d, bx, by), "goal taken: the place is free");
    flow_check(best_h == 40, "goal taken: the place is right beside the parked unit");
    int ex = 0, ey = 0;
    flow_detour_path_cell(d, d.path.size() - 1, &ex, &ey);
    flow_check(ex == bx && ey == by, "goal taken: the path leads to that place");
  }
}

static void flow_plug_tests() {
  // A unit 32px wide on 8px cells denies three cells each way to the next.
  const int dims[4] = {15, 15, 16, 16};
  FlowDetour d;
  // Open room: stopping anywhere in the middle cuts nothing.
  {
    const FlowGrid g = flow_open_room(40, 40);
    flow_detour_begin(&d, 20, 20);
    flow_check(!flow_detour_plugs(d, g, dims, 20, 20, nullptr, 0), "open room: a stopped unit plugs nothing");
    flow_check(!flow_detour_plugs(d, g, dims, 0, 20, nullptr, 0), "open room: nor does one against the wall");
  }
  // Corridor one cell wide between two rooms.
  {
    std::vector<std::string> rows(40, std::string(40, '.'));
    for (int y = 15; y < 25; ++y) rows[(size_t)y] = std::string(20, '#') + "." + std::string(19, '#');
    const FlowGrid g = flow_grid_from(rows);
    flow_detour_begin(&d, 20, 20);
    flow_check(flow_detour_plugs(d, g, dims, 20, 20, nullptr, 0), "corridor: a unit stopped inside plugs it");
    flow_check(flow_detour_plugs(d, g, dims, 20, 26, nullptr, 0), "corridor: so does one stopped on its mouth");
    flow_check(flow_detour_plugs(d, g, dims, 22, 26, nullptr, 0), "corridor: and one beside the mouth, still covering it");
    flow_check(!flow_detour_plugs(d, g, dims, 25, 26, nullptr, 0), "corridor: four cells to the side the mouth stays open");
    flow_check(!flow_detour_plugs(d, g, dims, 20, 32, nullptr, 0), "corridor: further into the room nothing is cut");
  }
  // A claimed spot eight cells from the map edge leaves a gap one unit can
  // stop in. Stopping against the edge closes it; one cell off the edge
  // leaves a column to walk through.
  {
    const FlowGrid g = flow_open_room(40, 40);
    flow_detour_begin(&d, 20, 20);
    // Claim centered on cell (8,20): anchor pixel (68,164).
    const FlowRect claim[1] = {FlowRect{68 - 15, 164 - 15, 68 + 16, 164 + 16}};
    flow_check(!flow_detour_plugs(d, g, dims, 20, 20, claim, 1), "claim far away: nothing is cut");
    flow_check(flow_detour_plugs(d, g, dims, 3, 20, claim, 1), "between a claim and the edge: the last gap");
    flow_check(!flow_detour_plugs(d, g, dims, 4, 20, claim, 1), "one cell off the edge: a column stays open");
    flow_check(!flow_detour_plugs(d, g, dims, 12, 20, claim, 1), "on the open side of the claim: nothing is cut");
  }
}

static void flow_push_tests() {
  const FlowBox box = {16.0f, 16.0f, 15.0f, 15.0f};

  // The ground a walking box takes: exact for boxes, on every side.
  {
    const FlowSweep s = {150.0f, 200.0f, 1.0f, 0.0f, 64.0f, box};
    flow_check(flow_sweep_hits(s, box, 200.0f, 206.0f, 0.0f), "sweep: a unit on the line ahead is in the way");
    flow_check(flow_sweep_hits(s, box, 200.0f, 231.0f, 0.0f), "sweep: boxes that would touch by one pixel row");
    flow_check(!flow_sweep_hits(s, box, 200.0f, 232.0f, 0.0f), "sweep: side by side, one pixel clear");
    flow_check(flow_sweep_hits(s, box, 200.0f, 232.0f, 1.0f), "sweep: one pixel clear is inside a margin of one");
    flow_check(!flow_sweep_hits(s, box, 118.0f, 200.0f, 0.0f), "sweep: behind the unit asking");
    flow_check(flow_sweep_hits(s, box, 245.0f, 200.0f, 0.0f), "sweep: at the end of the walk, still touched");
    flow_check(!flow_sweep_hits(s, box, 246.0f, 200.0f, 0.0f), "sweep: past the end of the walk");
  }

  // Across a diagonal a box is wider than across an axis. Two boxes side by
  // side, the asking one walking down-left: the corner of the other is in
  // its way although its center is 42 pixels from the line.
  {
    const FlowBox dragoon = {15.0f, 15.0f, 16.0f, 16.0f};
    const FlowSweep s = {1568.0f, 1295.0f, -0.73f, 0.69f, 23.0f, dragoon};
    flow_check(flow_sweep_hits(s, dragoon, 1536.0f, 1268.0f, 0.0f), "sweep: a corner in the way of a diagonal walk");
    flow_check(!flow_sweep_hits(s, dragoon, 1536.0f, 1262.0f, 0.0f), "sweep: the same corner, six pixels further off");
  }

  // A walk of one pixel takes one pixel more than the box.
  {
    const FlowBox marine = {8.0f, 9.0f, 8.0f, 10.0f};
    const FlowBox dragoon = {15.0f, 15.0f, 16.0f, 16.0f};
    const FlowSweep s = {2679.0f, 1841.0f, 1.0f, 0.0f, 1.0f, marine};
    flow_check(flow_sweep_hits(s, dragoon, 2703.0f, 1830.0f, 0.0f), "sweep: one pixel of walk, a unit touching that side");
    flow_check(!flow_sweep_hits(s, dragoon, 2704.0f, 1830.0f, 0.0f), "sweep: one pixel of walk, a unit one pixel further");
    flow_check(!flow_sweep_hits(s, dragoon, 2703.0f, 1815.0f, 0.0f), "sweep: one pixel of walk, a unit above it");
  }

  const int dims[4] = {16, 16, 15, 15};
  auto block_asker = [&](FlowDetour* d, const FlowGrid& g, const FlowSweep& s, int ucx, int ucy) {
    flow_detour_block(d, g, dims, FlowRect{(int)s.x - 16, (int)s.y - 16, (int)s.x + 15, (int)s.y + 15});
    (void)ucx;
    (void)ucy;
  };

  // Open ground: the shortest walk out of the way is to the side.
  {
    const FlowGrid g = flow_open_room(60, 60);
    FlowDetour d;
    const int ucx = 30, ucy = 30;
    const FlowSweep s = {(float)flow_anchor_x(g, 24), (float)flow_anchor_y(g, 30) - 6.0f, 1.0f, 0.0f, 64.0f, box};
    flow_detour_begin(&d, ucx, ucy);
    block_asker(&d, g, s, ucx, ucy);
    bool retreat = true;
    const bool ok = flow_detour_yield(&d, g, ucx, ucy, s, box, 3.0f, 600, &retreat);
    int ex = 0, ey = 0;
    if (ok) flow_detour_path_cell(d, d.path.size() - 1, &ex, &ey);
    flow_check(ok && !retreat && ex == ucx && ey > ucy, "yield in the open: straight out to the nearer side");
    flow_check(ok && !flow_sweep_hits(s, box, (float)flow_anchor_x(g, ex), (float)flow_anchor_y(g, ey), 3.0f),
               "yield in the open: the end of the walk is clear of the sweep");
    flow_check(ok && d.path.size() <= 5, "yield in the open: a few cells, not a tour");
  }

  // A corridor one unit wide has no side: the way out is ahead of the unit
  // asking, past the end of its walk. Never back through it.
  {
    std::vector<std::string> rows(9, std::string(60, '#'));
    rows[4] = std::string(60, '.');
    const FlowGrid g = flow_grid_from(rows);
    FlowDetour d;
    const int ucx = 20, ucy = 4;
    const FlowSweep s = {(float)flow_anchor_x(g, 14), (float)flow_anchor_y(g, 4), 1.0f, 0.0f, 64.0f, box};
    flow_detour_begin(&d, ucx, ucy);
    block_asker(&d, g, s, ucx, ucy);
    bool retreat = true;
    const bool ok = flow_detour_yield(&d, g, ucx, ucy, s, box, 3.0f, 600, &retreat);
    int ex = 0, ey = 0;
    if (ok) flow_detour_path_cell(d, d.path.size() - 1, &ex, &ey);
    flow_check(ok && !retreat && ey == 4 && flow_anchor_x(g, ex) > flow_anchor_x(g, 14) + 64 + 31, "yield in a corridor: on, past the end of the asker's walk");
  }

  // The corridor ends before the asking unit's walk does. No ground is
  // clear of the sweep: back off as far as the corridor goes. At its very
  // end there is nowhere left to go.
  {
    std::vector<std::string> rows(9, std::string(60, '#'));
    rows[4] = "#......................#####################################";
    const FlowGrid g = flow_grid_from(rows);
    FlowDetour d;
    const FlowSweep s = {(float)flow_anchor_x(g, 14), (float)flow_anchor_y(g, 4), 1.0f, 0.0f, 64.0f, box};
    flow_detour_begin(&d, 19, 4);
    block_asker(&d, g, s, 19, 4);
    bool retreat = false;
    const bool ok = flow_detour_yield(&d, g, 19, 4, s, box, 3.0f, 600, &retreat);
    int ex = 0, ey = 0;
    if (ok) flow_detour_path_cell(d, d.path.size() - 1, &ex, &ey);
    flow_check(ok && retreat && ex == 22 && ey == 4, "yield in a dead end: back off to the end of it");
    flow_detour_begin(&d, 22, 4);
    block_asker(&d, g, s, 22, 4);
    flow_check(!flow_detour_yield(&d, g, 22, 4, s, box, 3.0f, 600, &retreat), "yield at the end of a dead end: nowhere to go");
  }

  // Blockers of a heading.
  {
    const FlowSelf me = flow_self_at(200.0f, 200.0f, 1.0f, 0.0f);
    FlowNeighbor nb[3] = {flow_neighbor_at(236.0f, 200.0f), flow_neighbor_at(200.0f, 300.0f), flow_neighbor_at(160.0f, 200.0f)};
    nb[0].id = 7;
    nb[1].id = 8;
    nb[2].id = 9;
    int ids[4] = {0, 0, 0, 0};
    const int n = flow_blockers(me, nb, 3, 1.0f, 0.0f, 2.0f, ids, 4);
    flow_check(n == 1 && ids[0] == 7, "blockers: only the unit straight ahead and close");
  }

  // The aim point is two pixels away and a unit stands a little past it.
  // Walking on in that heading would run into it; walking to the aim does not.
  {
    FlowSelf me = flow_self_at(200.0f, 200.0f, 1.0f, 0.0f);
    const FlowNeighbor nb[1] = {flow_neighbor_at(236.0f, 200.0f)};
    const FlowGrid g = flow_open_room(60, 60);
    FlowChoice far_aim = flow_choose(g, me, nb, 1);
    flow_check(far_aim.wait || far_aim.side != 0, "aim far behind a standing unit: not straight on");
    me.reach = 2.0f / me.speed;
    FlowChoice near_aim = flow_choose(g, me, nb, 1);
    flow_check(!near_aim.wait && near_aim.side == 0, "aim just ahead of a standing unit: walk to it");
  }
}

int run_flow_tests() {
  g_flow_fails = 0;
  flow_grid_tests();
  flow_field_tests();
  flow_update_tests();
  flow_steer_tests();
  flow_detour_tests();
  flow_plug_tests();
  flow_push_tests();
  return g_flow_fails;
}
