// The fight core (plan B2, M1): two fighters on a round arena in integer millimetres, moves from the data, hit and hurt
// capsules, block, hit stop, pushback, counter hits, launch and juggle, knockdown and getup, throws, rounds.
// A step reads two input masks and nothing else: no clock, no randomness, no allocation.
#pragma once
#include "BestiaSim/Api.h"
#include "BestiaSim/Data.h"
#include "BestiaSim/Fixed.h"
#include "BestiaSim/Input.h"

namespace bestia {

constexpr mm ARENA_RADIUS = 8000;      // radius without arena data (Data/arenas): the dome, an invisible edge
constexpr mm START_GAP = 2600;         // centre distance at the start of a round
constexpr frame ROUND_FRAMES = 60 * TICK_HZ;
constexpr frame ROUND_PAUSE = 60;      // frames between a KO or time out and the next round
constexpr int32_t WINS_NEEDED = 2;
constexpr int32_t MAX_ROUNDS = 9;      // after this many rounds an even match is a draw
constexpr frame BUFFER_FRAMES = 4;     // a button pressed this many frames early still counts
constexpr frame TAP_FRAMES = 5;        // up or down held at most this long is a tap: a sidestep
constexpr frame DOUBLE_TAP_FRAMES = 12; // forward-forward or back-back within this window is a dash
constexpr frame LAND_FRAMES = 4;
constexpr frame DOWN_MIN = 20, DOWN_MAX = 60, GETUP_FRAMES = 20, ROLL_FRAMES = 22, GETUP_VULNERABLE = 4;
constexpr mm ROLL_MM = 700;
constexpr frame THROW_ANIM = 34, BREAK_RECOVER = 14;
constexpr mm BREAK_PUSH = 350;
constexpr int32_t COUNTER_PCT = 125;
constexpr frame STAGGER_FRAMES = 12;
constexpr int32_t JUGGLE_MAX = 6;
// M5: walls, crumple, guard meter, ground hits, power moves, cinematic flags
constexpr frame WALL_STUN = 26;        // splatted against a wall: hittable, then slides down
constexpr frame CRUMPLE_FRAMES = 44;   // folds up after a heavy hit: hittable, then falls
constexpr frame GUARD_BREAK_FRAMES = 36; // guard broken: open, cannot block
constexpr frame GUARD_REGEN_DELAY = 90; // frames without blocking before the guard meter refills
constexpr int32_t GUARD_REGEN_STEP = 3; // the guard meter refills 1 point every this many frames
constexpr int32_t GROUND_PCT = 60;     // damage per cent of a hit on a downed fighter
constexpr frame POWER_HOLD = 8;        // hold PR or PN this long from the press: the power move replaces the normal one
constexpr frame CINE_POWER = 60;       // frames of the cinematic flag after a power move lands
constexpr frame CINE_KO = 60;          // frames of the slow-motion flag after the final hit of a round (the pause)
constexpr frame TURN_FRAMES = 12;      // frames of the turn clip (visual)
constexpr frame THROW_PAIR_FRAMES = 54; // thrower and victim clip of a landed throw: break_window 20 + THROW_ANIM

/** Damage per cent of the n-th hit of a combo (the last value repeats). */
constexpr int32_t COMBO_SCALE[] = {100, 100, 85, 70, 60, 50, 40, 35, 30};
constexpr int32_t COMBO_SCALE_N = sizeof(COMBO_SCALE) / sizeof(COMBO_SCALE[0]);

enum FState : int32_t {
	FS_STAND, FS_CROUCH, FS_DASH, FS_BACKDASH, FS_SIDESTEP, FS_JUMP, FS_LAND, FS_ATTACK, FS_HITSTUN, FS_BLOCKSTUN,
	FS_AIR, FS_DOWN, FS_GETUP, FS_ROLL, FS_THROWN, FS_THROWING, FS_RECOVER, FS_KO,
	FS_WALL, FS_CRUMPLE, FS_GUARDBREAK, FS_COUNT
};
BESTIA_API const char* state_name(int32_t s);

/** What happened to a fighter on the last frame; for tests, the engine (sounds, sparks) and the AI. */
enum Event : int32_t { EV_NONE, EV_HIT, EV_COUNTER, EV_BLOCK, EV_THROWN, EV_BREAK, EV_LAUNCH, EV_WHIFF,
	EV_WALL, EV_GROUND, EV_CRUMPLE, EV_GUARDBREAK };
/** Body zone of the last hit (from the height of the contact against the defender's standing height). */
enum HitZone : int32_t { HZ_HIGH, HZ_MID, HZ_LOW };
/** Guard meter as the engine shows it. */
enum GuardState : int32_t { GS_FULL, GS_WORN, GS_CRACKED, GS_BROKEN };
/** Cinematic flag for the engine camera: a landed power move or the final hit of the match. */
enum Cine : int32_t { CI_NONE, CI_POWER, CI_KO };

struct FighterState {
	int32_t def = 0;              // index into GameData::fighters
	mm x = 0, z = 0, y = 0;       // centre on the floor, y up
	int32_t fx = UNIT, fz = 0;    // facing, a unit vector times UNIT
	int32_t state = FS_STAND;
	frame sf = 0, slen = 0;       // frames in the state, length of the state
	int32_t sdir = 0;             // sidestep or roll direction
	int32_t move = -1;            // move index while attacking or throwing
	frame mf = 0;                 // move frame, 1 on the first frame
	bool connected = false;       // the current move has hit or been blocked
	bool air_move = false;        // the current move started in the air
	bool used_air = false;        // one attack per jump
	bool crouch_block = false;
	mm vf = 0, vs = 0, vy = 0;    // velocity: forward, left (in the facing frame), up
	int32_t health = 0;
	frame freeze = 0;             // hit stop
	mm push = 0;                  // pushback still to travel
	int32_t combo_hits = 0, combo_dmg = 0, juggle = 0;
	InputMask held = 0, prev = 0, buf = 0;
	frame buf_age = 0, up_hold = 0, down_hold = 0, last_fwd = -100, last_back = -100;
	int32_t event = EV_NONE;
	int32_t wins = 0;
	// M5
	int32_t guard = 0;            // guard meter, 0 .. FighterDef::guard
	frame guard_idle = 0;         // frames since the last block
	frame charge = 0;             // frames the button of a standing RP or RK has been held: POWER_HOLD makes the power move
	mm assist = 0;                // reach assist of the current move (mm over its startup)
	bool ground_hit = false;      // already hit on the floor in this knockdown
	bool wall_hit = false;        // already splatted in this combo
	bool face_down = false;       // lying on the front (after a crumple): the engine picks the clips
	bool power_hit = false;       // the crumple came from a power move
	int32_t hit_zone = HZ_MID;    // where the last hit landed
	int32_t hit_side = 0;         // +1 the defender's left, -1 the right, 0 the centre
	// statistics of the whole match
	int32_t n_hits = 0, n_blocked = 0, n_counters = 0, n_throws = 0, n_breaks = 0, n_launches = 0, max_combo = 0;
	int32_t n_walls = 0, n_crumples = 0, n_guard_breaks = 0, n_ground = 0, n_power = 0;
};

struct MatchState {
	frame t = 0;                  // frames since the match started
	frame round_t = 0;            // frames of the current round
	int32_t round = 1;
	frame pause = 0;              // frames left in the pause after a round
	int32_t winner = -1;          // -1 running, 0 or 1, 2 draw
	int32_t round_winner = -1;    // of the last finished round
	int32_t timeouts = 0;         // rounds decided by the timer
	int32_t arena = 0;            // index into GameData::arenas (0 without arena data)
	int32_t cine = CI_NONE;       // cinematic flag for the engine camera
	frame cine_t = 0;             // frames left of it
	int32_t cine_who = -1;        // the fighter it belongs to (the attacker)
	FighterState f[2];
};

BESTIA_API MatchState start_match(const GameData& d, int32_t p1, int32_t p2, int32_t arena = 0);
/** One fixed 1/60 s step. Does not allocate, reads no clock. */
BESTIA_API void step(MatchState& s, const GameData& d, InputMask p1, InputMask p2);
BESTIA_API uint64_t state_hash(const MatchState& s);

/** Puts both fighters back to the start of a round (positions, health, states), keeping round wins. */
BESTIA_API void reset_round(MatchState& s, const GameData& d);
/** Places fighter i so that both stand on the x axis with this centre distance, facing each other. */
BESTIA_API void place(MatchState& s, mm gap);

// Queries used by the AI, the tests and the engine.
BESTIA_API int32_t stance_of(const MatchState& s, const GameData& d, int32_t i);
BESTIA_API bool invulnerable(const FighterState& f);
BESTIA_API bool actionable(const FighterState& f);
BESTIA_API mm distance(const MatchState& s);
BESTIA_API mm arena_radius(const MatchState& s, const GameData& d);
BESTIA_API bool arena_walls(const MatchState& s, const GameData& d);
BESTIA_API int32_t guard_state(const MatchState& s, const GameData& d, int32_t i);
/** Frames until fighter i can act again (0 when actionable). */
BESTIA_API frame frames_to_act(const MatchState& s, const GameData& d, int32_t i);
/** Does any active hit capsule of attacker i touch the defender now? (geometry only) */
BESTIA_API bool capsules_touch(const MatchState& s, const GameData& d, int32_t i, frame mf);
/** Fills FighterDef::reach for every move. Called by load_data. */
BESTIA_API void compute_reach(GameData& d);

} // namespace bestia
