#include "play_mirror.h"

#include <cstdio>
#include <cstring>

static int g_mirror_fails = 0;

static void mfail(const char* w) {
  std::printf("FAIL: %s\n", w);
  ++g_mirror_fails;
}

int run_play_mirror_tests() {
  g_mirror_fails = 0;
  PlayMirrorState s;
  std::memset(&s, 0, sizeof(s));
  PlayMirrorEvent e{};
  e.type = PlayMirrorEvMouseDown;
  e.button = 3;
  e.mouse_x = 100;
  e.mouse_y = 200;
  play_mirror_push(&s, e);
  if (s.ev_w != 1) mfail("push advances write");
  PlayMirrorEvent o{};
  uint32_t r = 0;
  if (!play_mirror_pop(&s, &r, &o)) mfail("pop after push");
  if (o.type != PlayMirrorEvMouseDown || o.button != 3 || o.mouse_x != 100) {
    mfail("pop payload");
  }
  if (play_mirror_pop(&s, &r, &o)) mfail("empty pop");

  for (int i = 0; i < 80; ++i) {
    e.mouse_x = (int16_t)i;
    play_mirror_push(&s, e);
  }
  int n = 0;
  PlayMirrorEvent last{};
  while (play_mirror_pop(&s, &r, &last)) ++n;
  if (n < 1 || n > PlayMirrorEvCap) mfail("wrap drop stays in cap");
  if (last.mouse_x != 79) mfail("latest event is last push");

  {
    const uint16_t all[] = {10, 20, 30, 40};
    const uint16_t sel[] = {40, 10};
    uint16_t ranks[4];
    int nr = play_mirror_ranks_from_ids(all, 4, sel, 2, ranks, 4);
    if (nr != 2 || ranks[0] != 3 || ranks[1] != 0) mfail("sel ids to ranks");
    uint16_t back[4];
    int nb = play_mirror_ids_from_ranks(all, 4, ranks, nr, back, 4);
    if (nb != 2 || back[0] != 40 || back[1] != 10) mfail("ranks to local ids");
    const uint16_t other[] = {11, 21, 31, 41};
    uint16_t mapped[4];
    int nm = play_mirror_ids_from_ranks(other, 4, ranks, nr, mapped, 4);
    if (nm != 2 || mapped[0] != 41 || mapped[1] != 11) mfail("ranks map onto other world's ids");
    const uint16_t mixed[] = {1, 2, 10, 20};  // nexus, probe, dragoon...
    const uint16_t probe_sel[] = {2};
    uint16_t pr[2];
    int np = play_mirror_ranks_from_ids(mixed, 4, probe_sel, 1, pr, 2);
    if (np != 1 || pr[0] != 1) mfail("probe rank among all player units");
    uint16_t other_mixed[] = {5, 6, 15, 25};
    uint16_t probe_b[2];
    if (play_mirror_ids_from_ranks(other_mixed, 4, pr, 1, probe_b, 2) != 1 || probe_b[0] != 6) {
      mfail("probe rank maps to the other window's probe");
    }
    const uint16_t with_min[] = {1, 2, 80, 81, 82};  // buildings + minerals
    const uint16_t min_sel[] = {81};
    uint16_t mr[2];
    if (play_mirror_ranks_from_ids(with_min, 5, min_sel, 1, mr, 2) != 1 || mr[0] != 3) {
      mfail("mineral rank among all map units");
    }
    const uint16_t other_min[] = {9, 10, 180, 181, 182};
    uint16_t min_b[2];
    if (play_mirror_ids_from_ranks(other_min, 5, mr, 1, min_b, 2) != 1 || min_b[0] != 181) {
      mfail("mineral rank maps to the other window's mineral");
    }
  }
  if (!play_mirror_is_toggle_scancode(64) || play_mirror_is_toggle_scancode(30)) {
    mfail("F7 is a toggle, not a command to replay");
  }
  return g_mirror_fails;
}
