// Core tests without the engine. Plan ch. 2.5: determinism and invariants; M1 adds the scenario table.
#include "tests.h"
#include "BestiaSim/Match.h"
#include <cstdio>

using namespace bestia;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
	if (!ok) {
		std::printf("FAIL %s\n", what);
		++failures;
	}
}

void determinism() {
	for (const Scenario& sc : SCENARIOS) {
		check(state_hash(run_scenario(sc)) == state_hash(run_scenario(sc)), "same seed gives the same hash");
	}
	check(state_hash(run_scenario(SCENARIOS[1])) != state_hash(run_scenario(SCENARIOS[2])), "different seeds differ");
}

void invariants() {
	for (uint64_t seed = 1; seed <= 200; ++seed) {
		MatchState s = start_match();
		Rng rng{seed};
		for (frame i = 0; i < ROUND_FRAMES + 10 && s.winner < 0; ++i) {
			const InputMask a = static_cast<InputMask>(rng.next() & 0xFF), b = static_cast<InputMask>(rng.next() & 0xFF);
			step(s, a, b);
			const mm gap = s.f[1].x - s.f[0].x;
			check(gap >= BODY_GAP || -gap >= BODY_GAP, "bodies never overlap");
			check(s.f[0].x >= -ARENA_RADIUS && s.f[0].x <= ARENA_RADIUS, "p1 stays in the arena");
			check(s.f[1].x >= -ARENA_RADIUS && s.f[1].x <= ARENA_RADIUS, "p2 stays in the arena");
			check(s.f[0].facing == -s.f[1].facing, "fighters face each other");
		}
		check(s.winner >= 0, "every match ends");
	}
}

void idle_is_a_draw() {
	const MatchState s = run_scenario(SCENARIOS[0]);
	check(s.f[0].health == MAX_HEALTH && s.f[1].health == MAX_HEALTH, "no input, no damage");
	MatchState full = start_match();
	for (frame i = 0; i < ROUND_FRAMES; ++i) step(full, 0, 0);
	check(full.winner == 2, "timer ends an idle round in a draw");
}

void strike_lands_in_reach() {
	MatchState s = start_match();
	for (int i = 0; i < 70; ++i) step(s, IN_FORWARD, 0); // close the distance
	for (frame i = 0; i < STRIKE_STARTUP + STRIKE_ACTIVE + STRIKE_RECOVERY + 1; ++i) step(s, i == 0 ? IN_LP : 0, 0);
	check(s.f[1].health == MAX_HEALTH - STRIKE_DAMAGE, "a strike in reach hits once");
}

} // namespace

int run_selftest() {
	determinism();
	invariants();
	idle_is_a_draw();
	strike_lands_in_reach();
	std::printf("selftest: %s\n", failures ? "FAILED" : "ok");
	return failures ? 1 : 0;
}
