"""Move clips of mia (M5a, first pass): three passes run in order, a later pass overwrites a clip of an earlier one."""
import copy
import json
import math
import sys
from pathlib import Path


def run_a():
    from mia_gen_common import approach, blend, smoother, K, T, at, write, leg

    def B(*ds, **kw):
        out = {}
        for d in ds:
            out.update(d)
        out.update(kw)
        return out

    FKL, FKR, FKB = {"leg_l": 0}, {"leg_r": 0}, {"leg_l": 0, "leg_r": 0}
    CR_R = {"leg_r": [-142, 151, 143]}  # rear foot in the crouch (heel up), feet_rot from the lib pose

    # ---------------------------------------------------------------- crouch LP
    t = T(pose="crouch", pelvis_mm=[0, -40, -420], bones={"pelvis": [18, -22, 0], "spine_02": [14, 0, 0], "spine_04": [12, -6, 0],
          "head": [-22, 26, 0], "clavicle_l": [0, 0, -15], "upperarm_l": [-48, 0, -48], "lowerarm_l": [0, 0, -12],
          "upperarm_r": [-55, 0, 45], "lowerarm_r": [0, 0, 135], "bx_sash_01": [-10, 0, 5]})
    write("cr_lp", "Crouching left low punch: from the crouch she drops the lead shoulder and drives the fist straight down at the shins.",
          {"move": "mia.cr_lp"}, [K("start", "crouch"),
           K("hit-6", "crouch", pelvis_mm=[0, 30, -400], bones={"pelvis": [10, -22, 0], "upperarm_l": [-60, 0, -40], "lowerarm_l": [0, 0, -115]}),
           K("hit-3", "crouch", pelvis_mm=[0, -10, -410], bones={"pelvis": [14, -22, 0], "spine_02": [10, 0, 0], "upperarm_l": [-55, 0, -46], "lowerarm_l": [0, 0, -70]}),
           at(t, "hit"), at(t, "active_end"),
           K("hit+7", "crouch", pelvis_mm=[0, 10, -400], bones={"pelvis": [10, -22, 0], "upperarm_l": [-55, 0, -55], "lowerarm_l": [0, 0, -100]}),
           K("end", "crouch")], target=t)

    # ---------------------------------------------------------------- crouch RK: sweep, rear leg straight along the floor (FK)
    sw = leg(560, 330, out=55, side="r", lean=20, foot=-20)
    t = T(pose="crouch", pelvis_mm=[0, 30, -500], ik=FKR, bones=B(sw, {"pelvis": [20, 20, 0], "spine_02": [16, 0, 6], "spine_04": [14, 8, 6],
          "head": [-25, -15, 0], "upperarm_l": [-85, 0, -35], "lowerarm_l": [0, 0, -20], "upperarm_r": [-30, 0, -20],
          "lowerarm_r": [0, 0, 40], "bx_sash_01": [0, 0, -30]}))
    ch = leg(150, 250, out=25, side="r", lean=16)
    write("cr_rk", "Crouching right sweep (low, knocks down, hits a downed opponent): she sinks onto the lead leg, plants the left hand and swings the straight rear leg in a wide arc along the floor.",
          {"move": "mia.cr_rk"}, [K("start", "crouch"),
           K("hit-9", "crouch", pelvis_mm=[0, 20, -440], ik={"leg_r": 0.5}, bones=B({"pelvis": [14, 0, 0], "spine_02": [12, 0, 0], "upperarm_l": [-75, 0, -40], "lowerarm_l": [0, 0, -40]})),
           K("hit-5", "crouch", pelvis_mm=[0, 25, -480], ik=FKR, bones=B(ch, {"pelvis": [18, 10, 0], "spine_02": [14, 0, 4], "head": [-20, -5, 0], "upperarm_l": [-85, 0, -35], "lowerarm_l": [0, 0, -25]})),
           at(t, "hit"), at(t, "active_end", bones=B(t["bones"], leg(600, 330, out=40, side="r", lean=20, foot=-20))),
           K("active_end+8", "crouch", pelvis_mm=[0, 25, -470], ik=FKR, bones=B(ch, {"pelvis": [14, 10, 0], "upperarm_l": [-75, 0, -40], "lowerarm_l": [0, 0, -40]})),
           K("end-5", "crouch", ik={"leg_r": 0.6}),
           K("end", "crouch")], target=t)

    # ---------------------------------------------------------------- air moves: legs FK, root lifted like jp_rk
    def tuck(f_l=(200, 400), f_r=(60, 470), lean=0):
        return B(leg(*f_l, side="l", lean=lean), leg(*f_r, side="r", lean=lean))
    A0 = dict(root_mm=[0, 0, 380], ik=FKB, bones=B(tuck((150, 480), (-30, 560)), {"spine_02": [10, 0, 0], "head": [-10, 20, 0]}))

    t = T(root_mm=[0, 0, 400], ik=FKB, bones=B(tuck((260, 380), (220, 400)), {"pelvis": [-5, -32, 0], "spine_02": [6, 0, 0], "spine_04": [4, -8, 0], "head": [-8, 34, 0],
          "clavicle_l": [0, 0, -12], "upperarm_l": [8, 0, -50], "lowerarm_l": [0, 0, -16], "upperarm_r": [-50, 0, 30], "lowerarm_r": [0, 0, 130]}))
    write("jp_lp", "Jumping left jab (air, high): both knees pulled up together in front, the lead fist snaps out at head height.",
          {"move": "mia.jp_lp"}, [K("start", **A0),
           *approach(K("start", **A0), t, ws=smoother(6)),
           at(t, "hit"), at(t, "active_end"),
           K("active_end+5", root_mm=[0, 0, 390], ik=FKB, bones=B(tuck((220, 420), (120, 450)), {"pelvis": [-4, -28, 0], "upperarm_l": [-40, 0, -58], "lowerarm_l": [0, 0, -90]})),
           K("end", **A0)], target=t)

    t = T(root_mm=[0, 0, 420], ik=FKB, bones=B(tuck((-200, 500), (-320, 470), lean=22), {"pelvis": [22, 12, 0], "spine_02": [16, 0, 0], "spine_03": [8, 6, 0], "spine_04": [14, 6, 0],
          "neck_01": [-10, 0, 0], "head": [-18, -10, 0], "clavicle_r": [0, 0, 15], "upperarm_r": [-28, 0, 72], "lowerarm_r": [0, 0, 14],
          "upperarm_l": [-60, 0, 20], "lowerarm_l": [0, 0, -60], "bx_sash_01": [35, 0, 0], "bx_hair_back": [20, 0, 0]}))
    def arm_r(x, z, el):
        return {"upperarm_r": [x, 0, z], "lowerarm_r": [0, 0, el]}
    write("jp_rp", "Jumping right hammer fist (air, mid overhead): the rear arm swings up over the head and chops down as the body folds forward, legs trailing behind.",
          {"move": "mia.jp_rp"}, [K("start", **A0),
           K("hit-9", root_mm=[0, 0, 400], ik=FKB, bones=B(tuck((100, 480), (-50, 520), lean=-8), arm_r(70, 25, 70), {"pelvis": [-8, 0, 0], "spine_02": [-6, 0, 0], "spine_04": [-4, 0, 0], "head": [-10, 10, 0],
             "upperarm_l": [-40, 0, -50], "lowerarm_l": [0, 0, -90]})),
           K("hit-6", root_mm=[0, 0, 405], ik=FKB, bones=B(tuck((0, 500), (-130, 500), lean=0), arm_r(55, 45, 55), {"pelvis": [0, 4, 0], "spine_02": [2, 0, 0], "upperarm_l": [-50, 0, -20], "lowerarm_l": [0, 0, -80]})),
           K("hit-3", root_mm=[0, 0, 412], ik=FKB, bones=B(tuck((-110, 500), (-240, 490), lean=12), arm_r(18, 64, 32), {"pelvis": [12, 8, 0], "spine_02": [10, 0, 0], "spine_04": [8, 4, 0], "upperarm_l": [-55, 0, 5], "lowerarm_l": [0, 0, -70]})),
           at(t, "hit"), at(t, "active_end"),
           K("active_end+5", root_mm=[0, 0, 400], ik=FKB, bones=B(tuck((50, 480), (-80, 500), lean=8), arm_r(-40, 55, 70), {"pelvis": [10, 5, 0], "spine_02": [10, 0, 0], "upperarm_l": [-55, 0, -30], "lowerarm_l": [0, 0, -100]})),
           K("end", **A0)], target=t)

    t = T(root_mm=[0, 0, 410], ik=FKB, bones=B(leg(330, 120, side="l", lean=-14), leg(-150, 560, side="r", lean=-14), {"pelvis": [-14, -10, 0], "spine_02": [-10, 0, 0], "spine_04": [-8, 0, 0], "head": [10, 15, 0],
          "upperarm_l": [-75, 0, 25], "lowerarm_l": [0, 0, -60], "upperarm_r": [-75, 0, -25], "lowerarm_r": [0, 0, 60], "bx_sash_01": [30, 0, 0]}))
    write("jp_lk", "Jumping left knee (air, mid): the lead knee drives forward and up into the body, the rear leg hangs straight back, both arms pull down.",
          {"move": "mia.jp_lk"}, [K("start", **A0),
           K("hit-5", root_mm=[0, 0, 400], ik=FKB, bones=B(leg(250, 260, side="l", lean=-6), leg(-60, 540, side="r", lean=-6), {"pelvis": [-6, -15, 0], "upperarm_l": [-30, 0, -40], "upperarm_r": [-30, 0, 40], "lowerarm_r": [0, 0, 100]})),
           at(t, "hit"), at(t, "active_end"),
           K("active_end+5", root_mm=[0, 0, 395], ik=FKB, bones=B(leg(260, 250, side="l", lean=-8), leg(-60, 540, side="r", lean=-8), {"pelvis": [-8, -15, 0], "upperarm_l": [-50, 0, -30], "lowerarm_l": [0, 0, -90]})),
           K("end", **A0)], target=t)

    # ---------------------------------------------------------------- sidestep RK: crescent kick to the ribs (FK leg, out to the side)
    ck = leg(620, 120, out=48, side="r", lean=-10, foot=10)
    t = T(pelvis_mm=[30, -20, -45], ik=FKR, feet_rot={"leg_l": [0, 0, 20]},
          bones=B(ck, {"pelvis": [-10, 35, 8], "spine_02": [-4, 0, 12], "spine_04": [-4, -10, 10], "head": [6, -30, -10],
                 "upperarm_r": [-20, 0, -30], "lowerarm_r": [0, 0, 30], "upperarm_l": [0, 0, -10], "lowerarm_l": [0, 0, -40], "bx_sash_01": [0, 0, -35]}))
    write("ss_rk", "Sidestep right crescent kick (mid, tracks both sides): coming out of the sidestep the straight rear leg swings out wide and hooks in at the ribs, arms open for balance.",
          {"move": "mia.ss_rk"}, [K("start"),
           K("hit-10", pelvis_mm=[10, 0, -60], ik={"leg_r": 0.5}, bones={"pelvis": [0, -10, 0]}),
           K("hit-6", pelvis_mm=[20, -10, -52], ik=FKR, feet_rot={"leg_l": [0, 0, 10]}, bones=B(leg(250, 450, out=30, side="r", lean=-4), {"pelvis": [-4, 10, 4], "spine_02": [-2, 0, 6], "upperarm_r": [-35, 0, 0], "upperarm_l": [-25, 0, -30]})),
           K("hit-3", pelvis_mm=[26, -16, -48], ik=FKR, feet_rot={"leg_l": [0, 0, 16]}, bones=B(leg(500, 260, out=45, side="r", lean=-8), {"pelvis": [-8, 25, 6], "spine_02": [-3, 0, 9], "upperarm_r": [-25, 0, -15], "upperarm_l": [-10, 0, -20]})),
           at(t, "hit"), at(t, "active_end", bones=B(t["bones"], leg(640, 140, out=36, side="r", lean=-10, foot=10))),
           K("active_end+6", pelvis_mm=[20, -10, -55], ik=FKR, feet_rot={"leg_l": [0, 0, 12]}, bones=B(leg(350, 380, out=25, side="r", lean=-6), {"pelvis": [-6, 15, 4]})),
           K("end-7", pelvis_mm=[5, 0, -60], ik={"leg_r": 0.4}, bones={"pelvis": [0, -15, 0]}),
           K("end-3"), K("end")], target=t, pivot_on_ball=["leg_l"])

    # ---------------------------------------------------------------- dash RP: lunging elbow (feet stay planted)
    t = T(pelvis_mm=[0, -150, -230], foot_lock={"leg_r": 0.5},
          bones={"pelvis": [10, 8, 0], "spine_02": [14, 0, 0], "spine_03": [4, 10, 0], "spine_04": [10, 8, 0], "neck_01": [-10, -10, 0], "head": [-14, -12, 0],
                 "clavicle_r": [0, 0, 20], "upperarm_r": [-8, 0, 88], "lowerarm_r": [0, 0, 148], "upperarm_l": [-55, 0, -70], "lowerarm_l": [0, 0, -140], "bx_sash_01": [30, 0, 0]})
    write("ds_rp", "Dash right elbow (mid, crumples on counter): out of the dash she sinks into a deep forward lean and spears the rear elbow in at chest height.",
          {"move": "mia.ds_rp"}, [K("start"),
           K("hit-7", pelvis_mm=[0, -60, -130], foot_lock={"leg_r": 0.7}, bones={"pelvis": [6, -15, 0], "spine_02": [8, 0, 0], "upperarm_r": [-40, 0, 40], "lowerarm_r": [0, 0, 140]}),
           K("hit-3", pelvis_mm=[0, -125, -205], foot_lock={"leg_r": 0.55}, bones={"pelvis": [9, 2, 0], "spine_02": [12, 0, 0], "spine_04": [8, 4, 0], "upperarm_r": [-15, 0, 75], "lowerarm_r": [0, 0, 145]}),
           at(t, "hit"), at(t, "active_end"),
           K("active_end+8", pelvis_mm=[0, -90, -170], foot_lock={"leg_r": 0.6}, bones={"pelvis": [6, -8, 0], "upperarm_r": [-45, 0, 55], "lowerarm_r": [0, 0, 135]}),
           K("end-6", pelvis_mm=[0, -30, -90]), K("end")], target=t)

    # ---------------------------------------------------------------- dash LK: slide kick (lead leg FK along the floor, rear leg folded)
    sl = leg(700, 300, side="l", lean=-36, foot=-30)
    t = T(pelvis_mm=[0, 120, -480], ik=FKL, feet=CR_R, feet_rot={"leg_r": [40, 0, -30]},
          bones=B(sl, {"pelvis": [-36, -10, 0], "spine_02": [-10, 0, 0], "spine_04": [-8, 0, 0], "neck_01": [12, 0, 0], "head": [20, 10, 0],
                 "upperarm_r": [-60, 0, -45], "lowerarm_r": [0, 0, 10], "upperarm_l": [-30, 0, -40], "lowerarm_l": [0, 0, -100], "bx_sash_01": [45, 0, 0], "bx_hair_back": [-25, 0, 0]}))
    write("ds_lk", "Dash left slide kick (low, knocks down): she drops back onto the rear hip, the lead leg skims along the floor at the ankles, rear hand behind for balance.",
          {"move": "mia.ds_lk"}, [K("start"),
           K("hit-9", pelvis_mm=[0, 30, -250], ik={"leg_l": 0.5}, feet=CR_R, feet_rot={"leg_r": [30, 0, -30]}, bones={"pelvis": [-12, -15, 0], "upperarm_r": [-60, 0, 0]}),
           K("hit-5", pelvis_mm=[0, 90, -420], ik=FKL, feet=CR_R, feet_rot={"leg_r": [38, 0, -30]},
             bones=B(leg(450, 360, side="l", lean=-26), {"pelvis": [-26, -12, 0], "spine_02": [-6, 0, 0], "head": [12, 10, 0], "upperarm_r": [-62, 0, -30], "lowerarm_r": [0, 0, 20]})),
           at(t, "hit"), at(t, "active_end", bones=B(t["bones"], leg(720, 300, side="l", lean=-36, foot=-30))),
           K("active_end+8", pelvis_mm=[0, 90, -430], ik=FKL, feet=CR_R, feet_rot={"leg_r": [38, 0, -30]},
             bones=B(leg(400, 380, side="l", lean=-24), {"pelvis": [-24, -12, 0], "upperarm_r": [-62, 0, -30], "lowerarm_r": [0, 0, 20]})),
           K("end-9", "crouch", pelvis_mm=[0, 40, -410], ik={"leg_l": 0.5}),
           K("end-4", "crouch"),
           K("end")], target=t)

    # ---------------------------------------------------------------- wakeup moves: the getup path (pose down -> sit -> crouch) with a strike
    DOWN = K("start", "down")
    SIT = K(5, "down", pelvis_mm=[0, 112, -239], ik={"leg_l": 1, "leg_r": 1}, feet={"leg_l": [158, 292, 153], "leg_r": [-163, 260, 132]},
            bones={"spine_02": [20, 0, 0], "spine_04": [15, 0, 0], "head": [10, 10, 0], "upperarm_l": [-47, 0, 10], "lowerarm_l": [0, 0, -35],
                   "upperarm_r": [-47, 0, -10], "lowerarm_r": [0, 0, 35], "thigh_l": [-80, 0, -8], "calf_l": [120, 0, 0], "thigh_r": [-75, 0, 8], "calf_r": [115, 0, 0], "root": [-68, 0, 0]})

    def rise(at_, root, pel, extra=None, ik=None, feet=None):
        b = {"spine_02": [18, 0, 0], "spine_04": [14, 0, 0], "upperarm_l": [-60, 0, -10], "lowerarm_l": [0, 0, -60], "upperarm_r": [-60, 0, 10], "lowerarm_r": [0, 0, 60], "root": [root, 0, 0]}
        b.update(extra or {})
        k = K(at_, "crouch", pelvis_mm=pel, bones=b, feet=feet or {"leg_l": [110, -170, 160], "leg_r": [-142, 151, 200]})
        if ik:
            k["ik"] = ik
        return k

    wk = leg(620, 330, side="l", lean=0, foot=-30)
    t = T(pose="crouch", pelvis_mm=[0, 60, -420], ik=FKL, feet=CR_R,
          bones=B(wk, {"root": [-30, 0, 0], "spine_02": [22, 0, 0], "spine_04": [16, 0, 0], "head": [18, 10, 0],
                 "upperarm_l": [-70, 0, 40], "lowerarm_l": [0, 0, -10], "upperarm_r": [-70, 0, -40], "lowerarm_r": [0, 0, 10]}))
    write("wu_lk", "Wakeup left low kick: from her back she sits up onto both hands and snaps the lead heel out at the shins, then rises through a crouch into guard.",
          {"move": "mia.wu_lk"}, [DOWN, SIT,
           rise(9, -40, [0, 60, -330], {"upperarm_l": [-65, 0, 30], "lowerarm_l": [0, 0, -20], "upperarm_r": [-65, 0, -30], "lowerarm_r": [0, 0, 20]}, ik={"leg_l": 0.5}, feet={"leg_l": [110, -170, 200], "leg_r": [-142, 151, 143]}),
           at(t, "hit"), at(t, "active_end"),
           rise("active_end+6", -16, [0, 20, -380], ik={"leg_l": 0.6}, feet={"leg_l": [110, -170, 170], "leg_r": [-142, 151, 143]}),
           K("end-6", "crouch", bones={"root": [-4, 0, 0], "spine_02": [14, 0, 0]}),
           K("end")], target=t)

    rk = leg(560, 0, side="r", lean=-26, foot=-20)
    t = T(pose="crouch", pelvis_mm=[0, 120, -300], ik=FKR, feet={"leg_l": [110, -170, 85]},
          bones=B(rk, {"root": [-8, 0, 0], "pelvis": [-26, 0, 0], "spine_02": [-12, 0, 0], "spine_04": [-8, 0, 0], "head": [18, 0, 0],
                 "upperarm_l": [-75, 0, 30], "lowerarm_l": [0, 0, -15], "upperarm_r": [-50, 0, 10], "lowerarm_r": [0, 0, 90], "bx_sash_01": [30, 0, 0]}))
    write("wu_rk", "Wakeup right rising kick (mid): she rolls up off her back onto the lead foot with one hand trailing and drives the rear heel up into the stomach, body still low and leaning back.",
          {"move": "mia.wu_rk"}, [DOWN, SIT,
           rise(9, -30, [0, 40, -330], ik={"leg_r": 0.5}, feet={"leg_l": [110, -170, 85], "leg_r": [-142, 151, 200]}),
           K("hit-4", "crouch", pelvis_mm=[0, 90, -320], ik=FKR, feet={"leg_l": [110, -170, 85]},
             bones=B(leg(300, 250, side="r", lean=-14), {"root": [-16, 0, 0], "pelvis": [-14, 0, 0], "upperarm_l": [-75, 0, 30], "lowerarm_l": [0, 0, -15]})),
           at(t, "hit"), at(t, "active_end"),
           K("active_end+7", "crouch", pelvis_mm=[0, 60, -330], ik=FKR, feet={"leg_l": [110, -170, 85]}, bones=B(leg(250, 300, side="r", lean=-8), {"root": [-6, 0, 0], "pelvis": [-8, 0, 0]})),
           K("end-7", "crouch", ik={"leg_r": 0.6}),
           K("end-3", "crouch"), K("end")], target=t)

    t = T(pose="crouch", pelvis_mm=[0, -60, -300], feet={"leg_l": [110, -170, 85]},
          bones={"root": [4, 0, 0], "pelvis": [14, 15, 0], "spine_02": [10, 0, 0], "spine_04": [6, 10, 0], "head": [-20, -18, 0], "clavicle_r": [0, 0, 20],
                 "upperarm_r": [38, 0, 72], "lowerarm_r": [0, 0, 8], "hand_r": [-50, 0, 0], "upperarm_l": [-85, 0, -10], "lowerarm_l": [0, 0, -15], "bx_sash_01": [20, 0, 0]})
    write("wu_rp", "Wakeup right rising palm (mid, launches on counter): she springs up off her back into a half crouch, the rear palm shoots forward and up under the chin, lead hand still near the floor.",
          {"move": "mia.wu_rp"}, [DOWN, SIT,
           rise(9, -26, [0, 20, -360], feet={"leg_l": [110, -170, 85], "leg_r": [-142, 151, 143]}),
           K("hit-3", "crouch", pelvis_mm=[0, -30, -340], feet={"leg_l": [110, -170, 85]},
             bones={"root": [-2, 0, 0], "pelvis": [12, 5, 0], "upperarm_r": [-10, 0, 60], "lowerarm_r": [0, 0, 80], "upperarm_l": [-85, 0, -10], "lowerarm_l": [0, 0, -15]}),
           at(t, "hit"), at(t, "active_end"),
           K("active_end+8", "crouch", pelvis_mm=[0, -20, -320], bones={"pelvis": [10, 0, 0], "upperarm_r": [0, 0, 60], "lowerarm_r": [0, 0, 80]}),
           K("end-6", "crouch"), K("end")], target=t)

    # ---------------------------------------------------------------- chain LK: side kick, torso tilted away (FK leg)
    sk_ = leg(600, 160, out=55, side="l", lean=0, foot=0)
    t = T(pelvis_mm=[-80, 30, -50], ik=FKL, feet_rot={"leg_r": [0, 0, -50]},
          bones=B(sk_, {"pelvis": [0, -40, -30], "spine_02": [0, 0, -14], "spine_04": [0, -8, -12], "neck_01": [0, 20, 10], "head": [0, 30, 15],
                 "upperarm_l": [-60, 0, -30], "lowerarm_l": [0, 0, -120], "upperarm_r": [-10, 0, 30], "lowerarm_r": [0, 0, 60], "bx_sash_01": [0, 0, 40]}))
    write("ch_lk", "Chain left side kick (mid, after the straight): she tips the body away to the right and thrusts the lead heel sideways into the ribs.",
          {"move": "mia.ch_lk"}, [K("start"),
           K("hit-9", pelvis_mm=[-20, 20, -60], ik={"leg_l": 0.5}, bones={"pelvis": [0, -30, -8]}),
           K("hit-5", pelvis_mm=[-50, 25, -55], ik=FKL, feet_rot={"leg_r": [0, 0, -40]}, bones=B(leg(250, 300, out=45, side="l"), {"pelvis": [0, -36, -20], "spine_02": [0, 0, -8], "upperarm_r": [-30, 0, 40]})),
           at(t, "hit"), at(t, "active_end", bones=B(t["bones"], leg(620, 170, out=55, side="l", foot=0))),
           K("active_end+6", pelvis_mm=[-40, 20, -55], ik=FKL, feet_rot={"leg_r": [0, 0, -40]}, bones=B(leg(280, 320, out=40, side="l"), {"pelvis": [0, -34, -16]})),
           K("end-6", pelvis_mm=[-10, 0, -60], ik={"leg_l": 0.5}, bones={"pelvis": [0, -28, -4]}),
           K("end-2"), K("end")], target=t, pivot_on_ball=["leg_r"])

    # ---------------------------------------------------------------- chain RK: axe kick (FK leg, straight up in front)
    ax = leg(700, -380, side="r", lean=-30, foot=-20)
    t = T(pelvis_mm=[0, 60, -40], ik=FKR,
          bones=B(ax, {"pelvis": [-30, 8, 0], "spine_02": [-12, 0, 0], "spine_04": [-8, 0, 0], "neck_01": [15, 0, 0], "head": [14, -10, 0],
                 "upperarm_l": [-30, 0, -70], "lowerarm_l": [0, 0, -40], "upperarm_r": [-30, 0, 70], "lowerarm_r": [0, 0, 40], "bx_sash_01": [40, 0, 0]}))
    write("ch_rk", "Chain right axe kick (high, knocks down, end of the chain): the straight rear leg swings up past the face and the heel drops onto the head.",
          {"move": "mia.ch_rk"}, [K("start"),
           K("hit-12", pelvis_mm=[0, 20, -55], ik={"leg_r": 0.5}, bones={"pelvis": [-6, -10, 0]}),
           K("hit-8", pelvis_mm=[0, 35, -50], ik=FKR, bones=B(leg(400, 350, side="r", lean=-14), {"pelvis": [-14, 0, 0]})),
           K("hit-4", pelvis_mm=[0, 55, -42], ik=FKR, bones=B(leg(560, -250, side="r", lean=-26, foot=-10), {"pelvis": [-26, 5, 0], "spine_02": [-10, 0, 0], "upperarm_l": [-35, 0, -60], "upperarm_r": [-35, 0, 60], "lowerarm_r": [0, 0, 60]})),
           at(t, "hit"), at(t, "active_end", bones=B(t["bones"], leg(760, -250, side="r", lean=-30, foot=-20))),
           K("active_end+5", pelvis_mm=[0, 40, -45], ik=FKR, bones=B(leg(650, 200, side="r", lean=-20), {"pelvis": [-20, 5, 0], "spine_02": [-6, 0, 0]})),
           K("active_end+10", pelvis_mm=[0, 15, -60], ik=FKR, bones=B(leg(300, 600, side="r", lean=-8), {"pelvis": [-8, -10, 0]})),
           K("end-6", pelvis_mm=[0, 0, -60], ik={"leg_r": 0.6}),
           K("end-2"), K("end")], target=t)

    # ---------------------------------------------------------------- power RK: coiled thrust kick, body in one line (FK leg)
    pk = leg(880, 60, side="r", lean=-50, foot=-35)
    t = T(pelvis_mm=[0, 150, -70], ik=FKR, feet_rot={"leg_l": [0, 0, 15]},
          bones=B(pk, {"pelvis": [-50, 15, 0], "spine_02": [-14, 0, 0], "spine_03": [-6, 0, 0], "spine_04": [-10, 0, 0], "neck_01": [20, 0, 0], "head": [26, -10, 0],
                 "upperarm_l": [-20, 0, 60], "lowerarm_l": [0, 0, -20], "upperarm_r": [-20, 0, -60], "lowerarm_r": [0, 0, 20], "bx_sash_01": [55, 0, 0], "bx_hair_back": [-25, 0, 0]}))
    write("pw_rk", "Power right thrust kick (hold PN; mid, crumples, cinematic): she coils down low with the knee chambered at the chest, then the whole body tips back into one straight line and the rear heel spears forward at the stomach.",
          {"move": "mia.pw_rk"}, [K("start"),
           K("hit-18", pelvis_mm=[0, 50, -220], bones={"pelvis": [10, 10, 0], "spine_02": [14, 0, 0], "upperarm_l": [-50, 0, -70], "upperarm_r": [-50, 0, 70]}),
           K("hit-12", pelvis_mm=[0, 70, -200], ik={"leg_r": 0.3}, bones={"pelvis": [0, 15, 0], "spine_02": [14, 0, 0], "upperarm_l": [-50, 0, -70], "upperarm_r": [-50, 0, 70]}),
           K("hit-8", pelvis_mm=[0, 90, -170], ik=FKR, bones=B(leg(250, 200, side="r", lean=-15), {"pelvis": [-15, 15, 0], "spine_02": [10, 0, 0], "spine_04": [10, 0, 0], "upperarm_l": [-55, 0, -60], "upperarm_r": [-55, 0, 60], "lowerarm_r": [0, 0, 130]})),
           K("hit-4", pelvis_mm=[0, 125, -110], ik=FKR, feet_rot={"leg_l": [0, 0, 10]},
             bones=B(leg(560, 180, side="r", lean=-35), {"pelvis": [-35, 15, 0], "spine_02": [-4, 0, 0], "spine_04": [-4, 0, 0], "head": [14, -5, 0], "upperarm_l": [-40, 0, 20], "upperarm_r": [-40, 0, -20]})),
           at(t, "hit"), at(t, "active_end", bones=B(t["bones"], leg(900, 50, side="r", lean=-50, foot=-35))),
           K("active_end+7", pelvis_mm=[0, 115, -100], ik=FKR, feet_rot={"leg_l": [0, 0, 10]}, bones=B(leg(560, 200, side="r", lean=-30), {"pelvis": [-30, 15, 0], "spine_02": [-6, 0, 0], "upperarm_l": [-40, 0, 20], "upperarm_r": [-40, 0, -20]})),
           K("active_end+15", pelvis_mm=[0, 60, -110], ik=FKR, bones=B(leg(300, 500, side="r", lean=-12), {"pelvis": [-12, 0, 0]})),
           K("end-8", pelvis_mm=[0, 20, -70], ik={"leg_r": 0.6}),
           K("end-3"), K("end")], target=t)
    print("moves ok")


def run_b():
    from mia_gen_common import approach, blend, raise_feet, smoother, CFK, K, T, at, write, leg, plant, plant_lift

    def B(*ds, **kw):
        out = {}
        for d in ds:
            out.update(d)
        out.update(kw)
        return out

    FKL, FKR, FKB = {"leg_l": 0}, {"leg_r": 0}, {"leg_l": 0, "leg_r": 0}
    IKL, IKR = {"leg_l": 1}, {"leg_r": 1}

    def tuck(f_l=(200, 400), f_r=(60, 470), lean=0):
        return B(leg(*f_l, side="l", lean=lean), leg(*f_r, side="r", lean=lean))
    A0 = dict(root_mm=[0, 0, 380], ik=FKB, bones=B(tuck((150, 480), (-30, 560)), {"spine_02": [10, 0, 0], "head": [-10, 20, 0]}))

    # ---------------------------------------------------------------- crouch RK sweep
    def cr(pel, side="r"):
        return plant(side, pel, crouch=True)
    P0 = [0, 20, -390]
    sw = leg(560, 240, out=55, side="r", lean=20, foot=-20)
    t = T(pose="crouch", pelvis_mm=[0, 30, -465], ik=FKR, feet_rot={"leg_l": [22, 0, 0]}, bones=B(sw, {"pelvis": [20, -15, 0], "spine_02": [16, 0, 6], "spine_04": [14, 8, 6],
          "head": [-25, 0, 0], "upperarm_l": [-85, 0, -35], "lowerarm_l": [0, 0, -20], "upperarm_r": [-30, 0, -20],
          "lowerarm_r": [0, 0, 40], "bx_sash_01": [0, 0, -30]}))
    write("cr_rk", "Crouching right sweep (low, knocks down, hits a downed opponent): she sinks onto the lead leg, plants the left hand and swings the straight rear leg in a wide arc just above the floor.",
          {"move": "mia.cr_rk"}, [K("start", "crouch", ik=IKR, bones=cr(P0)),
           K("hit-10", "crouch", pelvis_mm=[0, 20, -430], ik=IKR, bones=B(cr([0, 20, -430]), {"pelvis": [14, -20, 0], "spine_02": [12, 0, 0], "upperarm_l": [-75, 0, -40], "lowerarm_l": [0, 0, -40]})),
           K("hit-7", "crouch", pelvis_mm=[0, 25, -460], ik=FKR, bones=B(leg(80, 260, out=20, side="r", lean=16), {"pelvis": [16, -18, 0], "spine_02": [13, 0, 2], "upperarm_l": [-80, 0, -38], "lowerarm_l": [0, 0, -30]})),
           K("hit-4", "crouch", pelvis_mm=[0, 28, -460], ik=FKR, feet_rot={"leg_l": [16, 0, 0]}, bones=B(leg(330, 250, out=45, side="r", lean=18), {"pelvis": [18, -16, 0], "spine_02": [14, 0, 4], "head": [-20, -5, 0], "upperarm_l": [-85, 0, -35], "lowerarm_l": [0, 0, -25]})),
           at(t, "hit"), at(t, "active_end", bones=B(t["bones"], leg(600, 240, out=42, side="r", lean=20, foot=-20))),
           K("active_end+6", "crouch", pelvis_mm=[0, 28, -455], ik=FKR, feet_rot={"leg_l": [14, 0, 0]}, bones=B(leg(450, 250, out=30, side="r", lean=18), {"pelvis": [16, -16, 0], "upperarm_l": [-80, 0, -40], "lowerarm_l": [0, 0, -40]})),
           K("active_end+12", "crouch", pelvis_mm=[0, 22, -440], ik=FKR, bones=B(leg(-100, 230, out=10, side="r", lean=12), {"pelvis": [12, -20, 0]})),
           K("end-5", "crouch", ik=IKR, bones=cr(P0)),
           K("end", "crouch", ik=IKR, bones=cr(P0))], target=t, pivot_on_ball=["leg_l"])

    # ---------------------------------------------------------------- jump RP: hammer fist (longer, decelerating downswing)
    def arm_r(x, z, el):
        return {"upperarm_r": [x, 0, z], "lowerarm_r": [0, 0, el]}
    t = T(root_mm=[0, 0, 420], ik=FKB, bones=B(tuck((-200, 500), (-320, 470), lean=22), arm_r(-28, 72, 14), {"pelvis": [22, 12, 0], "spine_02": [16, 0, 0], "spine_03": [8, 6, 0], "spine_04": [14, 6, 0],
          "neck_01": [-10, 0, 0], "head": [-18, -10, 0], "clavicle_r": [0, 0, 15], "upperarm_l": [-60, 0, 20], "lowerarm_l": [0, 0, -60], "bx_sash_01": [35, 0, 0], "bx_hair_back": [20, 0, 0]}))
    write("jp_rp", "Jumping right hammer fist (air, mid overhead): the rear arm swings up over the head and chops down as the body folds forward, legs trailing behind.",
          {"move": "mia.jp_rp"}, [K("start", **A0),
           K("hit-9", root_mm=[0, 0, 398], ik=FKB, bones=B(tuck((120, 480), (-40, 530), lean=-8), arm_r(32, 30, 95), {"pelvis": [-8, 0, 0], "spine_02": [-6, 0, 0], "spine_04": [-4, 0, 0], "head": [-10, 10, 0], "upperarm_l": [-40, 0, -50], "lowerarm_l": [0, 0, -90]})),
           K("hit-6", root_mm=[0, 0, 402], ik=FKB, bones=B(tuck((30, 500), (-110, 505), lean=-2), arm_r(36, 46, 66), {"pelvis": [-2, 3, 0], "spine_02": [0, 0, 0], "upperarm_l": [-48, 0, -25], "lowerarm_l": [0, 0, -80]})),
           K("hit-4", root_mm=[0, 0, 410], ik=FKB, bones=B(tuck((-100, 500), (-230, 490), lean=10), arm_r(20, 58, 42), {"pelvis": [10, 8, 0], "spine_02": [9, 0, 0], "spine_04": [7, 4, 0], "upperarm_l": [-55, 0, 5], "lowerarm_l": [0, 0, -70]})),
           K("hit-2", root_mm=[0, 0, 416], ik=FKB, bones=B(tuck((-170, 500), (-290, 480), lean=18), arm_r(-6, 67, 24), {"pelvis": [18, 11, 0], "spine_02": [14, 0, 0], "spine_04": [12, 5, 0], "upperarm_l": [-58, 0, 15], "lowerarm_l": [0, 0, -64]})),
           at(t, "hit"), at(t, "active_end"),
           K("active_end+5", root_mm=[0, 0, 400], ik=FKB, bones=B(tuck((50, 480), (-80, 500), lean=8), arm_r(-40, 55, 70), {"pelvis": [10, 5, 0], "spine_02": [10, 0, 0], "upperarm_l": [-55, 0, -30], "lowerarm_l": [0, 0, -100]})),
           K("end", **A0)], target=t)

    # ---------------------------------------------------------------- sidestep RK crescent
    G0 = [0, 0, -60]
    ck = leg(620, 120, out=48, side="r", lean=-10, foot=10)
    t = T(pelvis_mm=[30, -20, -45], ik=FKR, feet_rot={"leg_l": [0, 0, 15]},
          bones=B(ck, {"pelvis": [-10, 20, 8], "spine_02": [-4, 0, 12], "spine_04": [-4, -6, 10], "head": [6, -16, -10],
                 "upperarm_r": [-30, 0, -5], "lowerarm_r": [0, 0, 40], "upperarm_l": [-10, 0, -20], "lowerarm_l": [0, 0, -50], "bx_sash_01": [0, 0, -35]}))
    write("ss_rk", "Sidestep right crescent kick (mid, tracks both sides): coming out of the sidestep the straight rear leg swings out wide and hooks in at the ribs, arms open for balance.",
          {"move": "mia.ss_rk"}, [K("start", ik=IKR, bones=plant("r", G0)),
           K("hit-11", pelvis_mm=[10, 0, -60], ik=IKR, bones=B(plant("r", [10, 0, -60]), {"pelvis": [0, -15, 0]})),
           K("hit-8", pelvis_mm=[16, -6, -55], ik=FKR, bones=B(leg(120, 560, out=22, side="r", lean=-2), {"pelvis": [-2, -5, 2], "upperarm_r": [-45, 0, 25], "upperarm_l": [-35, 0, -40]})),
           K("hit-5", pelvis_mm=[22, -12, -50], ik=FKR, feet_rot={"leg_l": [0, 0, 8]}, bones=B(leg(350, 380, out=36, side="r", lean=-5), {"pelvis": [-5, 6, 4], "spine_02": [-2, 0, 6], "upperarm_r": [-38, 0, 12], "upperarm_l": [-22, 0, -30]})),
           K("hit-2", pelvis_mm=[28, -18, -46], ik=FKR, feet_rot={"leg_l": [0, 0, 13]}, bones=B(leg(560, 180, out=46, side="r", lean=-9, foot=6), {"pelvis": [-9, 16, 7], "spine_02": [-4, 0, 10], "spine_04": [-4, -4, 8], "upperarm_r": [-32, 0, 0], "upperarm_l": [-12, 0, -22]})),
           at(t, "hit"), at(t, "active_end", bones=B(t["bones"], leg(640, 140, out=38, side="r", lean=-10, foot=10))),
           K("active_end+5", pelvis_mm=[22, -12, -52], ik=FKR, feet_rot={"leg_l": [0, 0, 10]}, bones=B(leg(450, 330, out=28, side="r", lean=-6), {"pelvis": [-6, 10, 4]})),
           K("active_end+10", pelvis_mm=[10, -4, -58], ik=FKR, bones=B(leg(80, 600, out=10, side="r", lean=-2), {"pelvis": [-2, -12, 0]})),
           K("end-6", ik=IKR, bones=plant("r", G0)),
           K("end", ik=IKR, bones=plant("r", G0))], target=t, pivot_on_ball=["leg_l"])

    # ---------------------------------------------------------------- dash RP elbow (feet planted, no foot_lock change)
    t = T(pelvis_mm=[0, -150, -230], feet_rot={"leg_r": [24, 0, -30]},
          bones={"pelvis": [10, -10, 0], "spine_02": [14, 0, 0], "spine_03": [4, 12, 0], "spine_04": [10, 10, 0], "neck_01": [-10, -10, 0], "head": [-14, -12, 0],
                 "clavicle_r": [0, 0, 20], "upperarm_r": [-8, 0, 88], "lowerarm_r": [0, 0, 148], "upperarm_l": [-55, 0, -70], "lowerarm_l": [0, 0, -140], "bx_sash_01": [30, 0, 0]})
    write("ds_rp", "Dash right elbow (mid, crumples on counter): out of the dash she sinks into a deep forward lean and spears the rear elbow in at chest height.",
          {"move": "mia.ds_rp"}, [K("start"),
           K("hit-7", pelvis_mm=[0, -60, -130], bones={"pelvis": [6, -22, 0], "spine_02": [8, 0, 0], "upperarm_r": [-40, 0, 40], "lowerarm_r": [0, 0, 140]}),
           K("hit-3", pelvis_mm=[0, -125, -205], feet_rot={"leg_r": [18, 0, -30]}, bones={"pelvis": [9, -14, 0], "spine_02": [12, 0, 0], "spine_04": [8, 6, 0], "upperarm_r": [-15, 0, 75], "lowerarm_r": [0, 0, 145]}),
           at(t, "hit"), at(t, "active_end"),
           K("active_end+8", pelvis_mm=[0, -90, -170], feet_rot={"leg_r": [12, 0, -30]}, bones={"pelvis": [6, -16, 0], "upperarm_r": [-45, 0, 55], "lowerarm_r": [0, 0, 135]}),
           K("end-6", pelvis_mm=[0, -30, -90]), K("end")], target=t, pivot_on_ball=["leg_r"])

    # ---------------------------------------------------------------- dash LK slide (lead leg FK just above the floor)
    CR_R = {"leg_r": [-142, 151, 143]}
    sl = leg(700, 260, side="l", lean=-36, foot=-30)
    t = T(pelvis_mm=[0, 120, -480], ik=FKL, feet=CR_R, feet_rot={"leg_r": [30, 0, -30]},
          bones=B(sl, {"pelvis": [-36, -10, 0], "spine_02": [-10, 0, 0], "spine_04": [-8, 0, 0], "neck_01": [12, 0, 0], "head": [20, 10, 0],
                 "upperarm_r": [-60, 0, -45], "lowerarm_r": [0, 0, 10], "upperarm_l": [-30, 0, -40], "lowerarm_l": [0, 0, -100], "bx_sash_01": [45, 0, 0], "bx_hair_back": [-25, 0, 0]}))
    write("ds_lk", "Dash left slide kick (low, knocks down): she drops back onto the rear hip, the lead leg skims just above the floor at the ankles, rear hand behind for balance.",
          {"move": "mia.ds_lk"}, [K("start", ik=IKL, bones=plant("l", G0)),
           K("hit-11", pelvis_mm=[0, 20, -160], ik=IKL, bones=B(plant("l", [0, 20, -160]), {"pelvis": [-6, -20, 0], "upperarm_r": [-62, 0, 20]})),
           K("hit-8", pelvis_mm=[0, 50, -280], ik=FKL, feet=CR_R, feet_rot={"leg_r": [30, 0, -30]}, bones=B(leg(320, 450, side="l", lean=-14), {"pelvis": [-14, -15, 0], "upperarm_r": [-62, 0, -10]})),
           K("hit-4", pelvis_mm=[0, 95, -420], ik=FKL, feet=CR_R, feet_rot={"leg_r": [30, 0, -30]},
             bones=B(leg(550, 330, side="l", lean=-27), {"pelvis": [-27, -12, 0], "spine_02": [-6, 0, 0], "head": [12, 10, 0], "upperarm_r": [-62, 0, -32], "lowerarm_r": [0, 0, 16]})),
           at(t, "hit"), at(t, "active_end", bones=B(t["bones"], leg(720, 260, side="l", lean=-36, foot=-30))),
           K("active_end+8", pelvis_mm=[0, 90, -430], ik=FKL, feet=CR_R, feet_rot={"leg_r": [30, 0, -30]},
             bones=B(leg(420, 340, side="l", lean=-24), {"pelvis": [-24, -12, 0], "upperarm_r": [-62, 0, -30], "lowerarm_r": [0, 0, 20]})),
           K("end-11", "crouch", pelvis_mm=[0, 50, -410], ik=FKL, bones=leg(280, 330, side="l", lean=-4)),
           K("end-7", "crouch", pelvis_mm=[0, 30, -395], ik=FKL, bones=plant_lift("l", [0, 30, -395], z=150, crouch=True)),
           K("end-5", "crouch", ik=IKL, bones=plant("l", [0, 20, -390], crouch=True)),
           K("end", ik=IKL, bones=plant("l", G0))], target=t)

    # ---------------------------------------------------------------- wakeups
    DOWN = K("start", "down")
    SITB = {"spine_02": [20, 0, 0], "spine_04": [15, 0, 0], "head": [10, 10, 0], "upperarm_l": [-47, 0, 10], "lowerarm_l": [0, 0, -35],
            "upperarm_r": [-47, 0, -10], "lowerarm_r": [0, 0, 35], "thigh_l": [-80, 0, -8], "calf_l": [120, 0, 0], "thigh_r": [-75, 0, 8], "calf_r": [115, 0, 0], "root": [-68, 0, 0]}
    SIT = K(5, "down", pelvis_mm=[0, 112, -239], ik={"leg_l": 1, "leg_r": 1}, feet={"leg_l": [158, 292, 153], "leg_r": [-163, 260, 132]}, bones=SITB)
    CRP = [0, 20, -390]
    CRB = {"spine_02": [16, 0, 0]}

    # wu_lk: sits up on the hands, lead heel low (FK), rear foot planted in the crouch spot
    wk = leg(600, 300, side="l", lean=-30, foot=-30)
    t = T(pose="crouch", pelvis_mm=[0, 60, -420], ik=FKL, feet={"leg_r": [-142, 151, 143]},
          bones=B(wk, {"thigh_r": [-46, 6, 10], "calf_r": [117, 0, 0]}, {"root": [-30, 0, 0], "spine_02": [22, 0, 0], "spine_04": [16, 0, 0], "head": [18, 10, 0],
                 "upperarm_l": [-70, 0, 40], "lowerarm_l": [0, 0, -10], "upperarm_r": [-70, 0, -40], "lowerarm_r": [0, 0, 10]}))
    write("wu_lk", "Wakeup left low kick: from her back she sits up onto both hands and snaps the lead heel out at the shins, then rises through a crouch into guard.",
          {"move": "mia.wu_lk"}, [DOWN, SIT,
           K(8, "crouch", pelvis_mm=[0, 80, -400], ik=FKL, feet={"leg_r": [-163, 260, 132]}, bones=B(leg(250, 300, side="l", lean=-44), {"thigh_r": [-75, 0, 8], "calf_r": [115, 0, 0]},
             {"root": [-44, 0, 0], "spine_02": [22, 0, 0], "spine_04": [16, 0, 0], "upperarm_l": [-65, 0, 30], "lowerarm_l": [0, 0, -20], "upperarm_r": [-65, 0, -30], "lowerarm_r": [0, 0, 20]})),
           at(t, "hit"), at(t, "active_end"),
           K(10, "crouch", pelvis_mm=[0, 70, -410], ik=FKL, feet={"leg_r": [-142, 151, 200]}, bones=B(leg(450, 300, side="l", lean=-36), {"thigh_r": [-46, 6, 10], "calf_r": [107, 0, 0], "root": [-36, 0, 0], "spine_02": [22, 0, 0]})),
           K("active_end+6", "crouch", pelvis_mm=[0, 40, -400], ik=FKL, feet={"leg_r": [-142, 151, 143]}, bones=B(leg(260, 330, side="l", lean=-14), {"root": [-14, 0, 0], "spine_02": [18, 0, 0]})),
           K("end-6", "crouch", pelvis_mm=CRP, ik=IKL, bones=B(plant("l", CRP, crouch=True), {"root": [-3, 0, 0]}, CRB)),
           K("end", ik=IKL, bones=plant("l", G0))], target=t)

    # wu_rk: up on the lead foot, rear heel drives up into the stomach (FK)
    rk = leg(560, 20, side="r", lean=-34, foot=-20)
    t = T(pose="crouch", pelvis_mm=[0, 110, -300], ik=FKR, feet={"leg_l": [110, -170, 85]},
          bones=B(rk, {"root": [-8, 0, 0], "pelvis": [-26, 0, 0], "spine_02": [-12, 0, 0], "spine_04": [-8, 0, 0], "head": [18, 0, 0],
                 "upperarm_l": [-75, 0, 30], "lowerarm_l": [0, 0, -15], "upperarm_r": [-50, 0, 10], "lowerarm_r": [0, 0, 90], "bx_sash_01": [30, 0, 0]}))
    write("wu_rk", "Wakeup right rising kick (mid): she rolls up off her back onto the lead foot with one hand trailing and drives the rear heel up into the stomach, body still low and leaning back.",
          {"move": "mia.wu_rk"}, [DOWN, SIT,
           K(9, "crouch", pelvis_mm=[0, 60, -360], ik=FKR, feet={"leg_l": [110, -170, 85]}, bones=B(leg(150, 300, side="r", lean=-40), {"root": [-30, 0, 0], "pelvis": [-10, 0, 0], "spine_02": [18, 0, 0], "upperarm_l": [-70, 0, 25], "lowerarm_l": [0, 0, -25], "upperarm_r": [-52, 0, 0], "lowerarm_r": [0, 0, 55]})),
           K("hit-4", "crouch", pelvis_mm=[0, 90, -320], ik=FKR, feet={"leg_l": [110, -170, 85]},
             bones=B(leg(360, 200, side="r", lean=-32), {"root": [-14, 0, 0], "pelvis": [-18, 0, 0], "spine_02": [-4, 0, 0], "upperarm_l": [-75, 0, 30], "lowerarm_l": [0, 0, -15], "upperarm_r": [-51, 0, 5], "lowerarm_r": [0, 0, 72]})),
           at(t, "hit"), at(t, "active_end"),
           K("active_end+7", "crouch", pelvis_mm=[0, 70, -330], ik=FKR, feet={"leg_l": [110, -170, 85]}, bones=B(leg(300, 260, side="r", lean=-16), {"root": [-6, 0, 0], "pelvis": [-10, 0, 0]})),
           K("active_end+13", "crouch", pelvis_mm=[0, 40, -360], ik=FKR, bones=B(leg(-60, 330, side="r", lean=2), {"pelvis": [2, -20, 0]})),
           K("end-5", "crouch", pelvis_mm=CRP, ik=IKR, bones=B(plant("r", CRP, crouch=True), CRB)),
           K("end", ik=IKR, bones=plant("r", G0))], target=t)

    # wu_rp: half crouch, rear palm forward and up
    t = T(pose="crouch", pelvis_mm=[0, -60, -300], feet={"leg_l": [110, -170, 85], "leg_r": [-142, 151, 143]}, feet_rot={"leg_r": [30, 0, -30]},
          bones={"root": [4, 0, 0], "pelvis": [14, -20, 0], "spine_02": [10, 0, 0], "spine_04": [6, 12, 0], "head": [-20, -10, 0], "clavicle_r": [0, 0, 20],
                 "upperarm_r": [38, 0, 72], "lowerarm_r": [0, 0, 8], "hand_r": [-50, 0, 0], "upperarm_l": [-85, 0, -10], "lowerarm_l": [0, 0, -15], "bx_sash_01": [20, 0, 0], **CFK["l"], **CFK["r"]})
    K9 = K(9, "crouch", pelvis_mm=[0, 20, -360], feet={"leg_l": [110, -170, 160], "leg_r": [-142, 151, 143]},
             bones={"root": [-26, 0, 0], "spine_02": [18, 0, 0], "upperarm_r": [-50, 0, 40], "lowerarm_r": [0, 0, 115], "upperarm_l": [-75, 0, -10], "lowerarm_l": [0, 0, -20]})
    SITR = dict(SIT, bones=dict(SIT["bones"], upperarm_r=[-35, 0, 35], lowerarm_r=[0, 0, 95]))
    SIT4 = dict(SIT, at=4, bones=dict(SIT["bones"], root=[-62, 0, 0]))
    K8R = K(8, "guard", pelvis_mm=[0, -20, -300], feet={"leg_l": [110, -170, 160], "leg_r": [-142, 151, 200]}, feet_rot={"leg_r": [30, 0, -30]}, foot_lock={"leg_l": 0.5, "leg_r": 0.5},
             bones={"root": [-30, 0, 0], "spine_02": [22, 0, 0], "spine_04": [18, 0, 0], "head": [10, 10, 0], "thigh_l": [-46.2, -5.6, -7.2], "calf_l": [106.7, 0, 0], "thigh_r": [-28.9, 6.0, 10.6], "calf_r": [117.6, 0, 0],
                    "upperarm_r": [-40, 0, 26], "lowerarm_r": [0, 0, 80], "upperarm_l": [-62, 0, -10], "lowerarm_l": [0, 0, -50]})
    write("wu_rp", "Wakeup right rising palm (mid, launches on counter): she springs up off her back into a half crouch, the rear palm shoots forward and up under the chin, lead hand still near the floor.",
          {"move": "mia.wu_rp"}, [DOWN, SITR,
           *raise_feet(approach(dict(SITR, feet_rot={"leg_r": [0, 0, 0]}), t, ws=(0.06, 0.17, 0.32, 0.5, 0.67, 0.82, 0.93, 0.98)), ["leg_l"], z=170, upto=6, final={"leg_l": [110, -170, 85]}),
           at(t, "hit"), at(t, "active_end"),
           K("active_end+8", "crouch", pelvis_mm=[0, -20, -320], bones={"pelvis": [10, -22, 0], "upperarm_r": [0, 0, 60], "lowerarm_r": [0, 0, 80]}),
           K("end-4", "crouch"), K("end")], target=t)

    # ---------------------------------------------------------------- chain LK side kick
    sk_ = leg(600, 160, out=55, side="l", lean=0, foot=0)
    t = T(pelvis_mm=[-80, 30, -50], ik=FKL, feet_rot={"leg_r": [0, 0, -45]},
          bones=B(sk_, {"pelvis": [0, -40, -28], "spine_02": [0, 0, -14], "spine_04": [0, -8, -12], "neck_01": [0, 20, 10], "head": [0, 30, 15],
                 "upperarm_l": [-60, 0, -30], "lowerarm_l": [0, 0, -120], "upperarm_r": [-10, 0, 30], "lowerarm_r": [0, 0, 60], "bx_sash_01": [0, 0, 40]}))
    write("ch_lk", "Chain left side kick (mid, after the straight): she tips the body away to the right and thrusts the lead heel sideways into the ribs.",
          {"move": "mia.ch_lk"}, [K("start", ik=IKL, bones=plant("l", G0)),
           K("hit-10", pelvis_mm=[-15, 15, -60], ik=IKL, bones=B(plant("l", [-15, 15, -60]), {"pelvis": [0, -30, -6]})),
           K("hit-7", pelvis_mm=[-35, 20, -57], ik=FKL, feet_rot={"leg_r": [0, 0, -20]}, bones=B(leg(200, 520, out=25, side="l"), {"pelvis": [0, -33, -12], "upperarm_r": [-25, 0, 40]})),
           K("hit-4", pelvis_mm=[-55, 25, -54], ik=FKL, feet_rot={"leg_r": [0, 0, -35]}, bones=B(leg(320, 330, out=45, side="l"), {"pelvis": [0, -37, -20], "spine_02": [0, 0, -8], "upperarm_r": [-20, 0, 36]})),
           K("hit-2", pelvis_mm=[-70, 28, -52], ik=FKL, feet_rot={"leg_r": [0, 0, -42]}, bones=B(leg(500, 210, out=52, side="l", foot=0), {"pelvis": [0, -39, -25], "spine_02": [0, 0, -12], "spine_04": [0, -6, -10]})),
           at(t, "hit"), at(t, "active_end", bones=B(t["bones"], leg(615, 170, out=54, side="l", foot=0))),
           K("active_end+4", pelvis_mm=[-60, 25, -53], ik=FKL, feet_rot={"leg_r": [0, 0, -38]}, bones=B(leg(470, 260, out=46, side="l"), {"pelvis": [0, -38, -20]})),
           K("active_end+9", pelvis_mm=[-30, 15, -57], ik=FKL, feet_rot={"leg_r": [0, 0, -20]}, bones=B(leg(230, 520, out=22, side="l"), {"pelvis": [0, -32, -10]})),
           K("end-7", pelvis_mm=[-10, 5, -59], ik=FKL, bones=B(plant_lift("l", [-10, 5, -59], z=150), {"pelvis": [0, -27, -3]})),
           K("end-4", ik=IKL, bones=plant("l", G0)),
           K("end", ik=IKL, bones=plant("l", G0))], target=t, pivot_on_ball=["leg_r"])

    # ---------------------------------------------------------------- chain RK axe kick
    ax = leg(720, -330, side="r", lean=-30, foot=-20)
    t = T(pelvis_mm=[0, 60, -40], ik=FKR,
          bones=B(ax, {"pelvis": [-30, 8, 0], "spine_02": [-12, 0, 0], "spine_04": [-8, 0, 0], "neck_01": [15, 0, 0], "head": [14, -10, 0],
                 "upperarm_l": [-30, 0, -70], "lowerarm_l": [0, 0, -40], "upperarm_r": [-30, 0, 70], "lowerarm_r": [0, 0, 40], "bx_sash_01": [40, 0, 0]}))
    write("ch_rk", "Chain right axe kick (high, knocks down, end of the chain): the straight rear leg swings up past the face and the heel drops onto the head.",
          {"move": "mia.ch_rk"}, [K("start", ik=IKR, bones=plant("r", G0)),
           K("hit-13", pelvis_mm=[0, 20, -55], ik=IKR, bones=B(plant("r", [0, 20, -55]), {"pelvis": [-6, -10, 0]})),
           K("hit-10", pelvis_mm=[0, 26, -53], ik=FKR, bones=B(plant_lift("r", [0, 26, -53], z=200, lean=-8), {"pelvis": [-8, -6, 0]})),
           K("hit-6", pelvis_mm=[0, 42, -48], ik=FKR, bones=B(leg(500, 220, side="r", lean=-18), {"pelvis": [-18, 2, 0], "spine_02": [-5, 0, 0]})),
           K("hit-3", pelvis_mm=[0, 54, -43], ik=FKR, bones=B(leg(650, -200, side="r", lean=-26, foot=-10), {"pelvis": [-26, 6, 0], "spine_02": [-10, 0, 0], "upperarm_l": [-32, 0, -64], "upperarm_r": [-32, 0, 64], "lowerarm_r": [0, 0, 50]})),
           at(t, "hit"), at(t, "active_end", bones=B(t["bones"], leg(770, -250, side="r", lean=-30, foot=-20))),
           K("active_end+4", pelvis_mm=[0, 45, -44], ik=FKR, bones=B(leg(700, 120, side="r", lean=-22), {"pelvis": [-22, 6, 0], "spine_02": [-7, 0, 0]})),
           K("active_end+9", pelvis_mm=[0, 25, -55], ik=FKR, bones=B(leg(350, 520, side="r", lean=-10), {"pelvis": [-10, -6, 0]})),
           K("active_end+14", pelvis_mm=[0, 10, -58], ik=FKR, bones=B(plant_lift("r", [0, 10, -58], z=170, lean=-3), {"pelvis": [-3, -20, 0]})),
           K("end-4", ik=IKR, bones=plant("r", G0)),
           K("end", ik=IKR, bones=plant("r", G0))], target=t)

    # ---------------------------------------------------------------- power RK thrust kick
    pk = leg(880, 60, side="r", lean=-50, foot=-35)
    t = T(pelvis_mm=[0, 150, -70], ik=FKR, feet_rot={"leg_l": [0, 0, 12]},
          bones=B(pk, {"pelvis": [-50, 0, 0], "spine_02": [-14, 0, 0], "spine_03": [-6, 0, 0], "spine_04": [-10, 0, 0], "neck_01": [20, 0, 0], "head": [26, -6, 0],
                 "upperarm_l": [-20, 0, 60], "lowerarm_l": [0, 0, -20], "upperarm_r": [-20, 0, -60], "lowerarm_r": [0, 0, 20], "bx_sash_01": [55, 0, 0], "bx_hair_back": [-25, 0, 0]}))
    PW = [0, 50, -200]
    write("pw_rk", "Power right thrust kick (hold PN; mid, crumples, cinematic): she coils down low with the knee chambered at the chest, then the whole body tips back into one straight line and the rear heel spears forward at the stomach.",
          {"move": "mia.pw_rk"}, [K("start", ik=IKR, bones=plant("r", G0)),
           K("hit-20", pelvis_mm=PW, ik=IKR, bones=B(plant("r", PW), {"pelvis": [10, -20, 0], "spine_02": [14, 0, 0], "upperarm_l": [-50, 0, -70], "upperarm_r": [-50, 0, 70]})),
           K("hit-14", pelvis_mm=[0, 60, -210], ik=IKR, bones=B(plant("r", [0, 60, -210]), {"pelvis": [8, -15, 0], "spine_02": [14, 0, 0], "upperarm_l": [-50, 0, -70], "upperarm_r": [-50, 0, 70]})),
           K("hit-10", pelvis_mm=[0, 80, -180], ik=FKR, bones=B(leg(150, 420, side="r", lean=-8), {"pelvis": [-8, -8, 0], "spine_02": [12, 0, 0], "spine_04": [8, 0, 0], "upperarm_l": [-52, 0, -64], "upperarm_r": [-52, 0, 64], "lowerarm_r": [0, 0, 130]})),
           K("hit-7", pelvis_mm=[0, 100, -150], ik=FKR, bones=B(leg(320, 230, side="r", lean=-20), {"pelvis": [-20, -4, 0], "spine_02": [6, 0, 0], "spine_04": [4, 0, 0], "upperarm_l": [-50, 0, -30], "upperarm_r": [-50, 0, 30]})),
           K("hit-4", pelvis_mm=[0, 125, -110], ik=FKR, feet_rot={"leg_l": [0, 0, 8]},
             bones=B(leg(580, 150, side="r", lean=-36), {"pelvis": [-36, -2, 0], "spine_02": [-6, 0, 0], "spine_04": [-5, 0, 0], "head": [14, -4, 0], "upperarm_l": [-35, 0, 20], "upperarm_r": [-35, 0, -20]})),
           K("hit-2", pelvis_mm=[0, 140, -85], ik=FKR, feet_rot={"leg_l": [0, 0, 10]},
             bones=B(leg(760, 90, side="r", lean=-45, foot=-25), {"pelvis": [-45, -1, 0], "spine_02": [-11, 0, 0], "spine_04": [-8, 0, 0], "head": [22, -5, 0], "upperarm_l": [-26, 0, 45], "upperarm_r": [-26, 0, -45]})),
           at(t, "hit"), at(t, "active_end", bones=B(t["bones"], leg(900, 50, side="r", lean=-50, foot=-35))),
           K("active_end+5", pelvis_mm=[0, 130, -95], ik=FKR, feet_rot={"leg_l": [0, 0, 10]}, bones=B(leg(700, 150, side="r", lean=-40), {"pelvis": [-40, 0, 0], "spine_02": [-8, 0, 0], "upperarm_l": [-30, 0, 30], "upperarm_r": [-30, 0, -30]})),
           K("active_end+11", pelvis_mm=[0, 90, -110], ik=FKR, bones=B(leg(420, 380, side="r", lean=-22), {"pelvis": [-22, -6, 0], "upperarm_l": [-45, 0, -20], "upperarm_r": [-45, 0, 20]})),
           K("active_end+18", pelvis_mm=[0, 40, -90], ik=FKR, bones=B(plant_lift("r", [0, 40, -90], z=170, lean=-6), {"pelvis": [-6, -18, 0]})),
           K("end-6", ik=IKR, bones=plant("r", G0)),
           K("end", ik=IKR, bones=plant("r", G0))], target=t)
    print("moves_b ok")


def run_c():
    from mia_gen_common import K, T, at, write, leg, plant, lift, approach, blend, GFK, CFK, lifted

    def B(*ds, **kw):
        out = {}
        for d in ds:
            out.update(d)
        out.update(kw)
        return out

    FKL, FKR = {"leg_l": 0}, {"leg_r": 0}
    IKL, IKR = {"leg_l": 1}, {"leg_r": 1}
    G0 = [0, 0, -60]

    def KL(at_, pose="guard", side="r", pel=G0, z=200, crouch=False, bones=None, lock=None, **kw):
        """A key with the foot lifted straight up by IK."""
        l = lift(side, pel, z=z, crouch=crouch)
        if lock is not None:
            l["foot_lock"] = {f"leg_{side}": lock}
        b = dict(l["fk"]); b.update(bones or {})
        fr = dict(l["feet"]); fr.update(kw.pop("feet", {}))
        return K(at_, pose, pelvis_mm=pel, feet=fr, foot_lock=l["foot_lock"], ik=l["ik"], bones=b, **kw)

    # ---------------------------------------------------------------- crouch RK sweep (judge round 2: a spinning floor sweep)
    # she drops onto both hands, the hips spin round and the straight rear leg sweeps wide and flat along the floor
    SP = -36  # pelvis yaw of the spin at the hit: turns the sweeping leg across the 3/4 camera
    def sweep(w, fwd, down, out, at_, lean=None, yaw=None, pel=None, extra=None, wa=None):
        ln = round(8 + 18 * w, 1) if lean is None else lean  # from the crouch pelvis [8, -25, 0]
        yw = round(-25 + (SP + 25) * w, 1) if yaw is None else yaw
        a = w if wa is None else wa  # the arms may lead the legs
        b = B(leg(fwd, down, out=out, side="r", lean=ln), {"pelvis": [ln, yw, 0], "spine_02": [round(24 * w, 1), 0, 0], "spine_04": [round(20 * w, 1), round(10 * w, 1), 0],
              "head": [round(-28 * w, 1), round(-10 * w, 1), 0],
              "clavicle_l": [0, 0, round(-5 - 10 * w, 1)], "clavicle_r": [0, 0, round(5 + 10 * w, 1)],
              "upperarm_l": [round(-55 - 33 * a, 1), 0, round(-55 + 30 * a, 1)], "lowerarm_l": [0, 0, round(-125 + 117 * a, 1)],
              "upperarm_r": [round(-62 - 26 * a, 1), 0, round(45 - 20 * a, 1)], "lowerarm_r": [0, 0, round(135 - 127 * a, 1)]}, **(extra or {}))
        b["thigh_r"][0] = max(-123.0, b["thigh_r"][0])
        if extra:
            b.update(extra)
        return K(at_, "crouch", pelvis_mm=pel or [0, 20, round(-390 - 15 * w)], ik=FKR, bones=b, feet_rot={"leg_l": [0, 0, round(yw + 25)]})
    t = sweep(1.0, 760, 200, 30, "hit")
    # crouch base, explicit for every bone the sweep moves, so autofill never turns the hips over a planted FK foot
    # or swings the arms out and back before the sweep starts
    CR0 = B({b: sweep(0.0, 100, 400, 0, 0)["bones"][b] for b in t["bones"] if not b.startswith(("thigh", "calf", "foot"))}, CFK["r"])
    t.pop("at")
    write("cr_rk", "Crouching right spinning sweep (low, knocks down, hits a downed opponent): she drops onto both hands, the hips spin round and the straight rear leg sweeps wide and flat along the floor.",
          {"move": "mia.cr_rk"}, [K("start", "crouch", ik=IKR, bones=CFK["r"]),
           K("hit-12", "crouch", ik=IKR, bones=CR0),
           K("hit-10", "crouch", ik=FKR, bones=CR0, pelvis_mm=[0, 20, -390]),
           sweep(0.04, 100, 400, 0, "hit-8", extra=lifted(CFK["r"], "r", 20, 10)),
           sweep(0.15, 150, 290, 30, "hit-6", wa=0.3),
           sweep(0.4, 300, 280, 50, "hit-4", wa=0.62),
           sweep(0.8, 610, 230, 42, "hit-2", wa=0.92),
           
           at(dict(t), "hit"), sweep(1.0, 760, 200, 20, "active_end", yaw=SP - 2),
           sweep(0.85, 650, 220, 10, "active_end+5", yaw=SP - 3, lean=19, pel=[0, 20, -392]),
           sweep(0.5, 400, 260, 5, "active_end+11", yaw=-33),
           sweep(0.2, 180, 300, 3, "active_end+14", yaw=-29),
           K("end-9", "crouch", ik=FKR, bones=B(CR0, lifted(CFK["r"], "r", 20, 10), pelvis=[9, -26, 0]), pelvis_mm=[0, 20, -392]),
           K("end-6", "crouch", ik=FKR, bones=CR0, pelvis_mm=[0, 20, -390]),
           K("end-4", "crouch", ik=IKR, bones=CR0, pelvis_mm=[0, 20, -390]),
           K("end", "crouch", ik=IKR, bones=CFK["r"])], target=t, seed=False, pivot_on_ball=["leg_l"])

    # ---------------------------------------------------------------- sidestep RK crescent
    ck = leg(620, 120, out=48, side="r", lean=-10, foot=10)
    t = T(pelvis_mm=[30, -20, -45], ik=FKR, feet_rot={"leg_l": [0, 0, 15]},
          bones=B(ck, {"pelvis": [-10, 20, 8], "spine_02": [-4, 0, 12], "spine_04": [-4, -6, 10], "head": [6, -16, -10],
                 "upperarm_r": [-30, 0, -5], "lowerarm_r": [0, 0, 40], "upperarm_l": [-10, 0, -20], "lowerarm_l": [0, 0, -50], "bx_sash_01": [0, 0, -35]}))
    write("ss_rk", "Sidestep right crescent kick (mid, tracks both sides): coming out of the sidestep the straight rear leg swings out wide and hooks in at the ribs, arms open for balance.",
          {"move": "mia.ss_rk"}, [K("start", ik=IKR, bones=plant("r", G0)),
           KL("hit-11", "guard", "r", [8, 0, -60], z=200, bones={"pelvis": [0, -15, 0]}),
           K("hit-9", pelvis_mm=[13, -3, -57], ik=FKR, bones=B(leg(-40, 680, out=10, side="r", lean=-1), {"pelvis": [-1, -11, 1]})),
           K("hit-7", pelvis_mm=[16, -6, -55], ik=FKR, bones=B(leg(110, 600, out=20, side="r", lean=-2), {"pelvis": [-2, -6, 2]})),
           K("hit-6", pelvis_mm=[19, -9, -53], ik=FKR, bones=B(leg(220, 520, out=28, side="r", lean=-3), {"pelvis": [-3, 0, 3]})),
           K("hit-4", pelvis_mm=[23, -13, -50], ik=FKR, feet_rot={"leg_l": [0, 0, 8]}, bones=B(leg(390, 360, out=38, side="r", lean=-6), {"pelvis": [-6, 8, 5], "spine_02": [-2, 0, 7]})),
           K("hit-2", pelvis_mm=[28, -18, -46], ik=FKR, feet_rot={"leg_l": [0, 0, 13]}, bones=B(leg(560, 180, out=46, side="r", lean=-9, foot=6), {"pelvis": [-9, 16, 7], "spine_02": [-4, 0, 10], "spine_04": [-4, -4, 8]})),
           at(t, "hit"), at(t, "active_end", bones=B(t["bones"], leg(640, 140, out=38, side="r", lean=-10, foot=10))),
           K("active_end+5", pelvis_mm=[22, -12, -52], ik=FKR, feet_rot={"leg_l": [0, 0, 10]}, bones=B(leg(450, 330, out=28, side="r", lean=-6), {"pelvis": [-6, 10, 4]})),
           K("active_end+10", pelvis_mm=[10, -4, -58], ik=FKR, bones=B(leg(80, 600, out=10, side="r", lean=-2), {"pelvis": [-2, -12, 0]})),
           KL("end-7", "guard", "r", [5, 0, -60], z=230),
           K("end-3", ik=IKR, bones=plant("r", G0)),
           K("end", ik=IKR, bones=plant("r", G0))], target=t, pivot_on_ball=["leg_l"])

    # ---------------------------------------------------------------- wakeup LK: lead foot lifted by IK before the FK kick
    DOWN = K("start", "down")
    SITB = {"spine_02": [20, 0, 0], "spine_04": [15, 0, 0], "head": [10, 10, 0], "upperarm_l": [-47, 0, 10], "lowerarm_l": [0, 0, -35],
            "upperarm_r": [-47, 0, -10], "lowerarm_r": [0, 0, 35], "thigh_l": [-80, 0, -8], "calf_l": [120, 0, 0], "thigh_r": [-75, 0, 8], "calf_r": [115, 0, 0], "root": [-68, 0, 0]}
    SIT = K(5, "down", pelvis_mm=[0, 112, -239], ik={"leg_l": 1, "leg_r": 1}, feet={"leg_l": [158, 292, 153], "leg_r": [-163, 260, 132]}, bones=SITB)
    CRP = [0, 20, -390]
    wk = leg(600, 300, side="l", lean=-30, foot=-30)
    t = T(pose="crouch", pelvis_mm=[0, 60, -420], ik=FKL, feet={"leg_r": [-142, 151, 143]},
          bones=B(wk, {"thigh_r": [-46, 6, 10], "calf_r": [117, 0, 0], "root": [-30, 0, 0], "spine_02": [22, 0, 0], "spine_04": [16, 0, 0], "head": [18, 10, 0],
                 "upperarm_l": [-70, 0, 40], "lowerarm_l": [0, 0, -10], "upperarm_r": [-70, 0, -40], "lowerarm_r": [0, 0, 10]}))
    LFK = {"leg_l": 0, "leg_r": 1}
    CRF = {"leg_r": [-142, 151, 143]}
    CRR = {"leg_r": [30, 0, -30]}
    t = T(pose="crouch", pelvis_mm=[0, 40, -410], ik=LFK, feet=CRF, feet_rot={"leg_r": [30, 0, -24]},
          bones=B(leg(620, 330, side="l", lean=-12, foot=-30), plant("r", [0, 40, -410], crouch=True), {"root": [-12, 0, 0], "pelvis": [-6, -20, 0], "spine_02": [20, 0, 0], "spine_04": [14, 0, 0], "head": [14, 10, 0],
                 "upperarm_l": [-70, 0, 30], "lowerarm_l": [0, 0, -20], "upperarm_r": [-70, 0, -30], "lowerarm_r": [0, 0, 20]}))
    write("wu_lk", "Wakeup left low kick: from her back she rolls up onto the rear foot with both hands low and snaps the lead heel out at the shins, then settles into guard.",
          {"move": "mia.wu_lk"}, [DOWN, dict(SIT, at=4, ik=LFK, bones=dict(SIT["bones"], root=[-62, 0, 0])),
           K(8, "guard", pelvis_mm=[0, -20, -300], ik=LFK, feet={"leg_r": [-142, 151, 200]}, feet_rot=CRR, foot_lock={"leg_r": 0.5},
             bones=B(leg(260, 330, side="l", lean=-34), {"thigh_r": [-28.9, 6.0, 10.6], "calf_r": [117.6, 0, 0], "root": [-34, 0, 0], "spine_02": [22, 0, 0], "spine_04": [18, 0, 0], "head": [10, 10, 0],
                   "upperarm_l": [-68, 0, 27], "lowerarm_l": [0, 0, -24], "upperarm_r": [-68, 0, -27], "lowerarm_r": [0, 0, 24]})),
           *approach(K(8, "guard", pelvis_mm=[0, -20, -300], ik=LFK, feet={"leg_r": [-142, 151, 200]}, feet_rot=CRR, foot_lock={"leg_r": 0.5},
             bones=B(leg(260, 330, side="l", lean=-34), {"thigh_r": [-28.9, 6.0, 10.6], "calf_r": [117.6, 0, 0], "root": [-34, 0, 0], "spine_02": [22, 0, 0], "spine_04": [18, 0, 0], "head": [10, 10, 0],
                   "upperarm_l": [-68, 0, 27], "lowerarm_l": [0, 0, -24], "upperarm_r": [-68, 0, -27], "lowerarm_r": [0, 0, 24]})), t, ws=(0.17, 0.48, 0.82)),
           at(t, "hit"), at(t, "active_end"),
           K("active_end+5", "crouch", pelvis_mm=[0, 30, -400], ik=LFK, feet=CRF, feet_rot=CRR, bones=B(leg(330, 330, side="l", lean=-8), {"root": [-8, 0, 0], "spine_02": [18, 0, 0]})),
           K("active_end+8", "crouch", ik=LFK, feet=CRF, feet_rot=CRR, bones=B(lifted(CFK["l"], "l", 20, 10), {"root": [-3, 0, 0]})),
           K("active_end+11", "crouch", ik=LFK, feet=CRF, feet_rot=CRR, bones=B(CFK["l"], {"root": [-1, 0, 0]})),
           K("end-4", "crouch", ik={"leg_l": 1}, bones=CFK["l"]),
           K("end")], target=t)

    # ---------------------------------------------------------------- chain LK side kick
    sk_ = leg(600, 160, out=55, side="l", lean=0, foot=0)
    t = T(pelvis_mm=[-80, 30, -50], ik=FKL, feet_rot={"leg_r": [0, 0, -45]},
          bones=B(sk_, {"pelvis": [0, -40, -28], "spine_02": [0, 0, -14], "spine_04": [0, -8, -12], "neck_01": [0, 20, 10], "head": [0, 30, 15],
                 "upperarm_l": [-60, 0, -30], "lowerarm_l": [0, 0, -120], "upperarm_r": [-10, 0, 30], "lowerarm_r": [0, 0, 60], "bx_sash_01": [0, 0, 40]}))
    write("ch_lk", "Chain left side kick (mid, after the straight): she tips the body away to the right and thrusts the lead heel sideways into the ribs.",
          {"move": "mia.ch_lk"}, [K("start", ik=IKL, bones=plant("l", G0)),
           KL("hit-11", "guard", "l", [-12, 12, -60], z=220, bones={"pelvis": [0, -29, -5]}),
           K("hit-7", pelvis_mm=[-35, 20, -57], ik=FKL, feet_rot={"leg_r": [0, 0, -20]}, bones=B(leg(220, 480, out=28, side="l"), {"pelvis": [0, -33, -12]})),
           K("hit-4", pelvis_mm=[-55, 25, -54], ik=FKL, feet_rot={"leg_r": [0, 0, -35]}, bones=B(leg(340, 320, out=45, side="l"), {"pelvis": [0, -37, -20], "spine_02": [0, 0, -8]})),
           K("hit-2", pelvis_mm=[-70, 28, -52], ik=FKL, feet_rot={"leg_r": [0, 0, -42]}, bones=B(leg(500, 210, out=52, side="l", foot=0), {"pelvis": [0, -39, -25], "spine_02": [0, 0, -12], "spine_04": [0, -6, -10]})),
           at(t, "hit"), at(t, "active_end", bones=B(t["bones"], leg(615, 170, out=54, side="l", foot=0))),
           K("active_end+4", pelvis_mm=[-60, 25, -53], ik=FKL, feet_rot={"leg_r": [0, 0, -38]}, bones=B(leg(470, 260, out=46, side="l"), {"pelvis": [0, -38, -20]})),
           K("active_end+9", pelvis_mm=[-30, 15, -57], ik=FKL, feet_rot={"leg_r": [0, 0, -20]}, bones=B(leg(230, 500, out=24, side="l"), {"pelvis": [0, -32, -10]})),
           KL("end-6", "guard", "l", [-10, 5, -59], z=220, bones={"pelvis": [0, -27, -3]}),
           K("end-2", ik=IKL, bones=plant("l", G0)),
           K("end", ik=IKL, bones=plant("l", G0))], target=t, pivot_on_ball=["leg_r"])

    # ---------------------------------------------------------------- chain RK axe kick
    ax = leg(720, -330, side="r", lean=-30, foot=-20)
    t = T(pelvis_mm=[0, 60, -40], ik=FKR,
          bones=B(ax, {"pelvis": [-30, 8, 0], "spine_02": [-12, 0, 0], "spine_04": [-8, 0, 0], "neck_01": [15, 0, 0], "head": [14, -10, 0],
                 "upperarm_l": [-30, 0, -70], "lowerarm_l": [0, 0, -40], "upperarm_r": [-30, 0, 70], "lowerarm_r": [0, 0, 40], "bx_sash_01": [40, 0, 0]}))
    write("ch_rk", "Chain right axe kick (high, knocks down, end of the chain): the straight rear leg swings up past the face and the heel drops onto the head.",
          {"move": "mia.ch_rk"}, [K("start", ik=IKR, bones=plant("r", G0)),
           KL("hit-11", "guard", "r", [0, 20, -56], z=200, bones={"pelvis": [-6, -12, 0]}),
           K("hit-9", pelvis_mm=[0, 29, -52], ik=FKR, bones=B(leg(80, 640, side="r", lean=-10), {"pelvis": [-10, -5, 0]})),
           K("hit-7", pelvis_mm=[0, 35, -50], ik=FKR, bones=B(leg(380, 430, side="r", lean=-14), {"pelvis": [-14, -2, 0]})),
           K("hit-6", pelvis_mm=[0, 42, -48], ik=FKR, bones=B(leg(520, 220, side="r", lean=-18), {"pelvis": [-18, 2, 0], "spine_02": [-5, 0, 0]})),
           K("hit-3", pelvis_mm=[0, 54, -43], ik=FKR, bones=B(leg(660, -180, side="r", lean=-26, foot=-10), {"pelvis": [-26, 6, 0], "spine_02": [-10, 0, 0]})),
           at(t, "hit"), at(t, "active_end", bones=B(t["bones"], leg(770, -250, side="r", lean=-30, foot=-20))),
           K("active_end+4", pelvis_mm=[0, 45, -44], ik=FKR, bones=B(leg(700, 120, side="r", lean=-22), {"pelvis": [-22, 6, 0], "spine_02": [-7, 0, 0]})),
           K("active_end+9", pelvis_mm=[0, 25, -55], ik=FKR, bones=B(leg(350, 520, side="r", lean=-10), {"pelvis": [-10, -6, 0]})),
           KL("active_end+14", "guard", "r", [0, 10, -58], z=200, bones={"pelvis": [-3, -20, 0]}),
           K("end-3", ik=IKR, bones=plant("r", G0)),
           K("end", ik=IKR, bones=plant("r", G0))], target=t)

    # ---------------------------------------------------------------- power RK thrust kick
    pk = leg(880, 60, side="r", lean=-50, foot=-35)
    t = T(pelvis_mm=[0, 150, -70], ik=FKR, feet_rot={"leg_l": [0, 0, 12]},
          bones=B(pk, {"pelvis": [-50, 0, 0], "spine_02": [-14, 0, 0], "spine_03": [-6, 0, 0], "spine_04": [-10, 0, 0], "neck_01": [20, 0, 0], "head": [26, -6, 0],
                 "upperarm_l": [-20, 0, 60], "lowerarm_l": [0, 0, -20], "upperarm_r": [-20, 0, -60], "lowerarm_r": [0, 0, 20], "bx_sash_01": [55, 0, 0], "bx_hair_back": [-25, 0, 0]}))
    PW = [0, 50, -200]
    write("pw_rk", "Power right thrust kick (hold PN; mid, crumples, cinematic): she coils down low with the knee chambered at the chest, then the whole body tips back into one straight line and the rear heel spears forward at the stomach.",
          {"move": "mia.pw_rk"}, [K("start", ik=IKR, bones=plant("r", G0)),
           K("hit-20", pelvis_mm=PW, ik=IKR, bones=B(plant("r", PW), {"pelvis": [10, -20, 0], "spine_02": [14, 0, 0], "upperarm_l": [-50, 0, -70], "upperarm_r": [-50, 0, 70]})),
           KL("hit-14", "guard", "r", [0, 60, -200], z=220, bones={"pelvis": [8, -15, 0], "spine_02": [14, 0, 0], "upperarm_l": [-50, 0, -70], "upperarm_r": [-50, 0, 70]}),
           K("hit-10", pelvis_mm=[0, 80, -180], ik=FKR, bones=B(leg(150, 420, side="r", lean=-8), {"pelvis": [-8, -8, 0], "spine_02": [12, 0, 0], "spine_04": [8, 0, 0], "upperarm_l": [-52, 0, -60], "upperarm_r": [-52, 0, 55], "lowerarm_r": [0, 0, 120]})),
           K("hit-7", pelvis_mm=[0, 100, -150], ik=FKR, bones=B(leg(320, 230, side="r", lean=-20), {"pelvis": [-20, -4, 0], "spine_02": [6, 0, 0], "spine_04": [4, 0, 0], "upperarm_l": [-46, 0, -20], "upperarm_r": [-46, 0, 20], "lowerarm_r": [0, 0, 90]})),
           K("hit-4", pelvis_mm=[0, 125, -110], ik=FKR, feet_rot={"leg_l": [0, 0, 8]},
             bones=B(leg(580, 150, side="r", lean=-36), {"pelvis": [-36, -2, 0], "spine_02": [-6, 0, 0], "spine_04": [-5, 0, 0], "head": [14, -4, 0], "upperarm_l": [-35, 0, 20], "upperarm_r": [-35, 0, -20], "lowerarm_r": [0, 0, 55]})),
           K("hit-2", pelvis_mm=[0, 140, -85], ik=FKR, feet_rot={"leg_l": [0, 0, 10]},
             bones=B(leg(760, 90, side="r", lean=-45, foot=-25), {"pelvis": [-45, -1, 0], "spine_02": [-11, 0, 0], "spine_04": [-8, 0, 0], "head": [22, -5, 0], "upperarm_l": [-26, 0, 45], "upperarm_r": [-26, 0, -45], "lowerarm_r": [0, 0, 32]})),
           at(t, "hit"), at(t, "active_end", bones=B(t["bones"], leg(900, 50, side="r", lean=-50, foot=-35))),
           K("active_end+5", pelvis_mm=[0, 130, -95], ik=FKR, feet_rot={"leg_l": [0, 0, 10]}, bones=B(leg(700, 150, side="r", lean=-40), {"pelvis": [-40, 0, 0], "spine_02": [-8, 0, 0], "upperarm_l": [-30, 0, 30], "upperarm_r": [-30, 0, -30]})),
           K("active_end+11", pelvis_mm=[0, 90, -110], ik=FKR, bones=B(leg(420, 380, side="r", lean=-22), {"pelvis": [-22, -6, 0], "upperarm_l": [-45, 0, -20], "upperarm_r": [-45, 0, 20]})),
           KL("active_end+18", "guard", "r", [0, 40, -90], z=220, bones={"pelvis": [-6, -18, 0]}),
           K("end-4", ik=IKR, bones=plant("r", G0)),
           K("end", ik=IKR, bones=plant("r", G0))], target=t, pivot_on_ball=["leg_l"])
    print("moves_c ok")

