"""Generator of mia's pose files (Tools/pipeline/poses/mia), path C of the clip pipeline.

  python3 -I Tools/pipeline/gen_poses_mia.py [--out DIR]

Passes, in order (a later pass may overwrite or edit a file of an earlier one):
  1. mia_gen_moves  move clips (three passes)
  2. mia_gen_kicks  the five standing / chain / sidestep kicks (judge round 1 rework)
  3. mia_gen_edits  punches, wakeups, sweeps, throw: edits on top of generated or hand-made files
  4. mia_gen_round2 judge round 2: jumping attacks rewritten and the distinctness pass
  5. mia_gen_rest   the 40 non-move clips (reads the move clips for whiffs and the throw pair)
Hand-made inputs it reads and never writes: _lib.json, block*.json, the M4a clips (idle, walk, hits, getup, ...).
The output is deterministic: running it twice gives byte-identical files.
--out DIR writes into a copy: DIR must already hold the pose files (copy poses/mia there first).
"""
import os
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent


def main():
    args = sys.argv[1:]
    if "--out" in args:
        os.environ["MIA_GEN_OUT"] = str(Path(args[args.index("--out") + 1]).resolve())
    sys.path.insert(0, str(HERE))  # -I drops the script directory from sys.path
    import mia_gen_moves
    import mia_gen_kicks
    import mia_gen_edits
    import mia_gen_round2
    import mia_gen_rest
    mia_gen_moves.run_a()
    mia_gen_moves.run_b()
    mia_gen_moves.run_c()
    mia_gen_kicks.run()
    mia_gen_edits.run()
    mia_gen_round2.run()
    mia_gen_rest.run()
    import mia_gen_common
    print(f"gen_poses_mia: wrote {mia_gen_common.OUT}")


if __name__ == "__main__":
    main()
