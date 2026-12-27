"""Generates the bestie pose files (path C) in Tools/pipeline/poses/bestie/*.json.

  python3 -I Tools/pipeline/gen_poses_bestie.py

Writes the generated attacks (M5a), their judge-round-1 rework and the non-attack clips; reads the hand-made files
(_lib.json, jump, sidestep, block, ko, getup, getup_roll, ...) and Data/moves/bestie. Order matters: later steps read
clips written by earlier ones (whiffs start from an attack's active_end, throw_hit from the maul hit).
"""
import copy
import importlib.util
import json
import math
from pathlib import Path

import json, copy
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]  # repo root
OUT = ROOT / "Tools/pipeline/poses/bestie"
TAIL = [f"bx_tail_{i:02d}" for i in range(1, 11)] + ["bx_tail_club"]
W = [0.2, 0.16, 0.13, 0.11, 0.09, 0.08, 0.07, 0.06, 0.04, 0.03, 0.03]
BASE = [12, 8, 4, 0, 0, -4, 0, -6, 0, -8, 0]
FEET = {"front_l": [310, -400, 140], "front_r": [-310, -400, 140], "back_l": [280, 500, 80], "back_r": [-280, 500, 80]}
AIR_FEET = {"front_l": [310, -480, 380], "front_r": [-310, -480, 380], "back_l": [280, 420, 320], "back_r": [-280, 420, 320]}
DOWN = {"pelvis": [-4, 0, 0], "spine_02": [2, 0, 0], "spine_03": [0, 0, 0], "neck_01": [-10, 0, 0], "neck_02": [4, 0, 0], "head": [16, 0, 6], "bx_jaw": [10, 0, 0], "bx_arm_upper_l": [10, 0, -30], "bx_arm_lower_l": [-20, 0, 0], "bx_claw_l": [-30, 0, 0], "bx_arm_upper_r": [10, 0, 30], "bx_arm_lower_r": [-20, 0, 0], "bx_claw_r": [-30, 0, 0]}
DOWN_FEET = {"front_l": [360, -1050, 130], "front_r": [-360, -1050, 130], "back_l": [380, 250, 120], "back_r": [-380, 250, 120]}


def tail(x=0.0, z=0.0, base=True, prof=None):
    """Whole tail: x total raise, z total swing right, spread base-heavy (prof overrides weights)."""
    w = prof or W
    out = {}
    for i, n in enumerate(TAIL):
        lim = 28 if n == "bx_tail_club" else (38 if i >= 3 else 58)
        bx = (BASE[i] if base else 0) + x * w[i]
        bz = z * w[i]
        out[n] = [round(max(-lim, min(lim, bx)), 1), 0, round(max(-38, min(38, bz)), 1)]
    return out


EVEN = [1 / 11] * 11
TIP = [0.05, 0.06, 0.07, 0.08, 0.09, 0.1, 0.1, 0.11, 0.11, 0.11, 0.12]


def arms(lu=None, ll=None, lc=None, ru=None, rl=None, rc=None):
    b = {}
    for k, v in (("bx_arm_upper_l", lu), ("bx_arm_lower_l", ll), ("bx_claw_l", lc), ("bx_arm_upper_r", ru), ("bx_arm_lower_r", rl), ("bx_claw_r", rc)):
        if v is not None:
            b[k] = v
    return b


def K(at, pose="stand", pel=None, root=None, bones=None, feet=None, lock=None, frot=None, ik=None, **extra):
    k = {"at": at, "pose": pose}
    if pel is not None:
        k["pelvis_mm"] = pel
    if root is not None:
        k["root_mm"] = root
    if bones:
        k["bones"] = bones
    if feet:
        k["feet"] = feet
    if lock:
        k["foot_lock"] = lock
    if frot:
        k["feet_rot"] = frot
    if ik:
        k["ik"] = ik
    k.update(extra)
    return k


def B(*ds):
    out = {}
    for d in ds:
        out.update(d)
    return out


def feet(**kw):
    f = copy.deepcopy(FEET)
    for k, v in kw.items():
        f[k] = v
    return f


def lift(f, dz=0, dy=0, dx=0):
    return {k: [v[0] + (dx if v[0] > 0 else -dx), v[1] + dy, v[2] + dz] for k, v in f.items()}


def write(name, about, src, keys, target=None, **extra):
    d = {"clip": f"bestie_{name}", "about": about}
    if target is not None:
        t = {k: v for k, v in target.items() if k != "at"}
        d["target"] = t
    d.update(src)
    d.update(extra)
    d["keys"] = keys
    (OUT / f"{name}.json").write_text(json.dumps(d, indent=1) + "\n")


def mirror_key(k):
    """Mirror a key left/right (X): swap _l/_r, negate y and z rotations, negate x positions."""
    def sw(n):
        if n.endswith("_l"):
            return n[:-2] + "_r"
        if n.endswith("_r"):
            return n[:-2] + "_l"
        return n
    o = copy.deepcopy(k)
    if "bones" in o:
        o["bones"] = {sw(n): [v[0], -v[1], -v[2]] for n, v in o["bones"].items()}
    for f in ("feet", "foot_lock", "feet_rot", "ik"):
        if f in o:
            nv = {}
            for n, v in o[f].items():
                if f == "feet":
                    v = [-v[0], v[1], v[2]]
                elif f == "feet_rot":
                    v = [v[0], -v[1], -v[2]]
                nv[sw(n)] = v
            o[f] = nv
    for f in ("pelvis_mm", "root_mm"):
        if f in o:
            o[f] = [-o[f][0], o[f][1], o[f][2]]
    return o


# ---- attack helper (M5a) ----

def attack(name, about, move, pose, wind, hit, act_end, recov, wind_at="hit-6", recov_at="active_end+8", extra_keys=(), base_pose_key=None, end_key=None, late_keys=(), **extra):
    """wind/hit/act_end/recov are dicts of K kwargs (without at). hit doubles as the target."""
    start = base_pose_key or {"pose": pose}
    keys = [dict(at="start", **start)]
    for at, kw in extra_keys:
        keys.append(K(at, **kw))
    keys.append(K(wind_at, **wind))
    hk = K("hit", **hit)
    keys.append(hk)
    keys.append(K("active_end", **act_end))
    keys.append(K(recov_at, **recov))
    for at, kw in late_keys:
        keys.append(K(at, **kw))
    keys.append(dict(at="end", **(end_key or start)))
    keys.sort(key=lambda k: 0)
    write(name, about, {"move": f"bestie.{move}"}, keys, target=hk, **extra)



# ---- key helpers (rework) ----
LIB = json.loads((OUT / "_lib.json").read_text())

def tl(t):
    """offset from hit -> at string"""
    if isinstance(t, str):
        return t
    return "hit" if t == 0 else (f"hit+{t}" if t > 0 else f"hit{t}")

def full(st):
    """complete numeric state from K-kwargs-like dict (pose, pel, root, bones, feet, lock)."""
    pose = st.get("pose", "stand")
    lp = LIB["poses"][pose]
    b = copy.deepcopy(lp["bones"]); b.update(st.get("bones", {}))
    f = copy.deepcopy(lp.get("feet", LIB["feet"])); f.update(st.get("feet") or {})
    return dict(pose=pose, pel=list(st.get("pel", lp["pelvis_mm"])), root=list(st.get("root", [0, 0, 0])), bones=b, feet=f,
                lock=dict(st.get("lock") or {}))

def blend(A, B, w):
    A, B = full(A), full(B)
    lp = LIB["poses"]
    def bv(S, n):
        return S["bones"].get(n, lp[S["pose"]]["bones"].get(n, [0, 0, 0]))
    names = dict.fromkeys([*A["bones"], *B["bones"]])  # ordered, so runs are byte-stable
    mix = lambda a, b: [round(a[i] + (b[i] - a[i]) * w, 1) for i in range(3)]
    out = dict(pose=(A if w < 0.5 else B)["pose"], pel=mix(A["pel"], B["pel"]), root=mix(A["root"], B["root"]),
               bones={n: mix(bv(A, n), bv(B, n)) for n in names}, feet={n: mix(A["feet"][n], B["feet"][n]) for n in A["feet"]})
    locks = dict.fromkeys([*A["lock"], *B["lock"]])
    if locks:
        out["lock"] = {n: round(A["lock"].get(n, 1) + (B["lock"].get(n, 1) - A["lock"].get(n, 1)) * w, 2) for n in locks}
    return out

def smooth(u):
    return u * u * (3 - 2 * u)

def kk(t, st):
    s = full(st)
    k = K(tl(t), pose=s["pose"], pel=s["pel"], bones=s["bones"], feet=s["feet"], lock=s["lock"] or None)
    if any(s["root"]):
        k["root_mm"] = s["root"]
    return k

def ease(t0, t1, A, B, step=2, ends=(True, True), fn=smooth):
    """keys from t0 to t1 (offsets from hit) blending A->B with an ease."""
    ts = list(range(t0, t1 + 1, step))
    if ts[-1] != t1:
        ts.append(t1)
    out = []
    for t in ts:
        if (t == t0 and not ends[0]) or (t == t1 and not ends[1]):
            continue
        out.append(kk(t, blend(A, B, fn((t - t0) / (t1 - t0)))))
    return out

MOVES = ROOT / "Data/moves/bestie"
# maul grip: both bony arms closed round the victim (maul and throw_hit)
MAUL_GRIP = {"bx_arm_upper_l": [45, 0, 30], "bx_arm_lower_l": [-80, 0, 0], "bx_arm_upper_r": [45, 0, -30], "bx_arm_lower_r": [-80, 0, 0]}
def resolve(at, hit, aend, end):
    if at == "start": return 1
    if at == "end": return end
    if at == "hit": return hit
    if at == "active_end": return aend
    if at.startswith("hit"): return hit + int(at[3:])
    if at.startswith("active_end"): return aend + int(at[10:])
    return int(at)
def attack2(name, about, move, keys, target, **extra):
    """keys: list of K dicts (at strings); target: state dict for the design silhouette."""
    m = json.loads((MOVES / f"{move}.json").read_text())["frames"]
    hit, aend = m["startup"], m["startup"] + m["active"] - 1
    end = m["startup"] + m["active"] + m["recovery"] - 1
    seen = {}
    for k in keys:
        f = resolve(k["at"], hit, aend, end)
        assert 1 <= f <= end, (name, k["at"], f)
        seen[f] = k  # later key wins
    keys = [seen[f] for f in sorted(seen)]
    t = kk("hit", target)
    write(name, about, {"move": f"bestie.{move}"}, keys, target=t, **extra)

def chk_hit_matches(keys):
    pass

def arm_l(ux, uz, lx, cx=None):
    d = {"bx_arm_upper_l": [ux, 0, uz], "bx_arm_lower_l": [lx, 0, 0]}
    if cx is not None:
        d["bx_claw_l"] = [cx, 0, 0]
    return d

def arm_r(ux, uz, lx, cx=None):
    d = {"bx_arm_upper_r": [ux, 0, -uz], "bx_arm_lower_r": [lx, 0, 0]}
    if cx is not None:
        d["bx_claw_r"] = [cx, 0, 0]
    return d

def tailm(x, z, rigid=0.5, base=True):
    """tail: x raise, z swing right (deg total); rigid 1 = base-heavy rod, 0 = even curl."""
    prof = [W[i] * rigid + (1 / 11) * (1 - rigid) for i in range(11)]
    s = sum(prof); prof = [p / s for p in prof]
    return tail(x, z, base=base, prof=prof)

def chain(points, step_keys):
    """points: [(t, state)]; emits a key at each point plus eased keys in between at the given offsets (list of ts)."""
    out = []
    for (t0, A), (t1, B) in zip(points, points[1:]):
        for t in [t for t in step_keys if t0 < t < t1]:
            out.append(kk(t, blend(A, B, smooth((t - t0) / (t1 - t0)))))
        out.append(kk(t1, B))
    return out

COS = lambda u: 0.5 - 0.5 * math.cos(math.pi * u)
EIN = lambda u: u * u
EOUT = lambda u: 1 - (1 - u) * (1 - u)
def frames(t0, t1, A, B, fn=COS, step=1):
    """keys at every step from t0 (excluded) to t1 (included)."""
    return [kk(t, blend(A, B, fn((t - t0) / (t1 - t0)))) for t in list(range(t0 + step, t1, step)) + [t1]]


def gen_attacks_m5a():
    """First M5a attack set (some are rewritten by gen_rework)."""
    DOWN_TAIL = {"bx_tail_01": [22, 0, 0], "bx_tail_02": [6, 0, 6], "bx_tail_03": [0, 0, 10], "bx_tail_04": [-4, 0, 10], "bx_tail_05": [-6, 0, 10], "bx_tail_06": [-6, 0, 8], "bx_tail_07": [-4, 0, 6], "bx_tail_08": [-2, 0, 4], "bx_tail_09": [0, 0, 0], "bx_tail_10": [0, 0, 0], "bx_tail_club": [0, 0, 0]}
    # ---- prowl (crouch) ---------------------------------------------------------
    attack("pr_lp", "Low claw jab from the prowl: head ducks to the floor, the left bony arm stabs short and straight down at the shins while the right arm cocks high behind the back.",
     "pr_lp", "prowl",
     wind=dict(pose="prowl", pel=[0, 30, -270], bones=B(arms(lu=[45, 0, -5], ll=[-15, 0, 0], ru=[10, 0, 10], rl=[-40, 0, 0]), {"neck_01": [2, 0, 0], "head": [8, 0, 0]})),
     hit=dict(pose="prowl", pel=[0, -70, -300], bones=B(arms(lu=[88, 0, 8], ll=[-20, 0, 0], lc=[-10, 0, 0], ru=[-50, 0, 20], rl=[-60, 0, 0], rc=[-20, 0, 0]), {"spine_03": [10, 0, 0], "neck_01": [16, 0, 0], "neck_02": [8, 0, 0], "head": [16, 0, 0]}, tail(14, 0))),
     act_end=dict(pose="prowl", pel=[0, -74, -302], bones=B(arms(lu=[89, 0, 8], ll=[-18, 0, 0], lc=[-10, 0, 0], ru=[-52, 0, 20], rl=[-62, 0, 0], rc=[-20, 0, 0]), {"spine_03": [10, 0, 0], "neck_01": [16, 0, 0], "neck_02": [8, 0, 0], "head": [16, 0, 0]}, tail(15, 0))),
     recov=dict(pose="prowl", pel=[0, -20, -280], bones=B(arms(lu=[70, 0, 4], ll=[-25, 0, 0], ru=[0, 0, 10], rl=[-40, 0, 0]), tail(6, 0))),
     wind_at="hit-6", recov_at="active_end+8")

    attack("pr_rk", "Tail sweep from the prowl: the body drops flat and the spiked tail swings round the right side and scythes forward along the floor (hits a downed foe too).",
     "pr_rk", "prowl",
     wind=dict(pose="prowl", pel=[-30, 30, -300], bones=B({"pelvis": [-2, 0, -6], "spine_03": [4, 0, -4], "neck_01": [-6, 0, -8]}, tail(-8, -30, prof=EVEN))),
     hit=dict(pose="prowl", pel=[60, 0, -340], bones=B({"pelvis": [-4, 0, 6], "spine_02": [0, 0, 3], "spine_03": [2, 0, 2], "neck_01": [-10, 0, -20], "head": [6, 0, -12]}, arms(lu=[70, 0, -30], ru=[70, 0, 30]), tail(-34, 170, prof=EVEN))),
     act_end=dict(pose="prowl", pel=[60, 0, -340], bones=B({"pelvis": [-4, 0, 6], "spine_02": [0, 0, 3], "spine_03": [2, 0, 2], "neck_01": [-10, 0, -21], "head": [6, 0, -12]}, arms(lu=[70, 0, -30], ru=[70, 0, 30]), tail(-34, 182, prof=EVEN))),
     recov=dict(pose="prowl", pel=[20, 20, -300], bones=B({"pelvis": [-2, 0, 4], "spine_03": [2, 0, 2]}, tail(-10, 90, prof=EVEN))),
     extra_keys=[("hit-8", dict(pose="prowl", pel=[10, 20, -320], bones=B({"pelvis": [-3, 0, 0], "spine_03": [3, 0, 0], "neck_01": [-8, 0, -14]}, tail(-26, 20, prof=EVEN))))],
     wind_at="hit-12", recov_at="active_end+13")

    # ---- pounce (air: whole clip raised) ------------------------------------------
    AIR = dict(root=[0, 0, 350], feet=AIR_FEET, lock={"front_l": 0.3, "front_r": 0.3})
    AIRK = dict(pose="stand", pelvis_mm=[0, 0, 0], root_mm=[0, 0, 350], bones={"pelvis": [-4, 0, 0], "neck_01": [-16, 0, 0]}, feet=AIR_FEET, foot_lock={"front_l": 0.3, "front_r": 0.3})
    def air(**kw):
        d = dict(AIR); d.update(kw); return d
    attack("po_lp", "Pounce high swipe: in the air the body rears nose-up, the left bony arm slashes flat and wide at head height, the right arm tucked, tail trailing straight back.",
     "po_lp", "stand", base_pose_key=AIRK,
     wind=air(pel=[0, 20, 0], bones=B({"pelvis": [-12, 0, 0], "neck_01": [-24, 0, 0]}, arms(lu=[10, 0, -40], ll=[-30, 0, 0], ru=[40, 0, 0], rl=[-40, 0, 0]))),
     hit=air(pel=[0, -40, 10], bones=B({"pelvis": [-18, 0, 0], "spine_03": [-8, 0, 10], "neck_01": [-30, 0, 0], "head": [-6, 0, 6]}, arms(lu=[80, 0, -50], ll=[-10, 0, -20], lc=[-10, 0, 0], ru=[50, 0, 10], rl=[-70, 0, 0]), tail(-16, 0))),
     act_end=air(pel=[0, -44, 10], bones=B({"pelvis": [-18, 0, 0], "spine_03": [-8, 0, 13], "neck_01": [-30, 0, 0], "head": [-6, 0, 8]}, arms(lu=[84, 0, -30], ll=[-10, 0, -26], lc=[-10, 0, 0], ru=[50, 0, 10], rl=[-70, 0, 0]), tail(-16, 0))),
     recov=air(pel=[0, -10, 0], bones=B({"pelvis": [-8, 0, 0], "neck_01": [-18, 0, 0]}, arms(lu=[50, 0, -10], ll=[-20, 0, 0], ru=[40, 0, 0], rl=[-40, 0, 0]))),
     wind_at="hit-6", recov_at="active_end+5")

    attack("po_rp", "Pounce bite: in the air the neck shoots forward and down, jaw wide, both bony arms flung out sideways like wings, hind legs trailing.",
     "po_rp", "stand", base_pose_key=AIRK,
     wind=air(pel=[0, 30, 10], bones=B({"pelvis": [-8, 0, 0], "neck_01": [-26, 0, 0], "head": [-6, 0, 0], "bx_jaw": [30, 0, 0]}, arms(lu=[25, 0, -50], ru=[25, 0, 50]))),
     hit=air(pel=[0, -90, -20], bones=B({"pelvis": [8, 0, 0], "spine_03": [8, 0, 0], "neck_01": [16, 0, 0], "neck_02": [8, 0, 0], "head": [6, 0, 0], "bx_jaw": [6, 0, 0]}, arms(lu=[30, 0, -100], ll=[0, 0, 0], ru=[30, 0, 100], rl=[0, 0, 0]), tail(20, 0)), feet={"front_l": [310, -500, 380], "front_r": [-310, -500, 380], "back_l": [280, 620, 400], "back_r": [-280, 620, 400]}),
     act_end=air(pel=[0, -94, -22], bones=B({"pelvis": [8, 0, 0], "spine_03": [8, 0, 0], "neck_01": [17, 0, 0], "neck_02": [8, 0, 0], "head": [6, 0, 0], "bx_jaw": [2, 0, 0]}, arms(lu=[30, 0, -100], ll=[0, 0, 0], ru=[30, 0, 100], rl=[0, 0, 0]), tail(20, 0)), feet={"front_l": [310, -500, 380], "front_r": [-310, -500, 380], "back_l": [280, 620, 400], "back_r": [-280, 620, 400]}),
     recov=air(pel=[0, -20, 0], bones=B({"pelvis": [0, 0, 0], "neck_01": [-10, 0, 0]}, arms(lu=[30, 0, -40], ru=[30, 0, 40]))),
     wind_at="hit-8", recov_at="active_end+6")

    attack("po_lk", "Pounce tail slam: in the air the body tips nose-down and the tail club flips up over the back and smashes down in front of the head; arms pulled back.",
     "po_lk", "stand", base_pose_key=AIRK,
     wind=air(pel=[0, 20, 0], bones=B({"pelvis": [-8, 0, 0], "neck_01": [-20, 0, 0]}, tail(5, 0))),
     hit=air(pel=[0, -30, -10], bones=B({"pelvis": [10, 0, 0], "spine_02": [6, 0, 0], "spine_03": [8, 0, 0], "neck_01": [10, 0, 0], "head": [20, 0, 0], "bx_jaw": [16, 0, 0]}, arms(lu=[-60, 0, -10], ll=[-40, 0, 0], ru=[-60, 0, 10], rl=[-40, 0, 0]), tail(172, 0, prof=TIP))),
     act_end=air(pel=[0, -32, -12], bones=B({"pelvis": [11, 0, 0], "spine_02": [6, 0, 0], "spine_03": [8, 0, 0], "neck_01": [11, 0, 0], "head": [20, 0, 0], "bx_jaw": [16, 0, 0]}, arms(lu=[-60, 0, -10], ll=[-40, 0, 0], ru=[-60, 0, 10], rl=[-40, 0, 0]), tail(200, 0, prof=TIP))),
     recov=air(pel=[0, -10, 0], bones=B({"pelvis": [2, 0, 0], "neck_01": [-10, 0, 0]}, tail(90, 0, prof=TIP))),
     extra_keys=[("hit-7", air(pel=[0, 10, 0], bones=B({"pelvis": [0, 0, 0], "neck_01": [-14, 0, 0]}, arms(lu=[-20, 0, -10], ru=[-20, 0, 10]), tail(30, 0, prof=TIP)))),
                 ("hit-3", air(pel=[0, -10, -4], bones=B({"pelvis": [6, 0, 0], "neck_01": [0, 0, 0], "head": [12, 0, 0]}, arms(lu=[-45, 0, -10], ru=[-45, 0, 10]), tail(120, 0, prof=TIP))))],
     wind_at="hit-10", recov_at="active_end+8")

    # ---- sidestep: tail spin ----------------------------------------------------
    attack("ss_rk", "Spinning tail lash out of a sidestep (tracks both ways): the body coils right, then the head swings left and the tail sweeps flat round the left side at hip height.",
     "ss_rk", "stand",
     wind=dict(pel=[20, 0, -90], bones=B({"pelvis": [0, 0, 4], "spine_02": [0, 0, 3], "spine_03": [0, 0, 2], "neck_01": [-14, 0, -18]}, tail(-4, 20, prof=EVEN))),
     hit=dict(pel=[-60, -40, -110], bones=B({"pelvis": [0, 0, -5], "spine_02": [0, 0, -4], "spine_03": [0, 0, -3], "neck_01": [-14, 0, 26], "head": [8, 0, 16]}, arms(lu=[20, 0, 30], ru=[60, 0, 60], rl=[-50, 0, 0]), tail(-20, -95, prof=EVEN))),
     act_end=dict(pel=[-62, -42, -110], bones=B({"pelvis": [0, 0, -5], "spine_02": [0, 0, -4], "spine_03": [0, 0, -3], "neck_01": [-14, 0, 27], "head": [8, 0, 16]}, arms(lu=[20, 0, 30], ru=[60, 0, 60], rl=[-50, 0, 0]), tail(-20, -106, prof=EVEN))),
     recov=dict(pel=[-20, 0, -90], bones=B({"pelvis": [0, 0, -3]}, tail(-6, -50, prof=EVEN))),
     extra_keys=[("hit-7", dict(pel=[-10, -10, -100], bones=B({"neck_01": [-14, 0, 6]}, tail(-14, -15, prof=EVEN))))],
     wind_at="hit-11", recov_at="active_end+12")

    # ---- dash -------------------------------------------------------------------
    attack("ds_rp", "Charging horn ram out of a dash: head lowered, horns driven forward at chest height, both arms swept far back, the body stretched long, tail straight out.",
     "ds_rp", "stand",
     wind=dict(pel=[0, 60, -90], bones=B({"pelvis": [-6, 0, 0], "neck_01": [-26, 0, 0], "head": [-6, 0, 0]}, arms(lu=[0, 0, 0], ru=[0, 0, 0]))),
     hit=dict(pel=[0, -300, -170], bones=B({"pelvis": [6, 0, 0], "spine_02": [4, 0, 0], "spine_03": [6, 0, 0], "neck_01": [18, 0, 0], "neck_02": [14, 0, 0], "head": [30, 0, 0]}, arms(lu=[-70, 0, -15], ll=[-20, 0, 0], ru=[-70, 0, 15], rl=[-20, 0, 0]), tail(-4, 0))),
     act_end=dict(pel=[0, -306, -172], bones=B({"pelvis": [6, 0, 0], "spine_02": [4, 0, 0], "spine_03": [6, 0, 0], "neck_01": [18, 0, 0], "neck_02": [14, 0, 0], "head": [30, 0, 0]}, arms(lu=[-72, 0, -15], ll=[-20, 0, 0], ru=[-72, 0, 15], rl=[-20, 0, 0]), tail(-4, 0))),
     recov=dict(pel=[0, -150, -110], bones=B({"pelvis": [2, 0, 0], "neck_01": [-4, 0, 0], "head": [14, 0, 0]}, arms(lu=[-20, 0, 0], ru=[-20, 0, 0]))),
     extra_keys=[("hit-4", dict(pel=[0, -180, -140], bones=B({"neck_01": [6, 0, 0], "head": [20, 0, 0]}, arms(lu=[-40, 0, -10], ru=[-40, 0, 10]))))],
     wind_at="hit-10", recov_at="active_end+10")

    attack("ds_lk", "Low lunge rake out of a dash: belly almost on the floor, the left bony arm shoots straight forward along the ground, the right arm and the tail rear high as counterweights.",
     "ds_lk", "stand",
     wind=dict(pel=[0, 40, -200], bones=B({"pelvis": [2, 0, 0], "spine_03": [6, 0, 0], "neck_01": [-6, 0, 0]}, arms(lu=[50, 0, 0], ll=[-30, 0, 0]), tail(20, 0))),
     hit=dict(pel=[30, -230, -370], bones=B({"pelvis": [4, 0, 0], "spine_03": [6, 0, -6], "neck_01": [-4, 0, 14], "head": [8, 0, 10]}, arms(lu=[89, 0, -10], ll=[40, 0, 0], lc=[20, 0, 0], ru=[-60, 0, 30], rl=[-30, 0, 0]), tail(90, 0))),
     act_end=dict(pel=[30, -234, -372], bones=B({"pelvis": [4, 0, 0], "spine_03": [6, 0, -7], "neck_01": [-4, 0, 15], "head": [8, 0, 10]}, arms(lu=[89, 0, -14], ll=[42, 0, 0], lc=[20, 0, 0], ru=[-62, 0, 30], rl=[-30, 0, 0]), tail(92, 0))),
     recov=dict(pel=[10, -100, -260], bones=B(arms(lu=[70, 0, 0], ll=[-10, 0, 0], ru=[0, 0, 10]), tail(40, 0))),
     extra_keys=[("hit-4", dict(pel=[20, -120, -310], bones=B(arms(lu=[80, 0, -5], ll=[20, 0, 0], ru=[-30, 0, 20]), tail(60, 0))))],
     wind_at="hit-10", recov_at="active_end+12")

    # ---- wakeup (start from the down pose, end standing) ----------------------------
    DK = dict(pose="down")
    SK = dict(pose="stand")
    RISE_FEET = {"front_l": [330, -720, 300], "front_r": [-330, -720, 300], "back_l": [320, 400, 260], "back_r": [-320, 400, 260]}
    LOCK3 = {"front_l": 0.3, "front_r": 0.3}
    attack("wu_lk", "Wake-up tail sweep: still lying low, it whips the tail round its left side along the floor at the opponent's ankles, then gathers up into the stance.",
     "wu_lk", "down", base_pose_key=DK, end_key=SK,
     wind=dict(pose="down", pel=[0, 60, -540], bones=B({"spine_03": [0, 0, 2], "neck_01": [-14, 0, -8]}, tail(10, 30, prof=EVEN))),
     hit=dict(pose="down", pel=[-10, 40, -510], bones=B({"pelvis": [-6, 0, 0], "spine_02": [2, 0, -3], "spine_03": [0, 0, -3], "neck_01": [-20, 0, 18], "head": [10, 0, 10]}, tail(-10, -140, prof=EVEN))),
     act_end=dict(pose="down", pel=[-10, 40, -510], bones=B({"pelvis": [-6, 0, 0], "spine_02": [2, 0, -3], "spine_03": [0, 0, -3], "neck_01": [-20, 0, 19], "head": [10, 0, 10]}, tail(-10, -160, prof=EVEN))),
     recov=dict(pose="stand", pel=[0, 40, -380], bones=B({"pelvis": [-8, 0, 0], "neck_01": [-24, 0, 0]}, arms(lu=[58, 0, -20], ll=[-48, 0, 0], ru=[58, 0, 20], rl=[-48, 0, 0]), tail(0, -50, prof=EVEN)), feet=RISE_FEET, lock=LOCK3),
     late_keys=[("active_end+16", dict(pose="stand", pel=[0, 10, -120], bones=B({"neck_01": [-18, 0, 0]}, tail(0, -10, prof=EVEN))))],
     extra_keys=[("hit-5", dict(pose="down", pel=[-5, 50, -520], bones=B({"neck_01": [-16, 0, 4]}, tail(4, -60, prof=EVEN))))],
     wind_at="hit-9", recov_at="active_end+9")

    attack("wu_rk", "Wake-up headbutt: it surges up off the floor head first, forelegs lifting, the horned skull driving up and forward into the opponent's midsection.",
     "wu_rk", "down", base_pose_key=DK, end_key=SK,
     wind=dict(pose="down", pel=[0, 70, -520], bones=B({"neck_01": [6, 0, 0], "neck_02": [8, 0, 0], "head": [20, 0, 0]})),
     hit=dict(pose="stand", pel=[0, -120, -240], bones=B({"pelvis": [-14, 0, 0], "spine_02": [-6, 0, 0], "spine_03": [-6, 0, 0], "neck_01": [-6, 0, 0], "neck_02": [4, 0, 0], "head": [26, 0, 0]}, arms(lu=[-30, 0, -30], ru=[-30, 0, 30], ll=[-40, 0, 0], rl=[-40, 0, 0]), tail(-10, 0)), feet={"front_l": [330, -720, 420], "front_r": [-330, -720, 420], "back_l": [280, 500, 80], "back_r": [-280, 500, 80]}, lock=LOCK3),
     act_end=dict(pose="stand", pel=[0, -124, -236], bones=B({"pelvis": [-14, 0, 0], "spine_02": [-6, 0, 0], "spine_03": [-6, 0, 0], "neck_01": [-6, 0, 0], "neck_02": [4, 0, 0], "head": [27, 0, 0]}, arms(lu=[-30, 0, -30], ru=[-30, 0, 30], ll=[-40, 0, 0], rl=[-40, 0, 0]), tail(-10, 0)), feet={"front_l": [330, -720, 420], "front_r": [-330, -720, 420], "back_l": [280, 500, 80], "back_r": [-280, 500, 80]}, lock=LOCK3),
     recov=dict(pose="stand", pel=[0, -20, -140], bones=B({"pelvis": [-6, 0, 0], "neck_01": [-16, 0, 0]}), feet={"front_l": [310, -420, 260], "front_r": [-310, -420, 260]}, lock=LOCK3),
     extra_keys=[("hit-8", dict(pose="stand", pel=[0, 40, -400], bones=B({"pelvis": [-8, 0, 0], "neck_01": [6, 0, 0], "head": [24, 0, 0]}, arms(lu=[58, 0, -20], ll=[-48, 0, 0], ru=[58, 0, 20], rl=[-48, 0, 0]), DOWN_TAIL), feet=RISE_FEET, lock=LOCK3))],
     late_keys=[("active_end+18", dict(pose="stand", pel=[0, 0, -80]))],
     wind_at="hit-13", recov_at="active_end+10")

    attack("wu_rp", "Wake-up claw uppercut: propped on the left arm, it rises and the right bony arm rips upward from the floor through the opponent's body.",
     "wu_rp", "down", base_pose_key=DK, end_key=SK,
     wind=dict(pose="down", pel=[20, 60, -520], bones=B({"spine_03": [0, 0, 6]}, arms(ru=[80, 0, 20], rl=[-20, 0, 0], rc=[0, 0, 0]))),
     hit=dict(pose="stand", pel=[40, -60, -320], bones=B({"pelvis": [-8, 0, 0], "spine_03": [-6, 0, 10], "neck_01": [-16, 0, -10], "head": [6, 0, -6]}, arms(lu=[89, 0, -10], ll=[-80, 0, 0], ru=[30, 0, 40], rl=[-30, 0, 0], rc=[-20, 0, 0]), tail(6, 30)), feet=RISE_FEET, lock=LOCK3),
     act_end=dict(pose="stand", pel=[40, -60, -316], bones=B({"pelvis": [-8, 0, 0], "spine_03": [-6, 0, 11], "neck_01": [-16, 0, -11], "head": [6, 0, -6]}, arms(lu=[89, 0, -10], ll=[-80, 0, 0], ru=[24, 0, 42], rl=[-30, 0, 0], rc=[-20, 0, 0]), tail(6, 30)), feet=RISE_FEET, lock=LOCK3),
     recov=dict(pose="stand", pel=[10, -20, -160], bones=B({"pelvis": [-4, 0, 0], "neck_01": [-16, 0, 0]}, arms(ru=[30, 0, 10], rl=[-30, 0, 0])), feet={"front_l": [310, -420, 240], "front_r": [-310, -420, 240], "back_l": [290, 480, 140], "back_r": [-290, 480, 140]}, lock=LOCK3),
     extra_keys=[("hit-6", dict(pose="down", pel=[30, 30, -460], bones=B({"spine_03": [-2, 0, 8]}, arms(lu=[80, 0, -20], ll=[-70, 0, 0], ru=[85, 0, 30], rl=[-10, 0, 0], rc=[0, 0, 0])), feet={"front_l": [340, -900, 220], "front_r": [-340, -900, 220], "back_l": [360, 320, 200], "back_r": [-360, 320, 200]}, lock=LOCK3))],
     late_keys=[("active_end+18", dict(pose="stand", pel=[0, 0, -80]))],
     wind_at="hit-9", recov_at="active_end+10")

    # ---- chain --------------------------------------------------------------------
    REAR_FEET = {"front_l": [310, -400, 480], "front_r": [-310, -400, 480], "back_l": [280, 500, 80], "back_r": [-280, 500, 80]}
    attack("ch_lk", "Chain follow-up: the beast rears on its hind legs, forepaws lifted, and the tail club arcs high over the back to crack down at head height.",
     "ch_lk", "stand",
     wind=dict(pel=[0, 60, -80], bones=B({"pelvis": [-8, 0, 0], "neck_01": [-24, 0, 0]}, tail(-6, 0))),
     hit=dict(pel=[0, 60, -60], bones=B({"pelvis": [-24, 0, 0], "spine_02": [-8, 0, 0], "spine_03": [-8, 0, 0], "neck_01": [-10, 0, 0], "neck_02": [10, 0, 0], "head": [20, 0, 0], "bx_jaw": [24, 0, 0]}, arms(lu=[53, 0, -45], ll=[-40, 0, 0], ru=[53, 0, 45], rl=[-40, 0, 0]), tail(200, 0, prof=TIP)), feet=REAR_FEET, lock={"front_l": 0.2, "front_r": 0.2}),
     act_end=dict(pel=[0, 60, -60], bones=B({"pelvis": [-24, 0, 0], "spine_02": [-8, 0, 0], "spine_03": [-8, 0, 0], "neck_01": [-10, 0, 0], "neck_02": [10, 0, 0], "head": [20, 0, 0], "bx_jaw": [24, 0, 0]}, arms(lu=[54, 0, -46], ll=[-40, 0, 0], ru=[54, 0, 46], rl=[-40, 0, 0]), tail(206, 0, prof=TIP)), feet=REAR_FEET, lock={"front_l": 0.2, "front_r": 0.2}),
     recov=dict(pel=[0, 20, -70], bones=B({"pelvis": [-8, 0, 0]}, tail(70, 0, prof=TIP)), feet={"front_l": [310, -400, 240], "front_r": [-310, -400, 240]}, lock={"front_l": 0.3, "front_r": 0.3}),
     extra_keys=[("hit-8", dict(pel=[0, 60, -70], bones=B({"pelvis": [-16, 0, 0], "neck_01": [-16, 0, 0]}, arms(lu=[40, 0, -30], ru=[40, 0, 30]), tail(30, 0, prof=TIP)), feet={"front_l": [310, -400, 320], "front_r": [-310, -400, 320]}, lock={"front_l": 0.2, "front_r": 0.2})),
                 ("hit-4", dict(pel=[0, 60, -64], bones=B({"pelvis": [-21, 0, 0], "spine_02": [-6, 0, 0], "spine_03": [-6, 0, 0], "neck_01": [-14, 0, 0]}, arms(lu=[50, 0, -40], ru=[50, 0, 40]), tail(110, 0, prof=TIP)), feet=REAR_FEET, lock={"front_l": 0.2, "front_r": 0.2}))],
     late_keys=[("active_end+18", dict(pel=[0, 0, -60]))],
     wind_at="hit-11", recov_at="active_end+10")

    attack("ch_rk", "Chain finisher: a twisting lunge bite, head turned sideways to clamp at the body, both bony arms reaching wide to the sides as if to hug.",
     "ch_rk", "stand",
     wind=dict(pel=[0, 60, -60], bones=B({"pelvis": [-6, 0, 0], "neck_01": [-24, 0, -10], "head": [-6, 0, -10], "bx_jaw": [30, 0, 0]})),
     hit=dict(pel=[0, -260, -150], bones=B({"pelvis": [6, 0, 0], "spine_02": [4, 0, 0], "spine_03": [10, 0, 0], "neck_01": [-4, 0, 24], "neck_02": [-6, 10, 20], "head": [-10, 30, 14], "bx_jaw": [6, 0, 0]}, arms(lu=[90, 0, -90], ll=[-30, 0, 30], ru=[90, 0, 90], rl=[-30, 0, -30]), tail(10, 0))),
     act_end=dict(pel=[0, -265, -150], bones=B({"pelvis": [6, 0, 0], "spine_02": [4, 0, 0], "spine_03": [10, 0, 0], "neck_01": [-4, 0, 25], "neck_02": [-6, 10, 21], "head": [-10, 30, 14], "bx_jaw": [2, 0, 0]}, arms(lu=[90, 0, -80], ll=[-30, 0, 30], ru=[90, 0, 80], rl=[-30, 0, -30]), tail(10, 0))),
     recov=dict(pel=[0, -100, -100], bones=B({"neck_01": [-10, 0, 8]}, arms(lu=[50, 0, -30], ru=[50, 0, 30]))),
     wind_at="hit-10", recov_at="active_end+12")

    # ---- power ---------------------------------------------------------------------
    attack("pw_rp", "Power smash (hold PR, cinematic): it rears up on its hind legs with the right bony arm raised high overhead, then crashes forward, slamming the claw down through the opponent's chest; left arm thrown back.",
     "pw_rp", "stand",
     wind=dict(pel=[0, 60, -60], bones=B({"pelvis": [-22, 0, 0], "spine_02": [-8, 0, 0], "spine_03": [-8, 0, 0], "neck_01": [-20, 0, 0], "head": [-10, 0, 0], "bx_jaw": [34, 0, 0]}, arms(lu=[-20, 0, -40], ru=[-25, 0, 10], rl=[-70, 0, 0], rc=[-30, 0, 0]), tail(-20, 0)), feet=REAR_FEET, lock={"front_l": 0.2, "front_r": 0.2}),
     hit=dict(pel=[0, -200, -190], bones=B({"pelvis": [5, 0, 0], "spine_02": [4, 0, 0], "spine_03": [7, 0, 6], "neck_01": [-10, 0, -10], "head": [4, 0, -8], "bx_jaw": [30, 0, 0]}, arms(lu=[-70, 0, -50], ll=[-30, 0, 0], ru=[70, 0, -10], rl=[-16, 0, 0], rc=[-10, 0, 0]), tail(12, 0))),
     act_end=dict(pel=[0, -215, -205], bones=B({"pelvis": [8, 0, 0], "spine_02": [6, 0, 0], "spine_03": [10, 0, 6], "neck_01": [-10, 0, -10], "head": [4, 0, -8], "bx_jaw": [30, 0, 0]}, arms(lu=[-70, 0, -50], ll=[-30, 0, 0], ru=[90, 0, -10], rl=[-4, 0, 0], rc=[-10, 0, 0]), tail(13, 0))),
     recov=dict(pel=[0, -120, -150], bones=B({"pelvis": [6, 0, 0], "neck_01": [-14, 0, 0]}, arms(lu=[-20, 0, -20], ru=[60, 0, 0], rl=[-20, 0, 0]), tail(6, 0))),
     extra_keys=[("hit-17", dict(pel=[0, 40, -70], bones=B({"pelvis": [-20, 0, 0], "spine_02": [-8, 0, 0], "spine_03": [-8, 0, 0], "neck_01": [-20, 0, 0], "bx_jaw": [30, 0, 0]}, arms(lu=[0, 0, -30], ru=[-28, 0, 10], rl=[-70, 0, 0], rc=[-30, 0, 0]), tail(-22, 0)), feet={"front_l": [310, -400, 320], "front_r": [-310, -400, 320]}, lock={"front_l": 0.2, "front_r": 0.2})),
                 ("hit-9", dict(pel=[0, 20, -75], bones=B({"pelvis": [-17, 0, 0], "spine_02": [-6, 0, 0], "spine_03": [-6, 0, 0], "neck_01": [-20, 0, 0], "bx_jaw": [36, 0, 0]}, arms(lu=[-30, 0, -40], ru=[-15, 0, 5], rl=[-66, 0, 0], rc=[-20, 0, 0]), tail(-12, 0)), feet={"front_l": [310, -400, 440], "front_r": [-310, -400, 440]}, lock={"front_l": 0.2, "front_r": 0.2})),
                 ("hit-6", dict(pel=[0, -30, -95], bones=B({"pelvis": [-11, 0, 0], "spine_02": [-4, 0, 0], "spine_03": [-3, 0, 0], "neck_01": [-18, 0, 0], "bx_jaw": [36, 0, 0]}, arms(lu=[-45, 0, -42], ru=[15, 0, 0], rl=[-55, 0, 0], rc=[-15, 0, 0]), tail(-4, 0)), feet={"front_l": [310, -400, 380], "front_r": [-310, -400, 380]}, lock={"front_l": 0.3, "front_r": 0.3})),
                 ("hit-3", dict(pel=[0, -110, -150], bones=B({"pelvis": [-5, 0, 0], "spine_02": [0, 0, 0], "spine_03": [2, 0, 3], "neck_01": [-14, 0, -6], "bx_jaw": [34, 0, 0]}, arms(lu=[-60, 0, -45], ru=[45, 0, -5], rl=[-36, 0, 0], rc=[-12, 0, 0]), tail(4, 0)), feet={"front_l": [310, -400, 220], "front_r": [-310, -400, 220]}, lock={"front_l": 0.4, "front_r": 0.4}))],
     wind_at="hit-12", recov_at="active_end+14")
    print("attacks ok")


def gen_rework():
    """Judge round 1 rework: tail moves, arm paths clear of the head, distinct pounces and wake-ups."""
    # ---- tail moves -------------------------------------------------------------
    P = dict(pose="prowl")
    # pr_lk: low sideways tail sweep from the prowl (+ left claw rakes low): wind up-right over the back, sweep down-left to the floor.
    W1 = dict(pose="prowl", pel=[-30, 40, -265], bones=B({"pelvis": [-3, 0, 2], "neck_01": [-6, 0, -6], "head": [8, 0, -4]}, arm_l(40, 10, -40), tailm(10, -12, .6)))
    F1 = dict(pose="prowl", pel=[30, -40, -350], bones=B({"pelvis": [4, 0, -2], "spine_03": [8, 0, -2], "neck_01": [8, 0, 12], "head": [14, 0, 8]}, arm_l(60, 30, -60), arm_r(20, -40, -60), tailm(-70, -128, 1.0)))
    HIT1 = blend(W1, F1, 0.85)
    R1 = dict(pose="prowl", pel=[10, 10, -280], bones=B({"neck_01": [-4, 0, 4]}, tailm(-30, -90, .6)))
    keys = [kk("start", P), kk(-8, W1), kk(-5, blend(W1, F1, 0.25)), kk(0, HIT1), kk(5, F1), kk(10, blend(F1, R1, 0.4)), kk(16, R1), K("end", pose="prowl")]
    attack2("pr_lk", "Low tail sweep from the prowl: the tail rises up over the right hip, then scythes down and round the left side flat along the floor while the left claw rakes low in front.", "pr_lk", keys, HIT1)

    # pr_rk: forward lash: the tail coils right, then whips round the left flank and the club lands forward by the front paws.
    W2 = dict(pose="prowl", pel=[-30, 50, -270], bones=B({"pelvis": [-3, 0, 3], "spine_03": [4, 0, 2], "neck_01": [-6, 0, 8], "head": [8, 0, 4]}, tailm(5, 30, .4)))
    F2 = dict(pose="prowl", pel=[40, -10, -230], bones=B({"pelvis": [2, 0, -3], "spine_03": [6, 0, -3], "neck_01": [-2, 0, -14], "head": [10, 0, -8]}, arm_l(-30, 40, -20), arm_r(-30, 40, -20), tailm(-80, -190, .8)))
    HIT2 = blend(W2, F2, smooth(12 / 16))
    R2 = dict(pose="prowl", pel=[10, 10, -280], bones=B({"neck_01": [-4, 0, -4]}, tailm(-20, -90, .4)))
    keys = [kk("start", P), kk(-12, W2)] + chain([(-12, W2), (4, F2)], [-9, -6, -3, 0]) + [ kk(10, F2 | {"pel": [40, -10, -232]}), kk(16, blend(F2, R2, 0.5)), kk(22, R2), kk("end", P)]
    attack2("pr_rk", "Forward tail lash from the prowl: the tail coils over the right hip, then whips round the left flank and the club scythes forward along the floor past the front paws.", "pr_rk", keys, HIT2)

    # ss_rk: visible sidestep to its right, then the tail lashes flat round the left side at hip height, right arm thrown up.
    def ft(fl, fr, bl, br):
        return {"front_l": fl, "front_r": fr, "back_l": bl, "back_r": br}
    S = -320
    FB = ft([310, -400, 140], [-310, -400, 140], [280, 500, 80], [-280, 500, 80])
    R_UP = ft([310, -400, 140], [-310 + S // 2, -400, 360], [280, 500, 80], [-280 + S // 2, 500, 300])
    R_DN = ft([310, -400, 140], [-310 + S, -400, 140], [280, 500, 80], [-280 + S, 500, 80])
    L_UP = ft([310 + S // 2, -400, 300], [-310 + S, -400, 140], [280 + S // 2, 500, 250], [-280 + S, 500, 80])
    L_DN = ft([310 + S, -400, 140], [-310 + S, -400, 140], [280 + S, 500, 80], [-280 + S, 500, 80])
    L_BK = ft([310 + S // 2, -400, 300], [-310 + S, -400, 140], [280 + S // 2, 500, 250], [-280 + S, 500, 80])
    L_HOME = ft([310, -400, 140], [-310 + S, -400, 140], [280, 500, 80], [-280 + S, 500, 80])
    R_BK = ft([310, -400, 140], [-310 + S // 2, -400, 360], [280, 500, 80], [-280 + S // 2, 500, 300])
    TW = tailm(4, 15, .8)
    TF = tailm(-6, -185, .5)
    def tz(u):  # tail sweep state at fraction u
        return {n: [round(TW[n][i] + (TF[n][i] - TW[n][i]) * u, 1) for i in range(3)] for n in TW}
    def st(pel, fts, tailb, extra=None, arm=None):
        b = B({"neck_01": [-14, 0, 0]}, tailb, extra or {}, arm or {})
        return dict(pel=pel, feet=fts, bones=b)
    ARMUP = B(arm_r(-14, 0, -92))
    ARMHALF = B(arm_r(20, 0, -38))
    u = lambda t: smooth((t + 10) / 14)
    keys = [kk("start", dict(pose="stand")),
            kk(-13, st([-70, 0, -75], R_UP, tailm(2, 6, .8), {"neck_01": [-14, 0, 6]})),
            kk(-10, st([-150, 0, -85], R_DN, TW, {"neck_01": [-14, 0, 10]})),
            kk(-7, st([-240, -10, -90], L_UP, tz(u(-7)), {"neck_01": [-14, 0, 8]}, ARMHALF)),
            kk(-4, st([-320, -20, -95], L_DN, tz(u(-4)), {"neck_01": [-14, 0, 0], "head": [10, 0, -4]}, B(arm_r(6, 0, -62)))),
            kk(-2, st([-325, -25, -100], L_DN, tz(u(-2)), {"neck_01": [-14, 0, -8], "head": [10, 0, -6]}, B(arm_r(-6, 0, -80))))]
    HIT3 = st([-330, -30, -105], L_DN, tz(u(0)), {"pelvis": [0, 0, -2], "neck_01": [-14, 0, -16], "head": [10, 0, -8]}, ARMUP)
    keys += [kk(0, HIT3), kk(2, st([-330, -30, -105], L_DN, tz(u(2)), {"pelvis": [0, 0, -2], "neck_01": [-14, 0, -18], "head": [10, 0, -8]}, B(arm_r(-18, 0, -98)))),
             kk(4, st([-330, -28, -105], L_DN, TF, {"pelvis": [0, 0, -2], "neck_01": [-14, 0, -18], "head": [10, 0, -8]}, B(arm_r(-18, 0, -96)))),
             kk(8, st([-320, -15, -95], L_DN, tailm(-6, -172, .5), {"neck_01": [-14, 0, -8]}, B(arm_r(-4, 0, -80)))),
             kk(11, st([-250, -5, -88], L_BK, tailm(-4, -130, .5), None, B(arm_r(12, 0, -55)))),
             kk(14, st([-170, 0, -80], L_HOME, tailm(-2, -75, .5), None, B(arm_r(22, 0, -36)))),
             kk(17, st([-80, 0, -72], R_BK, tailm(0, -28, .5))),
             kk(20, st([0, 0, -64], FB, tailm(0, 0, .6))),
             K("end", pose="stand")]
    attack2("ss_rk", "Sidestep tail lash: it steps clearly out to its right, pair by pair, coils the tail, then lashes it flat round its left side at hip height with the right bony arm flung high; then steps back.", "ss_rk", keys, HIT3)

    # wu_lk: wake-up tail lash: from the belly, the tail lifts and coils right at once, then whips round the left side and the club
    # strikes forward past the head along the floor; then it gathers up into the stance.
    DKs = dict(pose="down")
    RISE = {"front_l": [330, -720, 300], "front_r": [-330, -720, 300], "back_l": [320, 400, 260], "back_r": [-320, 400, 260]}
    W4 = dict(pose="down", pel=[-30, 60, -545], bones=B({"spine_03": [0, 0, 3], "neck_01": [-16, 0, 10], "head": [12, 0, 8]}, tailm(25, 40, .5)))
    F4 = dict(pose="down", pel=[20, 30, -500], bones=B({"pelvis": [-6, 0, -1], "spine_03": [-2, 0, -1], "neck_01": [-22, 0, 22], "head": [6, 0, 14], "bx_jaw": [20, 0, 0]}, tailm(-25, -215, .5)))
    HIT4 = blend(DKs, F4, smooth(12 / 18))
    R4 = dict(pose="stand", pel=[0, 40, -380], bones=B({"pelvis": [-8, 0, 0], "neck_01": [-24, 0, 0]}, arm_l(20, -30, -35), arm_r(20, -30, -35), tailm(-10, -90, .5)), feet=RISE, lock={"front_l": 0.3, "front_r": 0.3})
    keys = [kk("start", DKs)] + chain([(-12, DKs), (6, F4)], [-9, -6, -3, 0, 3]) \
        + [kk(9, F4 | {"pel": [40, 30, -498]}), kk(13, blend(F4, R4, 0.4)), kk(17, R4),
           kk(22, dict(pose="stand", pel=[0, 10, -120], bones=B({"neck_01": [-18, 0, 0]}, tailm(0, -25, .5)))), K("end", pose="stand")]
    attack2("wu_lk", "Wake-up tail lash: still on its belly, the tail lifts and coils over the right hip at once, then whips round the left side and the club strikes forward past the head along the floor; then it gathers up into the stance.", "wu_lk", keys, HIT4)

    # ---- arm / body rework --------------------------------------------------------
    SKs = dict(pose="stand")
    L3 = {"front_l": 0.3, "front_r": 0.3}

    # st_lp: big readable overhead slash with the left arm (wind high behind, slash forward-down at head height).
    W5 = dict(pel=[0, 60, -50], bones=B({"pelvis": [-8, 0, 0], "spine_03": [2, 0, -4], "neck_01": [-20, 0, 6], "head": [6, 0, 4]}, arm_l(15, -20, -68, -20), arm_r(35, 0, -30)))
    H5 = dict(pel=[0, -110, -80], bones=B({"pelvis": [4, 0, 0], "spine_03": [10, 0, 6], "neck_01": [-10, 0, -8], "head": [12, 0, -6]}, arm_l(25, -60, -75, -20), arm_r(40, 0, -35)))
    F5 = dict(pel=[0, -120, -85], bones=B({"pelvis": [5, 0, 0], "spine_03": [10, 0, 8], "neck_01": [-8, 0, -10], "head": [12, 0, -6]}, arm_l(25, -45, -55, -24), arm_r(40, 0, -35)))
    H5 = blend(W5, F5, 0.5)
    keys = [kk("start", SKs)] + frames(-10, -4, SKs, W5) + frames(-4, 4, W5, F5) \
        + frames(4, 15, F5, SKs, step=2) + [kk("end", SKs)]
    attack2("st_lp", "Left bony arm overhead slash, high: the body rocks back and the left arm cocks high up behind the head, then the beast lunges and the claw slashes forward and down across head height.", "st_lp", keys, H5)

    # maul: wide-armed lunge, jaws clamp, lift the victim rearing up, shake it, wrench and fling it aside, back to stance.
    MW = dict(pel=[0, 80, -140], bones=B({"pelvis": [-4, 0, 0], "spine_03": [4, 0, 0], "neck_01": [-18, 0, 0], "head": [2, 0, 0], "bx_jaw": [34, 0, 0]}, arm_l(-10, -20, -50), arm_r(0, -35, -50)))
    MG = dict(pel=[0, -200, -190], bones=B({"pelvis": [6, 0, 0], "spine_03": [12, 0, 0], "neck_01": [6, 0, 0], "neck_02": [4, 0, 0], "head": [8, 0, 0], "bx_jaw": [4, 0, 0]}, arm_l(0, -40, -90), arm_r(20, -75, -95)))
    MG2 = dict(MG, bones=B(MG["bones"], arm_l(2, -38, -92), arm_r(21, -70, -97)))
    LIFTF = feet(front_l=[310, -400, 330], front_r=[-310, -400, 330])
    ML = dict(pel=[0, -60, -110], bones=B({"pelvis": [-10, 0, 0], "spine_02": [-4, 0, 0], "spine_03": [-4, 0, 0], "neck_01": [-28, 0, 0], "neck_02": [-8, 0, 0], "head": [-6, 0, 0], "bx_jaw": [4, 0, 0]}, arm_l(-5, -45, -95), arm_r(8, -58, -100)), feet=LIFTF, lock=L3)
    MSL = dict(ML, pel=[40, -60, -110], bones=B(ML["bones"], {"neck_01": [-28, 0, 10], "neck_02": [-8, 0, 6], "head": [-6, 0, 5]}))
    MSR = dict(ML, pel=[-40, -60, -110], bones=B(ML["bones"], {"neck_01": [-28, 0, -10], "neck_02": [-8, 0, -6], "head": [-6, 0, -5]}))
    MT = dict(pel=[30, -80, -140], bones=B({"pelvis": [-3, 0, 0], "spine_03": [8, 0, -3], "neck_01": [-18, 0, 9], "neck_02": [-4, 0, 6], "head": [2, 0, 5], "bx_jaw": [34, 0, 0]}, arm_l(5, -25, -60), arm_r(5, -25, -60)))
    keys = [kk("start", SKs)] + frames(-12, -6, SKs, MW) + frames(-6, 0, MW, MG) + frames(0, 2, MG, MG2) + frames(2, 9, MG2, ML) + frames(9, 12, ML, MSL) \
        + frames(12, 15, MSL, MSR) + frames(15, 23, MSR, MT) + frames(23, 29, MT, SKs) + [kk("end", SKs)]
    attack2("maul", "Maul (throw): wide-armed lunge, the jaws clamp on the grab frame and the bony arms hook round the victim, then it rears and lifts it, shakes it left and right, wrenches its head round and flings it aside, and settles back into the stance.", "maul", keys, MG)

    # ch_rk: twisting lunge bite with both bony arms raised high and wide like a hug from above.
    CW = dict(pel=[0, 70, -60], bones=B({"pelvis": [-6, 0, 0], "neck_01": [-24, 0, -10], "head": [-6, 0, -10], "bx_jaw": [30, 0, 0]}, arm_l(-30, 25, -15), arm_r(-30, 25, -15)))
    CH = dict(pel=[0, -250, -140], bones=B({"pelvis": [5, 0, 0], "spine_02": [4, 0, 0], "spine_03": [8, 0, 0], "neck_01": [-6, 0, 22], "neck_02": [-6, 10, 18], "head": [-8, 28, 12], "bx_jaw": [6, 0, 0]}, arm_l(-60, 40, 0), arm_r(-60, 40, 0), tailm(25, 0, .6)))
    CF = dict(CH, pel=[0, -260, -145], bones=B(CH["bones"], arm_l(-52, 40, -12), arm_r(-52, 40, -12), {"bx_jaw": [2, 0, 0]}))
    keys = [kk("start", SKs), kk(-13, blend(SKs, CW, 0.5)), kk(-10, CW)] + chain([(-10, CW), (0, CH), (2, CF)], [-7, -4, -2]) \
        + [kk(9, blend(CF, SKs, 0.4)), kk(15, blend(CF, SKs, 0.8)), kk("end", SKs)]
    attack2("ch_rk", "Chain finisher: a twisting lunge bite, head turned sideways to clamp at the body, both bony arms flung up high and wide like a hug from above.", "ch_rk", keys, CH)

    # ---- pounces: airborne, hind legs stretched out behind, each with its own shape ----
    AIRS = dict(pose="stand", pel=[0, 0, 0], root=[0, 0, 350], bones=B({"pelvis": [-4, 0, 0], "neck_01": [-16, 0, 0]}, tailm(0, 0, .6)), feet=dict(AIR_FEET, back_l=[280, 640, 380], back_r=[-280, 640, 380]), lock=L3)
    STRETCH = {"back_l": [280, 1000, 250], "back_r": [-280, 1000, 250]}
    def air2(pel, bones, front=None):
        f = dict(AIR_FEET); f.update(STRETCH)
        if front:
            f.update(front)
        return dict(pose="stand", pel=pel, root=[0, 0, 350], bones=B({"pelvis": [-4, 0, 0], "neck_01": [-16, 0, 0]}, bones), feet=f, lock=L3)
    # po_lp: (old design) rears nose-up in the air, left arm slashes flat and wide at head height; tail eased, hind legs stretched.
    AIRT = dict(AIRS, feet=dict(AIR_FEET, **STRETCH))
    TUCK = {"front_l": [310, -380, 520], "front_r": [-310, -380, 520]}
    P1W = air2([0, 20, 0], B({"pelvis": [-12, 0, 0], "neck_01": [-24, 0, 0]}, arm_l(10, -40, -30), arm_r(40, 0, -40), tailm(-6, 0, .6)))
    P1H = air2([0, -40, 10], B({"pelvis": [-18, 0, 0], "spine_03": [-8, 0, 10], "neck_01": [-30, 0, 0], "head": [-6, 0, 6]}, {"bx_arm_upper_l": [80, 0, -50], "bx_arm_lower_l": [-10, 0, -20], "bx_claw_l": [-10, 0, 0]}, arm_r(50, -10, -70), tailm(-14, 0, .6)))
    P1F = air2([0, -44, 10], B(P1H["bones"], {"spine_03": [-8, 0, 13], "head": [-6, 0, 8], "bx_arm_upper_l": [84, 0, -30], "bx_arm_lower_l": [-10, 0, -26]}))
    P1R = air2([0, -10, 0], B({"pelvis": [-8, 0, 0], "neck_01": [-18, 0, 0]}, arm_l(50, -10, -20), arm_r(40, 0, -40), tailm(-8, 0, .6)))
    keys = [kk("start", AIRS), kk(-6, P1W), kk(0, P1H), kk(4, P1F), kk(9, P1R), kk(12, blend(P1R, AIRS, 0.6)), kk("end", AIRS)]
    attack2("po_lp", "Pounce high swipe: in the air the body rears nose-up, hind legs stretched out behind, the left bony arm slashes flat and wide at head height, the right arm tucked, tail trailing straight back.", "po_lp", keys, P1H)
    # po_rk: diving claw: nose-down dive, the right claw drives down and forward, left arm raised high behind, tail up.
    P3W = air2([0, 40, 20], B({"pelvis": [-8, 0, 0], "neck_01": [-20, 0, 0]}, arm_r(15, 15, -60), arm_l(5, 0, -45), tailm(5, 0, .6)), TUCK)
    P3H = air2([0, -80, -10], B({"pelvis": [14, 0, 0], "spine_02": [6, 0, 0], "spine_03": [8, 0, 0], "neck_01": [-2, 0, 0], "head": [10, 0, 0]}, arm_r(50, 40, -55), arm_l(-20, 0, -80), tailm(45, 0, .6)), {"front_l": [310, -620, 300], "front_r": [-310, -620, 300]})
    P3F = air2([0, -90, -14], B(P3H["bones"], arm_r(60, 40, -45)), {"front_l": [310, -620, 300], "front_r": [-310, -620, 300]})
    P3H = blend(P3W, P3F, 0.5)
    keys = [kk("start", AIRS)] + frames(-11, -5, AIRS, P3W) + frames(-5, 5, P3W, P3F) + frames(5, 16, P3F, AIRS, step=2) + [kk("end", AIRS)]
    attack2("po_rk", "Pounce dive claw: the body tips nose-down in the air, hind legs stretched behind, the right bony arm drives its claw down and forward while the left arm stays raised high behind; tail up.", "po_rk", keys, P3H)

    # ---- dash low lunge, wake-ups ---------------------------------------------------
    # ds_lk: low lunge rake: belly near the floor, the left claw shoots forward along the ground, the right arm raised back high.
    DW = dict(pel=[0, 60, -180], bones=B({"pelvis": [2, 0, 0], "spine_03": [6, 0, 0], "neck_01": [-6, 0, 0], "head": [10, 0, 0]}, arm_l(45, 20, -40), arm_r(5, -30, -60), tailm(4, 0, .6)))
    DH = dict(pose="prowl", pel=[20, -230, -360], bones=B({"pelvis": [2, 0, 0], "spine_03": [8, 0, -4], "neck_01": [6, 0, 10], "head": [16, 0, 8]}, arm_l(65, 45, -75), arm_r(-50, -40, -95), tailm(-10, 0, .6)))
    DF = dict(DH, pel=[20, -240, -362], bones=B(DH["bones"], arm_l(68, 45, -78)))
    keys = [kk("start", SKs)] + frames(-15, -8, SKs, DW) + frames(-8, 0, DW, DH) + frames(0, 2, DH, DF) + frames(2, 12, DF, dict(pel=[10, -100, -200], bones=B(arm_l(50, 20, -40), arm_r(5, -20, -40), tailm(2, 0, .6))), step=2) \
        + frames(12, 26, dict(pel=[10, -100, -200], bones=B(arm_l(50, 20, -40), arm_r(5, -20, -40), tailm(2, 0, .6))), SKs, step=2)
    attack2("ds_lk", "Low lunge rake out of a dash: the body drops flat, belly almost on the floor, the left claw shoots far forward along the ground at the shins while the right arm is flung back high as a counterweight.", "ds_lk", keys, DH)

    # wake-ups from the M5a design, arms fixed (no arm through the head), via the old helper
    attack2_old = attack
    DOWN_TAIL = {"bx_tail_01": [22, 0, 0], "bx_tail_02": [6, 0, 6], "bx_tail_03": [0, 0, 10], "bx_tail_04": [-4, 0, 10], "bx_tail_05": [-6, 0, 10], "bx_tail_06": [-6, 0, 8], "bx_tail_07": [-4, 0, 6], "bx_tail_08": [-2, 0, 4], "bx_tail_09": [0, 0, 0], "bx_tail_10": [0, 0, 0], "bx_tail_club": [0, 0, 0]}

    DK = dict(pose="down")
    SK = dict(pose="stand")
    RISE_FEET = {"front_l": [330, -720, 300], "front_r": [-330, -720, 300], "back_l": [320, 400, 260], "back_r": [-320, 400, 260]}
    LOCK3 = {"front_l": 0.3, "front_r": 0.3}
    attack2_old("wu_rk", "Wake-up headbutt: it surges up off the floor head first, forelegs lifting, the horned skull driving up and forward into the opponent's midsection.",
     "wu_rk", "down", base_pose_key=DK, end_key=SK,
     wind=dict(pose="down", pel=[0, 70, -520], bones=B({"neck_01": [6, 0, 0], "neck_02": [8, 0, 0], "head": [20, 0, 0]})),
     hit=dict(pose="stand", pel=[0, -120, -240], bones=B({"pelvis": [-14, 0, 0], "spine_02": [-6, 0, 0], "spine_03": [-6, 0, 0], "neck_01": [-6, 0, 0], "neck_02": [4, 0, 0], "head": [26, 0, 0]}, arms(lu=[-15, 0, 0], ru=[-15, 0, 0], ll=[-60, 0, 0], rl=[-60, 0, 0]), tail(-10, 0)), feet={"front_l": [330, -720, 260], "front_r": [-330, -720, 260], "back_l": [280, 500, 80], "back_r": [-280, 500, 80]}, lock=LOCK3),
     act_end=dict(pose="stand", pel=[0, -124, -236], bones=B({"pelvis": [-14, 0, 0], "spine_02": [-6, 0, 0], "spine_03": [-6, 0, 0], "neck_01": [-6, 0, 0], "neck_02": [4, 0, 0], "head": [27, 0, 0]}, arms(lu=[-15, 0, 0], ru=[-15, 0, 0], ll=[-60, 0, 0], rl=[-60, 0, 0]), tail(-10, 0)), feet={"front_l": [330, -720, 260], "front_r": [-330, -720, 260], "back_l": [280, 500, 80], "back_r": [-280, 500, 80]}, lock=LOCK3),
     recov=dict(pose="stand", pel=[0, -20, -140], bones=B({"pelvis": [-6, 0, 0], "neck_01": [-16, 0, 0]}), feet={"front_l": [310, -420, 260], "front_r": [-310, -420, 260]}, lock=LOCK3),
     extra_keys=[("hit-8", dict(pose="stand", pel=[0, 40, -400], bones=B({"pelvis": [-8, 0, 0], "neck_01": [6, 0, 0], "head": [24, 0, 0]}, arms(lu=[20, 0, -30], ll=[-35, 0, 0], ru=[20, 0, 30], rl=[-35, 0, 0]), DOWN_TAIL), feet=RISE_FEET, lock=LOCK3))],
     late_keys=[("active_end+18", dict(pose="stand", pel=[0, 0, -80]))],
     wind_at="hit-13", recov_at="active_end+10")

    attack2_old("wu_rp", "Wake-up claw uppercut: propped on the left arm, it rises and the right bony arm rips upward from the floor through the opponent's body.",
     "wu_rp", "down", base_pose_key=DK, end_key=SK,
     wind=dict(pose="down", pel=[20, 60, -520], bones=B({"spine_03": [0, 0, 6]}, arms(lu=[35, 0, 15], ll=[-35, 0, 0], ru=[40, 0, -20], rl=[-30, 0, 0], rc=[0, 0, 0]))),
     hit=dict(pose="stand", pel=[40, -60, -320], bones=B({"pelvis": [-8, 0, 0], "spine_03": [-6, 0, 10], "neck_01": [-16, 0, -10], "head": [6, 0, -6]}, arms(lu=[65, 0, 45], ll=[-60, 0, 0], ru=[-15, 0, -40], rl=[-50, 0, 0], rc=[-20, 0, 0]), tail(6, 30)), feet=RISE_FEET, lock=LOCK3),
     act_end=dict(pose="stand", pel=[40, -60, -316], bones=B({"pelvis": [-8, 0, 0], "spine_03": [-6, 0, 11], "neck_01": [-16, 0, -11], "head": [6, 0, -6]}, arms(lu=[65, 0, 45], ll=[-60, 0, 0], ru=[-20, 0, -40], rl=[-54, 0, 0], rc=[-20, 0, 0]), tail(6, 30)), feet=RISE_FEET, lock=LOCK3),
     recov=dict(pose="stand", pel=[10, -20, -160], bones=B({"pelvis": [-4, 0, 0], "neck_01": [-16, 0, 0]}, arms(lu=[30, 0, 10], ll=[-30, 0, 0], ru=[20, 0, -10], rl=[-35, 0, 0])), feet={"front_l": [310, -420, 240], "front_r": [-310, -420, 240], "back_l": [290, 480, 140], "back_r": [-290, 480, 140]}, lock=LOCK3),
     extra_keys=[("hit-6", dict(pose="down", pel=[30, 30, -460], bones=B({"spine_03": [-2, 0, 8]}, arms(lu=[60, 0, 40], ll=[-55, 0, 0], ru=[40, 0, -30], rl=[-40, 0, 0], rc=[0, 0, 0])), feet={"front_l": [340, -900, 220], "front_r": [-340, -900, 220], "back_l": [360, 320, 200], "back_r": [-360, 320, 200]}, lock=LOCK3))],
     late_keys=[("active_end+18", dict(pose="stand", pel=[0, 0, -80]))],
     wind_at="hit-9", recov_at="active_end+10")


    # po_lk: old design + stretched hind legs
    AIR = dict(root=[0, 0, 350], feet=dict(AIR_FEET, back_l=[280, 1000, 250], back_r=[-280, 1000, 250]), lock={"front_l": 0.3, "front_r": 0.3})
    AIRK = dict(pose="stand", pelvis_mm=[0, 0, 0], root_mm=[0, 0, 350], bones={"pelvis": [-4, 0, 0], "neck_01": [-16, 0, 0]}, feet=dict(AIR_FEET, back_l=[280, 640, 380], back_r=[-280, 640, 380]), foot_lock={"front_l": 0.3, "front_r": 0.3})
    def air(**kw):
        d = dict(AIR); d.update(kw); return d
    attack2_old("po_lk", "Pounce tail slam: in the air, hind legs stretched out behind, the body tips nose-down and the tail club flips up over the back and smashes down in front of the head; arms pulled back.",
     "po_lk", "stand", base_pose_key=AIRK,
     wind=air(pel=[0, 20, 0], bones=B({"pelvis": [-8, 0, 0], "neck_01": [-20, 0, 0]}, tail(5, 0))),
     hit=air(pel=[0, -30, -10], bones=B({"pelvis": [10, 0, 0], "spine_02": [6, 0, 0], "spine_03": [8, 0, 0], "neck_01": [10, 0, 0], "head": [20, 0, 0], "bx_jaw": [16, 0, 0]}, arms(lu=[-60, 0, -10], ll=[-40, 0, 0], ru=[-60, 0, 10], rl=[-40, 0, 0]), tail(172, 0, prof=TIP))),
     act_end=air(pel=[0, -32, -12], bones=B({"pelvis": [11, 0, 0], "spine_02": [6, 0, 0], "spine_03": [8, 0, 0], "neck_01": [11, 0, 0], "head": [20, 0, 0], "bx_jaw": [16, 0, 0]}, arms(lu=[-60, 0, -10], ll=[-40, 0, 0], ru=[-60, 0, 10], rl=[-40, 0, 0]), tail(200, 0, prof=TIP))),
     recov=air(pel=[0, -10, 0], bones=B({"pelvis": [2, 0, 0], "neck_01": [-10, 0, 0]}, tail(90, 0, prof=TIP))),
     extra_keys=[("hit-7", air(pel=[0, 10, 0], bones=B({"pelvis": [0, 0, 0], "neck_01": [-14, 0, 0]}, arms(lu=[-20, 0, -10], ru=[-20, 0, 10]), tail(30, 0, prof=TIP)))),
                 ("hit-3", air(pel=[0, -10, -4], bones=B({"pelvis": [6, 0, 0], "neck_01": [0, 0, 0], "head": [12, 0, 0]}, arms(lu=[-45, 0, -10], ru=[-45, 0, 10]), tail(120, 0, prof=TIP))))],
     wind_at="hit-10", recov_at="active_end+8")



# ---- judge round 2 helpers: per-frame keys from several timed tracks ----
TAILF = lambda n: n.startswith("bx_tail")
ROD = [0.34, 0.33, 0.33] + [0] * 8  # tail bends only at the base, the rest stays a straight rod
ARMF = lambda n: n.startswith("bx_arm") or n.startswith("bx_claw")


def span(move):
    """(first, last) frame offsets from the hit for a move."""
    m = json.loads((MOVES / f"{move}.json").read_text())["frames"]
    return 1 - m["startup"], m["active"] + m["recovery"] - 1


def piece(pts, t):
    """state at t on a COS-eased piecewise path [(t, state), ...] (holds outside)."""
    if t <= pts[0][0]:
        return full(pts[0][1])
    for (t0, A), (t1, Bs) in zip(pts, pts[1:]):
        if t <= t1:
            return blend(A, Bs, COS((t - t0) / (t1 - t0)))
    return full(pts[-1][1])


def track_keys(t0, t1, body, *over, step=1, extra=()):
    """keys from t0 to t1: body path gives the full state, each (pts, filter) in over replaces the matching bones up to its last point."""
    ts = sorted(set(list(range(t0, t1 + 1, step)) + [t1] + list(extra)))
    return [kk(t, track_state(t, body, *over)) for t in ts]


def track_state(t, body, *over):
    """the state track_keys writes at t (also the design target when t is the hit)."""
    s = piece(body, t)
    for pts, flt in over:
        if t > pts[-1][0]:  # a track only drives its own time range
            continue
        o = piece(pts, t)
        s["bones"].update({n: v for n, v in o["bones"].items() if flt(n)})
    return s


def gen_rework2():
    """Judge round 2: peak extension on the hit frame and one silhouette family per move."""
    SK = dict(pose="stand")
    P = dict(pose="prowl")
    DK = dict(pose="down")
    L2 = {"front_l": 0.2, "front_r": 0.2}
    L3 = {"front_l": 0.3, "front_r": 0.3}
    REAR = {"front_l": [310, -400, 480], "front_r": [-310, -400, 480], "back_l": [280, 500, 80], "back_r": [-280, 500, 80]}

    # st_lp: left arm thrust forward-high at full stretch on the hit, right arm raised straight up.
    s0, s1 = span("st_lp")
    W = dict(pel=[0, 50, -60], bones=B({"pelvis": [-6, 0, 0], "spine_03": [-4, 0, 0], "neck_01": [-20, 0, 0], "head": [4, 0, 0]}, arm_l(-10, -20, -80), arm_r(-30, 0, -70)))
    H = dict(pel=[0, -110, -90], bones=B({"pelvis": [4, 0, 0], "spine_03": [8, 0, 0], "neck_01": [-6, 0, 0], "head": [10, 0, 0]}, arm_l(30, -20, -100), arm_r(-40, 0, -80), tailm(15, 0, .6)))
    keys = track_keys(s0, 2, [(s0, SK), (-5, W), (0, H), (2, H)], ([(s0, SK), (0, H)], ARMF)) + track_keys(4, s1, [(2, H), (14, SK)], step=2)
    attack2("st_lp", "Left bony arm thrust, high: the body rocks back and both arms cock, then it lunges and the left claw spears straight forward above head height, fully stretched on the hit, while the right arm shoots straight up.", "st_lp", keys, H)

    # st_rp: flat sideways slash at head height: the right arm swings from far back-right across the front.
    s0, s1 = span("st_rp")
    W = dict(pel=[0, 60, -70], bones=B({"pelvis": [-4, 0, 0], "spine_02": [0, 0, -4], "spine_03": [0, 0, -5], "neck_01": [-16, 0, -6], "head": [6, 0, -4]}, arm_r(40, 50, -10), arm_l(-40, -30, -40)))
    H = dict(pel=[10, -40, -70], bones=B({"pelvis": [0, 0, 2], "spine_02": [0, 0, 8], "spine_03": [4, 0, 10], "neck_01": [-10, 0, 8], "head": [8, 0, 4]}, arm_r(30, 60, -100), arm_l(-90, -30, -40)))
    keys = track_keys(s0, 2, [(s0, SK), (-9, W), (0, H), (2, H)], ([(s0, SK), (0, H)], lambda n: n.endswith("_l") and ARMF(n))) + track_keys(4, s1, [(2, H), (16, SK)], step=2)
    attack2("st_rp", "Right bony arm sideways slash, mid: the body winds to the right with the right arm swept far back, then twists left and the claw slices flat across the front at head height; the left arm stays folded back.", "st_rp", keys, H)

    # st_rk: rearing bite from above: it rears on the hind legs with the right claw raised, then drops onto the foe, claw chopping down and jaws snapping.
    s0, s1 = span("st_rk")
    W = dict(pel=[0, 70, -50], bones=B({"pelvis": [-24, 0, 0], "spine_02": [-8, 0, 0], "spine_03": [-8, 0, 0], "neck_01": [-16, 0, 0], "head": [-10, 0, 0], "bx_jaw": [34, 0, 0]}, arm_r(-20, 0, -80), arm_l(-20, 0, -20), tailm(-12, 0, .6)), feet=REAR, lock=L2)
    H = dict(pel=[0, -20, -55], bones=B({"pelvis": [-18, 0, 0], "spine_02": [-4, 0, 0], "spine_03": [2, 0, 0], "neck_01": [20, 0, 0], "neck_02": [16, 0, 0], "head": [22, 0, 0], "bx_jaw": [4, 0, 0]}, arm_r(45, 30, -90), arm_l(-20, 0, -10), tailm(-15, 0, .6)), feet=feet(front_l=[310, -440, 380], front_r=[-310, -440, 380]), lock=L2)
    keys = track_keys(s0, 3, [(s0, SK), (-10, W), (0, H), (3, H)], step=1) + track_keys(5, s1, [(3, H), (19, SK)], step=2)
    attack2("st_rk", "Rearing bite from above, mid: it rears up on its hind legs with the right claw raised overhead and the jaws open, then drops onto the foe, the claw chopping down in front and the jaws snapping shut at chest height; tail hanging low as a brace.", "st_rk", keys, H)

    # ch_rk: spinning bite: the body corkscrews, head whipped sideways to clamp, arms flung wide, the tail sweeping round at head height.
    s0, s1 = span("ch_rk")
    W = dict(pel=[0, 50, -70], bones=B({"pelvis": [-4, 0, 0], "spine_02": [0, 0, 5], "spine_03": [0, 0, 5], "neck_01": [-20, 0, -14], "head": [-4, 0, -10], "bx_jaw": [30, 0, 0]}, arm_l(10, 0, -50), arm_r(10, 0, -50)))
    H = dict(pel=[0, -140, -90], bones=B({"pelvis": [2, 0, -2], "spine_02": [0, 0, -8], "spine_03": [4, 0, -8], "neck_01": [-6, 0, 26], "neck_02": [-4, 10, 20], "head": [-6, 28, 14], "bx_jaw": [6, 0, 0]}, arm_l(-60, 40, 0), arm_r(-60, -40, -100), tail(15, 114, prof=ROD)))
    keys = track_keys(s0, 2, [(s0, SK), (-11, W), (0, H), (2, H)], ([(s0, SK), (0, H)], TAILF)) + track_keys(4, s1, [(2, H), (16, SK)], step=2)
    attack2("ch_rk", "Chain finisher, spinning bite: the body corkscrews round, the head whips sideways to clamp at the body, both bony arms flung over to its left by the spin and the tail swung round the right side as a stiff rod at head height.", "ch_rk", keys, H)

    # ds_rp: horn ram: body stretched long at mid height, head level with the horns forward, arms swept far back, tail straight out.
    s0, s1 = span("ds_rp")
    W = dict(pel=[0, 60, -90], bones=B({"pelvis": [-6, 0, 0], "neck_01": [-24, 0, 0], "head": [-6, 0, 0]}, arm_l(-90, -40, -60), arm_r(-90, -40, -60)))
    H = dict(pel=[0, -300, -140], bones=B({"pelvis": [4, 0, 0], "spine_02": [2, 0, 0], "spine_03": [2, 0, 0], "neck_01": [10, 0, 0], "neck_02": [10, 0, 0], "head": [28, 0, 0]}, arm_l(-110, -40, -60), arm_r(-110, -40, -60), tailm(-10, 0, .8)))
    keys = track_keys(s0, 2, [(s0, SK), (-7, W), (0, H), (2, H)], ([(s0, SK), (0, H)], ARMF)) + track_keys(4, s1, [(2, H), (16, SK)], step=2)
    attack2("ds_rp", "Charging horn ram out of a dash: the body stretched long at mid height, head level with the horns driven straight forward at chest height, both bony arms swept far back along the back, tail straight out.", "ds_rp", keys, H)

    # pr_lp: big low bite: the head rears back and up with the jaw open, then the whole body lunges and the jaws snap at the floor.
    s0, s1 = span("pr_lp")
    W = dict(pose="prowl", pel=[0, 20, -235], bones=B({"pelvis": [-5, 0, 0], "spine_03": [-3, 0, 0], "neck_01": [-12, 0, 0], "neck_02": [-6, 0, 0], "head": [-8, 0, 0], "bx_jaw": [36, 0, 0]}, arm_l(40, 10, -20), arm_r(40, 10, -20), tailm(10, 0, .6)))
    H = dict(pose="prowl", pel=[0, -130, -315], bones=B({"pelvis": [6, 0, 0], "spine_02": [4, 0, 0], "spine_03": [8, 0, 0], "neck_01": [16, 0, 0], "neck_02": [12, 0, 0], "head": [10, 0, 0], "bx_jaw": [34, 0, 0]}, arm_l(80, 10, -10), arm_r(80, 10, -10), tailm(25, 0, .6)))
    HS = dict(H, bones=B(H["bones"], {"bx_jaw": [4, 0, 0]}))
    keys = track_keys(s0, 2, [(s0, P), (-6, W), (0, H), (2, HS)], ([(s0, P), (0, H)], ARMF)) + track_keys(4, s1, [(2, HS), (14, P)], step=2)
    attack2("pr_lp", "Low lunging bite from the prowl: the head rears back and up with the jaw wide, the weight rocks back, then the whole body lunges forward and down and the jaws snap at the opponent's shins; both bony arms hang down at the sides.", "pr_lp", keys, H)

    # pr_rk: high tail lash from the prowl: the body sinks, arms braced wide and low, the tail swings round the left side at head height.
    s0, s1 = span("pr_rk")
    H = dict(pose="prowl", pel=[40, -10, -300], bones=B({"pelvis": [2, 0, -3], "spine_03": [6, 0, -3], "neck_01": [-8, 0, -14], "head": [6, 0, -8]}, arm_l(-60, -80, -50), arm_r(-60, -80, -50), tail(70, 114, prof=ROD)))
    keys = track_keys(s0, 3, [(s0, P), (0, H), (3, H)]) + track_keys(5, s1, [(3, H), (22, P)], step=2)
    attack2("pr_rk", "Scorpion tail strike from the prowl: the body sinks with both bony arms braced wide and low, and the spiked tail rears up stiff and tall over the back, the club cracking forward from above.", "pr_rk", keys, H)

    # maul: wide hug: arms open wide, it lunges head first, the arms close round the victim, it rears and lifts, shakes, flings.
    s0, s1 = span("maul")
    MW = dict(pel=[0, 80, -110], bones=B({"pelvis": [-4, 0, 0], "spine_03": [2, 0, 0], "neck_01": [-18, 0, 0], "bx_jaw": [34, 0, 0]}, arm_l(-60, 0, -50), arm_r(-60, 0, -50)))
    MG = dict(pel=[0, -180, -90], bones=B({"pelvis": [0, 0, 0], "spine_03": [2, 0, 0], "neck_01": [-10, 0, 0], "neck_02": [6, 0, 0], "head": [8, 0, 0], "bx_jaw": [4, 0, 0]}, arm_l(55, 40, -95), arm_r(55, 40, -95)))
    MG2 = dict(MG, bones=B(MG["bones"], MAUL_GRIP))
    LIFTF = feet(front_l=[310, -400, 330], front_r=[-310, -400, 330])
    ML = dict(pel=[0, -60, -110], bones=B({"pelvis": [-10, 0, 0], "spine_02": [-4, 0, 0], "spine_03": [-4, 0, 0], "neck_01": [-28, 0, 0], "neck_02": [-8, 0, 0], "head": [-6, 0, 0], "bx_jaw": [4, 0, 0]}, MAUL_GRIP), feet=LIFTF, lock=L3)
    MSL = dict(ML, pel=[50, -60, -110], bones=B(ML["bones"], {"neck_01": [-28, 0, 5], "neck_02": [-8, 0, 3], "head": [-6, 0, 3]}))
    MSR = dict(ML, pel=[-50, -60, -110], bones=B(ML["bones"], {"neck_01": [-28, 0, -5], "neck_02": [-8, 0, -3], "head": [-6, 0, -3]}))
    MT = dict(pel=[30, -80, -140], bones=B({"pelvis": [-3, 0, 0], "spine_03": [8, 0, -3], "neck_01": [-18, 0, 9], "neck_02": [-4, 0, 6], "head": [2, 0, 5], "bx_jaw": [34, 0, 0]}, arm_l(5, -25, -60), arm_r(5, -25, -60)))
    keys = track_keys(s0, s1, [(s0, SK), (-6, MW), (0, MG), (2, MG2), (9, ML), (12, MSL), (15, MSR), (23, MT), (29, SK)], ([(s0, SK), (0, MG)], ARMF))
    attack2("maul", "Maul (throw): arms flung wide open, it lunges head first and the bony arms close round the victim, claws meeting in front of the chest, as the jaws clamp on the grab frame, then it rears and lifts it, shakes it left and right, wrenches its head round and flings it aside, and settles back into the stance.", "maul", keys, MG)

    # ch_lk: front-paw stomp: it rears the front up with the left forepaw raised high, then drops forward and stamps the paw down hard in front.
    s0, s1 = span("ch_lk")
    UPF = feet(front_l=[330, -560, 520], front_r=[-310, -400, 240])
    STF = feet(front_l=[330, -760, 140], front_r=[-310, -420, 140])
    W = dict(pel=[0, 50, -60], bones=B({"pelvis": [-10, 0, 0], "spine_03": [-4, 0, 0], "neck_01": [-16, 0, 0], "head": [-4, 0, 0], "bx_jaw": [20, 0, 0]}, arm_l(-30, 0, -40), arm_r(-30, 0, -40), tailm(-10, 0, .6)), feet=UPF, lock={"front_l": 0.0, "front_r": 0.3})
    H = dict(pel=[0, -120, -150], bones=B({"pelvis": [6, 0, 0], "spine_02": [3, 0, 0], "spine_03": [4, 0, 0], "neck_01": [8, 0, 0], "neck_02": [6, 0, 0], "head": [14, 0, 0], "bx_jaw": [10, 0, 0]}, arm_l(-60, -40, -100), arm_r(-60, -40, -100), tailm(40, 0, .6)), feet=STF)
    R = dict(pel=[0, -40, -90], bones=B({"pelvis": [2, 0, 0], "neck_01": [-10, 0, 0]}, arm_l(-20, 0, -40), arm_r(-20, 0, -40), tailm(10, 0, .6)), feet=feet(front_l=[330, -580, 300]), lock={"front_l": 0.0})
    keys = track_keys(s0, 2, [(s0, SK), (-7, W), (0, H), (2, H)], ([(s0, SK), (0, H)], ARMF), ([(s0, SK), (0, H)], TAILF)) + track_keys(4, s1, [(2, H), (12, R), (s1, SK)], step=2)
    attack2("ch_lk", "Chain follow-up, forepaw stomp: the front rears up with the left forepaw lifted high, then the body drops forward and the paw stamps down hard in front of it, both bony arms flung up and back behind the shoulders, tail raised.", "ch_lk", keys, H)

    # wu_lk: on its belly it spreads both arms wide along the floor at once, the tail coils and whips round the left side past the head.
    s0, s1 = span("wu_lk")
    RISE = {"front_l": [330, -720, 300], "front_r": [-330, -720, 300], "back_l": [320, 400, 260], "back_r": [-320, 400, 260]}
    WA = dict(pose="down", pel=[-30, 60, -545], bones=B({"spine_03": [0, 0, 4], "neck_01": [-20, 0, 12], "head": [10, 0, 8], "bx_jaw": [20, 0, 0]}, arm_l(-60, -80, -50), arm_r(-60, -80, -50), tailm(25, 40, .5)))
    F4 = dict(pose="down", pel=[20, 30, -500], bones=B({"pelvis": [-6, 0, -1], "spine_03": [-2, 0, -1], "neck_01": [-22, 0, 22], "head": [6, 0, 14], "bx_jaw": [24, 0, 0]}, arm_l(-60, -80, -50), arm_r(-60, -80, -50), tailm(-25, -215, .5)))
    R4 = dict(pose="stand", pel=[0, 40, -380], bones=B({"pelvis": [-8, 0, 0], "neck_01": [-24, 0, 0]}, arm_l(20, -30, -35), arm_r(20, -30, -35), tailm(-10, -90, .5)), feet=RISE, lock=L3)
    lie = ([(s0, DK), (s0 + 5, WA), (6, F4)], ([(s0, DK), (6, F4)], TAILF), ([(s0, DK), (-2, WA)], ARMF))
    H = track_state(0, *lie)
    keys = track_keys(s0, 6, *lie) \
        + track_keys(8, s1, [(6, F4), (9, dict(F4, pel=[40, 30, -498])), (17, R4), (22, dict(pose="stand", pel=[0, 10, -120], bones=B({"neck_01": [-18, 0, 0]}, tailm(0, -25, .5)))), (s1, SK)], ([(6, F4), (s1, SK)], TAILF), ([(9, F4), (s1, SK)], ARMF), step=2)
    attack2("wu_lk", "Wake-up tail lash: still on its belly it flings both bony arms out wide along the floor at once, the tail lifts and whips round the left side so the club strikes forward past the head along the floor; then it gathers up into the stance.", "wu_lk", keys, H)

    # wu_rk: it is up before the hit: rises, rears the head back with both arms arched up behind, then lunges and butts head first, arms arching over the head.
    s0, s1 = span("wu_rk")
    RISEF = {"front_l": [330, -720, 300], "front_r": [-330, -720, 300], "back_l": [320, 400, 260], "back_r": [-320, 400, 260]}
    UP = dict(pose="stand", pel=[0, 40, -160], bones=B({"pelvis": [-6, 0, 0], "neck_01": [-16, 0, 0]}, tailm(-10, 0, .6)), feet=feet(front_l=[310, -460, 140], front_r=[-310, -460, 140]))
    W = dict(pose="stand", pel=[0, 40, -80], bones=B({"pelvis": [-10, 0, 0], "spine_03": [-4, 0, 0], "neck_01": [-18, 0, 0], "head": [-4, 0, 0], "bx_jaw": [24, 0, 0]}, arm_l(-45, 0, -90), arm_r(-45, 0, -90), tailm(-10, 0, .6)))
    H = dict(pose="stand", pel=[0, -180, -130], bones=B({"pelvis": [4, 0, 0], "spine_02": [3, 0, 0], "spine_03": [4, 0, 0], "neck_01": [14, 0, 0], "neck_02": [10, 0, 0], "head": [28, 0, 0]}, arm_l(-35, 25, -100), arm_r(-35, 25, -100), tailm(-30, 0, .6)))
    R = dict(pose="stand", pel=[0, -60, -90], bones=B({"pelvis": [2, 0, 0], "neck_01": [-12, 0, 0]}, arm_l(0, 10, -60), arm_r(0, 10, -60)))
    keys = track_keys(s0, 2, [(s0, DK), (-12, dict(UP, pel=[0, 40, -320], feet=RISEF, lock=L3)), (-7, W), (0, H), (2, H)], ([(s0, DK), (0, H)], ARMF), ([(s0, DK), (0, H)], TAILF)) \
        + track_keys(4, s1, [(2, H), (12, R), (s1, SK)], step=2)
    attack2("wu_rk", "Wake-up headbutt: it springs up onto its feet first, rears the head back with both bony arms arched up behind, then lunges and drives the horned skull forward into the opponent's midsection, the arms arching over the head.", "wu_rk", keys, H)

    # wu_rp: low scooping rip: still crouched, both claws scrape the floor and scoop forward and up wide apart at chest height.
    s0, s1 = span("wu_rp")
    RISEF = {"front_l": [330, -720, 300], "front_r": [-330, -720, 300], "back_l": [320, 400, 260], "back_r": [-320, 400, 260]}
    W = dict(pose="down", pel=[0, 50, -520], bones=B({"neck_01": [-14, 0, 0], "head": [10, 0, 0], "bx_jaw": [20, 0, 0]}, arm_l(60, 40, -50), arm_r(60, 40, -50)))
    H = dict(pose="stand", pel=[0, -120, -380], bones=B({"pelvis": [2, 0, 0], "spine_03": [4, 0, 0], "neck_01": [6, 0, 0], "head": [14, 0, 0], "bx_jaw": [30, 0, 0]}, arm_l(20, 40, -50), arm_r(20, 40, -50), tailm(-10, 0, .6)), feet=RISEF, lock=L3)
    R = dict(pose="stand", pel=[10, -20, -160], bones=B({"pelvis": [-4, 0, 0], "neck_01": [-16, 0, 0]}, arm_l(-10, 0, -40), arm_r(-10, 0, -40)), feet={"front_l": [310, -420, 240], "front_r": [-310, -420, 240], "back_l": [290, 480, 140], "back_r": [-290, 480, 140]}, lock=L3)
    keys = track_keys(s0, 2, [(s0, DK), (-9, W), (0, H), (2, H)]) + track_keys(4, s1, [(2, H), (12, R), (20, dict(pose="stand", pel=[0, 0, -80])), (s1, SK)], step=2)
    attack2("wu_rp", "Wake-up scooping rip: still crouched low, both bony arms scrape along the floor and scoop forward and up wide apart, claws raking through the opponent at chest height, jaws open.", "wu_rp", keys, H)

    # ---- pounces ----
    AIRS = dict(pose="stand", pel=[0, 0, 0], root=[0, 0, 350], bones=B({"pelvis": [-4, 0, 0], "neck_01": [-16, 0, 0]}, tailm(0, 0, .6)), feet=dict(AIR_FEET, back_l=[280, 640, 380], back_r=[-280, 640, 380]), lock=L3)
    STRETCH = {"back_l": [280, 1000, 250], "back_r": [-280, 1000, 250]}
    def air2(pel, bones, front=None):
        f = dict(AIR_FEET); f.update(STRETCH)
        if front:
            f.update(front)
        return dict(pose="stand", pel=pel, root=[0, 0, 350], bones=B({"pelvis": [-4, 0, 0], "neck_01": [-16, 0, 0]}, bones), feet=f, lock=L3)
    TUCK = {"front_l": [310, -380, 520], "front_r": [-310, -380, 520]}
    # po_rp: arched pounce bite: the body arches nose-up, jaw wide and high, both bony arms reaching forward and up.
    s0, s1 = span("po_rp")
    REACH = {"front_l": [310, -800, 320], "front_r": [-310, -800, 320]}
    W = air2([0, 30, 10], B({"pelvis": [-4, 0, 0], "neck_01": [-10, 0, 0], "head": [6, 0, 0], "bx_jaw": [10, 0, 0]}, arm_l(10, 0, -50), arm_r(10, 0, -50), tailm(-10, 0, .6)), TUCK)
    H = air2([0, -60, 30], B({"pelvis": [-10, 0, 0], "spine_02": [-6, 0, 0], "spine_03": [-6, 0, 0], "neck_01": [-24, 0, 0], "neck_02": [-8, 0, 0], "head": [-8, 0, 0], "bx_jaw": [36, 0, 0]}, arm_l(20, -10, -85), arm_r(20, -10, -85), tailm(-30, 0, .6)), dict(REACH, back_l=[280, 880, 280], back_r=[-280, 880, 280]))
    HS = dict(H, bones=B(H["bones"], {"bx_jaw": [4, 0, 0]}))
    keys = track_keys(s0, 2, [(s0, AIRS), (-6, W), (0, H), (2, HS)], ([(s0, AIRS), (0, H)], ARMF)) + track_keys(4, s1, [(2, HS), (14, AIRS)], step=2)
    attack2("po_rp", "Pounce bite: in the air the body arches back nose-up, the jaw gapes high, both bony arms reach forward and up, forepaws reaching and hind legs stretched out behind; the jaws snap shut.", "po_rp", keys, H)
    # po_rk: nose-down dive, both claws driving down in front, tail curled down under.
    s0, s1 = span("po_rk")
    W = air2([0, 40, 20], B({"pelvis": [-8, 0, 0], "neck_01": [-20, 0, 0]}, arm_l(0, 20, -60), arm_r(0, 20, -60), tailm(10, 0, .6)), TUCK)
    H = air2([0, -80, -10], B({"pelvis": [14, 0, 0], "spine_02": [6, 0, 0], "spine_03": [8, 0, 0], "neck_01": [-2, 0, 0], "head": [10, 0, 0]}, arm_l(75, 40, -60), arm_r(75, 40, -60), tailm(-60, 0, .3)), {"front_l": [310, -620, 300], "front_r": [-310, -620, 300]})
    keys = track_keys(s0, 3, [(s0, AIRS), (-6, W), (0, H), (3, H)], ([(s0, AIRS), (0, H)], ARMF)) + track_keys(5, s1, [(3, H), (16, AIRS)], step=2)
    attack2("po_rk", "Pounce dive claw: the body tips nose-down in the air, hind legs stretched behind, and both bony arms drive their claws down together in front, fully stretched on the hit; the tail curls down under the body.", "po_rk", keys, H)
    # po_lk: tail slam over the back with the arms tucked down at the sides.
    s0, s1 = span("po_lk")
    W = air2([0, 10, 0], B({"pelvis": [0, 0, 0], "neck_01": [-14, 0, 0]}, arm_l(-60, -40, -20), arm_r(-60, -40, -20), tail(30, 0, prof=TIP)))
    H = air2([0, -30, -10], B({"pelvis": [10, 0, 0], "spine_02": [6, 0, 0], "spine_03": [8, 0, 0], "neck_01": [10, 0, 0], "head": [20, 0, 0], "bx_jaw": [16, 0, 0]}, arm_l(-90, -40, 0), arm_r(-90, -40, 0), tail(172, 0, prof=TIP)))
    HF = dict(H, bones=B(H["bones"], tail(200, 0, prof=TIP)))
    R = air2([0, -10, 0], B({"pelvis": [2, 0, 0], "neck_01": [-10, 0, 0]}, arm_l(-40, -20, -20), arm_r(-40, -20, -20), tail(90, 0, prof=TIP)))
    keys = track_keys(s0, 3, [(s0, AIRS), (-7, W), (0, H), (3, HF)], ([(s0, AIRS), (0, H)], TAILF), ([(s0, AIRS), (0, H)], ARMF)) + track_keys(5, s1, [(3, HF), (11, R), (s1, AIRS)], ([(3, HF), (s1, AIRS)], TAILF), step=2)
    attack2("po_lk", "Pounce tail slam: in the air, hind legs stretched out behind, the body curls nose-down with both bony arms tucked down at the sides, and the tail club flips up over the back and smashes down in front of the head.", "po_lk", keys, H)

    # ss_rk: sidestep tail lash with the tail raised high so the club clears the body; arms stay folded.
    def ft(fl, fr, bl, br):
        return {"front_l": fl, "front_r": fr, "back_l": bl, "back_r": br}
    S = -320
    FB = ft([310, -400, 140], [-310, -400, 140], [280, 500, 80], [-280, 500, 80])
    R_UP = ft([310, -400, 140], [-310 + S // 2, -400, 360], [280, 500, 80], [-280 + S // 2, 500, 300])
    R_DN = ft([310, -400, 140], [-310 + S, -400, 140], [280, 500, 80], [-280 + S, 500, 80])
    L_UP = ft([310 + S // 2, -400, 300], [-310 + S, -400, 140], [280 + S // 2, 500, 250], [-280 + S, 500, 80])
    L_DN = ft([310 + S, -400, 140], [-310 + S, -400, 140], [280 + S, 500, 80], [-280 + S, 500, 80])
    L_HOME = ft([310, -400, 140], [-310 + S, -400, 140], [280, 500, 80], [-280 + S, 500, 80])
    def st(pel, fts, extra=None):
        return dict(pel=pel, feet=fts, bones=B({"neck_01": [-14, 0, 0]}, extra or {}))
    TW, TF = tailm(10, 15, .8), tailm(60, -185, .5)
    body = [(-16, SK), (-13, st([-70, 0, -75], R_UP, {"neck_01": [-14, 0, 6]})), (-10, st([-150, 0, -85], R_DN, {"neck_01": [-14, 0, 10]})),
            (-7, st([-240, -10, -90], L_UP, {"neck_01": [-14, 0, 8]})), (-4, st([-320, -20, -95], L_DN, {"neck_01": [-14, 0, 0], "head": [10, 0, -4]})),
            (0, st([-330, -30, -105], L_DN, {"pelvis": [0, 0, -2], "neck_01": [-14, 0, -16], "head": [10, 0, -8]})),
            (4, st([-330, -28, -105], L_DN, {"pelvis": [0, 0, -2], "neck_01": [-14, 0, -18], "head": [10, 0, -8]})),
            (11, st([-250, -5, -88], L_UP, None)), (14, st([-170, 0, -80], L_HOME, None)), (17, st([-80, 0, -72], R_UP, None)), (20, st([0, 0, -64], FB, None)), (25, SK)]
    tl_ = [(-16, SK), (-10, dict(SK, bones=TW)), (4, dict(SK, bones=TF)), (8, dict(SK, bones=tailm(50, -172, .5))), (16, dict(SK, bones=tailm(20, -90, .5))), (25, dict(SK, bones=tailm(0, 0, .6)))]
    TWIST = lambda z: {"spine_02": [0, 0, z], "spine_03": [0, 0, z]}
    tw = [(-16, SK), (-5, SK), (0, dict(SK, bones=TWIST(-6))), (4, dict(SK, bones=TWIST(-6))), (16, SK)]
    ar = [(-16, SK), (-9, dict(SK, bones=B(arm_l(20, 0, -40), arm_r(20, 0, -40)))), (0, dict(SK, bones=B(arm_l(60, 40, 0), arm_r(60, 40, 0)))),
          (4, dict(SK, bones=B(arm_l(60, 40, 0), arm_r(60, 40, 0)))), (18, SK)]
    over = ((tl_, TAILF), (ar, ARMF), (tw, lambda n: n in ("spine_02", "spine_03")))
    keys = track_keys(-16, 4, body, *over) + track_keys(6, 25, body, *over, step=2)
    H = track_state(0, body, *over)
    attack2("ss_rk", "Sidestep tail lash: it steps clearly out to its right, pair by pair, coiling the body and tucking the bony arms, then twists hard and lashes the tail high round its left side so the spiked club sweeps across well above the back, both arms flung out wide to the sides; then it steps back.", "ss_rk", keys, H)
    print("rework2 ok")


def gen_other():
    """Non-attack clips (movement, whiffs, defense, throw pair, reactions, getups, presentation)."""
    L3 = {"front_l": 0.3, "front_r": 0.3}
    DT = {"bx_tail_01": [22, 0, 0], "bx_tail_02": [6, 0, 6], "bx_tail_03": [0, 0, 10], "bx_tail_04": [-4, 0, 10], "bx_tail_05": [-6, 0, 10], "bx_tail_06": [-6, 0, 8], "bx_tail_07": [-4, 0, 6], "bx_tail_08": [-2, 0, 4], "bx_tail_09": [0, 0, 0], "bx_tail_10": [0, 0, 0], "bx_tail_club": [0, 0, 0]}
    def load(n):
        return json.loads((OUT / f"{n}.json").read_text())
    def keyat(n, at):
        for k in load(n)["keys"]:
            if k["at"] == at:
                return copy.deepcopy(k)
        if at == "active_end":  # per-frame keys: active_end is written as hit+N
            return keyat(n, tl(json.loads((MOVES / f"{n}.json").read_text())["frames"]["active"] - 1))
        raise KeyError(n + at)
    MIDT = {k: [round(BASE[i] * 0.4 + v[0] * 0.6, 1), 0, round(v[2] * 0.6, 1)] for i, (k, v) in enumerate(DT.items())}
    FALL_MID = dict(pel=[0, 60, -380], bones=B({"pelvis": [-6, 0, 0], "spine_03": [2, 0, 0], "neck_01": [-26, 0, 0], "head": [4, 0, 4], "bx_jaw": [24, 0, 0]}, arms(lu=[22, 0, -20], ll=[-25, 0, 0], ru=[22, 0, 20], rl=[-25, 0, 0]), MIDT), feet={"front_l": [340, -760, 320], "front_r": [-340, -720, 300], "back_l": [340, 380, 260], "back_r": [-340, 380, 240]}, lock=L3)

    # ---------------------------------------------------------------- movement ---
    write("idle_b", "Second idle: the head sinks low and sniffs the air, swings to one side, the tail curls slowly; the bony arms twitch. Loop.", {"frames": 72, "loop": True}, [
        K("start"),
        K("25%", pel=[0, 10, -90], bones=B({"spine_03": [8, 0, 2], "neck_01": [6, 0, 6], "neck_02": [6, 0, 4], "head": [16, 0, 4], "bx_jaw": [8, 0, 0]}, arms(ll=[-35, 0, 0], rl=[-20, 0, 0]), tail(6, 30, prof=EVEN))),
        K("50%", pel=[0, 0, -80], bones=B({"spine_03": [6, 0, 0], "neck_01": [0, 0, -8], "neck_02": [4, 0, -6], "head": [12, 0, -6], "bx_jaw": [4, 0, 0]}, tail(4, 0, prof=EVEN))),
        K("75%", pel=[0, -10, -70], bones=B({"spine_03": [4, 0, -2], "neck_01": [-10, 0, -4], "head": [10, 0, -2]}, arms(lu=[34, 0, 0], ll=[-35, 0, 0]), tail(2, -30, prof=EVEN))),
        K("end+1")])

    jl = load("jump")
    def jump_variant(name, drift, pitch, about):
        keys = copy.deepcopy(jl["keys"])
        for k in keys[1:-1]:
            b = k.setdefault("bones", {})
            b["pelvis"] = [b.get("pelvis", [0, 0, 0])[0] + pitch, 0, 0]
            b["neck_01"] = [b.get("neck_01", [-14, 0, 0])[0] - pitch, 0, 0]
        write(name, about, {"frames_from": "jump.airtime", "root_motion": {"arc": "jump", "drift": drift}}, keys)
    jump_variant("jump_fwd", 1, 6, "Forward jump: the arc of the core's jump with jump.vx forward; nose dips into the leap, legs tuck, then reach for the floor.")
    jump_variant("jump_back", -1, -8, "Back jump: the arc of the core's jump drifting back; it rears nose-up as it springs away, legs tuck, then lands.")

    ss = load("sidestep")
    write("sidestep_r", "Sidestep to its right (-X): the right pair steps out first, the left pair follows; body and head stay on the opponent. Root = the core's sidestep (fastest first); paws are world positions.",
          {"frames_from": "fighter.sidestep.frames", "root_motion": {"burst": "sidestep_r"}, "feet_space": "world"}, [mirror_key(k) for k in ss["keys"]])

    write("turn", "Turn (sides switch): the body coils to one side, the head whips across to find the opponent, the tail swings the other way; paws stay planted.", {"frames_from": "sim.TURN_FRAMES"}, [
        K("start"),
        K(5, pel=[20, 0, -80], bones=B({"pelvis": [0, 0, 5], "spine_03": [0, 0, 4], "neck_01": [-14, 0, 12], "head": [10, 0, 8]}, tail(0, -12, prof=EVEN))),
        K(9, pel=[-10, 0, -70], bones=B({"pelvis": [0, 0, -3], "neck_01": [-14, 0, -8], "head": [10, 0, -4]}, tail(0, 6, prof=EVEN))),
        K("end")])

    write("land", "Landing: the legs absorb the drop, the body sinks and the head bobs, then it settles into the stance.", {"frames_from": "sim.LAND_FRAMES"}, [
        K("start", pel=[0, 0, -70]),
        K(2, pel=[0, 0, -100]),
        K("end", pel=[0, 0, -90])])

    # ---------------------------------------------------------------- whiffs ---
    def whiff(name, move, about, over):
        a = keyat(move, "active_end"); a["at"] = "start"
        k2 = copy.deepcopy(a); k2["at"] = 6
        pm = list(k2.get("pelvis_mm", [0, 0, -60])); pm[1] -= over; pm[2] -= 30
        k2["pelvis_mm"] = pm
        k2.setdefault("bones", {})["neck_01"] = [k2["bones"].get("neck_01", [-14, 0, 0])[0] + 6, 0, 0]
        k3 = K("60%", pel=[0, pm[1] // 3, -100], bones={"neck_01": [-20, 0, 0], "head": [6, 0, 0]})
        rest = LIB["poses"]["stand"]["bones"]
        for n, v in k2["bones"].items():  # arms swing back only halfway by 60%, so a far-flung arm does not snap
            if ARMF(n) and n in rest:
                k3["bones"][n] = [round((v[i] + rest[n][i]) / 2, 1) for i in range(3)]
        write(name, about, {"frames_from": f"bestie.{move}.recovery"}, [a, k2, k3, K("end")])
    whiff("whiff_st_rp", "st_rp", "Whiffed arm thrust: the stab finds nothing, the momentum drags the body further forward and down, then it hauls itself back into the stance.", 60)
    whiff("whiff_st_rk", "st_rk", "Whiffed lunging bite: the jaws snap on air, the head overshoots low and the body stumbles forward before pulling back.", 70)
    whiff("whiff_ds_rp", "ds_rp", "Whiffed horn ram: the charge runs through empty space, head low, it skids and shakes its head before squaring up.", 60)
    whiff("whiff_power", "pw_rp", "Whiffed power smash: the claw slams into the floor, the beast is left overextended and slow to pull the arm free.", 50)

    # ---------------------------------------------------------------- defense ---
    bh = keyat("block", 8)
    gs = copy.deepcopy(bh); gs["at"] = "start"; gs["pelvis_mm"] = [0, 20, -80]
    g2 = copy.deepcopy(gs); g2["at"] = "50%"; g2["pelvis_mm"] = [0, 25, -92]; g2["bones"]["head"] = [17, 0, 0]
    ge = copy.deepcopy(gs); ge["at"] = "end+1"
    write("guard", "Holding guard standing: bony arms crossed in front of the head, head tucked; slow breathing. Loop.", {"frames": 40, "loop": True}, [gs, g2, ge])
    bc = keyat("block_crouch", "start")
    c2 = copy.deepcopy(bc); c2["at"] = "50%"; c2["pelvis_mm"] = [0, 40, -275]
    ce = copy.deepcopy(bc); ce["at"] = "end+1"
    write("guard_crouch", "Holding guard low from the prowl: arms planted down in front like a fence, head low behind them; slow breathing. Loop.", {"frames": 40, "loop": True}, [bc, c2, ce])

    g0 = copy.deepcopy(bh); g0["at"] = "start"
    write("guard_break", "Guard broken: the crossed arms are knocked apart and up, the head snaps back, it rocks back onto its haunches wide open, then staggers forward into the stance. Lasts GUARD_BREAK_FRAMES.", {"frames_from": "sim.GUARD_BREAK_FRAMES"}, [
        g0,
        K(6, pel=[0, 100, -120], bones=B({"pelvis": [-10, 0, 0], "spine_03": [-3, 0, 0], "neck_01": [-24, 0, 0], "neck_02": [-8, 0, 0], "head": [0, 0, 0], "bx_jaw": [30, 0, 0]}, arms(lu=[40, 0, 50], ll=[-55, 0, 25], lc=[-30, 0, 0], ru=[40, 0, -50], rl=[-55, 0, -25], rc=[-30, 0, 0]), tail(-4, 0)), feet=feet(front_l=[310, -400, 230], front_r=[-310, -400, 230]), lock=L3),
        K(14, pel=[0, 140, -150], bones=B({"pelvis": [-16, 0, 0], "spine_03": [-6, 0, 0], "neck_01": [-30, 0, 6], "head": [-10, 0, 6], "bx_jaw": [24, 0, 0]}, arms(lu=[-46, 0, 62], ll=[-34, 0, 24], ru=[-46, 0, -62], rl=[-34, 0, -24]), tail(-10, 0)), feet=feet(front_l=[310, -400, 260], front_r=[-310, -400, 260]), lock=L3),
        K(22, pel=[0, 40, -120], bones=B({"pelvis": [-4, 0, 0], "neck_01": [-20, 0, -6], "head": [6, 0, -4], "bx_jaw": [10, 0, 0]}, arms(lu=[10, 0, 20], ru=[10, 0, -20]))),
        K(30, pel=[0, 0, -80]),
        K("end")])

    # ---------------------------------------------------------------- throw pair ---
    mh = keyat("maul", "hit"); mh["at"] = "start"
    def maul_k(at, pel, head_z, jaw, neck_y=0, ex=None):
        b = {"pelvis": [6, 0, 0], "spine_03": [14, 0, -head_z // 3], "neck_01": [10, 0, 0], "neck_02": [4, neck_y, head_z], "head": [6, neck_y, head_z], "bx_jaw": [jaw, 0, 0],
             **MAUL_GRIP}
        if ex: b.update(ex)
        return K(at, pel=pel, bones=b)
    write("throw_hit", "Landed maul (thrower, paired with the victim's thrown): the jaws clamp on, it lifts and shakes the opponent side to side, then wrenches its head round to the right and flings them down, and rises back into the stance. The victim stands 860 mm in front (push_front of both + 80 mm). THROW_PAIR_FRAMES long.",
          {"frames_from": "sim.THROW_PAIR_FRAMES"}, [
        mh,
        maul_k(6, [0, -180, -200], 0, 4, ex={"neck_01": [0, 0, 0]}),
        maul_k(12, [10, -150, -170], 14, 4, 4, ex={"neck_01": [-8, 0, 0]}),
        maul_k(18, [-10, -150, -170], -14, 4, -4, ex={"neck_01": [-8, 0, 0]}),
        maul_k(24, [10, -150, -170], 14, 4, 4, ex={"neck_01": [-8, 0, 0]}),
        maul_k(32, [-20, -160, -190], -26, 6, -6, ex={"neck_01": [-4, 0, -14]}),
        maul_k(38, [20, -120, -170], 26, 34, 6, ex={"neck_01": [0, 0, 18]}),
        K(46, pel=[0, -40, -100], bones=B({"neck_01": [-16, 0, 6], "head": [8, 0, 4], "bx_jaw": [16, 0, 0]}, arms(lu=[14, 0, -20], ll=[-55, 0, 0], ru=[22, 0, 35], rl=[-60, 0, 0]))),
        K("end")])

    write("thrown", "Thrown by the opponent (victim, paired with the thrower's throw_hit at 860 mm): seized by the head, the front is yanked down and to the side while it struggles (break window), then it is heaved over onto its flank and slammed down, ending in the down pose. THROW_PAIR_FRAMES long.",
          {"frames_from": "sim.THROW_PAIR_FRAMES"}, [
        K("start"),
        K(5, pel=[0, -50, -120], bones=B({"pelvis": [3, 0, 0], "spine_03": [8, 0, 0], "neck_01": [4, 0, 0], "neck_02": [6, 0, 0], "head": [10, 0, 0], "bx_jaw": [28, 0, 0]}, arms(lu=[45, 0, 12], ll=[-36, 0, 0], ru=[45, 0, -12], rl=[-36, 0, 0])), feet=feet(front_l=[310, -400, 160], front_r=[-310, -400, 160])),
        K(10, pel=[30, -70, -160], bones=B({"pelvis": [4, 0, 6], "spine_03": [12, 0, 8], "neck_01": [20, 0, 16], "neck_02": [10, 0, 10], "head": [10, 0, 8], "bx_jaw": [30, 0, 0]}, arms(lu=[62, 0, 26], ll=[-52, 0, 0], ru=[52, 0, -26], rl=[-46, 0, 0]), tail(10, -18, prof=EVEN))),
        K(16, pel=[-30, -70, -160], bones=B({"pelvis": [4, 0, -6], "spine_03": [12, 0, -8], "neck_01": [20, 0, -16], "neck_02": [10, 0, -10], "head": [10, 0, -8], "bx_jaw": [30, 0, 0]}, arms(lu=[52, 0, 26], ll=[-46, 0, 0], ru=[62, 0, -26], rl=[-52, 0, 0]), tail(10, 18, prof=EVEN))),
        K(20, pel=[0, -80, -170], bones=B({"pelvis": [6, 0, 0], "spine_03": [12, 0, 0], "neck_01": [22, 0, 0], "neck_02": [10, 0, 0], "head": [10, 0, 0], "bx_jaw": [30, 0, 0]}, arms(lu=[56, 0, 20], ll=[-50, 0, 0], ru=[56, 0, -20], rl=[-50, 0, 0]))),
        K(28, pel=[80, 40, -60], bones=B({"pelvis": [-14, 0, 10], "spine_02": [-6, 0, 8], "spine_03": [-8, 0, 8], "neck_01": [-20, 0, 14], "head": [-2, 0, 8], "bx_jaw": [34, 0, 0]}, arms(lu=[20, 0, -30], ll=[-50, 0, 0], ru=[20, 0, 30], rl=[-50, 0, 0]), tail(-10, 40, prof=EVEN)), feet={"front_l": [340, -560, 420], "front_r": [-340, -560, 420], "back_l": [340, 420, 220], "back_r": [-340, 420, 220]}, lock=L3),
        K(36, **FALL_MID),
        K(42, pose="down", pel=[0, 60, -520], bones=B(DOWN, {"neck_01": [-16, 0, 0], "head": [10, 0, 4]})),
        K(46, pose="down"),
        K("end", pose="down")])

    # ---------------------------------------------------------------- reactions ---
    write("hit_high_heavy", "Heavy high hit: the head is snapped up and back, the jaw gapes, the forelegs lift off and it rocks back on its haunches before dropping back into the stance.", {"frames": 24}, [
        K("start"),
        K(4, pel=[0, 70, -95], bones=B({"pelvis": [-9, 0, 0], "spine_03": [-2, 0, 0], "neck_01": [-30, 0, 0], "neck_02": [-14, 0, 0], "head": [-12, 0, 0], "bx_jaw": [32, 0, 0]}, arms(lu=[16, 0, 10], ru=[16, 0, -10])), feet=feet(front_l=[310, -400, 220], front_r=[-310, -400, 220]), lock=L3),
        K(10, pel=[0, 110, -120], bones=B({"pelvis": [-14, 0, 0], "neck_01": [-30, 0, 4], "neck_02": [-12, 0, 0], "head": [-8, 0, 4], "bx_jaw": [20, 0, 0]}, arms(lu=[8, 0, 16], ru=[8, 0, -16])), feet=feet(front_l=[310, -400, 240], front_r=[-310, -400, 240]), lock=L3),
        K(18, pel=[0, 30, -90], bones={"neck_01": [-18, 0, 0]}),
        K("end")])
    write("hit_mid_light", "Light body hit: a short flinch, the trunk caves in a little and the head ducks, then it squares up again.", {"frames": 20}, [
        K("start"),
        K(3, pel=[0, 40, -90], bones={"pelvis": [-4, 0, 0], "spine_02": [6, 0, 0], "spine_03": [6, 0, 0], "neck_01": [-6, 0, 0], "head": [14, 0, 0], "bx_jaw": [12, 0, 0]}),
        K(8, pel=[0, 30, -90], bones={"pelvis": [-3, 0, 0], "spine_02": [5, 0, 0], "spine_03": [8, 0, 0], "neck_01": [-8, 0, 0], "head": [12, 0, 0]}),
        K("end")])
    write("hit_low_heavy", "Heavy low hit: both forelegs are knocked from under it, the chest drops toward the floor and the head jerks down, then it pushes back up.", {"frames": 22}, [
        K("start"),
        K(3, pel=[0, 20, -140], bones={"pelvis": [4, 0, 0], "spine_03": [8, 0, 0], "neck_01": [-6, 0, 0], "head": [14, 0, 0], "bx_jaw": [22, 0, 0]}),
        K(8, pel=[0, 30, -220], bones=B({"pelvis": [8, 0, 0], "spine_03": [14, 0, 0], "neck_01": [6, 0, 0], "head": [20, 0, 0], "bx_jaw": [26, 0, 0]}, arms(lu=[50, 0, -20], ru=[50, 0, 20])), feet=feet(front_l=[330, -400, 230], front_r=[-330, -400, 230]), lock=L3),
        K(15, pel=[0, 20, -150], bones={"pelvis": [4, 0, 0], "spine_03": [8, 0, 0], "head": [12, 0, 0]}),
        K("end")])
    side = K(5, pel=[-50, 20, -100], bones=B({"pelvis": [0, 0, 3], "spine_02": [0, 0, 3], "spine_03": [0, 0, 3], "neck_01": [-14, 0, 20], "neck_02": [-6, 0, 10], "head": [6, 0, 10], "bx_jaw": [22, 0, 0]}, arms(lu=[40, 0, -20], ru=[20, 0, -10]), tail(4, -30, prof=EVEN)))
    side2 = K(11, pel=[-35, 20, -95], bones=B({"pelvis": [0, 0, 2], "spine_03": [0, 0, 2], "neck_01": [-14, 0, 14], "head": [6, 0, 8], "bx_jaw": [10, 0, 0]}, tail(2, -24, prof=EVEN)))
    write("hit_side_l", "Hit on its left side: the body bends away to the right, the head is knocked round, the left arm flinches across; it recovers.", {"frames": 20}, [K("start"), side, side2, K("end")])
    write("hit_side_r", "Hit on its right side: the body bends away to the left, the head is knocked round, the right arm flinches across; it recovers.", {"frames": 20}, [K("start"), mirror_key(side), mirror_key(side2), K("end")])
    write("hit_air", "Hit while airborne (juggled): the body jackknifes, legs splay and the head snaps; it stays up in the air (the core flies it).", {"frames": 24}, [
        K("start", root=[0, 0, 300], feet=AIR_FEET, lock=L3, bones=B({"pelvis": [-10, 0, 0], "neck_01": [-20, 0, 0]}, arms(lu=[10, 0, -10], ru=[10, 0, 10]))),
        K(4, root=[0, 30, 320], pel=[0, 20, -20], bones=B({"pelvis": [-20, 0, 0], "spine_03": [-8, 0, 0], "neck_01": [-25, 0, 0], "head": [-8, 0, 0], "bx_jaw": [30, 0, 0]}, arms(lu=[5, 0, -20], ru=[5, 0, 20])), feet={"front_l": [330, -560, 260], "front_r": [-330, -520, 240], "back_l": [300, 600, 260], "back_r": [-300, 620, 240]}, lock=L3),
        K(14, root=[0, 50, 330], pel=[0, 20, -10], bones=B({"pelvis": [-24, 0, 0], "spine_03": [-10, 0, 0], "neck_01": [-30, 0, 6], "head": [-10, 0, 6], "bx_jaw": [24, 0, 0]}, arms(lu=[-15, 0, -30], ll=[-40, 0, 0], ru=[-15, 0, 30], rl=[-40, 0, 0])), feet={"front_l": [330, -580, 240], "front_r": [-330, -540, 220], "back_l": [300, 620, 240], "back_r": [-300, 640, 220]}, lock=L3),
        K("end", root=[0, 60, 330], pel=[0, 20, -10], bones=B({"pelvis": [-22, 0, 0], "spine_03": [-10, 0, 0], "neck_01": [-28, 0, 8], "head": [-8, 0, 8], "bx_jaw": [20, 0, 0]}, arms(lu=[-15, 0, -30], ll=[-40, 0, 0], ru=[-15, 0, 30], rl=[-40, 0, 0])), feet={"front_l": [330, -580, 240], "front_r": [-330, -540, 220], "back_l": [300, 620, 240], "back_r": [-300, 640, 220]}, lock=L3)])

    AIRSTART = K("start", root=[0, 0, 260], feet=AIR_FEET, lock=L3, bones=B({"pelvis": [-14, 0, 0], "neck_01": [-24, 0, 0]}, arms(lu=[-30, 0, -30], ru=[-30, 0, 30])))
    write("fall_back", "Falling back-first out of the air: the hindquarters hit the floor first, the front tips over after, legs splay and it lands flat in the down pose.", {"frames": 30}, [
        AIRSTART,
        K(8, root=[0, 60, 120], pel=[0, 40, -80], bones=B({"pelvis": [-20, 0, 0], "spine_03": [-6, 0, 0], "neck_01": [-30, 0, 0], "head": [-10, 0, 0], "bx_jaw": [24, 0, 0]}, arms(lu=[-40, 0, -30], ru=[-40, 0, 30])), feet={"front_l": [330, -500, 380], "front_r": [-330, -500, 380], "back_l": [320, 420, 200], "back_r": [-320, 420, 200]}, lock=L3),
        K(15, root=[0, 60, 0], pel=[0, 80, -400], bones=B({"pelvis": [-14, 0, 0], "neck_01": [-30, 0, 0], "head": [-4, 0, 0], "bx_jaw": [20, 0, 0]}, arms(lu=[22, 0, -20], ll=[-25, 0, 0], ru=[22, 0, 20], rl=[-25, 0, 0])), feet={"front_l": [340, -760, 340], "front_r": [-340, -760, 340], "back_l": [360, 300, 140], "back_r": [-360, 300, 140]}, lock=L3),
        K(21, root=[0, 60, 0], pose="down", pel=[0, 60, -540]),
        K(25, root=[0, 60, 0], pose="down", pel=[0, 60, -500]),
        K("end", root=[0, 60, 0], pose="down")])
    write("fall_face", "Falling face-first out of the air: the head and forelegs hit first, the chin skids, the hindquarters drop after into the down pose.", {"frames": 30}, [
        AIRSTART,
        K(8, root=[0, -40, 120], pel=[0, -20, -80], bones=B({"pelvis": [10, 0, 0], "spine_03": [8, 0, 0], "neck_01": [10, 0, 0], "head": [16, 0, 0], "bx_jaw": [20, 0, 0]}, arms(lu=[50, 0, -30], ru=[50, 0, 30])), feet={"front_l": [330, -560, 200], "front_r": [-330, -560, 200], "back_l": [320, 420, 380], "back_r": [-320, 420, 380]}, lock=L3),
        K(15, root=[0, -40, 0], pel=[0, 20, -420], bones=B({"pelvis": [6, 0, 0], "neck_01": [6, 0, 0], "neck_02": [10, 0, 0], "head": [24, 0, 0], "bx_jaw": [24, 0, 0]}, arms(lu=[70, 0, -30], ll=[-50, 0, 0], ru=[70, 0, 30], rl=[-50, 0, 0])), feet={"front_l": [360, -1000, 160], "front_r": [-360, -1000, 160], "back_l": [360, 320, 300], "back_r": [-360, 320, 300]}, lock=L3),
        K(21, root=[0, -40, 0], pose="down", pel=[0, 40, -540], bones=B(DOWN, {"neck_01": [0, 0, 0], "head": [26, 0, 4]})),
        K(25, root=[0, -40, 0], pose="down", pel=[0, 60, -520], bones=B(DOWN, {"neck_01": [-4, 0, 0], "head": [22, 0, 4]})),
        K("end", root=[0, -40, 0], pose="down", bones=B(DOWN, {"neck_01": [-4, 0, 0], "head": [22, 0, 4]}))])

    def collapse(name, about, frames_src, shake, crumple_at, down_at):
        write(name, about, frames_src, [
            K("start"),
            K(5, **shake),
            K(crumple_at, pel=[0, 40, -280], bones=B({"pelvis": [2, 0, 0], "spine_03": [10, 0, 0], "neck_01": [10, 0, 0], "neck_02": [10, 0, 0], "head": [20, 0, 0], "bx_jaw": [26, 0, 0]}, arms(lu=[60, 0, -30], ll=[-70, 0, 0], ru=[60, 0, 30], rl=[-70, 0, 0]), tail(-10, 0)), feet=feet(front_l=[330, -400, 230], front_r=[-330, -400, 230]), lock=L3),
            K(down_at - 6, **FALL_MID),
            K(down_at, pose="down", pel=[0, 60, -540], bones=B(DOWN, {"neck_01": [-4, 0, 0], "head": [22, 0, 6], "bx_jaw": [24, 0, 0]})),
            K(down_at + 4, pose="down", pel=[0, 60, -510], bones=B(DOWN, {"neck_01": [-6, 0, 0], "head": [20, 0, 6], "bx_jaw": [20, 0, 0]})),
            K("end", pose="down")])
    collapse("crumple", "Crumple after a heavy hit: it freezes, the legs tremble and give way one pair after the other, the head droops and the body folds slowly onto its belly (the core's FS_CRUMPLE, then down). Lasts CRUMPLE_FRAMES.",
             {"frames_from": "sim.CRUMPLE_FRAMES"}, dict(pel=[0, 30, -110], bones=B({"pelvis": [-6, 0, 0], "neck_01": [-24, 0, 0], "head": [10, 0, 0], "bx_jaw": [30, 0, 0]}, arms(lu=[40, 0, -10], ru=[40, 0, 10]))), 18, 34)
    collapse("power_victim", "Victim of the power move (cinematic): the blow drives the head and chest down, the body shudders through the long hit stop, then collapses flat in a heap. Lasts CRUMPLE_FRAMES.",
             {"frames_from": "sim.CRUMPLE_FRAMES"}, dict(pel=[0, 40, -160], bones=B({"pelvis": [5, 0, 0], "spine_03": [10, 0, 0], "neck_01": [6, 0, 0], "neck_02": [6, 0, 0], "head": [16, 0, 0], "bx_jaw": [30, 0, 0]}, arms(lu=[10, 0, 30], ll=[-35, 0, 0], ru=[10, 0, -30], rl=[-35, 0, 0]), tail(15, 0)), feet=feet(front_l=[340, -400, 200], front_r=[-340, -400, 200]), lock=L3), 14, 30)
    write("wall", "Splatted against a wall: slammed backwards, the hindquarters jam up against the wall and the front rears, arms flung wide; it hangs there stunned, then slides down to the floor. Lasts WALL_STUN.", {"frames_from": "sim.WALL_STUN"}, [
        K("start"),
        K(4, pel=[0, 120, -70], bones=B({"pelvis": [-12, 0, 0], "spine_02": [-3, 0, 0], "spine_03": [-4, 0, 0], "neck_01": [-24, 0, 0], "neck_02": [-6, 0, 0], "head": [2, 0, 0], "bx_jaw": [34, 0, 0]}, arms(lu=[20, 0, 18], ll=[-30, 0, 8], ru=[20, 0, -18], rl=[-30, 0, -8]), tail(15, 0)), feet=feet(front_l=[310, -400, 300], front_r=[-310, -400, 300]), lock=L3),
        K(12, pel=[0, 170, -80], bones=B({"pelvis": [-20, 0, 0], "spine_03": [-8, 0, 0], "neck_01": [-30, 0, 6], "head": [-4, 0, 8], "bx_jaw": [26, 0, 0]}, arms(lu=[5, 0, 35], ll=[-36, 0, 15], ru=[5, 0, -35], rl=[-36, 0, -15]), tail(25, 0)), feet=feet(front_l=[310, -400, 320], front_r=[-310, -400, 320]), lock=L3),
        K(19, **FALL_MID),
        K(24, pose="down", pel=[0, 60, -520]),
        K("end", pose="down")])
    write("trip", "Swept off its feet: the hind legs are cut out, the rear drops hard, the front follows and it sprawls on its belly in the down pose.", {"frames": 30}, [
        K("start"),
        K(4, pel=[0, 60, -200], bones=B({"pelvis": [-12, 0, 0], "neck_01": [-28, 0, 0], "head": [-6, 0, 0], "bx_jaw": [26, 0, 0]}, tail(30, 0)), feet=feet(back_l=[300, 500, 200], back_r=[-300, 500, 200])),
        K(10, pel=[0, 80, -360], bones=B({"pelvis": [-10, 0, 0], "neck_01": [-30, 0, 0], "head": [-4, 0, 0], "bx_jaw": [24, 0, 0]}, arms(lu=[30, 0, -30], ru=[30, 0, 30]), tail(6, 0)), feet={"front_l": [320, -440, 200], "front_r": [-320, -440, 200], "back_l": [360, 320, 230], "back_r": [-360, 320, 230]}, lock=L3),
        K(17, **FALL_MID),
        K(22, pose="down", pel=[0, 60, -540]),
        K(26, pose="down", pel=[0, 60, -510]),
        K("end", pose="down")])
    write("down_hit", "Hit while lying down (ground hit): the body bounces off the floor, the head and tail jerk, then it lies flat again.", {"frames": 16}, [
        K("start", pose="down"),
        K(3, pose="down", pel=[0, 60, -575], bones=B(DOWN, {"spine_03": [4, 0, 0], "neck_01": [-18, 0, 0], "head": [10, 0, 0], "bx_jaw": [30, 0, 0]})),
        K(7, pose="down", pel=[0, 60, -470], bones=B(DOWN, {"neck_01": [-16, 0, 0], "head": [12, 0, 4], "bx_jaw": [24, 0, 0]})),
        K(11, pose="down", pel=[0, 60, -545]),
        K("end", pose="down")])
    ko = load("ko")["keys"]
    kf = copy.deepcopy(ko[:3])
    write("ko_face", "KO face-down: the legs fold forward, the chin hits the floor, the forelegs and bony arms splay out in front and it lies still with the head flat. Lasts ROUND_PAUSE.", {"frames_from": "sim.ROUND_PAUSE"}, kf + [
        K(16, pose="down", pel=[0, 60, -545], bones=B(DOWN, {"pelvis": [-4, 0, 0], "neck_01": [6, 0, 0], "neck_02": [10, 0, 0], "head": [26, 0, 0], "bx_jaw": [20, 0, 0]})),
        K(20, pose="down", pel=[0, 60, -525], bones=B(DOWN, {"pelvis": [-4, 0, 0], "neck_01": [4, 0, 0], "neck_02": [10, 0, 0], "head": [24, 0, 0], "bx_jaw": [16, 0, 0]})),
        K(26, pose="down", pel=[0, 60, -545], bones=B(DOWN, {"pelvis": [-4, 0, 0], "neck_01": [6, 0, 0], "neck_02": [12, 0, 0], "head": [28, 0, 6], "bx_jaw": [22, 0, 0], "bx_arm_upper_l": [10, 0, -40], "bx_arm_upper_r": [10, 0, 40]})),
        K("end", pose="down", pel=[0, 60, -545], bones=B(DOWN, {"pelvis": [-4, 0, 0], "neck_01": [6, 0, 0], "neck_02": [12, 0, 0], "head": [28, 0, 8], "bx_jaw": [26, 0, 0], "bx_arm_upper_l": [10, 0, -40], "bx_arm_upper_r": [10, 0, 40]}))])

    # ---------------------------------------------------------------- getup ---
    gu = load("getup")["keys"]
    g_side = copy.deepcopy(gu)
    g_side[0] = K("start", pose="down", pel=[0, 60, -555], bones=B(DOWN, {"neck_01": [-10, 0, 18], "head": [16, 0, 14]}, tail(0, 40, prof=EVEN)))
    g_side[1]["pelvis_mm"] = [0, 60, -500]
    g_side[2]["pelvis_mm"] = [20, 40, -380]; g_side[2]["bones"]["neck_01"] = [-24, 0, 10]
    write("getup_side", "Get up from lying on its side: it rolls over onto its belly, gathers the legs on one side first and pushes up into the stance. Lasts GETUP_FRAMES.", {"frames_from": "sim.GETUP_FRAMES"}, g_side)
    g_face = copy.deepcopy(gu)
    g_face[0] = K("start", pose="down", pel=[0, 60, -545], bones=B(DOWN, {"pelvis": [-4, 0, 0], "neck_01": [6, 0, 0], "neck_02": [12, 0, 0], "head": [28, 0, 8], "bx_jaw": [26, 0, 0], "bx_arm_upper_l": [10, 0, -40], "bx_arm_upper_r": [10, 0, 40]}))
    g_face[1]["bones"]["neck_01"] = [0, 0, 0]; g_face[1]["bones"]["head"] = [24, 0, 4]
    write("getup_face", "Get up from face-down: the head lifts off the floor first, the forelegs shove the chest up, then the hind legs and it shakes into the stance. Lasts GETUP_FRAMES.", {"frames_from": "sim.GETUP_FRAMES"}, g_face)

    gr = load("getup_roll")["keys"]
    spec = importlib.util.spec_from_file_location("ct", ROOT / "Tools/pipeline/clip_timing.py")
    ct = importlib.util.module_from_spec(spec); spec.loader.exec_module(ct)
    rt = ct.root_total("bestie", {"frames_from": "sim.ROLL_FRAMES", "root_motion": {"burst": "roll_fwd"}})
    D = rt[1]  # negative: forward
    fwd = [
        K("start", pose="down"),
        K(4, pose="down", pel=[0, 20, -460], bones=B(DOWN, {"neck_01": [-20, 0, 0], "head": [12, 0, 0]}), feet={"front_l": [360, -1050 + D * 0.15, 250], "front_r": [-360, -1050 + D * 0.15, 250], "back_l": [380, 250, 120], "back_r": [-380, 250, 120]}, lock=L3),
        K(9, pel=[0, -40, -300], bones=B({"pelvis": [4, 0, 0], "spine_03": [6, 0, 0], "neck_01": [-10, 0, 0], "head": [12, 0, 0]}, arms(lu=[25, 0, -20], ll=[-30, 0, 0], ru=[25, 0, 20], rl=[-30, 0, 0]), {k: [round(v[0] / 2 + BASE[i] / 2, 1), 0, v[2] / 2] for i, (k, v) in enumerate(DT.items())}), feet={"front_l": [340, -400 + D, 320], "front_r": [-340, -400 + D, 320], "back_l": [320, 250, 300], "back_r": [-320, 250, 300]}, lock=L3),
        K(14, pel=[0, -20, -140], bones={"neck_01": [-16, 0, 0]}, feet={"front_l": [310, -400 + D, 140], "front_r": [-310, -400 + D, 140], "back_l": [280, 500 + D, 300], "back_r": [-280, 500 + D, 300]}),
        K(18, feet={"front_l": [310, -400 + D, 140], "front_r": [-310, -400 + D, 140], "back_l": [280, 500 + D, 80], "back_r": [-280, 500 + D, 80]}),
        K("end", feet={"front_l": [310, -400 + D, 140], "front_r": [-310, -400 + D, 140], "back_l": [280, 500 + D, 80], "back_r": [-280, 500 + D, 80]})]
    for k in fwd:
        if "feet" in k:
            k["feet"] = {a: [round(x) for x in v] for a, v in k["feet"].items()}
    write("getup_roll_fwd", "Forward roll out of the down pose: it scrambles forwards and up, forepaws re-planting a roll's distance ahead, the hind legs following. Root = the core's roll forwards (ROLL_MM in ROLL_FRAMES, fastest first); paws are world positions.",
          {"frames_from": "sim.ROLL_FRAMES", "root_motion": {"burst": "roll_fwd"}, "feet_space": "world"}, fwd)

    # ---------------------------------------------------------------- presentation ---
    REAR = {"front_l": [320, -460, 520], "front_r": [-320, -460, 520]}
    SPREAD = arms(lu=[-60, 0, 50], ll=[-30, 0, 20], lc=[-20, 0, 0], ru=[-60, 0, -50], rl=[-30, 0, -20], rc=[-20, 0, 0])
    write("intro_b", "Second intro: it drops from above onto all fours, the tail club slams the floor beside it, then it lowers its head and hisses with the jaw open.", {"frames": 90}, [
        K("start", root=[0, 0, 300], feet=AIR_FEET, lock=L3, bones={"pelvis": [-6, 0, 0], "neck_01": [-20, 0, 0]}),
        K(10, root=[0, 0, 0], pel=[0, 0, -200], bones=B({"pelvis": [2, 0, 0], "neck_01": [-6, 0, 0], "head": [14, 0, 0]}, arms(lu=[50, 0, -20], ru=[50, 0, 20]))),
        K(22, root=[0, 0, 0], pel=[0, 0, -90], bones=B({"neck_01": [-14, 0, 0]}, tail(60, 0, prof=TIP))),
        K(34, root=[0, 0, 0], pel=[0, 0, -100], bones=B({"neck_01": [-10, 0, 0]}, tail(-24, 30, prof=TIP))),
        K(48, root=[0, 0, 0], pel=[0, -40, -160], bones=B({"spine_03": [8, 0, 0], "neck_01": [8, 0, 0], "neck_02": [6, 0, 0], "head": [10, 0, 0], "bx_jaw": [36, 0, 0]}, arms(lu=[70, 0, -40], ll=[-50, 0, 0], ru=[70, 0, 40], rl=[-50, 0, 0]), tail(-10, 20, prof=TIP))),
        K(66, root=[0, 0, 0], pel=[0, -40, -160], bones=B({"spine_03": [8, 0, 0], "neck_01": [8, 0, 4], "neck_02": [6, 0, 4], "head": [10, 0, 4], "bx_jaw": [32, 0, 0]}, arms(lu=[70, 0, -40], ll=[-50, 0, 0], ru=[70, 0, 40], rl=[-50, 0, 0]), tail(-10, 0, prof=TIP))),
        K(80, root=[0, 0, 0], pel=[0, 0, -80], bones={"neck_01": [-16, 0, 0]}),
        K("end", root=[0, 0, 0])])
    write("win_b", "Second win: it stalks a slow circle-step in place, lashes the tail high, and rears to slam both forepaws down with a snarl.", {"frames": 120}, [
        K("start"),
        K(20, pel=[0, 0, -90], bones=B({"neck_01": [-10, 0, 14], "head": [10, 0, 8]}, tail(30, -40, prof=EVEN))),
        K(40, pel=[0, 0, -90], bones=B({"neck_01": [-10, 0, -14], "head": [10, 0, -8]}, tail(30, 40, prof=EVEN))),
        K(58, pel=[0, 80, -100], bones=B({"pelvis": [-20, 0, 0], "spine_02": [-10, 0, 0], "spine_03": [-12, 0, 0], "neck_01": [-28, 0, 0], "neck_02": [-14, 0, 0], "head": [-10, 0, 0], "bx_jaw": [30, 0, 0]}, SPREAD, tail(20, 0)), feet=feet(**REAR), lock=L3),
        K(72, pel=[0, 80, -100], bones=B({"pelvis": [-20, 0, 0], "spine_02": [-10, 0, 0], "spine_03": [-12, 0, 0], "neck_01": [-28, 0, 0], "neck_02": [-14, 0, 0], "head": [-10, 0, 0], "bx_jaw": [36, 0, 0]}, SPREAD, tail(20, 0)), feet=feet(**REAR), lock=L3),
        K(86, pel=[0, -40, -200], bones=B({"pelvis": [6, 0, 0], "spine_03": [8, 0, 0], "neck_01": [6, 0, 0], "head": [14, 0, 0], "bx_jaw": [30, 0, 0]}, arms(lu=[20, 0, -10], ru=[20, 0, 10]))),
        K(100, pel=[0, -20, -150], bones=B({"neck_01": [0, 0, 0], "head": [12, 0, 0], "bx_jaw": [20, 0, 0]}, arms(lu=[60, 0, -40], ru=[60, 0, 40]))),
        K("end")])
    write("lose", "Defeat: it sinks to its belly, the head drops onto the forepaws, the arms fold and the tail curls round the body.", {"frames": 120}, [
        K("start"),
        K(24, pel=[0, 40, -200], bones=B({"neck_01": [0, 0, 0], "head": [16, 0, 0]}, arms(lu=[50, 0, -20], ll=[-50, 0, 0], ru=[50, 0, 20], rl=[-50, 0, 0])), feet=feet(front_l=[320, -460, 200], front_r=[-320, -460, 200]), lock=L3),
        K(50, **FALL_MID),
        K(66, pose="down", pel=[0, 60, -540], bones=B(DOWN, {"neck_01": [-2, 0, 0], "head": [24, 0, 4]}, tail(10, 60, prof=EVEN))),
        K(100, pose="down", pel=[0, 60, -545], bones=B(DOWN, {"neck_01": [2, 0, 0], "head": [26, 0, 6], "bx_jaw": [4, 0, 0]}, tail(10, 90, prof=EVEN))),
        K("end", pose="down", pel=[0, 60, -545], bones=B(DOWN, {"neck_01": [2, 0, 0], "head": [26, 0, 6], "bx_jaw": [4, 0, 0]}, tail(10, 90, prof=EVEN)))])
    write("select", "Character select: it stands tall, the head turns toward the camera side with a low growl, jaw working, tail swaying. Loop.", {"frames": 60, "loop": True}, [
        K("start", pel=[0, 0, -40], bones={"neck_01": [-22, 0, 16], "head": [4, 0, 10]}),
        K("50%", pel=[0, 0, -55], bones=B({"neck_01": [-22, 0, 20], "head": [4, 0, 14], "bx_jaw": [16, 0, 0]}, tail(6, 30, prof=EVEN))),
        K("end+1", pel=[0, 0, -40], bones={"neck_01": [-22, 0, 16], "head": [4, 0, 10]})])
    write("select_b", "Character select, chosen: it crouches into the prowl and flexes both bony arms out to the sides, jaws open. Loop.", {"frames": 60, "loop": True}, [
        K("start", pose="prowl", bones=B({"head": [10, 0, 0], "bx_jaw": [20, 0, 0]}, arms(lu=[20, 0, -60], ll=[-40, 0, 0], ru=[20, 0, 60], rl=[-40, 0, 0]))),
        K("50%", pose="prowl", pel=[0, 20, -280], bones=B({"head": [14, 0, 0], "bx_jaw": [32, 0, 0]}, arms(lu=[14, 0, -70], ll=[-50, 0, 0], ru=[14, 0, 70], rl=[-50, 0, 0]), tail(10, 0))),
        K("end+1", pose="prowl", bones=B({"head": [10, 0, 0], "bx_jaw": [20, 0, 0]}, arms(lu=[20, 0, -60], ll=[-40, 0, 0], ru=[20, 0, 60], rl=[-40, 0, 0])))])
    write("taunt", "Taunt: it lowers its head and beckons with one bony claw, clicks the jaw twice, and thumps the tail club on the floor.", {"frames": 60}, [
        K("start"),
        K(10, pel=[0, -20, -100], bones=B({"neck_01": [2, 0, 0], "head": [10, 0, 0]}, arms(ru=[80, 0, 10], rl=[-60, 0, 0], rc=[-30, 0, 0]))),
        K(18, pel=[0, -20, -100], bones=B({"neck_01": [2, 0, 0], "head": [10, 0, 0], "bx_jaw": [26, 0, 0]}, arms(ru=[80, 0, 10], rl=[-90, 0, 0], rc=[-50, 0, 0]))),
        K(24, pel=[0, -20, -100], bones=B({"neck_01": [2, 0, 0], "head": [10, 0, 0], "bx_jaw": [4, 0, 0]}, arms(ru=[80, 0, 10], rl=[-60, 0, 0], rc=[-30, 0, 0]))),
        K(30, pel=[0, -20, -100], bones=B({"neck_01": [2, 0, 0], "head": [10, 0, 0], "bx_jaw": [26, 0, 0]}, arms(ru=[80, 0, 10], rl=[-90, 0, 0], rc=[-50, 0, 0]), tail(40, 0, prof=TIP))),
        K(40, pel=[0, -10, -90], bones=B({"neck_01": [-6, 0, 0], "bx_jaw": [6, 0, 0]}, tail(-20, 0, prof=TIP))),
        K(50, pel=[0, 0, -70], bones=B({"neck_01": [-12, 0, 0]}, tail(4, 0, prof=TIP))),
        K("end")])
    write("wait", "Waiting (time over, between rounds): it paces its weight from side to side, licks its jaw and scans around. Loop.", {"frames": 96, "loop": True}, [
        K("start"),
        K("25%", pel=[30, 0, -70], bones=B({"pelvis": [0, 0, -3], "neck_01": [-16, 0, 16], "head": [10, 0, 10]}, tail(0, 30, prof=EVEN))),
        K("50%", pel=[0, 0, -80], bones={"neck_01": [-12, 0, 0], "head": [14, 0, 0], "bx_jaw": [14, 0, 0]}),
        K("75%", pel=[-30, 0, -70], bones=B({"pelvis": [0, 0, 3], "neck_01": [-16, 0, -16], "head": [10, 0, -10]}, tail(0, -30, prof=EVEN))),
        K("end+1")])
    write("outro", "Ladder ending: it rears up to its full height, roars at the sky with the arms spread, drops onto all fours, then turns its head to the camera with a last snarl.", {"frames": 150}, [
        K("start"),
        K(20, pel=[0, 40, -100], bones=B({"pelvis": [-10, 0, 0], "neck_01": [-22, 0, 0]}), feet=feet(front_l=[310, -400, 280], front_r=[-310, -400, 280]), lock=L3),
        K(40, pel=[0, 100, -110], bones=B({"pelvis": [-20, 0, 0], "spine_02": [-12, 0, 0], "spine_03": [-14, 0, 0], "neck_01": [-34, 0, 0], "neck_02": [-24, 0, 0], "head": [-20, 0, 0], "bx_jaw": [38, 0, 0]}, SPREAD), feet=feet(**REAR), lock=L3),
        K(70, pel=[0, 100, -100], bones=B({"pelvis": [-20, 0, 0], "spine_02": [-12, 0, 0], "spine_03": [-14, 0, 0], "neck_01": [-34, 0, 4], "neck_02": [-24, 0, 4], "head": [-22, 0, 6], "bx_jaw": [38, 0, 0]}, SPREAD), feet=feet(**REAR), lock=L3),
        K(86, pel=[0, 30, -60], bones=B({"pelvis": [-10, 0, 0], "neck_01": [-20, 0, 0], "bx_jaw": [10, 0, 0]}), feet=feet(front_l=[310, -400, 260], front_r=[-310, -400, 260]), lock=L3),
        K(96, pel=[0, 0, -80]),
        K(116, pel=[0, 0, -70], bones=B({"neck_01": [-16, 0, 24], "neck_02": [-6, 0, 14], "head": [8, 0, 14]}, tail(0, -30, prof=EVEN))),
        K(136, pel=[0, 0, -70], bones=B({"neck_01": [-16, 0, 24], "neck_02": [-6, 0, 14], "head": [8, 0, 14], "bx_jaw": [16, 0, 0]}, tail(0, -20, prof=EVEN))),
        K("end")])
    print("other ok")


if __name__ == "__main__":
    gen_attacks_m5a()
    gen_rework()
    gen_rework2()
    gen_other()
