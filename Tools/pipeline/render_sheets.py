"""Contact sheets and silhouette sheet from the exported clip FBX files (Workbench, headless).

  blender -b --factory-startup -P Tools/pipeline/render_sheets.py -- <char> [clip ...] [--clips DIR] [--out DIR]
        [--mesh FBX]     use this rigged mesh FBX (same skeleton) instead of the proxy inside each clip FBX

Contact sheet: 8 frames per clip (the hit frame always among them), 3/4 front view, frame number in each tile.
Silhouette sheet: black silhouette at the hit frame of every attack of the character, from the fixed side camera in
Data/skeleton/<char>.json ("silhouette") and from the front, plus the pairwise IoU of the masks averaged over both
views (silhouettes.json): two attacks with a score above max_iou look alike (plan ch. 1.4: no two attacks of one character may have a similar silhouette).
Target silhouettes (M5a): an attack whose pose file has a "target" pose also gets the silhouette of that one-frame
target clip (grey rows of the sheet) and target_iou = IoU of target and hit frame, mean of both views.
"""
import json
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bp_common as C  # noqa: E402
import bpy  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Vector  # noqa: E402

TILE = 360
PER_CLIP = 8


def load_bake(clips_dir, char, clip):
    return C.load_json(Path(clips_dir) / f"{char}_{clip}.bake.json")


def text(body, loc, size, color=(0.1, 0.1, 0.1)):
    cu = bpy.data.curves.new("t", "FONT")
    cu.body = body
    cu.size = size
    ob = bpy.data.objects.new("t", cu)
    bpy.context.scene.collection.objects.link(ob)
    ob.location = loc
    return ob


def read_png(path):
    img = bpy.data.images.load(str(path))
    w, h = img.size
    px = np.array(img.pixels[:], dtype=np.float32).reshape(h, w, 4)
    bpy.data.images.remove(img)
    return px


def write_png(path, px):
    h, w = px.shape[:2]
    img = bpy.data.images.new("sheet", w, h, alpha=True)
    img.pixels.foreach_set(px.astype(np.float32).ravel())
    img.filepath_raw = str(path)
    img.file_format = "PNG"
    img.save()
    bpy.data.images.remove(img)


def grid(tiles, cols):
    rows = (len(tiles) + cols - 1) // cols
    h, w = tiles[0].shape[:2]
    sheet = np.ones((rows * h, cols * w, 4), dtype=np.float32)
    for i, t in enumerate(tiles):
        r, c = divmod(i, cols)
        y0 = (rows - 1 - r) * h  # Blender pixels are bottom-up
        sheet[y0:y0 + h, c * w:(c + 1) * w] = t
    return sheet


def pick_frames(n, hit):
    fr = sorted({1 + round(i * (n - 1) / (PER_CLIP - 1)) for i in range(PER_CLIP)})
    if hit and hit not in fr:
        fr[min(range(len(fr)), key=lambda i: abs(fr[i] - hit))] = hit
    return sorted(set(fr))


def scene_for(fbx, mesh_fbx, silhouette, res):
    C.reset_scene()
    arm, meshes = C.import_fbx(fbx)
    if mesh_fbx:
        for m in meshes:
            bpy.data.objects.remove(m)
        marm, mmeshes = C.import_fbx(mesh_fbx)
        for m in mmeshes:
            mod = next((x for x in m.modifiers if x.type == "ARMATURE"), None) or m.modifiers.new("arm", "ARMATURE")
            mod.object = arm
            m.parent = arm
            m.matrix_parent_inverse = arm.matrix_world.inverted()
        bpy.data.objects.remove(marm)
    C.setup_render(res, silhouette=silhouette)
    if mesh_fbx and not silhouette:
        bpy.context.scene.display.shading.color_type = "TEXTURE"
    return arm


def root_world(arm):
    pb = arm.pose.bones.get("root")
    return (arm.matrix_world @ pb.matrix).translation if pb else Vector()


def contact(char, clips, clips_dir, out, mesh_fbx, tmp):
    rows = []
    for clip in clips:
        bake = load_bake(clips_dir, char, clip)
        n = bake["frame_range"][1] - bake["frame_range"][0] + 1
        hit = bake["anchors"]["hit"] if "move" in bake["spec"] else None
        arm = scene_for(bake["fbx"], mesh_fbx, False, (TILE, TILE))
        C.ground(12)
        big = len(C.skeleton(char)["legs"]) > 2  # a quadruped with a tail needs a wider view
        cam = C.ortho_camera((5, -6, 2.6) if not big else (7, -8, 3.4), (0, 0, 0.95 if not big else 1.1),
                             2.2 if not big else 4.4)
        label = text("", (0, 0, 0), cam.data.ortho_scale * 0.06)
        label.parent = cam
        label.location = (-cam.data.ortho_scale * 0.47, cam.data.ortho_scale * 0.42, -3)
        cam_off = cam.location.copy()
        tiles = []
        for f in pick_frames(n, hit):
            bpy.context.scene.frame_set(f)
            r = root_world(arm)
            # follow the root sideways, and most of the way up in the air, so jump clips keep the head in frame
            cam.location = cam_off + Vector((r.x, r.y, 0.7 * max(0.0, r.z)))
            label.data.body = f"{clip} f{f}/{n}" + ("  HIT" if f == hit else "")
            p = Path(tmp) / f"{char}_{clip}_{f:03d}.png"
            C.render_to(p)
            tiles.append(read_png(p))
        while len(tiles) < PER_CLIP:
            tiles.append(np.ones_like(tiles[0]))
        rows.append(np.concatenate(tiles, axis=1))
    sheet = np.concatenate(rows[::-1], axis=0)
    path = Path(out) / f"{char}_contact.png"
    write_png(path, sheet)
    return path


def silhouette_views(cfg):
    """The configured side camera and a front camera at the same distance (character faces -Y)."""
    cam, look = cfg["camera"], cfg["look_at"]
    d = ((cam[0] - look[0]) ** 2 + (cam[1] - look[1]) ** 2) ** 0.5
    return [("side", cam, look), ("front", [look[0], look[1] - d, cam[2]], look)]


def silhouettes(char, clips, clips_dir, out, mesh_fbx, tmp):
    """Black silhouette at the hit frame of every attack, side and front view. Pair score = mean IoU of the two
    views; above max_iou the two attacks read alike."""
    sk = C.skeleton(char)
    cfg = sk["silhouette"]
    views = silhouette_views(cfg)
    attacks = [(clip, b) for clip in clips for b in [load_bake(clips_dir, char, clip)] if "move" in b["spec"]]
    masks = {v[0]: [] for v in views}
    tiles = {v[0]: [] for v in views}
    names = []
    for clip, bake in attacks:
        hit = bake["anchors"]["hit"]
        names.append(bake["spec"]["move"])
        for vname, cam, look in views:
            scene_for(bake["fbx"], mesh_fbx, True, (TILE, TILE))
            camo = C.ortho_camera(C.mm(cam), C.mm(look), cfg["ortho_mm"] / 1000)
            bpy.context.scene.frame_set(hit)
            p = Path(tmp) / f"{char}_{clip}_sil_{vname}.png"
            C.render_to(p)
            masks[vname].append(read_png(p)[..., 0] < 0.5)
            lab = text(f"{bake['spec']['move']} f{hit} {vname}", (0, 0, 0), cfg["ortho_mm"] / 1000 * 0.05)
            lab.parent = camo
            lab.location = (-cfg["ortho_mm"] / 1000 * 0.46, cfg["ortho_mm"] / 1000 * 0.42, -1)
            p2 = Path(tmp) / f"{char}_{clip}_sil_{vname}_label.png"
            C.render_to(p2)
            tiles[vname].append(read_png(p2))
    # target silhouettes (plan ch. 1.4): the intended hit pose of every attack against the clip's hit frame
    targets = []
    ttiles = {v[0]: [] for v in views}
    for k, (clip, bake) in enumerate(attacks):
        tf = bake.get("target_fbx")
        if not tf or not Path(tf).exists():
            targets.append(dict(move=names[k], target_iou=None))
            for vname, _, _ in views:
                ttiles[vname].append(np.ones((TILE, TILE, 4), dtype=np.float32))
            continue
        ious = {}
        for vname, cam, look in views:
            scene_for(tf, mesh_fbx, True, (TILE, TILE))
            camo = C.ortho_camera(C.mm(cam), C.mm(look), cfg["ortho_mm"] / 1000)
            bpy.context.scene.frame_set(1)
            p = Path(tmp) / f"{char}_{clip}_target_{vname}.png"
            C.render_to(p)
            tm = read_png(p)[..., 0] < 0.5
            hm = masks[vname][k]
            union = np.logical_or(tm, hm).sum()
            ious[vname] = round(float(np.logical_and(tm, hm).sum() / union) if union else 1.0, 3)
            lab = text(f"target {names[k]} {vname}", (0, 0, 0), cfg["ortho_mm"] / 1000 * 0.05)
            lab.parent = camo
            lab.location = (-cfg["ortho_mm"] / 1000 * 0.46, cfg["ortho_mm"] / 1000 * 0.42, -1)
            p2 = Path(tmp) / f"{char}_{clip}_target_{vname}_label.png"
            C.render_to(p2)
            t = read_png(p2)
            t[..., :3] = np.where(t[..., :3] < 0.5, 0.45, t[..., :3])  # targets in grey, clips in black
            ttiles[vname].append(t)
        targets.append(dict(move=names[k], target_iou=round(sum(ious.values()) / len(ious), 3), views=ious))
    pairs = []
    for i in range(len(names)):
        for j in range(i + 1, len(names)):
            ious = {}
            for vname, _, _ in views:
                a, b = masks[vname][i], masks[vname][j]
                union = np.logical_or(a, b).sum()
                ious[vname] = round(float(np.logical_and(a, b).sum() / union) if union else 1.0, 3)
            score = round(sum(ious.values()) / len(ious), 3)
            pairs.append(dict(a=names[i], b=names[j], iou=score, views=ious, ok=score <= cfg["max_iou"]))
    path = Path(out) / f"{char}_silhouettes.png"
    if names:
        rows = tiles["side"] + tiles["front"]
        if any(t["target_iou"] is not None for t in targets):
            rows += ttiles["side"] + ttiles["front"]
        write_png(path, grid(rows, len(names)))
    tv = [t["target_iou"] for t in targets if t["target_iou"] is not None]
    worst = max(pairs, key=lambda p: p["iou"]) if pairs else None
    res = dict(char=char, views=[v[0] for v in views], camera=cfg, max_iou=cfg["max_iou"], attacks=names, pairs=pairs,
               ok=all(p["ok"] for p in pairs), sheet=str(path),
               max_pair=worst, targets=targets,
               target_iou_min=min(tv) if tv else None, target_iou_avg=round(sum(tv) / len(tv), 3) if tv else None,
               mesh=str(mesh_fbx) if mesh_fbx else "proxy capsules")
    C.write_json(Path(out) / f"{char}_silhouettes.json", res, indent=1)
    return res


def main():
    t0 = time.time()
    args = C.script_args()
    opt = {}
    for k in ("--clips", "--out", "--mesh"):
        if k in args:
            i = args.index(k)
            opt[k] = args.pop(i + 1)
            args.pop(i)
    char = args[0]
    clips_dir = Path(opt.get("--clips", C.env_out(f"clips/{char}")))
    out = Path(opt.get("--out", C.env_out(f"sheets/{char}")))
    clips = args[1:] or sorted(p.name[len(char) + 1:-len(".bake.json")] for p in clips_dir.glob(f"{char}_*.bake.json"))
    tmp = out / "_frames"
    tmp.mkdir(parents=True, exist_ok=True)
    out.mkdir(parents=True, exist_ok=True)
    mesh = opt.get("--mesh")
    sheet = contact(char, clips, clips_dir, out, mesh, tmp)
    sil = silhouettes(char, clips, clips_dir, out, mesh, tmp)
    print("BESTIA_RESULT " + json.dumps(dict(char=char, contact=str(sheet), silhouettes=sil["sheet"],
                                             max_pair=sil["max_pair"], target_iou_min=sil["target_iou_min"],
                                             target_iou_avg=sil["target_iou_avg"], silhouettes_ok=sil["ok"], seconds=round(time.time() - t0, 1),
                                             peak_rss_mb=C.peak_rss_mb(), blender=C.blender_version())))


main()
