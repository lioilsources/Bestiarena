#!/usr/bin/env python3
"""Measurement gate for clips (WORKFLOW ch. 5, plan ch. 3.5): hard numbers, no judgement.

  python3 -I Tools/pipeline/anim_check.py [--char mia|bestie] [--assets run/assets] [--json OUT]
        [--clips DIR]   measure the clips of DIR only (<char>_<clip>.bake.json, e.g. path A in run/assets/clips_pathA);
                        pose files without a clip there are skipped and coverage is not reported
  go run ./Tools/bestia anim check            # the same, logged to docs/lab/runs.jsonl

Reads <assets>/clips/<char>/<char>_<clip>.bake.json (sampled from the exported FBX after re-import) and checks:
  length    frames in the FBX == frames from the data (Data/moves: startup + active - 1 + recovery; a reaction:
            hitstun of the move named in frames_from; a loop: "frames" of its pose file), recomputed here
  rest      rest pose of the FBX == Data/skeleton/<char>.json (bone heads within 2 mm)
  limits    every local rotation inside limits_deg of its bone (1 degree tolerance)
  ground    no foot bone end below the ground by more than 10 mm, and a planted foot really reaches it
  slide     a contact point ("contacts": ball joint, paw tip) under plant_height_mm drifts at most slide_mm
            in the plane while it stays down
  spikes    effector speed change per frame under max_dv_mm_f, speed under max_speed_mm_f (loops: across the seam)
  walk      root speed of a gait clip == walk speed of the fighter (Data/fighters) within walk_speed_tolerance
  root      a clip with "root_motion" (dash, sidestep, roll, jump) travels what the core travels, within 5 mm
  target    an attack ("move") has a "target" pose (the hit silhouette written before the clip) and that target
            still has the hash recorded in Tools/pipeline/targets.lock.json: a target is a spec, it is never moved
            toward the clip afterwards. Re-specifying a move on purpose: --lock rewrites the lock (say why in the commit)
Exit code 1 when any clip fails. Also reports coverage against Tools/pipeline/clip_list.json (83 clips per fighter,
plan ch. 1.4): missing clips and clips whose length differs from the list. Standard library only.
"""
import argparse
import hashlib
import json
import math
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))  # -I leaves the script directory out
import clip_timing as T  # noqa: E402
LIMIT_TOL = 1.0
REST_TOL = 2.0


def load(p):
    with open(p) as f:
        return json.load(f)


def expected_frames(char, spec):
    total, anchors = T.clip_frames(char, spec)
    return total, (anchors["hit"] if "move" in spec else None)


def wrap(a):
    return (a + 180.0) % 360.0 - 180.0


def dist(a, b):
    return math.sqrt(sum((x - y) ** 2 for x, y in zip(a, b)))


def check_clip(bake, sk, spec):
    res = {"clip": f"{bake['char']}_{bake['clip']}", "fails": [], "metrics": {}}
    gate = sk["gate"]
    frames = bake["frames"]
    n = len(frames)
    exp, hit = expected_frames(bake["char"], spec)
    res["metrics"]["frames"] = n
    res["metrics"]["frames_expected"] = exp
    if n != exp or bake["frame_range"] != [1, exp]:
        res["fails"].append(f"length: FBX has {n} frames {bake['frame_range']}, data says {exp}")

    worst_rest = 0.0
    for b in sk["bones"]:
        got = bake["rest_heads"].get(b["name"])
        if got is None:
            res["fails"].append(f"rest: bone {b['name']} missing in the FBX")
            continue
        worst_rest = max(worst_rest, dist(got, b["head"]))
    res["metrics"]["rest_err_mm"] = round(worst_rest, 2)
    if worst_rest > REST_TOL:
        res["fails"].append(f"rest: bone heads differ from the skeleton by {worst_rest:.1f} mm")

    worst = (0.0, "")
    for b in sk["bones"]:
        lim = b.get("limits_deg")
        if not lim:
            continue
        for fr in frames:
            r = fr["rot"].get(b["name"])
            if r is None:
                continue
            for i, ax in enumerate("xyz"):
                lo, hi = lim[ax]
                if lo <= -180 and hi >= 180:
                    continue
                a = wrap(r[i])
                over = max(lo - a, a - hi, 0.0)
                if over > worst[0]:
                    worst = (over, f"{b['name']}.{ax}={a:.1f} outside [{lo},{hi}] at f{fr['f']}")
    res["metrics"]["limit_over_deg"] = round(worst[0], 2)
    if worst[0] > LIMIT_TOL:
        res["fails"].append(f"limits: {worst[1]}")

    worst_slide = (0.0, "")
    for foot, end in sk["contacts"]:
        seg_start = None
        for fr in frames:
            p = fr["pos"].get(foot)
            if p is None:
                break
            low = p[:3] if end == "head" else p[3:]
            down = low[2] <= gate["plant_height_mm"]
            if down and seg_start is None:
                seg_start = low
            elif down:
                d = math.hypot(low[0] - seg_start[0], low[1] - seg_start[1])
                if d > worst_slide[0]:
                    worst_slide = (d, f"{foot} drifts {d:.1f} mm at f{fr['f']}")
            else:
                seg_start = None
    res["metrics"]["slide_mm"] = round(worst_slide[0], 1)
    lowest = min(min(fr["pos"][ft][2], fr["pos"][ft][5]) for fr in frames for ft in sk["feet"] if ft in fr["pos"])
    res["metrics"]["foot_min_z_mm"] = round(lowest, 1)
    if lowest < -10:
        res["fails"].append(f"ground: a foot goes {-lowest:.0f} mm under the ground")
    if worst_slide[0] > gate["slide_mm"]:
        res["fails"].append(f"slide: {worst_slide[1]} (max {gate['slide_mm']})")

    loop = spec.get("loop", False)
    shift = [0.0, 0.0, 0.0]
    if loop and n > 1:
        r0, r1 = frames[0]["pos"]["root"], frames[-1]["pos"]["root"]
        step = [(r1[i] - r0[i]) / (n - 1) for i in range(3)]
        shift = [step[i] * n for i in range(3)]
    worst_dv, worst_v = (0.0, ""), (0.0, "")
    for eff in sk["effectors"]:
        pts = [fr["pos"][eff][3:] for fr in frames if eff in fr["pos"]]
        if loop:
            pts = pts + [[pts[0][i] + shift[i] for i in range(3)]]
        vel = [[b[i] - a[i] for i in range(3)] for a, b in zip(pts, pts[1:])]
        for k, v in enumerate(vel):
            s = math.sqrt(sum(x * x for x in v))
            if s > worst_v[0]:
                worst_v = (s, f"{eff} {s:.0f} mm/frame at f{k + 2}")
            if k:
                dv = dist(v, vel[k - 1])
                if dv > worst_dv[0]:
                    worst_dv = (dv, f"{eff} speed jumps {dv:.0f} mm/frame at f{k + 1}")
    res["metrics"]["max_speed_mm_f"] = round(worst_v[0], 1)
    res["metrics"]["max_dv_mm_f"] = round(worst_dv[0], 1)
    if worst_v[0] > gate["max_speed_mm_f"]:
        res["fails"].append(f"spikes: {worst_v[1]} (max {gate['max_speed_mm_f']})")
    if worst_dv[0] > gate["max_dv_mm_f"]:
        res["fails"].append(f"spikes: {worst_dv[1]} (max {gate['max_dv_mm_f']})")

    if "gait" in spec:
        want = load(REPO / "Data" / "fighters" / f"{bake['char']}.json")[spec["gait"]["speed_from"]]
        r0, r1 = frames[0]["pos"]["root"], frames[-1]["pos"]["root"]
        got = math.hypot(r1[0] - r0[0], r1[1] - r0[1]) / max(1, n - 1)
        res["metrics"]["walk_mm_f"] = round(got, 2)
        res["metrics"]["walk_mm_f_data"] = want
        if abs(got - want) > want * gate["walk_speed_tolerance"]:
            res["fails"].append(f"walk: root {got:.1f} mm/frame, data {want}")

    want_root = T.root_total(bake["char"], spec)
    if want_root:  # dash, backdash, sidestep, roll: the clip travels what the core travels
        r0, r1 = frames[0]["pos"]["root"], frames[-1]["pos"]["root"]
        got = [r1[i] - r0[i] for i in range(3)]
        err = dist(got, want_root)
        res["metrics"]["root_err_mm"] = round(err, 1)
        if err > 5:
            res["fails"].append(f"root: travels {[round(x) for x in got]} mm, the core {want_root}")

    if hit and "move" in spec:
        move = load(REPO / "Data" / "moves" / bake["char"] / f"{spec['move'].split('.', 1)[1]}.json")
        sim_bone = move["hit"][0]["bone"]
        bone = sk.get("sim_bones", {}).get(sim_bone, sim_bone)
        fr = frames[hit - 1]["pos"].get(bone)
        if fr:
            root = frames[hit - 1]["pos"]["root"]
            # sim space: x forward (-Y here), y up, z = left (+X here); reported, not gated
            res["metrics"]["hit_bone"] = bone
            res["metrics"]["hit_pos_sim_mm"] = [round(-(fr[4] - root[1])), round(fr[5]), round(fr[3] - root[0])]
    res["ok"] = not res["fails"]
    return res


POWER = {"mia": "pw_rk", "bestie": "pw_rp"}


def fill(text, char):
    """Placeholders of clip_list.json: {me}, {opp}, {power}; "a|b" in a move name picks the move that exists."""
    opp = "bestie" if char == "mia" else "mia"
    text = text.replace("{me}", char).replace("{opp}", opp).replace("{power}", POWER.get(char, ""))
    if "|" in text:
        who, rest = text.split(".", 1)
        names, field = rest.rsplit(".", 1)
        for n in names.split("|"):
            if (REPO / "Data" / "moves" / who / f"{n}.json").exists():
                return f"{who}.{n}.{field}"
    return text


LOCK = REPO / "Tools" / "pipeline" / "targets.lock.json"


def target_hash(target):
    return hashlib.sha256(json.dumps(target, sort_keys=True, separators=(",", ":")).encode()).hexdigest()[:16]


def target_fails(clip, spec, lock):
    """The target rule (plan ch. 1.4: a move starts as a silhouette and ends compared with it)."""
    if "move" not in spec:
        return []
    if not spec.get("target"):
        return ["target: an attack needs a target pose (the hit silhouette, written before the keys)"]
    want = lock.get(clip)
    if want is None:
        return ["target: not in targets.lock.json (anim_check.py --lock records a new spec)"]
    if want != target_hash(spec["target"]):
        return ["target: changed after it was locked; a target is the spec, fix the clip instead "
                "(or re-spec on purpose: anim_check.py --lock)"]
    return []


def coverage(char, poses):
    """Clips of Tools/pipeline/clip_list.json (83 per fighter) against the pose files: missing ones, and clips whose
    length differs from the list's frame source."""
    cl = load(REPO / "Tools" / "pipeline" / "clip_list.json")
    want = {}
    for group, items in cl["groups"].items():
        for it in items:
            if it["name"].startswith("<"):
                for m in cl["moves"].get(char, []):
                    want[m] = (group, {"move": f"{char}.{m}"})
                continue
            src = {k: (fill(v, char) if isinstance(v, str) else v) for k, v in it.items()
                   if k in ("move", "frames_from", "frames")}
            want[it["name"]] = (group, src)
    missing, wrong = [], []
    for name, (group, src) in want.items():
        pf = poses / f"{name}.json"
        if not pf.exists():
            missing.append(name)
            continue
        if not src:  # a loop whose length the pose file chooses
            continue
        try:
            got, _ = T.clip_frames(char, load(pf))
            exp, _ = T.clip_frames(char, src)
        except (KeyError, ValueError, FileNotFoundError) as e:
            wrong.append(f"{name}: {e}")
            continue
        if got != exp:
            wrong.append(f"{name}: {got} frames, the list says {exp} ({src})")
    extra = sorted(p.stem for p in poses.glob("*.json") if not p.stem.startswith("_") and p.stem not in want)
    return {"char": char, "listed": len(want), "present": len(want) - len(missing), "missing": sorted(missing),
            "wrong_length": wrong, "extra": extra}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--char", action="append")
    ap.add_argument("--assets", default=str(REPO / "run" / "assets"))
    ap.add_argument("--json")
    ap.add_argument("--clips", help="directory of <char>_<clip>.bake.json to measure instead of <assets>/clips/<char>")
    ap.add_argument("--lock", action="store_true", help="record the current targets as the spec")
    a = ap.parse_args()
    chars = a.char or ["mia", "bestie"]
    lock = load(LOCK) if LOCK.exists() else {}
    if a.lock:
        for char in chars:
            for pf in sorted((REPO / "Tools" / "pipeline" / "poses" / char).glob("*.json")):
                spec = load(pf)
                if spec.get("target"):
                    lock[f"{char}_{pf.stem}"] = target_hash(spec["target"])
        LOCK.write_text(json.dumps(dict(sorted(lock.items())), indent=1) + "\n")
        print(f"targets.lock.json: {len(lock)} targets")
    results = []
    for char in chars:
        sk = load(REPO / "Data" / "skeleton" / f"{char}.json")
        poses = REPO / "Tools" / "pipeline" / "poses" / char
        for pf in sorted(poses.glob("*.json")):
            if pf.stem.startswith("_"):
                continue
            spec = load(pf)
            bp = (Path(a.clips) if a.clips else Path(a.assets) / "clips" / char) / f"{char}_{pf.stem}.bake.json"
            if a.clips and not bp.exists():
                continue
            if not bp.exists():
                results.append({"clip": f"{char}_{pf.stem}", "ok": False, "fails": ["missing: no exported clip"],
                                "metrics": {}})
                continue
            r = check_clip(load(bp), sk, {k: v for k, v in spec.items() if k != "keys"})
            tf = target_fails(f"{char}_{pf.stem}", spec, lock)
            if tf:
                r["fails"] = r["fails"] + tf
                r["ok"] = False
            results.append(r)
    w = max(len(r["clip"]) for r in results) if results else 10
    for r in results:
        m = r["metrics"]
        line = (f"{r['clip']:<{w}}  {'ok  ' if r['ok'] else 'FAIL'}  frames {m.get('frames', '-')}/{m.get('frames_expected', '-')}"
                f"  limit+{m.get('limit_over_deg', '-')}  slide {m.get('slide_mm', '-')}  v {m.get('max_speed_mm_f', '-')}"
                f"  dv {m.get('max_dv_mm_f', '-')}")
        if "walk_mm_f" in m:
            line += f"  walk {m['walk_mm_f']}/{m['walk_mm_f_data']}"
        print(line)
        for f in r["fails"]:
            print("    " + f)
    passed = sum(r["ok"] for r in results)
    print(f"anim check: {passed}/{len(results)} clips pass")
    # coverage of plan ch. 1.4 (83 clips per fighter): reported, not part of the exit code, so a fighter in progress
    # still gets its finished clips measured
    cov = [] if a.clips else [coverage(c, REPO / "Tools" / "pipeline" / "poses" / c) for c in chars]
    for c in cov:
        print(f"coverage {c['char']}: {c['present']}/{c['listed']} clips of clip_list.json"
              + (f"; missing {', '.join(c['missing'])}" if c["missing"] else "")
              + (f"; not in the list {', '.join(c['extra'])}" if c["extra"] else ""))
        for w in c["wrong_length"]:
            print("    length " + w)
    if a.json:
        Path(a.json).parent.mkdir(parents=True, exist_ok=True)
        Path(a.json).write_text(json.dumps({"passed": passed, "total": len(results), "coverage": cov,
                                            "clips": results}, indent=1) + "\n")
    sys.exit(0 if results and passed == len(results) else 1)


if __name__ == "__main__":
    main()
