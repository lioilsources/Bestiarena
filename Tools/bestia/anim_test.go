package main

import (
	"testing"
	"time"

	"gopkg.in/yaml.v3"
)

func TestParseLabLog(t *testing.T) {
	now := time.Date(2026, 12, 26, 12, 0, 0, 0, time.UTC)
	r, err := parseLabLog([]string{"gpu wan-i2v", "130.5", "--machine", "SPARK", "--model", "wan2.2-i2v-a14b",
		"--tool", "comfyui 0.19.3", "--vram", "26352", "--cost", `{"gpu_min": 2.2}`, "--ref", "spark:1226-590"}, now, "host", "abc")
	if err != nil {
		t.Fatal(err)
	}
	if r.What != "gpu wan-i2v" || r.DurationS != 130.5 || !r.OK || r.Machine != "SPARK" || r.Model != "wan2.2-i2v-a14b" ||
		r.Tool != "comfyui 0.19.3" || r.VRAMMB != 26352 || r.Ref != "spark:1226-590" || r.Commit != "abc" ||
		r.At != "2026-12-26T12:00:00Z" {
		t.Fatalf("parsed %+v", r)
	}
	if c, ok := r.Cost.(map[string]any); !ok || c["gpu_min"] != 2.2 {
		t.Fatalf("cost %v", r.Cost)
	}
	if r, err := parseLabLog([]string{"blender clips", "3", "fail"}, now, "host", ""); err != nil || r.OK {
		t.Fatalf("fail flag: %+v %v", r, err)
	}
	for _, bad := range [][]string{{"x"}, {"x", "y"}, {"x", "1", "maybe"}, {"x", "1", "--vram", "lots"},
		{"x", "1", "--cost", "{"}, {"x", "1", "--colour", "red"}, {"x", "1", "--model"}, {"x", "1", "--at", "today"}} {
		if _, err := parseLabLog(bad, now, "host", ""); err == nil {
			t.Errorf("accepted %v", bad)
		}
	}
}

func TestParseResults(t *testing.T) {
	out := []byte("Blender 5.3.1\nnoise\nBESTIA_RESULT {\"char\": \"mia\", \"peak_rss_mb\": 295}\nBESTIA_RESULT {broken\n")
	res := parseResults(out)
	if len(res) != 1 || res[0]["char"] != "mia" || res[0]["peak_rss_mb"] != 295.0 {
		t.Fatalf("results %v", res)
	}
}

func TestPositional(t *testing.T) {
	got := positional([]string{"mia", "--mesh", "x.fbx", "bestie"})
	if len(got) != 2 || got[0] != "mia" || got[1] != "bestie" {
		t.Fatalf("positional %v", got)
	}
}

func TestManifestYAML(t *testing.T) {
	m := manifest{Assets: []assetRow{{Path: "run/assets/rig/mia/mia_ref.fbx", SHA256: "ab", Bytes: 3, Tool: "blender 5.3.1",
		Licence: ownLicence, By: "Pohyb (agent)", Date: "2026-12-26", Seed: "101"}}}
	data, err := yaml.Marshal(m)
	if err != nil {
		t.Fatal(err)
	}
	var back manifest
	if err := yaml.Unmarshal(data, &back); err != nil || len(back.Assets) != 1 || back.Assets[0] != m.Assets[0] {
		t.Fatalf("round trip %v %+v", err, back)
	}
}
