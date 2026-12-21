// Flow follow mode, engine side. Included inside bwgame::state_functions.
//
// Original mode asks the pathfinder for a list of points and walks it, and
// when it bumps into a unit it waits, sidesteps or re-paths. Flow mode keeps
// the engine's body rules (size, speed, turn rate, terrain and unit
// collision) and replaces the rest:
//
//   1. per unit size, a grid of cells the unit can stand on (terrain, plus
//      buildings and minerals), refreshed when a building appears or dies
//   2. per destination, the cost to reach it from every cell of the map,
//      shared by every unit sent there
//   3. per unit per frame, a heading chosen from that cost and from where
//      the neighbors will be in the next frames
//   4. per unit, a parking spot next to the destination when the clicked
//      point is already taken

struct flow_goal_memo_t {
	int tx = -1, ty = -1, comp = -1;
	uint32_t version = 0;
	int gx = -1, gy = -1;
};

struct flow_class_t {
	std::array<int, 4> dims{};
	std::vector<uint8_t> base;  // terrain only
	FlowGrid grid;              // terrain + static units
	uint32_t static_sig = 0;
	int sig_frame = -100000;
	std::vector<std::unique_ptr<FlowField>> full;
	std::vector<std::unique_ptr<FlowField>> around;  // fields that lead around standing units
	std::vector<uint8_t> closed;                     // scratch: the cells those units close
	std::vector<flow_goal_memo_t> memo;
	size_t memo_next = 0;
};

struct flow_world_t {
	uint64_t map_sig = 0;
	std::vector<uint8_t> walk;  // walkable 8x8 tiles of this map
	std::vector<std::unique_ptr<flow_class_t>> classes;
	uint64_t tick = 0;
	int budget_frame = -1;  // heavy builds are rationed per frame, see flow_budget_take
	int budget_used = 0;
	// How much precomputation was done, and what it cost (milliseconds).
	int n_base = 0;
	int n_grid = 0;
	int n_full = 0;
	int n_around = 0;
	double ms_base = 0;
	double ms_grid = 0;
	double ms_full = 0;
	int n_reach = 0; // searches for the goal inside the local window
	int n_way = 0;   // searches for a way around stationary units
	int n_park = 0;  // searches for a place to stop
	int n_yield = 0; // searches for ground clear of a unit with the right of way
	FlowDetour detour;
	FlowDetour detour2;
	std::vector<uint16_t> labels_a, labels_b;
	double prof[12] = {};
};

struct flow_timer_t {
	std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
	double& sink;
	explicit flow_timer_t(double& s) : sink(s) {}
	~flow_timer_t() {
		sink += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
	}
};

// Where the per-frame time goes (build with -DFLOW_PROFILE).
struct flow_lap_t {
#ifdef FLOW_PROFILE
	std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
	std::chrono::steady_clock::time_point t = t0;
	void lap(int i) {
		const auto n = std::chrono::steady_clock::now();
		flow_world().prof[i] += std::chrono::duration<double, std::milli>(n - t).count();
		t = n;
	}
	~flow_lap_t() {
		flow_world().prof[11] += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
	}
#else
	void lap(int) {}
#endif
};

// Debugging: one unit's decisions, one line per frame.
struct flow_debug_t {
	const void* unit = nullptr;  // null with `all` set = every unit
	FILE* out = nullptr;
	bool all = false;
	int frame_from = 0;
	int frame_to = 0x7fffffff;
};

static flow_debug_t& flow_debug() {
	static flow_debug_t d;
	return d;
}

static flow_world_t& flow_world() {
	static flow_world_t w;
	return w;
}

static void flow_world_reset() {
	flow_world() = flow_world_t();
}

enum {
	kFlowShare = 10 * 40,        // goals within this walk of each other share one whole-map field
	kFlowDirectCells = 40,       // goal this close (cells, each axis): plan straight to the stopping place
	kFlowCrowd = 10 * 80,        // parked units block the road this close to the goal: stop where there is room
	kFlowFullCap = 16,
	kFlowBuildCellsPerFrame = 600000,  // grids and whole-map fields built in one frame: this many cells' worth
	                             //   (two on a 128x128-tile map, one on anything larger)
	kFlowLookCells = 24,
	kFlowJamFrames = 16,         // no progress for this long: neighbors plan around the unit
	kFlowStreamGap = 48,         // a field nobody walked for this many frames starts a new stream
	kFlowPushFrames = 12,        // how long a request to clear the way stands
	kFlowSweepMax = 64,          // a request covers at most this many pixels ahead of the asking unit
	kFlowSweepIn = 1,            // within this many pixels of its sweep: in its way
	kFlowSweepOut = 3,           // this many pixels clear of it: out of its way
	kFlowYieldFrames = 8,        // a walk out of the way is planned again after this long
	kFlowYieldCells = 600,       // how far that walk is looked for (cells searched)
	kFlowWayFrames = 16,         // how long a detour waypoint is followed before it is checked again
	kFlowDetourGain = 10 * 20,   // a detour ends once it is this much closer to the goal
	kFlowParkGiveUp = 192,       // frames standing on one pixel on the way to the stopping place
	kFlowParkLost = 720,         // frames without getting closer to it, moving or not
	kFlowAroundCap = 4,          // whole-map fields around standing units, kept per unit size
	kFlowAroundFrames = 96,      // such a field is computed again after this long: the units may have left
	kFlowAroundStall = 24        // frames without progress before a unit asks for one
};

// Building the grid for a unit size, or a whole-map field, takes a few
// milliseconds. No frame does more than a fixed number of them; a unit whose
// grid or field is not ready stands for that frame. The limit is a count, not
// a clock, so the game stays deterministic.
bool flow_budget_take() {
	flow_world_t& w = flow_world();
	const int now = (int)st.current_frame;
	if (w.budget_frame != now) {
		w.budget_frame = now;
		w.budget_used = 0;
	}
	// One build is one pass over the whole map: weigh it by the map's cells.
	const int cells = (int)game_st.map_tile_width * 4 * (int)game_st.map_tile_height * 4;
	if (w.budget_used > 0 && w.budget_used + cells > kFlowBuildCellsPerFrame) return false;
	w.budget_used += cells;
	return true;
}

uint64_t flow_map_sig() const {
	uint64_t s = (uint64_t)game_st.map_tile_width * 1000003u + (uint64_t)game_st.map_tile_height;
	for (auto& c : game_st.regions.contours) s = s * 1099511628211ull + (uint64_t)c.size();
	s = s * 1099511628211ull + (uint64_t)game_st.regions.regions.size();
	s = s * 1099511628211ull + (uint64_t)(uintptr_t)&game_st;
	return s ? s : 1;
}

bool flow_is_static_blocker(const unit_t* b) const {
	if (!b->sprite || !b->unit_type) return false;
	if (b->unit_finder_bounding_box.to.x < 0) return false;
	if (~b->pathing_flags & 1) return false;
	if (u_no_collide(b)) return false;
	if (!u_ground_unit(b)) return false;
	return ut_flag(b->unit_type, unit_type_t::flag_resource) || u_grounded_building(b);
}

// Buildings and minerals are units, not terrain. Close every cell where this
// size of unit would overlap one. Redone only when that set changes.
void flow_refresh_static(flow_class_t& c) {
	c.sig_frame = st.current_frame;
	uint32_t sig = 2166136261u;
	auto mix = [&](uint32_t v) {
		sig = (sig ^ v) * 16777619u;
	};
	for (const unit_t* b : ptr(st.visible_units)) {
		if (!flow_is_static_blocker(b)) continue;
		mix((uint32_t)b->index);
		mix((uint32_t)b->unit_finder_bounding_box.from.x);
		mix((uint32_t)b->unit_finder_bounding_box.from.y);
		mix((uint32_t)b->unit_finder_bounding_box.to.x);
		mix((uint32_t)b->unit_finder_bounding_box.to.y);
	}
	if (sig == c.static_sig && c.grid.version != 0) return;
	if (c.grid.version != 0 && !flow_budget_take()) {
		// No room this frame: walk on the old grid one frame more.
		c.sig_frame = (int)st.current_frame - 7;
		return;
	}
	flow_timer_t timer(flow_world().ms_grid);
	c.static_sig = sig;
	FlowGrid& g = c.grid;
	g.stand = c.base;
	auto ceil_div8 = [](int n) {
		return n >= 0 ? (n + 7) / 8 : n / 8;
	};
	auto floor_div8 = [](int n) {
		return n >= 0 ? n / 8 : (n - 7) / 8;
	};
	for (const unit_t* b : ptr(st.visible_units)) {
		if (!flow_is_static_blocker(b)) continue;
		const rect& bb = b->unit_finder_bounding_box;
		int tx0 = ceil_div8(bb.from.x - c.dims[2] - g.ox);
		int tx1 = floor_div8(bb.to.x + c.dims[0] - g.ox);
		int ty0 = ceil_div8(bb.from.y - c.dims[3] - g.oy);
		int ty1 = floor_div8(bb.to.y + c.dims[1] - g.oy);
		if (tx0 < 0) tx0 = 0;
		if (ty0 < 0) ty0 = 0;
		if (tx1 >= g.w) tx1 = g.w - 1;
		if (ty1 >= g.h) ty1 = g.h - 1;
		for (int ty = ty0; ty <= ty1; ++ty) {
			for (int tx = tx0; tx <= tx1; ++tx) g.stand[(size_t)ty * (size_t)g.w + (size_t)tx] = 0;
		}
	}
	flow_grid_finish(&g);
	// Fields of the old grid stay: units walk on them until the new ones
	// are built (flow_full_field).
	c.memo.clear();
	++flow_world().n_grid;
}

// The grid for this unit's size. Null with *pending set: not built yet, and
// this frame's budget is spent.
flow_class_t* flow_class_for(const unit_type_t* ut, bool* pending) {
	*pending = false;
	flow_world_t& w = flow_world();
	const uint64_t sig = flow_map_sig();
	if (w.map_sig != sig) {
		w = flow_world_t();
		w.map_sig = sig;
	}
	const std::array<int, 4> dims = {ut->dimensions.from.x, ut->dimensions.from.y, ut->dimensions.to.x, ut->dimensions.to.y};
	flow_class_t* c = nullptr;
	for (auto& p : w.classes) {
		if (p->dims == dims) {
			c = p.get();
			break;
		}
	}
	if (!c) {
		const int gw = (int)game_st.map_tile_width * 4;
		const int gh = (int)game_st.map_tile_height * 4;
		if (gw <= 0 || gh <= 0) return nullptr;
		if (!flow_budget_take()) {
			*pending = true;
			return nullptr;
		}
		w.classes.push_back(std::make_unique<flow_class_t>());
		c = w.classes.back().get();
		c->dims = dims;
		c->grid.w = gw;
		c->grid.h = gh;
		c->grid.cell = 8;
		// Anchors where the unit's left and top edges sit on tile edges.
		c->grid.ox = dims[0] & 7;
		c->grid.oy = dims[1] & 7;
		flow_timer_t timer(w.ms_base);
		++w.n_base;
		if (w.walk.size() != (size_t)gw * (size_t)gh) {
			w.walk.assign((size_t)gw * (size_t)gh, 0);
			for (int ty = 0; ty < gh; ++ty) {
				for (int tx = 0; tx < gw; ++tx) w.walk[(size_t)ty * (size_t)gw + (size_t)tx] = is_walkable(xy{tx * 8, ty * 8}) ? 1 : 0;
			}
		}
		// The same cells unit_type_can_fit_at accepts at each anchor.
		flow_stand_from_tiles(w.walk, gw, gh, 8, dims.data(), &c->base);
		flow_refresh_static(*c);
		// Each size looks for new buildings on a frame of its own.
		c->sig_frame -= (int)(w.classes.size() % 8);
		return c;
	}
	if ((int)st.current_frame < c->sig_frame || (int)st.current_frame - c->sig_frame >= 8 || c->grid.version == 0) flow_refresh_static(*c);
	return c;
}

// A whole-map field for this goal. Goals a short walk from each other share
// one, so a group order costs one whole-map pass, not one per unit. `solo`
// asks for the field of exactly this goal. Null: not built yet, and this
// frame's budget is spent. After a building went up or down the field of the
// old grid is used until its turn comes; it is wrong only around that
// building, and the unit's steps are checked against the new grid anyway.
FlowField* flow_full_field(flow_class_t& c, int gx, int gy, bool solo) {
	flow_world_t& w = flow_world();
	FlowField* best = nullptr;
	FlowField* old = nullptr;
	uint32_t best_d = kFlowInf, old_d = kFlowInf;
	for (auto& f : c.full) {
		// Walking distance from this goal to the field's own goal.
		const uint32_t d = flow_cost(*f, gx, gy);
		if (solo ? d != 0 : d > (uint32_t)kFlowShare) continue;
		if (f->grid_version == c.grid.version) {
			if (d < best_d) {
				best_d = d;
				best = f.get();
			}
		} else if (d < old_d) {
			old_d = d;
			old = f.get();
		}
	}
	if (best) {
		best->last_use = ++w.tick;
		return best;
	}
	if (!flow_budget_take()) {
		if (old) old->last_use = ++w.tick;
		return old;
	}
	// Reuse the slot of a field nobody has asked for the longest; one of an
	// old grid goes first.
	FlowField* f = nullptr;
	if (c.full.size() < (size_t)kFlowFullCap) {
		c.full.push_back(std::make_unique<FlowField>());
		f = c.full.back().get();
	} else {
		for (auto& p : c.full) {
			const bool p_old = p->grid_version != c.grid.version;
			const bool f_old = f && f->grid_version != c.grid.version;
			if (!f || (p_old && !f_old) || (p_old == f_old && p->last_use < f->last_use)) f = p.get();
		}
	}
	flow_timer_t timer(w.ms_full);
	flow_field_compute(c.grid, gx, gy, 0, f);
	f->last_use = ++w.tick;
	++w.n_full;
	return f;
}

// The road is closed by units that are standing still, and there is no way
// past them inside the planning window: a whole-map field for the same goal,
// computed with the cells those units close taken out. It leads around them
// however far that is. The units close to the goal are left in: that is the
// crowd the unit is going to stop beside, and the plan for the last stretch
// deals with them. Null: not built yet, and this frame's budget is spent.
FlowField* flow_around_field(const unit_t* u, flow_class_t& c, const FlowField& plain) {
	flow_world_t& w = flow_world();
	const FlowGrid& g = c.grid;
	const int now = (int)st.current_frame;
	FlowField* f = nullptr;
	for (auto& p : c.around) {
		if (p->gx == plain.gx && p->gy == plain.gy && p->grid_version == g.version) f = p.get();
	}
	if (f && now - f->built_frame < kFlowAroundFrames) {
		f->last_use = ++w.tick;
		return f;
	}
	if (!flow_budget_take()) {
		if (f) f->last_use = ++w.tick;
		return f;
	}
	if (!f) {
		if (c.around.size() < (size_t)kFlowAroundCap) {
			c.around.push_back(std::make_unique<FlowField>());
			f = c.around.back().get();
		} else {
			for (auto& p : c.around) {
				if (!f || p->last_use < f->last_use) f = p.get();
			}
		}
		f->rear_max = 0;
		f->rear_frame = -1000000;
	}
	flow_timer_t timer(w.ms_full);
	c.closed.assign((size_t)g.w * (size_t)g.h, 0);
	auto ceil_div8 = [](int n) {
		return n >= 0 ? (n + 7) / 8 : -((-n) / 8);
	};
	auto floor_div8 = [](int n) {
		return n >= 0 ? n / 8 : -((-n + 7) / 8);
	};
	const int keep = kFlowDirectCells;
	for (const unit_t* n : ptr(st.visible_units)) {
		if (n == u || !n->sprite || !n->unit_type) continue;
		if (n->unit_finder_bounding_box.to.x < 0) continue;
		if (!u_ground_unit(n) || !unit_can_collide_with(u, n)) continue;
		if (flow_is_static_blocker(n)) continue;
		if (flow_neighbor_kind(n) != flow_nb_parked) continue;
		// The cells where this unit size, standing on the anchor, would
		// overlap the standing unit.
		const rect& bb = n->unit_finder_bounding_box;
		int cx0 = ceil_div8(bb.from.x - c.dims[2] - g.ox);
		int cx1 = floor_div8(bb.to.x + c.dims[0] - g.ox);
		int cy0 = ceil_div8(bb.from.y - c.dims[3] - g.oy);
		int cy1 = floor_div8(bb.to.y + c.dims[1] - g.oy);
		if (cx1 >= plain.gx - keep && cx0 <= plain.gx + keep && cy1 >= plain.gy - keep && cy0 <= plain.gy + keep) continue;
		cx0 = std::max(cx0, 0);
		cy0 = std::max(cy0, 0);
		cx1 = std::min(cx1, g.w - 1);
		cy1 = std::min(cy1, g.h - 1);
		for (int cy = cy0; cy <= cy1; ++cy) {
			for (int cx = cx0; cx <= cx1; ++cx) c.closed[(size_t)cy * (size_t)g.w + (size_t)cx] = 1;
		}
	}
	flow_field_compute(g, plain.gx, plain.gy, 0, f, c.closed.data());
	f->built_frame = now;
	f->last_use = ++w.tick;
	++w.n_around;
	return f;
}

// Has a field around standing units been computed for this goal lately.
bool flow_around_known(const flow_class_t& c, const FlowField& plain) const {
	const int now = (int)st.current_frame;
	for (auto& p : c.around) {
		if (p->gx == plain.gx && p->gy == plain.gy && p->grid_version == c.grid.version && now - p->built_frame < kFlowAroundFrames) return true;
	}
	return false;
}

// Clicked on a wall, a building, or ground this unit cannot walk to: use the
// nearest cell it can.
bool flow_goal_cell(flow_class_t& c, xy target, int comp, int* gx, int* gy) {
	const FlowGrid& g = c.grid;
	const int tx = target.x / 8;
	const int ty = target.y / 8;
	for (auto& m : c.memo) {
		if (m.tx == tx && m.ty == ty && m.comp == comp && m.version == g.version) {
			*gx = m.gx;
			*gy = m.gy;
			return m.gx >= 0;
		}
	}
	int rx = -1, ry = -1;
	if (!flow_nearest_cell(g, target.x, target.y, 64, comp, &rx, &ry)) {
		if (!flow_nearest_cell(g, target.x, target.y, g.w > g.h ? g.w : g.h, comp, &rx, &ry)) rx = ry = -1;
	}
	flow_goal_memo_t m;
	m.tx = tx;
	m.ty = ty;
	m.comp = comp;
	m.version = g.version;
	m.gx = rx;
	m.gy = ry;
	if (c.memo.size() < 64) c.memo.push_back(m);
	else c.memo[c.memo_next++ % 64] = m;
	*gx = rx;
	*gy = ry;
	return rx >= 0;
}

struct flow_nav_t {
	const FlowField* field = nullptr;  // the field to walk down (far from the goal only)
	xy goal{};                         // the pixel to stop on
	xy field_goal{};                   // the pixel `field` leads to
	int ucx = 0, ucy = 0;              // the unit's cell
	int gx = 0, gy = 0;                // the goal's cell
	bool on_grid = false;              // the unit stands where the grid vouches for
	bool near = false;                 // the goal is inside the local planning window
};

// Where the unit is and where it is going, in grid terms. False when it has
// nowhere to go.
bool flow_nav(flow_class_t& c, xy pos, xy target, flow_nav_t& nav) {
	const FlowGrid& g = c.grid;
	nav.ucx = flow_cell_x(g, pos.x);
	nav.ucy = flow_cell_y(g, pos.y);
	nav.on_grid = flow_pixel_ok(g, pos.x, pos.y);
	if (!flow_stand(g, nav.ucx, nav.ucy)) {
		if (!flow_nearest_cell(g, pos.x, pos.y, 12, -1, &nav.ucx, &nav.ucy)) return false;
	}
	const int comp = flow_comp_at(g, nav.ucx, nav.ucy);
	int gx = flow_cell_x(g, target.x);
	int gy = flow_cell_y(g, target.y);
	const bool exact = flow_pixel_ok(g, target.x, target.y) && flow_comp_at(g, gx, gy) == comp;
	if (!exact && !flow_goal_cell(c, target, comp, &gx, &gy)) return false;
	nav.goal = exact ? target : xy{flow_anchor_x(g, gx), flow_anchor_y(g, gy)};
	nav.gx = gx;
	nav.gy = gy;
	nav.near = std::abs(gx - nav.ucx) <= kFlowDirectCells && std::abs(gy - nav.ucy) <= kFlowDirectCells;
	return true;
}

// Attach the cost field for the walk to the goal.
enum { flow_route_none = 0, flow_route_ok = 1, flow_route_wait = 2 };

int flow_nav_field(flow_class_t& c, flow_nav_t& nav, bool solo) {
	const FlowGrid& g = c.grid;
	FlowField* ff = flow_full_field(c, nav.gx, nav.gy, solo);
	nav.field = ff;
	if (!ff) return flow_route_wait;
	nav.field_goal = (ff->gx == nav.gx && ff->gy == nav.gy) ? nav.goal : xy{flow_anchor_x(g, ff->gx), flow_anchor_y(g, ff->gy)};
	if (flow_cost(*ff, nav.ucx, nav.ucy) != kFlowInf) return flow_route_ok;
	// A field of the old grid cannot say there is no route.
	return ff->grid_version == g.version ? flow_route_none : flow_route_wait;
}

// Can the unit walk to its goal inside the local planning window, terrain
// and buildings only.
bool flow_goal_in_reach(flow_class_t& c, const flow_nav_t& nav) {
	FlowDetour& d = flow_world().detour;
	const FlowGrid& g = c.grid;
	flow_detour_begin(&d, nav.ucx, nav.ucy);
	if (flow_detour_index(d, nav.gx, nav.gy) < 0) return false;
	const int gx = nav.gx, gy = nav.gy;
	++flow_world().n_reach;
	return flow_detour_search(
	    &d, g, nav.ucx, nav.ucy, 2500, [&](int cx, int cy) { return flow_octile(cx - gx, cy - gy); },
	    [&](int cx, int cy, uint32_t) { return cx == gx && cy == gy; }, [](int, int, uint32_t) { return false; });
}

int follow_mode_of(const unit_t* u) const {
	if (st.follow_force_mode == -1) {
		const char* fe = std::getenv("BW_PATHING_FOLLOW_MODE");
		int v = -2;
		if (fe && *fe) {
			v = std::atoi(fe);
			if (v < 0 || v >= FollowModeCount) v = -2;
		}
		st.follow_force_mode = v;
	}
	if (st.follow_force_mode >= 0) return st.follow_force_mode;
	return (int)follow_mode_sanitize(u->follow_mode);
}

// Flow covers ground units walking to a point. Workers keep their own
// mining rules, and chasing a moving unit stays with the original code.
bool flow_unit(const unit_t* u) const {
	if (follow_mode_of(u) != (int)FollowFlow) return false;
	if (!u_ground_unit(u) || ut_worker(u) || ut_building(u)) return false;
	if (u->move_target.unit) return false;
	return true;
}

// The engine wants a path object while a unit is walking. Flow needs no
// point list, so it gets a one-point path that is rewritten every frame.
bool flow_path_to(unit_t* u, xy to) {
	if (!u->path) {
		path_t* p = new_path();
		if (!p) return false;
		p->delay = 0;
		p->creation_frame = st.current_frame;
		p->state_flags = 0;
		p->long_path = {get_region_at(u->sprite->position)};
		p->full_long_path_size = 1;
		p->current_long_path_index = 0;
		p->short_path.clear();
		p->short_path.push_back(to);
		p->current_short_path_index = 0;
		p->source = u->sprite->position;
		p->destination = to;
		p->next = to;
		p->last_collision_unit = unit_id{};
		p->last_collision_speed = u->next_speed;
		u->path = p;
		u->flow_best = kFlowInf;
		u->flow_stall = 0;
		u->flow_phase = -1;
		if (u->flow_goal_x != to.x || u->flow_goal_y != to.y) {
			u->flow_goal_x = to.x;
			u->flow_goal_y = to.y;
			u->flow_slot_x = -1;
			u->flow_slot_y = -1;
			u->flow_way_x = -1;
			u->flow_way_y = -1;
			u->flow_way_next = 0;
			u->flow_det_x = -1;
			u->flow_det_y = -1;
			u->flow_park = 0;
			u->flow_solo = 0;
			u->flow_term_next = 0;
			u->flow_hold = 0;
			u->flow_around = 0;
			u->flow_around_next = 0;
			u->flow_group = (uint32_t)st.current_frame;
			u->flow_cost = kFlowInf;
			u->flow_rank = 0xffffffffu;
		}
	}
	u_set_movement_flag(u, 0x10);
	u_unset_movement_flag(u, 0x40);
	set_next_target_waypoint(u, to);
	if (u->next_movement_waypoint != to) {
		u->next_movement_waypoint = to;
		u_set_movement_flag(u, 1);
	}
	return true;
}

bool flow_arrive(unit_t* u) {
	set_unit_immovable(u);
	u_unset_status_flag(u, unit_t::status_flag_immovable);
	u->movement_state = movement_states::UM_AtMoveTarget;
	u->flow_slot_x = -1;
	u->flow_slot_y = -1;
	u->flow_goal_x = -1;
	u->flow_goal_y = -1;
	u->flow_way_x = -1;
	u->flow_way_y = -1;
	u->flow_det_x = -1;
	u->flow_det_y = -1;
	u->flow_park = 0;
	u->flow_solo = 0;
	u->flow_hold = 0;
	u->flow_around = 0;
	u->flow_push_until = 0;
	return false;
}

bool flow_en_route(const unit_t* n) const {
	return n->path != nullptr || !unit_is_at_move_target(n);
}

// How a neighbor is treated. A walking unit is predicted and steered around.
// A parked unit, or one that has been stuck for a while, is a wall for now
// and is planned around.
enum { flow_nb_moving = 0, flow_nb_parked = 1, flow_nb_jammed = 2 };

int flow_neighbor_kind(const unit_t* n) const {
	if (!flow_en_route(n)) return flow_nb_parked;
	const int sp = std::abs(n->flow_vx) + std::abs(n->flow_vy);
	if (flow_unit(n) && n->path) return (n->flow_stall >= kFlowJamFrames && sp < 192) ? flow_nb_jammed : flow_nb_moving;
	return sp < 64 ? flow_nb_jammed : flow_nb_moving;
}

// Right of way. Units given their order earlier go first. Among those, one
// whole stream of units (everyone walking down the same field) goes before
// another: the stream that set out with the longest road, because its last
// unit is the one everybody ends up waiting for. Inside a stream the unit
// with less road left goes first, and the unit index settles the rest. It is
// a total order, so "who gives way to whom" never runs in a circle; and the
// order of two streams does not change while they pass each other.
struct flow_key_t {
	uint32_t group = 0xffffffffu;
	uint32_t rank = 0xffffffffu;
	uint32_t cost = 0xffffffffu;
	uint32_t index = 0xffffffffu;
};

static bool flow_key_before(const flow_key_t& a, const flow_key_t& b) {
	if (a.group != b.group) return a.group < b.group;
	if (a.rank != b.rank) return a.rank < b.rank;
	if (a.cost != b.cost) return a.cost < b.cost;
	return a.index < b.index;
}

flow_key_t flow_own_key(const unit_t* n) const {
	flow_key_t k;
	k.group = n->flow_group;
	k.rank = n->flow_rank;
	k.cost = n->flow_cost;
	k.index = (uint32_t)n->index;
	// A unit that has reached its stopping place has nowhere left to go:
	// everyone still walking goes before it.
	if (n->flow_hold) k.group = k.rank = k.cost = 0xfffffffeu;
	// A unit on its last stretch, being planned to its stopping place, comes
	// after the units still on the road: they are only passing through.
	else if (n->flow_park) k.rank = 0xfffffff0u;
	return k;
}

flow_key_t flow_push_key(const unit_t* n) const {
	flow_key_t k;
	k.group = n->flow_push_group;
	k.rank = n->flow_push_rank;
	k.cost = n->flow_push_cost;
	k.index = n->flow_push_index;
	return k;
}

bool flow_is_pushed(const unit_t* n) const {
	return n->flow_push_until > (int)st.current_frame && flow_key_before(flow_push_key(n), flow_own_key(n));
}

// A unit asked to clear the way acts with the right of way of the unit that
// asked, so it can ask the next one in turn.
flow_key_t flow_eff_key(const unit_t* n) const {
	return flow_is_pushed(n) ? flow_push_key(n) : flow_own_key(n);
}

// A stream: the units that were given their order together and walk down the
// same field. They are going the same way.
struct flow_stream_t {
	uint32_t group = 0;
	uint32_t rank = 0;
};

flow_stream_t flow_stream_of(const unit_t* n) const {
	return {n->flow_group, n->flow_rank};
}

// The stream the way is being made for: a unit asked to make way, asking
// the next one in turn, asks for the same stream.
flow_stream_t flow_eff_stream(const unit_t* n) const {
	if (flow_is_pushed(n)) return {n->flow_push_sgroup, n->flow_push_srank};
	return flow_stream_of(n);
}

// Ask `n` to get out of the way of a unit standing on `from` that means to
// walk `len` pixels along (hx,hy). Only a unit that is itself walking in flow
// mode can be asked. A unit passing on a request it was given passes on its
// deadline too, so a request never outlives the unit that first made it.
void flow_push(unit_t* n, const unit_t* asker, xy from, float hx, float hy, float len, const flow_key_t& key, const flow_stream_t& stream) {
	if (!flow_unit(n) || !n->path) return;
	if (!flow_key_before(key, flow_eff_key(n))) return;
	const int now = (int)st.current_frame;
	if (n->flow_push_until > now && flow_key_before(flow_push_key(n), key)) return;  // a stronger request is active
	const int until = flow_is_pushed(asker) ? asker->flow_push_until : now + kFlowPushFrames;
	const int dx = (int)std::lround(hx * 256.0f);
	const int dy = (int)std::lround(hy * 256.0f);
	const int ilen = (int)std::ceil(len < 1.0f ? 1.0f : (len > (float)kFlowSweepMax ? (float)kFlowSweepMax : len));
	const auto& ad = asker->unit_type->dimensions;
	const int box = (ad.from.x & 255) | (ad.from.y & 255) << 8 | (ad.to.x & 255) << 16 | (ad.to.y & 255) << 24;
	// Another stretch of ground than the unit was clearing: plan again.
	if (n->flow_push_x != from.x || n->flow_push_y != from.y || n->flow_push_dx != dx || n->flow_push_dy != dy || n->flow_push_len != ilen ||
	    n->flow_push_box != box) {
		n->flow_yield_until = 0;
	}
	n->flow_push_x = from.x;
	n->flow_push_y = from.y;
	n->flow_push_dx = dx;
	n->flow_push_dy = dy;
	n->flow_push_len = ilen;
	n->flow_push_box = box;
	n->flow_push_until = until;
	n->flow_push_group = key.group;
	n->flow_push_rank = key.rank;
	n->flow_push_cost = key.cost;
	n->flow_push_index = key.index;
	n->flow_push_from = (uint32_t)asker->index;
	n->flow_push_sgroup = stream.group;
	n->flow_push_srank = stream.rank;
}

// The ground the unit that asked `u` to move is about to take.
FlowSweep flow_push_sweep(const unit_t* u) const {
	FlowSweep s;
	s.x = (float)u->flow_push_x;
	s.y = (float)u->flow_push_y;
	s.dx = (float)u->flow_push_dx / 256.0f;
	s.dy = (float)u->flow_push_dy / 256.0f;
	s.len = (float)u->flow_push_len;
	const int b = u->flow_push_box;
	s.box = {(float)(b & 255), (float)((b >> 8) & 255), (float)((b >> 16) & 255), (float)((b >> 24) & 255)};
	return s;
}

// Can this unit stop with its center on `spot`: nobody is parked there.
bool flow_spot_free(const unit_t* u, xy spot) const {
	const rect mine{spot - u->unit_type->dimensions.from, spot + u->unit_type->dimensions.to};
	for (const unit_t* n : find_units_noexpand(mine)) {
		if (n == u) continue;
		if (!u_ground_unit(n) || !unit_can_collide_with(u, n)) continue;
		if (flow_en_route(n)) continue;
		const rect& nb = n->unit_finder_bounding_box;
		if (nb.from.x <= mine.to.x && nb.to.x >= mine.from.x && nb.from.y <= mine.to.y && nb.to.y >= mine.from.y) return false;
	}
	return true;
}

// The stopping places other units on the way have claimed inside `area`.
// A unit claims its place from as far off as the planning window reaches,
// so the owners are looked for that far around the area.
int flow_claims_in(const unit_t* u, rect area, FlowRect* out, int max_out) const {
	const int reach = (FlowDetour::kSide / 2 + 2) * 8;
	int n_out = 0;
	for (const unit_t* n : find_units_noexpand({area.from - xy(reach, reach), area.to + xy(reach, reach)})) {
		if (n == u || n_out >= max_out) continue;
		if (!u_ground_unit(n) || !unit_can_collide_with(u, n)) continue;
		if (!flow_en_route(n) || n->flow_slot_x < 0) continue;
		const auto& nd = n->unit_type->dimensions;
		const FlowRect r{n->flow_slot_x - nd.from.x, n->flow_slot_y - nd.from.y, n->flow_slot_x + nd.to.x, n->flow_slot_y + nd.to.y};
		if (r.r < area.from.x || r.l > area.to.x || r.b < area.from.y || r.t > area.to.y) continue;
		out[n_out++] = r;
	}
	return n_out;
}

// Is a unit that has stopped standing on the straight walk from a to b. The
// per-frame look at the neighbors reaches a few steps ahead; this is for a
// walk straight to the stopping place, which can be most of a screen long.
bool flow_parked_on_walk(const unit_t* u, const flow_class_t& c, xy a, xy b) const {
	const int pad = std::max(std::max(c.dims[0], c.dims[1]), std::max(c.dims[2], c.dims[3]));
	const rect area{{std::min(a.x, b.x) - pad, std::min(a.y, b.y) - pad}, {std::max(a.x, b.x) + pad, std::max(a.y, b.y) + pad}};
	for (const unit_t* n : find_units_noexpand(area)) {
		if (n == u) continue;
		if (!u_ground_unit(n) || !unit_can_collide_with(u, n)) continue;
		if (flow_is_static_blocker(n)) continue;
		if (flow_neighbor_kind(n) != flow_nb_parked) continue;
		const rect& bb = n->unit_finder_bounding_box;
		if (flow_walk_hits(a.x, a.y, b.x, b.y, FlowRect{bb.from.x - c.dims[2], bb.from.y - c.dims[3], bb.to.x + c.dims[0], bb.to.y + c.dims[1]})) return true;
	}
	return false;
}

// Fill the detour window around the unit with the units it has to plan
// around: parked ones, and (unless parked_only) ones stuck in a jam.
void flow_detour_fill(const unit_t* u, flow_class_t& c, const flow_nav_t& nav, bool parked_only) {
	FlowDetour& d = flow_world().detour;
	const FlowGrid& g = c.grid;
	flow_detour_begin(&d, nav.ucx, nav.ucy);
	const xy from{flow_anchor_x(g, d.x0) - 48, flow_anchor_y(g, d.y0) - 48};
	const xy to{flow_anchor_x(g, d.x0 + FlowDetour::kSide - 1) + 48, flow_anchor_y(g, d.y0 + FlowDetour::kSide - 1) + 48};
	for (const unit_t* n : find_units_noexpand({from, to})) {
		if (n == u) continue;
		if (!u_ground_unit(n) || !unit_can_collide_with(u, n)) continue;
		if (flow_is_static_blocker(n)) continue;
		const int kind = flow_neighbor_kind(n);
		if (kind == flow_nb_moving) continue;
		if (parked_only && kind != flow_nb_parked) continue;
		const rect& bb = n->unit_finder_bounding_box;
		flow_detour_block(&d, g, c.dims.data(), FlowRect{bb.from.x, bb.from.y, bb.to.x, bb.to.y});
	}
}

// The cell a local plan starts from: one the unit can walk straight to from
// the pixel it stands on, past everything in the window.
bool flow_plan_start(const FlowDetour& d, const FlowGrid& g, const flow_nav_t& nav, xy pos, int* sx, int* sy) {
	if (nav.on_grid) return flow_detour_start(d, g, pos.x, pos.y, sx, sy);
	// Off the grid: the walk back onto it comes first.
	if (flow_detour_index(d, nav.ucx, nav.ucy) < 0 || flow_detour_occ(d, nav.ucx, nav.ucy)) return false;
	*sx = nav.ucx;
	*sy = nav.ucy;
	return true;
}

// A unit asked to make way: the first leg of the shortest walk to ground
// clear of the asking unit's sweep. Parked units are walls, and so is the
// asking unit where it stands. So are the units of the stream the way is made
// for, when that is another stream than the unit's own: making way for them
// never means walking in among them. Other walking units are not walls: one
// that is in the way of this walk is asked on in turn.
//
// Returns 1 with that leg; 2 when there is no clear ground in reach and the
// leg backs off from the asking unit instead; 0 when there is nowhere to go.
int flow_yield_way(unit_t* u, flow_class_t& c, const flow_nav_t& nav, const FlowSweep& sweep, xy* way) {
	flow_world_t& w = flow_world();
	FlowDetour& d = w.detour;
	const FlowGrid& g = c.grid;
	flow_detour_fill(u, c, nav, true);
	const flow_stream_t stream{u->flow_push_sgroup, u->flow_push_srank};
	const flow_stream_t own = flow_stream_of(u);
	if (stream.group != own.group || stream.rank != own.rank) {
		const xy from{flow_anchor_x(g, d.x0) - 48, flow_anchor_y(g, d.y0) - 48};
		const xy to{flow_anchor_x(g, d.x0 + FlowDetour::kSide - 1) + 48, flow_anchor_y(g, d.y0 + FlowDetour::kSide - 1) + 48};
		for (const unit_t* n : find_units_noexpand({from, to})) {
			if (n == u || !flow_unit(n) || !n->path) continue;
			if (n->flow_group != stream.group || n->flow_rank != stream.rank) continue;
			if (!u_ground_unit(n) || !unit_can_collide_with(u, n)) continue;
			const rect& bb = n->unit_finder_bounding_box;
			flow_detour_block(&d, g, c.dims.data(), FlowRect{bb.from.x, bb.from.y, bb.to.x, bb.to.y});
		}
	}
	const FlowRect asker{(int)sweep.x - (int)sweep.box.l, (int)sweep.y - (int)sweep.box.u, (int)sweep.x + (int)sweep.box.r, (int)sweep.y + (int)sweep.box.d};
	flow_detour_block(&d, g, c.dims.data(), asker);
	++w.n_yield;
	const xy pos = u->sprite->position;
	int sx = 0, sy = 0;
	if (!flow_plan_start(d, g, nav, pos, &sx, &sy)) return 0;
	const FlowBox mine{(float)c.dims[0], (float)c.dims[1], (float)c.dims[2], (float)c.dims[3]};
	bool retreat = false;
	if (!flow_detour_yield(&d, g, sx, sy, sweep, mine, (float)kFlowSweepOut, kFlowYieldCells, &retreat)) return 0;
	int ax = 0, ay = 0, at_end = 0;
	if (!flow_detour_aim(d, g, pos.x, pos.y, -1, -1, &ax, &ay, &at_end)) return 0;
	*way = xy{ax, ay};
	return retreat ? 2 : 1;
}

// Where this unit will stop: its own goal when it can walk there and nobody
// stands on it, else the free spot it can reach that is the shortest walk
// from the goal. The claim is stored on the unit, so two units never head
// for the same spot. The search that finds the spot also gives the first leg
// of the way to it.
xy flow_parking_dest(unit_t* u, flow_class_t& c, const flow_nav_t& nav) {
	const int now = (int)st.current_frame;
	const FlowGrid& g = c.grid;
	if (u->flow_slot_x >= 0) {
		const xy s{u->flow_slot_x, u->flow_slot_y};
		if (flow_spot_free(u, s)) return s;
		u->flow_slot_x = u->flow_slot_y = -1;
		u->flow_way_x = u->flow_way_y = -1;
	}
	if (now < u->flow_way_next) return nav.goal;
	flow_world_t& w = flow_world();
	FlowDetour& d = w.detour;
	const int gx = nav.gx;
	const int gy = nav.gy;
	const int all = FlowDetour::kSide * FlowDetour::kSide;
	flow_detour_fill(u, c, nav, true);
	++w.n_park;
	const xy pos = u->sprite->position;
	// The caller plans a stopping place only while the goal is in the window.
	if (flow_detour_index(d, gx, gy) < 0) {
		u->flow_way_next = now + 12 + (int)(u->index & 7);
		return nav.goal;
	}
	auto spot_of = [&](int cx, int cy) {
		return (cx == gx && cy == gy) ? nav.goal : xy{flow_anchor_x(g, cx), flow_anchor_y(g, cy)};
	};
	// Spots other units are walking to: not free either.
	std::array<FlowRect, 128> claims;
	const int n_claims = flow_claims_in(u, {xy{flow_anchor_x(g, d.x0) - 48, flow_anchor_y(g, d.y0) - 48},
	                                         xy{flow_anchor_x(g, d.x0 + FlowDetour::kSide - 1) + 48, flow_anchor_y(g, d.y0 + FlowDetour::kSide - 1) + 48}},
	                                     claims.data(), (int)claims.size());
	const auto& ud = u->unit_type->dimensions;
	auto spot_ok = [&](xy p) {
		if (!flow_pixel_ok(g, p.x, p.y)) return false;
		const FlowRect mine{p.x - ud.from.x, p.y - ud.from.y, p.x + ud.to.x, p.y + ud.to.y};
		for (int k = 0; k < n_claims; ++k) {
			const FlowRect& r = claims[(size_t)k];
			if (r.l <= mine.r && r.r >= mine.l && r.t <= mine.b && r.b >= mine.t) return false;
		}
		return flow_spot_free(u, p);
	};
	auto never = [](int, int, uint32_t) { return false; };
	bool have = false;
	bool at_goal = false;
	int ex = 0, ey = 0;
	int sx = 0, sy = 0;
	const bool can_plan = flow_plan_start(d, g, nav, pos, &sx, &sy);
	if (can_plan && spot_ok(nav.goal) && flow_detour_start(d, g, nav.goal.x, nav.goal.y, &ex, &ey)) {
		// The goal itself is free: is there a way to it past the parked units.
		const int tx = ex, ty = ey;
		have = flow_detour_search(
		    &d, g, sx, sy, all, [&](int cx, int cy) { return flow_octile(cx - tx, cy - ty); },
		    [&](int cx, int cy, uint32_t) { return cx == tx && cy == ty; }, never);
		at_goal = have;
	}
	if (!have && can_plan) {
		// The goal is taken, or parked units wall it in. Mark everything the
		// unit can reach, then walk outward from the goal over open ground:
		// the first cell that is reachable and free is the shortest walk
		// from the goal.
		flow_detour_search(&d, g, sx, sy, all, [](int, int) { return (uint32_t)0; }, never, never);
		// A stopped unit must not plug a passage or close the last gap in a
		// row of them (the claimed spots count as taken there), so such a
		// spot is taken only when there is no other.
		FlowDetour& back = w.detour2;
		for (int pass = 0; pass < 2 && !have; ++pass) {
			flow_detour_begin(&back, nav.ucx, nav.ucy);
			have = flow_detour_search(
			    &back, g, gx, gy, all, [](int, int) { return (uint32_t)0; },
			    [&](int cx, int cy, uint32_t) {
				    if (!flow_detour_reached(d, cx, cy) || !spot_ok(spot_of(cx, cy))) return false;
				    return pass == 1 || !flow_detour_plugs(d, g, c.dims.data(), cx, cy, claims.data(), n_claims);
			    },
			    never);
		}
		if (have) flow_detour_path_cell(back, back.path.size() - 1, &ex, &ey);
		if (have) {
			// The way to that cell.
			const int tx = ex, ty = ey;
			have = flow_detour_search(
			    &d, g, sx, sy, all, [&](int cx, int cy) { return flow_octile(cx - tx, cy - ty); },
			    [&](int cx, int cy, uint32_t) { return cx == tx && cy == ty; }, never);
		}
	}
	const xy found = at_goal ? nav.goal : spot_of(ex, ey);
	if (flow_debug().out && (flow_debug().all || flow_debug().unit == (const void*)u) && now >= flow_debug().frame_from && now <= flow_debug().frame_to) {
		std::fprintf(flow_debug().out, "PARK u=%d f=%d pos=%d,%d goal=%d,%d have=%d spot=%d,%d path=%d\n", (int)u->index, now, pos.x, pos.y,
		             nav.goal.x, nav.goal.y, (int)have, have ? found.x : -1, have ? found.y : -1, (int)d.path.size());
	}
	if (!have) {
		u->flow_way_next = now + 12 + (int)(u->index & 7);
		return nav.goal;
	}
	const xy spot = found;
	u->flow_slot_x = spot.x;
	u->flow_slot_y = spot.y;
	int ax = 0, ay = 0, at_end = 0;
	if (flow_detour_aim(d, g, pos.x, pos.y, spot.x, spot.y, &ax, &ay, &at_end)) {
		u->flow_way_x = ax;
		u->flow_way_y = ay;
		u->flow_way_until = now + kFlowWayFrames;
	}
	return spot;
}

// The unit stands on its stopping place. May it stop for good? Once stopped
// it is a wall to the others, so not while that would cut a unit that is
// still walking off from where it is going. Until then it stays on its feet,
// last in right of way, and steps aside when asked.
bool flow_may_park(unit_t* u, flow_class_t& c, const flow_nav_t& nav) {
	const int now = (int)st.current_frame;
	if (u->flow_hold && now < u->flow_term_next) return false;
	flow_world_t& w = flow_world();
	FlowDetour& d = w.detour;
	const FlowGrid& g = c.grid;
	flow_detour_fill(u, c, nav, true);
	// Units still walking, with both feet and target inside the window.
	struct walker_t {
		xy pos, target;
		int from, to;
	};
	// The cell a walker on this pixel plans from (or to), as an index into
	// the window; -1 when it has none.
	auto cell_at = [&](xy p) {
		int cx = 0, cy = 0;
		if (!flow_detour_start(d, g, p.x, p.y, &cx, &cy)) return -1;
		return flow_detour_index(d, cx, cy);
	};
	std::array<walker_t, 48> walkers;
	int n_walkers = 0;
	{
		const xy from{flow_anchor_x(g, d.x0), flow_anchor_y(g, d.y0)};
		const xy to{flow_anchor_x(g, d.x0 + FlowDetour::kSide - 1), flow_anchor_y(g, d.y0 + FlowDetour::kSide - 1)};
		for (const unit_t* m : find_units_noexpand({from, to})) {
			if (m == u || n_walkers >= (int)walkers.size()) continue;
			if (!flow_unit(m) || !m->path || !unit_can_collide_with(u, m)) continue;
			if (m->flow_hold) continue;  // waiting to stop itself: two such units must not wait for each other
			xy target{m->flow_slot_x, m->flow_slot_y};
			if (target.x < 0) target = xy{m->flow_goal_x, m->flow_goal_y};
			if (target.x < 0) continue;
			walker_t wk;
			wk.pos = m->sprite->position;
			wk.target = target;
			wk.from = cell_at(wk.pos);
			wk.to = cell_at(wk.target);
			if (wk.from < 0 || wk.to < 0) continue;
			walkers[(size_t)n_walkers++] = wk;
		}
	}
	bool cut = false;
	if (n_walkers > 0) {
		flow_detour_label(d, g, &w.labels_a);
		const rect& bb = u->unit_finder_bounding_box;
		flow_detour_block(&d, g, c.dims.data(), FlowRect{bb.from.x, bb.from.y, bb.to.x, bb.to.y});
		flow_detour_label(d, g, &w.labels_b);
		for (int k = 0; k < n_walkers && !cut; ++k) {
			const walker_t& wk = walkers[(size_t)k];
			const uint16_t a0 = w.labels_a[(size_t)wk.from], a1 = w.labels_a[(size_t)wk.to];
			if (!a0 || a0 != a1) continue;  // no way there as it is
			// With this unit a wall, the walker plans from and to other cells.
			const int from = cell_at(wk.pos), to = cell_at(wk.target);
			if (from < 0 || to < 0) {
				cut = true;
				break;
			}
			const uint16_t b0 = w.labels_b[(size_t)from], b1 = w.labels_b[(size_t)to];
			cut = !b0 || !b1 || b0 != b1;
		}
	}
	if (!cut) return true;
	u->flow_hold = 1;
	u->flow_term_next = now + 8;
	return false;
}

// A waypoint that leads past the stationary units in the way. When parking,
// it leads to the claimed spot. Otherwise it leads down the cost field to a
// cell clear of them, and that cell is kept on the unit (flow_det_*): the
// field itself knows nothing of the units, so until the unit has reached
// that cell every later leg is planned to it, not read from the field.
bool flow_find_way(unit_t* u, flow_class_t& c, const flow_nav_t& nav, bool terminal, xy dest, xy* way) {
	FlowDetour& d = flow_world().detour;
	const FlowGrid& g = c.grid;
	const xy pos = u->sprite->position;
	flow_detour_fill(u, c, nav, terminal);
	++flow_world().n_way;
	int ax = 0, ay = 0, at_end = 0;
	int sx = 0, sy = 0;
	if (!flow_plan_start(d, g, nav, pos, &sx, &sy)) return false;
	// A detour's end that a unit has stopped on since is no end to walk to.
	if (!terminal && u->flow_det_x >= 0 && (flow_detour_index(d, u->flow_det_x, u->flow_det_y) < 0 || flow_detour_occ(d, u->flow_det_x, u->flow_det_y))) {
		u->flow_det_x = u->flow_det_y = -1;
	}
	if (terminal || u->flow_det_x >= 0) {
		int tx = u->flow_det_x, ty = u->flow_det_y;
		if (terminal && !flow_detour_start(d, g, dest.x, dest.y, &tx, &ty)) return false;
		const bool found = flow_detour_search(
		    &d, g, sx, sy, FlowDetour::kSide * FlowDetour::kSide, [&](int cx, int cy) { return flow_octile(cx - tx, cy - ty); },
		    [&](int cx, int cy, uint32_t) { return cx == tx && cy == ty; }, [](int, int, uint32_t) { return false; });
		if (!found) return false;
		if (!flow_detour_aim(d, g, pos.x, pos.y, terminal ? dest.x : -1, terminal ? dest.y : -1, &ax, &ay, &at_end)) return false;
	} else {
		if (!flow_detour_field(&d, g, *nav.field, sx, sy, (uint32_t)kFlowDetourGain, FlowDetour::kSide * FlowDetour::kSide)) return false;
		int ex = 0, ey = 0;
		flow_detour_path_cell(d, d.path.size() - 1, &ex, &ey);
		const bool at_goal = ex == nav.field->gx && ey == nav.field->gy;
		if (!flow_detour_aim(d, g, pos.x, pos.y, at_goal ? nav.field_goal.x : -1, at_goal ? nav.field_goal.y : -1, &ax, &ay, &at_end)) return false;
		u->flow_det_x = ex;
		u->flow_det_y = ey;
	}
	*way = xy{ax, ay};
	return true;
}

struct flow_snap_t {
	direction_t current_velocity_direction, desired_velocity_direction, next_velocity_direction;
	fp8 current_speed, next_speed;
	xy_fp8 velocity;
	int movement_flags;
};

flow_snap_t flow_snap(const unit_t* u) const {
	return {u->current_velocity_direction, u->desired_velocity_direction, u->next_velocity_direction,
	        u->current_speed, u->next_speed, u->velocity, u->movement_flags};
}

// Puts a hidden move target back when the step is done (see flow_follow).
struct flow_target_hide_t {
	xy* at = nullptr;
	xy keep;
	~flow_target_hide_t() {
		if (at) *at = keep;
	}
};

void flow_restore(unit_t* u, const flow_snap_t& s) {
	u->current_velocity_direction = s.current_velocity_direction;
	u->desired_velocity_direction = s.desired_velocity_direction;
	u->next_velocity_direction = s.next_velocity_direction;
	u->current_speed = s.current_speed;
	u->next_speed = s.next_speed;
	u->velocity = s.velocity;
	u->movement_flags = s.movement_flags;
}

bool flow_step_blocked(unit_t* u, const execute_movement_struct& ems) {
	if (ems.position == u->sprite->position) return false;
	if (check_unit_movement_unit_collision(u, ems)) return true;
	return check_unit_movement_terrain_collision(u, ems);
}

void flow_wait(unit_t* u, const flow_snap_t& s) {
	// Keep the turn made this frame, drop the step.
	u->current_speed = s.current_speed;
	u->next_speed = s.next_speed;
	u->velocity = direction_xy(u->current_velocity_direction, u->current_speed);
	u->movement_flags = s.movement_flags;
	if (u->pathing_collision_counter < 255) ++u->pathing_collision_counter;
	update_unit_pathing_collision(u);
	update_unit_heading(u, u->current_velocity_direction);
}

// One frame of flow movement. Returns like the other movement_UM_ functions:
// false when the unit is done for this frame.
bool flow_follow(unit_t* u, execute_movement_struct& ems) {
	const int now = (int)st.current_frame;
	const xy pos = u->sprite->position;
	const xy target = u->move_target.pos;
	flow_lap_t lap;
	// Stand for this frame: the grid or the field is still being built.
	auto stand = [&]() {
		const flow_snap_t snap = flow_snap(u);
		update_unit_movement_values(u, ems);
		flow_wait(u, snap);
		return false;
	};
	bool pending = false;
	flow_class_t* c = flow_class_for(u->unit_type, &pending);
	if (pending) return stand();
	flow_nav_t nav;
	if (!c || !flow_nav(*c, pos, target, nav)) return flow_arrive(u);
	const FlowGrid& g = c->grid;
	const bool dbg = flow_debug().out && (flow_debug().all || flow_debug().unit == (const void*)u) &&
	                 now >= flow_debug().frame_from && now <= flow_debug().frame_to;

	// The walk to the stopping place can lead away from it first, around a
	// wall. Once the goal is outside the planning window the plan cannot see
	// where it is going: back onto the field, which knows the whole way.
	if (u->flow_park && (std::abs(nav.gx - nav.ucx) > (int)FlowDetour::kHalf || std::abs(nav.gy - nav.ucy) > (int)FlowDetour::kHalf)) {
		u->flow_park = 0;
		u->flow_hold = 0;
		u->flow_slot_x = u->flow_slot_y = -1;
		u->flow_way_x = u->flow_way_y = -1;
		u->flow_det_x = u->flow_det_y = -1;
		u->flow_term_next = now + 16;
	}
	// Close to the goal, and a walk to it exists inside the planning window:
	// from here on the unit is planned straight to its stopping place, and
	// needs no field.
	if (!u->flow_park && nav.near && now >= u->flow_term_next) {
		if (flow_goal_in_reach(*c, nav)) u->flow_park = 1;
		else u->flow_term_next = now + 16;
	}
	lap.lap(0);
	const bool terminal = u->flow_park != 0;
	uint32_t field_cost = kFlowInf;
	if (!terminal) {
		const int route = flow_nav_field(*c, nav, u->flow_solo != 0);
		if (route == flow_route_wait) return stand();
		if (route == flow_route_none) return flow_arrive(u);
		// The road is closed by standing units: the field that leads around
		// them, as long as it knows a way. (It has the same goal.)
		if (u->flow_around) {
			if (FlowField* af = flow_around_field(u, *c, *nav.field)) {
				if (flow_cost_near(g, *af, nav.ucx, nav.ucy) != kFlowInf) nav.field = af;
				else {
					u->flow_around = 0;
					u->flow_around_next = now + kFlowAroundFrames;
				}
			}
		}
		field_cost = flow_cost_near(g, *nav.field, nav.ucx, nav.ucy);
		// A shared field has brought the unit as far as it goes, and the
		// unit's own goal is still out of reach: use a field of its own.
		if (field_cost <= 60 && !u->flow_solo && (nav.field->gx != nav.gx || nav.field->gy != nav.gy)) u->flow_solo = 1;
		// The stream this unit walks in: everyone on the same field. A
		// field nobody has walked for a while starts a new stream.
		const FlowField& f = *nav.field;
		if (now - f.rear_frame > kFlowStreamGap) f.rear_max = 0;
		f.rear_frame = now;
		if (field_cost != kFlowInf) {
			if (field_cost > f.rear_max) f.rear_max = field_cost;
			const uint32_t far = f.rear_max < 0xfffffu ? f.rear_max : 0xfffffu;
			u->flow_rank = ((0xfffffu - far) << 8) | ((uint32_t)(f.gx * 131 + f.gy * 31) & 0xffu);
		}
	}
	u->flow_cost = terminal ? flow_octile(nav.ucx - nav.gx, nav.ucy - nav.gy) : field_cost;
	const flow_key_t my_key = flow_eff_key(u);
	const flow_stream_t my_stream = flow_eff_stream(u);

	// Where it stops.
	lap.lap(1);
	xy dest = nav.goal;
	if (terminal) dest = flow_parking_dest(u, *c, nav);
	lap.lap(2);
	bool holding = false;
	if (pos == dest) {
		if (!terminal || flow_may_park(u, *c, nav)) return flow_arrive(u);
		holding = true;
		u->flow_way_x = u->flow_way_y = -1;
	}

	// Progress: are we getting anywhere.
	const int phase = terminal ? 2 : 0;
	const uint32_t metric = terminal ? (uint32_t)xy_length(dest - pos) : field_cost;
	if (phase != u->flow_phase) {
		u->flow_phase = phase;
		u->flow_best = kFlowInf;
	}
	if (metric < u->flow_best) {
		u->flow_best = metric;
		u->flow_stall = 0;
	} else if (u->flow_stall < 100000) ++u->flow_stall;
	// Parking, and stuck for good: stop here. Standing in a queue is not
	// stuck, so what counts is standing on one pixel; the unit index spreads
	// the moment out, so the first unit to stop becomes a wall the others
	// then plan around.
	if (terminal && (u->flow_idle > kFlowParkGiveUp + (int)(u->index & 31) || u->flow_stall > kFlowParkLost)) return flow_arrive(u);

	// Aim point from terrain alone.
	FlowAim aim;
	bool have_aim = true;
	bool to_dest = false;
	bool need_way = false;
	if (holding) {
		have_aim = false;
		aim.x = pos.x;
		aim.y = pos.y;
	} else if (terminal) {
		// Straight for the stopping place when the ground is clear all the
		// way and no stopped unit stands on the line; else by the planned way.
		if (flow_los(g, pos.x, pos.y, dest.x, dest.y) && !flow_parked_on_walk(u, *c, pos, dest)) {
			aim.x = dest.x;
			aim.y = dest.y;
			to_dest = true;
		} else {
			have_aim = false;
			need_way = true;
		}
	} else if (!flow_lookahead(g, *nav.field, pos.x, pos.y, nav.ucx, nav.ucy, nav.field_goal.x, nav.field_goal.y, kFlowLookCells, &aim)) {
		// The field around standing units has no step for this unit: back
		// onto the plain one.
		if (u->flow_around) {
			u->flow_around = 0;
			u->flow_around_next = now + kFlowAroundFrames;
			return stand();
		}
		aim.x = flow_anchor_x(g, nav.ucx);
		aim.y = flow_anchor_y(g, nav.ucy);
		if (aim.x == pos.x && aim.y == pos.y) return flow_arrive(u);
	}

	lap.lap(3);
	FlowSelf me;
	me.x = (float)pos.x;
	me.y = (float)pos.y;
	me.box = {(float)c->dims[0], (float)c->dims[1], (float)c->dims[2], (float)c->dims[3]};
	me.speed = (float)u->flingy_top_speed.raw_value / 256.0f;
	if (me.speed < 2.0f) me.speed = 2.0f;
	{
		const xy_fp8 h = direction_xy(u->heading);
		me.head_x = (float)h.x.raw_value / 256.0f;
		me.head_y = (float)h.y.raw_value / 256.0f;
	}
	me.side = u->flow_side;
	me.escape = (!terminal && u->flow_stall > 30) ? 1 : 0;
	me.off_grid = nav.on_grid ? 0 : 1;
	auto set_pref = [&](int ax, int ay) {
		const float px = (float)(ax - pos.x), py = (float)(ay - pos.y);
		const float pl = std::sqrt(px * px + py * py);
		if (pl < 0.5f) return 0.0f;
		me.pref_x = px / pl;
		me.pref_y = py / pl;
		me.reach = pl / me.speed;
		return pl;
	};
	float aim_dist = 0.0f;
	me.pref_x = me.head_x;
	me.pref_y = me.head_y;
	if (have_aim) {
		aim_dist = set_pref(aim.x, aim.y);
		if (aim_dist == 0.0f) return flow_arrive(u);
	}

	// Neighbors that this unit can bump into.
	std::array<FlowNeighbor, 48> nb;
	std::array<unit_t*, 48> nb_unit;
	std::array<uint8_t, 48> nb_kind;
	int nb_n = 0;
	{
		const int reach = 72 + (int)(me.speed * (float)kFlowHorizon);
		for (unit_t* n : find_units_noexpand({pos - xy(reach, reach), pos + xy(reach, reach)})) {
			if (n == u || nb_n >= (int)nb.size()) continue;
			if (!u_ground_unit(n) || !unit_can_collide_with(u, n)) continue;
			if (flow_is_static_blocker(n)) continue;
			const int kind = flow_neighbor_kind(n);
			FlowNeighbor& o = nb[(size_t)nb_n];
			nb_unit[(size_t)nb_n] = n;
			nb_kind[(size_t)nb_n] = (uint8_t)kind;
			o.id = nb_n++;
			const xy np = n->sprite->position;
			o.x = (float)np.x;
			o.y = (float)np.y;
			o.vx = (float)n->flow_vx / 256.0f;
			o.vy = (float)n->flow_vy / 256.0f;
			const rect& bb = n->unit_finder_bounding_box;
			o.box = {(float)(np.x - bb.from.x), (float)(np.y - bb.from.y), (float)(bb.to.x - np.x), (float)(bb.to.y - np.y)};
			o.weight = 1.0f;
			// A walking flow unit behind us in right of way has to give way.
			if (kind != flow_nb_parked && flow_unit(n) && n->path && flow_key_before(my_key, flow_eff_key(n))) o.weight = 0.4f;
		}
	}

	lap.lap(4);
	// Is a unit that is not going to move standing on the line to the aim?
	bool blocked = false;
	bool blocked_parked = false;
	if (have_aim) {
		const float look = (aim_dist < 96.0f ? aim_dist : 96.0f) / me.speed;
		for (int k = 0; k < nb_n; ++k) {
			if (nb_kind[(size_t)k] == flow_nb_moving) continue;
			FlowNeighbor still = nb[(size_t)k];
			still.vx = still.vy = 0.0f;
			if (flow_time_to_touch(me, still, me.pref_x * me.speed, me.pref_y * me.speed, look) > look) continue;
			blocked = true;
			if (nb_kind[(size_t)k] == flow_nb_parked) blocked_parked = true;
		}
	}
	// A detour in progress ends once the unit is as close to the goal as the
	// detour was heading for.
	if (u->flow_det_x >= 0) {
		const uint32_t det_cost = terminal ? kFlowInf : flow_cost(*nav.field, u->flow_det_x, u->flow_det_y);
		const bool there = std::abs(nav.ucx - u->flow_det_x) <= 2 && std::abs(nav.ucy - u->flow_det_y) <= 2;
		if (det_cost == kFlowInf || there || field_cost <= det_cost + 20) {
			u->flow_det_x = u->flow_det_y = -1;
			if (!terminal) u->flow_way_x = u->flow_way_y = -1;
		} else need_way = true;
	}

	// Plan around them.
	bool on_way = false;
	if (blocked || need_way) {
		if (u->flow_way_x >= 0 && now < u->flow_way_until && xy{u->flow_way_x, u->flow_way_y} != pos) {
			on_way = true;
		} else {
			u->flow_way_x = u->flow_way_y = -1;
			if (now >= u->flow_way_next) {
				xy way;
				if (flow_find_way(u, *c, nav, terminal, dest, &way) && way != pos) {
					u->flow_way_x = way.x;
					u->flow_way_y = way.y;
					u->flow_way_until = now + kFlowWayFrames;
					on_way = true;
				} else {
					u->flow_way_next = now + 12 + (int)(u->index & 7);
					// No way to the claimed spot any more (units have
					// parked around it since): pick another.
					if (terminal) u->flow_slot_x = u->flow_slot_y = -1;
					// Nor to the end of the detour: start over from the field.
					u->flow_det_x = u->flow_det_y = -1;
					// Parked units close the road and the goal is not far:
					// the place is full. Stop where there is room.
					if (!terminal && blocked_parked && field_cost <= (uint32_t)kFlowCrowd) u->flow_park = 1;
					// Far from the goal: the road is closed. Take the field
					// that leads around the standing units (a unit queueing
					// behind the ones that found the road closed joins them).
					// Not on the first frames of standing still: the units of
					// a squad that was just given its order stand for a moment.
					else if (!terminal && !u->flow_around && now >= u->flow_around_next && u->flow_stall >= kFlowAroundStall &&
					         (blocked_parked || flow_around_known(*c, *nav.field))) {
						u->flow_around = 1;
					}
				}
			}
		}
	} else if (u->flow_way_x >= 0 && (now >= u->flow_way_until || xy{u->flow_way_x, u->flow_way_y} == pos)) {
		u->flow_way_x = u->flow_way_y = -1;
	} else if (u->flow_way_x >= 0) {
		on_way = true;  // keep to the leg we are on until it is done
	}
	if (on_way) {
		aim.x = u->flow_way_x;
		aim.y = u->flow_way_y;
		to_dest = terminal && aim.x == dest.x && aim.y == dest.y;
		have_aim = true;
		aim_dist = set_pref(aim.x, aim.y);
		if (aim_dist == 0.0f) return flow_arrive(u);
	}
	// Heading for this frame.
	lap.lap(5);
	if (!have_aim) {
		aim.x = pos.x;
		aim.y = pos.y;
	}
	// Asked to make way, and standing in it: head for the nearest ground
	// clear of it. From there on this is an ordinary walk, to that point.
	const bool pushed = flow_is_pushed(u);
	bool yielding = false;
	FlowSweep sweep{};
	bool in_sweep = false;
	if (pushed && !me.off_grid) {
		sweep = flow_push_sweep(u);
		in_sweep = flow_sweep_hits(sweep, me.box, me.x, me.y, (float)kFlowSweepIn);
	}
	if (in_sweep) {
		if (u->flow_yield_x < 0 || now >= u->flow_yield_until || xy{u->flow_yield_x, u->flow_yield_y} == pos) {
			xy way;
			if (flow_yield_way(u, *c, nav, sweep, &way) != 0 && way != pos) {
				u->flow_yield_x = way.x;
				u->flow_yield_y = way.y;
				u->flow_yield_until = now + kFlowYieldFrames;
			} else {
				u->flow_yield_x = u->flow_yield_y = -1;
				// Nowhere to go: this unit cannot make way. Then the unit
				// that asked has to, for this one - it is the one of the
				// two that can still move. It is asked with a right of
				// way just ahead of its own.
				unit_t* a = get_unit((size_t)u->flow_push_from);
				const flow_stream_t own = flow_stream_of(u);
				if (a && a != u && flow_unit(a) && a->path && (u->flow_push_sgroup != own.group || u->flow_push_srank != own.rank)) {
					flow_key_t k = flow_eff_key(a);
					if (k.cost > 0) --k.cost;
					else if (k.index > 0) --k.index;
					flow_push(a, u, pos, me.pref_x, me.pref_y, aim_dist > 32.0f ? aim_dist : 32.0f, k, own);
				}
			}
		}
		if (u->flow_yield_x >= 0) {
			aim.x = u->flow_yield_x;
			aim.y = u->flow_yield_y;
			to_dest = false;
			have_aim = true;
			aim_dist = set_pref(aim.x, aim.y);
			yielding = true;
		}
	} else u->flow_yield_x = u->flow_yield_y = -1;
	// Out of the way, and the unit that asked has not passed yet: no step
	// back into its way.
	const bool keep_out = pushed && !me.off_grid && !in_sweep;
	me.has_aim = have_aim ? 1 : 0;
	if (!yielding && (!have_aim || (u->flow_hold && pushed))) {
		// Nothing to walk to this frame: parking with no way found yet, or
		// standing on the stopping place, or stepped aside from it and the
		// unit that asked has not passed yet.
		const flow_snap_t snap = flow_snap(u);
		update_unit_movement_values(u, ems);
		flow_wait(u, snap);
		return false;
	}
	FlowChoice ch = flow_choose(g, me, nb.data(), nb_n);
	if (ch.side != 0) {
		u->flow_side = ch.side;
		u->flow_side_t = 16;
	} else if (u->flow_side_t > 0 && --u->flow_side_t == 0) u->flow_side = 0;

	lap.lap(6);
	// Ask whoever is in the way, and has to give way, to move.
	auto ask = [&](float hx, float hy, float len) {
		std::array<int, 8> ids;
		const int n_ids = flow_blockers(me, nb.data(), nb_n, hx, hy, 2.0f, ids.data(), (int)ids.size());
		for (int k = 0; k < n_ids; ++k) flow_push(nb_unit[(size_t)ids[(size_t)k]], u, pos, hx, hy, len, my_key, my_stream);
	};
	if (yielding && !ch.wait) ask(ch.dx, ch.dy, ch.side == 0 ? aim_dist : 48.0f);
	else if (ch.wait || ch.score < 0.25f) ask(me.pref_x, me.pref_y, aim_dist);

	if (dbg) {
		std::fprintf(flow_debug().out, "u=%d og=%d f=%d pos=%d,%d dest=%d,%d ph=%d stall=%d fc=%u aim=%d,%d td=%d way=%d blk=%d%d psh=%d(by %u c%u) nb=%d ch=%.2f,%.2f w=%d side=%d sc=%.2f hit=%.1f spd=%d",
		             (int)u->index, (int)nav.on_grid, now, pos.x, pos.y, dest.x, dest.y, phase, u->flow_stall, field_cost, aim.x, aim.y, (int)to_dest,
		             (int)on_way, (int)blocked, (int)blocked_parked, (int)yielding + 2 * (int)keep_out, pushed ? u->flow_push_index : 0u, pushed ? u->flow_push_cost : 0u, nb_n, ch.dx, ch.dy, ch.wait, ch.side, ch.score, ch.pref_hit, (int)u->current_speed.raw_value);
	}

	// Waypoint for the engine's own turn and speed code.
	xy wp;
	// side 0 = heading for the aim point itself.
	const bool straight = !ch.wait && ch.side == 0;
	if (ch.wait || straight) wp = xy{aim.x, aim.y};
	else {
		wp = xy{pos.x + (int)std::lround(ch.dx * 48.0f), pos.y + (int)std::lround(ch.dy * 48.0f)};
		if (wp.x < 0) wp.x = 0;
		if (wp.y < 0) wp.y = 0;
		if (wp.x >= (int)game_st.map_width) wp.x = (int)game_st.map_width - 1;
		if (wp.y >= (int)game_st.map_height) wp.y = (int)game_st.map_height - 1;
	}
	const bool final_leg = straight && to_dest && wp == dest;
	// 0x10 = heading for an intermediate point (do not brake for it).
	// 0x40 = that point is the end of the road (brake).
	if (final_leg) {
		if (wp == u->move_target.pos) u_unset_movement_flag(u, 0x10);
		else u_set_movement_flag(u, 0x10);
		u_set_movement_flag(u, 0x40);
	} else {
		u_set_movement_flag(u, 0x10);
		u_unset_movement_flag(u, 0x40);
	}
	u->path->next = wp;
	set_next_target_waypoint(u, wp);
	if (u->next_movement_waypoint != wp) {
		u->next_movement_waypoint = wp;
		u_set_movement_flag(u, 1);
	}

	// The engine freezes a unit that stands on its move target (speed 0,
	// walking flag off). A unit that has to step off it - to let another
	// past, or because it stops somewhere else - gets the target hidden
	// while its step is worked out.
	flow_target_hide_t hide;
	if (!ch.wait && pos == u->move_target.pos && wp != pos) {
		hide.at = &u->move_target.pos;
		hide.keep = u->move_target.pos;
		u->move_target.pos = wp;
	}
	const flow_snap_t snap = flow_snap(u);
	update_unit_movement_values(u, ems);
	if (ch.wait) {
		if (dbg) std::fprintf(flow_debug().out, " WAIT\n");
		flow_wait(u, snap);
		return false;
	}
	if (dbg) {
		const bool uc = ems.position != pos && check_unit_movement_unit_collision(u, ems);
		const bool tc = ems.position != pos && check_unit_movement_terrain_collision(u, ems);
		std::fprintf(flow_debug().out, " step=%d,%d uc=%d tc=%d", ems.position.x - pos.x, ems.position.y - pos.y, (int)uc, (int)tc);
	}

	// The step the engine just computed. Read back from ems, not from
	// u->velocity: units that move in bursts (dragoon) have their velocity
	// zeroed right after the step is computed.
	const xy_fp8 step = ems.exact_position - u->exact_position;
	const xy a{aim.x, aim.y};
	auto on_ground = [&](xy p) {
		if (keep_out && p != pos && flow_sweep_hits(sweep, me.box, (float)p.x, (float)p.y, (float)kFlowSweepIn)) return false;
		return !nav.on_grid || flow_pixel_ok(g, p.x, p.y);
	};
	unit_t* hit_unit = ems.position != pos ? check_unit_movement_unit_collision(u, ems) : nullptr;
	// A step off the pixels the grid vouches for is refused like a blocked
	// one: from out there the only plan is to walk back.
	bool ok = !hit_unit && !flow_step_blocked(u, ems) && on_ground(ems.position);
	if (!ok && hit_unit) {
		// The engine says this unit is in the way: if it has to give way,
		// ask it to clear the walk to this frame's waypoint. (Not the
		// step's own heading: the last step onto a point is a fraction of
		// a pixel, and says nothing about where the unit is going.)
		const float wx = (float)(wp.x - pos.x), wy = (float)(wp.y - pos.y);
		const float wl = std::sqrt(wx * wx + wy * wy);
		if (wl >= 1.0f) flow_push(hit_unit, u, pos, wx / wl, wy / wl, wl, my_key, my_stream);
	}
	if (!ok && straight) {
		// The aim point is no farther than this frame's speed: land on it.
		// The engine's own rule for its waypoint (set_movement_values:
		// speed >= distance left), with the speed it used for this step,
		// so the unit goes no farther in a frame than the engine lets it.
		const bool stepped = step.x != fp8{} || step.y != fp8{};
		if (stepped && a != pos && xy_length(to_xy_fp8(a) - u->exact_position) <= ems.speed) {
			execute_movement_struct e2 = ems;
			e2.position = a;
			e2.exact_position = to_xy_fp8(a);
			if (!flow_step_blocked(u, e2)) {
				ems = e2;
				ok = true;
			}
		}
	}
	if (!ok) {
		// Boxes slide along each other: drop the blocked axis and keep the other.
		const bool x_major = std::abs(step.x.raw_value) >= std::abs(step.y.raw_value);
		for (int k = 0; k < 2 && !ok; ++k) {
			const bool keep_x = (k == 0) == x_major;
			execute_movement_struct e2 = ems;
			e2.exact_position = u->exact_position + (keep_x ? xy_fp8(step.x, fp8{}) : xy_fp8(fp8{}, step.y));
			e2.position = to_xy(e2.exact_position);
			if (e2.position == pos) continue;
			if (straight) {
				// Only when it still gets the unit closer to where it is
				// heading, and not past the aim point on the kept axis.
				const xy d0 = a - pos;
				xy d1 = a - e2.position;
				if (keep_x && (d0.x > 0) != (d1.x > 0) && d1.x != 0) {
					e2.position.x = a.x;
					e2.exact_position.x = fp8::integer(a.x);
					d1.x = 0;
				} else if (!keep_x && (d0.y > 0) != (d1.y > 0) && d1.y != 0) {
					e2.position.y = a.y;
					e2.exact_position.y = fp8::integer(a.y);
					d1.y = 0;
				}
				if (e2.position == pos) continue;
				if ((int64_t)d1.x * d1.x + (int64_t)d1.y * d1.y >= (int64_t)d0.x * d0.x + (int64_t)d0.y * d0.y) continue;
			}
			if (!on_ground(e2.position)) continue;
			if (dbg) {
				std::fprintf(flow_debug().out, " ax(%d,%d u%d t%d)", e2.position.x - pos.x, e2.position.y - pos.y,
				             (int)(check_unit_movement_unit_collision(u, e2) != nullptr), (int)check_unit_movement_terrain_collision(u, e2));
			}
			if (!flow_step_blocked(u, e2)) {
				ems = e2;
				ok = true;
			}
		}
	}
	if (!ok) {
		// Shorter step in the same direction, to close the gap.
		for (int div = 2; div <= 4 && !ok; div *= 2) {
			execute_movement_struct e2 = ems;
			e2.exact_position = u->exact_position + step / div;
			e2.position = to_xy(e2.exact_position);
			if (e2.position == pos) break;
			if (!on_ground(e2.position)) continue;
			if (!flow_step_blocked(u, e2)) {
				ems = e2;
				ok = true;
			}
		}
	}
	if (!ok) {
		// Slide along whatever is in the way, the side the chooser liked first.
		const direction_t pref_dir = xy_direction(xy{aim.x - pos.x, aim.y - pos.y});
		int s0 = ch.side != 0 ? ch.side : (u->flow_side != 0 ? u->flow_side : ((u->index & 1) ? 1 : -1));
		const direction_t tries[4] = {pref_dir + direction_t::from_raw(s0 * 32), pref_dir + direction_t::from_raw(s0 * 64),
		                              pref_dir + direction_t::from_raw(-s0 * 32), pref_dir + direction_t::from_raw(-s0 * 64)};
		for (int i = 0; i < 4 && !ok; ++i) {
			flow_restore(u, snap);
			execute_movement_struct e2 = ems;
			e2.pre_movement_flags = u->movement_flags;
			u->movement_flags &= ~1;
			set_current_velocity_direction(u, tries[i]);
			update_current_speed_towards_waypoint(u);
			set_movement_flags(u, e2);
			set_movement_values(u, e2);
			e2.post_movement_flags = u->movement_flags;
			u->movement_flags = e2.pre_movement_flags | 1;
			if (e2.position == pos) continue;
			const xy_fp8 dv = direction_xy(tries[i]);
			const float sdx = (float)dv.x.raw_value / 256.0f, sdy = (float)dv.y.raw_value / 256.0f;
			if (!flow_los(g, pos.x, pos.y, pos.x + (int)(sdx * 10.0f), pos.y + (int)(sdy * 10.0f))) continue;
			if (!on_ground(e2.position)) continue;
			if (flow_step_blocked(u, e2)) continue;
			u->next_velocity_direction = snap.next_velocity_direction;
			set_desired_velocity_direction(u, tries[i]);
			ems = e2;
			ok = true;
			u->flow_side = i < 2 ? s0 : -s0;
			u->flow_side_t = 16;
		}
		if (dbg) std::fprintf(flow_debug().out, " slide=%d", (int)ok);
	}
	if (!ok) {
		if (dbg) std::fprintf(flow_debug().out, " BLOCKED\n");
		flow_restore(u, snap);
		execute_movement_struct e3;
		e3.refresh_vision = ems.refresh_vision;
		update_unit_movement_values(u, e3);
		flow_wait(u, snap);
		return false;
	}

	if (u->sprite->position != ems.position) {
		if (u->pathing_collision_counter) {
			if (u->pathing_collision_counter > 2) u->pathing_collision_counter = 2;
			else --u->pathing_collision_counter;
		}
	}
	if (dbg) std::fprintf(flow_debug().out, " moved=%d,%d\n", ems.position.x - pos.x, ems.position.y - pos.y);
	// Standing on the stopping place now? The next frame decides whether
	// the unit may stop for good (flow_may_park).
	finish_unit_movement(u, ems);
	return false;
}

// Smoothed velocity of every unit, so neighbors can be predicted. Dragoons
// move in bursts, so one frame's step says little.
void flow_track_velocity(unit_t* u) {
	if (!u->sprite) return;
	const xy p = u->sprite->position;
	const int dx = p.x - u->flow_px;
	const int dy = p.y - u->flow_py;
	if (dx || dy) u->flow_idle = 0;
	else if (u->flow_idle < 100000) ++u->flow_idle;
	if (dx > 48 || dx < -48 || dy > 48 || dy < -48) {
		u->flow_vx = 0;
		u->flow_vy = 0;
	} else {
		u->flow_vx += (dx * 256 - u->flow_vx) / 4;
		u->flow_vy += (dy * 256 - u->flow_vy) / 4;
	}
	u->flow_px = p.x;
	u->flow_py = p.y;
}
