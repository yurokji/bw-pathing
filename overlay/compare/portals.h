#pragma once

#include "clearance.h"
#include "compare_types.h"

// Spec 4.1 portal: shared walk-tile edge between two region ids.

struct ComparePortal {
  int a;
  int b;
  int width_tiles;
  CompareVec center_px;
  int tile_n;
};

struct CompareRegionGrid {
  int tile_w;
  int tile_h;
  int stride;
  const int* region_id;  // -1 = none/unwalkable
};

inline int compare_region_at(const CompareRegionGrid* r, int tx, int ty) {
  if (!r || !r->region_id) {
    return -1;
  }
  if (tx < 0 || ty < 0 || tx >= r->tile_w || ty >= r->tile_h) {
    return -1;
  }
  return r->region_id[ty * r->stride + tx];
}

// width_tiles is max clearance on the portal (opening), not min (wall edge).
// Clearance is distance-to-wall, so opening ~ 2 * width.
inline int compare_portal_usable(int r_px, const ComparePortal* e) {
  if (!e) {
    return 0;
  }
  const int need = compare_r_tiles(r_px) + CompareWidthMarginTiles;
  return 2 * e->width_tiles >= need ? 1 : 0;
}

inline int compare_portals_build(const CompareWalkGrid* walk, const CompareRegionGrid* regions,
                                 const unsigned char* clearance, ComparePortal* out, int cap) {
  if (!walk || !regions || !out || cap <= 0) {
    return 0;
  }
  int n = 0;
  for (int ty = 0; ty < walk->tile_h; ++ty) {
    for (int tx = 0; tx < walk->tile_w; ++tx) {
      const int ra = compare_region_at(regions, tx, ty);
      if (ra < 0) {
        continue;
      }
      const int nb[2][2] = {{tx + 1, ty}, {tx, ty + 1}};
      for (int k = 0; k < 2; ++k) {
        const int rb = compare_region_at(regions, nb[k][0], nb[k][1]);
        if (rb < 0 || rb == ra) {
          continue;
        }
        int a = ra < rb ? ra : rb;
        int b = ra < rb ? rb : ra;
        int found = -1;
        for (int i = 0; i < n; ++i) {
          if (out[i].a == a && out[i].b == b) {
            found = i;
            break;
          }
        }
        if (found < 0) {
          if (n >= cap) {
            return n;
          }
          found = n++;
          out[found].a = a;
          out[found].b = b;
          out[found].width_tiles = 0;
          out[found].center_px.x = 0;
          out[found].center_px.y = 0;
          out[found].tile_n = 0;
        }
        int cl = 0;
        if (clearance) {
          cl = compare_clearance_at(clearance, walk->tile_w, walk->tile_h, tx, ty);
          int cl2 = compare_clearance_at(clearance, walk->tile_w, walk->tile_h, nb[k][0], nb[k][1]);
          if (cl2 > cl) {
            cl = cl2;
          }
        }
        if (cl > out[found].width_tiles) {
          out[found].width_tiles = cl;
        }
        CompareVec c = compare_tile_center_px(tx, ty);
        out[found].center_px.x += c.x;
        out[found].center_px.y += c.y;
        ++out[found].tile_n;
      }
    }
  }
  for (int i = 0; i < n; ++i) {
    if (out[i].tile_n > 0) {
      out[i].center_px.x /= out[i].tile_n;
      out[i].center_px.y /= out[i].tile_n;
    }
  }
  return n;
}
