#include "follow/follow_dispatch.h"
#include "follow/follow_mode.h"

#include <cstdio>

// FollowPerfTests — not linked into PathOverlayTests. Empty loop printer (T0).
// Later: 24 agents x 8x8 neighbors x N steps, print mode,agents,ns/step.
int main() {
  std::printf("mode,agents,ns/step\n");
  for (int m = 0; m < FollowModeCount; ++m) {
    for (int step = 0; step < 0; ++step) {
      FollowInput in = {};
      in.mode = static_cast<FollowMode>(m);
      in.speed = 5;
      (void)follow_step(in);
    }
    std::printf("%d,24,0\n", m);
  }
  return 0;
}
