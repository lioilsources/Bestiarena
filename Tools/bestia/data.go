package main

import (
	"encoding/json"
	"errors"
	"fmt"
	"io/fs"
	"os"
	"path/filepath"
	"sort"
	"strings"
)

// move is the M0 stub of the move schema of plan ch. 2.3. Unknown keys are refused so a typo cannot slip through.
type move struct {
	ID      string `json:"id"`
	Anim    string `json:"anim"`
	Context string `json:"context"`
	Input   string `json:"input"`
	Frames  struct {
		Startup  int `json:"startup"`
		Active   int `json:"active"`
		Recovery int `json:"recovery"`
	} `json:"frames"`
	Level         string            `json:"level"`
	Damage        int               `json:"damage"`
	Hitstop       int               `json:"hitstop"`
	Blockstun     int               `json:"blockstun"`
	Hitstun       int               `json:"hitstun"`
	OnCounter     string            `json:"on_counter"`
	Reaction      string            `json:"reaction"`
	PushbackMM    int               `json:"pushback_mm"`
	Tracks        string            `json:"tracks"`
	ReachAssistMM int               `json:"reach_assist_mm"`
	Cancel        []cancel          `json:"cancel"`
	Hit           []json.RawMessage `json:"hit"`
	Events        []json.RawMessage `json:"events"`
	Generated     json.RawMessage   `json:"generated"`
}

type cancel struct {
	From int      `json:"from"`
	To   int      `json:"to"`
	Into []string `json:"into"`
}

var (
	contexts = set("stand", "crouch", "jump", "sidestep", "dash", "wakeup", "chain", "throw", "power")
	inputs   = set("LP", "RP", "LK", "RK", "LR", "PR", "LN", "PN", "LR+LN")
	levels   = set("high", "mid", "low", "throw")
)

const maxBlockAdvantage = 3 // plan ch. 2.3

func set(v ...string) map[string]bool {
	m := map[string]bool{}
	for _, s := range v {
		m[s] = true
	}
	return m
}

// dataCheck validates every JSON file under root: it must parse; moves (moves/<fighter>/*.json) follow the schema
// and the rules of plan ch. 2.3 that need no animation. Silhouette, sound and clip length arrive with M1/M3.
func dataCheck(root string) error {
	moves := map[string]move{}
	files := map[string]string{}
	var errs []error
	err := filepath.WalkDir(root, func(path string, d fs.DirEntry, err error) error {
		if err != nil || d.IsDir() || filepath.Ext(path) != ".json" {
			return err
		}
		data, err := os.ReadFile(path)
		if err != nil {
			return err
		}
		rel, _ := filepath.Rel(root, path)
		if strings.HasPrefix(filepath.ToSlash(rel), "moves/") {
			m, err := parseMove(data)
			if err != nil {
				errs = append(errs, fmt.Errorf("%s: %w", path, err))
				return nil
			}
			if prev, dup := files[m.ID]; dup {
				errs = append(errs, fmt.Errorf("%s: id %s already in %s", path, m.ID, prev))
			}
			moves[m.ID], files[m.ID] = m, path
			return nil
		}
		var v any
		if err := json.Unmarshal(data, &v); err != nil {
			errs = append(errs, fmt.Errorf("%s: %w", path, err))
		}
		return nil
	})
	if err != nil {
		return err
	}
	errs = append(errs, checkMoves(moves)...)
	if len(errs) > 0 {
		return errors.Join(errs...)
	}
	fmt.Printf("data check: %d moves ok\n", len(moves))
	return nil
}

func parseMove(data []byte) (move, error) {
	var m move
	dec := json.NewDecoder(strings.NewReader(string(data)))
	dec.DisallowUnknownFields()
	if err := dec.Decode(&m); err != nil {
		return m, err
	}
	return m, nil
}

func checkMoves(moves map[string]move) []error {
	ids := make([]string, 0, len(moves))
	for id := range moves {
		ids = append(ids, id)
	}
	sort.Strings(ids)
	var errs []error
	for _, id := range ids {
		m := moves[id]
		bad := func(format string, a ...any) {
			errs = append(errs, fmt.Errorf("%s: "+format, append([]any{id}, a...)...))
		}
		if m.ID == "" || m.Anim == "" || m.Reaction == "" {
			bad("id, anim and reaction are required")
		}
		if !contexts[m.Context] {
			bad("unknown context %q", m.Context)
		}
		if !inputs[m.Input] {
			bad("unknown input %q", m.Input)
		}
		if !levels[m.Level] {
			bad("unknown level %q", m.Level)
		}
		f := m.Frames
		if f.Startup < 1 || f.Active < 1 || f.Recovery < 0 {
			bad("frames must be startup >= 1, active >= 1, recovery >= 0")
		}
		// frames after the last active frame until the attacker can act, against the defender's blockstun
		if adv := m.Blockstun - (f.Active - 1 + f.Recovery); adv > maxBlockAdvantage {
			bad("advantage on block %+d, at most %+d", adv, maxBlockAdvantage)
		}
		total := f.Startup + f.Active + f.Recovery
		for _, c := range m.Cancel {
			if c.From > c.To || c.To > total {
				bad("cancel window %d-%d outside the move (%d frames)", c.From, c.To, total)
			}
			for _, into := range c.Into {
				if _, ok := moves[into]; !ok {
					bad("cancel into unknown move %s", into)
				}
			}
		}
	}
	return errs
}
