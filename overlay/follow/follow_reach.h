#pragma once

// Detect "stuck on gum": position frozen or jittering in a tiny box.
// Distance-to-goal not improving is a consequence, not the detector.

enum { FollowReachJitterPx = 8 };
enum { FollowReachStuckFrames = 240 };
enum { FollowReachArrivePx = 384 };
enum { FollowReachTimeoutFrames = 3600 };

struct FollowReachUnit {
  int x;
  int y;
  int min_x;
  int min_y;
  int max_x;
  int max_y;
  int window_frames;
  int armed;
};

enum FollowReachStatus {
  FollowReachRun = 0,
  FollowReachArrived = 1,
  FollowReachStuck = 2,
  FollowReachTimeout = 3
};

inline int follow_reach_iabs(int v) {
  return v < 0 ? -v : v;
}

inline int follow_reach_dist(int x0, int y0, int x1, int y1) {
  const int dx = follow_reach_iabs(x1 - x0);
  const int dy = follow_reach_iabs(y1 - y0);
  return dx > dy ? dx + dy / 2 : dy + dx / 2;
}

inline void follow_reach_unit_reset(FollowReachUnit* u, int x, int y) {
  if (!u) {
    return;
  }
  u->x = x;
  u->y = y;
  u->min_x = x;
  u->min_y = y;
  u->max_x = x;
  u->max_y = y;
  u->window_frames = 0;
  u->armed = 1;
}

// Sample one unit. arrived=1 if already at the rally (do not treat idle-at-goal as stuck).
// Returns 1 if this unit is gum-stuck this window.
inline int follow_reach_unit_sample(FollowReachUnit* u, int x, int y, int arrived) {
  if (!u || !u->armed) {
    return 0;
  }
  if (arrived) {
    follow_reach_unit_reset(u, x, y);
    u->armed = 1;
    return 0;
  }
  if (x < u->min_x) {
    u->min_x = x;
  }
  if (y < u->min_y) {
    u->min_y = y;
  }
  if (x > u->max_x) {
    u->max_x = x;
  }
  if (y > u->max_y) {
    u->max_y = y;
  }
  u->x = x;
  u->y = y;
  ++u->window_frames;
  if (u->window_frames < FollowReachStuckFrames) {
    return 0;
  }
  const int w = u->max_x - u->min_x;
  const int h = u->max_y - u->min_y;
  const int stuck = (w <= FollowReachJitterPx && h <= FollowReachJitterPx) ? 1 : 0;
  follow_reach_unit_reset(u, x, y);
  u->armed = 1;
  return stuck;
}

inline FollowReachStatus follow_reach_group(int arrived_n, int total_n, int stuck_n, int frames) {
  if (total_n <= 0) {
    return FollowReachTimeout;
  }
  if (arrived_n >= total_n) {
    return FollowReachArrived;
  }
  if (stuck_n >= 3 && frames >= FollowReachStuckFrames) {
    return FollowReachStuck;
  }
  if (frames >= FollowReachTimeoutFrames) {
    return FollowReachTimeout;
  }
  return FollowReachRun;
}
