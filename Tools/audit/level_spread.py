"""The bank's levels as played (Phase 7.4, docs/PLAN_SOUND.md 5.4): presets drawn with a fixed seed from the whole
bank, each with its own gain and the ceiling on, its loudest three seconds after the measure's warm-up -- the spread
round the target make_presets.py levelled to.

    python Tools/audit/level_spread.py work/audit/p74_levels [--count 64] [--seed 74] [--target -16.8] [--tolerance 1.5]

Each preset renders as `zodi_render --measure-bank` measured it (20 s warm-up, then 45 s), but as played: its Master
as the bank sets it and the limiter on -- the Master is not a bare gain after the chain (the floor's ceiling reads it).
One render at a time (renders in processes of their own take the card by turns), below-normal priority, the card held
through G:/Tools/Games/gpu_card.py; G:/Tools/Games/GPU_PAUSE.txt stops it between presets, a rerun resumes (levels.json
beside the renders keeps what is done). Exit 0 when every preset lies within the tolerance, 1 otherwise.
"""
import argparse
import json
import os
import random
import re
import subprocess
import sys

sys.path.insert(0, "G:/Tools/Games")
import gpu_card  # noqa: E402
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "family"))
from family_constants import PLAYED_LUFS  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
EXE = os.path.join(REPO, "bin", "msvc", "zodi_render.exe")
PRESETS = os.path.join(REPO, "Core", "src", "Presets.inc")
BELOW_NORMAL, NO_WINDOW = 0x00004000, 0x08000000


def bank():
    """The bank's names in Presets.inc's order."""
    with open(PRESETS, encoding="utf-8") as f:
        return [m.group(1) for m in (re.match(r'\s*\{ "([^"]+)", "', ln) for ln in f) if m]


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("out")
    ap.add_argument("--count", type=int, default=64)
    ap.add_argument("--seed", type=int, default=74)
    ap.add_argument("--target", type=float, default=PLAYED_LUFS)
    ap.add_argument("--tolerance", type=float, default=1.5)
    args = ap.parse_args()
    os.makedirs(args.out, exist_ok=True)
    path = os.path.join(args.out, "levels.json")
    done = json.load(open(path, encoding="utf-8")) if os.path.exists(path) else {}
    names = random.Random(args.seed).sample(bank(), args.count)
    with gpu_card.hold("Zodiacal-Sitzung: Pegel-Stichprobe, %d Presets (level_spread.py, ca. %d min)" %
                       (args.count, args.count * 20 // 60)):
        for n in names:
            if n in done:
                continue
            gpu_card.wait_while_paused()
            r = subprocess.run([EXE, "--preset", n, "--warmup", "20", "--seconds", "45", "--measure"], cwd=REPO,
                               capture_output=True, text=True, creationflags=BELOW_NORMAL | NO_WINDOW)
            m = re.search(r"loudest 3 s (-?[0-9.]+) LUFS, integrated (-?[0-9.]+) LUFS, peak (-?[0-9.]+) dBFS", r.stdout)
            if not m:
                print("%s: no measure (exit %d)" % (n, r.returncode))
                return 2
            done[n] = [float(m.group(1)), float(m.group(2)), float(m.group(3))]
            json.dump(done, open(path, "w", encoding="utf-8"), indent=1)
            print("%-32s loudest 3 s %6.1f  integrated %6.1f  peak %5.1f" % (n, *done[n]), flush=True)
    off = sorted(done[n][0] - args.target for n in names)
    bad = [(n, done[n][0]) for n in names if abs(done[n][0] - args.target) > args.tolerance]
    print("%d presets: loudest 3 s minus the target %.1f: min %+.2f  median %+.2f  max %+.2f; outside +-%.1f: %d" %
          (len(names), args.target, off[0], off[len(off) // 2], off[-1], args.tolerance, len(bad)))
    for n, v in bad:
        print("  %-32s %.1f" % (n, v))
    return 0 if not bad else 1


if __name__ == "__main__":
    sys.exit(main())
