// Units of the core (plan B2): millimetres and frames at a fixed 60 Hz. Integers only, no floating point.
#pragma once
#include <cstdint>

namespace bestia {

using mm = int32_t;
using frame = int32_t;

constexpr int32_t TICK_HZ = 60;
/** Unit vectors (facing) are stored scaled by this. */
constexpr int32_t UNIT = 1024;

/** splitmix64: the only source of randomness, always from a seed. */
struct Rng {
	uint64_t state;
	uint64_t next() {
		uint64_t z = (state += 0x9E3779B97F4A7C15ull);
		z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
		z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
		return z ^ (z >> 31);
	}
	/** 0 .. n-1 (n > 0). */
	int32_t below(int32_t n) { return static_cast<int32_t>(next() % static_cast<uint64_t>(n)); }
	/** true with a chance of pm per mille. */
	bool chance(int32_t pm) { return below(1000) < pm; }
};

/** Mixes two values into a new seed (match seeds of a tourney, controller seeds of a match). */
inline uint64_t mix_seed(uint64_t a, uint64_t b) {
	Rng r{a ^ (b * 0xD6E8FEB86659FD93ull)};
	r.next();
	return r.next();
}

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
	void add_byte(uint8_t b) {
		h ^= b;
		h *= 0x100000001B3ull;
	}
};

inline int32_t imin(int32_t a, int32_t b) { return a < b ? a : b; }
inline int32_t imax(int32_t a, int32_t b) { return a > b ? a : b; }
inline int32_t iclamp(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline int64_t lclamp(int64_t v, int64_t lo, int64_t hi) { return v < lo ? lo : (v > hi ? hi : v); }

/** Integer square root, floor(sqrt(v)) for v >= 0. */
inline int64_t isqrt(int64_t v) {
	if (v <= 0) return 0;
	int64_t r = 0;
	int64_t bit = int64_t(1) << 62;
	while (bit > v) bit >>= 2;
	while (bit != 0) {
		if (v >= r + bit) {
			v -= r + bit;
			r = (r >> 1) + bit;
		} else {
			r >>= 1;
		}
		bit >>= 2;
	}
	return r;
}

/** A point or offset in world space: x and z on the floor, y up. */
struct V3 {
	int64_t x = 0, y = 0, z = 0;
};

/** Squared distance between segments p1-q1 and p2-q2 (Ericson, closest points), integers with 1/4096 parameters. */
inline int64_t seg_dist2(V3 p1, V3 q1, V3 p2, V3 q2) {
	constexpr int64_t S = 4096;
	const V3 d1{q1.x - p1.x, q1.y - p1.y, q1.z - p1.z};
	const V3 d2{q2.x - p2.x, q2.y - p2.y, q2.z - p2.z};
	const V3 r{p1.x - p2.x, p1.y - p2.y, p1.z - p2.z};
	auto dot = [](V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
	const int64_t a = dot(d1, d1), e = dot(d2, d2), f = dot(d2, r);
	int64_t s = 0, t = 0; // scaled by S
	if (a == 0 && e == 0) {
		s = t = 0;
	} else if (a == 0) {
		t = lclamp(f * S / e, 0, S);
	} else {
		const int64_t c = dot(d1, r);
		if (e == 0) {
			s = lclamp(-c * S / a, 0, S);
		} else {
			const int64_t b = dot(d1, d2);
			const int64_t denom = a * e - b * b;
			// capsule lengths stay under a few metres and offsets under the arena size: no product leaves int64
			s = denom > 0 ? lclamp((b * f - c * e) * S / denom, 0, S) : 0;
			t = (b * s + f * S) / e; // scaled
			if (t < 0) {
				t = 0;
				s = lclamp(-c * S / a, 0, S);
			} else if (t > S) {
				t = S;
				s = lclamp((b - c) * S / a, 0, S);
			}
		}
	}
	const V3 c1{p1.x + d1.x * s / S, p1.y + d1.y * s / S, p1.z + d1.z * s / S};
	const V3 c2{p2.x + d2.x * t / S, p2.y + d2.y * t / S, p2.z + d2.z * t / S};
	const V3 d{c1.x - c2.x, c1.y - c2.y, c1.z - c2.z};
	return dot(d, d);
}

} // namespace bestia
