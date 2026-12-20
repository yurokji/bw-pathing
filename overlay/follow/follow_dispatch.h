#pragma once

#include "follow_original.h"
#include "follow_types.h"

inline FollowOutput follow_step(const FollowInput& in) {
  return follow_output_original(in);
}
