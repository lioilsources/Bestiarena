#!/usr/bin/env python3
"""Path A preparation (plan ch. 3.4 A): "actor" reference videos for Mia attacks on SPARK ComfyUI.

A neutral human in tight clothing, full body, fixed camera, plain background, slow exaggerated motion.
Start frame from Qwen-Image, then Wan 2.2 I2V 14B (4-step Seko LoRA) per take. Pose extraction is later (L40S).

Run inside a sparkctl lease of project bestiarena (comfyui), one ComfyUI job at a time:

  COMFY=http://<spark>:8188 SPARK_SSH=<spark> SPARK_JOB_ID=<id> \
      python3 -I Tools/pipeline/spark_actor.py --out run/assets/pathA/mia

Idempotent: finished files are skipped, so a preempted lease can simply be rerun. Every item is one line in
<out>/runs.jsonl (seconds, exec seconds, peak VRAM). Graphs reused from the concept tool (Qwen-Image stock graph,
Wan 2.2 I2V Lightning graph benchmarked on 25. 12.). No host names here: COMFY and SPARK_SSH come from the env.
"""
import argparse
import json
import os
import subprocess
import sys
import threading
import time
import urllib.parse
import urllib.request
import uuid
from datetime import datetime, timezone
from pathlib import Path

COMFY = os.environ.get("COMFY", "")
SPARK_SSH = os.environ.get("SPARK_SSH", "")

QWEN = dict(name="qwen-image fp8_e4m3fn", unet="qwen_image_fp8_e4m3fn.safetensors",
            clip="qwen_2.5_vl_7b_fp8_scaled.safetensors", vae="qwen_image_vae.safetensors",
            shift=3.1, steps=20, cfg=2.5)
WAN = dict(name="wan2.2-i2v-a14b fp8_scaled + Seko 4-step LoRA rank64", steps=4, cfg=1.0, shift=5.0,
           w=480, h=832, frames=81, fps=16)

ACTOR = ("Full body studio photo of an adult female athlete acting as a motion capture performer, wearing a tight "
         "plain medium grey long-sleeve bodysuit and tight grey leggings, barefoot, hair tied in a tight bun, no "
         "accessories, standing in a relaxed martial arts fighting stance with both fists raised in guard, left foot "
         "forward, body turned three-quarters toward the camera, whole figure visible head to toe with empty space "
         "around, centered, static camera at waist height, plain flat white seamless studio background, even soft "
         "lighting, sharp photographic detail")
ACTOR_NEG = ("text, watermark, logo, cropped, out of frame, cut off feet, multiple people, props, weapons, busy "
             "background, blurry, lowres, nsfw, revealing clothing, deformed hands, extra limbs, extra fingers")

TAIL = (" Her feet stay on the ground except where the motion lifts them. Static camera, fixed framing, the whole body "
        "stays visible head to toe, plain white background, slow and exaggerated motion like a martial arts "
        "demonstration.")
MOVES = {
    "st_lp": dict(seed=31001, prompt="The woman throws one slow, exaggerated left jab: her lead left fist extends "
                  "straight forward at head height until the left arm is fully straight, holds for a moment, then "
                  "pulls back to guard." + TAIL),
    "st_rp": dict(seed=31002, prompt="The woman throws one slow, exaggerated right straight punch: she rotates her "
                  "hips and right shoulder forward, her rear right fist drives straight forward at head height until "
                  "the arm is fully extended, her rear heel lifts, then she returns to guard." + TAIL),
    "st_rk": dict(seed=31003, prompt="The woman performs one slow, exaggerated right roundhouse kick at head height: "
                  "she pivots on her left foot, lifts her right knee, swings her right leg around in a high arc with "
                  "the shin at head height, then sets the foot back down and returns to guard." + TAIL),
}
WAN_NEG = ("camera movement, zoom, pan, cut, scene change, background change, blurry, extra limbs, deformed body, "
           "morphing, multiple people, text, watermark, fast motion, static, frozen")
TAKES = (101, 202)


def iso(t):
    return datetime.fromtimestamp(t, timezone.utc).astimezone().isoformat(timespec="seconds")


def call(path, body=None, timeout=60):
    req = urllib.request.Request(COMFY + path, data=json.dumps(body).encode() if body else None,
                                 headers={"Content-Type": "application/json"})
    with urllib.request.urlopen(req, timeout=timeout) as r:
        data = r.read()
    return json.loads(data) if data[:1] in (b"{", b"[") else data


def upload(path):
    boundary = uuid.uuid4().hex
    name = f"bestiarena_actor_{Path(path).stem}.png"
    body = (f"--{boundary}\r\nContent-Disposition: form-data; name=\"image\"; filename=\"{name}\"\r\n"
            f"Content-Type: image/png\r\n\r\n").encode() + Path(path).read_bytes() + \
        f"\r\n--{boundary}\r\nContent-Disposition: form-data; name=\"overwrite\"\r\n\r\ntrue\r\n--{boundary}--\r\n".encode()
    req = urllib.request.Request(COMFY + "/upload/image", data=body,
                                 headers={"Content-Type": f"multipart/form-data; boundary={boundary}"})
    with urllib.request.urlopen(req, timeout=60) as r:
        return json.loads(r.read())["name"]


def qwen_graph(prompt, neg, seed, prefix):
    m = QWEN
    return {
        "u": {"class_type": "UNETLoader", "inputs": {"unet_name": m["unet"], "weight_dtype": "default"}},
        "c": {"class_type": "CLIPLoader", "inputs": {"clip_name": m["clip"], "type": "qwen_image"}},
        "v": {"class_type": "VAELoader", "inputs": {"vae_name": m["vae"]}},
        "ms": {"class_type": "ModelSamplingAuraFlow", "inputs": {"model": ["u", 0], "shift": m["shift"]}},
        "p": {"class_type": "CLIPTextEncode", "inputs": {"clip": ["c", 0], "text": prompt}},
        "n": {"class_type": "CLIPTextEncode", "inputs": {"clip": ["c", 0], "text": neg}},
        "l": {"class_type": "EmptySD3LatentImage", "inputs": {"width": 928, "height": 1664, "batch_size": 1}},
        "k": {"class_type": "KSampler", "inputs": {"model": ["ms", 0], "positive": ["p", 0], "negative": ["n", 0],
                                                    "latent_image": ["l", 0], "seed": seed, "steps": m["steps"],
                                                    "cfg": m["cfg"], "sampler_name": "euler", "scheduler": "simple",
                                                    "denoise": 1.0}},
        "d": {"class_type": "VAEDecode", "inputs": {"samples": ["k", 0], "vae": ["v", 0]}},
        "s": {"class_type": "SaveImage", "inputs": {"images": ["d", 0], "filename_prefix": prefix}},
    }


def wan_graph(img, prompt, seed, prefix):
    w = WAN
    hi = "Wan2.2-I2V-A14B-4steps-lora-rank64-Seko-V1_high_noise_model.safetensors"
    lo = "Wan2.2-I2V-A14B-4steps-lora-rank64-Seko-V1_low_noise_model.safetensors"
    ks = dict(noise_seed=seed, steps=w["steps"], cfg=w["cfg"], sampler_name="euler", scheduler="simple")
    return {
        "1": {"class_type": "UNETLoader", "inputs": {"unet_name": "wan2.2_i2v_high_noise_14B_fp8_scaled.safetensors", "weight_dtype": "default"}},
        "2": {"class_type": "LoraLoaderModelOnly", "inputs": {"model": ["1", 0], "lora_name": hi, "strength_model": 1.0}},
        "3": {"class_type": "ModelSamplingSD3", "inputs": {"model": ["2", 0], "shift": w["shift"]}},
        "4": {"class_type": "UNETLoader", "inputs": {"unet_name": "wan2.2_i2v_low_noise_14B_fp8_scaled.safetensors", "weight_dtype": "default"}},
        "5": {"class_type": "LoraLoaderModelOnly", "inputs": {"model": ["4", 0], "lora_name": lo, "strength_model": 1.0}},
        "6": {"class_type": "ModelSamplingSD3", "inputs": {"model": ["5", 0], "shift": w["shift"]}},
        "7": {"class_type": "CLIPLoader", "inputs": {"clip_name": "umt5_xxl_fp8_e4m3fn_scaled.safetensors", "type": "wan", "device": "default"}},
        "8": {"class_type": "CLIPTextEncode", "inputs": {"clip": ["7", 0], "text": prompt}},
        "9": {"class_type": "CLIPTextEncode", "inputs": {"clip": ["7", 0], "text": WAN_NEG}},
        "10": {"class_type": "LoadImage", "inputs": {"image": img}},
        "11": {"class_type": "VAELoader", "inputs": {"vae_name": "wan_2.1_vae.safetensors"}},
        "12": {"class_type": "WanImageToVideo", "inputs": {"positive": ["8", 0], "negative": ["9", 0], "vae": ["11", 0],
                                                            "width": w["w"], "height": w["h"], "length": w["frames"],
                                                            "batch_size": 1, "start_image": ["10", 0]}},
        "13": {"class_type": "KSamplerAdvanced", "inputs": {**ks, "add_noise": "enable", "model": ["3", 0], "positive": ["12", 0],
                                                             "negative": ["12", 1], "latent_image": ["12", 2], "start_at_step": 0,
                                                             "end_at_step": 2, "return_with_leftover_noise": "enable"}},
        "14": {"class_type": "KSamplerAdvanced", "inputs": {**ks, "add_noise": "disable", "model": ["6", 0], "positive": ["12", 0],
                                                             "negative": ["12", 1], "latent_image": ["13", 0], "start_at_step": 2,
                                                             "end_at_step": 4, "return_with_leftover_noise": "disable"}},
        "15": {"class_type": "VAEDecode", "inputs": {"samples": ["14", 0], "vae": ["11", 0]}},
        "16": {"class_type": "CreateVideo", "inputs": {"images": ["15", 0], "fps": float(w["fps"])}},
        "17": {"class_type": "SaveVideo", "inputs": {"video": ["16", 0], "filename_prefix": prefix,
                                                      "format": "mp4", "codec": "h264"}},
    }


class VramMonitor:
    """nvidia-smi memory of the ComfyUI process, streamed over one ssh session (as in the concept tool)."""
    LOOP = ("P=$(pgrep -f '[m]ain.py --listen' | head -1); echo PID $P; "
            "while true; do echo T $(date +%s); "
            "nvidia-smi --query-compute-apps=pid,used_memory --format=csv,noheader,nounits; sleep 2; done")

    def __init__(self):
        self.samples, self.pid, self.proc = [], None, None
        if not SPARK_SSH:
            return
        try:
            self.proc = subprocess.Popen(["ssh", "-o", "BatchMode=yes", "-o", "ConnectTimeout=8", SPARK_SSH, self.LOOP],
                                         stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
            threading.Thread(target=self._read, daemon=True).start()
        except OSError:
            self.proc = None

    def _read(self):
        t = None
        for line in self.proc.stdout:
            p = line.strip().split()
            if not p:
                continue
            if p[0] == "PID" and len(p) > 1:
                self.pid = p[1]
            elif p[0] == "T":
                t = int(p[1])
            elif "," in line and self.pid and t:
                pid, mib = [x.strip() for x in line.split(",")]
                if pid == self.pid and mib.isdigit():
                    self.samples.append((t, int(mib)))

    def peak_mb(self, t0, t1):
        v = [m for t, m in self.samples if t0 - 1 <= t <= t1 + 1]
        return max(v) if v else None

    def stop(self):
        if self.proc:
            self.proc.terminate()


def heartbeat(job):
    if job:
        subprocess.run(["sparkctl", "hb", job], capture_output=True, timeout=60)


def lease_running(job):
    if not job:
        return True
    try:
        out = subprocess.run(["sparkctl", "get", job], capture_output=True, text=True, timeout=30).stdout
        return json.loads(out)["state"] == "running"
    except Exception:
        return True


def wait_exclusive():
    while True:
        q = call("/queue")
        if not q.get("queue_running") and not q.get("queue_pending"):
            return
        time.sleep(10)


def run_graph(g, limit=1800):
    r = call("/prompt", {"prompt": g, "client_id": "bestiarena-actor"})
    if r.get("node_errors"):
        raise RuntimeError(f"node_errors: {r['node_errors']}")
    pid, t0 = r["prompt_id"], time.time()
    while True:
        time.sleep(3)
        h = call(f"/history/{pid}").get(pid)
        if h and h.get("status", {}).get("completed") is not None:
            return pid, h
        if time.time() - t0 > limit:
            raise RuntimeError("timeout")


def first_file(h):
    for o in h.get("outputs", {}).values():
        for key in ("images", "videos", "gifs", "animated"):
            for i in o.get(key, []) or []:
                if isinstance(i, dict) and i.get("filename"):
                    return i
    return None


def exec_seconds(h):
    msgs = {m[0]: m[1] for m in h["status"].get("messages", [])}
    if "execution_start" in msgs and "execution_success" in msgs:
        return round((msgs["execution_success"]["timestamp"] - msgs["execution_start"]["timestamp"]) / 1000, 1)
    return None


def item(out, mon, job, kind, dest, graph, meta):
    if dest.exists():
        print(f"skip {dest.name} (exists)", flush=True)
        return True
    if not lease_running(job):
        print(f"lease {job} not running, stopping before {dest.name}", flush=True)
        sys.exit(3)
    heartbeat(job)
    wait_exclusive()
    t0 = time.time()
    pid, h = run_graph(graph)
    t1 = time.time()
    f = first_file(h)
    ok = bool(f) and h["status"].get("status_str") == "success"
    if ok:
        q = urllib.parse.urlencode({"filename": f["filename"], "subfolder": f["subfolder"], "type": f["type"]})
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(call(f"/view?{q}", timeout=300))
        dest.with_suffix(".json").write_text(json.dumps(dict(meta, comfy_prompt_id=pid, created=iso(t1),
                                                             sparkctl_job_id=job), indent=2) + "\n")
    rec = dict(kind=kind, file=str(dest), at=iso(t0), seconds=round(t1 - t0, 1), exec_seconds=exec_seconds(h),
               vram_mb=mon.peak_mb(t0, t1), ok=ok, model=meta["model"], seed=meta["seed"], job=job)
    with (out / "runs.jsonl").open("a") as fh:
        fh.write(json.dumps(rec) + "\n")
    print(json.dumps(rec), flush=True)
    heartbeat(job)
    return ok


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("--moves", default=",".join(MOVES))
    a = ap.parse_args()
    if not COMFY:
        sys.exit("COMFY is not set (http://<spark>:8188)")
    out = Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    job = os.environ.get("SPARK_JOB_ID")
    mon = VramMonitor()
    time.sleep(3)
    ok = bad = 0
    try:
        moves = a.moves.split(",")
        for mv in moves:  # all start frames first: one model resident at a time
            spec = MOVES[mv]
            png = out / mv / f"mia_{mv}_start.png"
            g = qwen_graph(ACTOR, ACTOR_NEG, spec["seed"], f"bestiarena/actor/mia_{mv}_start")
            good = item(out, mon, job, "qwen start frame", png, g,
                        dict(model=QWEN["name"], prompt=ACTOR, negative=ACTOR_NEG, seed=spec["seed"],
                             steps=QWEN["steps"], cfg=QWEN["cfg"], resolution="928x1664", move=f"mia.{mv}"))
            ok, bad = ok + good, bad + (not good)
        for mv in moves:
            spec = MOVES[mv]
            png = out / mv / f"mia_{mv}_start.png"
            if not png.exists():
                continue
            img = upload(png)
            for take, seed in enumerate(TAKES, 1):
                mp4 = out / mv / f"mia_{mv}_take{take}.mp4"
                g = wan_graph(img, spec["prompt"], seed, f"bestiarena/actor/mia_{mv}_take{take}")
                good = item(out, mon, job, "wan i2v actor", mp4, g,
                            dict(model=WAN["name"], prompt=spec["prompt"], negative=WAN_NEG, seed=seed,
                                 start_frame=png.name, steps=WAN["steps"], cfg=WAN["cfg"],
                                 resolution=f"{WAN['w']}x{WAN['h']}", frames=WAN["frames"], fps=WAN["fps"],
                                 move=f"mia.{mv}", take=take))
                ok, bad = ok + good, bad + (not good)
    finally:
        mon.stop()
    print(json.dumps({"items": {"ok": ok, "failed": bad}}), flush=True)
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
