#pragma STDC FP_CONTRACT OFF
#include "BestiaSim/Match.h"

namespace bestia {

namespace {

mm clamp(mm v, mm lo, mm hi) { return v < lo ? lo : (v > hi ? hi : v); }

void move(Fighter& me, InputMask in) {
	if (me.strike >= 0) return; // no walking during a strike
	mm dx = 0;
	if (in & IN_FORWARD) dx += WALK_SPEED;
	if (in & IN_BACK) dx -= WALK_SPEED;
	me.x = clamp(me.x + dx * me.facing, -ARENA_RADIUS, ARENA_RADIUS);
}

void advance_strike(Fighter& me, Fighter& other, InputMask in) {
	if (me.strike < 0) {
		if (in & IN_BUTTONS) {
			me.strike = 0;
			me.connected = false;
		}
		return;
	}
	const bool active = me.strike >= STRIKE_STARTUP && me.strike < STRIKE_STARTUP + STRIKE_ACTIVE;
	const mm dist = (other.x - me.x) * me.facing;
	if (active && !me.connected && dist > 0 && dist <= STRIKE_REACH) {
		me.connected = true;
		other.health = other.health > STRIKE_DAMAGE ? other.health - STRIKE_DAMAGE : 0;
	}
	if (++me.strike >= STRIKE_STARTUP + STRIKE_ACTIVE + STRIKE_RECOVERY) me.strike = -1;
}

/** Pushes the bodies apart symmetrically so they never overlap, then keeps them inside the arena. */
void separate(Fighter& a, Fighter& b) {
	mm d = b.x - a.x;
	const int32_t side = d >= 0 ? 1 : -1;
	if (d * side < BODY_GAP) {
		const mm push = BODY_GAP - d * side;
		a.x -= side * (push / 2);
		b.x += side * (push - push / 2);
	}
	if (a.x < -ARENA_RADIUS || b.x < -ARENA_RADIUS) {
		const mm fix = -ARENA_RADIUS - (a.x < b.x ? a.x : b.x);
		a.x += fix;
		b.x += fix;
	}
	if (a.x > ARENA_RADIUS || b.x > ARENA_RADIUS) {
		const mm fix = (a.x > b.x ? a.x : b.x) - ARENA_RADIUS;
		a.x -= fix;
		b.x -= fix;
	}
	a.facing = b.x >= a.x ? 1 : -1;
	b.facing = -a.facing;
}

} // namespace

MatchState start_match() {
	MatchState s;
	s.f[0].x = -1500;
	s.f[0].facing = 1;
	s.f[1].x = 1500;
	s.f[1].facing = -1;
	return s;
}

void step(MatchState& s, InputMask p1, InputMask p2) {
	if (s.winner >= 0) return;
	move(s.f[0], p1);
	move(s.f[1], p2);
	separate(s.f[0], s.f[1]);
	// both strikes resolve against the state before either lands: no advantage for player 1
	Fighter a = s.f[0], b = s.f[1];
	advance_strike(a, s.f[1], p1);
	advance_strike(b, s.f[0], p2);
	s.f[0].strike = a.strike;
	s.f[0].connected = a.connected;
	s.f[1].strike = b.strike;
	s.f[1].connected = b.connected;
	++s.t;
	const bool ko0 = s.f[0].health == 0, ko1 = s.f[1].health == 0;
	if (ko0 || ko1) {
		s.winner = ko0 && ko1 ? 2 : (ko1 ? 0 : 1);
	} else if (s.t >= ROUND_FRAMES) {
		const int32_t h0 = s.f[0].health, h1 = s.f[1].health;
		s.winner = h0 == h1 ? 2 : (h0 > h1 ? 0 : 1);
	}
}

uint64_t state_hash(const MatchState& s) {
	Hasher h;
	h.add_signed(s.t);
	h.add_signed(s.winner);
	for (const Fighter& f : s.f) {
		h.add_signed(f.x);
		h.add_signed(f.facing);
		h.add_signed(f.health);
		h.add_signed(f.strike);
		h.add(f.connected ? 1 : 0);
	}
	return h.h;
}

MatchState run_scenario(const Scenario& sc) {
	MatchState s = start_match();
	Rng rng{sc.seed};
	InputMask in[2] = {0, 0};
	for (frame i = 0; i < sc.frames; ++i) {
		if (sc.seed != 0 && i % 6 == 0) { // hold each random input for 6 frames, like a person
			for (InputMask& m : in) {
				const uint64_t r = rng.next();
				m = static_cast<InputMask>(r & (IN_BACK | IN_FORWARD));
				if ((r >> 8) % 5 == 0) m |= static_cast<InputMask>(IN_LP << ((r >> 16) % 4));
				if ((r >> 24) % 3 == 0) m = static_cast<InputMask>(m & ~IN_BACK); // walk forward more often than back
			}
		}
		step(s, in[0], in[1]);
	}
	return s;
}

} // namespace bestia
