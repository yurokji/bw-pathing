#pragma once

#include "compare_types.h"

// Lost Temple 128x128 tiles (4096 px). Numbers are offsets from the human
// start location pixel (nexus center) unless abs_* is set.
// S1: stay in the main (no ramp). S2/S3: rally at 12 o'clock start (abs).

enum CompareScenarioId {
  CompareS1OpenRally = 1,
  CompareS2SingleChokeSame = 2,
  CompareS3SingleChokeMixed = 3,
  CompareS4TwoChoke = 4
};

struct CompareChokeLine {
  CompareVec a_px;
  CompareVec b_px;
  int present;
};

struct CompareScenario {
  CompareScenarioId id;
  const char* name;
  const char* map_name;
  int n_small;
  int n_large;
  int small_r_px;
  int large_r_px;
  int small_v_max;
  int large_v_max;
  // Rally: if use_abs_g, g_px is map-absolute; else offset from player start.
  int use_abs_g;
  CompareVec g_px;
  // Unit spawn: 6xN grid, pitch 48, centered on player start + spawn_offset.
  CompareVec spawn_offset;
  int spawn_pitch_px;
  CompareChokeLine choke0;
  CompareChokeLine choke1;
};

// Dragoon box ~15-16 px half; Zealot similar. Spec: r_px = max(half_w, half_h).
enum { CompareDragoonRPx = 16 };
enum { CompareZealotRPx = 12 };
enum { CompareDragoonVMax = 5 };
enum { CompareZealotVMax = 4 };

inline CompareScenario compare_scenario(CompareScenarioId id) {
  CompareScenario s;
  s.id = id;
  s.map_name = "(4)Lost Temple";
  s.n_small = 12;
  s.n_large = 0;
  s.small_r_px = CompareZealotRPx;
  s.large_r_px = CompareDragoonRPx;
  s.small_v_max = CompareZealotVMax;
  s.large_v_max = CompareDragoonVMax;
  s.use_abs_g = 0;
  s.g_px.x = 96;
  s.g_px.y = -192;
  s.spawn_offset.x = 0;
  s.spawn_offset.y = 0;
  s.spawn_pitch_px = 48;
  s.choke0.present = 0;
  s.choke1.present = 0;
  s.choke0.a_px.x = 0;
  s.choke0.a_px.y = 0;
  s.choke0.b_px.x = 0;
  s.choke0.b_px.y = 0;
  s.choke1 = s.choke0;

  if (id == CompareS1OpenRally) {
    s.name = "S1_OpenRally";
    s.n_small = 12;
    s.n_large = 0;
    s.small_r_px = CompareDragoonRPx;
    s.small_v_max = CompareDragoonVMax;
    s.use_abs_g = 0;
    s.g_px.x = 192;
    s.g_px.y = -128;
  } else if (id == CompareS2SingleChokeSame) {
    s.name = "S2_SingleChokeSame";
    s.n_small = 12;
    s.n_large = 0;
    s.use_abs_g = 1;
    s.g_px.x = 1952;
    s.g_px.y = 192;
    s.choke0.present = 1;
    // West-main ramp lip (filled after a live dump; line is walk-tile centers).
    s.choke0.a_px.x = 900;
    s.choke0.a_px.y = 1800;
    s.choke0.b_px.x = 1100;
    s.choke0.b_px.y = 1800;
  } else if (id == CompareS3SingleChokeMixed) {
    s.name = "S3_SingleChokeMixed";
    s.n_small = 8;
    s.n_large = 4;
    s.use_abs_g = 1;
    s.g_px.x = 1952;
    s.g_px.y = 192;
    s.choke0.present = 1;
    s.choke0.a_px.x = 900;
    s.choke0.a_px.y = 1800;
    s.choke0.b_px.x = 1100;
    s.choke0.b_px.y = 1800;
  } else {
    s.name = "S4_TwoChoke";
    s.n_small = 16;
    s.n_large = 0;
    s.use_abs_g = 1;
    s.g_px.x = 1952;
    s.g_px.y = 192;
    s.choke0.present = 1;
    s.choke1.present = 1;
    s.choke0.a_px.x = 900;
    s.choke0.a_px.y = 1800;
    s.choke0.b_px.x = 1100;
    s.choke0.b_px.y = 1800;
    s.choke1.a_px.x = 900;
    s.choke1.a_px.y = 2200;
    s.choke1.b_px.x = 1100;
    s.choke1.b_px.y = 2200;
  }
  return s;
}

inline int compare_scenario_n_units(const CompareScenario* s) {
  if (!s) {
    return 0;
  }
  return s->n_small + s->n_large;
}
