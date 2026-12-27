#!/usr/bin/env python3
"""Arena art (plan ch. 1.1 and 3.1, M5): backdrops, floors and wall panels for every arena, in all three looks
(Olin 25. 12. "připravit všechny varianty": stylised anime, realistic PBR, low-poly), with Qwen-Image on SPARK ComfyUI.

Run inside a sparkctl lease of project bestiarena (comfyui), one ComfyUI job at a time:

  sparkctl exec bestiarena comfyui 90 20 "Bestiarena arenas" -- \
      env COMFY=http://<spark>:8188 SPARK_SSH=<spark> python3 -I Tools/pipeline/gen_arena.py --out run/assets/arenas

Qwen-Image fp8, 20 steps, cfg 2.5, as the concepts. Original designs only: no names, places or motifs of any existing
game. Idempotent: finished files are skipped. Output: <out>/<arena>/<style>/{backdrop,floor,wall}.png with a .json
(prompt, seed, model, seconds) next to each and one line per image in <out>/runs.jsonl. `bestia ue assets` imports
them as textures /Game/Arenas/<arena>/T_<arena>_<style>_<part>.
"""
import argparse
import json
import os
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))  # -I drops the script dir from the path
import spark_actor as sa  # noqa: E402  (ComfyUI calls, VRAM monitor, heartbeat, item bookkeeping)

STYLES = {
    "anime": "stylised anime background art, cel shading, clean line art, painterly gradients, vivid saturated colours",
    "pbr": "photorealistic, physically based materials, cinematic lighting, high detail, 35mm photograph",
    "lowpoly": "low-poly 3D render, flat shaded facets, simple geometric shapes, soft ambient occlusion, minimal palette",
}

# Original arenas. Prompts describe places, never a franchise; every part has its own seed.
ARENAS = {
    "dome": dict(
        seed=52000,
        backdrop="interior of a vast circular quarantine hall seen from its floor, curved walls of grey metal panels "
                 "with cyan light strips, a ribbed glass dome high above letting in cold daylight, empty observation "
                 "galleries, haze, no people",
        floor="top-down view of a flat arena floor, dark brushed steel plates with fine seams and a faint hexagonal "
              "pattern, scuffs and worn edges, evenly lit, seamless texture",
        wall="front view of a single sci-fi wall panel, grey painted metal with bolts, vents and a thin cyan light "
             "strip, evenly lit, seamless texture"),
    "roof": dict(
        seed=53000,
        backdrop="panorama from a skyscraper rooftop landing pad at dusk in light rain, an invented futuristic city "
                 "skyline with glowing windows and distant towers, orange and violet sky, wet reflective surfaces, "
                 "no signs, no text, no people",
        floor="top-down view of a wet concrete rooftop landing pad, painted yellow and white safety markings without "
              "letters, puddles reflecting light, evenly lit, seamless texture",
        wall="front view of a rooftop glass safety railing panel with a steel frame and small warning lights, wet "
             "with raindrops, evenly lit, seamless texture"),
    "grove": dict(
        seed=54000,
        backdrop="panorama of an overgrown flooded stone courtyard of an invented ancient temple in a jungle at "
                 "night, giant roots, bioluminescent blue and green plants and mushrooms, fireflies, mist over "
                 "still water, moonlight, no statues of real deities, no people",
        floor="top-down view of mossy cracked flagstones with shallow puddles and small glowing blue moss patches, "
              "evenly lit, seamless texture",
        wall="front view of a weathered carved stone wall block covered in moss and vines with faint glowing "
             "lichen, abstract geometric carvings, evenly lit, seamless texture"),
}

PARTS = {"backdrop": (1664, 928), "floor": (1328, 1328), "wall": (1328, 1328)}
NEG = ("text, letters, words, logo, watermark, signature, people, characters, creatures, faces, blurry, lowres, "
       "frame, border, jpeg artifacts, nsfw")


def graph(prompt, seed, prefix, w, h):
    g = sa.qwen_graph(prompt, NEG, seed, prefix)
    g["l"]["inputs"].update(width=w, height=h)
    return g


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("--arenas", default=",".join(ARENAS))
    ap.add_argument("--styles", default=",".join(STYLES))
    a = ap.parse_args()
    if not sa.COMFY:
        sys.exit("COMFY is not set (http://<spark>:8188)")
    out = Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    job = os.environ.get("SPARK_JOB_ID")
    mon = sa.VramMonitor()
    ok = bad = 0
    try:
        # style by style: the first look of every arena lands early, the rest follows
        for style in a.styles.split(","):
            for arena in a.arenas.split(","):
                spec = ARENAS[arena]
                for k, (part, (w, h)) in enumerate(PARTS.items()):
                    prompt = f"{spec[part]}, {STYLES[style]}"
                    seed = spec["seed"] + 10 * k + list(STYLES).index(style)
                    dest = out / arena / style / f"{part}.png"
                    g = graph(prompt, seed, f"bestiarena/arena/{arena}_{style}_{part}", w, h)
                    good = sa.item(out, mon, job, f"arena {part}", dest, g,
                                   dict(model=sa.QWEN["name"], prompt=prompt, negative=NEG, seed=seed,
                                        steps=sa.QWEN["steps"], cfg=sa.QWEN["cfg"], resolution=f"{w}x{h}",
                                        arena=arena, style=style, part=part))
                    ok, bad = ok + good, bad + (not good)
    finally:
        mon.stop()
    print(json.dumps({"images": {"ok": ok, "failed": bad}}), flush=True)
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
