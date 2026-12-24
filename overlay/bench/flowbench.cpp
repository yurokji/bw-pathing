// flowbench: run the engine without BWAPI or a window and compare the two
// follow modes (0 = original, 1 = flow) on the same scripted orders.
//
//   flowbench <mpq_dir> <maps_dir> [--maps a,b,..] [--scen a,b,..] [--seeds N]
//             [--modes 0,1] [--csv out.csv] [--trace dir] [--quick]
//
// Every scenario is built from the map's own start locations, so the same
// script runs on any melee map.

#include "bwgame.h"
#include "actions.h"
#ifdef FLOWSHOT
#include "ui.h"
#undef near
#undef far
#undef small
#undef min
#undef max
#endif

#include <array>
#include <chrono>
#include <filesystem>
#include <map>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#ifdef _WIN32
#include <x86intrin.h>
extern "C" __declspec(dllimport) void* __stdcall GetCurrentThread(void);
extern "C" __declspec(dllimport) int __stdcall QueryThreadCycleTime(void*, unsigned long long*);
#endif

using namespace bwgame;

#ifdef FLOWSHOT
namespace bwgame {
namespace ui {
void log_str(a_string str) { std::fprintf(stderr, "%s", str.c_str()); }
void fatal_error_str(a_string str) { bwgame::error("%s", str); }
}
}
#endif

namespace {

#ifdef FLOWSHOT
#include "flowshot.inl"
std::string g_shot_mpq;
#endif

// Milliseconds of processor time this thread has used. A wall clock also
// counts the time in which other programs had the processor: with a browser
// and a virus scanner running, frames of either mode came out at up to ten
// times their cost. (Elsewhere than on Windows: the wall clock.)
double thread_ms() {
#ifdef _WIN32
	static const double per_ms = [] {
		const auto t0 = std::chrono::steady_clock::now();
		const unsigned long long c0 = __rdtsc();
		double ms = 0;
		while (ms < 50) ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
		return (double)(__rdtsc() - c0) / ms;
	}();
	unsigned long long c = 0;
	QueryThreadCycleTime(GetCurrentThread(), &c);
	return (double)c / per_ms;
#else
	return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
#endif
}

struct BenchSquad {
	UnitTypes type = UnitTypes::Protoss_Dragoon;
	int n = 12;
	int from = 0;  // index into the usable start list
	int slot = 0;  // which spawn block around that start
	int owner = 0; // the player it belongs to
	std::vector<unit_t*> units;
};

struct BenchOrder {
	int frame = 0;
	int squad = 0;
	int to = 0;      // index into the usable start list, -1 = map center, or -2 = the spot a few steps from where the first squad stands (BenchScenario::nudge)
	int final = 1;   // arrival is measured against the last order of a squad
	int kind = 0;    // 0 move (right click), 1 attack-move, 2 patrol, 3 stop, 4 move added to the queue (shift)
	int after_guards = -1;  // >= 0: given this many frames after a lone unit would have reached the guards
};

struct BenchScenario {
	const char* name = "";
	std::vector<BenchSquad> squads;
	std::vector<BenchOrder> orders;
	int min_starts = 2;
	int bystanders = 0;  // idle units standing on the first squad's route
	int builds = 0;      // buildings that go up on that route while the squads walk
	int plug = 0;        // standing units close that route completely, and walk on this many frames after a lone unit would have reached them (0 = none)
	int plug_owner = 0;  //   ... and the player they belong to
	bool extra = false;  // not part of the comparison table: run only when named
	const char* group = "base";  // base, versus, large, units, orders, stress
	int players = 1;         // 2: some squads belong to a second player
	bool allied = true;      // the two players: allied (nobody shoots) or at war
	int bystander_owner = 0;
	int build_owner = 0;
	int guards = 0;          // player 1's zealots standing on the road halfway, at war with player 0
	int spam = 0;            // this many frames of orders, one every third frame, before the scripted ones
	int nudge = 0;           // orders to -2 go to a spot this many pixels from where the first squad stands
	bool round_trip = false; // patrol: a unit has arrived when it is back where it set out
	// The mode's way of walking starts with the last order: before it both
	// runs walk the original way, so that the order finds the same units in
	// the same places. For an order that sends units back: a mode that walks
	// faster would be further from home when it comes.
	bool same_first_leg = false;
	// Pair checks (flow only, see run_check): things of player 1 that player 0
	// may or may not know of. 1 buildings, 2 standing units, 3 cloaked units on
	// the road (the control run has them far from it); 4 standing units, idle
	// or holding position; 5 standing and walking units whose flow fields are
	// left alone or overwritten with noise every frame.
	int marker = 0;
};

struct BenchOpts {
	int variant = 0;    // pair checks: 0 = the case, 1 = the control
	bool hash = false;  // keep a hash of player 0's units for every frame
	int snapshot = -1;  // the frame after which the game goes on in a copy of the state (a saved game loaded)
	bool cold = false;  //   ... without the grids and fields of the flow mode: it has to work them out again
};

struct BenchBuild {
	int frame = 0;
	xy pos{};
	unit_t* unit = nullptr;
	int placed = -1;  // the frame it went up
};

struct BenchResult {
	std::string map;
	std::string scen;
	int mode = 0;
	int seed = 0;
	int units = 0;
	int arrived = 0;
	int makespan = 0;      // frame the last unit arrived (tmax if any failed)
	double mean_arrival = 0;
	double stop_ratio = 0;
	int settle = 0;        // frame every unit is idle
	double ms_avg = 0;
	double ms_max = 0;
	double ms_max_run = 0;  // slowest frame after the first second (first-use precomputation is before it)
	bool ok = false;
	std::string skip;
	int dead = 0;            // units that died on the way
	std::vector<uint64_t> hash;  // BenchOpts::hash: positions and headings of player 0's units after each frame
	int first_seen = -1;     // first frame at whose end player 0 saw a unit or building of player 1
	int first_touch = -1;    // first frame a unit of player 0 walked into a unit its player cannot see
	int marker_unseen = 0;   // marker units player 0 could not see when the run ended
	long long overlap = 0, terrain = 0;  // rule audit of this run
	// Up to the frame the last unit arrived (or the end of the run):
	int clicks = 0;          // orders given again (FLOWBENCH_RECLICK), of up to twelve units each
	long long finds = 0;     // original: times a unit had a path looked for
	long long nodes = 0;     //   ... and the nodes those searches opened
	int fields = 0;          // flow: searches over the whole map (shared by all who go the same way)
	int locals = 0;          //   ... and searches of the window around a unit
	double ms_total = 0;     // thread time of all those frames
	int foreign_push = 0;    // unit-frames a unit held a request to make way from another player's unit
};

// FLOWBENCH_RECLICK=<who>:<frames>: a player who keeps clicking. Every so many
// frames after the last order, that order is given again to the units that
// have not arrived: "all" of them, or the "stuck" ones, which are those that
// got no further since the last look than a quarter of what they can walk in
// that time (standing, or going round in circles).
struct BenchReclick {
	int who = 0;  // 0 nobody, 1 all, 2 stuck
	int every = 0;
};
const BenchReclick kReclick = [] {
	BenchReclick r;
	const char* e = std::getenv("FLOWBENCH_RECLICK");
	const char* c = e ? std::strchr(e, ':') : nullptr;
	if (!c) return r;
	r.every = std::atoi(c + 1);
	const std::string who(e, c);
	if (r.every > 0) r.who = who == "all" ? 1 : who == "stuck" ? 2 : 0;
	if (!r.who) std::fprintf(stderr, "FLOWBENCH_RECLICK=%s not understood: all:<frames> or stuck:<frames>\n", e);
	return r;
}();

// Frames a row may run before it is cut off. FLOWBENCH_TMAX=<n> gives it
// more: for telling a walk that takes longer than that from one that never ends.
const int kTMax = [] {
	const char* e = std::getenv("FLOWBENCH_TMAX");
	const int n = e ? std::atoi(e) : 0;
	return n > 0 ? n : 6000;
}();

// FLOWBENCH_RULES: count, every frame and in both modes, what the game's own
// rules do not allow. The two modes move the same bodies; this is the check
// that neither gets its time by moving them in a way the other may not.
struct RuleAudit {
	long long unit_frames = 0;
	long long overlap = 0;     // unit-frames: the unit's box shares a pixel with a unit it collides with
	// ... of which one of the two is on the engine's own way out of a place it
	// may not be in (UM_CheckIllegal, UM_MoveToLegal). That movement is the
	// engine's in both modes, and it goes through what stands in its way. A
	// unit is sent on it when a building is set down on the last column or row
	// of its box: the engine's test of the building's place leaves those out.
	long long overlap_legal = 0;
	long long terrain = 0;     // unit-frames: the unit stands where its type does not fit
	int idle_units = 0;        // units that were given no order ...
	int idle_moved = 0;        // ... and are not where they were put when the run ends
	// Length of one frame's step, per unit type, in half pixels (last bin: longer).
	std::map<int, std::array<long long, 48>> steps;
	std::map<int, double> max_step;
	std::map<int, double> top_speed;
	// The same step in the engine's own measure: between the exact (1/256
	// pixel) positions, against the speed the engine had set for that step.
	// The engine moves a unit by its velocity (length = speed) or puts it on
	// its waypoint when "speed >= distance left" in the game's approximate
	// length, so a step is within its rule when the shorter of the two
	// lengths is no more than the speed.
	std::map<int, double> max_exact;      // longest such step, pixels
	std::map<int, long long> over_exact;  // unit-frames with a step longer than the speed set for it
	std::map<int, long long> unstepped;   // unit-frames in which the unit was moved without the engine working a step out
	std::map<int, double> max_excess;     // by how much at most, pixels
	// Turning and speeding up, per unit type.
	std::map<int, long long> type_frames;
	std::map<int, int> turn_rate;         // the type's, 1/256 of a circle per frame
	std::map<int, int> max_turn;          // largest change of heading in one frame
	std::map<int, long long> fast_turn;   // unit-frames with a larger change than the turn rate
	std::map<int, long long> over_speed;  // unit-frames with the speed above the type's top speed
	std::map<int, double> accel;          // the type's, pixels per frame per frame (0: it has none, the animation sets the speed)
	std::map<int, double> max_gain;       // largest gain of speed in one frame, pixels per frame
	std::map<int, long long> over_gain;   // unit-frames gaining more than the acceleration (types that have one)
	long long foreign_push = 0;           // unit-frames holding a request to make way that another player's unit made
};
RuleAudit g_rules[2];
long long g_anchor_steps = 0, g_giveway_frames = 0;  // flow runs, see flow_world_t::n_anchor / n_giveway
long long g_slot_swaps = 0, g_avoid = 0, g_avoid_look = 0, g_seen = 0, g_seen_look = 0;  // ... and n_swap, n_avoid, n_avoid_look

int isqrt_i(int v) {
	int r = 0;
	while ((r + 1) * (r + 1) <= v) ++r;
	return r;
}

int arrive_radius(int n_at_target) {
	int r = 48 * isqrt_i(n_at_target * 100) / 10;
	return r < 128 ? 128 : r;
}

std::vector<BenchScenario> all_scenarios() {
	std::vector<BenchScenario> v;
	auto squad = [](UnitTypes t, int n, int from, int slot) {
		BenchSquad s;
		s.type = t;
		s.n = n;
		s.from = from;
		s.slot = slot;
		return s;
	};
	auto order = [](int frame, int sq, int to) {
		BenchOrder o;
		o.frame = frame;
		o.squad = sq;
		o.to = to;
		return o;
	};
	{
		BenchScenario s;
		s.name = "one12";
		s.squads = {squad(UnitTypes::Protoss_Dragoon, 12, 0, 0)};
		s.orders = {order(8, 0, 1)};
		v.push_back(s);
	}
	{
		BenchScenario s;
		s.name = "two24";
		s.squads = {squad(UnitTypes::Protoss_Dragoon, 12, 0, 0), squad(UnitTypes::Protoss_Dragoon, 12, 0, 1)};
		s.orders = {order(8, 0, 1), order(8, 1, 1)};
		v.push_back(s);
	}
	{
		BenchScenario s;
		s.name = "four48";
		for (int i = 0; i < 4; ++i) {
			s.squads.push_back(squad(UnitTypes::Protoss_Dragoon, 12, 0, i));
			s.orders.push_back(order(8, i, 1));
		}
		v.push_back(s);
	}
	{
		BenchScenario s;
		s.name = "cross";
		s.squads = {squad(UnitTypes::Protoss_Dragoon, 12, 0, 0), squad(UnitTypes::Protoss_Dragoon, 12, 1, 0)};
		s.orders = {order(8, 0, 1), order(8, 1, 0)};
		v.push_back(s);
	}
	{
		BenchScenario s;
		s.name = "split";
		s.squads = {squad(UnitTypes::Protoss_Dragoon, 12, 0, 0), squad(UnitTypes::Protoss_Dragoon, 12, 0, 1)};
		s.orders = {order(8, 0, 1), order(8, 1, -1)};
		v.push_back(s);
	}
	{
		BenchScenario s;
		s.name = "retarget";
		s.squads = {squad(UnitTypes::Protoss_Dragoon, 12, 0, 0), squad(UnitTypes::Protoss_Dragoon, 12, 0, 1)};
		s.orders = {order(8, 0, 1), order(8, 1, 1), order(250, 0, -1), order(250, 1, 0),
		            order(500, 0, 1), order(520, 1, 1), order(700, 0, 0), order(760, 0, 1)};
		v.push_back(s);
	}
	{
		BenchScenario s;
		s.name = "mixed";
		s.squads = {squad(UnitTypes::Protoss_Zealot, 12, 0, 0), squad(UnitTypes::Protoss_Dragoon, 12, 0, 1),
		            squad(UnitTypes::Terran_Marine, 12, 0, 2), squad(UnitTypes::Zerg_Ultralisk, 6, 0, 3)};
		s.orders = {order(8, 0, 1), order(8, 1, 1), order(8, 2, 1), order(8, 3, 1)};
		v.push_back(s);
	}
	{
		// An army: eight squads at once.
		BenchScenario s;
		s.name = "eight96";
		for (int i = 0; i < 8; ++i) {
			s.squads.push_back(squad(UnitTypes::Protoss_Dragoon, 12, 0, i));
			s.orders.push_back(order(8, i, 1));
		}
		v.push_back(s);
	}
	{
		// Units that have nothing to do with the order stand on the road.
		BenchScenario s;
		s.name = "bystand";
		s.squads = {squad(UnitTypes::Protoss_Dragoon, 12, 0, 0), squad(UnitTypes::Protoss_Dragoon, 12, 0, 1)};
		s.orders = {order(8, 0, 1), order(8, 1, 1)};
		s.bystanders = 12;
		v.push_back(s);
	}
	{
		// Buildings go up on the road after the squads have set out.
		BenchScenario s;
		s.name = "build";
		s.squads = {squad(UnitTypes::Protoss_Dragoon, 12, 0, 0), squad(UnitTypes::Protoss_Dragoon, 12, 0, 1)};
		s.orders = {order(8, 0, 1), order(8, 1, 1)};
		s.builds = 3;
		v.push_back(s);
	}
	{
		// Standing units close the road completely, wall to wall, and walk
		// on later. No unit can get through while they stand there in
		// either mode (units do not overlap): this is not a race but a check
		// of what a mode does in front of a closed road, and after it opens.
		BenchScenario s;
		s.name = "plug";
		s.squads = {squad(UnitTypes::Protoss_Dragoon, 12, 0, 0)};
		s.orders = {order(8, 0, 1)};
		s.plug = 1200;
		s.extra = true;
		v.push_back(s);
		// The same, and the wall is another player's (an ally's): the squad
		// knows of it only what it sees, and while it sees it.
		s.name = "vs_plug";
		s.players = 2;
		s.plug_owner = 1;
		v.push_back(s);
	}
	auto squad_of = [&](int owner, UnitTypes t, int n, int from, int slot) {
		BenchSquad q = squad(t, n, from, slot);
		q.owner = owner;
		return q;
	};
	auto order_kind = [&](int frame, int sq, int to, int kind) {
		BenchOrder o = order(frame, sq, to);
		o.kind = kind;
		return o;
	};
	// --- two players, allied so that nobody shoots: the walk alone
	{
		BenchScenario s;
		s.name = "vs_two24";
		s.group = "versus";
		s.players = 2;
		s.squads = {squad_of(0, UnitTypes::Protoss_Dragoon, 12, 0, 0), squad_of(1, UnitTypes::Protoss_Dragoon, 12, 0, 1)};
		s.orders = {order(8, 0, 1), order(8, 1, 1)};
		v.push_back(s);
	}
	{
		BenchScenario s;
		s.name = "vs_cross";
		s.group = "versus";
		s.players = 2;
		s.squads = {squad_of(0, UnitTypes::Protoss_Dragoon, 12, 0, 0), squad_of(1, UnitTypes::Protoss_Dragoon, 12, 1, 0)};
		s.orders = {order(8, 0, 1), order(8, 1, 0)};
		v.push_back(s);
	}
	{
		BenchScenario s;
		s.name = "vs_army";
		s.group = "versus";
		s.players = 2;
		for (int i = 0; i < 8; ++i) {
			s.squads.push_back(squad_of(i % 2, UnitTypes::Protoss_Dragoon, 12, 0, i));
			s.orders.push_back(order(8, i, 1));
		}
		v.push_back(s);
	}
	// --- armies at the supply limit (200 a player): the more squads share a
	// road, the more it matters how they walk it
	{
		// 192 marines of one player: 16 squads.
		BenchScenario s;
		s.name = "bio192";
		s.group = "large";
		for (int i = 0; i < 16; ++i) {
			s.squads.push_back(squad(UnitTypes::Terran_Marine, 12, 0, i));
			s.orders.push_back(order(8, i, 1));
		}
		v.push_back(s);
	}
	{
		// 96 dragoons of each of two allied players: 16 squads.
		BenchScenario s;
		s.name = "vs_army192";
		s.group = "large";
		s.players = 2;
		for (int i = 0; i < 16; ++i) {
			s.squads.push_back(squad_of(i % 2, UnitTypes::Protoss_Dragoon, 12, 0, i));
			s.orders.push_back(order(8, i, 1));
		}
		v.push_back(s);
	}
	{
		// The other player's units stand on the road.
		BenchScenario s;
		s.name = "vs_bystand";
		s.group = "versus";
		s.players = 2;
		s.squads = {squad(UnitTypes::Protoss_Dragoon, 12, 0, 0), squad(UnitTypes::Protoss_Dragoon, 12, 0, 1)};
		s.orders = {order(8, 0, 1), order(8, 1, 1)};
		s.bystanders = 12;
		s.bystander_owner = 1;
		v.push_back(s);
	}
	{
		// The other player builds on the road.
		BenchScenario s;
		s.name = "vs_build";
		s.group = "versus";
		s.players = 2;
		s.squads = {squad(UnitTypes::Protoss_Dragoon, 12, 0, 0), squad(UnitTypes::Protoss_Dragoon, 12, 0, 1)};
		s.orders = {order(8, 0, 1), order(8, 1, 1)};
		s.builds = 3;
		s.build_owner = 1;
		v.push_back(s);
	}
	{
		// Four players, eight kinds of unit, each player's two squads walking
		// to the next start and then sent on to the one after it, while one
		// of the players puts up twelve buildings on the first road: every
		// player has its own knowledge of the map to keep up, for every
		// size of unit it has, while all of them keep walking.
		BenchScenario s;
		s.name = "war4";
		s.group = "stress";
		s.players = 4;
		static const UnitTypes kinds[4][2] = {{UnitTypes::Protoss_Dragoon, UnitTypes::Protoss_Zealot},
		                                      {UnitTypes::Terran_Marine, UnitTypes::Terran_Vulture},
		                                      {UnitTypes::Zerg_Hydralisk, UnitTypes::Zerg_Zergling},
		                                      {UnitTypes::Terran_Siege_Tank_Tank_Mode, UnitTypes::Terran_Goliath}};
		for (int pl = 0; pl < 4; ++pl) {
			for (int k = 0; k < 2; ++k) {
				s.squads.push_back(squad_of(pl, kinds[pl][k], 12, pl, pl * 2 + k));
				const int sq = (int)s.squads.size() - 1;
				s.orders.push_back(order(8, sq, pl + 1));
				s.orders.push_back(order(400, sq, pl + 2));
			}
		}
		s.builds = 12;
		s.build_owner = 1;
		// (with two starts "the one after it" is the start a squad set out
		// from: that is turn4)
		s.min_starts = 3;
		v.push_back(s);
	}
	{
		// The same four players and units, sent to the next start and, on
		// frame 400, back to where they set out. The order to turn back
		// finds a faster walker further from home, so the walk up to it is
		// the original one in both runs: the same units in the same places,
		// and what is compared is the way back.
		BenchScenario s;
		s.name = "turn4";
		s.group = "stress";
		s.players = 4;
		static const UnitTypes kinds[4][2] = {{UnitTypes::Protoss_Dragoon, UnitTypes::Protoss_Zealot},
		                                      {UnitTypes::Terran_Marine, UnitTypes::Terran_Vulture},
		                                      {UnitTypes::Zerg_Hydralisk, UnitTypes::Zerg_Zergling},
		                                      {UnitTypes::Terran_Siege_Tank_Tank_Mode, UnitTypes::Terran_Goliath}};
		for (int pl = 0; pl < 4; ++pl) {
			for (int k = 0; k < 2; ++k) {
				s.squads.push_back(squad_of(pl, kinds[pl][k], 12, pl, pl * 2 + k));
				const int sq = (int)s.squads.size() - 1;
				s.orders.push_back(order(8, sq, pl + 1));
				s.orders.push_back(order(400, sq, pl));
			}
		}
		s.builds = 12;
		s.build_owner = 1;
		s.same_first_leg = true;
		v.push_back(s);
	}
	// --- other bodies: units that speed up and slow down, small ones, slow ones
	{
		BenchScenario s;
		s.name = "mech";
		s.group = "units";
		s.squads = {squad(UnitTypes::Terran_Vulture, 12, 0, 0), squad(UnitTypes::Terran_Siege_Tank_Tank_Mode, 12, 0, 1),
		            squad(UnitTypes::Terran_Goliath, 12, 0, 2)};
		s.orders = {order(8, 0, 1), order(8, 1, 1), order(8, 2, 1)};
		v.push_back(s);
	}
	{
		BenchScenario s;
		s.name = "bio";
		s.group = "units";
		s.squads = {squad(UnitTypes::Terran_Marine, 12, 0, 0), squad(UnitTypes::Terran_Firebat, 12, 0, 1),
		            squad(UnitTypes::Terran_Medic, 6, 0, 2), squad(UnitTypes::Terran_Ghost, 6, 0, 3)};
		s.orders = {order(8, 0, 1), order(8, 1, 1), order(8, 2, 1), order(8, 3, 1)};
		v.push_back(s);
	}
	{
		BenchScenario s;
		s.name = "zerg";
		s.group = "units";
		s.squads = {squad(UnitTypes::Zerg_Zergling, 12, 0, 0), squad(UnitTypes::Zerg_Zergling, 12, 0, 1),
		            squad(UnitTypes::Zerg_Hydralisk, 12, 0, 2), squad(UnitTypes::Zerg_Lurker, 6, 0, 3), squad(UnitTypes::Zerg_Defiler, 6, 0, 4)};
		s.orders = {order(8, 0, 1), order(8, 1, 1), order(8, 2, 1), order(8, 3, 1), order(8, 4, 1)};
		v.push_back(s);
	}
	{
		BenchScenario s;
		s.name = "toss";
		s.group = "units";
		s.squads = {squad(UnitTypes::Protoss_Dark_Templar, 12, 0, 0), squad(UnitTypes::Protoss_High_Templar, 6, 0, 1),
		            squad(UnitTypes::Protoss_Archon, 6, 0, 2), squad(UnitTypes::Protoss_Reaver, 4, 0, 3)};
		s.orders = {order(8, 0, 1), order(8, 1, 1), order(8, 2, 1), order(8, 3, 1)};
		v.push_back(s);
	}
	// --- other orders
	{
		// Attack-move with nothing to attack: the same walk under another order.
		BenchScenario s;
		s.name = "amove";
		s.group = "orders";
		s.squads = {squad(UnitTypes::Protoss_Dragoon, 12, 0, 0), squad(UnitTypes::Protoss_Dragoon, 12, 0, 1)};
		s.orders = {order_kind(8, 0, 1, 1), order_kind(8, 1, 1, 1)};
		v.push_back(s);
	}
	{
		// Patrol: there, and back to where the unit stood.
		BenchScenario s;
		s.name = "patrol";
		s.group = "orders";
		s.squads = {squad(UnitTypes::Protoss_Dragoon, 12, 0, 0), squad(UnitTypes::Protoss_Dragoon, 12, 0, 1)};
		s.orders = {order_kind(8, 0, 1, 2), order_kind(8, 1, 1, 2)};
		s.round_trip = true;
		v.push_back(s);
	}
	{
		// A hundred orders in three hundred frames (moves to four places, stops,
		// moves added to the queue), then the one that is measured.
		BenchScenario s;
		s.name = "spam";
		s.group = "orders";
		s.squads = {squad(UnitTypes::Protoss_Dragoon, 12, 0, 0), squad(UnitTypes::Protoss_Dragoon, 12, 0, 1)};
		s.spam = 300;
		s.orders = {order(320, 0, 1), order(320, 1, 1)};
		v.push_back(s);
	}
	{
		// Attack-move into the other player's zealots on the road, at war.
		BenchScenario s;
		s.name = "fight";
		s.group = "orders";
		s.players = 2;
		s.allied = false;
		s.guards = 8;
		s.squads = {squad(UnitTypes::Protoss_Dragoon, 12, 0, 0), squad(UnitTypes::Protoss_Dragoon, 12, 0, 1)};
		s.orders = {order_kind(8, 0, 1, 1), order_kind(8, 1, 1, 1)};
		v.push_back(s);
	}
	{
		// The same, and in the middle of the fight the squads are told to walk on.
		BenchScenario s;
		s.name = "runby";
		s.group = "orders";
		s.players = 2;
		s.allied = false;
		s.guards = 8;
		s.squads = {squad(UnitTypes::Protoss_Dragoon, 12, 0, 0), squad(UnitTypes::Protoss_Dragoon, 12, 0, 1)};
		BenchOrder go0 = order(0, 0, 1), go1 = order(0, 1, 1);
		go0.after_guards = go1.after_guards = 120;
		s.orders = {order_kind(8, 0, 1, 1), order_kind(8, 1, 1, 1), go0, go1};
		v.push_back(s);
	}
	{
		// A squad that has stood for a good while is sent a few steps on.
		// (Nothing to gain here: both modes just have to go.)
		BenchScenario s;
		s.name = "nudge";
		s.group = "orders";
		s.squads = {squad(UnitTypes::Protoss_Dragoon, 12, 0, 0)};
		s.nudge = 400;
		s.orders = {order(400, 0, -2)};
		v.push_back(s);
	}
	{
		// Units whose idle animation turns them (the engine's iscript:
		// turncwise and the like), sent off after standing for a while, at
		// four different moments of that animation. Not a race: a check of
		// what the rule audit sees of a unit that is turned by its animation
		// in the frame it also turns toward its waypoint, in either mode.
		BenchScenario s;
		s.name = "fidget";
		s.group = "orders";
		s.extra = true;
		s.squads = {squad(UnitTypes::Zerg_Hydralisk, 12, 0, 0), squad(UnitTypes::Zerg_Hydralisk, 12, 0, 1), squad(UnitTypes::Terran_Marine, 12, 0, 2),
		            squad(UnitTypes::Terran_Marine, 12, 0, 3)};
		s.nudge = 400;
		s.orders = {order(400, 0, -2), order(433, 1, -2), order(467, 2, -2), order(501, 3, -2)};
		v.push_back(s);
	}
	{
		// Two squads of players at war walk past each other, under plain
		// move orders: nobody shoots on the way, and nobody gives way by
		// agreement. (The ones that have arrived shoot at what comes by.)
		BenchScenario s;
		s.name = "war_cross";
		s.group = "orders";
		s.players = 2;
		s.allied = false;
		s.squads = {squad_of(0, UnitTypes::Protoss_Dragoon, 12, 0, 0), squad_of(1, UnitTypes::Protoss_Dragoon, 12, 1, 0)};
		s.orders = {order(8, 0, 1), order(8, 1, 0)};
		v.push_back(s);
	}
	// --- pair checks (run_check)
	auto check = [&](const char* name, int marker) {
		BenchScenario s;
		s.name = name;
		s.group = "check";
		s.extra = true;
		s.players = 2;
		s.marker = marker;
		s.squads = {squad(UnitTypes::Protoss_Dragoon, 12, 0, 0), squad(UnitTypes::Protoss_Dragoon, 12, 0, 1)};
		s.orders = {order(8, 0, 1), order(8, 1, 1)};
		if (marker == 5) {
			s.squads.push_back(squad_of(1, UnitTypes::Protoss_Dragoon, 12, 1, 0));
			s.orders.push_back(order(8, 2, 0));
		}
		v.push_back(s);
	};
	check("fog_build", 1);
	check("fog_units", 2);
	check("fog_cloak", 3);
	check("vs_intent", 4);
	check("vs_blind", 5);
	return v;
}

struct BenchRun {
	global_state& global;
	// Value-initialized on the heap, the same way game_player does it.
	std::shared_ptr<game_state> game_p = std::make_shared<game_state>();
	std::unique_ptr<state> st_p = std::make_unique<state>();
	game_state& game = *game_p;
	state& st;
	action_state action_st;
	action_functions f;

	// state_functions copies st.global / st.game into references when it is
	// built, so they have to be set before f exists.
	static state& wire(state& s, global_state& g, game_state& gm) {
		s.global = &g;
		s.game = &gm;
		return s;
	}
	std::vector<xy> starts;
	FILE* trace = nullptr;

	explicit BenchRun(global_state& g) : global(g), st(wire(*st_p, g, *game_p)), f(st, action_st) {}

	// A copy of a run at this moment: the state as a saved game that is
	// loaded again has it. (The unit types the units point at live in the
	// game state, which the copy therefore shares.)
	BenchRun(global_state& g, const BenchRun& src)
	    : global(g), game_p(src.game_p), st_p(new state(copy_state(*src.st_p))), st(wire(*st_p, g, *game_p)),
	      action_st(copy_state(src.action_st, *src.st_p, *st_p)), f(st, action_st), starts(src.starts), center_spot(src.center_spot) {}
	unit_t* same_unit(const unit_t* u) {
		return u ? const_cast<unit_t*>(st.units_container.at(u->index)) : nullptr;
	}

	xy map_center() const {
		return xy{(int)game.map_width / 2, (int)game.map_height / 2};
	}

	xy target_pos(int to) const {
		if (to < 0) return center_spot;
		return starts[(size_t)to];
	}
	xy center_spot{};

	// A standable spot near p that the first start can walk to, with room for
	// a squad around it. The game's own group-move code (calc_group_move)
	// replaces a clicked point where the squad's square does not fit by one
	// it works out from where the squad's center of mass happens to be, and
	// the two modes would then be sent to different places by the same click.
	// 160 = the square of twelve dragoons (the game uses 156).
	enum { kSquadSquare = 160 };
	xy nearest_open(const unit_type_t* ut, xy p, xy reach_from) {
		for (int rad = 0; rad < 40; ++rad) {
			for (int dy = -rad; dy <= rad; ++dy) {
				for (int dx = -rad; dx <= rad; ++dx) {
					if (std::abs(dx) != rad && std::abs(dy) != rad) continue;
					xy q{p.x + dx * 32, p.y + dy * 32};
					if (q.x < 64 || q.y < 64 || q.x >= (int)game.map_width - 64 || q.y >= (int)game.map_height - 64) continue;
					if (!f.unit_type_can_fit_at(ut, q)) continue;
					if (!f.rectangle_can_fit_at(q, kSquadSquare, kSquadSquare)) continue;
					if (!f.is_reachable(reach_from, q)) continue;
					return q;
				}
			}
		}
		return p;
	}

	bool load(const std::string& map_path, int players = 1, bool allied = true, bool critters = true) {
		game_load_functions load_funcs(st);
		try {
			load_funcs.load_map_file(map_path.c_str(), [&]() {
				load_funcs.setup_info.victory_condition = 0;
				load_funcs.setup_info.starting_units = 0;
				load_funcs.setup_info.create_no_units = false;  // the map's mineral fields and geysers stay
				for (int i = 0; i < 8; ++i) {
					st.players[i].controller = i < players ? player_t::controller_occupied : player_t::controller_inactive;
					st.players[i].race = race_t::protoss;
				}
			});
		} catch (const std::exception& e) {
			std::fprintf(stderr, "load failed %s: %s\n", map_path.c_str(), e.what());
			return false;
		}
		// Whatever the map's forces say: every player sees with its own units
		// only, and the players are allied or at war as the scenario has it.
		for (int i = 0; i < 8; ++i) {
			st.shared_vision[(size_t)i] = 1u << i;
			for (int j = 0; j < 8; ++j) st.alliances[(size_t)i][(size_t)j] = (i == j || allied) ? 1 : 0;
		}
		// The second player has been everywhere once (a player can only build
		// on ground it has explored). What it sees now is still its units' sight.
		if (players > 1) {
			for (auto& t : st.tiles) t.explored &= (uint8_t)~(((1u << players) - 1u) & ~1u);
		}
		// Start-location markers are units too. Nothing of ours should be
		// standing in a main, so remove whatever the map placed for players.
		// The map's critters stay, as in a game, except in the pair checks:
		// they wander by the engine's random numbers, which every unit in the
		// game draws from, and a unit that sees one walks around it.
		std::vector<unit_t*> kill;
		for (unit_t* u : ptr(st.visible_units)) {
			if (u->owner < 8 || (!critters && f.unit_is_critter(u))) kill.push_back(u);
		}
		// The map's own triggers do not run: everything here is scripted (and
		// some maps' triggers for a second player use actions the engine lacks).
		for (auto& rt : st.running_triggers) rt.clear();
		if (std::getenv("FLOWBENCH_DEBUG")) std::fprintf(stderr, "loaded, player units=%d\n", (int)kill.size());
		for (unit_t* u : kill) f.kill_unit(u);
		if (std::getenv("FLOWBENCH_DEBUG")) std::fprintf(stderr, "cleared\n");
		const unit_type_t* goon = f.get_unit_type(UnitTypes::Protoss_Dragoon);
		std::vector<xy> raw;
		for (int i = 0; i < 12; ++i) {
			xy p = game.start_locations[(size_t)i];
			if (p.x <= 0 && p.y <= 0) continue;
			if (p.x >= (int)game.map_width || p.y >= (int)game.map_height) continue;
			raw.push_back(p);
		}
		if (std::getenv("FLOWBENCH_DEBUG")) {
			std::fprintf(stderr, "map %dx%d raw starts=%d\n", (int)game.map_width, (int)game.map_height, (int)raw.size());
			for (xy p : raw) std::fprintf(stderr, "  start %d,%d\n", p.x, p.y);
		}
		if (raw.empty()) return false;
		// Keep the starts the first one can reach on foot, farthest first.
		starts.clear();
		starts.push_back(nearest_open(goon, raw[0], raw[0]));
		std::vector<xy> rest;
		for (size_t i = 1; i < raw.size(); ++i) {
			if (f.is_reachable(raw[0], raw[i])) rest.push_back(nearest_open(goon, raw[i], raw[0]));
		}
		auto d2 = [&](xy a) {
			const long long dx = a.x - starts[0].x, dy = a.y - starts[0].y;
			return dx * dx + dy * dy;
		};
		std::sort(rest.begin(), rest.end(), [&](xy a, xy b) { return d2(a) > d2(b); });
		for (xy p : rest) starts.push_back(p);
		if (std::getenv("FLOWBENCH_DEBUG")) std::fprintf(stderr, "usable starts=%d\n", (int)starts.size());
		center_spot = nearest_open(goon, map_center(), starts[0]);
		if (std::getenv("FLOWBENCH_TARGETS")) {
			// Where the orders go, and whether the squad's square fits there.
			std::fprintf(stderr, "targets:");
			for (size_t i = 0; i <= starts.size(); ++i) {
				const xy q = i < starts.size() ? starts[i] : center_spot;
				std::fprintf(stderr, " %s%d,%d%s", i < starts.size() ? "" : "center ", q.x, q.y, f.rectangle_can_fit_at(q, kSquadSquare, kSquadSquare) ? "" : "(TIGHT)");
			}
			std::fprintf(stderr, "\n");
		}
		return true;
	}

	// Spawn a squad as a block near its start. Blocks sit on a ring so two
	// squads from one start do not overlap.
	// Can a unit of this type walk away from p: pixel by pixel, over ground it
	// fits on, past the mineral fields, geysers and buildings that stand
	// there. A map's mineral line has pockets a unit fits into and cannot
	// leave; a squad member put there would never arrive, whatever moves it.
	// So has the terrain alone, where nothing stands: a patch of ground a
	// goliath fits on with cliff all round.
	bool can_leave(const unit_type_t* ut, xy p) {
		enum { R = 176, W = 2 * R + 1 };
		std::vector<rect> walls;
		for (unit_t* o : ptr(st.visible_units)) {
			if (!o->sprite || o->unit_finder_bounding_box.to.x < 0) continue;
			if (!f.ut_flag(o->unit_type, unit_type_t::flag_resource) && !f.ut_building(o->unit_type)) continue;
			const rect ob = o->unit_finder_bounding_box;
			// The positions of the unit's center that overlap it.
			const rect grown{ob.from - ut->dimensions.to, ob.to + ut->dimensions.from};
			if (grown.to.x < p.x - R || grown.from.x > p.x + R || grown.to.y < p.y - R || grown.from.y > p.y + R) continue;
			walls.push_back(grown);
		}
		std::vector<uint8_t> seen((size_t)W * W, 0);
		std::vector<xy> stack{p};
		seen[(size_t)R * W + R] = 1;
		while (!stack.empty()) {
			const xy q = stack.back();
			stack.pop_back();
			if (std::abs(q.x - p.x) >= R || std::abs(q.y - p.y) >= R) return true;
			static const int d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
			for (const auto& d : d4) {
				const xy n{q.x + d[0], q.y + d[1]};
				uint8_t& sn = seen[(size_t)(n.y - p.y + R) * W + (size_t)(n.x - p.x + R)];
				if (sn) continue;
				sn = 1;
				if (n.x < 0 || n.y < 0 || n.x >= (int)game.map_width || n.y >= (int)game.map_height) continue;
				if (!f.unit_type_can_fit_at(ut, n)) continue;
				bool hit = false;
				for (const rect& wl : walls) {
					if (n.x >= wl.from.x && n.x <= wl.to.x && n.y >= wl.from.y && n.y <= wl.to.y) {
						hit = true;
						break;
					}
				}
				if (!hit) stack.push_back(n);
			}
		}
		return false;
	}

	bool spawn(BenchSquad& sq, int seed) {
		const unit_type_t* ut = f.get_unit_type(sq.type);
		const xy home = starts[(size_t)sq.from];
		static const int ring[8][2] = {{0, 0}, {1, 0}, {0, 1}, {-1, 0}, {0, -1}, {1, 1}, {-1, 1}, {1, -1}};
		const int span = 260;
		xy seedp{home.x + ring[sq.slot % 8][0] * span, home.y + ring[sq.slot % 8][1] * span};
		const int w = ut->dimensions.from.x + ut->dimensions.to.x + 1;
		const int h = ut->dimensions.from.y + ut->dimensions.to.y + 1;
		const int pitch_x = w + 10;
		const int pitch_y = h + 10;
		uint32_t rs = (uint32_t)(seed * 7919 + sq.slot * 104729 + sq.from * 31 + 17);
		auto rnd = [&]() {
			rs = rs * 1664525u + 1013904223u;
			return (int)((rs >> 16) % 9) - 4;
		};
		sq.units.clear();
		for (int rad = 0; rad < 24 && (int)sq.units.size() < sq.n; ++rad) {
			for (int gy = -rad; gy <= rad && (int)sq.units.size() < sq.n; ++gy) {
				for (int gx = -rad; gx <= rad && (int)sq.units.size() < sq.n; ++gx) {
					if (std::abs(gx) != rad && std::abs(gy) != rad) continue;
					xy p{seedp.x + gx * pitch_x + rnd(), seedp.y + gy * pitch_y + rnd()};
					if (p.x < 64 || p.y < 64 || p.x >= (int)game.map_width - 64 || p.y >= (int)game.map_height - 64) continue;
					if (!f.unit_type_can_fit_at(ut, p)) continue;
					if (!f.is_reachable(home, p)) continue;
					rect bb{p - ut->dimensions.from - xy(2, 2), p + ut->dimensions.to + xy(2, 2)};
					bool clash = false;
					for (unit_t* o : ptr(st.visible_units)) {
						if (!o->sprite) continue;
						const rect ob = f.unit_sprite_inner_bounding_box(o);
						if (ob.from.x <= bb.to.x && ob.to.x >= bb.from.x && ob.from.y <= bb.to.y && ob.to.y >= bb.from.y) {
							clash = true;
							break;
						}
					}
					if (clash || !can_leave(ut, p)) continue;
					unit_t* u = f.trigger_create_unit(ut, p, sq.owner);
					if (!u) continue;
					sq.units.push_back(u);
				}
			}
		}
		return (int)sq.units.size() == sq.n;
	}

	// Would a unit of this type on p touch a unit that is there.
	bool touches(const unit_type_t* ut, xy p, int margin) {
		const rect bb{p - ut->dimensions.from - xy(margin, margin), p + ut->dimensions.to + xy(margin, margin)};
		for (unit_t* o : ptr(st.visible_units)) {
			if (!o->sprite) continue;
			const rect ob = f.unit_sprite_inner_bounding_box(o);
			if (ob.from.x <= bb.to.x && ob.to.x >= bb.from.x && ob.from.y <= bb.to.y && ob.to.y >= bb.from.y) return true;
		}
		return false;
	}

	// The spot nearest to p where the unit fits, touches nothing, and that
	// can be walked to from reach_from.
	bool free_spot(const unit_type_t* ut, xy p, xy reach_from, xy* out) {
		for (int rad = 0; rad < 24; ++rad) {
			for (int dy = -rad; dy <= rad; ++dy) {
				for (int dx = -rad; dx <= rad; ++dx) {
					if (std::abs(dx) != rad && std::abs(dy) != rad) continue;
					const xy q{p.x + dx * 8, p.y + dy * 8};
					if (q.x < 64 || q.y < 64 || q.x >= (int)game.map_width - 64 || q.y >= (int)game.map_height - 64) continue;
					if (!f.unit_type_can_fit_at(ut, q) || !f.is_reachable(reach_from, q) || touches(ut, q, 2)) continue;
					*out = q;
					return true;
				}
			}
		}
		return false;
	}

	// Unwalkable 8px tiles of the map as sums, so that a box is one lookup.
	std::vector<int> unwalk_sum;
	int unwalk_w = 0, unwalk_h = 0;
	bool box_walkable(int x0, int y0, int x1, int y1) {
		if (unwalk_sum.empty()) {
			unwalk_w = (int)game.map_width / 8;
			unwalk_h = (int)game.map_height / 8;
			unwalk_sum.assign((size_t)(unwalk_w + 1) * (size_t)(unwalk_h + 1), 0);
			for (int ty = 0; ty < unwalk_h; ++ty) {
				int row = 0;
				for (int tx = 0; tx < unwalk_w; ++tx) {
					row += f.is_walkable(xy{tx * 8, ty * 8}) ? 0 : 1;
					unwalk_sum[(size_t)(ty + 1) * (size_t)(unwalk_w + 1) + (size_t)(tx + 1)] =
					    unwalk_sum[(size_t)ty * (size_t)(unwalk_w + 1) + (size_t)(tx + 1)] + row;
				}
			}
		}
		if (x0 < 0 || y0 < 0 || x1 >= unwalk_w * 8 || y1 >= unwalk_h * 8) return false;
		auto at = [&](int tx, int ty) { return unwalk_sum[(size_t)ty * (size_t)(unwalk_w + 1) + (size_t)tx]; };
		const int a0 = x0 / 8, b0 = y0 / 8, a1 = x1 / 8 + 1, b1 = y1 / 8 + 1;
		return at(a1, b1) - at(a0, b1) - at(a1, b0) + at(a0, b0) == 0;
	}

	// With `extra` standing there too, can a box `margin` pixels larger on
	// every side than this unit still be walked from a to z? Pixel by pixel,
	// so nothing gets through a gap by the length of its step, and with the
	// margin, so the gap is one a unit can use without hitting it to the
	// pixel. Looked at in a window around the two points: a thing between
	// them that leaves a way round it there leaves the road open.
	bool road_open(const unit_type_t* ut, xy a, xy z, int margin, const std::vector<rect>& extra, int pad = 256) {
		const int x0 = std::max(0, std::min(a.x, z.x) - pad), y0 = std::max(0, std::min(a.y, z.y) - pad);
		const int x1 = std::min((int)game.map_width - 1, std::max(a.x, z.x) + pad);
		const int y1 = std::min((int)game.map_height - 1, std::max(a.y, z.y) + pad);
		const int w = x1 - x0 + 1, h = y1 - y0 + 1;
		const int l = ut->dimensions.from.x + margin, u = ut->dimensions.from.y + margin;
		const int r = ut->dimensions.to.x + margin, d = ut->dimensions.to.y + margin;
		std::vector<uint8_t> ok((size_t)w * (size_t)h, 0);
		for (int y = 0; y < h; ++y) {
			for (int x = 0; x < w; ++x) ok[(size_t)y * (size_t)w + (size_t)x] = box_walkable(x0 + x - l, y0 + y - u, x0 + x + r, y0 + y + d) ? 1 : 0;
		}
		auto close = [&](const rect& bb) {
			// Centers on which the box would overlap this one.
			const int cx0 = std::max(x0, bb.from.x - r), cy0 = std::max(y0, bb.from.y - d);
			const int cx1 = std::min(x1, bb.to.x + l), cy1 = std::min(y1, bb.to.y + u);
			for (int y = cy0; y <= cy1; ++y) {
				for (int x = cx0; x <= cx1; ++x) ok[(size_t)(y - y0) * (size_t)w + (size_t)(x - x0)] = 0;
			}
		};
		for (const rect& bb : extra) close(bb);
		for (unit_t* o : ptr(st.visible_units)) {
			if (!o->sprite || f.u_flying(o) || o->unit_finder_bounding_box.to.x < 0) continue;
			close(o->unit_finder_bounding_box);
		}
		auto nearest = [&](xy p, int* out) {
			for (int rad = 0; rad <= 40; ++rad) {
				for (int dy = -rad; dy <= rad; ++dy) {
					for (int dx = -rad; dx <= rad; ++dx) {
						if (std::abs(dx) != rad && std::abs(dy) != rad) continue;
						const int x = p.x + dx - x0, y = p.y + dy - y0;
						if (x < 0 || y < 0 || x >= w || y >= h || !ok[(size_t)y * (size_t)w + (size_t)x]) continue;
						*out = y * w + x;
						return true;
					}
				}
			}
			return false;
		};
		int from = 0, to = 0;
		if (!nearest(a, &from) || !nearest(z, &to)) return false;
		// Front by front, so the whole map (pad = everything) stays small.
		std::vector<int> front, next;
		front.push_back(from);
		ok[(size_t)from] = 2;
		while (!front.empty()) {
			next.clear();
			for (const int c : front) {
				if (c == to) return true;
				const int cx = c % w, cy = c / w;
				const int nb[4] = {cx > 0 ? c - 1 : -1, cx + 1 < w ? c + 1 : -1, cy > 0 ? c - w : -1, cy + 1 < h ? c + w : -1};
				for (int n : nb) {
					if (n < 0 || ok[(size_t)n] != 1) continue;
					ok[(size_t)n] = 2;
					next.push_back(n);
				}
			}
			front.swap(next);
		}
		return false;
	}

	// One dragoon walks from a to z the original way. Where it was every
	// eighth frame; empty when it does not get there. The scenarios that put
	// things on the road use it to find the road. It is the same walk
	// whichever mode the run is for.
	std::vector<xy> probe(xy a, xy z) {
		std::vector<xy> track;
		const unit_type_t* ut = f.get_unit_type(UnitTypes::Protoss_Dragoon);
		xy p;
		if (!free_spot(ut, a, a, &p)) return track;
		const int keep = st.follow_force_mode;
		st.follow_force_mode = 0;
		unit_t* u = f.trigger_create_unit(ut, p, 0);
		bool there = false;
		if (u) {
			f.action_select(0, std::vector<unit_t*>{u});
			f.action_default_order(0, z, nullptr, nullptr, false);
			int idle = 0;
			for (int fr = 0; fr < kTMax && !there; ++fr) {
				f.next_frame();
				const xy q = u->sprite->position;
				if (fr % 8 == 0) track.push_back(q);
				const long long dx = q.x - z.x, dy = q.y - z.y;
				if (dx * dx + dy * dy <= 96 * 96) there = true;
				if (u->order_type->id == Orders::PlayerGuard) {
					if (++idle > 48) break;
				} else idle = 0;
			}
			f.kill_unit(u);
			// Until the engine has worked out afresh what the players see (it
			// does every hundredth frame): the probe's sight must not outlive it.
			for (int i = 0; i < 48 || st.update_tiles_countdown != 0; ++i) f.next_frame();
		}
		st.follow_force_mode = keep;
		if (!there) track.clear();
		return track;
	}

	void issue(const BenchSquad& sq, xy target, int kind = 0) {
		for (size_t i = 0; i < sq.units.size(); i += 12) {
			std::vector<unit_t*> sel;
			for (size_t k = i; k < sq.units.size() && k < i + 12; ++k) {
				if (f.get_unit(sq.units[k]->index) == sq.units[k]) sel.push_back(sq.units[k]);
			}
			if (sel.empty()) continue;
			f.action_select(sq.owner, sel);
			if (kind == 1) f.action_order(sq.owner, f.get_order_type(Orders::AttackMove), target, nullptr, nullptr, false);
			else if (kind == 2) f.action_order(sq.owner, f.get_order_type(Orders::Patrol), target, nullptr, nullptr, false);
			else if (kind == 3) f.action_stop(sq.owner, false);
			else f.action_default_order(sq.owner, target, nullptr, nullptr, kind == 4);
		}
	}
};

BenchResult run_one(global_state& global, const std::string& maps_dir, const std::string& map,
                    const BenchScenario& tmpl, int mode, int seed, const std::string& trace_dir, const BenchOpts& opts = BenchOpts()) {
	BenchResult res;
	res.map = map;
	res.scen = tmpl.name;
	res.mode = mode;
	res.seed = seed;
	auto run = std::make_unique<BenchRun>(global);
	BenchRun* bp = run.get();
	if (!bp->load(maps_dir + "/" + map, tmpl.players, tmpl.allied, tmpl.marker == 0)) {
		res.skip = "load";
		return res;
	}
	if ((int)bp->starts.size() < tmpl.min_starts) {
		res.skip = "starts";
		return res;
	}
	if (std::getenv("FLOWBENCH_DEBUG")) std::fprintf(stderr, "starts=%d\n", (int)bp->starts.size());
	std::vector<BenchBuild> builds;
	int n_bystanders = 0;
	std::vector<unit_t*> others;   // player 1's units that no squad holds: bystanders, guards, markers
	std::vector<unit_t*> markers;  // those of a pair check
	int guards_frame = 0;          // when a lone unit walking the road reaches the guards
	if (tmpl.bystanders > 0 || tmpl.builds > 0 || tmpl.guards > 0 || tmpl.marker) {
		// The road the first squad takes, as one unit walks it.
		const int n_starts = (int)bp->starts.size();
		const xy a = bp->starts[(size_t)(tmpl.squads[0].from % n_starts)];
		const xy z = bp->target_pos(tmpl.orders[0].to >= 0 ? tmpl.orders[0].to % n_starts : -1);
		const std::vector<xy> track = bp->probe(a, z);
		if (track.size() < 40) {
			res.skip = "route";
			return res;
		}
		uint32_t rs = (uint32_t)(seed * 9176 + 77);
		auto rnd = [&]() {
			rs = rs * 1664525u + 1013904223u;
			return (int)((rs >> 16) % 41) - 20;
		};
		// Nothing put on the road may close it: with the thing there, a box
		// four pixels larger than a dragoon on every side still has to get
		// from the road before it to the road after it.
		const unit_type_t* goon = bp->f.get_unit_type(UnitTypes::Protoss_Dragoon);
		auto open_with = [&](size_t k, size_t span, const std::vector<rect>& extra) {
			const xy before = track[k > span ? k - span : 0];
			const xy after = track[std::min(track.size() - 1, k + span)];
			return bp->road_open(goon, before, after, 4, extra);
		};
		const unit_type_t* zealot = bp->f.get_unit_type(UnitTypes::Protoss_Zealot);
		for (int i = 0; i < tmpl.bystanders; ++i) {
			const double at = 0.2 + 0.6 * ((double)i + 0.5) / (double)tmpl.bystanders;
			const size_t k = (size_t)(at * (double)(track.size() - 1));
			for (int attempt = 0; attempt < 4; ++attempt) {
				xy p = track[k];
				p.x += rnd();
				p.y += rnd();
				xy q;
				if (!bp->free_spot(zealot, p, a, &q)) continue;
				if (!open_with(k, 6, {rect{q - zealot->dimensions.from, q + zealot->dimensions.to}})) continue;
				unit_t* by = bp->f.trigger_create_unit(zealot, q, tmpl.bystander_owner);
				if (!by) continue;
				if (tmpl.bystander_owner) others.push_back(by);
				++n_bystanders;
				break;
			}
		}
		if (tmpl.bystanders > 0 && n_bystanders == 0) {
			res.skip = "nobystander";
			return res;
		}
		const unit_type_t* depot = bp->f.get_unit_type(UnitTypes::Terran_Supply_Depot);
		std::vector<rect> build_boxes;
		for (int i = 0; i < tmpl.builds; ++i) {
			// The first place at or after this point of the road where one
			// can be built and leaves the road open.
			const double at = 0.4 + 0.45 * (double)i / (double)(tmpl.builds > 1 ? tmpl.builds - 1 : 1);
			for (size_t k = (size_t)(at * (double)(track.size() - 1)); k + 8 < track.size(); ++k) {
				// Where the engine would put it: on the tile grid.
				const xy tl = track[k] - depot->placement_size / 2;
				const xy pos = tl / 32 * 32 + depot->placement_size / 2;
				// (Asked for player 0, who has walked the road: a player cannot build on ground it has not explored.)
				if (!bp->f.can_place_building(nullptr, 0, depot, pos, true, false)) continue;
				const rect box{pos - depot->dimensions.from, pos + depot->dimensions.to};
				bool crowded = false;
				for (const rect& o : build_boxes) {
					crowded = crowded || (o.from.x - 96 <= box.to.x && o.to.x + 96 >= box.from.x && o.from.y - 96 <= box.to.y && o.to.y + 96 >= box.from.y);
				}
				if (crowded) continue;
				std::vector<rect> with = build_boxes;
				with.push_back(box);
				if (!open_with(k, 10, with)) continue;
				BenchBuild bd;
				bd.frame = tmpl.builds > 3 ? 40 + 50 * i : 40 + 150 * i;
				bd.pos = pos;
				builds.push_back(bd);
				build_boxes.push_back(box);
				break;
			}
		}
		if (tmpl.builds > 0 && builds.empty()) {
			res.skip = "nobuild";
			return res;
		}
		if (tmpl.guards > 0) {
			// Player 1's zealots stand on the road halfway.
			const size_t k = track.size() / 2;
			guards_frame = (int)k * 8;
			int n = 0;
			for (int i = 0; i < tmpl.guards; ++i) {
				for (int attempt = 0; attempt < 6; ++attempt) {
					xy p = track[k];
					p.x += rnd() * 3;
					p.y += rnd() * 3;
					xy q;
					if (!bp->free_spot(zealot, p, a, &q)) continue;
					unit_t* g = bp->f.trigger_create_unit(zealot, q, 1);
					if (!g) continue;
					others.push_back(g);
					++n;
					break;
				}
			}
			if (n != tmpl.guards) {
				res.skip = "noguards";
				return res;
			}
		}
		if (tmpl.marker) {
			// Pair checks. In the control run of the first three the same
			// things stand as far from the road as the map allows.
			const bool away = opts.variant == 1 && tmpl.marker <= 3;
			xy far = a;
			if (away) {
				long long best = -1;
				for (int y = 96; y < (int)bp->game.map_height - 96; y += 96) {
					for (int x = 96; x < (int)bp->game.map_width - 96; x += 96) {
						const xy q{x, y};
						if (!bp->f.unit_type_can_fit_at(zealot, q) || !bp->f.is_reachable(a, q)) continue;
						long long dmin = 1LL << 60;
						for (const xy t : track) {
							const long long dx = t.x - q.x, dy = t.y - q.y;
							dmin = std::min(dmin, dx * dx + dy * dy);
						}
						if (dmin > best) {
							best = dmin;
							far = q;
						}
					}
				}
				if (best < 800LL * 800) {
					res.skip = "nofar";
					return res;
				}
			}
			const bool is_building = tmpl.marker == 1;
			const unit_type_t* mt = is_building ? depot : tmpl.marker == 3 ? bp->f.get_unit_type(UnitTypes::Protoss_Dark_Templar) : zealot;
			const int want = is_building ? 3 : tmpl.marker == 3 ? 6 : 12;
			auto buildable = [&](xy pos) {
				// A building's tiles: buildable ground with nothing on it.
				const xy tl = pos - mt->placement_size / 2;
				for (int ty = tl.y / 32; ty < (tl.y + mt->placement_size.y) / 32; ++ty) {
					for (int tx = tl.x / 32; tx < (tl.x + mt->placement_size.x) / 32; ++tx) {
						if (tx < 1 || ty < 1 || tx >= (int)bp->game.map_tile_width - 1 || ty >= (int)bp->game.map_tile_height - 1) return false;
						const auto& tile = bp->st.tiles[(size_t)ty * bp->game.map_tile_width + (size_t)tx];
						if (tile.flags & (tile_t::flag_unbuildable | tile_t::flag_occupied | tile_t::flag_partially_walkable)) return false;
						if (~tile.flags & tile_t::flag_walkable) return false;
					}
				}
				return !bp->touches(mt, pos, 2);
			};
			auto clear_of = [&](const std::vector<rect>& boxes, const rect& box, int gap) {
				for (const rect& o : boxes) {
					if (o.from.x - gap <= box.to.x && o.to.x + gap >= box.from.x && o.from.y - gap <= box.to.y && o.to.y + gap >= box.from.y) return false;
				}
				return true;
			};
			// Where they go on the road. Worked out in both runs, so that
			// both have the same number of units (and the squads' units the
			// same places in the engine's lists).
			std::vector<xy> spots;
			std::vector<rect> boxes;
			for (int i = 0; i < want; ++i) {
				bool found = false;
				if (is_building) {
					const double at = 0.4 + 0.45 * (double)i / 2.0;
					for (size_t k = (size_t)(at * (double)(track.size() - 1)); k + 8 < track.size() && !found; ++k) {
						const xy tl = track[k] - mt->placement_size / 2;
						const xy pos = tl / 32 * 32 + mt->placement_size / 2;
						const rect box{pos - mt->dimensions.from, pos + mt->dimensions.to};
						if (std::getenv("FLOWBENCH_DEBUG")) std::fprintf(stderr, "marker %d k=%d pos=%d,%d buildable=%d clear=%d\n", i, (int)k, pos.x, pos.y, (int)buildable(pos), (int)clear_of(boxes, box, 96));
						if (!buildable(pos) || !clear_of(boxes, box, 96)) continue;
						std::vector<rect> with = boxes;
						with.push_back(box);
						if (!open_with(k, 10, with)) continue;
						spots.push_back(pos);
						boxes.push_back(box);
						found = true;
					}
				} else {
					const double at = 0.2 + 0.6 * ((double)i + 0.5) / (double)want;
					const size_t k = (size_t)(at * (double)(track.size() - 1));
					for (int attempt = 0; attempt < 8 && !found; ++attempt) {
						xy p = track[k];
						p.x += rnd();
						p.y += rnd();
						xy q;
						if (!bp->free_spot(mt, p, a, &q)) continue;
						const rect box{q - mt->dimensions.from, q + mt->dimensions.to};
						if (!clear_of(boxes, box, 2)) continue;
						std::vector<rect> with = boxes;
						with.push_back(box);
						if (!open_with(k, 6, with)) continue;
						spots.push_back(q);
						boxes.push_back(box);
						found = true;
					}
				}
			}
			if (spots.empty()) {
				res.skip = "nomarker";
				return res;
			}
			if (away) {
				// The control: as many, around the far point.
				const size_t n = spots.size();
				spots.clear();
				boxes.clear();
				for (int rad = 0; rad < 14 && spots.size() < n; ++rad) {
					for (int dy = -rad; dy <= rad && spots.size() < n; ++dy) {
						for (int dx = -rad; dx <= rad && spots.size() < n; ++dx) {
							if (std::abs(dx) != rad && std::abs(dy) != rad) continue;
							xy pos{far.x + dx * 48, far.y + dy * 48};
							if (is_building) {
								const xy tl = pos - mt->placement_size / 2;
								pos = tl / 32 * 32 + mt->placement_size / 2;
								if (pos.x < 96 || pos.y < 96 || !buildable(pos)) continue;
							} else {
								if (pos.x < 64 || pos.y < 64 || pos.x >= (int)bp->game.map_width - 64 || pos.y >= (int)bp->game.map_height - 64) continue;
								if (!bp->f.unit_type_can_fit_at(mt, pos) || !bp->f.is_reachable(a, pos) || bp->touches(mt, pos, 2)) continue;
							}
							const rect box{pos - mt->dimensions.from, pos + mt->dimensions.to};
							if (!clear_of(boxes, box, is_building ? 32 : 2)) continue;
							spots.push_back(pos);
							boxes.push_back(box);
						}
					}
				}
				if (spots.size() != n) {
					res.skip = "nofar";
					return res;
				}
			}
			for (const xy q : spots) {
				unit_t* made = bp->f.trigger_create_unit(mt, q, 1);
				if (!made || made->sprite->position != q) {
					if (std::getenv("FLOWBENCH_DEBUG")) std::fprintf(stderr, "marker create failed at %d,%d variant %d: %s\n", q.x, q.y, opts.variant, made ? "moved" : "refused");
					res.skip = "nomarker";
					return res;
				}
				markers.push_back(made);
			}
			if (tmpl.marker == 4 && opts.variant == 1) {
				// The control: the same units, told to hold position.
				for (size_t i = 0; i < markers.size(); i += 12) {
					std::vector<unit_t*> sel(markers.begin() + (long)i, markers.begin() + (long)std::min(markers.size(), i + 12));
					bp->f.action_select(1, sel);
					bp->f.action_hold_position(1, false);
				}
			}
			for (unit_t* m : markers) others.push_back(m);
		}
	}
	std::vector<unit_t*> plug_units;
	int plug_width = 0;
	int plug_frame = 0;  // the frame the plug walks on
	xy plug_at{};
	bool plug_way_round = false;
	if (tmpl.plug > 0) {
		// The narrowest place of the first squad's road, closed wall to wall
		// by zealots standing side by side.
		const int n_starts = (int)bp->starts.size();
		const xy a = bp->starts[(size_t)(tmpl.squads[0].from % n_starts)];
		const xy z = bp->target_pos(tmpl.orders[0].to >= 0 ? tmpl.orders[0].to % n_starts : -1);
		const std::vector<xy> track = bp->probe(a, z);
		if (track.size() < 40) {
			res.skip = "route";
			return res;
		}
		const unit_type_t* goon = bp->f.get_unit_type(UnitTypes::Protoss_Dragoon);
		const unit_type_t* zealot = bp->f.get_unit_type(UnitTypes::Protoss_Zealot);
		const int zw = zealot->dimensions.from.x + zealot->dimensions.to.x + 1;
		const int zh = zealot->dimensions.from.y + zealot->dimensions.to.y + 1;
		struct Cand {
			size_t k;
			int lo, hi;
			double dx, dy;
		};
		std::vector<Cand> cands;
		for (size_t k = 8; k + 8 < track.size(); ++k) {
			const xy p = track[k];
			const long long da = (long long)(p.x - a.x) * (p.x - a.x) + (long long)(p.y - a.y) * (p.y - a.y);
			const long long dz = (long long)(p.x - z.x) * (p.x - z.x) + (long long)(p.y - z.y) * (p.y - z.y);
			if (da < 480LL * 480 || dz < 480LL * 480) continue;
			double dx = track[k + 3].x - track[k - 3].x, dy = track[k + 3].y - track[k - 3].y;
			const double dl = std::sqrt(dx * dx + dy * dy);
			if (dl < 24) continue;
			dx /= dl;
			dy /= dl;
			Cand c{k, 0, 0, dx, dy};
			auto fits = [&](int t) {
				return bp->f.unit_type_can_fit_at(zealot, xy{p.x + (int)std::lround(-dy * t), p.y + (int)std::lround(dx * t)});
			};
			if (!fits(0)) continue;
			while (c.hi < 400 && fits(c.hi + 4)) c.hi += 4;
			while (c.lo < 400 && fits(-(c.lo + 4))) c.lo += 4;
			if (c.hi >= 400 || c.lo >= 400) continue;
			cands.push_back(c);
		}
		std::sort(cands.begin(), cands.end(), [](const Cand& x, const Cand& y) { return x.lo + x.hi < y.lo + y.hi; });
		std::vector<xy> spots;
		std::vector<size_t> tried;
		for (const Cand& c : cands) {
			if (tried.size() >= 6) break;
			bool near_tried = false;
			for (size_t t : tried) near_tried = near_tried || (c.k > t ? c.k - t : t - c.k) < 6;
			if (near_tried) continue;
			tried.push_back(c.k);
			const xy p = track[c.k];
			const double nx = -c.dy, ny = c.dx;
			const double pitch = std::min(std::fabs(nx) > 1e-6 ? zw / std::fabs(nx) : 1e9, std::fabs(ny) > 1e-6 ? zh / std::fabs(ny) : 1e9) + 1.0;
			const xy before = track[c.k - 8], after = track[c.k + 8];
			std::vector<xy> placed;
			std::vector<rect> boxes;
			bool sealed = false;
			static const int row_at[5] = {0, 22, -22, 44, -44};
			for (int row = 0; row < 5 && !sealed; ++row) {
				const double shift = (row & 1) ? pitch / 2 : 0.0;
				for (double t = -(double)c.lo - 40 + shift; t <= (double)c.hi + 40; t += pitch) {
					const xy q{p.x + (int)std::lround(c.dx * row_at[row] + nx * t), p.y + (int)std::lround(c.dy * row_at[row] + ny * t)};
					if (q.x < 64 || q.y < 64 || q.x >= (int)bp->game.map_width - 64 || q.y >= (int)bp->game.map_height - 64) continue;
					if (!bp->f.unit_type_can_fit_at(zealot, q) || bp->touches(zealot, q, 0)) continue;
					const rect box{q - zealot->dimensions.from, q + zealot->dimensions.to};
					bool clash = false;
					for (const rect& o : boxes) clash = clash || (o.from.x <= box.to.x && o.to.x >= box.from.x && o.from.y <= box.to.y && o.to.y >= box.from.y);
					if (clash) continue;
					placed.push_back(q);
					boxes.push_back(box);
				}
				sealed = !boxes.empty() && !bp->road_open(goon, before, after, 0, boxes);
			}
			if (!sealed) continue;
			spots = placed;
			plug_width = c.lo + c.hi;
			plug_at = p;
			// The probe was there at frame 8k; the squad is a little later.
			plug_frame = std::min((int)c.k * 8 + tmpl.plug, kTMax - 1500);
			break;
		}
		if (spots.empty()) {
			res.skip = "noplug";
			return res;
		}
		for (const xy q : spots) {
			unit_t* u = bp->f.trigger_create_unit(zealot, q, tmpl.plug_owner);
			if (u) plug_units.push_back(u);
		}
		bool exact = plug_units.size() == spots.size();
		for (size_t i = 0; exact && i < plug_units.size(); ++i) exact = plug_units[i]->sprite->position == spots[i];
		if (!exact) {
			res.skip = "noplug";
			return res;
		}
		// Is there another way, anywhere on the map, with these units standing?
		plug_way_round = bp->road_open(goon, a, z, 0, {}, 1 << 20);
	}
	bp->st.lcg_rand_state = (uint32_t)(42 + seed * 1000003);
	bp->st.follow_force_mode = mode;
	// vs_blind: player 0 walks the mode's way, player 1 always the original
	// way, so that what is written over player 1's flow fields cannot change
	// how player 1's own units move.
	const bool per_unit = tmpl.marker == 5 && mode == 1;
	const bool first_leg = tmpl.same_first_leg && mode == 1;
	if (per_unit || first_leg) bp->st.follow_force_mode = -2;
	// Every run starts cold, so that the precomputation it needs is inside
	// its own timings.
	bp->f.flow_world_reset();
	BenchScenario sc = tmpl;
	for (auto& sq : sc.squads) {
		sq.from = sq.from % (int)bp->starts.size();
		if (!bp->spawn(sq, seed)) {
			res.skip = "spawn";
			return res;
		}
	}
	if (!plug_units.empty()) {
		BenchSquad pz;
		pz.type = UnitTypes::Protoss_Zealot;
		pz.n = (int)plug_units.size();
		pz.from = sc.squads[0].from;
		pz.owner = tmpl.plug_owner;
		pz.units = plug_units;
		sc.squads.push_back(pz);
		BenchOrder o;
		o.frame = plug_frame;
		o.squad = (int)sc.squads.size() - 1;
		o.to = sc.orders[0].to;
		sc.orders.push_back(o);
	}
	for (auto& o : sc.orders) {
		if (o.after_guards >= 0) o.frame = guards_frame + o.after_guards;
	}
	if (per_unit) {
		for (auto& sq : sc.squads) {
			for (unit_t* u : sq.units) u->follow_mode = sq.owner == 0 ? 1 : 0;
		}
	}
	if (first_leg) {
		for (auto& sq : sc.squads) {
			for (unit_t* u : sq.units) u->follow_mode = 0;
		}
	}
	for (const auto& sq : sc.squads) {
		if (sq.owner == 0) continue;
		for (unit_t* u : sq.units) others.push_back(u);
	}
	// The spot a few steps from where the first squad stands: toward the
	// middle of the map, and far enough that none of its units is there yet.
	xy near_spot{};
	if (tmpl.nudge > 0) {
		long long sx = 0, sy = 0;
		for (const unit_t* u : sc.squads[0].units) {
			sx += u->sprite->position.x;
			sy += u->sprite->position.y;
		}
		const int n = (int)sc.squads[0].units.size();
		const xy c{(int)(sx / n), (int)(sy / n)};
		const double dx = bp->center_spot.x - c.x, dy = bp->center_spot.y - c.y;
		const double len = std::sqrt(dx * dx + dy * dy);
		if (len < 1) {
			res.skip = "nudge";
			return res;
		}
		near_spot = bp->nearest_open(sc.squads[0].units[0]->unit_type, xy{c.x + (int)(dx / len * tmpl.nudge), c.y + (int)(dy / len * tmpl.nudge)}, bp->starts[0]);
		const long long r = arrive_radius(n);
		for (const unit_t* u : sc.squads[0].units) {
			const long long ux = u->sprite->position.x - near_spot.x, uy = u->sprite->position.y - near_spot.y;
			if (ux * ux + uy * uy <= r * r || ux * ux + uy * uy > 700ll * 700ll) {
				res.skip = "nudge";
				return res;
			}
		}
	}
	auto target_of = [&](int to) {
		if (to == -2) return near_spot;
		return bp->target_pos(to >= 0 ? to % (int)bp->starts.size() : -1);
	};
	// Final target per squad, and how many units share each target.
	std::vector<xy> final_t(sc.squads.size());
	std::vector<int> has_final(sc.squads.size(), 0);
	for (const auto& o : sc.orders) {
		final_t[(size_t)o.squad] = target_of(o.to);
		has_final[(size_t)o.squad] = 1;
	}
	std::vector<int> radius(sc.squads.size(), 128);
	int last_order_frame = 0;
	for (const auto& o : sc.orders) if (o.frame > last_order_frame) last_order_frame = o.frame;
	for (size_t i = 0; i < sc.squads.size(); ++i) {
		int n = 0;
		for (size_t j = 0; j < sc.squads.size(); ++j) {
			if (final_t[j].x == final_t[i].x && final_t[j].y == final_t[i].y) n += sc.squads[j].n;
		}
		radius[i] = arrive_radius(n);
	}

	struct Track {
		unit_t* u;
		int squad;
		int arrive = -1;
		xy hist[8];
		int stopped = 0;
		int live = 0;
		xy prev{};
		xy spawn{};
		int prev_state = -1;
		uint32_t gen = 0;      // the unit's generation: its slot may be given to another unit when it dies
		bool dead = false;
		int reached = -1;      // round trip: the frame it got to the far end
		int heading = 0;
		int speed = 0;
		int ex = 0, ey = 0;    // exact position after the last frame, 1/256 pixel
		bool have_exact = false;
		xy look{};             // where it was when the player last looked (FLOWBENCH_RECLICK)
	};
	std::vector<xy> home(sc.squads.size());  // where each squad stood, for the round trip
	for (size_t i = 0; i < sc.squads.size(); ++i) {
		long long sx = 0, sy = 0;
		for (unit_t* u : sc.squads[i].units) {
			sx += u->sprite->position.x;
			sy += u->sprite->position.y;
		}
		const long long n = (long long)std::max<size_t>(1, sc.squads[i].units.size());
		home[i] = xy{(int)(sx / n), (int)(sy / n)};
	}
	int plug_through = 0, plug_gave_up = 0, plug_moved_early = 0;
	double plug_ms_max = 0;
	std::vector<Track> tr;
	for (size_t i = 0; i < sc.squads.size(); ++i) {
		for (unit_t* u : sc.squads[i].units) {
			Track t;
			t.u = u;
			t.squad = (int)i;
			for (auto& h : t.hist) h = u->sprite->position;
			t.prev = u->sprite->position;
			t.spawn = u->sprite->position;
			t.gen = (uint32_t)u->unit_id_generation;
			t.heading = (int)u->heading.raw_value;
			t.speed = (int)u->current_speed.raw_value;
			tr.push_back(t);
		}
	}
	res.units = (int)tr.size();
	if (std::getenv("FLOWBENCH_DEBUG")) std::fprintf(stderr, "spawned=%d\n", res.units);

	if (const char* d = std::getenv("FLOWBENCH_DBG_UNIT")) {
		// "N" = track index N, "all" = everyone. FLOWBENCH_DBG_FRAMES="a,b" limits the frames.
		auto& dbg = bwgame::state_functions::flow_debug();
		const int di = std::atoi(d);
		dbg.all = std::string(d) == "all";
		if (mode == 1 && (dbg.all || (di >= 0 && di < (int)tr.size()))) {
			dbg.unit = dbg.all ? nullptr : tr[(size_t)di].u;
			dbg.out = stderr;
			if (const char* fr = std::getenv("FLOWBENCH_DBG_FRAMES")) {
				// Given in frames of the run; the engine's clock may be ahead of it (see probe).
				if (std::sscanf(fr, "%d,%d", &dbg.frame_from, &dbg.frame_to) == 2) {
					dbg.frame_from += (int)bp->st.current_frame;
					dbg.frame_to += (int)bp->st.current_frame;
				}
			}
		}
	}
	// Optional ASCII dump of the standable grid around a pixel: "x,y,halfspan".
	FILE* trace = nullptr;
	if (!trace_dir.empty()) {
		std::string fn = trace_dir + "/" + map + "." + tmpl.name + ".m" + std::to_string(mode) + ".s" + std::to_string(seed) + ".txt";
		for (auto& c : fn) if (c == ' ' || c == '(' || c == ')' || c == '\'') c = '_';
		trace = std::fopen(fn.c_str(), "w");
	}

	// FLOWBENCH_LOG=<file>, for replays (one row at a time): what was done up to
	// each frame until the last unit has arrived ("F": frame, orders given
	// again, original's searches and nodes, flow's searches over the map and
	// around a unit, thread ms), who was told again ("C": frame, units) and the
	// way original found for a unit, whenever it changes ("P": frame, unit,
	// centers of the regions ahead ; points to walk to).
	const char* log_name = std::getenv("FLOWBENCH_LOG");
	FILE* log = log_name && *log_name ? std::fopen(log_name, "w") : nullptr;
	std::vector<std::string> log_way(log ? tr.size() : 0);
#ifdef FLOWSHOT
	FlowShot shot;
	if (const char* d = std::getenv("FLOWSHOT")) {
		std::vector<unit_t*> us;
		for (auto& t : tr) us.push_back(t.u);
		shot.start(bp->st, g_shot_mpq, d, us);
		shot.frame(0, -1);
	}
#endif

	// Rule audit: the units that get no order, and where they stand.
	const bool rules = std::getenv("FLOWBENCH_RULES") != nullptr && mode >= 0 && mode <= 1;
	std::vector<std::pair<unit_t*, xy>> idle_units;
	long long run_overlap = 0, run_overlap_legal = 0, run_terrain = 0;
	double run_max_step = 0;
	if (rules) {
		for (unit_t* o : ptr(bp->st.visible_units)) {
			if (!o->sprite || o->unit_finder_bounding_box.to.x < 0) continue;
			if (!bp->f.u_ground_unit(o) || bp->f.ut_building(o->unit_type) || bp->f.ut_flag(o->unit_type, unit_type_t::flag_resource)) continue;
			if (bp->f.unit_is_critter(o)) continue;  // they wander on their own
			bool scripted = false;
			for (const auto& t : tr) scripted = scripted || t.u == o;
			if (!scripted) idle_units.emplace_back(o, o->sprite->position);
		}
	}

	double ms_sum = 0, ms_max = 0, ms_max_run = 0;
	bool work_done = false;  // the last unit has arrived: what is worked out after that is not part of the walk
	auto count_work = [&]() {
		const auto& c = bp->f.path_count;
		res.finds = c.finds;
		res.nodes = c.nodes;
		const auto& w = bp->f.flow_world();
		res.fields = w.n_full + w.n_around + w.n_seen_look + w.n_avoid_look;
		res.locals = w.n_reach + w.n_way + w.n_park + w.n_yield + w.n_may_park;
		res.ms_total = ms_sum;
	};
	int frames = 0;
	int idle_run = 0;
	res.settle = kTMax;
	for (int frame = 0; frame < kTMax; ++frame) {
		if (tmpl.spam > 0 && frame >= 8 && frame < 8 + tmpl.spam && (frame - 8) % 3 == 0) {
			const int n = (frame - 8) / 3;
			for (size_t qi = 0; qi < sc.squads.size(); ++qi) {
				static const int places[4] = {1, -1, 0, 2};
				const int to = places[(size_t)((n + (int)qi) % 4)];
				const int kind = n % 7 == 3 ? 3 : n % 5 == 2 ? 4 : 0;
				bp->issue(sc.squads[qi], bp->target_pos(to >= 0 ? to % (int)bp->starts.size() : -1), kind);
			}
		}
		for (const auto& o : sc.orders) {
			if (o.frame != frame) continue;
			if (first_leg && frame == last_order_frame) {
				for (unit_t* u : sc.squads[(size_t)o.squad].units) {
					if (bp->f.get_unit(u->index) == u) u->follow_mode = 1;
				}
			}
			bp->issue(sc.squads[(size_t)o.squad], target_of(o.to), o.kind);
		}
		if (kReclick.who && frame >= last_order_frame && (frame - last_order_frame) % kReclick.every == 0) {
			for (const auto& o : sc.orders) {
				if (o.frame != last_order_frame) continue;
				BenchSquad again;
				again.owner = sc.squads[(size_t)o.squad].owner;
				for (auto& t : tr) {
					if (t.squad != o.squad || t.dead || t.arrive >= 0 || !t.u->sprite) continue;
					const xy p = t.u->sprite->position;
					const double dx = p.x - t.look.x, dy = p.y - t.look.y;
					const double far = t.u->flingy_top_speed.raw_value / 256.0 * kReclick.every / 4;
					t.look = p;
					if (frame == last_order_frame) continue;  // it has only just been told
					if (kReclick.who == 1 || dx * dx + dy * dy < far * far) again.units.push_back(t.u);
				}
				if (again.units.empty()) continue;
				bp->issue(again, target_of(o.to), o.kind);
				res.clicks += ((int)again.units.size() + 11) / 12;
				if (log) {
					std::fprintf(log, "C %d", frame);
					for (size_t i = 0; i < tr.size(); ++i) {
						if (std::find(again.units.begin(), again.units.end(), tr[i].u) != again.units.end()) std::fprintf(log, " %d", (int)i);
					}
					std::fprintf(log, "\n");
				}
			}
		}
		if (frame == last_order_frame && last_order_frame > 8 && std::getenv("FLOWBENCH_STATS")) {
			// Where the last order finds the units: a mode that walks faster
			// is further along the road it was on, which may be further from
			// where it is sent now.
			double sum = 0;
			int n = 0;
			for (auto& t : tr) {
				if (t.dead) continue;
				const xy q = t.u->sprite->position;
				const xy g = final_t[(size_t)t.squad];
				sum += std::sqrt((double)(q.x - g.x) * (q.x - g.x) + (double)(q.y - g.y) * (q.y - g.y));
				++n;
			}
			std::fprintf(stderr, "last order %s %s seed %d mode %d frame %d: mean distance to the final target %.0f px over %d units\n", map.c_str(), tmpl.name, seed, mode, frame, n ? sum / n : 0.0, n);
		}
		if (per_unit && opts.variant == 1) {
			// Noise over everything player 1's units keep for the flow mode
			// except what anybody can see of them (where they are, how they
			// have moved, who has them in sight).
			static uint32_t ns = 99991;
			if (frame == 0) ns = 99991;
			auto nz = [&]() {
				ns = ns * 1664525u + 1013904223u;
				return ns >> 8;
			};
			const int now = (int)bp->st.current_frame;
			const int mw = (int)bp->game.map_width, mh = (int)bp->game.map_height;
			for (unit_t* u : others) {
				if (bp->f.get_unit((size_t)u->index) != u) continue;
				u->flow_vx = (int)(nz() % 4096) - 2048;
				u->flow_vy = (int)(nz() % 4096) - 2048;
				u->flow_slot_x = nz() % 3 ? (int)(nz() % (uint32_t)mw) : -1;
				u->flow_slot_y = (int)(nz() % (uint32_t)mh);
				u->flow_goal_x = nz() % 3 ? (int)(nz() % (uint32_t)mw) : -1;
				u->flow_goal_y = (int)(nz() % (uint32_t)mh);
				u->flow_best = nz() % 2 ? nz() : 0xffffffffu;
				u->flow_stall = (int)(nz() % 400);
				u->flow_phase = (int)(nz() % 4) - 1;
				u->flow_side = (int)(nz() % 3) - 1;
				u->flow_side_t = now + (int)(nz() % 64) - 32;
				u->flow_group = nz() % 4 ? (uint32_t)(nz() % (uint32_t)(now + 2)) : 0;
				u->flow_cost = nz() % 4 ? nz() % 60000u : 0xffffffffu;
				u->flow_rank = nz() % 4 ? nz() % 60000u : 0xffffffffu;
				u->flow_push_x = (int)(nz() % (uint32_t)mw);
				u->flow_push_y = (int)(nz() % (uint32_t)mh);
				u->flow_push_dx = (int)(nz() % 512) - 256;
				u->flow_push_dy = (int)(nz() % 512) - 256;
				u->flow_push_len = (int)(nz() % 400);
				u->flow_push_box = (int)nz();
				u->flow_push_until = now + (int)(nz() % 96) - 32;
				u->flow_push_group = nz() % (uint32_t)(now + 2);
				u->flow_push_rank = nz() % 60000u;
				u->flow_push_from = nz() % 1700u;
				u->flow_push_sgroup = nz() % (uint32_t)(now + 2);
				u->flow_push_srank = nz() % 60000u;
				u->flow_push_cost = nz() % 60000u;
				u->flow_push_index = nz() % 1700u;
				u->flow_yield_x = nz() % 3 ? (int)(nz() % (uint32_t)mw) : -1;
				u->flow_yield_y = (int)(nz() % (uint32_t)mh);
				u->flow_yield_until = now + (int)(nz() % 96) - 32;
				u->flow_way_x = nz() % 3 ? (int)(nz() % (uint32_t)mw) : -1;
				u->flow_way_y = (int)(nz() % (uint32_t)mh);
				u->flow_way_until = now + (int)(nz() % 96) - 32;
				u->flow_way_next = now + (int)(nz() % 96) - 32;
				u->flow_det_x = nz() % 3 ? (int)(nz() % 512) : -1;
				u->flow_det_y = (int)(nz() % 512);
				u->flow_park = (int)(nz() % 2);
				u->flow_solo = (int)(nz() % 2);
				u->flow_term_next = now + (int)(nz() % 96) - 32;
				u->flow_full_next = now + (int)(nz() % 96) - 32;
				u->flow_hold = (int)(nz() % 2);
				u->flow_around = (int)(nz() % 2);
				u->flow_around_next = now + (int)(nz() % 96) - 32;
				u->flow_touch = nz() % 2 ? nz() % 65536u : 0;
				u->flow_touch_until = now + (int)(nz() % 96) - 32;
			}
		}
		for (auto& bd : builds) {
			// Refused while a unit stands there: try again next frame. The
			// engine leaves units out of that test on ground the builder does
			// not see (in a game its worker stands there, and sees it), so a
			// building made here for a player with nobody near would be set
			// down on top of the units walking past. Test as the worker would.
			if (bd.unit || frame < bd.frame) continue;
			const bwgame::unit_type_t* depot = bp->f.get_unit_type(UnitTypes::Terran_Supply_Depot);
			if (!bp->f.can_place_building(nullptr, tmpl.build_owner, depot, bd.pos, true, true)) continue;
			bd.unit = bp->f.trigger_create_unit(depot, bd.pos, tmpl.build_owner);
			if (bd.unit) bd.placed = frame;
			if (bd.unit && tmpl.build_owner) others.push_back(bd.unit);
		}
		// vs_intent: units that hold position and units that stand idle draw
		// different amounts of the engine's random numbers. Start every frame
		// from the same number in both runs, so that this is not what is compared.
		if (tmpl.marker == 4) bp->st.lcg_rand_state = 1234567u + (uint32_t)frame * 2654435761u;
		// FLOWBENCH_SLOW=ms: every frame slower than that, and the work the flow mode did in it.
		static const double slow_ms = std::getenv("FLOWBENCH_SLOW") ? std::atof(std::getenv("FLOWBENCH_SLOW")) : 0;
		int work0[13] = {};
		double work_ms0[13] = {};
		auto work_read = [&](int* n, double* t) {
			auto& w = bp->f.flow_world();
			const int v[13] = {w.n_base + w.n_copy, w.n_grid, w.n_full, w.n_around, w.n_grid_local, w.n_comp_whole, w.n_repair + w.n_repair_gave_up,
			                   w.n_reach, w.n_way, w.n_park, w.n_yield, w.n_avoid_look + w.n_seen_look, w.n_may_park};
			const double m[5] = {w.ms_base, w.ms_grid, w.ms_full, w.ms_grid_local, w.ms_repair};
			for (int i = 0; i < 13; ++i) n[i] = v[i];
			for (int i = 0; i < 5; ++i) t[i] = m[i];
			for (int i = 0; i < 7; ++i) t[5 + i] = w.prof[i];  // (all 0 unless built with -DFLOW_PROFILE)
			t[12] = w.prof[11];
		};
		if (slow_ms > 0 && mode == 1) work_read(work0, work_ms0);
		const double t0 = thread_ms();
		bp->f.next_frame();
		const double ms = thread_ms() - t0;
		if (slow_ms > 0 && mode == 1 && ms > slow_ms) {
			int n[13];
			double t[13];
			work_read(n, t);
			std::fprintf(stderr, "slow %s %s seed %d: frame %d %.1fms | terrain %d (%.1fms)  grid %d (%.1fms)  field %d + around %d (%.1fms)  grid changed %d, components %d (%.1fms)  "
			                     "field brought up to date %d (%.1fms) | searches: reach %d  way %d  park %d  yield %d  roads %d  may stop %d\n",
			             map.c_str(), tmpl.name, seed, frame, ms, n[0] - work0[0], t[0] - work_ms0[0], n[1] - work0[1], t[1] - work_ms0[1], n[2] - work0[2], n[3] - work0[3],
			             t[2] - work_ms0[2], n[4] - work0[4], n[5] - work0[5], t[3] - work_ms0[3], n[6] - work0[6], t[4] - work_ms0[4], n[7] - work0[7], n[8] - work0[8],
			             n[9] - work0[9], n[10] - work0[10], n[11] - work0[11], n[12] - work0[12]);
			if (t[12] > work_ms0[12]) {
				std::fprintf(stderr, "     profile ms: class+nav %.1f  reach+field %.1f  park %.1f  aim %.1f  neighbors %.1f  blocked+way %.1f  choose %.1f  | in the flow mode %.1f\n",
				             t[5] - work_ms0[5], t[6] - work_ms0[6], t[7] - work_ms0[7], t[8] - work_ms0[8], t[9] - work_ms0[9], t[10] - work_ms0[10], t[11] - work_ms0[11], t[12] - work_ms0[12]);
			}
		}
		ms_sum += ms;
		if (ms > ms_max) ms_max = ms;
		if (frame >= 24 && ms > ms_max_run) ms_max_run = ms;
		++frames;

		for (auto& t : tr) {
			if (t.dead) continue;
			if (bp->f.get_unit((size_t)t.u->index) != t.u || (uint32_t)t.u->unit_id_generation != t.gen || !t.u->sprite) {
				t.dead = true;
				++res.dead;
			}
		}
		if (rules) {
			RuleAudit& ra = g_rules[mode];
			for (auto& t : tr) {
				if (t.dead) continue;
				const unit_t* u = t.u;
				const xy p = u->sprite->position;
				const int tid = (int)u->unit_type->id;
				if (std::getenv("FLOWBENCH_RULES_OVERLAP")) {
					// The engine's own way out of a place a unit may not be in
					// (UM_MoveToLegal): when a unit is sent on it, and from what.
					const int ms = (int)u->movement_state;
					if (ms == 13 && t.prev_state != 13) {
						std::fprintf(stderr, "to-legal %s %s seed %d mode %d frame %d: unit %d type %d owner %d at %d,%d (was %d,%d) state before %d order %d waypoint %d,%d\n", map.c_str(), tmpl.name, seed, mode,
						             frame, (int)u->index, tid, (int)u->owner, p.x, p.y, t.prev.x, t.prev.y, t.prev_state, (int)u->order_type->id, u->next_movement_waypoint.x, u->next_movement_waypoint.y);
					}
					t.prev_state = ms;
				}
				{
					// Turning: the heading against the type's turn rate. Speed:
					// against its top speed, and for the types that speed up
					// gradually the gain against their acceleration.
					const int h = (int)u->heading.raw_value;
					const int turn = std::abs((int)(int8_t)(h - t.heading));
					t.heading = h;
					const int rate = (int)u->flingy_turn_rate.raw_value;
					++ra.type_frames[tid];
					ra.turn_rate[tid] = rate;
					if (turn > ra.max_turn[tid]) ra.max_turn[tid] = turn;
					if (turn > rate) {
						++ra.fast_turn[tid];
						if (std::getenv("FLOWBENCH_RULES_TURN")) {
							std::fprintf(stderr, "fast turn %s %s seed %d mode %d frame %d: unit %d type %d owner %d at %d,%d heading %d (turned %d, rate %d) state %d order %d\n", map.c_str(), tmpl.name,
							             seed, mode, frame, (int)u->index, tid, (int)u->owner, p.x, p.y, h, turn, rate, (int)u->movement_state, (int)u->order_type->id);
						}
					}
					const int sp = (int)u->current_speed.raw_value;
					const bool gradual = u->flingy_movement_type == 0;
					if (gradual && sp > (int)u->flingy_top_speed.raw_value) ++ra.over_speed[tid];
					{
						// The speed is what the engine recorded when it carried the
						// frame's steps out (finish_unit_movement; the animation may set
						// another one right after, for the next frame).
						const int ex = (int)u->exact_position.x.raw_value, ey = (int)u->exact_position.y.raw_value;
						if (t.have_exact) {
							const int dx = std::abs(ex - t.ex), dy = std::abs(ey - t.ey);
							unsigned int bx = (unsigned int)std::max(dx, dy), by = (unsigned int)std::min(dx, dy);
							if (bx / 4 < by) bx = bx - bx / 16 + by * 3 / 8 - bx / 64 + by * 3 / 256;
							const double len = std::min(std::sqrt((double)dx * dx + (double)dy * dy), (double)bx);
							const bool stepped = u->step_speed_frame == (int)bp->st.current_frame;
							const int bound = stepped ? (int)u->step_speed.raw_value : 0;
							if (len / 256.0 > ra.max_exact[tid]) ra.max_exact[tid] = len / 256.0;
							if (!stepped && (dx || dy)) ++ra.unstepped[tid];
							// (the direction table's vectors are up to 0.2% longer than 1,
							// and a position is kept in 1/256 pixel)
							if (len > (double)bound * 1.003 + 2.0) {
								++ra.over_exact[tid];
								if ((len - bound) / 256.0 > ra.max_excess[tid]) ra.max_excess[tid] = (len - bound) / 256.0;
								if (std::getenv("FLOWBENCH_RULES_EXACT")) {
									std::fprintf(stderr, "exact %s %s seed %d mode %d frame %d unit %d type %d: step %d,%d (len %.1f) speed set %d  now %d  state %d  at %d,%d  waypoint %d,%d\n",
									             map.c_str(), tmpl.name, seed, mode, frame, (int)u->index, tid, ex - t.ex, ey - t.ey, len, bound, sp, (int)u->movement_state,
									             p.x, p.y, u->next_movement_waypoint.x, u->next_movement_waypoint.y);
								}
							}
						}
						t.ex = ex;
						t.ey = ey;
						t.have_exact = true;
					}
					const int gain = sp - t.speed;
					t.speed = sp;
					ra.accel[tid] = gradual ? (double)u->flingy_acceleration.raw_value / 256.0 : 0.0;
					if ((double)gain / 256.0 > ra.max_gain[tid]) ra.max_gain[tid] = (double)gain / 256.0;
					if (gradual && gain > (int)u->flingy_acceleration.raw_value) ++ra.over_gain[tid];
					if (u->flow_push_until > (int)bp->st.current_frame && !(per_unit && opts.variant == 1)) {
						const unit_t* asker = bp->f.get_unit((size_t)u->flow_push_from);
						if (asker && asker->owner != u->owner) {
							++ra.foreign_push;
							++res.foreign_push;
						}
					}
				}
				const double step = std::sqrt((double)((p.x - t.prev.x) * (p.x - t.prev.x) + (p.y - t.prev.y) * (p.y - t.prev.y)));
				const xy step_from = t.prev;
				t.prev = p;
				auto& bins = ra.steps[tid];
				++bins[(size_t)std::min(47, (int)(step * 2.0))];
				if (step > ra.max_step[tid]) ra.max_step[tid] = step;
				if (step > run_max_step) run_max_step = step;
				if (const char* so = std::getenv("FLOWBENCH_RULES_STEP")) {
					// "type,pixels": every step of that unit type longer than that.
					int st_tid = -1;
					double st_min = 0;
					if (std::sscanf(so, "%d,%lf", &st_tid, &st_min) == 2 && st_tid == tid && step > st_min) {
						std::fprintf(stderr, "step %s %s seed %d mode %d frame %d unit %d: %d,%d -> %d,%d (%.2f px)  speed %d/256  top %d/256  state %d  target %d,%d  waypoint %d,%d\n",
						             map.c_str(), tmpl.name, seed, mode, frame, (int)u->index, step_from.x, step_from.y, p.x, p.y, step,
						             (int)u->current_speed.raw_value, (int)u->flingy_top_speed.raw_value, (int)u->movement_state, u->move_target.pos.x, u->move_target.pos.y,
						             u->next_movement_waypoint.x, u->next_movement_waypoint.y);
					}
				}
				ra.top_speed[tid] = (double)u->flingy_top_speed.raw_value / 256.0;
				++ra.unit_frames;
				if (!bp->f.unit_type_can_fit_at(u->unit_type, p)) {
					++ra.terrain;
					++run_terrain;
					++res.terrain;
				}
				const rect bb = u->unit_finder_bounding_box;
				// The engine's finder goes by the left and right edges of the
				// boxes that lie inside the area it is given, and leaves out
				// the area's own last column and row. Widen the area so that no
				// box that shares a pixel with this one is missed (one that
				// reaches across the whole of it, a building, has its left edge
				// at most the widest unit's width to the left).
				rect search = bb;
				search.from.x -= (int)bp->game.max_unit_width;
				search.to.x += 1;
				search.to.y += 1;
				for (const unit_t* o : bp->f.find_units_noexpand(search)) {
					if (o == u || !o->sprite || o->unit_finder_bounding_box.to.x < 0) continue;
					if (!bp->f.u_ground_unit(o) || !bp->f.unit_can_collide_with(u, o)) continue;
					const rect ob = o->unit_finder_bounding_box;
					if (ob.from.x > bb.to.x || ob.to.x < bb.from.x || ob.from.y > bb.to.y || ob.to.y < bb.from.y) continue;
					++ra.overlap;
					++run_overlap;
					++res.overlap;
					{
						const int ums = (int)u->movement_state, oms = (int)o->movement_state;
						if (ums == 12 || ums == 13 || oms == 12 || oms == 13) {
							++ra.overlap_legal;
							++run_overlap_legal;
						}
					}
					if (std::getenv("FLOWBENCH_RULES_OVERLAP")) {
						std::fprintf(stderr, "overlap %s %s seed %d mode %d frame %d: unit %d type %d owner %d at %d,%d box %d,%d-%d,%d state %d order %d  with unit %d type %d owner %d at %d,%d box %d,%d-%d,%d state %d order %d\n",
						             map.c_str(), tmpl.name, seed, mode, frame, (int)u->index, tid, (int)u->owner, p.x, p.y, bb.from.x, bb.from.y, bb.to.x, bb.to.y,
						             (int)u->movement_state, (int)u->order_type->id, (int)o->index, (int)o->unit_type->id, (int)o->owner, o->sprite->position.x,
						             o->sprite->position.y, ob.from.x, ob.from.y, ob.to.x, ob.to.y, (int)o->movement_state, (int)o->order_type->id);
					}
					break;
				}
			}
		}

		if (tmpl.plug > 0 && frame == plug_frame - 1) {
			const int plug_squad = (int)sc.squads.size() - 1;
			for (auto& t : tr) {
				if (t.dead) continue;
				const xy p = t.u->sprite->position;
				if (t.squad == plug_squad) {
					if (p != t.spawn) ++plug_moved_early;
					continue;
				}
				const xy g = final_t[(size_t)t.squad];
				const long long dx = p.x - g.x, dy = p.y - g.y;
				const long long r = radius[(size_t)t.squad];
				if (dx * dx + dy * dy <= r * r) ++plug_through;
				else if (t.u->order_type->id == Orders::PlayerGuard) ++plug_gave_up;
			}
			plug_ms_max = ms_max_run;
		}

		int all_arrived = 1;
		int all_idle = 1;
		for (auto& t : tr) {
			if (t.dead) continue;
			const xy p = t.u->sprite->position;
			const xy g = final_t[(size_t)t.squad];
			if (frame >= last_order_frame && t.arrive < 0) {
				const long long r = radius[(size_t)t.squad];
				const long long dx = p.x - g.x, dy = p.y - g.y;
				if (!tmpl.round_trip) {
					if (dx * dx + dy * dy <= r * r) t.arrive = frame;
				} else if (t.reached < 0) {
					if (dx * dx + dy * dy <= r * r) t.reached = frame;
				} else {
					const long long hx = p.x - home[(size_t)t.squad].x, hy = p.y - home[(size_t)t.squad].y;
					if (hx * hx + hy * hy <= r * r) t.arrive = frame;
				}
			}
			if (t.arrive < 0) {
				all_arrived = 0;
				const xy old = t.hist[frame % 8];
				const int mdx = std::abs(p.x - old.x), mdy = std::abs(p.y - old.y);
				++t.live;
				if (frame >= 8 && mdx + mdy < 4) ++t.stopped;
			}
			t.hist[frame % 8] = p;
			// (at rest: the order its kind of unit goes back to when it has none)
			if (t.u->order_type->id != Orders::PlayerGuard && t.u->order_type != t.u->unit_type->return_to_idle) all_idle = 0;
		}
		if (!work_done) {
			count_work();
			work_done = all_arrived && frame >= last_order_frame;
#ifdef FLOWSHOT
			if (shot.out) shot.frame(frame, 500);
#endif
			if (log) {
				std::fprintf(log, "F %d %d %lld %lld %d %d %.4f\n", frame, res.clicks, res.finds, res.nodes, res.fields, res.locals, res.ms_total);
				for (size_t i = 0; mode == 0 && i < tr.size(); ++i) {
					if (tr[i].dead || !tr[i].u->path) continue;
					auto& way = *tr[i].u->path;
					std::string now;
					for (size_t k = way.current_long_path_index; k < way.long_path.size(); ++k) {
						if (!way.long_path[k]) continue;
						const xy at = bp->f.to_xy(way.long_path[k]->center);
						now += " " + std::to_string(at.x) + "," + std::to_string(at.y);
					}
					now += " ;";
					for (xy at : way.short_path) now += " " + std::to_string(at.x) + "," + std::to_string(at.y);
					if (now == log_way[i]) continue;
					std::fprintf(log, "P %d %d%s\n", frame, (int)i, now.c_str());
					log_way[i] = now;
				}
			}
		}
		// (a dead unit neither holds the others up nor counts as arrived)
		if (const char* sn = std::getenv("FLOWBENCH_SNAP")) {
			// "frame,x0,y0,x1,y1[,every,count]": the ground and every unit on
			// it at that frame, one char per 8px. '#' blocked, '.' open,
			// 0-9a-z = unit by trace index, upper case once it has stopped.
			int sf = 0, x0 = 0, y0 = 0, x1 = 0, y1 = 0, every = 1, count = 1;
			auto& w = bp->f.flow_world();
			const int got = std::sscanf(sn, "%d,%d,%d,%d,%d,%d,%d", &sf, &x0, &y0, &x1, &y1, &every, &count);
			if (mode == 1 && got >= 5 && frame >= sf && (frame - sf) % every == 0 && (frame - sf) / every < count && !w.classes.empty()) {
				const FlowGrid& g = w.classes[0]->grid;
				std::fprintf(stderr, "snap frame %d  x %d..%d  y %d..%d\n", frame, x0, x1, y0, y1);
				for (int y = y0; y < y1; y += 8) {
					std::string row;
					for (int x = x0; x < x1; x += 8) {
						char ch = flow_stand(g, flow_cell_x(g, x), flow_cell_y(g, y)) ? '.' : '#';
						// Units that are not part of the script: '*'.
						for (unit_t* o : ptr(bp->st.visible_units)) {
							if (!o->sprite || bp->f.ut_building(o->unit_type) || o->unit_finder_bounding_box.to.x < 0) continue;
							const auto& bb = o->unit_finder_bounding_box;
							if (bb.to.x < x || bb.from.x >= x + 8 || bb.to.y < y || bb.from.y >= y + 8) continue;
							ch = '*';
						}
						for (size_t i = 0; i < tr.size(); ++i) {
							if (tr[i].dead) continue;
							const auto& bb = tr[i].u->unit_finder_bounding_box;
							if (bb.to.x < x || bb.from.x >= x + 8 || bb.to.y < y || bb.from.y >= y + 8) continue;
							const char id = (char)(i < 10 ? '0' + i : 'a' + (i - 10) % 26);
							ch = tr[i].u->path ? id : (char)std::toupper(id);
						}
						row += ch;
					}
					std::fprintf(stderr, "%s\n", row.c_str());
				}
				if (const char* fit = std::getenv("FLOWBENCH_FIT")) {
					// "x0,y0,x1,y1": pixel by pixel, where the first scripted unit's
					// type can stand. '#' terrain, '*' would overlap a unit that is
					// not part of the script, '+' an anchor of its grid, '.' free.
					int fx0 = 0, fy0 = 0, fx1 = 0, fy1 = 0;
					if (std::sscanf(fit, "%d,%d,%d,%d", &fx0, &fy0, &fx1, &fy1) == 4) {
						const unit_type_t* ut = tr[0].u->unit_type;
						std::fprintf(stderr, "fit x %d..%d  y %d..%d\n", fx0, fx1, fy0, fy1);
						for (int y = fy0; y <= fy1; ++y) {
							std::string row;
							for (int x = fx0; x <= fx1; ++x) {
								char ch = bp->f.unit_type_can_fit_at(ut, xy{x, y}) ? '.' : '#';
								if (ch == '.' && (x - g.ox) % 8 == 0 && (y - g.oy) % 8 == 0) ch = '+';
								if (ch != '#') {
									for (unit_t* o : ptr(bp->st.visible_units)) {
										if (!o->sprite || bp->f.ut_building(o->unit_type) || o->unit_finder_bounding_box.to.x < 0) continue;
										bool scripted = false;
										for (const auto& t : tr) scripted = scripted || t.u == o;
										if (scripted) continue;
										const auto& bb = o->unit_finder_bounding_box;
										if (x + ut->dimensions.to.x >= bb.from.x && x - ut->dimensions.from.x <= bb.to.x &&
										    y + ut->dimensions.to.y >= bb.from.y && y - ut->dimensions.from.y <= bb.to.y) ch = '*';
									}
								}
								row += ch;
							}
							std::fprintf(stderr, "%4d %s\n", y, row.c_str());
						}
					}
				}
				for (unit_t* o : ptr(bp->st.visible_units)) {
					if (!o->sprite || bp->f.ut_building(o->unit_type) || o->unit_finder_bounding_box.to.x < 0) continue;
					bool scripted = false;
					for (const auto& t : tr) scripted = scripted || t.u == o;
					const xy p = o->sprite->position;
					if (scripted || p.x < x0 || p.x > x1 || p.y < y0 || p.y > y1) continue;
					const auto& bb = o->unit_finder_bounding_box;
					std::fprintf(stderr, "  * u=%d owner=%d pos=%d,%d box=%d,%d..%d,%d heading=%d order=%d/%d state=%d move target=%d,%d idle=%d room=%d\n", (int)o->index, (int)o->owner, p.x, p.y,
					             bb.from.x, bb.from.y, bb.to.x, bb.to.y, (int)(uint8_t)o->heading.raw_value, (int)o->order_type->id, (int)o->order_state, (int)o->movement_state,
					             o->move_target.pos.x, o->move_target.pos.y, o->flow_idle, bp->f.flow_terrain_room(p));
				}
				for (size_t i = 0; i < tr.size(); ++i) {
					const unit_t* u = tr[i].u;
					const xy p = u->sprite->position;
					if (p.x < x0 - 64 || p.x > x1 + 64 || p.y < y0 - 64 || p.y > y1 + 64) continue;
					std::fprintf(stderr, "  %c u=%d pos=%d,%d %s park=%d slot=%d,%d way=%d,%d stall=%d idle=%d push=%d cost=%u heading=%d room=%d\n",
					             (char)(i < 10 ? '0' + i : 'a' + (i - 10) % 26), (int)u->index, p.x, p.y, u->path ? "walk" : "stop", u->flow_park,
					             u->flow_slot_x, u->flow_slot_y, u->flow_way_x, u->flow_way_y, u->flow_stall, u->flow_idle,
					             (int)(u->flow_push_until > frame), u->flow_cost, (int)(uint8_t)u->heading.raw_value, bp->f.flow_terrain_room(p));
				}
			}
		}
		if (trace && frame % 8 == 0) {
			for (size_t i = 0; i < tr.size(); ++i) {
				if (tr[i].dead) continue;  // (its slot may hold another unit by now)
				const unit_t* u = tr[i].u;
				std::fprintf(trace, "%d %d %d %d %d %d %d %d %d %d %d %d %d %d\n", frame, (int)i, u->sprite->position.x, u->sprite->position.y,
				             (int)u->movement_state, (int)u->pathing_collision_counter, tr[i].arrive, (int)u->order_type->id,
				             u->flow_phase, u->flow_stall, u->flow_slot_x, u->flow_slot_y, u->move_target.pos.x, u->move_target.pos.y);
			}
		}
		if (opts.hash) {
			// Player 0's units, to the fraction of a pixel.
			uint64_t h = 1469598103934665603ull;
			auto mix = [&](uint64_t v) {
				h = (h ^ v) * 1099511628211ull;
			};
			for (const auto& t : tr) {
				if (sc.squads[(size_t)t.squad].owner != 0) continue;
				if (t.dead) {
					mix(0xdead);
					continue;
				}
				mix((uint64_t)(uint32_t)t.u->exact_position.x.raw_value);
				mix((uint64_t)(uint32_t)t.u->exact_position.y.raw_value);
				mix((uint64_t)(uint8_t)t.u->heading.raw_value);
			}
			res.hash.push_back(h);
		}
		if (const char* dm = std::getenv("FLOWBENCH_DUMP")) {
			// "from,to": player 0's units and what its player knows, per frame.
			int d0 = 0, d1 = 0;
			if (std::sscanf(dm, "%d,%d", &d0, &d1) == 2 && frame >= d0 && frame <= d1) {
				std::fprintf(stderr, "dump f=%d rand=%u known=%d sig=%u\n", frame, (unsigned)bp->st.lcg_rand_state, (int)bp->st.flow_known[0].size(),
				             (unsigned)bp->st.flow_known_sig[0]);
				for (size_t i = 0; i < tr.size(); ++i) {
					if (tr[i].dead || sc.squads[(size_t)tr[i].squad].owner != 0) continue;
					const unit_t* u = tr[i].u;
					std::fprintf(stderr, "dump f=%d i=%d pos=%d,%d h=%d ord=%d path=%d ms=%d phase=%d stall=%d idle=%d park=%d slot=%d,%d push=%d way=%d,%d touch=%u\n", frame, (int)i,
					             (int)u->exact_position.x.raw_value, (int)u->exact_position.y.raw_value, (int)(uint8_t)u->heading.raw_value, (int)u->order_type->id,
					             u->path ? 1 : 0, (int)u->movement_state, u->flow_phase, u->flow_stall, u->flow_idle, u->flow_park, u->flow_slot_x, u->flow_slot_y,
					             u->flow_push_until > (int)bp->st.current_frame ? 1 : 0, u->flow_way_x, u->flow_way_y, (unsigned)u->flow_touch);
					const image_t* im = u->sprite->main_image;
					std::fprintf(stderr, "dump f=%d i=%d   sp=%d vel=%d,%d vx=%d,%d mot=%d ost=%d anim=%d pc=%d wait=%d mf=%x waynext=%d term=%d around=%d,%d hold=%d solo=%d det=%d,%d key=%u,%u\n", frame, (int)i,
					             (int)u->current_speed.raw_value, (int)u->velocity.x.raw_value, (int)u->velocity.y.raw_value, u->flow_vx, u->flow_vy,
					             (int)u->main_order_timer, (int)u->order_state, im ? im->iscript_state.animation : -1, im ? (int)im->iscript_state.program_counter : -1,
					             im ? im->iscript_state.wait : -1, (unsigned)u->movement_flags, u->flow_way_next, u->flow_term_next, u->flow_around, u->flow_around_next,
					             u->flow_hold, u->flow_solo, u->flow_det_x, u->flow_det_y, (unsigned)u->flow_group, (unsigned)u->flow_rank);
				}
			}
		}
		if (res.first_seen < 0) {
			for (const unit_t* o : others) {
				if (bp->f.get_unit((size_t)o->index) != o || !o->sprite) continue;
				if ((o->sprite->visibility_flags & 1) && !bp->f.unit_is_undetected(o, 0)) {
					res.first_seen = frame;
					if (std::getenv("FLOWBENCH_DEBUG")) std::fprintf(stderr, "first seen: unit %d type %d owner %d at %d,%d vis %x frame %d\n", (int)o->index, (int)o->unit_type->id, (int)o->owner, o->sprite->position.x, o->sprite->position.y, (unsigned)o->sprite->visibility_flags, frame);
					break;
				}
			}
		}
		if (res.first_touch < 0) {
			for (const auto& t : tr) {
				if (!t.dead && sc.squads[(size_t)t.squad].owner == 0 && t.u->flow_touch != 0) {
					res.first_touch = frame;
					break;
				}
			}
		}
		// FLOWBENCH_COLD=frame: an ordinary run goes on in a cold copy from there.
		static const int env_cold = std::getenv("FLOWBENCH_COLD") ? std::atoi(std::getenv("FLOWBENCH_COLD")) : -1;
		const bool cold_here = opts.snapshot < 0 && mode == 1 && frame == env_cold;
		if (frame == opts.snapshot || cold_here) {
			// The game goes on in a copy of the state: everything a saved
			// game holds, and nothing the flow mode keeps outside it.
			auto next = std::make_unique<BenchRun>(global, *bp);
			for (auto& t : tr) t.u = next->same_unit(t.u);
			for (auto& sq : sc.squads) {
				for (auto& u : sq.units) u = next->same_unit(u);
			}
			for (auto& iu : idle_units) iu.first = next->same_unit(iu.first);
			for (auto& bd : builds) bd.unit = next->same_unit(bd.unit);
			for (auto& u : others) u = next->same_unit(u);
			for (auto& u : markers) u = next->same_unit(u);
			// Cold: without what the flow mode had worked out, as when the
			// game comes from a file that does not hold it.
			if (opts.cold || cold_here) next->f.flow_world_reset();
			run = std::move(next);
			bp = run.get();
		}
		if (frame >= last_order_frame && all_idle) {
			if (++idle_run == 24 && res.settle == kTMax) res.settle = frame - 23;
		} else idle_run = 0;
		if (tmpl.round_trip && frame >= last_order_frame && all_arrived) break;
		if (frame >= last_order_frame && all_arrived && res.settle != kTMax) break;
		if (frame >= last_order_frame && all_idle && idle_run >= 72) break;
	}
	if (trace) std::fclose(trace);
	if (log) std::fclose(log);
#ifdef FLOWSHOT
	shot.finish();
#endif
	if (std::getenv("FLOWBENCH_LEFT")) {
		// The units that did not arrive: where each is, and what it is doing.
		for (size_t i = 0; i < tr.size(); ++i) {
			const auto& t = tr[i];
			if (t.dead || t.arrive >= 0 || !t.u->sprite) continue;
			std::fprintf(stderr, "left %s %s seed %d mode %d: #%d u=%d at %d,%d order %d state %d move target %d,%d path %d target unit %d\n", map.c_str(), tmpl.name, seed, mode,
			             (int)i, (int)t.u->index, t.u->sprite->position.x, t.u->sprite->position.y, (int)t.u->order_type->id, (int)t.u->movement_state,
			             t.u->move_target.pos.x, t.u->move_target.pos.y, (int)(t.u->path != nullptr), (int)(t.u->order_target.unit != nullptr));
		}
	}
	if (tmpl.plug > 0) {
		int walkers = 0, walkers_arrived = 0, last = 0;
		for (const auto& t : tr) {
			if (t.squad == (int)sc.squads.size() - 1) continue;
			++walkers;
			if (t.arrive >= 0) {
				++walkers_arrived;
				if (t.arrive > last) last = t.arrive;
			}
		}
		std::fprintf(stderr, "plug %s seed %d mode %d: %d zealots across %dpx at %d,%d, another way round: %s | at frame %d, still closed: through %d/%d, gave up %d, "
		                     "plug units moved %d, slowest frame %.1fms | after it opens: arrived %d/%d, last at %d, slowest frame %.1fms\n",
		             map.c_str(), seed, mode, (int)plug_units.size(), plug_width, plug_at.x, plug_at.y, plug_way_round ? "yes" : "no", plug_frame - 1, plug_through, walkers,
		             plug_gave_up, plug_moved_early, plug_ms_max, walkers_arrived, walkers, walkers_arrived == walkers ? last : -1, ms_max_run);
	}
	if (rules && tmpl.allied) {
		int moved = 0;
		for (const auto& iu : idle_units) {
			if (iu.first->sprite && iu.first->sprite->position != iu.second) ++moved;
		}
		g_rules[mode].idle_units += (int)idle_units.size();
		g_rules[mode].idle_moved += moved;
		if (run_overlap || run_terrain || moved) {
			std::fprintf(stderr, "rules %s %s seed %d mode %d: overlap %lld (leaving an illegal place %lld)  off-terrain %lld  idle units moved %d/%d  longest step %.1f\n",
			             map.c_str(), tmpl.name, seed, mode, run_overlap, run_overlap_legal, run_terrain, moved, (int)idle_units.size(), run_max_step);
		}
	}
	if (std::getenv("FLOWBENCH_STATS") && (n_bystanders > 0 || !builds.empty())) {
		std::fprintf(stderr, "mode %d on the road: %d bystanders, buildings", mode, n_bystanders);
		for (const auto& bd : builds) std::fprintf(stderr, " (%d,%d) up at frame %d", bd.pos.x, bd.pos.y, bd.placed);
		std::fprintf(stderr, "\n");
	}
	if (mode == 1) {
		g_anchor_steps += bp->f.flow_world().n_anchor;
		g_giveway_frames += bp->f.flow_world().n_giveway;
		g_slot_swaps += bp->f.flow_world().n_swap;
		g_avoid += bp->f.flow_world().n_avoid;
		g_avoid_look += bp->f.flow_world().n_avoid_look;
		g_seen += bp->f.flow_world().n_seen;
		g_seen_look += bp->f.flow_world().n_seen_look;
	}
	if (std::getenv("FLOWBENCH_STATS") && mode == 1) {
		auto& w = bp->f.flow_world();
		{
			int vis = 0, minerals = 0, minerals_seen = 0;
			for (auto& t : bp->st.tiles) vis += (~t.visible & 1) ? 1 : 0;
			for (unit_t* o : ptr(bp->st.visible_units)) {
				if (o->owner < 8) continue;
				++minerals;
				if (o->sprite->visibility_flags & 1) ++minerals_seen;
			}
			std::fprintf(stderr, "sight: shared_vision[0]=%x tiles visible to p0 %d/%d, neutral units %d (in sight %d), known to p0 %d p1 %d\n", (unsigned)bp->st.shared_vision[0], vis,
			             (int)bp->st.tiles.size(), minerals, minerals_seen, (int)bp->st.flow_known[0].size(), (int)bp->st.flow_known[1].size());
		}
		std::fprintf(stderr, "map %dx%d tiles | whole-map work: terrain %d + copies %d x %.1fms  grid %d x %.1fms  field %d x %.2fms (%d around standing units) | searches: reach %d  way %d  park %d\n",
		             (int)bp->game.map_tile_width, (int)bp->game.map_tile_height,
		             w.n_base, w.n_copy, w.n_base + w.n_copy ? w.ms_base / (w.n_base + w.n_copy) : 0, w.n_grid, w.n_grid ? w.ms_grid / w.n_grid : 0,
		             w.n_full + w.n_around, w.n_full + w.n_around ? w.ms_full / (w.n_full + w.n_around) : 0, w.n_around, w.n_reach, w.n_way, w.n_park);
		std::fprintf(stderr, "local work: grid changed around a building %d x %.3fms (components of the whole map again in %d)  field brought up to date %d x %.3fms (given up %d)\n",
		             w.n_grid_local, w.n_grid_local ? w.ms_grid_local / w.n_grid_local : 0, w.n_comp_whole, w.n_repair,
		             w.n_repair + w.n_repair_gave_up ? w.ms_repair / (w.n_repair + w.n_repair_gave_up) : 0, w.n_repair_gave_up);
		std::fprintf(stderr, "fields of an older grid: unit-frames stood for one to be brought up to date %d, other roads worked out again %d\n", w.n_old_field, w.n_avoid_again);
		std::fprintf(stderr, "roads changed again from the other road, which led into a passage another player's units were coming down in turn: %d\n", w.n_seen_again);
		std::fprintf(stderr, "profile ms: class+nav %.1f  reach+field %.1f  park %.1f  aim %.1f  neighbors %.1f  blocked+way %.1f  choose %.1f  | total %.1f\n",
		             w.prof[0], w.prof[1], w.prof[2], w.prof[3], w.prof[4], w.prof[5], w.prof[6], w.prof[11]);
	}
	if (std::getenv("FLOWBENCH_CHECK_BASE") && mode == 1) {
		// The standable grid is built from the walkable tiles. It has to be
		// the same grid the engine's own fit test gives, for every size of
		// ground unit.
		const int gw = (int)bp->game.map_tile_width * 4, gh = (int)bp->game.map_tile_height * 4;
		std::vector<uint8_t> walk((size_t)gw * (size_t)gh), fast;
		for (int ty = 0; ty < gh; ++ty) {
			for (int tx = 0; tx < gw; ++tx) walk[(size_t)ty * (size_t)gw + (size_t)tx] = bp->f.is_walkable(xy{tx * 8, ty * 8}) ? 1 : 0;
		}
		std::vector<std::array<int, 4>> seen;
		long long cells = 0, differ = 0;
		for (int id = 0; id < 228; ++id) {
			const bwgame::unit_type_t* ut = bp->f.get_unit_type((UnitTypes)id);
			if (bp->f.ut_building(ut) || bp->f.ut_flyer(ut)) continue;
			const std::array<int, 4> dims = {ut->dimensions.from.x, ut->dimensions.from.y, ut->dimensions.to.x, ut->dimensions.to.y};
			if (std::find(seen.begin(), seen.end(), dims) != seen.end()) continue;
			seen.push_back(dims);
			flow_stand_from_tiles(walk, gw, gh, 8, dims.data(), &fast);
			long long d = 0;
			for (int ty = 0; ty < gh; ++ty) {
				for (int tx = 0; tx < gw; ++tx) {
					const bool e = bp->f.unit_type_can_fit_at(ut, xy{tx * 8 + (dims[0] & 7), ty * 8 + (dims[1] & 7)});
					if (e != (fast[(size_t)ty * (size_t)gw + (size_t)tx] != 0)) ++d;
				}
			}
			cells += (long long)gw * gh;
			differ += d;
			if (d) std::fprintf(stderr, "  base differs: dims=%d,%d,%d,%d cells=%lld\n", dims[0], dims[1], dims[2], dims[3], d);
		}
		std::fprintf(stderr, "base check %s: %d unit sizes, %lld cells, %lld differ\n", map.c_str(), (int)seen.size(), cells, differ);
	}
	if (std::getenv("FLOWBENCH_CHECK_ANCHOR") && mode == 1) {
		// Claim behind the grid: if a unit fits on a pixel, it fits on the
		// anchor just left/above it; and if the anchors around a pixel are all
		// standable, it fits on that pixel. Test both on random pixels.
		auto& w = bp->f.flow_world();
		for (auto& cls : w.classes) {
			const FlowGrid& g = cls->grid;
			const bwgame::unit_type_t* ut = nullptr;
			for (auto& t : tr) {
				const auto& d = t.u->unit_type->dimensions;
				if (d.from.x == cls->dims[0] && d.from.y == cls->dims[1] && d.to.x == cls->dims[2] && d.to.y == cls->dims[3]) ut = t.u->unit_type;
			}
			if (!ut) continue;
			uint32_t r = 12345;
			long long n_fit = 0, bad_down = 0, n_ok = 0, bad_ok = 0;
			for (int i = 0; i < 2000000; ++i) {
				r = r * 1664525u + 1013904223u;
				const int x = (int)((r >> 8) % (uint32_t)(g.w * 8));
				r = r * 1664525u + 1013904223u;
				const int y = (int)((r >> 8) % (uint32_t)(g.h * 8));
				const bool fits = bp->f.unit_type_can_fit_at(ut, xy{x, y});
				const int cx = flow_cell_x(g, x), cy = flow_cell_y(g, y);
				if (fits) {
					++n_fit;
					if (cx < 0 || cy < 0 || !cls->base[(size_t)cy * (size_t)g.w + (size_t)cx]) ++bad_down;
				}
				auto bs = [&](int ax, int ay) {
					return ax >= 0 && ay >= 0 && ax < g.w && ay < g.h && cls->base[(size_t)ay * (size_t)g.w + (size_t)ax];
				};
				if (cx >= 0 && cy >= 0 && bs(cx, cy) && bs(cx + 1, cy) && bs(cx, cy + 1) && bs(cx + 1, cy + 1)) {
					++n_ok;
					if (!fits) ++bad_ok;
				}
			}
			std::fprintf(stderr, "anchor check dims=%d,%d,%d,%d ox=%d oy=%d: fits=%lld (anchor missing %lld)  grid-ok=%lld (engine says no %lld)\n",
			             cls->dims[0], cls->dims[1], cls->dims[2], cls->dims[3], g.ox, g.oy, n_fit, bad_down, n_ok, bad_ok);
		}
	}
	if (const char* d = std::getenv("FLOWBENCH_DUMP")) {
		// "x0,y0,x1,y1": the standable grid and the first whole-map field, one
		// char per 16px. '#' blocked, a-z = cost band (each band 40 = 4 cells).
		int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
		auto& w = bp->f.flow_world();
		if (mode == 1 && std::sscanf(d, "%d,%d,%d,%d", &x0, &y0, &x1, &y1) == 4 && !w.classes.empty() && !w.classes[0]->full.empty()) {
			const FlowGrid& g = w.classes[0]->grid;
			const FlowField& ff = *w.classes[0]->full[0];
			std::fprintf(stderr, "goal cell %d,%d  fields=%d grids=%d\n", ff.gx, ff.gy, w.n_full, w.n_grid);
			for (int y = y0; y < y1; y += 16) {
				for (int x = x0; x < x1; x += 16) {
					const int cx = flow_cell_x(g, x), cy = flow_cell_y(g, y);
					char ch = '#';
					if (flow_stand(g, cx, cy)) {
						const uint32_t c = flow_cost(ff, cx, cy);
						ch = c == kFlowInf ? '?' : (char)('a' + (c / 40) % 26);
						for (auto& t : tr) {
							const xy p = t.u->sprite->position;
							if (p.x / 16 == x / 16 && p.y / 16 == y / 16) ch = '@';
						}
					}
					std::fputc(ch, stderr);
				}
				std::fputc('\n', stderr);
			}
		}
	}

	double sum = 0;
	long long stopped = 0, live = 0;
	int makespan = 0;
	int counted = 0;
	for (auto& t : tr) {
		stopped += t.stopped;
		live += t.live;
		if (t.arrive >= 0) {
			++res.arrived;
			sum += t.arrive;
			if (t.arrive > makespan) makespan = t.arrive;
		} else if (t.dead) {
			continue;  // died on the way: counted in res.dead, not as late
		} else {
			sum += kTMax;
			makespan = kTMax;
		}
		++counted;
	}
	for (const unit_t* m : markers) {
		if (bp->f.get_unit((size_t)m->index) == m && m->sprite && (!(m->sprite->visibility_flags & 1) || bp->f.unit_is_undetected(m, 0))) ++res.marker_unseen;
	}
	if (tmpl.builds > 0) {
		int up = 0;
		for (const auto& bd : builds) up += bd.placed >= 0 ? 1 : 0;
		if (up == 0) {
			res.skip = "unbuilt";
			return res;
		}
	}
	res.makespan = makespan;
	res.mean_arrival = counted ? sum / (double)counted : 0;
	res.stop_ratio = live ? (double)stopped / (double)live : 0;
	res.ms_avg = frames ? ms_sum / frames : 0;
	res.ms_max = ms_max;
	res.ms_max_run = ms_max_run;
	res.ok = true;
	return res;
}

std::vector<std::string> split_csv(const char* s) {
	std::vector<std::string> out;
	std::string cur;
	for (; *s; ++s) {
		if (*s == ',') {
			out.push_back(cur);
			cur.clear();
		} else cur.push_back(*s);
	}
	if (!cur.empty()) out.push_back(cur);
	return out;
}

// Pair checks, flow mode only: two runs that differ in one thing player 0
// cannot know, and whose player 0 units therefore have to move alike, to
// the fraction of a pixel, for as long as it cannot know it.
int run_checks(global_state& global, const std::string& maps_dir, const std::vector<std::string>& maps, int seeds,
               const std::vector<std::string>& names) {
	const std::vector<BenchScenario> all = all_scenarios();
	auto find = [&](const std::string& n) -> const BenchScenario* {
		for (const auto& sc : all) if (n == sc.name) return &sc;
		return nullptr;
	};
	auto first_diff = [](const BenchResult& a, const BenchResult& b) {
		const size_t n = std::min(a.hash.size(), b.hash.size());
		for (size_t i = 0; i < n; ++i) if (a.hash[i] != b.hash[i]) return (int)i;
		return a.hash.size() == b.hash.size() ? -1 : (int)n;
	};
	int bad = 0;
	for (const auto& name : names) {
		int pairs = 0, pass = 0, skipped = 0, mattered = 0;
		long long same_frames = 0;
		if (name == "reload") {
			// The game goes on in a copy of its state. With the flow mode's
			// grids and fields, which are part of the state, it has to go on
			// exactly as the game itself. Without them (a saved game from a
			// file that does not hold them) it has to work them out again:
			// then every unit still has to arrive by the rules, and two such
			// games have to go on alike.
			int exact = 0;
			double cold_min = 1e9, cold_max = 0;
			for (const char* scn : {"retarget", "cross", "bystand", "vs_cross"}) {
				const BenchScenario* sc = find(scn);
				for (const auto& map : maps) {
					for (int seed = 0; seed < seeds; ++seed) {
						BenchOpts oa, ob, oc;
						oa.hash = ob.hash = oc.hash = true;
						ob.snapshot = oc.snapshot = 300;
						oc.cold = true;
						BenchResult a, b, c, d;
						try {
							a = run_one(global, maps_dir, map, *sc, 1, seed, "", oa);
							b = run_one(global, maps_dir, map, *sc, 1, seed, "", ob);
							c = run_one(global, maps_dir, map, *sc, 1, seed, "", oc);
							d = run_one(global, maps_dir, map, *sc, 1, seed, "", oc);
						} catch (const std::exception& e) {
							std::printf("reload %-28s %-9s %d | exception %s\n", map.c_str(), scn, seed, e.what());
							++bad;
							continue;
						}
						if (!a.ok || !b.ok || !c.ok || !d.ok) {
							++skipped;
							continue;
						}
						++pairs;
						const int dab = first_diff(a, b), dcd = first_diff(c, d), dac = first_diff(a, c);
						const bool ok = dab == -1 && dcd == -1 && c.arrived == c.units - c.dead && c.overlap == 0 && c.terrain == 0;
						if (ok) ++pass;
						else ++bad;
						if (dab == -1) ++exact;
						if (dac >= 0) ++mattered;
						const double ratio = 100.0 * c.makespan / (a.makespan ? a.makespan : 1);
						cold_min = std::min(cold_min, ratio);
						cold_max = std::max(cold_max, ratio);
						std::printf("reload %-28s %-9s %d | uninterrupted %d/%d last %d | copy at 300: %s | cold copy: %d/%d last %d (%.1f%%), overlap %lld off-terrain %lld, "
						            "two alike: %s, parts from the uninterrupted run at frame %d | %s\n",
						            map.c_str(), scn, seed, a.arrived, a.units, a.makespan, dab == -1 ? "goes on exactly alike" : "DIFFERS", c.arrived, c.units,
						            c.makespan, ratio, c.overlap, c.terrain, dcd == -1 ? "yes" : "NO", dac, ok ? "ok" : "FAIL");
						std::fflush(stdout);
					}
				}
			}
			std::printf("check reload: %d runs, %d ok, %d skipped; the copy went on exactly as the game in %d; the cold copy went on differently in %d, "
			            "last arrival %.1f%%..%.1f%% of the uninterrupted run's\n\n", pairs, pass, skipped, exact, mattered, cold_min, cold_max);
			continue;
		}
		const BenchScenario* sc = find(name);
		if (!sc || !sc->marker) {
			std::printf("check %s: unknown\n", name.c_str());
			++bad;
			continue;
		}
		for (const auto& map : maps) {
			for (int seed = 0; seed < seeds; ++seed) {
				BenchOpts oa, ob;
				oa.hash = ob.hash = true;
				ob.variant = 1;
				BenchResult a, b;
				try {
					a = run_one(global, maps_dir, map, *sc, 1, seed, "", oa);
					b = run_one(global, maps_dir, map, *sc, 1, seed, "", ob);
				} catch (const std::exception& e) {
					std::printf("%-9s %-28s %d | exception %s\n", name.c_str(), map.c_str(), seed, e.what());
					++bad;
					continue;
				}
				if (!a.ok || !b.ok) {
					++skipped;
					std::printf("%-9s %-28s %d | skipped (%s)\n", name.c_str(), map.c_str(), seed, (a.ok ? b.skip : a.skip).c_str());
					continue;
				}
				const int d = first_diff(a, b);
				// The last frame the two runs have to agree on.
				int until = (int)std::max(a.hash.size(), b.hash.size());
				const char* why = "whole run";
				bool control_ok = true;
				if (sc->marker == 1 || sc->marker == 2) {
					// Until the frame at whose end player 0 first sees one of them.
					if (a.first_seen >= 0) {
						until = a.first_seen;
						why = "first seen";
					}
					control_ok = b.first_seen < 0 || b.first_seen > until;
				} else if (sc->marker == 3) {
					// Never seen: until the frame before a unit first walks into one.
					if (a.first_touch >= 0) {
						until = a.first_touch - 1;
						why = "first touch";
					}
					control_ok = b.first_touch < 0 && b.first_seen < 0 && a.first_seen < 0;
				}
				if (!control_ok) {
					++skipped;
					std::printf("%-9s %-28s %d | skipped (the control run saw or touched its units: seen %d/%d touch %d/%d)\n", name.c_str(), map.c_str(), seed,
					            a.first_seen, b.first_seen, a.first_touch, b.first_touch);
					continue;
				}
				++pairs;
				const bool ok = d == -1 || d > until;
				if (ok) ++pass;
				else ++bad;
				if (d >= 0) ++mattered;
				same_frames += d == -1 ? (long long)a.hash.size() : d;
				std::printf("%-9s %-28s %d | frames %d/%d  arrived %d/%d, %d/%d  seen %d/%d  touch %d/%d  unseen at end %d | alike until frame %d (%s: %d) | "
				            "requests from the other player %d/%d | %s\n",
				            name.c_str(), map.c_str(), seed, (int)a.hash.size(), (int)b.hash.size(), a.arrived, a.units, b.arrived, b.units, a.first_seen,
				            b.first_seen, a.first_touch, b.first_touch, a.marker_unseen, d == -1 ? (int)a.hash.size() : d, why, until, a.foreign_push,
				            b.foreign_push, ok ? "ok" : "FAIL");
				std::fflush(stdout);
			}
		}
		std::printf("check %s: %d pairs, %d ok, %d skipped; the two runs parted in %d pairs; %lld frames alike\n\n", name.c_str(), pairs, pass, skipped,
		            mattered, same_frames);
	}
	return bad;
}

}  // namespace

int main(int argc, char** argv) {
	if (argc < 3) {
		std::fprintf(stderr, "usage: flowbench <mpq_dir> <maps_dir> [--maps a,b] [--scen a,b] [--seeds N] [--modes 0,1] [--csv f] [--trace dir]\n");
		return 2;
	}
	const std::string mpq_dir = argv[1];
	const std::string maps_dir = argv[2];
	std::vector<std::string> maps = {"(4)Lost Temple.scm"};
	std::vector<std::string> scen_names;
	std::vector<int> modes = {0, 1};
	int seeds = 1;
	std::string csv, trace_dir;
	std::vector<std::string> checks;
	for (int i = 3; i < argc; ++i) {
		const std::string a = argv[i];
		if (a == "--maps" && i + 1 < argc) maps = split_csv(argv[++i]);
		else if (a == "--scen" && i + 1 < argc) scen_names = split_csv(argv[++i]);
		else if (a == "--seeds" && i + 1 < argc) seeds = std::atoi(argv[++i]);
		else if (a == "--modes" && i + 1 < argc) {
			modes.clear();
			for (auto& m : split_csv(argv[++i])) modes.push_back(std::atoi(m.c_str()));
		} else if (a == "--csv" && i + 1 < argc) csv = argv[++i];
		else if (a == "--trace" && i + 1 < argc) trace_dir = argv[++i];
		else if (a == "--check" && i + 1 < argc) checks = split_csv(argv[++i]);
	}

	if (std::getenv("FLOWBENCH_DEBUG")) std::fprintf(stderr, "init\n");
	auto global = std::make_unique<global_state>();
	try {
		global_init(*global, data_loading::data_files_directory(mpq_dir.c_str()));
#ifdef FLOWSHOT
		g_shot_mpq = mpq_dir;
#endif
	} catch (const std::exception& e) {
		std::fprintf(stderr, "global_init failed: %s\n", e.what());
		return 1;
	}

	if (std::getenv("FLOWBENCH_DEBUG")) std::fprintf(stderr, "global ok\n");
	// Scenarios by name or by group (base, versus, units, orders); "all" =
	// every group. With none named: the base group.
	std::vector<BenchScenario> scens;
	for (auto& s : all_scenarios()) {
		if (scen_names.empty()) {
			if (!s.extra && std::string(s.group) == "base") scens.push_back(s);
		} else {
			for (auto& n : scen_names) {
				if (n == s.name || (!s.extra && (n == s.group || n == "all"))) {
					scens.push_back(s);
					break;
				}
			}
		}
	}

	if (maps.size() == 1 && maps[0] == "all") {
		// Every melee map directly inside maps_dir.
		maps.clear();
		for (const auto& e : std::filesystem::directory_iterator(maps_dir)) {
			if (!e.is_regular_file()) continue;
			const std::string ext = e.path().extension().string();
			if (ext == ".scm" || ext == ".scx") maps.push_back(e.path().filename().string());
		}
		std::sort(maps.begin(), maps.end());
	}
	if (!checks.empty()) {
		const int bad = run_checks(*global, maps_dir, maps, seeds, checks);
		std::printf("checks failed: %d\n", bad);
		if (std::getenv("FLOWBENCH_RULES")) {
			std::printf("rule audit over the check runs (flow): unit-frames %lld  overlap %lld  off-terrain %lld  requests from another player %lld\n",
			            g_rules[1].unit_frames, g_rules[1].overlap, g_rules[1].terrain, g_rules[1].foreign_push);
		}
		return bad ? 1 : 0;
	}
	FILE* cf = csv.empty() ? nullptr : std::fopen(csv.c_str(), "w");
	if (cf) std::fprintf(cf, "map,scenario,mode,seed,units,arrived,makespan,mean_arrival,stop_ratio,settle,ms_avg,ms_max,ms_max_run,dead,clicks,finds,nodes,fields,locals,ms_total\n");

	std::printf("%-28s %-9s %4s | %7s %8s %8s %6s %7s | %7s %8s %8s %6s %7s | %6s %6s\n", "map", "scenario", "seed",
	            "arr0", "last0", "mean0", "stop0", "msmax0", "arr1", "last1", "mean1", "stop1", "msmax1", "last%", "mean%");
	double sum_last[2] = {0, 0}, sum_mean[2] = {0, 0};
	int rows = 0, wins_last = 0, wins_mean = 0, fails[2] = {0, 0};
	// The same, scenario by scenario.
	struct Tally {
		int rows = 0;
		int all[2] = {0, 0};       // rows in which every unit arrived
		int both = 0;              // ... in both modes
		int wins_last = 0, wins_mean = 0, stop_lower = 0;
		double last_ratio = 0, mean_ratio = 0;  // flow / original, summed over `both`
		double ms_avg[2] = {0, 0};
		double ms_first[2] = {0, 0}, ms_later[2] = {0, 0};  // slowest frame: first second, after it
	};
	std::vector<Tally> tally(scens.size() + 1);  // last = all scenarios
	if (maps.size() == 1 && maps[0] == "all") {
		// Every melee map directly inside maps_dir.
		maps.clear();
		for (const auto& e : std::filesystem::directory_iterator(maps_dir)) {
			if (!e.is_regular_file()) continue;
			const std::string ext = e.path().extension().string();
			if (ext == ".scm" || ext == ".scx") maps.push_back(e.path().filename().string());
		}
		std::sort(maps.begin(), maps.end());
	}
	for (const auto& map : maps) {
		for (size_t sci = 0; sci < scens.size(); ++sci) {
			const BenchScenario& sc = scens[sci];
			for (int seed = 0; seed < seeds; ++seed) {
				if (const char* so = std::getenv("FLOWBENCH_SEED_ONLY")) {
					if (std::atoi(so) != seed) continue;
				}
				BenchResult r[2];
				bool have[2] = {false, false};
				for (int mode : modes) {
					if (mode < 0 || mode > 1) continue;
					try {
						r[mode] = run_one(*global, maps_dir, map, sc, mode, seed, trace_dir);
					} catch (const std::exception& e) {
						r[mode].skip = std::string("exception: ") + e.what();
					}
					have[mode] = r[mode].ok;
					if (r[mode].ok && cf) {
						std::fprintf(cf, "\"%s\",%s,%d,%d,%d,%d,%d,%.1f,%.4f,%d,%.3f,%.3f,%.3f,%d,%d,%lld,%lld,%d,%d,%.1f\n", map.c_str(), sc.name, mode, seed,
						             r[mode].units, r[mode].arrived, r[mode].makespan, r[mode].mean_arrival, r[mode].stop_ratio,
						             r[mode].settle, r[mode].ms_avg, r[mode].ms_max, r[mode].ms_max_run, r[mode].dead,
						             r[mode].clicks, r[mode].finds, r[mode].nodes, r[mode].fields, r[mode].locals, r[mode].ms_total);
						std::fflush(cf);
					}
				}
				if (!have[0] && !have[1]) {
					std::printf("%-28s %-9s %4d | skipped (%s)\n", map.c_str(), sc.name, seed,
					            (r[0].skip.empty() ? r[1].skip : r[0].skip).c_str());
					continue;
				}
				std::printf("%-28s %-9s %4d |", map.c_str(), sc.name, seed);
				for (int m = 0; m < 2; ++m) {
					if (have[m]) {
						std::printf(" %3d/%-3d %8d %8.0f %6.3f %7.2f |", r[m].arrived, r[m].units, r[m].makespan, r[m].mean_arrival,
						            r[m].stop_ratio, r[m].ms_max);
						if (r[m].arrived < r[m].units - r[m].dead) ++fails[m];  // (one that arrived may have died since)
					} else std::printf(" %7s %8s %8s %6s %7s |", "-", "-", "-", "-", "-");
				}
				if (have[0] && have[1]) {
					const double pl = 100.0 * r[1].makespan / (r[0].makespan ? r[0].makespan : 1);
					const double pm = 100.0 * r[1].mean_arrival / (r[0].mean_arrival > 0 ? r[0].mean_arrival : 1);
					std::printf(" %6.1f %6.1f", pl, pm);
					sum_last[0] += r[0].makespan;
					sum_last[1] += r[1].makespan;
					sum_mean[0] += r[0].mean_arrival;
					sum_mean[1] += r[1].mean_arrival;
					++rows;
					if (r[1].makespan < r[0].makespan) ++wins_last;
					if (r[1].mean_arrival < r[0].mean_arrival) ++wins_mean;
					for (Tally* t : {&tally[sci], &tally.back()}) {
						++t->rows;
						const bool all0 = r[0].arrived == r[0].units - r[0].dead, all1 = r[1].arrived == r[1].units - r[1].dead;
						t->all[0] += all0;
						t->all[1] += all1;
						if (r[1].makespan < r[0].makespan) ++t->wins_last;
						if (r[1].mean_arrival < r[0].mean_arrival) ++t->wins_mean;
						if (all0 && all1) {
							++t->both;
							t->last_ratio += (double)r[1].makespan / (double)(r[0].makespan ? r[0].makespan : 1);
							t->mean_ratio += r[1].mean_arrival / (r[0].mean_arrival > 0 ? r[0].mean_arrival : 1);
							if (r[1].stop_ratio <= r[0].stop_ratio) ++t->stop_lower;
						}
						for (int m = 0; m < 2; ++m) {
							t->ms_avg[m] += r[m].ms_avg;
							// ms_max covers the whole run; the first second holds the first-use precomputation.
							if (r[m].ms_max > t->ms_first[m]) t->ms_first[m] = r[m].ms_max;
							if (r[m].ms_max_run > t->ms_later[m]) t->ms_later[m] = r[m].ms_max_run;
						}
					}
				}
				if ((have[0] && r[0].dead) || (have[1] && r[1].dead)) std::printf("  died %d/%d", have[0] ? r[0].dead : 0, have[1] ? r[1].dead : 0);
				std::printf("\n");
				std::fflush(stdout);
			}
		}
	}
	if (rows) {
		std::printf("\nTOTAL rows=%d  last: orig=%.0f flow=%.0f (%.1f%%)  mean: orig=%.0f flow=%.0f (%.1f%%)\n", rows,
		            sum_last[0], sum_last[1], 100.0 * sum_last[1] / sum_last[0], sum_mean[0], sum_mean[1],
		            100.0 * sum_mean[1] / sum_mean[0]);
		std::printf("flow faster on last-arrival in %d/%d rows, on mean-arrival in %d/%d rows\n", wins_last, rows, wins_mean, rows);
	}
	std::printf("rows with a unit that never arrived: orig=%d flow=%d\n", fails[0], fails[1]);
	std::printf("flow: %lld steps taken anchor by anchor past a corner, %lld unit-frames giving way to another player's unit on sight, %lld exchanges of stopping places, %lld other roads taken around a passage with oncoming units (of %lld roads looked over), %lld other roads found on sight of another player's units (of %lld looked for)\n",
	            g_anchor_steps, g_giveway_frames, g_slot_swaps, g_avoid, g_avoid_look, g_seen, g_seen_look);
	if (rows) {
		// A row = one map, one scenario, one seed, run in both modes. "earlier"
		// counts a row for flow when its last (mean) arrival is the earlier one;
		// a unit that never arrives counts as arriving at the frame limit.
		// last%% and mean%% are flow's time as a share of the original's, over
		// the rows in which every unit arrived in both modes.
		std::printf("\n%-10s %4s | %-13s | %-13s | %-13s | %-9s | %-13s | %-23s\n", "scenario", "rows", "all arrived", "flow earlier",
		            "flow / orig", "stops", "ms per frame", "slowest frame, flow ms");
		std::printf("%-10s %4s | %6s %6s | %6s %6s | %6s %6s | %9s | %6s %6s | %11s %11s\n", "", "", "orig", "flow", "last", "mean",
		            "last%", "mean%", "flow<=orig", "orig", "flow", "whole run", "after 1st s");
		for (size_t i = 0; i < tally.size(); ++i) {
			const Tally& t = tally[i];
			if (!t.rows) continue;
			char stops[24];
			std::snprintf(stops, sizeof(stops), "%d/%d", t.stop_lower, t.both);
			std::printf("%-10s %4d | %6d %6d | %6d %6d | %6.1f %6.1f | %9s | %6.3f %6.3f | %11.1f %11.1f\n",
			            i + 1 == tally.size() ? "ALL" : scens[i].name, t.rows, t.all[0], t.all[1], t.wins_last, t.wins_mean,
			            t.both ? 100.0 * t.last_ratio / t.both : 0.0, t.both ? 100.0 * t.mean_ratio / t.both : 0.0, stops,
			            t.ms_avg[0] / t.rows, t.ms_avg[1] / t.rows, t.ms_first[1], t.ms_later[1]);
		}
	}
	if (std::getenv("FLOWBENCH_RULES")) {
		std::printf("\nrule audit (unit-frames; a unit-frame = one walking unit in one frame)\n");
		std::printf("%-9s %12s %10s %10s %12s %12s\n", "mode", "unit-frames", "overlap", "to-legal", "off-terrain", "idle moved");
		for (int m = 0; m < 2; ++m) {
			const RuleAudit& ra = g_rules[m];
			char idle[32];
			std::snprintf(idle, sizeof(idle), "%d/%d", ra.idle_moved, ra.idle_units);
			std::printf("%-9s %12lld %10lld %10lld %12lld %12s\n", m == 0 ? "original" : "flow", ra.unit_frames, ra.overlap, ra.overlap_legal, ra.terrain, idle);
		}
		// (a run of one mode only still lists its unit types)
		for (const auto& kv : g_rules[1].type_frames) g_rules[0].type_frames[kv.first] += 0;
		for (const auto& kv : g_rules[1].max_step) g_rules[0].max_step[kv.first] += 0.0;
		std::printf("\nlongest step in one frame, pixels (and unit-frames with a step longer than the original's longest)\n");
		std::printf("%-6s %9s | %9s %9s | %s\n", "type", "top speed", "original", "flow", "flow frames over");
		for (const auto& kv : g_rules[0].max_step) {
			const int tid = kv.first;
			const double m0 = kv.second;
			const auto it = g_rules[1].max_step.find(tid);
			const double m1 = it == g_rules[1].max_step.end() ? 0.0 : it->second;
			long long over = 0;
			const auto bt = g_rules[1].steps.find(tid);
			if (bt != g_rules[1].steps.end()) {
				for (int k = (int)(m0 * 2.0) + 1; k < 48; ++k) over += bt->second[(size_t)k];
			}
			std::printf("%-6d %9.2f | %9.2f %9.2f | %lld\n", tid, g_rules[0].top_speed[tid], m0, m1, over);
		}
		std::printf("\nthe same step between exact positions, against the speed the engine set for it: longest (pixels), unit-frames\n"
		            "with a step longer than that speed, by how much at most (pixels), and unit-frames in which the unit was moved\n"
		            "without the engine working a step out\n");
		std::printf("%-6s | %9s %9s | %10s %10s | %9s %9s | %10s %10s\n", "type", "orig max", "flow max", "orig over", "flow over", "orig by", "flow by",
		            "orig moved", "flow moved");
		for (const auto& kv : g_rules[0].type_frames) {
			const int tid = kv.first;
			auto getd = [&](const std::map<int, double>& mp) {
				const auto it = mp.find(tid);
				return it == mp.end() ? 0.0 : it->second;
			};
			auto getl = [&](const std::map<int, long long>& mp) {
				const auto it = mp.find(tid);
				return it == mp.end() ? 0LL : it->second;
			};
			std::printf("%-6d | %9.3f %9.3f | %10lld %10lld | %9.3f %9.3f | %10lld %10lld\n", tid, getd(g_rules[0].max_exact), getd(g_rules[1].max_exact),
			            getl(g_rules[0].over_exact), getl(g_rules[1].over_exact), getd(g_rules[0].max_excess), getd(g_rules[1].max_excess),
			            getl(g_rules[0].unstepped), getl(g_rules[1].unstepped));
		}
		std::printf("\nrequests to make way held from another player's unit, unit-frames: original %lld  flow %lld\n", g_rules[0].foreign_push,
		            g_rules[1].foreign_push);
		// Turning and speed. "over" counts unit-frames; the share is of the
		// type's unit-frames in that mode.
		std::printf("\nturning: largest change of heading in one frame (1/256 circle), and unit-frames turning more than the type's turn rate\n");
		std::printf("%-6s %9s | %8s %8s | %22s %22s\n", "type", "turn rate", "orig max", "flow max", "orig over (share)", "flow over (share)");
		for (const auto& kv : g_rules[0].type_frames) {
			const int tid = kv.first;
			auto get = [&](int m, const std::map<int, long long>& mp) {
				(void)m;
				const auto it = mp.find(tid);
				return it == mp.end() ? 0LL : it->second;
			};
			const long long f0 = get(0, g_rules[0].type_frames), f1 = get(1, g_rules[1].type_frames);
			const long long t0 = get(0, g_rules[0].fast_turn), t1 = get(1, g_rules[1].fast_turn);
			char c0[40], c1[40];
			std::snprintf(c0, sizeof(c0), "%lld (%.4f%%)", t0, f0 ? 100.0 * (double)t0 / (double)f0 : 0.0);
			std::snprintf(c1, sizeof(c1), "%lld (%.4f%%)", t1, f1 ? 100.0 * (double)t1 / (double)f1 : 0.0);
			std::printf("%-6d %9d | %8d %8d | %22s %22s\n", tid, g_rules[0].turn_rate[tid], g_rules[0].max_turn[tid], g_rules[1].max_turn[tid], c0, c1);
		}
		std::printf("\nspeed, for the types that speed up gradually (acceleration > 0; the others get their speed from the animation and are\n"
		            "covered by the longest step above): unit-frames above the top speed, largest gain of speed in a frame (px/frame),\n"
		            "unit-frames gaining more than the acceleration\n");
		std::printf("%-6s %9s %7s | %10s %10s | %9s %9s | %10s %10s\n", "type", "top speed", "accel", "orig above", "flow above", "orig gain", "flow gain",
		            "orig over", "flow over");
		for (const auto& kv : g_rules[0].type_frames) {
			const int tid = kv.first;
			auto get = [&](const std::map<int, long long>& mp) {
				const auto it = mp.find(tid);
				return it == mp.end() ? 0LL : it->second;
			};
			std::printf("%-6d %9.2f %7.3f | %10lld %10lld | %9.2f %9.2f | %10lld %10lld\n", tid, g_rules[0].top_speed[tid], g_rules[0].accel[tid],
			            get(g_rules[0].over_speed), get(g_rules[1].over_speed), g_rules[0].max_gain[tid], g_rules[1].max_gain[tid], get(g_rules[0].over_gain),
			            get(g_rules[1].over_gain));
		}
		if (std::getenv("FLOWBENCH_RULES_HIST")) {
			for (int m = 0; m < 2; ++m) {
				for (const auto& kv : g_rules[m].steps) {
					std::printf("steps mode %d type %d:", m, kv.first);
					for (int k = 0; k < 48; ++k) if (kv.second[(size_t)k]) std::printf(" %.1f:%lld", k / 2.0, kv.second[(size_t)k]);
					std::printf("\n");
				}
			}
		}
	}
	if (cf) std::fclose(cf);
	return 0;
}
