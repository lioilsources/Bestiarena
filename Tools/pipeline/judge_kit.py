"""Judge kits for the animation rubric (docs/rubric/animation.md): one image per attack clip.

Two rows of 4: the 8 sheet frames of the clip (render_sheets.py, run/assets/sheets/<char>_mesh/_frames), all cropped
to the same box around the fighter (union over the 8 frames, so motion and root travel stay visible) and enlarged:
a judge model downsamples a wide strip, which made small limbs unreadable. Each tile gets its label again (clip, frame/total, HIT).
Third row: the target silhouette of the hit pose from the side and the front, then the clip's own hit frame as a
silhouette from the same two cameras (render_sheets.py _sil_*), so the judge compares like with like and does not
have to map the 3/4 view onto orthographic side and front views.
Writes <out>/<char>/<move>.png and <out>/index.json (move name, level, context, input, reaction per image),
which is all a judge agent reads. Standard library + Pillow; run from the repo root:

    python3 -I Tools/pipeline/judge_kit.py run/judge/<round> [char...] [--frames DIR] [--clips st_lp,st_rp]

--frames: sheet frames of another clip set (path A: run/assets/sheets/mia_pathA_mesh/_frames); --clips: only these.
"""
import glob
import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parent))  # -I leaves the script directory out
import clip_timing as T  # noqa: E402

TILE = 480
LABEL_ROWS = 48  # render_sheets.py writes the frame label into the top rows (grey text down to ~row 40)


def fighter_mask(img):
    """Pixels of the fighter: coloured pixels, or light neutral ones (bone) that are not the white sky; the grey floor
    and its shadows are neutral and darker. Eroded by one pixel so the anti-aliased horizon line drops out."""
    a = np.asarray(img.convert("RGB")).astype(int)
    v = a.mean(axis=2)
    neutral = (a.max(axis=2) - a.min(axis=2)) < 8
    m = (~neutral & (v < 245)) | (neutral & (v > 150) & (v < 245))
    m[:LABEL_ROWS] = False
    e = m.copy()
    for dy, dx in ((-1, 0), (1, 0), (0, -1), (0, 1), (-1, -1), (1, 1), (-1, 1), (1, -1)):
        e &= np.roll(np.roll(m, dy, axis=0), dx, axis=1)
    return e


def silhouette_mask(img):
    """A target silhouette: black on white."""
    m = np.asarray(img.convert("L")) < 128
    m[:LABEL_ROWS] = False
    return m


def bbox(masks, pad=0.08, min_px=3):
    """Union box of several masks, ignoring rows/columns with fewer than min_px pixels (anti-aliased horizon)."""
    m = np.logical_or.reduce(masks)
    rows, cols = np.where(m.sum(axis=1) >= min_px)[0], np.where(m.sum(axis=0) >= min_px)[0]
    h, w = m.shape
    if not len(rows) or not len(cols):
        return 0, 0, w, h
    y0, y1, x0, x1 = rows[0], rows[-1], cols[0], cols[-1]
    side = max(y1 - y0, x1 - x0) * (1 + 2 * pad)  # square box, so tiles keep the aspect
    cy, cx = (y0 + y1) / 2, (x0 + x1) / 2
    side = min(side, w, h)
    x0 = int(min(max(cx - side / 2, 0), w - side))
    y0 = int(min(max(cy - side / 2, 0), h - side))
    return x0, y0, x0 + int(side), y0 + int(side)


def crop_tile(img, box, label=None):
    t = img.convert("RGB").crop(box).resize((TILE, TILE), Image.LANCZOS)
    if label:
        d = ImageDraw.Draw(t)
        d.rectangle((0, 0, TILE, 26), fill="white")
        d.text((6, 6), label, fill="black")
    return t


def kit(out_root, chars, frames=None, only=None):
    index = []
    for c in chars:
        frames_dir = Path(frames or f"run/assets/sheets/{c}_mesh/_frames")
        out = Path(out_root) / c
        out.mkdir(parents=True, exist_ok=True)
        for mf in sorted(glob.glob(f"Data/moves/{c}/*.json")):
            m = json.load(open(mf))
            clip = m["anim"][len(c) + 1:]
            if only and clip not in only:
                continue
            frames = sorted(frames_dir.glob(f"{c}_{clip}_[0-9][0-9][0-9].png"))
            if len(frames) != 8:
                raise SystemExit(f"{c}_{clip}: {len(frames)} sheet frames, want 8 (run bestia anim sheets {c} --mesh auto)")
            targets = [frames_dir / f"{c}_{clip}_target_{v}.png" for v in ("side", "front")]
            imgs = [Image.open(p) for p in frames]
            box = bbox([fighter_mask(i) for i in imgs])
            fr = m["frames"]
            hit, n = fr["startup"], fr["startup"] + fr["active"] - 1 + fr["recovery"]
            img = Image.new("RGB", (TILE * 4, TILE * 3), "white")
            for i, (p, im) in enumerate(zip(frames, imgs)):
                f = int(p.stem.rsplit("_", 1)[1])
                lab = f"{clip} f{f}/{n}" + ("  HIT" if f == hit else "")
                img.paste(crop_tile(im, box, lab), ((i % 4) * TILE, (i // 4) * TILE))
            sils = [frames_dir / f"{c}_{clip}_sil_{v}.png" for v in ("side", "front")]
            for i, p in enumerate(sils):
                if p.exists():
                    t = Image.open(p)
                    img.paste(crop_tile(t, bbox([silhouette_mask(t)]), f"clip {clip} f{hit} HIT {('side', 'front')[i]}"),
                              ((2 + i) * TILE, 2 * TILE))
            for i, p in enumerate(targets):
                if p.exists():
                    t = Image.open(p)
                    img.paste(crop_tile(t, bbox([silhouette_mask(t)]), f"target {clip} {('side', 'front')[i]}"),
                              (i * TILE, 2 * TILE))
            dst = out / f"{clip}.png"
            img.save(dst)
            index.append(dict(fighter=c, clip=m["anim"], image=str(dst), level=m["level"],
                              context=m["context"], input=m["input"], reaction=m["reaction"]))
    with open(Path(out_root) / "index.json", "w") as f:
        json.dump(index, f, indent=1)
    print(f"judge kit: {len(index)} clips -> {out_root}")


if __name__ == "__main__":
    argv = sys.argv[1:]
    opt = {}
    for k in ("--frames", "--clips"):
        if k in argv:
            i = argv.index(k)
            opt[k] = argv.pop(i + 1)
            argv.pop(i)
    if not argv:
        raise SystemExit(__doc__)
    kit(argv[0], argv[1:] or T.animated(), opt.get("--frames"),
        set(opt["--clips"].split(",")) if "--clips" in opt else None)
