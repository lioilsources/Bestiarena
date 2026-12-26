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

// move is the move schema of plan ch. 2.3. Unknown keys are refused so a typo cannot slip through.
type move struct {
	ID         string `json:"id"`
	Anim       string `json:"anim"`
	Silhouette string `json:"silhouette"`
	Context    string `json:"context"`
	Input      string `json:"input"`
	Frames     struct {
		Startup  int `json:"startup"`
		Active   int `json:"active"`
		Recovery int `json:"recovery"`
	} `json:"frames"`
	Level         string   `json:"level"`
	Damage        int      `json:"damage"`
	Hitstop       int      `json:"hitstop"`
	Blockstun     int      `json:"blockstun"`
	Hitstun       int      `json:"hitstun"`
	OnCounter     string   `json:"on_counter"`
	Reaction      string   `json:"reaction"`
	PushbackMM    int      `json:"pushback_mm"`
	Tracks        string   `json:"tracks"`
	ReachAssistMM int      `json:"reach_assist_mm"`
	BreakWindow   int      `json:"break_window,omitempty"`
	GuardDamage   *int     `json:"guard_damage,omitempty"`
	Ground        bool     `json:"ground,omitempty"`
	Cinematic     bool     `json:"cinematic,omitempty"`
	Pair          *pair    `json:"pair,omitempty"`
	Cancel        []cancel `json:"cancel"`
	Hit           []hitCap `json:"hit"`
	Events        []event  `json:"events"`
	Generated     struct {
		RootMM   []json.RawMessage `json:"root_mm"`
		HitTrack []json.RawMessage `json:"hit_track"`
	} `json:"generated"`
}

// pair: a landed throw places the victim gap_mm beyond the touching bodies; the clip names are for the engine.
type pair struct {
	GapMM        int    `json:"gap_mm"`
	AttackerClip string `json:"attacker_clip"`
	VictimClip   string `json:"victim_clip"`
}

// arena is Data/arenas/<name>.json.
type arena struct {
	RadiusMM int  `json:"radius_mm"`
	Walls    bool `json:"walls"`
}

type cancel struct {
	From int      `json:"from"`
	To   int      `json:"to"`
	Into []string `json:"into"`
}

type hitCap struct {
	F     [2]int `json:"f"`
	Bone  string `json:"bone"`
	RMM   int    `json:"r_mm"`
	LenMM int    `json:"len_mm"`
}

type event struct {
	F   int    `json:"f"`
	SFX string `json:"sfx"`
	FX  string `json:"fx"`
}

type capsule struct {
	A [3]int `json:"a"`
	B [3]int `json:"b"`
	R int    `json:"r"`
}

// fighter is Data/fighters/<code>.json: body capsules per stance, bone placeholders per pose (until `ue bake`).
type fighter struct {
	Code       string `json:"code"`
	Name       string `json:"name"`
	Skeleton   string `json:"skeleton"`
	Health     int    `json:"health"`
	Weight     int    `json:"weight"`
	WalkFwdMM  int    `json:"walk_fwd_mm"`
	WalkBackMM int    `json:"walk_back_mm"`
	Dash       burst  `json:"dash"`
	Backdash   burst  `json:"backdash"`
	Sidestep   burst  `json:"sidestep"`
	Jump       struct {
		VY            int `json:"vy"`
		VX            int `json:"vx"`
		Gravity       int `json:"gravity"`
		JuggleGravity int `json:"juggle_gravity"`
	} `json:"jump"`
	PushFrontMM int                          `json:"push_front_mm"`
	LaunchVY    int                          `json:"launch_vy"`
	Guard       int                          `json:"guard"`
	AssistCapMM int                          `json:"reach_assist_cap_mm"`
	Contexts    map[string]string            `json:"contexts"`
	Body        map[string][]capsule         `json:"body"`
	Poses       map[string]map[string][3]int `json:"poses"`
}

type burst struct {
	Frames int `json:"frames"`
	MM     int `json:"mm"`
}

// aiLevel is Data/ai/<level>.json: per-mille chances and frame counts of plan ch. 2.6.
type aiLevel struct {
	ReactionFrames int `json:"reaction_frames"`
	ThinkFrames    int `json:"think_frames"`
	BlockPM        int `json:"block_pm"`
	PunishPM       int `json:"punish_pm"`
	SidestepPM     int `json:"sidestep_pm"`
	ThrowBreakPM   int `json:"throw_break_pm"`
	LowPM          int `json:"low_pm"`
	ThrowPM        int `json:"throw_pm"`
	AggressionPM   int `json:"aggression_pm"`
	JugglePM       int `json:"juggle_pm"`
	RollPM         int `json:"roll_pm"`
	ChainPM        int `json:"chain_pm"`
	DashPM         int `json:"dash_pm"`
	AdaptPM        int `json:"adapt_pm"`
	SloppyPM       int `json:"sloppy_pm"`
	ChasePM        int `json:"chase_pm"`
	MemoryPM       int `json:"memory_pm"`
	PowerPM        int `json:"power_pm"`
	GroundPM       int `json:"ground_pm"`
	WakeupPM       int `json:"wakeup_pm"`
}

var (
	genericContexts = []string{"stand", "crouch", "jump", "sidestep", "dash", "wakeup", "chain", "throw", "power"}
	stances         = []string{"stand", "crouch", "air", "down"}
	inputs          = set("LP", "RP", "LK", "RK", "LR", "PR", "LN", "PN", "LP+LK", "LR+LN")
	levels          = set("high", "mid", "low", "throw")
	counters        = set("none", "stagger", "launch", "knockdown", "crumple")
	tracks          = set("none", "left", "right", "both")
	aiLevels        = []string{"beginner", "easy", "medium", "hard", "master"}
	comboScale      = []int{100, 100, 85, 70, 60, 50, 40, 35, 30} // Match.h COMBO_SCALE
)

const (
	maxBlockAdvantage = 3  // plan ch. 2.3
	maxChainPercent   = 60 // plan ch. 2.3: no chain above 60 % of health
	maxCaps           = 4  // Data.h MAX_CAPS
	maxMoves          = 24 // Data.h MAX_MOVES
	throwPairFrames   = 54 // Match.h THROW_PAIR_FRAMES = break_window + THROW_ANIM (34): the paired throw clips
)

func set(v ...string) map[string]bool {
	m := map[string]bool{}
	for _, s := range v {
		m[s] = true
	}
	return m
}

// totalFrames: the first active frame is the startup frame (i10 hits on frame 10), so a move lasts
// startup + active - 1 + recovery frames.
func totalFrames(m move) int { return m.Frames.Startup + m.Frames.Active - 1 + m.Frames.Recovery }

// dataSet is everything under Data/ that the core reads.
type dataSet struct {
	fighters map[string]fighter
	moves    map[string]move   // by id
	owner    map[string]string // move id -> fighter code from the directory
	ai       map[string]aiLevel
	arenas   map[string]arena
	files    map[string]string // id -> path, for messages
}

// dataCheck validates every JSON file under root: it must parse; fighters, moves and AI levels follow their schema
// and the rules of plan ch. 2.3 that need no animation. Clip length is checked once `ue bake` fills `generated`.
func dataCheck(root string) error {
	ds, errs := loadDataSet(root)
	errs = append(errs, checkFighters(ds.fighters)...)
	errs = append(errs, checkMoves(ds)...)
	errs = append(errs, checkAI(ds.ai)...)
	if len(errs) > 0 {
		return errors.Join(errs...)
	}
	fmt.Printf("data check: %d fighters, %d moves, %d AI levels, %d arenas ok\n", len(ds.fighters), len(ds.moves), len(ds.ai), len(ds.arenas))
	return nil
}

func strictDecode(data []byte, v any) error {
	dec := json.NewDecoder(strings.NewReader(string(data)))
	dec.DisallowUnknownFields()
	return dec.Decode(v)
}

func loadDataSet(root string) (dataSet, []error) {
	ds := dataSet{fighters: map[string]fighter{}, moves: map[string]move{}, owner: map[string]string{}, ai: map[string]aiLevel{},
		arenas: map[string]arena{}, files: map[string]string{}}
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
		parts := strings.Split(filepath.ToSlash(rel), "/")
		stem := strings.TrimSuffix(parts[len(parts)-1], ".json")
		bad := func(err error) { errs = append(errs, fmt.Errorf("%s: %w", path, err)) }
		switch {
		case parts[0] == "moves" && len(parts) == 3:
			m, err := parseMove(data)
			if err != nil {
				bad(err)
				return nil
			}
			if prev, dup := ds.files[m.ID]; dup {
				bad(fmt.Errorf("id %s already in %s", m.ID, prev))
			}
			ds.moves[m.ID], ds.files[m.ID], ds.owner[m.ID] = m, path, parts[1]
		case parts[0] == "fighters" && len(parts) == 2:
			var f fighter
			if err := strictDecode(data, &f); err != nil {
				bad(err)
				return nil
			}
			if f.Code != stem {
				bad(fmt.Errorf("code %q differs from the file name", f.Code))
			}
			ds.fighters[f.Code] = f
		case parts[0] == "ai" && len(parts) == 2:
			var a aiLevel
			if err := strictDecode(data, &a); err != nil {
				bad(err)
				return nil
			}
			ds.ai[stem] = a
		case parts[0] == "arenas" && len(parts) == 2:
			var a arena
			if err := strictDecode(data, &a); err != nil {
				bad(err)
				return nil
			}
			if a.RadiusMM < 3000 || a.RadiusMM > 20000 {
				bad(fmt.Errorf("radius_mm %d outside 3000..20000", a.RadiusMM))
			}
			ds.arenas[stem] = a
		default:
			var v any
			if err := json.Unmarshal(data, &v); err != nil {
				bad(err)
			}
		}
		return nil
	})
	if err != nil {
		errs = append(errs, err)
	}
	return ds, errs
}

func parseMove(data []byte) (move, error) {
	var m move
	err := strictDecode(data, &m)
	return m, err
}

// contextName maps a generic context to the fighter's own name (bestie: crouch = prowl).
func contextName(f fighter, generic string) string {
	if n, ok := f.Contexts[generic]; ok {
		return n
	}
	return generic
}

func checkFighters(fs map[string]fighter) []error {
	var errs []error
	for _, code := range sortedKeys(fs) {
		f := fs[code]
		bad := func(format string, a ...any) {
			errs = append(errs, fmt.Errorf("fighter %s: "+format, append([]any{code}, a...)...))
		}
		if f.Health <= 0 || f.Weight <= 0 || f.PushFrontMM <= 0 || f.Jump.VY <= 0 || f.Jump.Gravity <= 0 || f.Jump.JuggleGravity <= 0 {
			bad("health, weight, push_front_mm, jump vy, gravity and juggle_gravity must be positive")
		}
		if f.Guard < 0 || f.AssistCapMM < 0 {
			bad("guard and reach_assist_cap_mm must not be negative")
		}
		for name, b := range map[string]burst{"dash": f.Dash, "backdash": f.Backdash, "sidestep": f.Sidestep} {
			if b.Frames <= 0 || b.MM <= 0 {
				bad("%s needs frames and mm", name)
			}
		}
		for generic := range f.Contexts {
			if !contains(genericContexts, generic) {
				bad("unknown context slot %q", generic)
			}
		}
		for _, st := range stances {
			caps := f.Body[st]
			if len(caps) == 0 || len(caps) > maxCaps {
				bad("body.%s needs 1 to %d capsules", st, maxCaps)
			}
			for _, c := range caps {
				if c.R <= 0 {
					bad("body.%s: capsule radius must be positive", st)
				}
			}
		}
		if _, ok := f.Poses[contextName(f, "stand")]; !ok {
			bad("the stand pose is required")
		}
		for pose := range f.Poses {
			found := false
			for _, g := range genericContexts {
				found = found || contextName(f, g) == pose
			}
			if !found {
				bad("pose %q is not a context of this fighter", pose)
			}
		}
	}
	return errs
}

// boneIn: the bone exists in the pose of the move's context, or in the stand pose that stands in for a missing one.
func boneIn(f fighter, ctx, bone string) bool {
	pose, ok := f.Poses[ctx]
	if !ok {
		pose = f.Poses[contextName(f, "stand")]
	}
	_, ok = pose[bone]
	return ok
}

func checkMoves(ds dataSet) []error {
	ids := sortedKeys(ds.moves)
	var errs []error
	perFighter := map[string]int{}
	for _, id := range ids {
		m := ds.moves[id]
		bad := func(format string, a ...any) {
			errs = append(errs, fmt.Errorf("%s: "+format, append([]any{id}, a...)...))
		}
		code := ds.owner[id]
		perFighter[code]++
		f, known := ds.fighters[code]
		if ds.fighters != nil && len(ds.fighters) > 0 && !known {
			bad("moves/%s: no fighter %s", code, code)
		}
		if !strings.HasPrefix(m.ID, code+".") {
			bad("id must start with %q", code+".")
		}
		if m.ID == "" || m.Anim == "" || m.Reaction == "" {
			bad("id, anim and reaction are required")
		}
		if m.Silhouette == "" {
			bad("silhouette is required (plan ch. 1.4: every move has its silhouette)")
		}
		if !hasSFX(m) {
			bad("an event with a sound is required")
		}
		if known && !contextOf(f, m.Context) {
			bad("context %q is not a context of %s", m.Context, code)
		}
		if !inputs[m.Input] {
			bad("unknown input %q", m.Input)
		}
		if !levels[m.Level] {
			bad("unknown level %q", m.Level)
		}
		if !counters[orNone(m.OnCounter)] {
			bad("unknown on_counter %q", m.OnCounter)
		}
		if !tracks[orNone(m.Tracks)] {
			bad("unknown tracks %q", m.Tracks)
		}
		if !validReaction(m.Reaction) {
			bad("unknown reaction %q (launch, knockdown, throw or <level>_light|_heavy)", m.Reaction)
		}
		if (m.Level == "throw") != (m.Input == "LP+LK" || m.Input == "LR+LN") {
			bad("throws and only throws use the LP+LK pair")
		}
		if m.Pair != nil && (m.Level != "throw" || m.Pair.GapMM < 0 || m.Pair.AttackerClip == "" || m.Pair.VictimClip == "") {
			bad("pair is for throws: gap_mm >= 0, attacker_clip and victim_clip")
		}
		if m.Pair != nil && m.BreakWindow != 0 && m.BreakWindow+34 != throwPairFrames {
			bad("a paired throw keeps break_window 20: the paired clips last %d frames", throwPairFrames)
		}
		if m.GuardDamage != nil && *m.GuardDamage < 0 {
			bad("guard_damage must not be negative")
		}
		if m.ReachAssistMM < 0 || (known && f.AssistCapMM > 0 && m.ReachAssistMM > f.AssistCapMM) {
			bad("reach_assist_mm %d outside 0..%d (reach_assist_cap_mm of %s)", m.ReachAssistMM, f.AssistCapMM, code)
		}
		if m.Cinematic && m.Context != contextName(f, "power") {
			bad("only the power move raises the cinematic flag")
		}
		if m.Ground && m.Level != "low" {
			bad("a move that hits the floor is a low")
		}
		fr := m.Frames
		if fr.Startup < 1 || fr.Active < 1 || fr.Recovery < 0 {
			bad("frames must be startup >= 1, active >= 1, recovery >= 0")
		}
		if m.Damage < 0 || m.Hitstop < 0 || m.Blockstun < 0 || m.Hitstun < 0 || m.PushbackMM < 0 {
			bad("damage, hitstop, blockstun, hitstun and pushback must not be negative")
		}
		// frames from the hit until the attacker can act, against the defender's blockstun
		if adv := m.Blockstun - (fr.Active - 1 + fr.Recovery); m.Level != "throw" && adv > maxBlockAdvantage {
			bad("advantage on block %+d, at most %+d", adv, maxBlockAdvantage)
		}
		total := totalFrames(m)
		if n := len(m.Generated.HitTrack); n > 0 && n != total {
			bad("clip has %d frames, the data %d (startup + active - 1 + recovery)", n, total)
		}
		if n := len(m.Generated.RootMM); n > 0 && n != total {
			bad("root motion has %d frames, the data %d", n, total)
		}
		if len(m.Hit) == 0 || len(m.Hit) > 3 {
			bad("hit needs 1 to 3 capsules")
		}
		for _, h := range m.Hit {
			if h.F[0] < fr.Startup || h.F[1] > fr.Startup+fr.Active-1 || h.F[0] > h.F[1] {
				bad("hit frames %v outside the active frames %d-%d", h.F, fr.Startup, fr.Startup+fr.Active-1)
			}
			if h.RMM <= 0 || h.LenMM < 0 {
				bad("hit capsule needs r_mm > 0 and len_mm >= 0")
			}
			if known && !boneIn(f, m.Context, h.Bone) {
				bad("bone %q is not in the %s pose of %s", h.Bone, m.Context, code)
			}
		}
		for _, c := range m.Cancel {
			if c.From > c.To || c.From < 1 || c.To > total {
				bad("cancel window %d-%d outside the move (%d frames)", c.From, c.To, total)
			}
			for _, into := range c.Into {
				if _, ok := ds.moves[into]; !ok {
					bad("cancel into unknown move %s", into)
				} else if ds.owner[into] != code {
					bad("cancel into a move of another fighter: %s", into)
				}
			}
		}
	}
	for code := range perFighter {
		if perFighter[code] > maxMoves {
			errs = append(errs, fmt.Errorf("fighter %s: %d moves, the core holds %d", code, perFighter[code], maxMoves))
		}
	}
	return append(errs, checkChains(ds)...)
}

// checkChains: cancel chains are acyclic and their scaled damage stays under 60 % of the smallest health.
func checkChains(ds dataSet) []error {
	minHealth := 0
	for _, f := range ds.fighters {
		if minHealth == 0 || f.Health < minHealth {
			minHealth = f.Health
		}
	}
	var errs []error
	var walk func(id string, depth int, seen map[string]bool) (int, error)
	walk = func(id string, depth int, seen map[string]bool) (int, error) {
		if seen[id] {
			return 0, fmt.Errorf("cancel loop through %s", id)
		}
		m, ok := ds.moves[id]
		if !ok {
			return 0, nil
		}
		seen[id] = true
		defer delete(seen, id)
		best := 0
		for _, c := range m.Cancel {
			for _, into := range c.Into {
				d, err := walk(into, depth+1, seen)
				if err != nil {
					return 0, err
				}
				best = max(best, d)
			}
		}
		return m.Damage*comboScale[min(depth, len(comboScale)-1)]/100 + best, nil
	}
	for _, id := range sortedKeys(ds.moves) {
		dmg, err := walk(id, 0, map[string]bool{})
		if err != nil {
			errs = append(errs, fmt.Errorf("%s: %w", id, err))
			continue
		}
		if minHealth > 0 && dmg*100 > minHealth*maxChainPercent {
			errs = append(errs, fmt.Errorf("%s: chain damage %d is over %d %% of %d health", id, dmg, maxChainPercent, minHealth))
		}
	}
	return errs
}

func checkAI(levelsByName map[string]aiLevel) []error {
	var errs []error
	for _, name := range aiLevels {
		if _, ok := levelsByName[name]; !ok && len(levelsByName) > 0 {
			errs = append(errs, fmt.Errorf("ai/%s.json missing (the roster has %s)", name, strings.Join(aiLevels, ", ")))
		}
	}
	for _, name := range sortedKeys(levelsByName) {
		a := levelsByName[name]
		if a.ReactionFrames < 0 || a.ReactionFrames >= 60 || a.ThinkFrames < 1 {
			errs = append(errs, fmt.Errorf("ai/%s: reaction_frames 0..59, think_frames >= 1", name))
		}
		for k, v := range map[string]int{"block": a.BlockPM, "punish": a.PunishPM, "sidestep": a.SidestepPM, "throw_break": a.ThrowBreakPM,
			"low": a.LowPM, "throw": a.ThrowPM, "aggression": a.AggressionPM, "juggle": a.JugglePM, "roll": a.RollPM, "chain": a.ChainPM,
			"dash": a.DashPM, "adapt": a.AdaptPM, "sloppy": a.SloppyPM, "chase": a.ChasePM, "memory": a.MemoryPM, "power": a.PowerPM,
			"ground": a.GroundPM, "wakeup": a.WakeupPM} {
			if v < 0 || v > 1000 {
				errs = append(errs, fmt.Errorf("ai/%s: %s_pm %d outside 0..1000", name, k, v))
			}
		}
	}
	return errs
}

func contextOf(f fighter, ctx string) bool {
	for _, g := range genericContexts {
		if contextName(f, g) == ctx {
			return true
		}
	}
	return false
}

func hasSFX(m move) bool {
	for _, e := range m.Events {
		if e.SFX != "" {
			return true
		}
	}
	return false
}

func validReaction(r string) bool {
	if r == "launch" || r == "knockdown" || r == "throw" || r == "crumple" {
		return true
	}
	lvl, weight, ok := strings.Cut(r, "_")
	return ok && levels[lvl] && (weight == "light" || weight == "heavy")
}

func orNone(s string) string {
	if s == "" {
		return "none"
	}
	return s
}

func contains(list []string, s string) bool {
	for _, v := range list {
		if v == s {
			return true
		}
	}
	return false
}

func sortedKeys[V any](m map[string]V) []string {
	keys := make([]string, 0, len(m))
	for k := range m {
		keys = append(keys, k)
	}
	sort.Strings(keys)
	return keys
}

// dataReport prints the frame data of every move (plan ch. 2.3): advantage on hit and on block, for tuning.
func dataReport(root string) error {
	ds, errs := loadDataSet(root)
	if len(errs) > 0 {
		return errors.Join(errs...)
	}
	fmt.Println("| Úder | Kontext | Vstup | Výška | Start | Aktivní | Zotavení | Celkem | Poškození | Na zásah | Na kryt |")
	fmt.Println("|---|---|---|---|---|---|---|---|---|---|---|")
	for _, id := range sortedKeys(ds.moves) {
		fmt.Println(reportRow(ds.moves[id]))
	}
	return nil
}

func reportRow(m move) string {
	after := m.Frames.Active - 1 + m.Frames.Recovery // frames of the attacker after the first active frame
	onHit := fmt.Sprintf("%+d", m.Hitstun-after)
	switch m.Reaction {
	case "launch":
		onHit = "vyhození"
	case "knockdown":
		onHit = "pád"
	case "throw":
		onHit = "hod"
	}
	onBlock := fmt.Sprintf("%+d", m.Blockstun-after)
	if m.Level == "throw" {
		onBlock = "–"
	}
	return fmt.Sprintf("| %s | %s | %s | %s | %d | %d | %d | %d | %d | %s | %s |", m.ID, m.Context, m.Input, m.Level, m.Frames.Startup,
		m.Frames.Active, m.Frames.Recovery, totalFrames(m), m.Damage, onHit, onBlock)
}
