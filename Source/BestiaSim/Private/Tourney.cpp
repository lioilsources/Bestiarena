#pragma STDC FP_CONTRACT OFF
#include "BestiaSim/Tourney.h"

namespace bestia {

namespace {
const char* const kSlots[ROSTER_SLOTS] = {"beginner", "easy", "medium", "hard", "master", "Novice", "Masher", "Spammer", "Turtle", "Runner"};
const int32_t kBotKinds[5] = {CK_NOVICE, CK_MASHER, CK_SPAMMER, CK_TURTLE, CK_RUNNER};
} // namespace

int32_t roster_size(const GameData& d) { return d.nfighters * ROSTER_SLOTS; }

const char* roster_slot_name(int32_t slot) { return slot >= 0 && slot < ROSTER_SLOTS ? kSlots[slot] : "?"; }

Entrant roster_entrant(const GameData& d, int32_t idx) {
	Entrant e;
	e.fighter = idx / ROSTER_SLOTS;
	const int32_t slot = idx % ROSTER_SLOTS;
	if (slot < AI_SLOTS) {
		e.kind = CK_AI;
		e.ai = d.ai_level(kSlots[slot]);
		if (e.ai < 0) e.kind = CK_IDLE;
	} else {
		e.kind = kBotKinds[slot - AI_SLOTS];
	}
	return e;
}

void tourney_pairing(const GameData& d, uint64_t seed, int64_t k, Entrant e[2], uint64_t& match_seed) {
	const int64_t r = roster_size(d);
	const int64_t pair = k % (r * r);
	e[0] = roster_entrant(d, static_cast<int32_t>(pair / r));
	e[1] = roster_entrant(d, static_cast<int32_t>(pair % r));
	match_seed = mix_seed(seed, static_cast<uint64_t>(k));
}

int32_t tourney_arena(const GameData& d, int64_t k) {
	const int64_t r = roster_size(d);
	return d.narenas > 1 ? static_cast<int32_t>((k / (r * r)) % d.narenas) : 0;
}

uint64_t fuzz_hash(const GameData& d, uint64_t seed, int32_t n, int32_t* stuck) {
	Hasher h;
	int32_t st = 0;
	for (int32_t k = 0; k < n; ++k) {
		const uint64_t ms = mix_seed(seed, static_cast<uint64_t>(k));
		Entrant e[2];
		e[0].fighter = k % d.nfighters;
		e[1].fighter = (k / d.nfighters) % d.nfighters;
		e[0].kind = CK_RANDOM;
		e[1].kind = k % 3 == 0 ? CK_MASHER : CK_RANDOM;
		const MatchResult r = play_match(d, e, ms, nullptr, 0, d.narenas > 1 ? k % d.narenas : 0);
		st += r.stuck ? 1 : 0;
		h.add(r.hash);
	}
	if (stuck) *stuck = st;
	return h.h;
}

uint64_t golden_seed_hash(const GameData& d, uint64_t seed) {
	const int32_t a = 0, b = d.nfighters > 1 ? 1 : 0;
	Entrant e[2] = {{seed % 2 ? a : b, CK_RANDOM, -1}, {seed % 2 ? b : a, CK_RANDOM, -1}};
	return play_match(d, e, seed, nullptr, 0).hash;
}

std::vector<GoldenEntry> golden_hashes(const GameData& d) {
	std::vector<GoldenEntry> out;
	const int32_t a = 0, b = d.nfighters > 1 ? 1 : 0;
	{
		Entrant e[2] = {{a, CK_IDLE, -1}, {b, CK_IDLE, -1}};
		out.push_back({"idle", play_match(d, e, 0, nullptr, 0).hash});
	}
	const uint64_t seeds[] = {1, 2, 42, 1234};
	for (const uint64_t s : seeds) out.push_back({"seed" + std::to_string(s), golden_seed_hash(d, s)});
	out.push_back({"fuzz1000", fuzz_hash(d, 1000, 1000, nullptr)});
	Hasher h;
	for (int64_t k = 0; k < 2 * roster_size(d) * 2; ++k) {
		Entrant e[2];
		uint64_t ms = 0;
		tourney_pairing(d, 7, k * 17 + 3, e, ms);
		h.add(play_match(d, e, ms, nullptr, 0, d.narenas > 1 ? static_cast<int32_t>(k % d.narenas) : 0).hash);
	}
	out.push_back({"roster" + std::to_string(2 * roster_size(d) * 2), h.h});
	return out;
}

} // namespace bestia
