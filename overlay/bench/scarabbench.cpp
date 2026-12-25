// scarabbench: fire scarabs at a worker in the engine itself and write down how
// each one ended. For overlay/video3.
//
//   scarabbench <mpq_dir> <maps_dir> [--map name] [--shots N] [--scene field,base]
//               [--run still,straight,...] [--fix 0,1] [--clicks N] [--radius px]
//               [--csv out.csv] [--trace out.csv]
//
// Runs: still, straight, circle, square, stop, mine, gas, shuttle.
// Fix 1: the scarab's order is worked out every frame (the game: every ninth)
// and it aims anew as soon as its target stands still.
//
// A shot is a copy of one prepared game, so shots do not affect each other.

// The game setup is flowbench's. It is taken in whole, so that this experiment
// changes no file that other work is changing.
#define main flowbench_main
#include "flowbench.cpp"
#undef main

namespace {

struct ShotResult {
	bool ok = false;
	const char* end = "?";   // hit, miss (blew up, victim unharmed), dud (time ran out), open (still going)
	int frames = 0;
	int first_gap = 0, min_gap = 9999;
	int waiting = 0;         // frames spent standing on the predicted spot
	int blocked = 0;         // frames spent standing short of it
	int lost_target = 0;     // frame at which the target went out of reach (gas, shuttle), or 0
	int others = 0;          // other workers hurt
};

struct ShotRng {
	uint32_t s;
	double operator()() {
		s = s * 1103515245u + 12345u;
		return (double)((s >> 8) & 0x7fffff) / 8388608.0;
	}
};

struct ScarabRun {
	std::unique_ptr<BenchRun> bp;
	unit_t* reaver = nullptr;
	unit_t* gas = nullptr;
	std::vector<unit_t*> workers;
	xy spot{};               // the middle of the fight
};

int life(const unit_t* u) {
	return (u->hp + u->shield_points).integer_part();
}

unit_t* nearest_unit(BenchRun& b, xy p, UnitTypes type) {
	unit_t* best = nullptr;
	long long bd = 0;
	for (unit_t* u : ptr(b.st.visible_units)) {
		const bool match = type == UnitTypes::Resource_Mineral_Field ? b.f.unit_is_mineral_field(u) : b.f.unit_is(u, type);
		if (!match) continue;
		const long long dx = u->sprite->position.x - p.x, dy = u->sprite->position.y - p.y;
		const long long d = dx * dx + dy * dy;
		if (!best || d < bd) best = u, bd = d;
	}
	return best;
}

void click(BenchRun& b, unit_t* u, xy p) {
	b.f.action_select(1, std::vector<unit_t*>{u});
	b.f.action_order(1, b.f.get_order_type(Orders::Move), p, nullptr, nullptr, false);
}

void click(BenchRun& b, unit_t* u, unit_t* target) {
	b.f.action_select(1, std::vector<unit_t*>{u});
	b.f.action_default_order(1, target->sprite->position, target, target->unit_type, false);
}

bool prepare(global_state& g, const std::string& map, bool base, ScarabRun& r) {
	r.bp = std::make_unique<BenchRun>(g);
	BenchRun& b = *r.bp;
	if (!b.load(map, 2, false, false)) return false;
	b.st.follow_force_mode = 0;  // the original movement
	for (int i = 0; i < 2; ++i) b.st.current_minerals[(size_t)i] = b.st.current_gas[(size_t)i] = 5000;

	const unit_type_t* rt = b.f.get_unit_type(UnitTypes::Protoss_Reaver);
	const xy far = b.starts.size() > 1 ? b.starts.back() : b.center_spot;
	r.reaver = b.f.trigger_create_unit(rt, far, 0);
	if (!r.reaver) return std::fprintf(stderr, "no room for the reaver\n"), false;
	b.f.action_select(0, std::vector<unit_t*>{r.reaver});
	if (!b.f.action_train_fighter(0)) return std::fprintf(stderr, "the reaver refused to build a scarab\n"), false;

	r.spot = b.center_spot;
	if (base) {
		xy home{};
		for (xy p : b.game.start_locations) {
			if (p.x > 0 && p.y > 0 && p.x < (int)b.game.map_width && p.y < (int)b.game.map_height) {
				home = p;
				break;
			}
		}
		if (!b.f.trigger_create_unit(b.f.get_unit_type(UnitTypes::Protoss_Nexus), home, 1)) return std::fprintf(stderr, "no room for the nexus\n"), false;
		if (unit_t* geyser = nearest_unit(b, home, UnitTypes::Resource_Vespene_Geyser)) {
			// The way build_refinery does it: the geyser itself turns into the building.
			const unit_type_t* at = b.f.get_unit_type(UnitTypes::Protoss_Assimilator);
			b.f.add_completed_unit(geyser, -1, true);
			b.f.u_unset_status_flag(geyser, unit_t::status_flag_completed);
			b.f.set_unit_owner(geyser, 1, false);
			b.f.set_sprite_owner(geyser, 1);
			b.f.morph_unit(geyser, at);
			b.f.finish_building_unit(geyser);
			b.f.complete_unit(geyser);
			r.gas = geyser;
		}
		if (!r.gas) std::fprintf(stderr, "no geyser near the start: the gas runs are left out\n");
		const unit_type_t* pt = b.f.get_unit_type(UnitTypes::Protoss_Probe);
		for (int i = 0; i < 12; ++i) {
			unit_t* m = nearest_unit(b, home, UnitTypes::Resource_Mineral_Field);
			unit_t* u = b.f.trigger_create_unit(pt, home + xy(0, 80), 1);
			if (!u || !m) return std::fprintf(stderr, "no worker or no minerals\n"), false;
			r.workers.push_back(u);
			click(b, u, m);
		}
		r.spot = home;
	}
	for (int i = 0; i < 3000 && (b.f.unit_scarab_count(r.reaver) == 0 || i < 600); ++i) b.f.next_frame();
	if (b.f.unit_scarab_count(r.reaver) == 0) return std::fprintf(stderr, "the scarab was never finished\n"), false;
	return true;
}

ShotResult shoot(global_state& g, const ScarabRun& tmpl, const std::string& run, bool base, bool fix, int clicks, int radius, int shot, FILE* trace) {
	ShotResult res;
	BenchRun b(g, *tmpl.bp);
	ShotRng rnd{(uint32_t)shot * 7919u + 17u};
	b.st.lcg_rand_state = 42u + (uint32_t)shot;
	unit_t* reaver = b.same_unit(tmpl.reaver);

	unit_t* victim = nullptr;
	std::vector<std::pair<unit_t*, int>> others;
	if (base) {
		for (int wait = 0; wait < 200 && !victim; ++wait) {
			unit_t* u = b.same_unit(tmpl.workers[(size_t)(rnd() * (double)tmpl.workers.size())]);
			if (!b.f.us_hidden(u)) victim = u;
			for (int i = (int)(rnd() * 60); i > 0; --i) b.f.next_frame();
			if (victim && b.f.us_hidden(victim)) victim = nullptr;
		}
	} else {
		victim = b.f.trigger_create_unit(b.f.get_unit_type(UnitTypes::Protoss_Probe), tmpl.spot, 1);
	}
	if (!victim) return res;

	// The reaver, 80 to 256 pixels off, on ground from which a scarab can walk over.
	const unit_type_t* rt = reaver->unit_type;
	const xy v0 = victim->sprite->position;
	double angle = 0;
	bool placed = false;
	for (int i = 0; i < 300 && !placed; ++i) {
		angle = rnd() * 6.283185307;
		const double d = 80 + rnd() * 176;
		const xy p{v0.x + (int)(std::cos(angle) * d), v0.y + (int)(std::sin(angle) * d)};
		if (p.x < 64 || p.y < 64 || p.x >= (int)b.game.map_width - 64 || p.y >= (int)b.game.map_height - 64) continue;
		if (!b.f.unit_type_can_fit_at(rt, p) || !b.f.is_reachable(v0, p) || b.touches(rt, p, 2)) continue;
		b.f.stop_unit(reaver);
		b.f.move_unit(reaver, p);
		b.f.set_unit_heading(reaver, b.f.xy_direction(v0 - p));
		placed = true;
	}
	if (!placed) return res;

	if (run == "gas" && !tmpl.gas) return res;
	unit_t* shuttle = nullptr;
	if (run == "shuttle") {
		shuttle = b.f.trigger_create_unit(b.f.get_unit_type(UnitTypes::Protoss_Shuttle), v0 + xy((int)(-std::cos(angle) * 96), (int)(-std::sin(angle) * 96)), 1);
		if (!shuttle) return res;
	}
	for (unit_t* w : tmpl.workers) {
		unit_t* u = b.same_unit(w);
		if (u != victim) others.push_back({u, life(u)});
	}

	unit_t* scarab = b.f.release_fighter(reaver);
	if (!scarab) return res;
	b.f.set_unit_order(scarab, scarab->unit_type->attack_unit, victim);
	const auto id = b.f.get_unit_id(scarab), vid = b.f.get_unit_id(victim);
	const int life0 = life(victim);
	res.ok = true;
	res.first_gap = b.f.units_distance(scarab, victim);

	// Where the worker runs: `path` holds the corners of its laps.
	std::vector<xy> path;
	size_t at = 0;
	const double away = angle + 3.14159265;
	if (run == "straight" || run == "stop") path.push_back(xy{v0.x + (int)(std::cos(away) * 3500), v0.y + (int)(std::sin(away) * 3500)});
	if (run == "circle" || run == "square") {
		const int n = run == "square" ? 4 : clicks;
		const double cx = v0.x - std::sin(away) * radius, cy = v0.y + std::cos(away) * radius;
		for (int i = 1; i <= n; ++i) {
			const double a = away - 1.570796 + 6.283185307 * i / n;
			path.push_back(xy{(int)(cx + std::cos(a) * radius), (int)(cy + std::sin(a) * radius)});
		}
	}
	for (xy& p : path) p = b.f.restrict_pos_to_map_bounds(p);
	if (!path.empty()) click(b, victim, path[0]);
	if (run == "still") {
		b.f.action_select(1, std::vector<unit_t*>{victim});
		b.f.action_stop(1, false);
	}
	if (run == "gas") click(b, victim, b.same_unit(tmpl.gas));
	if (shuttle) click(b, victim, shuttle);

	bool blew = false;
	xy last = scarab->sprite->position;
	for (int fr = 1; fr <= 800; ++fr) {
		if (fix && b.f.get_unit(id) == scarab && scarab->order_state != 6) {
			scarab->order_process_timer = 0;
			unit_t* t = scarab->order_target.unit;
			if (t && !b.f.u_movement_flag(t, 2)) scarab->move_target_timer = 0;
		}
		b.f.next_frame();
		res.frames = fr;
		const bool alive = b.f.get_unit(id) == scarab && scarab->sprite;
		const bool victim_alive = b.f.get_unit(vid) == victim && victim->sprite;
		if (!alive) {
			// The blast is a bullet of its own: give it a moment to land.
			for (int i = 0; i < 24; ++i) b.f.next_frame();
			const bool hurt = b.f.get_unit(vid) != victim || !victim->sprite || life(victim) < life0;
			res.end = hurt ? "hit" : blew ? "miss" : "dud";
			break;
		}
		if (scarab->order_state == 6) blew = true;
		const xy p = scarab->sprite->position, goal = scarab->move_target.pos;
		if (!blew && p == last) {
			if (std::abs(goal.x - p.x) + std::abs(goal.y - p.y) <= 4) ++res.waiting;
			else ++res.blocked;
		}
		last = p;
		if (victim_alive && !b.f.us_hidden(victim)) res.min_gap = std::min(res.min_gap, b.f.units_distance(scarab, victim));
		if (!blew && !res.lost_target && !scarab->order_target.unit) res.lost_target = fr;
		if (trace && victim_alive) {
			std::fprintf(trace, "%s,%s,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\n", base ? "base" : "field", run.c_str(), (int)fix, shot, fr, p.x, p.y,
			             victim->sprite->position.x, victim->sprite->position.y, goal.x, goal.y, (int)scarab->order_process_timer);
		}
		if (victim_alive) {
			if (run == "stop" && fr == 24) {
				b.f.action_select(1, std::vector<unit_t*>{victim});
				b.f.action_stop(1, false);
			}
			if (path.size() > 1) {
				// The next click comes a little before the corner, or the worker would brake there.
				const xy q = victim->sprite->position, c = path[at];
				const int dx = q.x - c.x, dy = q.y - c.y;
				if (dx * dx + dy * dy < 24 * 24) {
					at = (at + 1) % path.size();
					click(b, victim, path[at]);
				}
			}
		}
	}
	if (res.end[0] == '?') res.end = "open";
	for (auto& o : others) {
		if (!o.first->sprite || life(o.first) < o.second) ++res.others;
	}
	return res;
}

}  // namespace

int main(int argc, char** argv) {
	if (argc < 3) {
		std::fprintf(stderr, "usage: scarabbench <mpq_dir> <maps_dir> [--map name] [--shots N] [--scene field,base] [--run a,b] [--fix 0,1] [--clicks N] [--radius px] [--csv f] [--trace f]\n");
		return 2;
	}
	std::string map = "(4)Lost Temple.scm", csv, trace;
	std::vector<std::string> scenes = {"field", "base"}, runs = {"still", "straight", "circle", "square", "stop", "mine", "gas", "shuttle"}, fixes = {"0", "1"};
	int shots = 200, clicks = 12, radius = 72;
	for (int i = 3; i + 1 < argc; i += 2) {
		const std::string a = argv[i];
		if (a == "--map") map = argv[i + 1];
		else if (a == "--shots") shots = std::atoi(argv[i + 1]);
		else if (a == "--scene") scenes = split_csv(argv[i + 1]);
		else if (a == "--run") runs = split_csv(argv[i + 1]);
		else if (a == "--fix") fixes = split_csv(argv[i + 1]);
		else if (a == "--clicks") clicks = std::max(3, std::atoi(argv[i + 1]));
		else if (a == "--radius") radius = std::max(16, std::atoi(argv[i + 1]));
		else if (a == "--csv") csv = argv[i + 1];
		else if (a == "--trace") trace = argv[i + 1];
		else return std::fprintf(stderr, "unknown option %s\n", a.c_str()), 2;
	}
	auto global = std::make_unique<global_state>();
	try {
		global_init(*global, data_loading::data_files_directory(argv[1]));
	} catch (const std::exception& e) {
		std::fprintf(stderr, "global_init failed: %s\n", e.what());
		return 1;
	}
	FILE* cf = csv.empty() ? nullptr : std::fopen(csv.c_str(), "w");
	FILE* tf = trace.empty() ? nullptr : std::fopen(trace.c_str(), "w");
	if (cf) std::fprintf(cf, "scene,run,fix,shot,end,frames,first_gap,min_gap,waiting,blocked,lost_target,others\n");
	if (tf) std::fprintf(tf, "scene,run,fix,shot,frame,scarab_x,scarab_y,worker_x,worker_y,goal_x,goal_y,order_timer\n");
	std::printf("%-6s %-9s %3s %6s | %6s %6s %6s %6s | %7s %7s %7s\n", "scene", "run", "fix", "shots", "hit%", "miss%", "dud%", "open%", "wait", "blocked", "others");
	int bad = 0;
	for (const auto& scene : scenes) {
		const bool base = scene == "base";
		ScarabRun tmpl;
		try {
			if (!prepare(*global, (std::filesystem::path(argv[2]) / map).string(), base, tmpl)) {
				++bad;
				continue;
			}
		} catch (const std::exception& e) {
			std::fprintf(stderr, "%s: %s\n", scene.c_str(), e.what());
			++bad;
			continue;
		}
		for (const auto& run : runs) {
			if (!base && (run == "mine" || run == "gas")) continue;
			for (const auto& fx : fixes) {
				const bool fix = fx == "1";
				int n = 0, hit = 0, miss = 0, dud = 0, open = 0, errors = 0;
				long long wait = 0, blocked = 0, others = 0;
				for (int s = 0; s < shots; ++s) {
					ShotResult r;
					try {
						r = shoot(*global, tmpl, run, base, fix, clicks, radius, s, s < 3 ? tf : nullptr);
					} catch (const std::exception& e) {
						if (!errors++) std::fprintf(stderr, "%s %s shot %d: %s\n", scene.c_str(), run.c_str(), s, e.what());
						continue;
					}
					if (!r.ok) continue;
					++n;
					const std::string e = r.end;
					if (e == "hit") ++hit;
					else if (e == "miss") ++miss;
					else if (e == "dud") ++dud;
					else ++open;
					wait += r.waiting, blocked += r.blocked, others += r.others;
					if (cf) std::fprintf(cf, "%s,%s,%d,%d,%s,%d,%d,%d,%d,%d,%d,%d\n", scene.c_str(), run.c_str(), (int)fix, s, r.end, r.frames, r.first_gap, r.min_gap, r.waiting, r.blocked, r.lost_target, r.others);
				}
				if (!n) {
					std::printf("%-6s %-9s %3d      0 | no shot could be set up\n", scene.c_str(), run.c_str(), (int)fix);
					continue;
				}
				const double k = 100.0 / n;
				std::printf("%-6s %-9s %3d %6d | %6.1f %6.1f %6.1f %6.1f | %7.1f %7.1f %7.2f\n", scene.c_str(), run.c_str(), (int)fix, n, hit * k, miss * k, dud * k, open * k,
				            (double)wait / n, (double)blocked / n, (double)others / n);
				std::fflush(stdout);
				if (errors) ++bad;
			}
		}
	}
	if (cf) std::fclose(cf);
	if (tf) std::fclose(tf);
	return bad ? 1 : 0;
}
