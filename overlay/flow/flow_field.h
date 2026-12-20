#pragma once

// Cost-to-goal field over a FlowGrid. Engine-free.
//
// One field answers "how far is the goal from here" for every cell at once,
// so any number of units can share it and each one walks downhill from
// wherever it stands. Costs are 10 per straight cell and 14 per diagonal,
// plus a small surcharge next to walls so the cheap line runs off the wall.

#include "flow_grid.h"

#include <cstdint>
#include <vector>

enum : uint32_t { kFlowInf = 0xffffffffu };
enum { kFlowStraight = 10, kFlowDiagonal = 14 };

struct FlowField {
  int gx = -1;  // goal cell
  int gy = -1;
  uint32_t grid_version = 0;
  uint32_t max_cost = 0;  // 0 = whole component
  int x0 = 0;             // covered cell rect
  int y0 = 0;
  int w = 0;
  int h = 0;
  std::vector<uint32_t> cost;
  uint64_t last_use = 0;
  // Kept by the caller: the longest road any unit walking down this field
  // had left when it set out, and the last frame a unit walked down it.
  mutable uint32_t rear_max = 0;
  mutable int rear_frame = -1000000;
  // Kept by the caller, for a field computed with closed cells: the frame it
  // was computed on.
  int built_frame = -1000000;
};

inline uint32_t flow_cost(const FlowField& f, int cx, int cy) {
  const int x = cx - f.x0;
  const int y = cy - f.y0;
  if (x < 0 || y < 0 || x >= f.w || y >= f.h) return kFlowInf;
  return f.cost[(size_t)y * (size_t)f.w + (size_t)x];
}

// Cost of a cell, or when the cell itself has none (a field computed with
// closed cells, and the unit stands beside what closed them) the cost by way
// of its cheapest neighbor.
inline uint32_t flow_cost_near(const FlowGrid& g, const FlowField& f, int cx, int cy) {
  const uint32_t c = flow_cost(f, cx, cy);
  if (c != kFlowInf) return c;
  uint32_t best = kFlowInf;
  for (int k = 0; k < 8; ++k) {
    if (!flow_step_ok(g, cx, cy, kFlowDx[k], kFlowDy[k])) continue;
    const uint32_t n = flow_cost(f, cx + kFlowDx[k], cy + kFlowDy[k]);
    if (n == kFlowInf) continue;
    const uint32_t via = n + (uint32_t)(k >= 4 ? kFlowDiagonal : kFlowStraight);
    if (via < best) best = via;
  }
  return best;
}

// Extra cost for leaving a cell this close to a wall.
inline int flow_wall_surcharge(int clear_cells) {
  if (clear_cells <= 1) return 6;
  if (clear_cells == 2) return 3;
  if (clear_cells == 3) return 1;
  return 0;
}

// Dijkstra from the goal outward with bucketed distances (Dial). Edge costs
// are small integers, so a ring of buckets replaces the heap. max_cost 0 =
// everything the goal connects to.
//
// `closed` (one byte per cell, may be null) closes cells on top of the grid:
// where units stand that are not going to move. The field then leads around
// them, however far that is, and a cell they cut off from the goal has no
// cost. The goal's own cell is never closed.
inline void flow_field_compute(const FlowGrid& g, int gx, int gy, uint32_t max_cost, FlowField* out, const uint8_t* closed = nullptr) {
  out->gx = gx;
  out->gy = gy;
  out->grid_version = g.version;
  out->max_cost = max_cost;
  out->x0 = out->y0 = out->w = out->h = 0;
  out->cost.clear();
  if (!flow_stand(g, gx, gy)) return;

  const int w = g.w;
  const int h = g.h;
  out->w = w;
  out->h = h;
  out->cost.assign((size_t)w * (size_t)h, kFlowInf);
  uint32_t* cost = out->cost.data();
  const uint8_t* clear = g.clear.data();
  const uint8_t* nb = g.nb.data();

  // Cost of stepping onto a cell, by its clearance (4 = 4 or more).
  int step[8][5];
  int off[8];
  for (int k = 0; k < 8; ++k) {
    off[k] = kFlowDy[k] * w + kFlowDx[k];
    for (int c = 0; c < 5; ++c) {
      const int sur = flow_wall_surcharge(c);
      step[k][c] = k >= 4 ? kFlowDiagonal + sur * 14 / 10 : kFlowStraight + sur;
    }
  }

  enum { NB = 32 };  // more than the dearest step
  static std::vector<int> buckets[NB];
  for (auto& b : buckets) b.clear();
  const int gi = gy * w + gx;
  cost[gi] = 0;
  buckets[0].push_back(gi);
  size_t pending = 1;
  for (uint32_t d = 0; pending > 0; ++d) {
    if (max_cost && d > max_cost) break;
    std::vector<int>& b = buckets[d % NB];
    const size_t bn = b.size();
    for (size_t bi = 0; bi < bn; ++bi) {
      const int c = b[bi];
      if (cost[c] != d) continue;
      const int m = nb[c];
      for (int k = 0; k < 8; ++k) {
        if (!(m >> k & 1)) continue;
        const int ni = c + off[k];
        if (closed) {
          if (closed[ni]) continue;
          // A diagonal step does not cut the corner of a closed cell.
          if (k >= 4 && (closed[c + kFlowDx[k]] || closed[c + kFlowDy[k] * w])) continue;
        }
        const int cl = clear[ni];
        const uint32_t nd = d + (uint32_t)step[k][cl < 4 ? cl : 4];
        if (nd >= cost[ni]) continue;
        if (max_cost && nd > max_cost) continue;
        cost[ni] = nd;
        buckets[nd % NB].push_back(ni);
        ++pending;
      }
    }
    pending -= bn;
    b.clear();
  }
}

// Cheapest 8-neighbor of a cell. False when no neighbor is cheaper.
inline bool flow_descend(const FlowGrid& g, const FlowField& f, int cx, int cy, int* nx, int* ny) {
  uint32_t best = flow_cost(f, cx, cy);
  bool found = false;
  for (int k = 0; k < 8; ++k) {
    if (!flow_step_ok(g, cx, cy, kFlowDx[k], kFlowDy[k])) continue;
    const uint32_t c = flow_cost(f, cx + kFlowDx[k], cy + kFlowDy[k]);
    if (c < best) {
      best = c;
      *nx = cx + kFlowDx[k];
      *ny = cy + kFlowDy[k];
      found = true;
    }
  }
  return found;
}

struct FlowAim {
  int x = 0;
  int y = 0;
  int at_goal = 0;      // the aim point is the goal itself
  uint32_t cost = kFlowInf;  // field cost where the unit stands
};

// Where to steer from pixel (px,py), standing on cell (cx,cy): walk downhill
// up to max_cells and take the farthest anchor still in a straight walk from
// the unit. That pulls the cell-by-cell staircase into one straight line
// around each corner.
inline bool flow_lookahead(const FlowGrid& g, const FlowField& f, int px, int py, int cx, int cy,
                           int goal_px, int goal_py, int max_cells, FlowAim* aim) {
  aim->at_goal = 0;
  // A closed cell under the unit (see flow_cost_near): the walk starts with
  // the step onto its cheapest neighbor.
  aim->cost = flow_cost_near(g, f, cx, cy);
  if (aim->cost == kFlowInf) return false;
  const int home_x = flow_anchor_x(g, cx);
  const int home_y = flow_anchor_y(g, cy);
  if (!flow_pixel_ok(g, px, py)) {
    // Standing where the grid does not vouch for (pressed into a corner the
    // anchors do not cover). Step onto the cell's own anchor first.
    aim->x = home_x;
    aim->y = home_y;
    return true;
  }
  int ax = px, ay = py;
  int at_goal = 0;
  int x = cx, y = cy;
  for (int i = 0; i < max_cells; ++i) {
    if (x == f.gx && y == f.gy) {
      if (flow_los(g, px, py, goal_px, goal_py)) {
        ax = goal_px;
        ay = goal_py;
        at_goal = 1;
      }
      break;
    }
    int nx = 0, ny = 0;
    if (!flow_descend(g, f, x, y, &nx, &ny)) break;
    x = nx;
    y = ny;
    const int tx = flow_anchor_x(g, x);
    const int ty = flow_anchor_y(g, y);
    if (!flow_los(g, px, py, tx, ty)) {
      if (i == 0) {
        // Not even the next cell is a straight walk away: line up on our own
        // anchor, from where every step to a neighbor cell is.
        ax = home_x;
        ay = home_y;
      }
      break;
    }
    ax = tx;
    ay = ty;
    if (x == f.gx && y == f.gy) {
      if (flow_los(g, px, py, goal_px, goal_py)) {
        ax = goal_px;
        ay = goal_py;
      }
      at_goal = 1;
      break;
    }
  }
  aim->x = ax;
  aim->y = ay;
  aim->at_goal = at_goal;
  return ax != px || ay != py;
}
