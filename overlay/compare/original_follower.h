#pragma once

#include "compare_types.h"

// Spec 5.1 original: MOVE_TO current waypoint. Advance at arrive_px.
// Re-command at most every CompareRecommandMinFrames. No engine reimplementation.

struct CompareOriginalState {
  int wp_i;
  int last_cmd_frame;
  int arrived;
  int still_frames;
};

inline void compare_original_reset(CompareOriginalState* st) {
  if (!st) {
    return;
  }
  st->wp_i = 0;
  st->last_cmd_frame = -CompareRecommandMinFrames;
  st->arrived = 0;
  st->still_frames = 0;
}

inline CompareMotionCommand compare_original_step(CompareOriginalState* st, const ComparePath* path,
                                                  CompareVec pos, int r_px, int frame, int speed_px) {
  CompareMotionCommand cmd;
  cmd.kind = CompareMotionCommand::Stop;
  cmd.x = pos.x;
  cmd.y = pos.y;
  cmd.vx = 0;
  cmd.vy = 0;
  cmd.velocity_demoted = 0;
  if (!st || !path || path->unreachable || path->n <= 0) {
    return cmd;
  }
  const int arrive = compare_arrive_px(r_px);
  while (st->wp_i < path->n) {
    const CompareVec w = path->waypoints[st->wp_i];
    const int dx = pos.x - w.x;
    const int dy = pos.y - w.y;
    const int d2 = dx * dx + dy * dy;
    if (d2 < arrive * arrive) {
      ++st->wp_i;
      continue;
    }
    break;
  }
  if (st->wp_i >= path->n) {
    ++st->still_frames;
    if (st->still_frames >= 8) {
      st->arrived = 1;
    }
    (void)speed_px;
    cmd.kind = CompareMotionCommand::Stop;
    return cmd;
  }
  const CompareVec w = path->waypoints[st->wp_i];
  cmd.kind = CompareMotionCommand::MoveTo;
  cmd.x = w.x;
  cmd.y = w.y;
  if (frame - st->last_cmd_frame < CompareRecommandMinFrames) {
    cmd.kind = CompareMotionCommand::Stop;
    return cmd;
  }
  st->last_cmd_frame = frame;
  return cmd;
}
