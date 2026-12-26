// A replay is the seed, both input masks of every frame and the hash of the data (plan ch. 2.6). The engine plays the
// same text (`bestia ue run --replay`, M2); the final hash proves the match came out the same.
#pragma once
#include "BestiaSim/Ai.h"
#include "BestiaSim/Api.h"
#include "BestiaSim/Data.h"
#include "BestiaSim/Match.h"
#include <string>
#include <vector>

namespace bestia {

struct Replay {
	uint64_t data_hash = 0;
	uint64_t seed = 0;
	std::string fighter[2];
	std::string ctrl[2];         // who played, for people: "AI:medium", "Turtle"
	std::string arena;           // arena name; empty (older replays) = the first arena
	std::vector<InputMask> in;   // p1, p2 interleaved, one pair per frame
	uint64_t final_hash = 0;
	int32_t winner = -1;
};

BESTIA_API std::string replay_text(const Replay& r);
BESTIA_API bool parse_replay(const std::string& text, Replay& r, std::string& err);
/** Plays the inputs from the start of a match; fails when a fighter code is unknown. */
BESTIA_API bool run_replay(const GameData& d, const Replay& r, MatchState& out, std::string& err);
/** Plays a match between two entrants and records it. */
BESTIA_API MatchResult record_match(const GameData& d, const Entrant e[2], uint64_t seed, Replay& out, int32_t arena = 0);
BESTIA_API std::string entrant_label(const GameData& d, const Entrant& e);

} // namespace bestia
