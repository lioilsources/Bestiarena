"""Path A: video -> motion (plan ch. 3.4 A, steps 4 and 6). GVHMR SMPL-X parameters -> our skeleton -> clip FBX.

  blender -b --factory-startup -P Tools/pipeline/retarget_smplx.py -- <char> <clip> [clip ...] --npz DIR
        [--out DIR]       default run/assets/clips_pathA (never the production clips directory)
        [--ref DIR]       production clips (path C), default run/assets/clips/<char>: fists, hair, sash, target FBX
        [--raw]           no blend of the first and last frames into the path-C clip (by default the clip starts
                          and ends in the guard of path C, the pose idle and the other clips meet)

Input per take: <npz>/<char>_<clip>_take<N>.npz from GVHMR: 81 frames at 16 fps, smpl_params_global__body_pose
(F, 63) = 21 SMPL-X body joints as axis-angle radians, __global_orient (F, 3), __transl (F, 3), y-up; vitpose_conf
(F, 17). Licence: SMPL-X output is non-commercial. Only rotations of OUR skeleton leave this script (clip FBX and
bake.json in run/, outside git); the npz, SMPL meshes and renders of the SMPL body never go into the repo.

Steps per take:
  1. SMPL-X global joint rotations (forward kinematics of the 22 body joints), axes to Blender (Z up, faces -Y).
     Both rest poses are T-poses, so a bone of ours takes the global rotation delta of its SMPL-X joint (MAP);
     in-between spine and neck bones slerp two joints. Fingers, twist bones, hair and sash keep the path-C clip.
  2. The strike in the video: effector of the move's hit bone (Data/moves hit[0].bone) moves furthest from where it
     started = hit; the strike starts and ends where that distance is under 10 / 15 % of its peak. Heading: the
     effector at the hit points forward (-Y), the direction the core hits in.
  3. Retiming on the frame data (clip_timing.py): source time is a monotone cubic through the anchors
     start -> frame 1, hit -> startup, hold -> startup + active - 1, end -> last frame (60 fps), so startup,
     active and recovery match Data/moves exactly; rotations are slerped between video frames.
  4. Cleanup: the pelvis follows the video's translation, its height so that the lowest foot point touches the
     floor; root motion is the core's (none for standing attacks, root_motion otherwise). Foot lock: a foot whose
     ball joint is low and slow is planted; while planted its ankle and rotation are fixed (IK), blended over 4 frames.
  5. Bake to FK, FBX out and back in, sampled into <clip>.bake.json, measured by the gate (anim_check.check_clip).
The take that passes the gate with the highest ViTPose confidence over the strike becomes <out>/<char>_<clip>.*;
every take stays in <out>/takes/. <out>/pathA_report.json holds anchors, confidence and gate metrics per take.
"""
import json
import math
import shutil
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import numpy as np  # noqa: E402
import anim_check as G  # noqa: E402
import bp_common as C  # noqa: E402
import build_clips as B  # noqa: E402
import clip_timing as T  # noqa: E402
import bpy  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

SRC_FPS = 16
PARENTS = [-1, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 9, 9, 12, 13, 14, 16, 17, 18, 19]  # SMPL-X body, joint 0 = pelvis
MAP = {  # our bone -> SMPL-X joint, or (a, b, t) = slerp of the global rotations of two joints
    "pelvis": 0, "spine_01": 3, "spine_02": (3, 6, 0.5), "spine_03": 6, "spine_04": (6, 9, 0.5), "spine_05": 9,
    "neck_01": 12, "neck_02": (12, 15, 0.5), "head": 15,
    "clavicle_l": 13, "upperarm_l": 16, "lowerarm_l": 18, "hand_l": 20,
    "clavicle_r": 14, "upperarm_r": 17, "lowerarm_r": 19, "hand_r": 21,
    "thigh_l": 1, "calf_l": 4, "foot_l": 7, "ball_l": 10,
    "thigh_r": 2, "calf_r": 5, "foot_r": 8, "ball_r": 11,
}
AXES = np.array([[1, 0, 0], [0, 0, -1], [0, 1, 0]], float)  # SMPL (x left, y up, z forward) -> Blender (z up, -y fwd)
LOCK_BLEND = 4
PLANT_Z_SLACK = 60     # mm above plant_height_mm that still counts as standing, kicking leg (GVHMR feet hover)
STANCE_Z_SLACK = 150   # the same for a leg that does not strike: the prompt keeps the feet on the ground


# ---------------------------------------------------------------- rotations --
def aa2mat(v):
    v = np.asarray(v, float)
    th = np.linalg.norm(v, axis=-1, keepdims=True)
    k = v / np.maximum(th, 1e-9)
    x, y, z = k[..., 0], k[..., 1], k[..., 2]
    zero = np.zeros_like(x)
    K = np.stack([zero, -z, y, z, zero, -x, -y, x, zero], -1).reshape(v.shape[:-1] + (3, 3))
    th = th[..., None]
    return np.eye(3) + np.sin(th) * K + (1 - np.cos(th)) * (K @ K)


def mat2quat(m):
    q = np.array(Matrix(m.tolist()).to_quaternion())
    return q / np.linalg.norm(q)


def quat2mat(q):
    from mathutils import Quaternion
    return np.array(Quaternion(q.tolist()).to_matrix())


def slerp(a, b, t):
    if np.dot(a, b) < 0:
        b = -b
    d = min(1.0, float(np.dot(a, b)))
    if d > 0.9995:
        q = a + t * (b - a)
        return q / np.linalg.norm(q)
    th = math.acos(d)
    return (math.sin((1 - t) * th) * a + math.sin(t * th) * b) / math.sin(th)


def smooth_quats(q, sigma):
    """Gaussian smoothing of a quaternion track (F, 4) with sign continuity."""
    q = q.copy()
    for i in range(1, len(q)):
        if np.dot(q[i], q[i - 1]) < 0:
            q[i] = -q[i]
    r = int(3 * sigma) + 1
    w = np.exp(-0.5 * (np.arange(-r, r + 1) / sigma) ** 2)
    out = np.empty_like(q)
    for i in range(len(q)):
        idx = np.clip(np.arange(i - r, i + r + 1), 0, len(q) - 1)
        s = (w[:, None] * q[idx]).sum(0)
        out[i] = s / np.linalg.norm(s)
    return out


def smooth(x, sigma):
    r = int(3 * sigma) + 1
    w = np.exp(-0.5 * (np.arange(-r, r + 1) / sigma) ** 2)
    w /= w.sum()
    idx = np.clip(np.arange(len(x))[:, None] + np.arange(-r, r + 1)[None], 0, len(x) - 1)
    return (x[idx] * w.reshape((1, -1) + (1,) * (x.ndim - 1))).sum(1)


def smoothstep(x):
    x = min(1.0, max(0.0, x))
    return x * x * (3 - 2 * x)


# ------------------------------------------------------------------ source --
def load_take(path):
    d = np.load(path)
    loc = np.concatenate([d["smpl_params_global__global_orient"][:, None],
                          d["smpl_params_global__body_pose"].reshape(-1, 21, 3)], 1)
    R = aa2mat(loc)
    Gm = np.zeros_like(R)
    for j, p in enumerate(PARENTS):
        Gm[:, j] = R[:, j] if p < 0 else Gm[:, p] @ R[:, j]
    Gm = AXES @ Gm @ AXES.T
    q = np.array([[mat2quat(Gm[f, j]) for j in range(22)] for f in range(len(Gm))])
    q = np.stack([smooth_quats(q[:, j], 0.8) for j in range(22)], 1)
    t = smooth(d["smpl_params_global__transl"] @ AXES.T * 1000.0, 0.8)
    return dict(q=q, t=t, conf=d["vitpose_conf"], frames=len(q))


def sample_src(src, s):
    """Global joint quaternions and translation at fractional source frame s."""
    n = src["frames"]
    s = min(max(s, 0.0), n - 1.0)
    i = min(int(math.floor(s)), n - 2)
    u = s - i
    q = np.array([slerp(src["q"][i, j], src["q"][i + 1, j], u) for j in range(22)])
    return q, src["t"][i] * (1 - u) + src["t"][i + 1] * u


# ---------------------------------------------------------------- skeleton --
class Skel:
    def __init__(self, sk, arm):
        self.bones = [b["name"] for b in sk["bones"]]
        self.parent = {b["name"]: b["parent"] for b in sk["bones"]}
        self.head = {b["name"]: np.array(b["head"], float) for b in sk["bones"]}
        self.tail = {b["name"]: np.array(b["tail"], float) for b in sk["bones"]}
        self.rest = {b.name: np.array(b.matrix_local.to_3x3()) for b in arm.data.bones}
        self.limits = {b["name"]: b["limits_deg"] for b in sk["bones"] if b.get("limits_deg")}
        seen = set()
        for n in self.bones:
            assert self.parent[n] is None or self.parent[n] in seen, f"bone order: {n} before its parent"
            seen.add(n)

    def deltas(self, q, heading):
        D = {}
        for n, m in MAP.items():
            if isinstance(m, tuple):
                qq = slerp(q[m[0]], q[m[1]], m[2])
            else:
                qq = q[m]
            D[n] = heading @ quat2mat(qq)
        return D

    def locals_from(self, D, Lref):
        """Local pose rotations (pose_bone.matrix_basis) from global deltas of mapped bones; others from Lref."""
        M, L = {}, {}
        for n in self.bones:
            p = self.parent[n]
            if p is None:
                L[n] = Lref.get(n, np.eye(3))
                M[n] = self.rest[n] @ L[n]
                continue
            rpb = self.rest[p].T @ self.rest[n]
            if n in D:
                L[n] = self.clamp(n, rpb.T @ M[p].T @ D[n] @ self.rest[n])
                M[n] = M[p] @ rpb @ L[n]  # children take the global rotation they want relative to this
            else:
                L[n] = Lref.get(n, np.eye(3))
                M[n] = M[p] @ rpb @ L[n]
        return L

    def clamp(self, n, L):
        """Joint limits (plan ch. 3.4 A step 6): local Euler XYZ clamped into limits_deg, 0.5 degree inside."""
        lim = self.limits.get(n)
        if not lim:
            return L
        e = Matrix(L.tolist()).to_euler("XYZ")
        out = []
        for a, ax in zip(e, "xyz"):
            lo, hi = lim[ax]
            d = math.degrees(a)
            if lo > -180 or hi < 180:
                d = min(max(d, lo + 0.5 if lo < hi else lo), hi - 0.5 if lo < hi else hi)
            out.append(math.radians(d))
        from mathutils import Euler
        return np.array(Euler(out).to_matrix())

    def fk(self, L, pelvis_off):
        """Armature-space orientation, head and tail of every bone (mm); the root stays at the origin."""
        M, P, Tl = {}, {}, {}
        for n in self.bones:
            p = self.parent[n]
            if p is None:
                M[n], P[n] = self.rest[n] @ L[n], self.head[n].copy()
            else:
                M[n] = M[p] @ (self.rest[p].T @ self.rest[n]) @ L[n]
                P[n] = P[p] + (M[p] @ self.rest[p].T) @ (self.head[n] - self.head[p])
                if n == "pelvis":
                    P[n] = P[n] + pelvis_off
            Tl[n] = P[n] + (M[n] @ self.rest[n].T) @ (self.tail[n] - self.head[n])
        return M, P, Tl


def euler_mat(deg):
    from mathutils import Euler
    return np.array(Euler([math.radians(a) for a in deg]).to_matrix())


# ----------------------------------------------------------------- the take --
def analyse(src, skel, hit_bone, frames_data):
    """Strike window in source frames: start, hit, hold end, end; heading that puts the hit effector forward."""
    n = src["frames"]
    twin = hit_bone[:-1] + ("r" if hit_bone.endswith("l") else "l")  # the same limb on the other side
    eff, pel, oth = [], [], []
    for f in range(n):
        q, t = sample_src(src, f)
        L = skel.locals_from(skel.deltas(q, np.eye(3)), {})
        _, P, Tl = skel.fk(L, t - src["t"][0])
        eff.append(Tl[hit_bone])
        oth.append(Tl[twin])
        pel.append(P["pelvis"])
    eff, pel, oth = np.array(eff), np.array(pel), np.array(oth)
    ext = np.linalg.norm(eff - eff[:3].mean(0), axis=1)
    h = int(np.argmax(ext))
    peak = ext[h]
    s_hit = float(h)
    if 0 < h < n - 1:  # sub-frame peak
        a, b, c = ext[h - 1], ext[h], ext[h + 1]
        den = a - 2 * b + c
        if den < 0:
            s_hit = h + 0.5 * (a - c) / den
    st = h
    while st > 0 and ext[st] > 0.10 * peak:
        st -= 1
    en = h
    while en < n - 1 and ext[en] > 0.15 * peak:
        en += 1
    hold = h
    while hold < n - 1 and ext[hold + 1] >= 0.95 * peak:
        hold += 1
    s_start, s_end = max(0.0, st - 1.0), min(n - 1.0, en + 1.0)
    # the actor may chain a second strike with the other limb (jab, cross): the recovery ends where it starts
    # (hands only: the standing foot of a kick creeps in the video and is locked anyway)
    ext_o = np.linalg.norm(oth - oth[h], axis=1)
    thr = max(100.0, 0.3 * float(ext_o[h:].max()))
    nxt = next((k for k in range(h + 1, n) if ext_o[k] > thr), None) if hit_bone.startswith("hand") else None
    cut = nxt is not None and nxt - 1 < s_end
    if cut:
        s_end = max(s_hit + 2.0, nxt - 1.0)
    fr = frames_data
    rate = (s_hit - s_start) / max(1, fr["startup"] - 1)  # source frames per output frame in the startup
    s_hold = s_hit + min(max(0.0, hold - s_hit), rate * (fr["active"] - 1))
    d = eff[h] - pel[h]
    yaw = math.atan2(d[0], -d[1])  # angle of the strike from -Y toward +X
    c, s = math.cos(-yaw), math.sin(-yaw)
    heading = np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]])  # rotates the strike direction onto -Y
    i0, i1 = int(s_start), int(math.ceil(s_end))
    return dict(s_start=s_start, s_hit=round(s_hit, 2), s_hold=round(s_hold, 2), s_end=s_end, cut_by_twin=cut,
                peak_mm=round(float(peak), 1), yaw_deg=round(math.degrees(yaw), 1),
                conf=round(float(src["conf"][i0:i1 + 1].mean()), 4), heading=heading)


def plan_frames(src, skel, an, total, anchors, ref, guard_blend):
    """Per output frame: local rotations and pelvis offset (before the foot cleanup)."""
    ts = [1.0, float(anchors["hit"]), float(anchors["active_end"]), float(total)]
    ss = [an["s_start"], an["s_hit"], an["s_hold"], an["s_end"]]
    if ts[2] <= ts[1]:
        ts, ss = ts[:2] + ts[3:], ss[:2] + ss[3:]
    t_ref = sample_src(src, an["s_start"])[1]
    H = an["heading"]
    ref_frames = ref["frames"]
    rest_pel = skel.head["pelvis"]
    out = []
    for f in range(1, total + 1):
        s = B.pchip(ts, ss, float(f))
        q, t = sample_src(src, s)
        rf = ref_frames[min(f, len(ref_frames)) - 1]
        Lref = {n: euler_mat(r) for n, r in rf["rot"].items()}
        L = skel.locals_from(skel.deltas(q, H), Lref)
        off = H @ (t - t_ref)
        if guard_blend:
            st, rc = anchors["hit"], total - anchors["active_end"]
            bi, bo = max(3, round(0.6 * (st - 1))), max(4, round(0.5 * rc))
            w = max(1 - smoothstep((f - 1) / bi), smoothstep((f - (total - bo)) / bo))
            if w > 0:
                for n in MAP:
                    L[n] = quat2mat(slerp(mat2quat(L[n]), mat2quat(Lref[n]), w))
                off = off * (1 - w) + (np.array(rf["pos"]["pelvis"][:3]) - rest_pel) * w
        out.append(dict(f=f, s=round(s, 3), L=L, off=off))
    return out


def foot_cleanup(skel, frames, sk, hit_bone):
    """Floor contact and foot lock. Returns per frame IK targets {leg: (ankle mm, foot orientation 3x3)}."""
    legs = sk["legs"]
    rest_low = {}
    for leg, spec in legs.items():
        foot = spec["foot"]
        ball = next(n for n in skel.bones if skel.parent[n] == foot)
        rest_low[leg] = (foot, ball)
    # 1. height: the lowest foot point of every frame on the floor (rest heights: ankle 85, ball 30, toe 25)
    lows = []
    for fr in frames:
        _, P, Tl = skel.fk(fr["L"], fr["off"])
        lows.append(min(min(Tl[f][2] - skel.tail[f][2], Tl[b][2] - skel.tail[b][2], P[f][2] - skel.head[f][2])
                        for f, b in rest_low.values()))
    dz = smooth(-np.array(lows), 2.0)
    for fr, z in zip(frames, dz):
        fr["off"] = fr["off"] + np.array([0, 0, z])
    # 2. plants: ball joint (foot tail) low and slow
    gate = sk["gate"]
    fk = [skel.fk(fr["L"], fr["off"]) for fr in frames]
    targets = [dict() for _ in frames]
    plants, zr = {}, {}
    for leg, (foot, ball) in rest_low.items():
        cp = np.array([Tl[foot] for _, _, Tl in fk])
        ank = np.array([P[foot] for _, P, _ in fk])
        rot = [M[foot] for M, _, _ in fk]
        # GVHMR feet hover and creep a few cm: a foot near the floor is planted, pulled onto it and held still
        # (attacks stand; the gate counts any drift of a low foot as sliding, whatever its speed)
        slack = PLANT_Z_SLACK if foot == hit_bone or ball == hit_bone else STANCE_Z_SLACK
        down = cp[:, 2] <= gate["plant_height_mm"] + slack
        zr[leg] = [round(float(cp[:, 2].min())), round(float(cp[:, 2].max()))]
        segs, i, n = [], 0, len(frames)
        while i < n:
            if down[i]:
                j = i
                while j + 1 < n and (down[j + 1] or (j + 2 < n and down[j + 2])):
                    j += 1
                if j - i + 1 >= 3:
                    segs.append((i, j))
                i = j + 1
            else:
                i += 1
        plants[leg] = segs
        want_p, want_r, w = ank.copy(), [r.copy() for r in rot], np.zeros(n)
        for a, b in segs:
            mid = (a + b) // 2
            # flat foot with the yaw it has mid-plant: rest orientation turned about Z
            fwd = rot[mid] @ skel.rest[foot].T @ np.array([0, -1, 0])
            yaw = math.atan2(fwd[0], -fwd[1])
            c, s = math.cos(yaw), math.sin(yaw)
            Rz = np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]])
            lock_r = Rz @ skel.rest[foot]
            lock_p = ank[a:b + 1].mean(0)
            lock_p[2] = skel.head[foot][2]
            for k in range(max(0, a - LOCK_BLEND), min(n, b + LOCK_BLEND + 1)):
                if a <= k <= b:
                    wk = 1.0
                elif k < a:
                    wk = smoothstep(1 - (a - k) / (LOCK_BLEND + 1))
                else:
                    wk = smoothstep(1 - (k - b) / (LOCK_BLEND + 1))
                if wk > w[k]:
                    w[k] = wk
                    want_p[k] = ank[k] * (1 - wk) + lock_p * wk
                    want_r[k] = quat2mat(slerp(mat2quat(rot[k]), mat2quat(lock_r), wk))
        for k in range(n):
            targets[k][leg] = (want_p[k], want_r[k])
    reach(skel, frames, targets, legs)
    out = {leg: [[a + 1, b + 1] for a, b in s] for leg, s in plants.items()}
    out["ball_z_range_mm"] = zr
    return targets, out


def reach(skel, frames, targets, legs):
    """A planted ankle the leg cannot reach drags the foot: move the pelvis toward it until both legs reach."""
    lmax = {}
    for leg, spec in legs.items():
        calf = spec["ik_bone"]
        thigh = skel.parent[calf]
        lmax[leg] = (np.linalg.norm(skel.head[calf] - skel.head[thigh])
                     + np.linalg.norm(skel.head[spec["foot"]] - skel.head[calf])) * 0.99
    shift = np.zeros((len(frames), 3))
    for k, fr in enumerate(frames):
        for _ in range(3):
            _, P, _ = skel.fk(fr["L"], fr["off"] + shift[k])
            worst = None
            for leg, spec in legs.items():
                d = targets[k][leg][0] - P[skel.parent[spec["ik_bone"]]]
                over = np.linalg.norm(d) - lmax[leg]
                if over > 0 and (worst is None or over > worst[0]):
                    worst = (over, d / np.linalg.norm(d))
            if worst is None:
                break
            shift[k] += worst[1] * (worst[0] + 1.0)
    sm = smooth(shift, 1.0)
    for k, fr in enumerate(frames):  # smoothed, but never less than the frame needs along the vertical
        s = sm[k].copy()
        s[2] = min(s[2], shift[k][2])
        fr["off"] = fr["off"] + s


def build_take(char, clip, npz, out, ref_dir, guard_blend, sk, spec):
    t0 = time.time()
    total, anchors = T.clip_frames(char, spec)
    mv = T.move(spec["move"])
    hit_bone = sk.get("sim_bones", {}).get(mv["hit"][0]["bone"], mv["hit"][0]["bone"])
    ref = C.load_json(Path(ref_dir) / f"{char}_{clip}.bake.json")
    C.reset_scene()
    sc = bpy.context.scene
    sc.frame_start, sc.frame_end = 1, total
    arm = C.build_armature(sk)
    C.build_proxy(sk, arm)
    skel = Skel(sk, arm)
    src = load_take(npz)
    an = analyse(src, skel, hit_bone, mv["frames"])
    frames = plan_frames(src, skel, an, total, anchors, ref, guard_blend)
    targets, plants = foot_cleanup(skel, frames, sk, hit_bone)
    ik = B.add_ik(arm, sk)
    pelvis_rest = Matrix(skel.rest["pelvis"].tolist())
    prev = {}

    def setter(f):
        fr = frames[f - 1]
        for n in skel.bones:
            pb = arm.pose.bones[n]
            e = Matrix(fr["L"][n].tolist()).to_euler("XYZ", prev[n]) if n in prev else \
                Matrix(fr["L"][n].tolist()).to_euler("XYZ")
            prev[n] = e
            pb.rotation_euler = e
        arm.pose.bones["root"].location = Vector()
        arm.pose.bones["pelvis"].location = pelvis_rest.inverted() @ (Vector(fr["off"].tolist()) / 1000)
        for leg, (tgt, _) in ik.items():
            p, r = targets[f - 1][leg]
            tgt.location = Vector(p.tolist()) / 1000
            tgt.rotation_euler = Matrix(r.tolist()).to_euler()

    B.bake_visual(arm, list(range(1, total + 1)), setter)
    clamped = clamp_keys(arm, skel.limits)
    for tgt, _ in ik.values():
        bpy.data.objects.remove(tgt)
    if arm.animation_data and arm.animation_data.action:
        arm.animation_data.action.name = f"{char}_{clip}"
    stem = Path(npz).stem
    fbx = Path(out) / "takes" / f"{stem}.fbx"
    C.export_fbx(fbx, anim=True)
    bake = B.sample_fbx(char, clip, fbx, sk, spec, total, anchors, 0.0)
    if ref.get("target_fbx"):  # the locked target of the move (path C spec), never moved toward this clip
        bake["target_fbx"] = str(Path(ref_dir) / Path(ref["target_fbx"]).name)
    an_out = {k: v for k, v in an.items() if k != "heading"}
    bake["path_a"] = dict(take=stem, npz=Path(npz).name, analysis=an_out, plants=plants, guard_blend=guard_blend,
                          clamped_keys=clamped, src_frames=[fr["s"] for fr in frames], licence="retargeted from SMPL-X (non-commercial)")
    bake["build_seconds"] = round(time.time() - t0, 1)
    C.write_json(Path(out) / "takes" / f"{stem}.bake.json", bake)
    res = G.check_clip(bake, sk, spec)
    return dict(take=stem, fbx=str(fbx), bake=str(Path(out) / "takes" / f"{stem}.bake.json"), analysis=an_out,
                plants=plants, gate_ok=res["ok"], fails=res["fails"], metrics=res["metrics"],
                seconds=round(time.time() - t0, 1))


def clamp_keys(arm, limits):
    """After IK the feet copy their target rotation, past the limits sometimes: clamp every baked Euler key into
    limits_deg (0.3 degree inside). Returns how many keys moved."""
    act = arm.animation_data.action if arm.animation_data else None
    curves = []
    if act is not None:
        if hasattr(act, "fcurves"):
            curves = list(act.fcurves)
        else:  # Blender 5 layered actions
            for layer in act.layers:
                for strip in layer.strips:
                    for bag in strip.channelbags:
                        curves += list(bag.fcurves)
    moved = 0
    for fc in curves:
        if not fc.data_path.endswith("rotation_euler"):
            continue
        name = fc.data_path.split('"')[1]
        lim = limits.get(name)
        if not lim:
            continue
        lo, hi = lim["xyz"[fc.array_index]]
        if lo <= -180 and hi >= 180:
            continue
        for kp in fc.keyframe_points:
            d = math.degrees(kp.co[1])
            w = (d + 180.0) % 360.0 - 180.0
            if w < lo or w > hi:
                c = min(max(w, lo + 0.3), hi - 0.3)
                kp.co[1] = math.radians(d + (c - w))
                kp.handle_left[1] = kp.handle_right[1] = kp.co[1]
                moved += 1
        fc.update()
    return moved


def excess(m, gate):
    """How far a take is over the gate, as a sum of ratios (0 = passes the measured limits)."""
    return (max(0.0, m["slide_mm"] / gate["slide_mm"] - 1) + max(0.0, m["max_dv_mm_f"] / gate["max_dv_mm_f"] - 1)
            + max(0.0, m["max_speed_mm_f"] / gate["max_speed_mm_f"] - 1) + max(0.0, m["limit_over_deg"] - 1) / 10)


def pick(takes, gate):
    """Gate first (then the smaller excess), then ViTPose confidence over the strike."""
    return max(takes, key=lambda t: (t["gate_ok"], -round(excess(t["metrics"], gate), 3), t["analysis"]["conf"]))


def write_mixed(char, out, ref_dir):
    """<out>/mixed: every attack of the fighter, path A where it exists, path C otherwise, with FBX paths pointing
    at the files (bake.json keeps the absolute path of the checkout that built it). render_sheets.py over this set
    gives the pair similarity of the path-A clips against all other attacks."""
    mixed = out / "mixed"
    mixed.mkdir(parents=True, exist_ok=True)
    n = 0
    for pf in sorted((B.POSES / char).glob("*.json")):
        if pf.stem.startswith("_") or "move" not in C.load_json(pf):
            continue
        name = f"{char}_{pf.stem}.bake.json"
        own = out / name
        bake = C.load_json(own if own.exists() else Path(ref_dir) / name)
        if not own.exists():
            bake["fbx"] = str(Path(ref_dir) / Path(bake["fbx"]).name)
            if bake.get("target_fbx"):
                bake["target_fbx"] = str(Path(ref_dir) / Path(bake["target_fbx"]).name)
        C.write_json(mixed / name, bake)
        n += 1
    return n


def main():
    args = C.script_args()
    opt = {}
    for k in ("--npz", "--out", "--ref"):
        if k in args:
            i = args.index(k)
            opt[k] = args.pop(i + 1)
            args.pop(i)
    guard_blend = "--raw" not in args
    args = [a for a in args if a != "--raw"]
    char, clips = args[0], args[1:]
    out = Path(opt.get("--out", C.env_out("clips_pathA")))
    ref_dir = Path(opt.get("--ref", C.env_out(f"clips/{char}")))
    if out.resolve() == ref_dir.resolve():
        raise SystemExit("retarget_smplx: --out must not be the production clips directory")
    npz_dir = Path(opt["--npz"])
    sk = C.skeleton(char)
    t0 = time.time()
    report_path = out / "pathA_report.json"
    report = C.load_json(report_path) if report_path.exists() else {}
    for clip in clips:
        spec = {k: v for k, v in C.load_json(B.POSES / char / f"{clip}.json").items() if k != "keys"}
        takes = [build_take(char, clip, str(p), out, ref_dir, guard_blend, sk, spec)
                 for p in sorted(npz_dir.glob(f"{char}_{clip}_take*.npz"))]
        if not takes:
            raise SystemExit(f"retarget_smplx: no takes for {char}_{clip} in {npz_dir}")
        best = pick(takes, sk["gate"])
        fbx = out / f"{char}_{clip}.fbx"
        shutil.copyfile(best["fbx"], fbx)
        bake = C.load_json(best["bake"])
        bake["fbx"] = str(fbx)
        C.write_json(out / f"{char}_{clip}.bake.json", bake)
        report[f"{char}_{clip}"] = dict(chosen=best["take"], takes=takes, guard_blend=guard_blend)
        print("BESTIA_CLIP " + json.dumps(dict(clip=f"{char}_{clip}", chosen=best["take"], gate_ok=best["gate_ok"],
                                               fails=best["fails"], metrics=best["metrics"])), flush=True)
    C.write_json(report_path, report, indent=1)
    write_mixed(char, out, ref_dir)
    print("BESTIA_RESULT " + json.dumps(dict(char=char, clips=len(clips), seconds=round(time.time() - t0, 1),
                                             peak_rss_mb=C.peak_rss_mb(), blender=C.blender_version())))


if __name__ == "__main__":
    main()
