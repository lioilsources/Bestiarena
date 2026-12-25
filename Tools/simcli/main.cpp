// Standalone program over BestiaSim, no engine (plan B3).
//   simcli --hash              "<name> <hash>" for every scenario (compared with the engine build and the golden file)
//   simcli --selftest          core tests
//   simcli --run <seed> <frames>  one run, prints the final state
#include "BestiaSim/Match.h"
#include "tests.h"
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace bestia;

static int usage() {
	std::fprintf(stderr, "usage: simcli --hash | --selftest | --run <seed> <frames>\n");
	return 2;
}

int main(int argc, char** argv) {
	if (argc < 2) return usage();
	if (std::strcmp(argv[1], "--hash") == 0) {
		for (const Scenario& sc : SCENARIOS) {
			std::printf("%s %016" PRIx64 "\n", sc.name, state_hash(run_scenario(sc)));
		}
		return 0;
	}
	if (std::strcmp(argv[1], "--selftest") == 0) return run_selftest();
	if (std::strcmp(argv[1], "--run") == 0 && argc == 4) {
		const Scenario sc{"cli", std::strtoull(argv[2], nullptr, 10), static_cast<frame>(std::atoi(argv[3]))};
		const MatchState s = run_scenario(sc);
		std::printf("t=%d winner=%d p1(x=%d hp=%d) p2(x=%d hp=%d) hash=%016" PRIx64 "\n", s.t, s.winner, s.f[0].x,
			s.f[0].health, s.f[1].x, s.f[1].health, state_hash(s));
		return 0;
	}
	return usage();
}
