#pragma once

// Cost-to-goal field over a FlowGrid. Engine-free.
//
// One field answers "how far is the goal from here" for every cell at once,
// so any number of units can share it and each one walks downhill from
// wherever it stands. Costs are 10 per straight cell and 14 per diagonal,
// plus a small surcharge next to walls so the cheap line runs off the wall.

#include "flow_grid.h"

#include <cstdint>
#include <queue>
#include <utility>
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
  // ... and, when what closes the plain road in front of the unit that asked
  // is a unit that may leave (no enemy's), the frame since which it has been
  // found closed by one every time (-1 = open, or closed by an enemy's).
  int closed_since = -1;
  // Kept by the caller: the grid version for which bringing this field up to
  // date (flow_field_repair) was given up as too much work.
  uint32_t repair_gave_up = 0;
  // Kept by the caller, for the units of one order (given on frame
  // avoid_group) that walk down this field: do they take another road, to
  // stay out of a passage that units of their player come down the other
  // way. 0 = not looked at, 1 = no, 2 = yes. On the field of that other road:
  // the order it was computed for.
  mutable uint32_t avoid_group = 0xffffffffu;
  mutable int avoid_state = 0;
  // The same for another player's units, which are known only as they are
  // seen: the frame the other road was last worked out for the units of
  // avoid_group because of them (-1 = never), and the earliest frame to work
  // one out again.
  mutable int seen_built = -1;
  mutable int seen_next = 0;
  // Kept by the caller, on the field of that other road: the cells of the
  // meeting it was closed around. With them it is worked out again when the
  // grid has changed.
  std::vector<uint32_t> avoid_hit;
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
  // With closed cells: the steps onto one, and the diagonal steps that cut
  // the corner of one, are taken off the grid's list of steps beforehand.
  // (Looked up step by step they made the field half as dear again.)
  static std::vector<uint8_t> open_nb;
  if (closed) {
    open_nb = g.nb;
    for (int y = 0; y < h; ++y) {
      const uint8_t* row = closed + (size_t)y * (size_t)w;
      for (int x = 0; x < w; ++x) {
        if (!row[x]) continue;
        for (int k = 0; k < 8; ++k) {
          const int dx = kFlowDx[k], dy = kFlowDy[k];
          auto take = [&](int px, int py) {
            if (px >= 0 && py >= 0 && px < w && py < h) open_nb[(size_t)py * (size_t)w + (size_t)px] &= (uint8_t)~(1 << k);
          };
          take(x - dx, y - dy);
          if (k >= 4) {
            take(x - dx, y);
            take(x, y - dy);
          }
        }
      }
    }
    nb = open_nb.data();
  }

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

struct FlowCellRect {
  int x0 = 0, y0 = 0, x1 = -1, y1 = -1;
};

struct FlowRepair {
  std::vector<uint8_t> mark;  // per cell: 1 = waiting to be looked at, 2 = its cost no longer holds
  std::vector<int> touched;   // cells with a mark
  std::vector<int> raised;
  std::vector<std::pair<int, uint32_t>> undo;  // cell, the cost it had
  std::vector<std::pair<uint32_t, int>> heap;
};

// The grid changed inside these rectangles (stand; and with it clearance and
// steps around them) since this field was computed. Bring the field up to
// date: afterwards it holds what flow_field_compute would give on the grid as
// it is now. Only a field of a whole component, computed without closed
// cells.
//
// First the cells whose cost no longer holds are found, cheapest first: a
// cell near the change that no neighbor accounts for any more, then every
// cell that had its cost by way of such a cell. Then those cells, and the
// cells near the change that can now be reached cheaper, are worked out again
// from the cells around them that kept their cost.
//
// False, with the field as it was: this is more than max_work cells' worth
// (a building closed or opened a road half the map uses), or the goal's cell
// is no longer standable. Compute the field afresh then.
inline bool flow_field_repair(const FlowGrid& g, FlowField* f, const FlowCellRect* rects, int n_rects, size_t max_work, FlowRepair* r, size_t* work_done = nullptr) {
  const int w = g.w;
  const int h = g.h;
  if (work_done) *work_done = 0;
  if (f->max_cost != 0 || f->w != w || f->h != h || f->cost.size() != (size_t)w * (size_t)h) return false;
  if (!flow_stand(g, f->gx, f->gy)) return false;
  uint32_t* cost = f->cost.data();
  const uint8_t* clear = g.clear.data();
  const uint8_t* nb = g.nb.data();
  const uint8_t* stand = g.stand.data();
  const int gi = f->gy * w + f->gx;

  int step[8][5];
  int off[8];
  for (int k = 0; k < 8; ++k) {
    off[k] = kFlowDy[k] * w + kFlowDx[k];
    for (int c = 0; c < 5; ++c) {
      const int sur = flow_wall_surcharge(c);
      step[k][c] = k >= 4 ? kFlowDiagonal + sur * 14 / 10 : kFlowStraight + sur;
    }
  }
  if (r->mark.size() != (size_t)w * (size_t)h) r->mark.assign((size_t)w * (size_t)h, 0);
  r->touched.clear();
  r->raised.clear();
  r->undo.clear();
  r->heap.clear();
  auto cmp = [](const std::pair<uint32_t, int>& a, const std::pair<uint32_t, int>& b) { return a > b; };
  auto push = [&](uint32_t d, int c) {
    r->heap.emplace_back(d, c);
    std::push_heap(r->heap.begin(), r->heap.end(), cmp);
  };
  auto pop = [&]() {
    std::pop_heap(r->heap.begin(), r->heap.end(), cmp);
    const std::pair<uint32_t, int> t = r->heap.back();
    r->heap.pop_back();
    return t;
  };
  auto unmark = [&]() {
    for (int c : r->touched) r->mark[(size_t)c] = 0;
    r->touched.clear();
  };
  // What the cells around it make a cell cost. A cell whose own cost no
  // longer holds accounts for nothing.
  auto from_around = [&](int c) {
    uint32_t best = kFlowInf;
    const int m = nb[c];
    const int cl = clear[c] < 4 ? clear[c] : 4;
    for (int k = 0; k < 8; ++k) {
      if (!(m >> k & 1)) continue;
      const int ni = c + off[k];
      if (cost[ni] == kFlowInf || r->mark[(size_t)ni] == 2) continue;
      const uint32_t via = cost[ni] + (uint32_t)step[k][cl];
      if (via < best) best = via;
    }
    return best;
  };

  // The cells near the change: clearance below 4 is what a step's cost goes
  // by, and it changes up to three cells from a cell that changed.
  size_t work = 0;
  for (int i = 0; i < n_rects; ++i) {
    const int x0 = std::max(rects[i].x0 - 3, 0), y0 = std::max(rects[i].y0 - 3, 0);
    const int x1 = std::min(rects[i].x1 + 3, w - 1), y1 = std::min(rects[i].y1 + 3, h - 1);
    for (int y = y0; y <= y1; ++y) {
      for (int x = x0; x <= x1; ++x) {
        const int c = y * w + x;
        if (r->mark[(size_t)c]) continue;
        r->mark[(size_t)c] = 1;
        r->touched.push_back(c);
        if (cost[c] != kFlowInf) push(cost[c], c);
      }
    }
  }
  const size_t near_n = r->touched.size();
  work += near_n;
  bool ok = work <= max_work;
  while (ok && !r->heap.empty()) {
    const std::pair<uint32_t, int> t = pop();
    const int c = t.second;
    if (r->mark[(size_t)c] != 1) continue;
    ++work;
    if (c == gi) continue;  // the goal holds its 0
    if (stand[c] && from_around(c) <= cost[c]) continue;  // holds (or there is a cheaper way now: that is for below)
    r->mark[(size_t)c] = 2;
    r->raised.push_back(c);
    if (r->raised.size() + near_n > max_work) {
      ok = false;
      break;
    }
    // Whatever had its cost by way of this cell is dearer than it.
    const int cx = c % w, cy = c / w;
    for (int k = 0; k < 8; ++k) {
      const int px = cx + kFlowDx[k], py = cy + kFlowDy[k];
      if (px < 0 || py < 0 || px >= w || py >= h) continue;
      const int ni = c + off[k];
      if (r->mark[(size_t)ni] || cost[ni] == kFlowInf || cost[ni] <= cost[c]) continue;
      r->mark[(size_t)ni] = 1;
      r->touched.push_back(ni);
      push(cost[ni], ni);
    }
  }
  if (!ok) {
    unmark();
    r->heap.clear();
    if (work_done) *work_done = work;
    return false;
  }

  // Work them out again.
  r->heap.clear();
  auto set_cost = [&](int c, uint32_t d) {
    r->undo.emplace_back(c, cost[c]);
    cost[c] = d;
  };
  for (int c : r->raised) set_cost(c, kFlowInf);
  for (int c : r->raised) r->mark[(size_t)c] = 3;  // (its neighbors count again: they hold what they will keep or better)
  for (size_t i = 0; i < r->touched.size(); ++i) {
    const int c = r->touched[i];
    const bool raised = r->mark[(size_t)c] == 3;
    if (!raised && i >= near_n) continue;  // looked at and found to hold
    if (!stand[c] || c == gi) continue;
    const uint32_t d = from_around(c);
    if (d < cost[c]) {
      set_cost(c, d);
      push(d, c);
    }
  }
  const size_t max_settle = max_work * 4;
  size_t settled = 0;
  while (ok && !r->heap.empty()) {
    const std::pair<uint32_t, int> t = pop();
    const int c = t.second;
    if (cost[c] != t.first) continue;
    if (++settled > max_settle) {
      ok = false;
      break;
    }
    const int m = nb[c];
    for (int k = 0; k < 8; ++k) {
      if (!(m >> k & 1)) continue;
      const int ni = c + off[k];
      const int cl = clear[ni];
      const uint32_t nd = t.first + (uint32_t)step[k][cl < 4 ? cl : 4];
      if (nd >= cost[ni]) continue;
      set_cost(ni, nd);
      push(nd, ni);
    }
  }
  work += settled;
  if (work_done) *work_done = work;
  unmark();
  r->heap.clear();
  if (!ok) {
    for (size_t i = r->undo.size(); i-- > 0;) cost[r->undo[i].first] = r->undo[i].second;
    r->undo.clear();
    return false;
  }
  r->undo.clear();
  f->grid_version = g.version;
  return true;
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
  // The walk downhill ended on a cell that is not the goal. A field of the
  // grid as it is has no such cell: this one is of an older grid, and what
  // has been built since stands on its road.
  int dead_end = 0;
};

// Where to steer from pixel (px,py), standing on cell (cx,cy): walk downhill
// up to max_cells and take the farthest anchor still in a straight walk from
// the unit. That pulls the cell-by-cell staircase into one straight line
// around each corner.
inline bool flow_lookahead(const FlowGrid& g, const FlowField& f, int px, int py, int cx, int cy,
                           int goal_px, int goal_py, int max_cells, FlowAim* aim) {
  aim->at_goal = 0;
  aim->dead_end = 0;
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
    if (!flow_descend(g, f, x, y, &nx, &ny)) {
      aim->dead_end = 1;
      break;
    }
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
