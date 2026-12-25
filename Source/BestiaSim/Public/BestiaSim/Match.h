// M0 stub of the fight core: two fighters on a line, walking, one generic strike, a round timer.
// The real rules (moves from JSON, capsules, block, throws, juggles) come in M1; the shape stays: a fixed step and a hash.
#pragma once
#include "BestiaSim/Api.h"
#include "BestiaSim/Fixed.h"
#include "BestiaSim/Input.h"

namespace bestia {

constexpr mm ARENA_RADIUS = 8000;
constexpr mm BODY_GAP = 600;       // bodies never get closer than this
constexpr mm WALK_SPEED = 30;      // per frame
constexpr mm STRIKE_REACH = 1000;
constexpr frame STRIKE_STARTUP = 8;
constexpr frame STRIKE_ACTIVE = 3;
constexpr frame STRIKE_RECOVERY = 12;
constexpr int32_t STRIKE_DAMAGE = 10;
constexpr int32_t MAX_HEALTH = 170;
constexpr frame ROUND_FRAMES = 60 * TICK_HZ;

struct Fighter {
	mm x = 0;
	int32_t facing = 1; // +1 faces +x
	int32_t health = MAX_HEALTH;
	frame strike = -1;  // frames into the current strike, -1 when idle
	bool connected = false;
};

struct MatchState {
	frame t = 0;
	Fighter f[2];
	int32_t winner = -1; // -1 running, 0 or 1, 2 draw
};

BESTIA_API MatchState start_match();
/** One fixed 1/60 s step. Does not allocate, reads no clock. */
BESTIA_API void step(MatchState& s, InputMask p1, InputMask p2);
BESTIA_API uint64_t state_hash(const MatchState& s);

/** A named scripted run: random inputs from a seed for a fixed number of frames. */
struct Scenario {
	const char* name;
	uint64_t seed;
	frame frames;
};

constexpr Scenario SCENARIOS[] = {
	{"idle", 0, 600},
	{"seed1", 1, 600},
	{"seed2", 2, 1800},
	{"seed42", 42, 3600},
	{"seed1234", 1234, 3600},
};
constexpr int32_t SCENARIO_COUNT = sizeof(SCENARIOS) / sizeof(SCENARIOS[0]);

/** Runs a scenario and returns the final state; seed 0 means no input at all. */
BESTIA_API MatchState run_scenario(const Scenario& sc);

} // namespace bestia
