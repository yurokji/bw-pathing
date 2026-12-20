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

#include <chrono>
#include <filesystem>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace bwgame;

namespace {

struct BenchSquad {
	UnitTypes type = UnitTypes::Protoss_Dragoon;
	int n = 12;
	int from = 0;  // index into the usable start list
	int slot = 0;  // which spawn block around that start
	std::vector<unit_t*> units;
};

struct BenchOrder {
	int frame = 0;
	int squad = 0;
	int to = 0;      // index into the usable start list, or -1 = map center
	int final = 1;   // arrival is measured against the last order of a squad
};

struct BenchScenario {
	const char* name = "";
	std::vector<BenchSquad> squads;
	std::vector<BenchOrder> orders;
	int min_starts = 2;
	int bystanders = 0;  // idle units standing on the first squad's route
	int builds = 0;      // buildings that go up on that route while the squads walk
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
};

const int kTMax = 6000;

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
	return v;
}

struct BenchRun {
	global_state& global;
	// Value-initialized on the heap, the same way game_player does it.
	std::unique_ptr<game_state> game_p = std::make_unique<game_state>();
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

	bool load(const std::string& map_path) {
		game_load_functions load_funcs(st);
		try {
			load_funcs.load_map_file(map_path.c_str(), [&]() {
				load_funcs.setup_info.victory_condition = 0;
				load_funcs.setup_info.starting_units = 0;
				load_funcs.setup_info.create_no_units = true;
				for (int i = 0; i < 8; ++i) {
					st.players[i].controller = i == 0 ? player_t::controller_occupied : player_t::controller_inactive;
					st.players[i].race = race_t::protoss;
				}
			});
		} catch (const std::exception& e) {
			std::fprintf(stderr, "load failed %s: %s\n", map_path.c_str(), e.what());
			return false;
		}
		// Start-location markers are units too. Nothing of ours should be
		// standing in a main, so remove whatever the map placed for players.
		std::vector<unit_t*> kill;
		for (unit_t* u : ptr(st.visible_units)) {
			if (u->owner < 8) kill.push_back(u);
		}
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
					if (clash) continue;
					unit_t* u = f.trigger_create_unit(ut, p, 0);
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
	bool road_open(const unit_type_t* ut, xy a, xy z, int margin, const std::vector<rect>& extra) {
		const int pad = 256;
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
		std::vector<int> queue;
		queue.push_back(from);
		ok[(size_t)from] = 2;
		for (size_t qi = 0; qi < queue.size(); ++qi) {
			const int c = queue[qi];
			if (c == to) return true;
			const int cx = c % w, cy = c / w;
			const int nb[4] = {cx > 0 ? c - 1 : -1, cx + 1 < w ? c + 1 : -1, cy > 0 ? c - w : -1, cy + 1 < h ? c + w : -1};
			for (int n : nb) {
				if (n < 0 || ok[(size_t)n] != 1) continue;
				ok[(size_t)n] = 2;
				queue.push_back(n);
			}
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
			for (int i = 0; i < 48; ++i) f.next_frame();
		}
		st.follow_force_mode = keep;
		if (!there) track.clear();
		return track;
	}

	void issue(const BenchSquad& sq, xy target) {
		for (size_t i = 0; i < sq.units.size(); i += 12) {
			std::vector<unit_t*> sel;
			for (size_t k = i; k < sq.units.size() && k < i + 12; ++k) sel.push_back(sq.units[k]);
			f.action_select(0, sel);
			f.action_default_order(0, target, nullptr, nullptr, false);
		}
	}
};

BenchResult run_one(global_state& global, const std::string& maps_dir, const std::string& map,
                    const BenchScenario& tmpl, int mode, int seed, const std::string& trace_dir) {
	BenchResult res;
	res.map = map;
	res.scen = tmpl.name;
	res.mode = mode;
	res.seed = seed;
	auto run = std::make_unique<BenchRun>(global);
	BenchRun& b = *run;
	if (!b.load(maps_dir + "/" + map)) {
		res.skip = "load";
		return res;
	}
	if ((int)b.starts.size() < tmpl.min_starts) {
		res.skip = "starts";
		return res;
	}
	if (std::getenv("FLOWBENCH_DEBUG")) std::fprintf(stderr, "starts=%d\n", (int)b.starts.size());
	std::vector<BenchBuild> builds;
	int n_bystanders = 0;
	if (tmpl.bystanders > 0 || tmpl.builds > 0) {
		// The road the first squad takes, as one unit walks it.
		const int n_starts = (int)b.starts.size();
		const xy a = b.starts[(size_t)(tmpl.squads[0].from % n_starts)];
		const xy z = b.target_pos(tmpl.orders[0].to >= 0 ? tmpl.orders[0].to % n_starts : -1);
		const std::vector<xy> track = b.probe(a, z);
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
		const unit_type_t* goon = b.f.get_unit_type(UnitTypes::Protoss_Dragoon);
		auto open_with = [&](size_t k, size_t span, const std::vector<rect>& extra) {
			const xy before = track[k > span ? k - span : 0];
			const xy after = track[std::min(track.size() - 1, k + span)];
			return b.road_open(goon, before, after, 4, extra);
		};
		const unit_type_t* zealot = b.f.get_unit_type(UnitTypes::Protoss_Zealot);
		for (int i = 0; i < tmpl.bystanders; ++i) {
			const double at = 0.2 + 0.6 * ((double)i + 0.5) / (double)tmpl.bystanders;
			const size_t k = (size_t)(at * (double)(track.size() - 1));
			for (int attempt = 0; attempt < 4; ++attempt) {
				xy p = track[k];
				p.x += rnd();
				p.y += rnd();
				xy q;
				if (!b.free_spot(zealot, p, a, &q)) continue;
				if (!open_with(k, 6, {rect{q - zealot->dimensions.from, q + zealot->dimensions.to}})) continue;
				if (!b.f.trigger_create_unit(zealot, q, 0)) continue;
				++n_bystanders;
				break;
			}
		}
		if (tmpl.bystanders > 0 && n_bystanders == 0) {
			res.skip = "nobystander";
			return res;
		}
		const unit_type_t* depot = b.f.get_unit_type(UnitTypes::Terran_Supply_Depot);
		std::vector<rect> build_boxes;
		for (int i = 0; i < tmpl.builds; ++i) {
			// The first place at or after this point of the road where one
			// can be built and leaves the road open.
			const double at = 0.4 + 0.45 * (double)i / (double)(tmpl.builds > 1 ? tmpl.builds - 1 : 1);
			for (size_t k = (size_t)(at * (double)(track.size() - 1)); k + 8 < track.size(); ++k) {
				// Where the engine would put it: on the tile grid.
				const xy tl = track[k] - depot->placement_size / 2;
				const xy pos = tl / 32 * 32 + depot->placement_size / 2;
				if (!b.f.can_place_building(nullptr, 0, depot, pos, true, false)) continue;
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
				bd.frame = 40 + 150 * i;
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
	}
	b.st.lcg_rand_state = (uint32_t)(42 + seed * 1000003);
	b.st.follow_force_mode = mode;
	// The flow caches are process-wide; every run starts cold so that the
	// precomputation it needs is inside its own timings.
	bwgame::state_functions::flow_world_reset();
	BenchScenario sc = tmpl;
	for (auto& sq : sc.squads) {
		sq.from = sq.from % (int)b.starts.size();
		if (!b.spawn(sq, seed)) {
			res.skip = "spawn";
			return res;
		}
	}
	// Final target per squad, and how many units share each target.
	std::vector<xy> final_t(sc.squads.size());
	std::vector<int> has_final(sc.squads.size(), 0);
	for (const auto& o : sc.orders) {
		int to = o.to >= 0 ? o.to % (int)b.starts.size() : -1;
		final_t[(size_t)o.squad] = b.target_pos(to);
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
	};
	std::vector<Track> tr;
	for (size_t i = 0; i < sc.squads.size(); ++i) {
		for (unit_t* u : sc.squads[i].units) {
			Track t;
			t.u = u;
			t.squad = (int)i;
			for (auto& h : t.hist) h = u->sprite->position;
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
					dbg.frame_from += (int)b.st.current_frame;
					dbg.frame_to += (int)b.st.current_frame;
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

	double ms_sum = 0, ms_max = 0, ms_max_run = 0;
	int frames = 0;
	int idle_run = 0;
	res.settle = kTMax;
	for (int frame = 0; frame < kTMax; ++frame) {
		for (const auto& o : sc.orders) {
			if (o.frame != frame) continue;
			int to = o.to >= 0 ? o.to % (int)b.starts.size() : -1;
			b.issue(sc.squads[(size_t)o.squad], b.target_pos(to));
		}
		for (auto& bd : builds) {
			// Refused while a unit stands there: try again next frame.
			if (bd.unit || frame < bd.frame) continue;
			bd.unit = b.f.trigger_create_unit(b.f.get_unit_type(UnitTypes::Terran_Supply_Depot), bd.pos, 0);
			if (bd.unit) bd.placed = frame;
		}
		auto t0 = std::chrono::steady_clock::now();
		b.f.next_frame();
		auto t1 = std::chrono::steady_clock::now();
		const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
		ms_sum += ms;
		if (ms > ms_max) ms_max = ms;
		if (frame >= 24 && ms > ms_max_run) ms_max_run = ms;
		++frames;

		int all_arrived = 1;
		int all_idle = 1;
		for (auto& t : tr) {
			const xy p = t.u->sprite->position;
			const xy g = final_t[(size_t)t.squad];
			if (frame >= last_order_frame && t.arrive < 0) {
				const long long dx = p.x - g.x, dy = p.y - g.y;
				const long long r = radius[(size_t)t.squad];
				if (dx * dx + dy * dy <= r * r) t.arrive = frame;
			}
			if (t.arrive < 0) {
				all_arrived = 0;
				const xy old = t.hist[frame % 8];
				const int mdx = std::abs(p.x - old.x), mdy = std::abs(p.y - old.y);
				++t.live;
				if (frame >= 8 && mdx + mdy < 4) ++t.stopped;
			}
			t.hist[frame % 8] = p;
			if (t.u->order_type->id != Orders::PlayerGuard) all_idle = 0;
		}
		if (const char* sn = std::getenv("FLOWBENCH_SNAP")) {
			// "frame,x0,y0,x1,y1[,every,count]": the ground and every unit on
			// it at that frame, one char per 8px. '#' blocked, '.' open,
			// 0-9a-z = unit by trace index, upper case once it has stopped.
			int sf = 0, x0 = 0, y0 = 0, x1 = 0, y1 = 0, every = 1, count = 1;
			auto& w = bwgame::state_functions::flow_world();
			const int got = std::sscanf(sn, "%d,%d,%d,%d,%d,%d,%d", &sf, &x0, &y0, &x1, &y1, &every, &count);
			if (mode == 1 && got >= 5 && frame >= sf && (frame - sf) % every == 0 && (frame - sf) / every < count && !w.classes.empty()) {
				const FlowGrid& g = w.classes[0]->grid;
				std::fprintf(stderr, "snap frame %d  x %d..%d  y %d..%d\n", frame, x0, x1, y0, y1);
				for (int y = y0; y < y1; y += 8) {
					std::string row;
					for (int x = x0; x < x1; x += 8) {
						char ch = flow_stand(g, flow_cell_x(g, x), flow_cell_y(g, y)) ? '.' : '#';
						// Units that are not part of the script: '*'.
						for (unit_t* o : ptr(b.st.visible_units)) {
							if (!o->sprite || b.f.ut_building(o->unit_type) || o->unit_finder_bounding_box.to.x < 0) continue;
							const auto& bb = o->unit_finder_bounding_box;
							if (bb.to.x < x || bb.from.x >= x + 8 || bb.to.y < y || bb.from.y >= y + 8) continue;
							ch = '*';
						}
						for (size_t i = 0; i < tr.size(); ++i) {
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
								char ch = b.f.unit_type_can_fit_at(ut, xy{x, y}) ? '.' : '#';
								if (ch == '.' && (x - g.ox) % 8 == 0 && (y - g.oy) % 8 == 0) ch = '+';
								if (ch != '#') {
									for (unit_t* o : ptr(b.st.visible_units)) {
										if (!o->sprite || b.f.ut_building(o->unit_type) || o->unit_finder_bounding_box.to.x < 0) continue;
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
				for (unit_t* o : ptr(b.st.visible_units)) {
					if (!o->sprite || b.f.ut_building(o->unit_type) || o->unit_finder_bounding_box.to.x < 0) continue;
					bool scripted = false;
					for (const auto& t : tr) scripted = scripted || t.u == o;
					const xy p = o->sprite->position;
					if (scripted || p.x < x0 || p.x > x1 || p.y < y0 || p.y > y1) continue;
					const auto& bb = o->unit_finder_bounding_box;
					std::fprintf(stderr, "  * u=%d pos=%d,%d box=%d,%d..%d,%d\n", (int)o->index, p.x, p.y, bb.from.x, bb.from.y, bb.to.x, bb.to.y);
				}
				for (size_t i = 0; i < tr.size(); ++i) {
					const unit_t* u = tr[i].u;
					const xy p = u->sprite->position;
					if (p.x < x0 - 64 || p.x > x1 + 64 || p.y < y0 - 64 || p.y > y1 + 64) continue;
					std::fprintf(stderr, "  %c u=%d pos=%d,%d %s park=%d slot=%d,%d way=%d,%d stall=%d idle=%d push=%d cost=%u\n",
					             (char)(i < 10 ? '0' + i : 'a' + (i - 10) % 26), (int)u->index, p.x, p.y, u->path ? "walk" : "stop", u->flow_park,
					             u->flow_slot_x, u->flow_slot_y, u->flow_way_x, u->flow_way_y, u->flow_stall, u->flow_idle,
					             (int)(u->flow_push_until > frame), u->flow_cost);
				}
			}
		}
		if (trace && frame % 8 == 0) {
			for (size_t i = 0; i < tr.size(); ++i) {
				const unit_t* u = tr[i].u;
				std::fprintf(trace, "%d %d %d %d %d %d %d %d %d %d %d %d %d %d\n", frame, (int)i, u->sprite->position.x, u->sprite->position.y,
				             (int)u->movement_state, (int)u->pathing_collision_counter, tr[i].arrive, (int)u->order_type->id,
				             u->flow_phase, u->flow_stall, u->flow_slot_x, u->flow_slot_y, u->move_target.pos.x, u->move_target.pos.y);
			}
		}
		if (frame >= last_order_frame && all_idle) {
			if (++idle_run == 24 && res.settle == kTMax) res.settle = frame - 23;
		} else idle_run = 0;
		if (frame >= last_order_frame && all_arrived && res.settle != kTMax) break;
		if (frame >= last_order_frame && all_idle && idle_run >= 72) break;
	}
	if (trace) std::fclose(trace);
	if (std::getenv("FLOWBENCH_STATS") && (n_bystanders > 0 || !builds.empty())) {
		std::fprintf(stderr, "mode %d on the road: %d bystanders, buildings", mode, n_bystanders);
		for (const auto& bd : builds) std::fprintf(stderr, " (%d,%d) up at frame %d", bd.pos.x, bd.pos.y, bd.placed);
		std::fprintf(stderr, "\n");
	}
	if (std::getenv("FLOWBENCH_STATS") && mode == 1) {
		auto& w = bwgame::state_functions::flow_world();
		std::fprintf(stderr, "map %dx%d tiles | precompute: base %d x %.1fms  grid %d x %.1fms  field %d x %.2fms (%d around standing units) | searches: reach %d  way %d  park %d\n",
		             (int)b.game.map_tile_width, (int)b.game.map_tile_height,
		             w.n_base, w.n_base ? w.ms_base / w.n_base : 0, w.n_grid, w.n_grid ? w.ms_grid / w.n_grid : 0,
		             w.n_full + w.n_around, w.n_full + w.n_around ? w.ms_full / (w.n_full + w.n_around) : 0, w.n_around, w.n_reach, w.n_way, w.n_park);
		std::fprintf(stderr, "profile ms: class+nav %.1f  reach+field %.1f  park %.1f  aim %.1f  neighbors %.1f  blocked+way %.1f  choose %.1f  | total %.1f\n",
		             w.prof[0], w.prof[1], w.prof[2], w.prof[3], w.prof[4], w.prof[5], w.prof[6], w.prof[11]);
	}
	if (std::getenv("FLOWBENCH_CHECK_BASE") && mode == 1) {
		// The standable grid is built from the walkable tiles. It has to be
		// the same grid the engine's own fit test gives, for every size of
		// ground unit.
		const int gw = (int)b.game.map_tile_width * 4, gh = (int)b.game.map_tile_height * 4;
		std::vector<uint8_t> walk((size_t)gw * (size_t)gh), fast;
		for (int ty = 0; ty < gh; ++ty) {
			for (int tx = 0; tx < gw; ++tx) walk[(size_t)ty * (size_t)gw + (size_t)tx] = b.f.is_walkable(xy{tx * 8, ty * 8}) ? 1 : 0;
		}
		std::vector<std::array<int, 4>> seen;
		long long cells = 0, differ = 0;
		for (int id = 0; id < 228; ++id) {
			const bwgame::unit_type_t* ut = b.f.get_unit_type((UnitTypes)id);
			if (b.f.ut_building(ut) || b.f.ut_flyer(ut)) continue;
			const std::array<int, 4> dims = {ut->dimensions.from.x, ut->dimensions.from.y, ut->dimensions.to.x, ut->dimensions.to.y};
			if (std::find(seen.begin(), seen.end(), dims) != seen.end()) continue;
			seen.push_back(dims);
			flow_stand_from_tiles(walk, gw, gh, 8, dims.data(), &fast);
			long long d = 0;
			for (int ty = 0; ty < gh; ++ty) {
				for (int tx = 0; tx < gw; ++tx) {
					const bool e = b.f.unit_type_can_fit_at(ut, xy{tx * 8 + (dims[0] & 7), ty * 8 + (dims[1] & 7)});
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
		auto& w = bwgame::state_functions::flow_world();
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
				const bool fits = b.f.unit_type_can_fit_at(ut, xy{x, y});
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
		auto& w = bwgame::state_functions::flow_world();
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
	for (auto& t : tr) {
		if (t.arrive >= 0) {
			++res.arrived;
			sum += t.arrive;
			if (t.arrive > makespan) makespan = t.arrive;
		} else {
			sum += kTMax;
			makespan = kTMax;
		}
		stopped += t.stopped;
		live += t.live;
	}
	res.makespan = makespan;
	res.mean_arrival = tr.empty() ? 0 : sum / (double)tr.size();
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
	}

	if (std::getenv("FLOWBENCH_DEBUG")) std::fprintf(stderr, "init\n");
	auto global = std::make_unique<global_state>();
	try {
		global_init(*global, data_loading::data_files_directory(mpq_dir.c_str()));
	} catch (const std::exception& e) {
		std::fprintf(stderr, "global_init failed: %s\n", e.what());
		return 1;
	}

	if (std::getenv("FLOWBENCH_DEBUG")) std::fprintf(stderr, "global ok\n");
	std::vector<BenchScenario> scens;
	for (auto& s : all_scenarios()) {
		if (scen_names.empty()) scens.push_back(s);
		else for (auto& n : scen_names) if (n == s.name) scens.push_back(s);
	}

	FILE* cf = csv.empty() ? nullptr : std::fopen(csv.c_str(), "w");
	if (cf) std::fprintf(cf, "map,scenario,mode,seed,units,arrived,makespan,mean_arrival,stop_ratio,settle,ms_avg,ms_max,ms_max_run\n");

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
						std::fprintf(cf, "\"%s\",%s,%d,%d,%d,%d,%d,%.1f,%.4f,%d,%.3f,%.3f,%.3f\n", map.c_str(), sc.name, mode, seed,
						             r[mode].units, r[mode].arrived, r[mode].makespan, r[mode].mean_arrival, r[mode].stop_ratio,
						             r[mode].settle, r[mode].ms_avg, r[mode].ms_max, r[mode].ms_max_run);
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
						if (r[m].arrived != r[m].units) ++fails[m];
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
						const bool all0 = r[0].arrived == r[0].units, all1 = r[1].arrived == r[1].units;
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
	if (rows) {
		// A row = one map, one scenario, one seed, run in both modes. "earlier"
		// counts a row for flow when its last (mean) arrival is the earlier one;
		// a unit that never arrives counts as arriving at the frame limit.
		// last%% and mean%% are flow's time as a share of the original's, over
		// the rows in which every unit arrived in both modes.
		std::printf("\n%-9s %5s | %-13s | %-13s | %-13s | %-9s | %-13s | %-23s\n", "scenario", "rows", "all arrived", "flow earlier",
		            "flow / orig", "stops", "ms per frame", "slowest frame, flow ms");
		std::printf("%-9s %5s | %6s %6s | %6s %6s | %6s %6s | %9s | %6s %6s | %11s %11s\n", "", "", "orig", "flow", "last", "mean",
		            "last%", "mean%", "flow<=orig", "orig", "flow", "whole run", "after 1st s");
		for (size_t i = 0; i < tally.size(); ++i) {
			const Tally& t = tally[i];
			if (!t.rows) continue;
			char stops[24];
			std::snprintf(stops, sizeof(stops), "%d/%d", t.stop_lower, t.both);
			std::printf("%-9s %5d | %6d %6d | %6d %6d | %6.1f %6.1f | %9s | %6.3f %6.3f | %11.1f %11.1f\n",
			            i + 1 == tally.size() ? "ALL" : scens[i].name, t.rows, t.all[0], t.all[1], t.wins_last, t.wins_mean,
			            t.both ? 100.0 * t.last_ratio / t.both : 0.0, t.both ? 100.0 * t.mean_ratio / t.both : 0.0, stops,
			            t.ms_avg[0] / t.rows, t.ms_avg[1] / t.rows, t.ms_first[1], t.ms_later[1]);
		}
	}
	if (cf) std::fclose(cf);
	return 0;
}
