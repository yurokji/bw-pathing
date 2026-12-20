#include "follow/follow_dispatch.h"
#include "follow/follow_original.h"

#include <cstdio>

static int g_orig_fails = 0;

static void orig_fail(const char* what) {
  std::printf("FAIL: %s\n", what);
  ++g_orig_fails;
}

static FollowInput make_orig_in() {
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

int run_follow_original_tests() {
  g_orig_fails = 0;

  {
    FollowInput in = make_orig_in();
    in.mode = FollowOriginal;
    const FollowOutput out = follow_step(in);
    if (out.act != FollowActOriginal) {
      orig_fail("mode 2 Original act");
    }
  }

  {
    FollowVec wps[3];
    wps[0].x = 4;
    wps[0].y = 0;
    wps[1].x = 100;
    wps[1].y = 0;
    wps[2].x = 200;
    wps[2].y = 0;
    FollowInput in = make_orig_in();
    in.mode = FollowOriginal;
    in.pos.x = 0;
    in.pos.y = 0;
    in.waypoints = wps;
    in.waypoint_n = 3;
    in.waypoint_i = 0;
    const FollowOutput out = follow_step(in);
    if (out.act != FollowActOriginal) {
      orig_fail("mode 2 near vertex still Original act");
    }
    if (out.waypoint_i != 0) {
      std::printf("FAIL: mode 2 must not skip near vertex: index %d want 0\n", out.waypoint_i);
      ++g_orig_fails;
    }
  }

  {
    FollowVec wps[3];
    wps[0].x = 4;
    wps[0].y = 0;
    wps[1].x = 100;
    wps[1].y = 0;
    wps[2].x = 200;
    wps[2].y = 0;
    FollowInput in = make_orig_in();
    in.pos.x = 0;
    in.pos.y = 0;
    in.waypoints = wps;
    in.waypoint_n = 3;
    in.waypoint_i = 0;
    const FollowOutput out = follow_step(in);
    if (out.act != FollowActOriginal) {
      orig_fail("Original still FollowActOriginal with waypoints");
    }
  }

  return g_orig_fails;
}
