#pragma once

// Path-overlay mapping from docs/play-ui.md §15. Engine-free: state + collision + age -> caption.
// Palette indices match BWAPI::Colors / OpenBW indexed buffer.

#include <cstdint>
#include <cstring>

enum {
  PLAY_UM_Init = 0x00,
  PLAY_UM_InitSeq = 0x01,
  PLAY_UM_Lump = 0x02,
  PLAY_UM_Turret = 0x03,
  PLAY_UM_Bunker = 0x04,
  PLAY_UM_BldgTurret = 0x05,
  PLAY_UM_Hidden = 0x06,
  PLAY_UM_Flyer = 0x07,
  PLAY_UM_FakeFlyer = 0x08,
  PLAY_UM_AtRest = 0x09,
  PLAY_UM_Dormant = 0x0A,
  PLAY_UM_AtMoveTarget = 0x0B,
  PLAY_UM_CheckIllegal = 0x0C,
  PLAY_UM_MoveToLegal = 0x0D,
  PLAY_UM_LumpWannabe = 0x0E,
  PLAY_UM_FailedPath = 0x0F,
  PLAY_UM_RetryPath = 0x10,
  PLAY_UM_StartPath = 0x11,
  PLAY_UM_UIOrderDelay = 0x12,
  PLAY_UM_TurnAndStart = 0x13,
  PLAY_UM_FaceTarget = 0x14,
  PLAY_UM_NewMoveTarget = 0x15,
  PLAY_UM_AnotherPath = 0x16,
  PLAY_UM_Repath = 0x17,
  PLAY_UM_RepathMovers = 0x18,
  PLAY_UM_FollowPath = 0x19,
  PLAY_UM_ScoutPath = 0x1A,
  PLAY_UM_ScoutFree = 0x1B,
  PLAY_UM_FixCollision = 0x1C,
  PLAY_UM_WaitFree = 0x1D,
  PLAY_UM_GetFree = 0x1E,
  PLAY_UM_SlidePrep = 0x1F,
  PLAY_UM_SlideFree = 0x20,
  PLAY_UM_ForceMoveFree = 0x21,
  PLAY_UM_FixTerrain = 0x22,
  PLAY_UM_TerrainSlide = 0x23
};

enum PlayPathCaption {
  PlayPathCaption_Slide = 0,
  PlayPathCaption_FixTerrain = 1,
  PlayPathCaption_FixCollision = 2,
  PlayPathCaption_WaitBlocked = 3,
  PlayPathCaption_FollowWait = 4,
  PlayPathCaption_Repath = 5,
  PlayPathCaption_AgeDiscard = 6,
  PlayPathCaption_Follow = 7,
  PlayPathCaption_Stop = 8,
  PlayPathCaption_Other = 9
};

enum {
  PLAY_PATH_COLOR_FOLLOW = 117,      // green
  PLAY_PATH_COLOR_WAIT = 164,        // purple
  PLAY_PATH_COLOR_SLIDE = 159,       // teal
  PLAY_PATH_COLOR_REPATH = 179,      // orange
  PLAY_PATH_COLOR_STOP = 111,        // red
  PLAY_PATH_COLOR_FIXCOLLISION = 135,// yellow
  PLAY_PATH_COLOR_OTHER = 74,        // grey
  PLAY_PATH_COLOR_GHOST = 74,
  PLAY_PATH_COLOR_WHITE = 255,
  PLAY_PATH_COLOR_PATH = 50,        // bright cyan — visible on dark terrain
  PLAY_PATH_COLOR_PATH2 = 168,      // lime
  PLAY_PATH_COLOR_LONG = 135,       // yellow region path
  PLAY_PATH_COLOR_TRAVELED = 31,    // light grey, still visible
  PLAY_PATH_AGE_LIMIT = 150
};

inline bool play_path_is_slide(int state) {
  return state == PLAY_UM_SlidePrep || state == PLAY_UM_SlideFree || state == PLAY_UM_GetFree ||
         state == PLAY_UM_ForceMoveFree || state == PLAY_UM_TerrainSlide;
}

inline bool play_path_is_repath(int state) {
  return state == PLAY_UM_Repath || state == PLAY_UM_RepathMovers || state == PLAY_UM_AnotherPath ||
         state == PLAY_UM_RetryPath || state == PLAY_UM_StartPath;
}

inline bool play_path_is_stop(int state) {
  return state == PLAY_UM_FailedPath || state == PLAY_UM_AtMoveTarget || state == PLAY_UM_AtRest;
}

// Priority table in play-ui.md §15.3. just_repath is true on the frame creation_frame changed
// after the path was already at least PLAY_PATH_AGE_LIMIT frames old.
inline PlayPathCaption play_path_classify(int movement_state, int collision_counter, int path_age,
                                          int just_repath) {
  if (play_path_is_slide(movement_state)) {
    return PlayPathCaption_Slide;
  }
  if (movement_state == PLAY_UM_FixTerrain) {
    return PlayPathCaption_FixTerrain;
  }
  if (movement_state == PLAY_UM_FixCollision) {
    return PlayPathCaption_FixCollision;
  }
  if (movement_state == PLAY_UM_WaitFree) {
    return PlayPathCaption_WaitBlocked;
  }
  if (movement_state == PLAY_UM_FollowPath && collision_counter >= 1) {
    return PlayPathCaption_FollowWait;
  }
  if (play_path_is_repath(movement_state)) {
    return PlayPathCaption_Repath;
  }
  if (path_age >= PLAY_PATH_AGE_LIMIT && just_repath) {
    return PlayPathCaption_AgeDiscard;
  }
  if (movement_state == PLAY_UM_FollowPath || movement_state == PLAY_UM_ScoutPath) {
    return PlayPathCaption_Follow;
  }
  if (play_path_is_stop(movement_state)) {
    return PlayPathCaption_Stop;
  }
  return PlayPathCaption_Other;
}

inline const char* play_path_caption_ko(PlayPathCaption id) {
  switch (id) {
    case PlayPathCaption_Slide:
      return "옆걸음";
    case PlayPathCaption_FixTerrain:
      return "지형에 막힘";
    case PlayPathCaption_FixCollision:
      return "쿵 (유닛)";
    case PlayPathCaption_WaitBlocked:
      return "앞기에 막혀 대기";
    case PlayPathCaption_FollowWait:
      return "추종·앞기 대기";
    case PlayPathCaption_Repath:
      return "다시 짜기";
    case PlayPathCaption_AgeDiscard:
      return "나이 150, 목록 폐기 후 재탐색";
    case PlayPathCaption_Follow:
      return "추종";
    case PlayPathCaption_Stop:
      return "도착 처리";
    default:
      return "엔진 상태";
  }
}

inline const char* play_path_symbol(PlayPathCaption id) {
  switch (id) {
    case PlayPathCaption_Slide:
      return "/";
    case PlayPathCaption_FixTerrain:
      return "#";
    case PlayPathCaption_FixCollision:
      return "X";
    case PlayPathCaption_WaitBlocked:
    case PlayPathCaption_FollowWait:
      return "...";
    case PlayPathCaption_Repath:
      return "*";
    case PlayPathCaption_AgeDiscard:
      return "o";
    case PlayPathCaption_Follow:
      return ">";
    case PlayPathCaption_Stop:
      return "O";
    default:
      return "?";
  }
}

inline uint8_t play_path_color(PlayPathCaption id) {
  switch (id) {
    case PlayPathCaption_Slide:
      return PLAY_PATH_COLOR_SLIDE;
    case PlayPathCaption_FixTerrain:
    case PlayPathCaption_Repath:
    case PlayPathCaption_AgeDiscard:
      return PLAY_PATH_COLOR_REPATH;
    case PlayPathCaption_FixCollision:
      return PLAY_PATH_COLOR_FIXCOLLISION;
    case PlayPathCaption_WaitBlocked:
    case PlayPathCaption_FollowWait:
      return PLAY_PATH_COLOR_WAIT;
    case PlayPathCaption_Follow:
      return PLAY_PATH_COLOR_FOLLOW;
    case PlayPathCaption_Stop:
      return PLAY_PATH_COLOR_STOP;
    default:
      return PLAY_PATH_COLOR_OTHER;
  }
}

inline uint8_t play_path_seg_color(uint8_t base, int seg) {
  // Nearby palette slots so consecutive short_path edges don't melt into one ribbon.
  int d = (seg % 3) - 1;
  int v = (int)base + d;
  if (v < 1) {
    v = 1;
  }
  if (v > 254) {
    v = 254;
  }
  return (uint8_t)v;
}

inline const char* play_path_state_name(int state) {
  switch (state) {
    case PLAY_UM_Init:
      return "UM_Init";
    case PLAY_UM_InitSeq:
      return "UM_InitSeq";
    case PLAY_UM_Lump:
      return "UM_Lump";
    case PLAY_UM_Turret:
      return "UM_Turret";
    case PLAY_UM_Bunker:
      return "UM_Bunker";
    case PLAY_UM_BldgTurret:
      return "UM_BldgTurret";
    case PLAY_UM_Hidden:
      return "UM_Hidden";
    case PLAY_UM_Flyer:
      return "UM_Flyer";
    case PLAY_UM_FakeFlyer:
      return "UM_FakeFlyer";
    case PLAY_UM_AtRest:
      return "UM_AtRest";
    case PLAY_UM_Dormant:
      return "UM_Dormant";
    case PLAY_UM_AtMoveTarget:
      return "UM_AtMoveTarget";
    case PLAY_UM_CheckIllegal:
      return "UM_CheckIllegal";
    case PLAY_UM_MoveToLegal:
      return "UM_MoveToLegal";
    case PLAY_UM_LumpWannabe:
      return "UM_LumpWannabe";
    case PLAY_UM_FailedPath:
      return "UM_FailedPath";
    case PLAY_UM_RetryPath:
      return "UM_RetryPath";
    case PLAY_UM_StartPath:
      return "UM_StartPath";
    case PLAY_UM_UIOrderDelay:
      return "UM_UIOrderDelay";
    case PLAY_UM_TurnAndStart:
      return "UM_TurnAndStart";
    case PLAY_UM_FaceTarget:
      return "UM_FaceTarget";
    case PLAY_UM_NewMoveTarget:
      return "UM_NewMoveTarget";
    case PLAY_UM_AnotherPath:
      return "UM_AnotherPath";
    case PLAY_UM_Repath:
      return "UM_Repath";
    case PLAY_UM_RepathMovers:
      return "UM_RepathMovers";
    case PLAY_UM_FollowPath:
      return "UM_FollowPath";
    case PLAY_UM_ScoutPath:
      return "UM_ScoutPath";
    case PLAY_UM_ScoutFree:
      return "UM_ScoutFree";
    case PLAY_UM_FixCollision:
      return "UM_FixCollision";
    case PLAY_UM_WaitFree:
      return "UM_WaitFree";
    case PLAY_UM_GetFree:
      return "UM_GetFree";
    case PLAY_UM_SlidePrep:
      return "UM_SlidePrep";
    case PLAY_UM_SlideFree:
      return "UM_SlideFree";
    case PLAY_UM_ForceMoveFree:
      return "UM_ForceMoveFree";
    case PLAY_UM_FixTerrain:
      return "UM_FixTerrain";
    case PLAY_UM_TerrainSlide:
      return "UM_TerrainSlide";
    default:
      return "UM_Unknown";
  }
}

// Decode one UTF-8 code point. Returns bytes consumed (0 at end / invalid).
inline int play_utf8_next(const char* s, uint32_t* cp) {
  if (s == nullptr || *s == 0) {
    if (cp) {
      *cp = 0;
    }
    return 0;
  }
  const unsigned char b0 = (unsigned char)s[0];
  if (b0 < 0x80) {
    if (cp) {
      *cp = b0;
    }
    return 1;
  }
  if ((b0 & 0xe0) == 0xc0 && (unsigned char)s[1] != 0) {
    if (cp) {
      *cp = ((uint32_t)(b0 & 0x1f) << 6) | (uint32_t)((unsigned char)s[1] & 0x3f);
    }
    return 2;
  }
  if ((b0 & 0xf0) == 0xe0 && (unsigned char)s[1] != 0 && (unsigned char)s[2] != 0) {
    if (cp) {
      *cp = ((uint32_t)(b0 & 0x0f) << 12) | ((uint32_t)((unsigned char)s[1] & 0x3f) << 6) |
            (uint32_t)((unsigned char)s[2] & 0x3f);
    }
    return 3;
  }
  if ((b0 & 0xf8) == 0xf0 && (unsigned char)s[1] != 0 && (unsigned char)s[2] != 0 &&
      (unsigned char)s[3] != 0) {
    if (cp) {
      *cp = ((uint32_t)(b0 & 0x07) << 18) | ((uint32_t)((unsigned char)s[1] & 0x3f) << 12) |
            ((uint32_t)((unsigned char)s[2] & 0x3f) << 6) | (uint32_t)((unsigned char)s[3] & 0x3f);
    }
    return 4;
  }
  if (cp) {
    *cp = b0;
  }
  return 1;
}

// 8x8 hangul jamo, bit (row*8+col), col 0 = left. Compact geometric shapes.
inline uint64_t play_hangul_cho(int cho) {
  static const uint64_t k[] = {
      0x001010107e000000ULL,  // ㄱ
      0x00242424fe000000ULL,  // ㄲ
      0x003e0808087c0000ULL,  // ㄴ
      0x007c10107c000000ULL,  // ㄷ
      0x00fe2424fe000000ULL,  // ㄸ
      0x00287c4828000000ULL,  // ㄹ
      0x003c24243c000000ULL,  // ㅁ
      0x007e42427e000000ULL,  // ㅂ
      0x00ff8181ff000000ULL,  // ㅃ
      0x0024442810000000ULL,  // ㅅ
      0x00a6aa5438000000ULL,  // ㅆ
      0x003c42423c000000ULL,  // ㅇ
      0x0024447c28000000ULL,  // ㅈ
      0x00a6aafe54380000ULL,  // ㅉ
      0x007e10107e000000ULL,  // ㅊ
      0x001010107e101000ULL,  // ㅋ
      0x007c10107c101000ULL,  // ㅌ
      0x007e42427e101000ULL,  // ㅍ
      0x0024442810280000ULL   // ㅎ
  };
  if (cho < 0 || cho > 18) {
    return 0;
  }
  return k[cho];
}

inline uint64_t play_hangul_jung(int jung) {
  static const uint64_t k[] = {
      0x1010101e10101000ULL,  // ㅏ
      0x10101e1e10101000ULL,  // ㅐ
      0x10101e101e101000ULL,  // ㅑ
      0x10101e1e1e101000ULL,  // ㅒ
      0x1010781010101000ULL,  // ㅓ
      0x1010787810101000ULL,  // ㅔ
      0x1078101078101000ULL,  // ㅕ
      0x1078781078101000ULL,  // ㅖ
      0x0000007c00101000ULL,  // ㅗ
      0x0000007c001e1000ULL,  // ㅘ
      0x0000007c001e1e00ULL,  // ㅙ
      0x0000007c00101010ULL,  // ㅚ
      0x00007c007c001000ULL,  // ㅛ
      0x1010007c00000000ULL,  // ㅜ
      0x1010007c00780000ULL,  // ㅝ
      0x1010007c00787800ULL,  // ㅞ
      0x1010107c00000000ULL,  // ㅟ
      0x10107c007c000000ULL,  // ㅠ
      0x000000fe00000000ULL,  // ㅡ
      0x101010fe10101000ULL,  // ㅢ
      0x1010101010101000ULL   // ㅣ
  };
  if (jung < 0 || jung > 20) {
    return 0;
  }
  return k[jung];
}

inline uint64_t play_hangul_jong(int jong) {
  // jong 0 is none; 1..27 reuse choseong-like shapes shifted down.
  if (jong <= 0) {
    return 0;
  }
  static const int map[] = {
      0,  0,  1,  0,  2,  2,  2,  3,  5,  5,  5,  5,  5,  5,  5,  6,
      7,  7,  9,  10, 11, 12, 14, 15, 16, 17, 18
  };
  int cho = 0;
  if (jong >= 1 && jong <= 27) {
    cho = map[jong - 1];
  }
  uint64_t g = play_hangul_cho(cho);
  return g >> 16;
}

inline void play_hangul_or(uint8_t rows[8], uint64_t bits) {
  for (int r = 0; r < 8; ++r) {
    uint8_t byte = 0;
    for (int c = 0; c < 8; ++c) {
      if (bits & (1ULL << (r * 8 + c))) {
        byte |= (uint8_t)(1u << (7 - c));
      }
    }
    rows[r] |= byte;
  }
}

// 8x8 hangul syllable bitmap, MSB of each row is the left pixel.
inline void play_hangul_rows(uint32_t cp, uint8_t rows[8]) {
  for (int i = 0; i < 8; ++i) {
    rows[i] = 0;
  }
  if (cp < 0xac00 || cp > 0xd7a3) {
    return;
  }
  const uint32_t s = cp - 0xac00;
  const int cho = (int)(s / 588);
  const int jung = (int)((s % 588) / 28);
  const int jong = (int)(s % 28);
  play_hangul_or(rows, play_hangul_cho(cho));
  play_hangul_or(rows, play_hangul_jung(jung));
  if (jong) {
    play_hangul_or(rows, play_hangul_jong(jong));
  }
}

inline int play_utf8_advance_px(uint32_t cp) {
  if (cp >= 0xac00 && cp <= 0xd7a3) {
    return 9;
  }
  if (cp == 0x00b7) {
    return 6;
  }
  return 6;
}
