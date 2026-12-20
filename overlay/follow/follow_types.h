#pragma once

// Shared follow-step contract. Engine-free. No unit_t.

#include "follow_mode.h"

struct FollowVec {
  int x;
  int y;
};

struct FollowNeighbor {
  FollowVec pos;
  FollowVec vel;  // pixels / frame, integer
  int radius;     // collision radius px
  int moving;     // 1 if walking
};

struct FollowInput {
  FollowMode mode;
  FollowVec pos;
  FollowVec vel;
  FollowVec move_target;
  int radius;
  int speed;                   // desired px/frame (integer; dragoon ~5)
  const FollowVec* waypoints;  // short_path remaining, may be null
  int waypoint_n;
  int waypoint_i;  // current index
  const FollowNeighbor* neighbors;
  int neighbor_n;
  int collision_counter;
};

enum FollowAct {
  FollowActStep = 0,      // apply desired_vel / desired_pos
  FollowActOriginal = 1,  // engine must run UM_FollowPath this frame
  FollowActWait = 2,
  FollowActStop = 3
};

struct FollowOutput {
  FollowAct act;
  FollowVec desired_vel;
  FollowVec desired_pos;  // next waypoint or carrot point (debug)
  int waypoint_i;         // possibly advanced
};

inline FollowOutput follow_output_original(const FollowInput& in) {
  FollowOutput out;
  out.act = FollowActOriginal;
  out.desired_vel.x = 0;
  out.desired_vel.y = 0;
  out.desired_pos = in.move_target;
  out.waypoint_i = in.waypoint_i;
  return out;
}
