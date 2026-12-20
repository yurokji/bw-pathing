#pragma once

#include "compare_types.h"

// Spec 3.1 SlotAssigner. Greedy nearest. Logs name "greedy_nearest".
// Walk grid: 8x8 pixel tiles. walkable[ty * stride + tx] != 0.

struct CompareWalkGrid {
  int tile_w;
  int tile_h;
  int stride;
  const unsigned char* walkable;  // 0 = unwalkable
};

inline int compare_cheby(int ax, int ay, int bx, int by) {
  int dx = ax - bx;
  int dy = ay - by;
  if (dx < 0) {
    dx = -dx;
  }
  if (dy < 0) {
    dy = -dy;
  }
  return dx > dy ? dx : dy;
}

inline int compare_walkable_at(const CompareWalkGrid* g, int tx, int ty) {
  if (!g || !g->walkable) {
    return 0;
  }
  if (tx < 0 || ty < 0 || tx >= g->tile_w || ty >= g->tile_h) {
    return 0;
  }
  return g->walkable[ty * g->stride + tx] ? 1 : 0;
}

// Tile is a slot candidate if walkable and Chebyshev r_tiles neighborhood is walkable.
inline int compare_tile_clear_enough(const CompareWalkGrid* g, int tx, int ty, int r_tiles) {
  if (!compare_walkable_at(g, tx, ty)) {
    return 0;
  }
  int r = r_tiles;
  if (r < 0) {
    r = 0;
  }
  for (int dy = -r; dy <= r; ++dy) {
    for (int dx = -r; dx <= r; ++dx) {
      if (!compare_walkable_at(g, tx + dx, ty + dy)) {
        return 0;
      }
    }
  }
  return 1;
}

inline CompareVec compare_tile_center_px(int tx, int ty) {
  CompareVec p;
  p.x = tx * 8 + 4;
  p.y = ty * 8 + 4;
  return p;
}

inline int compare_px_dist2(CompareVec a, CompareVec b) {
  const int dx = a.x - b.x;
  const int dy = a.y - b.y;
  return dx * dx + dy * dy;
}

// Fill slots[0..n_units). Returns n assigned (may be < n_units if no tiles).
inline int compare_slot_assign(const CompareWalkGrid* grid, CompareVec g_px, const CompareUnitDesc* units,
                               int n_units, CompareVec* slots_out, int slots_cap, const char** assigner_name) {
  if (assigner_name) {
    *assigner_name = "greedy_nearest";
  }
  if (!grid || !units || !slots_out || n_units <= 0 || slots_cap < n_units) {
    return 0;
  }
  const int gx_t = g_px.x / 8;
  const int gy_t = g_px.y / 8;

  enum { MaxCand = 2048 };
  int cx[MaxCand];
  int cy[MaxCand];
  int used[MaxCand];
  int nc = 0;

  int max_r_tiles = 1;
  for (int i = 0; i < n_units; ++i) {
    int rt = compare_r_tiles(units[i].r_px);
    if (rt > max_r_tiles) {
      max_r_tiles = rt;
    }
  }

  for (int rad = 0; rad <= CompareSlotMaxRadiusTiles && nc < MaxCand; ++rad) {
    const int x0 = gx_t - rad;
    const int x1 = gx_t + rad;
    const int y0 = gy_t - rad;
    const int y1 = gy_t + rad;
    for (int ty = y0; ty <= y1 && nc < MaxCand; ++ty) {
      for (int tx = x0; tx <= x1 && nc < MaxCand; ++tx) {
        if (rad > 0 && tx != x0 && tx != x1 && ty != y0 && ty != y1) {
          continue;
        }
        if (!compare_tile_clear_enough(grid, tx, ty, max_r_tiles)) {
          continue;
        }
        int dup = 0;
        for (int k = 0; k < nc; ++k) {
          if (cx[k] == tx && cy[k] == ty) {
            dup = 1;
            break;
          }
        }
        if (dup) {
          continue;
        }
        cx[nc] = tx;
        cy[nc] = ty;
        used[nc] = 0;
        ++nc;
      }
    }
  }

  // Sort candidates by Chebyshev to G (stable enough: insertion).
  for (int i = 1; i < nc; ++i) {
    int tx = cx[i];
    int ty = cy[i];
    int j = i;
    while (j > 0 && compare_cheby(cx[j - 1], cy[j - 1], gx_t, gy_t) > compare_cheby(tx, ty, gx_t, gy_t)) {
      cx[j] = cx[j - 1];
      cy[j] = cy[j - 1];
      --j;
    }
    cx[j] = tx;
    cy[j] = ty;
  }

  int assigned = 0;
  for (int u = 0; u < n_units; ++u) {
    const int min_sep = 2 * units[u].r_px + 2;
    const int min_sep2 = min_sep * min_sep;
    int best = -1;
    int best_d2 = 0x7fffffff;
    CompareVec up = units[u].pos;
    for (int k = 0; k < nc; ++k) {
      if (used[k]) {
        continue;
      }
      CompareVec sp = compare_tile_center_px(cx[k], cy[k]);
      int ok = 1;
      for (int a = 0; a < assigned; ++a) {
        if (units[a].r_px != units[u].r_px) {
          continue;
        }
        if (compare_px_dist2(slots_out[a], sp) < min_sep2) {
          ok = 0;
          break;
        }
      }
      if (!ok) {
        continue;
      }
      int d2 = compare_px_dist2(up, sp);
      if (best < 0 || d2 < best_d2) {
        best = k;
        best_d2 = d2;
      }
    }
    if (best < 0) {
      break;
    }
    used[best] = 1;
    slots_out[assigned] = compare_tile_center_px(cx[best], cy[best]);
    ++assigned;
  }
  return assigned;
}
