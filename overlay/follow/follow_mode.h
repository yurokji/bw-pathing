#pragma once

// Two ways to walk to a point. F6 switches between them.
//
// Original = the stock game: the region search gives a list of points, the
//            unit walks it, and when it bumps into another unit it waits,
//            sidesteps or asks for a new path.
// Flow     = the cost to reach the goal is computed for every cell of the
//            map once per order and shared by the units sent there; each
//            unit walks downhill from where it stands and steers around the
//            others before it touches them. See overlay/flow.
//
// Sizes, speeds, turn rates, terrain and the rule that units do not overlap
// are the engine's own in both.

#include <cstdint>

enum FollowMode {
  FollowOriginal = 0,
  FollowFlow = 1
};

enum { FollowModeCount = 2 };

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

inline const char* follow_mode_name(FollowMode mode) {
  switch (mode) {
    case FollowOriginal:
      return "Original";
    case FollowFlow:
      return "Flow";
    default:
      return "?";
  }
}

// What the HUD and the badge over a unit show.
inline const char* follow_mode_hud_short(FollowMode mode) {
  switch (follow_mode_sanitize(static_cast<int>(mode))) {
    case FollowFlow:
      return "1 flow";
    default:
      return "0 orig";
  }
}

inline uint8_t follow_mode_color(FollowMode mode) {
  switch (mode) {
    case FollowOriginal:
      return 117;
    case FollowFlow:
      return 128;
    default:
      return 74;
  }
}
