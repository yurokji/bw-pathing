#pragma once

// Local replanning around units that are not going to move. Engine-free.
//
// The cost field knows terrain and buildings, not units. A unit that is
// walking is handled frame by frame in flow_steer.h. A unit that is parked,
// or stuck in a jam, is a wall for now: steering alone would press against
// it. This file searches a small window around the walker for a way past
// such units, with the cost field as the measure of "past".
//
// The search is A* over the same grid cells and the same step costs as the
// field, so with nothing in the way it walks straight down the field.

#include "flow_field.h"
#include "flow_grid.h"
#include "flow_steer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <vector>

struct FlowRect {
  int l, t, r, b;  // inclusive pixel box
};

struct FlowDetour {
  enum { kSide = 97, kHalf = 48 };  // window of 97x97 cells around the walker
  int x0 = 0;                       // cell of the window's top-left corner
  int y0 = 0;
  std::vector<uint8_t> occ;         // 1 = standing here would overlap a blocker
  std::vector<FlowRect> boxes;      // the blockers, each grown by the walker's extents:
                                    //   a walker whose center is inside one overlaps it
  std::vector<uint32_t> gcost;
  std::vector<uint32_t> seen;       // generation stamp for gcost / from / closed
  std::vector<uint8_t> from;        // step index that led here
  std::vector<uint8_t> closed;
  uint32_t gen = 0;
  std::vector<uint64_t> heap;
  std::vector<int> path;            // window cell indices, start first
  int expanded = 0;
};

inline int flow_detour_index(const FlowDetour& d, int cx, int cy) {
  const int x = cx - d.x0;
  const int y = cy - d.y0;
  if (x < 0 || y < 0 || x >= FlowDetour::kSide || y >= FlowDetour::kSide) return -1;
  return y * FlowDetour::kSide + x;
}

// Start a window centered on a cell, with nothing blocked.
inline void flow_detour_begin(FlowDetour* d, int center_cx, int center_cy) {
  const size_t n = (size_t)FlowDetour::kSide * (size_t)FlowDetour::kSide;
  d->x0 = center_cx - FlowDetour::kHalf;
  d->y0 = center_cy - FlowDetour::kHalf;
  d->occ.assign(n, 0);
  if (d->gcost.size() != n) {
    d->gcost.assign(n, 0);
    d->seen.assign(n, 0);
    d->from.assign(n, 0);
    d->closed.assign(n, 0);
    d->gen = 0;
  }
  d->boxes.clear();
  d->path.clear();
  d->expanded = 0;
}

// Add a blocker: a unit with these extents (left, up, right, down from its
// center) must not overlap `box`. Exact to the pixel: boxes that touch do not
// overlap.
inline void flow_detour_block(FlowDetour* d, const FlowGrid& g, const int dims[4], FlowRect box) {
  const FlowRect grown{box.l - dims[2], box.t - dims[3], box.r + dims[0], box.b + dims[1]};
  d->boxes.push_back(grown);
  auto ceil_div = [&](int n) {
    return n >= 0 ? (n + g.cell - 1) / g.cell : -((-n) / g.cell);
  };
  auto floor_div = [&](int n) {
    return n >= 0 ? n / g.cell : -((-n + g.cell - 1) / g.cell);
  };
  int cx0 = ceil_div(grown.l - g.ox);
  int cx1 = floor_div(grown.r - g.ox);
  int cy0 = ceil_div(grown.t - g.oy);
  int cy1 = floor_div(grown.b - g.oy);
  cx0 = std::max(cx0, d->x0);
  cy0 = std::max(cy0, d->y0);
  cx1 = std::min(cx1, d->x0 + FlowDetour::kSide - 1);
  cy1 = std::min(cy1, d->y0 + FlowDetour::kSide - 1);
  for (int cy = cy0; cy <= cy1; ++cy) {
    for (int cx = cx0; cx <= cx1; ++cx) {
      d->occ[(size_t)((cy - d->y0) * FlowDetour::kSide + (cx - d->x0))] = 1;
    }
  }
}

// Blocked by a unit. Cells outside the window count as free: the search never
// leaves the window, and a line of sight that does is only held to terrain.
inline bool flow_detour_occ(const FlowDetour& d, int cx, int cy) {
  const int i = flow_detour_index(d, cx, cy);
  return i >= 0 && d.occ[(size_t)i] != 0;
}

// After a search: was this cell reached (popped) by it.
inline bool flow_detour_reached(const FlowDetour& d, int cx, int cy) {
  const int i = flow_detour_index(d, cx, cy);
  return i >= 0 && d.seen[(size_t)i] == d.gen && d.closed[(size_t)i] != 0;
}

inline bool flow_detour_cell_ok(const FlowDetour& d, const FlowGrid& g, int cx, int cy) {
  return flow_stand(g, cx, cy) && !flow_detour_occ(d, cx, cy);
}

// Would a unit that stops on cell (cx,cy) cut the open ground around it in
// two: plug a passage, or close the last gap in a row of stopped units.
// `dims` are the unit's extents, `claims` the boxes other units are already
// walking to. Looked at locally: the cells the stopped unit would deny to the
// next one, and a band three cells wide around them. Open cells of the band
// that touch the denied block must all connect inside the band. (A diagonal
// step needs both cells beside it, so walking connects exactly what the four
// straight neighbors connect.)
inline bool flow_detour_plugs(const FlowDetour& d, const FlowGrid& g, const int dims[4], int cx, int cy, const FlowRect* claims,
                              int n_claims) {
  enum { kBand = 3, kMaxSide = 40 };
  const int fx = (dims[0] + dims[2]) / g.cell;
  const int fy = (dims[1] + dims[3]) / g.cell;
  const int w = 2 * (fx + kBand) + 1;
  const int h = 2 * (fy + kBand) + 1;
  if (w > kMaxSide || h > kMaxSide) return false;
  const int x0 = cx - fx - kBand;
  const int y0 = cy - fy - kBand;
  // 0 = open, 1 = closed (wall, stopped unit, claim, or the denied block), 2 = visited
  uint8_t lab[kMaxSide * kMaxSide];
  for (int iy = 0; iy < h; ++iy) {
    for (int ix = 0; ix < w; ++ix) {
      const int x = x0 + ix;
      const int y = y0 + iy;
      bool closed = (std::abs(x - cx) <= fx && std::abs(y - cy) <= fy) || !flow_detour_cell_ok(d, g, x, y);
      if (!closed) {
        const int ax = flow_anchor_x(g, x);
        const int ay = flow_anchor_y(g, y);
        for (int k = 0; k < n_claims && !closed; ++k) {
          const FlowRect& r = claims[k];
          closed = ax - dims[0] <= r.r && ax + dims[2] >= r.l && ay - dims[1] <= r.b && ay + dims[3] >= r.t;
        }
      }
      lab[iy * w + ix] = closed ? 1 : 0;
    }
  }
  int comps = 0;
  int stack[kMaxSide * kMaxSide];
  auto flood = [&](int start) {
    int n = 0;
    stack[n++] = start;
    lab[start] = 2;
    while (n > 0) {
      const int c = stack[--n];
      const int ix = c % w;
      const int iy = c / w;
      const int nb[4] = {ix > 0 ? c - 1 : -1, ix < w - 1 ? c + 1 : -1, iy > 0 ? c - w : -1, iy < h - 1 ? c + w : -1};
      for (int k = 0; k < 4; ++k) {
        if (nb[k] < 0 || lab[nb[k]] != 0) continue;
        lab[nb[k]] = 2;
        stack[n++] = nb[k];
      }
    }
  };
  // The cells just outside the four sides of the denied block.
  for (int iy = kBand - 1; iy <= h - kBand; ++iy) {
    for (int ix = kBand - 1; ix <= w - kBand; ++ix) {
      const bool on_x = ix == kBand - 1 || ix == w - kBand;
      const bool on_y = iy == kBand - 1 || iy == h - kBand;
      if (on_x == on_y) continue;  // inside the block, or one of its corners
      if (lab[iy * w + ix] != 0) continue;
      if (++comps > 1) return true;
      flood(iy * w + ix);
    }
  }
  return false;
}

// Which open cells of the window connect to which, walking inside the
// window. labels: 0 = closed, else the number of the cell's connected part.
inline void flow_detour_label(const FlowDetour& d, const FlowGrid& g, std::vector<uint16_t>* labels) {
  const int side = FlowDetour::kSide;
  labels->assign((size_t)side * (size_t)side, 0);
  std::vector<int> stack;
  uint16_t next = 0;
  for (int s = 0; s < side * side; ++s) {
    if ((*labels)[(size_t)s] || !flow_detour_cell_ok(d, g, d.x0 + s % side, d.y0 + s / side)) continue;
    const uint16_t id = ++next;
    (*labels)[(size_t)s] = id;
    stack.clear();
    stack.push_back(s);
    while (!stack.empty()) {
      const int c = stack.back();
      stack.pop_back();
      const int ix = c % side;
      const int iy = c / side;
      const int nb[4] = {ix > 0 ? c - 1 : -1, ix < side - 1 ? c + 1 : -1, iy > 0 ? c - side : -1, iy < side - 1 ? c + side : -1};
      for (int k = 0; k < 4; ++k) {
        const int ni = nb[k];
        if (ni < 0 || (*labels)[(size_t)ni]) continue;
        if (!flow_detour_cell_ok(d, g, d.x0 + ni % side, d.y0 + ni / side)) continue;
        (*labels)[(size_t)ni] = id;
        stack.push_back(ni);
      }
    }
  }
}

// Is the walker, its center on this pixel, clear of every blocker.
inline bool flow_detour_clear(const FlowDetour& d, int px, int py) {
  for (const FlowRect& b : d.boxes) {
    if (px >= b.l && px <= b.r && py >= b.t && py <= b.b) return false;
  }
  return true;
}

// Can the walker stand on this pixel: ground the grid vouches for, and no
// blocker overlapped.
inline bool flow_detour_pixel_ok(const FlowDetour& d, const FlowGrid& g, int px, int py) {
  return flow_pixel_ok(g, px, py) && flow_detour_clear(d, px, py);
}

// Does the straight walk from (x0,y0) to (x1,y1) run into `b`, a blocker's
// box grown by the walker's extents. A box the walk starts inside of does not
// count: the walker overlaps it already, and walking cannot make that worse.
inline bool flow_walk_hits(int x0, int y0, int x1, int y1, const FlowRect& b) {
  if (std::max(x0, x1) < b.l || std::min(x0, x1) > b.r || std::max(y0, y1) < b.t || std::min(y0, y1) > b.b) return false;
  if (x0 >= b.l && x0 <= b.r && y0 >= b.t && y0 <= b.b) return false;
  float t0 = 0.0f;
  float t1 = 1.0f;
  auto slab = [&](float p, float v, float lo, float hi) -> bool {
    if (v == 0.0f) return p >= lo && p <= hi;
    float ta = (lo - p) / v;
    float tb = (hi - p) / v;
    if (ta > tb) {
      const float tmp = ta;
      ta = tb;
      tb = tmp;
    }
    if (ta > t0) t0 = ta;
    if (tb < t1) t1 = tb;
    return t0 <= t1;
  };
  return slab((float)x0, (float)(x1 - x0), (float)b.l, (float)b.r) && slab((float)y0, (float)(y1 - y0), (float)b.t, (float)b.b);
}

// Does the straight walk from (x0,y0) to (x1,y1) run into a blocker.
inline bool flow_detour_crosses(const FlowDetour& d, int x0, int y0, int x1, int y1) {
  for (const FlowRect& b : d.boxes) {
    if (flow_walk_hits(x0, y0, x1, y1, b)) return true;
  }
  return false;
}

// A straight walk over vouched ground that runs into no blocker.
inline bool flow_detour_los(const FlowDetour& d, const FlowGrid& g, int x0, int y0, int x1, int y1) {
  return flow_los(g, x0, y0, x1, y1) && !flow_detour_crosses(d, x0, y0, x1, y1);
}

// The cell a plan starts from, for a walker standing on pixel (px,py). A
// walker is rarely on an anchor, and the anchor of its own cell may be where
// it cannot go: under the unit beside it. So the plan starts on the nearest
// anchor that is open and a clear straight walk away, and can be walked from
// its first step. False when the walker is wedged in with no such anchor in
// two cells: then there is no plan to make.
//
// Read the other way round it is the cell a plan has to end on for the
// walker to step from there onto pixel (px,py).
inline bool flow_detour_start(const FlowDetour& d, const FlowGrid& g, int px, int py, int* sx, int* sy) {
  const int vx = px - g.ox;
  const int vy = py - g.oy;
  if (vx < 0 || vy < 0) return false;
  const int cx = vx / g.cell;
  const int cy = vy / g.cell;
  if (vx % g.cell == 0 && vy % g.cell == 0) {
    // On an anchor: that cell, whatever stands around it.
    if (flow_detour_index(d, cx, cy) < 0 || !flow_stand(g, cx, cy)) return false;
    *sx = cx;
    *sy = cy;
    return true;
  }
  long best = -1;
  for (int ty = cy - 2; ty <= cy + 3; ++ty) {
    for (int tx = cx - 2; tx <= cx + 3; ++tx) {
      if (flow_detour_index(d, tx, ty) < 0 || !flow_detour_cell_ok(d, g, tx, ty)) continue;
      const int ax = flow_anchor_x(g, tx);
      const int ay = flow_anchor_y(g, ty);
      const long dist = (long)(ax - px) * (ax - px) + (long)(ay - py) * (ay - py);
      if (best >= 0 && dist >= best) continue;
      if (!flow_detour_los(d, g, px, py, ax, ay)) continue;
      best = dist;
      *sx = tx;
      *sy = ty;
    }
  }
  return best >= 0;
}

inline bool flow_detour_step_ok(const FlowDetour& d, const FlowGrid& g, int cx, int cy, int dx, int dy) {
  if (!flow_detour_cell_ok(d, g, cx + dx, cy + dy)) return false;
  if (dx != 0 && dy != 0) {
    if (!flow_detour_cell_ok(d, g, cx + dx, cy) || !flow_detour_cell_ok(d, g, cx, cy + dy)) return false;
  }
  return true;
}

inline uint32_t flow_octile(int dx, int dy) {
  dx = std::abs(dx);
  dy = std::abs(dy);
  const int lo = dx < dy ? dx : dy;
  const int hi = dx < dy ? dy : dx;
  return (uint32_t)(lo * kFlowDiagonal + (hi - lo) * kFlowStraight);
}

// A* from (sx,sy) inside the window. `heur(cx,cy)` is the remaining cost from
// a cell (kFlowInf = not usable), `done(cx,cy,h)` says a popped cell ends the
// search. On success the path is in d->path, start first.
//
// When the heap runs dry or max_expand is reached without `done`, the search
// fails; `fallback(cx,cy,h)` is offered every closed cell and may keep the
// best one (it returns true to make that cell the end of the path instead).
template <typename Heur, typename Done, typename Fallback>
inline bool flow_detour_search(FlowDetour* d, const FlowGrid& g, int sx, int sy, int max_expand, Heur heur, Done done,
                               Fallback fallback) {
  static const int kdx[8] = {1, -1, 0, 0, 1, 1, -1, -1};
  static const int kdy[8] = {0, 0, 1, -1, 1, -1, 1, -1};
  d->path.clear();
  d->expanded = 0;
  const int si = flow_detour_index(*d, sx, sy);
  if (si < 0 || !flow_stand(g, sx, sy)) return false;
  const uint32_t h0 = heur(sx, sy);
  if (h0 == kFlowInf) return false;
  if (++d->gen == 0) {
    std::fill(d->seen.begin(), d->seen.end(), 0);
    d->gen = 1;
  }
  const uint32_t gen = d->gen;
  auto touch = [&](int i) {
    if (d->seen[(size_t)i] != gen) {
      d->seen[(size_t)i] = gen;
      d->gcost[(size_t)i] = kFlowInf;
      d->closed[(size_t)i] = 0;
      d->from[(size_t)i] = 255;
    }
  };
  // Smallest f first; among equal f the deeper cell first, so that with
  // nothing in the way the search runs straight down the field.
  auto key = [](uint32_t f, uint32_t gc, int i) -> uint64_t {
    return ((uint64_t)f << 40) | ((uint64_t)(0xffffffu - (gc & 0xffffffu)) << 16) | (uint64_t)(uint16_t)i;
  };
  std::vector<uint64_t>& heap = d->heap;
  heap.clear();
  touch(si);
  d->gcost[(size_t)si] = 0;
  heap.push_back(key(h0, 0, si));
  int end = -1;
  int fb_end = -1;
  while (!heap.empty()) {
    std::pop_heap(heap.begin(), heap.end(), std::greater<uint64_t>());
    const int i = (int)(heap.back() & 0xffffu);
    heap.pop_back();
    if (d->closed[(size_t)i]) continue;
    d->closed[(size_t)i] = 1;
    const int cx = d->x0 + i % FlowDetour::kSide;
    const int cy = d->y0 + i / FlowDetour::kSide;
    const uint32_t h = heur(cx, cy);
    if (done(cx, cy, h)) {
      end = i;
      break;
    }
    if (fallback(cx, cy, h)) fb_end = i;
    if (++d->expanded >= max_expand) break;
    const uint32_t gc = d->gcost[(size_t)i];
    const int sur = flow_wall_surcharge(flow_clear_at(g, cx, cy));
    for (int k = 0; k < 8; ++k) {
      const int nx = cx + kdx[k];
      const int ny = cy + kdy[k];
      const int ni = flow_detour_index(*d, nx, ny);
      if (ni < 0) continue;
      if (!flow_detour_step_ok(*d, g, cx, cy, kdx[k], kdy[k])) continue;
      touch(ni);
      if (d->closed[(size_t)ni]) continue;
      const uint32_t nh = heur(nx, ny);
      if (nh == kFlowInf) continue;
      const uint32_t step = (uint32_t)(k >= 4 ? kFlowDiagonal + sur * 14 / 10 : kFlowStraight + sur);
      const uint32_t ng = gc + step;
      if (ng >= d->gcost[(size_t)ni]) continue;
      d->gcost[(size_t)ni] = ng;
      d->from[(size_t)ni] = (uint8_t)k;
      heap.push_back(key(ng + nh, ng, ni));
      std::push_heap(heap.begin(), heap.end(), std::greater<uint64_t>());
    }
  }
  if (end < 0) end = fb_end;
  if (end < 0) return false;
  for (int i = end; i != si;) {
    d->path.push_back(i);
    const int k = d->from[(size_t)i];
    if (k > 7) {
      d->path.clear();
      return false;
    }
    const int x = i % FlowDetour::kSide - kdx[k];
    const int y = i / FlowDetour::kSide - kdy[k];
    i = y * FlowDetour::kSide + x;
  }
  d->path.push_back(si);
  std::reverse(d->path.begin(), d->path.end());
  return true;
}

// A way past the blockers, measured by the cost field: the search ends on the
// first cell that is `gain` cheaper than the start, or on the goal cell.
inline bool flow_detour_field(FlowDetour* d, const FlowGrid& g, const FlowField& f, int sx, int sy, uint32_t gain,
                              int max_expand) {
  const uint32_t start = flow_cost_near(g, f, sx, sy);
  if (start == kFlowInf) return false;
  const uint32_t want = start > gain ? start - gain : 0;
  return flow_detour_search(
      d, g, sx, sy, max_expand, [&](int cx, int cy) { return flow_cost(f, cx, cy); },
      [&](int, int, uint32_t h) { return h <= want; }, [](int, int, uint32_t) { return false; });
}

// A unit asked to make way: the shortest walk from (sx,sy) to a cell that is
// clear of the asking unit's sweep by `margin` pixels. `mine` are the walking
// unit's extents. Blocked cells (parked units, the asking unit and the units
// that walk with it) are walls; the search does not know other walking units.
//
// Where no such cell can be reached - a corridor with no way out to the side
// for as far as the search goes - the walk backs off instead: it ends on the
// reachable cell farthest from the asking unit, if that is at least two
// cells farther than the start (`*retreat` is set). False when there is
// nowhere to go at all.
inline bool flow_detour_yield(FlowDetour* d, const FlowGrid& g, int sx, int sy, const FlowSweep& sweep, const FlowBox& mine,
                              float margin, int max_expand, bool* retreat) {
  auto away = [&](int cx, int cy) {
    const float dx = (float)flow_anchor_x(g, cx) - sweep.x;
    const float dy = (float)flow_anchor_y(g, cy) - sweep.y;
    return std::sqrt(dx * dx + dy * dy);
  };
  float best = away(sx, sy) + 2.0f * (float)g.cell;
  const bool ok = flow_detour_search(
      d, g, sx, sy, max_expand, [](int, int) { return (uint32_t)0; },
      [&](int cx, int cy, uint32_t) {
        return !flow_sweep_hits(sweep, mine, (float)flow_anchor_x(g, cx), (float)flow_anchor_y(g, cy), margin);
      },
      [&](int cx, int cy, uint32_t) {
        const float a = away(cx, cy);
        if (a < best) return false;
        best = a;
        return true;
      });
  if (!ok) return false;
  // The search reports success either way; a clear cell ends it at once.
  int ex = 0, ey = 0;
  {
    const int i = d->path.back();
    ex = d->x0 + i % FlowDetour::kSide;
    ey = d->y0 + i / FlowDetour::kSide;
  }
  *retreat = flow_sweep_hits(sweep, mine, (float)flow_anchor_x(g, ex), (float)flow_anchor_y(g, ey), margin);
  return true;
}

// The cell and pixel a path index stands for.
inline void flow_detour_path_cell(const FlowDetour& d, size_t k, int* cx, int* cy) {
  const int i = d.path[k];
  *cx = d.x0 + i % FlowDetour::kSide;
  *cy = d.y0 + i / FlowDetour::kSide;
}

// Where to steer from pixel (px,py) to follow the found path: the farthest
// path cell still in a straight walk that clears terrain and blockers. The
// path's first cell always is one (see flow_detour_start). `end_px/end_py`
// replace the last cell's anchor when given (>= 0).
inline bool flow_detour_aim(const FlowDetour& d, const FlowGrid& g, int px, int py, int end_px, int end_py, int* ax,
                            int* ay, int* at_end) {
  *at_end = 0;
  if (d.path.empty()) return false;
  int cx = 0, cy = 0;
  flow_detour_path_cell(d, 0, &cx, &cy);
  int bx = flow_anchor_x(g, cx);
  int by = flow_anchor_y(g, cy);
  if (d.path.size() == 1) {
    *at_end = 1;
    if (end_px >= 0 && flow_detour_los(d, g, px, py, end_px, end_py)) {
      bx = end_px;
      by = end_py;
    }
  }
  for (size_t k = 1; k < d.path.size(); ++k) {
    flow_detour_path_cell(d, k, &cx, &cy);
    const int tx = flow_anchor_x(g, cx);
    const int ty = flow_anchor_y(g, cy);
    const bool last = k + 1 == d.path.size();
    if (last && end_px >= 0 && flow_detour_los(d, g, px, py, end_px, end_py)) {
      bx = end_px;
      by = end_py;
      *at_end = 1;
      break;
    }
    if (!flow_detour_los(d, g, px, py, tx, ty)) break;
    bx = tx;
    by = ty;
    if (last) *at_end = 1;
  }
  if (bx == px && by == py && d.path.size() > 1) {
    // On the first cell, and no further one in a straight walk: the next
    // cell is one step away.
    flow_detour_path_cell(d, 1, &cx, &cy);
    bx = flow_anchor_x(g, cx);
    by = flow_anchor_y(g, cy);
  }
  *ax = bx;
  *ay = by;
  return bx != px || by != py;
}
