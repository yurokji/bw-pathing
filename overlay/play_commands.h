#pragma once

// Command-card tables from docs/play-ui.md (StarCraft: Brood War 1.16.1 English hotkeys).
// Lookup is by BWAPI unit type id + key. No engine/UI wiring.

enum class PlayCmdKind {
  Move,
  Stop,
  Attack,
  Patrol,
  Hold,
  Gather,
  ReturnCargo,
  Repair,
  BuildBasic,
  BuildAdvanced,
  Rally,
  Train,
  Research,
  Upgrade,
  Morph,
  Ability,
  Lift,
  Land,
  Load,
  UnloadAll,
  Cancel,
  Burrow,
  Siege,
  Cloak,
  SelectLarva,
  Other
};

struct PlayButton {
  PlayCmdKind kind;
  char hotkey;
  const char* label;
  int payload;  // BWAPI unit/tech/upgrade id, or 0
};

// Writes up to cap buttons for the unit's idle command card. Returns the number written.
// If out is null, returns the number of buttons without writing.
int play_buttons_for(int unitTypeId, PlayButton* out, int cap);

// Case-insensitive letter match. Returns a pointer into static storage, or nullptr.
const PlayButton* play_button_for_hotkey(int unitTypeId, char hotkey);

// True for commands that enter Target mode (map/unit click), not Place or menus.
bool play_is_targeting(PlayCmdKind k);

// Nested worker build menus from play-ui.md (B = basic, V = advanced).
// advanced 0 = B menu, 1 = V menu. Drone has no advanced menu.
int play_build_buttons_for(int workerTypeId, int advanced, PlayButton* out, int cap);
const PlayButton* play_build_button_for_hotkey(int workerTypeId, int advanced, char hotkey);

// Korean display name for BWAPI unit type id. Never null.
const char* play_unit_type_label(int unitTypeId);
