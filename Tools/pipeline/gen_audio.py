#!/usr/bin/env python3
"""Music per arena, the announcer and the chain tone (plan ch. 1.3 Zvuk, M5) from the SPARK audio service.

Run inside a sparkctl job of project bestiarena with the music, TTS and SFX services:

  sparkctl exec bestiarena tts,audio-music,audio-sfx 60 20 "Bestiarena audio" -- \
      env AUDIO=http://<spark>:8093 SPARK_SSH=<spark> python3 -I Tools/pipeline/gen_audio.py --out run/assets/audio

Music: ACE-Step 1.5 turbo (MIT), instrumental loops, one per arena plus title and ending. Announcer: Kokoro 82M
(Apache-2.0), one deep preset voice. Chain tone and UI sounds: MOSS-SoundEffect v2 (Apache-2.0). All cleaned like
gen_sfx.py (peak -1 dBFS, 48 kHz 16 bit; music stereo, the rest mono). Idempotent; <out>/audio.json lists prompt,
seed, seconds and files. `bestia ue assets` imports <out>/*/*.wav to /Game/Audio/<group>/<name>.
"""
import argparse
import json
import os
import subprocess
import sys
import time
import urllib.request
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import gen_sfx as sfx  # noqa: E402  (http, heartbeat, vram, clean)

AUDIO = os.environ.get("AUDIO", "").rstrip("/")
MUSIC_MODEL, TTS_MODEL, SFX_MODEL = "acestep-v15-turbo", "kokoro-82m", "moss-soundeffect-v2"
VOICE = "kokoro:am_onyx"
SEED = 55000

MUSIC = {
    "title": ("epic orchestral and electronic fighting game title theme, driving drums, brass stabs, dark synth "
              "bass, heroic and tense, 130 bpm", 130, 75),
    "dome": ("industrial electronic fighting music, pounding kick drum, metallic percussion, distorted synth "
             "arpeggios, cold sci-fi laboratory mood, 140 bpm", 140, 90),
    "roof": ("synthwave drum and bass fighting music, rain city night, fast breakbeats, neon pads, punchy bass, "
             "174 bpm", 174, 90),
    "grove": ("tribal percussion with ethereal choir pads and deep taiko drums, mysterious jungle night, flutes, "
              "fighting game stage music, 120 bpm", 120, 90),
    "ending": ("calm cinematic piano and strings, bittersweet victory, slow and warm, credits music, 80 bpm",
               80, 60),
}

# The announcer: short lines, said with energy. Names are our own fighters and modes.
LINES = {
    "round_1": "Round one!", "round_2": "Round two!", "round_3": "Round three!", "round_final": "Final round!",
    "fight": "Fight!", "ko": "K. O.!", "time": "Time!", "draw": "Draw!", "perfect": "Perfect!",
    "win_mia": "Mia wins!", "win_bestie": "Bestie wins!", "counter": "Counter!", "launch": "Launch!",
    "wall": "Wall hit!", "clean": "Clean hit!", "great": "Great!", "title": "Bestiarena!",
    "choose": "Choose your fighter!", "next": "Next challenger!", "final_battle": "Final battle!",
    "versus": "Versus!", "ladder_clear": "Ladder complete!", "ready": "Get ready!",
}

UI = {
    "chain_tone": ("single clean bright synth ping, short sine bell tone, game combo counter sound", 0.5),
    "ui_move": ("short soft menu cursor tick, clean interface click", 0.3),
    "ui_ok": ("short bright menu confirm chime, positive interface sound", 0.6),
    "ui_back": ("short low menu cancel blip, interface sound", 0.4),
    "slowmo": ("deep slow motion whoosh with a low reverse swell, cinematic impact build", 1.6),
    "crowd_cheer": ("small arena crowd cheering and clapping after a knockout, distant, reverberant", 3.0),
}


def wait_model(name, timeout=900):
    t0 = time.time()
    while True:
        m = next((m for m in sfx.http("GET", f"{AUDIO}/v1/audio/models") if m["name"] == name), None)
        if m and m.get("available"):
            return round(time.time() - t0, 1)
        if time.time() - t0 > timeout:
            raise RuntimeError(f"{name} not available: {m and m.get('detail')}")
        sfx.heartbeat()
        time.sleep(10)


def run_job(path, body, timeout=1200):
    job = sfx.http("POST", f"{AUDIO}{path}", body)
    t0 = time.time()
    while job.get("status") not in ("done", "error"):
        time.sleep(3)
        if time.time() - t0 > timeout:
            raise RuntimeError("timeout")
        if int(time.time() - t0) % 120 < 3:
            sfx.heartbeat()
        job = sfx.http("GET", f"{AUDIO}/v1/audio/jobs/{job['job_id']}")
    if job["status"] == "error" or not job.get("outputs"):
        raise RuntimeError(str(job.get("error")))
    o = job["outputs"][0]
    url = o["url"] if o["url"].startswith("http") else AUDIO + o["url"]
    return urllib.request.urlopen(url, timeout=300).read()


def clean(raw, dest, stereo):
    if not stereo:
        sfx.clean(raw, dest)
        return
    peak = subprocess.run(["ffmpeg", "-v", "info", "-i", str(raw), "-af", "volumedetect", "-f", "null", "-"],
                          capture_output=True, text=True).stderr
    mx = 0.0
    for line in peak.splitlines():
        if "max_volume:" in line:
            mx = float(line.split("max_volume:")[1].split()[0])
    subprocess.run(["ffmpeg", "-y", "-v", "error", "-i", str(raw), "-af", f"volume={-1.0 - mx:.2f}dB", "-ac", "2",
                    "-ar", "48000", "-c:a", "pcm_s16le", str(dest)], check=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("--only", nargs="*", help="groups: music announcer ui")
    a = ap.parse_args()
    if not AUDIO:
        sys.exit("AUDIO is not set")
    sfx.AUDIO = AUDIO
    out = Path(a.out)
    meta_path = out / "audio.json"
    meta = json.loads(meta_path.read_text()) if meta_path.exists() else {"items": {}}
    ok = bad = 0
    peak = sfx.vram_mb()
    groups = [
        ("music", MUSIC_MODEL, [(n, dict(prompt=p, duration_s=d, bpm=b, instrumental=True, loop=True, format="wav",
                                         variations=1, model=MUSIC_MODEL)) for n, (p, b, d) in MUSIC.items()],
         "/v1/audio/music", True),
        ("announcer", TTS_MODEL, [(n, dict(text=t, language="en", voice=VOICE, engine="kokoro", model=TTS_MODEL,
                                           speed=0.92, format="wav")) for n, t in LINES.items()],
         "/v1/audio/tts", False),
        ("ui", SFX_MODEL, [(n, dict(prompt=p + sfx.SUFFIX, duration_s=d, variations=1, mono=True, format="wav",
                                    model=SFX_MODEL)) for n, (p, d) in UI.items()], "/v1/audio/sfx", False),
    ]
    for gi, (group, model, items, path, stereo) in enumerate(groups):
        if a.only and group not in a.only:
            continue
        (out / group / "raw").mkdir(parents=True, exist_ok=True)
        try:
            load_s = wait_model(model)
        except RuntimeError as e:
            print(f"{group}: FAIL {e}", flush=True)
            bad += len(items)
            continue
        for k, (name, body) in enumerate(items):
            dest = out / group / f"{name}.wav"
            if dest.exists():
                continue
            seed = SEED + 100 * gi + k
            body = dict(body, seed=seed)
            sfx.heartbeat()
            t = time.time()
            try:
                data = run_job(path, body)
            except (RuntimeError, OSError) as e:
                print(f"{group}/{name}: FAIL {e}", flush=True)
                bad += 1
                continue
            raw = out / group / "raw" / f"{name}.wav"
            raw.write_bytes(data)
            clean(raw, dest, stereo)
            secs = round(time.time() - t, 1)
            v = sfx.vram_mb()
            peak = max(x for x in (peak, v) if x is not None) if (peak or v) else None
            meta["items"][f"{group}/{name}"] = dict(model=model, seed=seed, seconds=secs, load_s=load_s,
                                                    request={k2: v2 for k2, v2 in body.items() if k2 != "seed"})
            meta_path.write_text(json.dumps(meta, indent=1) + "\n")
            ok += 1
            print(f"{group}/{name}: ok, {secs} s", flush=True)
    meta["peak_vram_mb"] = peak
    meta_path.write_text(json.dumps(meta, indent=1) + "\n")
    print(json.dumps({"items": {"ok": ok, "failed": bad}}), flush=True)
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
