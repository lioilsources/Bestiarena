// bestia is the single entry point for every task in this repo (plan B7): go run ./Tools/bestia <command>
package main

import (
	"fmt"
	"os"
	"os/exec"
	"path/filepath"
	"time"
)

const usage = `usage: go run ./Tools/bestia <command>

  doctor                     machine, engine, Xcode, Metal, disk, engine processes of other projects
  data check                 schema and rules of Data/**/*.json (plan ch. 2.3)
  data report                frame data of every move: advantage on hit and on block
  sim build | test           simcli without the engine: core purity, selftest, golden hashes
  sim test --update          rewrite Tools/simcli/golden.txt (only after an intended rule change)
  sim tourney [--matches N] [--seed S] [--threads T] [--strict]
                             every roster pair on all cores: win matrix, bounds, worst replays in run/replays
  sim match P1 C1 P2 C2 [--seed S] [--out F]  one match (C = easy|medium|hard|Novice|Masher|Spammer|Turtle|Runner)
  sim replay FILE            play a replay, check its data hash and final hash
  ue build | test | levels   engine wrappers; each waits until no other engine process runs
  ue package --platform mac|win64|linux  levels (if missing) + BuildCookRun (+ ue smoke on mac)
  ue smoke                   run the packaged app with -AgentMode, read its result.json
  ue mcp start|stop|list|call|smoke|game  editor on MCP port 8018; smoke = M0 check, game = BestiaToolset in PIE
  ue record [--seconds 60] [--res 1280x720] [--packaged] [--showcase]  headless demo video (CPU vs CPU) -> run/record/<time>/;
                             --showcase: the M5 tour from the title to the ladder ending and film mode, quits by itself
  ue soak [--kos 100] [--speed 8] [--packaged]  CPU vs CPU with the whole presentation until N KOs, no crash
  ue perf [--res 1920x1200] [--frames 2400] [--packaged] [--arena A]  frame time p50/p95/p99 of a demo match, gate p95 < 16.7 ms
  ue play <script> [--out DIR] [--mode M] [--editor]  scripted input with shots and events (docs/hra.md)
  test                       gate: data check + sim test + ue test (ue test skipped without an engine)
  release trailer [--record DIR]  60-90 s trailer from a showcase recording (Tools/pipeline/trailer.py) -> run/share
  release package [--version V]   staged app -> Saved/Release (bundle id, ad hoc signature, smoke) -> run/share zip + sha256
  progress                   plans/progress.yaml -> PROGRESS.md
  lab log <what> <s> [fail] [--machine M] [--at T] [--tool T] [--model M] [--rss MB] [--vram MB] [--cost JSON] [--ref R]
                             append a run made outside bestia to docs/lab/runs.jsonl
  lab report                 docs/lab/runs.jsonl -> docs/lab/summary.md (build, test, package runs log themselves)
  metrics add <key> <value>  append to docs/metrics.yaml
  anim rig | clips | sheets [char...] [--mesh FBX|auto]
                             Blender without a window (Tools/pipeline): reference FBX, clips from poses, contact and
                             silhouette sheets; outputs in run/assets, rows in Assets/MANIFEST.yaml
  anim check                 measurement gate of all clips (python3 -I Tools/pipeline/anim_check.py)
  anim all                   rig + clips + check + sheets for mia and bestie
  assets add <path>... --tool T --licence L [--model M] [--source S] [--prompt P] [--seed N] [--by B]
                             add or refresh manifest rows (hash computed here)
  assets verify              every Assets/MANIFEST.yaml row: file exists under run/, sha256 matches`

func main() {
	if err := os.Chdir(repoRoot()); err != nil {
		fail(err)
	}
	args := os.Args[1:]
	if len(args) == 0 {
		fmt.Println(usage)
		os.Exit(2)
	}
	start := time.Now()
	err := run(args)
	labRecord(args, time.Since(start), err)
	if err != nil {
		fail(err)
	}
	if err := recordDuration(args, time.Since(start)); err != nil {
		fail(err)
	}
}

func run(args []string) error {
	sub, rest := "", []string(nil)
	if len(args) > 1 {
		sub, rest = args[1], args[2:]
	}
	switch args[0] {
	case "doctor":
		return doctor()
	case "test":
		return testAll()
	case "progress":
		return progress()
	case "lab":
		return lab(sub, rest)
	case "data":
		switch sub {
		case "check":
			return dataCheck("Data")
		case "report":
			return dataReport("Data")
		}
	case "sim":
		switch sub {
		case "build":
			return simBuild()
		case "test":
			return simTest(hasFlag(rest, "--update"))
		case "tourney":
			return simTourney(rest)
		case "replay":
			return simReplay(rest)
		case "match":
			return simMatch(rest)
		}
	case "ue":
		return ue(sub, rest)
	case "anim":
		return anim(sub, rest)
	case "assets":
		switch sub {
		case "verify":
			return assetsVerify()
		case "add":
			return assetsAdd(rest)
		}
	case "release":
		return release(sub, rest)
	case "metrics":
		if sub == "add" && len(rest) == 2 {
			return metricsAdd(rest[0], rest[1])
		}
	}
	return fmt.Errorf("unknown command\n\n%s", usage)
}

func testAll() error {
	if err := dataCheck("Data"); err != nil {
		return err
	}
	if err := simTest(false); err != nil {
		return err
	}
	if _, err := enginePath(); err != nil {
		fmt.Println("ue test: SKIPPED,", err)
		return nil
	}
	return ue("test", nil)
}

func repoRoot() string {
	dir, err := os.Getwd()
	if err != nil {
		fail(err)
	}
	for d := dir; ; d = filepath.Dir(d) {
		if _, err := os.Stat(filepath.Join(d, "Bestiarena.uproject")); err == nil {
			return d
		}
		if d == filepath.Dir(d) {
			fail(fmt.Errorf("Bestiarena.uproject not found above %s", dir))
		}
	}
}

func flag(args []string, name string) string {
	for i, a := range args {
		if a == name && i+1 < len(args) {
			return args[i+1]
		}
	}
	return ""
}

func hasFlag(args []string, name string) bool {
	for _, a := range args {
		if a == name {
			return true
		}
	}
	return false
}

func command(name string, args ...string) *exec.Cmd {
	c := exec.Command(name, args...)
	c.Stdout, c.Stderr = os.Stdout, os.Stderr
	return c
}

func fail(err error) {
	fmt.Fprintln(os.Stderr, "bestia:", err)
	os.Exit(1)
}
