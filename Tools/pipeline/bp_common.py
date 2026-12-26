"""Shared Blender helpers of the asset pipeline (run inside `blender -b --factory-startup -P <script> -- ...`).

Skeleton definitions: Data/skeleton/<char>.json (mm, Blender axes: Z up, the character faces -Y, left is +X).
"""
import json
import math
import os
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Euler, Matrix, Vector

REPO = Path(__file__).resolve().parents[2]
FPS = 60


def script_args():
    return sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []


def load_json(path):
    with open(path) as f:
        return json.load(f)


def skeleton(char):
    return load_json(REPO / "Data" / "skeleton" / f"{char}.json")


def mm(v):
    return Vector(v) / 1000.0


def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.render.fps = FPS
    sc.unit_settings.system = "METRIC"
    sc.unit_settings.scale_length = 1.0
    return sc


def build_armature(sk, name="Armature"):
    """Armature object named "Armature" (UE then does not add an extra root bone)."""
    data = bpy.data.armatures.new(sk["code"])
    obj = bpy.data.objects.new(name, data)
    bpy.context.scene.collection.objects.link(obj)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    xaxis = Vector((1, 0, 0))
    for b in sk["bones"]:
        eb = data.edit_bones.new(b["name"])
        eb.head, eb.tail = mm(b["head"]), mm(b["tail"])
        eb.use_deform = b.get("deform", True)
        d = (eb.tail - eb.head).normalized()
        if b.get("roll") == "up" or abs(d.dot(xaxis)) > 0.9:
            eb.align_roll(Vector((0, 0, 1)))
        else:
            eb.align_roll(xaxis.cross(d))
    for b in sk["bones"]:
        if b["parent"]:
            data.edit_bones[b["name"]].parent = data.edit_bones[b["parent"]]
            data.edit_bones[b["name"]].use_connect = False
    bpy.ops.object.mode_set(mode="OBJECT")
    for pb in obj.pose.bones:
        pb.rotation_mode = "XYZ"
    return obj


def capsule(bm, a, b, r, segs=12, rings=8):
    """Capsule from a to b with radius r, added to bm; returns its new vertices."""
    ln = (b - a).length
    res = bmesh.ops.create_uvsphere(bm, u_segments=segs, v_segments=rings, radius=r)
    verts = res["verts"]
    for v in verts:
        v.co.z += ln / 2 if v.co.z >= -1e-6 else -ln / 2
    rot = Vector((0, 0, 1)).rotation_difference((b - a).normalized()).to_matrix().to_4x4()
    mat = Matrix.Translation((a + b) / 2) @ rot
    bmesh.ops.transform(bm, matrix=mat, verts=verts)
    return verts


def build_proxy(sk, arm):
    """One capsule per bone with r_mm, joined, parented with automatic weights. Unweighted vertices (heat weighting
    can fail on disjoint islands) get their own bone at weight 1, so every vertex deforms."""
    bm = bmesh.new()
    owner = []
    for b in sk["bones"]:
        if not b.get("r_mm"):
            continue
        a, t, r = mm(b["head"]), mm(b["tail"]), b["r_mm"] / 1000.0
        if b.get("inset") and (t - a).length >= 2 * r - 1e-6:  # end caps inside the bone (head top = bone tail)
            d = (t - a).normalized() * r
            a, t = a + d, t - d
        vs = capsule(bm, a, t, r)
        owner += [b["name"]] * len(vs)
    me = bpy.data.meshes.new(f"{sk['code']}_proxy")
    bm.to_mesh(me)
    bm.free()
    obj = bpy.data.objects.new(f"{sk['code']}_proxy", me)
    bpy.context.scene.collection.objects.link(obj)
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    arm.select_set(True)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.parent_set(type="ARMATURE_AUTO")
    fixed = fix_unweighted(obj, owner)
    return obj, fixed


def fix_unweighted(obj, owner):
    groups = {g.index: g.name for g in obj.vertex_groups}
    fixed = 0
    for v in obj.data.vertices:
        if sum(g.weight for g in v.groups if g.group in groups) > 1e-4:
            continue
        name = owner[v.index]
        vg = obj.vertex_groups.get(name) or obj.vertex_groups.new(name=name)
        vg.add([v.index], 1.0, "REPLACE")
        fixed += 1
    return fixed


def export_fbx(path, anim):
    Path(path).parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.export_scene.fbx(
        filepath=str(path), use_selection=False, object_types={"ARMATURE", "MESH"}, global_scale=1.0,
        apply_unit_scale=True, apply_scale_options="FBX_SCALE_NONE", add_leaf_bones=False,
        primary_bone_axis="Y", secondary_bone_axis="X", armature_nodetype="NULL", use_armature_deform_only=False,
        bake_anim=anim, bake_anim_use_all_bones=True, bake_anim_use_nla_strips=False, bake_anim_use_all_actions=False,
        bake_anim_force_startend_keying=True, bake_anim_step=1.0, bake_anim_simplify_factor=0.0, mesh_smooth_type="FACE")


def import_fbx(path):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=str(path), automatic_bone_orientation=False, primary_bone_axis="Y",
                             secondary_bone_axis="X", use_anim=True, anim_offset=0.0)
    new = [o for o in bpy.data.objects if o not in before]
    arm = next(o for o in new if o.type == "ARMATURE")
    meshes = [o for o in new if o.type == "MESH"]
    return arm, meshes


def euler_deg(m, prev=None):
    e = m.to_euler("XYZ", prev) if prev is not None else m.to_euler("XYZ")
    return e, [round(math.degrees(a), 2) for a in e]


def blender_version():
    return bpy.app.version_string


def peak_rss_mb():
    try:
        import resource
        r = resource.getrusage(resource.RUSAGE_SELF).ru_maxrss
        return int(r / (1 << 20)) if sys.platform == "darwin" else int(r / 1024)
    except Exception:
        return 0


def write_json(path, obj, indent=None):
    Path(path).parent.mkdir(parents=True, exist_ok=True)
    with open(path, "w") as f:
        json.dump(obj, f, indent=indent, separators=None if indent else (",", ":"))
        f.write("\n")


def env_out(default):
    return Path(os.environ.get("BESTIA_ASSETS", str(REPO / "run" / "assets"))) / default


# ------------------------------------------------------------------ render --
def setup_render(res=(512, 512), silhouette=False):
    sc = bpy.context.scene
    sc.render.engine = "BLENDER_WORKBENCH"
    sc.render.resolution_x, sc.render.resolution_y = res
    sc.render.resolution_percentage = 100
    sc.render.film_transparent = False
    sh = sc.display.shading
    sc.render.image_settings.file_format = "PNG"
    sc.render.image_settings.color_mode = "RGB"
    if silhouette:
        sh.light = "FLAT"
        sh.color_type = "SINGLE"
        sh.single_color = (0, 0, 0)
        sh.show_object_outline = False
        sh.show_cavity = False
        sh.show_shadows = False
        sh.show_specular_highlight = False
        sc.view_settings.view_transform = "Standard"
    else:
        sh.light = "STUDIO"
        sh.color_type = "OBJECT"
        for o in sc.objects:
            if o.type == "MESH":
                o.color = (0.80, 0.42, 0.30, 1) if o.name != "ground" else (0.93, 0.93, 0.93, 1)
        sh.show_object_outline = True
        sh.show_cavity = True
        sh.cavity_type = "WORLD"
        sc.view_settings.view_transform = "Standard"
    world = bpy.data.worlds.new("bg")
    sc.world = world
    world.color = (1, 1, 1)
    sc.display.shading.background_type = "WORLD" if hasattr(sc.display.shading, "background_type") else None
    return sc


def ortho_camera(location, look_at, scale):
    cam = bpy.data.cameras.new("cam")
    cam.type = "ORTHO"
    cam.ortho_scale = scale
    obj = bpy.data.objects.new("cam", cam)
    bpy.context.scene.collection.objects.link(obj)
    obj.location = Vector(location)
    d = Vector(look_at) - obj.location
    obj.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
    bpy.context.scene.camera = obj
    return obj


def ground(size=8.0):
    me = bpy.data.meshes.new("ground")
    bm = bmesh.new()
    bmesh.ops.create_grid(bm, x_segments=1, y_segments=1, size=size / 2)
    bm.to_mesh(me)
    bm.free()
    obj = bpy.data.objects.new("ground", me)
    bpy.context.scene.collection.objects.link(obj)
    obj.color = (0.93, 0.93, 0.93, 1)
    return obj


def render_to(path):
    sc = bpy.context.scene
    sc.render.filepath = str(path)
    bpy.ops.render.render(write_still=True)
