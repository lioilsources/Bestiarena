#pragma STDC FP_CONTRACT OFF
#include "BestiaSim/Ai.h"

namespace bestia {

namespace {

InputMask button_of(int32_t input) {
	switch (input) {
	case MI_LP: return IN_LP;
	case MI_RP: return IN_RP;
	case MI_LK: return IN_LK;
	case MI_RK: return IN_RK;
	default: return static_cast<InputMask>(IN_LP | IN_LK);
	}
}

/** The mask that starts a move from standing (crouch moves hold down). */
InputMask move_mask(const MoveDef& m) {
	InputMask b = button_of(m.input);
	if (m.ctx == CTX_CROUCH) b = static_cast<InputMask>(b | IN_DOWN);
	return b;
}

bool ground_move(const MoveDef& m) { return m.ctx == CTX_STAND || m.ctx == CTX_CROUCH || m.ctx == CTX_THROW; }

Obs observe(const MatchState& s, int32_t who) {
	const FighterState& o = s.f[who];
	Obs ob;
	ob.state = o.state;
	ob.move = o.state == FS_ATTACK ? o.move : -1;
	ob.mf = o.mf;
	ob.move_start = o.state == FS_ATTACK ? s.t - o.mf + 1 : -1;
	ob.dist = distance(s);
	ob.air = o.state == FS_AIR || o.state == FS_JUMP || o.y > 0;
	ob.to_act = 0;
	return ob;
}

void plan_push(Controller& c, InputMask m) {
	if (c.plan_len < PLAN_MAX) c.plan[c.plan_len++] = m;
}

InputMask plan_next(Controller& c) {
	const InputMask m = c.plan[c.plan_pos++];
	if (c.plan_pos >= c.plan_len) c.plan_pos = c.plan_len = 0;
	return m;
}

/** Presses a mask on a fresh edge: if the buttons are still held from the last frame, releases them first. */
InputMask press(Controller& c, InputMask m) {
	c.plan_len = c.plan_pos = 0;
	if (c.last & m & IN_BUTTONS) plan_push(c, static_cast<InputMask>(c.last & ~IN_BUTTONS & ~IN_DOWN));
	plan_push(c, m);
	return plan_next(c);
}

InputMask sidestep(Controller& c, bool up) {
	c.plan_len = c.plan_pos = 0;
	const InputMask dir = up ? IN_UP : IN_DOWN;
	if (c.last & (IN_UP | IN_DOWN)) plan_push(c, 0);
	plan_push(c, dir);
	plan_push(c, dir);
	plan_push(c, 0);
	return plan_next(c);
}

InputMask double_tap(Controller& c, InputMask dir) {
	c.plan_len = c.plan_pos = 0;
	plan_push(c, 0);
	plan_push(c, dir);
	plan_push(c, 0);
	plan_push(c, dir);
	plan_push(c, dir);
	return plan_next(c);
}

const MoveDef& move_of(const GameData& d, const FighterState& f, int32_t m) { return d.fighters[f.def].moves[m]; }

/** The power move of a fighter (hold RP or RK), -1 when it has none. */
int32_t power_move(const GameData& d, const FighterState& me) {
	const FighterDef& fd = d.fighters[me.def];
	for (int32_t m = 0; m < fd.nmoves; ++m) {
		if (fd.moves[m].ctx == CTX_POWER) return m;
	}
	return -1;
}

/** Frames from the press to the first active frame of the power move. */
frame power_startup(const GameData& d, const FighterState& me, int32_t pm) { return POWER_HOLD - 1 + move_of(d, me, pm).startup; }

/** Holds the power move's button long enough for it to come out. */
InputMask hold_power(Controller& c, const GameData& d, const FighterState& me, int32_t pm) {
	c.plan_len = c.plan_pos = 0;
	const InputMask b = button_of(move_of(d, me, pm).input);
	if (c.last & b) plan_push(c, 0);
	for (frame k = 0; k <= POWER_HOLD && c.plan_len < PLAN_MAX; ++k) plan_push(c, b);
	return plan_next(c);
}

/** A move of a context (dash, sidestep, wakeup) that reaches the opponent lying (stance 2) or standing; -1 when none. */
int32_t ctx_move(Controller& c, const GameData& d, const FighterState& me, const FighterState& op, mm dist, int32_t ctx, int32_t stance) {
	const FighterDef& fd = d.fighters[me.def];
	int32_t cand[MAX_MOVES];
	int32_t n = 0;
	for (int32_t m = 0; m < fd.nmoves; ++m) {
		const MoveDef& mv = fd.moves[m];
		if (ctx >= 0 && mv.ctx != ctx) continue;
		if (ctx < 0 && !mv.ground) continue;
		if (stance >= 0 && fd.reach[m][op.def][stance] + mv.reach_assist < dist) continue;
		cand[n++] = m;
	}
	return n > 0 ? cand[c.rng.below(n)] : -1;
}

mm reach(const GameData& d, const FighterState& me, int32_t m, const FighterState& op, bool crouch) {
	return d.fighters[me.def].reach[m][op.def][crouch ? 1 : 0];
}

/** Frames until the opponent can act, from the delayed view, minus the delay already passed. */
frame opp_left(const GameData& d, const FighterState& op, const Obs& ov, frame delay) {
	frame left = 0;
	if (ov.state == FS_ATTACK && ov.move >= 0) left = move_of(d, op, ov.move).total - ov.mf + 1;
	else return 0;
	return left - delay;
}

/** Best move that is fast enough and reaches; prefers damage, then launchers. -1 when none. */
int32_t pick_punish(const GameData& d, const FighterState& me, const FighterState& op, mm dist, frame left) {
	const FighterDef& fd = d.fighters[me.def];
	int32_t best = -1, best_score = -1;
	for (int32_t m = 0; m < fd.nmoves; ++m) {
		const MoveDef& mv = fd.moves[m];
		if (!ground_move(mv) || mv.level == LV_THROW || mv.startup > left) continue;
		if (reach(d, me, m, op, false) < dist) continue;
		const int32_t score = mv.damage * 10 + (mv.reaction == RE_LAUNCH ? 150 : 0);
		if (score > best_score) {
			best_score = score;
			best = m;
		}
	}
	return best;
}

int32_t fastest_reaching(const GameData& d, const FighterState& me, const FighterState& op, mm dist) {
	const FighterDef& fd = d.fighters[me.def];
	int32_t best = -1;
	for (int32_t m = 0; m < fd.nmoves; ++m) {
		const MoveDef& mv = fd.moves[m];
		if (!ground_move(mv) || mv.level == LV_THROW || reach(d, me, m, op, false) < dist) continue;
		if (best < 0 || mv.startup < fd.moves[best].startup) best = m;
	}
	return best;
}

/** Longest reach among the ground strikes: the distance the AI walks to. */
/** The distance the AI walks to: the reach of its fastest standing strike, so the quick answers are in range too. */
mm poke_range(const GameData& d, const FighterState& me, const FighterState& op) {
	const FighterDef& fd = d.fighters[me.def];
	int32_t best = -1;
	for (int32_t m = 0; m < fd.nmoves; ++m) {
		const MoveDef& mv = fd.moves[m];
		if (mv.ctx != CTX_STAND || reach(d, me, m, op, false) == 0) continue;
		if (best < 0 || mv.startup < fd.moves[best].startup) best = m;
	}
	return best < 0 ? 0 : reach(d, me, best, op, false);
}

/** A random move of a class that reaches: 0 any strike, LV_LOW lows, LV_THROW throws, -1 crouching moves. */
int32_t pick_move(Controller& c, const GameData& d, const FighterState& me, const FighterState& op, mm dist, int32_t want,
	frame max_startup = 999) {
	const FighterDef& fd = d.fighters[me.def];
	int32_t cand[MAX_MOVES];
	int32_t n = 0;
	for (int32_t m = 0; m < fd.nmoves; ++m) {
		const MoveDef& mv = fd.moves[m];
		if (!ground_move(mv)) continue;
		if (want == LV_LOW && mv.level != LV_LOW) continue;
		if (want == -1 && (mv.ctx != CTX_CROUCH || mv.level == LV_THROW)) continue;
		if (want == LV_THROW && mv.level != LV_THROW) continue;
		if (want == 0 && mv.level == LV_THROW) continue;
		if (reach(d, me, m, op, false) < dist || mv.startup > max_startup) continue;
		cand[n++] = m;
	}
	return n > 0 ? cand[c.rng.below(n)] : -1;
}

/** Guard against what the opponent is doing. stand is IN_BACK (walks away while guarding) or IN_BLOCK (holds the spot). */
/** The level of the opponent's move seen late, if that move can still hit now (its active frames are not over); else -1. */
int32_t coming_level(const GameData& d, const FighterState& op, const Obs& ov, frame delay) {
	if (ov.state != FS_ATTACK || ov.move < 0) return -1;
	const MoveDef& m = move_of(d, op, ov.move);
	return ov.mf + delay <= m.startup + m.active - 1 ? m.level : -1;
}

/** Guard against what the opponent is doing. stand is IN_BACK (walks away while guarding) or IN_BLOCK (holds the spot).
 *  delay: how late the view is; a low seen late that is over by now does not make the guard crouch into the next mid. */
InputMask guard(const GameData& d, const FighterState& op, const Obs& ov, InputMask stand = IN_BACK, frame delay = -1) {
	const int32_t lv = delay < 0 ? (ov.state == FS_ATTACK && ov.move >= 0 ? move_of(d, op, ov.move).level : -1) : coming_level(d, op, ov, delay);
	if (lv == LV_LOW) return static_cast<InputMask>(IN_BACK | IN_DOWN);
	return stand;
}

/** Guard posture from memory: an opponent who mostly goes high (or throws) is met crouching, which ducks it. */
InputMask posture(const Controller& c, const AiDef& a, const GameData& d, const FighterState& op, const Obs& ov) {
	const int32_t lv = coming_level(d, op, ov, a.reaction);
	if (lv == LV_LOW) return static_cast<InputMask>(IN_BACK | IN_DOWN);
	if (lv == LV_MID) return IN_BLOCK;
	// a habit is guarded in advance at its level: a high ducked (it whiffs), a low guarded low, a mid standing
	if (c.expect >= 0) {
		const int32_t el = move_of(d, op, c.expect).level;
		if (el == LV_HIGH || el == LV_LOW) return static_cast<InputMask>(IN_BACK | IN_DOWN);
		if (el == LV_THROW) return IN_DOWN;
		return IN_BLOCK;
	}
	// the guard stands: it blocks highs and mids. Only an opponent who repeats one high move (memory of repetition,
	// plan ch. 1.3) is met crouching, which ducks it; against a mixed one a crouching guard just eats the mids
	if (a.adapt_pm > 0 && c.repeat_n >= 3 && c.repeat_move >= 0 && move_of(d, op, c.repeat_move).level != LV_MID &&
		move_of(d, op, c.repeat_move).level != LV_LOW) {
		return static_cast<InputMask>(IN_BACK | IN_DOWN);
	}
	// the AI guards on the spot with the block button: walking back would hand the opponent the ring
	return IN_BLOCK;
}

const Obs& delayed(const Controller& c, const MatchState& s, frame delay) {
	const frame t = s.t > delay ? s.t - delay : 0;
	return c.ring[t % OBS_RING];
}

InputMask ai(Controller& c, const MatchState& s, const GameData& d) {
	const FighterState& me = s.f[c.me];
	const FighterState& op = s.f[1 - c.me];
	const AiDef& a = d.ai[c.ai];
	const Obs& ov = delayed(c, s, a.reaction);
	if (op.event == EV_BLOCK) ++c.opp_blocked;
	if (op.event == EV_HIT || op.event == EV_COUNTER || op.event == EV_LAUNCH) ++c.opp_hit;
	// remember what levels the opponent attacks at (seen late, like everything about the opponent)
	if (ov.state == FS_ATTACK && ov.move >= 0 && ov.move_start != c.last_opp_start) {
		// memory of repetition: the third time a move comes among the opponent's last six it is known
		int32_t seen = 0;
		for (const int32_t m : c.recent) seen += m == ov.move ? 1 : 0;
		c.known = seen >= 2;
		c.read = false;
		c.recent[c.recent_pos] = ov.move;
		c.recent_pos = (c.recent_pos + 1) % 6;
		// a habit: the move just seen has come twice among the last six; it is expected next time
		c.expect = seen >= 1 && c.rng.chance(a.memory_pm) ? ov.move : -1;
		c.repeat_n = ov.move == c.repeat_move ? c.repeat_n + 1 : 1;
		c.repeat_move = ov.move;
		c.last_opp_start = ov.move_start;
		const int32_t lv = move_of(d, op, ov.move).level;
		for (int32_t& n : c.levels) n = n * 7 / 8;
		c.levels[lv == LV_MID ? 1 : (lv == LV_LOW ? 2 : 0)] += 8;
	}
	// what my own body feels is known at once; the frame data of the opponent's move is known from experience
	if ((me.event == EV_BLOCK || me.event == EV_HIT || me.event == EV_COUNTER) && op.state == FS_ATTACK) {
		const frame opp_rem = move_of(d, op, op.move).total - op.mf;
		const frame adv = opp_rem - me.slen; // > 0: the opponent is still busy when I can act
		c.punish_move = -1;
		bool guard_next = adv <= 0;
		const int32_t pm = power_move(d, me);
		if (me.event == EV_BLOCK && pm >= 0 && adv >= power_startup(d, me, pm) && reach(d, me, pm, op, false) + move_of(d, me, pm).reach_assist >= distance(s) &&
			c.rng.chance(a.power_pm)) {
			c.punish_move = pm; // a long recovery is punished with the power move
		} else if (me.event == EV_BLOCK && adv > 0 && (c.rng.chance(a.punish_pm) || (c.read && c.rng.chance(a.memory_pm)))) {
			c.punish_move = pick_punish(d, me, op, distance(s), adv);
			// nothing fast enough to punish: take the turn only with a move that beats the opponent's fastest answer
			if (c.punish_move < 0) {
				const int32_t mine = fastest_reaching(d, me, op, distance(s));
				const int32_t theirs = fastest_reaching(d, op, me, distance(s));
				if (mine >= 0 && (theirs < 0 || move_of(d, me, mine).startup < adv + move_of(d, op, theirs).startup)) c.punish_move = mine;
				else guard_next = true;
			}
		}
		if (guard_next && c.punish_move < 0 && c.rng.chance(a.block_pm)) c.guard_until = s.t + me.slen + me.freeze + imax(0, -adv) + 6;
	}
	if (c.punish_move >= 0 && (me.state == FS_BLOCKSTUN || actionable(me))) {
		if (frames_to_act(s, d, c.me) <= 2) {
			const int32_t m = c.punish_move;
			c.punish_move = -1;
			if (move_of(d, me, m).ctx == CTX_POWER) return hold_power(c, d, me, m);
			return press(c, move_mask(move_of(d, me, m)));
		}
		return IN_BACK;
	}
	const bool hurt = me.state == FS_HITSTUN || me.state == FS_AIR || me.state == FS_THROWN || me.state == FS_DOWN;
	if (c.plan_len > 0) {
		if (!hurt) return plan_next(c);
		c.plan_len = c.plan_pos = 0;
	}
	switch (me.state) {
	case FS_THROWN: {
		const frame inst = s.t - me.sf;
		if (c.throw_seen != inst) {
			c.throw_seen = inst;
			c.will_break = c.rng.chance(a.throw_break_pm);
		}
		if (c.will_break && me.sf >= imin(a.reaction / 2, me.slen - 2)) return press(c, static_cast<InputMask>(IN_LP | IN_LK));
		return 0;
	}
	case FS_DOWN: {
		const frame inst = s.t - me.sf;
		if (c.down_seen != inst) {
			c.down_seen = inst;
			const int32_t wu = ctx_move(c, d, me, op, 0, CTX_WAKEUP, -1);
			if (wu >= 0 && c.rng.chance(a.wakeup_pm)) c.hold = button_of(move_of(d, me, wu).input); // attack while getting up
			else c.hold = c.rng.chance(a.roll_pm) ? IN_BACK : (c.rng.chance(500) ? IN_LP : 0);
		}
		if (c.hold & IN_BUTTONS) return (c.last & c.hold) ? 0 : c.hold;
		return c.hold;
	}
	case FS_ATTACK: {
		const MoveDef& m = move_of(d, me, me.move);
		const frame inst = s.t - me.mf + 1;
		if (me.connected && m.ncancel > 0) {
			if (c.chain_for != inst) {
				c.chain_for = inst;
				c.will_chain = c.rng.chance(a.chain_pm);
			}
			for (int32_t k = 0; c.will_chain && k < m.ncancel; ++k) {
				if (me.mf + 1 >= m.cancel[k].from && me.mf + 1 <= m.cancel[k].to) {
					return press(c, move_mask(move_of(d, me, m.cancel[k].into[0])));
				}
			}
		}
		return 0;
	}
	case FS_STAND:
	case FS_CROUCH:
		break;
	case FS_HITSTUN:
	case FS_BLOCKSTUN:
	case FS_LAND:
	case FS_RECOVER:
	case FS_GETUP:
	case FS_ROLL:
	case FS_AIR:
		return guard(d, op, ov, IN_BLOCK, a.reaction);
	case FS_DASH:
	case FS_SIDESTEP: {
		// an attack out of a dash or a sidestep, decided once per dash
		const frame inst = s.t - me.sf;
		if (c.act_for != inst && (me.state == FS_DASH || me.sf >= 6)) {
			c.act_for = inst;
			const int32_t m = ctx_move(c, d, me, op, distance(s), me.state == FS_DASH ? CTX_DASH : CTX_SIDESTEP, 0);
			if (m >= 0 && c.rng.chance(a.aggression_pm)) return press(c, button_of(move_of(d, me, m).input));
		}
		return c.hold & (IN_FORWARD | IN_BACK);
	}
	default:
		return c.hold & (IN_FORWARD | IN_BACK);
	}

	// 1. defend against a move that is coming and reaches
	if (ov.state == FS_ATTACK && ov.move >= 0) {
		const MoveDef& om = move_of(d, op, ov.move);
		const bool coming = ov.mf <= om.startup + om.active - 1;
		const bool reaches = ov.dist <= reach(d, op, ov.move, me, false) + 200;
		if (coming && reaches) {
			if (c.decided_for != ov.move_start) {
				c.decided_for = ov.move_start;
				c.read = c.known && c.rng.chance(a.memory_pm);
				c.defend = c.read || c.rng.chance(a.block_pm);
				if (c.defend && !c.read && om.tracks == TR_NONE && om.level != LV_THROW && c.rng.chance(a.sidestep_pm)) {
					return sidestep(c, c.rng.chance(500));
				}
			}
			if (c.defend) {
				if (om.level == LV_THROW) return IN_DOWN; // duck the throw
				// a read high is ducked: it whiffs and gets punished
				if (c.read && om.level == LV_HIGH) return static_cast<InputMask>(IN_DOWN | IN_BACK);
				return guard(d, op, ov, IN_BLOCK, a.reaction);
			}
		}
		// 2. punish a move in its recovery
		const frame left = opp_left(d, op, ov, a.reaction);
		if (!coming && left > 0 && c.decided_for != -ov.move_start - 2) {
			c.decided_for = -ov.move_start - 2;
			if (c.rng.chance(a.punish_pm) || c.read) {
				const int32_t m = pick_punish(d, me, op, ov.dist, left);
				if (m >= 0) return press(c, move_mask(move_of(d, me, m)));
			}
		}
	}
	if (s.t < c.guard_until) return posture(c, a, d, op, ov);
	// 3. juggle a launched opponent
	if (ov.state == FS_AIR && op.state == FS_AIR) {
		if (c.decided_for != -1000 - (s.t / 8)) {
			c.decided_for = -1000 - (s.t / 8);
			if (c.rng.chance(a.juggle_pm)) {
				const int32_t m = fastest_reaching(d, me, op, ov.dist);
				if (m >= 0) return press(c, move_mask(move_of(d, me, m)));
			}
		}
		return ov.dist > 1200 ? IN_FORWARD : 0;
	}
	// 3b. an opponent splatted on the wall, folding up or with a broken guard is open: power move or the fastest hit
	if ((ov.state == FS_WALL || ov.state == FS_CRUMPLE || ov.state == FS_GUARDBREAK) && ov.state == op.state) {
		const frame inst = -2000 - (s.t - op.sf);
		if (c.decided_for != inst) {
			c.decided_for = inst;
			const frame left = op.slen - op.sf;
			const int32_t pm = power_move(d, me);
			if (pm >= 0 && left >= power_startup(d, me, pm) && reach(d, me, pm, op, false) + move_of(d, me, pm).reach_assist >= ov.dist &&
				c.rng.chance(a.power_pm)) {
				return hold_power(c, d, me, pm);
			}
			if (c.rng.chance(a.juggle_pm)) {
				const int32_t m = pick_punish(d, me, op, ov.dist, left);
				if (m >= 0) return press(c, move_mask(move_of(d, me, m)));
			}
		}
	}
	// 4. the opponent is on the floor: a hit on the floor, or close in and guard the wakeup
	if (ov.state == FS_DOWN && op.state == FS_DOWN && !op.ground_hit) {
		const frame inst = s.t - op.sf;
		if (c.down_for != inst) {
			c.down_for = inst;
			if (c.rng.chance(a.ground_pm)) {
				const int32_t m = ctx_move(c, d, me, op, ov.dist, -1, 2);
				if (m >= 0) return press(c, move_mask(move_of(d, me, m)));
			}
		}
	}
	if (ov.state == FS_DOWN || ov.state == FS_GETUP || ov.state == FS_ROLL) {
		return ov.dist > poke_range(d, me, op) ? IN_FORWARD : IN_BACK;
	}
	// 5. neutral: a decision every few frames
	// spacing uses where the bodies are now; only the opponent's actions are seen late
	const mm range = poke_range(d, me, op);
	const mm dist = distance(s);
	const bool walking_in = c.hold == IN_FORWARD && dist <= range;
	if (s.t < c.next_think && !walking_in) return c.hold;
	c.next_think = s.t + a.think + c.rng.below(a.think);
	const mm prev_dist = c.last_dist;
	c.last_dist = dist;
	// an opponent who keeps the distance while I walk in, or dashes back, is running away
	const bool retreating = ov.state == FS_BACKDASH || (c.hold == IN_FORWARD && dist + 20 >= ov.dist) || dist > prev_dist + 40;
	if (dist > range + 50) {
		// a runner, or an opponent at the edge, is chased with a dash, not followed on foot
		const int64_t ox = op.x, oz = op.z;
		const bool at_edge = isqrt(ox * ox + oz * oz) > ARENA_RADIUS - 1500;
		if (dist > range + 300 && (retreating || at_edge) && c.rng.chance(a.chase_pm)) {
			c.next_think = s.t + 6; // decide again right after the dash: attack on arrival
			return double_tap(c, IN_FORWARD);
		}
		if (dist > range + 900 && c.rng.chance(a.dash_pm)) return double_tap(c, IN_FORWARD);
		c.hold = IN_FORWARD;
		return c.hold;
	}
	// an opponent who blocks most of what comes is thrown: walk in to throw range, then throw
	if (c.opp_blocked > c.opp_hit + 2 && c.rng.chance(a.adapt_pm)) {
		const int32_t t = pick_move(c, d, me, op, dist, LV_THROW);
		if (t >= 0) {
			c.hold = 0;
			return press(c, move_mask(move_of(d, me, t)));
		}
		c.hold = IN_FORWARD;
		return c.hold;
	}
	// against a retreating opponent a move started at the edge of its reach whiffs: close in further first
	if (retreating && dist > range - 300 && c.rng.chance(a.chase_pm)) {
		c.hold = IN_FORWARD;
		return c.hold;
	}
	const int32_t r = c.rng.below(1000);
	if (r < a.aggression_pm) {
		// reach is judged where the bodies are now, with a margin against an opponent who walks away
		const mm at = retreating ? dist + 250 : dist;
		// a guarded opponent gets more lows and throws
		const int32_t boost = c.opp_blocked > c.opp_hit + 2 ? a.adapt_pm : 0;
		int32_t m = -1;
		if (c.rng.chance(a.sloppy_pm)) m = pick_move(c, d, me, op, at, 0); // a sloppy AI picks any move that reaches, fast or slow
		// against an opponent who mostly goes high, attack from a crouch: its highs pass over
		const bool high_heavy = a.adapt_pm > 0 && c.levels[0] > 2 * c.levels[1] + 4;
		if (m < 0 && high_heavy && c.rng.chance(a.adapt_pm)) m = pick_move(c, d, me, op, at, -1);
		if (m < 0 && c.rng.chance(a.throw_pm + boost)) m = pick_move(c, d, me, op, at, LV_THROW);
		if (m < 0 && c.rng.chance(a.low_pm + boost)) m = pick_move(c, d, me, op, at, LV_LOW);
		// inside the opponent's reach a slow move gets counter-hit: mostly pick one about as fast as theirs
		const int32_t threat = fastest_reaching(d, op, me, dist);
		if (m < 0 && threat >= 0 && c.rng.chance(700)) m = pick_move(c, d, me, op, at, 0, move_of(d, op, threat).startup + 3);
		if (m < 0) m = pick_move(c, d, me, op, at, 0);
		if (m >= 0) {
			c.hold = 0;
			return press(c, move_mask(move_of(d, me, m)));
		}
		c.hold = IN_FORWARD;
		return c.hold;
	}
	if (r < a.aggression_pm + a.sidestep_pm / 2) return sidestep(c, c.rng.chance(500));
	// waiting: a careful AI waits in its guard, a careless one (low block_pm) just stands there
	c.hold = a.block_pm >= 300 || c.expect >= 0 || c.rng.chance(a.block_pm) ? posture(c, a, d, op, ov) : 0;
	return c.hold;
}

/** A beginner: walks in, and once close presses random buttons, sometimes holds back when it feels threatened. No reads,
 *  no punishing, no spacing beyond "am I close". */
InputMask novice(Controller& c, const MatchState& s, const GameData& d) {
	const FighterState& me = s.f[c.me];
	const FighterState& op = s.f[1 - c.me];
	if (c.plan_len > 0) return plan_next(c);
	if (s.t < c.next_think) return c.hold;
	c.next_think = s.t + 12 + c.rng.below(13);
	const int32_t r = c.rng.below(100);
	if (distance(s) > poke_range(d, me, op) + 200) {
		c.hold = r < 70 ? IN_FORWARD : (r < 85 ? 0 : IN_BACK);
		return c.hold;
	}
	if (r < 55) {
		// a random button from where it stands (stand, crouch or the throw pair): what a beginner reaches with
		const FighterDef& fd = d.fighters[me.def];
		int32_t cand[MAX_MOVES];
		int32_t n = 0;
		for (int32_t m = 0; m < fd.nmoves; ++m) {
			if (ground_move(fd.moves[m])) cand[n++] = m;
		}
		c.hold = 0;
		if (n > 0) return press(c, move_mask(fd.moves[cand[c.rng.below(n)]]));
	} else if (r < 75) c.hold = IN_BACK;
	else if (r < 90) c.hold = IN_FORWARD;
	else c.hold = 0;
	return c.hold;
}

InputMask masher(Controller& c, const MatchState& s) {
	if (s.t < c.next_think) return c.hold;
	c.next_think = s.t + 3 + c.rng.below(6);
	InputMask m = 0;
	const int32_t r = c.rng.below(100);
	if (r < 40) m = IN_FORWARD;
	else if (r < 60) m = IN_BACK;
	else if (r < 75) m = IN_DOWN;
	else if (r < 80) m = IN_UP;
	if (c.rng.chance(500)) m = static_cast<InputMask>(m | (IN_LP << c.rng.below(4)));
	c.hold = m;
	return m;
}

InputMask spammer(Controller& c, const MatchState& s, const GameData& d) {
	const FighterState& me = s.f[c.me];
	const FighterState& op = s.f[1 - c.me];
	const FighterDef& fd = d.fighters[me.def];
	int32_t m = fd.move_table[CTX_STAND][MI_LP];
	if (m < 0) m = 0;
	const InputMask b = move_mask(fd.moves[m]);
	if (distance(s) > reach(d, me, m, op, false)) return IN_FORWARD;
	return (c.last & b) ? 0 : b;
}

InputMask turtle(Controller& c, const MatchState& s, const GameData& d) {
	const FighterState& op = s.f[1 - c.me];
	const Obs& ov = delayed(c, s, 20);
	return guard(d, op, ov);
}

InputMask runner(Controller& c, const MatchState& s) {
	if (c.plan_len > 0) return plan_next(c);
	if (s.t >= c.next_think) {
		c.next_think = s.t + 30 + c.rng.below(30);
		return double_tap(c, IN_BACK);
	}
	return IN_BACK;
}

InputMask random_input(Controller& c, const MatchState& s) {
	if (s.t % 6 == 1 || s.t == 0) c.hold = static_cast<InputMask>(c.rng.next() & IN_ALL);
	return c.hold;
}

} // namespace

const char* ctrl_name(int32_t kind) {
	static const char* const names[CK_COUNT] = {"Idle", "AI", "Novice", "Masher", "Spammer", "Turtle", "Runner", "Random"};
	return kind >= 0 && kind < CK_COUNT ? names[kind] : "?";
}

void init_controller(Controller& c, int32_t kind, int32_t ai_level, int32_t me, uint64_t seed) {
	c = Controller{};
	c.kind = kind;
	c.ai = ai_level;
	c.me = me;
	c.rng = Rng{seed};
}

InputMask control(Controller& c, const MatchState& s, const GameData& d) {
	Obs now = observe(s, 1 - c.me);
	// the move frame stands still in hit stop while time runs: keep the start of a move that is still going, or every
	// frame of hit stop would look like a new move
	const Obs& prev = c.ring[(s.t + OBS_RING - 1) % OBS_RING];
	if (s.t > 0 && now.state == FS_ATTACK && prev.state == FS_ATTACK && prev.move == now.move && prev.mf <= now.mf) now.move_start = prev.move_start;
	if (s.t == 0) {
		for (Obs& o : c.ring) o = now;
	}
	c.ring[s.t % OBS_RING] = now;
	InputMask m = 0;
	switch (c.kind) {
	case CK_AI: m = c.ai >= 0 ? ai(c, s, d) : 0; break;
	case CK_NOVICE: m = novice(c, s, d); break;
	case CK_MASHER: m = masher(c, s); break;
	case CK_SPAMMER: m = spammer(c, s, d); break;
	case CK_TURTLE: m = turtle(c, s, d); break;
	case CK_RUNNER: m = runner(c, s); break;
	case CK_RANDOM: m = random_input(c, s); break;
	default: m = 0; break;
	}
	c.last = m;
	return m;
}

MatchResult play_match(const GameData& d, const Entrant e[2], uint64_t seed, InputMask* log, frame log_cap, int32_t arena) {
	MatchState s = start_match(d, e[0].fighter, e[1].fighter, arena);
	Controller c[2];
	for (int32_t i = 0; i < 2; ++i) init_controller(c[i], e[i].kind, e[i].ai, i, mix_seed(seed, static_cast<uint64_t>(i) + 1));
	MatchResult r;
	frame n = 0;
	while (s.winner < 0 && n < MATCH_FRAME_LIMIT) {
		const InputMask a = control(c[0], s, d);
		const InputMask b = control(c[1], s, d);
		if (log && n < log_cap) {
			log[2 * n] = a;
			log[2 * n + 1] = b;
		}
		step(s, d, a, b);
		++n;
	}
	r.winner = s.winner;
	r.frames = n;
	r.rounds = s.round;
	r.timeouts = s.timeouts;
	r.wins[0] = s.f[0].wins;
	r.wins[1] = s.f[1].wins;
	r.hash = state_hash(s);
	r.stuck = s.winner < 0;
	return r;
}

} // namespace bestia
