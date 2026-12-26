// Standalone program over BestiaSim, no engine (plan B3). Reads Data/ itself; the core only gets the texts.
//   simcli [--data DIR] --hash                     "<name> <hash>" for every golden run (engine and golden file compare)
//   simcli [--data DIR] --selftest                 scenario tests and invariants
//   simcli [--data DIR] --match P1 C1 P2 C2 SEED [OUT]  one match (C = easy|medium|hard|Novice|Masher|...), optional replay
//   simcli [--data DIR] --replay FILE              plays a replay, checks the data hash and the final hash
//   simcli [--data DIR] --tourney N SEED THREADS DIR  all roster pairs on THREADS threads, JSON summary, worst replays in DIR
//   simcli [--data DIR] --fuzz N SEED              N random matches with invariant checks
//   simcli [--data DIR] --reach                    reach of every move against every fighter
//   simcli [--data DIR] --trace P1 C1 P2 C2 SEED FROM TO  one line per frame of a match (states, inputs, events)
#include "BestiaSim/Replay.h"
#include "BestiaSim/Tourney.h"
#include "tests.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using namespace bestia;
namespace fs = std::filesystem;

static int usage() {
	std::fprintf(stderr,
		"usage: simcli [--data DIR] --hash | --selftest | --match P1 C1 P2 C2 SEED [OUT] | --replay FILE |\n"
		"              --tourney N SEED THREADS DIR | --fuzz N SEED | --reach\n");
	return 2;
}

static bool read_file(const std::string& path, std::string& out) {
	std::ifstream f(path, std::ios::binary);
	if (!f) return false;
	std::ostringstream ss;
	ss << f.rdbuf();
	out = ss.str();
	return true;
}

bool load_dir(const std::string& dir, GameData& d) {
	std::vector<DataFile> files;
	std::error_code ec;
	for (const auto& e : fs::recursive_directory_iterator(dir, ec)) {
		if (!e.is_regular_file() || e.path().extension() != ".json") continue;
		DataFile f;
		f.path = fs::relative(e.path(), dir).generic_string();
		if (!read_file(e.path().string(), f.text)) {
			std::fprintf(stderr, "cannot read %s\n", e.path().string().c_str());
			return false;
		}
		files.push_back(std::move(f));
	}
	if (ec) {
		std::fprintf(stderr, "cannot list %s: %s\n", dir.c_str(), ec.message().c_str());
		return false;
	}
	std::string err;
	if (!load_data(d, files, err)) {
		std::fprintf(stderr, "data: %s\n", err.c_str());
		return false;
	}
	return true;
}

static bool parse_entrant(const GameData& d, const char* fighter, const char* ctrl, Entrant& e) {
	e.fighter = d.fighter(fighter);
	if (e.fighter < 0) return false;
	for (int32_t k = 0; k < CK_COUNT; ++k) {
		if (std::strcmp(ctrl, ctrl_name(k)) == 0) {
			e.kind = k;
			e.ai = -1;
			return k != CK_AI;
		}
	}
	e.kind = CK_AI;
	e.ai = d.ai_level(ctrl);
	return e.ai >= 0;
}

static int cmd_match(const GameData& d, char** a, int n) {
	Entrant e[2];
	if (!parse_entrant(d, a[0], a[1], e[0]) || !parse_entrant(d, a[2], a[3], e[1])) {
		std::fprintf(stderr, "unknown fighter or controller\n");
		return 2;
	}
	const uint64_t seed = std::strtoull(a[4], nullptr, 10);
	Replay r;
	const MatchResult res = record_match(d, e, seed, r);
	std::printf("winner=%d rounds=%d wins=%d-%d timeouts=%d frames=%d hash=%016" PRIx64 "\n", res.winner, res.rounds, res.wins[0],
		res.wins[1], res.timeouts, res.frames, res.hash);
	if (n > 5) {
		std::ofstream(a[5]) << replay_text(r);
		std::printf("replay %s\n", a[5]);
	}
	return 0;
}

static int cmd_replay(const GameData& d, const char* path) {
	std::string text, err;
	Replay r;
	if (!read_file(path, text) || !parse_replay(text, r, err)) {
		std::fprintf(stderr, "%s: %s\n", path, err.empty() ? "cannot read" : err.c_str());
		return 1;
	}
	MatchState s;
	if (!run_replay(d, r, s, err)) {
		std::fprintf(stderr, "%s: %s\n", path, err.c_str());
		return 1;
	}
	const uint64_t h = state_hash(s);
	std::printf("%s %s vs %s %s: winner=%d rounds=%d frames=%zu hash=%016" PRIx64 "\n", r.fighter[0].c_str(), r.ctrl[0].c_str(),
		r.fighter[1].c_str(), r.ctrl[1].c_str(), s.winner, s.round, r.in.size() / 2, h);
	if (r.data_hash != d.hash) {
		std::printf("data hash differs: replay %016" PRIx64 ", data %016" PRIx64 " (the data changed since the recording)\n", r.data_hash,
			d.hash);
		return 1;
	}
	if (h != r.final_hash) {
		std::printf("final hash differs: replay %016" PRIx64 "\n", r.final_hash);
		return 1;
	}
	std::printf("replay ok\n");
	return 0;
}

struct TourneyMatch {
	int32_t a = 0, b = 0, winner = -1, frames = 0, rounds = 0, timeouts = 0;
	uint64_t hash = 0;
	bool stuck = false;
};

static int cmd_tourney(const GameData& d, int64_t n, uint64_t seed, int32_t threads, const std::string& dir) {
	if (n <= 0 || threads <= 0) return usage();
	std::vector<TourneyMatch> res(static_cast<size_t>(n));
	std::atomic<int64_t> next{0};
	const auto t0 = std::chrono::steady_clock::now();
	const int64_t r = roster_size(d);
	auto work = [&]() {
		for (int64_t k = next++; k < n; k = next++) {
			Entrant e[2];
			uint64_t ms = 0;
			tourney_pairing(d, seed, k, e, ms);
			const MatchResult m = play_match(d, e, ms, nullptr, 0, tourney_arena(d, k));
			TourneyMatch& t = res[static_cast<size_t>(k)];
			t.a = static_cast<int32_t>((k % (r * r)) / r);
			t.b = static_cast<int32_t>(k % r);
			t.winner = m.winner;
			t.frames = m.frames;
			t.rounds = m.rounds;
			t.timeouts = m.timeouts;
			t.hash = m.hash;
			t.stuck = m.stuck;
		}
	};
	std::vector<std::thread> pool;
	for (int32_t i = 0; i < threads; ++i) pool.emplace_back(work);
	for (std::thread& t : pool) t.join();
	const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();

	// worst matches: stuck first, then a test bot beating an AI level, then the longest
	std::vector<int64_t> order(static_cast<size_t>(n));
	auto badness = [&](int64_t k) {
		const TourneyMatch& t = res[static_cast<size_t>(k)];
		const int32_t sa = t.a % ROSTER_SLOTS, sb = t.b % ROSTER_SLOTS;
		const bool upset = (t.winner == 0 && sa >= AI_SLOTS && sb < AI_SLOTS) || (t.winner == 1 && sb >= AI_SLOTS && sa < AI_SLOTS);
		return (t.stuck ? int64_t(1) << 40 : 0) + (upset ? int64_t(1) << 30 : 0) + t.frames;
	};
	for (int64_t k = 0; k < n; ++k) order[static_cast<size_t>(k)] = k;
	std::partial_sort(order.begin(), order.begin() + std::min<int64_t>(5, n), order.end(),
		[&](int64_t x, int64_t y) { return badness(x) != badness(y) ? badness(x) > badness(y) : x < y; });
	std::error_code ec;
	fs::create_directories(dir, ec);
	std::vector<std::string> saved;
	for (int64_t i = 0; i < std::min<int64_t>(5, n); ++i) {
		const int64_t k = order[static_cast<size_t>(i)];
		Entrant e[2];
		uint64_t ms = 0;
		tourney_pairing(d, seed, k, e, ms);
		Replay rp;
		record_match(d, e, ms, rp, tourney_arena(d, k));
		const std::string path = dir + "/tourney-" + std::to_string(seed) + "-" + std::to_string(k) + ".bra";
		std::ofstream(path) << replay_text(rp);
		saved.push_back(path);
	}

	Hasher h;
	int64_t stuck = 0, frames = 0, rounds = 0, timeouts = 0;
	std::vector<int64_t> w(static_cast<size_t>(r * r * 3), 0); // [a][b][win, draw, loss] from a's view
	std::vector<int64_t> pr(static_cast<size_t>(r * r * 3), 0); // [a][b][rounds, timeouts, frames] as played (a is P1)
	for (const TourneyMatch& t : res) {
		const size_t pi = static_cast<size_t>(t.a * r + t.b) * 3;
		pr[pi] += t.rounds;
		pr[pi + 1] += t.timeouts;
		pr[pi + 2] += t.frames;
		h.add(t.hash);
		stuck += t.stuck ? 1 : 0;
		frames += t.frames;
		rounds += t.rounds;
		timeouts += t.timeouts;
		const size_t ab = static_cast<size_t>(t.a * r + t.b) * 3, ba = static_cast<size_t>(t.b * r + t.a) * 3;
		if (t.winner == 2) {
			++w[ab + 1];
			++w[ba + 1];
		} else if (t.winner == 0) {
			++w[ab];
			++w[ba + 2];
		} else if (t.winner == 1) {
			++w[ab + 2];
			++w[ba];
		}
	}
	int64_t p1 = 0, p2 = 0;
	for (const TourneyMatch& t : res) {
		if (t.a == t.b) continue;
		p1 += t.winner == 0;
		p2 += t.winner == 1;
	}
	std::printf("{\"matches\":%" PRId64 ",\"threads\":%d,\"seconds\":%.3f,\"stuck\":%" PRId64 ",\"frames\":%" PRId64
				",\"rounds\":%" PRId64 ",\"timeouts\":%" PRId64 ",\"p1_wins\":%" PRId64 ",\"p2_wins\":%" PRId64 ",\"hash\":\"%016" PRIx64 "\",",
		n, threads, secs, stuck, frames, rounds, timeouts, p1, p2, h.h);
	std::printf("\"roster\":[");
	for (int64_t i = 0; i < r; ++i) {
		std::printf("%s{\"fighter\":\"%s\",\"slot\":\"%s\"}", i ? "," : "", d.fighters[i / ROSTER_SLOTS].code,
			roster_slot_name(static_cast<int32_t>(i % ROSTER_SLOTS)));
	}
	std::printf("],\"results\":[");
	for (size_t i = 0; i < w.size(); i += 3) {
		std::printf("%s[%" PRId64 ",%" PRId64 ",%" PRId64 "]", i ? "," : "", w[i], w[i + 1], w[i + 2]);
	}
	std::printf("],\"pair_rounds\":[");
	for (size_t i = 0; i < pr.size(); i += 3) {
		std::printf("%s[%" PRId64 ",%" PRId64 ",%" PRId64 "]", i ? "," : "", pr[i], pr[i + 1], pr[i + 2]);
	}
	std::printf("],\"replays\":[");
	for (size_t i = 0; i < saved.size(); ++i) std::printf("%s\"%s\"", i ? "," : "", saved[i].c_str());
	std::printf("]}\n");
	return stuck ? 1 : 0;
}

static int cmd_trace(const GameData& d, char** a) {
	Entrant e[2];
	if (!parse_entrant(d, a[0], a[1], e[0]) || !parse_entrant(d, a[2], a[3], e[1])) return usage();
	const uint64_t seed = std::strtoull(a[4], nullptr, 10);
	const int from = std::atoi(a[5]), to = std::atoi(a[6]);
	MatchState s = start_match(d, e[0].fighter, e[1].fighter);
	Controller c[2];
	for (int i = 0; i < 2; ++i) init_controller(c[i], e[i].kind, e[i].ai, i, mix_seed(seed, static_cast<uint64_t>(i) + 1));
	while (s.winner < 0 && s.t < to) {
		const InputMask x = control(c[0], s, d), y = control(c[1], s, d);
		step(s, d, x, y);
		if (s.t < from) continue;
		std::printf("%5d r%d d%5d", s.t, s.round, distance(s));
		for (const FighterState& f : s.f) {
			const char* mv = f.move >= 0 ? d.fighters[f.def].moves[f.move].id : "-";
			std::printf(" | %03x %-9s %-12s mf%2d hp%3d ev%d", f.held, state_name(f.state), mv, f.mf, f.health, f.event);
		}
		std::printf("\n");
	}
	return 0;
}

static int cmd_reach(const GameData& d) {
	for (int32_t a = 0; a < d.nfighters; ++a) {
		const FighterDef& f = d.fighters[a];
		for (int32_t m = 0; m < f.nmoves; ++m) {
			std::printf("%-14s", f.moves[m].id);
			for (int32_t b = 0; b < d.nfighters; ++b) {
				std::printf("  vs %s stand %5d crouch %5d", d.fighters[b].code, f.reach[m][b][0], f.reach[m][b][1]);
			}
			std::printf("\n");
		}
	}
	return 0;
}

int main(int argc, char** argv) {
	std::string dir = "Data";
	int i = 1;
	if (argc > 2 && std::strcmp(argv[1], "--data") == 0) {
		dir = argv[2];
		i = 3;
	}
	if (i >= argc) return usage();
	auto data = std::make_unique<GameData>();
	if (!load_dir(dir, *data)) return 1;
	const GameData& d = *data;
	const char* cmd = argv[i];
	char** rest = argv + i + 1;
	const int n = argc - i - 1;
	if (std::strcmp(cmd, "--hash") == 0) {
		for (const GoldenEntry& g : golden_hashes(d)) std::printf("%s %016" PRIx64 "\n", g.name.c_str(), g.hash);
		return 0;
	}
	if (std::strcmp(cmd, "--selftest") == 0) return run_selftest(d);
	if (std::strcmp(cmd, "--match") == 0 && n >= 5) return cmd_match(d, rest, n);
	if (std::strcmp(cmd, "--replay") == 0 && n == 1) return cmd_replay(d, rest[0]);
	if (std::strcmp(cmd, "--tourney") == 0 && n == 4) {
		return cmd_tourney(d, std::strtoll(rest[0], nullptr, 10), std::strtoull(rest[1], nullptr, 10), std::atoi(rest[2]), rest[3]);
	}
	if (std::strcmp(cmd, "--fuzz") == 0 && n == 2) return run_fuzz(d, std::atoi(rest[0]), std::strtoull(rest[1], nullptr, 10));
	if (std::strcmp(cmd, "--reach") == 0) return cmd_reach(d);
	if (std::strcmp(cmd, "--trace") == 0 && n == 7) return cmd_trace(d, rest);
	return usage();
}
