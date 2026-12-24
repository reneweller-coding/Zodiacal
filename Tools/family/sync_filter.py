#!/usr/bin/env python3
"""Noctuary's voice filter in Zodiacal: write or check the mirror under Core/filter (04.12.2026, plan I phase 2).

Zodiacal's filter is Noctuary's VoiceFilter -- fifteen models behind Cutoff, Resonance, Drive and Morph, the five
circuit models among them -- not a rewrite (Rene, 04.12.2026: the three synths alike). Its files are copied byte for
byte from Noctuary's repository into Core/filter (headers under Core/filter/ambient, Filter.cpp under Core/filter/src),
namespace ambient, and built into GranularCore.

Home of record: Noctuary's repository (G:/Tools/VRAudio/AmbientSynth). Change a file there, then run this script
here; never edit the mirror. Zodiacal builds alone, so the copies are checked in.

Usage:
  sync_filter.py                 copy every file from Noctuary (needs the family folder beside this repository)
  sync_filter.py --check         exit 1 and name the files that differ from Noctuary's (or are missing)
  sync_filter.py --root DIR      the family folder (default: two levels above this repository's Tools/family)

Line endings are kept as Noctuary has them (a byte copy); the check compares the text with them normalised.
Standard library only.
"""
import argparse
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
#: the headers, from Noctuary's Core/include/ambient into Core/filter/ambient
HEADERS = ("Filter.h", "CircuitFilter.h", "Oversample.h", "Dsp.h", "Constants.h", "Simd.h")
#: the source, from Noctuary's Core/src into Core/filter/src
SOURCES = ("Filter.cpp",)


def pairs(root):
    """Every (Noctuary's file, the mirror's file) pair."""
    home = os.path.join(root, "AmbientSynth", "Core")
    for name in HEADERS:
        yield os.path.join(home, "include", "ambient", name), os.path.join(REPO, "Core", "filter", "ambient", name)
    for name in SOURCES:
        yield os.path.join(home, "src", name), os.path.join(REPO, "Core", "filter", "src", name)


def text(path):
    """The file's bytes with CRLF turned into LF."""
    with open(path, "rb") as f:
        return f.read().replace(b"\r\n", b"\n")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--check", action="store_true", help="only compare, exit 1 on a difference")
    ap.add_argument("--root", default=os.path.dirname(REPO), help="the family folder (holds AmbientSynth)")
    args = ap.parse_args()
    bad = []
    for src, dst in pairs(args.root):
        if not os.path.isfile(src):
            if args.check:   # Zodiacal checked out alone: nothing to compare with
                print("sync_filter: Noctuary not found beside this repository, nothing checked")
                return 0
            raise SystemExit(f"sync_filter: {src} not found (is --root the family folder?)")
        if args.check:
            if not os.path.isfile(dst) or text(src) != text(dst):
                bad.append(os.path.relpath(dst, REPO))
            continue
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        if not os.path.isfile(dst) or text(src) != text(dst):
            shutil.copyfile(src, dst)
            print("copied", os.path.relpath(dst, REPO))
    if bad:
        print("sync_filter: differs from Noctuary's (run Tools/family/sync_filter.py):")
        for b in bad:
            print("  ", b)
        return 1
    if args.check:
        print("sync_filter: Core/filter is Noctuary's")
    return 0


if __name__ == "__main__":
    sys.exit(main())
