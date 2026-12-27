"""Path C: keyframing from text (plan ch. 3.4 C). Poses as numbers -> interpolated, retimed clip -> FBX per clip.

  blender -b --factory-startup -P Tools/pipeline/build_clips.py -- <char> [clip ...] [--out DIR] [--preview]

Inputs:
  Data/skeleton/<char>.json              bones, rest pose, limits, legs (IK chains)
  Tools/pipeline/poses/<char>/_lib.json  named poses (guard, ...) shared by the clips
  Tools/pipeline/poses/<char>/<clip>.json  key frames; times are anchors on the frame data of Data/moves:
      "start" = frame 1, "hit" = first active frame (= startup), "active_end" = startup + active - 1,
      "end" = last frame (= startup + active - 1 + recovery), with offsets ("hit-3", "end+1") or plain numbers.
Per frame, every channel is interpolated with a monotone cubic (no overshoot past a key, continuous speed).
Legs are IK chains whose ankle targets come from the keys ("feet", in root space) or from a gait generator
(walk: stance feet fixed in the world, so no sliding by construction). The visual result is baked to FK
(local rotations every frame), exported as FBX, imported back, and sampled into <clip>.bake.json for the gate.
Clip length and the core's root motion (dash, backdash, sidestep, roll, jump arc) come from clip_timing.py.
"feet_space": "world" makes the "feet" keys world positions (dash, roll: a planted foot repeats one value).
"target" (attacks, M5a): the intended hit pose, written before the keys (a key without "at"). It is built as a
one-frame <char>_<clip>.target.fbx; render_sheets.py compares its silhouette with the clip's hit frame.
"""
import json
import math
import re
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bp_common as C  # noqa: E402
import clip_timing as T  # noqa: E402
import bpy  # noqa: E402
from mathutils import Euler, Matrix, Vector  # noqa: E402

POSES = C.REPO / "Tools" / "pipeline" / "poses"


# ------------------------------------------------------------------ timing --
def fighter(char):
    return T.fighter(char)


def resolve_time(at, anchors, total):
    if isinstance(at, (int, float)):
        return float(at)
    m = re.fullmatch(r"([a-z_]+)?\s*([+-]\s*\d+(?:\.\d+)?)?", at.strip())
    if at.endswith("%"):
        return 1 + (total) * float(at[:-1]) / 100.0
    if not m or (m.group(1) and m.group(1) not in anchors):
        raise ValueError(f"bad key time {at!r}")
    base = anchors[m.group(1)] if m.group(1) else 0
    return base + (float(m.group(2).replace(" ", "")) if m.group(2) else 0)


# ----------------------------------------------------------- interpolation --
def pchip(ts, ys, t):
    """Monotone cubic Hermite (Fritsch-Carlson): passes through keys, no overshoot, C1."""
    n = len(ts)
    if n == 1 or t <= ts[0]:
        return ys[0]
    if t >= ts[-1]:
        return ys[-1]
    h = [ts[i + 1] - ts[i] for i in range(n - 1)]
    d = [(ys[i + 1] - ys[i]) / h[i] for i in range(n - 1)]
    m = [0.0] * n
    m[0], m[-1] = d[0], d[-1]
    for i in range(1, n - 1):
        if d[i - 1] * d[i] <= 0:
            m[i] = 0.0
        else:
            w1, w2 = 2 * h[i] + h[i - 1], h[i] + 2 * h[i - 1]
            m[i] = (w1 + w2) / (w1 / d[i - 1] + w2 / d[i])
    # flat ends at holds: a key that equals its neighbour keeps zero speed
    for i in (0, n - 1):
        j = 0 if i == 0 else n - 2
        if d[j] == 0:
            m[i] = 0.0
    k = max(i for i in range(n - 1) if ts[i] <= t)
    s = (t - ts[k]) / h[k]
    h00, h10, h01, h11 = 2 * s**3 - 3 * s**2 + 1, s**3 - 2 * s**2 + s, -2 * s**3 + 3 * s**2, s**3 - s**2
    return h00 * ys[k] + h10 * h[k] * m[k] + h01 * ys[k + 1] + h11 * h[k] * m[k + 1]


def channel(keys, t, getter, default):
    pts = [(k["t"], getter(k)) for k in keys]
    pts = [(a, b if b is not None else default) for a, b in pts]
    ts = [p[0] for p in pts]
    dims = len(default) if isinstance(default, (list, tuple)) else 0
    if dims:
        return [pchip(ts, [p[1][i] for p in pts], t) for i in range(dims)]
    return pchip(ts, [p[1] for p in pts], t)


# -------------------------------------------------------------------- poses --
def expand_pose(lib, key):
    """A key = named base pose(s) from the library + overrides. Bones absent everywhere stay at rest (0)."""
    out = {"bones": {}, "feet": {}, "feet_rot": {}, "ik": {}, "foot_lock": {}, "root_mm": None, "pelvis_mm": None}
    names = key.get("pose", [])
    for name in ([names] if isinstance(names, str) else names) + [None]:
        src = lib["poses"][name] if name else key
        for f in ("bones", "feet", "feet_rot", "ik", "foot_lock"):
            out[f].update(src.get(f, {}))
        for f in ("root_mm", "pelvis_mm"):
            if src.get(f) is not None:
                out[f] = src[f]
        for side in src.get("fist", []):
            for fin in ("index", "middle", "ring", "pinky"):
                for k, a in ((1, -75), (2, -85), (3, -60)):
                    out["bones"].setdefault(f"{fin}_{k:02d}_{side}", [a, 0, 0])
            out["bones"].setdefault(f"thumb_02_{side}", [-30, 0, 20 if side == "l" else -20])
    return out


def gait_feet(gait, legs, base_feet, total, speed_mm_f):
    """Per frame ankle targets in root space and root offsets. Stance: fixed in the world. Swing: smooth arc."""
    duty, lift = gait.get("duty", 0.6), gait.get("lift_mm", 60)
    stride = speed_mm_f * total            # world distance per cycle
    sweep = speed_mm_f * duty * total      # root-space travel during stance
    out = {}
    for leg, ph in gait["phase"].items():
        b = base_feet[leg]
        seq = []
        for f in range(1, total + 2):
            u = ((f - 1) / total - ph) % 1.0
            if u < duty:
                s = u / duty
                y, z = -sweep / 2 + sweep * s, 0.0
            else:
                s = (u - duty) / (1 - duty)
                q = min(1.0, max(0.0, (s - 0.12) / 0.76))  # lift off and set down vertically, travel in between
                e = q * q * (3 - 2 * q)
                y, z = sweep / 2 - sweep * e, lift * math.sin(math.pi * s)
            # forward is -Y: stance foot moves +Y in root space while the root moves -Y in the world
            seq.append([b[0], b[1] + y, b[2] + z])
        out[leg] = seq
    return out, stride


# --------------------------------------------------------------------- rig --
def add_ik(arm, sk):
    """IK chain per leg with the bone limits as IK limits; the foot copies the target's world rotation."""
    targets = {}
    rest = {b.name: b.matrix_local.copy() for b in arm.data.bones}
    limits = {b["name"]: b.get("limits_deg", {}) for b in sk["bones"]}
    for leg, spec in sk.get("legs", {}).items():
        foot = spec["foot"]
        tgt = bpy.data.objects.new(f"ik_{leg}", None)
        bpy.context.scene.collection.objects.link(tgt)
        tgt.rotation_mode = "XYZ"
        rm = arm.matrix_world @ rest[foot]
        tgt.matrix_world = rm
        targets[leg] = (tgt, rm.to_3x3().copy())
        pb = arm.pose.bones[spec["ik_bone"]]
        c = pb.constraints.new("IK")
        c.target, c.chain_count, c.use_tail, c.use_stretch = tgt, spec["chain"], True, False
        c.iterations = 500
        c.name = f"ik_{leg}"
        # No IK limits: Blender's limited IK stops short of the target (measured: ankle 40-80 mm too low). The bend
        # direction comes from the seed rotation the solver starts from ("seed_deg" in the skeleton legs); the gate
        # checks the joint limits on the baked result.
        for name in spec.get("lock_twist", []):
            arm.pose.bones[name].lock_ik_y = True
        for name in spec.get("hinge", []):  # knee-like joints bend about local X only
            arm.pose.bones[name].lock_ik_y = arm.pose.bones[name].lock_ik_z = True
        fc = arm.pose.bones[foot].constraints.new("COPY_ROTATION")
        fc.target, fc.name = tgt, f"rot_{leg}"
    return targets


def ankle_rest(arm, sk):
    return {leg: [round(x * 1000) for x in (arm.matrix_world @ arm.data.bones[s["foot"]].head_local)]
            for leg, s in sk.get("legs", {}).items()}


def bake_visual(arm, frames, setter):
    """Evaluate constraints per frame, store armature-space bone matrices, then rewrite them as plain FK keys."""
    sc = bpy.context.scene
    names = [b.name for b in arm.data.bones]
    captured = []
    for f in frames:
        setter(f)
        sc.frame_set(f)
        bpy.context.view_layer.update()
        captured.append({n: arm.pose.bones[n].matrix.copy() for n in names})
    for pb in arm.pose.bones:
        for c in list(pb.constraints):
            pb.constraints.remove(c)
    if arm.animation_data:
        arm.animation_data_clear()
    rest = {b.name: b.matrix_local.copy() for b in arm.data.bones}
    parent = {b.name: (b.parent.name if b.parent else None) for b in arm.data.bones}
    prev = {}
    for f, cap in zip(frames, captured):
        for n in names:
            p = parent[n]
            if p:
                basis = (cap[p] @ rest[p].inverted() @ rest[n]).inverted() @ cap[n]
            else:
                basis = rest[n].inverted() @ cap[n]
            pb = arm.pose.bones[n]
            loc, rot, _ = basis.decompose()
            e = rot.to_euler("XYZ", prev[n]) if n in prev else rot.to_euler("XYZ")
            prev[n] = e
            pb.rotation_euler = e
            pb.location = loc if loc.length > 1e-5 else Vector()
            pb.keyframe_insert("rotation_euler", frame=f)
            pb.keyframe_insert("location", frame=f)
    for fc in arm.animation_data.action.fcurves if hasattr(arm.animation_data.action, "fcurves") else []:
        for kp in fc.keyframe_points:
            kp.interpolation = "LINEAR"


# --------------------------------------------------------------------- clip --
def build_clip(char, clip, out, preview=False):
    t0 = time.time()
    sk = C.skeleton(char)
    lib = C.load_json(POSES / char / "_lib.json")
    spec = C.load_json(POSES / char / f"{clip}.json")
    total, anchors = T.clip_frames(char, spec)
    root_off = T.root_offsets(char, spec, total)
    target = None
    if spec.get("target"):
        # the target silhouette (plan ch. 1.4): the intended hit pose as a one-frame clip, built and solved like a key
        target = Path(out) / f"{char}_{clip}.target.fbx"
        tspec = {k: v for k, v in spec.items() if k in ("pivot_on_ball", "feet_space")}
        tspec["keys"] = [dict(spec["target"], at=1)]
        animate(char, sk, lib, tspec, 1, {"start": 1, "hit": 1, "active_end": 1, "end": 1}, None)
        C.export_fbx(target, anim=True)
    speed = animate(char, sk, lib, spec, total, anchors, root_off)
    fbx = Path(out) / f"{char}_{clip}.fbx"
    arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    if arm.animation_data and arm.animation_data.action:
        arm.animation_data.action.name = f"{char}_{clip}"
    C.export_fbx(fbx, anim=True)
    t_build = time.time() - t0
    bake = sample_fbx(char, clip, fbx, sk, spec, total, anchors, speed)
    bake["build_seconds"] = round(t_build, 1)
    if target:
        bake["target_fbx"] = str(target)
    C.write_json(Path(out) / f"{char}_{clip}.bake.json", bake)
    return dict(clip=f"{char}_{clip}", frames=total, fbx=str(fbx), seconds=round(time.time() - t0, 1))


def animate(char, sk, lib, spec, total, anchors, root_off):
    """Builds the armature and bakes the keys of spec into FK keys on frames 1..total; returns the gait speed."""
    feet_world = spec.get("feet_space") == "world"
    keys = []
    for k in spec["keys"]:
        e = expand_pose(lib, k)
        e["t"] = resolve_time(k["at"], anchors, total)
        keys.append(e)
    keys.sort(key=lambda k: k["t"])
    C.reset_scene()
    sc = bpy.context.scene
    sc.frame_start, sc.frame_end = 1, total
    arm = C.build_armature(sk)
    proxy, _ = C.build_proxy(sk, arm)
    rest_feet = ankle_rest(arm, sk)
    base_feet = dict(rest_feet)
    base_feet.update(lib.get("feet", {}))
    targets = add_ik(arm, sk)
    toe_offset = {leg: (arm.data.bones[s["foot"]].tail_local - arm.data.bones[s["foot"]].head_local)
                  for leg, s in sk.get("legs", {}).items()}
    pelvis_rest = arm.data.bones["pelvis"].matrix_local.to_3x3()
    root_rest = arm.data.bones["root"].matrix_local.to_3x3()
    bone_names = sorted({b for k in keys for b in k["bones"]})
    gait = spec.get("gait")
    speed = 0.0
    gfeet = {}
    if gait:
        speed = fighter(char)[gait["speed_from"]] * gait.get("direction", 1)
        gbase = dict(base_feet)
        gbase.update(gait.get("feet", {}))
        gfeet, _ = gait_feet(gait, sk["legs"], gbase, total, speed)

    seeds = {}
    for leg in sk.get("legs", {}).values():
        seeds.update(leg.get("seed_deg", {}))

    def setter(f):
        for n in sorted(set(bone_names) | set(seeds)):  # IK seed = default rotation of a bone no key sets
            v = channel(keys, f, lambda k: k["bones"].get(n), seeds.get(n, [0, 0, 0]))
            arm.pose.bones[n].rotation_euler = Euler([math.radians(a) for a in v])
        root = channel(keys, f, lambda k: k["root_mm"], [0, 0, 0])
        root[1] -= speed * (f - 1)  # root motion toward -Y (forward)
        if root_off:  # the core's own root motion (dash, sidestep, jump arc), exact per frame
            root = [root[i] + root_off[f - 1][i] for i in range(3)]
        arm.pose.bones["root"].location = root_rest.inverted() @ (Vector(root) / 1000)
        pel = channel(keys, f, lambda k: k["pelvis_mm"], [0, 0, 0])
        arm.pose.bones["pelvis"].location = pelvis_rest.inverted() @ (Vector(pel) / 1000)
        for leg, (tgt, rest_rot) in targets.items():
            if leg in gfeet:
                p = gfeet[leg][f - 1]
            else:
                p = channel(keys, f, lambda k: k["feet"].get(leg), base_feet[leg])
            # "feet_space": "world": ankle targets are world positions, so a planted foot is one repeated value
            tgt.location = (Vector(p) if feet_world else Vector(p) + Vector(root)) / 1000
            rr = channel(keys, f, lambda k: k["feet_rot"].get(leg), [0, 0, 0])
            rot = Euler([math.radians(a) for a in rr]).to_matrix()
            tgt.rotation_euler = (rot @ rest_rot).to_euler()
            if leg in spec.get("pivot_on_ball", []):  # the ankle orbits the ball joint, which stays planted
                o = toe_offset[leg]
                tgt.location += (o - rot @ o)
            infl = max(0.0, min(1.0, channel(keys, f, lambda k: k["ik"].get(leg), 1.0)))
            lock = max(0.0, min(1.0, channel(keys, f, lambda k: k["foot_lock"].get(leg), 1.0)))
            spec_leg = sk["legs"][leg]
            ikc = arm.pose.bones[spec_leg["ik_bone"]].constraints[f"ik_{leg}"]
            if infl < 0.999:
                # FK/IK blend: the target starts where the FK ankle is, so the blend never jumps
                ikc.influence = 0.0
                bpy.context.view_layer.update()
                kb = arm.pose.bones[spec_leg["ik_bone"]]
                fk = arm.matrix_world @ (kb.matrix @ Vector((0, kb.bone.length, 0)))
                tgt.location = fk.lerp(tgt.location, infl)
            ikc.influence = infl
            arm.pose.bones[spec_leg["foot"]].constraints[f"rot_{leg}"].influence = infl * lock

    frames = list(range(1, total + 1))
    bake_visual(arm, frames, setter)
    for tgt, _ in targets.values():
        bpy.data.objects.remove(tgt)
    return speed


def sample_fbx(char, clip, fbx, sk, spec, total, anchors, speed):
    """Import the exported FBX into an empty scene and sample what the file really contains."""
    C.reset_scene()
    arm, meshes = C.import_fbx(fbx)
    act = arm.animation_data.action if arm.animation_data else None
    lo, hi = (int(round(act.frame_range[0])), int(round(act.frame_range[1]))) if act else (1, 1)
    names = [b["name"] for b in sk["bones"]]
    blen = {b["name"]: (C.mm(b["tail"]) - C.mm(b["head"])).length for b in sk["bones"]}
    sc = bpy.context.scene
    frames = []
    prev = {}
    for f in range(lo, hi + 1):
        sc.frame_set(f)
        pos, rot = {}, {}
        for n in names:
            pb = arm.pose.bones.get(n)
            if pb is None:
                continue
            w = arm.matrix_world @ pb.matrix
            pos[n] = [round(x * 1000, 1) for x in w.translation]
            # FBX stores no bone length (the importer guesses leaf tails): tail = head + bone axis * length from JSON
            tail = w.translation + w.to_3x3().col[1].normalized() * blen[n]
            pos[n] += [round(x * 1000, 1) for x in tail]
            e, deg = C.euler_deg(pb.matrix_basis.to_3x3(), prev.get(n))
            prev[n] = e
            rot[n] = deg
        frames.append({"f": f, "pos": pos, "rot": rot})
    rest = {}
    for b in arm.data.bones:
        rest[b.name] = [round(x * 1000, 1) for x in (arm.matrix_world @ b.head_local)]
    return dict(char=char, clip=clip, fbx=str(fbx), fps=C.FPS, frame_range=[lo, hi], frames_expected=total,
                anchors=anchors, spec={k: v for k, v in spec.items() if k != "keys"}, root_speed_mm_f=speed,
                rest_heads=rest, blender=C.blender_version(), frames=frames)


def main():
    args = C.script_args()
    out = None
    if "--out" in args:
        i = args.index("--out")
        out = args.pop(i + 1)
        args.pop(i)
    preview = "--preview" in args
    args = [a for a in args if a != "--preview"]
    char = args[0]
    clips = args[1:] or sorted(p.stem for p in (POSES / char).glob("*.json") if not p.stem.startswith("_"))
    out = Path(out) if out else C.env_out(f"clips/{char}")
    t0 = time.time()
    done = []
    for clip in clips:
        r = build_clip(char, clip, out, preview)
        print("BESTIA_CLIP " + json.dumps(r), flush=True)
        done.append(r)
    print("BESTIA_RESULT " + json.dumps(dict(char=char, clips=len(done), seconds=round(time.time() - t0, 1),
                                             peak_rss_mb=C.peak_rss_mb(), blender=C.blender_version())))


if __name__ == "__main__":  # retarget_smplx.py imports the rig and bake helpers
    main()
