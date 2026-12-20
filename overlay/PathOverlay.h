#pragma once
#include <BWAPI.h>
#include <vector>
#include "play_scenario.h"
#include "follow/follow_reach.h"
#include "compare/compare_run.h"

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
  int reach_mode_ = 2;
  BWAPI::Position reach_dest_ {0, 0};
  FollowReachUnit reach_tr_[32] {};
  int reach_ids_[32] {};
  int reach_n_ = 0;
  char reach_out_[512] {};
  void reach_write(const char* status, int arrived, int total, int stuck, int frames);
  void reach_tick();

  int cmp_on_ = 0;
  int cmp_watch_ = 0;
  int cmp_done_ = 0;
  int cmp_spawned_ = 0;
  CompareRun cmp_{};
  std::vector<unsigned char> cmp_walk_;
  std::vector<int> cmp_region_;
  std::vector<unsigned char> cmp_clearance_;
  ComparePortal cmp_portals_[CompareMaxPortals] {};
  int cmp_portal_n_ = 0;
  int cmp_nav_ok_ = 0;
  CompareVec cmp_user_dest_[CompareMaxUnits] {};
  CompareVec cmp_issued_wp_[CompareMaxUnits] {};
  int cmp_ids_[CompareMaxUnits] {};
  char cmp_out_[512] {};
  void compare_finish(const char* status);
  void compare_hud();
  void compare_build_nav();
  void compare_watch_follow();
  void compare_tick();
};
