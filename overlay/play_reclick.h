#pragma once
#include <cstdlib>
#include <cstring>

// A player who keeps clicking: the units still on their way are given the same
// order again every so many frames (the rule of flowbench's FLOWBENCH_RECLICK).
//   all:<frames>    everyone who has not arrived
//   stuck:<frames>  those that came less than a quarter of the way they could
//                   have walked since the last look
struct PlayReclick {
  int who = 0;    // 0 nobody, 1 all, 2 stuck
  int every = 0;  // frames
};

enum { PLAY_FRAMES_PER_SECOND = 24 };  // "fastest": 42 ms a frame

inline PlayReclick play_reclick_parse(const char* s) {
  PlayReclick r;
  if (!s) return r;
  const char* c = std::strchr(s, ':');
  if (!c) return r;
  const int every = std::atoi(c + 1);
  const size_t n = (size_t)(c - s);
  const int who = n == 3 && !std::strncmp(s, "all", 3) ? 1 : n == 5 && !std::strncmp(s, "stuck", 5) ? 2 : 0;
  if (every <= 0 || !who) return r;
  r.who = who;
  r.every = every;
  return r;
}

inline bool play_reclick_due(const PlayReclick& r, int frames_since_order) {
  return r.who && frames_since_order > 0 && frames_since_order % r.every == 0;
}

// moved: pixels since the last look; speed: pixels per frame.
inline bool play_reclick_wants(const PlayReclick& r, double moved, double speed) {
  return r.who == 1 || (r.who == 2 && moved < speed * r.every / 4);
}

// A digit 5 wide and 7 high, for drawing large: row 0 at the top, bit 4 at the
// left. (play_glyph_5x7 has five rows of a digit, which shows when enlarged.)
inline int play_digit_row(char c, int row) {
  static const unsigned char d[10][7] = {
    {14, 17, 19, 21, 25, 17, 14}, {4, 12, 4, 4, 4, 4, 14}, {14, 17, 1, 2, 4, 8, 31}, {31, 2, 4, 2, 1, 17, 14}, {2, 6, 10, 18, 31, 2, 2},
    {31, 16, 30, 1, 1, 17, 14}, {6, 8, 16, 30, 17, 17, 14}, {31, 1, 2, 4, 8, 8, 8}, {14, 17, 17, 14, 17, 17, 14}, {14, 17, 17, 15, 1, 2, 12},
  };
  if (c < '0' || c > '9' || row < 0 || row > 6) return 0;
  return d[c - '0'][row];
}
