"""Reference armature + capsule proxy mesh from Data/skeleton/<char>.json, exported as FBX.

  blender -b --factory-startup -P Tools/pipeline/build_rig.py -- <char> [out_dir]

Output: <out_dir>/<char>_ref.fbx (default run/assets/rig/<char>/) and <char>_ref.json (bone axes in world space,
weights summary). The FBX is the stand-in until real meshes exist and the reference for whoever makes them.
"""
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bp_common as C  # noqa: E402


def main():
    t0 = time.time()
    args = C.script_args()
    char = args[0]
    out = Path(args[1]) if len(args) > 1 else C.env_out(f"rig/{char}")
    sk = C.skeleton(char)
    C.reset_scene()
    arm = C.build_armature(sk)
    proxy, fixed = C.build_proxy(sk, arm)
    fbx = out / f"{char}_ref.fbx"
    C.export_fbx(fbx, anim=False)
    axes = {}
    for b in arm.data.bones:
        m = b.matrix_local.to_3x3()
        axes[b.name] = {k: [round(x, 3) for x in m.col[i]] for i, k in enumerate("xyz")}
    info = dict(char=char, bones=len(arm.data.bones), deform=sum(b.use_deform for b in arm.data.bones),
                proxy_verts=len(proxy.data.vertices), groups=len(proxy.vertex_groups), unweighted_fixed=fixed,
                height_mm=round(max((proxy.matrix_world @ v.co).z for v in proxy.data.vertices) * 1000),
                fbx=str(fbx), blender=C.blender_version())
    C.write_json(out / f"{char}_ref.json", dict(info, axes=axes), indent=1)
    print("BESTIA_RESULT " + __import__("json").dumps(dict(info, seconds=round(time.time() - t0, 1),
                                                           peak_rss_mb=C.peak_rss_mb())))


main()
