#pragma once

#include "slot_assigner.h"

// Spec 4.1: Chebyshev clearance in walk tiles. Unwalkable = 0.

inline void compare_clearance_compute(const CompareWalkGrid* g, unsigned char* out, int out_n) {
  if (!g || !out || out_n < g->tile_w * g->tile_h) {
    return;
  }
  const int w = g->tile_w;
  const int h = g->tile_h;
  const int inf = 127;
  for (int ty = 0; ty < h; ++ty) {
    for (int tx = 0; tx < w; ++tx) {
      const int i = ty * w + tx;
      out[i] = compare_walkable_at(g, tx, ty) ? (unsigned char)inf : 0;
    }
  }
  for (int ty = 0; ty < h; ++ty) {
    for (int tx = 0; tx < w; ++tx) {
      const int i = ty * w + tx;
      if (out[i] == 0) {
        continue;
      }
      int m = inf;
      if (tx > 0 && out[i - 1] + 1 < m) {
        m = out[i - 1] + 1;
      }
      if (ty > 0 && out[i - w] + 1 < m) {
        m = out[i - w] + 1;
      }
      if (tx > 0 && ty > 0 && out[i - w - 1] + 1 < m) {
        m = out[i - w - 1] + 1;
      }
      if (tx + 1 < w && ty > 0 && out[i - w + 1] + 1 < m) {
        m = out[i - w + 1] + 1;
      }
      if (m < out[i]) {
        out[i] = (unsigned char)m;
      }
    }
  }
  for (int ty = h - 1; ty >= 0; --ty) {
    for (int tx = w - 1; tx >= 0; --tx) {
      const int i = ty * w + tx;
      if (out[i] == 0) {
        continue;
      }
      int m = out[i];
      if (tx + 1 < w && out[i + 1] + 1 < m) {
        m = out[i + 1] + 1;
      }
      if (ty + 1 < h && out[i + w] + 1 < m) {
        m = out[i + w] + 1;
      }
      if (tx + 1 < w && ty + 1 < h && out[i + w + 1] + 1 < m) {
        m = out[i + w + 1] + 1;
      }
      if (tx > 0 && ty + 1 < h && out[i + w - 1] + 1 < m) {
        m = out[i + w - 1] + 1;
      }
      out[i] = (unsigned char)m;
    }
  }
}

inline int compare_clearance_at(const unsigned char* clr, int w, int h, int tx, int ty) {
  if (!clr || tx < 0 || ty < 0 || tx >= w || ty >= h) {
    return 0;
  }
  return (int)clr[ty * w + tx];
}
