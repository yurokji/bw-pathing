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
  cmp_on_ = 0;
  cmp_watch_ = 0;
  cmp_done_ = 0;
  cmp_spawned_ = 0;
  cmp_nav_ok_ = 0;
  cmp_portal_n_ = 0;
  cmp_out_[0] = 0;
  for (int i = 0; i < CompareMaxUnits; ++i) {
    cmp_user_dest_[i].x = -9999;
    cmp_user_dest_[i].y = -9999;
    cmp_issued_wp_[i].x = -9999;
    cmp_issued_wp_[i].y = -9999;
  }
  const char* cmp = std::getenv("BW_PATHING_COMPARE");
  if (compare_env_flag_on(cmp)) {
    cmp_on_ = 1;
    cmp_watch_ = compare_env_flag_on(std::getenv("BW_PATHING_COMPARE_WATCH"));
    if (compare_watch_uses_fast_speed(cmp_watch_)) {
      BWAPI::Broodwar->setLocalSpeed(0);
      BWAPI::Broodwar->setFrameSkip(0);
    }
    CompareScenarioId sid = CompareS1OpenRally;
    const char* ss = std::getenv("BW_PATHING_COMPARE_SCENARIO");
    if (ss && ss[0] == '2') sid = CompareS2SingleChokeSame;
    else if (ss && ss[0] == '3') sid = CompareS3SingleChokeMixed;
    CompareCellId cell = CompareCellA;
    const char* cs = std::getenv("BW_PATHING_COMPARE_CELL");
    if (cs && cs[0] == 'B') cell = CompareCellB;
    else if (cs && cs[0] == 'C') cell = CompareCellC;
    else if (cs && cs[0] == 'D') cell = CompareCellD;
    compare_run_init(&cmp_, sid, cell);
    const char* outp = std::getenv("BW_PATHING_COMPARE_OUT");
    if (outp && outp[0]) {
      std::strncpy(cmp_out_, outp, sizeof(cmp_out_) - 1);
      cmp_out_[sizeof(cmp_out_) - 1] = 0;
    }
  }

  const char* name = std::getenv("BW_PATHING_SCENARIO");
  int id = play_scenario_id_from_name(name);
  if (cmp_on_) id = PLAY_SCENARIO_NONE;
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

  const char* reach = std::getenv("BW_PATHING_REACH_TEST");
  if (reach && reach[0] && reach[0] != '0') {
    reach_on_ = 1;
    const char* ms = std::getenv("BW_PATHING_FOLLOW_MODE");
    reach_mode_ = (ms && ms[0]) ? std::atoi(ms) : 2;
    const char* outp = std::getenv("BW_PATHING_REACH_OUT");
    if (outp && outp[0]) {
      std::strncpy(reach_out_, outp, sizeof(reach_out_) - 1);
      reach_out_[sizeof(reach_out_) - 1] = 0;
    }
    BWAPI::Broodwar->setLocalSpeed(0);
    BWAPI::Broodwar->setFrameSkip(0);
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
  BWAPI::Broodwar->leaveGame();
}

void PathOverlay::compare_hud() {
  const char* how = compare_cell_navmesh(cmp_.cell) ? "navmesh" : "orig";
  BWAPI::Broodwar->drawTextScreen(8, 8, "COMPARE %s  %s  %d/%d  f=%d%s",
                                  compare_cell_name(cmp_.cell), how,
                                  compare_run_success_count(&cmp_), cmp_.n, cmp_.frame,
                                  cmp_done_ ? "  DONE"
                                            : (cmp_watch_ ? "  WATCH" : ""));
}

void PathOverlay::compare_build_nav() {
  const int ww = BWAPI::Broodwar->mapWidth() * 4;
  const int wh = BWAPI::Broodwar->mapHeight() * 4;
  if (ww <= 0 || wh <= 0 || (int)cmp_walk_.size() != ww * wh) {
    cmp_nav_ok_ = 0;
    return;
  }
  cmp_region_.assign((size_t)ww * (size_t)wh, -1);
  int uniq[256];
  int nu = 0;
  for (int ty = 0; ty < wh; ++ty) {
    for (int tx = 0; tx < ww; ++tx) {
      if (!cmp_walk_[(size_t)ty * (size_t)ww + (size_t)tx]) {
        continue;
      }
      BWAPI::Region r = BWAPI::Broodwar->getRegionAt(tx * 8 + 4, ty * 8 + 4);
      if (!r) {
        continue;
      }
      const int id = r->getID();
      int c = -1;
      for (int i = 0; i < nu; ++i) {
        if (uniq[i] == id) {
          c = i;
          break;
        }
      }
      if (c < 0) {
        if (nu >= 256) {
          continue;
        }
        c = nu;
        uniq[nu++] = id;
      }
      cmp_region_[(size_t)ty * (size_t)ww + (size_t)tx] = c;
    }
  }
  cmp_clearance_.assign((size_t)ww * (size_t)wh, 0);
  CompareWalkGrid grid;
  grid.tile_w = ww;
  grid.tile_h = wh;
  grid.stride = ww;
  grid.walkable = cmp_walk_.data();
  compare_clearance_compute(&grid, cmp_clearance_.data(), ww * wh);
  CompareRegionGrid rg;
  rg.tile_w = ww;
  rg.tile_h = wh;
  rg.stride = ww;
  rg.region_id = cmp_region_.data();
  cmp_portal_n_ = compare_portals_build(&grid, &rg, cmp_clearance_.data(), cmp_portals_, CompareMaxPortals);
  cmp_nav_ok_ = (nu > 0) ? 1 : 0;
  int usable = 0;
  for (int i = 0; i < cmp_portal_n_; ++i) {
    if (compare_portal_usable(CompareDragoonRPx, &cmp_portals_[i])) {
      ++usable;
    }
  }
  std::printf("COMPARE nav regions=%d portals=%d dragoon_usable=%d\n", nu, cmp_portal_n_, usable);
  std::fflush(stdout);
}

void PathOverlay::compare_watch_follow() {
  if (!cmp_watch_ || !cmp_nav_ok_) {
    return;
  }
  if (compare_cell_preprocess(cmp_.cell) != ComparePreOn) {
    return;
  }
  if (compare_cell_follower(cmp_.cell) == CompareFollowOrca) {
    return;
  }
  BWAPI::Player me = BWAPI::Broodwar->self();
  if (!me) {
    return;
  }
  const int ww = BWAPI::Broodwar->mapWidth() * 4;
  const int wh = BWAPI::Broodwar->mapHeight() * 4;
  CompareWalkGrid grid;
  grid.tile_w = ww;
  grid.tile_h = wh;
  grid.stride = ww;
  grid.walkable = cmp_walk_.data();
  (void)grid;
  CompareRegionGrid rg;
  rg.tile_w = ww;
  rg.tile_h = wh;
  rg.stride = ww;
  rg.region_id = cmp_region_.data();
  const int r_px = CompareDragoonRPx;
  const int frame = BWAPI::Broodwar->getFrameCount();
  for (auto u : me->getUnits()) {
    if (!u || !u->exists() || u->getType() != BWAPI::UnitTypes::Protoss_Dragoon) {
      continue;
    }
    int idx = -1;
    for (int i = 0; i < cmp_.n; ++i) {
      if (cmp_ids_[i] == u->getID()) {
        idx = i;
        break;
      }
    }
    if (idx < 0) {
      continue;
    }
    const BWAPI::Order o = u->getOrder();
    const int moving = (o == BWAPI::Orders::Move || o == BWAPI::Orders::AttackMove ||
                        o == BWAPI::Orders::Follow || o == BWAPI::Orders::AttackUnit)
                           ? 1
                           : 0;
    if (!moving) {
      continue;
    }
    const BWAPI::Position tgt = u->getTargetPosition();
    const int dx = tgt.x - cmp_issued_wp_[idx].x;
    const int dy = tgt.y - cmp_issued_wp_[idx].y;
    if (dx * dx + dy * dy > 48 * 48) {
      CompareVec pos;
      pos.x = u->getPosition().x;
      pos.y = u->getPosition().y;
      CompareVec dest;
      dest.x = tgt.x;
      dest.y = tgt.y;
      cmp_user_dest_[idx] = dest;
      cmp_.paths[idx] = compare_highlevel_path(ComparePreOn, r_px, pos, dest, &rg, cmp_portals_, cmp_portal_n_);
      compare_original_reset(&cmp_.orig[idx]);
      std::printf("COMPARE B plan unit=%d dest=%d,%d wp=%d unreachable=%d\n", idx, dest.x, dest.y,
                  cmp_.paths[idx].n, cmp_.paths[idx].unreachable);
      std::fflush(stdout);
    }
    if (cmp_.paths[idx].unreachable) {
      u->stop();
      cmp_issued_wp_[idx] = cmp_user_dest_[idx];
      continue;
    }
    CompareVec pos;
    pos.x = u->getPosition().x;
    pos.y = u->getPosition().y;
    const double vx = u->getVelocityX();
    const double vy = u->getVelocityY();
    const int sp = (vx * vx + vy * vy > 0.05) ? 1 : 0;
    CompareMotionCommand c = compare_original_step(&cmp_.orig[idx], &cmp_.paths[idx], pos, r_px, frame, sp);
    if (c.kind == CompareMotionCommand::MoveTo) {
      u->move(BWAPI::Position(c.x, c.y));
      cmp_issued_wp_[idx].x = c.x;
      cmp_issued_wp_[idx].y = c.y;
    }
  }
}

void PathOverlay::compare_finish(const char* status) {
  const char* path = cmp_out_[0] ? cmp_out_ : "compare_last.json";
  compare_run_write_json(&cmp_, path, status);
  std::printf("COMPARE %s cell=%s watch=%d\n", status, compare_cell_name(cmp_.cell), cmp_watch_);
  std::fflush(stdout);
  if (!compare_watch_leaves_game(cmp_watch_)) {
    cmp_done_ = 1;
    return;
  }
  cmp_on_ = 0;
  BWAPI::Broodwar->leaveGame();
}

void PathOverlay::compare_tick() {
  if (!cmp_on_) return;
  compare_hud();
  if (cmp_done_) return;
  BWAPI::Player me = BWAPI::Broodwar->self();
  if (!me) return;
  BWAPI::Position origin(me->getStartLocation());
  for (auto u : me->getUnits()) {
    if (u && u->getType() == BWAPI::UnitTypes::Protoss_Nexus) {
      origin = u->getPosition();
      break;
    }
  }
  if (!cmp_spawned_) {
    if (BWAPI::Broodwar->getFrameCount() < 8) return;
    CompareVec start;
    start.x = origin.x;
    start.y = origin.y;
    const int want_n = cmp_watch_ ? CompareWatchUnits : (cmp_.sc.n_small + cmp_.sc.n_large);
    compare_run_set_units_from_grid(&cmp_, start, cmp_watch_ ? CompareWatchUnits : cmp_.sc.n_small,
                                    cmp_watch_ ? 0 : cmp_.sc.n_large);
    int spawned = 0;
    const int mx = BWAPI::Broodwar->mapWidth() * 32 / 2;
    const int my = BWAPI::Broodwar->mapHeight() * 32 / 2;
    const int ix = (mx >= origin.x) ? 1 : -1;
    const int iy = (my >= origin.y) ? 1 : -1;
    for (int i = 0; i < cmp_.n && i < want_n; ++i) {
      BWAPI::UnitType t = BWAPI::UnitTypes::Protoss_Dragoon;
      int px = 0;
      int py = 0;
      if (cmp_watch_) {
        compare_watch_unit_pos(i, origin.x, origin.y, ix, iy, &px, &py);
      } else {
        px = origin.x + ix * (160 + (i % 4) * 48);
        py = origin.y + iy * (96 + (i / 4) * 48);
      }
      BWAPI::Unit u = BWAPI::Broodwar->createUnit(me, t, BWAPI::Position(px, py));
      BWAPI::Error err = BWAPI::Broodwar->getLastError();
      std::printf("COMPARE create i=%d pos=%d,%d u=%p exists=%d err=%s\n", i, px, py, (void*)u,
                  (u && u->exists()) ? 1 : 0, err.c_str());
      std::fflush(stdout);
      if (u) {
        cmp_.units[i].pos.x = px;
        cmp_.units[i].pos.y = py;
        cmp_ids_[i] = u->getID();
        ++spawned;
      } else {
        cmp_ids_[i] = -1;
      }
    }
    const int ww = BWAPI::Broodwar->mapWidth() * 4;
    const int wh = BWAPI::Broodwar->mapHeight() * 4;
    cmp_walk_.assign((size_t)ww * (size_t)wh, 0);
    for (int ty = 0; ty < wh; ++ty) {
      for (int tx = 0; tx < ww; ++tx) {
        cmp_walk_[(size_t)ty * (size_t)ww + (size_t)tx] = BWAPI::Broodwar->isWalkable(tx, ty) ? 1 : 0;
      }
    }
    CompareWalkGrid grid;
    grid.tile_w = ww;
    grid.tile_h = wh;
    grid.stride = ww;
    grid.walkable = cmp_walk_.data();
    compare_build_nav();
    CompareRegionGrid rg;
    rg.tile_w = ww;
    rg.tile_h = wh;
    rg.stride = ww;
    rg.region_id = cmp_region_.empty() ? nullptr : cmp_region_.data();
    CompareVec g = compare_run_g(&cmp_, start);
    const int maxx = BWAPI::Broodwar->mapWidth() * 32 - 64;
    const int maxy = BWAPI::Broodwar->mapHeight() * 32 - 64;
    if (g.x < 64) g.x = 64;
    if (g.y < 64) g.y = 64;
    if (g.x > maxx) g.x = maxx;
    if (g.y > maxy) g.y = maxy;
    if (cmp_watch_) {
      std::printf("COMPARE watch squads=%d n=%d spawned=%d\n", CompareWatchSquads, cmp_.n, spawned);
      std::fflush(stdout);
      if (spawned != cmp_.n) {
        compare_finish("plan_fail");
        return;
      }
      cmp_spawned_ = 1;
      return;
    }
    const int planned = compare_run_plan(&cmp_, &grid, g, rg.region_id ? &rg : nullptr, cmp_portals_,
                                         cmp_portal_n_);
    std::printf("COMPARE plan spawned=%d n=%d planned=%d g=%d,%d start=%d,%d\n", spawned, cmp_.n,
                planned, g.x, g.y, start.x, start.y);
    if (!planned || spawned != cmp_.n) {
      compare_finish("plan_fail");
      return;
    }
    cmp_spawned_ = 1;
    return;
  }

  if (cmp_watch_) {
    const char* fm = std::getenv("BW_PATHING_FOLLOW_MODE");
    static int cont_test_issued = 0;
    if (!cont_test_issued && std::getenv("BW_PATHING_CONT_TEST") && me) {
      BWAPI::Position dest(0, 0);
      int have = 0;
      for (auto u : me->getUnits()) {
        if (!u || u->getType() != BWAPI::UnitTypes::Protoss_Dragoon) continue;
        if (!have) {
          BWAPI::Position p = u->getPosition();
          dest = BWAPI::Position(p.x + 400, p.y - 160);
          have = 1;
        }
        u->move(dest);
      }
      cont_test_issued = 1;
    }
    (void)fm;
    return;
  }

  BWAPI::Unit drags[CompareMaxUnits];
  int nd = 0;
  for (auto u : me->getUnits()) {
    if (u && u->exists() && u->getType() == BWAPI::UnitTypes::Protoss_Dragoon && nd < CompareMaxUnits) {
      drags[nd++] = u;
    }
  }
  if (nd < cmp_.n) {
    return;
  }
  ++cmp_.frame;
  for (int i = 0; i < cmp_.n; ++i) {
    BWAPI::Unit u = drags[i];
    CompareVec pos;
    pos.x = u->getPosition().x;
    pos.y = u->getPosition().y;
    const double vx = u->getVelocityX();
    const double vy = u->getVelocityY();
    int sp = (vx * vx + vy * vy > 0.05) ? 1 : 0;
    CompareMotionCommand c = compare_run_step_unit(&cmp_, i, pos, sp);
    if (c.kind == CompareMotionCommand::MoveTo) {
      u->move(BWAPI::Position(c.x, c.y));
    }
  }
  const int succ = compare_run_success_count(&cmp_);
  if (succ >= cmp_.n) {
    compare_finish("arrived");
    return;
  }
  if (cmp_.frame >= CompareTMaxFrames) {
    compare_finish("timeout");
  }
}

void PathOverlay::onFrame()
{
  if (cmp_on_) {
    compare_tick();
    return;
  }
  if (scenario_phase_ == 1) {
    spawn_range(spawn_pylon_n_, spawn_n_);
    scenario_phase_ = 2;
    return;
  }
  reach_tick();
}
