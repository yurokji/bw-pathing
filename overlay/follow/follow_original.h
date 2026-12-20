#pragma once

// Always FollowActOriginal so bwgame.h runs existing UM_FollowPath / UM_FixCollision.

#include "follow_common.h"
#include "follow_types.h"

inline FollowOutput follow_step_original(const FollowInput& in) {
  return follow_output_original(in);
}
