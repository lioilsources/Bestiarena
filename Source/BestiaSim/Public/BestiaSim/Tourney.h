// Tourney roster and the golden scenarios. The tourney itself (threads, files) lives in simcli; everything here is
// single-threaded and deterministic, so the engine build can check the same golden hashes.
#pragma once
#include "BestiaSim/Ai.h"
#include "BestiaSim/Api.h"
#include "BestiaSim/Data.h"
#include <string>
#include <vector>

namespace bestia {

/** Controllers of the roster, per fighter: the five AI levels, then the five test bots. */
constexpr int32_t ROSTER_SLOTS = 10;
constexpr int32_t AI_SLOTS = 5;
BESTIA_API int32_t roster_size(const GameData& d);
BESTIA_API Entrant roster_entrant(const GameData& d, int32_t idx);
/** "beginner", "easy", "medium", "hard", "master", "Novice", ... */
BESTIA_API const char* roster_slot_name(int32_t slot);

/** The pairing and seed of match k of a tourney: every ordered pair of roster entries in turn. */
BESTIA_API void tourney_pairing(const GameData& d, uint64_t seed, int64_t k, Entrant e[2], uint64_t& match_seed);
/** The arena of match k: each full pass over the pairs moves to the next arena. */
BESTIA_API int32_t tourney_arena(const GameData& d, int64_t k);

struct GoldenEntry {
	std::string name;
	uint64_t hash = 0;
};

/** The named runs whose hashes are in Tools/simcli/golden.txt (simcli and the engine compute the same). */
BESTIA_API std::vector<GoldenEntry> golden_hashes(const GameData& d);

/** Final hash of the golden run "seed<N>": random input on both sides, the fighters alternate with the seed. */
BESTIA_API uint64_t golden_seed_hash(const GameData& d, uint64_t seed);

/** Hash over the results of n random-input matches from a seed: the determinism check of plan ch. 2.5. */
BESTIA_API uint64_t fuzz_hash(const GameData& d, uint64_t seed, int32_t n, int32_t* stuck);

} // namespace bestia
