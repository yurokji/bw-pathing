#include "PathOverlay.h"
#include "follow/follow_mode.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

void PathOverlay::spawn_range(int from, int to) {
  BWAPI::Player me = BWAPI::Broodwar->self();
  if (!me) return;
  for (int i = from; i < to; ++i) {
    BWAPI::UnitType t(spawns_[i].unit_type);
    BWAPI::Position p(spawns_[i].x, spawns_[i].y);
    BWAPI::Unit u = BWAPI::Broodwar->createUnit(me, t, p);
    (void)u;
  }
}

void PathOverlay::reach_write(const char* status, int arrived, int total, int stuck, int frames) {
  const char* path = reach_out_[0] ? reach_out_ : "follow_reach_last.txt";
  FILE* f = std::fopen(path, "w");
  if (f) {
    std::fprintf(f, "status=%s mode=%d arrived=%d total=%d stuck=%d frames=%d dest=%d,%d\n",
                 status, reach_mode_, arrived, total, stuck, frames, reach_dest_.x, reach_dest_.y);
    std::fclose(f);
  }
  std::printf("REACH %s mode=%d arrived=%d/%d stuck=%d frames=%d\n",
              status, reach_mode_, arrived, total, stuck, frames);
}

void PathOverlay::onStart()
{
  BWAPI::Broodwar->enableFlag(BWAPI::Flag::UserInput);
  scenario_phase_ = 0;
  spawn_n_ = 0;
  spawn_pylon_n_ = 0;
  reach_on_ = 0;
  reach_issued_ = 0;
  reach_frames_ = 0;
  reach_n_ = 0;
  reach_out_[0] = 0;
  reach_watch_ = 0;
  reach_result_[0] = 0;

  const char* name = std::getenv("BW_PATHING_SCENARIO");
  int id = play_scenario_id_from_name(name);
  if (id != PLAY_SCENARIO_NONE) {
    BWAPI::Player me = BWAPI::Broodwar->self();
    if (me) {
      BWAPI::Position origin(me->getStartLocation());
      for (auto u : me->getUnits()) {
        if (u && u->getType() == BWAPI::UnitTypes::Protoss_Nexus) {
          origin = u->getPosition();
          break;
        }
      }
      int mw = BWAPI::Broodwar->mapWidth() * 32;
      int mh = BWAPI::Broodwar->mapHeight() * 32;
      spawn_n_ = play_scenario_layout(id, origin.x, origin.y, mw, mh, spawns_, 40);
      spawn_pylon_n_ = 0;
      while (spawn_pylon_n_ < spawn_n_ && spawns_[spawn_pylon_n_].unit_type == PLAY_UT_PYLON) {
        ++spawn_pylon_n_;
      }
      spawn_range(0, spawn_pylon_n_);
      scenario_phase_ = 1;
    }
  }

  // BW_PATHING_REACH_TEST=1: send the dragoons to the top start location,
  // measure, write the result and leave (as fast as the game runs).
  // BW_PATHING_REACH_TEST=watch: the same order at normal speed, and the
  // game stays open, for looking at the two modes side by side.
  const char* reach = std::getenv("BW_PATHING_REACH_TEST");
  if (reach && reach[0] && reach[0] != '0') {
    reach_on_ = 1;
    reach_watch_ = std::strcmp(reach, "watch") == 0 ? 1 : 0;
    const char* ms = std::getenv("BW_PATHING_FOLLOW_MODE");
    reach_mode_ = (ms && ms[0]) ? std::atoi(ms) : 0;
    const char* outp = std::getenv("BW_PATHING_REACH_OUT");
    if (outp && outp[0]) {
      std::strncpy(reach_out_, outp, sizeof(reach_out_) - 1);
      reach_out_[sizeof(reach_out_) - 1] = 0;
    }
    if (!reach_watch_) {
      BWAPI::Broodwar->setLocalSpeed(0);
      BWAPI::Broodwar->setFrameSkip(0);
    }
    int best_y = 1 << 30;
    BWAPI::Position best(0, 0);
    for (auto tp : BWAPI::Broodwar->getStartLocations()) {
      BWAPI::Position p(tp);
      if (p.y < best_y) {
        best_y = p.y;
        best = p;
      }
    }
    reach_dest_ = best;
  }
}

void PathOverlay::onEnd(bool)
{
  scenario_phase_ = 0;
}

void PathOverlay::reach_tick() {
  if (!reach_on_) return;
  if (scenario_phase_ == 1) return;
  BWAPI::Player me = BWAPI::Broodwar->self();
  if (!me) return;

  BWAPI::Unitset dragoons;
  for (auto u : me->getUnits()) {
    if (u && u->exists() && u->getType() == BWAPI::UnitTypes::Protoss_Dragoon) {
      dragoons.insert(u);
    }
  }
  if (dragoons.empty()) return;

  if (!reach_issued_) {
    reach_n_ = 0;
    for (auto u : dragoons) {
      if (reach_n_ >= 32) break;
      reach_ids_[reach_n_] = u->getID();
      follow_reach_unit_reset(&reach_tr_[reach_n_], u->getPosition().x, u->getPosition().y);
      ++reach_n_;
      u->move(reach_dest_);
    }
    reach_issued_ = 1;
    reach_frames_ = 0;
    return;
  }

  ++reach_frames_;
  int arrived = 0;
  int stuck = 0;
  for (int i = 0; i < reach_n_; ++i) {
    BWAPI::Unit u = BWAPI::Broodwar->getUnit(reach_ids_[i]);
    if (!u || !u->exists()) continue;
    const int x = u->getPosition().x;
    const int y = u->getPosition().y;
    const int d = follow_reach_dist(x, y, reach_dest_.x, reach_dest_.y);
    const int at = d <= FollowReachArrivePx ? 1 : 0;
    arrived += at;
    stuck += follow_reach_unit_sample(&reach_tr_[i], x, y, at);
  }
  const int total = reach_n_;
  const FollowReachStatus st = follow_reach_group(arrived, total, stuck, reach_frames_);
  if (st == FollowReachRun) return;
  const char* name = "timeout";
  if (st == FollowReachArrived) name = "arrived";
  else if (st == FollowReachStuck) name = "stuck";
  reach_write(name, arrived, total, stuck, reach_frames_);
  reach_on_ = 0;
  if (reach_watch_) {
    std::snprintf(reach_result_, sizeof(reach_result_), "%s  %s  %d/%d  %d frames",
                  follow_mode_name(follow_mode_sanitize(reach_mode_)), name, arrived, total, reach_frames_);
    return;
  }
  BWAPI::Broodwar->leaveGame();
}

void PathOverlay::onFrame()
{
  if (reach_watch_) {
    if (reach_result_[0]) BWAPI::Broodwar->drawTextScreen(8, 8, "%s", reach_result_);
    else if (reach_issued_) {
      BWAPI::Broodwar->drawTextScreen(8, 8, "%s  f=%d", follow_mode_name(follow_mode_sanitize(reach_mode_)), reach_frames_);
    }
  }
  if (scenario_phase_ == 1) {
    spawn_range(spawn_pylon_n_, spawn_n_);
    scenario_phase_ = 2;
    return;
  }
  reach_tick();
}
