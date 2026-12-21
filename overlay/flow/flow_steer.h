#pragma once

// Pick this frame's heading for one unit. Engine-free.
//
// The cost field says where the goal is. This file decides how to get past
// the units in the way: it scores a fan of headings around the preferred one
// by progress, by how soon each would run into a neighbor's box, and by how
// much turning it costs. Boxes never overlap in the engine, so "run into"
// means the boxes would touch.

#include "flow_grid.h"

#include <cmath>
#include <cstdint>

struct FlowBox {
  float l, u, r, d;  // extents from the center: left, up, right, down
};

struct FlowNeighbor {
  float x, y;
  float vx, vy;  // smoothed, pixels per frame
  FlowBox box;
  float weight;  // how much this neighbor counts: 1 = give way to it, less = it gives way
  int id;        // the caller's handle for this neighbor
};

struct FlowSelf {
  float x, y;
  FlowBox box;
  float speed;         // pixels per frame at full speed
  float head_x, head_y;  // unit vector the body faces now
  float pref_x, pref_y;  // unit vector toward the aim point
  int side;            // -1 / 0 / +1: which side this unit last dodged to
  int escape;          // 0 normal, 1 wider fan (stuck for a while)
  int off_grid;        // standing where the grid does not vouch for: go straight for the aim
  float reach = 1e9f;  // frames until the aim point is reached at full speed
  int has_aim = 1;     // 0: standing where it wants to be, pref means nothing
};

struct FlowChoice {
  float dx = 0, dy = 0;  // unit vector. 0,0 = wait this frame
  float score = 0;
  int side = 0;          // side of the chosen heading relative to pref
  int wait = 1;
  float pref_hit = 1e9f; // frames until the preferred heading hits something
};

enum { kFlowHorizon = 10 };

// Frames until my box, moving at (vx,vy) relative to the neighbor, touches
// its box. Returns a value above the horizon when it does not.
inline float flow_time_to_touch(const FlowSelf& me, const FlowNeighbor& n, float vx, float vy, float horizon) {
  // Engine boxes are inclusive pixel ranges: two boxes overlap while the
  // center offset is strictly inside (a-1, b+1). The prediction uses (a, b),
  // one pixel less, so that a unit sliding along a neighbor it touches is
  // not counted as running into it. The engine's own collision test still
  // has the last word on every step.
  const float margin = 0.0f;
  const float ox = n.x - me.x;
  const float oy = n.y - me.y;
  const float ax = -(me.box.l + n.box.r + margin);
  const float bx = (me.box.r + n.box.l + margin);
  const float ay = -(me.box.u + n.box.d + margin);
  const float by = (me.box.d + n.box.u + margin);
  // The offset moves at -(v_me - v_n).
  const float rvx = vx - n.vx;
  const float rvy = vy - n.vy;
  float t0 = 0.0f;
  float t1 = horizon;
  auto slab = [&](float o, float a, float b, float rv) -> bool {
    if (std::fabs(rv) < 1e-4f) return o > a && o < b;
    float ta = (o - b) / rv;
    float tb = (o - a) / rv;
    if (ta > tb) {
      const float tmp = ta;
      ta = tb;
      tb = tmp;
    }
    if (ta > t0) t0 = ta;
    if (tb < t1) t1 = tb;
    return t0 < t1;
  };
  if (!slab(ox, ax, bx, rvx)) return horizon + 1.0f;
  if (!slab(oy, ay, by, rvy)) return horizon + 1.0f;
  // Touching now but sliding apart within a frame is not a hit.
  if (t0 <= 0.0f && t1 < 1.0f) return horizon + 1.0f;
  return t0;
}

inline float flow_hit_penalty(float t, float horizon) {
  if (t > horizon) return 0.0f;
  const float k = 1.0f - t / horizon;
  return k * k;
}

// stand_probe: can the unit's center move `probe` pixels along a heading
// without leaving the standable grid.
inline FlowChoice flow_choose(const FlowGrid& g, const FlowSelf& me, const FlowNeighbor* nb, int nb_n) {
  // Headings tried, as turns from the preferred one: 0, +-22.5, +-45,
  // +-67.5, +-90, +-112.5, +-135 degrees. Cosine and sine are written out
  // instead of computed: the last bit of std::cos differs between C
  // runtimes, and the same game has to play out the same on every machine.
  static const float kCos[13] = {1.0f, 0.923879504f, 0.923879504f, 0.707106769f, 0.707106769f, 0.382683426f, 0.382683426f,
                                 -4.37113883e-08f, -4.37113883e-08f, -0.382683396f, -0.382683396f, -0.707106769f, -0.707106769f};
  static const float kSin[13] = {0.0f, 0.382683456f, -0.382683456f, 0.707106769f, -0.707106769f, 0.923879504f, -0.923879504f,
                                 1.0f, -1.0f, 0.923879564f, -0.923879564f, 0.707106769f, -0.707106769f};
  const int n_angles = me.off_grid ? 1 : (me.escape ? 13 : 9);
  const float horizon = (float)kFlowHorizon;
  FlowChoice best;
  best.score = me.escape ? -0.9f : -0.4f;  // score of waiting
  for (int i = 0; i < n_angles; ++i) {
    const float ca = kCos[i];
    const float sa = kSin[i];
    const float dx = me.pref_x * ca - me.pref_y * sa;
    const float dy = me.pref_x * sa + me.pref_y * ca;
    // Terrain. The preferred heading leads to an aim point the caller has
    // already checked a straight walk to, however close it is. Any other
    // heading has to stay on vouched ground for the next few steps.
    if (i != 0) {
      const int ix = (int)me.x;
      const int iy = (int)me.y;
      if (!flow_los(g, ix, iy, (int)(me.x + dx * 20.0f), (int)(me.y + dy * 20.0f))) continue;
    }
    const float vx = dx * me.speed;
    const float vy = dy * me.speed;
    float pen = 0.0f;
    float soonest = 1e9f;
    for (int k = 0; k < nb_n; ++k) {
      const FlowNeighbor& n = nb[k];
      float t = flow_time_to_touch(me, n, vx, vy, horizon);
      // The walk to the aim point ends there. What the same heading would
      // run into further on is not in the way.
      if (i == 0 && t > me.reach) t = horizon + 1.0f;
      if (t < soonest) soonest = t;
      const float p = flow_hit_penalty(t, horizon) * 2.0f * n.weight;
      if (p > pen) pen = p;
    }
    if (i == 0) {
      best.pref_hit = soonest;
      if (pen == 0.0f) {
        // Nothing in the way of the straight line: take it. The dodging
        // terms below only matter once there is something to dodge.
        best.score = 1.0f;
        best.dx = dx;
        best.dy = dy;
        best.side = 0;
        best.wait = 0;
        return best;
      }
    }
    const float progress = ca;
    const float turn = 0.15f * (1.0f - (dx * me.head_x + dy * me.head_y));
    const int side = kSin[i] > 0.0f ? 1 : (kSin[i] < 0.0f ? -1 : 0);  // which way the turn goes
    const float keep = (side != 0 && side == me.side) ? 0.08f : 0.0f;
    const float score = progress - pen - turn + keep;
    if (score > best.score) {
      best.score = score;
      best.dx = dx;
      best.dy = dy;
      best.side = side;
      best.wait = 0;
    }
  }
  return best;
}

// Neighbors that a heading runs into within `within` frames. Writes their
// ids, soonest first is not guaranteed. Returns how many.
inline int flow_blockers(const FlowSelf& me, const FlowNeighbor* nb, int nb_n, float dx, float dy, float within, int* out,
                         int max_out) {
  int n_out = 0;
  const float vx = dx * me.speed;
  const float vy = dy * me.speed;
  for (int k = 0; k < nb_n && n_out < max_out; ++k) {
    if (flow_time_to_touch(me, nb[k], vx, vy, within) <= within) out[n_out++] = nb[k].id;
  }
  return n_out;
}

// The ground a unit with the right of way is about to take: its box, carried
// from (x,y) along the heading (dx,dy) for `len` pixels - as far as the point
// it is walking to. A unit standing in that ground is in its way.
struct FlowSweep {
  float x, y;
  float dx, dy;
  float len;
  FlowBox box;
};

// Would a unit with extents `mine`, its center on (cx,cy), overlap the swept
// ground, or come within `margin` pixels of it. Exact for boxes: the two
// overlap at some point of the walk, or they never do.
inline bool flow_sweep_hits(const FlowSweep& s, const FlowBox& mine, float cx, float cy, float margin) {
  // Engine boxes are inclusive pixel ranges: they overlap while the offset
  // of the centers is inside [a, b] on both axes.
  const float ax = -(s.box.l + mine.r) - margin;
  const float bx = (s.box.r + mine.l) + margin;
  const float ay = -(s.box.u + mine.d) - margin;
  const float by = (s.box.d + mine.u) + margin;
  float t0 = 0.0f;
  float t1 = s.len;
  // Offset o - v*t has to be in [a,b] for some t in [t0,t1].
  auto slab = [&](float o, float a, float b, float v) -> bool {
    if (std::fabs(v) < 1e-4f) return o >= a && o <= b;
    float ta = (o - b) / v;
    float tb = (o - a) / v;
    if (ta > tb) {
      const float tmp = ta;
      ta = tb;
      tb = tmp;
    }
    if (ta > t0) t0 = ta;
    if (tb < t1) t1 = tb;
    return t0 <= t1;
  };
  return slab(cx - s.x, ax, bx, s.dx) && slab(cy - s.y, ay, by, s.dy);
}
