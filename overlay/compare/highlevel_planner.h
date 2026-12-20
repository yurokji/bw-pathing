#pragma once

#include "portals.h"

// Spec 4.2 / 4.3. Waypoints = portal centers on the region path + slot.
// Dijkstra on portal graph. ON uses compare_portal_usable only.

inline int compare_region_of_px(const CompareRegionGrid* r, CompareVec px) {
  return compare_region_at(r, px.x / 8, px.y / 8);
}

inline ComparePath compare_highlevel_path(ComparePreprocess pre, int r_px, CompareVec start_px,
                                          CompareVec slot_px, const CompareRegionGrid* regions,
                                          const ComparePortal* portals, int portal_n) {
  ComparePath path;
  path.n = 0;
  path.unreachable = 0;
  const int rs = compare_region_of_px(regions, start_px);
  const int rt = compare_region_of_px(regions, slot_px);
  if (rs < 0 || rt < 0) {
    path.unreachable = 1;
    return path;
  }
  if (rs == rt) {
    path.waypoints[0] = slot_px;
    path.n = 1;
    return path;
  }

  enum { MaxR = 256 };
  int dist[MaxR];
  int prev[MaxR];
  int seen[MaxR];
  for (int i = 0; i < MaxR; ++i) {
    dist[i] = 0x3fffffff;
    prev[i] = -1;
    seen[i] = 0;
  }
  if (rs >= MaxR || rt >= MaxR) {
    path.unreachable = 1;
    return path;
  }
  dist[rs] = 0;
  for (int iter = 0; iter < MaxR; ++iter) {
    int u = -1;
    int best = 0x3fffffff;
    for (int i = 0; i < MaxR; ++i) {
      if (!seen[i] && dist[i] < best) {
        best = dist[i];
        u = i;
      }
    }
    if (u < 0) {
      break;
    }
    seen[u] = 1;
    if (u == rt) {
      break;
    }
    for (int e = 0; e < portal_n; ++e) {
      int a = portals[e].a;
      int b = portals[e].b;
      int v = -1;
      if (a == u) {
        v = b;
      } else if (b == u) {
        v = a;
      }
      if (v < 0 || v >= MaxR) {
        continue;
      }
      if (pre == ComparePreOn && !compare_portal_usable(r_px, &portals[e])) {
        continue;
      }
      int w = 1;
      CompareVec ca = portals[e].center_px;
      (void)ca;
      int nd = dist[u] + w;
      if (nd < dist[v]) {
        dist[v] = nd;
        prev[v] = u;
      }
    }
  }
  if (dist[rt] >= 0x3fffffff) {
    path.unreachable = 1;
    return path;
  }
  int chain[MaxR];
  int cn = 0;
  for (int v = rt; v != rs && v >= 0 && cn < MaxR; v = prev[v]) {
    chain[cn++] = v;
  }
  // waypoints: portal centers along start→goal, then slot
  for (int i = cn - 1; i >= 0 && path.n < CompareMaxWaypoints - 1; --i) {
    int v = chain[i];
    int from = (i == cn - 1) ? rs : chain[i + 1];
    for (int e = 0; e < portal_n; ++e) {
      if ((portals[e].a == from && portals[e].b == v) || (portals[e].a == v && portals[e].b == from)) {
        if (pre == ComparePreOn && !compare_portal_usable(r_px, &portals[e])) {
          continue;
        }
        path.waypoints[path.n++] = portals[e].center_px;
        break;
      }
    }
  }
  path.waypoints[path.n++] = slot_px;
  return path;
}
