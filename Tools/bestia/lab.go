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
	// tool and version (blender 5.3.1, comfyui 0.19.3), model and version, GPU memory, cost, reference (handoff, build,
	// broker job): WORKFLOW ch. 6
	Tool   string `json:"tool,omitempty"`
	Model  string `json:"model,omitempty"`
	VRAMMB int    `json:"vram_mb,omitempty"`
	Cost   any    `json:"cost,omitempty"`
	Ref    string `json:"ref,omitempty"`
	Error  string `json:"error,omitempty"`
	// measured values of the run itself (tourney throughput: matches, cores, matches per second)
	Metrics map[string]any `json:"metrics,omitempty"`
}

// set by a command that measures more than its duration; labRecord writes them with the run
var (
	labMetrics map[string]any
	labPeakRSS int    // the measured process alone, when the child total would include the compiler
	labTool    string // tool and version of the run (blender 5.3.1)
)

// logged commands: everything that builds, tests or packages
var labbed = map[string]bool{"test": true, "sim build": true, "sim test": true, "data check": true, "ue build": true,
	"ue test": true, "ue levels": true, "ue package": true, "ue smoke": true, "ue mcp": true, "sim tourney": true, "sim replay": true,
	"sim match": true, "assets verify": true, "ue record": true, "ue perf": true, "ue play": true,
	"release trailer": true, "release package": true}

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
	r.Tool = labTool
	if strings.HasPrefix(key, "ue") || key == "test" {
		r.Engine = engineVersion()
	}
	if runErr != nil {
		r.Error = publicText(firstLine(runErr.Error()))
	}
	if err := appendJSONLine(labRuns, r); err != nil {
		fmt.Fprintln(os.Stderr, "bestia: lab log:", err)
	}
}

// labStep records one step of a multi-step command (anim all) with the measurements the step left in labMetrics,
// labPeakRSS and labTool, then clears them for the next step.
func labStep(what string, start time.Time, err error) {
	r := labRun{What: what, At: start.Format(time.RFC3339), Machine: machine(), DurationS: roundTo(time.Since(start).Seconds(), 1),
		PeakRSSMB: labPeakRSS, OK: err == nil, Commit: gitCommit(), Tool: labTool, Metrics: labMetrics}
	repoRelative(r.Metrics)
	if err != nil {
		r.Error = firstLine(err.Error())
	}
	if werr := appendJSONLine(labRuns, r); werr != nil {
		fmt.Fprintln(os.Stderr, "bestia: lab log:", werr)
	}
	labMetrics, labPeakRSS, labTool = nil, 0, ""
}

// repoRelative strips the repo root from every string in v, so the public lab log holds no home paths.
func repoRelative(v any) any {
	switch t := v.(type) {
	case string:
		return strings.ReplaceAll(t, repoRoot()+string(os.PathSeparator), "")
	case map[string]any:
		for k, x := range t {
			t[k] = repoRelative(x)
		}
	case []any:
		for i, x := range t {
			t[i] = repoRelative(x)
		}
	}
	return v
}

func roundTo(v float64, digits int) float64 {
	f, _ := strconv.ParseFloat(strconv.FormatFloat(v, 'f', digits, 64), 64)
	return f
}

// publicText drops the checkout and home paths from a message: the run log is in a public repo.
func publicText(s string) string {
	if wd, err := os.Getwd(); err == nil {
		s = strings.ReplaceAll(s, wd+"/", "")
		s = strings.ReplaceAll(s, wd, ".")
	}
	if home, err := os.UserHomeDir(); err == nil && home != "" {
		s = strings.ReplaceAll(s, home, "~")
	}
	return s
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

const labUsage = "usage: lab log <what> <seconds> [fail] [--machine M] [--at RFC3339] [--tool T] [--model M] [--rss MB]" +
	" [--vram MB] [--cost JSON] [--ref R] [--error E] | lab report"

// lab: lab log (a run made outside bestia: GPU jobs, Blender batches, judges, agents) | lab report
func lab(sub string, rest []string) error {
	switch sub {
	case "log":
		r, err := parseLabLog(rest, time.Now(), machine(), gitCommit())
		if err != nil {
			return fmt.Errorf("%w\n%s", err, labUsage)
		}
		return appendJSONLine(labRuns, r)
	case "report":
		runs, err := readRuns(labRuns)
		if err != nil {
			return err
		}
		text := labReport(runs)
		fmt.Print(text)
		return os.WriteFile(labSummary, []byte(text), 0o644)
	}
	return fmt.Errorf("%s", labUsage)
}

// parseLabLog turns `lab log` arguments into a run; now, host and commit are passed in so tests stay deterministic.
func parseLabLog(args []string, now time.Time, host, commit string) (labRun, error) {
	var pos []string
	opt := map[string]string{}
	for i := 0; i < len(args); i++ {
		if strings.HasPrefix(args[i], "--") {
			if i+1 >= len(args) {
				return labRun{}, fmt.Errorf("%s needs a value", args[i])
			}
			opt[strings.TrimPrefix(args[i], "--")] = args[i+1]
			i++
			continue
		}
		pos = append(pos, args[i])
	}
	if len(pos) < 2 || len(pos) > 3 || (len(pos) == 3 && pos[2] != "fail" && pos[2] != "ok") {
		return labRun{}, fmt.Errorf("want <what> <seconds> [ok|fail]")
	}
	s, err := strconv.ParseFloat(pos[1], 64)
	if err != nil {
		return labRun{}, fmt.Errorf("seconds: %w", err)
	}
	r := labRun{What: pos[0], At: now.Format(time.RFC3339), Machine: host, DurationS: s, OK: len(pos) < 3 || pos[2] != "fail",
		Commit: commit, Tool: opt["tool"], Model: opt["model"], Ref: opt["ref"], Error: opt["error"]}
	for k, v := range opt {
		switch k {
		case "machine":
			r.Machine = v
		case "at":
			if _, err := time.Parse(time.RFC3339, v); err != nil {
				return labRun{}, fmt.Errorf("--at: %w", err)
			}
			r.At = v
		case "rss", "vram":
			n, err := strconv.Atoi(v)
			if err != nil {
				return labRun{}, fmt.Errorf("--%s: %w", k, err)
			}
			if k == "rss" {
				r.PeakRSSMB = n
			} else {
				r.VRAMMB = n
			}
		case "cost":
			var c any
			if err := json.Unmarshal([]byte(v), &c); err != nil {
				return labRun{}, fmt.Errorf("--cost is not JSON: %w", err)
			}
			r.Cost = c
		case "tool", "model", "ref", "error":
		default:
			return labRun{}, fmt.Errorf("unknown flag --%s", k)
		}
	}
	return r, nil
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
