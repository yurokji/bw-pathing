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
//
// Two players. A unit is moved on what its owner may know and on nothing
// else, and it changes the movement of no other player's unit:
//   - everything above is kept per player (grid, fields, streams)
//   - the grid holds the buildings and mineral fields the player has seen
//     (st.flow_known), not the ones that are there
//   - another player's unit counts only while the player sees it (in sight
//     and, if cloaked, detected), and only by what can be seen of it: where
//     it is, how it has moved. Its order, its goal, its stopping place and
//     its right of way are never read. The one exception is a unit the
//     engine's collision check stopped this unit against: that unit is known
//     for a while by touch, as it is to the original code
//   - only a unit of the same player is ever asked to make way

// A unique_ptr that copies what it points at: the flow world is copied with
// the game state.
template<typename T>
struct flow_box {
	std::unique_ptr<T> p;
	flow_box() = default;
	explicit flow_box(std::unique_ptr<T> q) : p(std::move(q)) {}
	flow_box(const flow_box& o) : p(o.p ? std::make_unique<T>(*o.p) : nullptr) {}
	flow_box(flow_box&&) noexcept = default;
	flow_box& operator=(const flow_box& o) {
		p = o.p ? std::make_unique<T>(*o.p) : nullptr;
		return *this;
	}
	flow_box& operator=(flow_box&&) noexcept = default;
	T* get() const {
		return p.get();
	}
	T& operator*() const {
		return *p;
	}
	T* operator->() const {
		return p.get();
	}
};

struct flow_goal_memo_t {
	int tx = -1, ty = -1, comp = -1;
	uint32_t version = 0;
	int gx = -1, gy = -1;
};

// A change to a grid: its version afterwards, and the cells that changed.
struct flow_dirty_t {
	uint32_t version = 0;
	FlowCellRect cells;
};

struct flow_class_t {
	int owner = 0;              // the player whose knowledge the grid holds
	std::array<int, 4> dims{};
	std::vector<uint8_t> base;  // terrain only
	FlowGrid grid;              // terrain + static units
	uint32_t static_sig = 0;
	bool comp_stale = false;    // a change may have split or joined the grid's components: to be worked out again
	std::vector<rect> applied;        // the buildings and mineral fields the grid has closed
	std::vector<flow_dirty_t> dirty;  // the last changes to the grid, oldest first: fields are brought up to date from them
	std::vector<flow_box<FlowField>> full;
	std::vector<flow_box<FlowField>> around;  // fields that lead around standing units
	std::vector<flow_box<FlowField>> avoid;   // fields that lead around a passage the player's own units come down the other way
	std::vector<uint8_t> closed;                     // scratch: the cells those units close
	std::vector<flow_goal_memo_t> memo;
	size_t memo_next = 0;
};

struct flow_world_t {
	uint64_t map_sig = 0;
	std::vector<uint8_t> walk;  // walkable 8x8 tiles of this map
	std::vector<flow_box<flow_class_t>> classes;
	uint64_t tick = 0;
	int budget_frame = -1;  // heavy builds are rationed per frame, see flow_budget_take
	int budget_used = 0;
	int local_used = 0;     // searches of the window around a unit this frame, see flow_local_take
	uint32_t wait_now = 0;   // players refused a build this frame,
	uint32_t wait_prev = 0;  //   and last frame and not served since
	std::array<uint64_t, 8> last_grant{};
	uint64_t grant_tick = 0;
	int last_frame = -1;     // the last frame the world was used on
	// How much precomputation was done, and what it cost (milliseconds).
	int n_base = 0;
	int n_grid = 0;
	int n_full = 0;
	int n_around = 0;
	double ms_base = 0;
	double ms_grid = 0;
	double ms_full = 0;
	int n_copy = 0;        // grids started from another player's grid of the same unit size
	int n_grid_local = 0;  // grids changed around one building or mineral field
	int n_comp_whole = 0;  //   ... of which the components had to be worked out for the whole map
	int n_repair = 0;      // fields brought up to date after such a change
	int n_repair_gave_up = 0;
	int n_swap = 0;
	int n_avoid_look = 0;  // roads looked over for units of the player's own coming the other way through a passage
	int n_avoid = 0;       //   ... and other roads taken because of them
	int n_avoid_again = 0; //   ... and worked out again because the grid had changed on them
	int n_old_field = 0;   // unit-frames a unit stood because its field was of an older grid and had no step for it
	int n_seen_look = 0;   // other roads worked out because another player's units were seen coming up a passage
	int n_seen = 0;        //   ... of which there was one
	int n_seen_again = 0;  //   ... and roads changed again, from the other road, because that led into such a passage in turn
	std::vector<uint32_t> opp;        // scratch for flow_avoid_decide: per cell, who comes through when and which way
	std::vector<uint32_t> opp_cells;  //   the cells of it in use
	std::vector<uint32_t> opp_hit;
	FlowField avoid_try;  // scratch for flow_avoid_road_again: a road that is kept only if it is worth taking
	double ms_grid_local = 0;
	double ms_repair = 0;
	int n_reach = 0; // searches for the goal inside the local window
	int n_way = 0;   // searches for a way around stationary units
	int n_park = 0;  // searches for a place to stop
	int n_yield = 0; // searches for ground clear of a unit with the right of way
	int n_anchor = 0;   // steps taken anchor by anchor past a corner the engine would not let a straight step by
	int n_may_park = 0; // looks whether a unit that stops would cut off another
	int n_local_wait = 0; // unit-frames a search waited for the next frame
	int n_giveway = 0;  // unit-frames a unit gave way to another player's unit on sight
	std::vector<uint8_t> known_hit;  // scratch for flow_known_update
	FlowGridScratch grid_scratch;
	FlowRepair repair;
	FlowDetour detour;
	FlowDetour detour2;
	std::vector<uint16_t> labels_a, labels_b;
	std::vector<int> label_n;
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
	double* prof;
	std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
	std::chrono::steady_clock::time_point t = t0;
	explicit flow_lap_t(double* p) : prof(p) {}
	void lap(int i) {
		const auto n = std::chrono::steady_clock::now();
		prof[i] += std::chrono::duration<double, std::milli>(n - t).count();
		t = n;
	}
	~flow_lap_t() {
		prof[11] += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
	}
#else
	explicit flow_lap_t(double*) {}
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

// Everything the flow mode has worked out for this game. It is kept in the
// game state (state::flow_world) and copied with it, so a copy of a game goes
// on exactly as the game itself.
flow_world_t& flow_world() const {
	flow_world_box& b = st.flow_world;
	if (!b.p) {
		b.p = new flow_world_t();
		b.clone = [](const void* q) -> void* {
			return new flow_world_t(*static_cast<const flow_world_t*>(q));
		};
		b.drop = [](void* q) {
			delete static_cast<flow_world_t*>(q);
		};
	}
	return *static_cast<flow_world_t*>(b.p);
}

// Forget it all: as a game loaded from a file that does not hold it.
void flow_world_reset() {
	st.flow_world = flow_world_box();
}

enum {
	kFlowShare = 10 * 40,        // goals within this walk of each other share one whole-map field
	kFlowDirectCells = 40,       // goal this close (cells, each axis): plan straight to the stopping place
	kFlowDirectNum = 17,         //   ... if the walk there is no longer than 17/16 of the straight line
	kFlowDirectDen = 16,
	kFlowDirectSlack = 10 * 2,   //   plus two cells
	kFlowCrowd = 10 * 80,        // parked units block the road this close to the goal: stop where there is room
	kFlowCrowdEdge = 10 * 120,   // ... and an army that has stopped there may stand out to here
	kFlowFullCap = 16,
	kFlowBuildCellsPerFrame = 600000,  // grids and whole-map fields built in one frame: this many cells' worth
	                             //   (two on a 128x128-tile map, one on anything larger)
	kFlowLocalPerFrame = 24,     // searches of the window around a unit in one frame,
	kFlowLocalBusy = 8,          //   and in one that has already built a grid or a field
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
	kFlowDetourSlack = 48,       // a detour is given twice the time its walk takes and this many frames, then planned afresh
	kFlowDetourGain = 10 * 20,   // a detour ends once it is this much closer to the goal
	kFlowParkGiveUp = 192,       // frames standing on one pixel on the way to the stopping place
	kFlowParkLost = 720,         // frames without getting closer to it, moving or not
	kFlowParkWalk = 48 * 10,     // a unit that has lost its stopping place out of the window takes one within this walk (cost; FlowDetour::kHalf cells) before one farther off
	kFlowParkStray = 4,          // ... and stops where it stands once it has lost that many
	kFlowAroundCap = 4,          // whole-map fields around standing units, kept per unit size
	kFlowAroundFrames = 96,      // such a field is computed again after this long: the units may have left
	kFlowAroundStall = 24,       // frames without progress before a unit asks for one
	kFlowRoomCells = 48,         // free cells that standing units cut off from a unit: this many are room, fewer a pocket among them
	kFlowRoomNear = 6 * 10,      // the goal stands in such room when the walk from it to the room is no longer than this (cost)
	kFlowFullSlack = 12 * 10,    // ... and the unit is kept out of it when the nearest spot it can get to is this much farther from the goal
	kFlowShutFrames = 48,        // a road found closed before the goal is looked at again after this long
	kFlowShutMax = 24,           // ... and this many times (about a minute): then the unit stops in front of it
	kFlowTouchFrames = 48,       // how long a unit walked into, and not seen, is remembered
	kFlowGiveWayStall = 8,       // frames without progress before a unit gives way to an ally's unit that goes first
	kFlowGiveWaySeen = 240,      // ... to one seen walking within this many frames, or kept from walking on since
	kFlowGiveWayStep = 8,        // kept from walking on: a unit of another player this many pixels ahead of it
	kFlowGiveWayRoom = 48,       // with room in front of it for this long and still standing: it stands there for good
	kFlowStandLong = 24 * 56,    // about a minute: a unit seen standing this long is not on its way anywhere
	kFlowTerrainReach = 12,      // room around a place: walls are looked for this many 8-pixel tiles each way
	kFlowGiveWayNarrower = 3,    // of two units of different players, the one with this many tiles less room goes first
	kFlowGiveWayLong = 96,       // ... but one that has stood this long gives way by the players' numbers alone
	kFlowAnimalRest = 75,        // a neutral animal rests for at most this many frames between two walks (order_Critter)
	kFlowAvoidDelay = 12,        // frames after its order before a unit's road is looked over for oncoming units
	kFlowAvoidNarrow = 13,       // a passage: ground less than this many cells from a wall
	kFlowAvoidBand = 3,          // a unit's road is taken to be this many cells wide to each side
	kFlowAvoidWindow = 120,      // frames: units that are due at a cell this close in time meet there
	kFlowAvoidMin = 6,           // cells of road in such a meeting before it counts
	kFlowAvoidExtra = 1500,      // the other road is taken when it is at most this much longer (cost: 10 a cell)
	kFlowAvoidCap = 4,
	kFlowAvoidSteps = 8000,
	kFlowSeenEvery = 8,          // frames between a unit's looks up its road for another player's units coming down it
	kFlowSeenAhead = 96,         // cells of road looked over
	kFlowSeenUnits = 3,          // that many of them walking the other way through a passage on it are a stream
	kFlowSeenStall = 48,         // a unit of the player that goes first takes the other road only once it has not got on for this long
	kFlowSeenAgain = 240,        // frames before another road is worked out again for the same goal
	kFlowSwapStall = 8,          // frames without getting closer to its stopping place before a unit looks for an exchange
	kFlowSwapGain = 16,          // ... which has to shorten the two walks together by more than this many pixels
	kFlowSwapFar = 64,           // ... and may put neither unit more than this much farther from where it was sent
	kFlowSwapMax = 8             // ... and is a unit's last after this many for one order
};

// Building the grid for a unit size, or a whole-map field, takes a few
// milliseconds. No frame does more than a fixed number of them; a unit whose
// grid or field is not ready stands for that frame. The limit is a count, not
// a clock, so the game stays deterministic.
//
// The frame's room is shared by all players. A player that was refused goes
// before one that has been served since, so a player giving orders all over
// the map cannot keep another player's units waiting.
void flow_budget_roll() {
	flow_world_t& w = flow_world();
	const int now = (int)st.current_frame;
	if (w.budget_frame != now) {
		w.budget_frame = now;
		w.budget_used = 0;
		w.local_used = 0;
		w.wait_prev = w.wait_now;
		w.wait_now = 0;
	}
}

// Work that was done without asking (a grid changed around one building, a
// field brought up to date): it counts against the frame all the same.
void flow_budget_charge(size_t cells) {
	flow_budget_roll();
	flow_world_t& w = flow_world();
	w.budget_used += (int)(cells < ((size_t)1 << 28) ? cells : ((size_t)1 << 28));
}

// Is there room for one more build of `cells` cells (0 = one pass over the
// whole map) for this player in this frame. A player that is refused is
// noted as waiting.
bool flow_budget_room(int owner, int cells = 0) {
	flow_world_t& w = flow_world();
	flow_budget_roll();
	// One build is one pass over the whole map: weigh it by the map's cells.
	const int whole = (int)game_st.map_tile_width * 4 * (int)game_st.map_tile_height * 4;
	if (cells == 0) cells = whole;
	// Players left waiting last frame who were served longer ago than this one.
	int ahead = 0;
	for (int o = 0; o < 8; ++o) {
		if (o != owner && (w.wait_prev & (1u << o)) && w.last_grant[(size_t)o] < w.last_grant[(size_t)owner]) ++ahead;
	}
	// (one build always fits a frame that has had next to nothing to do yet)
	const bool room = ahead == 0 ? (w.budget_used <= whole / 8 || w.budget_used + cells <= kFlowBuildCellsPerFrame)
	                             : w.budget_used + cells * (ahead + 1) <= kFlowBuildCellsPerFrame;
	if (!room) w.wait_now |= 1u << owner;
	return room;
}

bool flow_budget_take(int owner, int cells = 0) {
	if (!flow_budget_room(owner, cells)) return false;
	flow_world_t& w = flow_world();
	if (cells == 0) cells = (int)game_st.map_tile_width * 4 * (int)game_st.map_tile_height * 4;
	w.budget_used += cells;
	w.last_grant[(size_t)owner] = ++w.grant_tick;
	w.wait_prev &= ~(1u << owner);
	return true;
}

// The searches of the window around a unit (for its stopping place, a way
// around standing units) take up to a millisecond each, and a squad that
// arrives asks for many at once. A frame does a fixed number of them; the
// unit that finds none left goes on as it was and asks again in the next.
bool flow_local_take() {
	flow_world_t& w = flow_world();
	flow_budget_roll();
	if (w.local_used >= (w.budget_used > kFlowBuildCellsPerFrame / 2 ? kFlowLocalBusy : kFlowLocalPerFrame)) {
		++w.n_local_wait;
		return false;
	}
	++w.local_used;
	return true;
}

uint64_t flow_map_sig() const {
	uint64_t s = (uint64_t)game_st.map_tile_width * 1000003u + (uint64_t)game_st.map_tile_height;
	for (auto& c : game_st.regions.contours) s = s * 1099511628211ull + (uint64_t)c.size();
	s = s * 1099511628211ull + (uint64_t)game_st.regions.regions.size();
	return s ? s : 1;
}

// What a player may know of a unit that is not its own: nothing unless the
// unit was on the player's screen when the last frame ended, that is on
// ground the player saw and, when cloaked or burrowed, detected
// (flow_sight_update).
bool flow_sees(int owner, const unit_t* n) const {
	return n->owner == owner || n->flow_seen[(size_t)owner] != 0;
}

// How another player's unit has been seen to move: the mean of its last
// steps, as many as `owner` has watched (four at most), in 1/256 pixel per
// frame. Returns how many steps that is; 0 = just come into sight.
int flow_seen_motion(int owner, const unit_t* n, int* vx, int* vy) const {
	const int m = std::min(4, (int)n->flow_seen[(size_t)owner] - 1);
	*vx = 0;
	*vy = 0;
	if (m <= 0) return 0;
	for (int i = 0; i < m; ++i) {
		*vx += n->flow_dx[i];
		*vy += n->flow_dy[i];
	}
	*vx = *vx * 256 / m;
	*vy = *vy * 256 / m;
	return m;
}

// For how many frames `owner` has seen it stand on the same pixel.
int flow_seen_idle(int owner, const unit_t* n) const {
	return std::min(n->flow_idle, (int)n->flow_seen[(size_t)owner] - 1);
}

// ... or a unit the engine's collision check stopped this one against a
// moment ago. The original code knows the unit it has collided with too.
bool flow_knows(const unit_t* u, const unit_t* n) const {
	if (n->owner == u->owner) return true;
	if (flow_sees(u->owner, n)) return true;
	return u->flow_touch != 0 && (int)st.current_frame < u->flow_touch_until && get_unit_id(n).raw_value == (uint16_t)u->flow_touch;
}

// Does the player see any of the ground under this box right now. (A
// building is seen when any tile under it is.)
bool flow_place_seen(int owner, const rect& box) const {
	const int tw = (int)game_st.map_tile_width, th = (int)game_st.map_tile_height;
	const int x0 = std::max(0, box.from.x / 32), y0 = std::max(0, box.from.y / 32);
	const int x1 = std::min(tw - 1, box.to.x / 32), y1 = std::min(th - 1, box.to.y / 32);
	for (int y = y0; y <= y1; ++y) {
		for (int x = x0; x <= x1; ++x) {
			if (~st.tiles[(size_t)y * (size_t)tw + (size_t)x].visible & (1 << owner)) return true;
		}
	}
	return false;
}

bool flow_is_static_blocker(const unit_t* b) const {
	if (!b->sprite || !b->unit_type) return false;
	if (b->unit_finder_bounding_box.to.x < 0) return false;
	if (~b->pathing_flags & 1) return false;
	if (u_no_collide(b)) return false;
	if (!u_ground_unit(b)) return false;
	return ut_flag(b->unit_type, unit_type_t::flag_resource) || u_grounded_building(b);
}

// Buildings and mineral fields are units, not terrain, and a player knows
// only the ones it has seen. Bring a player's list up to date: add what it
// sees now, and forget what it sees is gone (its own it knows of without
// looking). A building destroyed out of its sight stays on the list until
// the player sees the place again, as the building stays on its screen.
void flow_known_update(int owner) {
	const int now = (int)st.current_frame;
	if (now < st.flow_known_next[(size_t)owner]) return;
	st.flow_known_next[(size_t)owner] = now + 8;
	auto& known = st.flow_known[(size_t)owner];
	flow_world_t& w = flow_world();
	w.known_hit.assign(known.size(), 0);
	bool changed = false;
	for (const unit_t* b : ptr(st.visible_units)) {
		if (!flow_is_static_blocker(b)) continue;
		if (!flow_sees(owner, b)) continue;
		const rect& bb = b->unit_finder_bounding_box;
		size_t i = 0;
		for (; i < known.size(); ++i) {
			if (known[i].box.from == bb.from && known[i].box.to == bb.to) break;
		}
		if (i == known.size()) {
			known.push_back({bb, (int)b->owner});
			w.known_hit.push_back(1);
			changed = true;
		} else {
			known[i].owner = (int)b->owner;
			w.known_hit[i] = 1;
		}
	}
	size_t keep = 0;
	for (size_t i = 0; i < known.size(); ++i) {
		if (!w.known_hit[i] && (known[i].owner == owner || flow_place_seen(owner, known[i].box))) {
			changed = true;
			continue;
		}
		if (keep != i) known[keep] = known[i];
		++keep;
	}
	known.resize(keep);
	if (changed) ++st.flow_known_sig[(size_t)owner];
}

// The standing units of other players that a road was found closed by
// (flow_around_field): what the player goes on knowing of each once it is
// off its screen. Forgotten when the unit is seen and is not where it stood,
// or when the place is seen and the unit is not.
void flow_stood_update(int owner) {
	auto& stood = st.flow_stood[(size_t)owner];
	size_t keep = 0;
	for (size_t i = 0; i < stood.size(); ++i) {
		const auto& e = stood[i];
		const unit_t* n = get_unit(unit_id(e.id));
		bool gone;
		if (n && n->sprite && flow_sees(owner, n)) {
			const rect& bb = n->unit_finder_bounding_box;
			gone = bb.from != e.box.from || bb.to != e.box.to;
		} else gone = flow_place_seen(owner, e.box);
		if (gone) continue;
		if (keep != i) stood[keep] = stood[i];
		++keep;
	}
	stood.resize(keep);
}

// The cells where this size of unit, standing on the anchor, would overlap
// the box.
FlowCellRect flow_box_cells(const flow_class_t& c, const rect& bb) const {
	const FlowGrid& g = c.grid;
	auto ceil_div8 = [](int n) {
		return n >= 0 ? (n + 7) / 8 : n / 8;
	};
	auto floor_div8 = [](int n) {
		return n >= 0 ? n / 8 : (n - 7) / 8;
	};
	FlowCellRect r;
	r.x0 = std::max(ceil_div8(bb.from.x - c.dims[2] - g.ox), 0);
	r.x1 = std::min(floor_div8(bb.to.x + c.dims[0] - g.ox), g.w - 1);
	r.y0 = std::max(ceil_div8(bb.from.y - c.dims[3] - g.oy), 0);
	r.y1 = std::min(floor_div8(bb.to.y + c.dims[1] - g.oy), g.h - 1);
	return r;
}

// Close every cell where this size of unit would overlap a building or
// mineral field its player knows of. The first time the whole grid is worked
// out. After that, when the player's list changes, only the ground around
// what was added to it or taken off it: a building is a few cells of a map
// of hundreds of thousands.
void flow_refresh_static(flow_class_t& c) {
	flow_known_update(c.owner);
	const uint32_t sig = st.flow_known_sig[(size_t)c.owner] + 1;
	flow_world_t& w = flow_world();
	FlowGrid& g = c.grid;
	// The components, when they may have split or joined: once for all the
	// changes of a frame, and as a build like the others, when the frame has
	// room for it. (One building can do it to the grid of every unit size
	// there is: four passes over a large map in one frame took 39 ms.) Until
	// then the units of this size stand (flow_class_for).
	auto components = [&]() {
		if (!c.comp_stale || !flow_budget_take(c.owner, g.w * g.h / 2)) return;
		flow_timer_t timer(w.ms_grid_local);
		flow_grid_components(&g);
		c.comp_stale = false;
		++w.n_comp_whole;
	};
	if (sig == c.static_sig && c.grid.version != 0) return components();
	const auto& known = st.flow_known[(size_t)c.owner];
	auto close = [&](const FlowCellRect& r, const FlowCellRect& within) {
		for (int ty = std::max(r.y0, within.y0); ty <= std::min(r.y1, within.y1); ++ty) {
			for (int tx = std::max(r.x0, within.x0); tx <= std::min(r.x1, within.x1); ++tx) g.stand[(size_t)ty * (size_t)g.w + (size_t)tx] = 0;
		}
	};
	if (g.version == 0) {
		// No room this frame: the units of this size stand one frame more.
		if (!flow_budget_take(c.owner)) return;
		flow_timer_t timer(w.ms_grid);
		c.static_sig = sig;
		g.stand = c.base;
		c.applied.clear();
		const FlowCellRect all{0, 0, g.w - 1, g.h - 1};
		for (const auto& k : known) {
			close(flow_box_cells(c, k.box), all);
			c.applied.push_back(k.box);
		}
		flow_grid_finish(&g);
		c.dirty.clear();
		c.memo.clear();
		++w.n_grid;
		return;
	}
	c.static_sig = sig;
	bool changed = false;
	auto changed_at = [&](const FlowCellRect& r) {
		flow_timer_t timer(w.ms_grid_local);
		const size_t work = flow_grid_update(&g, r.x0, r.y0, r.x1, r.y1, &w.grid_scratch, &c.comp_stale);
		flow_budget_charge(work);
		++w.n_grid_local;
		c.dirty.push_back({g.version, r});
		if (c.dirty.size() > 48) c.dirty.erase(c.dirty.begin());
		changed = true;
	};
	auto same = [](const rect& a, const rect& b) {
		return a.from == b.from && a.to == b.to;
	};
	// Gone from the list: the ground is open again, except where another
	// one on the list covers it.
	for (size_t i = 0; i < c.applied.size();) {
		bool still = false;
		for (const auto& k : known) still = still || same(k.box, c.applied[i]);
		if (still) {
			++i;
			continue;
		}
		const FlowCellRect r = flow_box_cells(c, c.applied[i]);
		c.applied[i] = c.applied.back();
		c.applied.pop_back();
		for (int ty = r.y0; ty <= r.y1; ++ty) {
			for (int tx = r.x0; tx <= r.x1; ++tx) g.stand[(size_t)ty * (size_t)g.w + (size_t)tx] = c.base[(size_t)ty * (size_t)g.w + (size_t)tx];
		}
		for (const rect& o : c.applied) close(flow_box_cells(c, o), r);
		changed_at(r);
	}
	// New on the list.
	const size_t had = c.applied.size();
	for (const auto& k : known) {
		bool have = false;
		for (size_t i = 0; i < had && !have; ++i) have = same(k.box, c.applied[i]);
		if (have) continue;
		c.applied.push_back(k.box);
		const FlowCellRect r = flow_box_cells(c, k.box);
		close(r, r);
		changed_at(r);
	}
	components();
	// Fields of the grid as it was stay: each is brought up to date when a
	// unit next asks for it (flow_full_field).
	if (changed) c.memo.clear();
}

// The grid for this player and this unit's size. Null with *pending set: not
// built yet, and this frame's budget is spent.
flow_class_t* flow_class_for(int owner, const unit_type_t* ut, bool* pending) {
	*pending = false;
	flow_world_t& w = flow_world();
	const uint64_t sig = flow_map_sig();
	// Another map or another state, or the clock went back (a game loaded
	// into the same state): nothing kept is valid.
	if (w.map_sig != sig || (int)st.current_frame < w.last_frame) {
		w = flow_world_t();
		w.map_sig = sig;
	}
	w.last_frame = (int)st.current_frame;
	const std::array<int, 4> dims = {ut->dimensions.from.x, ut->dimensions.from.y, ut->dimensions.to.x, ut->dimensions.to.y};
	flow_class_t* c = nullptr;
	const flow_class_t* same_size = nullptr;  // another player's: the terrain is the same
	for (auto& p : w.classes) {
		if (p->dims != dims) continue;
		if (p->owner == owner) {
			c = p.get();
			break;
		}
		same_size = p.get();
	}
	if (!c) {
		const int gw = (int)game_st.map_tile_width * 4;
		const int gh = (int)game_st.map_tile_height * 4;
		if (gw <= 0 || gh <= 0) return nullptr;
		if (same_size && same_size->grid.version == 0) same_size = nullptr;
		if (!flow_budget_take(owner)) {
			*pending = true;
			return nullptr;
		}
		w.classes.emplace_back(std::make_unique<flow_class_t>());
		c = w.classes.back().get();
		flow_timer_t timer(w.ms_base);
		if (same_size) {
			// The terrain is the same for every player. Start from the other
			// player's grid; what the two know differently is then changed
			// like a building going up or down (flow_refresh_static).
			c->base = same_size->base;
			c->grid = same_size->grid;
			c->applied = same_size->applied;
			c->comp_stale = same_size->comp_stale;
			c->owner = owner;
			c->dims = dims;
			c->static_sig = 0;
			++w.n_copy;
		} else {
			c->owner = owner;
			c->dims = dims;
			c->grid.w = gw;
			c->grid.h = gh;
			c->grid.cell = 8;
			// Anchors where the unit's left and top edges sit on tile edges.
			c->grid.ox = dims[0] & 7;
			c->grid.oy = dims[1] & 7;
			++w.n_base;
			if (w.walk.size() != (size_t)gw * (size_t)gh) {
				w.walk.assign((size_t)gw * (size_t)gh, 0);
				for (int ty = 0; ty < gh; ++ty) {
					for (int tx = 0; tx < gw; ++tx) w.walk[(size_t)ty * (size_t)gw + (size_t)tx] = is_walkable(xy{tx * 8, ty * 8}) ? 1 : 0;
				}
			}
			// The same cells unit_type_can_fit_at accepts at each anchor.
			flow_stand_from_tiles(w.walk, gw, gh, 8, dims.data(), &c->base);
			// Nothing to stand on until the grid is finished, which takes a
			// turn of its own (flow_refresh_static).
			const size_t n = (size_t)gw * (size_t)gh;
			c->grid.stand.assign(n, 0);
			c->grid.clear.assign(n, 0);
			c->grid.nb.assign(n, 0);
			c->grid.comp.assign(n, -1);
		}
	}
	flow_refresh_static(*c);
	if (c->grid.version == 0 || c->comp_stale) {
		*pending = true;
		return nullptr;
	}
	return c;
}

// Bring a field computed on an older grid up to date, from the list of what
// has changed since. False: too much has changed (or too long ago), and the
// field has to be computed afresh.
bool flow_field_catch_up(flow_class_t& c, FlowField* f) {
	const FlowGrid& g = c.grid;
	if (f->grid_version == g.version) return true;
	if (f->repair_gave_up == g.version) return false;
	flow_world_t& w = flow_world();
	std::array<FlowCellRect, 48> rects;
	int n = 0;
	bool whole = !c.dirty.empty() && f->grid_version + 1 >= c.dirty.front().version;
	if (whole) {
		for (const auto& d : c.dirty) {
			if (d.version > f->grid_version && n < (int)rects.size()) rects[(size_t)n++] = d.cells;
		}
	}
	bool ok = false;
	if (whole) {
		// This frame has had its share of work: the field waits a frame.
		flow_budget_roll();
		if (w.budget_used > kFlowBuildCellsPerFrame / 2) return false;
		flow_timer_t timer(w.ms_repair);
		size_t work = 0;
		// Worth it up to a sixty-fourth of the map: a cell worked out again
		// costs several times a cell of the first pass.
		ok = flow_field_repair(g, f, rects.data(), n, (size_t)g.w * (size_t)g.h / 64, &w.repair, &work);
		flow_budget_charge(work * 8);
	}
	if (ok) ++w.n_repair;
	else {
		f->repair_gave_up = g.version;
		++w.n_repair_gave_up;
	}
	return ok;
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
	// The grid has changed since the field was computed: bring it up to date
	// around what changed.
	if (old && flow_field_catch_up(c, old)) {
		const uint32_t d = flow_cost(*old, gx, gy);
		if (solo ? d == 0 : d <= (uint32_t)kFlowShare) {
			old->last_use = ++w.tick;
			return old;
		}
	}
	if (!flow_budget_take(c.owner)) {
		if (old) old->last_use = ++w.tick;
		return old;
	}
	// Reuse the slot of a field nobody has asked for the longest; one of an
	// old grid goes first.
	FlowField* f = nullptr;
	if (c.full.size() < (size_t)kFlowFullCap) {
		c.full.emplace_back(std::make_unique<FlowField>());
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
//
// The player's own standing units have no order and stay where they are. Of
// another player's the player knows only that they stand now. The field
// keeps since when the plain road has been closed by one of those (see
// flow_around_take).
FlowField* flow_around_field(const unit_t* u, flow_class_t& c, const FlowField& plain) {
	flow_world_t& w = flow_world();
	const FlowGrid& g = c.grid;
	const int now = (int)st.current_frame;
	FlowField* f = nullptr;
	// (kept through a change of the grid for as long as it lasts: like a field
	// of the old grid it is wrong only around what changed, and every step is
	// checked against the grid as it is)
	for (auto& p : c.around) {
		if (p->gx == plain.gx && p->gy == plain.gy) f = p.get();
	}
	if (f && now - f->built_frame < kFlowAroundFrames) {
		f->last_use = ++w.tick;
		return f;
	}
	if (!flow_budget_take(c.owner)) {
		if (f) f->last_use = ++w.tick;
		return f;
	}
	if (!f) {
		if (c.around.size() < (size_t)kFlowAroundCap) {
			c.around.emplace_back(std::make_unique<FlowField>());
			f = c.around.back().get();
		} else {
			for (auto& p : c.around) {
				if (!f || p->last_use < f->last_use) f = p.get();
			}
		}
		f->rear_max = 0;
		f->rear_frame = -1000000;
		f->closed_since = -1;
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
	// The cells where this unit size, standing on the anchor, would overlap
	// a unit that stands in `bb`. 1 = an enemy's: a unit that waits in front
	// of that one is shot at, so there is no waiting for it to leave. 2 =
	// any other unit, alone.
	auto close = [&](const rect& bb, uint8_t kind) {
		int cx0 = ceil_div8(bb.from.x - c.dims[2] - g.ox);
		int cx1 = floor_div8(bb.to.x + c.dims[0] - g.ox);
		int cy0 = ceil_div8(bb.from.y - c.dims[3] - g.oy);
		int cy1 = floor_div8(bb.to.y + c.dims[1] - g.oy);
		if (cx1 >= plain.gx - keep && cx0 <= plain.gx + keep && cy1 >= plain.gy - keep && cy0 <= plain.gy + keep) return;
		cx0 = std::max(cx0, 0);
		cy0 = std::max(cy0, 0);
		cx1 = std::min(cx1, g.w - 1);
		cy1 = std::min(cy1, g.h - 1);
		for (int cy = cy0; cy <= cy1; ++cy) {
			for (int cx = cx0; cx <= cx1; ++cx) {
				uint8_t& cell = c.closed[(size_t)cy * (size_t)g.w + (size_t)cx];
				if (kind == 1) cell = 1;
				else if (!cell) cell = 2;
			}
		}
	};
	auto kind_of = [&](int owner) -> uint8_t {
		if (owner != (int)u->owner && owner < 12 && !st.alliances[(size_t)u->owner][(size_t)owner]) return 1;
		return 2;
	};
	auto& stood = st.flow_stood[(size_t)u->owner];
	for (const unit_t* n : ptr(st.visible_units)) {
		if (n == u || !n->sprite || !n->unit_type) continue;
		if (n->unit_finder_bounding_box.to.x < 0) continue;
		if (!u_ground_unit(n) || !unit_can_collide_with(u, n)) continue;
		if (flow_is_static_blocker(n)) continue;
		// Its player's own, and those of other players that the player sees
		// standing: anywhere on the map, as the player sees them.
		if (!flow_sees(u->owner, n)) continue;
		if (flow_neighbor_kind(u, n) != flow_nb_parked) continue;
		const rect& bb = n->unit_finder_bounding_box;
		close(bb, kind_of((int)n->owner));
		// Another player's: it stays known as it stands here once it is off
		// the screen (flow_stood_update).
		if (n->owner != u->owner) {
			const uint16_t id = get_unit_id(n).raw_value;
			size_t i = 0;
			while (i < stood.size() && stood[i].id != id) ++i;
			if (i == stood.size()) stood.push_back({bb, (int)n->owner, id});
			else {
				stood[i].box = bb;
				stood[i].owner = (int)n->owner;
			}
		}
	}
	// ... and those it saw standing, and has not seen move or gone since.
	for (const auto& e : stood) {
		const unit_t* n = get_unit(unit_id(e.id));
		if (n && n->sprite && flow_sees(u->owner, n)) continue;
		close(e.box, kind_of(e.owner));
	}
	flow_field_compute(g, plain.gx, plain.gy, 0, f, c.closed.data());
	// What the plain road runs into first, from where this unit stands.
	{
		int x = flow_cell_x(g, u->sprite->position.x), y = flow_cell_y(g, u->sprite->position.y);
		uint8_t first = 0;
		for (int i = 0; i < 4096 && !first; ++i) {
			if (x >= 0 && y >= 0 && x < g.w && y < g.h) first = c.closed[(size_t)y * (size_t)g.w + (size_t)x];
			int nx, ny;
			if (first || !flow_descend(g, plain, x, y, &nx, &ny)) break;
			x = nx;
			y = ny;
		}
		if (first != 2) f->closed_since = -1;
		else if (f->closed_since < 0) f->closed_since = now;
	}
	f->built_frame = now;
	f->last_use = ++w.tick;
	++w.n_around;
	return f;
}

// Has a field around standing units been computed for this goal lately.
bool flow_around_known(const flow_class_t& c, const FlowField& plain) const {
	const int now = (int)st.current_frame;
	for (auto& p : c.around) {
		if (p->gx == plain.gx && p->gy == plain.gy && now - p->built_frame < kFlowAroundFrames) return true;
	}
	return false;
}

// Does the unit take the road around standing units from where it is. When
// an enemy's units close the plain road: yes. When others do, the player's
// own among them, nobody knows for how long. The unit waits in front of
// them for as long as the other road would take it longer to walk, and
// takes it then: whenever they leave, it has lost no more than twice what
// it had to.
bool flow_around_take(const unit_t* u, const FlowField& around, uint32_t on_plain, uint32_t on_around) const {
	if (u->flow_around == 2 || around.closed_since < 0) return true;
	if (on_plain == kFlowInf || on_around <= on_plain) return true;
	// Cost 10 a cell of 8 pixels, at the unit's top speed.
	const uint64_t speed = (uint64_t)std::max((int)u->flingy_top_speed.raw_value, 64);
	const uint64_t frames = (uint64_t)(on_around - on_plain) * 205u / speed;
	return (uint64_t)((int)st.current_frame - around.closed_since) >= frames;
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

// The field a unit walked down on its last step, and the grid it belongs
// to: the one for its goal, or the one that leads around a passage when the
// unit takes that (or the units of its order have been found to).
const FlowField* flow_walked_field(const unit_t* m, const FlowGrid** grid) {
	if (m->flow_fx < 0) return nullptr;
	const auto& d = m->unit_type->dimensions;
	for (auto& p : flow_world().classes) {
		if (p->owner != (int)m->owner || p->dims[0] != d.from.x || p->dims[1] != d.from.y || p->dims[2] != d.to.x || p->dims[3] != d.to.y) continue;
		const FlowField* plain = nullptr;
		for (auto& f : p->full) {
			if (f->gx != m->flow_fx || f->gy != m->flow_fy || f->cost.empty()) continue;
			if (!plain || f->grid_version > plain->grid_version) plain = f.get();
		}
		if (!plain) return nullptr;
		*grid = &p->grid;
		if (m->flow_avoid == 2 || (m->flow_avoid == 0 && plain->avoid_group == m->flow_group && plain->avoid_state == 2)) {
			for (auto& f : p->avoid) {
				if (f->gx == plain->gx && f->gy == plain->gy && f->avoid_group == m->flow_group && !f->cost.empty()) return f.get();
			}
		}
		return plain;
	}
	return nullptr;
}

// Two streams of a player's units that meet head-on in a passage stop each
// other: one has to back out of it before the other can come through. The
// field knows nothing of that; it gives every unit the shortest road. So,
// once for the units of an order: walk down the road the field gives, and
// the roads the player's other walking units are on, and see whether they
// are due in the same passage at the same time, going opposite ways. If so,
// a field for the same goal with that stretch of the passage closed gives
// the other road; it is taken when it is not much longer.
//
// What is read is the player's own: where its units are, and the fields
// they walk down. Returns 1 (keep to the road), 2 (take the other), or 0:
// not decided this frame.
int flow_avoid_decide(unit_t* u, flow_class_t& c, const flow_nav_t& nav) {
	const FlowField& plain = *nav.field;
	if (plain.avoid_group == u->flow_group && plain.avoid_state != 0) return plain.avoid_state;
	flow_world_t& w = flow_world();
	const FlowGrid& g = c.grid;
	if (plain.grid_version != g.version) return 0;
	const uint32_t here = flow_cost_near(g, plain, nav.ucx, nav.ucy);
	if (here == kFlowInf) return 0;
	// The look is made only in a frame that has room for the other road it
	// may call for. (Without that, what it found was dropped, and every unit
	// of the order looked again in the same frame: 16 times over, 22 ms.)
	if (!flow_budget_room(c.owner)) return 0;
	auto decided = [&](int state) {
		plain.avoid_group = u->flow_group;
		plain.avoid_state = state;
		return state;
	};
	const size_t cells = (size_t)g.w * (size_t)g.h;
	if (w.opp.size() != cells) {
		w.opp.assign(cells, 0);
		w.opp_cells.clear();
	}
	++w.n_avoid_look;
	// Frames (in fours) to cover a stretch of road of this cost, a cell
	// being 8 pixels and costing 10.
	auto time4 = [](uint32_t cost, int speed_fp8) {
		if (speed_fp8 < 256) speed_fp8 = 256;
		const uint64_t t = (uint64_t)cost * 8 * 256 / 10 / (uint64_t)speed_fp8 / 4;
		return (uint32_t)(t < 16383 ? t : 16383);
	};
	// The other units' roads, where they run through passages: per cell the
	// way the first of them goes (1-9), and the first and the last time one
	// is due (14 bits each).
	int steps_left = kFlowAvoidSteps * 8;
	for (const unit_t* m : ptr(st.player_units[(size_t)u->owner])) {
		if (m == u || !m->sprite || !m->unit_type || !flow_unit(m) || !m->path || m->flow_park) continue;
		const FlowGrid* mg = nullptr;
		const FlowField* mf = flow_walked_field(m, &mg);
		if (!mf || mf == &plain) continue;
		// Going to the same place: the same way.
		if (std::abs(mf->gx - plain.gx) <= 4 && std::abs(mf->gy - plain.gy) <= 4) continue;
		int x = flow_cell_x(*mg, m->sprite->position.x), y = flow_cell_y(*mg, m->sprite->position.y);
		const uint32_t c0 = flow_cost(*mf, x, y);
		if (c0 == kFlowInf) continue;
		const int speed = (int)m->flingy_top_speed.raw_value;
		for (int i = 0; i < kFlowAvoidSteps && steps_left > 0; ++i, --steps_left) {
			int nx = 0, ny = 0;
			if (!flow_descend(*mg, *mf, x, y, &nx, &ny)) break;
			if (flow_clear_at(g, x, y) < kFlowAvoidNarrow) {
				const uint32_t t = time4(c0 - flow_cost(*mf, x, y), speed);
				const uint32_t dir = (uint32_t)((nx - x + 1) * 3 + (ny - y + 1) + 1);
				for (int by = std::max(y - kFlowAvoidBand, 0); by <= std::min(y + kFlowAvoidBand, g.h - 1); ++by) {
					for (int bx = std::max(x - kFlowAvoidBand, 0); bx <= std::min(x + kFlowAvoidBand, g.w - 1); ++bx) {
						const size_t bi = (size_t)by * (size_t)g.w + (size_t)bx;
						if (!g.stand[bi] || g.clear[bi] >= kFlowAvoidNarrow) continue;
						uint32_t& o = w.opp[bi];
						if (!o) {
							w.opp_cells.push_back((uint32_t)bi);
							o = dir | t << 4 | t << 18;
						} else {
							const uint32_t t0 = std::min((o >> 4) & 0x3fffu, t), t1 = std::max(o >> 18, t);
							o = (o & 15u) | t0 << 4 | t1 << 18;
						}
					}
				}
			}
			x = nx;
			y = ny;
		}
	}
	// This unit's own road over them.
	std::vector<uint32_t>& hit = w.opp_hit;
	hit.clear();
	if (!w.opp_cells.empty()) {
		int x = nav.ucx, y = nav.ucy;
		const int speed = (int)u->flingy_top_speed.raw_value;
		const uint32_t win = (uint32_t)kFlowAvoidWindow / 4;
		for (int i = 0; i < kFlowAvoidSteps; ++i) {
			int nx = 0, ny = 0;
			if (!flow_descend(g, plain, x, y, &nx, &ny)) break;
			const size_t ci = (size_t)y * (size_t)g.w + (size_t)x;
			const uint32_t o = w.opp[ci];
			if (o) {
				const int od = (int)(o & 15u) - 1;
				if ((od / 3 - 1) * (nx - x) + (od % 3 - 1) * (ny - y) < 0) {
					const uint32_t cc = flow_cost(plain, x, y);
					const uint32_t t = time4(here > cc ? here - cc : 0, speed);
					if (t + win >= ((o >> 4) & 0x3fffu) && t <= (o >> 18) + win) hit.push_back((uint32_t)ci);
				}
			}
			x = nx;
			y = ny;
		}
	}
	for (uint32_t i : w.opp_cells) w.opp[(size_t)i] = 0;
	w.opp_cells.clear();
	// (a step of it marks a band of cells: as dear as eight cells of a field)
	const size_t looked = (size_t)(kFlowAvoidSteps * 8 - steps_left) * 8;
	if ((int)hit.size() < kFlowAvoidMin) {
		flow_budget_charge(looked);
		return decided(1);
	}
	const int road = flow_avoid_road(u, c, nav, here, false);
	flow_budget_charge(looked);
	return road ? decided(road) : 0;
}

// The field of another road: for the goal, with the passage closed, wall to
// wall, around the cells of the meeting kept with it. On the grid as it is.
void flow_avoid_compute(flow_class_t& c, FlowField* v, int gx, int gy) {
	flow_world_t& w = flow_world();
	const FlowGrid& g = c.grid;
	const size_t cells = (size_t)g.w * (size_t)g.h;
	c.closed.assign(cells, 0);
	{
		// Out from the cells of the meeting over the ground of the passage,
		// as far as a passage is wide.
		std::vector<uint32_t>& q = w.opp_cells;  // (empty: used as the queue)
		for (uint32_t i : v->avoid_hit) {
			if (!c.closed[(size_t)i]) {
				c.closed[(size_t)i] = 1;
				q.push_back(i);
			}
		}
		size_t head = 0, level_end = q.size();
		for (int depth = 0; depth < kFlowAvoidNarrow && head < q.size(); ++depth) {
			for (; head < level_end; ++head) {
				const int cx = (int)(q[head] % (uint32_t)g.w), cy = (int)(q[head] / (uint32_t)g.w);
				for (int k = 0; k < 4; ++k) {
					const int px = cx + kFlowDx[k], py = cy + kFlowDy[k];
					if (px < 0 || py < 0 || px >= g.w || py >= g.h) continue;
					const size_t pi = (size_t)py * (size_t)g.w + (size_t)px;
					if (c.closed[pi] || !g.stand[pi] || g.clear[pi] >= kFlowAvoidNarrow) continue;
					c.closed[pi] = 1;
					q.push_back((uint32_t)pi);
				}
			}
			level_end = q.size();
		}
		q.clear();
	}
	{
		flow_timer_t timer(w.ms_full);
		flow_field_compute(g, gx, gy, 0, v, c.closed.data());
	}
	v->built_frame = (int)st.current_frame;
}

// The other road for the units of this unit's order: the field for the same
// goal with the passage closed, wall to wall, around the cells in
// flow_world().opp_hit. Returns 2 when there is one (it is in c.avoid then),
// 1 when there is none, 0 when there was no room to work it out this frame.
// One that is much longer than the road counts as none, unless `any_length`:
// then each unit weighs it for itself.
int flow_avoid_road(unit_t* u, flow_class_t& c, const flow_nav_t& nav, uint32_t here, bool any_length) {
	const FlowField& plain = *nav.field;
	flow_world_t& w = flow_world();
	const FlowGrid& g = c.grid;
	std::vector<uint32_t>& hit = w.opp_hit;
	if (!flow_budget_take(c.owner)) return 0;
	FlowField* v = nullptr;
	// (the one this order has already, if it has one)
	for (auto& p : c.avoid) {
		if (p->gx == plain.gx && p->gy == plain.gy && p->avoid_group == u->flow_group) v = p.get();
	}
	if (v) {
	} else if (c.avoid.size() < (size_t)kFlowAvoidCap) {
		c.avoid.emplace_back(std::make_unique<FlowField>());
		v = c.avoid.back().get();
	} else {
		for (auto& p : c.avoid) {
			if (!v || p->last_use < v->last_use) v = p.get();
		}
	}
	v->avoid_hit = hit;
	flow_avoid_compute(c, v, plain.gx, plain.gy);
	v->last_use = ++w.tick;
	v->rear_max = 0;
	v->rear_frame = -1000000;
	v->avoid_group = u->flow_group;
	v->avoid_state = 2;
	const uint32_t other = flow_cost_near(g, *v, nav.ucx, nav.ucy);
	if (other == kFlowInf || (!any_length && other > here + (uint32_t)kFlowAvoidExtra)) {
		// No other road, or one that is too long: the passage it is.
		v->gx = v->gy = -1;
		v->cost.clear();
		v->avoid_group = 0xffffffffu;
		v->last_use = 0;
		return 1;
	}
	++w.n_avoid;
	return 2;
}

// The other road has led the unit into a passage with another player's
// units coming down it in turn (flow_avoid_seen, looking down the other
// road): the road for the same goal that stays out of this passage as well.
// It takes the place of the other road when, from where the unit stands, it
// is not much longer than that; else the other road is kept as it is.
// Returns 2 (changed), 1 (kept), 0 (no room to work it out this frame).
int flow_avoid_road_again(flow_class_t& c, const flow_nav_t& nav, FlowField* v, uint32_t here) {
	flow_world_t& w = flow_world();
	const FlowGrid& g = c.grid;
	if (!flow_budget_take(c.owner)) return 0;
	FlowField& t = w.avoid_try;
	t.avoid_hit = v->avoid_hit;
	t.avoid_hit.insert(t.avoid_hit.end(), w.opp_hit.begin(), w.opp_hit.end());
	flow_avoid_compute(c, &t, v->gx, v->gy);
	const uint32_t other = flow_cost_near(g, t, nav.ucx, nav.ucy);
	if (other == kFlowInf || other > here + (uint32_t)kFlowAvoidExtra) return 1;
	v->cost.swap(t.cost);
	v->avoid_hit.swap(t.avoid_hit);
	v->grid_version = t.grid_version;
	v->max_cost = t.max_cost;
	v->x0 = t.x0;
	v->y0 = t.y0;
	v->w = t.w;
	v->h = t.h;
	v->built_frame = t.built_frame;
	return 2;
}

// Has the other road come back to the plain one at this cell. That the two are
// equally long from here does not say so: on its way back out of a passage a
// unit comes to where the goal is as far one way as the other, and the plain
// road still leads into the passage there. They are one when the plain road,
// followed for a stretch, is no longer on the other field either.
bool flow_one_road(const FlowGrid& g, const FlowField& plain, const FlowField& other, int x, int y) const {
	for (int i = 0; i < kFlowLookCells; ++i) {
		int nx = 0, ny = 0;
		if (!flow_descend(g, plain, x, y, &nx, &ny)) break;
		x = nx;
		y = ny;
	}
	const uint32_t on_plain = flow_cost_near(g, plain, x, y);
	const uint32_t on_other = flow_cost_near(g, other, x, y);
	return on_plain != kFlowInf && on_other != kFlowInf && on_other <= on_plain + 20;
}

// The same meeting with another player's units. Their roads are not this
// player's to read, so nothing can be settled when the order is given; all
// there is to go by is what the player sees: units of another player, on its
// screen now, walking up a passage this unit's road leads down. When there
// are several, the other road is worked out for the units of this unit's
// order (flow_avoid_road), and each of them takes it or not by how much
// longer it is from where it stands.
//
// Both players' units would see each other and both would turn away, to meet
// again on the other road. So the player with the lower number keeps its
// road, a thing both can tell: its units look for another road only once
// they have been stopped for a while (the other player had none to take).
//
// What is read of the other player's units: where they are and how they have
// been seen to move, while they are in sight (flow_sees, flow_seen_motion).
//
// `other`: the unit is on the other road already, and that is the road
// looked down (see flow_avoid_road_again). It has its own clock for the next
// look (the plain road's is pushed on by every unit still on that road).
void flow_avoid_seen(unit_t* u, flow_class_t& c, const flow_nav_t& nav, FlowField* other = nullptr) {
	const FlowField& plain = *nav.field;
	const FlowField& road = other ? *other : plain;
	const FlowGrid& g = c.grid;
	if (road.grid_version != g.version) {
		// The other road is of an older grid: first that road on this one.
		if (!other || !flow_budget_take(c.owner)) return;
		flow_avoid_compute(c, other, other->gx, other->gy);
		++flow_world().n_avoid_again;
	}
	const uint32_t here = flow_cost_near(g, road, nav.ucx, nav.ucy);
	if (here == kFlowInf) return;
	flow_world_t& w = flow_world();
	const int now = (int)st.current_frame;
	const size_t cells = (size_t)g.w * (size_t)g.h;
	if (w.opp.size() != cells) {
		w.opp.assign(cells, 0);
		w.opp_cells.clear();
	}
	// Where they walk through passages: per cell the way the first of them
	// goes (1-9), and which of them are near (a bit each).
	int n = 0;
	uint32_t first = 0;  // those of players that go before this unit's
	for (const unit_t* m : ptr(st.visible_units)) {
		if (n == 28) break;
		if (m->owner == u->owner || m->owner >= 8 || !m->sprite || !m->unit_type) continue;
		if (!u_ground_unit(m) || !flow_sees((int)u->owner, m) || !unit_can_collide_with(u, m)) continue;
		int vx = 0, vy = 0;
		if (flow_seen_motion((int)u->owner, m, &vx, &vy) < 2) continue;
		if ((int64_t)vx * vx + (int64_t)vy * vy < 256 * 256) continue;  // not walking
		const int x = flow_cell_x(g, m->sprite->position.x), y = flow_cell_y(g, m->sprite->position.y);
		if (x < 0 || y < 0 || x >= g.w || y >= g.h) continue;
		const int ax = std::abs(vx), ay = std::abs(vy), big = std::max(ax, ay);
		const int sx = ax * 2 < big ? 0 : (vx > 0 ? 1 : -1), sy = ay * 2 < big ? 0 : (vy > 0 ? 1 : -1);
		const uint32_t dir = (uint32_t)((sx + 1) * 3 + (sy + 1) + 1);
		bool marked = false;
		for (int by = std::max(y - kFlowAvoidBand, 0); by <= std::min(y + kFlowAvoidBand, g.h - 1); ++by) {
			for (int bx = std::max(x - kFlowAvoidBand, 0); bx <= std::min(x + kFlowAvoidBand, g.w - 1); ++bx) {
				const size_t bi = (size_t)by * (size_t)g.w + (size_t)bx;
				if (!g.stand[bi] || g.clear[bi] >= kFlowAvoidNarrow) continue;
				uint32_t& o = w.opp[bi];
				if (!o) {
					w.opp_cells.push_back((uint32_t)bi);
					o = dir;
				}
				o |= 1u << (n + 4);
				marked = true;
			}
		}
		if (!marked) continue;
		if (m->owner < u->owner) first |= 1u << n;
		++n;
	}
	// This unit's road over them.
	std::vector<uint32_t>& hit = w.opp_hit;
	hit.clear();
	uint32_t met = 0;
	if (n >= kFlowSeenUnits) {
		int x = nav.ucx, y = nav.ucy;
		for (int i = 0; i < kFlowSeenAhead; ++i) {
			int nx = 0, ny = 0;
			if (!flow_descend(g, road, x, y, &nx, &ny)) break;
			const size_t ci = (size_t)y * (size_t)g.w + (size_t)x;
			const uint32_t o = w.opp[ci];
			if (o) {
				const int od = (int)(o & 15u) - 1;
				if ((od / 3 - 1) * (nx - x) + (od % 3 - 1) * (ny - y) < 0) {
					hit.push_back((uint32_t)ci);
					met |= o >> 4;
				}
			}
			x = nx;
			y = ny;
		}
	}
	for (uint32_t i : w.opp_cells) w.opp[(size_t)i] = 0;
	w.opp_cells.clear();
	auto count = [](uint32_t bits) {
		int k = 0;
		for (; bits; bits &= bits - 1) ++k;
		return k;
	};
	if ((int)hit.size() < kFlowAvoidMin) return;
	if (count(met & first) < kFlowSeenUnits && (count(met) < kFlowSeenUnits || u->flow_stall < kFlowSeenStall)) return;
	++w.n_seen_look;
	if (other) {
		const int again = flow_avoid_road_again(c, nav, other, here);
		if (again == 0) return;  // no room this frame: at the next look
		other->seen_next = now + kFlowSeenAgain;
		if (again == 2) ++w.n_seen_again;
		return;
	}
	const int road_found = flow_avoid_road(u, c, nav, here, true);
	if (road_found == 0) return;  // no room this frame: at the next look
	plain.seen_next = now + kFlowSeenAgain;
	if (road_found != 2) return;
	if (plain.avoid_group != u->flow_group) {
		plain.avoid_group = u->flow_group;
		plain.avoid_state = 1;
	}
	plain.seen_built = now;
	++w.n_seen;
}

// Is the unit on its last stretch: can it walk to its goal inside the local
// planning window (terrain and buildings only), and is that walk about as
// short as the straight line. A goal that is close as the crow flies but
// behind a wall is not close: a unit planned to its stopping place gives way
// to every unit still on the road, and one that was put on that plan a wall
// away from its goal was sent back by the units behind it, over and over,
// on the very road they all had to take around the wall. Until the walk is
// direct the unit stays on the field, where the one with less road left
// goes first.
bool flow_goal_in_reach(flow_class_t& c, const flow_nav_t& nav) {
	FlowDetour& d = flow_world().detour;
	const FlowGrid& g = c.grid;
	flow_detour_begin(&d, nav.ucx, nav.ucy);
	if (flow_detour_index(d, nav.gx, nav.gy) < 0) return false;
	const int gx = nav.gx, gy = nav.gy;
	++flow_world().n_reach;
	if (!flow_detour_search(
	        &d, g, nav.ucx, nav.ucy, 2500, [&](int cx, int cy) { return flow_octile(cx - gx, cy - gy); },
	        [&](int cx, int cy, uint32_t) { return cx == gx && cy == gy; }, [](int, int, uint32_t) { return false; }))
		return false;
	uint32_t walk = 0;
	for (size_t i = 1; i < d.path.size(); ++i) {
		const int a = d.path[i - 1], b = d.path[i];
		const bool diagonal = a % FlowDetour::kSide != b % FlowDetour::kSide && a / FlowDetour::kSide != b / FlowDetour::kSide;
		walk += (uint32_t)(diagonal ? kFlowDiagonal : kFlowStraight);
	}
	const uint32_t line = flow_octile(nav.ucx - gx, nav.ucy - gy);
	return walk * kFlowDirectDen <= line * kFlowDirectNum + (uint32_t)kFlowDirectSlack * kFlowDirectDen;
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
	if (u->owner >= 8) return false;  // neutral units belong to no player
	if (follow_mode_of(u) != (int)FollowFlow) return false;
	if (!u_ground_unit(u) || ut_worker(u) || ut_building(u)) return false;
	if (u->move_target.unit) return false;
	return true;
}

// Called once a frame, right after the engine has brought every unit's
// visibility and detection up to date: note for each player how long it has
// had each unit on its screen, and what buildings it knows of.
void flow_sight_update() {
	if (st.follow_force_mode == -1) {
		for (const unit_t* u : ptr(st.visible_units)) {
			follow_mode_of(u);  // reads the setting
			break;
		}
	}
	if (st.follow_force_mode == (int)FollowOriginal) return;
	for (unit_t* u : ptr(st.visible_units)) {
		const int vis = u->sprite->visibility_flags;
		for (int p = 0; p < 8; ++p) {
			if (!(vis & (1 << p)) || unit_is_undetected(u, p)) {
				u->flow_seen[(size_t)p] = 0;
				u->flow_room_at[(size_t)p] = 0;
			} else if (u->flow_seen[(size_t)p] < 255) ++u->flow_seen[(size_t)p];
		}
	}
	for (int p = 0; p < 8; ++p) {
		const int c = st.players[(size_t)p].controller;
		if (c == player_t::controller_occupied || c == player_t::controller_computer_game) flow_known_update(p);
		if (!st.flow_stood[(size_t)p].empty()) flow_stood_update(p);
	}
}

// The engine wants a path object while a unit is walking. Flow needs no
// point list, so it gets a one-point path that is rewritten every frame.
// What a unit has worked out on its way belongs to the place it was sent to:
// its stopping place, the roads it chose, its place in the order of who goes
// first. Sent somewhere else, it starts afresh.
void flow_new_goal(unit_t* u, xy to) {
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
	u->flow_full_next = 0;
	u->flow_hold = 0;
	u->flow_around = 0;
	u->flow_around_next = 0;
	u->flow_avoid = 0;
	u->flow_avoid_built = -1;
	u->flow_fx = u->flow_fy = -1;
	u->flow_group = (uint32_t)st.current_frame;
	u->flow_cost = kFlowInf;
	u->flow_rank = 0xffffffffu;
	u->flow_best = kFlowInf;
	u->flow_stall = 0;
	u->flow_phase = -1;
	u->flow_stray = 0;
	u->flow_swaps = 0;
	u->flow_shut = 0;
}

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
		if (u->flow_goal_x != to.x || u->flow_goal_y != to.y) flow_new_goal(u, to);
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

bool flow_arrive(unit_t* u, int why = 0) {
	if (flow_debug().out && flow_debug().all) {
		std::fprintf(flow_debug().out, "ARRIVE u=%d f=%d pos=%d,%d why=%d park=%d hold=%d idle=%d stall=%d slot=%d,%d\n", (int)u->index, (int)st.current_frame,
		             u->sprite->position.x, u->sprite->position.y, why, (int)u->flow_park, (int)u->flow_hold, (int)u->flow_idle, (int)u->flow_stall, u->flow_slot_x, u->flow_slot_y);
	}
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
	u->flow_avoid = 0;
	u->flow_avoid_built = -1;
	u->flow_fx = u->flow_fy = -1;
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

//
// Of another player's unit only what `u`'s player has seen counts: one seen
// standing on the same pixel for a while is a wall, one seen moving is
// predicted. Whether it has an order is not looked at.
int flow_neighbor_kind(const unit_t* u, const unit_t* n) const {
	if (n->owner != u->owner) {
		if (flow_seen_idle((int)u->owner, n) >= kFlowJamFrames) return flow_nb_parked;
		int vx, vy;
		if (flow_seen_motion((int)u->owner, n, &vx, &vy) < 2) return flow_nb_jammed;
		return std::abs(vx) + std::abs(vy) < 64 ? flow_nb_jammed : flow_nb_moving;
	}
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
// A unit that walks the asker's way, and no slower, is not in its way: it is
// ahead of it on the same road. Following it costs the asker nothing, while
// stepping aside costs that unit its place, and in a tight group the units
// next to it theirs, since each asks the next in turn. Where a unit is going
// is told by its speed over its last steps, or, while it is setting off or
// held up for a moment, by the point it is heading for. A unit that has made
// no progress for kFlowJamFrames is in the way whatever it means to do.
// And so is a unit of another stream that is on its way to its stopping
// place, for one that passes through: it does not stay ahead, it stops on
// the asker's road, and those that follow it stop behind it. (Left out, a
// squad walking through the place where another was stopping stood among
// the stopped units for over 200 frames.)
bool flow_goes_my_way(const unit_t* n, const unit_t* asker, float hx, float hy) const {
	if (n->flow_hold || n->flow_stall >= kFlowJamFrames) return false;
	if (n->flingy_top_speed < asker->flingy_top_speed) return false;
	if (n->flow_park && !asker->flow_park && !(n->flow_group == asker->flow_group && n->flow_rank == asker->flow_rank)) return false;
	float vx = (float)n->flow_vx, vy = (float)n->flow_vy;
	float vl = std::sqrt(vx * vx + vy * vy);
	if (vl < 256.0f) {
		vx = (float)(n->next_movement_waypoint.x - n->sprite->position.x);
		vy = (float)(n->next_movement_waypoint.y - n->sprite->position.y);
		vl = std::sqrt(vx * vx + vy * vy);
		if (vl < 1.0f) return false;
	}
	return vx * hx + vy * hy >= 0.7071f * vl;
}

void flow_push(unit_t* n, const unit_t* asker, xy from, float hx, float hy, float len, const flow_key_t& key, const flow_stream_t& stream) {
	if (n->owner != asker->owner) return;  // nobody moves another player's unit
	if (!flow_unit(n) || !n->path) return;
	if (flow_goes_my_way(n, asker, hx, hy)) return;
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
		if (n->owner != u->owner) {
			// Another player's: there only if seen, and staying only if
			// not seen moving. (Buildings the player has seen are in the grid.)
			if (flow_is_static_blocker(n) || !flow_knows(u, n)) continue;
			if (flow_neighbor_kind(u, n) == flow_nb_moving) continue;
		} else if (flow_en_route(n)) continue;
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
		if (n->owner != u->owner) continue;  // where another player's unit means to stop is its own business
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
		if (flow_is_static_blocker(n) || !flow_knows(u, n)) continue;
		if (flow_neighbor_kind(u, n) != flow_nb_parked) continue;
		const rect& bb = n->unit_finder_bounding_box;
		if (flow_walk_hits(a.x, a.y, b.x, b.y, FlowRect{bb.from.x - c.dims[2], bb.from.y - c.dims[3], bb.to.x + c.dims[0], bb.to.y + c.dims[1]})) return true;
	}
	return false;
}

// Fill the detour window around the unit with the units it has to plan
// around: parked ones, and (unless parked_only) ones stuck in a jam. With
// `into`, that window is filled instead, and the units that were given
// their order together with this one are left out of it.
void flow_detour_fill(const unit_t* u, flow_class_t& c, const flow_nav_t& nav, bool parked_only, FlowDetour* into = nullptr) {
	FlowDetour& d = into ? *into : flow_world().detour;
	const FlowGrid& g = c.grid;
	flow_detour_begin(&d, nav.ucx, nav.ucy);
	const xy from{flow_anchor_x(g, d.x0) - 48, flow_anchor_y(g, d.y0) - 48};
	const xy to{flow_anchor_x(g, d.x0 + FlowDetour::kSide - 1) + 48, flow_anchor_y(g, d.y0 + FlowDetour::kSide - 1) + 48};
	for (const unit_t* n : find_units_noexpand({from, to})) {
		if (n == u) continue;
		if (!u_ground_unit(n) || !unit_can_collide_with(u, n)) continue;
		if (flow_is_static_blocker(n) || !flow_knows(u, n)) continue;
		const int kind = flow_neighbor_kind(u, n);
		if (kind == flow_nb_moving) continue;
		if (parked_only && kind != flow_nb_parked) continue;
		if (into && n->owner == u->owner && n->flow_group == u->flow_group) continue;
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
			if (n == u || n->owner != u->owner || !flow_unit(n) || !n->path) continue;
			if (n->flow_group != stream.group || n->flow_rank != stream.rank) continue;
			if (!u_ground_unit(n) || !unit_can_collide_with(u, n)) continue;
			const rect& bb = n->unit_finder_bounding_box;
			flow_detour_block(&d, g, c.dims.data(), FlowRect{bb.from.x, bb.from.y, bb.to.x, bb.to.y});
		}
	}
	const FlowRect asker{(int)sweep.x - (int)sweep.box.l, (int)sweep.y - (int)sweep.box.u, (int)sweep.x + (int)sweep.box.r, (int)sweep.y + (int)sweep.box.d};
	flow_detour_block(&d, g, c.dims.data(), asker);
	++w.n_yield;
	++w.local_used;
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
xy flow_parking_dest(unit_t* u, flow_class_t& c, const flow_nav_t& nav, bool* shut) {
	const int now = (int)st.current_frame;
	const FlowGrid& g = c.grid;
	if (u->flow_slot_x >= 0) {
		const xy s{u->flow_slot_x, u->flow_slot_y};
		if (flow_pixel_ok(g, s.x, s.y) && flow_spot_free(u, s)) return s;
		u->flow_slot_x = u->flow_slot_y = -1;
		u->flow_way_x = u->flow_way_y = -1;
	}
	if (now < u->flow_way_next || !flow_local_take()) return nav.goal;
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
		// On that walk from the goal: the nearest room free of standing
		// units that the unit cannot get to (more than a pocket among them),
		// and the nearest free spot it can.
		bool labelled = false;
		auto room = [&](int cx, int cy) {
			if (!flow_detour_cell_ok(d, g, cx, cy)) return false;
			if (!labelled) {
				labelled = true;
				flow_detour_label(d, g, &w.labels_a);
				w.label_n.assign((size_t)all + 1, 0);
				for (const uint16_t l : w.labels_a) ++w.label_n[(size_t)l];
			}
			const uint16_t l = w.labels_a[(size_t)flow_detour_index(d, cx, cy)];
			return l && w.label_n[(size_t)l] >= kFlowRoomCells;
		};
		uint32_t free_at = kFlowInf;
		uint32_t mine_at = kFlowInf;
		int free_x = 0, free_y = 0;
		// A stopped unit must not plug a passage or close the last gap in a
		// row of them (the claimed spots count as taken there), so such a
		// spot is taken only when there is no other.
		//
		// The walk to a spot is planned in a window around the unit, and may
		// lead away from the spot first, around the units that stand in
		// between: a spot a long walk off can be out of the window after the
		// first steps. The plan is lost then (flow_stray counts it), the
		// unit turns back for the goal, and would find the same spot again:
		// one dragoon of 96 walked to and fro at the edge of its stopped
		// squad for the rest of the game, after a spot on the far side of
		// it. So a unit this has happened to looks for a spot no more than
		// half a window's walk away first: that one stays in the window all
		// the way.
		FlowDetour& back = w.detour2;
		for (int pass = u->flow_stray ? 0 : 2; pass < 4 && !have; ++pass) {
			const bool any_walk = pass >= 2;
			const bool may_plug = (pass & 1) != 0;
			flow_detour_begin(&back, nav.ucx, nav.ucy);
			have = flow_detour_search(
			    &back, g, gx, gy, all, [](int, int) { return (uint32_t)0; },
			    [&](int cx, int cy, uint32_t) {
				    if (!flow_detour_reached(d, cx, cy)) {
					    if (free_at == kFlowInf && room(cx, cy)) {
						    free_at = back.gcost[(size_t)flow_detour_index(back, cx, cy)];
						    free_x = cx;
						    free_y = cy;
					    }
					    return false;
				    }
				    if (!spot_ok(spot_of(cx, cy))) return false;
				    if (mine_at == kFlowInf) mine_at = back.gcost[(size_t)flow_detour_index(back, cx, cy)];
				    if (!any_walk && d.gcost[(size_t)flow_detour_index(d, cx, cy)] > (uint32_t)kFlowParkWalk) return false;
				    return may_plug || !flow_detour_plugs(d, g, c.dims.data(), cx, cy, claims.data(), n_claims);
			    },
			    never);
		}
		if (have) flow_detour_path_cell(back, back.path.size() - 1, &ex, &ey);
		// The goal itself stands in room that the unit is kept out of, and
		// the spot it can get to is a good deal farther from the goal: the
		// place is not full. The standing units in between close the road
		// to it, unless they are the unit's own squad, stopped where it was
		// sent: that is the crowd at the goal, however it stands.
		if (free_at <= (uint32_t)kFlowRoomNear && (mine_at == kFlowInf || mine_at > free_at + (uint32_t)kFlowFullSlack)) {
			flow_detour_fill(u, c, nav, true, &back);
			flow_detour_label(back, g, &w.labels_b);
			const int si = flow_detour_index(back, sx, sy);
			const int fi = flow_detour_index(back, free_x, free_y);
			const uint16_t ls = si >= 0 ? w.labels_b[(size_t)si] : 0;
			const uint16_t lf = fi >= 0 ? w.labels_b[(size_t)fi] : 0;
			if (!ls || ls != lf) {
				if (flow_debug().out && (flow_debug().all || flow_debug().unit == (const void*)u) && now >= flow_debug().frame_from && now <= flow_debug().frame_to) {
					std::fprintf(flow_debug().out, "SHUT u=%d f=%d pos=%d,%d goal=%d,%d free_at=%u mine_at=%u\n", (int)u->index, now, pos.x, pos.y, nav.goal.x, nav.goal.y, free_at, mine_at);
				}
				u->flow_way_next = now + 12 + (int)(u->index & 7);
				*shut = true;
				return nav.goal;
			}
		}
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

// Can this unit stop on this spot, with the two units that would exchange
// theirs out of the count: room for its size, nobody standing there, and no
// third unit on its way there.
bool flow_swap_fits(const unit_t* u, xy spot, const unit_t* other) const {
	const auto& ud = u->unit_type->dimensions;
	const std::array<int, 4> dims = {ud.from.x, ud.from.y, ud.to.x, ud.to.y};
	const flow_class_t* c = nullptr;
	for (const auto& p : flow_world().classes) {
		if (p->owner == (int)u->owner && p->dims == dims) c = p.get();
	}
	if (!c || c->grid.version == 0 || !flow_pixel_ok(c->grid, spot.x, spot.y)) return false;
	if (!flow_spot_free(u, spot)) return false;
	for (const unit_t* n : find_units_noexpand({spot - xy(480, 480), spot + xy(480, 480)})) {
		if (n == u || n == other || n->owner != u->owner || n->flow_slot_x < 0) continue;
		if (!u_ground_unit(n) || !unit_can_collide_with(u, n) || !flow_en_route(n)) continue;
		const auto& nd = n->unit_type->dimensions;
		if (n->flow_slot_x - nd.from.x <= spot.x + ud.to.x && n->flow_slot_x + nd.to.x >= spot.x - ud.from.x &&
		    n->flow_slot_y - nd.from.y <= spot.y + ud.to.y && n->flow_slot_y + nd.to.y >= spot.y - ud.from.y) return false;
	}
	return true;
}

// Stopping places are claimed one unit at a time, in the order the units
// come near. Two units that would each be better off with the other's place
// exchange them: units that cross on the last stretch stand in each other's
// way, and it makes no difference which of the two stops where. Units of
// different sizes can as long as each fits where the other was going. (Only
// units of one kind did at first: a zealot and a marine, each standing in
// front of the other's place, then stood there for half a minute.)
//
// Every exchange shortens the two walks together, but that alone does not end
// them: a unit that finds no way to the place it was given looks for another,
// and can then be offered the same exchange again. (Two units did so every 80
// frames for the rest of the game, and each exchange set the clock back that
// would have stopped them where they stood.) So a unit makes only so many for
// one order.
void flow_swap_slot(unit_t* u) {
	if (u->flow_swaps >= kFlowSwapMax) return;
	const xy pos = u->sprite->position;
	const xy mine{u->flow_slot_x, u->flow_slot_y};
	const int own = xy_length(mine - pos);
	unit_t* best = nullptr;
	int best_gain = kFlowSwapGain;
	for (unit_t* n : find_units_noexpand({pos - xy(160, 160), pos + xy(160, 160)})) {
		if (n == u || n->owner != u->owner) continue;
		if (!flow_unit(n) || !n->path || !n->flow_park || n->flow_hold || n->flow_slot_x < 0 || n->flow_swaps >= kFlowSwapMax) continue;
		const xy np = n->sprite->position;
		const xy theirs{n->flow_slot_x, n->flow_slot_y};
		if (np == theirs) continue;
		// A stopping place stands in for the point the unit was sent to. Two
		// units sent to the same place can trade theirs; two sent to different
		// places (each back to where it stood, on patrol) cannot: either
		// would end up where it was not sent.
		const xy goal = u->move_target.pos, their_goal = n->move_target.pos;
		if (xy_length(theirs - goal) > xy_length(mine - goal) + kFlowSwapFar) continue;
		if (xy_length(mine - their_goal) > xy_length(theirs - their_goal) + kFlowSwapFar) continue;
		const int gain = own + xy_length(theirs - np) - xy_length(theirs - pos) - xy_length(mine - np);
		if (gain <= best_gain) continue;
		if (n->unit_type != u->unit_type) {
			const auto& ud = u->unit_type->dimensions;
			const auto& nd = n->unit_type->dimensions;
			if (theirs.x - ud.from.x <= mine.x + nd.to.x && theirs.x + ud.to.x >= mine.x - nd.from.x &&
			    theirs.y - ud.from.y <= mine.y + nd.to.y && theirs.y + ud.to.y >= mine.y - nd.from.y) continue;
			if (!flow_swap_fits(u, theirs, n) || !flow_swap_fits(n, mine, u)) continue;
		}
		best_gain = gain;
		best = n;
	}
	if (!best) return;
	std::swap(u->flow_slot_x, best->flow_slot_x);
	std::swap(u->flow_slot_y, best->flow_slot_y);
	for (unit_t* m : {u, best}) {
		m->flow_way_x = m->flow_way_y = -1;
		m->flow_way_next = 0;
		m->flow_best = kFlowInf;
		++m->flow_swaps;
	}
	++flow_world().n_swap;
}

// The unit stands on its stopping place. May it stop for good? Once stopped
// it is a wall to the others, so not while that would cut a unit that is
// still walking off from where it is going. Until then it stays on its feet,
// last in right of way, and steps aside when asked.
bool flow_may_park(unit_t* u, flow_class_t& c, const flow_nav_t& nav) {
	const int now = (int)st.current_frame;
	if (u->flow_hold && now < u->flow_term_next) return false;
	if (!flow_local_take()) {
		u->flow_hold = 1;
		u->flow_term_next = now + 1;
		return false;
	}
	flow_world_t& w = flow_world();
	++w.n_may_park;
	FlowDetour& d = w.detour;
	const FlowGrid& g = c.grid;
	flow_detour_fill(u, c, nav, true);
	// Units still walking inside the window. One that is going on past the
	// window has to be able to leave it: by the cell on the window's edge
	// that is nearest to its goal, of those it can reach as things stand.
	struct walker_t {
		xy pos, target;
		int from, to;
		bool through;
		const FlowField* field;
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
			if (m->owner != u->owner) continue;  // where another player's unit is going is not known
			if (!flow_unit(m) || !m->path || !unit_can_collide_with(u, m)) continue;
			if (m->flow_hold) continue;  // waiting to stop itself: two such units must not wait for each other
			xy target{m->flow_slot_x, m->flow_slot_y};
			if (target.x < 0) target = xy{m->flow_goal_x, m->flow_goal_y};
			if (target.x < 0) continue;
			walker_t wk;
			wk.pos = m->sprite->position;
			wk.target = target;
			wk.from = cell_at(wk.pos);
			if (wk.from < 0) continue;
			const int tcx = flow_cell_x(g, target.x), tcy = flow_cell_y(g, target.y);
			wk.through = flow_detour_index(d, tcx, tcy) < 0;
			wk.to = wk.through ? -1 : cell_at(wk.target);
			if (!wk.through && wk.to < 0) continue;
			wk.field = nullptr;
			if (wk.through && m->unit_type->dimensions.from.x == c.dims[0] && m->unit_type->dimensions.from.y == c.dims[1] &&
			    m->unit_type->dimensions.to.x == c.dims[2] && m->unit_type->dimensions.to.y == c.dims[3]) {
				// The field it walks down, when this size of unit has it.
				int best = 49;
				for (const auto& f : c.full) {
					const int far = std::max(std::abs(f->gx - tcx), std::abs(f->gy - tcy));
					if (far < best) {
						best = far;
						wk.field = f.get();
					}
				}
			}
			walkers[(size_t)n_walkers++] = wk;
		}
	}
	bool cut = false;
	if (n_walkers > 0) {
		flow_detour_label(d, g, &w.labels_a);
		for (int k = 0; k < n_walkers; ++k) {
			walker_t& wk = walkers[(size_t)k];
			if (!wk.through) continue;
			const uint16_t a0 = w.labels_a[(size_t)wk.from];
			if (!a0) continue;
			const int side = FlowDetour::kSide;
			uint64_t best = ~(uint64_t)0;
			for (int e = 0; e < side * 4; ++e) {
				const int along = e % side;
				const int idx = e < side ? along : e < side * 2 ? (side - 1) * side + along : e < side * 3 ? along * side : along * side + side - 1;
				if (w.labels_a[(size_t)idx] != a0) continue;
				const int cx = d.x0 + idx % side, cy = d.y0 + idx / side;
				uint64_t v = 0;
				if (wk.field) {
					const uint32_t cost = flow_cost(*wk.field, cx, cy);
					if (cost == kFlowInf) continue;
					v = cost;
				} else {
					const int64_t ex = flow_anchor_x(g, cx) - wk.target.x, ey = flow_anchor_y(g, cy) - wk.target.y;
					v = (uint64_t)(ex * ex + ey * ey);
				}
				if (v < best) {
					best = v;
					wk.to = idx;
				}
			}
		}
		const rect& bb = u->unit_finder_bounding_box;
		flow_detour_block(&d, g, c.dims.data(), FlowRect{bb.from.x, bb.from.y, bb.to.x, bb.to.y});
		flow_detour_label(d, g, &w.labels_b);
		for (int k = 0; k < n_walkers && !cut; ++k) {
			const walker_t& wk = walkers[(size_t)k];
			if (wk.to < 0) continue;  // (no way out of the window as it is)
			const uint16_t a0 = w.labels_a[(size_t)wk.from], a1 = w.labels_a[(size_t)wk.to];
			if (!a0 || a0 != a1) continue;  // no way there as it is
			// With this unit a wall, the walker plans from and to other cells.
			const int from = cell_at(wk.pos), to = wk.through ? wk.to : cell_at(wk.target);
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
		// (cost 10 = a cell of 8 pixels)
		const uint64_t walk = d.gcost[(size_t)flow_detour_index(d, ex, ey)];
		const uint64_t speed = (uint64_t)std::max((int)u->flingy_top_speed.raw_value, 256);
		u->flow_det_until = (int)st.current_frame + (int)(walk * 8 * 256 / 10 / speed) * 2 + kFlowDetourSlack;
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

// How much room the terrain leaves around a place, in 8-pixel tiles: the
// narrowest of the four lines through it that run from wall to wall, each
// way looked at for kFlowTerrainReach tiles (no walls on both sides of any
// of them: twice that). Read off the map alone, so every player gets the
// same number for the same place.
int flow_terrain_room(xy p) const {
	const flow_world_t& w = flow_world();
	const int gw = (int)game_st.map_tile_width * 4, gh = (int)game_st.map_tile_height * 4;
	int best = kFlowTerrainReach * 2;
	if (w.walk.size() != (size_t)gw * (size_t)gh) return best;
	const int tx = p.x / 8, ty = p.y / 8;
	static const int ax[4] = {1, 0, 1, 1}, ay[4] = {0, 1, 1, -1};
	for (int k = 0; k < 4; ++k) {
		int open = 1;
		bool walls = true;
		for (int side = -1; side <= 1 && walls; side += 2) {
			int i = 1;
			for (; i <= kFlowTerrainReach; ++i) {
				const int x = tx + ax[k] * i * side, y = ty + ay[k] * i * side;
				if (x < 0 || y < 0 || x >= gw || y >= gh || !w.walk[(size_t)y * (size_t)gw + (size_t)x]) break;
			}
			if (i > kFlowTerrainReach) walls = false;
			open += i - 1;
		}
		if (walls && open < best) best = open;
	}
	return best;
}

// A unit of another player that stands in this unit's way, facing it, and
// has stood for long: does it stand there for good, or is it kept from
// walking on? Read off the screen, by the units of one player together. It
// is kept from walking on while a unit of another player than its own is one
// step ahead of it. It stands for good when none has been seen there since
// it stopped, or when it then had room in front of it for kFlowGiveWayRoom
// frames and did not move (and from then on, whatever comes to stand in
// front of it). And it does when it has been kept for about a minute: what
// is ahead of it may be units that have all stopped where they were sent,
// this one's own crowd. (A dragoon at the edge of 192 kept out of the way
// of one that had long arrived, for the rest of the game.) What a player has noted of a unit lasts while the unit
// stands and stays on its screen.
bool flow_stands_for_good(const unit_t* u, unit_t* a) {
	const int now = (int)st.current_frame;
	int& at = a->flow_room_at[(size_t)u->owner];
	if (at > 0 && now - at >= kFlowGiveWayRoom) return true;
	const xy_fp8 ah = direction_xy(a->heading);
	const xy step{(int)std::lround((double)ah.x.raw_value * kFlowGiveWayStep / 256.0), (int)std::lround((double)ah.y.raw_value * kFlowGiveWayStep / 256.0)};
	const rect box{a->unit_finder_bounding_box.from + step, a->unit_finder_bounding_box.to + step};
	bool kept = false;
	for (const unit_t* n : find_units_noexpand({box.from - xy(80, 80), box.to + xy(80, 80)})) {
		if (n == a || n->owner == a->owner) continue;
		if (!u_ground_unit(n) || !unit_can_collide_with(a, n) || flow_is_static_blocker(n)) continue;
		if (n->owner != u->owner && !flow_knows(u, n)) continue;
		const rect& nb = n->unit_finder_bounding_box;
		if (nb.from.x > box.to.x || nb.to.x < box.from.x || nb.from.y > box.to.y || nb.to.y < box.from.y) continue;
		kept = true;
		break;
	}
	if (kept) {
		if (at >= 0) at = -std::max(now, 1);  // since when
		return now + at >= kFlowStandLong;
	}
	if (at == 0) return true;
	if (at < 0) at = std::max(now, 1);
	return now - at >= kFlowGiveWayRoom;
}

// One frame of flow movement. Returns like the other movement_UM_ functions:
// false when the unit is done for this frame.
// A unit that stands shows its idle animation, and that animation turns the
// unit now and then (the turn opcodes of its script, run after every unit
// has moved). The original hardly ever turns a unit by its movement code and
// by its animation in one frame: a unit it turns in place has as a rule
// started or stopped walking less than 25 frames ago, and the idle scripts
// wait 63 frames or more before their first turn (the bench counted one such
// unit-frame in 57 million: a unit that had stood a while, turning toward a
// new path). This mode can keep a unit standing and turning for much longer,
// so the two met more often, and the unit turned further in that frame than
// its turn rate allows. So the turn this mode makes is noted, and taken back
// in a frame where the animation turns the unit too; it turns on in the next.
// The move target is not the one this mode has been walking the unit to: the
// engine's order code has moved it since the unit's last step. When it has
// been put where the unit stands (a unit on attack-move that stops to shoot,
// a stop order), the unit is to stand there, now, and the engine's own code
// stops it. This mode would look for a stopping place first, and walk the
// unit a step toward one next to it: the engine then never took the unit's
// walking flag off, started its attack animation over it, and found the
// flag still on when the unit was sent on after the fight, so the walking
// animation was not started again. A unit moved by its animation (dragoon)
// then stood for the rest of the game at speed 0.
bool flow_target_moved(const unit_t* u) const {
	return u->flow_goal_x != u->move_target.pos.x || u->flow_goal_y != u->move_target.pos.y;
}

bool flow_follow_turn(unit_t* u, execute_movement_struct& ems) {
	const direction_t before = u->heading;
	const bool r = flow_follow(u, ems);
	u->flow_turn_frame = (int)st.current_frame;
	u->flow_turn_by = u->heading - before;
	return r;
}

void flow_after_anim(unit_t* u, direction_t heading_before_anim) {
	if (u->flow_turn_frame != (int)st.current_frame) return;
	if (u->flow_turn_by == direction_t{}) return;
	if (u->heading == heading_before_anim) return;
	set_unit_heading(u, u->heading - u->flow_turn_by);
	u->flow_turn_by = direction_t{};
}

bool flow_follow(unit_t* u, execute_movement_struct& ems) {
	const int now = (int)st.current_frame;
	const xy pos = u->sprite->position;
	const xy target = u->move_target.pos;
	// The move target can change under a unit that keeps its path: one on
	// attack-move stops where it stands to shoot, and walks on afterwards.
	if (u->flow_goal_x != target.x || u->flow_goal_y != target.y) flow_new_goal(u, target);
	flow_lap_t lap(flow_world().prof);
	// Stand for this frame: the grid or the field is still being built.
	auto stand = [&]() {
		const flow_snap_t snap = flow_snap(u);
		update_unit_movement_values(u, ems);
		flow_wait(u, snap);
		return false;
	};
	bool pending = false;
	flow_class_t* c = flow_class_for((int)u->owner, u->unit_type, &pending);
	if (pending) return stand();
	flow_nav_t nav;
	if (!c || !flow_nav(*c, pos, target, nav)) return flow_arrive(u, 1);
	const FlowGrid& g = c->grid;
	const bool dbg = flow_debug().out && (flow_debug().all || flow_debug().unit == (const void*)u) &&
	                 now >= flow_debug().frame_from && now <= flow_debug().frame_to;

	// The walk to the stopping place can lead away from it first, around a
	// wall. Once the goal is outside the planning window the plan cannot see
	// where it is going: back onto the field, which knows the whole way.
	// Not while the unit has a stopping place of its own to walk to: a
	// place so full that the nearest free spot lies that far from the goal
	// is where it stops, and turning back for the goal from there would
	// only bring it the same spot again.
	if (u->flow_park && u->flow_slot_x < 0 &&
	    (std::abs(nav.gx - nav.ucx) > (int)FlowDetour::kHalf || std::abs(nav.gy - nav.ucy) > (int)FlowDetour::kHalf)) {
		u->flow_park = 0;
		u->flow_hold = 0;
		u->flow_slot_x = u->flow_slot_y = -1;
		u->flow_way_x = u->flow_way_y = -1;
		u->flow_det_x = u->flow_det_y = -1;
		u->flow_term_next = now + 16;
		// (nor is a crowd at the goal to be told from here)
		u->flow_full_next = now + kFlowShutFrames + (int)(u->index & 15);
	}
	// Close to the goal, and a walk to it exists inside the planning window:
	// from here on the unit is planned straight to its stopping place, and
	// needs no field.
	if (!u->flow_park && nav.near && now >= u->flow_term_next && flow_local_take()) {
		if (flow_goal_in_reach(*c, nav)) u->flow_park = 1;
		else u->flow_term_next = now + 16;
	}
	lap.lap(0);
	const bool terminal = u->flow_park != 0;
	uint32_t field_cost = kFlowInf;
	bool around_used = false;
	FlowField* other_road = nullptr;
	if (!terminal) {
		const int route = flow_nav_field(*c, nav, u->flow_solo != 0);
		if (route == flow_route_wait) return stand();
		if (route == flow_route_none) return flow_arrive(u, 2);
		u->flow_fx = nav.field->gx;
		u->flow_fy = nav.field->gy;
		// A passage on this road that units of the player's own are coming
		// down the other way, and another road that is not much longer.
		if (u->flow_avoid == 0 && !u->flow_solo && now >= (int)u->flow_group + kFlowAvoidDelay) u->flow_avoid = flow_avoid_decide(u, *c, nav);
		else if (u->flow_avoid == 1 && !u->flow_solo) {
			// ... or that units of another player are seen coming down.
			const FlowField& pf = *nav.field;
			if (((now + (int)u->index) % kFlowSeenEvery) == 0 && now >= pf.seen_next) flow_avoid_seen(u, *c, nav);
			if (pf.avoid_group == u->flow_group && pf.seen_built >= 0 && pf.seen_built != u->flow_avoid_built) {
				// A road worked out for the units of its order: this one takes
				// it if it is not much longer from where it is.
				u->flow_avoid_built = pf.seen_built;
				for (auto& p : c->avoid) {
					if (p->gx != pf.gx || p->gy != pf.gy || p->avoid_group != u->flow_group || p->cost.empty()) continue;
					const uint32_t on_plain = flow_cost_near(g, pf, nav.ucx, nav.ucy);
					const uint32_t on_other = flow_cost_near(g, *p, nav.ucx, nav.ucy);
					if (on_other != kFlowInf && on_other > on_plain + 20 && on_other <= on_plain + (uint32_t)kFlowAvoidExtra) u->flow_avoid = 2;
				}
			}
		}
		const FlowField& plain_road = *nav.field;
		if (u->flow_avoid == 2) {
			FlowField* v = nullptr;
			for (auto& p : c->avoid) {
				if (p->gx == nav.field->gx && p->gy == nav.field->gy && p->avoid_group == u->flow_group && !p->cost.empty()) v = p.get();
			}
			// The other road may lead into a passage with another player's
			// units coming down it in turn.
			if (v && !u->flow_solo && ((now + (int)u->index) % kFlowSeenEvery) == 0 && now >= v->seen_next) flow_avoid_seen(u, *c, nav, v);
			// Until the two roads are one again. (A road changed for a unit
			// elsewhere on it may be no road for this one.)
			const uint32_t on_plain = flow_cost_near(g, *nav.field, nav.ucx, nav.ucy);
			const uint32_t on_other = v ? flow_cost_near(g, *v, nav.ucx, nav.ucy) : kFlowInf;
			if (on_other != kFlowInf && on_other <= on_plain + (uint32_t)kFlowAvoidExtra * 2 &&
			    (on_other > on_plain + 20 || !flow_one_road(g, *nav.field, *v, nav.ucx, nav.ucy))) {
				v->last_use = ++flow_world().tick;
				nav.field = v;
				other_road = v;
			} else u->flow_avoid = 1;
		}
		// The road is closed by standing units: the field that leads around
		// them, as long as it knows a way. (It has the same goal.)
		//
		// It is weighed against the plain road, also by a unit on the other
		// road. When nothing closes the plain road any more the two are the
		// same: then there is nothing to go around, a unit on the other road
		// stays on that, and the next time the road closes the unit waits
		// again before it turns away.
		if (u->flow_around) {
			if (FlowField* af = flow_around_field(u, *c, plain_road)) {
				const uint32_t on_plain = flow_cost_near(g, plain_road, nav.ucx, nav.ucy);
				const uint32_t on_around = flow_cost_near(g, *af, nav.ucx, nav.ucy);
				const bool open = on_plain != kFlowInf && on_around <= on_plain + 20;
				if (open) u->flow_around = 1;
				if (on_around == kFlowInf) {
					u->flow_around = 0;
					u->flow_around_next = now + kFlowAroundFrames;
				} else if (!(open && other_road) && flow_around_take(u, *af, on_plain, on_around)) {
					// (2 = on a road it waited for: it stays on it)
					if (af->closed_since >= 0 && !open) u->flow_around = 2;
					nav.field = af;
					around_used = true;
					other_road = nullptr;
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
	if (terminal && u->flow_slot_x >= 0 && u->flow_stall >= kFlowSwapStall) flow_swap_slot(u);
	if (terminal) {
		bool shut = false;
		dest = flow_parking_dest(u, *c, nav, &shut);
		if (shut) {
			// Not a full place but a closed road: back onto the field, which
			// knows the roads around standing units, and no stopping here
			// for now. Not for good: units that have stood there for a minute
			// are there to stay (another player's army that was sent to the
			// same place).
			if (++u->flow_shut >= kFlowShutMax) return flow_arrive(u, 9);
			u->flow_park = 0;
			u->flow_hold = 0;
			u->flow_slot_x = u->flow_slot_y = -1;
			u->flow_way_x = u->flow_way_y = -1;
			u->flow_det_x = u->flow_det_y = -1;
			u->flow_term_next = u->flow_full_next = now + kFlowShutFrames + (int)(u->index & 15);
			return stand();
		}
	}
	lap.lap(2);
	bool holding = false;
	if (pos == dest) {
		if (!terminal || flow_may_park(u, *c, nav)) return flow_arrive(u, 3);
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
	// (Standing since it was sent there: how long it stood before that says
	// nothing. A unit that has been at rest for minutes and is sent a few
	// steps on has to take them.)
	if (terminal && (std::min(u->flow_idle, now - (int)u->flow_group) > kFlowParkGiveUp + (int)(u->index & 31) || u->flow_stall > kFlowParkLost ||
	                 u->flow_stray >= kFlowParkStray)) return flow_arrive(u, 4);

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
	} else {
		const bool stepped = flow_lookahead(g, *nav.field, pos.x, pos.y, nav.ucx, nav.ucy, nav.field_goal.x, nav.field_goal.y, kFlowLookCells, &aim);
		// A field of an older grid is wrong around what has been built
		// since, and there its road ends on a cell with no step. Such a
		// field cannot say that the unit has arrived.
		const bool old_field = nav.field->grid_version != g.version;
		if (other_road && old_field && (!stepped || aim.dead_end)) {
			// The other road is not brought up to date like the plain one:
			// it is worked out again once a unit sees it end ahead. (No room
			// for that in this frame: in the next.)
			if (flow_budget_take(c->owner)) {
				flow_avoid_compute(*c, other_road, other_road->gx, other_road->gy);
				++flow_world().n_avoid_again;
				return stand();
			}
			if (!stepped) return stand();
		}
		if (!stepped) {
			// The field around standing units has no step for this unit: back
			// onto the plain one. So for the other road.
			if (around_used) {
				u->flow_around = 0;
				u->flow_around_next = now + kFlowAroundFrames;
				return stand();
			}
			if (other_road) {
				u->flow_avoid = 1;
				return stand();
			}
			aim.x = flow_anchor_x(g, nav.ucx);
			aim.y = flow_anchor_y(g, nav.ucy);
			if (aim.x == pos.x && aim.y == pos.y) {
				// (it stands until its field has been brought up to date)
				if (old_field) {
					++flow_world().n_old_field;
					return stand();
				}
				return flow_arrive(u, 5);
			}
		}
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
		if (aim_dist == 0.0f) return flow_arrive(u, 6);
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
			const bool mine = n->owner == u->owner;
			if (!mine && !flow_knows(u, n)) continue;
			const int kind = flow_neighbor_kind(u, n);
			FlowNeighbor& o = nb[(size_t)nb_n];
			nb_unit[(size_t)nb_n] = n;
			nb_kind[(size_t)nb_n] = (uint8_t)kind;
			o.id = nb_n++;
			const xy np = n->sprite->position;
			o.x = (float)np.x;
			o.y = (float)np.y;
			// Of another player's unit: the steps it has been seen to take.
			int nvx = n->flow_vx, nvy = n->flow_vy;
			if (!mine) flow_seen_motion((int)u->owner, n, &nvx, &nvy);
			o.vx = (float)nvx / 256.0f;
			o.vy = (float)nvy / 256.0f;
			const rect& bb = n->unit_finder_bounding_box;
			o.box = {(float)(np.x - bb.from.x), (float)(np.y - bb.from.y), (float)(bb.to.x - np.x), (float)(bb.to.y - np.y)};
			o.weight = 1.0f;
			// A walking flow unit of ours behind us in right of way has to give way.
			if (mine && kind != flow_nb_parked && flow_unit(n) && n->path && flow_key_before(my_key, flow_eff_key(n))) o.weight = 0.4f;
		}
	}

	lap.lap(4);
	// Is a unit that is not going to move standing on the line to the aim?
	bool blocked = false;
	bool blocked_parked = false;
	uint64_t blockers = 0;
	if (have_aim) {
		const float look = (aim_dist < 96.0f ? aim_dist : 96.0f) / me.speed;
		for (int k = 0; k < nb_n; ++k) {
			if (nb_kind[(size_t)k] == flow_nb_moving) continue;
			FlowNeighbor still = nb[(size_t)k];
			still.vx = still.vy = 0.0f;
			if (flow_time_to_touch(me, still, me.pref_x * me.speed, me.pref_y * me.speed, look) > look) continue;
			blocked = true;
			blockers |= (uint64_t)1 << k;
			if (nb_kind[(size_t)k] == flow_nb_parked) blocked_parked = true;
		}
	}
	// Giving way to another player's unit. Nobody asks another player's unit
	// to move, so two squads of different players that meet head-on in a
	// passage would stand there for good. (The original code settles it
	// between any two units too, whoever owns them.) Each player's units
	// settle it by a rule both can read off the map and the screen, allies
	// or at war. The unit with less room around it goes first: it stands in
	// a passage and has nowhere to step to, the other has (a squad waiting
	// in front of a passage that another player's units are coming out of
	// would hold them in it, and itself out of it, until the last of them
	// had squeezed past). With as much room, the unit of the player with
	// the lower number goes first; and so it does for a unit that has stood
	// long, since the other may be one that does not see it. A unit
	// of the other gives way as if it had been asked, to a unit it sees: in
	// its way, facing it, and seen walking not long ago or kept from walking
	// on since (one that stands there for good is planned around like a
	// wall: flow_stands_for_good). What it is given way to is where that
	// unit stands and the way it faces; nothing of that unit's own plans is
	// read.
	if (blocked && !me.off_grid && u->flow_stall >= kFlowGiveWayStall && !holding) {
		for (int k = 0; k < nb_n; ++k) {
			if (!(blockers >> k & 1)) continue;
			const unit_t* a = nb_unit[(size_t)k];
			if (a->owner == u->owner) continue;
			{
				const int room_u = flow_terrain_room(pos), room_a = flow_terrain_room(a->sprite->position);
				bool a_first = a->owner < u->owner;
				if (room_a + kFlowGiveWayNarrower <= room_u) a_first = true;
				else if (room_u + kFlowGiveWayNarrower <= room_a && u->flow_stall < kFlowGiveWayLong) a_first = false;
				// A neutral animal belongs to no player and gives way to
				// nobody: when it is kept from walking on, it is this unit
				// that has to. (By the numbers alone the player's unit always
				// went first. An animal on its way into a passage and the
				// dragoons on their way out of it stood there for 1,600
				// frames.) One that has stood for no longer than animals rest
				// between two walks is not kept from anything: it leaves by
				// itself.
				if (a->owner >= 8 && flow_seen_idle((int)u->owner, a) > kFlowAnimalRest) a_first = true;
				if (!a_first) continue;
			}
			// (at war with it, and it has just struck or fired: that is no
			// unit waiting to walk past)
			if (!st.alliances[(size_t)u->owner][(size_t)a->owner] && (a->ground_weapon_cooldown || a->air_weapon_cooldown)) continue;
			if (flow_seen_idle((int)u->owner, a) >= kFlowGiveWaySeen && flow_stands_for_good(u, nb_unit[(size_t)k])) continue;
			const xy ap = a->sprite->position;
			const xy_fp8 ah = direction_xy(a->heading);
			const long long to_x = pos.x - ap.x, to_y = pos.y - ap.y;
			const long long dot = to_x * ah.x.raw_value + to_y * ah.y.raw_value;
			// Facing this unit: within 60 degrees of the line to it.
			if (dot <= 0 || dot * dot * 4 < (to_x * to_x + to_y * to_y) * 65536LL) continue;
			// Ahead of every right of way its own player's units have, so
			// the units behind it make room for it in turn; and of two units
			// that give way, the one nearer to the unit they give way to is
			// ahead: it is the one that has to get out past the other. (With
			// one right of way for all of them none could ask another to
			// move, and a crowd in front of a passage stood for good.)
			flow_key_t gw_key;
			gw_key.group = gw_key.rank = 0;
			gw_key.cost = (uint32_t)xy_length(pos - ap);
			gw_key.index = (uint32_t)u->index;
			// Already making way for one of those: that goes first.
			if (u->flow_push_until > now && flow_key_before(flow_push_key(u), gw_key)) break;
			const auto& ad = a->unit_type->dimensions;
			const int box = (ad.from.x & 255) | (ad.from.y & 255) << 8 | (ad.to.x & 255) << 16 | (ad.to.y & 255) << 24;
			const int dx = (int)ah.x.raw_value, dy = (int)ah.y.raw_value;
			if (u->flow_push_x != ap.x || u->flow_push_y != ap.y || u->flow_push_dx != dx || u->flow_push_dy != dy || u->flow_push_len != kFlowSweepMax ||
			    u->flow_push_box != box) {
				u->flow_yield_until = 0;
			}
			u->flow_push_x = ap.x;
			u->flow_push_y = ap.y;
			u->flow_push_dx = dx;
			u->flow_push_dy = dy;
			u->flow_push_len = kFlowSweepMax;
			u->flow_push_box = box;
			u->flow_push_until = now + kFlowPushFrames;
			u->flow_push_group = gw_key.group;
			u->flow_push_rank = gw_key.rank;
			u->flow_push_cost = gw_key.cost;
			u->flow_push_index = gw_key.index;
			u->flow_push_from = (uint32_t)u->index;  // asked by nobody
			u->flow_push_sgroup = 0xffffffffu;
			u->flow_push_srank = (uint32_t)a->owner;
			++flow_world().n_giveway;
			break;
		}
	}
	// Among the standing units in its way, one of its own order that has
	// stopped where they were sent.
	auto behind_own = [&]() {
		for (int k = 0; k < nb_n; ++k) {
			if (!(blockers >> k & 1) || nb_kind[(size_t)k] != flow_nb_parked) continue;
			const unit_t* n = nb_unit[(size_t)k];
			if (n->owner == u->owner && n->flow_group == u->flow_group && !flow_en_route(n)) return true;
		}
		return false;
	};
	// ... or units of other players that have been seen standing, by a unit
	// that has not got on for about a minute. Whether they have stopped where
	// they were sent is theirs to know; units that are about to leave do not
	// stand that long. Farther from the goal than a crowd as a rule stands
	// out, they may as well be a wall across a passage: there it takes a unit
	// of its own order that has stopped close by to tell that this is the
	// crowd. (Two zealots of an ally closed a passage for 1,200 frames, and a
	// dragoon that had waited for all of them turned its order in just
	// before they left.)
	auto behind_stayers = [&]() {
		if (u->flow_stall <= kFlowStandLong + (int)(u->index & 31)) return false;
		if (field_cost > (uint32_t)kFlowCrowd) {
			bool own = false;
			for (int k = 0; k < nb_n && !own; ++k) {
				const unit_t* n = nb_unit[(size_t)k];
				own = nb_kind[(size_t)k] == flow_nb_parked && n->owner == u->owner && n->flow_group == u->flow_group && !flow_en_route(n);
			}
			if (!own) return false;
		}
		for (int k = 0; k < nb_n; ++k) {
			if (!(blockers >> k & 1) || nb_kind[(size_t)k] != flow_nb_parked) continue;
			const unit_t* n = nb_unit[(size_t)k];
			if (n->owner != u->owner && flow_seen_idle((int)u->owner, n) >= kFlowGiveWaySeen) return true;
		}
		return false;
	};
	// A detour in progress ends once the unit is as close to the goal as the
	// detour was heading for; or when its time is up. It was planned around
	// units that stood in the way then, and they may be long gone. (Two
	// dragoons in a passage one wide, each on a detour from a fight that was
	// over, walked at each other for 700 frames: the one at the east end
	// wanted out at the west end and the other way round, and the field, had
	// they asked it, sent each out at its own end.)
	if (u->flow_det_x >= 0) {
		const uint32_t det_cost = terminal ? kFlowInf : flow_cost(*nav.field, u->flow_det_x, u->flow_det_y);
		const bool there = std::abs(nav.ucx - u->flow_det_x) <= 2 && std::abs(nav.ucy - u->flow_det_y) <= 2;
		if (det_cost == kFlowInf || there || field_cost <= det_cost + 20 || now >= u->flow_det_until) {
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
			if (now >= u->flow_way_next && flow_local_take()) {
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
					if (terminal) {
						if (u->flow_slot_x >= 0 && (std::abs(flow_cell_x(g, u->flow_slot_x) - nav.ucx) > (int)FlowDetour::kHalf ||
						                            std::abs(flow_cell_y(g, u->flow_slot_y) - nav.ucy) > (int)FlowDetour::kHalf)) ++u->flow_stray;
						u->flow_slot_x = u->flow_slot_y = -1;
					}
					// Nor to the end of the detour: start over from the field.
					u->flow_det_x = u->flow_det_y = -1;
					// Parked units close the road and the goal is not far:
					// the place is full. Stop where there is room. (Where,
					// is worked out on the next frame: it may be found then
					// that they are no crowd at the goal, flow_parking_dest.)
					const bool crowd = !terminal && blocked_parked && field_cost <= (uint32_t)kFlowCrowd;
					const bool goal_in_window = std::abs(nav.gx - nav.ucx) <= (int)FlowDetour::kHalf && std::abs(nav.gy - nav.ucy) <= (int)FlowDetour::kHalf;
					if (crowd && goal_in_window && now >= u->flow_full_next) {
						u->flow_park = 1;
						u->flow_way_next = now;
					}
					// A squad so large that it stands out to beyond the window
					// around the goal: the unit is behind units of its own order
					// that have stopped, and has not got on for as long as one
					// that parks is given. This is the end of the crowd, and it
					// stops here. (It waited for the rest of the game.) Behind
					// any other units it waits: they close the road, and may
					// leave it. Not for good, though: two players' armies sent
					// to the same place are one crowd, and the last unit may
					// have only the other's in front of it. (Also with the goal
					// inside the window, when the walk to it is too long for
					// the search above.)
					else if (!terminal && blocked_parked && !(crowd && goal_in_window) && field_cost <= (uint32_t)kFlowCrowdEdge &&
					         ((u->flow_stall > kFlowParkGiveUp + (int)(u->index & 31) && behind_own()) || behind_stayers())) return flow_arrive(u, 8);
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
		if (aim_dist == 0.0f) return flow_arrive(u, 7);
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

	if (dbg && std::getenv("FLOW_DBG_NB")) {
		std::fprintf(flow_debug().out, "me f=%d x=%.9g y=%.9g box=%g,%g,%g,%g speed=%.9g head=%.9g,%.9g pref=%.9g,%.9g side=%d esc=%d off=%d reach=%.9g\n", now, me.x, me.y, me.box.l, me.box.u, me.box.r, me.box.d, me.speed,
		             me.head_x, me.head_y, me.pref_x, me.pref_y, me.side, me.escape, me.off_grid, me.reach);
		for (int k = 0; k < nb_n; ++k) {
			std::fprintf(flow_debug().out, "  in x=%.9g y=%.9g v=%.9g,%.9g box=%g,%g,%g,%g weight=%.9g\n", nb[(size_t)k].x, nb[(size_t)k].y, nb[(size_t)k].vx, nb[(size_t)k].vy, nb[(size_t)k].box.l, nb[(size_t)k].box.u,
			             nb[(size_t)k].box.r, nb[(size_t)k].box.d, nb[(size_t)k].weight);
			const unit_t* n = nb_unit[(size_t)k];
			std::fprintf(flow_debug().out, "  nb u=%d own=%d kind=%d pos=%d,%d stall=%d v=%d,%d path=%d route=%d idle=%d seen=%d ord=%d\n", (int)n->index, (int)n->owner, (int)nb_kind[(size_t)k],
			             n->sprite->position.x, n->sprite->position.y, n->flow_stall, n->flow_vx, n->flow_vy, n->path ? 1 : 0, (int)flow_en_route(n), n->flow_idle,
			             (int)n->flow_seen[(size_t)u->owner], (int)n->order_type->id);
		}
	}
	if (dbg) {
		std::fprintf(flow_debug().out, "u=%d og=%d f=%d av=%d ar=%d pos=%d,%d dest=%d,%d ph=%d stall=%d fc=%u aim=%d,%d td=%d way=%d blk=%d%d psh=%d(by %u c%u) nb=%d ch=%.2f,%.2f w=%d side=%d sc=%.2f hit=%.1f spd=%d",
		             (int)u->index, (int)nav.on_grid, now, (int)u->flow_avoid, (int)u->flow_around, pos.x, pos.y, dest.x, dest.y, phase, u->flow_stall, field_cost, aim.x, aim.y, (int)to_dest,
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
		// (not the engine's collision checks: they count the collision on the unit)
		std::fprintf(flow_debug().out, " step=%d,%d", ems.position.x - pos.x, ems.position.y - pos.y);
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
	const bool hit_terrain = !hit_unit && ems.position != pos && check_unit_movement_terrain_collision(u, ems);
	// A step off the pixels the grid vouches for is refused like a blocked
	// one: from out there the only plan is to walk back.
	bool ok = !hit_unit && !flow_step_blocked(u, ems) && on_ground(ems.position);
	if (hit_unit && hit_unit->owner != u->owner && !flow_sees((int)u->owner, hit_unit)) {
		// Walked into a unit its player cannot see: known by touch for a while.
		u->flow_touch = (uint32_t)get_unit_id(hit_unit).raw_value;
		u->flow_touch_until = now + kFlowTouchFrames;
	}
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
				std::fprintf(flow_debug().out, " ax(%d,%d)", e2.position.x - pos.x, e2.position.y - pos.y);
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
	if (!ok && hit_terrain && nav.on_grid && have_aim) {
		// The line to the aim is clear pixel by pixel, but the engine tests a
		// step as the box it spans, and at a corner that box takes in ground
		// the line itself only brushes. Between two such corners no shorter
		// step or slide gets through either. Go by the anchors then: from a
		// pixel to one of the anchors around it, or from an anchor to the
		// next, every pixel of the step's box is standable.
		const bool fx = (pos.x - g.ox) % g.cell != 0, fy = (pos.y - g.oy) % g.cell != 0;
		long long best = -1;
		xy to = pos;
		auto take = [&](int cx, int cy) {
			const xy q{flow_anchor_x(g, cx), flow_anchor_y(g, cy)};
			const long long ddx = q.x - aim.x, ddy = q.y - aim.y;
			const long long d = ddx * ddx + ddy * ddy;
			if (q != pos && (best < 0 || d < best)) {
				best = d;
				to = q;
			}
		};
		if (fx || fy) {
			for (int dy = 0; dy <= (fy ? 1 : 0); ++dy) {
				for (int dx = 0; dx <= (fx ? 1 : 0); ++dx) take(nav.ucx + dx, nav.ucy + dy);
			}
		} else {
			for (int k = 0; k < 8; ++k) {
				if (flow_step_ok(g, nav.ucx, nav.ucy, kFlowDx[k], kFlowDy[k])) take(nav.ucx + kFlowDx[k], nav.ucy + kFlowDy[k]);
			}
		}
		if (best >= 0) {
			const long long hx = pos.x - aim.x, hy = pos.y - aim.y;
			// (only an anchor that is nearer the aim, or one of the four around a pixel off them)
			if (fx || fy || best < hx * hx + hy * hy) {
				u->flow_way_x = to.x;
				u->flow_way_y = to.y;
				u->flow_way_until = now + kFlowWayFrames;
				++flow_world().n_anchor;
				if (dbg) std::fprintf(flow_debug().out, " anchor=%d,%d", to.x, to.y);
			}
		}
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
	if (dx || dy) {
		u->flow_idle = 0;
		for (int& at : u->flow_room_at) at = 0;
	} else if (u->flow_idle < 100000) ++u->flow_idle;
	const bool jump = dx > 48 || dx < -48 || dy > 48 || dy < -48;
	for (int i = 3; i > 0; --i) {
		u->flow_dx[i] = u->flow_dx[i - 1];
		u->flow_dy[i] = u->flow_dy[i - 1];
	}
	u->flow_dx[0] = jump ? 0 : (int8_t)dx;
	u->flow_dy[0] = jump ? 0 : (int8_t)dy;
	if (jump) {
		u->flow_vx = 0;
		u->flow_vy = 0;
	} else {
		u->flow_vx += (dx * 256 - u->flow_vx) / 4;
		u->flow_vy += (dy * 256 - u->flow_vy) / 4;
	}
	u->flow_px = p.x;
	u->flow_py = p.y;
}
