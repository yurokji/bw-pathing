#pragma once

// Two modes. F6 cycles only these.
// Original = stock region search and stock FollowPath.
// Navmesh = path comes from a prebuilt walk mesh. The walker is still stock.

#include <cstdint>

enum FollowMode {
  FollowOriginal = 0,
  FollowNavmesh = 1
};

enum { FollowModeCount = 2 };

inline const char* follow_mode_name(FollowMode mode) {
  switch (mode) {
    case FollowOriginal:
      return "Original";
    case FollowNavmesh:
      return "Navmesh";
    default:
      return "?";
  }
}

inline uint8_t follow_mode_color(FollowMode mode) {
  switch (mode) {
    case FollowOriginal:
      return 117;
    case FollowNavmesh:
      return 128;
    default:
      return 74;
  }
}
