#pragma STDC FP_CONTRACT OFF
#include "BestiaSim/Replay.h"
#include "BestiaSim/Tourney.h"

namespace bestia {

namespace {

std::string hex(uint64_t v, int32_t digits) {
	static const char* const kDigits = "0123456789abcdef";
	std::string s(static_cast<size_t>(digits), '0');
	for (int32_t i = digits - 1; i >= 0; --i, v >>= 4) s[static_cast<size_t>(i)] = kDigits[v & 15];
	return s;
}

bool parse_u64(const std::string& s, int32_t base, uint64_t& out) {
	if (s.empty()) return false;
	uint64_t v = 0;
	for (const char c : s) {
		int32_t dgt = -1;
		if (c >= '0' && c <= '9') dgt = c - '0';
		else if (base == 16 && c >= 'a' && c <= 'f') dgt = c - 'a' + 10;
		if (dgt < 0 || dgt >= base) return false;
		v = v * static_cast<uint64_t>(base) + static_cast<uint64_t>(dgt);
	}
	out = v;
	return true;
}

std::vector<std::string> fields(const std::string& line) {
	std::vector<std::string> out;
	std::string cur;
	for (const char c : line) {
		if (c == ' ' || c == '\t' || c == '\r') {
			if (!cur.empty()) out.push_back(cur);
			cur.clear();
		} else {
			cur.push_back(c);
		}
	}
	if (!cur.empty()) out.push_back(cur);
	return out;
}

} // namespace

std::string entrant_label(const GameData& d, const Entrant& e) {
	std::string who = e.kind == CK_AI && e.ai >= 0 ? std::string("AI:") + d.ai[e.ai].name : ctrl_name(e.kind);
	return who;
}

std::string replay_text(const Replay& r) {
	std::string s = "bestia-replay 1\n";
	s += "data " + hex(r.data_hash, 16) + "\n";
	s += "seed " + std::to_string(r.seed) + "\n";
	s += "p1 " + r.fighter[0] + " " + r.ctrl[0] + "\n";
	s += "p2 " + r.fighter[1] + " " + r.ctrl[1] + "\n";
	if (!r.arena.empty()) s += "arena " + r.arena + "\n";
	s += "frames " + std::to_string(r.in.size() / 2) + "\n";
	s += "winner " + std::to_string(r.winner) + "\n";
	s += "hash " + hex(r.final_hash, 16) + "\n";
	// run-length lines: p1 mask, p2 mask, how many frames
	for (size_t i = 0; i + 1 < r.in.size();) {
		size_t n = 1;
		while (i + 2 * n + 1 < r.in.size() && r.in[i + 2 * n] == r.in[i] && r.in[i + 2 * n + 1] == r.in[i + 1]) ++n;
		s += hex(r.in[i], 3) + " " + hex(r.in[i + 1], 3) + " " + std::to_string(n) + "\n";
		i += 2 * n;
	}
	return s;
}

bool parse_replay(const std::string& text, Replay& r, std::string& err) {
	r = Replay{};
	size_t pos = 0;
	int32_t line_no = 0;
	uint64_t frames = 0;
	bool header = false;
	while (pos < text.size()) {
		size_t end = text.find('\n', pos);
		if (end == std::string::npos) end = text.size();
		const std::vector<std::string> f = fields(text.substr(pos, end - pos));
		pos = end + 1;
		++line_no;
		if (f.empty()) continue;
		const std::string at = "line " + std::to_string(line_no) + ": ";
		uint64_t a = 0, b = 0, n = 0;
		if (f[0] == "bestia-replay") {
			if (f.size() != 2 || f[1] != "1") {
				err = at + "unknown replay version";
				return false;
			}
			header = true;
		} else if (f[0] == "data" && f.size() == 2 && parse_u64(f[1], 16, a)) {
			r.data_hash = a;
		} else if (f[0] == "seed" && f.size() == 2 && parse_u64(f[1], 10, a)) {
			r.seed = a;
		} else if ((f[0] == "p1" || f[0] == "p2") && f.size() == 3) {
			const size_t i = f[0] == "p1" ? 0 : 1;
			r.fighter[i] = f[1];
			r.ctrl[i] = f[2];
		} else if (f[0] == "arena" && f.size() == 2) {
			r.arena = f[1];
		} else if (f[0] == "frames" && f.size() == 2 && parse_u64(f[1], 10, a)) {
			frames = a;
		} else if (f[0] == "winner" && f.size() == 2) {
			r.winner = f[1] == "-1" ? -1 : static_cast<int32_t>(f[1][0] - '0');
		} else if (f[0] == "hash" && f.size() == 2 && parse_u64(f[1], 16, a)) {
			r.final_hash = a;
		} else if (f.size() == 3 && parse_u64(f[0], 16, a) && parse_u64(f[1], 16, b) && parse_u64(f[2], 10, n) && a <= IN_ALL &&
			b <= IN_ALL && n > 0 && n <= static_cast<uint64_t>(MATCH_FRAME_LIMIT)) {
			for (uint64_t k = 0; k < n; ++k) {
				r.in.push_back(static_cast<InputMask>(a));
				r.in.push_back(static_cast<InputMask>(b));
			}
		} else {
			err = at + "not understood";
			return false;
		}
	}
	if (!header) {
		err = "not a bestia replay";
		return false;
	}
	if (frames != r.in.size() / 2) {
		err = "frame count does not match the inputs";
		return false;
	}
	return true;
}

bool run_replay(const GameData& d, const Replay& r, MatchState& out, std::string& err) {
	const int32_t a = d.fighter(r.fighter[0].c_str()), b = d.fighter(r.fighter[1].c_str());
	if (a < 0 || b < 0) {
		err = "unknown fighter in the replay";
		return false;
	}
	int32_t arena = 0;
	if (!r.arena.empty()) {
		arena = d.arena(r.arena.c_str());
		if (arena < 0) {
			err = "unknown arena in the replay";
			return false;
		}
	}
	out = start_match(d, a, b, arena);
	for (size_t i = 0; i + 1 < r.in.size(); i += 2) step(out, d, r.in[i], r.in[i + 1]);
	return true;
}

MatchResult record_match(const GameData& d, const Entrant e[2], uint64_t seed, Replay& out, int32_t arena) {
	out = Replay{};
	out.in.resize(static_cast<size_t>(MATCH_FRAME_LIMIT) * 2);
	const MatchResult res = play_match(d, e, seed, out.in.data(), MATCH_FRAME_LIMIT, arena);
	if (arena > 0 && arena < d.narenas) out.arena = d.arenas[arena].name;
	out.in.resize(static_cast<size_t>(res.frames) * 2);
	out.data_hash = d.hash;
	out.seed = seed;
	for (int32_t i = 0; i < 2; ++i) {
		out.fighter[i] = d.fighters[e[i].fighter].code;
		out.ctrl[i] = entrant_label(d, e[i]);
	}
	out.final_hash = res.hash;
	out.winner = res.winner;
	return res;
}

} // namespace bestia
