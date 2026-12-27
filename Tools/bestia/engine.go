package main

import (
	"bytes"
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"os"
	"os/exec"
	"path/filepath"
	"regexp"
	"strconv"
	"strings"
	"time"

	"gopkg.in/yaml.v3"
)

const (
	localConfig = "Tools/bestia/local.yaml" // not in git: engine: <path>
	mapPackage  = "/Game/Maps/Empty"
	mapFile     = "Content/Maps/Empty.umap"
	levelsOK    = "BESTIA_LEVELS_OK " // the commandlet's own success marker per map; its exit code is not trusted
	mcpPort     = "8018"
	// tests and commandlets need no MCP server, and an open editor may hold its port
	mcpOff = "-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False"
)

// enginePath: BESTIA_ENGINE, then local.yaml, then the default launcher location.
func enginePath() (string, error) {
	dir := os.Getenv("BESTIA_ENGINE")
	if data, err := os.ReadFile(localConfig); dir == "" && err == nil {
		var c struct {
			Engine string `yaml:"engine"`
		}
		if err := yaml.Unmarshal(data, &c); err != nil {
			return "", fmt.Errorf("%s: %w", localConfig, err)
		}
		dir = c.Engine
	}
	if dir == "" {
		dir = "/Users/Shared/Epic Games/UE_5.9"
	}
	if _, err := os.Stat(filepath.Join(dir, "Engine", "Build", "Build.version")); err != nil {
		return "", errors.New("Unreal Engine not found, set BESTIA_ENGINE or " + localConfig)
	}
	return dir, nil
}

// enginePattern matches every process that holds the single engine tree: UBT (also as dotnet ...UnrealBuildTool.dll),
// UAT, editors, games run from the editor binaries and shader workers.
const enginePattern = "UnrealBuildTool|RunUAT|AutomationTool|UnrealEditor|ShaderCompileWorker"

// engineProcesses lists the engine processes running now, except this process.
func engineProcesses() []string {
	out, _ := exec.Command("pgrep", "-fl", enginePattern).Output()
	var procs []string
	self := strconv.Itoa(os.Getpid())
	for _, line := range strings.Split(strings.TrimSpace(string(out)), "\n") {
		if line == "" || strings.HasPrefix(line, self+" ") {
			continue
		}
		if len(line) > 160 {
			line = line[:160] + "…"
		}
		procs = append(procs, line)
	}
	return procs
}

// waitForEngine blocks until no engine process runs: one engine tree allows one UBT or editor at a time (plan ch. 4).
// It never kills anything. BESTIA_ENGINE_WAIT_MIN caps the wait (default 180 minutes).
func waitForEngine() error {
	limit := 180
	if v, err := strconv.Atoi(os.Getenv("BESTIA_ENGINE_WAIT_MIN")); err == nil {
		limit = v
	}
	deadline := time.Now().Add(time.Duration(limit) * time.Minute)
	for {
		procs := engineProcesses()
		if len(procs) == 0 {
			return nil
		}
		if time.Now().After(deadline) {
			return fmt.Errorf("the engine is still busy after %d min:\n  %s", limit, strings.Join(procs, "\n  "))
		}
		fmt.Printf("%s engine busy, waiting 60 s:\n  %s\n", time.Now().Format("15:04"), strings.Join(procs, "\n  "))
		time.Sleep(60 * time.Second)
	}
}

type engine struct {
	root, project, batch, editor string
}

func newEngine() (engine, error) {
	root, err := enginePath()
	if err != nil {
		return engine{}, err
	}
	wd, err := os.Getwd()
	if err != nil {
		return engine{}, err
	}
	return engine{
		root:    root,
		project: filepath.Join(wd, "Bestiarena.uproject"),
		batch:   filepath.Join(root, "Engine/Build/BatchFiles"),
		editor:  filepath.Join(root, "Engine/Binaries/Mac/UnrealEditor"),
	}, nil
}

// ue wraps the engine command lines of plan ch. 2.4.
func ue(sub string, args []string) error {
	e, err := newEngine()
	if err != nil {
		return err
	}
	if err := os.MkdirAll("run", 0o755); err != nil {
		return err
	}
	switch sub {
	case "build":
		return e.build()
	case "levels":
		return e.levels()
	case "assets":
		return e.assets()
	case "test":
		return e.test()
	case "package":
		if p := uatPlatform[flag(args, "--platform")]; p != "" {
			return e.pack(p)
		}
	case "smoke":
		return e.smoke()
	case "mcp":
		return e.mcp(args)
	case "record":
		return e.record(args)
	case "perf":
		return e.perf(args)
	case "play":
		return e.play(args)
	case "sheet":
		return e.sheet(args)
	case "soak":
		return e.soak(args)
	}
	return errors.New("usage: ue build | test | levels | assets | package --platform mac|win64|linux | smoke | mcp | record | perf | play | sheet | soak")
}

// logged runs a command with a time limit, copying its output to the terminal and to run/<name>.log.
func logged(name string, limit time.Duration, bin string, args ...string) ([]byte, error) {
	if err := waitForEngine(); err != nil {
		return nil, err
	}
	return loggedNow(name, limit, bin, args...)
}

// loggedNow is logged without the wait: for programs that do not touch the engine tree (the packaged app).
// scaleLimit stretches an engine time limit by BESTIA_TIME_SCALE (e.g. 3): the engine tree lives on an external
// disk shared with other projects, and when it is busy even loading the editor's modules takes tens of minutes.
func scaleLimit(limit time.Duration) time.Duration {
	if v, err := strconv.ParseFloat(os.Getenv("BESTIA_TIME_SCALE"), 64); err == nil && v > 1 {
		return time.Duration(float64(limit) * v)
	}
	return limit
}

func loggedNow(name string, limit time.Duration, bin string, args ...string) ([]byte, error) {
	f, err := os.Create(filepath.Join("run", name+".log"))
	if err != nil {
		return nil, err
	}
	defer f.Close()
	ctx, cancel := context.WithTimeout(context.Background(), scaleLimit(limit))
	defer cancel()
	var buf bytes.Buffer
	cmd := exec.CommandContext(ctx, bin, args...)
	cmd.Stdout = io.MultiWriter(os.Stdout, f, &buf)
	cmd.Stderr = cmd.Stdout
	fmt.Fprintf(f, "# %s %s\n", filepath.Base(bin), strings.Join(args, " "))
	err = cmd.Run()
	if ctx.Err() != nil {
		err = fmt.Errorf("%s: no result within %s: %w", name, limit, ctx.Err())
	}
	return buf.Bytes(), err
}

func (e engine) build() error {
	out, err := logged("ue-build", 40*time.Minute, filepath.Join(e.batch, "Mac/Build.sh"), "BestiarenaEditor", "Mac", "Development",
		"-project="+e.project, "-UBADisableRemote") // one machine: the build accelerator has no reason to listen on the network
	if err != nil {
		return fmt.Errorf("ue build failed, see run/ue-build.log: %w", err)
	}
	if !bytes.Contains(out, []byte("Result: Succeeded")) {
		return errors.New("ue build: no 'Result: Succeeded', see run/ue-build.log")
	}
	return nil
}

// levels builds the maps from nothing. Success is the commandlet's own marker plus the file, never the exit code:
// the engine may count foreign LogInit errors and exit 1 after a good save (seen in SjezdUE).
func (e engine) levels() error {
	out, runErr := logged("ue-levels", 15*time.Minute, e.editor+"-Cmd", e.project, "-run=BestiaLevels", "-AgentMode", "-nullrhi",
		"-stdout", "-ExitTimeout=600", "-NoProgressTimeout=300", mcpOff)
	maps := map[string]string{mapPackage: mapFile, arenaMap: arenaFile}
	for pkg, file := range maps {
		if !bytes.Contains(out, []byte(levelsOK+pkg+"\n")) && !bytes.Contains(out, []byte(levelsOK+pkg+"\"")) && !bytes.Contains(out, []byte(levelsOK+pkg+" ")) {
			return fmt.Errorf("ue levels: marker %q missing, see run/ue-levels.log: %w", levelsOK+pkg, errors.Join(runErr))
		}
		if _, err := os.Stat(file); err != nil {
			return fmt.Errorf("ue levels: marker printed but %s missing: %w", file, err)
		}
	}
	if runErr != nil {
		fmt.Println("ue levels: maps saved (markers found); the editor's own exit status was:", runErr)
	}
	fmt.Println("ue levels: ok,", mapPackage, arenaMap)
	return nil
}

// assets imports run/assets (meshes, every clip by name, sounds) into Content/ through the BestiaAssets commandlet.
// Success is its marker and the report Saved/BestiaAssets.json, never the exit code.
func (e engine) assets() error {
	report := "Saved/BestiaAssets.json"
	_ = os.Remove(report)
	// a fresh import every time: replacing existing clips goes through the reimport path (Interchange), which loses
	// the skeleton of animation-only files; the folders hold only generated assets
	for _, dir := range []string{"Content/Fighters", "Content/Audio", "Content/Arenas"} {
		if err := os.RemoveAll(dir); err != nil {
			return err
		}
	}
	out, runErr := logged("ue-assets", 30*time.Minute, e.editor+"-Cmd", e.project, "-run=BestiaAssets", "-AgentMode", "-nullrhi",
		"-unattended", "-stdout", "-ExitTimeout=1800", "-NoProgressTimeout=600", mcpOff)
	data, err := os.ReadFile(report)
	if err != nil || !bytes.Contains(out, []byte("BESTIA_ASSETS_OK")) {
		return fmt.Errorf("ue assets: marker BESTIA_ASSETS_OK or %s missing, see run/ue-assets.log: %w", report, errors.Join(err, runErr))
	}
	var r struct {
		Fighters []struct {
			Fighter string
			Clips   []string
		}
		Sounds   []string
		Textures []string
	}
	if err := json.Unmarshal(data, &r); err != nil {
		return fmt.Errorf("ue assets: %s: %w", report, err)
	}
	clips := 0
	for _, f := range r.Fighters {
		fmt.Printf("ue assets: %s %d clips\n", f.Fighter, len(f.Clips))
		clips += len(f.Clips)
	}
	labMetrics = map[string]any{"fighters": len(r.Fighters), "clips": clips, "sounds": len(r.Sounds), "textures": len(r.Textures)}
	fmt.Printf("ue assets: ok, %d fighters, %d clips, %d sounds, %d textures\n", len(r.Fighters), clips, len(r.Sounds), len(r.Textures))
	return nil
}

func (e engine) ensureLevels() error {
	_, errEmpty := os.Stat(mapFile)
	_, errArena := os.Stat(arenaFile)
	if errEmpty == nil && errArena == nil {
		return nil
	}
	return e.levels()
}

// test runs the automation tests and trusts only the report: the editor exits 0 even when it ran nothing.
func (e engine) test() error {
	if err := e.ensureLevels(); err != nil {
		return err
	}
	report, err := filepath.Abs("run/ue-test")
	if err != nil {
		return err
	}
	if err := os.RemoveAll(report); err != nil {
		return err
	}
	replays, err := writeReplays()
	if err != nil {
		return err
	}
	out, runErr := logged("ue-test", 30*time.Minute, e.editor+"-Cmd", e.project, "-ExecCmds=Automation RunTests Bestia; Quit",
		"-unattended", "-nopause", "-nosplash", "-nullrhi", "-stdout", "-FullStdOutLogOutput", "-ReportExportPath="+report, mcpOff)
	data, err := os.ReadFile(filepath.Join(report, "index.json"))
	if err != nil {
		return fmt.Errorf("no test report, see run/ue-test.log: %w", errors.Join(err, runErr))
	}
	passed, failed, notRun, err := readReport(data)
	if err != nil {
		return err
	}
	fmt.Printf("ue test: %d passed, %d failed, %d not run\n", passed, failed, notRun)
	if passed == 0 || failed+notRun > 0 {
		return errors.New("engine tests failed, see run/ue-test.log")
	}
	return errors.Join(compareHashes(out), compareReplays(out, replays))
}

func readReport(data []byte) (passed, failed, notRun int, err error) {
	var r struct {
		Succeeded             int
		SucceededWithWarnings int
		Failed                int
		NotRun                int
	}
	if err := json.Unmarshal(bytes.TrimPrefix(data, []byte("\xef\xbb\xbf")), &r); err != nil {
		return 0, 0, 0, fmt.Errorf("test report: %w", err)
	}
	return r.Succeeded + r.SucceededWithWarnings, r.Failed, r.NotRun, nil
}

var hashLine = regexp.MustCompile(`BestiaHash (\S+) ([0-9a-f]{16})`)

// compareHashes: the engine build of the core must give the same bits as simcli (plan B3). The core is integer-only,
// so any difference is a bug, not a tolerance question.
func compareHashes(log []byte) error {
	if err := simBuild(); err != nil {
		return err
	}
	want, err := exec.Command("./"+simcli, "--hash").Output()
	if err != nil {
		return err
	}
	have := map[string]string{}
	for _, m := range hashLine.FindAllSubmatch(log, -1) {
		have[string(m[1])] = string(m[2])
	}
	w := parseHashes(want)
	if diff := hashDiff(w, have); len(diff) > 0 {
		return fmt.Errorf("engine and simcli hashes differ: %s", strings.Join(diff, ", "))
	}
	fmt.Printf("ue test: %d/%d scenarios bit-identical with simcli\n", len(w), len(w))
	return nil
}

// target platforms (plans/ROZHODNUTI.md 6); win64 and linux need their own toolchain or machine, M0 packages Mac only
var uatPlatform = map[string]string{"mac": "Mac", "win64": "Win64", "linux": "Linux"}

// pack: BuildCookRun staged into Saved/StagedBuilds/<Platform>, then on Mac the smoke run of the app. Over 10 minutes: start it with nohup.
func (e engine) pack(platform string) error {
	if err := e.ensureLevels(); err != nil {
		return err
	}
	// Default staging (Saved/StagedBuilds, the internal disk), no -archive and no -stagingdirectory in run/:
	// - the 5.9 archive step on Mac copies Binaries/Mac/<app>.app, which has no Contents/UE (no paks, no project);
	// - run/ is an external case-sensitive volume, and the app started from there hangs before its log opens.
	// See docs/overeni.md (25.-26. 12. 2026).
	out, err := logged("ue-package", 90*time.Minute, filepath.Join(e.batch, "RunUAT.sh"), "BuildCookRun", "-project="+e.project,
		"-platform="+platform, "-clientconfig=Development", "-build", "-cook", "-stage", "-pak",
		"-unattended", "-nop4", "-utf8output",
		"-ubtargs=-UBADisableRemote") // UBT under UAT otherwise listens on 0.0.0.0:1345
	if bytes.Contains(out, []byte("Listening on 0.0.0.0")) {
		fmt.Println("ue package: WARNING the build accelerator listened on all interfaces")
	}
	if err != nil {
		return fmt.Errorf("ue package failed, see run/ue-package.log: %w", err)
	}
	if platform != "Mac" {
		return nil
	}
	return e.smoke()
}

// smoke runs the packaged app through the engine's own harness (Engine/Extras/AgentTools/run/native_run.py, fixture
// boot, null RHI). The harness writes result.json v1 and merges the app's own result file (-ResultFile=, the engine's
// RunResult) into process_result; both must be clean. The app ends itself after 300 frames (BestiaGame);
// -ExitTimeout=60 is the app's own failure limit, the harness stops it at 120 s.
func (e engine) smoke() error {
	apps := packagedApps(stagedBuilds)
	if len(apps) == 0 {
		return errors.New("no complete packaged app (with Contents/UE) under " + stagedBuilds + ", run ue package --platform mac")
	}
	return e.smokeApp(apps[0])
}

// smokeApp is smoke for one app binary (release package smoke-tests its signed copy).
func (e engine) smokeApp(bin string) error {
	dir, err := filepath.Abs("run/smoke")
	if err != nil {
		return err
	}
	if err := os.RemoveAll(dir); err != nil {
		return err
	}
	harness := filepath.Join(e.root, "Engine/Extras/AgentTools/run/native_run.py")
	out, runErr := loggedNow("ue-smoke", 4*time.Minute, "python3", harness, "run", "--exe", bin, "--fixture", "boot",
		"--out", dir, "--timeout", "120", "--args", "-AgentMode -ExitTimeout=60 -BestiaQuitAfterFrames=300 -ResultFile="+filepath.Join(dir, "app.result.json"))
	data, err := os.ReadFile(filepath.Join(dir, "result.json"))
	if err != nil {
		return fmt.Errorf("ue smoke: no result.json: %w", errors.Join(err, runErr))
	}
	return judgeSmoke(data, out, runErr)
}

// stagedBuilds holds the packaged game: UAT's default staging, on the internal disk (see pack).
const stagedBuilds = "Saved/StagedBuilds"

// packagedApps finds the staged app binary under root (stagedBuilds). An app without Contents/UE carries no paks and
// no project: it exits with "Failed to open descriptor file", so it does not count.
func packagedApps(root string) []string {
	var apps []string
	for _, pattern := range []string{"Mac/Bestiarena.app", "Mac/Mac*/Bestiarena.app"} {
		found, _ := filepath.Glob(filepath.Join(root, pattern))
		for _, app := range found {
			bin := filepath.Join(app, "Contents/MacOS/Bestiarena")
			_, errBin := os.Stat(bin)
			_, errUE := os.Stat(filepath.Join(app, "Contents/UE"))
			if errBin == nil && errUE == nil {
				apps = append(apps, bin)
			}
		}
	}
	return apps
}

// runResult is the part of the harness's result.json v1 that decides the smoke.
type runResult struct {
	Pass        bool     `json:"pass"`
	ExitCode    int      `json:"exit_code"`
	ExitName    string   `json:"exit_name"`
	Reasons     []string `json:"reasons"`
	ProcessExit *int     `json:"process_exit"`
	Crash       any      `json:"crash"`
	MarkersS    struct {
		Ready *float64 `json:"ready"`
	} `json:"markers_s"`
	Counters struct {
		ErrorsReported []any `json:"errors_reported"`
	} `json:"counters"`
	Timings struct {
		WallS float64 `json:"wall_s"`
	} `json:"timings"`
	// the app's own result file (UE::RunResult)
	ProcessResult *struct {
		ExitCode int    `json:"exit_code"`
		Reason   string `json:"reason"`
		Log      struct {
			Errors      int      `json:"errors"`
			Warnings    int      `json:"warnings"`
			FirstErrors []string `json:"first_errors"`
		} `json:"log"`
	} `json:"process_result"`
}

func judgeSmoke(data, out []byte, runErr error) error {
	var r runResult
	if err := json.Unmarshal(data, &r); err != nil {
		return fmt.Errorf("ue smoke: result.json: %w", err)
	}
	ready := r.MarkersS.Ready != nil || bytes.Contains(out, []byte("UE_RUN READY"))
	proc := "none"
	if r.ProcessExit != nil {
		proc = strconv.Itoa(*r.ProcessExit)
	}
	fmt.Printf("ue smoke: pass %t, exit %d (%s), process exit %s, %d errors, READY %t, %.1f s\n", r.Pass, r.ExitCode,
		r.ExitName, proc, len(r.Counters.ErrorsReported), ready, r.Timings.WallS)
	var errs []error
	if runErr != nil {
		errs = append(errs, fmt.Errorf("harness: %w", runErr))
	}
	if !r.Pass || r.ExitCode != 0 {
		errs = append(errs, fmt.Errorf("exit %d (%s): %s", r.ExitCode, r.ExitName, strings.Join(r.Reasons, " | ")))
	}
	if r.ProcessExit == nil || *r.ProcessExit != 0 {
		errs = append(errs, fmt.Errorf("the app did not end by itself (process exit %s)", proc))
	}
	if r.Crash != nil {
		errs = append(errs, errors.New("crash recorded"))
	}
	if n := len(r.Counters.ErrorsReported); n > 0 {
		errs = append(errs, fmt.Errorf("%d errors reported", n))
	}
	if !ready {
		errs = append(errs, errors.New("no UE_RUN READY"))
	}
	if p := r.ProcessResult; p == nil {
		errs = append(errs, errors.New("the app wrote no result file of its own"))
	} else {
		fmt.Printf("ue smoke: app result: exit %d, reason %q, %d errors, %d warnings\n", p.ExitCode, p.Reason, p.Log.Errors, p.Log.Warnings)
		if p.ExitCode != 0 {
			errs = append(errs, fmt.Errorf("app result: exit %d, reason %q", p.ExitCode, p.Reason))
		}
		if p.Log.Errors > 0 {
			errs = append(errs, fmt.Errorf("app result: %d errors: %s", p.Log.Errors, strings.Join(p.Log.FirstErrors, " | ")))
		}
	}
	if len(errs) > 0 {
		return fmt.Errorf("ue smoke failed: %w", errors.Join(errs...))
	}
	return nil
}
