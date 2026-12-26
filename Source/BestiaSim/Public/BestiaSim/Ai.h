// The AI and the test bots (plan ch. 2.6). All of them read the match state and return the same input mask a player
// sends, so none can do what a player cannot. The AI sees its opponent `reaction` frames late.
#pragma once
#include "BestiaSim/Api.h"
#include "BestiaSim/Data.h"
#include "BestiaSim/Match.h"

namespace bestia {

enum CtrlKind : int32_t { CK_IDLE, CK_AI, CK_NOVICE, CK_MASHER, CK_SPAMMER, CK_TURTLE, CK_RUNNER, CK_RANDOM, CK_COUNT };
BESTIA_API const char* ctrl_name(int32_t kind);

constexpr int32_t OBS_RING = 64;
constexpr int32_t PLAN_MAX = 24;

/** The opponent as one frame of the delayed view. */
struct Obs {
	int32_t state = FS_STAND, move = -1;
	frame mf = 0, to_act = 0, move_start = -1;
	mm dist = 0;
	bool air = false;
};

struct Controller {
	int32_t kind = CK_IDLE;
	int32_t ai = -1;           // AiDef index for CK_AI
	int32_t me = 0;
	Rng rng{0};
	Obs ring[OBS_RING];
	InputMask plan[PLAN_MAX] = {};
	int32_t plan_len = 0, plan_pos = 0;
	InputMask last = 0;        // mask sent on the previous frame
	InputMask hold = 0;        // direction held between decisions
	frame next_think = 0;
	frame decided_for = -1;    // opponent move instance (start frame) already answered
	bool defend = false;
	frame throw_seen = -1;
	bool will_break = false;
	frame chain_for = -1;
	bool will_chain = false;
	frame down_seen = -1;
	int32_t opp_blocked = 0, opp_hit = 0; // memory: how my attacks fared
	frame opp_move_start = -1;  // tracks the opponent's move instances
	int32_t opp_move = -1;
	int32_t punish_move = -1;   // chosen when blocking: comes out the first frame the blockstun allows
	frame guard_until = 0;      // keep guarding after a stun while the opponent is at an advantage
	frame last_opp_start = -1;  // last opponent move instance counted in levels
	int32_t levels[3] = {};     // decayed count of the opponent's high (and throw), mid and low moves
	int32_t repeat_move = -1, repeat_n = 0; // the opponent's last move and how many times in a row it came
	mm last_dist = 0;           // distance at the last neutral decision: is the opponent running away?
	int32_t recent[6] = {-1, -1, -1, -1, -1, -1}; // the opponent's last six moves (memory of repetition)
	int32_t recent_pos = 0;
	int32_t expect = -1;        // a habit of the opponent (a move twice among its last six) the AI guards in advance
	bool known = false;         // the opponent's current move was seen twice among its last six
	bool read = false;          // the move coming now was read from memory: guard it right, then punish
	frame act_for = -1;         // dash or sidestep instance already decided (attack out of it or not)
	frame down_for = -1;        // opponent knockdown already answered (ground hit)
};

BESTIA_API void init_controller(Controller& c, int32_t kind, int32_t ai_level, int32_t me, uint64_t seed);
/** The mask for this frame. Call once per frame, before step(). */
BESTIA_API InputMask control(Controller& c, const MatchState& s, const GameData& d);

/** One side of a match: a fighter and who controls it. */
struct Entrant {
	int32_t fighter = 0;
	int32_t kind = CK_AI;
	int32_t ai = -1;
};

struct MatchResult {
	int32_t winner = -1;       // 0, 1, 2 draw
	frame frames = 0;
	int32_t rounds = 0, timeouts = 0;
	int32_t wins[2] = {};
	uint64_t hash = 0;
	bool stuck = false;        // did not finish inside the frame limit
};

/** The longest a match can take: every round to the timer plus the pauses. */
constexpr frame MATCH_FRAME_LIMIT = MAX_ROUNDS * (ROUND_FRAMES + ROUND_PAUSE) + 10;

/** Plays a whole match; when log is given it receives both input masks of every frame (p1, p2 interleaved). */
BESTIA_API MatchResult play_match(const GameData& d, const Entrant e[2], uint64_t seed, InputMask* log, frame log_cap, int32_t arena = 0);

} // namespace bestia
