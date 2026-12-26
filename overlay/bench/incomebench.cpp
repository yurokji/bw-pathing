// incomebench: how much do N workers bring in from one base. Runs the engine
// without BWAPI or a window, with the number of workers held fixed.
//
//   incomebench <mpq_dir> <maps_dir> [--maps a,b|all] [--starts 1,2|all]
//               [--race t|p|z] [--workers 1-30] [--ways game,lock]
//               [--seeds N] [--frames N] [--csv out.csv]
//
// Two ways of mining:
//   game  every worker is sent to a mineral field once, and the game does the
//         rest: a worker that finds its field taken looks for a free one
//   lock  what bots do: every worker keeps its own field, and is sent back to
//         it by a click whenever the game sends it elsewhere
//
// Before that, one worker alone on each field gives the field's round trip,
// and a queue at every field how often it can give a load. From those follows
// about the most any way of mining could bring in ("ideal").
//
// There is no training, no building and no enemy in these runs: they measure
// the income at a given number of workers, not a build order.

#include "bwgame.h"
#include "actions.h"

#include "income_math.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

using namespace bwgame;

namespace {

enum { kWarmup = 2000 };       // frames before counting starts: the workers spread out
enum { kSurveyFrames = 4000 };
enum { kQueue = 5 };           // workers on every field, for none of them to stand empty
enum { kReleaseSpan = 240 };   // workers set out one by one within this many frames, about a round trip
enum { kBaseRange = 32 * 8 };  // a field this near the depot belongs to the base (the range in which a worker looks for a free field)
enum { kPatchMinerals = 20000 };
const double kSupplyShare = 100.0 / 8;  // a depot, pylon or overlord: 100 minerals for 8 workers

enum Way { WayGame = 0, WayLock = 1, WayCount = 2 };
const char* const kWayNames[WayCount] = {"game", "lock"};

struct Mined {
	double income = 0;  // minerals per 1000 frames
	double busy = 0;    // the part of the time the base's fields were being mined
	double clicks = 0;  // orders given per 1000 frames
};

// A game with one player and one base in it.
struct World {
	std::shared_ptr<game_state> game_p = std::make_shared<game_state>();
	std::unique_ptr<state> st_p = std::make_unique<state>();
	state& st;
	action_state action_st;
	action_functions f;
	unit_t* depot = nullptr;
	const unit_type_t* worker_type = nullptr;
	std::vector<unit_t*> patches;

	// state_functions copies st.global / st.game into references when it is
	// built, so they have to be set before f exists.
	static state& wire(state& s, global_state& g, game_state& gm) {
		s.global = &g;
		s.game = &gm;
		return s;
	}

	explicit World(global_state& g) : st(wire(*st_p, g, *game_p)), f(st, action_st) {}
	// The same game again, to go on from here on its own. (The unit types
	// live in the game state, which the copies share.)
	World(global_state& g, const World& src)
	    : game_p(src.game_p), st_p(new state(copy_state(*src.st_p))), st(wire(*st_p, g, *game_p)), f(st, action_st), worker_type(src.worker_type) {
		depot = same_unit(src.depot);
		for (const unit_t* p : src.patches) patches.push_back(same_unit(p));
	}
	unit_t* same_unit(const unit_t* u) { return u ? const_cast<unit_t*>(st.units_container.at(u->index)) : nullptr; }

	bool load(const std::string& map_path) {
		game_load_functions lf(st);
		try {
			lf.load_map_file(map_path.c_str(), [&]() {
				lf.setup_info.victory_condition = 0;
				lf.setup_info.starting_units = 0;
				for (int i = 0; i < 8; ++i) st.players[i].controller = i == 0 ? player_t::controller_occupied : player_t::controller_inactive;
			});
		} catch (const std::exception& e) {
			std::fprintf(stderr, "%s: %s\n", map_path.c_str(), e.what());
			return false;
		}
		for (int i = 0; i < 8; ++i) st.shared_vision[(size_t)i] = 1u << i;
		for (auto& rt : st.running_triggers) rt.clear();
		// Only the map's minerals and geysers stay. Its critters would walk
		// through the mineral line.
		std::vector<unit_t*> kill;
		for (unit_t* u : ptr(st.visible_units)) {
			if (u->owner < 8 || f.unit_is_critter(u)) kill.push_back(u);
		}
		for (unit_t* u : kill) f.kill_unit(u);
		return true;
	}

	std::vector<xy> starts() const {
		std::vector<xy> r;
		for (xy p : game_p->start_locations) {
			if (p.x <= 0 && p.y <= 0) continue;
			if (p.x >= (int)game_p->map_width || p.y >= (int)game_p->map_height) continue;
			r.push_back(p);
		}
		return r;
	}

	// The town hall at a start location, as a melee game places it, and the
	// base's mineral fields with enough in them not to run out.
	bool settle(xy start, race_t race) {
		game_load_functions lf(st);
		st.players[0].race = race;
		lf.create_starting_units(0, start, race);
		std::vector<unit_t*> workers;
		for (unit_t* u : ptr(st.visible_units)) {
			if (u->owner != 0) continue;
			if (f.ut_worker(u)) workers.push_back(u);
			if (f.ut_resource_depot(u)) depot = u;
		}
		if (!depot || workers.empty()) return false;
		worker_type = workers[0]->unit_type;
		// Every run makes its own.
		for (unit_t* u : workers) f.kill_unit(u);
		for (unit_t* u : ptr(st.visible_units)) {
			if (f.unit_is_mineral_field(u) && f.units_distance(depot, u) <= kBaseRange) patches.push_back(u);
		}
		for (unit_t* u : patches) f.set_unit_resources(u, kPatchMinerals);
		return !patches.empty();
	}

	void send(unit_t* worker, unit_t* patch) {
		f.action_select(0, worker);
		f.action_default_order(0, patch->sprite->position, patch, nullptr, false);
	}
};

// One worker for every entry of `fields` (an index into the base's patches),
// each sent to that field.
struct Miners {
	World w;
	std::vector<unit_t*> workers;
	std::vector<unit_t*> field;
	std::vector<int> release;
	Way way;
	int frame = 0;
	long long clicks = 0;

	Miners(global_state& g, const World& base, const std::vector<int>& fields, Way way, int seed) : w(g, base), way(way) {
		w.st.lcg_rand_state = (uint32_t)(42 + seed * 1000003);
		game_load_functions lf(w.st);
		uint32_t rs = (uint32_t)(seed * 9176 + 77);
		for (int i : fields) {
			unit_t* u = lf.create_starting_unit(w.worker_type, w.depot->sprite->position, 0);
			if (!u) error("no room for worker %d", (int)workers.size() + 1);
			rs = rs * 1664525u + 1013904223u;
			workers.push_back(u);
			field.push_back(w.patches[(size_t)i]);
			release.push_back((int)((rs >> 16) % kReleaseSpan));
		}
	}

	void step() {
		for (size_t i = 0; i < workers.size(); ++i) {
			unit_t* u = workers[i];
			const bool out = frame == release[i];
			const bool strayed = way == WayLock && frame > release[i] && u->order_type->id == Orders::MoveToMinerals && u->order_target.unit && u->order_target.unit != field[i];
			if (!out && !strayed) continue;
			w.send(u, field[i]);
			++clicks;
		}
		w.f.next_frame();
		++frame;
	}

	int mined() const { return w.st.total_minerals_gathered[0]; }
	int fields_busy() const {
		int n = 0;
		for (const unit_t* p : w.patches) n += p->building.resource.is_being_gathered ? 1 : 0;
		return n;
	}
};

Mined mine(global_state& g, const World& base, const std::vector<int>& fields, Way way, int seed, int frames) {
	Miners m(g, base, fields, way, seed);
	while (m.frame < kWarmup) m.step();
	const int mined0 = m.mined();
	const long long clicks0 = m.clicks;
	long long busy = 0;
	for (int i = 0; i < frames; ++i) {
		m.step();
		busy += m.fields_busy();
	}
	Mined r;
	r.income = (m.mined() - mined0) * 1000.0 / frames;
	r.clicks = (double)(m.clicks - clicks0) * 1000.0 / frames;
	r.busy = (double)busy / ((double)frames * (double)base.patches.size());
	return r;
}

// The mean number of frames from one load to the next at each field, after the
// warmup. 0: there were not two of them.
std::vector<double> load_intervals(Miners& m) {
	const size_t n = m.w.patches.size();
	std::vector<int> left(n), first(n, -1), last(n, -1), loads(n);
	while (m.frame < kWarmup) m.step();
	for (size_t i = 0; i < n; ++i) left[i] = m.w.patches[i]->building.resource.resource_count;
	for (int f = 0; f < kSurveyFrames; ++f) {
		m.step();
		for (size_t i = 0; i < n; ++i) {
			const int now = m.w.patches[i]->building.resource.resource_count;
			if (now == left[i]) continue;
			left[i] = now;
			if (first[i] < 0) first[i] = m.frame;
			else ++loads[i];
			last[i] = m.frame;
		}
	}
	std::vector<double> r(n);
	for (size_t i = 0; i < n; ++i) {
		if (loads[i]) r[i] = (double)(last[i] - first[i]) / loads[i];
	}
	return r;
}

std::vector<IncomePatch> survey(global_state& g, const World& base) {
	std::vector<IncomePatch> r(base.patches.size());
	std::vector<int> all;
	for (int i = 0; i < (int)r.size(); ++i) {
		Miners alone(g, base, {i}, WayLock, 0);
		r[(size_t)i].trip = load_intervals(alone)[(size_t)i];
		all.insert(all.end(), kQueue, i);
	}
	Miners queues(g, base, all, WayLock, 0);
	const std::vector<double> hold = load_intervals(queues);
	for (size_t i = 0; i < r.size(); ++i) r[i].hold = hold[i];
	return r;
}

std::vector<std::string> split_csv(const std::string& s) {
	std::vector<std::string> r;
	size_t a = 0;
	while (a <= s.size()) {
		const size_t b = std::min(s.find(',', a), s.size());
		if (b > a) r.push_back(s.substr(a, b - a));
		a = b + 1;
	}
	return r;
}

struct Options {
	std::vector<std::string> maps = {"(4)Lost Temple.scm"};
	std::vector<int> starts = {1};  // empty = all
	std::vector<int> counts = income_parse_counts("1-30");
	std::vector<Way> ways = {WayGame, WayLock};
	race_t race = race_t::terran;
	int seeds = 8;
	int frames = 6000;
	std::string csv;
};

const char* race_name(race_t r) { return r == race_t::zerg ? "zerg" : r == race_t::terran ? "terran" : "protoss"; }

// The tables for one base. False: nothing to mine there.
bool bench_base(global_state& g, const World& map, const std::string& name, int start_n, xy start, const Options& o, FILE* csv) {
	World base(g, map);
	if (!base.settle(start, o.race)) {
		std::printf("%s  start %d: no mineral fields near it\n\n", name.c_str(), start_n);
		return false;
	}
	const double cost = base.worker_type->mineral_cost + kSupplyShare;
	const int build = base.worker_type->build_time;
	std::printf("%s  start %d (tile %d,%d)  %s  %d fields\n\n", name.c_str(), start_n, start.x / 32, start.y / 32, race_name(o.race), (int)base.patches.size());

	const std::vector<IncomePatch> patches = survey(g, base);
	for (size_t i = 0; i < patches.size(); ++i) {
		if (patches[i].trip > 0 && patches[i].hold > 0) continue;
		std::printf("  no worker can mine the field at %d,%d\n\n", base.patches[i]->sprite->position.x, base.patches[i]->sprite->position.y);
		return false;
	}
	// Workers go to the fields in this order, one each, then a second each.
	std::vector<int> order;
	for (int i = 0; i < (int)patches.size(); ++i) order.push_back(i);
	std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return patches[(size_t)a].trip < patches[(size_t)b].trip; });

	std::printf("  field  at          trip   hold  workers\n");
	for (size_t k = 0; k < order.size(); ++k) {
		const IncomePatch& p = patches[(size_t)order[k]];
		const xy at = base.patches[(size_t)order[k]]->sprite->position;
		std::printf("  %5d  %4d,%-4d %6.1f %6.1f %8.2f\n", (int)k + 1, at.x, at.y, p.trip, p.hold, p.trip / p.hold);
	}
	const double full = income_saturation(patches);
	std::printf("  all fields busy with %.1f workers if none ever waits: %.0f minerals per 1000 frames\n\n", full, income_ideal(full, patches));

	std::printf("  %7s %6s", "", "ideal");
	for (Way way : o.ways) std::printf(" | %-36s", kWayNames[way]);
	std::printf("\n  %7s %6s", "workers", "income");
	for (size_t i = 0; i < o.ways.size(); ++i) std::printf(" | %6s %5s %6s %7s %4s %3s", "income", "each", "+1", "payback", "busy", "clk");
	std::printf("\n");
	std::vector<std::vector<IncomePoint>> curve(o.ways.size());
	for (int n : o.counts) {
		std::vector<int> fields;
		for (int i = 0; i < n; ++i) fields.push_back(order[(size_t)i % order.size()]);
		std::printf("  %7d %6.0f", n, income_ideal(n, patches));
		for (size_t wi = 0; wi < o.ways.size(); ++wi) {
			Mined mean;
			for (int seed = 0; seed < o.seeds; ++seed) {
				const Mined m = mine(g, base, fields, o.ways[wi], seed, o.frames);
				mean.income += m.income / o.seeds;
				mean.busy += m.busy / o.seeds;
				mean.clicks += m.clicks / o.seeds;
				if (csv) {
					std::fprintf(csv, "\"%s\",%d,%s,%d,%s,%d,%d,%.2f,%.4f,%.2f\n", name.c_str(), start_n, race_name(o.race), (int)base.patches.size(), kWayNames[o.ways[wi]], seed, n, m.income, m.busy, m.clicks);
				}
			}
			std::printf(" | %6.0f %5.1f", mean.income, mean.income / n);
			auto& c = curve[wi];
			if (c.empty()) {
				std::printf(" %6s %7s", "", "");
			} else {
				const double gain = (mean.income - c.back().income) / (n - c.back().workers);
				const double back = income_payback(gain, cost, build);
				std::printf(" %6.1f", gain);
				if (back < 0) std::printf(" %7s", "never");
				else if (back > 99999) std::printf(" %7s", ">99999");
				else std::printf(" %7.0f", back);
			}
			std::printf(" %3.0f%% %3.0f", mean.busy * 100, mean.clicks);
			c.push_back({n, mean.income});
		}
		std::printf("\n");
		std::fflush(stdout);
	}

	std::printf("\n  best number of workers if they are all ordered now and only the next frames count\n  (%.1f minerals and %d frames each)\n", cost, build);
	std::printf("  %7s %6s", "frames", "time");
	for (Way way : o.ways) std::printf(" %6s", kWayNames[way]);
	std::printf("\n");
	for (int t : {1500, 2000, 3000, 5000, 8000, 12000, 20000}) {
		const int s = t * 42 / 1000;  // 42 ms a frame on the fastest speed
		std::printf("  %7d %3d:%02d", t, s / 60, s % 60);
		for (auto& c : curve) std::printf(" %6d", income_best_count(c, t, cost, build));
		std::printf("\n");
	}
	std::printf("\n");
	return true;
}

int usage() {
	std::fprintf(stderr,
	             "usage: incomebench <mpq_dir> <maps_dir> [--maps a,b|all] [--starts 1,2|all] [--race t|p|z]\n"
	             "                   [--workers 1-30] [--ways game,lock] [--seeds N] [--frames N] [--csv f]\n");
	return 2;
}

bool parse(int argc, char** argv, Options* o) {
	for (int i = 3; i < argc; ++i) {
		const std::string a = argv[i];
		if (i + 1 >= argc) return false;
		const std::string v = argv[++i];
		if (a == "--maps") o->maps = split_csv(v);
		else if (a == "--starts") {
			o->starts = v == "all" ? std::vector<int>() : income_parse_counts(v);
			if (v != "all" && o->starts.empty()) return false;
		} else if (a == "--workers") o->counts = income_parse_counts(v);
		else if (a == "--race") {
			if (v == "t") o->race = race_t::terran;
			else if (v == "p") o->race = race_t::protoss;
			else if (v == "z") o->race = race_t::zerg;
			else return false;
		} else if (a == "--ways") {
			o->ways.clear();
			for (auto& s : split_csv(v)) {
				if (s == kWayNames[WayGame]) o->ways.push_back(WayGame);
				else if (s == kWayNames[WayLock]) o->ways.push_back(WayLock);
				else return false;
			}
		} else if (a == "--seeds") o->seeds = std::atoi(v.c_str());
		else if (a == "--frames") o->frames = std::atoi(v.c_str());
		else if (a == "--csv") o->csv = v;
		else return false;
	}
	return !o->maps.empty() && !o->counts.empty() && !o->ways.empty() && o->seeds > 0 && o->frames > 0;
}

}

int main(int argc, char** argv) {
	Options o;
	if (argc < 3 || !parse(argc, argv, &o)) return usage();
	const std::string maps_dir = argv[2];

	auto global = std::make_unique<global_state>();
	try {
		global_init(*global, data_loading::data_files_directory(argv[1]));
	} catch (const std::exception& e) {
		std::fprintf(stderr, "cannot read the game's files in %s: %s\n", argv[1], e.what());
		return 1;
	}

	if (o.maps.size() == 1 && o.maps[0] == "all") {
		o.maps.clear();
		for (const auto& e : std::filesystem::directory_iterator(maps_dir)) {
			const std::string ext = e.path().extension().string();
			if (e.is_regular_file() && (ext == ".scm" || ext == ".scx")) o.maps.push_back(e.path().filename().string());
		}
		std::sort(o.maps.begin(), o.maps.end());
	}
	FILE* csv = nullptr;
	if (!o.csv.empty()) {
		csv = std::fopen(o.csv.c_str(), "w");
		if (!csv) {
			std::fprintf(stderr, "cannot write %s\n", o.csv.c_str());
			return 1;
		}
		std::fprintf(csv, "map,start,race,fields,way,seed,workers,income,busy,clicks\n");
	}

	int failed = 0;
	for (const std::string& name : o.maps) {
		World map(*global);
		if (!map.load(maps_dir + "/" + name)) {
			++failed;
			continue;
		}
		const std::vector<xy> starts = map.starts();
		std::vector<int> which = o.starts;
		if (which.empty()) {
			for (int i = 1; i <= (int)starts.size(); ++i) which.push_back(i);
		}
		for (int s : which) {
			if (s > (int)starts.size()) {
				std::fprintf(stderr, "%s has %d start locations, no number %d\n", name.c_str(), (int)starts.size(), s);
				++failed;
				continue;
			}
			try {
				if (!bench_base(*global, map, name, s, starts[(size_t)s - 1], o, csv)) ++failed;
			} catch (const std::exception& e) {
				std::fprintf(stderr, "\n%s start %d: %s\n", name.c_str(), s, e.what());
				++failed;
			}
		}
	}
	if (csv) std::fclose(csv);
	return failed ? 1 : 0;
}
