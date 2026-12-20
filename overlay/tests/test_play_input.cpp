#include "play_input.h"

#include <cstdio>

static int g_play_fails = 0;

static void play_fail(const char* what) {
  std::printf("FAIL: %s\n", what);
  ++g_play_fails;
}

static void expect_eq(int got, int want, const char* what) {
  if (got != want) {
    std::printf("FAIL: %s: got %d want %d\n", what, got, want);
    ++g_play_fails;
  }
}

static void expect_u8(const uint8_t* p, int i, int want, const char* what) {
  if (p[i] != static_cast<uint8_t>(want)) {
    std::printf("FAIL: %s byte[%d]=%02x want %02x\n", what, i, p[i], want);
    ++g_play_fails;
  }
}

int run_play_input_tests() {
  g_play_fails = 0;

  if (!play_empty_ground_click_clears_selection()) {
    play_fail("empty ground left-click should clear selection so overlays hide");
  }

  {
    uint8_t buf[32];
    const uint16_t ids[] = {0x1234};
    const int n = play_pack_select(buf, 32, ids, 1);
    expect_eq(n, 4, "select size");
    expect_u8(buf, 0, 0x09, "select id");
    expect_u8(buf, 1, 1, "select count");
    expect_u8(buf, 2, 0x34, "select id lo");
    expect_u8(buf, 3, 0x12, "select id hi");
  }

  {
    uint8_t buf[32];
    const int n = play_pack_right_click(buf, 32, 100, -20, 0, PLAY_UNIT_NONE, false);
    expect_eq(n, 10, "right-click size");
    expect_u8(buf, 0, 0x14, "right-click id");
    expect_u8(buf, 1, 100, "x lo");
    expect_u8(buf, 2, 0, "x hi");
    expect_u8(buf, 3, 0xec, "y lo (-20)");
    expect_u8(buf, 4, 0xff, "y hi (-20)");
    expect_u8(buf, 5, 0, "target lo");
    expect_u8(buf, 6, 0, "target hi");
    expect_u8(buf, 7, 0xe4, "type lo (None=228)");
    expect_u8(buf, 8, 0, "type hi");
    expect_u8(buf, 9, 0, "not queued");
  }

  {
    uint8_t buf[32];
    const int n = play_pack_order(buf, 32, 10, 20, 0, PLAY_UNIT_NONE, PLAY_ORDER_ATTACK_MOVE, true);
    expect_eq(n, 11, "order size");
    expect_u8(buf, 0, 0x15, "order id");
    expect_u8(buf, 9, PLAY_ORDER_ATTACK_MOVE, "attack-move");
    expect_u8(buf, 10, 1, "queued");
  }

  {
    uint8_t buf[8];
    expect_eq(play_pack_stop(buf, 8, false), 2, "stop size");
    expect_u8(buf, 0, 0x1A, "stop id");
    expect_u8(buf, 1, 0, "stop not queued");
    expect_eq(play_pack_hold(buf, 8, true), 2, "hold size");
    expect_u8(buf, 0, 0x2B, "hold id");
    expect_u8(buf, 1, 1, "hold queued");
  }

  expect_eq(play_order_for_target(PlayCmdKind::Attack, false), PLAY_ORDER_ATTACK_MOVE,
            "A ground = AttackMove");
  expect_eq(play_order_for_target(PlayCmdKind::Attack, true), PLAY_ORDER_ATTACK1, "A unit = Attack1");
  expect_eq(play_order_for_target(PlayCmdKind::Move, false), PLAY_ORDER_MOVE, "M = Move");
  expect_eq(play_order_for_target(PlayCmdKind::Patrol, false), PLAY_ORDER_PATROL, "P = Patrol");

  {
    PlayInput in;
    in.set_selected_type(66);  // Dragoon
    uint8_t buf[32] = {};
    int n = 0;
    expect_eq(static_cast<int>(in.handle_key('A', false, buf, 32, &n)),
              static_cast<int>(PlayAction::EnterTarget), "Dragoon A enters Target");
    expect_eq(static_cast<int>(in.mode), static_cast<int>(PlayMode::Target), "mode Target");
    expect_eq(static_cast<int>(in.target_kind), static_cast<int>(PlayCmdKind::Attack), "kind Attack");

    expect_eq(static_cast<int>(in.handle_escape()), static_cast<int>(PlayAction::CancelMode),
              "Esc cancels Target");
    expect_eq(static_cast<int>(in.mode), static_cast<int>(PlayMode::Idle), "Esc -> Idle");

    expect_eq(static_cast<int>(in.handle_key('S', false, buf, 32, &n)),
              static_cast<int>(PlayAction::Enqueue), "Dragoon S Stop");
    expect_eq(n, 2, "Stop bytes");
    expect_u8(buf, 0, 0x1A, "S packet");
    expect_eq(static_cast<int>(in.mode), static_cast<int>(PlayMode::Idle), "Stop stays Idle");

    expect_eq(static_cast<int>(in.handle_key('H', true, buf, 32, &n)),
              static_cast<int>(PlayAction::Enqueue), "Dragoon H Hold queued");
    expect_u8(buf, 0, 0x2B, "H packet");
    expect_u8(buf, 1, 1, "H queued");

    expect_eq(static_cast<int>(in.handle_key('M', false, buf, 32, &n)),
              static_cast<int>(PlayAction::EnterTarget), "Dragoon M Target");
    expect_eq(static_cast<int>(in.target_kind), static_cast<int>(PlayCmdKind::Move), "kind Move");
    expect_eq(static_cast<int>(in.handle_target_click(50, 60, 0, false, buf, 32, &n)),
              static_cast<int>(PlayAction::Enqueue), "Move click");
    expect_u8(buf, 0, 0x15, "Move order packet");
    expect_u8(buf, 9, PLAY_ORDER_MOVE, "Move order id");
    expect_eq(static_cast<int>(in.mode), static_cast<int>(PlayMode::Idle), "click -> Idle");

    expect_eq(static_cast<int>(in.handle_key('P', false, buf, 32, &n)),
              static_cast<int>(PlayAction::EnterTarget), "Dragoon P Target");
    expect_eq(static_cast<int>(in.handle_target_click(1, 2, 0, false, buf, 32, &n)),
              static_cast<int>(PlayAction::Enqueue), "Patrol click");
    expect_u8(buf, 9, PLAY_ORDER_PATROL, "Patrol order id");

    in.handle_key('A', false, buf, 32, &n);
    expect_eq(static_cast<int>(in.handle_target_click(0, 0, 0x00ab, false, buf, 32, &n)),
              static_cast<int>(PlayAction::Enqueue), "Attack unit");
    expect_u8(buf, 9, PLAY_ORDER_ATTACK1, "Attack1 on unit");

    in.handle_key('A', false, buf, 32, &n);
    expect_eq(static_cast<int>(in.handle_right_click(9, 9, 0, false, buf, 32, &n)),
              static_cast<int>(PlayAction::CancelMode), "right-click cancels Target");
    expect_eq(static_cast<int>(in.mode), static_cast<int>(PlayMode::Idle), "cancel Idle");

    expect_eq(static_cast<int>(in.handle_right_click(320, 240, 0, false, buf, 32, &n)),
              static_cast<int>(PlayAction::Enqueue), "Idle right-click default");
    expect_u8(buf, 0, 0x14, "default 0x14");
  }

  {
    PlayInput in;
    uint8_t buf[8];
    int n = 0;
    expect_eq(static_cast<int>(in.handle_key('A', false, buf, 8, &n)),
              static_cast<int>(PlayAction::None), "no selection: A ignored");
  }

  {
    PlayInput in;
    in.set_selected_type(66);
    uint8_t buf[32] = {};
    int n = 0;
    // kBasicArmy: 0 Move, 1 Stop, 2 Attack
    expect_eq(static_cast<int>(in.handle_card_slot(2, false, buf, 32, &n)),
              static_cast<int>(PlayAction::EnterTarget), "card slot 2 Attack");
    expect_eq(static_cast<int>(in.handle_card_slot(1, false, buf, 32, &n)),
              static_cast<int>(PlayAction::Enqueue), "card slot 1 Stop");
    expect_u8(buf, 0, 0x1A, "card Stop");
  }

  {
    PlayInput in;
    expect_eq(in.speed_index, 6, "default fastest");
    in.handle_plus();
    expect_eq(in.speed_index, 6, "plus at max stays");
    in.handle_minus();
    expect_eq(in.speed_index, 5, "minus slows");
    in.speed_index = 0;
    in.handle_minus();
    expect_eq(in.speed_index, 0, "minus at 0 stays");
    in.handle_plus();
    expect_eq(in.speed_index, 1, "plus from 0");
  }

  {
    PlayInput in;
    expect_eq(in.step_mode ? 1 : 0, 0, "step off by default");
    expect_eq(static_cast<int>(in.handle_step_toggle()), static_cast<int>(PlayAction::StepToggle),
              "F8 toggles step");
    expect_eq(in.step_mode ? 1 : 0, 1, "step on");
    expect_eq(static_cast<int>(in.handle_step_next(1)), static_cast<int>(PlayAction::StepNext), "next");
    expect_eq(in.step_cmd, 1, "step_cmd +1");
    expect_eq(static_cast<int>(in.handle_step_prev(1)), static_cast<int>(PlayAction::StepPrev), "prev");
    expect_eq(in.step_cmd, 0, "next then prev nets 0");
    const PlayStepBar B = play_step_bar_layout(800);
    if (B.bar.y1 > 40) {
      play_fail("step bar should be at the top");
    }
    expect_eq(play_step_bar_hit(B, B.rew8.x0 + 1, B.rew8.y0 + 1), PLAY_STEP_HIT_REW8, "<< hit");
    expect_eq(play_step_bar_hit(B, B.ff1.x0 + 1, B.ff1.y0 + 1), PLAY_STEP_HIT_FF1, "> hit");
    expect_eq(play_step_bar_hit(B, B.live.x0 + 1, B.live.y0 + 1), PLAY_STEP_HIT_LIVE, "LIVE hit");
    expect_eq(play_step_bar_hit(B, 1, 1), PLAY_STEP_HIT_NONE, "corner is not the bar");
  }

  {
    PlayInput p;
    expect_eq(p.cheat_sandbox ? 1 : 0, 0, "cheat default off");
    p.handle_cheat_toggle();
    expect_eq(p.cheat_sandbox ? 1 : 0, 1, "cheat toggle on");
    p.handle_cheat_toggle();
    expect_eq(p.cheat_sandbox ? 1 : 0, 0, "cheat toggle off");
  }

  {
    const PlayHudLayout L = play_hud_layout(800, 600);
    if (L.resources.x0 < 400 || L.resources.y1 > 40) {
      play_fail("resources should be top-right");
    }
    if (L.command_card.x0 < 400 || L.command_card.y0 < 300) {
      play_fail("command card should be bottom-right");
    }
    if (L.card_cell < 48 || L.card_cell > 64) {
      play_fail("command card cells should be ~54px (1/3 smaller than 80)");
    }
    if (L.selection_info.x0 < 200 || L.selection_info.x1 > 600) {
      play_fail("selection info should be bottom-center");
    }
    const int slot0 = play_hud_card_slot(L, L.command_card.x0 + 2, L.command_card.y0 + 2);
    expect_eq(slot0, 0, "top-left card slot");
    const int slot2 = play_hud_card_slot(L, L.card_slot(2).x0 + 1, L.card_slot(2).y0 + 1);
    expect_eq(slot2, 2, "top-right card slot (Attack)");
    expect_eq(play_hud_card_slot(L, 10, 10), -1, "map click is not a card slot");
  }

  {
    int ox = 0;
    int oy = 0;
    int dw = 0;
    int dh = 0;
    play_letterbox(1920, 1080, 800, 600, &ox, &oy, &dw, &dh);
    expect_eq(dw, 1440, "letterbox dest width 1.8x");
    expect_eq(dh, 1080, "letterbox dest height fills 1080");
    expect_eq(ox, 240, "letterbox side pad");
    expect_eq(oy, 0, "letterbox no top pad");
    int lx = 0;
    int ly = 0;
    if (!play_map_letterbox_mouse(240, 0, 1920, 1080, 800, 600, &lx, &ly) || lx != 0 || ly != 0) {
      play_fail("letterbox top-left maps to 0,0");
    }
    if (play_map_letterbox_mouse(10, 10, 1920, 1080, 800, 600, &lx, &ly)) {
      play_fail("letterbox pad is outside the game view");
    }
    if (!play_map_letterbox_mouse(240 + 6, 6, 1920, 1080, 800, 600, &lx, &ly) || lx < 1 || lx > 10) {
      play_fail("inner-edge window pixels map to inner-edge logical pixels");
    }
  }

  {
    expect_eq(play_ping_box_size(-1), 0, "ping before start");
    expect_eq(play_ping_box_size(PLAY_PING_DURATION), 0, "ping after end");
    if (play_ping_box_size(0) <= play_ping_box_size(PLAY_PING_DURATION / 2)) {
      play_fail("ping box should shrink over time");
    }
    expect_eq((int)play_target_ping_color(PlayCmdKind::Move, 0), PLAY_PATH_COLOR_FOLLOW,
              "move ping green");
    expect_eq((int)play_target_ping_color(PlayCmdKind::Attack, 1), PLAY_PATH_COLOR_STOP,
              "attack-unit ping red");
    expect_eq((int)play_target_ping_color(PlayCmdKind::Rally, 0), PLAY_PATH_COLOR_FOLLOW,
              "rally ping green");
  }

  if (play_glyph_5x7('A') == 0 || play_glyph_5x7('0') == 0) {
    play_fail("glyphs for A and 0 should be non-zero");
  }
  if (play_glyph_5x7('a') != play_glyph_5x7('A')) {
    play_fail("glyph a should match A");
  }

  expect_eq(play_group_n_from_key('1'), 0, "key 1 -> group 0");
  expect_eq(play_group_n_from_key('0'), 9, "key 0 -> group 9");
  expect_eq(play_group_n_from_key('5'), 4, "key 5 -> group 4");

  {
    uint8_t buf[16];
    expect_eq(play_pack_cancel_train(buf, 16, 254), 3, "cancel-train size");
    expect_u8(buf, 0, 0x20, "cancel-train id");
    expect_eq(play_pack_cancel_construct(buf, 16), 1, "cancel-construct size");
    expect_u8(buf, 0, 0x18, "cancel-construct id");
    expect_eq(play_pack_train(buf, 16, 64), 3, "train size");
    expect_u8(buf, 0, 0x1F, "train id");
    expect_u8(buf, 1, 64, "train type lo Probe");
    expect_u8(buf, 2, 0, "train type hi");
  }

  {
    uint8_t buf[16];
    const int n = play_pack_build(buf, 16, PLAY_ORDER_PLACE_PROTOSS, 10, 20, 156);
    expect_eq(n, 8, "build size");
    expect_u8(buf, 0, 0x0C, "build id");
    expect_u8(buf, 1, PLAY_ORDER_PLACE_PROTOSS, "protoss place order");
    expect_u8(buf, 2, 10, "tile x lo");
    expect_u8(buf, 3, 0, "tile x hi");
    expect_u8(buf, 4, 20, "tile y lo");
    expect_u8(buf, 5, 0, "tile y hi");
    expect_u8(buf, 6, 156, "pylon type lo");
    expect_u8(buf, 7, 0, "pylon type hi");
  }

  {
    uint8_t buf[8];
    expect_eq(play_pack_control_group(buf, 8, PLAY_GROUP_ASSIGN, 0), 3, "group size");
    expect_u8(buf, 0, 0x13, "group id");
    expect_u8(buf, 1, 0, "assign sub=0");
    expect_u8(buf, 2, 0, "group_n 0");
  }

  expect_eq(play_build_order_for_worker(7), PLAY_ORDER_PLACE_BUILDING, "SCV PlaceBuilding");
  expect_eq(play_build_order_for_worker(64), PLAY_ORDER_PLACE_PROTOSS, "Probe PlaceProtoss");
  expect_eq(play_build_order_for_worker(41), PLAY_ORDER_DRONE_START_BUILD, "DroneStartBuild");
  expect_eq(play_order_for_target(PlayCmdKind::Rally, false), PLAY_ORDER_RALLY_TILE, "R ground");
  expect_eq(play_order_for_target(PlayCmdKind::Rally, true), PLAY_ORDER_RALLY_UNIT, "R unit");

  {
    PlayInput in;
    in.set_selected_type(64);  // Probe
    uint8_t buf[32] = {};
    int n = 0;
    expect_eq(static_cast<int>(in.handle_key('B', false, buf, 32, &n)),
              static_cast<int>(PlayAction::EnterBuildMenu), "Probe B enters BuildMenu");
    expect_eq(static_cast<int>(in.mode), static_cast<int>(PlayMode::BuildMenu), "mode BuildMenu");
    expect_eq(in.build_advanced, 0, "basic menu");

    expect_eq(static_cast<int>(in.handle_key('N', false, buf, 32, &n)),
              static_cast<int>(PlayAction::EnterPlace), "BuildMenu N Place Nexus");
    expect_eq(static_cast<int>(in.mode), static_cast<int>(PlayMode::Place), "mode Place");
    expect_eq(in.place_type, 154, "place Nexus");

    expect_eq(static_cast<int>(in.handle_place_click(3, 4, buf, 32, &n)),
              static_cast<int>(PlayAction::Enqueue), "Place left-click MakeBuilding");
    expect_eq(n, 8, "MakeBuilding size");
    expect_u8(buf, 0, 0x0C, "MakeBuilding 0x0C");
    expect_u8(buf, 1, PLAY_ORDER_PLACE_PROTOSS, "protoss order");
    expect_u8(buf, 2, 3, "tile x");
    expect_u8(buf, 4, 4, "tile y");
    expect_u8(buf, 6, 154, "Nexus type");
    expect_eq(static_cast<int>(in.mode), static_cast<int>(PlayMode::Idle),
              "after placing, return to default Move/Stop/Attack card");
  }

  {
    PlayInput in;
    in.set_selected_type(64);
    uint8_t buf[32] = {};
    int n = 0;
    in.handle_key('B', false, buf, 32, &n);
    in.handle_key('N', false, buf, 32, &n);
    expect_eq(static_cast<int>(in.handle_escape()), static_cast<int>(PlayAction::CancelMode),
              "Esc cancels Place to BuildMenu");
    expect_eq(static_cast<int>(in.mode), static_cast<int>(PlayMode::BuildMenu), "Esc Place -> BuildMenu");
    expect_eq(static_cast<int>(in.handle_escape()), static_cast<int>(PlayAction::CancelMode),
              "Esc again closes menu");
    expect_eq(static_cast<int>(in.mode), static_cast<int>(PlayMode::Idle), "Esc BuildMenu -> Idle");
  }

  {
    PlayInput in;
    in.set_selected_type(64);
    uint8_t buf[32] = {};
    int n = 0;
    in.handle_key('V', false, buf, 32, &n);
    expect_eq(static_cast<int>(in.mode), static_cast<int>(PlayMode::BuildMenu), "Probe V BuildMenu");
    expect_eq(in.build_advanced, 1, "advanced menu");
    expect_eq(static_cast<int>(in.handle_key('R', false, buf, 32, &n)),
              static_cast<int>(PlayAction::EnterPlace), "V menu R Robotics");
    expect_eq(in.place_type, 155, "Robotics Facility");

    expect_eq(static_cast<int>(in.handle_right_click(1, 1, 0, false, buf, 32, &n)),
              static_cast<int>(PlayAction::CancelMode), "right-click cancels Place");
    expect_eq(static_cast<int>(in.mode), static_cast<int>(PlayMode::Idle), "Place right-click -> Idle");
  }

  {
    PlayInput in;
    in.set_selected_type(64);
    uint8_t buf[32] = {};
    int n = 0;
    in.handle_key('B', false, buf, 32, &n);
    expect_eq(static_cast<int>(in.handle_card_slot(0, false, buf, 32, &n)),
              static_cast<int>(PlayAction::EnterPlace), "BuildMenu card 0 Nexus");
    expect_eq(in.place_type, 154, "card place Nexus");
  }

  {
    PlayInput in;
    in.set_selected_type(64);
    uint8_t buf[32] = {};
    int n = 0;
    in.handle_key('B', false, buf, 32, &n);
    expect_eq(static_cast<int>(in.handle_key('P', false, buf, 32, &n)),
              static_cast<int>(PlayAction::EnterPlace), "BuildMenu P is Pylon not Patrol");
    expect_eq(in.place_type, 156, "Pylon");
  }

  {
    PlayInput in;
    in.set_selected_type(7);  // SCV
    uint8_t buf[32] = {};
    int n = 0;
    in.handle_key('B', false, buf, 32, &n);
    in.handle_key('S', false, buf, 32, &n);
    expect_eq(in.place_type, 109, "SCV B then S Supply Depot");
    in.handle_place_click(1, 2, buf, 32, &n);
    expect_u8(buf, 1, PLAY_ORDER_PLACE_BUILDING, "terran place order");
  }

  {
    PlayInput in;
    in.set_selected_type(41);  // Drone
    uint8_t buf[32] = {};
    int n = 0;
    expect_eq(static_cast<int>(in.handle_key('V', false, buf, 32, &n)),
              static_cast<int>(PlayAction::None), "Drone has no V menu");
    in.handle_key('B', false, buf, 32, &n);
    in.handle_key('H', false, buf, 32, &n);
    expect_eq(in.place_type, 131, "Drone B then H Hatchery");
    in.handle_place_click(0, 0, buf, 32, &n);
    expect_u8(buf, 1, PLAY_ORDER_DRONE_START_BUILD, "zerg place order");
  }

  {
    PlayInput in;
    in.set_selected_type(154);  // Nexus
    uint8_t buf[32] = {};
    int n = 0;
    expect_eq(static_cast<int>(in.handle_key('E', false, buf, 32, &n)),
              static_cast<int>(PlayAction::Enqueue), "Nexus E Train Probe");
    expect_eq(n, 3, "Train size");
    expect_u8(buf, 0, 0x1F, "Train 0x1F");
    expect_u8(buf, 1, 64, "Probe");
  }

  {
    PlayInput in;
    in.set_selected_type(160);  // Gateway
    uint8_t buf[32] = {};
    int n = 0;
    expect_eq(static_cast<int>(in.handle_key('D', false, buf, 32, &n)),
              static_cast<int>(PlayAction::Enqueue), "Gateway D Train Dragoon");
    expect_u8(buf, 0, 0x1F, "Train");
    expect_u8(buf, 1, 66, "Dragoon");
  }

  {
    PlayInput in;
    in.set_selected_type(111);  // Barracks
    uint8_t buf[32] = {};
    int n = 0;
    expect_eq(static_cast<int>(in.handle_key('M', false, buf, 32, &n)),
              static_cast<int>(PlayAction::Enqueue), "Barracks M Train Marine");
    expect_u8(buf, 0, 0x1F, "Train");
    expect_u8(buf, 1, 0, "Marine");
    expect_eq(static_cast<int>(in.handle_card_slot(0, false, buf, 32, &n)),
              static_cast<int>(PlayAction::Enqueue), "Barracks card 0 Marine");
    expect_u8(buf, 1, 0, "card Marine");
  }

  {
    PlayInput in;
    in.set_selected_type(160);
    uint8_t buf[32] = {};
    int n = 0;
    expect_eq(static_cast<int>(in.handle_key('R', false, buf, 32, &n)),
              static_cast<int>(PlayAction::EnterTarget), "Gateway R Rally Target");
    expect_eq(static_cast<int>(in.target_kind), static_cast<int>(PlayCmdKind::Rally), "kind Rally");
    expect_eq(static_cast<int>(in.handle_target_click(100, 200, 0, false, buf, 32, &n)),
              static_cast<int>(PlayAction::Enqueue), "Rally tile");
    expect_u8(buf, 0, 0x15, "Rally uses 0x15");
    expect_u8(buf, 9, PLAY_ORDER_RALLY_TILE, "RallyPointTile");
    in.handle_key('R', false, buf, 32, &n);
    expect_eq(static_cast<int>(in.handle_target_click(8, 8, 0x00ab, false, buf, 32, &n)),
              static_cast<int>(PlayAction::Enqueue), "Rally unit");
    expect_u8(buf, 9, PLAY_ORDER_RALLY_UNIT, "RallyPointUnit");
  }

  {
    PlayInput in;
    in.set_selected_type(113);  // Factory
    uint8_t buf[32] = {};
    int n = 0;
    expect_eq(static_cast<int>(in.handle_key('R', false, buf, 32, &n)),
              static_cast<int>(PlayAction::EnterTarget), "Factory R Rally");
    in.set_selected_type(131);  // Hatchery
    expect_eq(static_cast<int>(in.handle_key('R', false, buf, 32, &n)),
              static_cast<int>(PlayAction::EnterTarget), "Hatchery R Rally");
  }

  {
    PlayInput in;
    uint8_t buf[8] = {};
    int n = 0;
    const uint16_t ids[] = {0x1234, 0x00ab};
    expect_eq(static_cast<int>(in.handle_group('1', true, false, false, 1000, ids, 2, buf, 8, &n)),
              static_cast<int>(PlayAction::Enqueue), "Ctrl+1 assign");
    expect_u8(buf, 0, 0x13, "0x13");
    expect_u8(buf, 1, PLAY_GROUP_ASSIGN, "sub assign");
    expect_u8(buf, 2, 0, "group 0");
    expect_eq(in.want_center, 0, "assign does not center");

    expect_eq(static_cast<int>(in.handle_group('1', false, false, false, 2000, ids, 0, buf, 8, &n)),
              static_cast<int>(PlayAction::Enqueue), "1 recall");
    expect_u8(buf, 1, PLAY_GROUP_RECALL, "sub recall");
    expect_eq(in.recalled_n, 2, "recall copies group");
    expect_eq((int)in.recalled_ids[0], 0x1234, "recall id 0");
    expect_eq(in.want_center, 0, "first tap no center");

    expect_eq(static_cast<int>(in.handle_group('1', false, false, false, 2200, ids, 0, buf, 8, &n)),
              static_cast<int>(PlayAction::Enqueue), "double-tap recall");
    expect_eq(in.want_center, 1, "double-tap centers");

    expect_eq(static_cast<int>(in.handle_group('1', false, false, false, 4000, ids, 0, buf, 8, &n)),
              static_cast<int>(PlayAction::Enqueue), "late tap is not double");
    expect_eq(in.want_center, 0, "late tap no center");

    expect_eq(static_cast<int>(in.handle_group('0', false, true, false, 5000, ids, 1, buf, 8, &n)),
              static_cast<int>(PlayAction::Enqueue), "Shift+0 add");
    expect_u8(buf, 1, PLAY_GROUP_ADD, "sub add");
    expect_u8(buf, 2, 9, "key 0 -> group 9");

    expect_eq(static_cast<int>(in.handle_group('2', false, false, true, 6000, ids, 0, buf, 8, &n)),
              static_cast<int>(PlayAction::Enqueue), "Alt+2 recall+center");
    expect_u8(buf, 1, PLAY_GROUP_RECALL, "alt recall");
    expect_u8(buf, 2, 1, "key 2 -> group 1");
    expect_eq(in.want_center, 1, "Alt centers");
  }

  {
    uint8_t buf[8];
    expect_eq(play_pack_stim(buf, 8), 1, "stim size");
    expect_u8(buf, 0, 0x36, "stim id");
    expect_eq(play_pack_siege(buf, 8, false, false), 2, "siege size");
    expect_u8(buf, 0, 0x26, "siege id");
    expect_u8(buf, 1, 0, "siege not queued");
    expect_eq(play_pack_siege(buf, 8, true, true), 2, "unsiege queued size");
    expect_u8(buf, 0, 0x25, "unsiege id");
    expect_u8(buf, 1, 1, "unsiege queued");
    expect_eq(play_pack_burrow(buf, 8, false, false), 2, "burrow size");
    expect_u8(buf, 0, 0x2C, "burrow id");
    expect_eq(play_pack_burrow(buf, 8, true, false), 2, "unburrow size");
    expect_u8(buf, 0, 0x2D, "unburrow id");
    expect_eq(play_pack_cloak(buf, 8, false), 2, "cloak size");
    expect_u8(buf, 0, 0x21, "cloak id");
    expect_eq(play_pack_cloak(buf, 8, true), 2, "decloak size");
    expect_u8(buf, 0, 0x22, "decloak id");
  }

  {
    PlayInput in;
    in.set_selected_type(5);  // Siege tank tank-mode
    uint8_t buf[8] = {};
    int n = 0;
    expect_eq(static_cast<int>(in.handle_key('E', false, buf, 8, &n)),
              static_cast<int>(PlayAction::Enqueue), "Tank E Siege");
    expect_u8(buf, 0, 0x26, "Siege 0x26");
    expect_u8(buf, 1, 0, "Siege not queued");
    expect_eq(static_cast<int>(in.handle_key('E', true, buf, 8, &n)),
              static_cast<int>(PlayAction::Enqueue), "Tank E queued");
    expect_u8(buf, 1, 1, "Siege queued");
  }

  {
    PlayInput in;
    in.set_selected_type(30);  // Siege mode
    uint8_t buf[8] = {};
    int n = 0;
    expect_eq(static_cast<int>(in.handle_key('E', false, buf, 8, &n)),
              static_cast<int>(PlayAction::Enqueue), "Sieged E Unsiege");
    expect_u8(buf, 0, 0x25, "Unsiege 0x25");
  }

  {
    PlayInput in;
    in.set_selected_type(0);  // Marine
    uint8_t buf[8] = {};
    int n = 0;
    expect_eq(static_cast<int>(in.handle_key('T', false, buf, 8, &n)),
              static_cast<int>(PlayAction::Enqueue), "Marine T Stim");
    expect_eq(n, 1, "Stim size");
    expect_u8(buf, 0, 0x36, "Stim 0x36");
  }

  {
    PlayInput in;
    in.set_selected_type(37);  // Zergling
    uint8_t buf[8] = {};
    int n = 0;
    expect_eq(static_cast<int>(in.handle_key('U', false, buf, 8, &n)),
              static_cast<int>(PlayAction::Enqueue), "Zergling U Burrow");
    expect_u8(buf, 0, 0x2C, "Burrow 0x2C");
    in.set_selected_status(PLAY_STATUS_BURROWED);
    expect_eq(static_cast<int>(in.handle_key('U', false, buf, 8, &n)),
              static_cast<int>(PlayAction::Enqueue), "Zergling U Unburrow");
    expect_u8(buf, 0, 0x2D, "Unburrow 0x2D");
  }

  {
    PlayInput in;
    in.set_selected_type(1);  // Ghost
    uint8_t buf[8] = {};
    int n = 0;
    expect_eq(static_cast<int>(in.handle_key('C', false, buf, 8, &n)),
              static_cast<int>(PlayAction::Enqueue), "Ghost C Cloak");
    expect_u8(buf, 0, 0x21, "Cloak 0x21");
    in.set_selected_status(PLAY_STATUS_CLOAKED);
    expect_eq(static_cast<int>(in.handle_key('C', false, buf, 8, &n)),
              static_cast<int>(PlayAction::Enqueue), "Ghost C Decloak");
    expect_u8(buf, 0, 0x22, "Decloak 0x22");
  }

  {
    PlayInput in;
    in.set_selected_type(67);  // High Templar
    uint8_t buf[32] = {};
    int n = 0;
    expect_eq(static_cast<int>(in.handle_key('T', false, buf, 32, &n)),
              static_cast<int>(PlayAction::EnterTarget), "HT T is Storm targeting not Stim");
  }

  {
    PlayInput in;
    expect_eq((int)in.follow_default, (int)FollowOriginal, "default follow Original");
    expect_eq(in.step_mode ? 1 : 0, 0, "F6 must not enable step");
    expect_eq(in.cheat_sandbox ? 1 : 0, 0, "F6 must not enable cheat");
    expect_eq(static_cast<int>(in.handle_follow_cycle()), static_cast<int>(PlayAction::FollowCycle),
              "F6 cycles global");
    expect_eq((int)in.follow_default, (int)FollowNavmesh, "F6 first press is Navmesh");
    expect_eq(in.step_mode ? 1 : 0, 0, "F6 leaves F8 step unchanged");
    expect_eq(in.cheat_sandbox ? 1 : 0, 0, "F6 leaves F9 cheat unchanged");
    in.handle_follow_cycle();
    expect_eq((int)in.follow_default, (int)FollowOriginal, "F6 wraps mesh -> orig");
    expect_eq(static_cast<int>(in.handle_follow_apply()), static_cast<int>(PlayAction::FollowApply),
              "Shift+F6 apply");
    expect_eq((int)in.follow_default, (int)FollowOriginal, "Shift+F6 does not cycle global");
  }

  {
    char line[32];
    play_follow_hud_line(line, 32, FollowOriginal, nullptr, 0);
    if (std::strcmp(line, "F6 FOLLOW 0 orig") != 0) {
      std::printf("FAIL: HUD empty sel: got '%s' want 'F6 FOLLOW 0 orig'\n", line);
      ++g_play_fails;
    }
    const int same[2] = {(int)FollowOriginal, (int)FollowOriginal};
    play_follow_hud_line(line, 32, FollowNavmesh, same, 2);
    if (std::strcmp(line, "F6 FOLLOW 0 orig") != 0) {
      std::printf("FAIL: HUD same sel shows unit mode: got '%s'\n", line);
      ++g_play_fails;
    }
    play_follow_hud_line(line, 32, FollowNavmesh, same, 2, 1);
    if (std::strcmp(line, "F6 FOLLOW 1 mesh") != 0) {
      std::printf("FAIL: locked HUD shows global mesh: got '%s'\n", line);
      ++g_play_fails;
    }
    const int mixed[2] = {(int)FollowOriginal, (int)FollowNavmesh};
    play_follow_hud_line(line, 32, FollowNavmesh, mixed, 2);
    if (std::strcmp(line, "F6 FOLLOW 1 mesh") != 0) {
      std::printf("FAIL: HUD mixed sel shows picker: got '%s' want 'F6 FOLLOW 1 mesh'\n", line);
      ++g_play_fails;
    }
    {
      PlayInput g;
      g.handle_follow_cycle(1, 11);
      expect_eq((int)g.follow_default, (int)FollowNavmesh, "new group F6 goes to Navmesh");
      g.handle_follow_cycle(1, 11);
      expect_eq((int)g.follow_default, (int)FollowOriginal, "same group F6 wraps to orig");
      g.handle_follow_cycle(1, 22);
      expect_eq((int)g.follow_default, (int)FollowNavmesh, "other group F6 goes to Navmesh");
    }
  }

  expect_eq(play_follow_inherits_on_right_click(), 1, "right-click inherits global");
  expect_eq(play_follow_inherits_on_target(PlayCmdKind::Attack), 1, "attack-move inherits");
  expect_eq(play_follow_inherits_on_target(PlayCmdKind::Move), 1, "move inherits");
  expect_eq(play_follow_inherits_on_target(PlayCmdKind::Patrol), 1, "patrol inherits");
  expect_eq(play_follow_inherits_on_target(PlayCmdKind::Rally), 0, "rally does not inherit follow");
  expect_eq(play_follow_inherits_on_target(PlayCmdKind::Train), 0, "train does not inherit follow");

  {
    const PlayHudLayout L = play_hud_layout(800, 600);
    if (L.follow_mode.x1 <= L.follow_mode.x0 || L.follow_mode.y1 <= L.follow_mode.y0) {
      play_fail("follow HUD rect should be hittable");
    }
    expect_eq(play_hud_follow_hit(L, L.follow_mode.x0 + 1, L.follow_mode.y0 + 1), 1,
              "follow HUD hit");
    expect_eq(play_hud_follow_hit(L, 10, 10), 0, "map click is not follow HUD");
  }

  return g_play_fails;
}
