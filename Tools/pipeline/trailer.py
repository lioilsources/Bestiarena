"""Trailer (M6): cut a showcase recording (bestia ue record --showcase) into a 60-90 s trailer with music, announcer,
hit sounds and title and end cards.

  python3 -I Tools/pipeline/trailer.py --record run/record/<time> --font <Roboto-Black.ttf> [--out run/share]
        [--audio run/assets/audio] [--sfx run/assets/sfx] [--json report.json]

The cut list comes from the recording's events.jsonl (frame f = video frame at 60 fps), so a new recording gives a
new trailer without editing this file: the title screen, the versus page and fighter intros, the round call, for every
match its densest stretch of hits and its KO replay, winner pages, a film-mode match and the ladder ending.
Sound is mixed here (numpy): the title music under everything, the announcer lines and hit sounds the game itself
plays at those events (round, fight, KO, winner; hit, block, throw), so the trailer sounds like the game.
Outputs: <out>/bestiarena-trailer.mp4 (recording resolution, 60 fps) and <out>/bestiarena-trailer-540p.mp4 (< 25 MB).
Needs ffmpeg and Pillow; no drawtext filter is needed (cards are drawn with Pillow).
"""
import argparse
import json
import random
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

FPS = 60
RATE = 48000
TITLE = "BESTIARENA"
TAGLINE = "Mia vs Bestie  -  an original 3D fighting game"
END_LINES = ["Unreal Engine 5.9  -  made by agents on our own machines", "github.com/lioilsources/Bestiarena"]
CARD_S = {"title": 4.0, "end": 5.0}
LINES = {"title", "versus", "round_1", "round_2", "round_final", "fight", "ko", "perfect", "win_mia", "win_bestie"}
HIT_SFX = {"hit": ["hit_heavy_1", "punch_heavy_1", "kick_heavy_1", "hit_heavy_2", "punch_heavy_2", "kick_heavy_2"],
           "block": ["block_1"], "thrown": ["hit_heavy_2"], "wall": ["hit_heavy_1"]}


def sh(*args):
    subprocess.run([str(a) for a in args], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)


def probe(video):
    out = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries", "stream=width,height",
                          "-show_entries", "format=duration", "-of", "json", str(video)], check=True, capture_output=True)
    d = json.loads(out.stdout)
    return d["streams"][0]["width"], d["streams"][0]["height"], float(d["format"]["duration"])


def plan_cuts(events, total_frames):
    """Segments (start frame, seconds, label) in story order, from the event log."""
    by = lambda kind, **kv: [e for e in events if e["kind"] == kind and all(e.get(k) == v for k, v in kv.items())]
    cuts = [(0, 2.5, "title screen")]
    # matches: from the arena music at the fight phase to match_end
    starts = [e for e in events if e["kind"] == "music" and e.get("phase") == 2]
    ends = by("match_end")
    films = {e["f"] for e in by("film")}
    matches = []
    for s in starts:
        end = next((m for m in ends if m["f"] > s["f"]), None)
        if end:
            matches.append({"start": s["f"], "end": end["f"], "track": s["track"], "film": s["f"] in films,
                            "winner": end["winner"]})
    seen_film = False
    for i, m in enumerate(matches):
        if m["film"]:
            if seen_film:
                continue  # one film match is enough
            seen_film = True
        inside = [e for e in events if m["start"] <= e["f"] < m["end"]]
        if i == 0:
            vs = [e for e in by("screen", screen=5) if m["start"] - 600 < e["f"] <= m["start"]]
            if vs:
                cuts.append((vs[-1]["f"], 2.3, "versus"))
        intros = [e for e in inside if e["kind"] == "shot" and e["shot"] == "intro"]
        for e in intros[: 2 if i == 0 else 1]:
            cuts.append((e["f"], 1.5, "intro " + m["track"]))
        if i == 0:
            r1 = [e for e in inside if e["kind"] == "announce" and e["line"] == "round_1"]
            if r1:
                cuts.append((r1[0]["f"] - 6, 2.6, "round 1"))
        kos = [e["f"] for e in inside if e["kind"] == "ko_replay"]
        fight = []  # this match's cuts, put in time order below
        busy = list(kos) + [c[0] for c in cuts if c[2] == "round 1" and c[0] >= m["start"]]
        for _ in range(2):
            action = densest(inside, busy, 4.5)
            if action is None:
                break
            fight.append((action, 4.5, "action " + m["track"] + (" film" if m["film"] else "")))
            busy.append(action + 135)
        if kos:
            fight.append((kos[-1] if m["film"] else kos[0], 2.1, "KO replay " + m["track"]))
        cuts += sorted(fight)
        win = [e for e in by("screen", screen=6) if e["f"] >= m["end"]]
        if win:
            cuts.append((win[0]["f"] + 10, 2.3, "winner"))
    ending = by("screen", screen=8)
    if ending:
        cuts.append((ending[0]["f"] + 45, 3.2, "ending"))
    return [(f, s, label) for f, s, label in cuts if f + s * FPS <= total_frames]


def densest(inside, kos, seconds):
    """Start of the window with the most hits, big moves and throws, away from KO replays (they are cut separately)."""
    weight = {"hit": 1, "thrown": 2, "wall": 2}
    marks = [(e["f"], weight.get(e.get("ev"), 0)) for e in inside if e["kind"] == "event"]
    marks += [(e["f"], 2) for e in inside if e["kind"] == "shot" and e["shot"] in ("big", "throw")]
    marks = [(f, w) for f, w in marks if w]
    if not marks:
        return None
    span = int(seconds * FPS)
    best, best_f = -1, None
    for f0, _ in marks:
        start = f0 - 30
        if any(start - 170 < k < start + span + 140 for k in kos):  # KO replays and windows already picked
            continue
        score = sum(w for f, w in marks if start <= f < start + span)
        if score > best:
            best, best_f = score, start
    return best_f


def card(path, size, bg, lines, font_path):
    w, h = size
    img = Image.open(bg).convert("RGB").resize((w, h)).filter(ImageFilter.GaussianBlur(radius=w / 90))
    img = Image.blend(img, Image.new("RGB", (w, h), (8, 8, 14)), 0.62)
    d = ImageDraw.Draw(img)
    y = h * 0.36
    for text, rel, color in lines:
        font = ImageFont.truetype(str(font_path), int(h * rel))
        box = d.textbbox((0, 0), text, font=font)
        tw, th = box[2] - box[0], box[3] - box[1]
        d.text(((w - tw) / 2, y), text, font=font, fill=color)
        y += th + h * 0.05
    img.save(path)


def load_wav(path, cache={}):
    if path not in cache:
        raw = subprocess.run(["ffmpeg", "-v", "error", "-i", str(path), "-f", "s16le", "-ac", "2", "-ar", str(RATE), "-"],
                             check=True, capture_output=True).stdout
        cache[path] = np.frombuffer(raw, dtype=np.int16).reshape(-1, 2).astype(np.float32) / 32768.0
    return cache[path]


def place(mix, clip, at_s, gain):
    i = int(at_s * RATE)
    if i >= len(mix):
        return
    n = min(len(clip), len(mix) - i)
    mix[i:i + n] += clip[:n] * gain


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--record", required=True)
    ap.add_argument("--font", required=True)
    ap.add_argument("--out", default="run/share")
    ap.add_argument("--audio", default="run/assets/audio")
    ap.add_argument("--sfx", default="run/assets/sfx")
    ap.add_argument("--json")
    a = ap.parse_args()
    rec, out = Path(a.record), Path(a.out)
    video = next(iter(sorted(rec.glob("showcase-*.mp4"))), None) or next(iter(sorted(rec.glob("*.mp4"))), None)
    if video is None:
        sys.exit("trailer: no mp4 in " + str(rec))
    events = [json.loads(line) for line in open(rec / "events.jsonl")]
    w, h, dur = probe(video)
    cuts = plan_cuts(events, int(dur * FPS))
    out.mkdir(parents=True, exist_ok=True)
    tmp = Path(tempfile.mkdtemp(prefix="trailer-"))
    try:
        stills = sorted(rec.glob("still_*.jpg"))
        bg = stills[len(stills) // 2] if stills else None
        if bg is None:
            bg = tmp / "bg.jpg"
            sh("ffmpeg", "-y", "-v", "error", "-ss", dur / 2, "-i", video, "-frames:v", 1, bg)
        card(tmp / "title.png", (w, h), bg, [(TITLE, 0.16, (255, 214, 102)), (TAGLINE, 0.045, (235, 235, 240))], a.font)
        card(tmp / "end.png", (w, h), stills[-1] if stills else bg,
             [(TITLE, 0.13, (255, 214, 102))] + [(t, 0.038, (225, 225, 232)) for t in END_LINES], a.font)
        enc = ["-c:v", "libx264", "-preset", "medium", "-crf", "18", "-pix_fmt", "yuv420p", "-r", FPS, "-an"]
        parts = []
        for name in ("title",):
            p = tmp / f"00_{name}.mp4"
            s = CARD_S[name]
            sh("ffmpeg", "-y", "-v", "error", "-loop", 1, "-t", s, "-i", tmp / f"{name}.png", "-vf",
               f"fade=in:0:30,fade=out:st={s - 0.4}:d=0.4", *enc, p)
            parts.append(p)
        for k, (f, s, _) in enumerate(cuts):
            p = tmp / f"{k + 1:02d}_cut.mp4"
            sh("ffmpeg", "-y", "-v", "error", "-ss", f"{f / FPS:.3f}", "-i", video, "-t", f"{s:.3f}",
               "-vf", f"scale={w}:{h},fade=in:0:4", *enc, p)
            parts.append(p)
        p = tmp / "99_end.mp4"
        s = CARD_S["end"]
        sh("ffmpeg", "-y", "-v", "error", "-loop", 1, "-t", s, "-i", tmp / "end.png", "-vf",
           f"fade=in:0:20,fade=out:st={s - 1.0}:d=1.0", *enc, p)
        parts.append(p)
        (tmp / "list.txt").write_text("".join(f"file '{q}'\n" for q in parts))
        silent = tmp / "video.mp4"
        sh("ffmpeg", "-y", "-v", "error", "-f", "concat", "-safe", 0, "-i", tmp / "list.txt", "-c", "copy", silent)
        total = CARD_S["title"] + sum(s for _, s, _ in cuts) + CARD_S["end"]

        # sound: music bed, then the game's own lines and hits at their trailer times
        audio, sfx = Path(a.audio), Path(a.sfx)
        mix = np.zeros((int(total * RATE) + RATE, 2), dtype=np.float32)
        music = load_wav(audio / "music" / "title.wav")
        reps = int(np.ceil(len(mix) / len(music)))
        bed = np.tile(music, (reps, 1))[: len(mix)] * 0.55
        ramp_in, ramp_out = int(0.6 * RATE), int(2.5 * RATE)
        end_i = int(total * RATE)
        bed[:ramp_in] *= np.linspace(0, 1, ramp_in)[:, None]
        bed[end_i - ramp_out:end_i] *= np.linspace(1, 0, ramp_out)[:, None]
        bed[end_i:] = 0
        mix += bed
        place(mix, load_wav(audio / "announcer" / "title.wav"), 0.5, 0.9)
        rng = random.Random(7)
        t0, placed = CARD_S["title"], {"lines": 0, "hits": 0}
        for f, s, _ in cuts:
            for e in events:
                if not (f <= e["f"] < f + s * FPS):
                    continue
                at = t0 + (e["f"] - f) / FPS
                if e["kind"] == "announce" and e["line"] in LINES:
                    wav = audio / "announcer" / f"{e['line']}.wav"
                    if wav.exists():
                        place(mix, load_wav(wav), at, 0.95)
                        placed["lines"] += 1
                elif e["kind"] == "event" and e.get("ev") in HIT_SFX:
                    wav = sfx / f"{rng.choice(HIT_SFX[e['ev']])}.wav"
                    if wav.exists():
                        place(mix, load_wav(wav), at, 0.6)
                        placed["hits"] += 1
            t0 += s
        peak = float(np.max(np.abs(mix))) or 1.0
        mix *= min(1.0, 0.95 / peak)
        pcm = tmp / "mix.wav"
        raw = (np.clip(mix[: int(total * RATE)], -1, 1) * 32767).astype(np.int16)
        subprocess.run(["ffmpeg", "-y", "-v", "error", "-f", "s16le", "-ar", str(RATE), "-ac", "2", "-i", "-", str(pcm)],
                       input=raw.tobytes(), check=True)

        full, small = out / "bestiarena-trailer.mp4", out / "bestiarena-trailer-540p.mp4"
        sh("ffmpeg", "-y", "-v", "error", "-i", silent, "-i", pcm, "-map", "0:v", "-map", "1:a", "-c:v", "copy",
           "-c:a", "aac", "-b:a", "192k", "-shortest", "-movflags", "+faststart", full)
        sh("ffmpeg", "-y", "-v", "error", "-i", full, "-vf", "scale=-2:540", "-c:v", "libx264", "-preset", "slow",
           "-b:v", "1800k", "-maxrate", "2200k", "-bufsize", "4400k", "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "128k",
           "-movflags", "+faststart", small)
        report = {"source": video.name, "seconds": round(total, 2), "cuts": [
            {"from_s": round(f / FPS, 2), "len_s": s, "what": label} for f, s, label in cuts],
            "announcer_lines": placed["lines"], "hit_sounds": placed["hits"],
            "full_mb": round(full.stat().st_size / 1e6, 1), "small_mb": round(small.stat().st_size / 1e6, 1),
            "resolution": f"{w}x{h}"}
        print(json.dumps(report, indent=1))
        if a.json:
            Path(a.json).write_text(json.dumps(report, indent=1) + "\n")
        if report["small_mb"] >= 25:
            sys.exit("trailer: the 540p copy is not under 25 MB")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    main()
