"""Judge round 2 rework of mia: jumping attacks and the distinctness pass (runs after mia_gen_edits)."""
import copy
import json
import math
import sys
from pathlib import Path


def B(*ds, **kw):
    out = {}
    for d in ds:
        out.update(d)
    out.update(kw)
    return out


FKB = {"leg_l": 0, "leg_r": 0}


def run():
    from mia_gen_common import K, T, at, write, leg, blend

    def tuck(f_l, f_r, lean=0):
        return B(leg(*f_l, side="l", lean=lean), leg(*f_r, side="r", lean=lean))

    A0 = dict(root_mm=[0, 0, 380], ik=FKB, bones=B(tuck((150, 480), (-30, 560)), {"spine_02": [10, 0, 0], "head": [-10, 20, 0]}))

    # ---------------------------------------------------------------- jp_rk: leaning far back, the rear leg spears out long
    LB = -34  # pelvis pitch: leaning back swings the legs forward
    t = T(root_mm=[0, 0, 430], ik=FKB, bones=B(leg(150, 260, side="l", lean=LB), leg(800, 260, out=4, side="r", lean=LB, foot=30),
          {"pelvis": [LB, -45, 0], "spine_02": [-14, 0, 0], "spine_04": [-10, 12, 0], "neck_01": [10, 0, 0], "head": [18, 22, 0],
           "clavicle_l": [0, 0, -10], "upperarm_l": [-20, 0, 15], "lowerarm_l": [0, 0, -25],
           "clavicle_r": [0, 0, 10], "upperarm_r": [-25, 0, -10], "lowerarm_r": [0, 0, 30],
           "bx_sash_01": [45, 0, 0], "bx_hair_back": [30, 0, 0]}))
    ss = lambda u: round(u * u * (3 - 2 * u), 3)
    # recovery: one eased move from the extended kick back to the tuck the jump lands from
    rec_k = [blend(at(t, "active_end"), K("end", **A0), ss(n / 10), f"active_end+{n}") for n in range(1, 10)]
    write("jp_rk", "Jumping right kick (air, mid): she throws her shoulders far back, arms flung wide, and spears the straight rear leg out long and level while the lead knee stays tucked.",
          {"move": "mia.jp_rk"}, [K("start", **A0),
           *[blend(K("start", **A0), at(t, "hit"), round(u * u * (3 - 2 * u), 3), f"hit-{n}") for n, u in ((n, (9 - n) / 9) for n in range(8, 0, -1))],
           at(t, "hit"), at(t, "active_end"), *rec_k,
           K("end", **A0)], target=t)

    # ---------------------------------------------------------------- jp_rp: knees tucked under, the fist drives down at the opponent
    LF = 20
    t = T(root_mm=[0, 0, 430], ik=FKB, bones=B(tuck((120, 300), (-10, 320), lean=LF),
          {"pelvis": [LF, 10, 0], "spine_02": [14, 0, 0], "spine_03": [6, 4, 0], "spine_04": [10, 6, 0], "neck_01": [-12, 0, 0], "head": [-18, -8, 0],
           "clavicle_r": [0, 0, 22], "upperarm_r": [-18, 0, 50], "lowerarm_r": [0, 0, 4], "hand_r": [0, 0, -10],
           "clavicle_l": [0, 0, -8], "upperarm_l": [-62, 0, -40], "lowerarm_l": [0, 0, -120],
           "bx_sash_01": [35, 0, 0], "bx_hair_back": [20, 0, 0]}))

    def arm_r(x, z, el):
        return {"upperarm_r": [x, 0, z], "lowerarm_r": [0, 0, el]}
    cock = K("hit-6", root_mm=[0, 0, 418], ik=FKB, bones=B(tuck((130, 330), (0, 350), lean=6), arm_r(-10, 20, 135), {"pelvis": [6, -10, 0], "spine_02": [2, 0, 0], "spine_04": [0, -8, 0], "clavicle_r": [0, 0, -5], "upperarm_l": [-55, 0, -40], "lowerarm_l": [0, 0, -115]}))
    write("jp_rp", "Jumping right down-punch (air, mid overhead): both knees snap up under her, the rear fist cocks high by the ear and drives diagonally down at the opponent's head.",
          {"move": "mia.jp_rp"}, [K("start", **A0),
           K("hit-10", root_mm=[0, 0, 405], ik=FKB, bones=B(tuck((140, 400), (20, 420), lean=0), arm_r(-40, 30, 120), {"spine_02": [4, 0, 0], "head": [-10, 10, 0], "upperarm_l": [-50, 0, -45], "lowerarm_l": [0, 0, -110]})),
           cock, blend(cock, at(t, "hit"), 0.2, "hit-4"), blend(cock, at(t, "hit"), 0.62, "hit-2"),
           at(t, "hit"), at(t, "active_end"),
           K("active_end+5", root_mm=[0, 0, 405], ik=FKB, bones=B(tuck((140, 380), (10, 400), lean=10), arm_r(-50, 45, 90), {"pelvis": [10, 5, 0], "spine_02": [8, 0, 0], "upperarm_l": [-55, 0, -40], "lowerarm_l": [0, 0, -110]})),
           K("end", **A0)], target=t)

    # ---------------------------------------------------------------- punch distinctness: cross, body hook, uppercut
    import mia_gen_common as common
    import clip_timing as CT

    def load(n):
        return json.loads((common.OUT / f"{n}.json").read_text())

    def save(n, d):
        (common.OUT / f"{n}.json").write_text(json.dumps(d, indent=1) + "\n")

    def reshape(name, hit, anchor, about="", rec=None, top=None, morph=True):
        """Replace the hit pose of a punch: the hit and active_end keys take `hit` (bones / pelvis_mm / feet_rot, merged
        over the old key), the keys between `anchor` and the hit are re-blended from the anchor key toward it (smoothstep
        by frame), and `rec` {at: fields} adjusts recovery keys. The target follows the new hit key."""
        d = load(name)
        total, an = CT.clip_frames("mia", d)
        fr = lambda k: common._time(k["at"], an, total)
        keys = d["keys"]
        def merged(k):
            k = copy.deepcopy(k)
            for f, v in hit.items():
                if isinstance(v, dict):
                    k.setdefault(f, {}).update(copy.deepcopy(v))
                else:
                    k[f] = copy.deepcopy(v)
            return k
        ia = next(i for i, k in enumerate(keys) if k["at"] == anchor)
        ih = next(i for i, k in enumerate(keys) if k["at"] == "hit")
        ie = next(i for i, k in enumerate(keys) if k["at"] == "active_end")
        old_hit = copy.deepcopy(keys[ih])
        keys[ih] = merged(keys[ih])
        keys[ie] = merged(keys[ie])
        fa, fh = fr(keys[ia]), fr(keys[ih])

        def val(k, field, sub):
            v = (k.get(field) or {}).get(sub) if field != "pelvis_mm" else k.get("pelvis_mm")
            if v is not None:
                return v
            if field == "bones":
                return common._base(k.get("pose"), sub)
            if field == "pelvis_mm":
                return common._base(k.get("pose"), "pelvis_mm")
            return common._lib_get(k.get("pose"), field, sub)

        # morph: the keys between the anchor and the hit keep their own motion and shift by the hit's change (smoothstep);
        # otherwise they are re-blended from the anchor key to the new hit
        for i in range(ia + 1, ih):
            if not morph:
                u = (fr(keys[i]) - fa) / (fh - fa)
                keys[i] = common.blend(keys[ia], keys[ih], round(u * u * (3 - 2 * u), 3), keys[i]["at"])
                continue
            k = keys[i]
            u = (fr(k) - fa) / (fh - fa)
            w = u * u * (3 - 2 * u)
            for field, v in hit.items():
                subs = [None] if field == "pelvis_mm" else list(v)
                for sub in subs:
                    a, b, c = val(k, field, sub), val(old_hit, field, sub), val(keys[ih], field, sub)
                    if a is None or b is None or c is None:
                        continue
                    nv = [round(a[j] + (c[j] - b[j]) * w, 1) for j in range(3)]
                    if field == "pelvis_mm":
                        k["pelvis_mm"] = nv
                    else:
                        k.setdefault(field, {})[sub] = nv
        for at_, fields in (rec or {}).items():
            k = next(k for k in keys if k["at"] == at_)
            for f, v in fields.items():
                if isinstance(v, dict):
                    k.setdefault(f, {}).update(copy.deepcopy(v))
                else:
                    k[f] = copy.deepcopy(v)
        d["target"] = {f: v for f, v in copy.deepcopy(keys[ih]).items() if f != "at"}
        d["about"] = about
        d.update(top or {})
        save(name, d)

    # st_rp: a cross: hips and shoulders turn in hard behind the rear fist, the rear heel pivots out
    reshape("st_rp", {"pelvis_mm": [0, -120, -80], "feet_rot": {"leg_r": [0, 0, 0]},
                      "bones": {"pelvis": [4, 24, 0], "spine_02": [8, 0, 0], "spine_03": [2, 10, 0], "spine_04": [6, 12, 0],
                                "neck_01": [0, -18, 0], "head": [-8, -28, 0], "clavicle_r": [0, 0, 26], "upperarm_r": [22, 0, 32], "lowerarm_r": [0, 0, 0],
                                "hand_r": [0, 0, -15], "upperarm_l": [-60, 0, -50], "lowerarm_l": [0, 0, -138], "bx_sash_01": [10, 0, 10]}},
            "start", "Standing right cross (high): she turns the hips and shoulders in hard behind the rear fist, the rear heel pivots out and the arm locks out across the centre line at the chin.",
            top={"pivot_on_ball": ["leg_r"]},
            rec={"hit-6": {"bones": {"upperarm_r": [-58, 0, 42], "lowerarm_r": [0, 0, 118]}}})
    # ds_rp: a body hook: low in the lunge, the rear arm bent square swings round at rib height
    reshape("ds_rp", {"feet_rot": {"leg_r": [24, 0, -8]},
                      "bones": {"pelvis": [12, 14, 0], "spine_02": [14, 0, 0], "spine_03": [2, 8, 0], "spine_04": [8, 14, 0], "head": [-14, -16, 0],
                                "clavicle_r": [0, 0, 10], "upperarm_r": [5, 40, 25], "lowerarm_r": [0, 0, 95], "hand_r": [0, 0, 0],
                                "upperarm_l": [-62, 0, -45], "lowerarm_l": [0, 0, -138]}},
            "hit-7", about="Dash right body hook (mid, crumples on counter): out of the dash she drops low into the lunge, turns the hips in and swings the rear arm, bent square, round into the ribs.")
    # wu_rp: an uppercut: rising out of the crouch, the rear fist drives straight up under the chin, elbow tight
    reshape("wu_rp", {"pelvis_mm": [0, -50, -250], "feet_rot": {"leg_r": [30, 0, -26]},
                      "bones": {"pelvis": [10, -14, 0], "spine_02": [6, 0, 0], "spine_04": [0, 10, 0], "head": [-8, -12, 0],
                                "clavicle_r": [0, 0, 12], "upperarm_r": [-28, 80, 48], "lowerarm_r": [0, 0, 98],
                                "upperarm_l": [-94, 0, -6], "lowerarm_l": [0, 0, -6]}},
            "hit-8", about="Wakeup right uppercut (mid, launches on counter): she springs up off her back into a half crouch and the rear fist drives straight up under the chin, elbow tight, body rising behind it.")

    # ds_lk: the body rolls onto the lead side and the lead hand plants on the floor behind, on the camera side
    reshape("ds_lk", {"bones": {"pelvis": [-36, -10, 0], "spine_02": [-8, 0, -12], "spine_04": [-6, 0, -12],
                                "clavicle_l": [0, 0, 10], "upperarm_l": [-40, 0, 80], "lowerarm_l": [0, 0, -6]}},
            "start", about="Dash left slide kick (low, knocks down): she drops low onto the lead hip, the lead hand planted on the floor behind her, and the straight lead leg skims along the floor at the ankles.",
            rec={"hit-4": {"bones": {"spine_02": [-6, 0, -8], "spine_04": [-4, 0, -8]}},
                 "active_end+8": {"bones": {"pelvis": [-24, -12, 2], "spine_02": [-5, 0, -6], "spine_04": [-4, 0, -6],
                                            "clavicle_l": [0, 0, 4], "upperarm_l": [-52, 0, 10], "lowerarm_l": [0, 0, -70]}}})
