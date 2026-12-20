#include "follow/follow_bind.h"
#include "follow/follow_dispatch.h"

#include <cstdio>
#include <cstring>

static int g_bind_fails = 0;

static void bind_fail(const char* what) {
  std::printf("FAIL: %s\n", what);
  ++g_bind_fails;
}

static void bind_eq(int got, int want, const char* what) {
  if (got != want) {
    std::printf("FAIL: %s: got %d want %d\n", what, got, want);
    ++g_bind_fails;
  }
}

int run_follow_bind_tests() {
  g_bind_fails = 0;

  {
    FollowVec pts[3];
    pts[0].x = 0;
    pts[0].y = 0;
    pts[1].x = 10;
    pts[1].y = 4;
    pts[2].x = 20;
    pts[2].y = 8;
    FollowVec out[3];
    const int n = follow_bind_remaining(out, 3, pts, 3, 1);
    bind_eq(n, 2, "remaining from index 1");
    bind_eq(out[0].x, 10, "remaining[0].x");
    bind_eq(out[0].y, 4, "remaining[0].y");
    bind_eq(out[1].x, 20, "remaining[1].x");
  }

  {
    FollowVec pts[2];
    pts[0].x = 1;
    pts[0].y = 2;
    pts[1].x = 3;
    pts[1].y = 4;
    FollowVec out[2];
    bind_eq(follow_bind_remaining(out, 2, pts, 2, 0), 2, "remaining from 0 is full");
    bind_eq(follow_bind_remaining(out, 2, pts, 2, 2), 0, "remaining past end is empty");
    bind_eq(follow_bind_remaining(out, 2, nullptr, 0, 0), 0, "null path empty");
  }

  {
    FollowNeighbor nbs[2];
    FollowVec p;
    p.x = 40;
    p.y = 8;
    FollowVec v;
    v.x = 5;
    v.y = 0;
    const int n = follow_bind_add_neighbor(nbs, 2, 0, p, v, 15, 1);
    bind_eq(n, 1, "one neighbor packed");
    bind_eq(nbs[0].pos.x, 40, "neighbor pos x");
    bind_eq(nbs[0].vel.x, 5, "neighbor vel x");
    bind_eq(nbs[0].radius, 15, "neighbor radius");
    bind_eq(nbs[0].moving, 1, "walking neighbor moving=1");
    bind_eq(follow_bind_add_neighbor(nbs, 1, 1, p, v, 15, 0), 1, "cap stops extra neighbor");
  }

  bind_eq(follow_bind_radius(15, 15, 16, 15), 16, "radius is max dimension");
  bind_eq(follow_bind_speed(0, 5), 5, "desired speed is top speed (dragoon ~5)");
  bind_eq(follow_bind_absolute_waypoint_i(4, 1), 5, "remaining index maps back onto short_path");

  {
    FollowVec wps[2];
    wps[0].x = 10;
    wps[0].y = 0;
    wps[1].x = 20;
    wps[1].y = 0;
    FollowNeighbor nbs[1];
    nbs[0].pos.x = 8;
    nbs[0].pos.y = 0;
    nbs[0].vel.x = 0;
    nbs[0].vel.y = 0;
    nbs[0].radius = 8;
    nbs[0].moving = 1;
    FollowVec pos;
    pos.x = 0;
    pos.y = 0;
    FollowVec vel;
    vel.x = 5;
    vel.y = 0;
    FollowVec tgt;
    tgt.x = 100;
    tgt.y = 0;
    const FollowInput in = follow_bind_make_input(FollowNavmesh, pos, vel, tgt, 8, 5, wps, 2, 0,
                                                 nbs, 1, 3);
    bind_eq((int)in.mode, (int)FollowNavmesh, "bind mode");
    bind_eq(in.pos.x, 0, "bind pos");
    bind_eq(in.move_target.x, 100, "bind move_target");
    bind_eq(in.waypoint_n, 2, "bind waypoint_n remaining");
    bind_eq(in.waypoint_i, 0, "bind remaining starts at 0");
    bind_eq(in.neighbor_n, 1, "bind neighbor_n");
    bind_eq(in.neighbors[0].moving, 1, "bind walking ally");
    bind_eq(in.collision_counter, 3, "bind collision_counter");
    const FollowOutput out = follow_step(in);
    bind_eq((int)out.act, (int)FollowActOriginal, "in-game step is original path");
  }

  {
    FollowVec pos;
    pos.x = 0;
    pos.y = 0;
    FollowVec vel;
    vel.x = 0;
    vel.y = 0;
    FollowVec tgt;
    tgt.x = 50;
    tgt.y = 0;
    const FollowInput in =
        follow_bind_make_input(FollowOriginal, pos, vel, tgt, 8, 5, nullptr, 0, 0, nullptr, 0, 0);
    const FollowOutput out = follow_step(in);
    bind_eq((int)out.act, (int)FollowActOriginal, "Original bind -> FollowActOriginal");
  }

  bind_eq((int)follow_mode_sanitize(0), (int)FollowOriginal, "sanitize Original");
  bind_eq((int)follow_mode_sanitize(99), (int)FollowOriginal, "sanitize unknown -> Original");
  bind_eq((int)follow_mode_next(FollowOriginal), (int)FollowNavmesh, "F6 orig -> mesh");
  bind_eq((int)follow_mode_next(FollowNavmesh), (int)FollowOriginal, "F6 mesh -> orig");

  if (std::strcmp(follow_mode_hud_short(FollowOriginal), "0 orig") != 0) {
    bind_fail("HUD short Original is 0 orig");
  }
  if (std::strcmp(follow_mode_hud_short(FollowNavmesh), "1 mesh") != 0) {
    bind_fail("HUD short Navmesh is 1 mesh");
  }

  return g_bind_fails;
}
