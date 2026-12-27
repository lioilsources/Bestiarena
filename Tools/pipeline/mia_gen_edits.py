"""Edits of mia pose files after judge round 1: punches, wakeups, sweeps, throw; applied on top of the generated or hand-made files."""
import copy
import json
import math
import sys
from pathlib import Path


def run():
    from mia_gen_common import OUT
    ONLY = set()


    def load(n):
        return json.loads((OUT / f"{n}.json").read_text())


    def save(n, d):
        (OUT / f"{n}.json").write_text(json.dumps(d, indent=1) + "\n")


    def keyat(d, at):
        for k in d["keys"]:
            if k["at"] == at:
                return k
        raise KeyError(at)


    def setk(k, **kw):
        for f, v in kw.items():
            if isinstance(v, dict) and isinstance(k.get(f), dict):
                k[f].update(v)
            else:
                k[f] = v


    def retarget(d):
        """target = the hit key (the design pose), so the silhouette check compares the intended shape."""
        hk = copy.deepcopy(keyat(d, "hit"))
        hk.pop("at")
        d["target"] = hk


    if not ONLY or "st_rp" in ONLY:
        # the whole key list is written here (not patched), so the later reshape in mia_gen_round2 always starts
        # from the same keys and the generator stays idempotent
        d = load("st_rp")
        d["keys"] = [
            {"at": "start", "pose": "guard"},
            {"at": "hit-6", "pose": "guard", "pelvis_mm": [0, -10, -68], "bones": {"pelvis": [0, -32, 0], "spine_04": [4, -8, 0], "upperarm_r": [-60, 0, 42], "lowerarm_r": [0, 0, 125]}},
            {"at": "hit-3", "pose": "guard", "pelvis_mm": [0, -80, -76], "bones": {"pelvis": [0, -8, 0], "spine_03": [1, 4, 0], "spine_04": [5, 2, 0], "head": [-7, 0, 0], "clavicle_r": [0, 0, 16], "upperarm_r": [0, 0, 45], "lowerarm_r": [0, 0, 55], "upperarm_l": [-60, 0, -40], "lowerarm_l": [0, 0, -132]}, "feet_rot": {"leg_r": [0, 0, -12]}},
            {"at": "hit", "pose": "guard", "pelvis_mm": [0, -140, -80], "bones": {"pelvis": [2, 5, 0], "spine_02": [8, 0, 0], "spine_03": [2, 8, 0], "spine_04": [6, 8, 0], "neck_01": [0, -14, 0], "head": [-8, -20, 0], "clavicle_r": [0, 0, 24], "upperarm_r": [26, 0, 38], "lowerarm_r": [0, 0, 0], "upperarm_l": [-62, 0, -38], "lowerarm_l": [0, 0, -138], "bx_sash_01": [10, 0, -6], "hand_r": [0, 0, -15]}, "feet_rot": {"leg_r": [0, 0, -2]}},
            {"at": "active_end", "pose": "guard", "pelvis_mm": [0, -142, -80], "bones": {"pelvis": [2, 5, 0], "spine_02": [8, 0, 0], "spine_03": [2, 8, 0], "spine_04": [6, 8, 0], "neck_01": [0, -14, 0], "head": [-8, -20, 0], "clavicle_r": [0, 0, 24], "upperarm_r": [25, 0, 39], "lowerarm_r": [0, 0, 0], "upperarm_l": [-62, 0, -38], "lowerarm_l": [0, 0, -138], "bx_sash_01": [10, 0, -6], "hand_r": [0, 0, -15]}, "feet_rot": {"leg_r": [0, 0, -2]}},
            {"at": "hit+8", "pose": "guard", "pelvis_mm": [0, -40, -66], "bones": {"pelvis": [0, -10, 0], "upperarm_r": [-30, 0, 55], "lowerarm_r": [0, 0, 95], "bx_sash_01": [-6, 0, 4]}, "feet_rot": {"leg_r": [0, 0, -18]}},
            {"at": "end", "pose": "guard"}]
        retarget(d); d["about"] = "Standing right straight (high): the rear shoulder drives through and the arm locks out level at shoulder height, longer than the jab, the hips turning in behind it."
        save("st_rp", d)


    def edit(name, at_bones, about=None, pel=None):
        """at_bones: {at: {bone: value}}; pel: {at: pelvis_mm}."""
        d = load(name)
        for at_, bones in at_bones.items():
            keyat(d, at_).setdefault("bones", {}).update(copy.deepcopy(bones))
        for at_, p in (pel or {}).items():
            keyat(d, at_)["pelvis_mm"] = p
        retarget(d)
        if about:
            d["about"] = about
        save(name, d)


    if not ONLY or "ds_rp" in ONLY:
        H = {"pelvis": [10, -10, 0], "spine_02": [12, 0, 0], "spine_04": [8, 12, 0], "clavicle_r": [0, 0, 22], "upperarm_r": [28, 0, 40],
             "lowerarm_r": [0, 0, 3], "upperarm_l": [-60, 0, -40], "lowerarm_l": [0, 0, -135], "head": [-12, -10, 0]}
        edit("ds_rp", {"hit-3": {"pelvis": [10, -12, 0], "upperarm_r": [0, 0, 48], "lowerarm_r": [0, 0, 70], "clavicle_r": [0, 0, 15]},
                       "hit": H, "active_end": dict(H, upperarm_r=[27, 0, 41]),
                       "active_end+8": {"upperarm_r": [-40, 0, 48], "lowerarm_r": [0, 0, 110]}},
             about="Dash right lunge punch (mid, crumples on counter): out of the dash she sinks into a long low lunge and the rear fist spears straight out at chest height, the lead hand pulled back to the ribs.")

    if not ONLY or "cr_lp" in ONLY:
        H = {"pelvis": [20, -22, 0], "spine_02": [14, -12, 0], "spine_04": [12, -18, 0], "clavicle_l": [0, 0, -24], "upperarm_l": [-16, 0, -62],
             "lowerarm_l": [0, 0, -4], "upperarm_r": [-55, 0, 45], "lowerarm_r": [0, 0, 135], "head": [-18, 28, 0]}
        edit("cr_lp", {"hit-6": {"upperarm_l": [-62, 0, -45], "lowerarm_l": [0, 0, -128]},
                       "hit-3": {"pelvis": [15, -22, 0], "spine_02": [12, -8, 0], "spine_04": [10, -12, 0], "upperarm_l": [-38, 0, -64], "lowerarm_l": [0, 0, -60], "clavicle_l": [0, 0, -15]},
                       "hit": H, "active_end": dict(H, upperarm_l=[-15, 0, -63])},
             pel={"hit": [0, -45, -412], "active_end": [0, -46, -412], "hit-3": [0, -25, -408]},
             about="Crouching left low punch: from the crouch she drops the lead shoulder forward and drives the straight arm out low at the shins.")

    # jp_rp: rewritten whole in mia_gen_round2

    def wake(name, sit_at, plant, release, crouch_from, crouch_to, mid_at, mid_w=0.5, mid0=0.55, mid_r=None, sit_b=None, sit_to=None, extra=None):
        """Get-up key between lying (f1) and sitting; the hands push on the floor from the sit until `release` (the plant
        arms fade out by frame); the crouch -> guard ending spread over two keys."""
        from mia_gen_common import blend, _time
        import clip_timing as CT
        d = load(name)
        total, an = CT.clip_frames("mia", {"move": d["move"]})
        fr = lambda k: _time(k["at"], an, total)
        ks = d["keys"]
        sit = keyat(d, sit_at)
        f_sit = fr(sit)
        if sit_b:
            sit["bones"].update(copy.deepcopy(sit_b))
        if sit_to:
            sit["at"] = sit_to
            f_sit = sit_to
        for k in ks[1:]:
            f = fr(k)
            if f_sit <= f < release:
                w = 1.0 if f == f_sit else max(0.0, 1 - (f - f_sit) / (release - f_sit)) ** 0.7
                b = k.setdefault("bones", {})
                for bn, v in plant.items():
                    cur = b.get(bn, [0, 0, 0])
                    b[bn] = [round(cur[i] + (v[i] - cur[i]) * w, 1) for i in range(3)]
        down = ks[0]
        mid = blend(down, sit, mid0, max(2, f_sit - 2))
        mid["pose"] = "down"
        if mid_r is not None:
            alt = blend(down, sit, mid_r, 0)
            for bn in ("upperarm_r", "lowerarm_r", "clavicle_r"):
                if bn in alt["bones"]:
                    mid["bones"][bn] = alt["bones"][bn]
        for bn, v in plant.items():
            mid["bones"][bn] = list(v)
        ks.insert(1, mid)
        ck = keyat(d, crouch_from)
        ck["at"] = crouch_to
        ck.setdefault("feet", {}).setdefault("leg_r", [-142, 151, 143])
        ck.setdefault("feet_rot", {}).setdefault("leg_r", [30, 0, -30])
        end = ks[-1]
        end.setdefault("feet", {}).setdefault("leg_r", [-120, 190, 85])
        end.setdefault("feet_rot", {}).setdefault("leg_r", [0, 0, -30])
        ks.insert(len(ks) - 1, blend(ck, end, mid_w, mid_at))
        if extra:
            extra(d)
        save(name, d)


    PL = {"upperarm_l": [-50, 0, 15], "lowerarm_l": [0, 0, -25], "clavicle_l": [0, 0, 6]}
    PR = {"upperarm_r": [-50, 0, -15], "lowerarm_r": [0, 0, 25], "clavicle_r": [0, 0, -6]}
    if not ONLY or "wu_rp" in ONLY:
        wake("wu_rp", 5, PL, 12, "end-4", "end-8", "end-4", mid_w=0.7, mid_r=0.68, sit_b={"upperarm_r": [-30, 0, 38], "lowerarm_r": [0, 0, 88]})


    if not ONLY or "wu_lk" in ONLY:
        from mia_gen_common import K, blend, CFK, write
        GU = load("getup")["keys"]
        SITB = {"spine_02": [20, 0, 0], "spine_04": [15, 0, 0], "head": [10, 10, 0], "thigh_l": [-80, 0, -8], "calf_l": [120, 0, 0],
                "thigh_r": [-75, 0, 8], "calf_r": [115, 0, 0], "root": [-64, 0, 0]}
        SITB.update(PL); SITB.update(PR); SITB["lowerarm_r"] = [0, 0, 12]
        SF = {"leg_l": [158, 292, 153], "leg_r": [-163, 260, 132]}
        LFK = {"leg_l": 0, "leg_r": 1}
        sit = K(6, "down", pelvis_mm=[0, 112, -239], ik=LFK, feet=SF, bones=SITB)
        down = K("start", "down")
        m2 = blend(down, sit, 0.14, 2); m2["pose"] = "down"
        m3 = blend(down, sit, 0.66, 4); m3["pose"] = "down"; m3["bones"].update(PL); m3["bones"].update(PR)
        ch = K(7, "down", pelvis_mm=[0, 115, -235], ik=LFK, feet=SF, bones=dict(SITB, thigh_l=[-90, 0, -8], calf_l=[130, 0, 0], root=[-65, 0, 0], spine_02=[18, 0, 0]))
        HB = dict(SITB, thigh_l=[-16, 0, -4], calf_l=[4, 0, 0], foot_l=[-20, 0, 0], root=[-68, 0, 0], spine_02=[14, 0, 0], spine_04=[12, 0, 0],
                  head=[16, 10, 0], upperarm_l=[-47, 0, 15], upperarm_r=[-47, 0, -15])
        # at the hit the support leg's knee drops out to the side, so the straight kicking leg reads clearly
        SFH = {"leg_l": SF["leg_l"], "leg_r": [-340, -20, 95]}
        hit = K("hit", "down", pelvis_mm=[0, 118, -232], ik=LFK, feet=SFH, bones=HB)
        ae = K("active_end", "down", pelvis_mm=[0, 118, -232], ik=LFK, feet=SFH, bones=dict(HB, thigh_l=[-15, 0, -4], calf_l=[3, 0, 0]))
        back = K(17, "down", pelvis_mm=[0, 112, -239], ik=LFK, feet=SF, bones=dict(SITB, root=[-60, 0, 0], thigh_l=[-50, 0, -6], calf_l=[55, 0, 0]))
        back["feet_rot"] = {"leg_r": [0, 0, 0]}
        g10 = copy.deepcopy(GU[2]); g10["at"] = 23; g10["ik"] = {"leg_l": 0}
        g12 = copy.deepcopy(GU[3]); g12["at"] = 26; g12["ik"] = {"leg_l": 0}
        gm = blend(g10, g12, 0.3, 0)
        gm["feet"] = {"leg_r": [-142, 151, 185]}
        cr0 = K(29, "crouch", ik={"leg_l": 0}, bones=dict(CFK["l"], root=[-2, 0, 0]))
        cr1 = K(30, "crouch", ik={"leg_l": 1}, bones=dict(CFK["l"]), feet={"leg_r": [-142, 151, 143]}, feet_rot={"leg_r": [30, 0, -30]})
        end = K("end", "guard", feet={"leg_r": [-120, 190, 85]}, feet_rot={"leg_r": [0, 0, -30]})
        mid = blend(cr1, end, 0.45, "end-2")
        mid2 = blend(cr1, end, 0.86, "end-1")
        g12["bones"]["root"] = [-18, 0, 0]
        ARMS = ("upperarm_l", "lowerarm_l", "upperarm_r", "lowerarm_r", "clavicle_l", "clavicle_r")
        rise = []
        for f in range(18, 26):
            u = ((f - 17) / 9) ** 1.7  # eases out of the seat: still low on the hands at f20, then rocks up
            w = round(u * u * (3 - 2 * u), 3)
            k = blend(back, g12, w, f)
            lean = math.sin(math.pi * min(1.0, w / 0.8))
            for bn, z in (("spine_02", 6), ("spine_04", 5)):
                k["bones"][bn][2] = round(k["bones"][bn][2] + z * lean, 1)
            rise.append(k)
        steps = []
        for w, f, lf in ((0.3, 27, 0.3), (0.75, 28, 0.55)):
            k = blend(g12, cr0, w, f)
            k["bones"]["thigh_l"][0] -= 14 * lf
            k["bones"]["calf_l"][0] += 24 * lf
            steps.append(k)
        k15 = blend(ae, back, 0.3, 15)
        k16 = blend(ae, back, 0.7, 16)
        for kk, w, lift in ((k15, 0.3, 45), (k16, 0.75, 30)):
            a, b = SFH["leg_r"], SF["leg_r"]
            kk["feet"] = {"leg_l": SF["leg_l"], "leg_r": [round(a[i] + (b[i] - a[i]) * w) + (lift if i == 2 else 0) for i in range(3)]}
        # arms: one smooth move from the floor support (back) to the crouch guard over the whole rise
        from mia_gen_common import _base
        for k in rise + [g12] + steps:
            u = min(1.0, max(0.0, k["at"] - 17) / 12)
            v = u * u * (3 - 2 * u)
            for bn in ARMS:
                a = back["bones"].get(bn, _base("down", bn))
                b = _base("crouch", bn)
                k["bones"][bn] = [round(a[i] + (b[i] - a[i]) * v, 1) for i in range(3)]
        keys = [down, m2, m3, sit, blend(sit, hit, 0.12, "hit-4"), blend(sit, hit, 0.4, "hit-3"), blend(sit, hit, 0.72, "hit-2"), blend(sit, hit, 0.93, "hit-1"), hit, ae,
                k15, k16, back, *rise, g12, *steps, cr0, cr1, mid, mid2, end]
        tgt = {k: v for k, v in hit.items() if k != "at"}
        import mia_gen_common as common
        common._write0("wu_lk", "Wakeup left low kick: from her back she sits up onto both hands, leans back on them and snaps the straight lead leg out low along the floor at the shins, then rocks up through a crouch into guard.",
              {"move": "mia.wu_lk"}, keys, target=tgt)


    if not ONLY or "wu_rk" in ONLY:
        def straighter(d):
            for at_ in ("hit", "active_end"):
                k = keyat(d, at_)
                k["bones"].update({"thigh_r": [-92, 0, 0], "calf_r": [38, 0, 0], "foot_r": [-25, 0, 0]})
            from mia_gen_common import blend
            d["keys"].remove(keyat(d, "hit-4"))
            k9, h = keyat(d, 9), keyat(d, "hit")
            for f in range(10, 16):
                t = (f - 9) / 7
                b = blend(k9, h, round(t * t * (3 - 2 * t), 3), f)
                b["ik"] = {"leg_r": 0}
                d["keys"].insert(d["keys"].index(h), b)
            retarget(d)
            d["about"] = "Wakeup right rising kick (mid): she pushes up off her back on both hands onto the lead foot, one hand still trailing on the floor, and drives the rear heel straight up into the stomach, body still low and leaning back."
        wake("wu_rk", 5, dict(PL, upperarm_l=[-48, 0, 13], lowerarm_l=[0, 0, -29]), 12, "end-5", "end-8", "end-4", mid_w=0.6, extra=straighter, mid_r=0.6, mid0=0.66, sit_b={"upperarm_r": [-44, 0, -2], "lowerarm_r": [0, 0, 50]})


    if not ONLY or "cr_lk" in ONLY:
        d = load("cr_lk")
        for at_, foot, pel in (("hit", [-190, -740, 100], [-30, 110, -385]), ("active_end", [-200, -748, 100], [-30, 110, -385])):
            k = keyat(d, at_)
            k["feet"]["leg_l"] = foot
            k["pelvis_mm"] = pel
            k["bones"].update({"pelvis": [-2, -55, -6], "spine_02": [6, 8, -4], "spine_04": [4, 14, -4], "head": [-10, 40, 0],
                               "upperarm_l": [-35, 0, -45], "lowerarm_l": [0, 0, -95]})
            k["feet_rot"]["leg_l"] = [-30, 0, -40]
        k = keyat(d, "hit-7")
        k["bones"]["pelvis"] = [4, -32, -4]
        k = keyat(d, "active_end+7")
        k["feet"]["leg_l"] = [60, -320, 150]
        k.setdefault("bones", {})["pelvis"] = [4, -35, -2]
        retarget(d)
        d["about"] = "Crouching left sweep (low): from the crouch she turns the hips and swings the nearly straight lead leg out long and low across the floor at the ankles."
        save("cr_lk", d)


    DSU, DSZ = [-58, 0, -58], -560
    if not ONLY or "ds_lk" in ONLY:
        d = load("ds_lk")
        HP = {"pelvis": [-36, -10, 30], "spine_02": [-8, 0, 15], "spine_04": [-6, 0, 15], "clavicle_r": [0, 0, -15],
              "upperarm_r": DSU, "lowerarm_r": [0, 0, 4], "head": [12, 10, -10]}
        for at_ in ("hit", "active_end"):
            k = keyat(d, at_)
            k["bones"].update(copy.deepcopy(HP))
            k["pelvis_mm"] = [0, 120, DSZ]
        k = keyat(d, "hit-4"); k["bones"].update({"pelvis": [-27, -12, 9], "spine_02": [-6, 0, 8], "upperarm_r": [(DSU[0] - 62) / 2, 0, -38]})
        k["pelvis_mm"] = [0, 95, (DSZ - 420) / 2]
        k = keyat(d, "active_end+8"); k["bones"].update({"pelvis": [-24, -12, 5], "upperarm_r": [(DSU[0] - 62) / 2, 0, -32]})
        retarget(d)
        d["about"] = "Dash left slide kick (low, knocks down): she drops onto the rear hip with the rear hand planted on the floor behind her and the straight lead leg skims along the floor at the ankles."
        save("ds_lk", d)


    if not ONLY or "jp_lk" in ONLY:
        from mia_gen_common import blend
        d = load("jp_lk")
        H = {"thigh_l": [-60, 0, 0], "calf_l": [8, 0, 0], "foot_l": [25, 0, 0], "thigh_r": [8, 0, 0], "calf_r": [75, 0, 0], "foot_r": [-30, 0, 0],
             "pelvis": [-10, -40, 0], "spine_02": [-6, 0, 0], "spine_04": [-4, 12, 0], "head": [0, 30, 0],
             "upperarm_l": [-60, 0, -50], "lowerarm_l": [0, 0, -120], "upperarm_r": [-50, 0, 10], "lowerarm_r": [0, 0, 70]}
        for at_ in ("hit", "active_end"):
            keyat(d, at_)["bones"].update(copy.deepcopy(H))
        keyat(d, "active_end")["bones"]["thigh_l"] = [-61, 0, 0]
        k5 = keyat(d, "hit-5")
        k5["bones"].update({"pelvis": [-6, -25, 0], "thigh_r": [-25, 0, 0], "calf_r": [95, 0, 0]})
        h = keyat(d, "hit")
        i = d["keys"].index(h)
        for w, at_, th, ca in ((0.3, "hit-3", -100, 105), (0.62, "hit-2", -88, 72), (0.88, "hit-1", -72, 34)):
            b = blend(k5, h, w, at_)
            b["bones"]["thigh_l"] = [th, 0, 0]
            b["bones"]["calf_l"] = [ca, 0, 0]
            d["keys"].insert(i, b); i += 1
        k = keyat(d, "active_end+5")
        k["bones"].update({"thigh_l": [-90, 0, 0], "calf_l": [100, 0, 0], "thigh_r": [-30, 0, 0], "calf_r": [95, 0, 0], "pelvis": [-8, -25, 0]})
        retarget(d)
        d["about"] = "Jumping left front kick (air, mid): in the air the hips open to the right and the straight lead leg snaps out diagonally down at the body, the rear leg trailing bent behind, arms out for balance."
        save("jp_lk", d)


    if not ONLY or "throw" in ONLY:
        # judge 2: both arms reach forward into the clinch at the hit, then pull, hip turn and a heave past her right side
        from mia_gen_common import K, blend
        d = load("throw")
        def tb(**b):
            return b
        GRAB = tb(pelvis=[0, -8, 0], spine_02=[12, 0, 0], spine_04=[6, 0, 0], head=[-6, 6, 0], bx_sash_01=[15, 0, 0],
                  clavicle_l=[0, 0, -22], upperarm_l=[20, 0, -36], lowerarm_l=[0, 0, -38], hand_l=[0, 0, 20],
                  clavicle_r=[0, 0, 22], upperarm_r=[20, 0, 34], lowerarm_r=[0, 0, 38], hand_r=[0, 0, -20])
        PULL = tb(pelvis=[0, 6, 0], spine_02=[2, 4, 0], spine_04=[-2, 6, 0], head=[-4, 4, 0], bx_sash_01=[8, 0, 0],
                  clavicle_l=[0, 0, -12], upperarm_l=[-24, 0, -40], lowerarm_l=[0, 0, -92], hand_l=[0, 0, 20],
                  clavicle_r=[0, 0, 12], upperarm_r=[-34, 0, 44], lowerarm_r=[0, 0, 104], hand_r=[0, 0, -20])
        TURN = tb(pelvis=[2, 14, 0], spine_02=[6, 14, 8], spine_04=[4, 16, 0], head=[0, -6, 0], bx_sash_01=[4, 0, 0],
                  clavicle_l=[0, 0, -20], upperarm_l=[-18, 0, -14], lowerarm_l=[0, 0, -78], hand_l=[0, 0, 20],
                  clavicle_r=[0, 0, 8], upperarm_r=[-24, 0, 66], lowerarm_r=[0, 0, 80], hand_r=[0, 0, -20])
        HEAVE = tb(pelvis=[8, 18, 0], spine_02=[22, 20, 12], spine_04=[14, 20, 0], head=[-10, -10, 0], bx_sash_01=[-6, 0, 0],
                   clavicle_l=[0, 0, -24], upperarm_l=[12, 0, 0], lowerarm_l=[0, 0, -50], hand_l=[0, 0, 10],
                   clavicle_r=[0, 0, 4], upperarm_r=[45, 0, 70], lowerarm_r=[0, 0, 16], hand_r=[0, 0, -10])
        FOLLOW = tb(pelvis=[6, 15, 0], spine_02=[18, 14, 8], spine_04=[10, 14, 0], head=[-8, -6, 0], bx_sash_01=[-2, 0, 0],
                    clavicle_l=[0, 0, -18], upperarm_l=[10, 0, -5], lowerarm_l=[0, 0, -55], hand_l=[0, 0, 10],
                    clavicle_r=[0, 0, 6], upperarm_r=[30, 0, 75], lowerarm_r=[0, 0, 35], hand_r=[0, 0, -10])
        REACH = blend(K(0, bones={}), K(0, bones=GRAB), 0.55, 0)["bones"]
        def key(at, bones, pel, rr=None):
            k = K(at, "guard", bones=bones)
            if pel is not None:
                k["pelvis_mm"] = pel
            if rr is not None:  # the rear foot pivots with the hips
                k["feet_rot"] = {"leg_r": [0, 0, rr]}
            return k
        d["keys"] = [K("start"), key("hit-4", REACH, [0, -40, -70]), key("hit-1", GRAB, [0, -75, -95]), key("hit", GRAB, [0, -80, -100]),
                     key("active_end", GRAB, [0, -80, -100]),
                     key("hit+6", PULL, [0, -20, -70], 6), key("hit+9", TURN, [0, -20, -95], 18),
                     key("hit+11", blend(K(0, bones=TURN), K(0, bones=HEAVE), 0.45, 0)["bones"], [0, -30, -115], 22),
                     key("hit+14", HEAVE, [0, -40, -130], 25), key("hit+17", FOLLOW, [0, -30, -115], 22),
                     key("end-6", blend(K(0, bones=FOLLOW), K(0, bones={}), 0.6, 0)["bones"], [0, -10, -80], -10), K("end")]
        d["about"] = ("Throw: both arms shoot forward into a clinch round the opponent's neck, she yanks them in to her chest, "
                      "turns her hips and heaves them round past her left side with a deep follow-through, then settles back into guard.")
        d["pivot_on_ball"] = ["leg_r"]
        retarget(d)
        save("throw", d)

