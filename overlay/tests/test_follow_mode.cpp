#include "follow/follow_mode.h"

#include <cstdio>
#include <cstring>

static int g_mode_fails = 0;

static void mode_check(bool ok, const char* what) {
  if (!ok) {
    std::printf("FAIL: %s\n", what);
    ++g_mode_fails;
  }
}

int run_follow_mode_tests() {
  g_mode_fails = 0;
  mode_check(FollowModeCount == 2, "there are two modes");
  mode_check(std::strcmp(follow_mode_name(FollowOriginal), "Original") == 0, "mode 0 is Original");
  mode_check(std::strcmp(follow_mode_name(FollowFlow), "Flow") == 0, "mode 1 is Flow");
  mode_check(follow_mode_color(FollowOriginal) != follow_mode_color(FollowFlow), "the two modes have different badge colors");
  mode_check(follow_mode_sanitize(0) == FollowOriginal, "sanitize 0");
  mode_check(follow_mode_sanitize(1) == FollowFlow, "sanitize 1");
  mode_check(follow_mode_sanitize(99) == FollowOriginal, "an unknown mode is Original");
  mode_check(follow_mode_sanitize(-1) == FollowOriginal, "a negative mode is Original");
  mode_check(follow_mode_next(FollowOriginal) == FollowFlow, "F6: Original -> Flow");
  mode_check(follow_mode_next(FollowFlow) == FollowOriginal, "F6: Flow -> Original");
  mode_check(std::strcmp(follow_mode_hud_short(FollowOriginal), "0 orig") == 0, "HUD word for Original");
  mode_check(std::strcmp(follow_mode_hud_short(FollowFlow), "1 flow") == 0, "HUD word for Flow");
  return g_mode_fails;
}
