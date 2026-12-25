// Units of the core (plan B2): millimetres and frames at a fixed 60 Hz. Integers only, no floating point.
#pragma once
#include <cstdint>

namespace bestia {

using mm = int32_t;
using frame = int32_t;

constexpr int32_t TICK_HZ = 60;

/** splitmix64: the only source of randomness, always from a seed. */
struct Rng {
	uint64_t state;
	uint64_t next() {
		uint64_t z = (state += 0x9E3779B97F4A7C15ull);
		z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
		z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
		return z ^ (z >> 31);
	}
};

/** FNV-1a 64 over values fed in a fixed order: the state hash compared between simcli and the engine. */
struct Hasher {
	uint64_t h = 0xCBF29CE484222325ull;
	void add(uint64_t v) {
		for (int i = 0; i < 8; ++i) {
			h ^= (v >> (8 * i)) & 0xFF;
			h *= 0x100000001B3ull;
		}
	}
	void add_signed(int64_t v) { add(static_cast<uint64_t>(v)); }
};

} // namespace bestia
