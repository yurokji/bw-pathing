#include "follow/follow_reach.h"
#include <cstdio>

static int g_reach_fails = 0;
static void rfail(const char* w) {
  std::printf("FAIL: %s\n", w);
  ++g_reach_fails;
}

int run_follow_reach_tests() {
  g_reach_fails = 0;

  FollowReachUnit u;
  follow_reach_unit_reset(&u, 100, 100);
  int stuck = 0;
  for (int i = 0; i < FollowReachStuckFrames; ++i) {
    stuck = follow_reach_unit_sample(&u, 100, 100, 0);
  }
  if (!stuck) {
    rfail("frozen pixel is gum-stuck");
  }

  follow_reach_unit_reset(&u, 0, 0);
  stuck = 0;
  for (int i = 0; i < FollowReachStuckFrames; ++i) {
    const int jx = (i & 1) ? 3 : 0;
    const int jy = (i & 2) ? 3 : 0;
    stuck = follow_reach_unit_sample(&u, jx, jy, 0);
  }
  if (!stuck) {
    rfail("3px jitter is gum-stuck");
  }

  follow_reach_unit_reset(&u, 0, 0);
  stuck = 0;
  for (int i = 0; i < FollowReachStuckFrames; ++i) {
    stuck = follow_reach_unit_sample(&u, i * 4, 0, 0);
  }
  if (stuck) {
    rfail("steady 4px/frame travel is not stuck");
  }

  follow_reach_unit_reset(&u, 50, 50);
  stuck = 0;
  for (int i = 0; i < FollowReachStuckFrames; ++i) {
    stuck = follow_reach_unit_sample(&u, 50, 50, 1);
  }
  if (stuck) {
    rfail("idle at rally is not stuck");
  }

  if (follow_reach_group(24, 24, 0, 10) != FollowReachArrived) {
    rfail("all arrived");
  }
  if (follow_reach_group(10, 24, 3, FollowReachStuckFrames) != FollowReachStuck) {
    rfail("three gum-stuck units fail the group");
  }
  if (follow_reach_group(10, 24, 1, FollowReachStuckFrames) != FollowReachRun) {
    rfail("one stray freeze is not a pack gum-stick");
  }
  if (follow_reach_group(10, 24, 3, 10) != FollowReachRun) {
    rfail("spawn-pile jitter is not stuck yet");
  }
  if (follow_reach_group(10, 24, 0, FollowReachTimeoutFrames) != FollowReachTimeout) {
    rfail("timeout");
  }
  if (follow_reach_group(10, 24, 0, 10) != FollowReachRun) {
    rfail("still running");
  }

  return g_reach_fails;
}
