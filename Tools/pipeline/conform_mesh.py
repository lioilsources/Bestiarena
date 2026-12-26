"""Conform an auto-rigged mesh (TRELLIS mesh + UniRig skeleton, from the L40S) to our skeleton and re-weight it.

  blender -b --factory-startup -P Tools/pipeline/conform_mesh.py -- <char> <rigged.glb> [out.fbx]

Our skeleton (Data/skeleton/<char>.json) stays the source of truth:
  1. map the UniRig joints to our bones by topology (humanoid: root with a spine chain and two legs, a chest with
     a neck and two arms; left = +X), scale the mesh to height_mm with the feet on the ground;
  2. build our hierarchy with its rest joints at the mesh joints, bind the mesh with automatic weights;
  3. pose that armature onto our rest pose (bone directions and lengths of the JSON) and apply the deformation, so
     the mesh now stands in our rest pose;
  4. bind the conformed mesh to the real armature (built from the JSON) with automatic weights. Heat weighting
     fails on vertices split at UV seams, so vertices are welded first (merge by distance 0.0005); vertices still
     without a weight get the nearest deforming bone.
Output: FBX with armature + textured mesh (default run/assets/mesh/<char>/<char>_mesh.fbx) and a JSON report.
Only the humanoid mapping exists; a quadruped needs its own mapping (see handoff in docs/pipeline.md).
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


def main():
    t0 = time.time()
    args = C.script_args()
    char, glb = args[0], args[1]
    out = Path(args[2]) if len(args) > 2 else C.env_out(f"mesh/{char}/{char}_mesh.fbx")
    sk = C.skeleton(char)
    C.reset_scene()
    bpy.ops.import_scene.gltf(filepath=glb)
    U = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    meshes = sorted((o for o in bpy.data.objects if o.type == "MESH"), key=lambda o: len(o.data.vertices))
    mesh = meshes[-1]
    for o in meshes[:-1]:
        bpy.data.objects.remove(o)
    J = map_humanoid(U)
    # world-space mesh, unparented, scaled to the skeleton height with the feet on the ground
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
    zs = [v.co.z for v in mesh.data.vertices]
    s = sk["height_mm"] / 1000 / (max(zs) - min(zs))
    off = Vector((-J["pelvis"].x, -J["pelvis"].y, -min(zs)))
    M = Matrix.Diagonal((s, s, s, 1)) @ Matrix.Translation(off)
    mesh.data.transform(M)
    for k, v in list(J.items()):
        J[k] = [M @ p for p in v] if isinstance(v, list) else M @ v
    welded = weld(mesh)
    # spine_01..05 along the UniRig spine polyline, at the fractions of our rest spine
    poly = J.pop("_spine_poly") + [J["neck_01"]]
    lens = [(b - a).length for a, b in zip(poly, poly[1:])]
    total = sum(lens)
    bones = {b["name"]: b for b in sk["bones"]}
    z0, z1 = bones["pelvis"]["head"][2], bones["neck_01"]["head"][2]

    def along(fr):
        d = fr * total
        for (a, b), ln in zip(zip(poly, poly[1:]), lens):
            if d <= ln:
                return a.lerp(b, d / ln if ln else 0)
            d -= ln
        return poly[-1]
    for i in range(1, 6):
        n = f"spine_{i:02d}"
        J[n] = along((bones[n]["head"][2] - z0) / (z1 - z0))
    # rest heads of every bone of our hierarchy in the mesh pose; unmapped bones keep their JSON offset to the parent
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

    def tail_of(name):
        if name in nxt:
            return heads[nxt[name]]
        if name in tips:
            return tips[name]
        b = bones[name]
        return heads[name] + C.mm(b["tail"]) - C.mm(b["head"])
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
    rep = dict(char=char, source=glb, fbx=str(out), verts=len(mesh.data.vertices), welded=welded,
               unweighted_fixed_fit=fixed_fit, unweighted_fixed=fixed, groups=len(mesh.vertex_groups),
               height_mm=round((max(zs) - min(zs)) * 1000), scale=round(s, 4), blender=C.blender_version(),
               seconds=round(time.time() - t0, 1), peak_rss_mb=C.peak_rss_mb())
    C.write_json(out.with_suffix(".json"), rep, indent=1)
    print("BESTIA_RESULT " + json.dumps(rep))


main()
