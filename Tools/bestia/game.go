package main

// M2: the game itself. Replays for the engine test, running the game (editor -game or the packaged app) offscreen,
// the one-minute demo video, frame time statistics and scripted play for the fresh-player judge.

import (
	"bufio"
	"bytes"
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"os/exec"
	"path/filepath"
	"regexp"
	"slices"
	"sort"
	"strconv"
	"strings"
	"time"
)

const (
	arenaMap        = "/Game/Maps/Arena"
	arenaFile       = "Content/Maps/Arena.umap"
	engineReplayDir = "Saved/BestiaReplays" // the engine test reads them here (internal disk, next to the project)
	replayCount     = 20
)

// replaySpec is one simcli match of the engine replay set: fighters, controllers and a seed.
type replaySpec struct {
	p1, c1, p2, c2 string
	seed           int
}

// replaySet covers every fighter on both sides, the three AI levels and every test bot.
func replaySet() []replaySpec {
	ctrl := []string{"easy", "medium", "hard", "Novice", "Masher", "Spammer", "Turtle", "Runner", "Random"}
	codes := fighterCodes()
	var fighters [][2]string
	for shift := range codes { // mirrors last, so every fighter meets another one first
		for i, c := range codes {
			fighters = append(fighters, [2]string{c, codes[(i+shift+1)%len(codes)]})
		}
	}
	var out []replaySpec
	for k := 0; len(out) < replayCount; k++ {
		f := fighters[k%len(fighters)]
		out = append(out, replaySpec{f[0], ctrl[k%len(ctrl)], f[1], ctrl[(k*4+2)%len(ctrl)], 1000 + 7*k})
	}
	return out
}

// writeReplays records the replay set with simcli into Saved/BestiaReplays and returns name -> final hash.
func writeReplays() (map[string]string, error) {
	if err := simBuild(); err != nil {
		return nil, err
	}
	if err := os.RemoveAll(engineReplayDir); err != nil {
		return nil, err
	}
	if err := os.MkdirAll(engineReplayDir, 0o755); err != nil {
		return nil, err
	}
	want := map[string]string{}
	for i, r := range replaySet() {
		name := fmt.Sprintf("r%02d-%s-%s-%s-%s", i+1, r.p1, r.c1, r.p2, r.c2)
		path := filepath.Join(engineReplayDir, name+".bra")
		if out, err := exec.Command("./"+simcli, "--match", r.p1, r.c1, r.p2, r.c2, strconv.Itoa(r.seed), path).CombinedOutput(); err != nil {
			return nil, fmt.Errorf("simcli --match %s: %w: %s", name, err, out)
		}
		h, err := replayHash(path)
		if err != nil {
			return nil, err
		}
		want[name] = h
	}
	fmt.Printf("ue test: %d replays recorded by simcli in %s\n", len(want), engineReplayDir)
	return want, nil
}

var replayHashLine = regexp.MustCompile(`(?m)^hash ([0-9a-f]{16})$`)

func replayHash(path string) (string, error) {
	data, err := os.ReadFile(path)
	if err != nil {
		return "", err
	}
	m := replayHashLine.FindSubmatch(data)
	if m == nil {
		return "", fmt.Errorf("%s: no hash line", path)
	}
	return string(m[1]), nil
}

var replayLogLine = regexp.MustCompile(`BestiaReplay (r\d\d-\S+) ([0-9a-f]{16})`)

// compareReplays: every replay the engine played ended on simcli's final hash (plan M2, first gate).
func compareReplays(log []byte, want map[string]string) error {
	have := map[string]string{}
	for _, m := range replayLogLine.FindAllSubmatch(log, -1) {
		have[string(m[1])] = string(m[2])
	}
	if diff := hashDiff(want, have); len(diff) > 0 {
		return fmt.Errorf("engine replays differ from simcli: %s", strings.Join(diff, ", "))
	}
	fmt.Printf("ue test: %d/%d replays end on simcli's hash in the game loop\n", len(want), len(want))
	if labMetrics == nil {
		labMetrics = map[string]any{}
	}
	labMetrics["replays_identical"] = len(want)
	return nil
}

// gameRun is one run of the game.
type gameRun struct {
	name     string   // log name in run/
	args     []string // Bestia arguments
	resX     int
	resY     int
	packaged bool
	limit    time.Duration
}

// runGame starts the game offscreen (-AgentMode renders without a window unless -nullrhi) and returns its output.
func (e engine) runGame(g gameRun) ([]byte, error) {
	common := []string{"-AgentMode", "-AgentModeTextStdOut", "-stdout", "-windowed", fmt.Sprintf("-ResX=%d", g.resX), fmt.Sprintf("-ResY=%d", g.resY),
		fmt.Sprintf("-ExitTimeout=%d", int(scaleLimit(g.limit).Seconds())), fmt.Sprintf("-NoProgressTimeout=%d", int(scaleLimit(120*time.Second).Seconds())), "-nosound"}
	if g.packaged {
		apps := packagedApps(stagedBuilds)
		if len(apps) == 0 {
			return nil, errors.New("no packaged app in " + stagedBuilds + ", run ue package --platform mac")
		}
		return loggedNow(g.name, g.limit+time.Minute, apps[0], append(common, g.args...)...)
	}
	if _, err := os.Stat(arenaFile); err != nil {
		if err := e.levels(); err != nil {
			return nil, err
		}
	}
	args := append([]string{e.project, arenaMap, "-game", mcpOff}, common...)
	return logged(g.name, g.limit+time.Minute, e.editor, append(args, g.args...)...)
}

// gameFlags reads the common flags of the game commands.
func gameFlags(args []string, defX, defY int) (resX, resY int, packaged bool, err error) {
	resX, resY = defX, defY
	if r := flag(args, "--res"); r != "" {
		if _, err := fmt.Sscanf(r, "%dx%d", &resX, &resY); err != nil {
			return 0, 0, false, fmt.Errorf("--res WxH: %w", err)
		}
	}
	return resX, resY, hasFlag(args, "--packaged"), nil
}

// record: a headless one-minute video of a CPU vs CPU match (plan M2). Frames come from the game viewport (HUD
// included) as JPEG, ffmpeg encodes them at 60 fps.
func (e engine) record(args []string) error {
	seconds := 60
	if s := flag(args, "--seconds"); s != "" {
		seconds, _ = strconv.Atoi(s)
	}
	resX, resY, packaged, err := gameFlags(args, 1280, 720)
	if err != nil {
		return err
	}
	stamp := time.Now().Format("20060102-150405")
	dir, err := filepath.Abs(filepath.Join("run/record", stamp))
	if err != nil {
		return err
	}
	// frames go to the internal disk: tens of thousands of JPEGs on the external run/ disk stalled the game
	// thread behind the writes (watchdog hang in the showcase's film, docs/overeni.md); only the video lands in run/
	frames, err := filepath.Abs(filepath.Join("Saved/BestiaRecord", stamp))
	if err != nil {
		return err
	}
	defer os.RemoveAll(frames)
	if err := os.MkdirAll(dir, 0o755); err != nil {
		return err
	}
	if err := os.MkdirAll(frames, 0o755); err != nil {
		return err
	}
	seed := flag(args, "--seed")
	if seed == "" {
		seed = "3"
	}
	n := seconds * 60
	start := time.Now()
	// --showcase: the autopilot tour (M5) from the title through the move list, settings and the ladder to the ending
	// and film mode; it quits by itself, --seconds is then only the upper bound
	showcase := hasFlag(args, "--showcase")
	gameArgs := []string{"-BestiaMode=demo", "-BestiaSeed=" + seed, "-BestiaRecord=" + frames, fmt.Sprintf("-BestiaFrames=%d", n),
		"-BestiaEvents=" + filepath.Join(dir, "events.jsonl")}
	name := "demo"
	if showcase {
		gameArgs[0] = "-BestiaMode=title"
		gameArgs = append(gameArgs, "-BestiaShowcase")
		name = "showcase"
	}
	out, runErr := e.runGame(gameRun{name: "ue-record", resX: resX, resY: resY, packaged: packaged, limit: time.Duration(seconds*12+300) * time.Second,
		args: gameArgs})
	capture := time.Since(start)
	got, _ := filepath.Glob(filepath.Join(frames, "frame_*.jpg"))
	if showcase && len(got) > 0 {
		n = len(got)
	}
	if !bytes.Contains(out, []byte("BESTIA_SESSION_DONE")) || len(got) < n {
		return fmt.Errorf("ue record: %d of %d frames, no BESTIA_SESSION_DONE (see run/ue-record.log): %v", len(got), n, runErr)
	}
	mp4 := filepath.Join(dir, fmt.Sprintf("%s-%ds.mp4", name, n/60))
	enc := time.Now()
	if err := encodeVideo(frames, mp4); err != nil {
		return err
	}
	info, err := os.Stat(mp4)
	if err != nil {
		return err
	}
	dur := probeSeconds(mp4)
	// keep three frames as stills, drop the rest (thousands of JPEGs)
	for _, k := range []int{n / 6, n / 2, n - 1} {
		if b, err := os.ReadFile(filepath.Join(frames, fmt.Sprintf("frame_%05d.jpg", k))); err == nil { // frames are on another disk
			_ = os.WriteFile(filepath.Join(dir, fmt.Sprintf("still_%05d.jpg", k)), b, 0o644)
		}
	}
	_ = os.RemoveAll(frames)
	fmt.Printf("ue record: %s (%.1f s video, %d frames %dx%d, %.1f MB; capture %.0f s, encode %.0f s)\n", mp4, dur, n, resX, resY,
		float64(info.Size())/1e6, capture.Seconds(), time.Since(enc).Seconds())
	labMetrics = map[string]any{"video": relRun(mp4), "video_s": roundTo(dur, 2), "frames": n, "res": fmt.Sprintf("%dx%d", resX, resY),
		"size_mb": roundTo(float64(info.Size())/1e6, 1), "capture_s": roundTo(capture.Seconds(), 1), "packaged": packaged}
	if err := os.WriteFile("run/record/latest.txt", []byte(mp4+"\n"), 0o644); err != nil {
		return err
	}
	if dur < float64(n/60)-0.5 {
		return fmt.Errorf("ue record: video is %.1f s, wanted %d s", dur, seconds)
	}
	return nil
}

func relRun(p string) string {
	if i := strings.Index(p, "/run/"); i >= 0 {
		return p[i+1:]
	}
	return p
}

// encodeVideo: H.264 with libx264 when ffmpeg has it, else the macOS hardware encoder.
func encodeVideo(frames, mp4 string) error {
	in := filepath.Join(frames, "frame_%05d.jpg")
	codecs, _ := exec.Command("ffmpeg", "-hide_banner", "-encoders").Output()
	codec := []string{"-c:v", "h264_videotoolbox", "-b:v", "8M"}
	if bytes.Contains(codecs, []byte("libx264")) {
		codec = []string{"-c:v", "libx264", "-preset", "medium", "-crf", "20"}
	}
	args := append([]string{"-y", "-hide_banner", "-loglevel", "error", "-framerate", "60", "-i", in}, codec...)
	args = append(args, "-pix_fmt", "yuv420p", "-movflags", "+faststart", mp4)
	if out, err := exec.Command("ffmpeg", args...).CombinedOutput(); err != nil {
		return fmt.Errorf("ffmpeg: %w: %s", err, out)
	}
	return nil
}

func probeSeconds(path string) float64 {
	out, err := exec.Command("ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", path).Output()
	if err != nil {
		return 0
	}
	v, _ := strconv.ParseFloat(strings.TrimSpace(string(out)), 64)
	return v
}

// perfStats is the session's frame time JSON (ABestiaSession::FrameStatsJson).
type perfStats struct {
	Frames    int     `json:"frames"`
	Res       []int   `json:"res"`
	MeanMs    float64 `json:"mean_ms"`
	P50Ms     float64 `json:"p50_ms"`
	P95Ms     float64 `json:"p95_ms"`
	P99Ms     float64 `json:"p99_ms"`
	MaxMs     float64 `json:"max_ms"`
	GpuP50Ms  float64 `json:"gpu_p50_ms"`
	GpuP95Ms  float64 `json:"gpu_p95_ms"`
	GameP95Ms float64 `json:"game_p95_ms"`
	RendP95Ms float64 `json:"render_p95_ms"`
	RHI       string  `json:"rhi"`
}

// perfBudgetMs is the M2 gate: p95 frame time under 16.7 ms (60 fps) at 1920x1200.
const perfBudgetMs = 16.7

// perf: a demo match offscreen without frame cap or vsync; the session measures every frame after a warm-up.
func (e engine) perf(args []string) error {
	resX, resY, packaged, err := gameFlags(args, 1920, 1200)
	if err != nil {
		return err
	}
	frames := 2400
	if s := flag(args, "--frames"); s != "" {
		frames, _ = strconv.Atoi(s)
	}
	path, err := filepath.Abs("run/perf.json")
	if err != nil {
		return err
	}
	_ = os.Remove(path)
	out, runErr := e.runGame(gameRun{name: "ue-perf", resX: resX, resY: resY, packaged: packaged, limit: 10 * time.Minute,
		args: append([]string{"-BestiaMode=demo", "-BestiaSeed=5", "-BestiaPerf=" + path, fmt.Sprintf("-BestiaFrames=%d", frames)}, execArg(args)...)})
	data, err := os.ReadFile(path)
	if err != nil {
		return fmt.Errorf("ue perf: no %s (see run/ue-perf.log): %w", path, errors.Join(err, runErr))
	}
	var p perfStats
	if err := json.Unmarshal(data, &p); err != nil {
		return err
	}
	fmt.Printf("ue perf: %d frames at %dx%d (%s, %s): p50 %.2f ms, p95 %.2f ms, p99 %.2f ms, max %.1f ms; GPU p95 %.2f ms, game p95 %.2f, render p95 %.2f\n",
		p.Frames, resX, resY, p.RHI, map[bool]string{true: "packaged", false: "editor -game"}[packaged], p.P50Ms, p.P95Ms, p.P99Ms, p.MaxMs, p.GpuP95Ms, p.GameP95Ms, p.RendP95Ms)
	labMetrics = map[string]any{"frames": p.Frames, "res": fmt.Sprintf("%dx%d", resX, resY), "p50_ms": p.P50Ms, "p95_ms": p.P95Ms, "p99_ms": p.P99Ms,
		"max_ms": p.MaxMs, "gpu_p95_ms": p.GpuP95Ms, "game_p95_ms": p.GameP95Ms, "render_p95_ms": p.RendP95Ms, "rhi": p.RHI, "packaged": packaged, "arena": flag(args, "--arena")}
	metricErr := metricsAdd(fmt.Sprintf("ue_perf_p95_ms_%dx%d_%s", resX, resY, map[bool]string{true: "packaged", false: "editor"}[packaged]),
		strconv.FormatFloat(p.P95Ms, 'f', 2, 64))
	if metricErr != nil {
		return metricErr
	}
	if bytes.Contains(out, []byte("threadgroup memory")) {
		fmt.Println("ue perf: Metal rejected compute kernels in this run (threadgroup memory), see run/ue-perf.log")
	}
	if p.P95Ms >= perfBudgetMs {
		return fmt.Errorf("ue perf: p95 %.2f ms is over the %.1f ms budget", p.P95Ms, perfBudgetMs)
	}
	return nil
}

// play: scripted input for the fresh-player judge. The script holds timed key events, shots and quit; the game runs
// one core step per frame, so the same script gives the same game. Output: events.jsonl, shots and the log in --out.
func (e engine) play(args []string) error {
	if len(args) == 0 || strings.HasPrefix(args[0], "--") {
		return errors.New("usage: ue play <script> [--out DIR] [--mode title|vs|training|demo|versus|ladder|film] [--p1 CODE] [--p2 CODE] [--no-intro] [--frames N] [--res WxH] [--editor]")
	}
	script, err := filepath.Abs(args[0])
	if err != nil {
		return err
	}
	if _, err := os.Stat(script); err != nil {
		return err
	}
	resX, resY, _, err := gameFlags(args, 1280, 800)
	if err != nil {
		return err
	}
	out := flag(args, "--out")
	if out == "" {
		out = filepath.Join("run/play", strings.TrimSuffix(filepath.Base(script), filepath.Ext(script)))
	}
	out, err = filepath.Abs(out)
	if err != nil {
		return err
	}
	if err := os.MkdirAll(out, 0o755); err != nil {
		return err
	}
	events := filepath.Join(out, "events.jsonl")
	_ = os.Remove(events)
	frames := flag(args, "--frames")
	if frames == "" {
		frames = "36000"
	}
	mode := flag(args, "--mode")
	if mode == "" {
		mode = "title"
	}
	gameArgs := []string{"-BestiaMode=" + mode, "-BestiaScript=" + script, "-BestiaEvents=" + events, "-BestiaFrames=" + frames}
	for side, opt := range map[string]string{"-BestiaP1=": "--p1", "-BestiaP2=": "--p2"} {
		if code := flag(args, opt); code != "" {
			if !slices.Contains(fighterCodes(), code) {
				return fmt.Errorf("ue play: no fighter %q in Data/fighters", code)
			}
			gameArgs = append(gameArgs, side+code)
		}
	}
	if hasFlag(args, "--no-intro") {
		gameArgs = append(gameArgs, "-BestiaNoIntro")
	}
	n, _ := strconv.Atoi(frames)
	log, runErr := e.runGame(gameRun{name: "ue-play", resX: resX, resY: resY, packaged: !hasFlag(args, "--editor"), limit: time.Duration(n/60*3+180) * time.Second,
		args: gameArgs})
	_ = os.WriteFile(filepath.Join(out, "game.log"), log, 0o644)
	shots, _ := filepath.Glob(filepath.Join(out, "*.png"))
	sort.Strings(shots)
	fmt.Printf("ue play: events %s\n", events)
	for _, s := range shots {
		fmt.Println("ue play: shot", s)
	}
	summarizeEvents(events)
	if !bytes.Contains(log, []byte("BESTIA_SESSION_DONE")) {
		return fmt.Errorf("ue play: the game did not end by itself (see %s/game.log): %v", out, runErr)
	}
	return nil
}

// summarizeEvents prints the lines a player wants to read: fights, rounds, match ends, the last state.
func summarizeEvents(path string) {
	f, err := os.Open(path)
	if err != nil {
		return
	}
	defer f.Close()
	var last string
	sc := bufio.NewScanner(f)
	for sc.Scan() {
		line := sc.Text()
		switch {
		case strings.Contains(line, `"kind":"state"`):
			last = line
		case strings.Contains(line, `"kind":"event"`):
		default:
			fmt.Println("  ", line)
		}
	}
	if last != "" {
		fmt.Println("   last state:", last)
	}
}

// execArg passes --exec "cvar value, cvar value" to the game as -ExecCmds (experiments with renderer settings).
func execArg(args []string) []string {
	var out []string
	if x := flag(args, "--exec"); x != "" {
		out = append(out, "-ExecCmds="+x)
	}
	// --arena dome|roof|grove: the arena of the match (M5b); perf of the heaviest arena
	if a := flag(args, "--arena"); a != "" {
		out = append(out, "-BestiaArena="+a)
	}
	return out
}

// sheet renders the silhouette sheet of every move on the real mesh in the game (-BestiaSilhouettes) and checks that
// no two moves of one fighter overlap at or above the threshold. Success is the marker and silhouettes.json.
func (e engine) sheet(args []string) error {
	out := flag(args, "--out")
	if out == "" {
		out = "run/sheet"
	}
	out, err := filepath.Abs(out)
	if err != nil {
		return err
	}
	_ = os.RemoveAll(out)
	log, runErr := e.runGame(gameRun{name: "ue-sheet", resX: 640, resY: 400, packaged: hasFlag(args, "--packaged"), limit: 5 * time.Minute,
		args: []string{"-BestiaSilhouettes=" + out, "-BestiaFrames=3600"}})
	data, err := os.ReadFile(filepath.Join(out, "silhouettes.json"))
	if err != nil {
		return fmt.Errorf("ue sheet: no %s/silhouettes.json, see run/ue-sheet.log: %w", out, errors.Join(err, runErr))
	}
	var r struct {
		Threshold float64
		OK        bool
		Fighters  []struct {
			Fighter string
			Moves   int
			Empty   int
			MaxIOU  float64 `json:"max_iou"`
			MaxPair string  `json:"max_pair"`
		}
	}
	if err := json.Unmarshal(data, &r); err != nil {
		return fmt.Errorf("ue sheet: %w", err)
	}
	worst := 0.0
	for _, f := range r.Fighters {
		fmt.Printf("ue sheet: %s %d moves, max overlap %.3f (%s), empty %d, sheet %s\n", f.Fighter, f.Moves, f.MaxIOU, f.MaxPair, f.Empty,
			filepath.Join(out, f.Fighter+"_silhouettes.png"))
		worst = max(worst, f.MaxIOU)
	}
	labMetrics = map[string]any{"max_iou": worst, "threshold": r.Threshold}
	if !r.OK || !bytes.Contains(log, []byte("BESTIA_SIL_OK")) {
		return fmt.Errorf("ue sheet: a pair reaches the threshold %.2f or a silhouette is empty", r.Threshold)
	}
	fmt.Printf("ue sheet: ok, no pair at or above %.2f\n", r.Threshold)
	return nil
}

// soak: CPU against CPU with the whole presentation (intros, KO replays, winner pages, results) until --kos KO rounds
// (plan M5: 100 KOs without a crash). Several presentation ticks per rendered frame keep it short.
func (e engine) soak(args []string) error {
	kos := 100
	if s := flag(args, "--kos"); s != "" {
		kos, _ = strconv.Atoi(s)
	}
	speed := "8"
	if s := flag(args, "--speed"); s != "" {
		speed = s
	}
	resX, resY, packaged, err := gameFlags(args, 1280, 720)
	if err != nil {
		return err
	}
	events, err := filepath.Abs("run/soak/events.jsonl")
	if err != nil {
		return err
	}
	if err := os.MkdirAll(filepath.Dir(events), 0o755); err != nil {
		return err
	}
	_ = os.Remove(events)
	start := time.Now()
	out, runErr := e.runGame(gameRun{name: "ue-soak", resX: resX, resY: resY, packaged: packaged, limit: 3 * time.Hour,
		args: []string{"-BestiaMode=demo", "-BestiaSeed=9", fmt.Sprintf("-BestiaKOs=%d", kos), "-BestiaSpeed=" + speed, "-BestiaEvents=" + events, "-BestiaFixedStep"}})
	got := soakKOs(out)
	matches := bytes.Count(mustRead(events), []byte(`"kind":"match_end"`))
	labMetrics = map[string]any{"kos": got, "matches": matches, "seconds": roundTo(time.Since(start).Seconds(), 1), "packaged": packaged}
	if got < kos || !bytes.Contains(out, []byte("BESTIA_SESSION_DONE")) {
		return fmt.Errorf("ue soak: %d of %d KOs, %d matches (see run/ue-soak.log): %v", got, kos, matches, runErr)
	}
	fmt.Printf("ue soak: %d KOs in %d matches without a crash, %.0f s\n", got, matches, time.Since(start).Seconds())
	return nil
}

func mustRead(p string) []byte {
	b, _ := os.ReadFile(p)
	return b
}

// soakKOs reads the KO count of the last BESTIA_KOS line of a soak log (0 without one).
func soakKOs(out []byte) int {
	got := 0
	for _, line := range strings.Split(string(out), "\n") {
		if i := strings.Index(line, "BESTIA_KOS "); i >= 0 {
			fmt.Sscanf(line[i+len("BESTIA_KOS "):], "%d", &got)
		}
	}
	return got
}
