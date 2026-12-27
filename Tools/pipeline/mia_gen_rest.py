"""The 40 non-move clips of mia (M5a): idles, reactions, falls, getups, whiffs, presentation clips."""
import copy
import json
import math
import sys
from pathlib import Path


def run():
    from mia_gen_common import K, write, leg, OUT, CFK, GFK, lifted, _time, CT, blend

    def B(*ds):
        out = {}
        for d in ds:
            out.update(copy.deepcopy(d))
        return out

    def src_keys(name):
        return json.loads((OUT / f"{name}.json").read_text())["keys"]

    def W(name, about, src, keys, **top):
        write(name, about, src, keys, seed=False, **top)

    def loop(keys):
        """Loop clips: the end+1 key repeats the start key."""
        k = copy.deepcopy(keys[0]); k["at"] = "end+1"
        return keys + [k]

    def scale_key(k, s, at_=None):
        """A key whose bone and pelvis offsets (over its base pose) are scaled by s."""
        from mia_gen_common import _base
        k = copy.deepcopy(k)
        if at_ is not None:
            k["at"] = at_
        for b, v in (k.get("bones") or {}).items():
            base = _base(k.get("pose"), b)
            k["bones"][b] = [round(base[i] + (v[i] - base[i]) * s, 1) for i in range(3)]
            lim = {"head": 28, "neck_01": 23, "spine_01": 23, "spine_02": 23, "spine_03": 23, "spine_04": 23}.get(b)
            if lim:
                k["bones"][b] = [max(-lim, min(lim, k["bones"][b][0])), max(-18 if b.startswith("spine") else -lim, min(18 if b.startswith("spine") else lim, k["bones"][b][1])), max(-13, min(13, k["bones"][b][2])) if b.startswith("spine") else k["bones"][b][2]]
        if "pelvis_mm" in k:
            base = _base(k.get("pose"), "pelvis_mm")
            k["pelvis_mm"] = [round(base[i] + (k["pelvis_mm"][i] - base[i]) * s, 1) for i in range(3)]
        return k

    def mirror_bones(b):
        """Left/right mirror of a bone dict (x kept, y/z negated, l<->r swapped)."""
        out = {}
        for n, v in b.items():
            m = n[:-2] + ("_r" if n.endswith("_l") else "_l") if n.endswith(("_l", "_r")) else n
            out[m] = [v[0], -v[1], -v[2]]
        return out

    # ============================================================== movement
    GA = {"upperarm_l": [-55, 0, -55], "lowerarm_l": [0, 0, -125], "upperarm_r": [-62, 0, 45], "lowerarm_r": [0, 0, 135]}
    W("idle_b", "Second idle: she shifts her weight from foot to foot, rolls the lead shoulder and glances aside, hands staying up.",
      {"frames": 72, "loop": True}, loop([
          K("start"),
          K("25%", pelvis_mm=[18, 0, -66], bones={"pelvis": [0, -25, 4], "spine_02": [4, 0, -3], "spine_04": [4, -8, -3], "head": [-6, 28, 2], "clavicle_l": [0, 0, -9], "upperarm_l": [-50, 0, -58]}),
          K("50%", pelvis_mm=[0, 4, -74], bones={"pelvis": [0, -26, 0], "spine_02": [7, 0, 0], "head": [-9, 18, 0], "upperarm_r": [-58, 0, 48]}),
          K("75%", pelvis_mm=[-16, 0, -66], bones={"pelvis": [0, -24, -4], "spine_02": [4, 0, 3], "spine_04": [4, -2, 3], "head": [-4, 12, -2], "bx_sash_01": [0, 0, 6]}),
      ]))

    ss = src_keys("sidestep")
    ssr = []
    for k in ss:
        k = copy.deepcopy(k)
        if "pelvis_mm" in k:
            k["pelvis_mm"][0] = -k["pelvis_mm"][0]
        if "bones" in k:
            for b, v in k["bones"].items():
                if b in ("pelvis", "spine_02") or b.startswith("bx_"):
                    k["bones"][b] = [v[0], v[1], -v[2]]
            if "bx_hair_r" in k["bones"]:
                k["bones"]["bx_hair_l"] = [0, 0, -k["bones"].pop("bx_hair_r")[2]]
        if "feet" in k:
            l0, r0 = 110, -120
            L, R = k["feet"]["leg_l"], k["feet"]["leg_r"]
            dl, dr = L[0] - l0, R[0] - r0
            # the right foot leads to the right (-X), the left foot follows
            k["feet"] = {"leg_r": [r0 - dl, R[1], L[2]], "leg_l": [l0 - dr, L[1], R[2]]}
        ssr.append(k)
    W("sidestep_r", "Sidestep to her right (tap down): the rear foot leads out to the right, the lead foot follows, guard kept up.",
      {"frames_from": "fighter.sidestep.frames", "root_motion": {"burst": "sidestep_r"}, "feet_space": "world"}, ssr)

    def jump_variant(lean, legs_y, about, name, drift):
        ks = copy.deepcopy(src_keys("jump"))
        # the drift starts at frame 2 while the toes still touch: hold the feet in world by counter-moving them
        k2 = K(2, pelvis_mm=[0, 0, -80], feet={"leg_l": [110, -170 - drift * 30, 75], "leg_r": [-120, 190 - drift * 30, 75]}, feet_rot={"leg_l": [12, 0, 0], "leg_r": [12, 0, -30]})
        ks.insert(1, k2)
        for k in ks:
            if k["at"] in (16, 22):
                k.setdefault("bones", {})["spine_02"] = [10 + lean, 0, 0]
                k["bones"]["spine_04"] = [lean * 0.6, 0, 0]
                k["bones"]["pelvis"] = [lean * 0.5, -25, 0]
                for legn in ("leg_l", "leg_r"):
                    k["feet"][legn][1] += legs_y
                k["bones"]["upperarm_l"] = [-55 + lean, 0, -55]
                k["bones"]["upperarm_r"] = [-62 + lean, 0, 45]
        W(name, about, {"frames_from": "jump.airtime", "root_motion": {"arc": "jump", "drift": drift}}, ks)

    jump_variant(10, 60, "Forward jump: same take-off and landing as the straight jump, body leaning into the flight, knees tucked and trailing a little.", "jump_fwd", 1)
    jump_variant(-8, -70, "Back jump: leaning back in the air, knees tucked out in front, arms held a bit higher for balance.", "jump_back", -1)

    W("turn", "Sides switch after a sidestep: a quick hip and shoulder swivel on the balls of both feet, guard up, back to the stance.",
      {"frames_from": "sim.TURN_FRAMES"}, [
          K("start"),
          K(4, pelvis_mm=[0, 0, -75], feet_rot={"leg_l": [12, 0, 18], "leg_r": [12, 0, -12]}, bones={"pelvis": [0, 0, 0], "spine_02": [6, 0, 0], "spine_04": [4, 10, 0], "head": [-6, -5, 0], "bx_sash_01": [0, 0, -18]}),
          K(8, pelvis_mm=[0, 0, -70], feet_rot={"leg_l": [6, 0, 6], "leg_r": [6, 0, -24]}, bones={"pelvis": [0, -18, 0], "spine_04": [4, -2, 0], "head": [-6, 14, 0]}),
          K("end"),
      ], pivot_on_ball=["leg_l", "leg_r"])

    W("land", "Landing from a jump: knees give on contact, then she rises back into the stance.",
      {"frames_from": "sim.LAND_FRAMES"}, [
          K("start", pelvis_mm=[0, 0, -80]),
          K(2, pelvis_mm=[0, 5, -125], bones={"spine_02": [10, 0, 0], "head": [-12, 20, 0]}),
          K("end", pelvis_mm=[0, 0, -75]),
      ])

    # ============================================================== attacks (paired, victims, whiffs)
    th = {k["at"]: k for k in src_keys("throw")}
    def tk(src, at_, **over):
        k = copy.deepcopy(th[src]); k["at"] = at_
        for f, v in over.items():
            if f == "bones":
                k.setdefault("bones", {}).update(v)
            else:
                k[f] = v
        return k
    W("throw_hit", "Thrower of a landed throw (paired with the victim's thrown): she clinches both arms round the opponent's neck, turns her hips under and heaves them round past her left side, then follows through and settles back into guard.",
      {"frames_from": "sim.THROW_PAIR_FRAMES"}, [
          K("start"),
          tk("hit-4", 4),
          tk("hit", 7),
          tk("active_end", 12, pelvis_mm=[0, -70, -130], bones={"spine_02": [18, 0, 0], "pelvis": [4, -6, 0]}),
          tk("hit+6", 17),
          tk("hit+9", 21),
          tk("hit+14", 28, pelvis_mm=[0, -40, -135]),
          tk("hit+17", 36, pelvis_mm=[0, -30, -140]),
          tk("end-6", "end-10"),
          K("end-4", pelvis_mm=[0, -5, -75]),
          K("end"),
      ], pivot_on_ball=["leg_r"])

    FKDOWN = {"ik": {"leg_l": 0, "leg_r": 0}, "foot_lock": {"leg_l": 0, "leg_r": 0}}
    W("thrown", "Victim of the opponent's throw (paired with throw_hit): seized round the neck she is hauled forward and up, swung over the thrower's side, slammed down on her back with a bounce and lies there.",
      {"frames_from": "sim.THROW_PAIR_FRAMES"}, [
          K("start"),
          K(4, pelvis_mm=[0, -30, -110], bones={"pelvis": [10, -15, 0], "spine_02": [16, 0, 0], "spine_04": [10, 0, 0], "neck_01": [12, 0, 0], "head": [10, 10, 0],
            "upperarm_l": [-30, 0, -60], "lowerarm_l": [0, 0, -100], "upperarm_r": [-35, 0, 55], "lowerarm_r": [0, 0, 100]}),
          K(10, pelvis_mm=[0, -60, -150], bones={**GFK["l"], **GFK["r"], "pelvis": [14, -10, 0], "spine_02": [20, 0, 0], "spine_04": [14, 0, 0], "neck_01": [15, 0, 0], "head": [10, 10, 0],
            "upperarm_l": [-20, 0, -65], "lowerarm_l": [0, 0, -80], "upperarm_r": [-25, 0, 60], "lowerarm_r": [0, 0, 80]}),
          K(12, pelvis_mm=[0, -65, -150], feet={"leg_l": [110, -170, 170], "leg_r": [-120, 190, 170]}, foot_lock={"leg_l": 0, "leg_r": 0}, bones={**lifted(GFK["l"], "l", 25, 30), **lifted(GFK["r"], "r", 25, 30), "pelvis": [14, -10, 0], "spine_02": [20, 0, 0], "spine_04": [14, 0, 0], "neck_01": [15, 0, 0], "head": [10, 10, 0],
            "upperarm_l": [-19, 0, -63], "lowerarm_l": [0, 0, -78], "upperarm_r": [-23, 0, 59], "lowerarm_r": [0, 0, 78]}),
          K(14, root_mm=[0, 0, 90], **FKDOWN, bones=B(lifted(GFK["l"], "l", 25, 30), lifted(GFK["r"], "r", 25, 30), {"pelvis": [14, -10, 0], "spine_02": [20, 0, 0], "spine_04": [14, 0, 0], "neck_01": [15, 0, 0], "head": [10, 10, 0],
            "upperarm_l": [-18, 0, -62], "lowerarm_l": [0, 0, -75], "upperarm_r": [-22, 0, 58], "lowerarm_r": [0, 0, 75]})),
          K(17, root_mm=[0, 0, 260], **FKDOWN, bones={"root": [12, 0, 0], "spine_02": [16, 0, 0], "head": [5, 10, 0], "thigh_l": [-30, 0, -6], "calf_l": [50, 0, 0], "thigh_r": [-10, 0, 6], "calf_r": [35, 0, 0],
            "upperarm_l": [-15, 0, -60], "lowerarm_l": [0, 0, -70], "upperarm_r": [-20, 0, 55], "lowerarm_r": [0, 0, 70]}),
          K(24, root_mm=[0, 80, 520], **FKDOWN, bones={"root": [-20, 0, 8], "pelvis": [-10, 0, 0], "spine_02": [-10, 0, 0], "head": [-10, 10, 0], "thigh_l": [-45, 0, -12], "calf_l": [70, 0, 0], "thigh_r": [-20, 0, 12], "calf_r": [50, 0, 0],
            "upperarm_l": [-5, 0, -20], "lowerarm_l": [0, 0, -45], "upperarm_r": [-10, 0, 20], "lowerarm_r": [0, 0, 45], "bx_sash_01": [40, 0, 0], "bx_hair_back": [30, 0, 0]}),
          K(29, root_mm=[0, 120, 440], **FKDOWN, bones={"root": [-60, 0, 6], "pelvis": [-10, 0, 0], "spine_02": [-12, 0, 0], "head": [-5, 10, 0], "thigh_l": [-50, 0, -8], "calf_l": [60, 0, 0], "thigh_r": [-30, 0, 8], "calf_r": [40, 0, 0],
            "upperarm_l": [10, 0, 0], "lowerarm_l": [0, 0, -30], "upperarm_r": [5, 0, 0], "lowerarm_r": [0, 0, 30]}),
          K(36, "down", pelvis_mm=[0, -130, -150]),
          K(40, "down", pelvis_mm=[0, -130, -90], bones={"root": [-90, 0, 0], "spine_02": [6, 0, 0], "head": [20, 15, 0], "bx_sash_01": [-10, 0, 0]}),
          K(44, "down"),
          K("end", "down", bones={"root": [-90, 0, 0], "head": [5, 25, 0]}),
      ])

    def crumple_keys(cine):
        tw = 10 if cine else 0
        return [
            K("start"),
            K(4, pelvis_mm=[0, 60, -120], bones={"pelvis": [-10, -20 + tw, 0], "spine_02": [22, 0, 0], "spine_04": [16, tw * 0.5, 0], "head": [14, 10, 0],
              "upperarm_l": [-68, 0, -35], "lowerarm_l": [0, 0, -110], "upperarm_r": [-72, 0, 32], "lowerarm_r": [0, 0, 112]}),
            K(10 if cine else 8, pelvis_mm=[0, 50, -170], bones={"pelvis": [10, -20 + tw, 0], "spine_01": [10, 0, 0], "spine_02": [24, 0, 0], "spine_03": [14, 0, 0], "spine_04": [14, tw * 0.5, 0], "neck_01": [10, 0, 0], "head": [20, 10, 0],
              "upperarm_l": [-78, 0, 5], "lowerarm_l": [0, 0, -110], "upperarm_r": [-80, 0, -5], "lowerarm_r": [0, 0, 110]}),
            K(18, pelvis_mm=[0, 20, -310], feet_rot={"leg_r": [25, 0, -30]}, bones={"pelvis": [16, -15, 0], "spine_02": [24, 0, 0], "spine_04": [16, 0, 0], "head": [25, 0, 0],
              "upperarm_l": [-80, 0, 0], "lowerarm_l": [0, 0, -90], "upperarm_r": [-82, 0, 0], "lowerarm_r": [0, 0, 90], "bx_sash_01": [-20, 0, 0]}),
            K(24, pelvis_mm=[0, -10, -360], feet={"leg_l": [110, -170, 160], "leg_r": [-120, 190, 160]}, feet_rot={"leg_r": [25, 0, -30]},
              bones={"pelvis": [10, -10, 0], "spine_02": [14, 0, 0], "head": [20, 10, 0], "thigh_l": [-70, 0, -5], "calf_l": [110, 0, 0], "thigh_r": [-60, 0, 5], "calf_r": [110, 0, 0], "root": [-14, 0, 0],
                     "upperarm_l": [-60, 0, -20], "lowerarm_l": [0, 0, -60], "upperarm_r": [-60, 0, 20], "lowerarm_r": [0, 0, 60]}),
            K(30, pelvis_mm=[0, -80, -260], feet={"leg_l": [70, -365, 520], "leg_r": [-226, -312, 280]}, foot_lock={"leg_l": 0, "leg_r": 0},
              bones={"pelvis": [-12, -10, 0], "spine_02": [-10, 0, 0], "head": [20, 25, 10], "thigh_l": [-50, 0, -5], "calf_l": [40, 0, 0], "thigh_r": [-30, 0, 5], "calf_r": [30, 0, 0], "root": [-40, 0, 0],
                     "upperarm_l": [-30, 0, -20], "lowerarm_l": [0, 0, -40], "upperarm_r": [-30, 0, 20], "lowerarm_r": [0, 0, 40]}),
            K(36, "down"),
            K(40, "down", pelvis_mm=[0, -175, -130], bones={"root": [-90, 0, 0], "head": [10, 30 if cine else 20, 0]}),
            K("end", "down", bones={"root": [-90, 0, 0], "head": [5, 30, 0]}),
        ]
    W("power_victim", "Victim of the opponent's power move (with the cinematic): the blow folds her in half with a twist, she hangs there clutching her stomach, her knees give out and she sinks and rolls onto her back.",
      {"frames_from": "sim.CRUMPLE_FRAMES"}, crumple_keys(True), pivot_on_ball=["leg_r"])

    def whiff(move, name, about, stumble):
        total, an = CT.clip_frames("mia", {"move": f"mia.{move}"})
        ae, end = an["active_end"], an["end"]
        rec = end - ae
        # source frames active_end..end map onto 1..rec; keys landing on one frame: the first wins, the last at "end"
        byf = {}
        for k in src_keys(move):
            t = _time(k["at"], an, total)
            if t < ae:
                continue
            f = min(rec, 1 + int(round((t - ae) * min(1.0, (rec - 1) / max(1, end - ae - 1)))))
            if f in byf and f != rec:
                continue
            k = copy.deepcopy(k)
            k["at"] = "start" if f <= 1 else ("end" if f >= rec else f)
            byf[f] = k
        keys = [byf[f] for f in sorted(byf)]
        # overbalance: the key after the start leans further into the missed blow
        ks = [k for k in keys if k["at"] not in ("start", "end")]
        if len(ks) <= 3:  # sparse source keys: the first inner key takes the whole lean
            ramp = [(ks[0], 1.0)] if ks else []
        else:  # a key on every frame: the lean swells and fades over the first frames, no one-frame jump
            ramp = [(k, math.sin(math.pi * (k["at"] - 1) / 10)) for k in ks if isinstance(k["at"], int) and k["at"] < 11]
        for k, w in ramp:
            b = k.setdefault("bones", {})
            for bone, (dx, dy) in stumble.items():
                v = b.get(bone, [0, 0, 0])
                b[bone] = [round(v[0] + dx * w, 1), round(v[1] + dy * w, 1), v[2]]
        top = {k: v for k, v in json.loads((OUT / f"{move}.json").read_text()).items() if k in ("pivot_on_ball", "feet_space")}
        W(name, about, {"frames_from": f"mia.{move}.recovery"}, keys, **top)

    whiff("st_rp", "whiff_st_rp", "Recovery when the right straight misses: the punch carries her over the lead leg, she reels the arm back in and resets her guard.", {"spine_02": (6, 0), "pelvis": (4, -6), "head": (4, 0)})
    whiff("st_rk", "whiff_st_rk", "Recovery when the rear roundhouse misses: the kick swings past and turns her further round before the foot comes back down behind her and she squares up.", {"pelvis": (0, 10), "spine_04": (0, 6), "head": (-4, -8)})
    whiff("ds_rp", "whiff_ds_rp", "Recovery when the dash elbow misses: she overruns the elbow, deep forward lean, then pulls back into guard.", {"spine_02": (5, 0), "pelvis": (4, 0)})
    whiff("pw_rk", "whiff_power", "Recovery when the power thrust kick misses: the kick finds nothing, her body tips further back off balance before she re-plants the leg and recovers.", {"spine_02": (-4, 0), "head": (6, 0)})

    # ============================================================== defense
    GARMS = {"clavicle_l": [0, 0, -10], "upperarm_l": [-35, 0, -72], "lowerarm_l": [0, 0, -140], "clavicle_r": [0, 0, 10], "upperarm_r": [-40, 0, 68], "lowerarm_r": [0, 0, 145]}
    W("guard", "Holding guard standing: forearms up in front of the face, chin tucked, a slow breathing bob.",
      {"frames": 40, "loop": True}, loop([
          K("start", pelvis_mm=[0, 10, -72], bones=B(GARMS, {"pelvis": [0, -22, 0], "spine_02": [8, 0, 0], "spine_04": [6, -3, 0], "neck_01": [6, 6, 0], "head": [8, 12, 0]})),
          K("50%", pelvis_mm=[0, 12, -82], bones=B(GARMS, {"pelvis": [0, -22, 0], "spine_02": [10, 0, 0], "spine_04": [7, -3, 0], "neck_01": [6, 6, 0], "head": [10, 12, 0], "upperarm_l": [-33, 0, -72]})),
      ]))
    CARMS = {"clavicle_l": [0, 0, -10], "upperarm_l": [-30, 0, -75], "lowerarm_l": [0, 0, -140], "clavicle_r": [0, 0, 10], "upperarm_r": [-35, 0, 70], "lowerarm_r": [0, 0, 145]}
    W("guard_crouch", "Holding guard crouched: low, forearms covering the head, small bob.",
      {"frames": 40, "loop": True}, loop([
          K("start", "crouch", bones=B(CARMS, {"spine_02": [12, 0, 0], "head": [-4, 15, 0]})),
          K("50%", "crouch", pelvis_mm=[0, 22, -402], bones=B(CARMS, {"spine_02": [14, 0, 0], "head": [-2, 15, 0]})),
      ]))
    W("guard_break", "Guard broken: her arms are knocked wide apart, she reels back with the chest open, wobbles, and only slowly brings the hands back up.",
      {"frames_from": "sim.GUARD_BREAK_FRAMES"}, [
          K("start", pelvis_mm=[0, 10, -72], bones=B(GARMS, {"pelvis": [0, -22, 0], "spine_02": [8, 0, 0]})),
          K(4, pelvis_mm=[0, 30, -78], bones={"pelvis": [-4, -20, 0], "spine_02": [0, 0, 0], "head": [-8, 14, 0],
            "upperarm_l": [-35, 0, -45], "lowerarm_l": [0, 0, -110], "upperarm_r": [-40, 0, 40], "lowerarm_r": [0, 0, 115]}),
          K(9, pelvis_mm=[0, 70, -90], bones={"pelvis": [-10, -15, 0], "spine_02": [-14, 0, 0], "spine_04": [-10, 0, 0], "neck_01": [-10, 0, 0], "head": [-24, 10, 0],
            "clavicle_l": [0, 0, 5], "upperarm_l": [-25, 0, -5], "lowerarm_l": [0, 0, -70], "clavicle_r": [0, 0, -5], "upperarm_r": [-30, 0, 0], "lowerarm_r": [0, 0, 70], "bx_sash_01": [30, 0, 0], "bx_hair_back": [25, 0, 0]}),
          K(15, pelvis_mm=[0, 60, -110], bones={"pelvis": [-4, -18, 0], "spine_02": [-6, 0, 0], "head": [-10, 20, 0], "upperarm_l": [-40, 0, 10], "lowerarm_l": [0, 0, -60], "upperarm_r": [-45, 0, -10], "lowerarm_r": [0, 0, 60]}),
          K(22, pelvis_mm=[0, 40, -100], bones={"pelvis": [4, -22, 4], "spine_02": [10, 0, 0], "head": [10, 25, 6], "upperarm_l": [-60, 0, -20], "lowerarm_l": [0, 0, -80], "upperarm_r": [-62, 0, 15], "lowerarm_r": [0, 0, 85]}),
          K(29, pelvis_mm=[0, 20, -80], bones={"pelvis": [0, -24, -2], "spine_02": [6, 0, 0], "upperarm_l": [-58, 0, -45], "lowerarm_l": [0, 0, -110]}),
          K("end"),
      ])

    # ============================================================== reactions
    hh = src_keys("hit_high")
    W("hit_high_heavy", "Heavy hit to the head: the head snaps far back and round, she staggers back a step with the arms thrown up, and takes a while to come back.",
      {"frames": 24}, [K("start"), scale_key(hh[1], 1.4, 2), scale_key(hh[2], 1.5, 6), scale_key(hh[2], 1.25, 11), scale_key(hh[3], 1.3, 17), K("end")])
    hm = src_keys("hit_mid")
    W("hit_mid_light", "Light hit to the body: a short flinch, the stomach pulls in and the guard drops a little, quickly back.",
      {"frames": 20}, [K("start"), scale_key(hm[1], 0.8, 3), scale_key(hm[2], 0.55, 7), scale_key(hm[3], 0.5, 13), K("end")])
    hl = src_keys("hit_low")
    W("hit_low_heavy", "Heavy hit to the legs: the struck leg buckles, she drops low and sideways, hands out for balance, then pushes back up.",
      {"frames": 22}, [K("start"), scale_key(hl[1], 1.15, 3), scale_key(hl[2], 1.22, 7), scale_key(hl[2], 1.1, 12), scale_key(hl[3], 1.1, 16), K("end")])
    SIDE = {"pelvis": [0, -31, 6], "spine_02": [4, 0, 9], "spine_04": [2, -8, 8], "neck_01": [0, -10, 8], "head": [-8, -10, 18],
            "upperarm_l": [-52, 0, -50], "lowerarm_l": [0, 0, -118], "upperarm_r": [-55, 0, 38], "lowerarm_r": [0, 0, 125], "bx_sash_01": [0, 0, -25]}
    HS_L = K(7, pelvis_mm=[-60, 0, -80], bones=SIDE)
    W("hit_side_l", "Hit from her left: the blow knocks her head and shoulders over to the right, the torso twists away, then she rights herself.",
      {"frames": 20}, [K("start"), blend(K("start"), HS_L, 0.35, 3), HS_L, blend(K("start"), HS_L, 0.45, 12), K("end")])
    SIDER = {k: v for k, v in mirror_bones(SIDE).items()}
    SIDER["pelvis"] = [0, -17, -8]
    HS_R = K(7, pelvis_mm=[60, 0, -80], bones=SIDER)
    W("hit_side_r", "Hit from her right: head and shoulders thrown over to the left, the torso twists the other way, then she rights herself.",
      {"frames": 20}, [K("start"), blend(K("start"), HS_R, 0.35, 3), HS_R, blend(K("start"), HS_R, 0.45, 12), K("end")])

    AIR = dict(root_mm=[0, 120, 520], ik={"leg_l": 0, "leg_r": 0}, foot_lock={"leg_l": 0, "leg_r": 0})
    AIRB = {"root": [-35, 0, 0], "pelvis": [-14, -10, 0], "spine_02": [-12, 0, 0], "spine_04": [-10, 0, 0], "neck_01": [-10, 0, 0], "head": [-18, 10, 0],
            "thigh_l": [-40, 0, -10], "calf_l": [65, 0, 0], "thigh_r": [-15, 0, 10], "calf_r": [45, 0, 0],
            "upperarm_l": [15, 0, 12], "lowerarm_l": [0, 0, -28], "upperarm_r": [10, 0, -12], "lowerarm_r": [0, 0, 28], "bx_sash_01": [40, 0, 0], "bx_hair_back": [25, 0, 0]}
    AIRH = B(AIRB, {"root": [-55, 0, 0], "pelvis": [10, -10, 0], "spine_02": [16, 0, 0], "spine_04": [12, 0, 0], "neck_01": [10, 0, 0], "head": [10, 10, 0],
                    "thigh_l": [-65, 0, -10], "calf_l": [95, 0, 0], "thigh_r": [-45, 0, 10], "calf_r": [80, 0, 0],
                    "upperarm_l": [-10, 0, -5], "lowerarm_l": [0, 0, -50], "upperarm_r": [-15, 0, 5], "lowerarm_r": [0, 0, 50]})
    W("hit_air", "Juggled, hit in the air: limp and tilted back, the blow folds her up around the stomach, knees jerk up, then she goes slack again.",
      {"frames": 24}, [K("start", **AIR, bones=AIRB), K(5, **dict(AIR, root_mm=[0, 140, 560]), bones=AIRH), K(10, **dict(AIR, root_mm=[0, 150, 570]), bones=B(AIRH, {"root": [-48, 0, 0]})),
                       K(17, **AIR, bones=B(AIRB, {"root": [-40, 0, 0]})), K("end", **AIR, bones=AIRB)])

    kd = src_keys("knockdown")
    kd_frames = CT.clip_frames("mia", {"frames_from": "bestie.st_rk.hitstun"})[0]
    def retime(keys, n_src, n_dst):
        out = []
        for k in keys:
            k = copy.deepcopy(k)
            if isinstance(k["at"], int):
                k["at"] = max(2, min(n_dst - 1, int(round(k["at"] * n_dst / n_src))))
            out.append(k)
        return out
    fb = retime(kd, kd_frames, 30)
    fb[1]["bones"].update({"head": [-30, 20, 0], "upperarm_l": [-20, 0, -10], "upperarm_r": [-20, 0, 10]})
    W("fall_back", "Knocked flat on her back: the blow lifts her chest, the knees give, she topples backwards with the arms flung out and lands with a small bounce.",
      {"frames": 30}, fb)

    FACE = {"root": [88, 0, 0], "pelvis": [0, 0, 0], "spine_02": [-4, 0, 0], "neck_01": [-15, 0, 0], "head": [-20, 30, 0],
            "upperarm_l": [-78, 0, -22], "lowerarm_l": [0, 0, -45], "upperarm_r": [-78, 0, 22], "lowerarm_r": [0, 0, 45],
            "thigh_l": [5, 0, -8], "calf_l": [15, 0, 0], "foot_l": [-20, 0, 0], "thigh_r": [8, 0, 8], "calf_r": [18, 0, 0], "foot_r": [-20, 0, 0], "bx_sash_01": [20, 0, 0]}
    FACEK = dict(pelvis_mm=[0, 130, -130], ik={"leg_l": 0, "leg_r": 0}, foot_lock={"leg_l": 0, "leg_r": 0})
    def fall_face_keys(n, slow=1.0):
        f = lambda x: max(2, int(round(x * slow)))
        FK0 = {"ik": {"leg_l": 0, "leg_r": 0}, "foot_lock": {"leg_l": 0, "leg_r": 0}}
        STR = {"thigh_l": [5, 0, -6], "calf_l": [10, 0, 0], "foot_l": [25, 0, 0], "thigh_r": [8, 0, 6], "calf_r": [12, 0, 0], "foot_r": [25, 0, 0]}
        return [
            K("start", bones=B(GFK["l"], GFK["r"])),
            K(f(4), pelvis_mm=[0, -20, -110], bones=B(GFK["l"], GFK["r"], {"pelvis": [12, -20, 0], "spine_02": [18, 0, 0], "spine_04": [12, 0, 0], "head": [15, 10, 0], "upperarm_l": [-70, 0, -30], "upperarm_r": [-72, 0, 30]})),
            K(f(8), pelvis_mm=[0, -30, -150], feet_rot={"leg_l": [25, 0, 0], "leg_r": [25, 0, -30]},
              bones=B(GFK["l"], GFK["r"], {"pelvis": [14, -15, 0], "spine_02": [14, 0, 0], "head": [5, 10, 0], "upperarm_l": [-50, 0, -40], "lowerarm_l": [0, 0, -70], "upperarm_r": [-50, 0, 40], "lowerarm_r": [0, 0, 70]})),
            K(f(12), pelvis_mm=[0, -20, -120], root_mm=[0, 0, 110], feet_rot={"leg_l": [35, 0, 0], "leg_r": [35, 0, -30]},
              bones=B(GFK["l"], GFK["r"], {"root": [30, 0, 0], "pelvis": [6, -10, 0], "spine_02": [4, 0, 0], "head": [-10, 20, 0], "upperarm_l": [-45, 0, -40], "lowerarm_l": [0, 0, -55], "upperarm_r": [-45, 0, 40], "lowerarm_r": [0, 0, 55]})),
            K(f(17), pelvis_mm=[0, 30, -120], root_mm=[0, 0, 170], **FK0,
              bones=B(STR, {"root": [65, 0, 0], "pelvis": [2, 0, 0], "neck_01": [-10, 0, 0], "head": [-20, 25, 0], "upperarm_l": [-65, 0, -30], "lowerarm_l": [0, 0, -50], "upperarm_r": [-65, 0, 30], "lowerarm_r": [0, 0, 50]})),
            K(f(21), **FACEK, bones=B(FACE, {"spine_02": [4, 0, 0], "head": [-28, 30, 0]})),
            K(f(25), **dict(FACEK, pelvis_mm=[0, 130, -110]), bones=FACE),
            K("end", **FACEK, bones=FACE),
        ]
    W("fall_face", "Knocked down onto her face: she doubles forward, the knees give, she pitches forward with the hands going out and lands flat on her front.",
      {"frames": 30}, fall_face_keys(30), pivot_on_ball=["leg_l", "leg_r"])
    W("crumple", "Crumple: the blow folds her up, she clutches her stomach, sinks to her knees and slumps over onto her back.",
      {"frames_from": "sim.CRUMPLE_FRAMES"}, crumple_keys(False), pivot_on_ball=["leg_r"])
    W("wall", "Slammed into the wall: her back and head hit flat against it, arms thrown out to the sides, and she bounces off forward, hunched.",
      {"frames_from": "sim.WALL_STUN"}, [
          K("start"),
          K(3, pelvis_mm=[0, 35, -65], bones={"pelvis": [-6, -19, 0], "spine_02": [-5, 0, 0], "head": [-12, 14, 0], "upperarm_l": [-48, 0, -45], "lowerarm_l": [0, 0, -115], "upperarm_r": [-54, 0, 36], "lowerarm_r": [0, 0, 120]}),
          K(7, pelvis_mm=[0, 80, -60], bones={"pelvis": [-14, -10, 0], "spine_02": [-16, 0, 0], "spine_04": [-12, 0, 0], "neck_01": [-15, 0, 0], "head": [-25, 5, 0],
            "upperarm_l": [-38, 0, -18], "lowerarm_l": [0, 0, -80], "upperarm_r": [-40, 0, 12], "lowerarm_r": [0, 0, 82], "bx_sash_01": [30, 0, 0], "bx_hair_back": [-20, 0, 0]}),
          K(10, pelvis_mm=[0, 85, -70], bones={"pelvis": [-12, -10, 0], "spine_02": [-14, 0, 0], "spine_04": [-10, 0, 0], "head": [-15, 10, 0],
            "upperarm_l": [-42, 0, -18], "lowerarm_l": [0, 0, -85], "upperarm_r": [-44, 0, 12], "lowerarm_r": [0, 0, 88]}),
          K(16, pelvis_mm=[0, 10, -120], bones={"pelvis": [12, -20, 0], "spine_02": [18, 0, 0], "spine_04": [10, 0, 0], "head": [15, 10, 0],
            "upperarm_l": [-62, 0, -10], "lowerarm_l": [0, 0, -80], "upperarm_r": [-64, 0, 10], "lowerarm_r": [0, 0, 80]}),
          K(21, pelvis_mm=[0, 10, -95], bones={"pelvis": [6, -22, 0], "spine_02": [10, 0, 0], "head": [5, 15, 0], "upperarm_l": [-60, 0, -40], "lowerarm_l": [0, 0, -110]}),
          K("end"),
      ])
    W("trip", "Swept off her feet by a low knockdown: both legs are taken out from under her, she drops onto her back with the legs flying up and lands with a bounce.",
      {"frames": 30}, [
          K("start", bones=B(GFK["l"], GFK["r"])),
          K(3, pelvis_mm=[0, 10, -70], bones=B(GFK["l"], GFK["r"], {"pelvis": [-4, -22, 0]})),
          K(5, pelvis_mm=[0, 15, -80], ik={"leg_l": 0, "leg_r": 0}, foot_lock={"leg_l": 0, "leg_r": 0}, bones=B(lifted(GFK["l"], "l", 12, 20), lifted(GFK["r"], "r", 10, 30), {"pelvis": [-6, -21, 0], "upperarm_l": [-45, 0, -52], "upperarm_r": [-50, 0, 42]})),
          K(7, pelvis_mm=[0, 22, -95], ik={"leg_l": 0, "leg_r": 0}, foot_lock={"leg_l": 0, "leg_r": 0},
            bones=B(lifted(GFK["l"], "l", 16, 10), lifted(GFK["r"], "r", 16, 22), {"root": [-4, 0, 0], "pelvis": [-7, -20, 0], "upperarm_l": [-32, 0, -47], "lowerarm_l": [0, 0, -108], "upperarm_r": [-36, 0, 39], "lowerarm_r": [0, 0, 112]})),
          K(9, pelvis_mm=[0, 30, -110], ik={"leg_l": 0, "leg_r": 0}, foot_lock={"leg_l": 0, "leg_r": 0},
            bones=B(lifted(GFK["l"], "l", 32, 5), {"thigh_r": [-45, 0.5, 6.3], "calf_r": [50, 0, 0], "foot_r": [-24.6, 7.7, -1.6]}, {"root": [-8, 0, 0], "pelvis": [-8, -20, 0], "spine_02": [6, 0, 0], "head": [10, 20, 0], "upperarm_l": [-25, 0, -45], "lowerarm_l": [0, 0, -90], "upperarm_r": [-30, 0, 38], "lowerarm_r": [0, 0, 90]})),
          K(12, pelvis_mm=[0, 40, -160], ik={"leg_l": 0, "leg_r": 0}, foot_lock={"leg_l": 0, "leg_r": 0},
            bones={"root": [-28, 0, 0], "pelvis": [-10, -10, 0], "spine_02": [10, 0, 0], "head": [15, 10, 0], "thigh_l": [-75, 0, -6], "calf_l": [20, 0, 0], "thigh_r": [-60, 0, 6], "calf_r": [30, 0, 0],
                   "upperarm_l": [0, 0, -35], "lowerarm_l": [0, 0, -60], "upperarm_r": [0, 0, 35], "lowerarm_r": [0, 0, 60], "bx_sash_01": [30, 0, 0]}),
          K(16, pelvis_mm=[0, -40, -200], ik={"leg_l": 0, "leg_r": 0}, foot_lock={"leg_l": 0, "leg_r": 0},
            bones={"root": [-60, 0, 0], "pelvis": [-10, -10, 0], "spine_02": [14, 0, 0], "head": [25, 10, 0], "thigh_l": [-80, 0, -6], "calf_l": [25, 0, 0], "thigh_r": [-65, 0, 6], "calf_r": [30, 0, 0],
                   "upperarm_l": [20, 0, -20], "lowerarm_l": [0, 0, -30], "upperarm_r": [20, 0, 20], "lowerarm_r": [0, 0, 30]}),
          K(22, "down", bones={"root": [-90, 0, 0], "spine_02": [10, 0, 0], "head": [25, 15, 0], "thigh_l": [-60, 0, -8], "calf_l": [40, 0, 0], "thigh_r": [-45, 0, 8], "calf_r": [30, 0, 0]}),
          K(26, "down", pelvis_mm=[0, -130, -100], bones={"root": [-90, 0, 0], "head": [20, 15, 0], "thigh_l": [-45, 0, -8], "calf_l": [55, 0, 0]}),
          K(29, "down"),
          K("end", "down"),
      ])
    W("down_hit", "Hit while lying on her back: the body jolts, knees and head jerk up off the floor, then she drops flat again.",
      {"frames": 16}, [
          K("start", "down"),
          K(4, "down", pelvis_mm=[0, -130, -112], bones={"root": [-90, 0, 0], "spine_02": [12, 0, 0], "spine_04": [8, 0, 0], "head": [24, 15, 0], "thigh_l": [-55, 0, -8], "calf_l": [80, 0, 0], "thigh_r": [-40, 0, 8], "calf_r": [60, 0, 0],
            "upperarm_l": [-60, 0, -10], "lowerarm_l": [0, 0, -70], "upperarm_r": [-60, 0, 10], "lowerarm_r": [0, 0, 70]}),
          K(9, "down", pelvis_mm=[0, -130, -125], bones={"root": [-90, 0, 0], "spine_02": [4, 0, 0], "head": [15, 15, 0]}),
          K("end", "down"),
      ])
    W("ko_face", "Knocked out face down: she sags forward, the knees fold, and she pitches onto her front and stays down, head turned to the side.",
      {"frames_from": "sim.ROUND_PAUSE"}, fall_face_keys(60, slow=1.5)[:-1] + [K(48, **FACEK, bones=B(FACE, {"head": [-18, 34, 0]})), K("end", **FACEK, bones=B(FACE, {"head": [-18, 34, 0]}))], pivot_on_ball=["leg_l", "leg_r"])

    # ============================================================== getups
    D18 = 663  # root offset at frame 18 of the roll_fwd burst: the feet plant there
    D = 687  # ROLL_MM: getup_roll ends 687 mm behind; roll_fwd ends the same distance forward
    RF = dict(feet_rot={"leg_r": [30, 0, -30]})
    SITB = {"spine_02": [20, 0, 0], "spine_04": [15, 0, 0], "head": [10, 10, 0], "upperarm_l": [-47, 0, 10], "lowerarm_l": [0, 0, -35],
            "upperarm_r": [-47, 0, -10], "lowerarm_r": [0, 0, 35], "thigh_l": [-80, 0, -8], "calf_l": [120, 0, 0], "thigh_r": [-75, 0, 8], "calf_r": [115, 0, 0], "root": [-68, 0, 0]}
    gr = src_keys("getup_roll")
    ROLL12 = K(12, "crouch", pelvis_mm=[0, 30, -380], ik={"leg_l": 0, "leg_r": 0}, feet={"leg_l": [110, -170 - D, 200], "leg_r": [-142, 151 - D, 240]}, foot_lock={"leg_l": 0, "leg_r": 0}, **RF,
            bones=B(lifted(CFK["l"], "l", 15, 10), lifted(CFK["r"], "r", 15, 10), {"root": [6, 0, 0], "pelvis": [12, -15, 0], "spine_02": [16, 0, 0], "upperarm_l": [-60, 0, -40], "lowerarm_l": [0, 0, -100], "upperarm_r": [-60, 0, 40], "lowerarm_r": [0, 0, 100]}))
    W("getup_roll_fwd", "Forward roll getup: from her back she tucks, sits up and rolls forward over the shoulder, coming up in a crouch further forward and rising into guard.",
      {"frames_from": "sim.ROLL_FRAMES", "root_motion": {"burst": "roll_fwd"}, "feet_space": "world"}, [
          K("start", "down"),
          *[blend(K("start", "down"), ROLL12, round(3 * u * u - 2 * u * u * u, 3), f) for f, u in ((f, (f - 1) / 11) for f in range(2, 12))],
          ROLL12,
          K(15, "crouch", pelvis_mm=[0, 20, -370], ik={"leg_l": 0, "leg_r": 0}, bones=B(lifted(CFK["l"], "l", 8, 6), lifted(CFK["r"], "r", 8, 6), {"spine_02": [14, 0, 0]})),
          K(18, "crouch", ik={"leg_l": 0, "leg_r": 0}, bones=B(CFK["l"], CFK["r"], {"spine_02": [14, 0, 0]})),
          K(19, "crouch", feet={"leg_l": [110, -170 - D18, 85], "leg_r": [-142, 151 - D18, 143]}, **RF, bones=B(CFK["l"], CFK["r"], {"spine_02": [14, 0, 0]})),
          K("end", feet={"leg_l": [110, -170 - D18, 85], "leg_r": [-120, 190 - D18, 85]}),
      ])
    gu = src_keys("getup")
    gs = copy.deepcopy(gu)
    gs[1]["bones"].update({"head": [10, 35, 0], "neck_01": [0, 15, 0]})
    gs[2]["bones"].update({"head": [10, 30, 0], "neck_01": [0, 12, 0]}); gs[2]["pelvis_mm"] = [40, -45, -292]
    gs[3]["pelvis_mm"] = [25, -25, -322]
    W("getup_side", "Side getup: she rolls onto her left side, pushes off the floor with the left hand, gets the feet under her in a crouch and rises into guard.",
      {"frames_from": "sim.GETUP_FRAMES"}, gs)
    W("getup_face", "Getup from her front: hands planted under the shoulders she pushes the chest up, draws the knees under into a crouch and rises into guard.",
      {"frames_from": "sim.GETUP_FRAMES"}, [
          K("start", **FACEK, bones=FACE),
          K(4, **dict(FACEK, pelvis_mm=[0, 120, -160]), bones=B(FACE, {"root": [70, 0, 0], "spine_02": [-12, 0, 0], "spine_04": [-10, 0, 0], "neck_01": [-15, 0, 0], "head": [-20, 10, 0],
            "upperarm_l": [-80, 0, -10], "lowerarm_l": [0, 0, -10], "upperarm_r": [-80, 0, 10], "lowerarm_r": [0, 0, 10], "thigh_l": [-20, 0, -8], "calf_l": [60, 0, 0], "thigh_r": [-15, 0, 8], "calf_r": [60, 0, 0], "foot_l": [45, 0, 0], "foot_r": [45, 0, 0]})),
          K(8, **dict(FACEK, pelvis_mm=[0, 60, -300], root_mm=[0, 0, 70]), bones=B(FACE, {"root": [40, 0, 0], "pelvis": [10, 0, 0], "spine_02": [10, 0, 0], "neck_01": [-10, 0, 0], "head": [-10, 10, 0],
            "upperarm_l": [-75, 0, -20], "lowerarm_l": [0, 0, -20], "upperarm_r": [-75, 0, 20], "lowerarm_r": [0, 0, 20], "thigh_l": [-100, 0, -8], "calf_l": [130, 0, 0], "thigh_r": [-95, 0, 8], "calf_r": [130, 0, 0], "foot_l": [45, 0, 0], "foot_r": [45, 0, 0]})),
          K(12, "crouch", pelvis_mm=[0, 20, -370], root_mm=[0, 0, 40], ik={"leg_l": 0, "leg_r": 0}, foot_lock={"leg_l": 0, "leg_r": 0},
            bones=B(lifted(CFK["l"], "l", 15, 10), lifted(CFK["r"], "r", 15, 10), {"root": [14, 0, 0], "spine_02": [16, 0, 0], "upperarm_l": [-60, 0, -30], "lowerarm_l": [0, 0, -80], "upperarm_r": [-60, 0, 30], "lowerarm_r": [0, 0, 80]})),
          K(15, "crouch", bones=B(CFK["l"], CFK["r"], {"spine_02": [14, 0, 0]})),
          K(17, "crouch", bones=B(CFK["l"], CFK["r"], {"spine_02": [14, 0, 0]})),
          K("end"),
      ])

    # ============================================================== presentation
    REL = "relaxed"
    W("intro_b", "Second intro: she rolls her neck, shakes out both hands, then slaps her right fist into the left palm and drops into guard.",
      {"frames": 90}, [
          K("start", REL),
          K(14, REL, bones={"neck_01": [10, 20, 10], "head": [10, 25, 15]}),
          K(26, REL, bones={"neck_01": [-10, -15, -10], "head": [-10, -20, -15]}),
          K(38, REL, bones={"upperarm_l": [-55, 0, -25], "lowerarm_l": [0, 0, -70], "hand_l": [40, 0, 0], "upperarm_r": [-55, 0, 25], "lowerarm_r": [0, 0, 70], "hand_r": [40, 0, 0]}),
          K(44, REL, bones={"upperarm_l": [-60, 0, -20], "lowerarm_l": [0, 0, -80], "hand_l": [-40, 0, 0], "upperarm_r": [-60, 0, 20], "lowerarm_r": [0, 0, 80], "hand_r": [-40, 0, 0]}),
          K(56, REL, pelvis_mm=[0, 10, -25], fist=["r"], bones={"spine_02": [6, 0, 0], "head": [8, 0, 0], "clavicle_l": [0, 0, -10], "upperarm_l": [-35, 0, -55], "lowerarm_l": [0, 0, -80],
            "clavicle_r": [0, 0, 10], "upperarm_r": [-30, 0, 55], "lowerarm_r": [0, 0, 95]}),
          K(64, REL, pelvis_mm=[0, 10, -25], fist=["r"], bones={"spine_02": [10, 0, 0], "head": [12, 0, 0], "clavicle_l": [0, 0, -10], "upperarm_l": [-35, 0, -55], "lowerarm_l": [0, 0, -80],
            "clavicle_r": [0, 0, 10], "upperarm_r": [-30, 0, 55], "lowerarm_r": [0, 0, 95]}),
          K(76, "guard", pelvis_mm=[0, 0, -75]),
          K("end"),
      ])
    W("win_b", "Second win: she spins her right fist in a little flourish, then stands with both hands on her hips, chin up.",
      {"frames": 120}, [
          K("start"),
          K(16, REL),
          K(30, REL, fist=["r"], bones={"clavicle_r": [0, 0, 15], "upperarm_r": [10, 0, 50], "lowerarm_r": [0, 0, 110], "hand_r": [0, 0, 30], "head": [0, -10, 0]}),
          K(40, REL, fist=["r"], bones={"clavicle_r": [0, 0, 15], "upperarm_r": [20, 0, 45], "lowerarm_r": [0, 0, 100], "hand_r": [0, 0, -30], "head": [0, -10, 0]}),
          K(56, REL, pelvis_mm=[0, 0, -15], bones={"pelvis": [0, -10, 4], "spine_02": [-6, 0, 0], "head": [-15, 5, 0], "clavicle_l": [0, 0, 5], "upperarm_l": [-60, 0, 40], "lowerarm_l": [0, 0, -110], "hand_l": [30, 0, 0],
            "clavicle_r": [0, 0, -5], "upperarm_r": [-60, 0, -40], "lowerarm_r": [0, 0, 110], "hand_r": [30, 0, 0]}),
          K(100, REL, pelvis_mm=[0, 0, -20], bones={"pelvis": [0, -12, 6], "spine_02": [-7, 0, 0], "head": [-17, 8, 0], "clavicle_l": [0, 0, 5], "upperarm_l": [-60, 0, 40], "lowerarm_l": [0, 0, -110], "hand_l": [30, 0, 0],
            "clavicle_r": [0, 0, -5], "upperarm_r": [-60, 0, -40], "lowerarm_r": [0, 0, 110], "hand_r": [30, 0, 0], "bx_hair_back": [8, 0, 0]}),
          K("end", REL, pelvis_mm=[0, 0, -15], bones={"pelvis": [0, -10, 4], "spine_02": [-6, 0, 0], "head": [-15, 5, 0], "clavicle_l": [0, 0, 5], "upperarm_l": [-60, 0, 40], "lowerarm_l": [0, 0, -110], "hand_l": [30, 0, 0],
            "clavicle_r": [0, 0, -5], "upperarm_r": [-60, 0, -40], "lowerarm_r": [0, 0, 110], "hand_r": [30, 0, 0]}),
      ])
    SLUMP = {"pelvis": [6, -10, 0], "spine_02": [14, 0, 0], "spine_04": [10, 0, 0], "neck_01": [15, 0, 0], "head": [25, 5, 0], "clavicle_l": [0, 0, 8], "clavicle_r": [0, 0, -8],
             "upperarm_l": [-78, 0, 0], "lowerarm_l": [0, 0, -10], "upperarm_r": [-78, 0, 0], "lowerarm_r": [0, 0, 10]}
    W("lose", "Losing pose: the guard falls, shoulders slump, head drops; she shakes her head once and stays hunched, breathing hard.",
      {"frames": 120}, [
          K("start"),
          K(20, REL, pelvis_mm=[0, 10, -40], bones=SLUMP),
          K(50, REL, pelvis_mm=[0, 10, -45], bones=B(SLUMP, {"head": [28, 18, 0]})),
          K(62, REL, pelvis_mm=[0, 10, -45], bones=B(SLUMP, {"head": [28, -18, 0]})),
          K(74, REL, pelvis_mm=[0, 10, -45], bones=B(SLUMP, {"head": [28, 10, 0]})),
          K(96, REL, pelvis_mm=[0, 10, -50], bones=B(SLUMP, {"spine_02": [16, 0, 0], "head": [30, 5, 0]})),
          K("end", REL, pelvis_mm=[0, 10, -42], bones=SLUMP),
      ])
    W("select", "Character select: bouncing lightly in guard, ready, a confident look at the camera.",
      {"frames": 60, "loop": True}, loop([
          K("start", pelvis_mm=[0, 0, -60], bones={"head": [-8, 10, 0]}),
          K("25%", pelvis_mm=[0, 0, -85], bones={"head": [-6, 10, 0], "spine_02": [6, 0, 0], "bx_sash_01": [-8, 0, 0]}),
          K("50%", pelvis_mm=[0, 0, -60], bones={"head": [-8, 10, 0]}),
          K("75%", pelvis_mm=[0, 0, -85], bones={"head": [-6, 10, 0], "spine_02": [6, 0, 0], "bx_sash_01": [-8, 0, 0]}),
      ]))
    W("select_b", "Character select, second: relaxed, she tucks the hair behind her ear with the left hand and smiles.",
      {"frames": 60, "loop": True}, loop([
          K("start", REL),
          K("30%", REL, bones={"clavicle_l": [0, 0, -15], "upperarm_l": [-10, 0, -40], "lowerarm_l": [0, 0, -140], "hand_l": [20, 0, 0], "head": [5, 10, 8]}),
          K("60%", REL, bones={"clavicle_l": [0, 0, -15], "upperarm_l": [-15, 0, -38], "lowerarm_l": [0, 0, -135], "hand_l": [10, 0, 0], "head": [5, 12, 6]}),
      ]))
    TB = {"pelvis": [0, -25, 0], "spine_02": [-4, 0, 0], "head": [-10, 15, 0], "clavicle_l": [0, 0, -10], "upperarm_l": [-25, 0, -70], "lowerarm_l": [0, 0, -15]}
    W("taunt", "Taunt: she stretches the lead hand out, palm up, and beckons twice with the fingers, chin raised.",
      {"frames": 60}, [
          K("start"),
          K(12, pelvis_mm=[0, 10, -50], bones=B(TB, {"hand_l": [0, 0, 0]})),
          K(20, pelvis_mm=[0, 10, -50], bones=B(TB, {"hand_l": [-55, 0, 0], "lowerarm_l": [0, 0, -40]})),
          K(28, pelvis_mm=[0, 10, -50], bones=B(TB, {"hand_l": [0, 0, 0]})),
          K(36, pelvis_mm=[0, 10, -50], bones=B(TB, {"hand_l": [-55, 0, 0], "lowerarm_l": [0, 0, -40]})),
          K(44, pelvis_mm=[0, 10, -50], bones=B(TB, {"hand_l": [0, 0, 0]})),
          K("end"),
      ])
    W("wait", "Waiting (long idle): relaxed, slow breathing, she looks around and rolls a shoulder.",
      {"frames": 96, "loop": True}, loop([
          K("start", REL),
          K("25%", REL, pelvis_mm=[0, 0, -20], bones={"head": [0, 30, 0], "neck_01": [0, 10, 0]}),
          K("50%", REL, pelvis_mm=[0, 0, -15], bones={"head": [5, 0, 0], "clavicle_r": [10, 0, 10], "upperarm_r": [-68, 0, 12]}),
          K("75%", REL, pelvis_mm=[0, 0, -20], bones={"head": [0, -20, 0], "neck_01": [0, -8, 0]}),
      ]))
    W("outro", "Outro after the match: she lowers her guard, bows to the opponent, straightens and raises a hand in a short wave.",
      {"frames": 150}, [
          K("start"),
          K(20, REL),
          K(45, REL, pelvis_mm=[0, 40, -25], bones={"pelvis": [10, -15, 0], "spine_02": [12, 0, 0], "spine_04": [10, 0, 0], "neck_01": [10, 5, 0], "head": [15, 10, 0], "upperarm_l": [-75, 0, -12], "upperarm_r": [-75, 0, 12]}),
          K(65, REL, pelvis_mm=[0, 40, -25], bones={"pelvis": [10, -15, 0], "spine_02": [12, 0, 0], "spine_04": [10, 0, 0], "neck_01": [10, 5, 0], "head": [15, 10, 0], "upperarm_l": [-75, 0, -12], "upperarm_r": [-75, 0, 12]}),
          K(85, REL),
          K(100, REL, bones={"clavicle_r": [0, 0, 20], "upperarm_r": [40, 0, 30], "lowerarm_r": [0, 0, 60], "hand_r": [0, 0, 20]}),
          K(110, REL, bones={"clavicle_r": [0, 0, 20], "upperarm_r": [40, 0, 30], "lowerarm_r": [0, 0, 60], "hand_r": [0, 0, -25]}),
          K(120, REL, bones={"clavicle_r": [0, 0, 20], "upperarm_r": [40, 0, 30], "lowerarm_r": [0, 0, 60], "hand_r": [0, 0, 20]}),
          K(135, REL),
          K("end", REL),
      ])
    print("rest ok")

