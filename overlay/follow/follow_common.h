#pragma once

// Shared cursor, arrival, skip-near, overlap. Engine-free.

#include "follow_types.h"

enum { FollowArrivalPx = 8 };

inline long long follow_dist_sq(FollowVec a, FollowVec b) {
  const long long dx = (long long)a.x - b.x;
  const long long dy = (long long)a.y - b.y;
  return dx * dx + dy * dy;
}

inline bool follow_arrived(FollowVec pos, FollowVec target) {
  const long long r = FollowArrivalPx;
  return follow_dist_sq(pos, target) <= r * r;
}

// True when the vertex is within arrival radius and should be skipped.
inline bool follow_skip_near(FollowVec pos, FollowVec waypoint) {
  return follow_arrived(pos, waypoint);
}

// Advance past vertices closer than arrival (8px). Does not pass the last index.
inline int follow_cursor_next(FollowVec pos, const FollowVec* waypoints, int waypoint_n,
                             int waypoint_i) {
  if (waypoints == nullptr || waypoint_n <= 0) {
    return 0;
  }
  int i = waypoint_i;
  if (i < 0) {
    i = 0;
  }
  if (i >= waypoint_n) {
    i = waypoint_n - 1;
  }
  while (i + 1 < waypoint_n && follow_skip_near(pos, waypoints[i])) {
    ++i;
  }
  return i;
}

inline int follow_iabs(int v) {
  return v < 0 ? -v : v;
}

inline int follow_dist_px(FollowVec a, FollowVec b) {
  const int dx = follow_iabs(a.x - b.x);
  const int dy = follow_iabs(a.y - b.y);
  return dx > dy ? dx + dy / 2 : dy + dx / 2;
}

// Furthest polyline vertex to walk to within lookahead. Always a real vertex
// (so engine path->next stays on the A* corridor). lookahead<=0 => cursor only.
inline int follow_polyline_target_index(FollowVec pos, const FollowVec* waypoints, int waypoint_n,
                                        int waypoint_i, int lookahead_px) {
  int i = follow_cursor_next(pos, waypoints, waypoint_n, waypoint_i);
  if (waypoints == nullptr || waypoint_n <= 0) {
    return 0;
  }
  if (lookahead_px <= 0) {
    return i;
  }
  int acc = 0;
  FollowVec prev = pos;
  int last = i;
  for (int k = i; k < waypoint_n; ++k) {
    const int d = follow_dist_px(prev, waypoints[k]);
    if (k > i && acc + d > lookahead_px) {
      break;
    }
    acc += d;
    prev = waypoints[k];
    last = k;
    if (acc >= lookahead_px) {
      break;
    }
  }
  return last;
}

inline FollowVec follow_vec_scale_len(FollowVec v, int len) {
  FollowVec o;
  o.x = 0;
  o.y = 0;
  if (len <= 0) {
    return o;
  }
  const int s = follow_dist_px(FollowVec{0, 0}, v);
  if (s < 1) {
    return o;
  }
  o.x = (int)((long long)v.x * len / s);
  o.y = (int)((long long)v.y * len / s);
  return o;
}

// Map algorithm velocity onto a step that still faces `goal` (path->next).
// Reverse or zero vel falls back to walking the goal. Length ~= dist(pos, goal).
inline FollowVec follow_apply_vel_toward_goal(FollowVec pos, FollowVec vel, FollowVec goal) {
  FollowVec g;
  g.x = goal.x - pos.x;
  g.y = goal.y - pos.y;
  int gd = follow_dist_px(pos, goal);
  if (gd < 8) {
    gd = 8;
  }
  const long long dot = (long long)vel.x * g.x + (long long)vel.y * g.y;
  if ((vel.x == 0 && vel.y == 0) || dot <= 0) {
    return follow_vec_scale_len(g, gd);
  }
  return follow_vec_scale_len(vel, gd);
}

// Algorithm vel as a lateral offset off the pos->goal segment, capped at max_lateral.
// Progress stays on the A* edge; VO/separation only slide within the corridor.
inline FollowVec follow_corridor_delta(FollowVec pos, FollowVec vel, FollowVec goal, int max_lateral) {
  FollowVec g;
  g.x = goal.x - pos.x;
  g.y = goal.y - pos.y;
  const long long gl2 = (long long)g.x * g.x + (long long)g.y * g.y;
  FollowVec delta = follow_apply_vel_toward_goal(pos, vel, goal);
  if (gl2 < 1) {
    return delta;
  }
  FollowVec algo;
  algo.x = pos.x + delta.x;
  algo.y = pos.y + delta.y;
  long long t = (long long)(algo.x - pos.x) * g.x + (long long)(algo.y - pos.y) * g.y;
  if (t < 0) {
    t = 0;
  }
  if (t > gl2) {
    t = gl2;
  }
  FollowVec along;
  along.x = pos.x + (int)(g.x * t / gl2);
  along.y = pos.y + (int)(g.y * t / gl2);
  FollowVec lat;
  lat.x = algo.x - along.x;
  lat.y = algo.y - along.y;
  const int ll = follow_dist_px(FollowVec{0, 0}, lat);
  if (max_lateral < 0) {
    max_lateral = 0;
  }
  if (ll > max_lateral) {
    lat = follow_vec_scale_len(lat, max_lateral);
  }
  FollowVec out;
  out.x = along.x + lat.x - pos.x;
  out.y = along.y + lat.y - pos.y;
  return out;
}

inline bool follow_overlap_aabb(FollowVec a, int ra, FollowVec b, int rb) {
  const int dx = follow_iabs(a.x - b.x);
  const int dy = follow_iabs(a.y - b.y);
  const int r = ra + rb;
  return dx <= r && dy <= r;
}

inline bool follow_overlap_radius(FollowVec a, int ra, FollowVec b, int rb) {
  const long long r = (long long)ra + rb;
  return follow_dist_sq(a, b) <= r * r;
}
