// The fight core (plan B2, M1): two fighters on a round arena in integer millimetres, moves from the data, hit and hurt
// capsules, block, hit stop, pushback, counter hits, launch and juggle, knockdown and getup, throws, rounds.
// A step reads two input masks and nothing else: no clock, no randomness, no allocation.
#pragma once
#include "BestiaSim/Api.h"
#include "BestiaSim/Data.h"
#include "BestiaSim/Fixed.h"
#include "BestiaSim/Input.h"

namespace bestia {

constexpr mm ARENA_RADIUS = 8000;      // the dome: no walls in the MVP, an invisible edge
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

/** Damage per cent of the n-th hit of a combo (the last value repeats). */
constexpr int32_t COMBO_SCALE[] = {100, 100, 85, 70, 60, 50, 40, 35, 30};
constexpr int32_t COMBO_SCALE_N = sizeof(COMBO_SCALE) / sizeof(COMBO_SCALE[0]);

enum FState : int32_t {
	FS_STAND, FS_CROUCH, FS_DASH, FS_BACKDASH, FS_SIDESTEP, FS_JUMP, FS_LAND, FS_ATTACK, FS_HITSTUN, FS_BLOCKSTUN,
	FS_AIR, FS_DOWN, FS_GETUP, FS_ROLL, FS_THROWN, FS_THROWING, FS_RECOVER, FS_KO, FS_COUNT
};
BESTIA_API const char* state_name(int32_t s);

/** What happened to a fighter on the last frame; for tests, the engine (sounds, sparks) and the AI. */
enum Event : int32_t { EV_NONE, EV_HIT, EV_COUNTER, EV_BLOCK, EV_THROWN, EV_BREAK, EV_LAUNCH, EV_WHIFF };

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
	// statistics of the whole match
	int32_t n_hits = 0, n_blocked = 0, n_counters = 0, n_throws = 0, n_breaks = 0, n_launches = 0, max_combo = 0;
};

struct MatchState {
	frame t = 0;                  // frames since the match started
	frame round_t = 0;            // frames of the current round
	int32_t round = 1;
	frame pause = 0;              // frames left in the pause after a round
	int32_t winner = -1;          // -1 running, 0 or 1, 2 draw
	int32_t round_winner = -1;    // of the last finished round
	int32_t timeouts = 0;         // rounds decided by the timer
	FighterState f[2];
};

BESTIA_API MatchState start_match(const GameData& d, int32_t p1, int32_t p2);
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
/** Frames until fighter i can act again (0 when actionable). */
BESTIA_API frame frames_to_act(const MatchState& s, const GameData& d, int32_t i);
/** Does any active hit capsule of attacker i touch the defender now? (geometry only) */
BESTIA_API bool capsules_touch(const MatchState& s, const GameData& d, int32_t i, frame mf);
/** Fills FighterDef::reach for every move. Called by load_data. */
BESTIA_API void compute_reach(GameData& d);

} // namespace bestia
