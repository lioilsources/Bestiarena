#pragma STDC FP_CONTRACT OFF
#include "BestiaSim/Match.h"

namespace bestia {

namespace {

const FighterDef& fdef(const GameData& d, const FighterState& f) { return d.fighters[f.def]; }

const MoveDef* cur_move(const GameData& d, const FighterState& f) {
	return f.move >= 0 ? &d.fighters[f.def].moves[f.move] : nullptr;
}

V3 to_world(const FighterState& f, Local l) {
	V3 p;
	p.x = f.x + (static_cast<int64_t>(l.f) * f.fx - static_cast<int64_t>(l.s) * f.fz) / UNIT;
	p.z = f.z + (static_cast<int64_t>(l.f) * f.fz + static_cast<int64_t>(l.s) * f.fx) / UNIT;
	p.y = f.y + l.u;
	return p;
}

/** Moves a fighter by forward and left amounts in its own frame. */
void move_local(FighterState& f, mm fwd, mm left) {
	f.x += static_cast<mm>((static_cast<int64_t>(fwd) * f.fx - static_cast<int64_t>(left) * f.fz) / UNIT);
	f.z += static_cast<mm>((static_cast<int64_t>(fwd) * f.fz + static_cast<int64_t>(left) * f.fx) / UNIT);
}

void face(FighterState& f, const FighterState& o) {
	const int64_t dx = o.x - f.x, dz = o.z - f.z;
	const int64_t len = isqrt(dx * dx + dz * dz);
	if (len == 0) return;
	f.fx = static_cast<int32_t>(dx * UNIT / len);
	f.fz = static_cast<int32_t>(dz * UNIT / len);
}

/** Speed on frame k (1-based) of a burst that covers total mm in n frames, fastest first. */
mm burst(mm total, frame n, frame k) {
	if (k < 1 || k > n) return 0;
	return static_cast<mm>(static_cast<int64_t>(total) * 2 * (n - k + 1) / (static_cast<int64_t>(n) * (n + 1)));
}

/** Keeps a centre inside the arena; returns how far it moved. */
mm clamp_arena(FighterState& f) {
	const int64_t r2 = static_cast<int64_t>(f.x) * f.x + static_cast<int64_t>(f.z) * f.z;
	const int64_t lim = ARENA_RADIUS;
	if (r2 <= lim * lim) return 0;
	int64_t r = isqrt(r2);
	if (r * r < r2) ++r; // round up, so the scaled point is never outside
	f.x = static_cast<mm>(f.x * lim / r);
	f.z = static_cast<mm>(f.z * lim / r);
	return static_cast<mm>(r - lim);
}

bool neutral(const FighterState& f) { return f.state == FS_STAND || f.state == FS_CROUCH; }

void set_state(FighterState& f, int32_t st, frame len) {
	f.state = st;
	f.sf = 0;
	f.slen = len;
	if (st != FS_STAND && st != FS_CROUCH) f.up_hold = f.down_hold = 0; // a hold that began before does not become a tap
	if (st != FS_ATTACK && st != FS_THROWING) {
		f.move = -1;
		f.mf = 0;
	}
}

void to_neutral(FighterState& f) {
	set_state(f, (f.held & IN_DOWN) ? FS_CROUCH : FS_STAND, 0);
	f.vf = f.vs = 0;
	f.combo_hits = f.combo_dmg = f.juggle = 0;
}

void start_move(FighterState& f, int32_t idx, bool air) {
	set_state(f, FS_ATTACK, 0);
	f.move = idx;
	f.mf = 1;
	f.connected = false;
	f.air_move = air;
	f.buf = 0;
	if (!air) f.vf = f.vs = 0;
}

int32_t pick_input(InputMask buf, InputMask held) {
	if ((buf & (IN_LP | IN_LK)) && (held & IN_LP) && (held & IN_LK)) return MI_THROW;
	if (buf & IN_RK) return MI_RK;
	if (buf & IN_LK) return MI_LK;
	if (buf & IN_RP) return MI_RP;
	if (buf & IN_LP) return MI_LP;
	return -1;
}

int32_t find_move(const FighterDef& fd, int32_t ctx, int32_t input) {
	int32_t m = fd.move_table[ctx][input];
	if (m < 0 && input == MI_THROW) m = fd.move_table[ctx][MI_LP];
	if (m < 0 && ctx != CTX_JUMP && ctx != CTX_STAND) m = fd.move_table[CTX_STAND][input == MI_THROW ? MI_LP : input];
	return m;
}

/** Tries to start a move from the buffered buttons; true when one started. */
bool try_attack(FighterState& f, const FighterDef& fd) {
	if (!(f.buf & IN_BUTTONS)) return false;
	const int32_t input = pick_input(f.buf, f.held);
	if (input < 0) return false;
	int32_t ctx = CTX_STAND;
	bool air = false;
	if (f.state == FS_JUMP) {
		if (f.used_air) return false;
		ctx = CTX_JUMP;
		air = true;
	} else if (input == MI_THROW) {
		ctx = CTX_THROW;
	} else if (f.held & IN_DOWN) {
		ctx = CTX_CROUCH;
	} else if (f.state == FS_DASH) {
		ctx = CTX_DASH;
	} else if (f.state == FS_SIDESTEP) {
		ctx = CTX_SIDESTEP;
	}
	int32_t m = find_move(fd, ctx, input);
	if (air && m < 0) return false;
	if (m < 0) return false;
	start_move(f, m, air);
	if (air) f.used_air = true;
	return true;
}

/** Cancels into a follow-up move inside a cancel window of a move that connected. */
bool try_cancel(FighterState& f, const FighterDef& fd) {
	if (!f.connected || !(f.buf & IN_BUTTONS)) return false;
	const MoveDef& m = fd.moves[f.move];
	const int32_t input = pick_input(f.buf, f.held);
	for (int32_t c = 0; c < m.ncancel; ++c) {
		if (f.mf < m.cancel[c].from || f.mf > m.cancel[c].to) continue;
		for (int32_t k = 0; k < m.cancel[c].n; ++k) {
			const int32_t into = m.cancel[c].into[k];
			if (fd.moves[into].input == input) {
				start_move(f, into, false);
				return true;
			}
		}
	}
	return false;
}

void start_jump(FighterState& f, const FighterDef& fd) {
	set_state(f, FS_JUMP, 0);
	f.vy = fd.jump_vy;
	f.vs = 0;
	f.vf = (f.held & IN_FORWARD) ? fd.jump_vx : ((f.held & IN_BACK) ? -fd.jump_vx : 0);
	f.used_air = false;
	f.up_hold = 0;
}

/** Stand and crouch: walking, crouching, dashes, sidesteps, jumps. */
void neutral_input(FighterState& f, const FighterDef& fd, InputMask pressed, frame t) {
	const InputMask in = f.held;
	if (in & IN_UP) {
		if (++f.up_hold > TAP_FRAMES) {
			start_jump(f, fd);
			return;
		}
	} else {
		if (f.up_hold > 0 && f.up_hold <= TAP_FRAMES) {
			f.up_hold = 0;
			set_state(f, FS_SIDESTEP, fd.sidestep_frames);
			f.sdir = 1;
			f.vf = 0;
			return;
		}
		f.up_hold = 0;
	}
	if (in & IN_DOWN) {
		++f.down_hold;
		if (f.state != FS_CROUCH) set_state(f, FS_CROUCH, 0);
		f.vf = 0;
		return;
	}
	if (f.down_hold > 0 && f.down_hold <= TAP_FRAMES) {
		f.down_hold = 0;
		set_state(f, FS_SIDESTEP, fd.sidestep_frames);
		f.sdir = -1;
		f.vf = 0;
		return;
	}
	f.down_hold = 0;
	if (f.state != FS_STAND) set_state(f, FS_STAND, 0);
	if (pressed & IN_FORWARD) {
		if (t - f.last_fwd <= DOUBLE_TAP_FRAMES) {
			set_state(f, FS_DASH, fd.dash_frames);
			f.last_fwd = -100;
			return;
		}
		f.last_fwd = t;
	}
	if (pressed & IN_BACK) {
		if (t - f.last_back <= DOUBLE_TAP_FRAMES) {
			set_state(f, FS_BACKDASH, fd.backdash_frames);
			f.last_back = -100;
			return;
		}
		f.last_back = t;
	}
	f.vf = (in & IN_FORWARD) ? fd.walk_fwd : ((in & IN_BACK) ? -fd.walk_back : 0);
	f.vs = 0;
}

bool pressed_throw_pair(InputMask pressed, InputMask held) {
	return (pressed & (IN_LP | IN_LK)) && (held & IN_LP) && (held & IN_LK);
}

/** Per-fighter part of a step: input, state timers, transitions, velocities. Positions move in physics(). */
void tick(MatchState& s, const GameData& d, int32_t i, InputMask in) {
	FighterState& f = s.f[i];
	FighterState& o = s.f[1 - i];
	const FighterDef& fd = fdef(d, f);
	const InputMask pressed = static_cast<InputMask>(in & ~f.prev);
	f.prev = in;
	f.held = in;
	if (pressed & IN_BUTTONS) {
		f.buf = static_cast<InputMask>(f.buf | (pressed & IN_BUTTONS));
		f.buf_age = 0;
	} else if (++f.buf_age > BUFFER_FRAMES) {
		f.buf = 0;
	}
	if (f.freeze > 0) {
		--f.freeze;
		return;
	}
	++f.sf;
	switch (f.state) {
	case FS_STAND:
	case FS_CROUCH:
		if (!try_attack(f, fd)) neutral_input(f, fd, pressed, s.t);
		break;
	case FS_DASH:
		if (f.sf > f.slen) to_neutral(f);
		else if (try_attack(f, fd)) break;
		else f.vf = burst(fd.dash_mm, f.slen, f.sf);
		if (neutral(f)) neutral_input(f, fd, pressed, s.t);
		break;
	case FS_BACKDASH:
		if (f.sf > f.slen) {
			to_neutral(f);
			neutral_input(f, fd, pressed, s.t);
		} else {
			f.vf = -burst(fd.backdash_mm, f.slen, f.sf);
		}
		break;
	case FS_SIDESTEP:
		if (f.sf > f.slen) {
			to_neutral(f);
			if (!try_attack(f, fd)) neutral_input(f, fd, pressed, s.t);
		} else if (f.sf >= 6 && try_attack(f, fd)) {
			break;
		} else {
			f.vs = f.sdir * burst(fd.sidestep_mm, f.slen, f.sf);
		}
		break;
	case FS_JUMP:
		try_attack(f, fd);
		break;
	case FS_LAND:
	case FS_RECOVER:
	case FS_HITSTUN:
	case FS_BLOCKSTUN:
	case FS_GETUP:
	case FS_THROWING:
		f.vf = f.vs = 0;
		if (f.sf > f.slen) {
			to_neutral(f);
			if (!try_attack(f, fd)) neutral_input(f, fd, pressed, s.t);
		}
		break;
	case FS_ROLL:
		if (f.sf > f.slen) {
			to_neutral(f);
			if (!try_attack(f, fd)) neutral_input(f, fd, pressed, s.t);
		} else {
			f.vf = f.sdir * burst(ROLL_MM, f.slen, f.sf);
		}
		break;
	case FS_ATTACK: {
		++f.mf;
		const MoveDef& m = fd.moves[f.move];
		if (try_cancel(f, fd)) break;
		if (f.mf > m.total) {
			if (f.air_move && f.y > 0) {
				set_state(f, FS_JUMP, 0); // falls the rest of the jump without a second attack
			} else {
				to_neutral(f);
				if (!try_attack(f, fd)) neutral_input(f, fd, pressed, s.t);
			}
		} else if (f.mf < m.startup && m.tracks != TR_NONE) {
			const int64_t dx = o.x - f.x, dz = o.z - f.z;
			const int64_t side = -static_cast<int64_t>(f.fz) * dx + static_cast<int64_t>(f.fx) * dz; // > 0: opponent on my left
			if ((side > 0 && (m.tracks & TR_LEFT)) || (side < 0 && (m.tracks & TR_RIGHT))) face(f, o);
		}
		break;
	}
	case FS_AIR:
		break; // physics lands it
	case FS_DOWN:
		f.vf = 0;
		if (f.sf >= DOWN_MIN && (in & (IN_FORWARD | IN_BACK))) {
			set_state(f, FS_ROLL, ROLL_FRAMES);
			f.sdir = (in & IN_FORWARD) ? 1 : -1;
		} else if ((f.sf >= DOWN_MIN && (in & (IN_UP | IN_BUTTONS))) || f.sf >= DOWN_MAX) {
			set_state(f, FS_GETUP, GETUP_FRAMES);
		}
		break;
	case FS_THROWN: {
		const MoveDef* m = cur_move(d, o);
		if (f.sf <= f.slen && pressed_throw_pair(pressed, in) && o.state == FS_THROWING) {
			f.event = EV_BREAK; // resolved after both ticks, so the order of the players does not matter
		} else if (f.sf > f.slen) {
			const int32_t dmg = m ? m->damage : 0;
			f.health = imax(0, f.health - dmg);
			set_state(f, FS_AIR, 0);
			f.vy = 16;
			f.vf = -10;
			++o.n_throws;
			o.connected = true;
		}
		break;
	}
	case FS_KO:
	default:
		break;
	}
}

/** Moves a fighter by its velocities, gravity and pushback; lands airborne fighters. */
void physics(FighterState& f, const FighterDef& fd, mm& pushed) {
	pushed = 0;
	if (f.freeze > 0) return;
	if (f.push > 0) {
		pushed = imax(1, (f.push + 2) / 3);
		f.push -= pushed;
		move_local(f, -pushed, 0);
	}
	if (f.state == FS_STAND || f.state == FS_CROUCH || f.state == FS_DASH || f.state == FS_BACKDASH || f.state == FS_SIDESTEP ||
		f.state == FS_JUMP || f.state == FS_AIR || f.state == FS_ROLL || (f.state == FS_ATTACK && f.air_move)) {
		move_local(f, f.vf, f.vs);
	}
	const bool airborne = f.state == FS_JUMP || f.state == FS_AIR || (f.state == FS_ATTACK && f.air_move);
	if (!airborne) {
		f.y = 0;
		f.vy = 0;
		return;
	}
	f.y += f.vy;
	int32_t g = fd.gravity;
	if (f.state == FS_AIR) g = fd.juggle_gravity + f.juggle / 2;
	f.vy -= g;
	if (f.y <= 0 && f.vy < 0) {
		f.y = 0;
		f.vy = 0;
		f.vf = f.vs = 0;
		if (f.state == FS_AIR) {
			set_state(f, f.health == 0 ? FS_KO : FS_DOWN, 0);
		} else {
			set_state(f, FS_LAND, f.state == FS_ATTACK ? LAND_FRAMES + 4 : LAND_FRAMES);
		}
	}
}

/** Keeps both inside the arena and apart; pushback that hits the edge moves the attacker instead. */
void separate(MatchState& s, const GameData& d, const mm pushed[2]) {
	FighterState& a = s.f[0];
	FighterState& b = s.f[1];
	const int64_t gap = fdef(d, a).push_front + fdef(d, b).push_front;
	for (int32_t i = 0; i < 2; ++i) {
		const mm lost = clamp_arena(s.f[i]);
		if (lost > 0 && pushed[i] > 0) move_local(s.f[1 - i], -imin(lost, pushed[i]), 0);
	}
	for (int32_t pass = 0; pass < 3; ++pass) {
		clamp_arena(a);
		clamp_arena(b);
		int64_t dx = b.x - a.x, dz = b.z - a.z;
		int64_t dist = isqrt(dx * dx + dz * dz);
		if (dist >= gap) break;
		if (dist == 0) {
			dx = a.fx;
			dz = a.fz;
			dist = UNIT;
		}
		const int64_t need = (gap - dist + 3) & ~int64_t(1); // even: both move the same, the sides stay symmetric
		const int64_t pa = need / 2, pb = need - pa;
		a.x -= static_cast<mm>(dx * pa / dist);
		a.z -= static_cast<mm>(dz * pa / dist);
		b.x += static_cast<mm>(dx * pb / dist);
		b.z += static_cast<mm>(dz * pb / dist);
	}
	clamp_arena(a);
	clamp_arena(b);
	int64_t dx = b.x - a.x, dz = b.z - a.z;
	if (dx * dx + dz * dz < gap * gap) {
		// both pinned at the edge: put b straight inwards from a, which is always inside the circle
		const int64_t r = isqrt(static_cast<int64_t>(a.x) * a.x + static_cast<int64_t>(a.z) * a.z);
		const int64_t ux = r > 0 ? -a.x * UNIT / r : UNIT, uz = r > 0 ? -a.z * UNIT / r : 0;
		b.x = static_cast<mm>(a.x + ux * (gap + 2) / UNIT);
		b.z = static_cast<mm>(a.z + uz * (gap + 2) / UNIT);
		dx = b.x - a.x;
		dz = b.z - a.z;
		if (dx * dx + dz * dz < gap * gap) b.x += static_cast<mm>(ux >= 0 ? 4 : -4);
	}
}

bool refaces(int32_t st) {
	switch (st) {
	case FS_STAND: case FS_CROUCH: case FS_HITSTUN: case FS_BLOCKSTUN: case FS_LAND: case FS_DASH: case FS_BACKDASH:
	case FS_GETUP: case FS_ROLL: case FS_DOWN: case FS_RECOVER:
		return true;
	default:
		return false;
	}
}

bool airborne(const FighterState& f) {
	return f.state == FS_JUMP || f.state == FS_AIR || (f.state == FS_ATTACK && f.air_move) || f.y > 0;
}

bool touches(const MatchState& s, const GameData& d, int32_t i, const HitDef& h) {
	const FighterState& a = s.f[i];
	const FighterState& v = s.f[1 - i];
	const FighterDef& ad = fdef(d, a);
	const FighterDef& vd = fdef(d, v);
	const MoveDef& m = ad.moves[a.move];
	const Local bone = ad.pose[m.ctx][h.bone];
	const V3 p = to_world(a, bone);
	const V3 q = to_world(a, Local{bone.f + h.len, bone.u, bone.s});
	const int32_t st = stance_of(s, d, 1 - i);
	for (int32_t c = 0; c < vd.nbody[st]; ++c) {
		const CapsuleDef& cap = vd.body[st][c];
		const int64_t r = h.r + cap.r;
		if (seg_dist2(p, q, to_world(v, cap.a), to_world(v, cap.b)) <= r * r) return true;
	}
	return false;
}

bool throwable(const MatchState& s, const GameData& d, int32_t i) {
	const FighterState& f = s.f[i];
	if (stance_of(s, d, i) != ST_STAND || airborne(f)) return false;
	switch (f.state) {
	case FS_STAND: case FS_DASH: case FS_BACKDASH: case FS_SIDESTEP: case FS_ATTACK: case FS_LAND: case FS_RECOVER:
		return true;
	default:
		return false;
	}
}

bool blocks(const MatchState& s, const GameData& d, int32_t i, int32_t level) {
	const FighterState& f = s.f[i];
	if (level == LV_THROW) return false;
	bool crouching = false;
	if (f.state == FS_BLOCKSTUN) {
		crouching = f.crouch_block;
	} else if (neutral(f) && (f.held & (IN_BACK | IN_BLOCK)) && !(f.held & IN_FORWARD)) {
		crouching = stance_of(s, d, i) == ST_CROUCH;
	} else {
		return false;
	}
	return crouching ? level != LV_MID : level != LV_LOW;
}

enum HitKind { HK_NONE, HK_HIT, HK_BLOCK, HK_THROW };

HitKind detect(const MatchState& s, const GameData& d, int32_t i, bool& counter) {
	counter = false;
	const FighterState& a = s.f[i];
	const FighterState& v = s.f[1 - i];
	if (a.state != FS_ATTACK || a.connected || a.freeze > 0 || invulnerable(v)) return HK_NONE;
	const MoveDef& m = fdef(d, a).moves[a.move];
	bool touch = false;
	for (int32_t h = 0; h < m.nhit && !touch; ++h) {
		if (a.mf >= m.hit[h].f0 && a.mf <= m.hit[h].f1) touch = touches(s, d, i, m.hit[h]);
	}
	if (!touch) return HK_NONE;
	if (m.level == LV_THROW) return throwable(s, d, 1 - i) ? HK_THROW : HK_NONE;
	if (blocks(s, d, 1 - i, m.level)) return HK_BLOCK;
	if (v.state == FS_ATTACK) {
		const MoveDef& vm = fdef(d, v).moves[v.move];
		counter = v.mf <= vm.startup + vm.active - 1;
	}
	return HK_HIT;
}

int32_t combo_scale(int32_t n) { return COMBO_SCALE[imin(n, COMBO_SCALE_N - 1)]; }

void apply_hit(MatchState& s, const GameData& d, int32_t i, int32_t mi, bool counter) {
	FighterState& a = s.f[i];
	FighterState& v = s.f[1 - i];
	const MoveDef& m = fdef(d, a).moves[mi];
	const FighterDef& vd = fdef(d, v);
	const bool was_air = airborne(v);
	const bool juggled = v.state == FS_AIR;
	int32_t dmg = m.damage;
	if (counter && v.combo_hits == 0) dmg = dmg * COUNTER_PCT / 100;
	dmg = imax(1, dmg * combo_scale(v.combo_hits) / 100);
	v.health = imax(0, v.health - dmg);
	++v.combo_hits;
	v.combo_dmg += dmg;
	a.max_combo = imax(a.max_combo, v.combo_hits);
	a.connected = true;
	++a.n_hits;
	if (counter) ++a.n_counters;
	a.freeze = v.freeze = m.hitstop;
	v.push = m.pushback * 100 / vd.weight;
	int32_t re = m.reaction;
	frame extra = 0;
	if (counter) {
		if (m.counter == CO_LAUNCH) re = RE_LAUNCH;
		else if (m.counter == CO_KNOCKDOWN && re != RE_LAUNCH) re = RE_KNOCKDOWN;
		else if (m.counter == CO_STAGGER) extra = STAGGER_FRAMES;
	}
	v.event = counter ? EV_COUNTER : EV_HIT;
	if (juggled || was_air || re == RE_LAUNCH || re == RE_KNOCKDOWN) {
		mm vy = 14;
		if (juggled) {
			++v.juggle;
			vy = v.juggle >= JUGGLE_MAX ? 0 : imax(6, (re == RE_LAUNCH ? vd.launch_vy * 2 / 3 : 26) - 4 * v.juggle);
		} else if (re == RE_LAUNCH) {
			vy = vd.launch_vy;
			++a.n_launches;
			v.event = EV_LAUNCH;
		} else if (re == RE_KNOCKDOWN) {
			vy = 16;
		}
		if (juggled || was_air) v.push /= 4; // an airborne body is carried, not shoved: follow-ups stay in reach
		set_state(v, FS_AIR, 0);
		v.y = imax(v.y, 1);
		v.vy = vy;
		v.vf = -2; // a slow drift away: follow-ups stay possible
		v.vs = 0;
	} else {
		set_state(v, FS_HITSTUN, m.hitstun + extra);
		v.vf = v.vs = 0;
	}
	if (v.health == 0 && v.state != FS_AIR) set_state(v, FS_KO, 0);
}

void apply_block(MatchState& s, const GameData& d, int32_t i, int32_t mi) {
	FighterState& a = s.f[i];
	FighterState& v = s.f[1 - i];
	const MoveDef& m = fdef(d, a).moves[mi];
	const bool crouching = v.state == FS_BLOCKSTUN ? v.crouch_block : stance_of(s, d, 1 - i) == ST_CROUCH;
	set_state(v, FS_BLOCKSTUN, m.blockstun);
	v.crouch_block = crouching;
	v.vf = v.vs = 0;
	v.push = m.pushback * 100 / fdef(d, v).weight;
	a.connected = true;
	a.freeze = v.freeze = m.hitstop;
	++a.n_blocked;
	v.event = EV_BLOCK;
}

void apply_throw(MatchState& s, const GameData& d, int32_t i, int32_t mi) {
	FighterState& a = s.f[i];
	FighterState& v = s.f[1 - i];
	const MoveDef& m = fdef(d, a).moves[mi];
	set_state(a, FS_THROWING, m.break_window + THROW_ANIM);
	a.move = mi;
	a.connected = true;
	set_state(v, FS_THROWN, m.break_window);
	a.vf = a.vs = v.vf = v.vs = 0;
	v.push = 0;
	v.event = EV_THROWN;
}

void end_round(MatchState& s, int32_t w) {
	s.round_winner = w;
	if (w == 0 || w == 2) ++s.f[0].wins;
	if (w == 1 || w == 2) ++s.f[1].wins;
	const int32_t a = s.f[0].wins, b = s.f[1].wins;
	if ((a >= WINS_NEEDED || b >= WINS_NEEDED) && a != b) s.winner = a > b ? 0 : 1;
	else if (s.round >= MAX_ROUNDS) s.winner = 2;
	else s.pause = ROUND_PAUSE;
}

} // namespace

const char* state_name(int32_t st) {
	static const char* const names[FS_COUNT] = {"stand", "crouch", "dash", "backdash", "sidestep", "jump", "land", "attack",
		"hitstun", "blockstun", "air", "down", "getup", "roll", "thrown", "throwing", "recover", "ko"};
	return st >= 0 && st < FS_COUNT ? names[st] : "?";
}

int32_t stance_of(const MatchState& s, const GameData& d, int32_t i) {
	const FighterState& f = s.f[i];
	switch (f.state) {
	case FS_CROUCH: return ST_CROUCH;
	case FS_BLOCKSTUN: return f.crouch_block ? ST_CROUCH : ST_STAND;
	case FS_JUMP: case FS_AIR: return ST_AIR;
	case FS_DOWN: case FS_GETUP: case FS_ROLL: case FS_KO: return ST_DOWN;
	case FS_ATTACK: {
		const MoveDef& m = d.fighters[f.def].moves[f.move];
		if (f.air_move) return ST_AIR;
		return m.ctx == CTX_CROUCH ? ST_CROUCH : ST_STAND;
	}
	default: return f.y > 0 ? ST_AIR : ST_STAND;
	}
}

bool invulnerable(const FighterState& f) {
	switch (f.state) {
	case FS_DOWN: case FS_THROWN: case FS_THROWING: case FS_KO: return true;
	case FS_GETUP: case FS_ROLL: return f.sf <= f.slen - GETUP_VULNERABLE;
	default: return false;
	}
}

bool actionable(const FighterState& f) { return f.freeze == 0 && (f.state == FS_STAND || f.state == FS_CROUCH); }

mm distance(const MatchState& s) {
	const int64_t dx = s.f[1].x - s.f[0].x, dz = s.f[1].z - s.f[0].z;
	return static_cast<mm>(isqrt(dx * dx + dz * dz));
}

frame frames_to_act(const MatchState& s, const GameData& d, int32_t i) {
	const FighterState& f = s.f[i];
	frame left = 0;
	switch (f.state) {
	case FS_STAND: case FS_CROUCH: left = 0; break;
	case FS_ATTACK: left = d.fighters[f.def].moves[f.move].total - f.mf + 1; break;
	case FS_JUMP: case FS_AIR: left = 30; break;
	case FS_DOWN: left = DOWN_MIN + GETUP_FRAMES; break;
	case FS_KO: left = 9999; break;
	default: left = imax(0, f.slen - f.sf + 1); break;
	}
	return left + f.freeze;
}

bool capsules_touch(const MatchState& s, const GameData& d, int32_t i, frame mf) {
	const FighterState& a = s.f[i];
	if (a.move < 0) return false;
	const MoveDef& m = d.fighters[a.def].moves[a.move];
	for (int32_t h = 0; h < m.nhit; ++h) {
		if (mf >= m.hit[h].f0 && mf <= m.hit[h].f1 && touches(s, d, i, m.hit[h])) return true;
	}
	return false;
}

void place(MatchState& s, mm gap) {
	s.f[0].x = -gap / 2;
	s.f[1].x = gap - gap / 2;
	s.f[0].z = s.f[1].z = 0;
	s.f[0].fx = UNIT;
	s.f[1].fx = -UNIT;
	s.f[0].fz = s.f[1].fz = 0;
}

void reset_round(MatchState& s, const GameData& d) {
	for (FighterState& f : s.f) {
		FighterState n;
		n.def = f.def;
		n.wins = f.wins;
		n.n_hits = f.n_hits;
		n.n_blocked = f.n_blocked;
		n.n_counters = f.n_counters;
		n.n_throws = f.n_throws;
		n.n_breaks = f.n_breaks;
		n.n_launches = f.n_launches;
		n.max_combo = f.max_combo;
		n.prev = f.prev;
		n.health = d.fighters[f.def].health;
		f = n;
	}
	place(s, START_GAP);
	s.round_t = 0;
}

MatchState start_match(const GameData& d, int32_t p1, int32_t p2) {
	MatchState s;
	s.f[0].def = p1;
	s.f[1].def = p2;
	reset_round(s, d);
	return s;
}

void step(MatchState& s, const GameData& d, InputMask p1, InputMask p2) {
	if (s.winner >= 0) return;
	++s.t;
	// an event lives for one frame: also during the pause after a KO, or the engine sees the last hit every frame
	s.f[0].event = s.f[1].event = EV_NONE;
	if (s.pause > 0) {
		if (--s.pause == 0) {
			++s.round;
			reset_round(s, d);
		}
		s.f[0].prev = p1;
		s.f[1].prev = p2;
		return;
	}
	++s.round_t;
	// both fighters act on the state before either moves: no advantage for player 1
	tick(s, d, 0, p1);
	tick(s, d, 1, p2);
	for (int32_t i = 0; i < 2; ++i) {
		FighterState& f = s.f[i];
		if (f.state == FS_THROWN && f.event == EV_BREAK) {
			for (FighterState& g : s.f) {
				set_state(g, FS_RECOVER, BREAK_RECOVER);
				g.push = BREAK_PUSH;
				g.event = EV_BREAK;
			}
			++f.n_breaks;
		}
	}
	mm pushed[2];
	physics(s.f[0], fdef(d, s.f[0]), pushed[0]);
	physics(s.f[1], fdef(d, s.f[1]), pushed[1]);
	separate(s, d, pushed);
	for (int32_t i = 0; i < 2; ++i) {
		if (refaces(s.f[i].state)) face(s.f[i], s.f[1 - i]);
	}
	bool counter[2];
	HitKind hk[2] = {detect(s, d, 0, counter[0]), detect(s, d, 1, counter[1])};
	for (int32_t i = 0; i < 2; ++i) {
		// a throw loses to a strike on the same frame; two throws break each other
		if (hk[i] == HK_THROW && (hk[1 - i] == HK_HIT || hk[1 - i] == HK_BLOCK || hk[1 - i] == HK_THROW)) {
			if (hk[1 - i] == HK_THROW) {
				for (FighterState& f : s.f) {
					set_state(f, FS_RECOVER, BREAK_RECOVER);
					f.push = BREAK_PUSH;
					f.event = EV_BREAK;
				}
				hk[0] = hk[1] = HK_NONE;
				break;
			}
			hk[i] = HK_NONE;
		}
	}
	// both results come from the same snapshot: remember the moves before the first one changes the states
	const int32_t mi[2] = {s.f[0].move, s.f[1].move};
	for (int32_t i = 0; i < 2; ++i) {
		if (hk[i] == HK_HIT) apply_hit(s, d, i, mi[i], counter[i]);
		else if (hk[i] == HK_BLOCK) apply_block(s, d, i, mi[i]);
		else if (hk[i] == HK_THROW) apply_throw(s, d, i, mi[i]);
	}
	const bool ko0 = s.f[0].health == 0, ko1 = s.f[1].health == 0;
	if (ko0 || ko1) {
		end_round(s, ko0 && ko1 ? 2 : (ko1 ? 0 : 1));
	} else if (s.round_t >= ROUND_FRAMES) {
		++s.timeouts;
		// health as a share of each fighter's maximum: the fighters have different health
		const int64_t h0 = static_cast<int64_t>(s.f[0].health) * fdef(d, s.f[1]).health;
		const int64_t h1 = static_cast<int64_t>(s.f[1].health) * fdef(d, s.f[0]).health;
		end_round(s, h0 == h1 ? 2 : (h0 > h1 ? 0 : 1));
	}
}

uint64_t state_hash(const MatchState& s) {
	Hasher h;
	h.add_signed(s.t);
	h.add_signed(s.round_t);
	h.add_signed(s.round);
	h.add_signed(s.pause);
	h.add_signed(s.winner);
	h.add_signed(s.round_winner);
	h.add_signed(s.timeouts);
	for (const FighterState& f : s.f) {
		const int64_t v[] = {f.def, f.x, f.z, f.y, f.fx, f.fz, f.state, f.sf, f.slen, f.sdir, f.move, f.mf, f.connected, f.air_move,
			f.used_air, f.crouch_block, f.vf, f.vs, f.vy, f.health, f.freeze, f.push, f.combo_hits, f.combo_dmg, f.juggle, f.held,
			f.prev, f.buf, f.buf_age, f.up_hold, f.down_hold, f.last_fwd, f.last_back, f.event, f.wins, f.n_hits, f.n_blocked,
			f.n_counters, f.n_throws, f.n_breaks, f.n_launches, f.max_combo};
		for (const int64_t x : v) h.add_signed(x);
	}
	return h.h;
}

void compute_reach(GameData& d) {
	for (int32_t a = 0; a < d.nfighters; ++a) {
		FighterDef& ad = d.fighters[a];
		for (int32_t m = 0; m < ad.nmoves; ++m) {
			for (int32_t b = 0; b < d.nfighters; ++b) {
				for (int32_t st = 0; st < 2; ++st) {
					MatchState s;
					s.f[0].def = a;
					s.f[1].def = b;
					s.f[0].state = FS_ATTACK;
					s.f[0].move = m;
					s.f[0].air_move = ad.moves[m].ctx == CTX_JUMP;
					s.f[0].y = s.f[0].air_move ? 250 : 0;
					s.f[1].state = st == 0 ? FS_STAND : FS_CROUCH;
					mm best = 0;
					for (mm gap = 4000; gap > 0 && best == 0; gap -= 10) {
						place(s, gap);
						for (frame f = 1; f <= ad.moves[m].total && best == 0; ++f) {
							if (capsules_touch(s, d, 0, f)) best = gap;
						}
					}
					ad.reach[m][b][st] = best;
				}
			}
		}
	}
}

} // namespace bestia
