#pragma STDC FP_CONTRACT OFF
#include "BestiaSim/Data.h"
#include "BestiaSim/Json.h"
#include "BestiaSim/Match.h"
#include <algorithm>
#include <cstring>

namespace bestia {

namespace {

const char* const kCtxNames[CTX_COUNT] = {"stand", "crouch", "jump", "sidestep", "dash", "wakeup", "chain", "throw", "power"};
const char* const kStanceNames[ST_COUNT] = {"stand", "crouch", "air", "down"};

void copy_name(char* dst, const std::string& src) {
	const size_t n = std::min(src.size(), static_cast<size_t>(NAME_LEN - 1));
	std::memcpy(dst, src.data(), n);
	dst[n] = 0;
}

bool starts_with(const std::string& s, const char* p) { return s.compare(0, std::strlen(p), p) == 0; }

std::string stem(const std::string& path) {
	const size_t slash = path.rfind('/');
	std::string base = slash == std::string::npos ? path : path.substr(slash + 1);
	const size_t dot = base.rfind('.');
	return dot == std::string::npos ? base : base.substr(0, dot);
}

/** Hash of a file without the whitespace outside strings: line endings and indentation do not change a replay. */
void hash_text(Hasher& h, const std::string& text) {
	bool in_str = false, esc = false;
	for (const char c : text) {
		if (in_str) {
			if (esc) esc = false;
			else if (c == '\\') esc = true;
			else if (c == '"') in_str = false;
		} else if (c == '"') {
			in_str = true;
		} else if (c == ' ' || c == '\n' || c == '\r' || c == '\t') {
			continue;
		}
		h.add_byte(static_cast<uint8_t>(c));
	}
}

struct Loader {
	const Json& j;
	std::string& err;
	std::string where;

	bool fail(const std::string& what) {
		err = where + ": " + what;
		return false;
	}
	int32_t i32(int32_t obj, const char* key, int32_t fallback) const { return static_cast<int32_t>(j.num(j.get(obj, key), fallback)); }
	bool local(int32_t n, Local& out) {
		if (!j.is(n, J_ARR) || j.node(n).count != 3) return fail("a point is [forward, up, left] in mm");
		out.f = static_cast<mm>(j.num(j.at(n, 0)));
		out.u = static_cast<mm>(j.num(j.at(n, 1)));
		out.s = static_cast<mm>(j.num(j.at(n, 2)));
		return true;
	}
};

int32_t parse_level(const std::string& s) {
	if (s == "high") return LV_HIGH;
	if (s == "mid") return LV_MID;
	if (s == "low") return LV_LOW;
	if (s == "throw") return LV_THROW;
	return -1;
}

int32_t parse_input(const std::string& s) {
	if (s == "LP" || s == "LR") return MI_LP;
	if (s == "RP" || s == "PR") return MI_RP;
	if (s == "LK" || s == "LN") return MI_LK;
	if (s == "RK" || s == "PN") return MI_RK;
	if (s == "LP+LK" || s == "LR+LN") return MI_THROW;
	return -1;
}

int32_t parse_reaction(const std::string& s) {
	if (s == "launch") return RE_LAUNCH;
	if (s == "knockdown") return RE_KNOCKDOWN;
	if (s == "throw") return RE_THROW;
	if (s == "crumple") return RE_CRUMPLE;
	if (s.size() > 6 && s.compare(s.size() - 6, 6, "_heavy") == 0) return RE_HEAVY;
	if (s.size() > 6 && s.compare(s.size() - 6, 6, "_light") == 0) return RE_LIGHT;
	return -1;
}

int32_t parse_counter(const std::string& s) {
	if (s == "none" || s.empty()) return CO_NONE;
	if (s == "stagger") return CO_STAGGER;
	if (s == "launch") return CO_LAUNCH;
	if (s == "knockdown") return CO_KNOCKDOWN;
	if (s == "crumple") return CO_CRUMPLE;
	return -1;
}

int32_t parse_tracks(const std::string& s) {
	if (s == "none" || s.empty()) return TR_NONE;
	if (s == "left") return TR_LEFT;
	if (s == "right") return TR_RIGHT;
	if (s == "both") return TR_BOTH;
	return -1;
}

int32_t bone_index(const FighterDef& f, const std::string& name) {
	for (int32_t i = 0; i < f.nbones; ++i) {
		if (name == f.bone_names[i]) return i;
	}
	return -1;
}

bool load_fighter(FighterDef& f, const Json& j, Loader& L) {
	const int32_t r = j.root();
	copy_name(f.code, j.str(j.get(r, "code")));
	if (!f.code[0]) return L.fail("code missing");
	f.health = L.i32(r, "health", f.health);
	f.weight = L.i32(r, "weight", f.weight);
	f.walk_fwd = L.i32(r, "walk_fwd_mm", f.walk_fwd);
	f.walk_back = L.i32(r, "walk_back_mm", f.walk_back);
	f.push_front = L.i32(r, "push_front_mm", f.push_front);
	f.launch_vy = L.i32(r, "launch_vy", f.launch_vy);
	f.guard = L.i32(r, "guard", f.guard);
	f.assist_cap = L.i32(r, "reach_assist_cap_mm", f.assist_cap);
	const int32_t dash = j.get(r, "dash"), back = j.get(r, "backdash"), ss = j.get(r, "sidestep"), jump = j.get(r, "jump");
	f.dash_frames = L.i32(dash, "frames", f.dash_frames);
	f.dash_mm = L.i32(dash, "mm", f.dash_mm);
	f.backdash_frames = L.i32(back, "frames", f.backdash_frames);
	f.backdash_mm = L.i32(back, "mm", f.backdash_mm);
	f.sidestep_frames = L.i32(ss, "frames", f.sidestep_frames);
	f.sidestep_mm = L.i32(ss, "mm", f.sidestep_mm);
	f.jump_vy = L.i32(jump, "vy", f.jump_vy);
	f.jump_vx = L.i32(jump, "vx", f.jump_vx);
	f.gravity = L.i32(jump, "gravity", f.gravity);
	f.juggle_gravity = L.i32(jump, "juggle_gravity", f.juggle_gravity);
	if (f.health <= 0 || f.gravity <= 0 || f.juggle_gravity <= 0 || f.jump_vy <= 0 || f.dash_frames <= 0 || f.backdash_frames <= 0 || f.sidestep_frames <= 0 ||
		f.push_front <= 0 || f.weight <= 0 || f.guard <= 0 || f.assist_cap < 0) {
		return L.fail("health, gravity, jump vy, move frames, push_front_mm, weight and guard must be positive");
	}
	for (int32_t c = 0; c < CTX_COUNT; ++c) copy_name(f.ctx_names[c], kCtxNames[c]);
	const int32_t ctxs = j.get(r, "contexts");
	for (int32_t c = 0; c < CTX_COUNT; ++c) {
		const int32_t n = j.get(ctxs, kCtxNames[c]);
		if (n >= 0) copy_name(f.ctx_names[c], j.str(n));
	}
	const int32_t body = j.get(r, "body");
	for (int32_t s = 0; s < ST_COUNT; ++s) {
		const int32_t caps = j.get(body, kStanceNames[s]);
		if (!j.is(caps, J_ARR) || j.node(caps).count == 0 || j.node(caps).count > MAX_CAPS) {
			return L.fail(std::string("body.") + kStanceNames[s] + " needs 1 to 4 capsules");
		}
		f.nbody[s] = j.node(caps).count;
		for (int32_t i = 0; i < f.nbody[s]; ++i) {
			const int32_t c = j.at(caps, i);
			if (!L.local(j.get(c, "a"), f.body[s][i].a) || !L.local(j.get(c, "b"), f.body[s][i].b)) return false;
			f.body[s][i].r = L.i32(c, "r", 0);
			if (f.body[s][i].r <= 0) return L.fail("capsule radius must be positive");
		}
	}
	const int32_t poses = j.get(r, "poses");
	if (!j.is(poses, J_OBJ)) return L.fail("poses missing");
	for (int32_t p = j.node(poses).first; p >= 0; p = j.node(p).next) {
		int32_t ctx = -1;
		for (int32_t c = 0; c < CTX_COUNT; ++c) {
			if (j.key(p) == f.ctx_names[c]) ctx = c;
		}
		if (ctx < 0) return L.fail("pose " + j.key(p) + " is not a context of this fighter");
		f.has_pose[ctx] = true;
		for (int32_t b = j.node(p).first; b >= 0; b = j.node(b).next) {
			int32_t bi = bone_index(f, j.key(b));
			if (bi < 0) {
				if (f.nbones >= MAX_BONES) return L.fail("too many bones");
				bi = f.nbones++;
				copy_name(f.bone_names[bi], j.key(b));
			}
			if (!L.local(b, f.pose[ctx][bi])) return false;
		}
	}
	if (!f.has_pose[CTX_STAND]) return L.fail("the stand pose is required");
	for (int32_t c = 0; c < CTX_COUNT; ++c) {
		for (int32_t b = 0; b < f.nbones && !f.has_pose[c]; ++b) f.pose[c][b] = f.pose[CTX_STAND][b];
	}
	for (auto& row : f.move_table) {
		for (int32_t& m : row) m = -1;
	}
	return true;
}

bool load_move(FighterDef& f, MoveDef& m, const Json& j, Loader& L, std::vector<std::vector<std::string>>& into_names) {
	const int32_t r = j.root();
	copy_name(m.id, j.str(j.get(r, "id")));
	const std::string ctx = j.str(j.get(r, "context"));
	m.ctx = -1;
	for (int32_t c = 0; c < CTX_COUNT; ++c) {
		if (ctx == f.ctx_names[c]) m.ctx = c;
	}
	if (m.ctx < 0) return L.fail("context " + ctx + " is not a context of " + f.code);
	m.input = parse_input(j.str(j.get(r, "input")));
	m.level = parse_level(j.str(j.get(r, "level")));
	m.reaction = parse_reaction(j.str(j.get(r, "reaction")));
	m.counter = parse_counter(j.str(j.get(r, "on_counter")));
	m.tracks = parse_tracks(j.str(j.get(r, "tracks")));
	if (m.input < 0 || m.level < 0 || m.reaction < 0 || m.counter < 0 || m.tracks < 0) {
		return L.fail("unknown input, level, reaction, on_counter or tracks");
	}
	const int32_t fr = j.get(r, "frames");
	m.startup = L.i32(fr, "startup", 0);
	m.active = L.i32(fr, "active", 0);
	m.recovery = L.i32(fr, "recovery", -1);
	if (m.startup < 1 || m.active < 1 || m.recovery < 0) return L.fail("frames: startup >= 1, active >= 1, recovery >= 0");
	m.total = m.startup + m.active - 1 + m.recovery;
	m.damage = L.i32(r, "damage", 0);
	m.hitstop = L.i32(r, "hitstop", 0);
	m.blockstun = L.i32(r, "blockstun", 0);
	m.hitstun = L.i32(r, "hitstun", 0);
	m.pushback = L.i32(r, "pushback_mm", 0);
	m.break_window = L.i32(r, "break_window", m.level == LV_THROW ? 20 : 0);
	m.reach_assist = L.i32(r, "reach_assist_mm", 0);
	m.guard_damage = L.i32(r, "guard_damage", m.damage);
	m.ground = (j.num(j.get(r, "ground"), 0) != 0);
	m.cinematic = (j.num(j.get(r, "cinematic"), 0) != 0);
	m.pair_gap = L.i32(j.get(r, "pair"), "gap_mm", 0);
	if (m.damage < 0 || m.hitstop < 0 || m.blockstun < 0 || m.hitstun < 0 || m.pushback < 0 || m.reach_assist < 0 || m.guard_damage < 0 || m.pair_gap < 0) {
		return L.fail("negative numbers");
	}
	const int32_t hits = j.get(r, "hit");
	if (!j.is(hits, J_ARR) || j.node(hits).count < 1 || j.node(hits).count > MAX_HITS) return L.fail("hit needs 1 to 3 capsules");
	m.nhit = j.node(hits).count;
	for (int32_t i = 0; i < m.nhit; ++i) {
		const int32_t h = j.at(hits, i), fs = j.get(h, "f");
		HitDef& hd = m.hit[i];
		hd.f0 = static_cast<frame>(j.num(j.at(fs, 0)));
		hd.f1 = static_cast<frame>(j.num(j.at(fs, 1)));
		hd.bone = bone_index(f, j.str(j.get(h, "bone")));
		hd.r = L.i32(h, "r_mm", 0);
		hd.len = L.i32(h, "len_mm", 0);
		if (hd.bone < 0) return L.fail("unknown bone " + j.str(j.get(h, "bone")));
		if (hd.f0 < m.startup || hd.f1 > m.startup + m.active - 1 || hd.f0 > hd.f1) return L.fail("hit frames outside the active frames");
		if (hd.r <= 0 || hd.len < 0) return L.fail("hit capsule size");
	}
	const int32_t cancels = j.get(r, "cancel");
	m.ncancel = j.is(cancels, J_ARR) ? j.node(cancels).count : 0;
	if (m.ncancel > MAX_CANCELS) return L.fail("too many cancel windows");
	std::vector<std::string> names;
	for (int32_t i = 0; i < m.ncancel; ++i) {
		const int32_t c = j.at(cancels, i), into = j.get(c, "into");
		m.cancel[i].from = L.i32(c, "from", 0);
		m.cancel[i].to = L.i32(c, "to", 0);
		m.cancel[i].n = j.is(into, J_ARR) ? j.node(into).count : 0;
		if (m.cancel[i].n > MAX_INTO) return L.fail("too many cancel targets");
		for (int32_t k = 0; k < m.cancel[i].n; ++k) names.push_back(j.str(j.at(into, k)));
	}
	into_names.push_back(names);
	return true;
}

bool load_ai(AiDef& a, const Json& j, Loader& L, const std::string& name) {
	const int32_t r = j.root();
	copy_name(a.name, name);
	a.reaction = L.i32(r, "reaction_frames", a.reaction);
	a.think = L.i32(r, "think_frames", a.think);
	a.block_pm = L.i32(r, "block_pm", a.block_pm);
	a.punish_pm = L.i32(r, "punish_pm", a.punish_pm);
	a.sidestep_pm = L.i32(r, "sidestep_pm", a.sidestep_pm);
	a.throw_break_pm = L.i32(r, "throw_break_pm", a.throw_break_pm);
	a.low_pm = L.i32(r, "low_pm", a.low_pm);
	a.throw_pm = L.i32(r, "throw_pm", a.throw_pm);
	a.aggression_pm = L.i32(r, "aggression_pm", a.aggression_pm);
	a.juggle_pm = L.i32(r, "juggle_pm", a.juggle_pm);
	a.roll_pm = L.i32(r, "roll_pm", a.roll_pm);
	a.chain_pm = L.i32(r, "chain_pm", a.chain_pm);
	a.dash_pm = L.i32(r, "dash_pm", a.dash_pm);
	a.adapt_pm = L.i32(r, "adapt_pm", a.adapt_pm);
	a.sloppy_pm = L.i32(r, "sloppy_pm", a.sloppy_pm);
	a.chase_pm = L.i32(r, "chase_pm", a.chase_pm);
	a.memory_pm = L.i32(r, "memory_pm", a.memory_pm);
	a.power_pm = L.i32(r, "power_pm", a.power_pm);
	a.ground_pm = L.i32(r, "ground_pm", a.ground_pm);
	a.wakeup_pm = L.i32(r, "wakeup_pm", a.wakeup_pm);
	if (a.reaction < 0 || a.reaction >= 60 || a.think < 1) return L.fail("reaction_frames 0..59, think_frames >= 1");
	return true;
}

} // namespace

int32_t GameData::fighter(const char* code) const {
	for (int32_t i = 0; i < nfighters; ++i) {
		if (std::strcmp(fighters[i].code, code) == 0) return i;
	}
	return -1;
}

int32_t GameData::arena(const char* name) const {
	for (int32_t i = 0; i < narenas; ++i) {
		if (std::strcmp(arenas[i].name, name) == 0) return i;
	}
	return -1;
}

int32_t GameData::ai_level(const char* name) const {
	for (int32_t i = 0; i < nai; ++i) {
		if (std::strcmp(ai[i].name, name) == 0) return i;
	}
	return -1;
}

bool load_data(GameData& out, std::vector<DataFile> files, std::string& err) {
	out = GameData{};
	std::sort(files.begin(), files.end(), [](const DataFile& a, const DataFile& b) { return a.path < b.path; });
	Hasher h;
	for (const DataFile& f : files) {
		hash_text(h, f.path);
		hash_text(h, f.text);
	}
	out.hash = h.h;
	Json j;
	// fighters first: moves refer to their contexts and bones
	for (const DataFile& file : files) {
		if (!starts_with(file.path, "fighters/")) continue;
		Loader L{j, err, file.path};
		if (!j.parse(file.text.data(), static_cast<int64_t>(file.text.size()))) return L.fail(j.error());
		if (out.nfighters >= MAX_FIGHTERS) return L.fail("too many fighters");
		if (!load_fighter(out.fighters[out.nfighters], j, L)) return false;
		++out.nfighters;
	}
	std::vector<std::vector<std::string>> into_names[MAX_FIGHTERS];
	for (const DataFile& file : files) {
		if (!starts_with(file.path, "moves/")) continue;
		Loader L{j, err, file.path};
		const std::string rest = file.path.substr(6);
		const int32_t fi = out.fighter(rest.substr(0, rest.find('/')).c_str());
		if (fi < 0) return L.fail("moves of an unknown fighter");
		FighterDef& f = out.fighters[fi];
		if (!j.parse(file.text.data(), static_cast<int64_t>(file.text.size()))) return L.fail(j.error());
		if (f.nmoves >= MAX_MOVES) return L.fail("too many moves");
		MoveDef& m = f.moves[f.nmoves];
		if (!load_move(f, m, j, L, into_names[fi])) return false;
		if (f.move_table[m.ctx][m.input] >= 0) return L.fail("two moves share context and input");
		f.move_table[m.ctx][m.input] = f.nmoves++;
	}
	for (int32_t fi = 0; fi < out.nfighters; ++fi) {
		FighterDef& f = out.fighters[fi];
		for (int32_t mi = 0; mi < f.nmoves; ++mi) {
			MoveDef& m = f.moves[mi];
			size_t k = 0;
			for (int32_t c = 0; c < m.ncancel; ++c) {
				for (int32_t n = 0; n < m.cancel[c].n; ++n, ++k) {
					int32_t target = -1;
					for (int32_t t = 0; t < f.nmoves; ++t) {
						if (into_names[fi][static_cast<size_t>(mi)][k] == f.moves[t].id) target = t;
					}
					if (target < 0) {
						err = std::string(m.id) + ": cancel into unknown move " + into_names[fi][static_cast<size_t>(mi)][k];
						return false;
					}
					m.cancel[c].into[n] = target;
				}
			}
		}
	}
	for (const DataFile& file : files) {
		if (!starts_with(file.path, "ai/")) continue;
		Loader L{j, err, file.path};
		if (!j.parse(file.text.data(), static_cast<int64_t>(file.text.size()))) return L.fail(j.error());
		if (out.nai >= MAX_AI) return L.fail("too many AI levels");
		if (!load_ai(out.ai[out.nai], j, L, stem(file.path))) return false;
		++out.nai;
	}
	for (const DataFile& file : files) {
		if (!starts_with(file.path, "arenas/")) continue;
		Loader L{j, err, file.path};
		if (!j.parse(file.text.data(), static_cast<int64_t>(file.text.size()))) return L.fail(j.error());
		if (out.narenas >= MAX_ARENAS) return L.fail("too many arenas");
		ArenaDef& a = out.arenas[out.narenas];
		copy_name(a.name, stem(file.path));
		a.radius = L.i32(j.root(), "radius_mm", a.radius);
		a.walls = j.num(j.get(j.root(), "walls"), 0) != 0;
		if (a.radius < 3000 || a.radius > 20000) return L.fail("radius_mm 3000..20000");
		++out.narenas;
	}
	if (out.nfighters == 0) {
		err = "no fighters in the data";
		return false;
	}
	compute_reach(out);
	return true;
}

} // namespace bestia
