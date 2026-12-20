#include "play_commands.h"

#include <cstdio>
#include <cstring>

// BWAPI/OpenBW UnitTypes::Enum values (see bwapi/include/BWAPI/UnitType.h).
// Terran_Barracks is 111, not 112 (112 is Academy).
static const int kMarine = 0;
static const int kProbe = 64;
static const int kDragoon = 66;
static const int kBarracks = 111;
static const int kHatchery = 131;
static const int kNexus = 154;
static const int kGateway = 160;

static int g_fails = 0;

static void expect_null(int unit, char key, const char* what) {
  const PlayButton* b = play_button_for_hotkey(unit, key);
  if (b != nullptr) {
    std::printf("FAIL: %s: unit %d key %c expected null, got kind=%d payload=%d\n",
                what, unit, key, static_cast<int>(b->kind), b->payload);
    ++g_fails;
  }
}

static const PlayButton* expect_kind(int unit, char key, PlayCmdKind kind, const char* what) {
  const PlayButton* b = play_button_for_hotkey(unit, key);
  if (b == nullptr) {
    std::printf("FAIL: %s: unit %d key %c expected kind %d, got null\n",
                what, unit, key, static_cast<int>(kind));
    ++g_fails;
    return nullptr;
  }
  if (b->kind != kind) {
    std::printf("FAIL: %s: unit %d key %c kind %d expected %d\n",
                what, unit, key, static_cast<int>(b->kind), static_cast<int>(kind));
    ++g_fails;
  }
  return b;
}

static void expect_train(int unit, char key, int trainedType, const char* what) {
  const PlayButton* b = expect_kind(unit, key, PlayCmdKind::Train, what);
  if (b != nullptr && b->payload != trainedType) {
    std::printf("FAIL: %s: unit %d key %c payload %d expected trained type %d\n",
                what, unit, key, b->payload, trainedType);
    ++g_fails;
  }
}

int run_play_input_tests();
int run_play_path_tests();
int run_play_ttf_tests();
int run_play_scenario_tests();
int run_follow_tests();
int run_follow_bind_tests();
int run_follow_original_tests();
int run_follow_reach_tests();
int run_navmesh_tests();
int run_slot_assigner_tests();
int run_compare_planner_tests();
int run_play_mirror_tests();
int run_flow_tests();

int main() {
  expect_kind(kDragoon, 'A', PlayCmdKind::Attack, "Dragoon A");
  expect_kind(kDragoon, 'S', PlayCmdKind::Stop, "Dragoon S");
  expect_kind(kDragoon, 'M', PlayCmdKind::Move, "Dragoon M");
  expect_kind(kDragoon, 'P', PlayCmdKind::Patrol, "Dragoon P");
  expect_kind(kDragoon, 'H', PlayCmdKind::Hold, "Dragoon H");
  expect_kind(kDragoon, 'a', PlayCmdKind::Attack, "Dragoon a (case-insensitive)");
  expect_null(kDragoon, 'B', "Dragoon B");

  expect_kind(kProbe, 'G', PlayCmdKind::Gather, "Probe G");
  expect_kind(kProbe, 'B', PlayCmdKind::BuildBasic, "Probe B");
  expect_kind(kProbe, 'V', PlayCmdKind::BuildAdvanced, "Probe V");
  expect_kind(kProbe, 'P', PlayCmdKind::Patrol, "Probe P is Patrol not Pylon");
  {
    const PlayButton* e = play_button_for_hotkey(kProbe, 'E');
    if (e != nullptr && e->kind == PlayCmdKind::Train && e->payload == kProbe) {
      std::printf("FAIL: Probe E must not train Probe (that is Nexus E)\n");
      ++g_fails;
    }
  }

  expect_train(kNexus, 'E', kProbe, "Nexus E trains Probe");
  expect_train(kBarracks, 'M', kMarine, "Barracks M trains Marine");
  expect_train(kGateway, 'D', kDragoon, "Gateway D trains Dragoon");
  expect_null(112, 'M', "Academy (id 112) M is not Marine; Barracks is 111");
  expect_kind(kHatchery, 'S', PlayCmdKind::SelectLarva, "Hatchery S");

  {
    const PlayButton* n = play_build_button_for_hotkey(kProbe, 0, 'N');
    if (n == nullptr || n->payload != kNexus) {
      std::printf("FAIL: Probe basic build menu N should place Nexus\n");
      ++g_fails;
    }
  }

  if (!play_is_targeting(PlayCmdKind::Attack)) {
    std::printf("FAIL: play_is_targeting(Attack) should be true\n");
    ++g_fails;
  }
  if (play_is_targeting(PlayCmdKind::Stop)) {
    std::printf("FAIL: play_is_targeting(Stop) should be false\n");
    ++g_fails;
  }

  PlayButton buf[16];
  const int n = play_buttons_for(kDragoon, buf, 16);
  if (n < 5) {
    std::printf("FAIL: play_buttons_for(Dragoon) returned %d, expected >= 5\n", n);
    ++g_fails;
  }
  if (buf[0].label == nullptr || buf[0].label[0] == 0) {
    std::printf("FAIL: command card buttons need a name, not just a hotkey\n");
    ++g_fails;
  }

  {
    PlayButton bld[16];
    const int nb = play_build_buttons_for(kProbe, 0, bld, 16);
    if (nb < 6) {
      std::printf("FAIL: Probe basic build menu returned %d\n", nb);
      ++g_fails;
    } else if (bld[1].hotkey != 'P' || std::strcmp(bld[1].label, "Pylon") != 0) {
      std::printf("FAIL: Probe build slot 1 should be Pylon, got %c %s\n",
                  bld[1].hotkey, bld[1].label ? bld[1].label : "(null)");
      ++g_fails;
    }
    if (std::strcmp(play_unit_type_label(kDragoon), "드라군") != 0) {
      std::printf("FAIL: play_unit_type_label(Dragoon) should be 드라군\n");
      ++g_fails;
    }
  }

  g_fails += run_play_input_tests();
  g_fails += run_play_path_tests();
  g_fails += run_play_ttf_tests();
  g_fails += run_play_scenario_tests();
  g_fails += run_follow_tests();
  g_fails += run_follow_bind_tests();
  g_fails += run_follow_original_tests();
  g_fails += run_follow_reach_tests();
  g_fails += run_navmesh_tests();
  g_fails += run_slot_assigner_tests();
  g_fails += run_compare_planner_tests();
  g_fails += run_play_mirror_tests();
  g_fails += run_flow_tests();

  if (g_fails == 0) {
    std::printf("PathOverlayTests: all passed\n");
    return 0;
  }
  std::printf("PathOverlayTests: %d failure(s)\n", g_fails);
  return 1;
}
