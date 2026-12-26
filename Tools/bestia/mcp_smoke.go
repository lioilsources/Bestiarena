package main

import (
	"encoding/base64"
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"strings"
	"time"
)

// smokeStep is one line of run/mcp/smoke.json.
type smokeStep struct {
	Step    string  `json:"step"`
	OK      bool    `json:"ok"`
	Seconds float64 `json:"seconds"`
	Detail  string  `json:"detail"`
}

// smokeCube is the label of the actor the smoke adds and deletes again.
const smokeCube = "BestiaMcpSmokeCube"

// mcpSmoke is the plan M0 MCP check: list tools, add and delete a cube, a screenshot, a key press. One call at a time,
// each under 60 s (the client's limit is 70 s). The result goes to run/mcp/smoke.json.
func mcpSmoke() error {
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
		fmt.Printf("mcp smoke: %-10s %-4s %5.1f s  %s\n", s.Step, map[bool]string{true: "ok", false: "FAIL"}[s.OK], s.Seconds, s.Detail)
		steps = append(steps, s)
	}
	run("tools", func() (string, error) { return smokeTools(c) })
	run("cube", func() (string, error) { return smokeCubeAddDelete(c) })
	run("screenshot", func() (string, error) { return smokeScreenshot(c) })
	run("key", func() (string, error) { return smokeKey(c) })
	if err := writeJSON("run/mcp/smoke.json", steps); err != nil {
		return err
	}
	var failed []string
	for _, s := range steps {
		if !s.OK {
			failed = append(failed, s.Step)
		}
	}
	if len(failed) > 0 {
		return fmt.Errorf("mcp smoke failed: %s (run/mcp/smoke.json)", strings.Join(failed, ", "))
	}
	return nil
}

// toolsetTool calls a toolset tool, e.g. ("EditorToolset.LevelToolset", "FindActors"). With tool search on (the 5.9
// default) tools/list shows only list_toolsets, describe_toolsets, describe_tools and call_tool, and toolset tools go
// through call_tool with toolset_name and tool_name; a full dotted name in tool_name alone is "not found".
func (c *mcpClient) toolsetTool(toolset, name string, args map[string]any) (map[string]any, error) {
	if args == nil {
		args = map[string]any{}
	}
	if c.direct == nil {
		c.direct = map[string]bool{}
		if tools, err := c.tools(); err == nil {
			for _, t := range tools {
				if n, ok := t["name"].(string); ok {
					c.direct[n] = true
				}
			}
		}
	}
	if full := toolset + "." + name; c.direct[full] {
		return c.tool(full, args)
	}
	return c.tool("call_tool", map[string]any{"toolset_name": toolset, "tool_name": name, "arguments": args})
}

// returnValue decodes the structured answer of a toolset tool: {"returnValue": ...}.
func returnValue(res map[string]any) any {
	var v any = res["structuredContent"]
	if v == nil {
		if json.Unmarshal([]byte(toolText(res)), &v) != nil {
			return nil
		}
	}
	if m, ok := v.(map[string]any); ok {
		return m["returnValue"]
	}
	return nil
}

// ref is an object argument: toolsets take objects as {"refPath": "<soft path>"}.
func ref(path string) map[string]any { return map[string]any{"refPath": path} }

func refPath(v any) string {
	if m, ok := v.(map[string]any); ok {
		s, _ := m["refPath"].(string)
		return s
	}
	return ""
}

func smokeTools(c *mcpClient) (string, error) {
	tools, err := c.tools()
	if err != nil {
		return "", err
	}
	if err := writeJSON("run/mcp/tools.json", tools); err != nil {
		return "", err
	}
	if len(tools) == 0 {
		return "", errors.New("tools/list is empty")
	}
	detail := fmt.Sprintf("tools/list %d tools", len(tools))
	if res, err := c.tool("list_toolsets", map[string]any{}); err == nil {
		text := toolText(res)
		_ = os.WriteFile("run/mcp/toolsets.txt", []byte(text), 0o644)
		detail += fmt.Sprintf(", list_toolsets %d toolsets", strings.Count(text, "\n- ")+1)
	}
	return detail, nil
}

// findActors returns the actor paths whose label contains the text.
func findActors(c *mcpClient, label string) ([]string, error) {
	res, err := c.toolsetTool("EditorToolset.LevelToolset", "FindActors", map[string]any{"filter": map[string]any{"name": label}})
	if err != nil {
		return nil, err
	}
	list, _ := returnValue(res).([]any)
	var paths []string
	for _, a := range list {
		if m, ok := a.(map[string]any); ok {
			if p, _ := m["actorPath"].(string); p != "" {
				paths = append(paths, p)
			}
		}
	}
	return paths, nil
}

// smokeCubeAddDelete: an empty actor in the open level, a cube component on it, then the actor removed again;
// FindActors confirms both.
func smokeCubeAddDelete(c *mcpClient) (string, error) {
	res, err := c.toolsetTool("EditorToolset.LevelToolset", "AddToSceneFromClass", map[string]any{
		"actorType": ref("/Script/Engine.Actor"), "name": smokeCube,
		"xform": map[string]any{"translation": map[string]any{"x": 0, "y": 0, "z": 100},
			"rotation": map[string]any{"pitch": 0, "yaw": 0, "roll": 0}, "scale3D": map[string]any{"x": 1, "y": 1, "z": 1}}})
	if err != nil {
		return "", err
	}
	actor := refPath(returnValue(res))
	if actor == "" {
		return firstLine(toolText(res)), errors.New("AddToSceneFromClass returned no actor")
	}
	res, err = c.toolsetTool("EditorToolset.PrimitiveToolset", "AddCube", map[string]any{"actor": ref(actor), "name": "Cube"})
	if err != nil {
		return actor, err
	}
	cube := refPath(returnValue(res))
	if found, err := findActors(c, smokeCube); err != nil || len(found) != 1 || found[0] != actor {
		return actor, errors.Join(fmt.Errorf("FindActors after adding: %v", found), err)
	}
	res, err = c.toolsetTool("EditorToolset.LevelToolset", "RemoveFromScene", map[string]any{"actor": ref(actor)})
	if err != nil {
		return actor, err
	}
	if ok, _ := returnValue(res).(bool); !ok {
		return actor, errors.New("RemoveFromScene returned false")
	}
	if found, err := findActors(c, smokeCube); err != nil || len(found) != 0 {
		return actor, errors.Join(fmt.Errorf("FindActors after removing: %v", found), err)
	}
	return "added and removed " + cube, nil
}

// smokeScreenshot captures the active editor view off-screen and saves the PNG to run/mcp/shot.png.
func smokeScreenshot(c *mcpClient) (string, error) {
	res, err := c.toolsetTool("SceneCaptureToolset.SceneCaptureToolset", "CaptureActiveEditorView",
		map[string]any{"mode": "Lit", "options": map[string]any{"width": 640, "height": 400}})
	if err != nil {
		return "", err
	}
	content, _ := res["content"].([]any)
	for _, part := range content {
		m, _ := part.(map[string]any)
		if m["type"] != "image" {
			continue
		}
		data, err := base64.StdEncoding.DecodeString(fmt.Sprint(m["data"]))
		if err != nil {
			return "", err
		}
		if len(data) < 8 || string(data[1:4]) != "PNG" {
			return "", fmt.Errorf("the image is not a PNG (%d bytes)", len(data))
		}
		if err := os.WriteFile("run/mcp/shot.png", data, 0o644); err != nil {
			return "", err
		}
		return fmt.Sprintf("run/mcp/shot.png, %d bytes", len(data)), nil
	}
	return firstLine(toolText(res)), errors.New("no image block in the answer")
}

// smokeKey starts PIE, presses SpaceBar through InputToolset (a local player subsystem, so it needs a game world)
// and stops PIE again. The press counts when a handler ran on at least one tick.
func smokeKey(c *mcpClient) (string, error) {
	if _, err := c.toolsetTool("EditorToolset.EditorAppToolset", "StartPIE", nil); err != nil {
		return "StartPIE", err
	}
	defer c.toolsetTool("EditorToolset.EditorAppToolset", "StopPIE", nil)
	press := map[string]any{"request": map[string]any{"entries": []any{
		map[string]any{"key": map[string]any{"keyName": "SpaceBar"}, "value": map[string]any{"x": 1, "y": 0, "z": 0}}}}}
	var res map[string]any
	var err error
	for i := 0; i < 5; i++ { // StartPIE answers after its warm-up; give the local player a few more seconds if needed
		if res, err = c.toolsetTool("InputToolset.InputToolset", "ApplyInput", press); err == nil {
			break
		}
		time.Sleep(2 * time.Second)
	}
	if err != nil {
		return "ApplyInput", err
	}
	_ = writeJSON("run/mcp/key.json", returnValue(res))
	rv, _ := returnValue(res).(map[string]any)
	entries, _ := rv["entries"].([]any)
	if len(entries) != 1 {
		return firstLine(toolText(res)), errors.New("ApplyInput returned no entry")
	}
	e, _ := entries[0].(map[string]any)
	handled, _ := e["handledTicks"].(float64)
	detail := fmt.Sprintf("SpaceBar held %v ticks, handled %v, mapped to %v", e["heldTicks"], e["handledTicks"], e["mappedTo"])
	if handled < 1 {
		return detail, errors.New("no input handler ran")
	}
	return detail, nil
}
