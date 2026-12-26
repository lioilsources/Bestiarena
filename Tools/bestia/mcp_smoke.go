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

// toolsetTool calls a toolset tool (Toolset.Tool). With tool search on (the 5.9 default) tools/list shows only the
// search tools, and toolset tools go through call_tool; with it off they are listed and called directly.
func (c *mcpClient) toolsetTool(name string, args map[string]any) (map[string]any, error) {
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
	if c.direct[name] || !c.direct["call_tool"] {
		return c.tool(name, args)
	}
	return c.tool("call_tool", map[string]any{"tool_name": name, "arguments": args})
}

// toolJSON decodes the result of a tool: structuredContent when present, else the text parts as JSON.
func toolJSON(res map[string]any) any {
	if s, ok := res["structuredContent"]; ok && s != nil {
		return s
	}
	var v any
	if json.Unmarshal([]byte(toolText(res)), &v) == nil {
		return v
	}
	return toolText(res)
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
	detail := fmt.Sprintf("%d tools", len(tools))
	res, err := c.tool("list_toolsets", map[string]any{})
	if err == nil {
		_ = writeJSON("run/mcp/toolsets.json", toolJSON(res))
		detail += fmt.Sprintf(", list_toolsets %d bytes", len(toolText(res)))
	}
	return detail, nil
}

// actorRef finds the object path of the first actor with the label in a FindActors answer.
func findActor(c *mcpClient, label string) (string, error) {
	res, err := c.toolsetTool("LevelToolset.FindActors", map[string]any{"Filter": map[string]any{"Name": label}})
	if err != nil {
		return "", err
	}
	_ = writeJSON("run/mcp/find.json", toolJSON(res))
	return actorPath(toolJSON(res), label), nil
}

// actorPath walks a decoded answer and returns the first object path whose object carries the label.
func actorPath(v any, label string) string {
	switch x := v.(type) {
	case map[string]any:
		if hasValue(x, label) {
			for _, k := range []string{"Actor", "actor", "Path", "path", "ObjectPath", "object_path"} {
				if s, ok := x[k].(string); ok && s != "" {
					return s
				}
			}
		}
		for _, k := range sortedKeys(x) {
			if p := actorPath(x[k], label); p != "" {
				return p
			}
		}
	case []any:
		for _, e := range x {
			if p := actorPath(e, label); p != "" {
				return p
			}
		}
	}
	return ""
}

func hasValue(m map[string]any, label string) bool {
	for _, v := range m {
		if s, ok := v.(string); ok && s == label {
			return true
		}
	}
	return false
}

// smokeCubeAddDelete: an empty actor in the open level, a cube component on it, then the actor removed again;
// FindActors confirms both.
func smokeCubeAddDelete(c *mcpClient) (string, error) {
	res, err := c.toolsetTool("LevelToolset.AddToSceneFromClass", map[string]any{
		"ActorType": "/Script/Engine.Actor", "Label": smokeCube,
		"Transform": map[string]any{"Translation": map[string]any{"X": 0, "Y": 0, "Z": 100}}})
	if err != nil {
		return "", err
	}
	actor := objectPath(toolJSON(res))
	if actor == "" {
		return toolText(res), errors.New("AddToSceneFromClass returned no actor")
	}
	if _, err := c.toolsetTool("PrimitiveToolset.AddCube", map[string]any{"Actor": actor, "Name": "Cube"}); err != nil {
		return "actor " + actor, err
	}
	if found, err := findActor(c, smokeCube); err != nil || found == "" {
		return "actor " + actor, errors.Join(errors.New("FindActors does not see the cube"), err)
	}
	if _, err := c.toolsetTool("LevelToolset.RemoveFromScene", map[string]any{"Actor": actor}); err != nil {
		return "actor " + actor, err
	}
	if found, err := findActor(c, smokeCube); err != nil || found != "" {
		return "actor " + actor, errors.Join(errors.New("the cube is still there after RemoveFromScene"), err)
	}
	return "added and removed " + actor, nil
}

// objectPath takes the object path out of a tool answer: a plain string or an object with a path field.
func objectPath(v any) string {
	switch x := v.(type) {
	case string:
		return strings.Trim(x, "\"")
	case map[string]any:
		for _, k := range []string{"ReturnValue", "result", "Result", "Actor", "actor", "Path", "path", "ObjectPath", "object_path"} {
			if p := objectPath(x[k]); p != "" {
				return p
			}
		}
	}
	return ""
}

// smokeScreenshot captures the active editor view and saves the image to run/mcp/shot.<ext>.
func smokeScreenshot(c *mcpClient) (string, error) {
	res, err := c.toolsetTool("SceneCaptureToolset.CaptureActiveEditorView", map[string]any{"Mode": "Lit", "Options": map[string]any{}})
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
		ext := strings.TrimPrefix(fmt.Sprint(m["mimeType"]), "image/")
		path := "run/mcp/shot." + ext
		if err := os.WriteFile(path, data, 0o644); err != nil {
			return "", err
		}
		return fmt.Sprintf("%s, %d bytes", path, len(data)), nil
	}
	return firstLine(toolText(res)), errors.New("no image in the answer")
}

// smokeKey starts PIE, presses SpaceBar through InputToolset (a local player subsystem, so it needs a game world)
// and stops PIE again.
func smokeKey(c *mcpClient) (string, error) {
	if _, err := c.toolsetTool("EditorAppToolset.StartPIE", map[string]any{}); err != nil {
		return "StartPIE", err
	}
	defer c.toolsetTool("EditorAppToolset.StopPIE", map[string]any{})
	var res map[string]any
	var err error
	for i := 0; i < 10; i++ { // the PIE world and its local player come up a few ticks after StartPIE answers
		time.Sleep(2 * time.Second)
		res, err = c.toolsetTool("InputToolset.ApplyInput", map[string]any{"Request": map[string]any{
			"Entries": []any{map[string]any{"Key": "SpaceBar", "Value": map[string]any{"X": 1, "Y": 0, "Z": 0}}}}})
		if err == nil {
			break
		}
	}
	if err != nil {
		return "ApplyInput", err
	}
	_ = writeJSON("run/mcp/key.json", toolJSON(res))
	return "SpaceBar " + firstLine(toolText(res)), nil
}
