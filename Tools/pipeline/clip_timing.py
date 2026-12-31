"""Clip length and root motion straight from the data, shared by build_clips.py (Blender) and anim_check.py (gate).

Standard library only. Frame sources a pose file may name:
  "move": "mia.st_lp"                       startup + active - 1 + recovery of Data/moves/mia/st_lp.json
  "frames_from": "bestie.st_lp.hitstun"     a field of a move (a reaction lasts the hitstun of the move causing it);
                                            frame fields too: "mia.st_rp.recovery" (a whiff ending lasts the recovery)
  "frames_from": "mia.max.blockstun"        the largest value of that field over all moves of a fighter (a block lasts
                                            the longest blockstun the opponent can cause; shorter ones blend out early)
  "frames_from": "opp.max.blockstun"        the same over all the other fighters
  "frames_from": "fighter.dash.frames"      a field of the clip's own fighter (Data/fighters/<char>.json)
  "frames_from": "sim.GETUP_FRAMES"         a constant of the core (Source/BestiaSim/Public/BestiaSim/Match.h)
  "frames_from": "jump.airtime"             frames in the air of the core's jump (jump.vy, jump.gravity)
  "frames": 48                              a loop or a presentation clip
Root motion the core applies, reproduced per frame (frame 1 = 0):
  "root_motion": {"burst": "dash"|"backdash"|"sidestep"|"sidestep_r"|"roll"|"roll_fwd"}   distance in n frames, fastest first
  "root_motion": {"arc": "jump"}                                  height of the core's jump, y += vy; vy -= g
  "root_motion": {"arc": "jump", "drift": 1|-1}                   forward or back jump: jump.vx per frame in the air
"""
import json
import re
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
MATCH_H = REPO / "Source" / "BestiaSim" / "Public" / "BestiaSim" / "Match.h"


def load(p):
    with open(p) as f:
        return json.load(f)


def move(move_id):
    char, name = move_id.split(".", 1)
    return load(REPO / "Data" / "moves" / char / f"{name}.json")


def fighter(char):
    return load(REPO / "Data" / "fighters" / f"{char}.json")


def fighters():
    """Codes of Data/fighters, in the core's order."""
    return [p.stem for p in sorted((REPO / "Data" / "fighters").glob("*.json"))]


def animated():
    """Fighters that already have clips (a new one starts grey, with data only)."""
    return [c for c in fighters() if (REPO / "Tools" / "pipeline" / "poses" / c).is_dir()]


def power_move(char):
    """Name of the fighter's power move (context "power"), or ""."""
    for p in sorted((REPO / "Data" / "moves" / char).glob("*.json")):
        if load(p)["context"] == "power":
            return p.stem
    return ""


def sim_const(name):
    m = re.search(rf"\b{name}\s*=\s*(\d+)", MATCH_H.read_text())
    if not m:
        raise ValueError(f"constant {name} not found in {MATCH_H.name}")
    return int(m.group(1))


def jump_heights(char):
    """Height before each tick of the core's jump, frame 1 = 0, until it lands (physics() in Match.cpp)."""
    j = fighter(char)["jump"]
    y, vy, out = 0, j["vy"], []
    while True:
        out.append(y)
        y += vy
        vy -= j["gravity"]
        if y <= 0 and vy < 0:
            return out


def frames_from(char, ref):
    head, rest = ref.split(".", 1)
    if head == "fighter":
        v = fighter(char)
        for k in rest.split("."):
            v = v[k]
        return int(v)
    if head == "sim":
        return sim_const(rest)
    if ref == "jump.airtime":
        return len(jump_heights(char))
    if head == "opp":  # the longest over every possible opponent
        return max(frames_from(char, f"{o}.{rest}") for o in fighters() if o != char)
    mid, field = ref.rsplit(".", 1)
    owner, name = mid.split(".", 1)
    if name == "max":
        vals = [frames_from(char, f"{owner}.{p.stem}.{field}")
                for p in sorted((REPO / "Data" / "moves" / owner).glob("*.json"))]
        return max(vals)
    m = move(mid)
    return int(m[field] if field in m else m["frames"][field])


def clip_frames(char, spec):
    """(total frames, anchors) of a clip; anchors are the key times "start", "hit", "active_end", "end"."""
    if "move" in spec:
        fr = move(spec["move"])["frames"]
        total = fr["startup"] + fr["active"] - 1 + fr["recovery"]
        return total, {"start": 1, "hit": fr["startup"], "active_end": fr["startup"] + fr["active"] - 1, "end": total}
    total = frames_from(char, spec["frames_from"]) if "frames_from" in spec else int(spec["frames"])
    return total, {"start": 1, "hit": 1, "active_end": 1, "end": total}


BURSTS = {  # sim direction in the facing frame: forward +, left +; Blender: forward is -Y, left is +X
    "dash": ("dash", (0, -1, 0)),
    "backdash": ("backdash", (0, 1, 0)),
    "sidestep": ("sidestep", (1, 0, 0)),
    "sidestep_r": ("sidestep", (-1, 0, 0)),  # sidestep to the fighter's right (tap down)
    "roll": (None, (0, 1, 0)),  # FS_ROLL backwards (sdir -1), ROLL_MM in ROLL_FRAMES
    "roll_fwd": (None, (0, -1, 0)),  # FS_ROLL forwards (sdir +1)
}


def burst(total, n, k):
    if k < 1 or k > n:
        return 0
    return total * 2 * (n - k + 1) // (n * (n + 1))


def root_offsets(char, spec, total):
    """Per frame root offset in mm (Blender axes) from "root_motion", or None."""
    rm = spec.get("root_motion")
    if not rm:
        return None
    out = [[0, 0, 0] for _ in range(total)]
    if "burst" in rm:
        key, axis = BURSTS[rm["burst"]]
        if key:
            d = fighter(char)[key]
            dist, n = d["mm"], d["frames"]
        else:
            dist, n = sim_const("ROLL_MM"), sim_const("ROLL_FRAMES")
        s = 0
        for f in range(total):  # frame f+1 shows the distance after f ticks
            out[f] = [axis[i] * s for i in range(3)]
            s += burst(dist, n, f + 1)
    if rm.get("arc") == "jump":
        h = jump_heights(char)
        drift = int(rm.get("drift", 0))
        vx = fighter(char)["jump"]["vx"]
        for f in range(total):
            out[f][2] += h[f] if f < len(h) else 0
            out[f][1] += -drift * vx * min(f, len(h) - 1)  # forward is -Y; the drift stops on landing
    return out


def root_total(char, spec):
    """Expected root displacement over the clip (for the gate), mm, Blender axes."""
    total, _ = clip_frames(char, spec)
    off = root_offsets(char, spec, total)
    return off[-1] if off else None
