#pragma once

// Engine adapter: pack remaining short_path + neighbors into FollowInput.
// Engine-free. No unit_t. bwgame.h fills primitives, then calls these helpers.

#include "follow_mode.h"
#include "follow_types.h"

enum { FollowBindMaxWaypoints = 50 };
enum { FollowBindMaxNeighbors = 16 };
enum { FollowBindNeighborRangePx = 96 };

struct FollowBindScratch {
  FollowVec waypoints[FollowBindMaxWaypoints];
  FollowNeighbor neighbors[FollowBindMaxNeighbors];
  int waypoint_n;
  int neighbor_n;
};

inline FollowMode follow_mode_sanitize(int mode) {
  if (mode < 0 || mode >= FollowModeCount) {
    return FollowOriginal;
  }
  return static_cast<FollowMode>(mode);
}

inline FollowMode follow_mode_next(FollowMode mode) {
  int m = static_cast<int>(mode) + 1;
  if (m >= FollowModeCount) {
    m = 0;
  }
  return static_cast<FollowMode>(m);
}

inline const char* follow_mode_hud_short(FollowMode mode) {
  switch (follow_mode_sanitize(static_cast<int>(mode))) {
    case FollowOriginal:
      return "0 orig";
    case FollowNavmesh:
      return "1 mesh";
    default:
      return "0 orig";
  }
}

inline int follow_bind_radius(int from_x, int from_y, int to_x, int to_y) {
  int r = from_x;
  if (from_y > r) {
    r = from_y;
  }
  if (to_x > r) {
    r = to_x;
  }
  if (to_y > r) {
    r = to_y;
  }
  if (r < 1) {
    r = 1;
  }
  return r;
}

inline int follow_bind_speed(int current_px, int top_px) {
  (void)current_px;
  if (top_px > 0) {
    return top_px;
  }
  if (current_px > 0) {
    return current_px;
  }
  return 1;
}

inline int follow_bind_remaining(FollowVec* out, int cap, const FollowVec* pts, int n, int current_i) {
  if (out == nullptr || cap <= 0 || pts == nullptr || n <= 0) {
    return 0;
  }
  if (current_i < 0) {
    current_i = 0;
  }
  int w = 0;
  for (int i = current_i; i < n && w < cap; ++i) {
    out[w] = pts[i];
    ++w;
  }
  return w;
}

inline int follow_bind_add_neighbor(FollowNeighbor* out, int cap, int n, FollowVec pos, FollowVec vel,
                                    int radius, int moving) {
  if (out == nullptr || n >= cap || cap <= 0) {
    return n < 0 ? 0 : n;
  }
  if (n < 0) {
    n = 0;
  }
  out[n].pos = pos;
  out[n].vel = vel;
  out[n].radius = radius;
  out[n].moving = moving ? 1 : 0;
  return n + 1;
}

inline int follow_bind_absolute_waypoint_i(int remaining_base, int out_waypoint_i) {
  if (remaining_base < 0) {
    remaining_base = 0;
  }
  if (out_waypoint_i < 0) {
    out_waypoint_i = 0;
  }
  return remaining_base + out_waypoint_i;
}

inline FollowInput follow_bind_make_input(FollowMode mode, FollowVec pos, FollowVec vel,
                                          FollowVec move_target, int radius, int speed,
                                          const FollowVec* waypoints, int waypoint_n, int waypoint_i,
                                          const FollowNeighbor* neighbors, int neighbor_n,
                                          int collision_counter) {
  FollowInput in;
  in.mode = follow_mode_sanitize(static_cast<int>(mode));
  in.pos = pos;
  in.vel = vel;
  in.move_target = move_target;
  in.radius = radius;
  in.speed = speed;
  in.waypoints = (waypoint_n > 0) ? waypoints : nullptr;
  in.waypoint_n = (waypoint_n > 0) ? waypoint_n : 0;
  in.waypoint_i = waypoint_i;
  in.neighbors = (neighbor_n > 0) ? neighbors : nullptr;
  in.neighbor_n = (neighbor_n > 0) ? neighbor_n : 0;
  in.collision_counter = collision_counter;
  return in;
}
