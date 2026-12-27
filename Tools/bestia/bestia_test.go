package main

import (
	"encoding/json"
	"errors"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

const goodMove = `{ "id": "a.st_lp", "anim": "a_st_lp", "silhouette": "a_st_lp", "context": "stand", "input": "LP",
  "frames": { "startup": 10, "active": 2, "recovery": 12 }, "level": "high", "damage": 7, "hitstop": 5,
  "blockstun": 12, "hitstun": 18, "on_counter": "stagger", "reaction": "high_light", "pushback_mm": 200,
  "tracks": "none", "reach_assist_mm": 0, "cancel": [], "hit": [{"f": [10, 11], "bone": "hand", "r_mm": 80, "len_mm": 300}],
  "events": [{"f": 10, "sfx": "punch", "fx": "spark"}], "generated": {"root_mm": [], "hit_track": []} }`

func testFighter() fighter {
	cap1 := []capsule{{A: [3]int{0, 200, 0}, B: [3]int{0, 1400, 0}, R: 200}}
	return fighter{Code: "a", Health: 100, Weight: 100, PushFrontMM: 250, WalkFwdMM: 40, WalkBackMM: 30,
		Dash: burst{16, 900}, Backdash: burst{20, 800}, Sidestep: burst{18, 700},
		Jump: struct {
			VY            int `json:"vy"`
			VX            int `json:"vx"`
			Gravity       int `json:"gravity"`
			JuggleGravity int `json:"juggle_gravity"`
		}{50, 30, 3, 2},
		Contexts: map[string]string{"crouch": "low"},
		Body:     map[string][]capsule{"stand": cap1, "crouch": cap1, "air": cap1, "down": cap1},
		Poses:    map[string]map[string][3]int{"stand": {"hand": {200, 1400, 0}}}}
}

func dataOf(ms ...move) dataSet {
	ds := dataSet{fighters: map[string]fighter{"a": testFighter()}, moves: map[string]move{}, owner: map[string]string{}}
	for _, m := range ms {
		ds.moves[m.ID], ds.owner[m.ID] = m, "a"
	}
	return ds
}

func TestMoveRules(t *testing.T) {
	m, err := parseMove([]byte(goodMove))
	if err != nil {
		t.Fatal(err)
	}
	if errs := checkMoves(dataOf(m)); len(errs) != 0 {
		t.Fatalf("good move refused: %v", errs)
	}
	for name, change := range map[string]func(*move){
		"block advantage": func(m *move) { m.Blockstun = 20 },
		"unknown into":    func(m *move) { m.Cancel = []cancel{{From: 1, To: 2, Into: []string{"a.nope"}}} },
		"window outside":  func(m *move) { m.Cancel = []cancel{{From: 20, To: 40}} },
		"self loop":       func(m *move) { m.Cancel = []cancel{{From: 12, To: 14, Into: []string{"a.st_lp"}}} },
		"level":           func(m *move) { m.Level = "middle" },
		"input":           func(m *move) { m.Input = "X" },
		"startup":         func(m *move) { m.Frames.Startup = 0 },
		"reaction":        func(m *move) { m.Reaction = "" },
		"silhouette":      func(m *move) { m.Silhouette = "" },
		"sound":           func(m *move) { m.Events = nil },
		"context":         func(m *move) { m.Context = "crouch" }, // this fighter calls its crouch "low"
		"bone":            func(m *move) { m.Hit = []hitCap{{F: [2]int{10, 11}, Bone: "tail", RMM: 80}} },
		"hit frames":      func(m *move) { m.Hit = []hitCap{{F: [2]int{8, 11}, Bone: "hand", RMM: 80}} },
		"throw input":     func(m *move) { m.Level = "throw" },
		"clip length":     func(m *move) { m.Generated.HitTrack = make([]json.RawMessage, 5) },
		"id prefix":       func(m *move) { m.ID = "b.st_lp" },
	} {
		bad := m
		change(&bad)
		if len(checkMoves(dataOf(bad))) == 0 {
			t.Errorf("%s: not caught", name)
		}
	}
	if _, err := parseMove([]byte(strings.Replace(goodMove, `"damage"`, `"dmg"`, 1))); err == nil {
		t.Error("unknown key accepted")
	}
}

func TestChainDamage(t *testing.T) {
	a, _ := parseMove([]byte(goodMove))
	b := a
	b.ID, b.Damage = "a.st_rp", 60
	a.Cancel = []cancel{{From: 12, To: 14, Into: []string{"a.st_rp"}}}
	// 7 + 60 = 67 > 60 % of 100
	if errs := checkChains(dataOf(a, b)); len(errs) == 0 {
		t.Error("chain over 60 % accepted")
	}
	b.Damage = 40
	if errs := checkChains(dataOf(a, b)); len(errs) != 0 {
		t.Errorf("chain of 47 refused: %v", errs)
	}
}

func TestFighterRules(t *testing.T) {
	if errs := checkFighters(map[string]fighter{"a": testFighter()}); len(errs) != 0 {
		t.Fatal(errs)
	}
	f := testFighter()
	f.Body = map[string][]capsule{"stand": f.Body["stand"]}
	f.Poses["jump"] = map[string][3]int{}
	if errs := checkFighters(map[string]fighter{"a": f}); len(errs) < 3 {
		t.Errorf("missing stances and an unknown pose: %v", errs)
	}
}

func TestTourneySummary(t *testing.T) {
	var out tourneyOut
	for _, f := range []string{"x", "y"} {
		for _, s := range tourneySlots {
			out.Roster = append(out.Roster, struct {
				Fighter string `json:"fighter"`
				Slot    string `json:"slot"`
			}{f, s})
		}
	}
	r := len(out.Roster)
	out.Results = make([][3]int64, r*r)
	for i := range out.Results {
		out.Results[i] = [3]int64{100, 0, 100} // enough matches per pair for the fighter matchup to count
	}
	// the M4 bounds pass: even sides, Novice beats easy 70 % and never beats hard
	out.P1Wins, out.P2Wins = 50, 50
	for i := range out.Results {
		a, b := i/r, i%r
		if out.Roster[a].Slot == "Novice" && out.Roster[b].Slot == "easy" {
			out.Results[i], out.Results[b*r+a] = [3]int64{140, 0, 60}, [3]int64{60, 0, 140}
		}
		if out.Roster[a].Slot == "Novice" && out.Roster[b].Slot == "hard" {
			out.Results[i], out.Results[b*r+a] = [3]int64{0, 0, 200}, [3]int64{200, 0, 0}
		}
	}
	_, failures := tourneySummary(out)
	// bots win 50 % against medium: three failures; the fighter matchup is even
	if len(failures) != 3 {
		t.Fatalf("want 3 failed bounds, got %v", failures)
	}
	for i := range out.Results {
		a, b := i/r, i%r
		if out.Roster[a].Slot == "medium" && out.Roster[b].Slot != "medium" {
			out.Results[i] = [3]int64{200, 0, 0}
		}
		if out.Roster[b].Slot == "medium" && out.Roster[a].Slot != "medium" {
			out.Results[i] = [3]int64{0, 0, 200}
		}
	}
	if _, failures := tourneySummary(out); len(failures) != 0 {
		t.Fatalf("all bounds should pass: %v", failures)
	}
	// an uneven matchup fails, but only with enough matches behind it
	for i := range out.Results {
		a, b := i/r, i%r
		if out.Roster[a].Fighter == "x" && out.Roster[b].Fighter == "y" && out.Roster[a].Slot == out.Roster[b].Slot {
			out.Results[i] = [3]int64{1500, 0, 500}
			out.Results[b*r+a] = [3]int64{500, 0, 1500}
		}
	}
	if _, failures := tourneySummary(out); len(failures) != len(aiLevels) {
		t.Fatalf("want %d failed matchups, got %v", len(aiLevels), failures)
	}
	// round bounds count only the AI levels and Novice: bots that time out every round do not matter, a slow AI does
	out.PairRounds = make([][3]int64, r*r)
	for i := range out.PairRounds {
		a, b := i/r, i%r
		out.PairRounds[i] = [3]int64{10, 0, 10 * 40 * 60}
		if out.Roster[a].Slot == "Turtle" || out.Roster[b].Slot == "Turtle" {
			out.PairRounds[i] = [3]int64{10, 10, 10 * 60 * 60}
		}
	}
	if _, failures := tourneySummary(out); len(failures) != len(aiLevels) {
		t.Fatalf("Turtle timeouts must not count: %v", failures)
	}
	for i := range out.PairRounds {
		if a := i / r; out.Roster[a].Slot == "easy" {
			out.PairRounds[i] = [3]int64{10, 10, 10 * 60 * 60}
		}
	}
	if _, failures := tourneySummary(out); len(failures) != len(aiLevels)+1 {
		t.Fatalf("easy timing out must fail the timer bound: %v", failures)
	}
}

func TestCorePurity(t *testing.T) {
	ok := "#pragma STDC FP_CONTRACT OFF\n#include \"BestiaSim/Match.h\"\n#include <cstdint>\n// a float in a comment is fine\n"
	if err := corePurity("x.cpp", []byte(ok)); err != nil {
		t.Fatal(err)
	}
	for name, src := range map[string]string{
		"pragma":   "#include <cstdint>\n",
		"engine":   "#pragma STDC FP_CONTRACT OFF\n#include \"CoreMinimal.h\"\n",
		"c header": "#pragma STDC FP_CONTRACT OFF\n#include <math.h>\n",
		"float":    "#pragma STDC FP_CONTRACT OFF\nfloat x = 0;\n",
	} {
		if corePurity("x.cpp", []byte(src)) == nil {
			t.Errorf("%s: not caught", name)
		}
	}
}

func TestHashDiff(t *testing.T) {
	want := parseHashes([]byte("a 0000000000000001\nb 0000000000000002\n"))
	if d := hashDiff(want, map[string]string{"a": "0000000000000001", "b": "0000000000000002"}); len(d) != 0 {
		t.Fatal(d)
	}
	if d := hashDiff(want, map[string]string{"a": "0000000000000001", "b": "0000000000000003", "c": "x"}); len(d) != 2 {
		t.Fatalf("want 2 differences, got %v", d)
	}
}

func TestJudgeSmoke(t *testing.T) {
	good := `{"pass":true,"exit_code":0,"exit_name":"ok","reasons":[],"process_exit":0,"crash":null,` +
		`"markers_s":{"ready":0.9},"counters":{"errors_reported":[]},"timings":{"wall_s":1.1},` +
		`"process_result":{"exit_code":0,"reason":"exit_request","log":{"errors":0,"warnings":2,"first_errors":[]}}}`
	if err := judgeSmoke([]byte(good), nil, nil); err != nil {
		t.Fatal(err)
	}
	for name, c := range map[string]struct {
		result string
		runErr error
	}{
		"errors":   {strings.Replace(good, `"errors_reported":[]`, `"errors_reported":["x"]`, 1), nil},
		"timeout":  {strings.Replace(good, `"pass":true,"exit_code":0`, `"pass":false,"exit_code":124`, 1), nil},
		"killed":   {strings.Replace(good, `"process_exit":0`, `"process_exit":-9`, 1), nil},
		"crash":    {strings.Replace(good, `"crash":null`, `"crash":{"kind":"x"}`, 1), nil},
		"no ready": {strings.Replace(good, `"ready":0.9`, `"ready":null`, 1), nil},
		"process":  {good, errors.New("exit status 1")},
		"app errs": {strings.Replace(good, `"errors":0`, `"errors":3`, 1), nil},
		"app exit": {strings.Replace(good, `"exit_code":0,"reason"`, `"exit_code":124,"reason"`, 1), nil},
		"no app":   {good[:strings.Index(good, `,"process_result"`)] + "}", nil},
	} {
		if judgeSmoke([]byte(c.result), nil, c.runErr) == nil {
			t.Errorf("%s: not caught", name)
		}
	}
}

func TestLastEventData(t *testing.T) {
	body := "event: message\ndata: {\"a\":1}\n\nevent: message\ndata: {\"jsonrpc\":\"2.0\",\n" + "data: \"id\":1}\n\n"
	if got := string(lastEventData([]byte(body))); got != `{"jsonrpc":"2.0","id":1}` {
		t.Fatalf("got %q", got)
	}
}

func TestProgressText(t *testing.T) {
	items := []progressItem{
		{ID: "M0-1", Milestone: "M0", Name: "a", Size: "M", Status: "hotovo", Done: "2026-12-25", Evidence: "bestia test"},
		{ID: "M0-2", Milestone: "M0", Name: "b", Size: "S", Status: "blokováno"},
	}
	out, err := progressText([]string{"M0"}, nil, items)
	if err != nil {
		t.Fatal(err)
	}
	if !strings.Contains(out, "| M0 | 2 / 3 | 1 | 0 | 0 |") {
		t.Fatalf("milestone row wrong:\n%s", out)
	}
	items[0].Evidence = ""
	if _, err := progressText([]string{"M0"}, nil, items); err == nil {
		t.Error("hotovo without evidence accepted")
	}
}

func TestLabReport(t *testing.T) {
	runs := []labRun{
		{What: "ue build", DurationS: 200, PeakRSSMB: 900, OK: true, At: "a"},
		{What: "ue build", DurationS: 100, PeakRSSMB: 1200, OK: true, At: "b"},
		{What: "ue build", DurationS: 5, OK: false, At: "c"},
	}
	out := labReport(runs)
	if !strings.Contains(out, "| ue build | 3 | 2 | 200.0 | 200.0 | 1200 | c |") {
		t.Fatalf("report row wrong:\n%s", out)
	}
	if labKey([]string{"ue", "build"}) != "ue build" || labKey([]string{"test"}) != "test" {
		t.Error("lab key")
	}
}

func TestReportRow(t *testing.T) {
	m, _ := parseMove([]byte(goodMove))
	// 18 hitstun - (2 - 1 + 12) = +5, 12 blockstun - 13 = -1
	if got := reportRow(m); !strings.Contains(got, "| +5 | -1 |") {
		t.Fatalf("got %s", got)
	}
}

// An app copied from Binaries/ has no Contents/UE and cannot start; only the staged one counts.
func TestPackagedApps(t *testing.T) {
	root := t.TempDir()
	app := filepath.Join(root, "Mac/Bestiarena.app/Contents")
	if err := os.MkdirAll(filepath.Join(app, "MacOS"), 0o755); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(app, "MacOS/Bestiarena"), nil, 0o755); err != nil {
		t.Fatal(err)
	}
	if got := packagedApps(root); len(got) != 0 {
		t.Fatalf("app without Contents/UE accepted: %v", got)
	}
	if err := os.MkdirAll(filepath.Join(app, "UE"), 0o755); err != nil {
		t.Fatal(err)
	}
	if got := packagedApps(root); len(got) != 1 {
		t.Fatalf("staged app not found: %v", got)
	}
}

func TestSoakKOs(t *testing.T) {
	log := []byte("LogBestiaSession: Display: BestiaAlive phase 2 mode 3 frame 10 kos 3\n" +
		"[2026.12.26-22.47.17:659][ 16]LogBestiaSession: Display: BESTIA_KOS 100 frames=46015\n")
	if got := soakKOs(log); got != 100 {
		t.Fatalf("soakKOs = %d, want 100", got)
	}
	if got := soakKOs([]byte("no marker")); got != 0 {
		t.Fatalf("soakKOs without a marker = %d", got)
	}
}
