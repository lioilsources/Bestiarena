package main

import (
	"bytes"
	"encoding/json"
	"errors"
	"fmt"
	"math"
	"os"
	"os/exec"
	"runtime"
	"strconv"
	"strings"
	"syscall"
)

const replayDir = "run/replays"

// tourneyOut is the JSON line of `simcli --tourney`.
type tourneyOut struct {
	Matches  int64   `json:"matches"`
	Threads  int     `json:"threads"`
	Seconds  float64 `json:"seconds"`
	Stuck    int64   `json:"stuck"`
	Frames   int64   `json:"frames"`
	Rounds   int64   `json:"rounds"`
	Timeouts int64   `json:"timeouts"`
	P1Wins   int64   `json:"p1_wins"`
	P2Wins   int64   `json:"p2_wins"`
	Hash     string  `json:"hash"`
	Roster   []struct {
		Fighter string `json:"fighter"`
		Slot    string `json:"slot"`
	} `json:"roster"`
	Results [][3]int64 `json:"results"` // [a*len(roster)+b] = win, draw, loss of a against b
	Replays []string   `json:"replays"`
}

// a fighter matchup per AI level needs this many matches before its 45-55 % band means anything (+-3.7 % at 95 %);
// a 100 000-match tourney gives about 780
const minMatchupSample = 700

var tourneySlots = []string{"easy", "medium", "hard", "Novice", "Masher", "Spammer", "Turtle", "Runner"}

// simTourney: sim tourney [--matches N] [--seed S] [--threads T] [--strict]. Every ordered pair of the roster (fighter x
// AI level or test bot) on all cores, the win matrix, the bounds of plan ch. 2.6 and the throughput into the lab log.
func simTourney(rest []string) error {
	n, err := intFlag(rest, "--matches", 10000)
	if err != nil {
		return err
	}
	seed, err := intFlag(rest, "--seed", 1)
	if err != nil {
		return err
	}
	threads, err := intFlag(rest, "--threads", runtime.NumCPU())
	if err != nil {
		return err
	}
	if err := simBuild(); err != nil {
		return err
	}
	var stdout bytes.Buffer
	cmd := exec.Command("./"+simcli, "--tourney", strconv.Itoa(n), strconv.Itoa(seed), strconv.Itoa(threads), replayDir)
	cmd.Stdout, cmd.Stderr = &stdout, os.Stderr
	runErr := cmd.Run()
	var out tourneyOut
	if err := json.Unmarshal(stdout.Bytes(), &out); err != nil {
		return errors.Join(fmt.Errorf("tourney output: %w", err), runErr)
	}
	peak := 0
	if cmd.ProcessState != nil {
		if ru, ok := cmd.ProcessState.SysUsage().(*syscall.Rusage); ok {
			rss := int64(ru.Maxrss)
			if !isDarwin() {
				rss *= 1024
			}
			peak = int(rss >> 20)
		}
	}
	text, failures := tourneySummary(out)
	fmt.Print(text)
	rate := 0.0
	if out.Seconds > 0 {
		rate = float64(out.Matches) / out.Seconds
	}
	fmt.Printf("throughput: %d matches on %d threads in %.1f s = %.0f matches/s, %.1f M frames/s, peak RAM %d MB\n", out.Matches,
		out.Threads, out.Seconds, rate, float64(out.Frames)/out.Seconds/1e6, peak)
	fmt.Printf("worst matches as replays: %s\n", strings.Join(out.Replays, " "))
	labMetrics = map[string]any{"matches": out.Matches, "seed": seed, "cores": out.Threads, "sim_s": roundTo(out.Seconds, 2),
		"matches_per_s": roundTo(rate, 0), "frames": out.Frames, "peak_rss_mb": peak, "stuck": out.Stuck,
		"bounds_failed": len(failures), "hash": out.Hash}
	labPeakRSS = peak
	if out.Stuck > 0 {
		return fmt.Errorf("%d matches did not finish", out.Stuck)
	}
	if runErr != nil {
		return runErr
	}
	if len(failures) > 0 && hasFlag(rest, "--strict") {
		return fmt.Errorf("bounds failed: %s", strings.Join(failures, "; "))
	}
	return nil
}

func intFlag(args []string, name string, def int) (int, error) {
	v := flag(args, name)
	if v == "" {
		return def, nil
	}
	n, err := strconv.Atoi(v)
	if err != nil || n <= 0 {
		return 0, fmt.Errorf("%s needs a positive number", name)
	}
	return n, nil
}

// cell sums the results of every roster pair that matches the row and column filters.
func (t tourneyOut) cell(row, col func(fighter, slot string) bool) (w, d, l int64) {
	r := len(t.Roster)
	for a := 0; a < r; a++ {
		for b := 0; b < r; b++ {
			if !row(t.Roster[a].Fighter, t.Roster[a].Slot) || !col(t.Roster[b].Fighter, t.Roster[b].Slot) || a*r+b >= len(t.Results) {
				continue
			}
			res := t.Results[a*r+b]
			w, d, l = w+res[0], d+res[1], l+res[2]
		}
	}
	return w, d, l
}

func slotIs(s string) func(string, string) bool {
	return func(_, slot string) bool { return slot == s }
}

func pct(part, total int64) float64 {
	if total == 0 {
		return 0
	}
	return 100 * float64(part) / float64(total)
}

// tourneySummary: the win matrix (wins only, from the row's view), the fighter matchup per AI level, side balance,
// round length and the bounds of plan ch. 2.6 that M1 must meet.
func tourneySummary(t tourneyOut) (string, []string) {
	var b strings.Builder
	var failures []string
	bound := func(ok bool, format string, a ...any) {
		mark := "ok  "
		if !ok {
			mark = "FAIL"
			failures = append(failures, fmt.Sprintf(format, a...))
		}
		fmt.Fprintf(&b, "  %s "+format+"\n", append([]any{mark}, a...)...)
	}
	fmt.Fprintf(&b, "tourney: %d matches, %d rounds, stuck %d, hash %s\n\nwin %% of the row against the column (draws are not wins)\n%8s",
		t.Matches, t.Rounds, t.Stuck, t.Hash, "")
	for _, s := range tourneySlots {
		fmt.Fprintf(&b, "%8s", s)
	}
	b.WriteString("\n")
	for _, rs := range tourneySlots {
		fmt.Fprintf(&b, "%8s", rs)
		for _, cs := range tourneySlots {
			w, d, l := t.cell(slotIs(rs), slotIs(cs))
			if w+d+l == 0 {
				fmt.Fprintf(&b, "%8s", "-")
			} else {
				fmt.Fprintf(&b, "%8.0f", pct(w, w+d+l))
			}
		}
		b.WriteString("\n")
	}
	fighters := []string{}
	for _, e := range t.Roster {
		if !contains(fighters, e.Fighter) {
			fighters = append(fighters, e.Fighter)
		}
	}
	b.WriteString("\nbounds (plan ch. 2.6, M1)\n")
	for _, bot := range []string{"Spammer", "Turtle", "Runner"} {
		w, d, l := t.cell(slotIs(bot), slotIs("medium"))
		bound(pct(w, w+d+l) < 25, "%s wins %.1f %% against medium (under 25 %%)", bot, pct(w, w+d+l))
	}
	if len(fighters) == 2 {
		for _, lvl := range []string{"easy", "medium", "hard"} {
			f0 := fighters[0]
			w, d, l := t.cell(func(f, s string) bool { return f == f0 && s == lvl }, func(f, s string) bool { return f != f0 && s == lvl })
			n := w + d + l
			score := pct(2*w+d, 2*n)
			// 95 % interval of a share from n matches: a 10 000-match tourney has about 80 per level, so +-11 %
			ci := 0.0
			if n > 0 {
				ci = 196 * math.Sqrt(score/100*(1-score/100)/float64(n))
			}
			if n < minMatchupSample {
				// +-11 % from 80 matches cannot show a 10 % band: say so instead of passing or failing on noise
				fmt.Fprintf(&b, "  ?    %s vs %s at %s: %.1f %% +- %.1f from %d matches: too few, judge with --matches 100000\n",
					fighters[0], fighters[1], lvl, score, ci, n)
				continue
			}
			bound(score >= 45 && score <= 55, "%s vs %s at %s: %.1f %% +- %.1f from %d matches (45 to 55 %%, draws count half)",
				fighters[0], fighters[1], lvl, score, ci, n)
		}
	}
	b.WriteString("\nfor later milestones (not required in M1)\n")
	side := pct(t.P1Wins, t.P1Wins+t.P2Wins)
	fmt.Fprintf(&b, "  P1 side wins %.1f %% of decided non-mirror matches (48 to 52 %%)\n", side)
	w, d, l := t.cell(slotIs("Novice"), slotIs("easy"))
	fmt.Fprintf(&b, "  Novice vs easy %.1f %% (60 to 85 %%)\n", pct(w, w+d+l))
	w, d, l = t.cell(slotIs("Novice"), slotIs("hard"))
	fmt.Fprintf(&b, "  Novice vs hard %.1f %% (under 10 %%)\n", pct(w, w+d+l))
	if t.Rounds > 0 {
		fmt.Fprintf(&b, "  average round %.1f s, timer decides %.1f %% of rounds (25 to 60 s, under 10 %%)\n",
			float64(t.Frames)/float64(t.Rounds)/60, pct(t.Timeouts, t.Rounds))
	}
	b.WriteString("\n")
	return b.String(), failures
}

// simReplay: sim replay <file> plays a replay and checks its data hash and final hash.
func simReplay(rest []string) error {
	if len(rest) != 1 {
		return fmt.Errorf("usage: sim replay <file.bra>")
	}
	if err := simBuild(); err != nil {
		return err
	}
	return command("./"+simcli, "--replay", rest[0]).Run()
}

// simMatch: sim match <p1> <ctrl1> <p2> <ctrl2> [--seed S] [--out file.bra]
func simMatch(rest []string) error {
	if len(rest) < 4 {
		return fmt.Errorf("usage: sim match <fighter> <easy|medium|hard|Novice|Masher|Spammer|Turtle|Runner> <fighter> <ctrl> [--seed S] [--out F]")
	}
	seed, err := intFlag(rest, "--seed", 1)
	if err != nil {
		return err
	}
	if err := simBuild(); err != nil {
		return err
	}
	args := append([]string{"--match"}, rest[:4]...)
	args = append(args, strconv.Itoa(seed))
	if out := flag(rest, "--out"); out != "" {
		args = append(args, out)
	}
	return command("./"+simcli, args...).Run()
}
