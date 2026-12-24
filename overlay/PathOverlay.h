#pragma once
#include <BWAPI.h>
#include <vector>
#include "play_reclick.h"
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
  int army_n_ = 0;
  void spawn_army();

  int reach_on_ = 0;
  int reach_issued_ = 0;
  int reach_frames_ = 0;
  int reach_mode_ = 0;
  int reach_watch_ = 0;
  char reach_result_[96] {};
  BWAPI::Position reach_dest_ {0, 0};
  enum { ReachMax = PLAY_SCENARIO_SQUADS_MAX * PLAY_SCENARIO_SQUAD_SIZE };
  FollowReachUnit reach_tr_[ReachMax] {};
  int reach_ids_[ReachMax] {};
  int reach_n_ = 0;
  PlayReclick reclick_ {};
  BWAPI::Position reclick_look_[ReachMax] {};  // where it was at the last look
  int reach_there_[ReachMax] {};               // has arrived
  int reclick_times_ = 0;
  int reclick_commands_ = 0;                   // of up to twelve units each
  void reclick_tick();
  char reach_out_[512] {};
  void reach_write(const char* status, int arrived, int total, int stuck, int frames);
  void reach_tick();
};
