#include "PathOverlay.h"
#include "follow/follow_mode.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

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

// The dragoons beyond the scenario's own two squads: each on the free spot
// nearest to those, from which it can walk to them. The search is the same
// in both windows of a side-by-side run, so they start with the same army.
void PathOverlay::spawn_army() {
  BWAPI::Player me = BWAPI::Broodwar->self();
  if (!me) return;
  const BWAPI::UnitType t = BWAPI::UnitTypes::Protoss_Dragoon;
  int have = 0;
  int sx = 0, sy = 0;
  std::vector<BWAPI::Position> taken;
  for (int i = spawn_pylon_n_; i < spawn_n_; ++i) {
    if (spawns_[i].unit_type != PLAY_UT_DRAGOON) continue;
    ++have;
    sx += spawns_[i].x;
    sy += spawns_[i].y;
  }
  if (have == 0) return;
  const BWAPI::Position home(sx / have, sy / have);
  const int hw = t.width() / 2 + 6, hh = t.height() / 2 + 6;
  const int mw = BWAPI::Broodwar->mapWidth() * 32, mh = BWAPI::Broodwar->mapHeight() * 32;
  auto fits = [&](const BWAPI::Position& p) {
    if (p.x < 64 || p.y < 64 || p.x >= mw - 64 || p.y >= mh - 64) return false;
    for (int y = p.y - hh; y <= p.y + hh; y += 4) {
      for (int x = p.x - hw; x <= p.x + hw; x += 4) {
        if (!BWAPI::Broodwar->isWalkable(x / 8, y / 8)) return false;
      }
    }
    if (!BWAPI::Broodwar->hasPath(p, home)) return false;
    for (auto u : BWAPI::Broodwar->getAllUnits()) {
      if (!u || !u->exists() || u->getType().isFlyer()) continue;
      if (u->getLeft() <= p.x + hw && u->getRight() >= p.x - hw && u->getTop() <= p.y + hh && u->getBottom() >= p.y - hh) return false;
    }
    for (const auto& q : taken) {
      if (std::abs(q.x - p.x) < 2 * hw && std::abs(q.y - p.y) < 2 * hh) return false;
    }
    return true;
  };
  for (int rad = 0; rad < 28 && have < army_n_; ++rad) {
    for (int gy = -rad; gy <= rad && have < army_n_; ++gy) {
      for (int gx = -rad; gx <= rad && have < army_n_; ++gx) {
        if (std::abs(gx) != rad && std::abs(gy) != rad) continue;
        const BWAPI::Position p(home.x + gx * 2 * hw, home.y + gy * 2 * hh);
        if (!fits(p) || !BWAPI::Broodwar->createUnit(me, t, p)) continue;
        taken.push_back(p);
        ++have;
      }
    }
  }
  if (have < army_n_) std::printf("scenario: room for %d of %d dragoons\n", have, army_n_);
}

void PathOverlay::reach_write(const char* status, int arrived, int total, int stuck, int frames) {
  const char* path = reach_out_[0] ? reach_out_ : "follow_reach_last.txt";
  FILE* f = std::fopen(path, "w");
  if (f) {
    std::fprintf(f, "status=%s mode=%d arrived=%d total=%d stuck=%d frames=%d dest=%d,%d again=%d commands=%d\n",
                 status, reach_mode_, arrived, total, stuck, frames, reach_dest_.x, reach_dest_.y, reclick_times_, reclick_commands_);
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
  reclick_ = play_reclick_parse(std::getenv("BW_PATHING_RECLICK"));
  reclick_times_ = 0;
  reclick_commands_ = 0;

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
      army_n_ = play_scenario_squads(std::getenv("BW_PATHING_SQUADS")) * PLAY_SCENARIO_SQUAD_SIZE;
      // (the layout ends with its dragoons)
      if (army_n_ < play_scenario_dragoons(id)) spawn_n_ -= play_scenario_dragoons(id) - army_n_;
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

void PathOverlay::reclick_tick() {
  if (!play_reclick_due(reclick_, reach_frames_)) return;
  BWAPI::Unitset again;
  for (int i = 0; i < reach_n_; ++i) {
    BWAPI::Unit u = BWAPI::Broodwar->getUnit(reach_ids_[i]);
    if (!u || !u->exists() || reach_there_[i]) continue;
    const double moved = u->getPosition().getDistance(reclick_look_[i]);
    reclick_look_[i] = u->getPosition();
    if (play_reclick_wants(reclick_, moved, u->getType().topSpeed())) again.insert(u);
  }
  if (again.empty()) return;
  again.move(reach_dest_);
  ++reclick_times_;
  reclick_commands_ += ((int)again.size() + 11) / 12;
}

void PathOverlay::reach_tick() {
  if (!reach_on_) return;
  if (scenario_phase_ == 1 || scenario_phase_ == 3) return;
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
      if (reach_n_ >= ReachMax) break;
      reach_ids_[reach_n_] = u->getID();
      follow_reach_unit_reset(&reach_tr_[reach_n_], u->getPosition().x, u->getPosition().y);
      reclick_look_[reach_n_] = u->getPosition();
      reach_there_[reach_n_] = 0;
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
  // Room for all of them to stand around the target (flowbench: 48 px times
  // the root of their number).
  int reach_px = FollowReachArrivePx;
  while ((reach_px + 1) * (reach_px + 1) <= 48 * 48 * reach_n_) ++reach_px;
  for (int i = 0; i < reach_n_; ++i) {
    BWAPI::Unit u = BWAPI::Broodwar->getUnit(reach_ids_[i]);
    if (!u || !u->exists()) continue;
    const int x = u->getPosition().x;
    const int y = u->getPosition().y;
    const int d = follow_reach_dist(x, y, reach_dest_.x, reach_dest_.y);
    const int at = d <= reach_px ? 1 : 0;
    arrived += at;
    if (at) reach_there_[i] = 1;
    stuck += follow_reach_unit_sample(&reach_tr_[i], x, y, at);
  }
  const int total = reach_n_;
  // (some of a large army stand in a queue for that long: it is stuck when
  // none of those still on the way gets on)
  // (and whoever keeps clicking has not given up on them)
  const FollowReachStatus st = follow_reach_group(arrived, total, !reclick_.who && stuck >= total - arrived ? stuck : 0, reach_frames_);
  if (st == FollowReachRun) {
    reclick_tick();
    return;
  }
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
    if (reach_result_[0]) BWAPI::Broodwar->drawTextScreen(8, 138, "%s", reach_result_);
    else if (reach_issued_) {
      BWAPI::Broodwar->drawTextScreen(8, 138, "%s  f=%d", follow_mode_name(follow_mode_sanitize(reach_mode_)), reach_frames_);
    }
  }
  if (scenario_phase_ == 1) {
    spawn_range(spawn_pylon_n_, spawn_n_);
    scenario_phase_ = 3;
    return;
  }
  if (scenario_phase_ == 3) {
    // (a frame later: what was created is on the list of units now)
    spawn_army();
    scenario_phase_ = 2;
    return;
  }
  reach_tick();
}
