#include "play_path.h"

#include <cstdio>
#include <cstring>

static int g_path_fails = 0;

static void path_fail(const char* what) {
  std::printf("FAIL: %s\n", what);
  ++g_path_fails;
}

static void expect_caption(int state, int counter, int age, int just_repath, PlayPathCaption want,
                           const char* what) {
  const PlayPathCaption got = play_path_classify(state, counter, age, just_repath);
  if (got != want) {
    std::printf("FAIL: %s: caption %d want %d (state=%d c=%d age=%d repath=%d)\n", what, (int)got,
                (int)want, state, counter, age, just_repath);
    ++g_path_fails;
  }
}

static void expect_str(const char* got, const char* want, const char* what) {
  if (got == nullptr || want == nullptr || std::strcmp(got, want) != 0) {
    std::printf("FAIL: %s: got \"%s\" want \"%s\"\n", what, got ? got : "(null)",
                want ? want : "(null)");
    ++g_path_fails;
  }
}

int run_play_path_tests() {
  g_path_fails = 0;

  expect_caption(PLAY_UM_SlidePrep, 0, 0, 0, PlayPathCaption_Slide, "SlidePrep");
  expect_caption(PLAY_UM_SlideFree, 0, 0, 0, PlayPathCaption_Slide, "SlideFree");
  expect_caption(PLAY_UM_GetFree, 0, 0, 0, PlayPathCaption_Slide, "GetFree");
  expect_caption(PLAY_UM_ForceMoveFree, 0, 0, 0, PlayPathCaption_Slide, "ForceMoveFree");
  expect_caption(PLAY_UM_TerrainSlide, 0, 0, 0, PlayPathCaption_Slide, "TerrainSlide");
  expect_caption(PLAY_UM_FixTerrain, 0, 0, 0, PlayPathCaption_FixTerrain, "FixTerrain");
  expect_caption(PLAY_UM_FixCollision, 0, 0, 0, PlayPathCaption_FixCollision, "FixCollision");
  expect_caption(PLAY_UM_WaitFree, 0, 0, 0, PlayPathCaption_WaitBlocked, "WaitFree");
  expect_caption(PLAY_UM_FollowPath, 1, 10, 0, PlayPathCaption_FollowWait, "Follow + collision");
  expect_caption(PLAY_UM_FollowPath, 0, 10, 0, PlayPathCaption_Follow, "Follow clean");
  expect_caption(PLAY_UM_ScoutPath, 0, 10, 0, PlayPathCaption_Follow, "ScoutPath");
  expect_caption(PLAY_UM_Repath, 0, 0, 0, PlayPathCaption_Repath, "Repath");
  expect_caption(PLAY_UM_RepathMovers, 0, 0, 0, PlayPathCaption_Repath, "RepathMovers");
  expect_caption(PLAY_UM_AnotherPath, 0, 0, 0, PlayPathCaption_Repath, "AnotherPath");
  expect_caption(PLAY_UM_RetryPath, 0, 0, 0, PlayPathCaption_Repath, "RetryPath");
  expect_caption(PLAY_UM_StartPath, 0, 0, 0, PlayPathCaption_Repath, "StartPath");
  expect_caption(PLAY_UM_FollowPath, 0, 150, 1, PlayPathCaption_AgeDiscard, "age 150 repath");
  expect_caption(PLAY_UM_FollowPath, 2, 150, 1, PlayPathCaption_FollowWait,
                 "collision beats age-discard");
  expect_caption(PLAY_UM_FailedPath, 0, 0, 0, PlayPathCaption_Stop, "FailedPath");
  expect_caption(PLAY_UM_AtMoveTarget, 0, 0, 0, PlayPathCaption_Stop, "AtMoveTarget");
  expect_caption(PLAY_UM_AtRest, 0, 0, 0, PlayPathCaption_Stop, "AtRest");
  expect_caption(PLAY_UM_Flyer, 0, 0, 0, PlayPathCaption_Other, "Flyer other");

  if (play_path_color(PlayPathCaption_Follow) != PLAY_PATH_COLOR_FOLLOW) {
    path_fail("Follow color green");
  }
  if (play_path_color(PlayPathCaption_WaitBlocked) != PLAY_PATH_COLOR_WAIT) {
    path_fail("Wait color purple");
  }
  if (play_path_color(PlayPathCaption_Slide) != PLAY_PATH_COLOR_SLIDE) {
    path_fail("Slide color teal");
  }
  if (play_path_color(PlayPathCaption_Repath) != PLAY_PATH_COLOR_REPATH) {
    path_fail("Repath color orange");
  }
  if (play_path_color(PlayPathCaption_Stop) != PLAY_PATH_COLOR_STOP) {
    path_fail("Stop color red");
  }
  if (play_path_color(PlayPathCaption_FixCollision) != PLAY_PATH_COLOR_FIXCOLLISION) {
    path_fail("FixCollision color yellow");
  }

  expect_str(play_path_symbol(PlayPathCaption_Slide), "/", "slide symbol");
  expect_str(play_path_symbol(PlayPathCaption_FixCollision), "X", "collision symbol");
  expect_str(play_path_symbol(PlayPathCaption_Follow), ">", "follow symbol");
  expect_str(play_path_caption_ko(PlayPathCaption_Slide), "옆걸음", "slide caption");
  expect_str(play_path_caption_ko(PlayPathCaption_Follow), "추종", "follow caption");
  expect_str(play_path_caption_ko(PlayPathCaption_Stop), "도착 처리", "stop caption");
  expect_str(play_path_state_name(PLAY_UM_FollowPath), "UM_FollowPath", "state name");

  if (play_path_seg_color(117, 0) == play_path_seg_color(117, 1) &&
      play_path_seg_color(117, 1) == play_path_seg_color(117, 2)) {
    path_fail("segment colors should differ");
  }

  {
    uint32_t cp = 0;
    const char* s = "추종";
    const int n = play_utf8_next(s, &cp);
    if (n != 3 || cp < 0xac00 || cp > 0xd7a3) {
      path_fail("utf8 hangul 추");
    }
    uint8_t rows[8];
    play_hangul_rows(cp, rows);
    int bits = 0;
    for (int i = 0; i < 8; ++i) {
      bits += rows[i] != 0;
    }
    if (bits == 0) {
      path_fail("hangul bitmap should be non-empty");
    }
  }

  return g_path_fails;
}
