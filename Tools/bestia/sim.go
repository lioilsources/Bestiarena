package main

import (
	"bytes"
	"errors"
	"fmt"
	"os"
	"os/exec"
	"path/filepath"
	"regexp"
	"strings"
)

const (
	simcli     = "run/simcli"
	goldenPath = "Tools/simcli/golden.txt"
)

func simBuild() error {
	if err := checkCorePurity(); err != nil {
		return err
	}
	if err := os.MkdirAll("run", 0o755); err != nil {
		return err
	}
	src, err := filepath.Glob("Source/BestiaSim/Private/*.cpp")
	if err != nil {
		return err
	}
	args := []string{"-std=c++20", "-O2", "-pthread", "-ffp-contract=off", "-fno-exceptions", "-fno-rtti", "-Wall", "-Wextra", "-Wshadow", "-Wshorten-64-to-32", "-Werror",
		"-ISource/BestiaSim/Public", "-ITools/simcli", "-o", simcli}
	for _, f := range src {
		if filepath.Base(f) != "BestiaSimModule.cpp" { // the only file with an engine macro
			args = append(args, f)
		}
	}
	return command("clang++", append(args, "Tools/simcli/main.cpp", "Tools/simcli/tests.cpp")...).Run()
}

// simTest: purity, selftest, and the hashes of every scenario against the committed golden file. The golden file was
// written on macOS; CI on Linux must give the same bits (plan ch. 2.5, determinism).
func simTest(update bool) error {
	if err := simBuild(); err != nil {
		return err
	}
	if err := command("./"+simcli, "--selftest").Run(); err != nil {
		return err
	}
	have, err := exec.Command("./"+simcli, "--hash").Output()
	if err != nil {
		return err
	}
	if update {
		return os.WriteFile(goldenPath, have, 0o644)
	}
	want, err := os.ReadFile(goldenPath)
	if err != nil {
		return err
	}
	if diff := hashDiff(parseHashes(want), parseHashes(have)); len(diff) > 0 {
		return fmt.Errorf("golden hashes differ: %s", strings.Join(diff, ", "))
	}
	fmt.Printf("sim test: %d/%d golden hashes match\n", len(parseHashes(want)), len(parseHashes(want)))
	return nil
}

// parseHashes reads "<name> <16 hex>" lines.
func parseHashes(data []byte) map[string]string {
	out := map[string]string{}
	for _, line := range strings.Split(string(data), "\n") {
		if f := strings.Fields(line); len(f) == 2 {
			out[f[0]] = f[1]
		}
	}
	return out
}

// hashDiff lists the names whose hash is missing or different in have.
func hashDiff(want, have map[string]string) []string {
	var bad []string
	for name, h := range want {
		if have[name] != h {
			bad = append(bad, name)
		}
	}
	for name := range have {
		if _, ok := want[name]; !ok {
			bad = append(bad, name+" (not in golden)")
		}
	}
	return bad
}

var (
	include    = regexp.MustCompile(`(?m)^\s*#\s*include\s*([<"])([^>"]+)`)
	floatToken = regexp.MustCompile(`\b(float|double)\b`)
)

// checkCorePurity: BestiaSim may include only the standard library and itself, and uses no floating point (plan B2).
func checkCorePurity() error {
	var files []string
	for _, p := range []string{"Source/BestiaSim/Private/*.cpp", "Source/BestiaSim/Private/*.h", "Source/BestiaSim/Public/BestiaSim/*.h"} {
		m, err := filepath.Glob(p)
		if err != nil {
			return err
		}
		files = append(files, m...)
	}
	var errs []error
	for _, f := range files {
		if filepath.Base(f) == "BestiaSimModule.cpp" {
			continue
		}
		data, err := os.ReadFile(f)
		if err != nil {
			return err
		}
		if err := corePurity(f, data); err != nil {
			errs = append(errs, err)
		}
	}
	return errors.Join(errs...)
}

func corePurity(name string, data []byte) error {
	if strings.HasSuffix(name, ".cpp") && !bytes.Contains(data, []byte("#pragma STDC FP_CONTRACT OFF")) {
		return fmt.Errorf("%s: FP_CONTRACT pragma missing", name)
	}
	for _, m := range include.FindAllStringSubmatch(string(data), -1) {
		if m[1] == "\"" && !strings.HasPrefix(m[2], "BestiaSim/") || m[1] == "<" && strings.Contains(m[2], ".") {
			return fmt.Errorf("%s: include %s is not allowed in the core", name, m[2])
		}
	}
	for i, line := range strings.Split(string(data), "\n") {
		code, _, _ := strings.Cut(line, "//")
		if floatToken.MatchString(code) {
			return fmt.Errorf("%s:%d: floating point in the core (millimetres and frames only)", name, i+1)
		}
	}
	return nil
}
