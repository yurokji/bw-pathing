#include "play_ttf.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static int g_ttf_fails = 0;

static void ttf_fail(const char* what) {
  std::printf("FAIL: %s\n", what);
  ++g_ttf_fails;
}

static bool write_bmp24(const char* path, const uint8_t* idx, int w, int h, size_t pitch) {
  const int row_bytes = w * 3;
  const int pad = (4 - (row_bytes % 4)) % 4;
  const int img_size = (row_bytes + pad) * h;
  const int file_size = 54 + img_size;
  std::vector<uint8_t> out((size_t)file_size, 0);
  out[0] = 'B';
  out[1] = 'M';
  out[2] = (uint8_t)(file_size);
  out[3] = (uint8_t)(file_size >> 8);
  out[4] = (uint8_t)(file_size >> 16);
  out[5] = (uint8_t)(file_size >> 24);
  out[10] = 54;
  out[14] = 40;
  out[18] = (uint8_t)w;
  out[19] = (uint8_t)(w >> 8);
  out[20] = (uint8_t)(w >> 16);
  out[21] = (uint8_t)(w >> 24);
  out[22] = (uint8_t)h;
  out[23] = (uint8_t)(h >> 8);
  out[24] = (uint8_t)(h >> 16);
  out[25] = (uint8_t)(h >> 24);
  out[26] = 1;
  out[28] = 24;
  size_t o = 54;
  for (int y = h - 1; y >= 0; --y) {
    for (int x = 0; x < w; ++x) {
      const uint8_t c = idx[(size_t)y * pitch + (size_t)x];
      uint8_t b = 12, g = 12, r = 12;
      if (c == 255) {
        b = g = r = 240;
      } else if (c == PLAY_PATH_COLOR_FOLLOW) {
        b = 40;
        g = 200;
        r = 40;
      } else if (c == PLAY_PATH_COLOR_WAIT) {
        b = 200;
        g = 80;
        r = 180;
      } else if (c == PLAY_PATH_COLOR_SLIDE) {
        b = 200;
        g = 180;
        r = 40;
      } else if (c == PLAY_PATH_COLOR_REPATH) {
        b = 40;
        g = 140;
        r = 220;
      } else if (c == PLAY_PATH_COLOR_STOP) {
        b = 40;
        g = 40;
        r = 220;
      } else if (c == PLAY_PATH_COLOR_FIXCOLLISION) {
        b = 40;
        g = 220;
        r = 220;
      } else if (c) {
        b = g = r = 200;
      }
      out[o++] = b;
      out[o++] = g;
      out[o++] = r;
    }
    o += (size_t)pad;
  }
  FILE* f = std::fopen(path, "wb");
  if (!f) {
    return false;
  }
  const size_t n = std::fwrite(out.data(), 1, out.size(), f);
  std::fclose(f);
  return n == out.size();
}

int run_play_ttf_tests() {
  g_ttf_fails = 0;
#ifdef _WIN32
  if (!play_ttf_init() || !play_ttf_ready()) {
    ttf_fail("play_ttf_init should pick Nanum/Noto/Malgun from Windows Fonts");
    return g_ttf_fails;
  }
  std::printf("play_ttf face: %s line_h=%d\n", play_ttf_face(), play_ttf_line_h());

  const int w = 520;
  const int h = 220;
  std::vector<uint8_t> buf((size_t)w * (size_t)h, 0);
  const size_t pitch = (size_t)w;
  const int lh = play_ttf_line_h();
  int y = 8;
  play_ttf_draw(buf.data(), pitch, w, h, 8, y, "Unit 20/20 UM_FollowPath", 255);
  y += lh + 4;
  static const PlayPathCaption ids[] = {
      PlayPathCaption_Follow, PlayPathCaption_WaitBlocked, PlayPathCaption_Slide,
      PlayPathCaption_Repath, PlayPathCaption_Stop,      PlayPathCaption_FixCollision,
      PlayPathCaption_FixTerrain, PlayPathCaption_FollowWait, PlayPathCaption_AgeDiscard};
  for (int i = 0; i < 9; ++i) {
    char line[96];
    std::snprintf(line, sizeof(line), "%s  %s", play_path_symbol(ids[i]), play_path_caption_ko(ids[i]));
    play_ttf_draw(buf.data(), pitch, w, h, 8, y, line, play_path_color(ids[i]));
    y += lh;
  }

  int ink = 0;
  for (uint8_t c : buf) {
    if (c) {
      ++ink;
    }
  }
  if (ink < 400) {
    ttf_fail("Hangul TTF raster should have ink pixels");
  }

  // 옆걸음 must not be a single 8x8 blob — TTF Hangul is wider than 8px.
  {
    uint32_t cp = 0;
    play_utf8_next("옆", &cp);
    const PlayTtfGlyph* g = play_ttf_glyph(cp);
    if (!g || g->w < 8 || g->h < 8 || g->cover.empty()) {
      ttf_fail("glyph 옆 should be a real Hangul outline");
    }
  }

  {
    std::vector<uint8_t> box((size_t)120 * (size_t)80, 0);
    const int hgt = play_ttf_draw_wrap(box.data(), 120, 120, 80, 2, 2, 70, 70, "Cybernetics Core", 255);
    if (hgt < play_ttf_line_h() * 2) {
      ttf_fail("wrap should break a long command-card name onto two lines");
    }
  }

  const char* bmp = "C:\\Users\\yurok\\dev\\bw-pathing\\overlay\\build\\hangul-ttf.bmp";
  if (!write_bmp24(bmp, buf.data(), w, h, pitch)) {
    ttf_fail("write hangul-ttf.bmp");
  } else {
    std::printf("wrote %s ink=%d\n", bmp, ink);
  }
#else
  std::printf("play_ttf: skipped (not Windows)\n");
#endif
  return g_ttf_fails;
}
