#!/usr/bin/env python3
"""Hit sounds, whooshes, steps and voices (plan ch. 1.3 Zvuk, M4) from the SPARK audio service (AiStack ai-audio).

Run inside a sparkctl job of project bestiarena with the audio-sfx add-on:

  sparkctl exec bestiarena audio-sfx 30 20 "Bestiarena SFX" -- \
      env AUDIO=http://<spark>:8093 SPARK_SSH=<spark> python3 -I Tools/pipeline/gen_sfx.py --out run/assets/sfx

No host names here: AUDIO (and SPARK_SSH for the VRAM reading) come from the env. Model MOSS-SoundEffect v2
(Apache-2.0). Every sound: two variations (the second with a slightly changed prompt, one request each), WAV mono;
the raw files stay in <out>/raw/, the cleaned ones
(<name>_1.wav, <name>_2.wav: leading silence cut, 15 ms fade-out, peak -1 dBFS, 48 kHz 16 bit) go to <out>/.
The names of the move events (Data/moves "events".sfx) are kept, so the engine maps them one to one.
Idempotent: finished sounds are skipped. <out>/sfx.json lists prompt, seed, seconds and files.
"""
import argparse
import json
import os
import subprocess
import sys
import time
import urllib.request
from pathlib import Path

AUDIO = os.environ.get("AUDIO", "").rstrip("/")
SPARK_SSH = os.environ.get("SPARK_SSH", "")
MODEL = "moss-soundeffect-v2"
SEED = 26120
VARIANT2 = [", another take, slightly different timbre and pitch", ", alternate recording, a bit longer and louder"]
SUFFIX = ", single sound effect, close mic, dry, no music, no speech"

# name: (prompt, seconds). Event names first (Data/moves events.sfx), then the shared set.
SOUNDS = {
    "punch_light": ("quick light punch impact on a body, short snappy thud with cloth slap", 1.0),
    "punch_heavy": ("heavy punch impact on a body, deep meaty thump with a crack", 1.2),
    "kick_light": ("fast light kick hitting a body, sharp slap and thud", 1.0),
    "kick_heavy": ("powerful kick hitting a body, heavy deep impact with a whip crack", 1.3),
    "claw_light": ("bony claw slash hitting flesh, quick scratching swipe impact", 1.0),
    "claw_heavy": ("huge bony claw strike hitting a body, heavy tearing impact", 1.3),
    "tail_whip": ("heavy armored tail whip cracking against a body, whoosh then hard crack", 1.4),
    "tail_sweep": ("heavy armored tail sweeping low and hitting legs, swoosh and thump", 1.4),
    "bite": ("monster jaws snapping shut on a body, wet crunching bite", 1.2),
    "headbutt": ("horned monster head ramming a body, hard bony thud", 1.2),
    "pounce": ("large beast pouncing and landing claws first on a body, heavy impact", 1.4),
    "maul": ("beast grabbing and shaking a body in its jaws, growl and crunching thrashing", 2.0),
    "throw": ("martial artist throwing a body to the floor, grab rustle then heavy body slam", 1.6),
    "hit_light": ("light body hit impact for a fighting game, short punchy smack", 0.8),
    "hit_heavy": ("heavy body hit impact for a fighting game, deep bass punch with crunch", 1.2),
    "block": ("attack blocked by forearms, dull muffled guard impact with a short knock", 0.8),
    "whoosh_light": ("fast fist swinging through the air, short whoosh", 0.7),
    "whoosh_heavy": ("heavy limb swinging through the air, long deep whoosh", 1.0),
    "ko": ("knockout, body collapsing heavily onto a hard arena floor, deep thud with low boom", 2.5),
    "footstep_mia": ("single light footstep of a barefoot fighter on a hard arena floor", 0.6),
    "footstep_bestie": ("single heavy clawed footstep of a large beast on a hard arena floor", 0.8),
    "mia_grunt_attack": ("young woman martial artist short sharp kiai shout while striking, effort grunt", 0.8),
    "mia_grunt_effort": ("young woman exhaling hard with effort, short breathy grunt", 0.7),
    "mia_hurt": ("young woman short pained grunt after being hit", 0.8),
    "bestie_roar": ("huge alien beast roaring, deep guttural monstrous roar", 2.5),
    "bestie_snarl": ("alien beast short aggressive snarl while attacking", 1.0),
    "bestie_hurt": ("alien beast pained howl after being hit, short guttural yelp", 1.0),
}


def http(method, url, body=None, timeout=60):
    data = json.dumps(body).encode() if body is not None else None
    req = urllib.request.Request(url, data=data, method=method, headers={"Content-Type": "application/json"})
    with urllib.request.urlopen(req, timeout=timeout) as r:
        return json.loads(r.read())


def heartbeat():
    job = os.environ.get("SPARK_JOB_ID")
    if job:
        subprocess.run(["sparkctl", "hb", job], capture_output=True, timeout=60)


def wait_ready(timeout=900):
    t0 = time.time()
    while True:
        m = next((m for m in http("GET", f"{AUDIO}/v1/audio/models") if m["name"] == MODEL), None)
        if m and m.get("available"):
            return round(time.time() - t0, 1)
        if time.time() - t0 > timeout:
            sys.exit(f"{MODEL} not available: {m and m.get('detail')} (run it inside sparkctl exec ... audio-sfx)")
        heartbeat()
        time.sleep(10)


def vram_mb():
    """GPU memory of the processes on SPARK right now (nvidia-smi over ssh), or None."""
    if not SPARK_SSH:
        return None
    try:
        out = subprocess.run(["ssh", "-o", "BatchMode=yes", "-o", "ConnectTimeout=8", SPARK_SSH,
                              "nvidia-smi --query-compute-apps=used_memory --format=csv,noheader,nounits"],
                             capture_output=True, text=True, timeout=30).stdout
        vals = [int(x) for x in out.split() if x.strip().isdigit()]
        return sum(vals) if vals else None
    except (OSError, subprocess.TimeoutExpired):
        return None


def clean(src, dest):
    """Cut leading silence, short fade-out, peak normalise to -1 dBFS, 48 kHz mono 16 bit."""
    peak = subprocess.run(["ffmpeg", "-v", "info", "-i", str(src), "-af", "volumedetect", "-f", "null", "-"],
                          capture_output=True, text=True).stderr
    mx = 0.0
    for line in peak.splitlines():
        if "max_volume:" in line:
            mx = float(line.split("max_volume:")[1].split()[0])
    dur = float(subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of",
                                "default=nw=1:nk=1", str(src)], capture_output=True, text=True).stdout.strip())
    af = (f"silenceremove=start_periods=1:start_threshold=-50dB,volume={-1.0 - mx:.2f}dB,"
          f"afade=t=out:st={max(0.0, dur - 0.015):.3f}:d=0.015")
    subprocess.run(["ffmpeg", "-y", "-v", "error", "-i", str(src), "-af", af, "-ac", "1", "-ar", "48000",
                    "-c:a", "pcm_s16le", str(dest)], check=True)


def audible(path):
    out = subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "default=nw=1:nk=1",
                          str(path)], capture_output=True, text=True).stdout.strip()
    try:
        return float(out) >= 0.03
    except ValueError:
        return False


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("--only", nargs="*")
    a = ap.parse_args()
    if not AUDIO:
        sys.exit("AUDIO is not set (http://<spark>:8093)")
    out = Path(a.out)
    (out / "raw").mkdir(parents=True, exist_ok=True)
    meta_path = out / "sfx.json"
    meta = json.loads(meta_path.read_text()) if meta_path.exists() else {"model": MODEL, "sounds": {}}
    load_s = wait_ready()
    peak = vram_mb()
    t_all = time.time()
    for k, (name, (prompt, dur)) in enumerate(SOUNDS.items()):
        if a.only and name not in a.only:
            continue
        m = meta["sounds"].setdefault(name, {"prompt": prompt + SUFFIX, "duration_s": dur, "seconds": 0.0})
        m.setdefault("seeds", {"1": SEED + k} if "seed" in m else {})  # a first run kept only variant 1 valid
        for v, seed, extras in (("1", SEED + k, [""]), ("2", SEED + 500 + k, VARIANT2)):
            dest = out / f"{name}_{v}.wav"
            if dest.exists() and v in m["seeds"]:
                continue
            heartbeat()
            t = time.time()
            # The service returned identical files for "variations": 2 and for another seed (26. 12.): the second
            # variation gets a slightly different prompt instead; when its post-processing returns nothing (it
            # happened for short voices), the next wording is tried.
            for extra in extras:
                body = {"prompt": prompt + extra + SUFFIX, "duration_s": dur, "seed": seed, "variations": 1,
                        "mono": True, "format": "wav", "model": MODEL}
                job = http("POST", f"{AUDIO}/v1/audio/sfx", body)
                while job.get("status") not in ("done", "error"):
                    time.sleep(3)
                    job = http("GET", f"{AUDIO}/v1/audio/jobs/{job['job_id']}")
                if job["status"] != "error" and job.get("outputs"):
                    break
                print(f"{name}_{v}: FAIL {job.get('error')}", flush=True)
            if job["status"] == "error" or not job.get("outputs"):
                continue
            o = job["outputs"][0]
            raw = out / "raw" / f"{name}_{v}.wav"
            url = o["url"] if o["url"].startswith("http") else AUDIO + o["url"]
            raw.write_bytes(urllib.request.urlopen(url, timeout=180).read())
            clean(raw, dest)
            if not audible(dest):  # the model can return near silence; the cut leaves nothing
                dest.unlink()
                print(f"{name}_{v}: FAIL silent output", flush=True)
                continue
            m["seeds"][v] = seed
            if extra:
                m["prompt_2"] = body["prompt"]
            m["seconds"] = round(m.get("seconds", 0.0) + time.time() - t, 1)
            m["files"] = sorted(f"{name}_{x}.wav" for x in m["seeds"])
            m.pop("seed", None)
            m.pop("variations", None)
            v_mb = vram_mb()
            peak = max(x for x in (peak, v_mb) if x is not None) if (peak or v_mb) else None
            meta_path.write_text(json.dumps(meta, indent=1) + "\n")
            print(f"{name}_{v}: ok, {time.time() - t:.1f} s", flush=True)
    meta.update(model_load_s=load_s, total_s=round(time.time() - t_all, 1), peak_vram_mb=peak)
    meta_path.write_text(json.dumps(meta, indent=1) + "\n")
    done = sum(1 for n in SOUNDS if len(meta["sounds"].get(n, {}).get("seeds", {})) == 2)
    print("BESTIA_RESULT " + json.dumps(dict(sounds=done, total=len(SOUNDS), seconds=meta["total_s"],
                                             model_load_s=load_s, peak_vram_mb=peak)), flush=True)
    sys.exit(0 if done == len(SOUNDS) else 1)


if __name__ == "__main__":
    main()
