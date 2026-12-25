#pragma once
#include "BestiaSim/Data.h"
/** Scenario tests, determinism and invariants; returns the process exit code. */
int run_selftest(const bestia::GameData& d);
/** n random-input matches with invariant checks on every frame; returns the process exit code. */
int run_fuzz(const bestia::GameData& d, int n, uint64_t seed);
