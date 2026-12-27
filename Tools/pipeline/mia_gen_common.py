"""Shared helpers of the mia pose generator (gen_poses_mia.py): key builders, FK leg solver, blends, timing."""
import copy
import json
from pathlib import Path
import os
HERE = Path(__file__).resolve().parent
OUT = Path(os.environ.get("MIA_GEN_OUT") or HERE / "poses" / "mia")

def K(at, pose="guard", **kw):
    """A key; its dicts and lists are copied, so later edits (IK seeds, blends) never leak into shared constants."""
    k = {"at": at, "pose": pose}
    for name in ("pelvis_mm", "root_mm", "bones", "feet", "feet_rot", "ik", "foot_lock", "fist"):
        if name in kw:
            k[name] = copy.deepcopy(kw.pop(name))
    assert not kw, kw
    return k

def T(**kw):
    k = K(0, **kw)
    k.pop("at")
    return k

def at(target, when, **extra):
    """A key at `when` equal to the target, with optional merged overrides."""
    k = copy.deepcopy(target)
    k = {"at": when, **k}
    for f, v in extra.items():
        if isinstance(v, dict) and isinstance(k.get(f), dict):
            k[f] = {**k[f], **v}
        else:
            k[f] = v
    return k

def write(name, about, src, keys, target=None, **top):
    d = {"clip": f"mia_{name}", "about": about}
    d.update(src)
    d.update(top)
    if target is not None:
        d["target"] = target
    d["keys"] = keys
    (OUT / f"{name}.json").write_text(json.dumps(d, indent=1) + "\n")

import math
L1, L2 = 440.0, 425.0

def leg(fwd, down, out=0.0, side="l", lean=0.0, foot=None):
    """FK angles for a leg: ankle `fwd` mm forward and `down` mm below the hip (world, before the pelvis lean),
    `out` degrees of abduction. lean = pelvis x (negative = leaning back swings the legs forward)."""
    r = min(math.hypot(fwd, down), L1 + L2 - 5)
    phi = math.pi - math.acos(max(-1, min(1, (L1 * L1 + L2 * L2 - r * r) / (2 * L1 * L2))))
    th = math.atan2(fwd, down) + math.acos(max(-1, min(1, (L1 * L1 + r * r - L2 * L2) / (2 * L1 * r))))
    tx = -math.degrees(th) - lean
    cx = math.degrees(phi)
    z = -out if side == "l" else out
    s = side
    d = {f"thigh_{s}": [round(tx, 1), 0, round(z, 1)], f"calf_{s}": [round(cx, 1), 0, 0]}
    d[f"foot_{s}"] = [foot if foot is not None else round(max(-40, min(45, -(tx + cx) * 0.5)), 1), 0, 0]
    return d

GUARD_FEET = {"l": [110, -170, 85], "r": [-120, 190, 85]}
CROUCH_FEET = {"l": [110, -170, 85], "r": [-142, 151, 143]}

def plant(side, pel, foot=None, lean=0.0, crouch=False):
    """FK hint for a planted leg: the FK ankle lands near the IK target, so IK/FK switches do not jump."""
    f = foot or (CROUCH_FEET if crouch else GUARD_FEET)[side]
    hip_z = 950 + pel[2]
    fwd = -(f[1] - pel[1])
    return leg(fwd, hip_z - f[2], side=side, lean=lean)

import re as _re
sys_path = str(HERE)
import sys as _sys
_sys.path.insert(0, sys_path)
import clip_timing as CT
LIB = json.loads((OUT / "_lib.json").read_text())

def _base(pose, bone):
    names = [pose] if isinstance(pose, str) else (pose or [])
    v = None
    for n in names:
        p = LIB["poses"][n]
        if bone == "pelvis_mm":
            v = p.get("pelvis_mm", v)
        else:
            v = p.get("bones", {}).get(bone, v)
    return v if v is not None else [0, 0, 0]

def _time(at_, anchors, total):
    if isinstance(at_, (int, float)):
        return float(at_)
    m = _re.fullmatch(r"([a-z_]+)?\s*([+-]\s*\d+)?", at_.strip())
    base = anchors[m.group(1)] if m.group(1) else 0
    return base + (float(m.group(2).replace(" ", "")) if m.group(2) else 0)

def autofill(char, src, keys, target):
    """Bones the target sets but a key leaves to its base pose are blended toward the target by the key's progress,
    so no channel jumps from the base pose to the hit pose in the last frames."""
    total, an = CT.clip_frames(char, src)
    hit, ae, end = an["hit"], an["active_end"], an["end"]
    for k in keys:
        t = _time(k["at"], an, total)
        if hit <= t <= ae:
            continue
        w = (t - 1) / max(1, hit - 1) if t < hit else (end - t) / max(1, end - ae)
        w = max(0.0, min(1.0, w)) ** 1.3
        if w <= 0.01:
            continue
        b = k.setdefault("bones", {})
        for bone, tv in target.get("bones", {}).items():
            if bone in b or bone.startswith(("thigh", "calf", "foot")):
                continue
            bv = _base(k.get("pose"), bone)
            b[bone] = [round(bv[i] + (tv[i] - bv[i]) * w, 1) for i in range(3)]
        if "pelvis_mm" in target and "pelvis_mm" not in k:
            bv = _base(k.get("pose"), "pelvis_mm")
            k["pelvis_mm"] = [round(bv[i] + (target["pelvis_mm"][i] - bv[i]) * w, 1) for i in range(3)]
    return keys

_write0 = write
def write(name, about, src, keys, target=None, **top):
    if target is not None and "move" in src:
        keys = autofill("mia", src, keys, target)
    return _write0(name, about, src, keys, target, **top)

def plant_lift(side, pel, z=170, lean=0.0, crouch=False):
    f = list((CROUCH_FEET if crouch else GUARD_FEET)[side])
    f[2] = z
    return plant(side, pel, foot=f, lean=lean)

def lift(side, pel, z=200, crouch=False, dy=0, lean=0.0):
    """IK key fields lifting a foot straight up from its planted spot (no slide), with an FK hint near it."""
    f = list((CROUCH_FEET if crouch else GUARD_FEET)[side])
    f[1] += dy
    f[2] = z
    leg_ = f"leg_{side}"
    return dict(feet={leg_: f}, foot_lock={leg_: 0}, ik={leg_: 1}, fk=plant(side, pel, foot=f, lean=lean))

def _lib_get(pose, field, sub=None):
    names = [pose] if isinstance(pose, str) else (pose or [])
    v = None
    for n in names:
        p = LIB["poses"][n].get(field)
        if p is None:
            continue
        v = p if sub is None else p.get(sub, v)
    return v

def seed_legs(keys):
    """IK seed: a key with an IK leg and no FK leg rotations gets the FK pose that puts the ankle near its target,
    so Blender's solver starts close and does not hop between solutions frame to frame."""
    for k in keys:
        b = k.setdefault("bones", {})
        pel = k.get("pelvis_mm") or _lib_get(k.get("pose"), "pelvis_mm") or [0, 0, 0]
        root = (b.get("root") or _lib_get(k.get("pose"), "bones", "root") or [0, 0, 0])[0]
        if abs(root) > 25:
            continue
        lean = (b.get("pelvis") or _lib_get(k.get("pose"), "bones", "pelvis") or [0, 0, 0])[0]
        for s in ("l", "r"):
            legn = f"leg_{s}"
            ik = (k.get("ik") or {}).get(legn, (_lib_get(k.get("pose"), "ik") or {}).get(legn, 1))
            if ik < 0.5 or f"thigh_{s}" in b or _lib_get(k.get("pose"), "bones", f"thigh_{s}") is not None:
                continue
            foot = (k.get("feet") or {}).get(legn) or (_lib_get(k.get("pose"), "feet") or {}).get(legn) or (LIB["feet"].get(legn)) or GUARD_FEET[s]
            b.update(plant(s, pel, foot=foot, lean=lean))
    return keys

_write1 = write
def write(name, about, src, keys, target=None, seed=True, **top):
    if seed:
        keys = seed_legs(keys)
        if target is not None:
            seed_legs([target])
    return _write1(name, about, src, keys, target, **top)

def blend(k1, k2, w, at_):
    """Key between two keys: per-channel lerp; a channel only one key sets is taken from its base pose on the other side."""
    out = {"at": at_}
    pose = k2.get("pose") or k1.get("pose")
    if pose:
        out["pose"] = pose
    def val(k, bone):
        v = (k.get("bones") or {}).get(bone)
        return v if v is not None else _base(k.get("pose"), bone)
    bones = set((k1.get("bones") or {})) | set((k2.get("bones") or {}))
    for k in (k1, k2):
        names = k.get("pose")
        for n in ([names] if isinstance(names, str) else (names or [])):
            bones |= set(LIB["poses"][n].get("bones", {}))
    out["bones"] = {b: [round(val(k1, b)[i] + (val(k2, b)[i] - val(k1, b)[i]) * w, 1) for i in range(3)] for b in sorted(bones)}
    for f in ("pelvis_mm", "root_mm"):
        a = k1.get(f) or (_base(k1.get("pose"), f) if f == "pelvis_mm" else [0, 0, 0])
        b = k2.get(f) or (_base(k2.get("pose"), f) if f == "pelvis_mm" else [0, 0, 0])
        if f == "pelvis_mm" or k1.get(f) or k2.get(f):
            out[f] = [round(a[i] + (b[i] - a[i]) * w, 1) for i in range(3)]
    for f in ("feet", "feet_rot"):
        d1, d2 = k1.get(f) or {}, k2.get(f) or {}
        if d1 or d2:
            out[f] = {}
            for legn in sorted(set(d1) | set(d2)):
                a, b = d1.get(legn), d2.get(legn)
                out[f][legn] = [round(a[i] + (b[i] - a[i]) * w, 1) for i in range(3)] if a and b else (b or a)
    l1, l2 = k1.get("foot_lock") or {}, k2.get("foot_lock") or {}
    if l1 or l2:
        out["foot_lock"] = {legn: round(l1.get(legn, 1.0) + (l2.get(legn, 1.0) - l1.get(legn, 1.0)) * w, 3) for legn in sorted(set(l1) | set(l2))}
    i1 = dict(_lib_get(k1.get("pose"), "ik") or {}, **(k1.get("ik") or {}))
    i2 = dict(_lib_get(k2.get("pose"), "ik") or {}, **(k2.get("ik") or {}))
    if i1 or i2:
        out["ik"] = {legn: round(i1.get(legn, 1.0) + (i2.get(legn, 1.0) - i1.get(legn, 1.0)) * w, 3) for legn in ("leg_l", "leg_r")}
    return out

def approach(prev, target, anchor="hit", ws=(0.6, 0.85, 0.97)):
    """Ease-out keys into the hit: speed falls toward the hit frame instead of stopping dead."""
    n = len(ws)
    return [blend(prev, target, w, f"{anchor}-{n - i}") for i, w in enumerate(ws)]

def raise_feet(keys, legs, z=200, upto=None, final=None):
    """Moving IK feet in blended keys travel lifted, so they do not slide along the floor;
    after `upto` keys the foot sits on its final spot."""
    out = []
    for i, k in enumerate(keys):
        if final and upto is not None and i >= upto:
            for legn in legs:
                k.setdefault("feet", {})[legn] = list(final[legn])
        if upto is None or i < upto:
            for legn in legs:
                f = (k.get("feet") or {}).get(legn)
                if f:
                    f[2] = max(f[2], z)
                    pass
        out.append(k)
    return out

def smoother(n):
    return tuple(round(6 * u ** 5 - 15 * u ** 4 + 10 * u ** 3, 3) for u in (k / (n + 1) for k in range(1, n + 1)))

# exact FK equivalents of the IK guard / crouch legs (read back from baked clips, frame 1)
GFK = {"l": {"thigh_l": [-26.7, -1.1, -4.9], "calf_l": [36.2, 0, 0], "foot_l": [-5.6, -16.8, -18.7]},
       "r": {"thigh_r": [-9.8, 0.5, 6.3], "calf_r": [34.6, 0, 0], "foot_r": [-24.6, 7.7, -1.6]}}
CFK = {"l": {"thigh_l": [-79.8, -5.3, -6.4], "calf_l": [106.4, 0, 0], "foot_l": [-34.8, -20.9, -3.4]},
       "r": {"thigh_r": [-58.9, 6.0, 10.6], "calf_r": [117.6, 0, 0], "foot_r": [-40.0, 1.9, -11.7]}}

def lifted(fk, side, flex=15, knee=25):
    """The same FK leg with the foot lifted off the floor (hip flexed, knee bent more)."""
    out = {k: list(v) for k, v in fk.items()}
    out[f"thigh_{side}"][0] -= flex
    out[f"calf_{side}"][0] += knee
    return out
