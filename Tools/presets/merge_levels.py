"""Joins the level files of parallel `zodi_render --measure-bank` runs into one (for make_presets.py --levels).

    python Tools/presets/merge_levels.py work/levels/levels0.json work/levels/levels1.json ... --out work/levels/levels.json
"""
import argparse
import json


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("files", nargs="+")
    ap.add_argument("--out", required=True)
    args = ap.parse_args()
    levels = {}
    for f in args.files:
        with open(f, encoding="utf-8") as fh:
            levels.update(json.load(fh))
    with open(args.out, "w", encoding="utf-8") as fh:
        json.dump(levels, fh, indent=1, sort_keys=True)
    vals = sorted(levels.values())
    print("%d presets, loudest 3 s from %.1f to %.1f LUFS (median %.1f) -> %s" % (
        len(vals), vals[0], vals[-1], vals[len(vals) // 2], args.out))


if __name__ == "__main__":
    main()
