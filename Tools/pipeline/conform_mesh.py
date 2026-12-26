"""Conform an auto-rigged mesh (TRELLIS mesh + UniRig skeleton, from the L40S) to our skeleton and re-weight it.

  blender -b --factory-startup -P Tools/pipeline/conform_mesh.py -- <char> <rigged.glb> [out.fbx]

Our skeleton (Data/skeleton/<char>.json) stays the source of truth:
  1. map the UniRig joints to our bones by topology (humanoid: root with a spine chain and two legs, a chest with
     a neck and two arms; quadruped: hip hub with spine, hind legs and tail, shoulder hub with neck and front legs,
     bone arms found in the mesh; left = +X), scale the mesh (humanoid: to height_mm, quadruped: leg joints to their
     JSON height) with the feet on the ground;
  2. build our hierarchy with its rest joints at the mesh joints, bind the mesh with automatic weights;
  3. pose that armature onto our rest pose (bone directions and lengths of the JSON) and apply the deformation, so
     the mesh now stands in our rest pose;
  4. bind the conformed mesh to the real armature (built from the JSON) with automatic weights. Heat weighting
     fails on vertices split at UV seams, so vertices are welded first (merge by distance 0.0005); vertices still
     without a weight get the nearest deforming bone.
Output: FBX with armature + textured mesh (default run/assets/mesh/<char>/<char>_mesh.fbx) and a JSON report.
Two mappings: humanoid (mia) and quadruped (any skeleton with four `legs`, bestie: map_quadruped + find_arms).
"""
import json
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bmesh  # noqa: E402
import bp_common as C  # noqa: E402
import bpy  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402
from mathutils.geometry import intersect_point_line  # noqa: E402

WELD = 0.0005


def chain(b):
    out = [b]
    while len(b.children) == 1:
        b = b.children[0]
        out.append(b)
    return out, b


def map_humanoid(U):
    """UniRig humanoid -> {our bone: world head} plus tips, by topology only (bone names are bone_N)."""
    W = U.matrix_world
    pos = lambda b: W @ b.head_local  # noqa: E731
    root = next(b for b in U.data.bones if b.parent is None)
    kids = sorted(root.children, key=lambda c: pos(c).z)
    up = kids[-1]
    legs = [c for c in kids if c != up]
    if len(legs) != 2:
        raise RuntimeError(f"root has {len(root.children)} children, expected spine + 2 legs")
    spine, chest = chain(up)
    if len(chest.children) < 3:
        raise RuntimeError("no chest with neck and two arms")
    ck = sorted(chest.children, key=lambda c: abs(pos(c).x))
    neck = ck[0]
    arms = sorted(ck[1:3], key=lambda c: pos(c).x)  # [right (-X), left (+X)]
    J = {"pelvis": pos(root)}
    sp = [pos(root)] + [pos(b) for b in spine]
    J["_spine_poly"] = sp
    nchain, _ = chain(neck)
    J["neck_01"] = pos(nchain[0])
    J["head"] = pos(nchain[-1]) if len(nchain) > 1 else pos(nchain[0])
    J["neck_02"] = (J["neck_01"] + J["head"]) / 2
    for side, a in (("r", arms[0]), ("l", arms[1])):
        c, _ = chain(a)
        if len(c) < 4:
            raise RuntimeError(f"arm {side} has {len(c)} bones")
        J[f"clavicle_{side}"], J[f"upperarm_{side}"], J[f"lowerarm_{side}"], J[f"hand_{side}"] = (pos(x) for x in c[:4])
        J[f"_hand_tip_{side}"] = pos(c[-1]) if len(c) > 4 else pos(c[3]) + (pos(c[3]) - pos(c[2])) * 0.3
    for leg in legs:
        side = "l" if pos(leg).x > pos(root).x else "r"
        c, _ = chain(leg)
        if len(c) < 3:
            raise RuntimeError(f"leg {side} has {len(c)} bones")
        J[f"thigh_{side}"], J[f"calf_{side}"], J[f"foot_{side}"] = (pos(x) for x in c[:3])
        J[f"ball_{side}"] = pos(c[3]) if len(c) > 3 else pos(c[2]) + Vector((0, -0.08, -0.05))
    return J


def map_quadruped(U):
    """UniRig quadruped -> joints {name: world point}, by topology only.

    Hip hub (first bone of the root chain with 3+ children): two lateral children are the hind legs, the central
    child pointing forward (-Y) the spine and the one pointing back the tail (the tail may also hang off the root).
    The spine runs to the shoulder hub (3+ children): lateral = front legs, central = neck. The neck ends in the
    head bone; its central child is the jaw, lateral children the horns. UniRig gives no chain for the extra
    bone arms: they are found in the mesh (find_arms).
    """
    W = U.matrix_world
    pos = lambda b: W @ b.head_local  # noqa: E731
    end = lambda b: W @ b.tail_local  # noqa: E731
    root = next(b for b in U.data.bones if b.parent is None)
    path = [root]
    while len(path[-1].children) < 3:
        if len(path[-1].children) == 0:
            raise RuntimeError("no hip hub with legs, spine and tail")
        path.append(max(path[-1].children, key=lambda c: len(c.children_recursive)))
    hub = path[-1]
    cand = list(hub.children) + [c for a in path[:-1] for c in a.children if c not in path]
    lateral = lambda c, ref: abs(pos(c).x - ref.x) > 0.25 * abs(pos(c).y - ref.y) + 0.01 and abs(end(c).x - ref.x) > 0.02  # noqa: E731
    hx = pos(hub)
    hind = [c for c in cand if lateral(c, hx)]
    central = sorted((c for c in cand if c not in hind), key=lambda c: pos(c).y + end(c).y)
    if len(hind) != 2 or len(central) < 2:
        raise RuntimeError(f"hip hub: {len(hind)} lateral, {len(central)} central children")
    spine_start, tail_start = central[0], central[-1]
    J = {"pelvis": pos(path[0])}
    spine = [b for b in path[1:]]
    b = spine_start
    while len(b.children) == 1:
        spine.append(b)
        b = b.children[0]
    spine.append(b)
    shoulder = b
    if len(shoulder.children) < 3:
        raise RuntimeError("no shoulder hub with neck and two front legs")
    sx = pos(shoulder)
    front = [c for c in shoulder.children if lateral(c, sx) or abs(end(c).x - sx.x) > 0.03]
    neck = [c for c in shoulder.children if c not in front]
    if len(front) != 2 or len(neck) != 1:
        raise RuntimeError(f"shoulder hub: {len(front)} front legs, {len(neck)} necks")
    J["_spine_poly"] = [pos(x) for x in spine]
    nchain, head = chain(neck[0])
    if len(head.children) > 1 or len(nchain) == 1:
        nb = nchain[:-1] if len(nchain) > 1 else nchain
    else:
        nb, head = nchain[:-1], nchain[-1]
    J["neck_01"] = pos(nb[0])
    J["head"] = pos(head)
    J["neck_02"] = pos(nb[1]) if len(nb) > 1 else (J["neck_01"] + J["head"]) / 2
    J["_head_tip"] = end(head)
    hk = list(head.children)
    for c in hk:
        cc, last = chain(c)
        if abs(pos(c).x - pos(head).x) < 0.01:
            J["_jaw_tip"] = end(last)
        else:
            sd = "l" if pos(c).x > pos(head).x else "r"
            J[f"bx_horn_{sd}"], J[f"_horn_tip_{sd}"] = pos(c), end(last)
    for c in front:
        sd = "l" if pos(c).x + end(c).x > 2 * sx.x else "r"
        cc, last = chain(c)
        if len(cc) < 4:
            raise RuntimeError(f"front leg {sd} has {len(cc)} bones")
        J[f"leg_front_upper_{sd}"], J[f"leg_front_lower_{sd}"], J[f"paw_front_{sd}"] = (pos(x) for x in cc[1:4])
    for c in hind:
        sd = "l" if pos(c).x > hx.x else "r"
        cc, last = chain(c)
        if len(cc) < 4:
            raise RuntimeError(f"hind leg {sd} has {len(cc)} bones")
        (J[f"leg_back_upper_{sd}"], J[f"leg_back_lower_{sd}"], J[f"leg_back_hock_{sd}"],
         J[f"paw_back_{sd}"]) = (pos(x) for x in cc[:4])
    tc, last = chain(tail_start)
    J["_tail_poly"] = [pos(x) for x in tc] + [end(last)]
    return J


def find_arms(mesh, J, above=0.25, inner=0.12, reach=0.15):
    """The two bone arms rise above the carapace: vertices more than `above` m over the highest spine joint, behind the
    neck and more than `inner` m off the midline, split by side. Each cluster gives a centre polyline along its main
    axis (12 bins), extended `reach` m down into the shoulder; the root end is the lower one."""
    import numpy as np
    zt = max(p.z for p in J["_spine_poly"]) + above
    arms = {}
    for sd, sign in (("l", 1), ("r", -1)):
        pts = np.array([tuple(v.co) for v in mesh.data.vertices
                        if v.co.z > zt and v.co.y > J["neck_01"].y and sign * v.co.x > inner])
        if len(pts) < 50:
            raise RuntimeError(f"arm {sd}: only {len(pts)} vertices above the carapace")
        c = pts.mean(axis=0)
        axis = np.linalg.svd(pts - c)[2][0]
        t = (pts - c) @ axis
        if pts[t < np.percentile(t, 10)][:, 2].mean() > pts[t > np.percentile(t, 90)][:, 2].mean():
            axis, t = -axis, -t
        edges = np.linspace(t.min(), t.max(), 13)
        poly = [Vector(pts[(t >= a) & (t <= b)].mean(axis=0)) for a, b in zip(edges, edges[1:]) if ((t >= a) & (t <= b)).any()]
        d = (poly[1] - poly[0]).normalized()
        arms[sd] = dict(poly=[poly[0] - d * reach] + poly, verts=len(pts))
    return arms


def fit_quadruped(J, mesh, sk):
    """Rest heads and tails of every bone of our hierarchy in the mesh pose (quadruped).

    Mapped joints come from UniRig and the arm polylines; chains with more of our bones than UniRig joints (spine,
    tail, arms) are split at the arc-length fractions of our rest chain. Paw tips are the front-most low vertex
    under each paw. Unmapped bones (scapulae, jaw, carapace) keep their JSON offset to the parent, turned back by the
    parent's rest-to-mesh rotation, so posing onto our rest moves them rigidly with the parent.
    """
    bones = {b["name"]: b for b in sk["bones"]}
    jh = lambda n: C.mm(bones[n]["head"])  # noqa: E731
    jt = lambda n: C.mm(bones[n]["tail"])  # noqa: E731
    heads, tails = {}, {}
    # spine: pelvis .. neck_01
    names = ["pelvis", "spine_01", "spine_02", "spine_03", "neck_01"]
    fr = arc_fractions([jh(n) for n in names])
    poly = [J["pelvis"]] + J["_spine_poly"] + [J["neck_01"]]
    for n, f in zip(names, fr):
        heads[n] = along(poly, f)
    heads["neck_02"], heads["head"] = J["neck_02"], J["head"]
    # tail: bx_tail_01 .. bx_tail_club and its tip
    names = [f"bx_tail_{i:02d}" for i in range(1, 11)] + ["bx_tail_club"]
    fr = arc_fractions([jh(n) for n in names] + [jt("bx_tail_club")])
    for n, f in zip(names, fr):
        heads[n] = along(J["_tail_poly"], f)
    tails["bx_tail_club"] = J["_tail_poly"][-1]
    # arms from the mesh
    arms = find_arms(mesh, J)
    for sd in "lr":
        names = [f"bx_arm_upper_{sd}", f"bx_arm_lower_{sd}", f"bx_claw_{sd}"]
        fr = arc_fractions([jh(n) for n in names] + [jt(names[-1])])
        for n, f in zip(names, fr):
            heads[n] = along(arms[sd]["poly"], f)
        tails[names[-1]] = arms[sd]["poly"][-1]
    for k, v in J.items():
        if not k.startswith("_") and k not in heads:
            heads[k] = v
    verts = [v.co for v in mesh.data.vertices]
    ground = min(v.z for v in verts)
    for paw in ("paw_front_l", "paw_front_r", "paw_back_l", "paw_back_r"):
        p = heads[paw]
        low = [v for v in verts if abs(v.x - p.x) < 0.12 and abs(v.y - p.y) < 0.25 and v.z < ground + 0.06]
        tails[paw] = Vector((p.x, min(v.y for v in low), ground + 0.02)) if low else p + jt(paw) - jh(paw)
    tails["head"] = Vector((J["_head_tip"].x, min(v.y for v in verts) + 0.03, J["_head_tip"].z))
    for sd in "lr":
        if f"_horn_tip_{sd}" in J:
            tails[f"bx_horn_{sd}"] = J[f"_horn_tip_{sd}"]
    nxt = {"pelvis": "spine_01", "spine_01": "spine_02", "spine_02": "spine_03", "spine_03": "neck_01",
           "neck_01": "neck_02", "neck_02": "head"}
    for i in range(1, 10):
        nxt[f"bx_tail_{i:02d}"] = f"bx_tail_{i + 1:02d}"
    nxt["bx_tail_10"] = "bx_tail_club"
    for sd in "lr":
        nxt.update({f"leg_front_upper_{sd}": f"leg_front_lower_{sd}", f"leg_front_lower_{sd}": f"paw_front_{sd}",
                    f"leg_back_upper_{sd}": f"leg_back_lower_{sd}", f"leg_back_lower_{sd}": f"leg_back_hock_{sd}",
                    f"leg_back_hock_{sd}": f"paw_back_{sd}", f"bx_arm_upper_{sd}": f"bx_arm_lower_{sd}",
                    f"bx_arm_lower_{sd}": f"bx_claw_{sd}", f"scapula_{sd}": f"leg_front_upper_{sd}"})
    for n, m in nxt.items():
        tails.setdefault(n, heads[m])
    rot = {}  # rest -> mesh rotation per bone
    for b in sk["bones"]:
        n, p = b["name"], b["parent"]
        if n not in heads:
            if n.startswith("scapula_"):  # the scapula hangs above the front leg it carries
                child = "leg_front_upper_" + n[-1]
                heads[n] = heads[child] + rot[p] @ (jh(n) - jh(child))
            elif p:
                heads[n] = heads[p] + rot[p] @ (jh(n) - jh(p))
            else:
                heads[n] = jh(n)
        if n not in tails:
            if n == "bx_jaw" and "_jaw_tip" in J:
                tails[n] = J["_jaw_tip"]
            else:
                tails[n] = heads[n] + (rot[p] if p else Matrix()) @ (jt(n) - jh(n))
        want, have = jt(n) - jh(n), tails[n] - heads[n]
        rot[n] = want.rotation_difference(have).to_matrix() if have.length > 1e-6 else Matrix.Identity(3)
    extra = dict(arm_verts={sd: arms[sd]["verts"] for sd in arms}, mapped=sorted(k for k in J if not k.startswith("_")))
    return heads, tails, extra


def weld(mesh):
    bm = bmesh.new()
    bm.from_mesh(mesh.data)
    n = len(bm.verts)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=WELD)
    merged = n - len(bm.verts)
    bm.to_mesh(mesh.data)
    bm.free()
    return merged


def bind(mesh, arm):
    """Automatic (heat) weights, then the nearest deforming bone for every vertex left without a weight."""
    for m in list(mesh.modifiers):
        mesh.modifiers.remove(m)
    mesh.vertex_groups.clear()
    mesh.parent = None
    bpy.ops.object.select_all(action="DESELECT")
    mesh.select_set(True)
    arm.select_set(True)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.parent_set(type="ARMATURE_AUTO")
    segs = [(b.name, arm.matrix_world @ b.head_local, arm.matrix_world @ b.tail_local) for b in arm.data.bones if b.use_deform]
    fixed = 0
    for v in mesh.data.vertices:
        if sum(g.weight for g in v.groups) > 1e-4:
            continue
        p = mesh.matrix_world @ v.co
        best, bd = None, 1e9
        for name, h, t in segs:
            q, f = intersect_point_line(p, h, t)
            q = h if f < 0 else t if f > 1 else q
            d = (p - q).length
            if d < bd:
                best, bd = name, d
        vg = mesh.vertex_groups.get(best) or mesh.vertex_groups.new(name=best)
        vg.add([v.index], 1.0, "REPLACE")
        fixed += 1
    return fixed


def load_rigged(glb):
    """Import the UniRig GLB; return (UniRig armature, the largest mesh); smaller helper meshes are dropped."""
    bpy.ops.import_scene.gltf(filepath=glb)
    U = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    meshes = sorted((o for o in bpy.data.objects if o.type == "MESH"), key=lambda o: len(o.data.vertices))
    for o in meshes[:-1]:
        bpy.data.objects.remove(o)
    return U, meshes[-1]


def free_mesh(mesh, U):
    """World-space mesh, unparented, without the UniRig armature, modifiers or groups."""
    mw = mesh.matrix_world.copy()
    mesh.parent = None
    mesh.matrix_world = mw
    for m in list(mesh.modifiers):
        mesh.modifiers.remove(m)
    mesh.vertex_groups.clear()
    bpy.data.objects.remove(U)
    bpy.ops.object.select_all(action="DESELECT")
    mesh.select_set(True)
    bpy.context.view_layer.objects.active = mesh
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)


def scale_to(mesh, J, s, centre):
    """Scale mesh and joints by s about centre (x, y), with the lowest vertex on the ground."""
    zs = [v.co.z for v in mesh.data.vertices]
    M = Matrix.Diagonal((s, s, s, 1)) @ Matrix.Translation(Vector((-centre.x, -centre.y, -min(zs))))
    mesh.data.transform(M)
    for k, v in list(J.items()):
        J[k] = [M @ p for p in v] if isinstance(v, list) else M @ v
    return M


def fit_humanoid(J, sk):
    """Rest heads and tails of every bone of our hierarchy in the mesh pose (humanoid)."""
    bones = {b["name"]: b for b in sk["bones"]}
    # spine_01..05 along the UniRig spine polyline, at the fractions of our rest spine
    poly = J.pop("_spine_poly") + [J["neck_01"]]
    z0, z1 = bones["pelvis"]["head"][2], bones["neck_01"]["head"][2]
    for i in range(1, 6):
        n = f"spine_{i:02d}"
        J[n] = along(poly, (bones[n]["head"][2] - z0) / (z1 - z0))
    # unmapped bones keep their JSON offset to the parent
    heads = {}
    for b in sk["bones"]:
        if b["name"] in J:
            heads[b["name"]] = J[b["name"]]
        elif b["parent"]:
            heads[b["name"]] = heads[b["parent"]] + C.mm(b["head"]) - C.mm(bones[b["parent"]]["head"])
        else:
            heads[b["name"]] = C.mm(b["head"])
    tips = {"head": Vector((J["head"].x, J["head"].y, sk["height_mm"] / 1000)), "hand_l": J["_hand_tip_l"],
            "hand_r": J["_hand_tip_r"]}
    nxt = {"pelvis": "spine_01", "spine_01": "spine_02", "spine_02": "spine_03", "spine_03": "spine_04", "spine_04": "spine_05",
           "spine_05": "neck_01", "neck_01": "neck_02", "neck_02": "head"}
    for sd in "lr":
        nxt.update({f"clavicle_{sd}": f"upperarm_{sd}", f"upperarm_{sd}": f"lowerarm_{sd}", f"lowerarm_{sd}": f"hand_{sd}",
                    f"thigh_{sd}": f"calf_{sd}", f"calf_{sd}": f"foot_{sd}", f"foot_{sd}": f"ball_{sd}"})
        tips[f"ball_{sd}"] = J[f"ball_{sd}"] + (C.mm(bones[f"ball_{sd}"]["tail"]) - C.mm(bones[f"ball_{sd}"]["head"]))
    tails = {}
    for name in heads:
        if name in nxt:
            tails[name] = heads[nxt[name]]
        elif name in tips:
            tails[name] = tips[name]
        else:
            tails[name] = heads[name] + C.mm(bones[name]["tail"]) - C.mm(bones[name]["head"])
    return heads, tails


def along(poly, fr):
    """Point at arc-length fraction fr of a polyline."""
    lens = [(b - a).length for a, b in zip(poly, poly[1:])]
    d = fr * sum(lens)
    for (a, b), ln in zip(zip(poly, poly[1:]), lens):
        if d <= ln:
            return a.lerp(b, d / ln if ln else 0)
        d -= ln
    return poly[-1].copy()


def arc_fractions(points):
    lens = [(b - a).length for a, b in zip(points, points[1:])]
    total, acc, out = sum(lens), 0.0, [0.0]
    for ln in lens:
        acc += ln
        out.append(acc / total)
    return out


def main():
    t0 = time.time()
    args = C.script_args()
    char, glb = args[0], args[1]
    out = Path(args[2]) if len(args) > 2 else C.env_out(f"mesh/{char}/{char}_mesh.fbx")
    sk = C.skeleton(char)
    quad = len(sk.get("legs", {})) == 4
    C.reset_scene()
    U, mesh = load_rigged(glb)
    extra = {}
    if quad:
        J = map_quadruped(U)
        free_mesh(mesh, U)
        # scale: mean height of the four leg joints above the ground = the JSON value
        zmin = min(v.co.z for v in mesh.data.vertices)
        legs = [f"leg_{e}_upper_{sd}" for e in ("front", "back") for sd in "lr"]
        want = sum(b["head"][2] for b in sk["bones"] if b["name"] in legs) / 4000
        s = want / (sum(J[n].z for n in legs) / 4 - zmin)
        scale_to(mesh, J, s, J["pelvis"])
        welded = weld(mesh)
        heads, tails, extra = fit_quadruped(J, mesh, sk)
    else:
        J = map_humanoid(U)
        free_mesh(mesh, U)
        zs = [v.co.z for v in mesh.data.vertices]
        s = sk["height_mm"] / 1000 / (max(zs) - min(zs))
        scale_to(mesh, J, s, J["pelvis"])
        welded = weld(mesh)
        heads, tails = fit_humanoid(J, sk)

    def tail_of(name):
        return tails[name]
    # 2. armature in the mesh pose, mesh bound to it
    P = C.build_armature(sk, name="PoseFit")
    bpy.ops.object.mode_set(mode="EDIT")
    for eb in P.data.edit_bones:
        eb.head, eb.tail = heads[eb.name], tail_of(eb.name)
        eb.inherit_scale = "NONE"
    bpy.ops.object.mode_set(mode="OBJECT")
    fixed_fit = bind(mesh, P)
    # 3. pose onto our rest: per bone (root first) armature-space matrix = JSON head, JSON direction, JSON length
    bpy.context.view_layer.objects.active = P
    bpy.ops.object.mode_set(mode="POSE")
    for b in sk["bones"]:
        pb = P.pose.bones[b["name"]]
        rest = pb.bone.matrix_local
        cur = (rest.to_3x3() @ Vector((0, 1, 0))).normalized()
        want = C.mm(b["tail"]) - C.mm(b["head"])
        rot = cur.rotation_difference(want.normalized()).to_matrix().to_4x4()
        k = want.length / max(pb.bone.length, 1e-6)
        pb.matrix = Matrix.Translation(C.mm(b["head"])) @ rot @ rest.to_3x3().to_4x4() @ Matrix.Diagonal((1, k, 1, 1))
        bpy.context.view_layer.update()
    bpy.ops.object.mode_set(mode="OBJECT")
    bpy.context.view_layer.objects.active = mesh
    mod = next(m for m in mesh.modifiers if m.type == "ARMATURE")
    bpy.ops.object.modifier_apply(modifier=mod.name)
    mesh.parent = None
    bpy.data.objects.remove(P)
    # 4. bind to the real armature from the JSON
    A = C.build_armature(sk)
    welded += weld(mesh)
    fixed = bind(mesh, A)
    mesh.name = f"{char}_mesh"
    out.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.export_scene.fbx(
        filepath=str(out), use_selection=False, object_types={"ARMATURE", "MESH"}, apply_unit_scale=True,
        apply_scale_options="FBX_SCALE_NONE", add_leaf_bones=False, primary_bone_axis="Y", secondary_bone_axis="X",
        armature_nodetype="NULL", bake_anim=False, path_mode="COPY", embed_textures=True, mesh_smooth_type="FACE")
    zs = [(mesh.matrix_world @ v.co).z for v in mesh.data.vertices]
    rep = dict(char=char, source=glb, mapping="quadruped" if quad else "humanoid", **extra, fbx=str(out), verts=len(mesh.data.vertices), welded=welded,
               unweighted_fixed_fit=fixed_fit, unweighted_fixed=fixed, groups=len(mesh.vertex_groups),
               height_mm=round((max(zs) - min(zs)) * 1000), scale=round(s, 4), blender=C.blender_version(),
               seconds=round(time.time() - t0, 1), peak_rss_mb=C.peak_rss_mb())
    C.write_json(out.with_suffix(".json"), rep, indent=1)
    print("BESTIA_RESULT " + json.dumps(rep))


main()
