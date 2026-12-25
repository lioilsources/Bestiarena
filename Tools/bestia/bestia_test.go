package main

import (
	"errors"
	"strings"
	"testing"
)

const goodMove = `{ "id": "a.st_lp", "anim": "a_st_lp", "context": "stand", "input": "LP",
  "frames": { "startup": 10, "active": 2, "recovery": 12 }, "level": "high", "damage": 7, "hitstop": 5,
  "blockstun": 12, "hitstun": 18, "on_counter": "stagger", "reaction": "high_light", "pushback_mm": 200,
  "tracks": "none", "reach_assist_mm": 0, "cancel": [], "hit": [], "events": [], "generated": {} }`

func TestMoveRules(t *testing.T) {
	m, err := parseMove([]byte(goodMove))
	if err != nil {
		t.Fatal(err)
	}
	if errs := checkMoves(map[string]move{m.ID: m}); len(errs) != 0 {
		t.Fatalf("good move refused: %v", errs)
	}
	for name, change := range map[string]func(*move){
		"block advantage": func(m *move) { m.Blockstun = 20 },
		"unknown into":    func(m *move) { m.Cancel = []cancel{{From: 1, To: 2, Into: []string{"a.nope"}}} },
		"window outside":  func(m *move) { m.Cancel = []cancel{{From: 20, To: 40}} },
		"level":           func(m *move) { m.Level = "middle" },
		"input":           func(m *move) { m.Input = "X" },
		"startup":         func(m *move) { m.Frames.Startup = 0 },
		"reaction":        func(m *move) { m.Reaction = "" },
	} {
		bad := m
		change(&bad)
		if len(checkMoves(map[string]move{bad.ID: bad})) == 0 {
			t.Errorf("%s: not caught", name)
		}
	}
	if _, err := parseMove([]byte(strings.Replace(goodMove, `"damage"`, `"dmg"`, 1))); err == nil {
		t.Error("unknown key accepted")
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
	good := `{"exit_code":0,"reason":"exit_request","log":{"errors":0,"warnings":3,"first_errors":[]},"markers":[{"kind":"READY","rest":"map=Empty"}]}`
	if err := judgeSmoke([]byte(good), nil, nil); err != nil {
		t.Fatal(err)
	}
	for name, c := range map[string]struct {
		result string
		runErr error
	}{
		"errors":   {strings.Replace(good, `"errors":0`, `"errors":2`, 1), nil},
		"timeout":  {strings.Replace(good, `"exit_code":0,"reason":"exit_request"`, `"exit_code":124,"reason":"timeout"`, 1), nil},
		"no ready": {strings.Replace(good, `"READY"`, `"BOOT"`, 1), nil},
		"process":  {good, errors.New("exit status 1")},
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
