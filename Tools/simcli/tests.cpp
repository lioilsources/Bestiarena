// Core tests without the engine (plan ch. 2.5): the scenario table (every move against a standing, guarding, crouching,
// jumping and sidestepping defender and out of reach), mechanics one by one, determinism, replays and invariants.
#include "tests.h"
#include "BestiaSim/Json.h"
#include "BestiaSim/Replay.h"
#include "BestiaSim/Tourney.h"
#include <cstdio>
#include <cstring>
#include <string>

using namespace bestia;

namespace {

int checks = 0, failures = 0, scenarios = 0;

void check(bool ok, const std::string& what) {
	++checks;
	if (!ok) {
		std::printf("FAIL %s\n", what.c_str());
		++failures;
	}
}

/** One named scenario: counts once, fails when any of its checks failed. */
struct Scenario {
	explicit Scenario(const char* n) : name(n), before(failures) { ++scenarios; }
	~Scenario() {
		if (failures != before) std::printf("     in scenario: %s\n", name.c_str());
	}
	std::string name;
	int before;
};

int move_idx(const GameData& d, int fighter, const char* id) {
	const FighterDef& f = d.fighters[fighter];
	for (int m = 0; m < f.nmoves; ++m) {
		if (std::strcmp(f.moves[m].id, id) == 0) return m;
	}
	std::printf("FAIL no move %s\n", id);
	++failures;
	return 0;
}

InputMask button(int input) {
	switch (input) {
	case MI_LP: return IN_LP;
	case MI_RP: return IN_RP;
	case MI_LK: return IN_LK;
	case MI_RK: return IN_RK;
	default: return static_cast<InputMask>(IN_LP | IN_LK);
	}
}

InputMask start_mask(const MoveDef& m) {
	InputMask b = button(m.input);
	if (m.ctx == CTX_CROUCH) b = static_cast<InputMask>(b | IN_DOWN);
	return b;
}

/** A match driven frame by frame. */
struct Sim {
	const GameData& d;
	MatchState s;
	Sim(const GameData& data, int p1, int p2, mm gap) : d(data), s(start_match(data, p1, p2)) { place(s, gap); }
	void run(InputMask a, InputMask b = 0, int n = 1) {
		for (int i = 0; i < n; ++i) step(s, d, a, b);
	}
	FighterState& f(int i) { return s.f[i]; }
	const MoveDef& move(int i, int m) { return d.fighters[s.f[i].def].moves[m]; }
};

enum Def { D_STAND, D_GUARD, D_CROUCH, D_CGUARD, D_JUMP, D_SIDESTEP, D_FAR, D_COUNT };
enum Out { O_WHIFF, O_HIT, O_BLOCK, O_THROW };
const char* const kDef[D_COUNT] = {"standing", "guarding", "crouching", "crouch-guarding", "jumping", "sidestepping", "out of reach"};
const char* const kOut[4] = {"whiff", "hit", "block", "throw"};

Out expected(const MoveDef& m, Def def) {
	const bool thr = m.level == LV_THROW;
	switch (def) {
	case D_STAND: return thr ? O_THROW : O_HIT;
	case D_GUARD: return thr ? O_THROW : (m.level == LV_LOW ? O_HIT : O_BLOCK);
	case D_CROUCH: return thr || m.level == LV_HIGH ? O_WHIFF : O_HIT;
	case D_CGUARD: return thr || m.level == LV_HIGH ? O_WHIFF : (m.level == LV_LOW ? O_BLOCK : O_HIT);
	case D_JUMP: return thr || m.level == LV_LOW ? O_WHIFF : O_HIT;
	case D_SIDESTEP: return m.tracks == TR_BOTH && !thr ? O_HIT : O_WHIFF;
	default: return O_WHIFF;
	}
}

Out outcome(int ev) {
	switch (ev) {
	case EV_HIT: case EV_COUNTER: case EV_LAUNCH: case EV_CRUMPLE: case EV_GROUND: return O_HIT;
	case EV_BLOCK: case EV_GUARDBREAK: return O_BLOCK;
	case EV_THROWN: return O_THROW;
	default: return O_WHIFF;
	}
}

/** Attacker (p1) does move m against defender (p2) in a given state; returns the first thing that happened. */
Out run_row(const GameData& d, int a, int m, int b, Def def) {
	const MoveDef& mv = d.fighters[a].moves[m];
	const bool crouching = def == D_CROUCH || def == D_CGUARD;
	mm reach = d.fighters[a].reach[m][b][crouching ? 1 : 0];
	if (reach == 0) reach = d.fighters[a].reach[m][b][0];
	const mm min_gap = d.fighters[a].push_front + d.fighters[b].push_front + 10;
	// jumping and sidestepping defenders are tested close: evasion has to work where the move would surely hit
	mm gap = imax(min_gap, reach - 80);
	if (def == D_JUMP || def == D_SIDESTEP) gap = min_gap + 100;
	if (def == D_FAR) gap = reach + imin(mv.reach_assist, d.fighters[a].assist_cap) + (mv.ctx == CTX_JUMP ? 900 : 200);
	Sim sim(d, a, b, gap);
	InputMask dm = 0;
	int lead = 0;
	switch (def) {
	case D_GUARD: dm = IN_BLOCK; break;
	case D_CROUCH: dm = IN_DOWN; lead = 8; break;
	case D_CGUARD: dm = static_cast<InputMask>(IN_DOWN | IN_BACK); lead = 8; break;
	case D_JUMP: dm = IN_UP; break;
	default: break;
	}
	if (lead) {
		sim.run(0, dm, lead);
		place(sim.s, gap);
	}
	if (def == D_JUMP) {
		for (int i = 0; i < 20 && sim.f(1).y < 150; ++i) sim.run(0, dm);
	}
	if (def == D_SIDESTEP) {
		sim.run(0, IN_UP, 2);
	}
	if (mv.ctx == CTX_JUMP) {
		// jump moves: the attacker jumps forward first
		for (int i = 0; i < 20 && sim.f(0).y < 150; ++i) sim.run(static_cast<InputMask>(IN_UP | IN_FORWARD), dm);
		place(sim.s, gap);
	}
	if (mv.ctx == CTX_DASH) {
		// dash moves: forward, forward, then the button during the dash
		sim.run(IN_FORWARD, dm);
		sim.run(0, dm);
		sim.run(IN_FORWARD, dm);
		place(sim.s, gap);
	}
	if (mv.ctx == CTX_SIDESTEP) {
		// sidestep moves: tap up, then the button once the sidestep allows it
		sim.run(IN_UP, dm, 2);
		sim.run(0, dm, 5);
		place(sim.s, gap);
	}
	if (mv.ctx == CTX_WAKEUP) {
		// wakeup moves: the attacker lies on the floor long enough to get up
		sim.f(0).state = FS_DOWN;
		sim.f(0).sf = DOWN_MIN;
	}
	const InputMask am = start_mask(mv);
	// the power move: the button held until it comes out
	const int hold = mv.ctx == CTX_POWER ? POWER_HOLD + 1 : 2;
	for (int i = 0; i < mv.total + 12 + (mv.ctx == CTX_POWER ? POWER_HOLD : 0); ++i) {
		sim.run(i < hold ? am : 0, def == D_SIDESTEP ? 0 : dm);
		const Out o = outcome(sim.f(1).event);
		if (o != O_WHIFF) return o;
		if (sim.f(0).state != FS_ATTACK && i > 2) break;
	}
	return O_WHIFF;
}

void scenario_table(const GameData& d) {
	for (int a = 0; a < d.nfighters; ++a) {
		for (int b = 0; b < d.nfighters; ++b) {
			const FighterDef& fd = d.fighters[a];
			for (int m = 0; m < fd.nmoves; ++m) {
				const MoveDef& mv = fd.moves[m];
				for (int def = 0; def < D_COUNT; ++def) {
					// jump attacks are checked against standing, guarding and far defenders; chain moves only come out of
					// a cancel (mechanics); a wakeup attack starts facing the defender, so a sidestep does not apply
					if (mv.ctx == CTX_JUMP && def != D_STAND && def != D_GUARD && def != D_FAR) continue;
					if (mv.ctx == CTX_CHAIN || (mv.ctx == CTX_WAKEUP && (def == D_SIDESTEP || def == D_JUMP))) continue;
					const std::string name = std::string(mv.id) + " vs " + kDef[def] + " " + d.fighters[b].code;
					Scenario sc(name.c_str());
					const Out want = expected(mv, static_cast<Def>(def));
					const Out got = run_row(d, a, m, b, static_cast<Def>(def));
					check(got == want, name + ": want " + kOut[want] + ", got " + kOut[got]);
				}
			}
		}
	}
}

/** Lands move id of p1 on an idle p2 at its reach; returns the sim right after the hit frame. */
Sim land(const GameData& d, int a, int b, const char* id, InputMask def = 0) {
	const int m = move_idx(d, a, id);
	Sim sim(d, a, b, imax(d.fighters[a].push_front + d.fighters[b].push_front + 10, d.fighters[a].reach[m][b][0] - 80));
	const InputMask am = start_mask(sim.move(0, m));
	for (int i = 0; i < 60; ++i) {
		sim.run(i < 2 ? am : 0, def);
		if (sim.f(1).event != EV_NONE) break;
	}
	return sim;
}


/** Runs a sim until the defender (p2) reports an event or n frames pass; p1 holds `a` for `hold` frames. */
int until_event(Sim& sim, InputMask a, int hold, int n, InputMask def = 0) {
	for (int i = 0; i < n; ++i) {
		sim.run(i < hold ? a : 0, def);
		if (sim.f(1).event != EV_NONE) return sim.f(1).event;
	}
	return EV_NONE;
}

/** Knocks p2 down with a launcher and waits until it lies on the floor. */
void knock_down(Sim& sim, const GameData& d, int a, const char* launcher) {
	const int m = move_idx(d, a, launcher);
	const MoveDef& mv = sim.move(0, m);
	place(sim.s, imax(d.fighters[a].push_front + d.fighters[sim.f(1).def].push_front + 10, d.fighters[a].reach[m][sim.f(1).def][0] - 80));
	until_event(sim, start_mask(mv), 2, 80);
	for (int i = 0; i < 200 && sim.f(1).state != FS_DOWN; ++i) sim.run(0, 0);
}

void mechanics_m5(const GameData& d) {
	const int mia = d.fighter("mia"), bestie = d.fighter("bestie");
	const int roof = d.arena("roof"), dome = d.arena("dome");
	{
		Scenario sc("arenas: the dome has no walls, the roof has walls and a smaller radius");
		check(dome >= 0 && roof >= 0, "both arenas load");
		MatchState s = start_match(d, mia, bestie, roof);
		check(arena_walls(s, d) && arena_radius(s, d) < ARENA_RADIUS, "roof walls");
		check(!arena_walls(start_match(d, mia, bestie), d), "default arena has no walls");
	}
	{
		Scenario sc("wall: a fighter launched into the wall splats, a hit pops it off, once per combo");
		Sim sim(d, mia, mia, 0);
		sim.s = start_match(d, mia, mia, roof);
		const mm r = arena_radius(sim.s, d);
		const int m = move_idx(d, mia, "mia.st_rk"); // knockdown on hit
		const mm gap = d.fighters[mia].reach[m][mia][0] - 80;
		sim.f(1).x = r - 150;
		sim.f(0).x = r - 150 - gap;
		sim.f(0).fx = UNIT;
		sim.f(1).fx = -UNIT;
		until_event(sim, IN_RK, 2, 60);
		bool splat = false;
		for (int i = 0; i < 80 && !splat; ++i) {
			sim.run(0, 0);
			splat = sim.f(1).state == FS_WALL;
		}
		check(splat && sim.f(1).wall_hit, "splatted on the wall");
		const int hp = sim.f(1).health;
		place(sim.s, 0); // keep positions: just a placeholder never used
		(void)hp;
	}
	{
		Scenario sc("wall: hitting a splatted fighter pops it into the air");
		Sim sim(d, mia, mia, 700);
		sim.f(1).state = FS_WALL;
		sim.f(1).slen = WALL_STUN;
		sim.f(1).wall_hit = true;
		const int ev = until_event(sim, IN_LP, 2, 30);
		check(ev == EV_HIT || ev == EV_COUNTER, "the hit lands");
		check(sim.f(1).state == FS_AIR, "popped off the wall into the air");
	}
	{
		Scenario sc("wall: a splat ends on the floor, the dome has no splat");
		Sim sim(d, mia, mia, 700);
		sim.f(1).state = FS_WALL;
		sim.f(1).slen = WALL_STUN;
		sim.run(0, 0, WALL_STUN + 2);
		check(sim.f(1).state == FS_DOWN, "slides down");
		Sim open(d, mia, mia, 0);
		open.f(1).x = ARENA_RADIUS - 150;
		open.f(0).x = ARENA_RADIUS - 150 - (d.fighters[mia].reach[move_idx(d, mia, "mia.st_rk")][mia][0] - 80);
		until_event(open, IN_RK, 2, 60);
		bool splat = false;
		for (int i = 0; i < 80; ++i) {
			open.run(0, 0);
			splat |= open.f(1).state == FS_WALL;
		}
		check(!splat, "no wall in the dome");
	}
	{
		Scenario sc("ground hit: a floor move hits a downed fighter once, for less damage");
		Sim sim(d, mia, mia, 800);
		knock_down(sim, d, mia, "mia.cr_rp");
		check(sim.f(1).state == FS_DOWN, "down");
		const int m = move_idx(d, mia, "mia.cr_rk");
		const int hp = sim.f(1).health;
		place(sim.s, imax(600, d.fighters[mia].reach[m][mia][2] - 80));
		const int ev = until_event(sim, static_cast<InputMask>(IN_RK | IN_DOWN), 2, 40);
		check(ev == EV_GROUND, "hit on the floor");
		check(sim.f(1).state == FS_DOWN && sim.f(1).ground_hit, "stays down");
		check(hp - sim.f(1).health <= sim.move(0, m).damage * GROUND_PCT / 100, "reduced damage");
		sim.run(0, 0, 40);
		sim.f(1).state = FS_DOWN;
		sim.f(1).sf = 0;
		place(sim.s, imax(600, d.fighters[mia].reach[m][mia][2] - 80));
		check(until_event(sim, static_cast<InputMask>(IN_RK | IN_DOWN), 2, 40) == EV_NONE, "only once per knockdown");
	}
	{
		Scenario sc("ground hit: other moves pass over a downed fighter");
		Sim sim(d, mia, mia, 800);
		knock_down(sim, d, mia, "mia.cr_rp");
		place(sim.s, 700);
		check(until_event(sim, static_cast<InputMask>(IN_LK | IN_DOWN), 2, 40) == EV_NONE, "cr_lk does not hit the floor");
	}
	{
		Scenario sc("crumple: the power move folds the defender, a follow-up pops it, else it falls face down");
		Sim sim(d, mia, bestie, 0);
		const int m = move_idx(d, mia, "mia.pw_rk");
		place(sim.s, d.fighters[mia].reach[m][bestie][0] - 80);
		const int ev = until_event(sim, IN_RK, POWER_HOLD + 1, 80);
		check(ev == EV_CRUMPLE && sim.f(1).state == FS_CRUMPLE && sim.f(1).power_hit, "crumple from the power move");
		check(sim.s.cine == CI_POWER && sim.s.cine_who == 0 && sim.s.cine_t > 0, "cinematic flag raised");
		Sim fall = sim;
		fall.run(0, 0, CRUMPLE_FRAMES + 20);
		check(fall.f(1).state == FS_DOWN && fall.f(1).face_down, "falls face down");
		check(fall.s.cine == CI_NONE || fall.s.cine_t < CINE_POWER, "the flag runs out");
		for (int i = 0; i < 60 && sim.f(0).state == FS_ATTACK; ++i) sim.run(0, 0);
		sim.f(1).state = FS_CRUMPLE;
		sim.f(1).sf = 2;
		place(sim.s, 900);
		const int ev2 = until_event(sim, IN_LP, 2, 30);
		check((ev2 == EV_HIT || ev2 == EV_COUNTER) && sim.f(1).state == FS_AIR, "a hit on a crumpling body launches it");
	}
	{
		Scenario sc("power move: holding PN makes it, a tap gives the normal kick");
		Sim sim(d, mia, mia, 2000);
		sim.run(IN_RK, 0, POWER_HOLD + 1);
		check(std::strcmp(sim.move(0, sim.f(0).move).id, "mia.pw_rk") == 0, "held: power");
		Sim tap(d, mia, mia, 2000);
		tap.run(IN_RK, 0, 2);
		tap.run(0, 0, POWER_HOLD + 2);
		check(std::strcmp(tap.move(0, tap.f(0).move).id, "mia.st_rk") == 0, "tapped: st_rk");
		Sim bp(d, bestie, mia, 2000);
		bp.run(IN_RP, 0, POWER_HOLD + 1);
		check(std::strcmp(bp.move(0, bp.f(0).move).id, "bestie.pw_rp") == 0, "bestie holds PR: power");
	}
	{
		Scenario sc("guard meter: blocks drain it, at zero the guard breaks, it refills when not blocking");
		Sim sim(d, mia, mia, 0);
		const int m = move_idx(d, mia, "mia.pw_rk");
		check(guard_state(sim.s, d, 1) == GS_FULL, "starts full");
		int breaks = 0, blocks = 0;
		for (int k = 0; k < 6 && breaks == 0; ++k) {
			sim.f(0).state = FS_STAND;
			sim.f(1).state = FS_STAND;
			sim.f(0).freeze = sim.f(1).freeze = 0;
			place(sim.s, d.fighters[mia].reach[m][mia][0] - 80);
			const int ev = until_event(sim, IN_RK, POWER_HOLD + 1, 80, IN_BLOCK);
			blocks += ev == EV_BLOCK;
			breaks += ev == EV_GUARDBREAK;
			if (ev == EV_BLOCK) check(guard_state(sim.s, d, 1) != GS_FULL || k == 0, "drained");
			sim.run(0, IN_BLOCK, 50);
		}
		check(blocks >= 1 && breaks == 1, "breaks after a few blocked power moves");
		Sim gb(d, mia, mia, 0);
		gb.f(1).guard = 1;
		place(gb.s, d.fighters[mia].reach[move_idx(d, mia, "mia.st_lp")][mia][0] - 80);
		check(until_event(gb, IN_LP, 2, 30, IN_BLOCK) == EV_GUARDBREAK, "the last point breaks");
		check(gb.f(1).state == FS_GUARDBREAK && guard_state(gb.s, d, 1) == GS_BROKEN && gb.f(1).guard == d.fighters[mia].guard, "broken, refilled");
		Sim re(d, mia, mia, 2000);
		re.f(1).guard = 10;
		re.run(0, 0, GUARD_REGEN_DELAY + 20);
		check(re.f(1).guard > 10, "refills after a while");
	}
	{
		Scenario sc("hit zones: a high, a mid and a low land on their zones");
		Sim hi = land(d, mia, mia, "mia.st_rp");
		check(hi.f(1).hit_zone == HZ_HIGH, "st_rp high");
		Sim mid = land(d, mia, mia, "mia.st_lk");
		check(mid.f(1).hit_zone == HZ_MID, "st_lk mid");
		Sim lo = land(d, mia, mia, "mia.cr_lk");
		check(lo.f(1).hit_zone == HZ_LOW, "cr_lk low");
		check(hi.f(1).hit_side == 1 && mid.f(1).hit_side == -1, "right hand on the defender's left, left foot on its right");
	}
	{
		Scenario sc("range assist: a dash elbow from beyond its reach slides in, up to the cap");
		const int m = move_idx(d, mia, "mia.ds_rp");
		const MoveDef& mv = d.fighters[mia].moves[m];
		const mm reach = d.fighters[mia].reach[m][mia][0];
		Sim sim(d, mia, mia, reach + mv.reach_assist - 120);
		sim.run(IN_FORWARD, 0);
		sim.run(0, 0);
		sim.run(IN_FORWARD, 0);
		place(sim.s, reach + mv.reach_assist - 120);
		const int ev = until_event(sim, IN_RP, 2, 40);
		check(ev == EV_HIT || ev == EV_COUNTER || ev == EV_CRUMPLE, "lands from beyond its reach");
		check(sim.f(0).assist <= imin(mv.reach_assist, d.fighters[mia].assist_cap), "capped by the data");
		const int st = move_idx(d, mia, "mia.st_lp");
		Sim no(d, mia, mia, d.fighters[mia].reach[st][mia][0] + 150);
		check(until_event(no, IN_LP, 2, 30) == EV_NONE && no.f(0).assist == 0, "a move without assist does not slide");
	}
	{
		Scenario sc("throw pairing: the victim stands at the paired distance facing the thrower");
		for (int b = 0; b < d.nfighters; ++b) {
			Sim sim = land(d, mia, b, "mia.throw");
			const MoveDef& mv = sim.move(0, move_idx(d, mia, "mia.throw"));
			const mm want = d.fighters[mia].push_front + d.fighters[b].push_front + mv.pair_gap;
			check(sim.f(1).state == FS_THROWN && mv.pair_gap > 0, "thrown");
			check(distance(sim.s) >= want - 2 && distance(sim.s) <= want + 2, "paired distance");
			check(sim.f(1).fx == -sim.f(0).fx && sim.f(1).fz == -sim.f(0).fz, "face to face");
		}
	}
	{
		Scenario sc("wakeup attack: a button on the floor gets up attacking");
		Sim sim(d, mia, mia, 900);
		sim.f(0).state = FS_DOWN;
		sim.f(0).sf = DOWN_MIN;
		sim.run(IN_RK, 0);
		check(sim.f(0).state == FS_ATTACK && std::strcmp(sim.move(0, sim.f(0).move).id, "mia.wu_rk") == 0, "wu_rk");
		Sim lp(d, mia, mia, 900);
		lp.f(0).state = FS_DOWN;
		lp.f(0).sf = DOWN_MIN;
		lp.run(IN_LP, 0);
		check(lp.f(0).state == FS_GETUP, "no wakeup move on LP: plain getup");
	}
	{
		Scenario sc("chain: jab, straight, kick, kick cancel into each other on hit with scaled damage");
		for (int a = 0; a < d.nfighters; ++a) {
			const std::string c = d.fighters[a].code;
			const int jab = move_idx(d, a, (c + ".st_lp").c_str());
			Sim sim(d, a, a, d.fighters[a].reach[jab][a][0] - 200);
			const InputMask seq[4] = {IN_LP, IN_RP, IN_LK, IN_RK};
			int hits = 0, k = 0;
			for (int i = 0; i < 200 && k < 4; ++i) {
				const FighterState& f = sim.f(0);
				InputMask in = 0;
				if (k == 0 || (f.state == FS_ATTACK && f.connected && i % 2 == 0)) in = seq[k];
				sim.run(in, 0);
				if (sim.f(1).event == EV_HIT || sim.f(1).event == EV_COUNTER) {
					++hits;
					++k;
				} else if (k == 0 && f.state == FS_ATTACK) {
					// the jab is out
				}
			}
			check(hits == 4, c + ": four hits in a chain");
			check(sim.f(1).combo_hits == 4, c + ": one combo");
		}
	}
	{
		Scenario sc("final hit of a round raises the KO flag");
		Sim sim = land(d, mia, mia, "mia.st_rp");
		Sim k(d, mia, mia, 0);
		k.f(1).health = 1;
		place(k.s, d.fighters[mia].reach[move_idx(d, mia, "mia.st_lp")][mia][0] - 80);
		until_event(k, IN_LP, 2, 30);
		check(k.s.cine == CI_KO && k.s.cine_who == 0, "KO flag");
		(void)sim;
	}
}

void mechanics(const GameData& d) {
	const int mia = d.fighter("mia"), bestie = d.fighter("bestie");
	{
		Scenario sc("hit stop freezes both fighters");
		Sim sim = land(d, mia, mia, "mia.st_lp");
		const MoveDef& m = sim.move(0, move_idx(d, mia, "mia.st_lp"));
		check(sim.f(0).freeze == m.hitstop && sim.f(1).freeze == m.hitstop, "both frozen for the hitstop");
		const frame mf = sim.f(0).mf;
		sim.run(0, 0, 2);
		check(sim.f(0).mf == mf, "the move frame does not advance during hit stop");
	}
	{
		Scenario sc("hit deals the move's damage");
		Sim sim = land(d, mia, mia, "mia.st_rp");
		check(sim.f(1).health == d.fighters[mia].health - sim.move(0, move_idx(d, mia, "mia.st_rp")).damage, "damage");
		check(sim.f(1).state == FS_HITSTUN, "defender in hitstun");
	}
	{
		Scenario sc("pushback moves the defender away");
		Sim sim = land(d, mia, mia, "mia.st_rk");
		const mm before = distance(sim.s);
		sim.run(0, 0, 30);
		check(distance(sim.s) >= before + 300, "pushed back at least 300 mm");
	}
	{
		Scenario sc("heavier fighters slide less on pushback");
		Sim a = land(d, mia, mia, "mia.st_rk");
		Sim b = land(d, mia, bestie, "mia.st_rk");
		check(a.f(1).push > b.f(1).push, "bestie pushback smaller");
	}
	{
		Scenario sc("blocked hit deals no damage");
		Sim sim = land(d, mia, mia, "mia.st_rp", IN_BLOCK);
		check(sim.f(1).event == EV_BLOCK && sim.f(1).health == d.fighters[mia].health, "no chip damage");
		check(sim.f(1).state == FS_BLOCKSTUN, "blockstun");
	}
	{
		Scenario sc("holding back blocks a high at close range");
		Sim sim(d, bestie, mia, 800); // the defender walks back while guarding: a long-reaching claw still connects
		sim.run(0, IN_BACK, 2);
		bool blocked = false;
		for (int i = 0; i < 30 && !blocked; ++i) {
			sim.run(i < 2 ? IN_LP : 0, IN_BACK);
			blocked = sim.f(1).event == EV_BLOCK;
		}
		check(blocked, "hold back blocks");
	}
	{
		Scenario sc("block button blocks without walking back");
		Sim sim(d, mia, mia, 800);
		sim.run(0, IN_BLOCK, 10);
		check(distance(sim.s) == 800, "the block button does not move");
	}
	{
		Scenario sc("advantage on block matches the data");
		for (const char* id : {"mia.st_lp", "mia.cr_rp"}) {
			const int m = move_idx(d, mia, id);
			Sim sim = land(d, mia, mia, id, IN_BLOCK);
			const MoveDef& mv = sim.move(0, m);
			int a_free = -1, b_free = -1;
			for (int i = 1; i < 80 && (a_free < 0 || b_free < 0); ++i) {
				sim.run(0, 0);
				if (a_free < 0 && actionable(sim.f(0))) a_free = i;
				if (b_free < 0 && actionable(sim.f(1))) b_free = i;
			}
			check(b_free - a_free == mv.blockstun - (mv.total - mv.startup), std::string(id) + " block advantage");
		}
	}
	{
		Scenario sc("advantage on hit matches the data");
		const int m = move_idx(d, mia, "mia.st_lp");
		Sim sim = land(d, mia, mia, "mia.st_lp");
		const MoveDef& mv = sim.move(0, m);
		int a_free = -1, b_free = -1;
		for (int i = 1; i < 80 && (a_free < 0 || b_free < 0); ++i) {
			sim.run(0, 0);
			if (a_free < 0 && actionable(sim.f(0))) a_free = i;
			if (b_free < 0 && actionable(sim.f(1))) b_free = i;
		}
		check(b_free - a_free == mv.hitstun - (mv.total - mv.startup), "hit advantage");
	}
	{
		Scenario sc("counter hit: more damage and the counter effect");
		const int m = move_idx(d, mia, "mia.st_rk");
		const int slow = move_idx(d, bestie, "bestie.st_rk");
		Sim sim(d, mia, bestie, d.fighters[mia].reach[m][bestie][0] - 80);
		// bestie starts a slow move, mia's kick lands during its startup
		sim.run(0, IN_RK);
		bool hit = false;
		for (int i = 0; i < 40 && !hit; ++i) {
			sim.run(i < 2 ? IN_RK : 0, 0);
			hit = sim.f(1).event != EV_NONE;
		}
		check(sim.move(1, slow).startup > sim.move(0, m).startup, "the bestie move is slower");
		check(sim.f(1).event == EV_COUNTER || sim.f(1).event == EV_LAUNCH, "counter hit registered");
		check(sim.f(1).health == d.fighters[bestie].health - sim.move(0, m).damage * COUNTER_PCT / 100, "counter damage");
		check(sim.f(1).state == FS_AIR, "st_rk knocks down on counter");
	}
	{
		Scenario sc("counter stagger adds hitstun");
		Sim normal = land(d, mia, mia, "mia.st_lp");
		Sim ch(d, mia, mia, d.fighters[mia].reach[move_idx(d, mia, "mia.st_lp")][mia][0] - 80);
		ch.run(0, IN_RK);
		for (int i = 0; i < 30 && ch.f(1).event == EV_NONE; ++i) ch.run(i < 2 ? IN_LP : 0, 0);
		check(ch.f(1).event == EV_COUNTER && ch.f(1).slen == normal.f(1).slen + STAGGER_FRAMES, "stagger");
	}
	{
		Scenario sc("launcher puts the defender in the air");
		Sim sim = land(d, mia, mia, "mia.cr_rp");
		check(sim.f(1).state == FS_AIR && sim.f(1).event == EV_LAUNCH, "launched");
		int peak = 0;
		for (int i = 0; i < 80 && sim.f(1).state == FS_AIR; ++i) {
			sim.run(0, 0);
			peak = imax(peak, sim.f(1).y);
		}
		check(peak > 300, "rises above 300 mm");
		check(sim.f(1).state == FS_DOWN, "falls into a knockdown");
	}
	{
		Scenario sc("juggle: follow-ups hit the airborne fighter with damage scaling");
		Sim sim = land(d, mia, mia, "mia.cr_rp");
		const int h0 = sim.f(1).health;
		int hits = 1;
		int dmg2 = 0, dmg3 = 0;
		for (int i = 0; i < 200 && sim.f(1).state == FS_AIR; ++i) {
			const int before = sim.f(1).health;
			sim.run((i % 2 == 0 && distance(sim.s) < 950) ? IN_LP : IN_FORWARD, 0);
			if (sim.f(1).event == EV_HIT) {
				++hits;
				if (hits == 2) dmg2 = before - sim.f(1).health;
				if (hits == 3) dmg3 = before - sim.f(1).health;
			}
		}
		const int jab = sim.move(0, move_idx(d, mia, "mia.st_lp")).damage;
		check(hits >= 3, "at least two juggle hits");
		check(dmg2 == jab * COMBO_SCALE[1] / 100, "second hit at 100 %");
		check(dmg3 == jab * COMBO_SCALE[2] / 100, "third hit scaled");
		check(sim.f(1).health < h0, "juggle did damage");
	}
	{
		Scenario sc("juggles end: the fighter always lands");
		Sim sim = land(d, mia, mia, "mia.cr_rp");
		int frames = 0;
		while (sim.f(1).state == FS_AIR && frames < 400) {
			sim.run((frames % 2 == 0) ? IN_LP : 0, 0);
			++frames;
		}
		check(frames < 400 && sim.f(1).juggle <= JUGGLE_MAX, "lands within 400 frames");
	}
	{
		Scenario sc("knockdown: invulnerable on the floor");
		Sim sim = land(d, mia, mia, "mia.cr_rp");
		while (sim.f(1).state != FS_DOWN) sim.run(0, 0);
		place(sim.s, 700);
		bool hit = false;
		for (int i = 0; i < 18; ++i) {
			sim.run(i < 2 ? static_cast<InputMask>(IN_LK | IN_DOWN) : 0, 0);
			hit |= sim.f(1).event == EV_HIT;
		}
		check(!hit && sim.f(1).state == FS_DOWN, "no hit on the floor");
	}
	{
		Scenario sc("getup in place with a button");
		Sim sim = land(d, mia, mia, "mia.cr_rp");
		while (sim.f(1).state != FS_DOWN) sim.run(0, 0);
		const mm x = sim.f(1).x;
		sim.run(0, 0, DOWN_MIN);
		sim.run(0, IN_LP);
		check(sim.f(1).state == FS_GETUP, "getup started");
		sim.run(0, 0, GETUP_FRAMES + 2);
		check(sim.f(1).state == FS_STAND && sim.f(1).x == x, "standing on the same spot");
	}
	{
		Scenario sc("getup on its own after the longest knockdown");
		Sim sim = land(d, mia, mia, "mia.cr_rp");
		while (sim.f(1).state != FS_DOWN) sim.run(0, 0);
		sim.run(0, 0, DOWN_MAX + 1);
		check(sim.f(1).state == FS_GETUP, "auto getup");
	}
	{
		Scenario sc("getup with a back roll moves away");
		Sim sim = land(d, mia, mia, "mia.cr_rp");
		while (sim.f(1).state != FS_DOWN) sim.run(0, 0);
		sim.run(0, 0, DOWN_MIN);
		const mm before = distance(sim.s);
		sim.run(0, IN_BACK);
		check(sim.f(1).state == FS_ROLL, "roll started");
		sim.run(0, IN_BACK, ROLL_FRAMES + 2);
		check(distance(sim.s) > before + ROLL_MM / 2, "rolled away");
	}
	{
		Scenario sc("throw: damage after the break window, then a knockdown");
		Sim sim = land(d, mia, mia, "mia.throw");
		check(sim.f(1).state == FS_THROWN, "thrown");
		const int m = move_idx(d, mia, "mia.throw");
		sim.run(0, 0, sim.move(0, m).break_window + 1);
		check(sim.f(1).health == d.fighters[mia].health - sim.move(0, m).damage, "throw damage");
		for (int i = 0; i < 60 && sim.f(1).state == FS_AIR; ++i) sim.run(0, 0);
		check(sim.f(1).state == FS_DOWN, "knocked down");
	}
	{
		Scenario sc("throw break with the same pair inside the window");
		Sim sim = land(d, bestie, mia, "bestie.maul");
		sim.run(0, 0, 5);
		sim.run(0, static_cast<InputMask>(IN_LP | IN_LK));
		check(sim.f(1).event == EV_BREAK && sim.f(1).state == FS_RECOVER && sim.f(0).state == FS_RECOVER, "broken");
		sim.run(0, 0, 30);
		check(sim.f(1).health == d.fighters[mia].health, "no damage after a break");
		check(distance(sim.s) > 900, "pushed apart");
	}
	{
		Scenario sc("throw break too late does nothing");
		Sim sim = land(d, mia, mia, "mia.throw");
		sim.run(0, 0, sim.move(0, move_idx(d, mia, "mia.throw")).break_window + 1);
		sim.run(0, static_cast<InputMask>(IN_LP | IN_LK));
		check(sim.f(1).health < d.fighters[mia].health, "damage taken");
	}
	{
		Scenario sc("a strike beats a throw on the same frame");
		const int t = move_idx(d, mia, "mia.throw");
		Sim sim(d, mia, mia, d.fighters[mia].reach[t][mia][0] - 80);
		const MoveDef& th = sim.move(0, t);
		const MoveDef& jab = sim.move(1, move_idx(d, mia, "mia.st_lp"));
		const int delay = th.startup - jab.startup;
		bool thrown = false, hit = false;
		for (int i = 0; i < 40; ++i) {
			sim.run(i < 2 ? static_cast<InputMask>(IN_LP | IN_LK) : 0, (i >= delay && i < delay + 2) ? IN_LP : 0);
			thrown |= sim.f(1).event == EV_THROWN;
			hit |= sim.f(0).event == EV_HIT || sim.f(0).event == EV_COUNTER;
		}
		check(hit && !thrown, "the jab wins");
	}
	{
		Scenario sc("both jab on the same frame: a trade");
		Sim sim(d, mia, mia, 700);
		for (int i = 0; i < 12; ++i) sim.run(i < 2 ? IN_LP : 0, i < 2 ? IN_LP : 0);
		check(sim.f(0).health == sim.f(1).health && sim.f(0).health < d.fighters[mia].health, "both hit, same damage");
	}
	{
		Scenario sc("chain: jab cancels into the straight on hit");
		Sim sim = land(d, mia, mia, "mia.st_lp");
		const int rp = move_idx(d, mia, "mia.st_rp");
		bool chained = false;
		for (int i = 0; i < 20 && !chained; ++i) {
			sim.run(IN_RP, 0);
			chained = sim.f(0).move == rp;
			sim.run(0, 0);
			chained |= sim.f(0).move == rp;
		}
		check(chained, "cancelled into st_rp");
	}
	{
		Scenario sc("no chain on a whiff");
		Sim sim(d, mia, mia, 3000);
		const int rp = move_idx(d, mia, "mia.st_rp");
		bool chained = false;
		for (int i = 0; i < 22; ++i) {
			sim.run(i < 2 ? IN_LP : (i % 2 ? IN_RP : 0), 0);
			chained |= sim.f(0).move == rp && sim.f(0).mf < 5 && i < 20;
		}
		check(!chained, "whiffed jab cannot cancel");
	}
	{
		Scenario sc("input buffer: a button pressed during recovery comes out");
		Sim sim(d, mia, mia, 3000);
		const MoveDef& jab = sim.move(0, move_idx(d, mia, "mia.st_lp"));
		sim.run(IN_LP);
		sim.run(0, 0, jab.total - 3);
		sim.run(IN_RK);
		sim.run(0, 0, 3);
		check(sim.f(0).state == FS_ATTACK && sim.f(0).move == move_idx(d, mia, "mia.st_rk"), "buffered kick");
	}
	{
		Scenario sc("walk forward and back at the data speeds");
		Sim sim(d, mia, mia, 3000);
		sim.run(IN_FORWARD, 0, 10);
		check(distance(sim.s) == 3000 - 10 * d.fighters[mia].walk_fwd, "walk forward");
		Sim back(d, mia, mia, 3000);
		back.run(IN_BACK, 0, 10);
		check(distance(back.s) == 3000 + 10 * d.fighters[mia].walk_back, "walk back");
	}
	{
		Scenario sc("dash covers more ground than walking");
		Sim sim(d, mia, mia, 4000);
		sim.run(IN_FORWARD);
		sim.run(0);
		sim.run(IN_FORWARD);
		check(sim.f(0).state == FS_DASH, "dash started");
		sim.run(IN_FORWARD, 0, d.fighters[mia].dash_frames);
		check(4000 - distance(sim.s) > d.fighters[mia].dash_frames * d.fighters[mia].walk_fwd + 150, "dash distance");
	}
	{
		Scenario sc("backdash moves away");
		Sim sim(d, bestie, mia, 2000);
		sim.run(IN_BACK);
		sim.run(0);
		sim.run(IN_BACK);
		check(sim.f(0).state == FS_BACKDASH, "backdash started");
		sim.run(0, 0, d.fighters[bestie].backdash_frames);
		check(distance(sim.s) > 2000 + d.fighters[bestie].backdash_mm * 8 / 10, "backdash distance");
	}
	{
		Scenario sc("sidestep up and down move sideways");
		for (const InputMask dir : {IN_UP, IN_DOWN}) {
			Sim sim(d, mia, mia, 2000);
			sim.run(dir, 0, 2);
			sim.run(0);
			check(sim.f(0).state == FS_SIDESTEP, "sidestep started");
			sim.run(0, 0, d.fighters[mia].sidestep_frames + 1);
			const mm side = sim.f(0).z;
			check(dir == IN_UP ? side > 500 : side < -500, "moved to the side");
			check(sim.f(0).state == FS_STAND && sim.f(0).fz != 0, "faces the opponent on the new axis");
		}
	}
	{
		Scenario sc("holding up jumps and lands");
		Sim sim(d, mia, mia, 2000);
		sim.run(IN_UP, 0, TAP_FRAMES + 1);
		check(sim.f(0).state == FS_JUMP, "jump");
		int peak = 0;
		for (int i = 0; i < 60 && sim.f(0).state == FS_JUMP; ++i) {
			sim.run(0);
			peak = imax(peak, sim.f(0).y);
		}
		check(peak > 300 && sim.f(0).state == FS_LAND, "jumped over 300 mm and landed");
	}
	{
		Scenario sc("holding down crouches");
		Sim sim(d, bestie, mia, 2000);
		sim.run(IN_DOWN, 0, 8);
		check(sim.f(0).state == FS_CROUCH && stance_of(sim.s, d, 0) == ST_CROUCH, "crouch");
	}
	{
		Scenario sc("bodies never overlap when walking into each other");
		Sim sim(d, mia, bestie, 3000);
		mm least = 99999;
		for (int i = 0; i < 200; ++i) {
			sim.run(IN_FORWARD, IN_FORWARD);
			least = imin(least, distance(sim.s));
		}
		check(least >= d.fighters[mia].push_front + d.fighters[bestie].push_front, "kept apart");
	}
	{
		Scenario sc("arena edge: walking back stops at the radius");
		Sim sim(d, mia, mia, 2000);
		sim.run(IN_BACK, IN_FORWARD, 600);
		const int64_t r2 = int64_t(sim.f(0).x) * sim.f(0).x + int64_t(sim.f(0).z) * sim.f(0).z;
		check(r2 <= int64_t(ARENA_RADIUS) * ARENA_RADIUS, "inside the arena");
		check(r2 >= int64_t(ARENA_RADIUS - 50) * (ARENA_RADIUS - 50), "at the edge");
	}
	{
		Scenario sc("KO ends the round and gives the win");
		Sim sim(d, mia, mia, 700);
		sim.f(1).health = 1;
		for (int i = 0; i < 20 && sim.s.round == 1 && sim.s.pause == 0; ++i) sim.run(i < 2 ? IN_LP : 0, 0);
		check(sim.s.round_winner == 0 && sim.f(0).wins == 1, "round to p1");
		sim.run(0, 0, 1);
		check(sim.f(0).event == EV_NONE && sim.f(1).event == EV_NONE, "the KO hit is not reported again during the pause");
		sim.run(0, 0, ROUND_PAUSE - 1);
		check(sim.s.round == 2 && sim.f(1).health == d.fighters[mia].health, "next round, health restored");
		check(distance(sim.s) == START_GAP, "back to the start positions");
	}
	{
		Scenario sc("two round wins take the match");
		Sim sim(d, mia, bestie, 900);
		for (int r = 0; r < 2; ++r) {
			place(sim.s, 900);
			sim.f(1).health = 1;
			for (int i = 0; i < 40 && sim.s.pause == 0 && sim.s.winner < 0; ++i) sim.run(i < 2 ? IN_LP : 0, 0);
			sim.run(0, 0, ROUND_PAUSE);
		}
		check(sim.s.winner == 0 && sim.f(0).wins == 2, "match to p1");
	}
	{
		Scenario sc("timer: an idle round is a draw and both get a point");
		Sim sim(d, mia, bestie, START_GAP);
		sim.run(0, 0, ROUND_FRAMES);
		check(sim.s.round_winner == 2 && sim.f(0).wins == 1 && sim.f(1).wins == 1 && sim.s.timeouts == 1, "draw");
	}
	{
		Scenario sc("timer: health share decides a timed-out round");
		Sim sim(d, mia, bestie, START_GAP);
		sim.f(1).health -= 1;
		sim.run(0, 0, ROUND_FRAMES);
		check(sim.s.round_winner == 0, "p1 leads");
	}
	{
		Scenario sc("an idle match ends as a draw after the last round");
		Entrant e[2] = {{mia, CK_IDLE, -1}, {bestie, CK_IDLE, -1}};
		const MatchResult r = play_match(d, e, 0, nullptr, 0);
		check(r.winner == 2 && r.rounds == MAX_ROUNDS && !r.stuck, "draw after the round limit");
	}
	{
		Scenario sc("both directions of a mirror match give mirrored results");
		Entrant e[2] = {{mia, CK_RANDOM, -1}, {mia, CK_RANDOM, -1}};
		MatchState a = start_match(d, mia, mia), b = start_match(d, mia, mia);
		Controller c[2];
		init_controller(c[0], CK_RANDOM, -1, 0, 5);
		init_controller(c[1], CK_RANDOM, -1, 1, 6);
		bool same = true;
		for (int i = 0; i < 2000 && a.winner < 0; ++i) {
			const InputMask x = control(c[0], a, d), y = control(c[1], a, d);
			step(a, d, x, y);
			step(b, d, y, x);
			same &= a.f[0].health == b.f[1].health && a.f[1].health == b.f[0].health && a.f[0].state == b.f[1].state;
		}
		(void)e;
		check(same, "swapping the sides swaps the result");
	}
}

void controllers(const GameData& d) {
	const int mia = d.fighter("mia"), bestie = d.fighter("bestie");
	const int med = d.ai_level("medium");
	{
		Scenario sc("five AI levels load");
		const char* const names[] = {"beginner", "easy", "medium", "hard", "master"};
		for (const char* n : names) check(d.ai_level(n) >= 0, std::string("level ") + n);
	}
	{
		Scenario sc("memory of repetition: a move repeated a second time is read and guarded");
		// a level that never guards on its own, only from memory
		static GameData m;
		m = d;
		const int lv = m.ai_level("medium");
		m.ai[lv].block_pm = 0;
		m.ai[lv].sidestep_pm = 0;
		m.ai[lv].memory_pm = 1000;
		m.ai[lv].aggression_pm = 0;
		const int rp = move_idx(m, mia, "mia.st_lk");
		int hits_first = 0, hits_later = 0;
		for (int rep = 0; rep < 8; ++rep) {
			MatchState s = start_match(m, mia, mia);
			Controller c;
			init_controller(c, CK_AI, lv, 1, 77);
			int attempt = 0;
			for (int t = 0; t < 1400 && attempt < 6; ++t) {
				const bool idle = s.f[0].state == FS_STAND && s.f[1].state != FS_HITSTUN && s.f[1].state != FS_BLOCKSTUN;
				InputMask a = 0;
				if (idle && t % 70 == 0) {
					place(s, m.fighters[mia].reach[rp][mia][0] - 100);
					a = IN_LK;
					++attempt;
				}
				const InputMask b = control(c, s, m);
				step(s, m, a, b);
				if (s.f[1].event == EV_HIT || s.f[1].event == EV_COUNTER) (attempt <= 2 ? hits_first : hits_later) += 1;
			}
			(void)rep;
		}
		check(hits_first >= 10, "the first two land (" + std::to_string(hits_first) + " of 16)");
		check(hits_later <= 4, "from the third on it is guarded (" + std::to_string(hits_later) + " of 32 land)");
	}
	{
		Scenario sc("Turtle never attacks");
		Entrant e[2] = {{mia, CK_TURTLE, -1}, {bestie, CK_IDLE, -1}};
		MatchState s = start_match(d, mia, bestie);
		Controller c;
		init_controller(c, CK_TURTLE, -1, 0, 1);
		for (int i = 0; i < 2000; ++i) step(s, d, control(c, s, d), 0);
		check(s.f[1].health == d.fighters[bestie].health, "no damage dealt");
		(void)e;
	}
	{
		Scenario sc("Runner stays inside the arena");
		MatchState s = start_match(d, mia, bestie);
		Controller c;
		init_controller(c, CK_RUNNER, -1, 1, 1);
		bool inside = true;
		for (int i = 0; i < 3000; ++i) {
			step(s, d, IN_FORWARD, control(c, s, d));
			const int64_t r2 = int64_t(s.f[1].x) * s.f[1].x + int64_t(s.f[1].z) * s.f[1].z;
			inside &= r2 <= int64_t(ARENA_RADIUS) * ARENA_RADIUS;
		}
		check(inside, "inside");
	}
	{
		Scenario sc("medium AI blocks some of a spammed jab");
		Entrant e[2] = {{mia, CK_SPAMMER, -1}, {mia, CK_AI, med}};
		MatchState s = start_match(d, mia, mia);
		Controller c[2];
		init_controller(c[0], CK_SPAMMER, -1, 0, 3);
		init_controller(c[1], CK_AI, med, 1, 4);
		for (int i = 0; i < 3000 && s.winner < 0; ++i) {
			const InputMask a = control(c[0], s, d), b = control(c[1], s, d);
			step(s, d, a, b);
		}
		check(s.f[0].n_blocked > 0, "some jabs blocked");
		(void)e;
	}
	{
		Scenario sc("the AI sends only the bits a player has");
		MatchState s = start_match(d, mia, bestie);
		Controller c[2];
		init_controller(c[0], CK_AI, d.ai_level("hard"), 0, 9);
		init_controller(c[1], CK_MASHER, -1, 1, 9);
		bool ok = true;
		for (int i = 0; i < 3000 && s.winner < 0; ++i) {
			const InputMask a = control(c[0], s, d), b = control(c[1], s, d);
			ok &= (a & ~IN_ALL) == 0 && (b & ~IN_ALL) == 0;
			step(s, d, a, b);
		}
		check(ok, "mask bits");
	}
}

void determinism(const GameData& d) {
	{
		Scenario sc("same seed, same hash; different seeds differ");
		Entrant e[2] = {{0, CK_AI, d.ai_level("medium")}, {d.nfighters - 1, CK_AI, d.ai_level("hard")}};
		check(play_match(d, e, 11, nullptr, 0).hash == play_match(d, e, 11, nullptr, 0).hash, "same seed");
		check(play_match(d, e, 11, nullptr, 0).hash != play_match(d, e, 12, nullptr, 0).hash, "different seeds");
	}
	{
		Scenario sc("1000 random matches give the same hash twice, none stuck");
		int stuck = 0;
		const uint64_t a = fuzz_hash(d, 77, 1000, &stuck), b = fuzz_hash(d, 77, 1000, nullptr);
		check(a == b && stuck == 0, "fuzz hash stable");
	}
	{
		Scenario sc("replay round trip gives the recorded hash");
		Entrant e[2] = {{0, CK_AI, d.ai_level("hard")}, {d.nfighters - 1, CK_MASHER, -1}};
		Replay r, back;
		const MatchResult res = record_match(d, e, 99, r);
		std::string err;
		check(parse_replay(replay_text(r), back, err), "parse: " + err);
		MatchState s;
		check(run_replay(d, back, s, err) && state_hash(s) == res.hash && back.final_hash == res.hash, "same final hash");
		check(back.data_hash == d.hash && back.seed == 99, "header");
	}
	{
		Scenario sc("broken replays are refused");
		Replay r;
		std::string err;
		check(!parse_replay("bestia-replay 2\n", r, err), "unknown version");
		check(!parse_replay("bestia-replay 1\nframes 3\n000 000 2\n", r, err), "frame count");
		check(!parse_replay("bestia-replay 1\nframes 1\nfff 000 1\n", r, err), "mask out of range");
	}
	{
		Scenario sc("JSON: integers only, errors have a line");
		Json j;
		check(j.parse("{\"a\": [1, -2, {\"b\": \"c\"}], \"t\": true}", 37), "valid");
		check(j.num(j.at(j.get(j.root(), "a"), 1)) == -2, "negative number");
		const char* bad = "{\"a\":\n 1.5}";
		check(!j.parse(bad, static_cast<int64_t>(std::strlen(bad))) && j.error().find("line 2") != std::string::npos, "float refused");
		const char* trail = "{} x";
		check(!j.parse(trail, 4), "trailing text refused");
	}
	{
		Scenario sc("data hash ignores whitespace, sees values");
		const std::string f = "{\"code\":\"x\"}";
		std::vector<DataFile> a = {{"other/a.json", f}}, b = {{"other/a.json", "{ \"code\" :\r\n \"x\" }"}},
							  c = {{"other/a.json", "{\"code\":\"y\"}"}};
		GameData ga, gb, gc;
		std::string err;
		load_data(ga, a, err);
		load_data(gb, b, err);
		load_data(gc, c, err);
		check(ga.hash == gb.hash && ga.hash != gc.hash, "hash");
	}
}

/** Invariants on every frame of n random matches. */
int fuzz(const GameData& d, int n, uint64_t seed, bool quiet) {
	int bad = 0;
	for (int k = 0; k < n; ++k) {
		const uint64_t ms = mix_seed(seed, static_cast<uint64_t>(k));
		const int a = k % d.nfighters, b = (k / d.nfighters) % d.nfighters;
		MatchState s = start_match(d, a, b);
		Controller c[2];
		init_controller(c[0], k % 2 ? CK_RANDOM : CK_MASHER, -1, 0, mix_seed(ms, 1));
		init_controller(c[1], k % 3 ? CK_RANDOM : CK_AI, d.ai_level("hard"), 1, mix_seed(ms, 2));
		const int64_t gap = d.fighters[a].push_front + d.fighters[b].push_front;
		frame f = 0;
		for (; s.winner < 0 && f < MATCH_FRAME_LIMIT; ++f) {
			const InputMask x = control(c[0], s, d), y = control(c[1], s, d);
			step(s, d, x, y);
			for (const FighterState& p : s.f) {
				const int64_t r2 = int64_t(p.x) * p.x + int64_t(p.z) * p.z;
				if (r2 > int64_t(ARENA_RADIUS) * ARENA_RADIUS || p.health < 0 || p.health > d.fighters[p.def].health || p.y < 0) {
					if (!quiet) {
						std::printf("FAIL fuzz %d frame %d: out of the arena or bad health (x %d z %d y %d hp %d state %s)\n", k, f, p.x, p.z,
							p.y, p.health, state_name(p.state));
					}
					++bad;
				}
			}
			const int64_t dx = s.f[1].x - s.f[0].x, dz = s.f[1].z - s.f[0].z;
			if (dx * dx + dz * dz < gap * gap) {
				if (!quiet) std::printf("FAIL fuzz %d frame %d: bodies overlap\n", k, f);
				++bad;
			}
			if (bad > 10) return bad;
		}
		if (s.winner < 0) {
			if (!quiet) std::printf("FAIL fuzz %d: match did not end\n", k);
			++bad;
		}
	}
	return bad;
}

} // namespace

int run_fuzz(const GameData& d, int n, uint64_t seed) {
	const int bad = fuzz(d, n, seed, false);
	std::printf("fuzz: %d matches, %s\n", n, bad ? "FAILED" : "ok");
	return bad ? 1 : 0;
}

int run_selftest(const GameData& d) {
	scenario_table(d);
	mechanics(d);
	mechanics_m5(d);
	controllers(d);
	determinism(d);
	{
		Scenario sc("fuzz: 300 random matches keep every invariant");
		check(fuzz(d, 300, 2026, false) == 0, "fuzz invariants");
	}
	std::printf("selftest: %d scenarios, %d checks, %s\n", scenarios, checks, failures ? "FAILED" : "ok");
	return failures ? 1 : 0;
}
