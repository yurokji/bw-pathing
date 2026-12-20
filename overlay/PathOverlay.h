#pragma once
#include <BWAPI.h>
#include <vector>
#include "play_scenario.h"
#include "follow/follow_reach.h"

class PathOverlay : public BWAPI::AIModule
{
public:
  virtual void onStart();
  virtual void onEnd(bool isWinner);
  virtual void onFrame();

private:
  int scenario_phase_ = 0;
  PlayScenarioSpawn spawns_[40] {};
  int spawn_n_ = 0;
  int spawn_pylon_n_ = 0;
  void spawn_range(int from, int to);

  int reach_on_ = 0;
  int reach_issued_ = 0;
  int reach_frames_ = 0;
  int reach_mode_ = 0;
  int reach_watch_ = 0;
  char reach_result_[96] {};
  BWAPI::Position reach_dest_ {0, 0};
  FollowReachUnit reach_tr_[32] {};
  int reach_ids_[32] {};
  int reach_n_ = 0;
  char reach_out_[512] {};
  void reach_write(const char* status, int arrived, int total, int stuck, int frames);
  void reach_tick();
};
