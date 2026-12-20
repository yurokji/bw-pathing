#include "play_commands.h"

namespace {

char norm_letter(char c) {
  if (c >= 'a' && c <= 'z') {
    return static_cast<char>(c - 'a' + 'A');
  }
  return c;
}

#define N_ELEMS(arr) static_cast<int>(sizeof(arr) / sizeof((arr)[0]))

// BWAPI UnitTypes::Enum (bwapi/include/BWAPI/UnitType.h). Barracks is 111, not 112.
enum {
  Terran_Marine = 0,
  Terran_Ghost = 1,
  Terran_Vulture = 2,
  Terran_Goliath = 3,
  Terran_Siege_Tank_Tank_Mode = 5,
  Terran_SCV = 7,
  Terran_Wraith = 8,
  Terran_Science_Vessel = 9,
  Terran_Dropship = 11,
  Terran_Battlecruiser = 12,
  Terran_Nuclear_Missile = 14,
  Terran_Siege_Tank_Siege_Mode = 30,
  Terran_Firebat = 32,
  Terran_Medic = 34,
  Zerg_Larva = 35,
  Zerg_Zergling = 37,
  Zerg_Hydralisk = 38,
  Zerg_Ultralisk = 39,
  Zerg_Drone = 41,
  Zerg_Overlord = 42,
  Zerg_Mutalisk = 43,
  Zerg_Guardian = 44,
  Zerg_Queen = 45,
  Zerg_Defiler = 46,
  Zerg_Scourge = 47,
  Zerg_Infested_Terran = 50,
  Terran_Valkyrie = 58,
  Protoss_Corsair = 60,
  Protoss_Dark_Templar = 61,
  Zerg_Devourer = 62,
  Protoss_Dark_Archon = 63,
  Protoss_Probe = 64,
  Protoss_Zealot = 65,
  Protoss_Dragoon = 66,
  Protoss_High_Templar = 67,
  Protoss_Archon = 68,
  Protoss_Shuttle = 69,
  Protoss_Scout = 70,
  Protoss_Arbiter = 71,
  Protoss_Carrier = 72,
  Protoss_Interceptor = 73,
  Protoss_Reaver = 83,
  Protoss_Observer = 84,
  Protoss_Scarab = 85,
  Zerg_Lurker_Egg = 97,
  Zerg_Lurker = 103,
  Terran_Command_Center = 106,
  Terran_Comsat_Station = 107,
  Terran_Nuclear_Silo = 108,
  Terran_Supply_Depot = 109,
  Terran_Refinery = 110,
  Terran_Barracks = 111,
  Terran_Academy = 112,
  Terran_Factory = 113,
  Terran_Starport = 114,
  Terran_Control_Tower = 115,
  Terran_Science_Facility = 116,
  Terran_Covert_Ops = 117,
  Terran_Physics_Lab = 118,
  Terran_Machine_Shop = 120,
  Terran_Engineering_Bay = 122,
  Terran_Armory = 123,
  Terran_Missile_Turret = 124,
  Terran_Bunker = 125,
  Zerg_Infested_Command_Center = 130,
  Zerg_Hatchery = 131,
  Zerg_Lair = 132,
  Zerg_Hive = 133,
  Zerg_Nydus_Canal = 134,
  Zerg_Hydralisk_Den = 135,
  Zerg_Defiler_Mound = 136,
  Zerg_Greater_Spire = 137,
  Zerg_Queens_Nest = 138,
  Zerg_Evolution_Chamber = 139,
  Zerg_Ultralisk_Cavern = 140,
  Zerg_Spire = 141,
  Zerg_Spawning_Pool = 142,
  Zerg_Creep_Colony = 143,
  Zerg_Spore_Colony = 144,
  Zerg_Sunken_Colony = 146,
  Zerg_Extractor = 149,
  Protoss_Nexus = 154,
  Protoss_Robotics_Facility = 155,
  Protoss_Pylon = 156,
  Protoss_Assimilator = 157,
  Protoss_Observatory = 159,
  Protoss_Gateway = 160,
  Protoss_Photon_Cannon = 162,
  Protoss_Citadel_of_Adun = 163,
  Protoss_Cybernetics_Core = 164,
  Protoss_Templar_Archives = 165,
  Protoss_Forge = 166,
  Protoss_Stargate = 167,
  Protoss_Fleet_Beacon = 169,
  Protoss_Arbiter_Tribunal = 170,
  Protoss_Robotics_Support_Bay = 171,
  Protoss_Shield_Battery = 172
};

// BWAPI TechTypes::Enum
enum {
  Tech_Stim_Packs = 0,
  Tech_Lockdown = 1,
  Tech_EMP_Shockwave = 2,
  Tech_Spider_Mines = 3,
  Tech_Scanner_Sweep = 4,
  Tech_Tank_Siege_Mode = 5,
  Tech_Defensive_Matrix = 6,
  Tech_Irradiate = 7,
  Tech_Yamato_Gun = 8,
  Tech_Cloaking_Field = 9,
  Tech_Personnel_Cloaking = 10,
  Tech_Burrowing = 11,
  Tech_Infestation = 12,
  Tech_Spawn_Broodlings = 13,
  Tech_Dark_Swarm = 14,
  Tech_Plague = 15,
  Tech_Consume = 16,
  Tech_Ensnare = 17,
  Tech_Parasite = 18,
  Tech_Psionic_Storm = 19,
  Tech_Hallucination = 20,
  Tech_Recall = 21,
  Tech_Stasis_Field = 22,
  Tech_Archon_Warp = 23,
  Tech_Restoration = 24,
  Tech_Disruption_Web = 25,
  Tech_Mind_Control = 27,
  Tech_Dark_Archon_Meld = 28,
  Tech_Feedback = 29,
  Tech_Optical_Flare = 30,
  Tech_Maelstrom = 31,
  Tech_Lurker_Aspect = 32,
  Tech_Nuclear_Strike = 45
};

// BWAPI UpgradeTypes::Enum
enum {
  Upg_Terran_Infantry_Armor = 0,
  Upg_Terran_Vehicle_Plating = 1,
  Upg_Terran_Ship_Plating = 2,
  Upg_Zerg_Carapace = 3,
  Upg_Zerg_Flyer_Carapace = 4,
  Upg_Protoss_Ground_Armor = 5,
  Upg_Protoss_Air_Armor = 6,
  Upg_Terran_Infantry_Weapons = 7,
  Upg_Terran_Vehicle_Weapons = 8,
  Upg_Terran_Ship_Weapons = 9,
  Upg_Zerg_Melee_Attacks = 10,
  Upg_Zerg_Missile_Attacks = 11,
  Upg_Zerg_Flyer_Attacks = 12,
  Upg_Protoss_Ground_Weapons = 13,
  Upg_Protoss_Air_Weapons = 14,
  Upg_Protoss_Plasma_Shields = 15,
  Upg_U_238_Shells = 16,
  Upg_Ocular_Implants = 20,
  Upg_Moebius_Reactor = 21,
  Upg_Apollo_Reactor = 22,
  Upg_Colossus_Reactor = 23,
  Upg_Ventral_Sacs = 24,
  Upg_Antennae = 25,
  Upg_Pneumatized_Carapace = 26,
  Upg_Metabolic_Boost = 27,
  Upg_Adrenal_Glands = 28,
  Upg_Muscular_Augments = 29,
  Upg_Grooved_Spines = 30,
  Upg_Gamete_Meiosis = 31,
  Upg_Metasynaptic_Node = 32,
  Upg_Singularity_Charge = 33,
  Upg_Leg_Enhancements = 34,
  Upg_Scarab_Damage = 35,
  Upg_Reaver_Capacity = 36,
  Upg_Gravitic_Drive = 37,
  Upg_Sensor_Array = 38,
  Upg_Gravitic_Boosters = 39,
  Upg_Khaydarin_Amulet = 40,
  Upg_Apial_Sensors = 41,
  Upg_Gravitic_Thrusters = 42,
  Upg_Carrier_Capacity = 43,
  Upg_Khaydarin_Core = 44,
  Upg_Caduceus_Reactor = 51,
  Upg_Chitinous_Plating = 52,
  Upg_Anabolic_Synthesis = 53,
  Upg_Charon_Boosters = 54
};

static const PlayButton kBasicArmy[] = {
  {PlayCmdKind::Move, 'M', "Move", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::Attack, 'A', "Attack", 0},
  {PlayCmdKind::Patrol, 'P', "Patrol", 0},
  {PlayCmdKind::Hold, 'H', "Hold", 0},
};

static const PlayButton kAttackStop[] = {
  {PlayCmdKind::Attack, 'A', "Attack", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
};

static const PlayButton kMarine[] = {
  {PlayCmdKind::Move, 'M', "Move", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::Attack, 'A', "Attack", 0},
  {PlayCmdKind::Patrol, 'P', "Patrol", 0},
  {PlayCmdKind::Hold, 'H', "Hold", 0},
  {PlayCmdKind::Ability, 'T', "Stim", Tech_Stim_Packs},
};

static const PlayButton kFirebat[] = {
  {PlayCmdKind::Move, 'M', "Move", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::Attack, 'A', "Attack", 0},
  {PlayCmdKind::Patrol, 'P', "Patrol", 0},
  {PlayCmdKind::Hold, 'H', "Hold", 0},
  {PlayCmdKind::Ability, 'T', "Stim", Tech_Stim_Packs},
};

static const PlayButton kGhost[] = {
  {PlayCmdKind::Move, 'M', "Move", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::Attack, 'A', "Attack", 0},
  {PlayCmdKind::Patrol, 'P', "Patrol", 0},
  {PlayCmdKind::Hold, 'H', "Hold", 0},
  {PlayCmdKind::Cloak, 'C', "Cloak", Tech_Personnel_Cloaking},
  {PlayCmdKind::Ability, 'K', "Lockdown", Tech_Lockdown},
  {PlayCmdKind::Ability, 'N', "Nuclear Strike", Tech_Nuclear_Strike},
};

static const PlayButton kVulture[] = {
  {PlayCmdKind::Move, 'M', "Move", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::Attack, 'A', "Attack", 0},
  {PlayCmdKind::Patrol, 'P', "Patrol", 0},
  {PlayCmdKind::Hold, 'H', "Hold", 0},
  {PlayCmdKind::Ability, 'I', "Spider Mines", Tech_Spider_Mines},
};

static const PlayButton kSiegeTank[] = {
  {PlayCmdKind::Move, 'M', "Move", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::Attack, 'A', "Attack", 0},
  {PlayCmdKind::Patrol, 'P', "Patrol", 0},
  {PlayCmdKind::Hold, 'H', "Hold", 0},
  {PlayCmdKind::Siege, 'E', "Siege", Tech_Tank_Siege_Mode},
};

static const PlayButton kSiegeTankSieged[] = {
  {PlayCmdKind::Attack, 'A', "Attack", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::Hold, 'H', "Hold", 0},
  {PlayCmdKind::Siege, 'E', "Siege", Tech_Tank_Siege_Mode},
};

static const PlayButton kSCV[] = {
  {PlayCmdKind::Move, 'M', "Move", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::Attack, 'A', "Attack", 0},
  {PlayCmdKind::Patrol, 'P', "Patrol", 0},
  {PlayCmdKind::Hold, 'H', "Hold", 0},
  {PlayCmdKind::Gather, 'G', "Gather", 0},
  {PlayCmdKind::ReturnCargo, 'C', "Return Cargo", 0},
  {PlayCmdKind::Repair, 'R', "Repair", 0},
  {PlayCmdKind::BuildBasic, 'B', "Build", 0},
  {PlayCmdKind::BuildAdvanced, 'V', "Advanced Build", 0},
};

static const PlayButton kWraith[] = {
  {PlayCmdKind::Move, 'M', "Move", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::Attack, 'A', "Attack", 0},
  {PlayCmdKind::Patrol, 'P', "Patrol", 0},
  {PlayCmdKind::Hold, 'H', "Hold", 0},
  {PlayCmdKind::Cloak, 'C', "Cloak", Tech_Cloaking_Field},
};

static const PlayButton kScienceVessel[] = {
  {PlayCmdKind::Move, 'M', "Move", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::Patrol, 'P', "Patrol", 0},
  {PlayCmdKind::Hold, 'H', "Hold", 0},
  {PlayCmdKind::Ability, 'D', "Defensive Matrix", Tech_Defensive_Matrix},
  {PlayCmdKind::Ability, 'E', "EMP", Tech_EMP_Shockwave},
  {PlayCmdKind::Ability, 'I', "Irradiate", Tech_Irradiate},
};

static const PlayButton kDropship[] = {
  {PlayCmdKind::Move, 'M', "Move", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::Patrol, 'P', "Patrol", 0},
  {PlayCmdKind::Hold, 'H', "Hold", 0},
  {PlayCmdKind::Load, 'L', "Load", 0},
  {PlayCmdKind::UnloadAll, 'U', "Unload All", 0},
};

static const PlayButton kBattlecruiser[] = {
  {PlayCmdKind::Move, 'M', "Move", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::Attack, 'A', "Attack", 0},
  {PlayCmdKind::Patrol, 'P', "Patrol", 0},
  {PlayCmdKind::Hold, 'H', "Hold", 0},
  {PlayCmdKind::Ability, 'Y', "Yamato", Tech_Yamato_Gun},
};

static const PlayButton kMedic[] = {
  {PlayCmdKind::Move, 'M', "Move", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::Patrol, 'P', "Patrol", 0},
  {PlayCmdKind::Hold, 'H', "Hold", 0},
  {PlayCmdKind::Ability, 'R', "Restoration", Tech_Restoration},
  {PlayCmdKind::Ability, 'F', "Optical Flare", Tech_Optical_Flare},
};

static const PlayButton kCommandCenter[] = {
  {PlayCmdKind::Train, 'S', "SCV", Terran_SCV},
  {PlayCmdKind::Rally, 'R', "Rally", 0},
  {PlayCmdKind::Lift, 'L', "Lift", 0},
  {PlayCmdKind::Other, 'C', "Comsat Station", Terran_Comsat_Station},
  {PlayCmdKind::Other, 'N', "Nuclear Silo", Terran_Nuclear_Silo},
};

static const PlayButton kComsat[] = {
  {PlayCmdKind::Ability, 'S', "Scanner Sweep", Tech_Scanner_Sweep},
};

static const PlayButton kNuclearSilo[] = {
  {PlayCmdKind::Train, 'N', "Nuke", Terran_Nuclear_Missile},
};

static const PlayButton kBarracks[] = {
  {PlayCmdKind::Train, 'M', "Marine", Terran_Marine},
  {PlayCmdKind::Train, 'F', "Firebat", Terran_Firebat},
  {PlayCmdKind::Train, 'C', "Medic", Terran_Medic},
  {PlayCmdKind::Train, 'G', "Ghost", Terran_Ghost},
  {PlayCmdKind::Rally, 'R', "Rally", 0},
  {PlayCmdKind::Lift, 'L', "Lift", 0},
};

static const PlayButton kAcademy[] = {
  {PlayCmdKind::Upgrade, 'U', "U-238 Shells", Upg_U_238_Shells},
  {PlayCmdKind::Research, 'T', "Stim Packs", Tech_Stim_Packs},
  {PlayCmdKind::Research, 'R', "Restoration", Tech_Restoration},
  {PlayCmdKind::Research, 'O', "Optical Flare", Tech_Optical_Flare},
  {PlayCmdKind::Upgrade, 'D', "Caduceus Reactor", Upg_Caduceus_Reactor},
};

static const PlayButton kFactory[] = {
  {PlayCmdKind::Train, 'V', "Vulture", Terran_Vulture},
  {PlayCmdKind::Train, 'T', "Siege Tank", Terran_Siege_Tank_Tank_Mode},
  {PlayCmdKind::Train, 'G', "Goliath", Terran_Goliath},
  {PlayCmdKind::Rally, 'R', "Rally", 0},
  {PlayCmdKind::Lift, 'L', "Lift", 0},
  {PlayCmdKind::Other, 'M', "Machine Shop", Terran_Machine_Shop},
};

static const PlayButton kStarport[] = {
  {PlayCmdKind::Train, 'W', "Wraith", Terran_Wraith},
  {PlayCmdKind::Train, 'D', "Dropship", Terran_Dropship},
  {PlayCmdKind::Train, 'V', "Science Vessel", Terran_Science_Vessel},
  {PlayCmdKind::Train, 'B', "Battlecruiser", Terran_Battlecruiser},
  {PlayCmdKind::Train, 'Y', "Valkyrie", Terran_Valkyrie},
  {PlayCmdKind::Rally, 'R', "Rally", 0},
  {PlayCmdKind::Lift, 'L', "Lift", 0},
  {PlayCmdKind::Other, 'C', "Control Tower", Terran_Control_Tower},
};

static const PlayButton kControlTower[] = {
  {PlayCmdKind::Research, 'C', "Cloaking Field", Tech_Cloaking_Field},
  {PlayCmdKind::Upgrade, 'A', "Apollo Reactor", Upg_Apollo_Reactor},
};

static const PlayButton kScienceFacility[] = {
  {PlayCmdKind::Research, 'T', "EMP", Tech_EMP_Shockwave},
  {PlayCmdKind::Research, 'I', "Irradiate", Tech_Irradiate},
  {PlayCmdKind::Lift, 'L', "Lift", 0},
  {PlayCmdKind::Other, 'C', "Covert Ops", Terran_Covert_Ops},
  {PlayCmdKind::Other, 'P', "Physics Lab", Terran_Physics_Lab},
};

static const PlayButton kCovertOps[] = {
  {PlayCmdKind::Research, 'L', "Lockdown", Tech_Lockdown},
  {PlayCmdKind::Research, 'C', "Personnel Cloaking", Tech_Personnel_Cloaking},
  {PlayCmdKind::Upgrade, 'O', "Ocular Implants", Upg_Ocular_Implants},
  {PlayCmdKind::Upgrade, 'M', "Moebius Reactor", Upg_Moebius_Reactor},
};

static const PlayButton kPhysicsLab[] = {
  {PlayCmdKind::Research, 'Y', "Yamato", Tech_Yamato_Gun},
  {PlayCmdKind::Upgrade, 'C', "Colossus Reactor", Upg_Colossus_Reactor},
};

static const PlayButton kMachineShop[] = {
  {PlayCmdKind::Research, 'I', "Spider Mines", Tech_Spider_Mines},
  {PlayCmdKind::Research, 'S', "Siege Mode", Tech_Tank_Siege_Mode},
  {PlayCmdKind::Upgrade, 'C', "Charon Boosters", Upg_Charon_Boosters},
};

static const PlayButton kEngineeringBay[] = {
  {PlayCmdKind::Upgrade, 'W', "Infantry Weapons", Upg_Terran_Infantry_Weapons},
  {PlayCmdKind::Upgrade, 'A', "Infantry Armor", Upg_Terran_Infantry_Armor},
  {PlayCmdKind::Lift, 'L', "Lift", 0},
};

static const PlayButton kArmory[] = {
  {PlayCmdKind::Upgrade, 'W', "Vehicle Weapons", Upg_Terran_Vehicle_Weapons},
  {PlayCmdKind::Upgrade, 'P', "Ship Weapons", Upg_Terran_Ship_Weapons},
  {PlayCmdKind::Upgrade, 'A', "Vehicle Armor", Upg_Terran_Vehicle_Plating},
  {PlayCmdKind::Upgrade, 'H', "Ship Armor", Upg_Terran_Ship_Plating},
};

static const PlayButton kBunker[] = {
  {PlayCmdKind::Attack, 'A', "Attack", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::UnloadAll, 'U', "Unload All", 0},
};

static const PlayButton kProbe[] = {
  {PlayCmdKind::Move, 'M', "Move", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::Attack, 'A', "Attack", 0},
  {PlayCmdKind::Patrol, 'P', "Patrol", 0},
  {PlayCmdKind::Hold, 'H', "Hold", 0},
  {PlayCmdKind::Gather, 'G', "Gather", 0},
  {PlayCmdKind::ReturnCargo, 'C', "Return Cargo", 0},
  {PlayCmdKind::BuildBasic, 'B', "Build", 0},
  {PlayCmdKind::BuildAdvanced, 'V', "Advanced Build", 0},
};

static const PlayButton kHighTemplar[] = {
  {PlayCmdKind::Move, 'M', "Move", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::Patrol, 'P', "Patrol", 0},
  {PlayCmdKind::Hold, 'H', "Hold", 0},
  {PlayCmdKind::Ability, 'T', "Psionic Storm", Tech_Psionic_Storm},
  {PlayCmdKind::Ability, 'L', "Hallucination", Tech_Hallucination},
  {PlayCmdKind::Ability, 'R', "Archon Warp", Tech_Archon_Warp},
};

static const PlayButton kDarkTemplar[] = {
  {PlayCmdKind::Move, 'M', "Move", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::Attack, 'A', "Attack", 0},
  {PlayCmdKind::Patrol, 'P', "Patrol", 0},
  {PlayCmdKind::Hold, 'H', "Hold", 0},
  {PlayCmdKind::Ability, 'K', "Dark Archon Meld", Tech_Dark_Archon_Meld},
};

static const PlayButton kDarkArchon[] = {
  {PlayCmdKind::Move, 'M', "Move", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::Patrol, 'P', "Patrol", 0},
  {PlayCmdKind::Hold, 'H', "Hold", 0},
  {PlayCmdKind::Ability, 'F', "Feedback", Tech_Feedback},
  {PlayCmdKind::Ability, 'C', "Mind Control", Tech_Mind_Control},
  {PlayCmdKind::Ability, 'E', "Maelstrom", Tech_Maelstrom},
};

static const PlayButton kShuttle[] = {
  {PlayCmdKind::Move, 'M', "Move", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::Patrol, 'P', "Patrol", 0},
  {PlayCmdKind::Hold, 'H', "Hold", 0},
  {PlayCmdKind::Load, 'L', "Load", 0},
  {PlayCmdKind::UnloadAll, 'U', "Unload All", 0},
};

static const PlayButton kArbiter[] = {
  {PlayCmdKind::Move, 'M', "Move", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::Attack, 'A', "Attack", 0},
  {PlayCmdKind::Patrol, 'P', "Patrol", 0},
  {PlayCmdKind::Hold, 'H', "Hold", 0},
  {PlayCmdKind::Ability, 'R', "Recall", Tech_Recall},
  {PlayCmdKind::Ability, 'T', "Stasis", Tech_Stasis_Field},
};

static const PlayButton kCarrier[] = {
  {PlayCmdKind::Move, 'M', "Move", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::Attack, 'A', "Attack", 0},
  {PlayCmdKind::Patrol, 'P', "Patrol", 0},
  {PlayCmdKind::Hold, 'H', "Hold", 0},
  {PlayCmdKind::Train, 'I', "Interceptor", Protoss_Interceptor},
};

static const PlayButton kCorsair[] = {
  {PlayCmdKind::Move, 'M', "Move", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::Attack, 'A', "Attack", 0},
  {PlayCmdKind::Patrol, 'P', "Patrol", 0},
  {PlayCmdKind::Hold, 'H', "Hold", 0},
  {PlayCmdKind::Ability, 'D', "Disruption Web", Tech_Disruption_Web},
};

static const PlayButton kReaver[] = {
  {PlayCmdKind::Move, 'M', "Move", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::Attack, 'A', "Attack", 0},
  {PlayCmdKind::Patrol, 'P', "Patrol", 0},
  {PlayCmdKind::Hold, 'H', "Hold", 0},
  {PlayCmdKind::Train, 'C', "Scarab", Protoss_Scarab},
};

static const PlayButton kObserver[] = {
  {PlayCmdKind::Move, 'M', "Move", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::Patrol, 'P', "Patrol", 0},
  {PlayCmdKind::Hold, 'H', "Hold", 0},
};

static const PlayButton kNexus[] = {
  {PlayCmdKind::Train, 'E', "Probe", Protoss_Probe},
  {PlayCmdKind::Rally, 'R', "Rally", 0},
};

static const PlayButton kGateway[] = {
  {PlayCmdKind::Train, 'Z', "Zealot", Protoss_Zealot},
  {PlayCmdKind::Train, 'D', "Dragoon", Protoss_Dragoon},
  {PlayCmdKind::Train, 'T', "High Templar", Protoss_High_Templar},
  {PlayCmdKind::Train, 'K', "Dark Templar", Protoss_Dark_Templar},
  {PlayCmdKind::Rally, 'R', "Rally", 0},
};

static const PlayButton kRobotics[] = {
  {PlayCmdKind::Train, 'S', "Shuttle", Protoss_Shuttle},
  {PlayCmdKind::Train, 'V', "Reaver", Protoss_Reaver},
  {PlayCmdKind::Train, 'O', "Observer", Protoss_Observer},
  {PlayCmdKind::Rally, 'R', "Rally", 0},
};

static const PlayButton kStargate[] = {
  {PlayCmdKind::Train, 'S', "Scout", Protoss_Scout},
  {PlayCmdKind::Train, 'Q', "Corsair", Protoss_Corsair},
  {PlayCmdKind::Train, 'A', "Arbiter", Protoss_Arbiter},
  {PlayCmdKind::Train, 'C', "Carrier", Protoss_Carrier},
  {PlayCmdKind::Rally, 'R', "Rally", 0},
};

static const PlayButton kForge[] = {
  {PlayCmdKind::Upgrade, 'W', "Ground Weapons", Upg_Protoss_Ground_Weapons},
  {PlayCmdKind::Upgrade, 'A', "Ground Armor", Upg_Protoss_Ground_Armor},
  {PlayCmdKind::Upgrade, 'P', "Plasma Shields", Upg_Protoss_Plasma_Shields},
};

static const PlayButton kCyberCore[] = {
  {PlayCmdKind::Upgrade, 'A', "Air Weapons", Upg_Protoss_Air_Weapons},
  {PlayCmdKind::Upgrade, 'W', "Air Armor", Upg_Protoss_Air_Armor},
  {PlayCmdKind::Upgrade, 'S', "Singularity Charge", Upg_Singularity_Charge},
};

static const PlayButton kCitadel[] = {
  {PlayCmdKind::Upgrade, 'L', "Leg Enhancements", Upg_Leg_Enhancements},
};

static const PlayButton kArchives[] = {
  {PlayCmdKind::Research, 'T', "Psionic Storm", Tech_Psionic_Storm},
  {PlayCmdKind::Research, 'H', "Hallucination", Tech_Hallucination},
  {PlayCmdKind::Upgrade, 'K', "Khaydarin Amulet", Upg_Khaydarin_Amulet},
  {PlayCmdKind::Research, 'D', "Maelstrom", Tech_Maelstrom},
};

static const PlayButton kSupportBay[] = {
  {PlayCmdKind::Upgrade, 'S', "Scarab Damage", Upg_Scarab_Damage},
  {PlayCmdKind::Upgrade, 'C', "Reaver Capacity", Upg_Reaver_Capacity},
  {PlayCmdKind::Upgrade, 'G', "Gravitic Drive", Upg_Gravitic_Drive},
};

static const PlayButton kFleetBeacon[] = {
  {PlayCmdKind::Upgrade, 'C', "Carrier Capacity", Upg_Carrier_Capacity},
  {PlayCmdKind::Upgrade, 'A', "Apial Sensors", Upg_Apial_Sensors},
  {PlayCmdKind::Upgrade, 'G', "Gravitic Thrusters", Upg_Gravitic_Thrusters},
  {PlayCmdKind::Research, 'D', "Disruption Web", Tech_Disruption_Web},
};

static const PlayButton kTribunal[] = {
  {PlayCmdKind::Research, 'R', "Recall", Tech_Recall},
  {PlayCmdKind::Research, 'T', "Stasis", Tech_Stasis_Field},
  {PlayCmdKind::Upgrade, 'K', "Khaydarin Core", Upg_Khaydarin_Core},
};

static const PlayButton kObservatory[] = {
  {PlayCmdKind::Upgrade, 'S', "Sensor Array", Upg_Sensor_Array},
  {PlayCmdKind::Upgrade, 'G', "Gravitic Boosters", Upg_Gravitic_Boosters},
};

static const PlayButton kLarva[] = {
  {PlayCmdKind::Morph, 'D', "Drone", Zerg_Drone},
  {PlayCmdKind::Morph, 'Z', "Zergling", Zerg_Zergling},
  {PlayCmdKind::Morph, 'O', "Overlord", Zerg_Overlord},
  {PlayCmdKind::Morph, 'H', "Hydralisk", Zerg_Hydralisk},
  {PlayCmdKind::Morph, 'M', "Mutalisk", Zerg_Mutalisk},
  {PlayCmdKind::Morph, 'S', "Scourge", Zerg_Scourge},
  {PlayCmdKind::Morph, 'Q', "Queen", Zerg_Queen},
  {PlayCmdKind::Morph, 'U', "Ultralisk", Zerg_Ultralisk},
  {PlayCmdKind::Morph, 'F', "Defiler", Zerg_Defiler},
};

static const PlayButton kDrone[] = {
  {PlayCmdKind::Move, 'M', "Move", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::Attack, 'A', "Attack", 0},
  {PlayCmdKind::Patrol, 'P', "Patrol", 0},
  {PlayCmdKind::Hold, 'H', "Hold", 0},
  {PlayCmdKind::Gather, 'G', "Gather", 0},
  {PlayCmdKind::ReturnCargo, 'C', "Return Cargo", 0},
  {PlayCmdKind::BuildBasic, 'B', "Build", 0},
  {PlayCmdKind::Burrow, 'U', "Burrow", Tech_Burrowing},
};

static const PlayButton kZergling[] = {
  {PlayCmdKind::Move, 'M', "Move", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::Attack, 'A', "Attack", 0},
  {PlayCmdKind::Patrol, 'P', "Patrol", 0},
  {PlayCmdKind::Hold, 'H', "Hold", 0},
  {PlayCmdKind::Burrow, 'U', "Burrow", Tech_Burrowing},
};

static const PlayButton kHydralisk[] = {
  {PlayCmdKind::Move, 'M', "Move", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::Attack, 'A', "Attack", 0},
  {PlayCmdKind::Patrol, 'P', "Patrol", 0},
  {PlayCmdKind::Hold, 'H', "Hold", 0},
  {PlayCmdKind::Burrow, 'U', "Burrow", Tech_Burrowing},
  {PlayCmdKind::Morph, 'L', "Lurker", Zerg_Lurker_Egg},
};

static const PlayButton kOverlord[] = {
  {PlayCmdKind::Move, 'M', "Move", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::Patrol, 'P', "Patrol", 0},
  {PlayCmdKind::Hold, 'H', "Hold", 0},
  {PlayCmdKind::Load, 'L', "Load", 0},
  {PlayCmdKind::UnloadAll, 'U', "Unload All", 0},
};

static const PlayButton kMutalisk[] = {
  {PlayCmdKind::Move, 'M', "Move", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::Attack, 'A', "Attack", 0},
  {PlayCmdKind::Patrol, 'P', "Patrol", 0},
  {PlayCmdKind::Hold, 'H', "Hold", 0},
  {PlayCmdKind::Morph, 'G', "Guardian", Zerg_Guardian},
  {PlayCmdKind::Morph, 'D', "Devourer", Zerg_Devourer},
};

static const PlayButton kQueen[] = {
  {PlayCmdKind::Move, 'M', "Move", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::Patrol, 'P', "Patrol", 0},
  {PlayCmdKind::Hold, 'H', "Hold", 0},
  {PlayCmdKind::Ability, 'I', "Infest", Tech_Infestation},
  {PlayCmdKind::Ability, 'B', "Spawn Broodling", Tech_Spawn_Broodlings},
  {PlayCmdKind::Ability, 'E', "Ensnare", Tech_Ensnare},
  {PlayCmdKind::Ability, 'C', "Parasite", Tech_Parasite},
};

static const PlayButton kDefiler[] = {
  {PlayCmdKind::Move, 'M', "Move", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::Patrol, 'P', "Patrol", 0},
  {PlayCmdKind::Hold, 'H', "Hold", 0},
  {PlayCmdKind::Ability, 'C', "Consume", Tech_Consume},
  {PlayCmdKind::Ability, 'E', "Plague", Tech_Plague},
  {PlayCmdKind::Ability, 'D', "Dark Swarm", Tech_Dark_Swarm},
  {PlayCmdKind::Burrow, 'U', "Burrow", Tech_Burrowing},
};

static const PlayButton kLurker[] = {
  {PlayCmdKind::Move, 'M', "Move", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::Attack, 'A', "Attack", 0},
  {PlayCmdKind::Patrol, 'P', "Patrol", 0},
  {PlayCmdKind::Hold, 'H', "Hold", 0},
  {PlayCmdKind::Burrow, 'U', "Burrow", Tech_Burrowing},
};

static const PlayButton kInfestedTerran[] = {
  {PlayCmdKind::Move, 'M', "Move", 0},
  {PlayCmdKind::Stop, 'S', "Stop", 0},
  {PlayCmdKind::Attack, 'A', "Attack", 0},
  {PlayCmdKind::Patrol, 'P', "Patrol", 0},
  {PlayCmdKind::Hold, 'H', "Hold", 0},
  {PlayCmdKind::Burrow, 'U', "Burrow", Tech_Burrowing},
};

static const PlayButton kHatchery[] = {
  {PlayCmdKind::SelectLarva, 'S', "Select Larva", 0},
  {PlayCmdKind::Rally, 'R', "Rally", 0},
  {PlayCmdKind::Research, 'B', "Burrow", Tech_Burrowing},
  {PlayCmdKind::Upgrade, 'V', "Ventral Sacs", Upg_Ventral_Sacs},
  {PlayCmdKind::Upgrade, 'A', "Antennae", Upg_Antennae},
  {PlayCmdKind::Upgrade, 'P', "Pneumatized Carapace", Upg_Pneumatized_Carapace},
  {PlayCmdKind::Morph, 'L', "Lair", Zerg_Lair},
};

static const PlayButton kLair[] = {
  {PlayCmdKind::SelectLarva, 'S', "Select Larva", 0},
  {PlayCmdKind::Rally, 'R', "Rally", 0},
  {PlayCmdKind::Research, 'B', "Burrow", Tech_Burrowing},
  {PlayCmdKind::Upgrade, 'V', "Ventral Sacs", Upg_Ventral_Sacs},
  {PlayCmdKind::Upgrade, 'A', "Antennae", Upg_Antennae},
  {PlayCmdKind::Upgrade, 'P', "Pneumatized Carapace", Upg_Pneumatized_Carapace},
  {PlayCmdKind::Morph, 'H', "Hive", Zerg_Hive},
};

static const PlayButton kHive[] = {
  {PlayCmdKind::SelectLarva, 'S', "Select Larva", 0},
  {PlayCmdKind::Rally, 'R', "Rally", 0},
  {PlayCmdKind::Research, 'B', "Burrow", Tech_Burrowing},
  {PlayCmdKind::Upgrade, 'V', "Ventral Sacs", Upg_Ventral_Sacs},
  {PlayCmdKind::Upgrade, 'A', "Antennae", Upg_Antennae},
  {PlayCmdKind::Upgrade, 'P', "Pneumatized Carapace", Upg_Pneumatized_Carapace},
};

static const PlayButton kInfestedCC[] = {
  {PlayCmdKind::Train, 'F', "Infested Terran", Zerg_Infested_Terran},
  {PlayCmdKind::Rally, 'R', "Rally", 0},
};

static const PlayButton kNydus[] = {
  {PlayCmdKind::Other, 'N', "Nydus Exit", 0},
};

static const PlayButton kHydraliskDen[] = {
  {PlayCmdKind::Upgrade, 'M', "Muscular Augments", Upg_Muscular_Augments},
  {PlayCmdKind::Upgrade, 'G', "Grooved Spines", Upg_Grooved_Spines},
  {PlayCmdKind::Research, 'L', "Lurker Aspect", Tech_Lurker_Aspect},
};

static const PlayButton kDefilerMound[] = {
  {PlayCmdKind::Research, 'E', "Consume", Tech_Consume},
  {PlayCmdKind::Upgrade, 'G', "Metasynaptic Node", Upg_Metasynaptic_Node},
  {PlayCmdKind::Research, 'P', "Plague", Tech_Plague},
};

static const PlayButton kGreaterSpire[] = {
  {PlayCmdKind::Upgrade, 'A', "Flyer Attacks", Upg_Zerg_Flyer_Attacks},
  {PlayCmdKind::Upgrade, 'C', "Flyer Carapace", Upg_Zerg_Flyer_Carapace},
};

static const PlayButton kQueensNest[] = {
  {PlayCmdKind::Upgrade, 'G', "Gamete Meiosis", Upg_Gamete_Meiosis},
  {PlayCmdKind::Research, 'E', "Ensnare", Tech_Ensnare},
  {PlayCmdKind::Research, 'P', "Parasite", Tech_Parasite},
  {PlayCmdKind::Research, 'B', "Spawn Broodling", Tech_Spawn_Broodlings},
};

static const PlayButton kEvolutionChamber[] = {
  {PlayCmdKind::Upgrade, 'M', "Melee Attacks", Upg_Zerg_Melee_Attacks},
  {PlayCmdKind::Upgrade, 'A', "Carapace", Upg_Zerg_Carapace},
  {PlayCmdKind::Upgrade, 'S', "Missile Attacks", Upg_Zerg_Missile_Attacks},
};

static const PlayButton kUltraliskCavern[] = {
  {PlayCmdKind::Upgrade, 'A', "Anabolic Synthesis", Upg_Anabolic_Synthesis},
  {PlayCmdKind::Upgrade, 'C', "Chitinous Plating", Upg_Chitinous_Plating},
};

static const PlayButton kSpire[] = {
  {PlayCmdKind::Upgrade, 'A', "Flyer Attacks", Upg_Zerg_Flyer_Attacks},
  {PlayCmdKind::Upgrade, 'C', "Flyer Carapace", Upg_Zerg_Flyer_Carapace},
  {PlayCmdKind::Morph, 'G', "Greater Spire", Zerg_Greater_Spire},
};

static const PlayButton kSpawningPool[] = {
  {PlayCmdKind::Upgrade, 'M', "Metabolic Boost", Upg_Metabolic_Boost},
  {PlayCmdKind::Upgrade, 'A', "Adrenal Glands", Upg_Adrenal_Glands},
};

static const PlayButton kCreepColony[] = {
  {PlayCmdKind::Morph, 'S', "Sunken Colony", Zerg_Sunken_Colony},
  {PlayCmdKind::Morph, 'O', "Spore Colony", Zerg_Spore_Colony},
};

static const PlayButton kSCVBuildBasic[] = {
  {PlayCmdKind::Other, 'C', "Command Center", Terran_Command_Center},
  {PlayCmdKind::Other, 'S', "Supply Depot", Terran_Supply_Depot},
  {PlayCmdKind::Other, 'R', "Refinery", Terran_Refinery},
  {PlayCmdKind::Other, 'B', "Barracks", Terran_Barracks},
  {PlayCmdKind::Other, 'E', "Engineering Bay", Terran_Engineering_Bay},
  {PlayCmdKind::Other, 'T', "Missile Turret", Terran_Missile_Turret},
  {PlayCmdKind::Other, 'A', "Academy", Terran_Academy},
  {PlayCmdKind::Other, 'U', "Bunker", Terran_Bunker},
};

static const PlayButton kSCVBuildAdvanced[] = {
  {PlayCmdKind::Other, 'F', "Factory", Terran_Factory},
  {PlayCmdKind::Other, 'S', "Starport", Terran_Starport},
  {PlayCmdKind::Other, 'I', "Science Facility", Terran_Science_Facility},
  {PlayCmdKind::Other, 'A', "Armory", Terran_Armory},
};

static const PlayButton kProbeBuildBasic[] = {
  {PlayCmdKind::Other, 'N', "Nexus", Protoss_Nexus},
  {PlayCmdKind::Other, 'P', "Pylon", Protoss_Pylon},
  {PlayCmdKind::Other, 'A', "Assimilator", Protoss_Assimilator},
  {PlayCmdKind::Other, 'G', "Gateway", Protoss_Gateway},
  {PlayCmdKind::Other, 'F', "Forge", Protoss_Forge},
  {PlayCmdKind::Other, 'C', "Photon Cannon", Protoss_Photon_Cannon},
  {PlayCmdKind::Other, 'Y', "Cybernetics Core", Protoss_Cybernetics_Core},
};

static const PlayButton kProbeBuildAdvanced[] = {
  {PlayCmdKind::Other, 'R', "Robotics Facility", Protoss_Robotics_Facility},
  {PlayCmdKind::Other, 'S', "Stargate", Protoss_Stargate},
  {PlayCmdKind::Other, 'C', "Citadel of Adun", Protoss_Citadel_of_Adun},
  {PlayCmdKind::Other, 'T', "Templar Archives", Protoss_Templar_Archives},
  {PlayCmdKind::Other, 'B', "Robotics Support Bay", Protoss_Robotics_Support_Bay},
  {PlayCmdKind::Other, 'O', "Observatory", Protoss_Observatory},
  {PlayCmdKind::Other, 'F', "Fleet Beacon", Protoss_Fleet_Beacon},
  {PlayCmdKind::Other, 'A', "Arbiter Tribunal", Protoss_Arbiter_Tribunal},
};

static const PlayButton kDroneBuildBasic[] = {
  {PlayCmdKind::Other, 'H', "Hatchery", Zerg_Hatchery},
  {PlayCmdKind::Other, 'E', "Extractor", Zerg_Extractor},
  {PlayCmdKind::Other, 'C', "Creep Colony", Zerg_Creep_Colony},
  {PlayCmdKind::Other, 'S', "Spawning Pool", Zerg_Spawning_Pool},
  {PlayCmdKind::Other, 'V', "Evolution Chamber", Zerg_Evolution_Chamber},
  {PlayCmdKind::Other, 'D', "Hydralisk Den", Zerg_Hydralisk_Den},
  {PlayCmdKind::Other, 'I', "Spire", Zerg_Spire},
  {PlayCmdKind::Other, 'Q', "Queen's Nest", Zerg_Queens_Nest},
  {PlayCmdKind::Other, 'N', "Nydus Canal", Zerg_Nydus_Canal},
  {PlayCmdKind::Other, 'U', "Ultralisk Cavern", Zerg_Ultralisk_Cavern},
  {PlayCmdKind::Other, 'F', "Defiler Mound", Zerg_Defiler_Mound},
};

struct Card {
  int unit_type;
  const PlayButton* buttons;
  int count;
};

static const Card kCards[] = {
  {Terran_Marine, kMarine, N_ELEMS(kMarine)},
  {Terran_Ghost, kGhost, N_ELEMS(kGhost)},
  {Terran_Vulture, kVulture, N_ELEMS(kVulture)},
  {Terran_Goliath, kBasicArmy, N_ELEMS(kBasicArmy)},
  {Terran_Siege_Tank_Tank_Mode, kSiegeTank, N_ELEMS(kSiegeTank)},
  {Terran_SCV, kSCV, N_ELEMS(kSCV)},
  {Terran_Wraith, kWraith, N_ELEMS(kWraith)},
  {Terran_Science_Vessel, kScienceVessel, N_ELEMS(kScienceVessel)},
  {Terran_Dropship, kDropship, N_ELEMS(kDropship)},
  {Terran_Battlecruiser, kBattlecruiser, N_ELEMS(kBattlecruiser)},
  {Terran_Siege_Tank_Siege_Mode, kSiegeTankSieged, N_ELEMS(kSiegeTankSieged)},
  {Terran_Firebat, kFirebat, N_ELEMS(kFirebat)},
  {Terran_Medic, kMedic, N_ELEMS(kMedic)},
  {Zerg_Larva, kLarva, N_ELEMS(kLarva)},
  {Zerg_Zergling, kZergling, N_ELEMS(kZergling)},
  {Zerg_Hydralisk, kHydralisk, N_ELEMS(kHydralisk)},
  {Zerg_Ultralisk, kBasicArmy, N_ELEMS(kBasicArmy)},
  {Zerg_Drone, kDrone, N_ELEMS(kDrone)},
  {Zerg_Overlord, kOverlord, N_ELEMS(kOverlord)},
  {Zerg_Mutalisk, kMutalisk, N_ELEMS(kMutalisk)},
  {Zerg_Guardian, kBasicArmy, N_ELEMS(kBasicArmy)},
  {Zerg_Queen, kQueen, N_ELEMS(kQueen)},
  {Zerg_Defiler, kDefiler, N_ELEMS(kDefiler)},
  {Zerg_Scourge, kBasicArmy, N_ELEMS(kBasicArmy)},
  {Zerg_Infested_Terran, kInfestedTerran, N_ELEMS(kInfestedTerran)},
  {Terran_Valkyrie, kBasicArmy, N_ELEMS(kBasicArmy)},
  {Protoss_Corsair, kCorsair, N_ELEMS(kCorsair)},
  {Protoss_Dark_Templar, kDarkTemplar, N_ELEMS(kDarkTemplar)},
  {Zerg_Devourer, kBasicArmy, N_ELEMS(kBasicArmy)},
  {Protoss_Dark_Archon, kDarkArchon, N_ELEMS(kDarkArchon)},
  {Protoss_Probe, kProbe, N_ELEMS(kProbe)},
  {Protoss_Zealot, kBasicArmy, N_ELEMS(kBasicArmy)},
  {Protoss_Dragoon, kBasicArmy, N_ELEMS(kBasicArmy)},
  {Protoss_High_Templar, kHighTemplar, N_ELEMS(kHighTemplar)},
  {Protoss_Archon, kBasicArmy, N_ELEMS(kBasicArmy)},
  {Protoss_Shuttle, kShuttle, N_ELEMS(kShuttle)},
  {Protoss_Scout, kBasicArmy, N_ELEMS(kBasicArmy)},
  {Protoss_Arbiter, kArbiter, N_ELEMS(kArbiter)},
  {Protoss_Carrier, kCarrier, N_ELEMS(kCarrier)},
  {Protoss_Reaver, kReaver, N_ELEMS(kReaver)},
  {Protoss_Observer, kObserver, N_ELEMS(kObserver)},
  {Zerg_Lurker, kLurker, N_ELEMS(kLurker)},
  {Terran_Command_Center, kCommandCenter, N_ELEMS(kCommandCenter)},
  {Terran_Comsat_Station, kComsat, N_ELEMS(kComsat)},
  {Terran_Nuclear_Silo, kNuclearSilo, N_ELEMS(kNuclearSilo)},
  {Terran_Barracks, kBarracks, N_ELEMS(kBarracks)},
  {Terran_Academy, kAcademy, N_ELEMS(kAcademy)},
  {Terran_Factory, kFactory, N_ELEMS(kFactory)},
  {Terran_Starport, kStarport, N_ELEMS(kStarport)},
  {Terran_Control_Tower, kControlTower, N_ELEMS(kControlTower)},
  {Terran_Science_Facility, kScienceFacility, N_ELEMS(kScienceFacility)},
  {Terran_Covert_Ops, kCovertOps, N_ELEMS(kCovertOps)},
  {Terran_Physics_Lab, kPhysicsLab, N_ELEMS(kPhysicsLab)},
  {Terran_Machine_Shop, kMachineShop, N_ELEMS(kMachineShop)},
  {Terran_Engineering_Bay, kEngineeringBay, N_ELEMS(kEngineeringBay)},
  {Terran_Armory, kArmory, N_ELEMS(kArmory)},
  {Terran_Missile_Turret, kAttackStop, N_ELEMS(kAttackStop)},
  {Terran_Bunker, kBunker, N_ELEMS(kBunker)},
  {Zerg_Infested_Command_Center, kInfestedCC, N_ELEMS(kInfestedCC)},
  {Zerg_Hatchery, kHatchery, N_ELEMS(kHatchery)},
  {Zerg_Lair, kLair, N_ELEMS(kLair)},
  {Zerg_Hive, kHive, N_ELEMS(kHive)},
  {Zerg_Nydus_Canal, kNydus, N_ELEMS(kNydus)},
  {Zerg_Hydralisk_Den, kHydraliskDen, N_ELEMS(kHydraliskDen)},
  {Zerg_Defiler_Mound, kDefilerMound, N_ELEMS(kDefilerMound)},
  {Zerg_Greater_Spire, kGreaterSpire, N_ELEMS(kGreaterSpire)},
  {Zerg_Queens_Nest, kQueensNest, N_ELEMS(kQueensNest)},
  {Zerg_Evolution_Chamber, kEvolutionChamber, N_ELEMS(kEvolutionChamber)},
  {Zerg_Ultralisk_Cavern, kUltraliskCavern, N_ELEMS(kUltraliskCavern)},
  {Zerg_Spire, kSpire, N_ELEMS(kSpire)},
  {Zerg_Spawning_Pool, kSpawningPool, N_ELEMS(kSpawningPool)},
  {Zerg_Creep_Colony, kCreepColony, N_ELEMS(kCreepColony)},
  {Zerg_Spore_Colony, kAttackStop, N_ELEMS(kAttackStop)},
  {Zerg_Sunken_Colony, kAttackStop, N_ELEMS(kAttackStop)},
  {Protoss_Nexus, kNexus, N_ELEMS(kNexus)},
  {Protoss_Robotics_Facility, kRobotics, N_ELEMS(kRobotics)},
  {Protoss_Observatory, kObservatory, N_ELEMS(kObservatory)},
  {Protoss_Gateway, kGateway, N_ELEMS(kGateway)},
  {Protoss_Photon_Cannon, kAttackStop, N_ELEMS(kAttackStop)},
  {Protoss_Citadel_of_Adun, kCitadel, N_ELEMS(kCitadel)},
  {Protoss_Cybernetics_Core, kCyberCore, N_ELEMS(kCyberCore)},
  {Protoss_Templar_Archives, kArchives, N_ELEMS(kArchives)},
  {Protoss_Forge, kForge, N_ELEMS(kForge)},
  {Protoss_Stargate, kStargate, N_ELEMS(kStargate)},
  {Protoss_Fleet_Beacon, kFleetBeacon, N_ELEMS(kFleetBeacon)},
  {Protoss_Arbiter_Tribunal, kTribunal, N_ELEMS(kTribunal)},
  {Protoss_Robotics_Support_Bay, kSupportBay, N_ELEMS(kSupportBay)},
};

const Card* find_card(int unitTypeId) {
  for (int i = 0; i < N_ELEMS(kCards); ++i) {
    if (kCards[i].unit_type == unitTypeId) {
      return &kCards[i];
    }
  }
  return nullptr;
}

int copy_buttons(const PlayButton* src, int n, PlayButton* out, int cap) {
  if (src == nullptr || n <= 0) {
    return 0;
  }
  if (out == nullptr) {
    return n;
  }
  if (cap < 0) {
    cap = 0;
  }
  if (n > cap) {
    n = cap;
  }
  for (int i = 0; i < n; ++i) {
    out[i] = src[i];
  }
  return n;
}

const PlayButton* find_hotkey(const PlayButton* src, int n, char hotkey) {
  if (src == nullptr) {
    return nullptr;
  }
  const char key = norm_letter(hotkey);
  for (int i = 0; i < n; ++i) {
    if (norm_letter(src[i].hotkey) == key) {
      return &src[i];
    }
  }
  return nullptr;
}

void build_menu_for(int workerTypeId, int advanced, const PlayButton** src, int* n) {
  *src = nullptr;
  *n = 0;
  if (workerTypeId == Terran_SCV) {
    if (advanced) {
      *src = kSCVBuildAdvanced;
      *n = N_ELEMS(kSCVBuildAdvanced);
    } else {
      *src = kSCVBuildBasic;
      *n = N_ELEMS(kSCVBuildBasic);
    }
  } else if (workerTypeId == Protoss_Probe) {
    if (advanced) {
      *src = kProbeBuildAdvanced;
      *n = N_ELEMS(kProbeBuildAdvanced);
    } else {
      *src = kProbeBuildBasic;
      *n = N_ELEMS(kProbeBuildBasic);
    }
  } else if (workerTypeId == Zerg_Drone) {
    if (!advanced) {
      *src = kDroneBuildBasic;
      *n = N_ELEMS(kDroneBuildBasic);
    }
  }
}

#undef N_ELEMS

}  // namespace

int play_buttons_for(int unitTypeId, PlayButton* out, int cap) {
  const Card* c = find_card(unitTypeId);
  if (c == nullptr) {
    return 0;
  }
  return copy_buttons(c->buttons, c->count, out, cap);
}

const PlayButton* play_button_for_hotkey(int unitTypeId, char hotkey) {
  const Card* c = find_card(unitTypeId);
  if (c == nullptr) {
    return nullptr;
  }
  return find_hotkey(c->buttons, c->count, hotkey);
}

bool play_is_targeting(PlayCmdKind k) {
  switch (k) {
    case PlayCmdKind::Move:
    case PlayCmdKind::Attack:
    case PlayCmdKind::Patrol:
    case PlayCmdKind::Gather:
    case PlayCmdKind::Repair:
    case PlayCmdKind::Rally:
    case PlayCmdKind::Load:
    case PlayCmdKind::Ability:
      return true;
    default:
      return false;
  }
}

int play_build_buttons_for(int workerTypeId, int advanced, PlayButton* out, int cap) {
  const PlayButton* src = nullptr;
  int n = 0;
  build_menu_for(workerTypeId, advanced, &src, &n);
  return copy_buttons(src, n, out, cap);
}

const PlayButton* play_build_button_for_hotkey(int workerTypeId, int advanced, char hotkey) {
  const PlayButton* src = nullptr;
  int n = 0;
  build_menu_for(workerTypeId, advanced, &src, &n);
  return find_hotkey(src, n, hotkey);
}

const char* play_unit_type_label(int unitTypeId) {
  switch (unitTypeId) {
    case Terran_Marine:
      return "마린";
    case Terran_Ghost:
      return "고스트";
    case Terran_Vulture:
      return "벌처";
    case Terran_Goliath:
      return "골리앗";
    case Terran_Siege_Tank_Tank_Mode:
    case Terran_Siege_Tank_Siege_Mode:
      return "시즈 탱크";
    case Terran_SCV:
      return "SCV";
    case Terran_Wraith:
      return "레이스";
    case Terran_Science_Vessel:
      return "사이언스 베슬";
    case Terran_Dropship:
      return "드랍쉽";
    case Terran_Battlecruiser:
      return "배틀크루저";
    case Terran_Firebat:
      return "파이어뱃";
    case Terran_Medic:
      return "메딕";
    case Terran_Valkyrie:
      return "발키리";
    case Terran_Command_Center:
      return "커맨드 센터";
    case Terran_Comsat_Station:
      return "컴셋";
    case Terran_Nuclear_Silo:
      return "핵 사일로";
    case Terran_Supply_Depot:
      return "서플라이 디포";
    case Terran_Refinery:
      return "리파이너리";
    case Terran_Barracks:
      return "배럭";
    case Terran_Academy:
      return "아카데미";
    case Terran_Factory:
      return "팩토리";
    case Terran_Starport:
      return "스타포트";
    case Terran_Control_Tower:
      return "컨트롤 타워";
    case Terran_Science_Facility:
      return "사이언스 퍼실리티";
    case Terran_Covert_Ops:
      return "코버트 옵스";
    case Terran_Physics_Lab:
      return "피직스 랩";
    case Terran_Machine_Shop:
      return "머신샵";
    case Terran_Engineering_Bay:
      return "엔지니어링 베이";
    case Terran_Armory:
      return "아머리";
    case Terran_Missile_Turret:
      return "미사일 터렛";
    case Terran_Bunker:
      return "벙커";
    case Zerg_Larva:
      return "라바";
    case Zerg_Zergling:
      return "저글링";
    case Zerg_Hydralisk:
      return "히드라리스크";
    case Zerg_Ultralisk:
      return "울트라리스크";
    case Zerg_Drone:
      return "드론";
    case Zerg_Overlord:
      return "오버로드";
    case Zerg_Mutalisk:
      return "뮤탈리스크";
    case Zerg_Guardian:
      return "가디언";
    case Zerg_Queen:
      return "퀸";
    case Zerg_Defiler:
      return "디파일러";
    case Zerg_Scourge:
      return "스커지";
    case Zerg_Infested_Terran:
      return "인페스티드 테란";
    case Zerg_Devourer:
      return "디바우러";
    case Zerg_Lurker:
      return "럴커";
    case Zerg_Hatchery:
      return "해처리";
    case Zerg_Lair:
      return "레어";
    case Zerg_Hive:
      return "하이브";
    case Zerg_Nydus_Canal:
      return "나이더스 카날";
    case Zerg_Hydralisk_Den:
      return "히드라리스크 덴";
    case Zerg_Defiler_Mound:
      return "디파일러 마운드";
    case Zerg_Greater_Spire:
      return "그레이터 스파이어";
    case Zerg_Queens_Nest:
      return "퀸즈 네스트";
    case Zerg_Evolution_Chamber:
      return "에볼루션 챔버";
    case Zerg_Ultralisk_Cavern:
      return "울트라리스크 캐번";
    case Zerg_Spire:
      return "스파이어";
    case Zerg_Spawning_Pool:
      return "스포닝 풀";
    case Zerg_Creep_Colony:
      return "크립 콜로니";
    case Zerg_Spore_Colony:
      return "스포어 콜로니";
    case Zerg_Sunken_Colony:
      return "성큰 콜로니";
    case Zerg_Extractor:
      return "익스트랙터";
    case Protoss_Corsair:
      return "커세어";
    case Protoss_Dark_Templar:
      return "다크 템플러";
    case Protoss_Dark_Archon:
      return "다크 아칸";
    case Protoss_Probe:
      return "프로브";
    case Protoss_Zealot:
      return "질럿";
    case Protoss_Dragoon:
      return "드라군";
    case Protoss_High_Templar:
      return "하이 템플러";
    case Protoss_Archon:
      return "아칸";
    case Protoss_Shuttle:
      return "셔틀";
    case Protoss_Scout:
      return "스카웃";
    case Protoss_Arbiter:
      return "아비터";
    case Protoss_Carrier:
      return "캐리어";
    case Protoss_Interceptor:
      return "인터셉터";
    case Protoss_Reaver:
      return "리버";
    case Protoss_Observer:
      return "옵저버";
    case Protoss_Nexus:
      return "넥서스";
    case Protoss_Robotics_Facility:
      return "로보틱스 퍼실리티";
    case Protoss_Pylon:
      return "파일런";
    case Protoss_Assimilator:
      return "어시밀레이터";
    case Protoss_Observatory:
      return "옵저버토리";
    case Protoss_Gateway:
      return "게이트웨이";
    case Protoss_Photon_Cannon:
      return "포톤 캐논";
    case Protoss_Citadel_of_Adun:
      return "시타델 오브 아둔";
    case Protoss_Cybernetics_Core:
      return "사이버네틱스 코어";
    case Protoss_Templar_Archives:
      return "템플러 아카이브";
    case Protoss_Forge:
      return "포지";
    case Protoss_Stargate:
      return "스타게이트";
    case Protoss_Fleet_Beacon:
      return "플릿 비콘";
    case Protoss_Arbiter_Tribunal:
      return "아비터 트리뷰널";
    case Protoss_Robotics_Support_Bay:
      return "로보틱스 서포트 베이";
    case Protoss_Shield_Battery:
      return "실드 배터리";
    default:
      return "유닛";
  }
}
