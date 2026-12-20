#include "follow/follow_common.h"
#include "follow/follow_dispatch.h"
#include "follow/follow_mode.h"

#include <cstdio>
#include <cstring>

static int g_follow_fails = 0;

static void follow_fail(const char* what) {
  std::printf("FAIL: %s\n", what);
  ++g_follow_fails;
}

static FollowInput make_in() {
  FollowInput in = {};
  in.mode = FollowOriginal;
  in.radius = 8;
  in.speed = 5;
  in.waypoints = nullptr;
  in.waypoint_n = 0;
  in.waypoint_i = 0;
  in.neighbors = nullptr;
  in.neighbor_n = 0;
  return in;
}

int run_follow_tests() {
  g_follow_fails = 0;

  if (std::strcmp(follow_mode_name(FollowOriginal), "Original") != 0) {
    follow_fail("name Original");
  }
  if (std::strcmp(follow_mode_name(FollowNavmesh), "Navmesh") != 0) {
    follow_fail("name Navmesh");
  }
  if (follow_mode_color(FollowOriginal) == follow_mode_color(FollowNavmesh)) {
    follow_fail("mode colors Original vs Navmesh should differ");
  }

  {
    FollowInput in = make_in();
    in.mode = static_cast<FollowMode>(99);
    const FollowOutput out = follow_step(in);
    if (out.act != FollowActOriginal) {
      follow_fail("unknown mode -> Original act");
    }
  }

  {
    FollowVec pos;
    pos.x = 0;
    pos.y = 0;
    FollowVec at8;
    at8.x = 8;
    at8.y = 0;
    FollowVec at9;
    at9.x = 9;
    at9.y = 0;
    FollowVec at4;
    at4.x = 4;
    at4.y = 0;
    if (!follow_arrived(pos, at8)) {
      follow_fail("arrival at 8px");
    }
    if (follow_arrived(pos, at9)) {
      follow_fail("not arrived at 9px");
    }
    if (!follow_arrived(pos, at4)) {
      follow_fail("arrival at 4px");
    }
  }

  {
    FollowVec pos;
    pos.x = 0;
    pos.y = 0;
    FollowVec wps[3];
    wps[0].x = 4;
    wps[0].y = 0;
    wps[1].x = 100;
    wps[1].y = 0;
    wps[2].x = 200;
    wps[2].y = 0;
    const int i = follow_cursor_next(pos, wps, 3, 0);
    if (i != 1) {
      std::printf("FAIL: skip-near jumps vertex 4px away: index %d want 1\n", i);
      ++g_follow_fails;
    }
  }

  {
    FollowVec pos;
    pos.x = 0;
    pos.y = 0;
    FollowVec wps[4];
    wps[0].x = 20;
    wps[0].y = 0;
    wps[1].x = 40;
    wps[1].y = 0;
    wps[2].x = 60;
    wps[2].y = 0;
    wps[3].x = 80;
    wps[3].y = 0;
    const int near = follow_polyline_target_index(pos, wps, 4, 0, 0);
    if (near != 0) {
      std::printf("FAIL: lookahead 0 stays on first vertex: %d\n", near);
      ++g_follow_fails;
    }
    const int far = follow_polyline_target_index(pos, wps, 4, 0, 48);
    if (far < 1) {
      std::printf("FAIL: lookahead 48 should skip at least one vertex: %d\n", far);
      ++g_follow_fails;
    }
    if (far > 3) {
      follow_fail("polyline index in range");
    }
  }

  {
    FollowVec pos;
    pos.x = 0;
    pos.y = 0;
    FollowVec goal;
    goal.x = 100;
    goal.y = 0;
    FollowVec right;
    right.x = 5;
    right.y = 0;
    FollowVec s = follow_apply_vel_toward_goal(pos, right, goal);
    if (s.x <= 0) {
      follow_fail("vel toward goal keeps +x");
    }
    FollowVec left;
    left.x = -5;
    left.y = 0;
    FollowVec b = follow_apply_vel_toward_goal(pos, left, goal);
    if (b.x <= 0) {
      follow_fail("reverse vel falls back toward goal");
    }
    FollowVec z;
    z.x = 0;
    z.y = 0;
    FollowVec c = follow_apply_vel_toward_goal(pos, z, goal);
    if (c.x <= 0) {
      follow_fail("zero vel falls back toward goal");
    }
    FollowVec side;
    side.x = 5;
    side.y = 40;
    FollowVec d = follow_corridor_delta(pos, side, goal, 8);
    if (follow_iabs(d.y) > 8) {
      follow_fail("corridor lateral cap 8");
    }
    if (d.x <= 0) {
      follow_fail("corridor still progresses +x");
    }
  }

  {
    FollowVec a;
    a.x = 0;
    a.y = 0;
    FollowVec near_b;
    near_b.x = 10;
    near_b.y = 0;
    FollowVec far_b;
    far_b.x = 40;
    far_b.y = 0;
    if (!follow_overlap_aabb(a, 8, near_b, 8)) {
      follow_fail("AABB overlap at 10px with r=8+8");
    }
    if (follow_overlap_aabb(a, 8, far_b, 8)) {
      follow_fail("AABB no overlap at 40px with r=8+8");
    }
    if (!follow_overlap_radius(a, 8, near_b, 8)) {
      follow_fail("radius overlap at 10px with r=8+8");
    }
    if (follow_overlap_radius(a, 8, far_b, 8)) {
      follow_fail("radius no overlap at 40px with r=8+8");
    }
  }

  return g_follow_fails;
}
