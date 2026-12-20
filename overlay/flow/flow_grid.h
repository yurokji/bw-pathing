#pragma once

// Standable grid for one unit size. Engine-free.
//
// Terrain is walkable or not per 8x8 pixel tile. A unit's box covers the
// fewest tiles when its left and top edges sit on tile edges, so the grid
// puts one anchor pixel per tile at exactly that offset (ox, oy). A cell is
// standable when the unit fits with its center on the cell's anchor.
//
// Two facts follow, and everything downstream relies on them:
//   - if a unit fits anywhere, it fits on the anchor just left/above it, so
//     the grid loses no passage the unit could really walk through;
//   - if the (up to four) anchors around a pixel are all standable, the unit
//     fits on that pixel. flow_pixel_ok tests exactly that, so a line the
//     grid accepts is a line the engine accepts.

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <vector>

struct FlowGrid {
  int w = 0;
  int h = 0;
  int cell = 8;
  int ox = 4;                  // anchor of cell (cx,cy) is pixel (cx*cell+ox, cy*cell+oy)
  int oy = 4;
  std::vector<uint8_t> stand;  // 1 = standable
  std::vector<uint8_t> clear;  // cells to the nearest non-standable cell (Chebyshev), capped at 255
  std::vector<uint8_t> nb;     // bit k set = the step to neighbor k (kFlowDx/kFlowDy) is allowed
  std::vector<int32_t> comp;   // connected component id, -1 when not standable
  int comp_n = 0;
  uint32_t version = 0;        // bumped whenever stand changes
};

inline bool flow_stand(const FlowGrid& g, int cx, int cy) {
  if (cx < 0 || cy < 0 || cx >= g.w || cy >= g.h) return false;
  return g.stand[(size_t)cy * (size_t)g.w + (size_t)cx] != 0;
}

inline int flow_anchor_x(const FlowGrid& g, int cx) {
  return cx * g.cell + g.ox;
}

inline int flow_anchor_y(const FlowGrid& g, int cy) {
  return cy * g.cell + g.oy;
}

// The cell whose anchor is at, or just left of / above, the pixel.
inline int flow_cell_x(const FlowGrid& g, int px) {
  const int v = px - g.ox;
  return v >= 0 ? v / g.cell : -1;
}

inline int flow_cell_y(const FlowGrid& g, int py) {
  const int v = py - g.oy;
  return v >= 0 ? v / g.cell : -1;
}

// Can the unit stand with its center on this pixel, as far as the grid can
// vouch for it: every anchor around the pixel is standable.
inline bool flow_pixel_ok(const FlowGrid& g, int px, int py) {
  const int vx = px - g.ox;
  const int vy = py - g.oy;
  if (vx < 0 || vy < 0) return false;
  const int cx = vx / g.cell;
  const int cy = vy / g.cell;
  const bool fx = vx % g.cell != 0;
  const bool fy = vy % g.cell != 0;
  if (!flow_stand(g, cx, cy)) return false;
  if (fx && !flow_stand(g, cx + 1, cy)) return false;
  if (fy && !flow_stand(g, cx, cy + 1)) return false;
  if (fx && fy && !flow_stand(g, cx + 1, cy + 1)) return false;
  return true;
}

// The eight neighbors, in the order every table here uses: the four straight
// ones, then the four diagonals.
static const int kFlowDx[8] = {1, -1, 0, 0, 1, 1, -1, -1};
static const int kFlowDy[8] = {0, 0, 1, -1, 1, -1, 1, -1};

// One step to an 8-neighbor. A diagonal step also needs both side cells, so a
// unit never cuts a blocked corner.
inline bool flow_step_ok(const FlowGrid& g, int cx, int cy, int dx, int dy) {
  if (!flow_stand(g, cx + dx, cy + dy)) return false;
  if (dx != 0 && dy != 0) {
    if (!flow_stand(g, cx + dx, cy) || !flow_stand(g, cx, cy + dy)) return false;
  }
  return true;
}

// Standable cells straight from the walkable 8x8 tiles: with its center on a
// cell's anchor, the unit's box (dims = left, up, right, down from the center)
// lies on walkable tiles only. `walk` has one byte per tile, w*h of them.
inline void flow_stand_from_tiles(const std::vector<uint8_t>& walk, int w, int h, int cell, const int* dims, std::vector<uint8_t>* stand) {
  const int ox = dims[0] % cell;
  const int oy = dims[1] % cell;
  const int left = dims[0] / cell;          // tiles the box reaches left of the anchor's tile
  const int up = dims[1] / cell;
  const int right = (ox + dims[2]) / cell;  // and right of it
  const int down = (oy + dims[3]) / cell;
  // sum[y][x] = blocked tiles in [0,x) x [0,y)
  const size_t sw = (size_t)w + 1;
  std::vector<uint32_t> sum(sw * ((size_t)h + 1), 0);
  for (int y = 0; y < h; ++y) {
    uint32_t row = 0;
    for (int x = 0; x < w; ++x) {
      row += walk[(size_t)y * (size_t)w + (size_t)x] ? 0u : 1u;
      sum[((size_t)y + 1) * sw + (size_t)x + 1] = sum[(size_t)y * sw + (size_t)x + 1] + row;
    }
  }
  stand->assign((size_t)w * (size_t)h, 0);
  for (int y = up; y + down < h; ++y) {
    for (int x = left; x + right < w; ++x) {
      const size_t x0 = (size_t)(x - left), x1 = (size_t)(x + right + 1);
      const size_t y0 = (size_t)(y - up), y1 = (size_t)(y + down + 1);
      const uint32_t blocked = sum[y1 * sw + x1] - sum[y0 * sw + x1] - sum[y1 * sw + x0] + sum[y0 * sw + x0];
      (*stand)[(size_t)y * (size_t)w + (size_t)x] = blocked == 0;
    }
  }
}

// Fill clear, nb and comp from stand. Call after stand changes.
inline void flow_grid_finish(FlowGrid* g) {
  const int w = g->w;
  const int h = g->h;
  const size_t n = (size_t)w * (size_t)h;
  const uint8_t* st = g->stand.data();

  // Clearance: two sweeps of the 8-neighbor distance transform. Off the map
  // counts as blocked, so a standable cell on the rim has clearance 1.
  g->clear.assign(n, 0);
  uint8_t* cl = g->clear.data();
  auto rim = [&](int x, int y) { return x == 0 || y == 0 || x == w - 1 || y == h - 1; };
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      const size_t i = (size_t)y * (size_t)w + (size_t)x;
      if (!st[i]) continue;
      if (rim(x, y)) {
        cl[i] = 1;
        continue;
      }
      int m = 254;
      m = std::min<int>(m, cl[i - 1]);
      m = std::min<int>(m, cl[i - (size_t)w]);
      m = std::min<int>(m, cl[i - (size_t)w - 1]);
      m = std::min<int>(m, cl[i - (size_t)w + 1]);
      cl[i] = (uint8_t)(m + 1);
    }
  }
  for (int y = h - 2; y >= 1; --y) {
    for (int x = w - 2; x >= 1; --x) {
      const size_t i = (size_t)y * (size_t)w + (size_t)x;
      if (!st[i]) continue;
      int m = cl[i] - 1;
      m = std::min<int>(m, cl[i + 1]);
      m = std::min<int>(m, cl[i + (size_t)w]);
      m = std::min<int>(m, cl[i + (size_t)w + 1]);
      m = std::min<int>(m, cl[i + (size_t)w - 1]);
      cl[i] = (uint8_t)(m + 1);
    }
  }

  // Allowed steps. A diagonal needs both cells beside it.
  g->nb.assign(n, 0);
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      const size_t i = (size_t)y * (size_t)w + (size_t)x;
      if (!st[i]) continue;
      int m = 0;
      if (rim(x, y)) {
        for (int k = 0; k < 8; ++k) {
          if (flow_step_ok(*g, x, y, kFlowDx[k], kFlowDy[k])) m |= 1 << k;
        }
      } else {
        const int e = st[i + 1] != 0, we = st[i - 1] != 0, so = st[i + (size_t)w] != 0, no = st[i - (size_t)w] != 0;
        m = e | we << 1 | so << 2 | no << 3;
        m |= (e & so & (st[i + (size_t)w + 1] != 0)) << 4;
        m |= (e & no & (st[i - (size_t)w + 1] != 0)) << 5;
        m |= (we & so & (st[i + (size_t)w - 1] != 0)) << 6;
        m |= (we & no & (st[i - (size_t)w - 1] != 0)) << 7;
      }
      g->nb[i] = (uint8_t)m;
    }
  }

  g->comp.assign(n, -1);
  g->comp_n = 0;
  std::vector<int> stack;
  int off[8];
  for (int k = 0; k < 8; ++k) off[k] = kFlowDy[k] * w + kFlowDx[k];
  for (size_t s = 0; s < n; ++s) {
    if (!g->stand[s] || g->comp[s] >= 0) continue;
    const int id = g->comp_n++;
    g->comp[s] = id;
    stack.clear();
    stack.push_back((int)s);
    while (!stack.empty()) {
      const int c = stack.back();
      stack.pop_back();
      const int m = g->nb[(size_t)c];
      for (int k = 0; k < 8; ++k) {
        if (!(m >> k & 1)) continue;
        const size_t ni = (size_t)(c + off[k]);
        if (g->comp[ni] >= 0) continue;
        g->comp[ni] = id;
        stack.push_back((int)ni);
      }
    }
  }
  ++g->version;
}

inline int flow_comp_at(const FlowGrid& g, int cx, int cy) {
  if (cx < 0 || cy < 0 || cx >= g.w || cy >= g.h) return -1;
  return g.comp[(size_t)cy * (size_t)g.w + (size_t)cx];
}

inline int flow_clear_at(const FlowGrid& g, int cx, int cy) {
  if (cx < 0 || cy < 0 || cx >= g.w || cy >= g.h) return 0;
  return g.clear[(size_t)cy * (size_t)g.w + (size_t)cx];
}

// Nearest standable cell to a pixel, searching outward ring by ring.
// want_comp < 0 accepts any component.
inline bool flow_nearest_cell(const FlowGrid& g, int px, int py, int radius, int want_comp, int* out_cx, int* out_cy) {
  const int cx = std::max(0, std::min(g.w - 1, flow_cell_x(g, px)));
  const int cy = std::max(0, std::min(g.h - 1, flow_cell_y(g, py)));
  long long best = -1;
  int bx = 0, by = 0;
  for (int r = 0; r <= radius; ++r) {
    // A ring at Chebyshev radius r cannot beat a hit closer than (r-2) cells.
    if (best >= 0) {
      const long long lim = (long long)(r - 2) * g.cell;
      if (lim > 0 && lim * lim > best) break;
    }
    for (int dy = -r; dy <= r; ++dy) {
      const int step = (dy == -r || dy == r) ? 1 : 2 * r;
      for (int dx = -r; dx <= r; dx += (step > 0 ? step : 1)) {
        const int x = cx + dx;
        const int y = cy + dy;
        if (!flow_stand(g, x, y)) continue;
        if (want_comp >= 0 && flow_comp_at(g, x, y) != want_comp) continue;
        const long long ddx = (long long)flow_anchor_x(g, x) - px;
        const long long ddy = (long long)flow_anchor_y(g, y) - py;
        const long long d = ddx * ddx + ddy * ddy;
        if (best < 0 || d < best) {
          best = d;
          bx = x;
          by = y;
        }
      }
    }
  }
  if (best < 0) return false;
  *out_cx = bx;
  *out_cy = by;
  return true;
}

// Straight walk from pixel to pixel: the unit fits on every pixel it may
// step on. The start pixel is not tested, so a unit standing somewhere the
// grid does not vouch for can still be told whether a line leads back onto it.
//
// The walk a unit really makes strays up to a pixel off the ideal line: its
// position carries a fraction of a pixel, and its heading is one of 256. So a
// line that does not run along an axis is tested one pixel wider on each side
// (inside the box the two end points span, which the walk never leaves).
// `ok(x, y)` is the per-pixel test.
template <typename ok_T>
inline bool flow_line_ok(int x0, int y0, int x1, int y1, int s, ok_T&& ok) {
  const int dx = x1 - x0;
  const int dy = y1 - y0;
  const int adx = std::abs(dx);
  const int ady = std::abs(dy);
  const int len = std::max(adx, ady);
  if (s > len) return true;
  const int x = x0 + (int)((long long)dx * s / len);
  const int y = y0 + (int)((long long)dy * s / len);
  if (!ok(x, y)) return false;
  if (dx == 0 || dy == 0) return true;
  if (adx >= ady) {
    if (y - 1 >= std::min(y0, y1) && !ok(x, y - 1)) return false;
    if (y + 1 <= std::max(y0, y1) && !ok(x, y + 1)) return false;
  } else {
    if (x - 1 >= std::min(x0, x1) && !ok(x - 1, y)) return false;
    if (x + 1 <= std::max(x0, x1) && !ok(x + 1, y)) return false;
  }
  return true;
}

// Open ground is crossed in strides. A cell with clearance c has standable
// cells for c-1 around it. A pixel d steps further along the line, or the
// pixel beside that one, is at most d+1 pixels away on each axis, so its cell
// is at most (d+8)/8 away, and its own test reads one cell more: every pixel
// less than 8*(c-2) steps ahead passes. With clearance 2 only this step does.
inline bool flow_los(const FlowGrid& g, int x0, int y0, int x1, int y1) {
  const int dx = x1 - x0;
  const int dy = y1 - y0;
  const int len = std::max(std::abs(dx), std::abs(dy));
  auto ok = [&](int x, int y) { return flow_pixel_ok(g, x, y); };
  for (int s = 1; s <= len;) {
    const int vx = x0 + (int)((long long)dx * s / len) - g.ox;
    const int vy = y0 + (int)((long long)dy * s / len) - g.oy;
    if (vx < 0 || vy < 0) return false;
    const int c = flow_clear_at(g, vx / g.cell, vy / g.cell);
    if (c >= 3) {
      s += g.cell * (c - 2);
      continue;
    }
    if (c < 2 && !flow_line_ok(x0, y0, x1, y1, s, ok)) return false;
    ++s;
  }
  return true;
}
