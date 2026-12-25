package main

import (
	"fmt"
	"os"
	"os/exec"
	"path/filepath"
	"regexp"
	"runtime"
	"strconv"
	"strings"
	"syscall"
)

var version = regexp.MustCompile(`\d+(\.\d+)+`)

func toolVersion(name string, args ...string) string {
	out, err := exec.Command(name, args...).CombinedOutput()
	if err != nil {
		return ""
	}
	return version.FindString(string(out))
}

// doctor checks the machine against plan ch. 2.4. It prints no local paths: the output may land in an issue.
func doctor() error {
	failed := 0
	line := func(name, value string, ok bool, note string) {
		mark := "ok  "
		if !ok {
			mark, failed = "FAIL", failed+1
		} else {
			note = ""
		}
		fmt.Printf("%s %-24s %s %s\n", mark, name, value, note)
	}
	info := func(name, value string) { fmt.Printf("info %-24s %s\n", name, value) }

	info("macos", toolVersion("sw_vers", "-productVersion"))
	xcode := toolVersion("xcodebuild", "-version")
	line("xcode", xcode, xcode != "", "Xcode missing")
	metal := toolVersion("xcrun", "metal", "--version")
	line("metal_toolchain", metal, metal != "", "cooking for Mac needs it: xcodebuild -downloadComponent MetalToolchain")
	clang := toolVersion("clang++", "--version")
	line("clang++", clang, clang != "", "simcli needs clang++")
	py := toolVersion("python3", "--version")
	line("python3", py, py != "", "engine AgentTools need python3")
	info("go", strings.TrimPrefix(runtime.Version(), "go"))

	engine, err := enginePath()
	value := ""
	if err == nil {
		value = "found"
		if data, err := os.ReadFile(filepath.Join(engine, "Engine/Build/Build.version")); err == nil {
			value = strings.Join(strings.Fields(string(data)), " ")
		}
	}
	line("unreal", value, err == nil, "Unreal Engine 5.9 not found: set BESTIA_ENGINE or "+localConfig)

	mem, _ := exec.Command("sysctl", "-n", "hw.memsize").Output()
	ram, _ := strconv.ParseUint(strings.TrimSpace(string(mem)), 10, 64)
	line("memory_gb", strconv.FormatUint(ram>>30, 10), ram>>30 >= 32, "32 GB recommended")
	_, err = os.Stat("bestiarena.UPROJECT")
	line("case_insensitive_volume", strconv.FormatBool(err == nil), err == nil, "the project must be on a case-insensitive volume")
	var fs syscall.Statfs_t
	if err := syscall.Statfs(".", &fs); err != nil {
		return err
	}
	free := fs.Bavail * uint64(fs.Bsize) / 1e9
	line("disk_free_gb", strconv.FormatUint(free, 10), free >= 30, "a package and caches need about 30 GB")

	procs := engineProcesses()
	if len(procs) == 0 {
		info("engine_processes", "none, the engine is free")
	} else {
		info("engine_processes", fmt.Sprintf("%d running, ue commands will wait:", len(procs)))
		for _, p := range procs {
			fmt.Println("       ", p)
		}
	}
	if failed > 0 {
		return fmt.Errorf("doctor: %d checks failed", failed)
	}
	return nil
}
