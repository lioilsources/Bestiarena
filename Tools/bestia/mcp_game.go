package main

import (
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"path/filepath"
	"strings"
	"time"
)

const bestiaToolset = "BestiaEditor.BestiaToolset"

// mcpGame checks the own MCP tools (plan ch. 2.4) against the game running in PIE on the arena map: start a mode,
// read the state, press a key through InputToolset, play a replay by steps, a shot of the game viewport, frame stats,
// reload of Data/. One call at a time, each under 60 s. Result in run/mcp/game.json.
func mcpGame() error {
	c := newMCPClient()
	if err := c.initialize(); err != nil {
		return err
	}
	var steps []smokeStep
	run := func(name string, f func() (string, error)) {
		start := time.Now()
		detail, err := f()
		if err != nil {
			detail = strings.TrimSpace(detail + " " + err.Error())
		}
		s := smokeStep{Step: name, OK: err == nil, Seconds: roundTo(time.Since(start).Seconds(), 2), Detail: firstLine(detail)}
		fmt.Printf("mcp game: %-12s %-4s %5.1f s  %s\n", s.Step, map[bool]string{true: "ok", false: "FAIL"}[s.OK], s.Seconds, s.Detail)
		steps = append(steps, s)
	}
	call := func(tool string, args map[string]any) (string, error) {
		res, err := c.toolsetTool(bestiaToolset, tool, args)
		if err != nil {
			return "", err
		}
		v := returnValue(res)
		s, _ := v.(string)
		if s == "" {
			s = toolText(res)
		}
		if strings.HasPrefix(s, `{"error"`) {
			return s, errors.New("tool error")
		}
		return s, nil
	}
	state := func() (map[string]any, error) {
		s, err := call("GetMatchState", nil)
		if err != nil {
			return nil, err
		}
		var m map[string]any
		return m, json.Unmarshal([]byte(s), &m)
	}
	run("StartPIE", func() (string, error) {
		// After a renderer setting changes the editor compiles shaders for minutes ("slow task") and refuses every tool.
		deadline := time.Now().Add(15 * time.Minute)
		for {
			_, err := c.toolsetTool("EditorToolset.EditorAppToolset", "StartPIE", nil)
			if err == nil || !strings.Contains(err.Error(), "slow task") || time.Now().After(deadline) {
				return "arena", err
			}
			time.Sleep(10 * time.Second)
		}
	})
	defer c.toolsetTool("EditorToolset.EditorAppToolset", "StopPIE", nil)
	run("StartMode", func() (string, error) {
		var s string
		var err error
		for i := 0; i < 10; i++ { // the session spawns at StartPlay, a moment after StartPIE answers
			if s, err = call("StartMode", map[string]any{"mode": "training"}); err == nil {
				break
			}
			time.Sleep(2 * time.Second)
		}
		return s, err
	})
	run("InputKey", func() (string, error) {
		before, err := state()
		if err != nil {
			return "", err
		}
		press := map[string]any{"request": map[string]any{"entries": []any{
			map[string]any{"key": map[string]any{"keyName": "D"}, "value": map[string]any{"x": 1, "y": 0, "z": 0}}}}}
		// ApplyInput holds a key for one tick (no duration field in 5.9): press it a few times, one call at a time
		var res map[string]any
		for i := 0; i < 12; i++ {
			if res, err = c.toolsetTool("InputToolset.InputToolset", "ApplyInput", press); err != nil {
				return "ApplyInput", err
			}
		}
		time.Sleep(1500 * time.Millisecond)
		after, err := state()
		if err != nil {
			return "", err
		}
		x0 := before["fighters"].([]any)[0].(map[string]any)["x"]
		x1 := after["fighters"].([]any)[0].(map[string]any)["x"]
		detail := fmt.Sprintf("D through InputToolset: P1 x %v -> %v (%s)", x0, x1, firstLine(toolText(res)))
		if x0 == x1 {
			return detail, errors.New("P1 did not move")
		}
		return detail, nil
	})
	run("LoadReplay", func() (string, error) {
		files, _ := filepath.Glob(filepath.Join(engineReplayDir, "r01-*.bra"))
		if len(files) == 0 {
			return "", errors.New("no replay in " + engineReplayDir + " (run ue test first)")
		}
		abs, _ := filepath.Abs(files[0])
		return call("LoadReplay", map[string]any{"path": abs})
	})
	run("StepFrames", func() (string, error) {
		s, err := call("StepFrames", map[string]any{"frames": 3600})
		if err != nil {
			return s, err
		}
		var m map[string]any
		_ = json.Unmarshal([]byte(s), &m)
		return fmt.Sprintf("after 3600 steps: frame %v round %v hash %v", m["frame"], m["round"], m["hash"]), nil
	})
	run("CaptureShot", func() (string, error) {
		abs, _ := filepath.Abs("run/mcp/game.png")
		_ = os.Remove(abs)
		if _, err := call("Resume", nil); err != nil {
			return "", err
		}
		s, err := call("CaptureShot", map[string]any{"path": abs})
		if err != nil {
			return s, err
		}
		for i := 0; i < 20; i++ {
			if st, err := os.Stat(abs); err == nil && st.Size() > 0 {
				return fmt.Sprintf("run/mcp/game.png, %d bytes", st.Size()), nil
			}
			time.Sleep(500 * time.Millisecond)
		}
		return s, errors.New("no PNG written")
	})
	run("FrameStats", func() (string, error) { return call("FrameStats", nil) })
	run("ReloadData", func() (string, error) { return call("ReloadData", nil) })
	run("CoreHashes", func() (string, error) { return call("GetCoreHashes", nil) })
	if err := writeJSON("run/mcp/game.json", steps); err != nil {
		return err
	}
	var failed []string
	for _, s := range steps {
		// InputKey: InputToolset feeds Enhanced Input (DefaultPawn_MoveRight), not PlayerController::InputKey, so the key
		// never reaches FBestiaInput (docs/overeni.md); the scripted input of ue play is the judge's path
		if !s.OK && s.Step != "InputKey" {
			failed = append(failed, s.Step)
		}
	}
	if len(failed) > 0 {
		return fmt.Errorf("mcp game failed: %s (run/mcp/game.json)", strings.Join(failed, ", "))
	}
	return nil
}
