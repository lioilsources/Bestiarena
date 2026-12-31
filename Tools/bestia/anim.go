package main

import (
	"bufio"
	"bytes"
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"fmt"
	"io"
	"os"
	"os/exec"
	"path/filepath"
	"sort"
	"strings"
	"time"

	"gopkg.in/yaml.v3"
)

// Asset pipeline (plan ch. 3, M3): Blender without a window over Tools/pipeline, the measurement gate in Python.
// Big outputs go to run/assets (outside git); each file gets a row in Assets/MANIFEST.yaml.

const (
	manifestPath = "Assets/MANIFEST.yaml"
	assetsDir    = "run/assets"
	ownLicence   = "own work, Bestiarena (non-commercial, plans/ROZHODNUTI.md 3)"
)

// fighterCodes lists the fighters of Data/fighters by code, in the core's order (sorted by file name).
func fighterCodes() []string {
	files, _ := filepath.Glob(filepath.Join(repoRoot(), "Data", "fighters", "*.json"))
	var codes []string
	for _, f := range files {
		codes = append(codes, strings.TrimSuffix(filepath.Base(f), ".json"))
	}
	return codes
}

// animChars are the fighters that already have clips; a new fighter starts grey, with data only.
func animChars() []string {
	var out []string
	for _, c := range fighterCodes() {
		if _, err := os.Stat(filepath.Join(repoRoot(), "Tools", "pipeline", "poses", c)); err == nil {
			out = append(out, c)
		}
	}
	return out
}

func blenderBin() string {
	if b := os.Getenv("BESTIA_BLENDER"); b != "" {
		return b
	}
	return "blender"
}

func blenderVersion() string {
	out, err := exec.Command(blenderBin(), "-b", "--factory-startup", "--version").Output()
	if err != nil {
		return ""
	}
	f := strings.Fields(string(out))
	if len(f) < 2 {
		return ""
	}
	return strings.ToLower(f[0]) + " " + f[1] // "blender 5.3.1"
}

// runBlender runs one pipeline script headless, logs to run/logs and returns the BESTIA_RESULT objects it printed.
func runBlender(script string, args ...string) ([]map[string]any, error) {
	if err := os.MkdirAll("run/logs", 0o755); err != nil {
		return nil, err
	}
	logPath := fmt.Sprintf("run/logs/anim-%s-%s.log", strings.TrimSuffix(script, ".py"), time.Now().Format("20060102-150405"))
	f, err := os.Create(logPath)
	if err != nil {
		return nil, err
	}
	defer f.Close()
	var out bytes.Buffer
	cmd := exec.Command(blenderBin(), append([]string{"-b", "--factory-startup", "-P", "Tools/pipeline/" + script, "--"}, args...)...)
	cmd.Stdout = io.MultiWriter(f, &out)
	cmd.Stderr = f
	runErr := cmd.Run()
	results := parseResults(out.Bytes())
	// Blender exits 0 even when the Python script raised: success is the result line, not the exit code
	if runErr != nil || len(results) == 0 || bytes.Contains(out.Bytes(), []byte("Traceback")) {
		return results, fmt.Errorf("%s failed (log %s): %v", script, logPath, runErr)
	}
	return results, nil
}

func parseResults(out []byte) []map[string]any {
	var res []map[string]any
	sc := bufio.NewScanner(bytes.NewReader(out))
	sc.Buffer(make([]byte, 1<<20), 1<<24)
	for sc.Scan() {
		line := sc.Text()
		if !strings.HasPrefix(line, "BESTIA_RESULT ") {
			continue
		}
		var m map[string]any
		if json.Unmarshal([]byte(strings.TrimPrefix(line, "BESTIA_RESULT ")), &m) == nil {
			res = append(res, m)
		}
	}
	return res
}

func anim(sub string, rest []string) error {
	chars := positional(rest)
	if len(chars) == 0 {
		chars = animChars()
	}
	mesh := flag(rest, "--mesh")
	if sub == "kit" {
		return animKit(flag(rest, "--out"), chars)
	}
	steps := map[string][]string{"rig": {"rig"}, "clips": {"clips"}, "sheets": {"sheets"}, "check": {"check"},
		"all": {"rig", "clips", "check", "sheets"}}[sub]
	if steps == nil {
		return fmt.Errorf("usage: anim rig|clips|sheets|check|all [char...] [--mesh FBX|auto] [--clips DIR] | anim kit [char...] --out run/judge/<round>")
	}
	var checkErr error
	for _, s := range steps {
		start := time.Now()
		var err error
		if s == "check" {
			err = animCheck(flag(rest, "--clips"), positional(rest))
		} else {
			err = animBlender(s, chars, mesh)
		}
		labStep("anim "+s, start, err) // every step is one lab run
		if s == "check" {
			checkErr = err // still render the sheets, so a failing clip can be looked at
			continue
		}
		if err != nil {
			return err
		}
	}
	return checkErr
}

func positional(args []string) []string {
	var out []string
	for i := 0; i < len(args); i++ {
		if strings.HasPrefix(args[i], "--") {
			i++
			continue
		}
		out = append(out, args[i])
	}
	return out
}

func animBlender(sub string, chars []string, mesh string) error {
	script := map[string]string{"rig": "build_rig.py", "clips": "build_clips.py", "sheets": "render_sheets.py"}[sub]
	labTool = blenderVersion()
	metrics := map[string]any{}
	peak := 0
	for _, c := range chars {
		args := []string{c}
		m := meshFor(mesh, c)
		if m != "" {
			args = append(args, "--mesh", m)
			if sub == "sheets" { // sheets on the real mesh go next to the proxy ones: sheets/<char>_mesh/
				args = append(args, "--out", assetsDir+"/sheets/"+c+"_mesh")
			}
		}
		res, err := runBlender(script, args...)
		for _, r := range res {
			metrics[c] = r
			if v, ok := r["peak_rss_mb"].(float64); ok && int(v) > peak {
				peak = int(v)
			}
		}
		if err != nil {
			labMetrics, labPeakRSS = metrics, peak
			return err
		}
		fmt.Printf("anim %s %s: ok\n", sub, c)
		if err := manifestFor(sub, c, m); err != nil {
			return err
		}
	}
	labMetrics, labPeakRSS = metrics, peak
	return nil
}

// meshFor resolves --mesh: "auto" is the conformed mesh of each character (run/assets/mesh/<char>/<char>_mesh.fbx).
func meshFor(mesh, char string) string {
	if mesh == "auto" {
		return assetsDir + "/mesh/" + char + "/" + char + "_mesh.fbx"
	}
	return mesh
}

// manifestFor records what one pipeline step wrote for a character.
func manifestFor(sub, char, mesh string) error {
	src := map[string]string{
		"rig":    "Tools/pipeline/build_rig.py, Data/skeleton/" + char + ".json",
		"clips":  "Tools/pipeline/build_clips.py, Tools/pipeline/poses/" + char + "/, Data/moves/" + char + "/",
		"sheets": "Tools/pipeline/render_sheets.py (Workbench)",
	}[sub]
	var globs []string
	switch sub {
	case "rig":
		globs = []string{assetsDir + "/rig/" + char + "/" + char + "_ref.fbx"}
	case "clips":
		globs = []string{assetsDir + "/clips/" + char + "/" + char + "_*.fbx"}
	case "sheets":
		dir := assetsDir + "/sheets/" + char
		if mesh != "" {
			dir += "_mesh"
			src += ", mesh " + mesh
		}
		globs = []string{dir + "/" + char + "_contact.png", dir + "/" + char + "_silhouettes.png"}
	}
	var rows []assetRow
	for _, g := range globs {
		paths, _ := filepath.Glob(g)
		for _, p := range paths {
			rows = append(rows, assetRow{Path: p, Tool: labTool, Source: src, Licence: ownLicence, By: "Pohyb (agent)"})
		}
	}
	return manifestUpsert(rows)
}

// animKit builds the judge images (Tools/pipeline/judge_kit.py) from the mesh sheets: 8 frames + target silhouettes per attack.
func animKit(out string, chars []string) error {
	if out == "" {
		return fmt.Errorf("usage: anim kit [char...] --out run/judge/<round>")
	}
	cmd := exec.Command("python3", append([]string{"-I", "Tools/pipeline/judge_kit.py", out}, chars...)...)
	cmd.Stdout, cmd.Stderr = os.Stdout, os.Stderr
	if err := cmd.Run(); err != nil {
		return fmt.Errorf("anim kit: %w", err)
	}
	return nil
}

// animCheck runs the gate over the production clips, or with clips != "" over the clips of that directory only
// (path A in run/assets/clips_pathA); chars limits the fighters.
func animCheck(clips string, chars []string) error {
	labTool = "python " + strings.TrimPrefix(strings.TrimSpace(toolVersion("python3", "--version")), "Python ")
	out := assetsDir + "/clips/check.json"
	args := []string{"-I", "Tools/pipeline/anim_check.py"}
	if clips != "" {
		out = filepath.Join(clips, "check.json")
		args = append(args, "--clips", clips)
	}
	for _, c := range chars {
		args = append(args, "--char", c)
	}
	cmd := exec.Command("python3", append(args, "--json", out)...)
	cmd.Stdout, cmd.Stderr = os.Stdout, os.Stderr
	err := cmd.Run()
	if data, rerr := os.ReadFile(out); rerr == nil {
		var r struct {
			Passed int `json:"passed"`
			Total  int `json:"total"`
		}
		if json.Unmarshal(data, &r) == nil {
			labMetrics = map[string]any{"clips_passed": r.Passed, "clips_total": r.Total}
		}
	}
	if err != nil {
		return fmt.Errorf("anim check: some clips fail the measurement gate")
	}
	return nil
}

// ------------------------------------------------------------------ manifest --

type assetRow struct {
	Path    string `yaml:"path"`
	SHA256  string `yaml:"sha256"`
	Bytes   int64  `yaml:"bytes"`
	Tool    string `yaml:"tool"`
	Model   string `yaml:"model,omitempty"`
	Source  string `yaml:"source,omitempty"`
	Prompt  string `yaml:"prompt,omitempty"`
	Seed    string `yaml:"seed,omitempty"`
	Licence string `yaml:"licence"`
	By      string `yaml:"by"`
	Date    string `yaml:"date"`
}

type manifest struct {
	Assets []assetRow `yaml:"assets"`
}

func readManifest() (manifest, error) {
	var m manifest
	data, err := os.ReadFile(manifestPath)
	if os.IsNotExist(err) {
		return m, nil
	}
	if err != nil {
		return m, err
	}
	if err := yaml.Unmarshal(data, &m); err != nil {
		return m, fmt.Errorf("%s: %w", manifestPath, err)
	}
	return m, nil
}

func fileSHA256(path string) (string, int64, error) {
	f, err := os.Open(path)
	if err != nil {
		return "", 0, err
	}
	defer f.Close()
	h := sha256.New()
	n, err := io.Copy(h, f)
	return hex.EncodeToString(h.Sum(nil)), n, err
}

// manifestUpsert hashes each file and replaces the row with the same path (a rebuilt clip gets its new hash).
func manifestUpsert(rows []assetRow) error {
	m, err := readManifest()
	if err != nil {
		return err
	}
	idx := map[string]int{}
	for i, r := range m.Assets {
		idx[r.Path] = i
	}
	for _, r := range rows {
		sum, n, err := fileSHA256(r.Path)
		if err != nil {
			return err
		}
		r.SHA256, r.Bytes = sum, n
		if st, err := os.Stat(r.Path); err == nil {
			r.Date = st.ModTime().Format("2006-01-02")
		}
		if i, ok := idx[r.Path]; ok {
			m.Assets[i] = r
		} else {
			idx[r.Path] = len(m.Assets)
			m.Assets = append(m.Assets, r)
		}
	}
	sort.Slice(m.Assets, func(i, j int) bool { return m.Assets[i].Path < m.Assets[j].Path })
	return writeManifest(m)
}

func writeManifest(m manifest) error {
	data, err := yaml.Marshal(m)
	if err != nil {
		return err
	}
	head := "# Source assets kept outside git (run/assets on the external disk), one row per file.\n" +
		"# Written by bestia (anim rig|clips|sheets, assets add); checked by `bestia assets verify`.\n"
	if err := os.MkdirAll(filepath.Dir(manifestPath), 0o755); err != nil {
		return err
	}
	return os.WriteFile(manifestPath, append([]byte(head), data...), 0o644)
}

// assetsAdd: assets add <path> --tool T [--model M] [--source S] [--prompt P] [--seed N] --licence L [--by B]
func assetsAdd(rest []string) error {
	paths := positional(rest)
	if len(paths) == 0 || flag(rest, "--tool") == "" || flag(rest, "--licence") == "" {
		return fmt.Errorf("usage: assets add <path>... --tool T --licence L [--model M] [--source S] [--prompt P] [--seed N] [--by B]")
	}
	by := flag(rest, "--by")
	if by == "" {
		by = "Pohyb (agent)"
	}
	var rows []assetRow
	for _, p := range paths {
		rows = append(rows, assetRow{Path: p, Tool: flag(rest, "--tool"), Model: flag(rest, "--model"), Source: flag(rest, "--source"),
			Prompt: flag(rest, "--prompt"), Seed: flag(rest, "--seed"), Licence: flag(rest, "--licence"), By: by})
	}
	return manifestUpsert(rows)
}

// assetsVerify rejects a row whose file is missing or whose hash differs (WORKFLOW ch. 4, acceptance step 1).
func assetsVerify() error {
	m, err := readManifest()
	if err != nil {
		return err
	}
	var bad []string
	for _, r := range m.Assets {
		sum, _, err := fileSHA256(r.Path)
		switch {
		case err != nil:
			bad = append(bad, fmt.Sprintf("%s: %v", r.Path, err))
		case sum != r.SHA256:
			bad = append(bad, fmt.Sprintf("%s: sha256 %s, manifest %s", r.Path, sum[:12], r.SHA256[:min(12, len(r.SHA256))]))
		}
	}
	labMetrics = map[string]any{"rows": len(m.Assets), "bad": len(bad)}
	if len(bad) > 0 {
		return fmt.Errorf("assets verify: %d of %d rows bad:\n  %s", len(bad), len(m.Assets), strings.Join(bad, "\n  "))
	}
	fmt.Printf("assets verify: %d rows ok\n", len(m.Assets))
	return nil
}
