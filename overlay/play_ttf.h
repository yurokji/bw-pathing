#pragma once

// Rasterize overlay captions with a Windows Hangul TTF.
// 5x7 / 8x8 play glyphs have no Hangul outlines — that is the "¾H°È" junk,
// not a UTF-8 file encoding bug. Prefer 나눔고딕 (NanumGothic.ttf in Windows\Fonts).

#include "play_path.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifndef FR_PRIVATE
#define FR_PRIVATE 0x10
#endif
#endif

struct PlayTtfGlyph {
  uint32_t cp = 0;
  int w = 0;
  int h = 0;
  int xoff = 0;
  int yoff = 0;
  int advance = 0;
  std::vector<uint8_t> cover;
};

struct PlayTtf {
  bool ready = false;
  char face_utf8[64] = {0};
#ifdef _WIN32
  HDC hdc = nullptr;
  HFONT font = nullptr;
  HFONT old_font = nullptr;
  TEXTMETRICW tm {};
#endif
  int ascent = 12;
  int line_h = 16;
  std::vector<PlayTtfGlyph> cache;
};

inline PlayTtf& play_ttf() {
  static PlayTtf t;
  return t;
}

inline bool play_ttf_ready() {
  return play_ttf().ready;
}

inline const char* play_ttf_face() {
  return play_ttf().face_utf8;
}

#ifdef _WIN32
inline void play_ttf_add_files() {
  static const wchar_t* files[] = {L"C:\\Windows\\Fonts\\NanumGothic.ttf",
                                   L"C:\\Windows\\Fonts\\NanumGothicBold.ttf",
                                   L"C:\\Windows\\Fonts\\malgun.ttf",
                                   L"C:\\Windows\\Fonts\\NotoSansKR-Regular.ttf",
                                   L"C:\\Windows\\Fonts\\gulim.ttc",
                                   nullptr};
  for (int i = 0; files[i]; ++i) {
    if (GetFileAttributesW(files[i]) != INVALID_FILE_ATTRIBUTES) {
      AddFontResourceExW(files[i], FR_PRIVATE, nullptr);
    }
  }
}

inline HFONT play_ttf_try_face(const wchar_t* face, int px) {
  return CreateFontW(px, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS,
                     CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, face);
}

inline bool play_ttf_hangul_ok(HDC hdc) {
  wchar_t ch = 0xAC00;  // 가
  WORD gi = 0;
  if (GetGlyphIndicesW(hdc, &ch, 1, &gi, GGI_MARK_NONEXISTING_GLYPHS) == GDI_ERROR) {
    return false;
  }
  if (gi == 0 || gi == 0xffff) {
    return false;
  }
  GLYPHMETRICS gm {};
  MAT2 mat = {};
  mat.eM11.value = 1;
  mat.eM22.value = 1;
  const DWORD sz = GetGlyphOutlineW(hdc, 0xAC00, GGO_GRAY8_BITMAP, &gm, 0, nullptr, &mat);
  if (sz == GDI_ERROR || sz < 16) {
    return false;
  }
  return gm.gmBlackBoxX >= 6 && gm.gmBlackBoxY >= 8;
}

inline void play_ttf_store_face(PlayTtf& t, HDC hdc) {
  wchar_t face[64];
  const int n = GetTextFaceW(hdc, 64, face);
  t.face_utf8[0] = 0;
  if (n > 0) {
    WideCharToMultiByte(CP_UTF8, 0, face, -1, t.face_utf8, (int)sizeof(t.face_utf8), nullptr, nullptr);
  }
}

inline PlayTtf& play_ttf_sm() {
  static PlayTtf t;
  return t;
}

inline bool play_ttf_init_px(PlayTtf& t, int px) {
  if (t.ready) {
    return true;
  }
  play_ttf_add_files();
  t.hdc = CreateCompatibleDC(nullptr);
  if (!t.hdc) {
    return false;
  }
  const wchar_t* faces[] = {L"나눔고딕",
                            L"NanumGothic",
                            L"Nanum Gothic",
                            L"Noto Sans KR",
                            L"맑은 고딕",
                            L"Malgun Gothic",
                            L"한컴 고딕",
                            L"Gulim",
                            L"Dotum",
                            nullptr};
  for (int i = 0; faces[i]; ++i) {
    t.font = play_ttf_try_face(faces[i], px);
    if (!t.font) {
      continue;
    }
    t.old_font = (HFONT)SelectObject(t.hdc, t.font);
    if (play_ttf_hangul_ok(t.hdc)) {
      GetTextMetricsW(t.hdc, &t.tm);
      t.ascent = (int)t.tm.tmAscent;
      t.line_h = (int)t.tm.tmHeight + 2;
      if (t.line_h < 10) {
        t.line_h = 10;
      }
      play_ttf_store_face(t, t.hdc);
      t.ready = true;
      std::printf("play_ttf: Hangul face '%s' line_h=%d px=%d\n", t.face_utf8, t.line_h, px);
      return true;
    }
    SelectObject(t.hdc, t.old_font);
    DeleteObject(t.font);
    t.font = nullptr;
    t.old_font = nullptr;
  }
  DeleteDC(t.hdc);
  t.hdc = nullptr;
  std::printf("play_ttf: no Hangul TTF (tried Nanum/Noto/Malgun in Windows\\Fonts)\n");
  return false;
}

inline bool play_ttf_init() {
  return play_ttf_init_px(play_ttf(), -14);
}

inline bool play_ttf_sm_init() {
  return play_ttf_init_px(play_ttf_sm(), -10);
}

inline const PlayTtfGlyph* play_ttf_glyph_in(PlayTtf& t, uint32_t cp) {
  if (!t.ready) {
    return nullptr;
  }
  for (const PlayTtfGlyph& g : t.cache) {
    if (g.cp == cp) {
      return &g;
    }
  }
  GLYPHMETRICS gm {};
  MAT2 mat = {};
  mat.eM11.value = 1;
  mat.eM22.value = 1;
  DWORD sz = GetGlyphOutlineW(t.hdc, (UINT)cp, GGO_GRAY8_BITMAP, &gm, 0, nullptr, &mat);
  PlayTtfGlyph g;
  g.cp = cp;
  g.advance = (int)gm.gmCellIncX;
  if (g.advance < 1) {
    g.advance = (cp >= 0xac00) ? 12 : 7;
  }
  if (sz == GDI_ERROR) {
    sz = 0;
  }
  if (sz > 0) {
    std::vector<uint8_t> raw(sz);
    GetGlyphOutlineW(t.hdc, (UINT)cp, GGO_GRAY8_BITMAP, &gm, sz, raw.data(), &mat);
    g.w = (int)gm.gmBlackBoxX;
    g.h = (int)gm.gmBlackBoxY;
    g.xoff = (int)gm.gmptGlyphOrigin.x;
    g.yoff = t.ascent - (int)gm.gmptGlyphOrigin.y;
    const int stride = ((g.w + 3) / 4) * 4;
    g.cover.resize((size_t)g.w * (size_t)g.h);
    for (int row = 0; row < g.h; ++row) {
      for (int col = 0; col < g.w; ++col) {
        g.cover[(size_t)row * (size_t)g.w + (size_t)col] = raw[(size_t)row * (size_t)stride + (size_t)col];
      }
    }
  }
  t.cache.push_back(std::move(g));
  return &t.cache.back();
}

inline const PlayTtfGlyph* play_ttf_glyph(uint32_t cp) {
  if (!play_ttf().ready && !play_ttf_init()) {
    return nullptr;
  }
  return play_ttf_glyph_in(play_ttf(), cp);
}

inline int play_ttf_advance_in(PlayTtf& t, uint32_t cp) {
  const PlayTtfGlyph* g = play_ttf_glyph_in(t, cp);
  return g ? g->advance : 0;
}

inline int play_ttf_advance(uint32_t cp) {
  const PlayTtfGlyph* g = play_ttf_glyph(cp);
  return g ? g->advance : 0;
}

inline int play_ttf_blit(uint8_t* data, size_t pitch, int screen_w, int screen_h, int x, int y, uint32_t cp,
                         uint8_t color) {
  const PlayTtfGlyph* g = play_ttf_glyph(cp);
  if (!g) {
    return 0;
  }
  if (data) {
    for (int row = 0; row < g->h; ++row) {
      for (int col = 0; col < g->w; ++col) {
        if (g->cover[(size_t)row * (size_t)g->w + (size_t)col] < 20) {
          continue;
        }
        const int px = x + g->xoff + col;
        const int py = y + g->yoff + row;
        if (px < 0 || py < 0 || px >= screen_w || py >= screen_h) {
          continue;
        }
        data[(size_t)py * pitch + (size_t)px] = color;
      }
    }
  }
  return g->advance;
}

inline int play_ttf_draw(uint8_t* data, size_t pitch, int screen_w, int screen_h, int x, int y, const char* s,
                         uint8_t color) {
  if (!s) {
    return 0;
  }
  if (!play_ttf().ready && !play_ttf_init()) {
    return 0;
  }
  int cx = x;
  int cy = y;
  while (*s) {
    if (*s == '\n') {
      cy += play_ttf().line_h;
      cx = x;
      ++s;
      continue;
    }
    uint32_t cp = 0;
    const int n = play_utf8_next(s, &cp);
    if (n <= 0) {
      break;
    }
    s += n;
    cx += play_ttf_blit(data, pitch, screen_w, screen_h, cx, cy, cp, color);
  }
  return cx - x;
}

// Word-wrap into a box. Returns pixel height used.
inline int play_ttf_draw_wrap(uint8_t* data, size_t pitch, int screen_w, int screen_h, int x, int y, int max_w,
                              int max_h, const char* s, uint8_t color) {
  if (!s || max_w < 4 || max_h < 8) {
    return 0;
  }
  if (!play_ttf().ready && !play_ttf_init()) {
    return 0;
  }
  const int lh = play_ttf().line_h;
  int cx = x;
  int cy = y;
  const char* p = s;
  auto newline = [&]() {
    cy += lh;
    cx = x;
  };
  while (*p && cy + 4 < y + max_h) {
    if (*p == '\n') {
      newline();
      ++p;
      continue;
    }
    if (*p == ' ') {
      uint32_t cp = 0;
      const int n = play_utf8_next(p, &cp);
      const int adv = play_ttf_advance(cp);
      if (cx == x) {
        p += n;
        continue;
      }
      if (cx + adv > x + max_w) {
        newline();
        p += n;
        continue;
      }
      cx += play_ttf_blit(data, pitch, screen_w, screen_h, cx, cy, cp, color);
      p += n;
      continue;
    }
    const char* w0 = p;
    int ww = 0;
    while (*p && *p != ' ' && *p != '\n') {
      uint32_t cp = 0;
      const int n = play_utf8_next(p, &cp);
      ww += play_ttf_advance(cp);
      p += n;
    }
    if (cx > x && cx + ww > x + max_w) {
      newline();
      if (cy + 4 >= y + max_h) {
        break;
      }
    }
    const char* q = w0;
    while (q < p && cy + 4 < y + max_h) {
      uint32_t cp = 0;
      const int n = play_utf8_next(q, &cp);
      const int adv = play_ttf_advance(cp);
      if (cx > x && cx + adv > x + max_w) {
        newline();
        if (cy + 4 >= y + max_h) {
          break;
        }
      }
      cx += play_ttf_blit(data, pitch, screen_w, screen_h, cx, cy, cp, color);
      q += n;
    }
  }
  return (cy + lh) - y;
}

inline int play_ttf_blit_in(PlayTtf& t, uint8_t* data, size_t pitch, int screen_w, int screen_h, int x, int y,
                            uint32_t cp, uint8_t color) {
  const PlayTtfGlyph* g = play_ttf_glyph_in(t, cp);
  if (!g) {
    return 0;
  }
  if (data) {
    for (int row = 0; row < g->h; ++row) {
      for (int col = 0; col < g->w; ++col) {
        if (g->cover[(size_t)row * (size_t)g->w + (size_t)col] < 20) {
          continue;
        }
        const int px = x + g->xoff + col;
        const int py = y + g->yoff + row;
        if (px < 0 || py < 0 || px >= screen_w || py >= screen_h) {
          continue;
        }
        data[(size_t)py * pitch + (size_t)px] = color;
      }
    }
  }
  return g->advance;
}

inline int play_ttf_card_draw(uint8_t* data, size_t pitch, int screen_w, int screen_h, int x, int y, const char* s,
                              uint8_t color) {
  if (!s || !play_ttf_sm_init()) {
    return play_ttf_draw(data, pitch, screen_w, screen_h, x, y, s, color);
  }
  PlayTtf& t = play_ttf_sm();
  int cx = x;
  int cy = y;
  while (*s) {
    if (*s == '\n') {
      cy += t.line_h;
      cx = x;
      ++s;
      continue;
    }
    uint32_t cp = 0;
    const int n = play_utf8_next(s, &cp);
    if (n <= 0) {
      break;
    }
    s += n;
    cx += play_ttf_blit_in(t, data, pitch, screen_w, screen_h, cx, cy, cp, color);
  }
  return cx - x;
}

inline int play_ttf_card_draw_wrap(uint8_t* data, size_t pitch, int screen_w, int screen_h, int x, int y, int max_w,
                                   int max_h, const char* s, uint8_t color) {
  if (!play_ttf_sm_init()) {
    return play_ttf_draw_wrap(data, pitch, screen_w, screen_h, x, y, max_w, max_h, s, color);
  }
  PlayTtf& t = play_ttf_sm();
  if (!s || max_w < 4 || max_h < 8) {
    return 0;
  }
  const int lh = t.line_h;
  int cx = x;
  int cy = y;
  const char* p = s;
  auto newline = [&]() {
    cy += lh;
    cx = x;
  };
  while (*p && cy + 4 < y + max_h) {
    if (*p == '\n') {
      newline();
      ++p;
      continue;
    }
    uint32_t cp = 0;
    const int n = play_utf8_next(p, &cp);
    if (n <= 0) {
      break;
    }
    const int adv = play_ttf_advance_in(t, cp);
    if (cx > x && cx + adv > x + max_w) {
      newline();
      if (cy + 4 >= y + max_h) {
        break;
      }
    }
    cx += play_ttf_blit_in(t, data, pitch, screen_w, screen_h, cx, cy, cp, color);
    p += n;
  }
  return (cy + lh) - y;
}

inline int play_ttf_card_line_h() {
  if (play_ttf_sm().ready || play_ttf_sm_init()) {
    return play_ttf_sm().line_h;
  }
  return 9;
}
#else
inline bool play_ttf_init() {
  return false;
}
inline bool play_ttf_sm_init() {
  return false;
}
inline int play_ttf_draw(uint8_t*, size_t, int, int, int, int, const char*, uint8_t) {
  return 0;
}
inline int play_ttf_card_draw(uint8_t*, size_t, int, int, int, int, const char*, uint8_t) {
  return 0;
}
inline int play_ttf_card_draw_wrap(uint8_t*, size_t, int, int, int, int, int, int, const char*, uint8_t) {
  return 0;
}
inline int play_ttf_card_line_h() {
  return 9;
}
#endif

inline int play_ttf_line_h() {
  if (play_ttf().ready || play_ttf_init()) {
    return play_ttf().line_h;
  }
  return 9;
}
