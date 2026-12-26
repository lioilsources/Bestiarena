// Fight data loaded from Data/**/*.json (plan B4, ch. 2.3): fighters, moves, AI levels. Fixed-size tables, so a match
// step never allocates. `bestia data check` validates the authoring rules; the loader refuses what would break the core.
#pragma once
#include "BestiaSim/Api.h"
#include "BestiaSim/Fixed.h"
#include "BestiaSim/Input.h"
#include <string>
#include <vector>

namespace bestia {

constexpr int32_t MAX_FIGHTERS = 4;
constexpr int32_t MAX_MOVES = 24;
constexpr int32_t MAX_BONES = 16;
constexpr int32_t MAX_CAPS = 4;
constexpr int32_t MAX_HITS = 3;
constexpr int32_t MAX_CANCELS = 2;
constexpr int32_t MAX_INTO = 3;
constexpr int32_t MAX_AI = 8;
constexpr int32_t MAX_ARENAS = 4;
constexpr int32_t REACH_STANCES = 3; // reach against a standing, a crouching and a downed defender
constexpr int32_t NAME_LEN = 24;

/** Generic move contexts; each fighter names its own (bestie: crouch = "prowl", jump = "pounce"). */
enum Ctx : int32_t { CTX_STAND, CTX_CROUCH, CTX_JUMP, CTX_SIDESTEP, CTX_DASH, CTX_WAKEUP, CTX_CHAIN, CTX_THROW, CTX_POWER, CTX_COUNT };
/** Body stances with their own hurtbox capsules. */
enum Stance : int32_t { ST_STAND, ST_CROUCH, ST_AIR, ST_DOWN, ST_COUNT };
enum Level : int32_t { LV_HIGH, LV_MID, LV_LOW, LV_THROW };
enum Reaction : int32_t { RE_LIGHT, RE_HEAVY, RE_LAUNCH, RE_KNOCKDOWN, RE_THROW, RE_CRUMPLE };
enum Counter : int32_t { CO_NONE, CO_STAGGER, CO_LAUNCH, CO_KNOCKDOWN, CO_CRUMPLE };
enum Tracks : int32_t { TR_NONE = 0, TR_LEFT = 1, TR_RIGHT = 2, TR_BOTH = 3 };

/** Offset in the fighter's own frame: forward (towards the opponent), up, left. */
struct Local {
	mm f = 0, u = 0, s = 0;
};

struct CapsuleDef {
	Local a, b;
	mm r = 0;
};

struct HitDef {
	frame f0 = 0, f1 = 0; // active frames of this capsule, counted from 1 like the move frames
	int32_t bone = 0;
	mm r = 0, len = 0;    // the capsule runs from the bone forward by len
};

struct CancelDef {
	frame from = 0, to = 0;
	int32_t n = 0;
	int32_t into[MAX_INTO] = {};
};

struct MoveDef {
	char id[NAME_LEN] = {};
	int32_t ctx = CTX_STAND;
	int32_t input = MI_LP;
	frame startup = 1, active = 1, recovery = 0;
	frame total = 1;      // startup + active - 1 + recovery: the first active frame is the startup frame (i10 = hits on frame 10)
	int32_t level = LV_MID;
	int32_t damage = 0;
	frame hitstop = 0, blockstun = 0, hitstun = 0;
	int32_t counter = CO_NONE;
	int32_t reaction = RE_LIGHT;
	mm pushback = 0;
	int32_t tracks = TR_NONE;
	frame break_window = 0; // throws only
	mm pair_gap = 0;        // throws: the victim is placed this far beyond the touching bodies (paired clips)
	mm reach_assist = 0;    // a move started out of reach slides up to this far forward during its startup
	int32_t guard_damage = 0; // guard meter points a block costs (default: the damage)
	bool ground = false;    // hits a downed fighter
	bool cinematic = false; // a landed hit raises the cinematic flag (power moves)
	int32_t nhit = 0;
	HitDef hit[MAX_HITS];
	int32_t ncancel = 0;
	CancelDef cancel[MAX_CANCELS];
};

struct FighterDef {
	char code[NAME_LEN] = {};
	int32_t health = 170;
	int32_t weight = 100;        // per cent: heavier fighters slide less on pushback
	mm walk_fwd = 40, walk_back = 30;
	frame dash_frames = 16, backdash_frames = 20, sidestep_frames = 18;
	mm dash_mm = 900, backdash_mm = 800, sidestep_mm = 700;
	mm jump_vy = 52, jump_vx = 28;
	int32_t gravity = 3;
	int32_t juggle_gravity = 2; // gravity while launched or juggled (frames of air for follow-ups)
	mm launch_vy = 46;
	mm push_front = 260;         // half the body length along the line to the opponent
	int32_t guard = 100;         // guard meter: blocking drains it, at 0 the guard breaks
	mm assist_cap = 600;         // cap of any move's reach assist
	char ctx_names[CTX_COUNT][NAME_LEN] = {};
	int32_t nbody[ST_COUNT] = {};
	CapsuleDef body[ST_COUNT][MAX_CAPS];
	int32_t nbones = 0;
	char bone_names[MAX_BONES][NAME_LEN] = {};
	bool has_pose[CTX_COUNT] = {};
	Local pose[CTX_COUNT][MAX_BONES];
	int32_t nmoves = 0;
	MoveDef moves[MAX_MOVES];
	int32_t move_table[CTX_COUNT][MI_COUNT]; // move index or -1
	/** Largest centre distance at which a move connects, per opponent fighter and stance (stand, crouch, down;
	 *  computed at load). */
	mm reach[MAX_MOVES][MAX_FIGHTERS][REACH_STANCES];
};

struct AiDef {
	char name[NAME_LEN] = {};
	frame reaction = 18;     // the AI sees the opponent this many frames late
	frame think = 6;         // frames between neutral decisions
	int32_t block_pm = 500, punish_pm = 400, sidestep_pm = 100, throw_break_pm = 300, low_pm = 250, throw_pm = 120;
	int32_t aggression_pm = 400, juggle_pm = 500, roll_pm = 300, chain_pm = 400, dash_pm = 150, adapt_pm = 0;
	// dash after an opponent who runs away; pick any move that reaches, fast or slow
	int32_t chase_pm = 0, sloppy_pm = 0;
	// M5: a move seen again (third time among the opponent's last six) is read: guarded right and punished;
	// power moves on a big opening, hits on a downed opponent, attacks while getting up
	int32_t memory_pm = 0, power_pm = 0, ground_pm = 0, wakeup_pm = 0;
};

struct ArenaDef {
	char name[NAME_LEN] = {};
	mm radius = 8000;
	bool walls = false;          // walls stop and splat a fighter driven into them; without walls the edge is invisible
};

struct GameData {
	int32_t nfighters = 0;
	FighterDef fighters[MAX_FIGHTERS];
	int32_t nai = 0;
	AiDef ai[MAX_AI];
	int32_t narenas = 0;
	ArenaDef arenas[MAX_ARENAS];
	uint64_t hash = 0;         // hash of every data file, whitespace outside strings ignored: part of a replay
	BESTIA_API int32_t fighter(const char* code) const;
	BESTIA_API int32_t ai_level(const char* name) const;
	BESTIA_API int32_t arena(const char* name) const;
};

/** One file of Data/: path relative to Data/ with forward slashes, and its text. */
struct DataFile {
	std::string path;
	std::string text;
};

// Loads fighters/NAME.json, moves/FIGHTER/NAME.json, ai/NAME.json and arenas/NAME.json; other files only count for the hash.
BESTIA_API bool load_data(GameData& out, std::vector<DataFile> files, std::string& err);

} // namespace bestia
