package main

import (
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"path/filepath"
)

// Release (M6): the trailer from a showcase recording and the downloadable Mac zip. Both end in run/share.
const (
	shareDir = "run/share"
	// the signed copy stays on the internal disk: the game hangs when started from run/ (docs/overeni.md)
	releaseDir   = "Saved/Release"
	bundleID     = "com.ol1n.bestiarena"
	releaseVer   = "1.0.0"
	releaseBuild = "1"
)

func release(sub string, args []string) error {
	switch sub {
	case "trailer":
		return releaseTrailer(args)
	case "package":
		return releasePackage(args)
	}
	return errors.New("usage: release trailer [--record DIR] | release package [--version V]")
}

// releaseTrailer cuts run/record/<time> (default: the newest showcase) with Tools/pipeline/trailer.py.
func releaseTrailer(args []string) error {
	rec := flag(args, "--record")
	if rec == "" {
		found, _ := filepath.Glob("run/record/*/showcase-*.mp4")
		if len(found) == 0 {
			return errors.New("release trailer: no showcase recording, run ue record --showcase [--packaged]")
		}
		rec = filepath.Dir(found[len(found)-1])
	}
	root, err := enginePath()
	if err != nil {
		return err
	}
	font := filepath.Join(root, "Engine/Content/Slate/Fonts/Roboto-Black.ttf")
	report := filepath.Join(shareDir, "trailer.json")
	if err := os.MkdirAll(shareDir, 0o755); err != nil {
		return err
	}
	if err := command("python3", "-I", "Tools/pipeline/trailer.py", "--record", rec, "--font", font, "--out", shareDir,
		"--json", report).Run(); err != nil {
		return fmt.Errorf("release trailer: %w", err)
	}
	var r map[string]any
	if data, err := os.ReadFile(report); err == nil && json.Unmarshal(data, &r) == nil {
		delete(r, "cuts")
		r["record"] = filepath.Base(rec)
		labMetrics = r
	}
	labTool = "ffmpeg " + ffmpegVersion()
	return nil
}

func ffmpegVersion() string {
	return toolVersion("ffmpeg", "-version")
}

// releasePackage copies the staged app, gives it our bundle id and version, signs it ad hoc (no Developer ID on
// this Mac: that signature and notarization are the owner's step), smoke-tests the copy and zips it with ditto.
func releasePackage(args []string) error {
	ver := flag(args, "--version")
	if ver == "" {
		ver = releaseVer
	}
	apps := packagedApps(stagedBuilds)
	if len(apps) == 0 {
		return errors.New("release package: no packaged app under " + stagedBuilds + ", run ue package --platform mac")
	}
	src := filepath.Dir(filepath.Dir(filepath.Dir(apps[0]))) // .../Bestiarena.app
	app := filepath.Join(releaseDir, "Bestiarena.app")
	if err := os.RemoveAll(releaseDir); err != nil {
		return err
	}
	if err := os.MkdirAll(releaseDir, 0o755); err != nil {
		return err
	}
	steps := [][]string{
		{"ditto", src, app},
		{"plutil", "-replace", "CFBundleIdentifier", "-string", bundleID, app + "/Contents/Info.plist"},
		{"plutil", "-replace", "CFBundleShortVersionString", "-string", ver, app + "/Contents/Info.plist"},
		{"plutil", "-replace", "CFBundleVersion", "-string", releaseBuild, app + "/Contents/Info.plist"},
		// ad hoc, without the development entitlement get-task-allow
		{"codesign", "--force", "--deep", "--sign", "-", "--timestamp=none", app},
		{"codesign", "--verify", "--deep", "--strict", "--verbose=2", app},
	}
	for _, s := range steps {
		if err := command(s[0], s[1:]...).Run(); err != nil {
			return fmt.Errorf("release package: %s: %w", s[0], err)
		}
	}
	e, err := newEngine()
	if err != nil {
		return err
	}
	if err := e.smokeApp(filepath.Join(app, "Contents/MacOS/Bestiarena")); err != nil {
		return err
	}
	if err := os.MkdirAll(shareDir, 0o755); err != nil {
		return err
	}
	zip := filepath.Join(shareDir, "Bestiarena-"+ver+"-mac-arm64.zip")
	_ = os.Remove(zip)
	if err := command("ditto", "-c", "-k", "--sequesterRsrc", "--keepParent", app, zip).Run(); err != nil {
		return fmt.Errorf("release package: ditto zip: %w", err)
	}
	sum, size, err := fileSHA256(zip)
	if err != nil {
		return err
	}
	line := sum + "  " + filepath.Base(zip) + "\n"
	if err := os.WriteFile(zip+".sha256", []byte(line), 0o644); err != nil {
		return err
	}
	fmt.Printf("release package: %s, %.1f MB, sha256 %s\n", zip, float64(size)/1e6, sum)
	labMetrics = map[string]any{"zip": filepath.Base(zip), "mb": roundTo(float64(size)/1e6, 1), "sha256": sum,
		"bundle_id": bundleID, "version": ver, "signature": "adhoc"}
	return nil
}
