package main

import (
	"bufio"
	"bytes"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"net/http"
	"os"
	"os/exec"
	"strconv"
	"strings"
	"syscall"
	"time"
)

const (
	mcpURL     = "http://127.0.0.1:" + mcpPort + "/mcp"
	mcpPIDFile = "run/mcp-editor.pid"
	mcpProto   = "2025-11-25"
)

// mcpClient speaks MCP Streamable HTTP: one POST per JSON-RPC message, the answer as JSON or as an event stream.
type mcpClient struct {
	session, proto string
	next           int
	http           *http.Client
	direct         map[string]bool // tool names tools/list shows, filled on first toolsetTool call
}

func newMCPClient() *mcpClient {
	return &mcpClient{next: 1, http: &http.Client{Timeout: 70 * time.Second}}
}

func (c *mcpClient) post(msg map[string]any) (map[string]any, error) {
	body, err := json.Marshal(msg)
	if err != nil {
		return nil, err
	}
	req, err := http.NewRequest("POST", mcpURL, bytes.NewReader(body))
	if err != nil {
		return nil, err
	}
	req.Header.Set("Content-Type", "application/json")
	req.Header.Set("Accept", "application/json, text/event-stream")
	if c.session != "" {
		req.Header.Set("Mcp-Session-Id", c.session)
	}
	if c.proto != "" {
		req.Header.Set("Mcp-Protocol-Version", c.proto)
	}
	resp, err := c.http.Do(req)
	if err != nil {
		return nil, err
	}
	defer resp.Body.Close()
	if s := resp.Header.Get("Mcp-Session-Id"); s != "" {
		c.session = s
	}
	data, err := io.ReadAll(resp.Body)
	if err != nil {
		return nil, err
	}
	if resp.StatusCode >= 300 {
		return nil, fmt.Errorf("MCP HTTP %d: %s", resp.StatusCode, strings.TrimSpace(string(data)))
	}
	if _, ok := msg["id"]; !ok {
		return nil, nil // a notification has no answer
	}
	if strings.HasPrefix(resp.Header.Get("Content-Type"), "text/event-stream") {
		data = lastEventData(data)
	}
	var out map[string]any
	if err := json.Unmarshal(data, &out); err != nil {
		return nil, fmt.Errorf("MCP answer: %w", err)
	}
	if e, ok := out["error"]; ok {
		return nil, fmt.Errorf("MCP error: %v", e)
	}
	res, _ := out["result"].(map[string]any)
	return res, nil
}

// lastEventData returns the data of the last event in an SSE body: the JSON-RPC response comes last.
func lastEventData(body []byte) []byte {
	var last, cur []byte
	sc := bufio.NewScanner(bytes.NewReader(body))
	sc.Buffer(make([]byte, 1<<20), 64<<20)
	for sc.Scan() {
		line := sc.Bytes()
		switch {
		case bytes.HasPrefix(line, []byte("data:")):
			cur = append(cur, bytes.TrimSpace(line[5:])...)
		case len(line) == 0 && len(cur) > 0:
			last, cur = cur, nil
		}
	}
	if len(cur) > 0 {
		last = cur
	}
	return last
}

func (c *mcpClient) call(method string, params map[string]any) (map[string]any, error) {
	id := c.next
	c.next++
	return c.post(map[string]any{"jsonrpc": "2.0", "id": id, "method": method, "params": params})
}

func (c *mcpClient) initialize() error {
	res, err := c.call("initialize", map[string]any{"protocolVersion": mcpProto, "capabilities": map[string]any{},
		"clientInfo": map[string]any{"name": "bestia", "version": "1"}})
	if err != nil {
		return err
	}
	c.proto, _ = res["protocolVersion"].(string)
	_, err = c.post(map[string]any{"jsonrpc": "2.0", "method": "notifications/initialized"})
	return err
}

func (c *mcpClient) tools() ([]map[string]any, error) {
	var all []map[string]any
	cursor := ""
	for {
		params := map[string]any{}
		if cursor != "" {
			params["cursor"] = cursor
		}
		res, err := c.call("tools/list", params)
		if err != nil {
			return nil, err
		}
		list, _ := res["tools"].([]any)
		for _, t := range list {
			if m, ok := t.(map[string]any); ok {
				all = append(all, m)
			}
		}
		if cursor, _ = res["nextCursor"].(string); cursor == "" {
			return all, nil
		}
	}
}

// tool calls one tool; a result flagged isError is an error.
func (c *mcpClient) tool(name string, args map[string]any) (map[string]any, error) {
	res, err := c.call("tools/call", map[string]any{"name": name, "arguments": args})
	if err != nil {
		return nil, err
	}
	if isErr, _ := res["isError"].(bool); isErr {
		return res, fmt.Errorf("tool %s failed: %s", name, toolText(res))
	}
	return res, nil
}

// toolText joins the text parts of a tool result.
func toolText(res map[string]any) string {
	var parts []string
	content, _ := res["content"].([]any)
	for _, c := range content {
		if m, ok := c.(map[string]any); ok {
			if t, ok := m["text"].(string); ok {
				parts = append(parts, t)
			}
		}
	}
	if len(parts) == 0 {
		if s, ok := res["structuredContent"]; ok {
			b, _ := json.Marshal(s)
			return string(b)
		}
	}
	return strings.Join(parts, "\n")
}

// mcp: ue mcp start | stop | list | call <tool> <json> | smoke
func (e engine) mcp(args []string) error {
	sub := ""
	if len(args) > 0 {
		sub = args[0]
	}
	switch sub {
	case "start":
		return e.mcpStart()
	case "stop":
		return mcpStop()
	case "list":
		c := newMCPClient()
		if err := c.initialize(); err != nil {
			return err
		}
		tools, err := c.tools()
		if err != nil {
			return err
		}
		for _, t := range tools {
			desc, _ := t["description"].(string)
			desc, _, _ = strings.Cut(desc, "\n")
			fmt.Printf("%s  %s\n", t["name"], desc)
		}
		fmt.Printf("%d tools\n", len(tools))
		return writeJSON("run/mcp/tools.json", tools)
	case "call":
		if len(args) != 3 {
			break
		}
		var a map[string]any
		if err := json.Unmarshal([]byte(args[2]), &a); err != nil {
			return err
		}
		c := newMCPClient()
		if err := c.initialize(); err != nil {
			return err
		}
		res, err := c.tool(args[1], a)
		b, _ := json.MarshalIndent(res, "", " ")
		if len(b) > 4000 {
			b = append(b[:4000], []byte("…")...)
		}
		fmt.Println(string(b))
		return err
	case "smoke":
		if err := e.mcpStart(); err != nil {
			return err
		}
		err := mcpSmoke()
		return errors.Join(err, mcpStop())
	case "game":
		if err := e.mcpStart(); err != nil {
			return err
		}
		err := mcpGame()
		return errors.Join(err, mcpStop())
	}
	return errors.New("usage: ue mcp start | stop | list | call <tool> <json> | smoke | game")
}

// mcpStart starts the editor in its own process group with MCP on port 8018 and waits for initialize.
func (e engine) mcpStart() error {
	if mcpAlive() {
		fmt.Println("ue mcp: editor already answers on port", mcpPort)
		return nil
	}
	if err := waitForEngine(); err != nil {
		return err
	}
	log, err := os.Create("run/mcp-editor.log")
	if err != nil {
		return err
	}
	startMap := mapPackage
	if _, err := os.Stat(arenaFile); err == nil {
		startMap = arenaMap // the game's map: PIE runs the session there
	}
	cmd := exec.Command(e.editor, e.project, startMap, "-AgentMode", "-stdout", "-HangTimeout=0", "-ModelContextProtocolPort="+mcpPort)
	cmd.Stdout, cmd.Stderr = log, log
	cmd.SysProcAttr = &syscall.SysProcAttr{Setpgid: true}
	if err := cmd.Start(); err != nil {
		return err
	}
	if err := os.WriteFile(mcpPIDFile, []byte(strconv.Itoa(cmd.Process.Pid)), 0o644); err != nil {
		return err
	}
	_ = cmd.Process.Release()
	start := time.Now()
	for time.Since(start) < 20*time.Minute {
		if mcpAlive() {
			fmt.Printf("ue mcp: editor up after %.0f s (pid in %s)\n", time.Since(start).Seconds(), mcpPIDFile)
			return metricsAdd("ue_mcp_start_s", strconv.FormatFloat(time.Since(start).Seconds(), 'f', 1, 64))
		}
		time.Sleep(5 * time.Second)
	}
	return errors.New("ue mcp: the editor did not answer within 20 min, see run/mcp-editor.log")
}

func mcpAlive() bool {
	c := newMCPClient()
	c.http.Timeout = 5 * time.Second
	return c.initialize() == nil
}

// mcpStop ends only the editor this tool started (its pid file).
func mcpStop() error {
	data, err := os.ReadFile(mcpPIDFile)
	if err != nil {
		return nil
	}
	pid, err := strconv.Atoi(strings.TrimSpace(string(data)))
	if err != nil {
		return err
	}
	_ = syscall.Kill(pid, syscall.SIGTERM)
	for i := 0; i < 60 && syscall.Kill(pid, 0) == nil; i++ {
		time.Sleep(time.Second)
	}
	if syscall.Kill(pid, 0) == nil {
		_ = syscall.Kill(pid, syscall.SIGKILL)
	}
	return os.Remove(mcpPIDFile)
}

func writeJSON(path string, v any) error {
	if err := os.MkdirAll("run/mcp", 0o755); err != nil {
		return err
	}
	b, err := json.MarshalIndent(v, "", " ")
	if err != nil {
		return err
	}
	return os.WriteFile(path, b, 0o644)
}
