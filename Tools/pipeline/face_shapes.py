"""Face shape keys for a conformed mesh (M5a): procedural vertex offsets around the eyes and mouth.

    blender -b --factory-startup -P Tools/pipeline/face_shapes.py -- <char> [--mesh <fbx>] [--out <fbx>]

Reads run/assets/mesh/<char>/<char>_mesh.fbx, takes the vertices of the head region (above the head bone,
picked by position: the auto-rig weights most face vertices to the hair bones) and works in head-local
millimetres (origin at the head bone head, Z up, face toward -Y, like the skeleton). The face landmarks come
from the vertex cloud itself: the lowest front vertex is the chin, the eye line sits at `EYE_FRAC` of the
head height above it, the mouth at `MOUTH_FRAC`. Each shape is a smooth
displacement field with a cosine falloff, so it works on any vertex density (a low-poly face only gets a
coarse expression). Writes <char>_mesh_face.fbx (mesh + armature + shape keys), <char>_face_shapes.png
(neutral + every shape, front and three-quarter) and <char>_face_shapes.json (vertex counts per shape).
"""
import math
import sys
from pathlib import Path

import bpy
from mathutils import Matrix, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bp_common as C  # noqa: E402

EYE_FRAC = 0.40     # eye line, share of the head height above the chin (anime proportions)
MOUTH_FRAC = 0.12   # mouth line
EYE_X_FRAC = 0.22   # eye centre, share of the head width off the middle
SHAPES = ["blink_l", "blink_r", "jaw_open", "angry", "pain", "smile"]


def falloff(d, r):
    """1 at the centre, 0 at radius r, smooth (cosine)."""
    if d >= r:
        return 0.0
    return 0.5 * (1 + math.cos(math.pi * d / r))


def head_frame(arm):
    pb = arm.pose.bones.get("head") or next(b for b in arm.pose.bones if "head" in b.name.lower())
    m = arm.matrix_world @ pb.bone.matrix_local
    # head-local axes in world terms: keep world orientation (Z up, -Y forward), move origin to the bone head
    return pb.name, Matrix.Translation(m.translation)


def landmarks(pts):
    xs = [p.x for p in pts]
    ys = [p.y for p in pts]
    zs = [p.z for p in pts]
    front = min(ys)  # the face looks toward -Y
    zmax = max(zs)
    zmin = min(p.z for p in pts if p.y < front + 0.4 * (max(ys) - front))  # chin: lowest vertex of the front part
    h = zmax - zmin
    w = max(xs) - min(xs)
    lm = {
        "chin_z": zmin, "top_z": zmax, "height": h, "width": w, "front_y": front,
        "eye_z": zmin + EYE_FRAC * h, "mouth_z": zmin + MOUTH_FRAC * h, "eye_x": EYE_X_FRAC * w,
    }
    # the face surface depth at a given height: the most forward vertex near that height
    def depth_at(z, band=0.06 * h):
        near = [p.y for p in pts if abs(p.z - z) < band and abs(p.x) < 0.3 * w]
        return min(near) if near else front
    lm["eye_y"] = depth_at(lm["eye_z"])
    lm["mouth_y"] = depth_at(lm["mouth_z"])
    return lm


def offsets(name, p, lm):
    """Displacement (head-local mm) of one vertex for one shape; zero away from the face."""
    h, w = lm["height"], lm["width"]
    d = Vector()
    on_face = p.y < lm["eye_y"] + 0.18 * h  # front part of the head only
    if not on_face:
        return d
    if name in ("blink_l", "blink_r", "pain"):
        sides = {"blink_l": [1], "blink_r": [-1], "pain": [1, -1]}[name]
        for s in sides:
            c = Vector((s * lm["eye_x"], lm["eye_y"], lm["eye_z"]))
            k = falloff(math.hypot((p.x - c.x) / 1.6, p.z - c.z), 0.12 * h)
            if k > 0:
                amt = 1.0 if name != "pain" else 0.45  # pain: a squint
                if p.z > c.z:  # upper lid closes down onto the eye line
                    d.z += -(p.z - c.z) * 0.95 * amt * k
                else:  # lower lid comes up a little
                    d.z += (c.z - p.z) * 0.35 * amt * k
    if name == "jaw_open":
        if p.z < lm["mouth_z"]:
            pivot = Vector((0, lm["mouth_y"] + 0.35 * h, lm["mouth_z"] + 0.08 * h))
            k = min(1.0, (lm["mouth_z"] - p.z) / (0.12 * h)) * falloff(abs(p.x), 0.45 * w)
            a = math.radians(14) * k
            r = p - pivot
            rot = Matrix.Rotation(a, 3, "X")  # chin swings down and a little back
            d += (rot @ r) - r
    if name in ("smile", "pain"):
        for s in (1, -1):
            c = Vector((s * 0.13 * w, lm["mouth_y"], lm["mouth_z"]))
            k = falloff(math.hypot(p.x - c.x, p.z - c.z), 0.09 * h)
            if k > 0:
                up = 0.035 * h if name == "smile" else -0.03 * h
                d += Vector((s * 0.02 * w, 0.015 * h if name == "smile" else 0, up)) * k
    if name in ("angry", "pain"):
        brow_z = lm["eye_z"] + 0.11 * h
        for s in (1, -1):
            inner = Vector((s * 0.08 * w, lm["eye_y"], brow_z))
            k = falloff(math.hypot((p.x - inner.x) / 1.4, p.z - inner.z), 0.10 * h)
            if k > 0:
                if name == "angry":  # inner brows down and together
                    d += Vector((-s * 0.02 * w, -0.01 * h, -0.045 * h)) * k
                else:  # pain: inner brows up
                    d += Vector((-s * 0.01 * w, 0, 0.035 * h)) * k
        if name == "angry":
            for s in (1, -1):  # mouth corners pressed down a little
                c = Vector((s * 0.13 * w, lm["mouth_y"], lm["mouth_z"]))
                d.z += -0.015 * h * falloff(math.hypot(p.x - c.x, p.z - c.z), 0.08 * h)
    return d


def main():
    args = C.script_args()
    char = args[0] if args else "mia"
    def opt(flag, default):
        return Path(args[args.index(flag) + 1]) if flag in args else default
    base = C.REPO / "run" / "assets" / "mesh" / char
    src = opt("--mesh", base / f"{char}_mesh.fbx")
    out = opt("--out", base / f"{char}_mesh_face.fbx")
    C.reset_scene()
    arm, meshes = C.import_fbx(src)
    head_name, frame = head_frame(arm)
    inv = frame.inverted()
    report = {"char": char, "source": src.name, "head_bone": head_name, "shapes": {}}
    for me in meshes:
        vw = me.matrix_world
        idx, pts = [], []
        for v in me.data.vertices:
            p = inv @ (vw @ v.co) * 1000.0
            if p.z > -15 and abs(p.x) < 110 and abs(p.y) < 200:
                idx.append(v.index)
                pts.append(p)
        if len(pts) < 20:
            continue
        lm = landmarks(pts)
        report["head_verts"] = len(pts)
        report["landmarks_mm"] = {k: round(v, 1) for k, v in lm.items()}
        if not me.data.shape_keys:
            me.shape_key_add(name="Basis", from_mix=False)
        to_local = (vw.inverted().to_3x3()) @ (frame.to_3x3())
        for name in SHAPES:
            sk = me.shape_key_add(name=name, from_mix=False)
            moved = 0
            for i, p in zip(idx, pts):
                d = offsets(name, p, lm)
                if d.length > 0.05:
                    sk.data[i].co = me.data.vertices[i].co + to_local @ (d / 1000.0)
                    moved += 1
            report["shapes"][name] = {"verts": moved}
    if not report["shapes"]:
        raise SystemExit("face_shapes: no head vertices found")
    out.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.export_scene.fbx(
        filepath=str(out), use_selection=False, object_types={"ARMATURE", "MESH"}, global_scale=1.0,
        apply_unit_scale=True, apply_scale_options="FBX_SCALE_NONE", add_leaf_bones=False,
        primary_bone_axis="Y", secondary_bone_axis="X", armature_nodetype="NULL", use_armature_deform_only=False,
        use_mesh_modifiers=False, bake_anim=False, mesh_smooth_type="FACE")
    report["fbx"] = str(out.relative_to(C.REPO)) if out.is_relative_to(C.REPO) else out.name
    render(char, arm, meshes, frame, base, report)
    C.write_json(base / f"{char}_face_shapes.json", report, indent=1)
    print("BESTIA_RESULT", {k: report[k] for k in ("head_verts", "shapes")})


def render(char, arm, meshes, frame, base, report):
    """Neutral + each shape at full weight, front and three-quarter close-ups, stacked into one sheet."""
    sc = C.setup_render((360, 360))
    sc.display.shading.color_type = "TEXTURE"
    head = frame.translation
    h = report["landmarks_mm"]["height"] / 1000.0
    centre = head + Vector((0, 0, 0.45 * h))
    tiles = []
    tmp = base / "_face_tmp"
    tmp.mkdir(exist_ok=True)
    for view, loc in (("front", (0, -1.2, 0.0)), ("3q", (-0.85, -0.85, 0.05))):
        cam = C.ortho_camera(centre + Vector(loc), centre, 1.5 * h)
        for name in ["neutral"] + SHAPES:
            for me in meshes:
                if me.data.shape_keys:
                    for kb in me.data.shape_keys.key_blocks[1:]:
                        kb.value = 1.0 if kb.name == name else 0.0
            p = tmp / f"{view}_{name}.png"
            C.render_to(p)
            tiles.append(p)
        bpy.data.objects.remove(cam)
    sheet = base / f"{char}_face_shapes.png"
    stack(tiles, 1 + len(SHAPES), sheet)
    for p in tiles:
        p.unlink()
    tmp.rmdir()
    report["sheet"] = sheet.name


def stack(paths, cols, out):
    imgs = [bpy.data.images.load(str(p)) for p in paths]
    w, h = imgs[0].size
    rows = (len(imgs) + cols - 1) // cols
    big = bpy.data.images.new("sheet", w * cols, h * rows)
    px = [1.0] * (w * cols * h * rows * 4)
    for n, im in enumerate(imgs):
        src = list(im.pixels)
        cx, cy = n % cols, rows - 1 - n // cols
        for y in range(h):
            row = src[y * w * 4:(y + 1) * w * 4]
            start = ((cy * h + y) * w * cols + cx * w) * 4
            px[start:start + w * 4] = row
    big.pixels = px
    big.filepath_raw = str(out)
    big.file_format = "PNG"
    big.save()


main()
