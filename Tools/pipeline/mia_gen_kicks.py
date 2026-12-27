"""Kicks of mia after judge round 1: straight legs, lateral to the 3/4 camera, FK paths in joint space."""
import copy
import json
import math
import sys
from pathlib import Path


def run():
    from mia_gen_common import K, T, at, write, leg, plant, lift, blend, GFK, CFK, lifted, _base, CT, GUARD_FEET

    G0 = [0, 0, -60]
    ONLY = set()


    def lerp(a, b, w):
        return [round(a[i] + (b[i] - a[i]) * w, 1) for i in range(3)]


    def upper(tgt, w, pose="guard"):
        """Upper body / pelvis bones blended from the base pose toward the hit pose."""
        return {b: lerp(_base(pose, b), v, w) for b, v in tgt.items()}


    def _t(at_, an):
        import re
        m = re.fullmatch(r"([a-z_]+)?\s*([+-]\s*\d+)?", at_)
        return an[m.group(1)] + (int(m.group(2).replace(" ", "")) if m.group(2) else 0)


    def kick(name, about, side, up, pel_hit, hit_leg, c_in, c_out, sup_rot=None, lift_at="hit-11", end_lift="end-7",
             lw=0.12, ew=0.1, hold=(5, 0), pose="guard", e_in=1.0, step=1, lag=0.0, land=0.72, rise=0.22, sup_path=None, top=None):
        """FK kicking leg on two quadratic Bezier paths in (fwd, down, out) space: lift -> c_in -> hit (ease-out into the
        hit) and active_end -> c_out -> end lift (smoothstep). Upper body follows the same timing."""
        if ONLY and name not in ONLY:
            return
        s = side
        o = "r" if s == "l" else "l"
        legn, supn = f"leg_{s}", f"leg_{o}"
        FK, IK = {legn: 0}, {legn: 1}
        lean_hit = up.get("pelvis", [0, 0, 0])[0]
        base_rot = {"l": [0, 0, 0], "r": [0, 0, -30]}[o]
        total, an = CT.clip_frames("mia", {"move": f"mia.{name}"})
        f_lift, f_hit, f_ae, f_end = _t(lift_at, an), an["hit"], an["active_end"], _t(end_lift, an)

        def ss(x):
            x = max(0.0, min(1.0, x))
            return x * x * (3 - 2 * x)

        ph = hit_leg[:3]
        pa = (ph[0] + hold[0], ph[1] + hold[1], ph[2])
        foot_h = hit_leg[3] if len(hit_leg) > 3 else None
        lean0 = _base(pose, "pelvis")[0]

        def angles(p, w, foot=None):
            lean = lean0 + (lean_hit - lean0) * w
            b = leg(p[0], p[1], out=p[2], side=s, lean=lean, foot=foot)
            b[f"thigh_{s}"][0] = max(-123.0, b[f"thigh_{s}"][0])
            return b

        A0 = {k: list(v) for k, v in GFK[s].items()}
        AL = lifted(GFK[s], s, 14, 26)
        Ah, Aa = angles(ph, 1.0, foot_h), angles(pa, 1.0, foot_h)
        Ci, Co = angles(c_in, 0.5), angles(c_out, 0.5)

        def bez(a, c, b, u):
            return {k: [round((1 - u) ** 2 * a[k][i] + 2 * (1 - u) * u * c[k][i] + u * u * b[k][i], 1) for i in range(3)] for k in a}

        def key(at_, legb, w):
            pel = lerp(_base(pose, "pelvis_mm"), pel_hit, w)
            b = dict(legb)
            b.update(upper(up, w, pose))
            kw = {}
            if sup_rot:
                kw["feet_rot"] = {supn: lerp(base_rot, sup_rot, w)}
            return K(at_, pose, pelvis_mm=pel, ik=FK, bones=b, **kw)

        gk = lambda at_: K(at_, pose, pelvis_mm=list(G0), ik=FK, bones=dict(GFK[s], **upper(up, 0.0, pose)))
        keys = [K("start", ik=IK, bones=dict(GFK[s])), gk(f_lift)]
        n = f_hit - f_lift
        for f in range(f_lift + 1, f_hit):
            t = (f - f_lift) / n
            u = ss(t ** e_in)
            if t < rise:
                keys.append(key(f, {k: lerp(A0[k], AL[k], ss(t / rise)) for k in A0}, u))
            else:
                keys.append(key(f, bez(AL, Ci, Ah, ss(((t - rise) / (1 - rise)) ** e_in)), u))
        hk = key("hit", Ah, 1.0)
        keys.append(hk)
        keys.append(key("active_end", Aa, 1.0))
        n = f_end - f_ae
        for f in range(f_ae + 1, f_end):
            t = (f - f_ae) / n
            wu = 1 - ss((t - lag) / (1 - lag))
            if t <= land:
                keys.append(key(f, bez(Aa, Co, AL, ss(t / land)), wu))
            else:
                v = ss((t - land) / (1 - land))
                keys.append(key(f, {k: lerp(AL[k], A0[k], v) for k in A0}, wu))
        keys += [gk(f_end), K("end-2", ik=IK, bones=dict(GFK[s])), K("end", ik=IK, bones=dict(GFK[s]))]
        if sup_path:
            # support foot steps: waypoints (frame, [x, y, z]); smoothstep between them, a key on every frame
            def fr(k):
                return k["at"] if isinstance(k["at"], int) else _t(k["at"], an)
            have = {fr(k) for k in keys}
            for f in range(2, f_lift):
                if f not in have:
                    keys.append(K(f, pose, pelvis_mm=list(G0), ik=IK, bones=dict(GFK[s], **upper(up, 0.0, pose))))
            for f in range(f_end + 1, total):
                if f not in have:
                    keys.append(K(f, pose, pelvis_mm=list(G0), ik=IK, bones=dict(GFK[s], **upper(up, 0.0, pose))))
            keys.sort(key=fr)
            def at_f(f):
                for (fa, pa_), (fb, pb) in zip(sup_path, sup_path[1:]):
                    if fa <= f <= fb:
                        v = ss((f - fa) / max(1, fb - fa))
                        return [round(pa_[i] + (pb[i] - pa_[i]) * v, 1) for i in range(3)]
                return list(sup_path[0][1] if f < sup_path[0][0] else sup_path[-1][1])
            for k in keys:
                pos = at_f(fr(k))
                k.setdefault("feet", {})[supn] = pos
                k.setdefault("foot_lock", {})[supn] = 0 if pos[2] > 95 else 1
        tgt = {kk: v for kk, v in hk.items() if kk != "at"}
        write(name, about, {"move": f"mia.{name}"}, keys, target=tgt, pivot_on_ball=[supn], **(top or {}))


    # ------------------------------------------------ st_lk: straight front thrust, leg horizontal at hip height
    kick("st_lk", "Standing left front thrust kick (mid): the hips open to the right, she leans back and the straight lead leg shoots out level at hip height, heel first.",
         "l", {"pelvis": [-16, -45, 0], "spine_02": [-6, 0, 0], "spine_04": [-4, 10, 0], "neck_01": [6, 10, 0], "head": [6, 25, 0],
          "upperarm_l": [-50, 0, -30], "lowerarm_l": [0, 0, -125], "upperarm_r": [-62, 0, 45], "lowerarm_r": [0, 0, 130], "bx_sash_01": [25, 0, 0]},
         [0, 60, -55], (845, 30, 0, -10), (300, 250, 0), (700, 350, 0), sup_rot=[0, 0, -45], lift_at="hit-10", end_lift="end-5")

    # ------------------------------------------------ ch_lk: low snap kick to the shin/knee, knee still soft, body forward
    kick("ch_lk", "Chain left low snap kick (low, after the straight): square to the front and sinking a little, she flicks the lead instep down and out at the opponent's shin, hands tight at the chin.",
         "l", {"pelvis": [8, -42, 0], "spine_02": [10, 0, 0], "spine_04": [8, 14, 0], "neck_01": [-6, 10, 0], "head": [-14, 22, 0],
          "upperarm_l": [-62, 0, -45], "lowerarm_l": [0, 0, -140], "upperarm_r": [-66, 0, 40], "lowerarm_r": [0, 0, 145], "bx_sash_01": [-10, 0, 0]},
         [0, -40, -95], (650, 540, 0, 35), (330, 430, 0), (330, 480, 0), sup_rot=[0, 0, -40], lift_at="hit-8", end_lift="end-5")

    # ------------------------------------------------ st_rk: high roundhouse, foot at head height, torso leaning away
    kick("st_rk", "Standing right roundhouse (high, knocks down on counter): she pivots on the lead foot, the hips tip over and the rear leg whips round at head height while the torso leans far away to the left.",
         "r", {"pelvis": [-22, -40, -30], "spine_02": [-10, 0, -15], "spine_04": [-8, -5, -15], "neck_01": [10, 10, 14], "head": [10, 20, 25],
          "upperarm_l": [-60, 0, -80], "lowerarm_l": [0, 0, -120], "upperarm_r": [-75, 0, 0], "lowerarm_r": [0, 0, 30], "bx_sash_01": [-20, 0, 25]},
         [90, -30, -30], (600, -540, 40, 35), (500, 200, 40), (600, 300, 35), sup_rot=[0, 0, -35], lift_at="hit-14", end_lift="end-5", lag=0.3)

    # ------------------------------------------------ ch_rk: straight rear leg, horizontal at head height, body tipped back
    kick("ch_rk", "Chain right axe kick (high, knocks down, end of the chain): rising on the lead toes she swings the straight rear leg up past her face and the heel hangs at the top, ready to drop on the head.",
         "r", {"pelvis": [-22, -45, 0], "spine_02": [-6, 0, 0], "spine_04": [-4, 0, 0], "neck_01": [10, 0, 0], "head": [12, 25, 0],
          "upperarm_l": [-72, 0, -25], "lowerarm_l": [0, 0, -70], "upperarm_r": [-72, 0, 25], "lowerarm_r": [0, 0, 70], "bx_sash_01": [30, 0, 0]},
         [0, 60, -20], (470, -700, 0, 40), (420, 50, 25), (420, 250, 0), sup_rot=[0, 0, -40], lift_at="hit-12", end_lift="end-5")

    # ------------------------------------------------ ss_rk: step out to the left, weight shifts over, rear side kick
    GL = [110, -170, 85]
    GL = [110, -170, 85]
    kick("ss_rk", "Sidestep right side kick (mid, tracks both sides): she steps the lead foot out wide to the left, tips the torso away over it and drives the straight rear leg out sideways, heel first, at the ribs.",
         "r", {"pelvis": [-4, -15, -9], "spine_02": [0, 0, -15], "spine_04": [0, 0, -15], "neck_01": [0, 0, 12], "head": [4, 15, 22],
          "upperarm_l": [-50, 0, -50], "lowerarm_l": [0, 0, -120], "upperarm_r": [-70, 0, -5], "lowerarm_r": [0, 0, 30], "bx_sash_01": [-10, 0, 30]},
         [200, 0, -70], (120, 760, 70, 10), (250, 300, 40), (250, 330, 40), sup_rot=[0, 0, -40], lift_at="hit-9", end_lift="end-9",
         rise=0.2, sup_path=[(1, GL), (2, [140, -170, 150]), (4, [240, -170, 180]), (6, [300, -170, 85]), (31, [300, -170, 85]),
                             (33, [270, -170, 170]), (35, [150, -170, 150]), (37, GL)])

