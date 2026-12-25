package main

import (
	"bufio"
	"encoding/json"
	"fmt"
	"os"
	"os/exec"
	"sort"
	"strconv"
	"strings"
	"syscall"
	"time"
)

// The project is a lab (plans/ROZHODNUTI.md): every build, test and package run is one JSON line in docs/lab/runs.jsonl.
const (
	labRuns    = "docs/lab/runs.jsonl"
	labSummary = "docs/lab/summary.md"
)

type labRun struct {
	What      string  `json:"what"`
	At        string  `json:"at"`
	Machine   string  `json:"machine"`
	DurationS float64 `json:"duration_s"`
	// largest resident set of any finished child process (the engine, the compiler); 0 when nothing was spawned
	PeakRSSMB int    `json:"peak_rss_mb"`
	OK        bool   `json:"ok"`
	Commit    string `json:"commit,omitempty"`
	Engine    string `json:"engine,omitempty"`
	Error     string `json:"error,omitempty"`
	// measured values of the run itself (tourney throughput: matches, cores, matches per second)
	Metrics map[string]any `json:"metrics,omitempty"`
}

// set by a command that measures more than its duration; labRecord writes them with the run
var (
	labMetrics map[string]any
	labPeakRSS int // the measured process alone, when the child total would include the compiler
)

// logged commands: everything that builds, tests or packages
var labbed = map[string]bool{"test": true, "sim build": true, "sim test": true, "data check": true, "ue build": true,
	"ue test": true, "ue levels": true, "ue package": true, "ue smoke": true, "ue mcp": true, "sim tourney": true, "sim replay": true,
	"sim match": true}

func labKey(args []string) string {
	key := args[0]
	if len(args) > 1 && args[0] != "test" {
		key += " " + args[1]
	}
	return key
}

// labRecord appends one run; a failure to write the log never hides the command's own result.
func labRecord(args []string, d time.Duration, runErr error) {
	key := labKey(args)
	if !labbed[key] || hasFlag(args, "--update") {
		return
	}
	if p := flag(args, "--platform"); p != "" {
		key += " " + p
	}
	if len(args) > 2 && args[1] == "mcp" {
		key += " " + args[2]
	}
	r := labRun{What: key, At: time.Now().Format(time.RFC3339), Machine: machine(), DurationS: roundTo(d.Seconds(), 1),
		PeakRSSMB: peakChildRSSMB(), OK: runErr == nil, Commit: gitCommit(), Metrics: labMetrics}
	if labPeakRSS > 0 {
		r.PeakRSSMB = labPeakRSS
	}
	if strings.HasPrefix(key, "ue") || key == "test" {
		r.Engine = engineVersion()
	}
	if runErr != nil {
		r.Error = firstLine(runErr.Error())
	}
	if err := appendJSONLine(labRuns, r); err != nil {
		fmt.Fprintln(os.Stderr, "bestia: lab log:", err)
	}
}

func roundTo(v float64, digits int) float64 {
	f, _ := strconv.ParseFloat(strconv.FormatFloat(v, 'f', digits, 64), 64)
	return f
}

func firstLine(s string) string {
	s, _, _ = strings.Cut(s, "\n")
	if len(s) > 300 {
		s = s[:300]
	}
	return s
}

// peakChildRSSMB: ru_maxrss of the reaped children, bytes on macOS, kilobytes on Linux.
func peakChildRSSMB() int {
	var ru syscall.Rusage
	if err := syscall.Getrusage(syscall.RUSAGE_CHILDREN, &ru); err != nil {
		return 0
	}
	rss := int64(ru.Maxrss)
	if !isDarwin() {
		rss *= 1024
	}
	return int(rss >> 20)
}

func isDarwin() bool {
	_, err := os.Stat("/System/Library/CoreServices/SystemVersion.plist")
	return err == nil
}

// machine describes the hardware without naming it (no host name, the repo is public).
func machine() string {
	if !isDarwin() {
		out, _ := exec.Command("uname", "-sm").Output()
		return strings.TrimSpace(string(out))
	}
	model := strings.TrimSpace(sysctl("hw.model"))
	chip := strings.TrimSpace(sysctl("machdep.cpu.brand_string"))
	ram, _ := strconv.ParseUint(strings.TrimSpace(sysctl("hw.memsize")), 10, 64)
	return fmt.Sprintf("%s, %s, %d GB, macOS %s", model, chip, ram>>30, toolVersion("sw_vers", "-productVersion"))
}

func sysctl(name string) string {
	out, _ := exec.Command("sysctl", "-n", name).Output()
	return string(out)
}

func gitCommit() string {
	out, _ := exec.Command("git", "rev-parse", "--short", "HEAD").Output()
	return strings.TrimSpace(string(out))
}

func engineVersion() string {
	root, err := enginePath()
	if err != nil {
		return ""
	}
	data, err := os.ReadFile(root + "/Engine/Build/Build.version")
	if err != nil {
		return ""
	}
	var v struct{ MajorVersion, MinorVersion, PatchVersion, Changelist int }
	if json.Unmarshal(data, &v) != nil {
		return ""
	}
	return fmt.Sprintf("%d.%d.%d-%d", v.MajorVersion, v.MinorVersion, v.PatchVersion, v.Changelist)
}

func appendJSONLine(path string, v any) error {
	if err := os.MkdirAll("docs/lab", 0o755); err != nil {
		return err
	}
	b, err := json.Marshal(v)
	if err != nil {
		return err
	}
	f, err := os.OpenFile(path, os.O_APPEND|os.O_CREATE|os.O_WRONLY, 0o644)
	if err != nil {
		return err
	}
	defer f.Close()
	_, err = f.Write(append(b, '\n'))
	return err
}

// lab: lab log <what> <seconds> [ok|fail] (a run made outside bestia) | lab report
func lab(sub string, rest []string) error {
	switch sub {
	case "log":
		if len(rest) < 2 {
			break
		}
		s, err := strconv.ParseFloat(rest[1], 64)
		if err != nil {
			return err
		}
		ok := len(rest) < 3 || rest[2] != "fail"
		return appendJSONLine(labRuns, labRun{What: rest[0], At: time.Now().Format(time.RFC3339), Machine: machine(),
			DurationS: s, OK: ok, Commit: gitCommit()})
	case "report":
		runs, err := readRuns(labRuns)
		if err != nil {
			return err
		}
		text := labReport(runs)
		fmt.Print(text)
		return os.WriteFile(labSummary, []byte(text), 0o644)
	}
	return fmt.Errorf("usage: lab log <what> <seconds> [ok|fail] | lab report")
}

func readRuns(path string) ([]labRun, error) {
	f, err := os.Open(path)
	if err != nil {
		return nil, err
	}
	defer f.Close()
	var runs []labRun
	sc := bufio.NewScanner(f)
	for n := 1; sc.Scan(); n++ {
		var r labRun
		if err := json.Unmarshal(sc.Bytes(), &r); err != nil {
			return nil, fmt.Errorf("%s:%d: %w", path, n, err)
		}
		runs = append(runs, r)
	}
	return runs, sc.Err()
}

// labReport: per kind of run the count, successes, median and max duration and peak memory.
func labReport(runs []labRun) string {
	by := map[string][]labRun{}
	for _, r := range runs {
		by[r.What] = append(by[r.What], r)
	}
	kinds := make([]string, 0, len(by))
	for k := range by {
		kinds = append(kinds, k)
	}
	sort.Strings(kinds)
	var b strings.Builder
	b.WriteString("# Laboratoř: souhrn běhů\n\nGENERATED by `bestia lab report` from docs/lab/runs.jsonl. Do not edit.\n\n" +
		"| Běh | Počet | Úspěšné | Medián s | Max s | Max RAM MB | Poslední |\n|---|---|---|---|---|---|---|\n")
	for _, k := range kinds {
		rs := by[k]
		ok, maxRSS := 0, 0
		var ds []float64
		for _, r := range rs {
			if r.OK {
				ok++
				ds = append(ds, r.DurationS)
			}
			if r.PeakRSSMB > maxRSS {
				maxRSS = r.PeakRSSMB
			}
		}
		med, mx := "–", "–"
		if len(ds) > 0 {
			sort.Float64s(ds)
			med = strconv.FormatFloat(ds[len(ds)/2], 'f', 1, 64)
			mx = strconv.FormatFloat(ds[len(ds)-1], 'f', 1, 64)
		}
		fmt.Fprintf(&b, "| %s | %d | %d | %s | %s | %d | %s |\n", k, len(rs), ok, med, mx, maxRSS, rs[len(rs)-1].At)
	}
	return b.String()
}
