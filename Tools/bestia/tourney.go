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
	// [a*len(roster)+b] = rounds, timeouts, frames of the matches a (P1) played against b (P2)
	PairRounds [][3]int64 `json:"pair_rounds"`
	Replays    []string   `json:"replays"`
}

// a fighter matchup per AI level needs this many matches before its 45-55 % band means anything (+-3.7 % at 95 %);
// a 100 000-match tourney gives about 780
// minMatchupSample: a fighter matchup per AI level is judged from this many matches; 100 000 matches over 20 roster
// entries give 500 per level, whose 95 % interval (+-4.4) is narrower than the 45 to 55 % band.
const minMatchupSample = 450

// judgeMatches is the tourney size that gives every matchup 500 matches per AI level: the roster pairs grow with the
// square of the fighters (100 000 for two, 225 000 for three, 400 000 for four).
func judgeMatches(fighters int) int { return 25000 * fighters * fighters }

// matchups are the unordered pairs of different fighters.
func matchups(fighters []string) [][2]string {
	var out [][2]string
	for i, a := range fighters {
		for _, b := range fighters[i+1:] {
			out = append(out, [2]string{a, b})
		}
	}
	return out
}

var tourneySlots = []string{"beginner", "easy", "medium", "hard", "master", "Novice", "Masher", "Spammer", "Turtle", "Runner"}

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

func playSlot(f, slot string) bool { return aiSlot(f, slot) || slot == "Novice" }
func aiSlot(_, slot string) bool   { return contains(aiLevels, slot) }
func botSlot(f, slot string) bool  { return !aiSlot(f, slot) }

// roundsOf sums rounds, timeouts and frames of the matches whose P1 and P2 pass the filters.
func (t tourneyOut) roundsOf(p1, p2 func(fighter, slot string) bool) (rounds, timeouts, frames int64) {
	r := len(t.Roster)
	for a := 0; a < r; a++ {
		for b := 0; b < r; b++ {
			if a*r+b >= len(t.PairRounds) || !p1(t.Roster[a].Fighter, t.Roster[a].Slot) || !p2(t.Roster[b].Fighter, t.Roster[b].Slot) {
				continue
			}
			pr := t.PairRounds[a*r+b]
			rounds, timeouts, frames = rounds+pr[0], timeouts+pr[1], frames+pr[2]
		}
	}
	return rounds, timeouts, frames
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
	for _, pair := range matchups(fighters) {
		for _, lvl := range aiLevels {
			f0, f1 := pair[0], pair[1]
			w, d, l := t.cell(func(f, s string) bool { return f == f0 && s == lvl }, func(f, s string) bool { return f == f1 && s == lvl })
			n := w + d + l
			score := pct(2*w+d, 2*n)
			// 95 % interval of a share from n matches: a 10 000-match tourney has about 80 per level, so +-11 %
			ci := 0.0
			if n > 0 {
				ci = 196 * math.Sqrt(score/100*(1-score/100)/float64(n))
			}
			if n < minMatchupSample {
				// +-11 % from 80 matches cannot show a 10 % band: say so instead of passing or failing on noise
				fmt.Fprintf(&b, "  ?    %s vs %s at %s: %.1f %% +- %.1f from %d matches: too few, judge with --matches %d\n",
					f0, f1, lvl, score, ci, n, judgeMatches(len(fighters)))
				continue
			}
			bound(score >= 45 && score <= 55, "%s vs %s at %s: %.1f %% +- %.1f from %d matches (45 to 55 %%, draws count half)",
				f0, f1, lvl, score, ci, n)
		}
	}
	b.WriteString("\nbounds (plan ch. 2.6, M4)\n")
	// a band is judged only on a sample whose 95 % interval is narrower than the band; a smaller tourney shows it
	band := func(win, n int64, lo, hi float64, minN int64, what string) {
		share := pct(win, n)
		if n < minN {
			fmt.Fprintf(&b, "  ?    %s %.1f %% from %d matches (%.0f to %.0f %%): too few, judge with --matches %d\n", what, share, n, lo, hi, judgeMatches(len(fighters)))
			return
		}
		bound(share >= lo && share <= hi, "%s %.1f %% from %d matches (%.0f to %.0f %%)", what, share, n, lo, hi)
	}
	band(t.P1Wins, t.P1Wins+t.P2Wins, 48, 52, 2400, "P1 side wins of decided non-mirror matches")
	w, d, l := t.cell(slotIs("Novice"), slotIs("easy"))
	band(w, w+d+l, 60, 85, 300, "Novice wins against easy")
	w, d, l = t.cell(slotIs("Novice"), slotIs("hard"))
	bound(pct(w, w+d+l) < 10, "Novice wins %.1f %% against hard (under 10 %%)", pct(w, w+d+l))
	if len(t.PairRounds) > 0 {
		// the round bounds are about real play: the AI levels and Novice among themselves. Pairs of test bots that
		// cannot hurt each other (Turtle, Runner) time out every round and draw up to the round limit by design.
		rounds, timeouts, frames := t.roundsOf(playSlot, playSlot)
		avg := 0.0
		if rounds > 0 {
			avg = float64(frames) / float64(rounds) / 60
		}
		bound(avg >= 25 && avg <= 60, "average round %.1f s among AI levels and Novice (25 to 60 s)", avg)
		bound(pct(timeouts, rounds) < 10, "timer decides %.1f %% of rounds among AI levels and Novice (under 10 %%)", pct(timeouts, rounds))
		rounds, timeouts, _ = t.roundsOf(aiSlot, botSlot)
		r2, t2, _ := t.roundsOf(botSlot, aiSlot)
		fmt.Fprintf(&b, "  info AI levels against test bots: timer decides %.1f %% of rounds\n", pct(timeouts+t2, rounds+r2))
	}
	if t.Rounds > 0 {
		fmt.Fprintf(&b, "  info whole roster: average round %.1f s, timer decides %.1f %% of rounds\n",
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
		return fmt.Errorf("usage: sim match <fighter> <beginner|easy|medium|hard|master|Novice|Masher|Spammer|Turtle|Runner> <fighter> <ctrl> [--seed S] [--out F]")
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
