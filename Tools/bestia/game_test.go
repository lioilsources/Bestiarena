package main

import (
	"fmt"
	"testing"
)

// The engine replay set: 20 different matches, every fighter on both sides, every controller at least once.
func TestReplaySet(t *testing.T) {
	set := replaySet()
	if len(set) != replayCount {
		t.Fatalf("%d replays, want %d", len(set), replayCount)
	}
	seen := map[string]bool{}
	ctrl := map[string]bool{}
	sides := map[string]bool{}
	for _, r := range set {
		key := fmt.Sprintf("%s %s %s %s %d", r.p1, r.c1, r.p2, r.c2, r.seed)
		if seen[key] {
			t.Errorf("duplicate replay %s", key)
		}
		seen[key] = true
		ctrl[r.c1], ctrl[r.c2] = true, true
		sides["p1 "+r.p1], sides["p2 "+r.p2] = true, true
	}
	for _, c := range []string{"easy", "medium", "hard", "Novice", "Masher", "Spammer", "Turtle", "Runner"} {
		if !ctrl[c] {
			t.Errorf("controller %s never plays", c)
		}
	}
	if len(sides) != 2*len(fighterCodes()) || len(sides) < 4 {
		t.Errorf("fighter sides covered: %v", sides)
	}
}

func TestCompareReplays(t *testing.T) {
	want := map[string]string{"r01-mia-easy-bestie-Spammer": "0123456789abcdef"}
	log := []byte("LogTemp: Display: BestiaReplay r01-mia-easy-bestie-Spammer 0123456789abcdef frames=10\n")
	if err := compareReplays(log, want); err != nil {
		t.Fatal(err)
	}
	if err := compareReplays([]byte("BestiaReplay r01-mia-easy-bestie-Spammer 0123456789abcdee"), want); err == nil {
		t.Fatal("a different hash must fail")
	}
}

// Every pair of fighters is judged, not only a roster of two.
func TestMatchups(t *testing.T) {
	if got := len(matchups([]string{"a", "b"})); got != 1 {
		t.Errorf("2 fighters: %d matchups, want 1", got)
	}
	if got := len(matchups([]string{"a", "b", "c", "d"})); got != 6 {
		t.Errorf("4 fighters: %d matchups, want 6", got)
	}
	if judgeMatches(2) != 100000 || judgeMatches(4) != 400000 {
		t.Errorf("judge sizes %d and %d", judgeMatches(2), judgeMatches(4))
	}
}
