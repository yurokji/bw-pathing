#pragma once
#include <cstring>

enum { PLAY_SCENARIO_NONE = 0, PLAY_SCENARIO_8TO12 = 1 };
enum { PLAY_UT_DRAGOON = 66, PLAY_UT_NEXUS = 154, PLAY_UT_PYLON = 156, PLAY_UT_GATEWAY = 160 };

inline int play_scenario_id_from_name(const char* name) {
  if (!name) return PLAY_SCENARIO_NONE;
  if (std::strcmp(name, "8to12") == 0) return PLAY_SCENARIO_8TO12;
  return PLAY_SCENARIO_NONE;
}

inline int play_scenario_pylons(int id) { return id == PLAY_SCENARIO_8TO12 ? 8 : 0; }
inline int play_scenario_gateways(int id) { return id == PLAY_SCENARIO_8TO12 ? 3 : 0; }
inline int play_scenario_dragoons(int id) { return id == PLAY_SCENARIO_8TO12 ? 24 : 0; }

// How many squads of twelve dragoons the scenario starts with:
// BW_PATHING_SQUADS=1..8 (`run-lost-temple --squads`), 2 when it is not set.
// Eight are 96 dragoons, 192 of the 200 supply a player can have.
enum { PLAY_SCENARIO_SQUADS = 2, PLAY_SCENARIO_SQUADS_MAX = 8, PLAY_SCENARIO_SQUAD_SIZE = 12 };
inline int play_scenario_squads(const char* value) {
  if (!value || value[0] < '1' || value[0] > '0' + PLAY_SCENARIO_SQUADS_MAX || value[1]) return PLAY_SCENARIO_SQUADS;
  return value[0] - '0';
}

// hour 1..12, y-down pixels, components * 1000. hour 12 = (0,-1000).
inline void play_scenario_clock_dir(int hour, int* dx, int* dy) {
  static const int kdx[13] = {0, 500, 866, 1000, 866, 500, 0, -500, -866, -1000, -866, -500, 0};
  static const int kdy[13] = {0, -866, -500, 0, 500, 866, 1000, 866, 500, 0, -500, -866, -1000};
  if (hour < 1 || hour > 12) {
    if (dx) *dx = 0;
    if (dy) *dy = 0;
    return;
  }
  if (dx) *dx = kdx[hour];
  if (dy) *dy = kdy[hour];
}

inline int play_scenario_pick_start_index(const int* xs, const int* ys, int n, int map_w, int map_h,
                                          int hour) {
  if (!xs || !ys || n <= 0) return -1;
  int dx = 0, dy = 0;
  play_scenario_clock_dir(hour, &dx, &dy);
  const int cx = map_w / 2;
  const int cy = map_h / 2;
  int best = -1;
  long long best_dot = 0;
  for (int i = 0; i < n; ++i) {
    if (xs[i] <= 0 && ys[i] <= 0) continue;
    if (xs[i] < 0 || ys[i] < 0 || xs[i] >= map_w || ys[i] >= map_h) continue;
    long long vx = (long long)xs[i] - cx;
    long long vy = (long long)ys[i] - cy;
    long long dot = vx * dx + vy * dy;
    if (best < 0 || dot > best_dot) {
      best = i;
      best_dot = dot;
    }
  }
  return best;
}

inline bool play_scenario_in_psi(int pylon_x, int pylon_y, int wx, int wy) {
  int relx = wx - pylon_x;
  int rely = wy - pylon_y;
  unsigned x = relx < 0 ? (unsigned)(-relx) : (unsigned)relx;
  unsigned y = rely < 0 ? (unsigned)(-rely) : (unsigned)rely;
  if (x >= 256) return false;
  if (y >= 160) return false;
  if (relx < 0) --x;
  if (rely < 0) --y;
  static const unsigned char mask[5][8] = {
      {1, 1, 1, 1, 1, 1, 1, 1}, {1, 1, 1, 1, 1, 1, 1, 1}, {1, 1, 1, 1, 1, 1, 1, 0},
      {1, 1, 1, 1, 1, 1, 0, 0}, {1, 1, 1, 0, 0, 0, 0, 0}};
  return mask[y / 32u][x / 32u] != 0;
}

struct PlayScenarioSpawn {
  int unit_type;
  int x;
  int y;
};

inline int play_scenario_inward_cardinal(int start_x, int start_y, int map_w, int map_h) {
  int vx = map_w / 2 - start_x;
  int vy = map_h / 2 - start_y;
  if (vx < 0) vx = -vx;
  int ay = vy < 0 ? -vy : vy;
  if (vx >= ay) return (map_w / 2 >= start_x) ? 1 : 3;
  return (map_h / 2 >= start_y) ? 2 : 0;
}

inline int play_scenario_layout(int id, int start_x, int start_y, int map_w, int map_h,
                                PlayScenarioSpawn* out, int cap) {
  if (!out || cap <= 0 || id != PLAY_SCENARIO_8TO12) return 0;
  int card = play_scenario_inward_cardinal(start_x, start_y, map_w, map_h);
  int ix = 0, iy = 0, rx = 0, ry = 0;
  if (card == 0) { iy = -1; rx = 1; }
  else if (card == 1) { ix = 1; ry = 1; }
  else if (card == 2) { iy = 1; rx = -1; }
  else { ix = -1; ry = -1; }
  auto put = [&](int type, int lx, int ly, int* n) {
    if (*n >= cap) return;
    out[*n].unit_type = type;
    out[*n].x = start_x + rx * lx + ix * ly;
    out[*n].y = start_y + ry * lx + iy * ly;
    ++(*n);
  };
  int n = 0;
  static const int px[8] = {-192, -96, 0, 96, 192, -256, 256, -256};
  static const int py[8] = {240, 240, 240, 240, 240, 128, 128, 240};
  for (int i = 0; i < 8; ++i) put(PLAY_UT_PYLON, px[i], py[i], &n);
  static const int gx[3] = {-160, 0, 160};
  for (int i = 0; i < 3; ++i) put(PLAY_UT_GATEWAY, gx[i], 128, &n);
  for (int row = 0; row < 4; ++row) {
    for (int col = 0; col < 6; ++col) {
      put(PLAY_UT_DRAGOON, -120 + col * 48, 320 + row * 48, &n);
    }
  }
  return n;
}
