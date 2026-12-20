#pragma once

// Standable-cell floor. The map is built once from cells the unit may stand
// on. nm_query is one unit's shortest line. nm_corridor is the group route:
// the middle of the free width, so a squad does not share the wall edge.

#include <algorithm>
#include <cstdint>
#include <vector>

enum { NmMaxPath = 24 };

struct NavMesh {
  int cell = 8;
  int w = 0;
  int h = 0;
  std::vector<uint8_t> stand;
  int built = 0;
};

// The floor the query actually walks on. The game draws this, not the
// original region centers.
struct NmDebugView {
  const uint8_t* stand = nullptr;
  int w = 0;
  int h = 0;
  int cell = 8;
  int ready = 0;
};

inline NmDebugView& nm_debug_view() {
  static NmDebugView v;
  return v;
}

inline void nm_debug_publish(const NavMesh* m) {
  NmDebugView& v = nm_debug_view();
  if (!m || !m->built || m->stand.empty()) {
    v.ready = 0;
    v.stand = nullptr;
    return;
  }
  v.stand = m->stand.data();
  v.w = m->w;
  v.h = m->h;
  v.cell = m->cell > 0 ? m->cell : 8;
  v.ready = 1;
}

struct NmFit {
  int (*fn)(int x, int y, void* ctx);
  void* ctx;
};

struct NmPt {
  int x, y;
};

// One cross-section of a corridor. x,y is the middle of the free width.
// half is how far a unit may stand off that middle, in pixels.
struct NmSpan {
  int x, y, half;
  int px, py;
};

inline int nm_build(NavMesh* m, const uint8_t* walk, int w, int h, int cell) {
  if (!m) return 0;
  m->built = 0;
  m->stand.clear();
  m->w = 0;
  m->h = 0;
  m->cell = cell > 0 ? cell : 8;
  if (!walk || w <= 0 || h <= 0) return 0;
  m->w = w;
  m->h = h;
  m->stand.assign(walk, walk + (size_t)w * (size_t)h);
  for (uint8_t v : m->stand) {
    if (v) {
      m->built = 1;
      return 1;
    }
  }
  return 0;
}

inline int nm_stand_at(const NavMesh* m, int tx, int ty) {
  if (!m || !m->built || tx < 0 || ty < 0 || tx >= m->w || ty >= m->h) return 0;
  return m->stand[(size_t)ty * (size_t)m->w + (size_t)tx] ? 1 : 0;
}

// A pixel on the edge of a standable cell still belongs to that cell.
inline int nm_locate(const NavMesh* m, int x, int y, int* tx, int* ty) {
  if (!m || m->cell <= 0 || x < 0 || y < 0 || !tx || !ty) return 0;
  const int cx = x / m->cell;
  const int cy = y / m->cell;
  if (nm_stand_at(m, cx, cy)) {
    *tx = cx;
    *ty = cy;
    return 1;
  }
  if (x % m->cell == 0 && nm_stand_at(m, cx - 1, cy)) {
    *tx = cx - 1;
    *ty = cy;
    return 1;
  }
  if (y % m->cell == 0 && nm_stand_at(m, cx, cy - 1)) {
    *tx = cx;
    *ty = cy - 1;
    return 1;
  }
  if (x % m->cell == 0 && y % m->cell == 0 && nm_stand_at(m, cx - 1, cy - 1)) {
    *tx = cx - 1;
    *ty = cy - 1;
    return 1;
  }
  return 0;
}

inline int nm_nearest(const NavMesh* m, int x, int y, int radius, int* tx, int* ty) {
  int sx = 0;
  int sy = 0;
  if (nm_locate(m, x, y, &sx, &sy)) {
    *tx = sx;
    *ty = sy;
    return 1;
  }
  if (!m || radius < 0) return 0;
  const int cx = x >= 0 ? x / m->cell : 0;
  const int cy = y >= 0 ? y / m->cell : 0;
  int best = radius * radius + 1;
  int found = 0;
  for (int dy = -radius; dy <= radius; ++dy) {
    for (int dx = -radius; dx <= radius; ++dx) {
      const int px = cx + dx;
      const int py = cy + dy;
      if (!nm_stand_at(m, px, py)) continue;
      const int qx = px * m->cell + m->cell / 2;
      const int qy = py * m->cell + m->cell / 2;
      const int ddx = qx - x;
      const int ddy = qy - y;
      const int d = ddx * ddx + ddy * ddy;
      if (d < best) {
        best = d;
        *tx = px;
        *ty = py;
        found = 1;
      }
    }
  }
  return found;
}

inline int nm_fit_seg(const NmFit* fit, int x0, int y0, int x1, int y1) {
  if (!fit || !fit->fn) return 1;
  const int steps = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
  const int n = steps < 1 ? 1 : steps;
  for (int s = 0; s <= n; ++s) {
    const int x = x0 + (x1 - x0) * s / n;
    const int y = y0 + (y1 - y0) * s / n;
    if (!fit->fn(x, y, fit->ctx)) return 0;
  }
  return 1;
}

// Every cell the straight line touches has to be standable. A diagonal step
// also has to clear both side cells, so the line cannot clip a blocked corner.
inline int nm_los(const NavMesh* m, int x0, int y0, int x1, int y1) {
  if (!m || !m->built) return 0;
  const int steps = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
  if (steps > 100000) return 0;
  int px = x0;
  int py = y0;
  int tx = 0;
  int ty = 0;
  if (!nm_locate(m, px, py, &tx, &ty)) return 0;
  for (int s = 1; s <= steps; ++s) {
    const int x = x0 + (x1 - x0) * s / steps;
    const int y = y0 + (y1 - y0) * s / steps;
    if (x != px && y != py) {
      if (!nm_locate(m, x, py, &tx, &ty) || !nm_locate(m, px, y, &tx, &ty)) return 0;
    }
    if (!nm_locate(m, x, y, &tx, &ty)) return 0;
    px = x;
    py = y;
  }
  return 1;
}

inline int nm_grid_path(const NavMesh* m, int sx, int sy, int gx, int gy, std::vector<NmPt>& pts) {
  pts.clear();
  if (!m || !m->built) return 0;
  int scx = 0, scy = 0, gcx = 0, gcy = 0;
  if (!nm_nearest(m, sx, sy, 8, &scx, &scy)) return 0;
  const int goal_on = nm_locate(m, gx, gy, &gcx, &gcy);
  if (!goal_on && !nm_nearest(m, gx, gy, 10, &gcx, &gcy)) return 0;
  const int end_x = goal_on ? gx : gcx * m->cell + m->cell / 2;
  const int end_y = goal_on ? gy : gcy * m->cell + m->cell / 2;

  pts.push_back(NmPt{sx, sy});
  if (scx != gcx || scy != gcy) {
    const int ncell = m->w * m->h;
    // One scratch grid for every search. A generation stamp marks the cells
    // this search wrote, so a new search does not wipe the whole map.
    struct NmAstarBuf {
      std::vector<int> g;
      std::vector<int> parent;
      std::vector<unsigned> seen;
      unsigned gen = 1;
      int n = 0;
    };
    static NmAstarBuf buf;
    if (buf.n != ncell) {
      buf.g.assign((size_t)ncell, 0);
      buf.parent.assign((size_t)ncell, -1);
      buf.seen.assign((size_t)ncell, 0);
      buf.n = ncell;
      buf.gen = 1;
    }
    if (++buf.gen == 0) {
      std::fill(buf.seen.begin(), buf.seen.end(), 0);
      buf.gen = 1;
    }
    const unsigned gen = buf.gen;
    auto g_at = [&](int i) -> int {
      return buf.seen[(size_t)i] == gen ? buf.g[(size_t)i] : (1 << 29);
    };
    auto set_g = [&](int i, int g, int p) {
      buf.seen[(size_t)i] = gen;
      buf.g[(size_t)i] = g;
      buf.parent[(size_t)i] = p;
    };
    struct Open {
      int f;
      int g;
      int cell;
    };
    std::vector<Open> heap;
    auto up = [&](int i) {
      while (i > 0) {
        const int p = (i - 1) / 2;
        if (heap[(size_t)p].f <= heap[(size_t)i].f) break;
        std::swap(heap[(size_t)p], heap[(size_t)i]);
        i = p;
      }
    };
    auto down = [&](int i) {
      for (;;) {
        int b = i;
        const int l = i * 2 + 1;
        const int r = l + 1;
        if (l < (int)heap.size() && heap[(size_t)l].f < heap[(size_t)b].f) b = l;
        if (r < (int)heap.size() && heap[(size_t)r].f < heap[(size_t)b].f) b = r;
        if (b == i) break;
        std::swap(heap[(size_t)b], heap[(size_t)i]);
        i = b;
      }
    };
    const int start_i = scy * m->w + scx;
    const int goal_i = gcy * m->w + gcx;
    set_g(start_i, 0, start_i);
    const int h0dx = std::abs(gcx - scx);
    const int h0dy = std::abs(gcy - scy);
    const int h0 = h0dx > h0dy ? 14 * h0dy + 10 * (h0dx - h0dy) : 14 * h0dx + 10 * (h0dy - h0dx);
    heap.push_back(Open{h0, 0, start_i});
    static const int kdx[8] = {1, -1, 0, 0, 1, 1, -1, -1};
    static const int kdy[8] = {0, 0, 1, -1, 1, -1, 1, -1};
    int found = 0;
    while (!heap.empty()) {
      const Open cur = heap[0];
      heap[0] = heap.back();
      heap.pop_back();
      if (!heap.empty()) down(0);
      if (cur.g != g_at(cur.cell)) continue;
      if (cur.cell == goal_i) {
        found = 1;
        break;
      }
      const int cx = cur.cell % m->w;
      const int cy = cur.cell / m->w;
      for (int k = 0; k < 8; ++k) {
        const int nx = cx + kdx[k];
        const int ny = cy + kdy[k];
        if (!nm_stand_at(m, nx, ny)) continue;
        if (k >= 4) {
          if (!nm_stand_at(m, cx + kdx[k], cy) || !nm_stand_at(m, cx, cy + kdy[k])) continue;
        }
        const int ni = ny * m->w + nx;
        const int step = k >= 4 ? 14 : 10;
        const int ng = cur.g + step;
        if (ng >= g_at(ni)) continue;
        set_g(ni, ng, cur.cell);
        const int hdx = std::abs(gcx - nx);
        const int hdy = std::abs(gcy - ny);
        const int h = hdx > hdy ? 14 * hdy + 10 * (hdx - hdy) : 14 * hdx + 10 * (hdy - hdx);
        heap.push_back(Open{ng + h, ng, ni});
        up((int)heap.size() - 1);
      }
    }
    if (!found) return 0;
    std::vector<int> chain;
    for (int p = goal_i; p >= 0; p = buf.parent[(size_t)p]) {
      chain.push_back(p);
      if (p == start_i) break;
      if ((int)chain.size() > ncell) return 0;
    }
    if (chain.empty() || chain.back() != start_i) return 0;
    std::reverse(chain.begin(), chain.end());
    for (size_t i = 1; i < chain.size(); ++i) {
      const int c = chain[i];
      const int tx = c % m->w;
      const int ty = c / m->w;
      NmPt q;
      q.x = tx * m->cell + m->cell / 2;
      q.y = ty * m->cell + m->cell / 2;
      pts.push_back(q);
    }
  }
  if (pts.size() == 1) pts.push_back(NmPt{end_x, end_y});
  else {
    pts.back().x = end_x;
    pts.back().y = end_y;
  }

  return pts.size() >= 2 ? 1 : 0;
}

inline int nm_query(const NavMesh* m, int sx, int sy, int gx, int gy, int* xs, int* ys, int cap, const NmFit* fit = nullptr) {
  if (!xs || !ys || cap < 1) return 0;
  std::vector<NmPt> pts;
  if (!nm_grid_path(m, sx, sy, gx, gy, pts)) return 0;
  // One agent: pull the grid path tight against corners.
  std::vector<NmPt> kept;
  int anchor = 0;
  const int last = (int)pts.size() - 1;
  while (anchor < last) {
    int next = anchor + 1;
    for (int j = last; j > anchor; --j) {
      if (!nm_los(m, pts[(size_t)anchor].x, pts[(size_t)anchor].y, pts[(size_t)j].x, pts[(size_t)j].y)) continue;
      if (!nm_fit_seg(fit, pts[(size_t)anchor].x, pts[(size_t)anchor].y, pts[(size_t)j].x, pts[(size_t)j].y)) continue;
      next = j;
      break;
    }
    kept.push_back(pts[(size_t)next]);
    if (next == anchor) return 0;
    anchor = next;
  }
  int n = 0;
  for (size_t i = 0; i < kept.size() && n < cap; ++i) {
    if (n > 0 && xs[n - 1] == kept[i].x && ys[n - 1] == kept[i].y) continue;
    if (kept[i].x == sx && kept[i].y == sy) continue;
    xs[n] = kept[i].x;
    ys[n] = kept[i].y;
    ++n;
  }
  return n;
}

inline int nm_gcd_abs(int a, int b) {
  if (a < 0) a = -a;
  if (b < 0) b = -b;
  while (b) {
    const int t = a % b;
    a = b;
    b = t;
  }
  return a > 0 ? a : 1;
}

inline void nm_span_at(const NavMesh* m, int cx, int cy, int dirx, int diry, NmSpan* s) {
  int px = -diry;
  int py = dirx;
  const int g = nm_gcd_abs(px, py);
  px /= g;
  py /= g;
  if (px == 0 && py == 0) {
    px = 0;
    py = 1;
  }
  int left = 0;
  int right = 0;
  while (left < 16 && nm_stand_at(m, cx - (left + 1) * px, cy - (left + 1) * py)) ++left;
  while (right < 16 && nm_stand_at(m, cx + (right + 1) * px, cy + (right + 1) * py)) ++right;
  const int shift = (right - left) / 2;
  int mx = cx + shift * px;
  int my = cy + shift * py;
  int room_l = left + shift;
  int room_r = right - shift;
  if (!nm_stand_at(m, mx, my)) {
    mx = cx;
    my = cy;
    room_l = left;
    room_r = right;
  }
  const int room = room_l < room_r ? room_l : room_r;
  s->x = mx * m->cell + m->cell / 2;
  s->y = my * m->cell + m->cell / 2;
  s->half = room * m->cell;
  s->px = px;
  s->py = py;
}

// Group route: the middle of the free width, not the corner a single
// shortest path would scrape.
inline int nm_corridor(const NavMesh* m, int sx, int sy, int gx, int gy, std::vector<NmSpan>& out) {
  out.clear();
  std::vector<NmPt> raw;
  if (!nm_grid_path(m, sx, sy, gx, gy, raw) || raw.size() < 2) return 0;
  const int cell = m->cell > 0 ? m->cell : 8;
  const int stride = 4;
  for (size_t i = 1; i < raw.size(); i += (size_t)stride) {
    const size_t nxt = i + 1 < raw.size() ? i + 1 : i;
    const size_t prv = i > 0 ? i - 1 : i;
    int cdirx = (raw[nxt].x - raw[prv].x) / cell;
    int cdiry = (raw[nxt].y - raw[prv].y) / cell;
    if (cdirx == 0 && cdiry == 0) {
      cdirx = 1;
      cdiry = 0;
    }
    const int cx = raw[i].x / cell;
    const int cy = raw[i].y / cell;
    NmSpan s;
    nm_span_at(m, cx, cy, cdirx, cdiry, &s);
    if (!out.empty() && out.back().x == s.x && out.back().y == s.y) continue;
    out.push_back(s);
  }
  const size_t last = raw.size() - 1;
  const int cx = raw[last].x / cell;
  const int cy = raw[last].y / cell;
  int cdirx = 1;
  int cdiry = 0;
  if (last > 0) {
    cdirx = (raw[last].x - raw[last - 1].x) / cell;
    cdiry = (raw[last].y - raw[last - 1].y) / cell;
    if (cdirx == 0 && cdiry == 0) {
      cdirx = 1;
      cdiry = 0;
    }
  }
  NmSpan end;
  nm_span_at(m, cx, cy, cdirx, cdiry, &end);
  end.x = raw[last].x;
  end.y = raw[last].y;
  if (!out.empty() && out.back().x == end.x && out.back().y == end.y) out.back() = end;
  else out.push_back(end);
  return (int)out.size();
}
