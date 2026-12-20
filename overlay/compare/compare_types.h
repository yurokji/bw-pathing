#pragma once

// A is the original region path. B is the navmesh path. C and D are gone.

enum ComparePreprocess { ComparePreOff = 0, ComparePreOn = 1 };
enum CompareFollower { CompareFollowOriginal = 0, CompareFollowOrca = 1 };

enum CompareCellId { CompareCellA = 0, CompareCellB = 1, CompareCellC = 2, CompareCellD = 3 };

enum { CompareTMaxFrames = 24 * 60 * 2 };
enum { CompareRepeats = 5 };
enum { CompareJitterPx = 4 };
enum { CompareRecommandMinFrames = 8 };
enum { CompareSlotMaxRadiusTiles = 32 };
enum { CompareWidthMarginTiles = 1 };
enum { CompareOrcaTauFrames = 8 };
enum { CompareOrcaLookAheadFrames = 4 };
enum { CompareMaxUnits = 128 };
enum { CompareMaxWaypoints = 32 };
enum { CompareMaxPortals = 256 };
enum { CompareWatchSquads = 4 };
enum { CompareWatchSquadSize = 24 };
enum { CompareWatchUnits = CompareWatchSquads * CompareWatchSquadSize };
enum { CompareWatchPitchPx = 40 };
enum { CompareWatchSquadGapPx = 220 };

inline void compare_watch_unit_pos(int i, int origin_x, int origin_y, int ix, int iy, int* px, int* py) {
  if (!px || !py) {
    return;
  }
  if (i < 0) {
    i = 0;
  }
  const int squad = i / CompareWatchSquadSize;
  const int k = i % CompareWatchSquadSize;
  const int col = k % 6;
  const int row = k / 6;
  const int sc = squad % 2;
  const int sr = squad / 2;
  *px = origin_x + ix * (160 + col * CompareWatchPitchPx + sc * CompareWatchSquadGapPx);
  *py = origin_y + iy * (80 + row * CompareWatchPitchPx + sr * CompareWatchSquadGapPx);
}

inline const char* compare_cell_name(CompareCellId id) {
  switch (id) {
    case CompareCellA:
      return "A";
    case CompareCellB:
      return "B";
    case CompareCellC:
      return "C";
    case CompareCellD:
      return "D";
    default:
      return "?";
  }
}

inline ComparePreprocess compare_cell_preprocess(CompareCellId id) {
  return (id == CompareCellB || id == CompareCellD) ? ComparePreOn : ComparePreOff;
}

inline CompareFollower compare_cell_follower(CompareCellId id) {
  (void)id;
  return CompareFollowOriginal;
}

inline int compare_cell_navmesh(CompareCellId id) {
  return id == CompareCellB ? 1 : 0;
}

// Batch runner (default): max speed + leaveGame when JSON is written.
// Watch: human looks at the window; keep default speed and do not close.
inline int compare_env_flag_on(const char* v) {
  return (v && v[0] && v[0] != '0') ? 1 : 0;
}

inline int compare_watch_leaves_game(int watch_on) {
  return watch_on ? 0 : 1;
}

inline int compare_watch_uses_fast_speed(int watch_on) {
  return watch_on ? 0 : 1;
}

inline int compare_r_tiles(int r_px) {
  if (r_px <= 0) {
    return 1;
  }
  return (r_px + 7) / 8;
}

inline int compare_arrive_px(int r_px) {
  return r_px > 16 ? r_px : 16;
}

inline int compare_seed(int scenario_id, int repeat) {
  return scenario_id * 100 + repeat;
}

struct CompareVec {
  int x;
  int y;
};

struct CompareUnitDesc {
  int id;
  int r_px;
  int half_w_px;
  int half_h_px;
  int v_max_px;  // pixel/frame, integer
  CompareVec pos;
};

struct CompareMotionCommand {
  enum Kind { MoveTo = 0, SetVelocity = 1, Stop = 2 };
  Kind kind;
  int x;
  int y;
  int vx;
  int vy;
  int velocity_demoted;  // 1 if SET_VELOCITY became MOVE_TO
};

struct ComparePath {
  CompareVec waypoints[CompareMaxWaypoints];
  int n;
  int unreachable;
};

struct CompareSlotResult {
  CompareVec slots[CompareMaxUnits];
  int n;
  const char* assigner_name;
};
