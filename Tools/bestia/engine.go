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
	levelsOK    = "BESTIA_LEVELS_OK " + mapPackage // the commandlet's own success marker; its exit code is not trusted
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
	case "test":
		return e.test()
	case "package":
		if p := uatPlatform[flag(args, "--platform")]; p != "" {
			return e.pack(p)
		}
	case "smoke":
		return smoke()
	case "mcp":
		return e.mcp(args)
	}
	return errors.New("usage: ue build | test | levels | package --platform mac|win64|linux | smoke | mcp")
}

// logged runs a command with a time limit, copying its output to the terminal and to run/<name>.log.
func logged(name string, limit time.Duration, bin string, args ...string) ([]byte, error) {
	if err := waitForEngine(); err != nil {
		return nil, err
	}
	f, err := os.Create(filepath.Join("run", name+".log"))
	if err != nil {
		return nil, err
	}
	defer f.Close()
	ctx, cancel := context.WithTimeout(context.Background(), limit)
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
	if !bytes.Contains(out, []byte(levelsOK)) {
		return fmt.Errorf("ue levels: marker %q missing, see run/ue-levels.log: %w", levelsOK, errors.Join(runErr))
	}
	if _, err := os.Stat(mapFile); err != nil {
		return fmt.Errorf("ue levels: marker printed but %s missing: %w", mapFile, err)
	}
	if runErr != nil {
		fmt.Println("ue levels: map saved (marker found); the editor's own exit status was:", runErr)
	}
	fmt.Println("ue levels: ok,", mapPackage)
	return nil
}

func (e engine) ensureLevels() error {
	if _, err := os.Stat(mapFile); err == nil {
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
	return compareHashes(out)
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

// pack: BuildCookRun into run/package/<Platform>, then on Mac the smoke run of the app. Over 10 minutes: start it with nohup.
func (e engine) pack(platform string) error {
	if err := e.ensureLevels(); err != nil {
		return err
	}
	archive, err := filepath.Abs(filepath.Join("run/package", platform))
	if err != nil {
		return err
	}
	out, err := logged("ue-package", 90*time.Minute, filepath.Join(e.batch, "RunUAT.sh"), "BuildCookRun", "-project="+e.project,
		"-platform="+platform, "-clientconfig=Development", "-build", "-cook", "-stage", "-pak", "-archive",
		"-archivedirectory="+archive, "-unattended", "-nop4", "-utf8output",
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
	return smoke()
}

// smoke runs the packaged app off-screen with -AgentMode and judges it by its result file and markers (plan M0).
func smoke() error {
	apps, _ := filepath.Glob("run/package/Mac/Mac*/Bestiarena.app/Contents/MacOS/Bestiarena")
	if len(apps) == 0 {
		return errors.New("no packaged app under run/package, run ue package --platform mac")
	}
	dir, err := filepath.Abs("run/smoke")
	if err != nil {
		return err
	}
	if err := os.RemoveAll(dir); err != nil {
		return err
	}
	if err := os.MkdirAll(dir, 0o755); err != nil {
		return err
	}
	result := filepath.Join(dir, "result.json")
	// the app ends itself after 300 frames (BestiaGame); -ExitTimeout is only the failure limit
	out, runErr := logged("ue-smoke", 3*time.Minute, apps[0], "-AgentMode", "-ExitTimeout=60", "-NoProgressTimeout=60",
		"-stdout", "-BestiaQuitAfterFrames=300", "-ResultFile="+result, "-UERunMarkerLog="+filepath.Join(dir, "markers.log"))
	data, err := os.ReadFile(result)
	if err != nil {
		return fmt.Errorf("ue smoke: no result.json: %w", errors.Join(err, runErr))
	}
	return judgeSmoke(data, out, runErr)
}

type runResult struct {
	ExitCode int    `json:"exit_code"`
	Reason   string `json:"reason"`
	Log      struct {
		Errors      int      `json:"errors"`
		Warnings    int      `json:"warnings"`
		FirstErrors []string `json:"first_errors"`
	} `json:"log"`
	Markers []struct {
		Kind string `json:"kind"`
		Rest string `json:"rest"`
	} `json:"markers"`
}

func judgeSmoke(data, out []byte, runErr error) error {
	var r runResult
	if err := json.Unmarshal(data, &r); err != nil {
		return fmt.Errorf("ue smoke: result.json: %w", err)
	}
	ready := bytes.Contains(out, []byte("UE_RUN READY"))
	for _, m := range r.Markers {
		ready = ready || m.Kind == "READY"
	}
	fmt.Printf("ue smoke: exit %d, reason %q, %d errors, %d warnings, READY %t\n", r.ExitCode, r.Reason, r.Log.Errors, r.Log.Warnings, ready)
	var errs []error
	if runErr != nil {
		errs = append(errs, fmt.Errorf("process: %w", runErr))
	}
	if r.ExitCode != 0 || (r.Reason != "ok" && r.Reason != "exit_request") {
		errs = append(errs, fmt.Errorf("exit %d, reason %q", r.ExitCode, r.Reason))
	}
	if r.Log.Errors > 0 {
		errs = append(errs, fmt.Errorf("%d errors: %s", r.Log.Errors, strings.Join(r.Log.FirstErrors, " | ")))
	}
	if !ready {
		errs = append(errs, errors.New("no UE_RUN READY"))
	}
	if len(errs) > 0 {
		return fmt.Errorf("ue smoke failed: %w", errors.Join(errs...))
	}
	return nil
}
