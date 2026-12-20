#include "navmesh/navmesh.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <vector>

static int g_nm_fails = 0;

static void nm_fail(const char* what) {
  std::printf("FAIL: %s\n", what);
  ++g_nm_fails;
}

static int nm_cell_walk(const uint8_t* walk, int w, int h, int cell, int x, int y) {
  auto on = [&](int px, int py) {
    if (px < 0 || py < 0) {
      return 0;
    }
    const int tx = px / cell;
    const int ty = py / cell;
    if (tx < 0 || ty < 0 || tx >= w || ty >= h) {
      return 0;
    }
    return walk[(size_t)ty * (size_t)w + (size_t)tx] ? 1 : 0;
  };
  if (on(x, y)) {
    return 1;
  }
  if (x % cell == 0 && on(x - 1, y)) {
    return 1;
  }
  if (y % cell == 0 && on(x, y - 1)) {
    return 1;
  }
  if (x % cell == 0 && y % cell == 0 && on(x - 1, y - 1)) {
    return 1;
  }
  return 0;
}

struct NmFitMap {
  const uint8_t* walk;
  int w;
  int h;
  int cell;
};

static int nm_fit_cell(int x, int y, void* ctx) {
  auto* m = static_cast<NmFitMap*>(ctx);
  return nm_cell_walk(m->walk, m->w, m->h, m->cell, x, y);
}

static int nm_path_walkable(const uint8_t* walk, int w, int h, int cell, int sx, int sy, const int* xs, const int* ys, int n) {
  if (n <= 0) {
    return 0;
  }
  int px = sx;
  int py = sy;
  if (!nm_cell_walk(walk, w, h, cell, px, py)) {
    return 0;
  }
  for (int i = 0; i < n; ++i) {
    const int x1 = xs[i];
    const int y1 = ys[i];
    const int steps = std::max(std::abs(x1 - px), std::abs(y1 - py));
    const int nstep = steps < 1 ? 1 : steps;
    for (int s = 0; s <= nstep; ++s) {
      const int x = px + (x1 - px) * s / nstep;
      const int y = py + (y1 - py) * s / nstep;
      if (!nm_cell_walk(walk, w, h, cell, x, y)) {
        return 0;
      }
    }
    px = x1;
    py = y1;
  }
  return 1;
}

int run_navmesh_tests() {
  g_nm_fails = 0;
  const int cell = 8;

  {
    const int w = 20;
    const int h = 4;
    std::vector<uint8_t> walk((size_t)w * h, 1);
    NavMesh mesh;
    if (!nm_build(&mesh, walk.data(), w, h, cell)) {
      nm_fail("open room builds a mesh");
    } else {
      int xs[NmMaxPath];
      int ys[NmMaxPath];
      const int n = nm_query(&mesh, 12, 16, 140, 16, xs, ys, NmMaxPath);
      if (n < 1 || xs[n - 1] != 140 || ys[n - 1] != 16) {
        nm_fail("open room reaches the goal");
      }
      if (!nm_path_walkable(walk.data(), w, h, cell, 12, 16, xs, ys, n)) {
        nm_fail("open room path stays on walkable cells");
      }
      if (n != 1) {
        nm_fail("open room walks straight to the goal");
      }
    }
  }

  {
    const int w = 10;
    const int h = 4;
    std::vector<uint8_t> walk((size_t)w * h, 0);
    for (int y = 0; y < 2; ++y) {
      for (int x = 0; x < 3; ++x) {
        walk[(size_t)y * w + (size_t)x] = 1;
      }
    }
    for (int y = 2; y < 4; ++y) {
      for (int x = 0; x < 10; ++x) {
        walk[(size_t)y * w + (size_t)x] = 1;
      }
    }
    const int sx = 12;
    const int sy = 4;
    const int gx = 68;
    const int gy = 28;
    int straight_blocked = 0;
    const int steps = std::max(std::abs(gx - sx), std::abs(gy - sy));
    for (int s = 0; s <= steps; ++s) {
      const int x = sx + (gx - sx) * s / steps;
      const int y = sy + (gy - sy) * s / steps;
      if (!nm_cell_walk(walk.data(), w, h, cell, x, y)) {
        straight_blocked = 1;
        break;
      }
    }
    if (!straight_blocked) {
      nm_fail("L corridor straight line should hit the wall");
    }
    NavMesh mesh;
    if (!nm_build(&mesh, walk.data(), w, h, cell)) {
      nm_fail("L corridor builds a mesh");
    } else {
      int xs[NmMaxPath];
      int ys[NmMaxPath];
      const int n = nm_query(&mesh, sx, sy, gx, gy, xs, ys, NmMaxPath);
      if (n < 1 || xs[n - 1] != gx || ys[n - 1] != gy) {
        std::printf("FAIL: L corridor goal, n=%d\n", n);
        ++g_nm_fails;
      } else if (!nm_path_walkable(walk.data(), w, h, cell, sx, sy, xs, ys, n)) {
        std::printf("FAIL: L corridor path leaves walkable, n=%d first=%d,%d\n", n, xs[0], ys[0]);
        ++g_nm_fails;
      } else if (n < 2) {
        nm_fail("L corridor path must bend and still reach the goal");
      }
      int one_x[1];
      int one_y[1];
      const int one = nm_query(&mesh, sx, sy, gx, gy, one_x, one_y, 1);
      if (one == 1 && one_x[0] == gx && one_y[0] == gy) {
        nm_fail("a one-point buffer must not jump the goal across the wall");
      } else if (one > 0 && !nm_path_walkable(walk.data(), w, h, cell, sx, sy, one_x, one_y, one)) {
        nm_fail("a short path prefix leaves the walkable cells");
      }
      NmFitMap fmap{walk.data(), w, h, cell};
      NmFit fit;
      fit.fn = nm_fit_cell;
      fit.ctx = &fmap;
      int lx[NmMaxPath];
      int ly[NmMaxPath];
      const int ln = nm_query(&mesh, sx, sy, gx, gy, lx, ly, NmMaxPath, &fit);
      if (ln < 2 || lx[ln - 1] != gx || ly[ln - 1] != gy) {
        nm_fail("legal path ends at the goal, not at the first bend");
      } else if (!nm_path_walkable(walk.data(), w, h, cell, sx, sy, lx, ly, ln)) {
        nm_fail("legal path leaves walkable cells");
      }
    }
  }

  {
    const int w = 11;
    const int h = 5;
    std::vector<uint8_t> walk((size_t)w * h, 1);
    for (int y = 0; y < h; ++y) {
      if (y == 2) {
        continue;
      }
      walk[(size_t)y * w + 5] = 0;
    }
    NavMesh mesh;
    if (!nm_build(&mesh, walk.data(), w, h, cell)) {
      nm_fail("gap map builds a mesh");
    } else {
      int xs[NmMaxPath];
      int ys[NmMaxPath];
      const int n = nm_query(&mesh, 12, 16, 76, 16, xs, ys, NmMaxPath);
      if (n < 1 || xs[n - 1] != 76 || ys[n - 1] != 16) {
        nm_fail("gap map reaches the goal");
      } else if (!nm_path_walkable(walk.data(), w, h, cell, 12, 16, xs, ys, n)) {
        nm_fail("gap map path stays on walkable cells");
      }
    }
  }

  {
    const int w = 12;
    const int h = 6;
    std::vector<uint8_t> walk((size_t)w * h, 0);
    for (int y = 0; y < 2; ++y) {
      for (int x = 0; x < 5; ++x) walk[(size_t)y * w + (size_t)x] = 1;
    }
    for (int y = 2; y < 4; ++y) {
      for (int x = 4; x < 8; ++x) walk[(size_t)y * w + (size_t)x] = 1;
    }
    for (int y = 4; y < 6; ++y) {
      for (int x = 7; x < 12; ++x) walk[(size_t)y * w + (size_t)x] = 1;
    }
    const int sx = 8;
    const int sy = 8;
    const int gx = 10 * 8 + 4;
    const int gy = 5 * 8 + 4;
    int straight_blocked = 0;
    const int steps = std::max(std::abs(gx - sx), std::abs(gy - sy));
    for (int s = 0; s <= steps; ++s) {
      const int x = sx + (gx - sx) * s / steps;
      const int y = sy + (gy - sy) * s / steps;
      if (!nm_cell_walk(walk.data(), w, h, cell, x, y)) {
        straight_blocked = 1;
        break;
      }
    }
    if (!straight_blocked) {
      nm_fail("stair straight line should leave the ramp");
    }
    NavMesh mesh;
    if (!nm_build(&mesh, walk.data(), w, h, cell)) {
      nm_fail("stair builds a mesh");
    } else {
      NmFitMap fmap{walk.data(), w, h, cell};
      NmFit fit;
      fit.fn = nm_fit_cell;
      fit.ctx = &fmap;
      int xs[NmMaxPath];
      int ys[NmMaxPath];
      const int n = nm_query(&mesh, sx, sy, gx, gy, xs, ys, NmMaxPath, &fit);
      if (n < 2 || xs[n - 1] != gx || ys[n - 1] != gy) {
        std::printf("FAIL: stair reaches the goal, n=%d\n", n);
        ++g_nm_fails;
      } else if (!nm_path_walkable(walk.data(), w, h, cell, sx, sy, xs, ys, n)) {
        std::printf("FAIL: stair path leaves the ramp, n=%d first=%d,%d\n", n, xs[0], ys[0]);
        ++g_nm_fails;
      }
    }
  }

  {
    const int w = 5;
    const int h = 5;
    std::vector<uint8_t> walk((size_t)w * h, 1);
    walk[2 * w + 2] = 0;
    NavMesh mesh;
    if (!nm_build(&mesh, walk.data(), w, h, cell)) {
      nm_fail("corner map builds");
    } else {
      const int sx = 8;
      const int sy = 8;
      const int gx = 4 * 8 + 4;
      const int gy = 4 * 8 + 4;
      int xs[NmMaxPath];
      int ys[NmMaxPath];
      const int n = nm_query(&mesh, sx, sy, gx, gy, xs, ys, NmMaxPath);
      if (n < 1 || xs[n - 1] != gx || ys[n - 1] != gy) {
        nm_fail("corner map reaches the goal");
      } else if (!nm_path_walkable(walk.data(), w, h, cell, sx, sy, xs, ys, n)) {
        nm_fail("corner map cuts the blocked cell");
      }
    }
  }

  {
    const int w = 24;
    const int h = 12;
    std::vector<uint8_t> walk((size_t)w * h, 1);
    NavMesh mesh;
    if (!nm_build(&mesh, walk.data(), w, h, cell)) {
      nm_fail("wide room builds");
    } else {
      std::vector<NmSpan> spans;
      const int n = nm_corridor(&mesh, 1 * 8 + 4, 1 * 8 + 4, 22 * 8 + 4, 1 * 8 + 4, spans);
      if (n < 2) {
        nm_fail("wide room has a corridor");
      } else if (spans[(size_t)n / 2].y < 32) {
        std::printf("FAIL: wide room rides the wall y=%d\n", spans[(size_t)n / 2].y);
        ++g_nm_fails;
      }
    }
  }

  return g_nm_fails;
}
