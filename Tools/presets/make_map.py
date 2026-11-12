"""make_map.py: the preset map and the routes over it -- into Core/src/PresetMap.inc and Core/src/Routes.inc.

After Empyrean's (12.11.2026). The map lays every preset of the bank on a square by what it sounds like, measured
(zodi_render --measure-bank, into work/bank10k/bank.json: every preset as played for 45 s after 20 s):

  across  dark -> bright   the spectral centroid, in octaves
  up      still -> moving  how much the spectrum changes over a quarter of a second, a second and three seconds, as a
                           share of itself (its log: the stillest presets differ by little in it, and that little is
                           heard)

Where many presets sound alike they crowd, where none sounds like that the map is empty. Each axis is half its rank
and half its value -- the value brought to the square by its 1st and 99th percentile, the tails beyond drawn in softly
(tanh) rather than piled on the edge. A light repulsion only parts points that would sit on top of each other.

Without bank.json (or with presets missing from it) the axes are guessed from the parameters, and it says so.

The routes are walks over the map (Route.h): waypoints by preset name, so they follow the presets if the map is laid
out again, each with a travel time (the glide to it), a hold time and a blend radius in the spacing of the presets
round it.

    python Tools/presets/make_map.py [--bank work/bank10k/bank.json]
"""
import argparse
import json
import math
import pathlib
import random
import sys

import numpy as np
from scipy.spatial import cKDTree

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT_MAP = ROOT / "Core" / "src" / "PresetMap.inc"
OUT_ROUTES = ROOT / "Core" / "src" / "Routes.inc"
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import make_presets  # noqa: E402


def guessed(v):
    """A preset's (bright, moving) guessed from its parameters, before ranking."""
    reg = (v.get("auto_low", 40) + v.get("auto_high", 76)) / 2.0
    bright = v.get("bright", 0.5) + 0.01 * (reg - 58) + 0.2 * v.get("octaves", 0.15) - 0.3 * v.get("hall_damp", 0.4) * v.get("distance", 0.4)
    dens = math.log10(max(v.get("density", 40), 1.0))
    moving = (0.3 * v.get("swarm", 0.3) + 0.4 * v.get("burst", 0.0) + 0.3 * v.get("pulse", 0.0) + 0.02 * v.get("drops", 4)
              + 0.2 * (1.0 - v.get("calm", 0.6)) + 0.15 * v.get("variety", 0.4) + 0.1 * (1.0 - v.get("coherence", 0.5))
              - 0.05 * dens + 0.3 / max(v.get("auto_rate", 20), 1.0) * 10 - 0.02 * v.get("attack", 3))
    return bright, moving


def to_square(values, lo_q=1.0, hi_q=99.0):
    """Values onto 0.03 .. 0.97: half their rank, half themselves by their 1st and 99th percentile."""
    v = np.array(values, dtype=np.float64)
    lo, hi = np.percentile(v, lo_q), np.percentile(v, hi_q)
    mid, half = 0.5 * (lo + hi), max(0.5 * (hi - lo), 1e-9)
    raw = 0.5 + 0.5 * np.tanh(1.47 * (v - mid) / half)
    rank = np.argsort(np.argsort(v)) / max(len(v) - 1, 1)
    return 0.03 + 0.94 * (0.5 * rank + 0.5 * raw)


def repel(p, steps=30, share=0.25):
    """Pushes points closer than a share of the mean spacing apart, a little each step (pairs from a k-d tree)."""
    n = len(p)
    d0 = share / math.sqrt(n)
    p = np.array(p, dtype=np.float64)
    for _ in range(steps):
        pairs = cKDTree(p).query_pairs(d0, output_type="ndarray")
        if len(pairs) == 0:
            break
        i, j = pairs[:, 0], pairs[:, 1]
        diff = p[i] - p[j]
        dist = np.sqrt((diff ** 2).sum(axis=1)) + 1e-9
        push = (0.25 * (d0 - dist) / dist)[:, None] * diff
        np.add.at(p, i, push)
        np.add.at(p, j, -push)
        np.clip(p, 0.02, 0.98, out=p)
    return p


def route_text(points, pool, places, rng, travel=(60, 180), hold=(30, 120), radius=(0.5, 1.5)):
    """A route through the presets of the pool nearest to the places, with times drawn from the ranges."""
    names = list(pool)
    tree = cKDTree(np.array([points[n] for n in names]))
    taken, items = set(), []
    for k, (x, y) in enumerate(places):
        _, idx = tree.query((x, y), k=min(len(names), 16))
        nme = next(names[i] for i in np.atleast_1d(idx) if names[i] not in taken)
        taken.add(nme)
        t = 20 if k == 0 else round(rng.uniform(*travel))
        items.append(f"{nme}|{t}|{round(rng.uniform(*hold))}|{rng.uniform(*radius):.3f}")
    return ";".join(items)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--bank", default=str(ROOT / "work" / "bank10k" / "bank.json"))
    args = ap.parse_args()
    bank = make_presets.build()
    names = [b[0] for b in bank]
    measured = None
    path = pathlib.Path(args.bank)
    if path.exists():
        d = json.loads(path.read_text(encoding="utf-8"))
        missing = [n for n in names if n not in d]
        if missing:
            print(f"{path} lacks {len(missing)} presets (first: {missing[0]}): the parameters' axes instead")
        else:
            measured = [(d[n][1], math.log(max(d[n][2], 1e-4))) for n in names]
    if measured is None:
        heard = [guessed(b[2]) for b in bank]
        print("the map from the parameters (guessed, not measured)")
    else:
        heard = measured
        print(f"the map from {path}")
    xs = to_square([a for a, _ in heard])
    ys = to_square([m for _, m in heard])
    xy = repel(np.stack([xs, ys], axis=1))
    lines = ["// Generated by Tools/presets/make_map.py -- do not edit; edit the script and run it again.",
             "/// Every factory preset's place on the map, in the bank's order: across dark to bright, up still to moving.",
             "const float PresetMap[][2] = {"]
    lines += [f"    {{ {x:.4f}f, {y:.4f}f }}," for x, y in xy]
    lines.append("};")
    OUT_MAP.write_bytes(("\n".join(lines) + "\n").encode("utf-8"))

    # the routes
    rng = random.Random(4096)
    points = {n: tuple(xy[i]) for i, n in enumerate(names)}
    mood_of = {b[0]: b[1].split("/")[1] for b in bank}
    by = lambda m: [n for n in names if mood_of[n] == m]   # noqa: E731
    circle = [(0.5 + 0.35 * math.cos(2 * math.pi * k / 8), 0.5 + 0.35 * math.sin(2 * math.pi * k / 8)) for k in range(8)]
    spiral = [(0.5 + (0.42 - 0.05 * k) * math.cos(1.3 * k), 0.5 + (0.42 - 0.05 * k) * math.sin(1.3 * k)) for k in range(8)]
    routes = [
        ("Dawn", names, [(0.08, 0.08), (0.3, 0.25), (0.55, 0.45), (0.75, 0.65), (0.92, 0.9)]),
        ("Dusk", names, [(0.92, 0.9), (0.7, 0.6), (0.45, 0.4), (0.25, 0.2), (0.08, 0.08)]),
        ("Round the Map", names, circle),
        ("Dark Shore", names, [(0.1, 0.1), (0.12, 0.35), (0.1, 0.6), (0.12, 0.85), (0.1, 0.5)]),
        ("Bright Shore", names, [(0.9, 0.1), (0.88, 0.35), (0.9, 0.6), (0.88, 0.85), (0.9, 0.5)]),
        ("Stillness", names, [(0.1, 0.08), (0.35, 0.1), (0.6, 0.08), (0.85, 0.1), (0.5, 0.06)]),
        ("Restless", names, [(0.1, 0.9), (0.35, 0.88), (0.6, 0.92), (0.85, 0.88), (0.5, 0.94)]),
        ("Spiral In", names, spiral),
        ("Night Walk", by("Night"), [(0.15, 0.1), (0.3, 0.2), (0.2, 0.35), (0.4, 0.15), (0.5, 0.3), (0.3, 0.05)]),
        ("Slow Tour", by("Slow"), circle[::2] + [(0.5, 0.5)]),
        ("Deep Tour", by("Deep"), [(0.1, 0.2), (0.25, 0.5), (0.15, 0.8), (0.35, 0.35), (0.2, 0.1)]),
        ("Far Tour", by("Far"), circle[1::2] + [(0.5, 0.5)]),
        ("Bright Tour", by("Bright"), [(0.6, 0.2), (0.85, 0.4), (0.75, 0.75), (0.95, 0.6), (0.7, 0.5)]),
        ("Looping Tour", by("Looping"), [(0.2, 0.2), (0.8, 0.2), (0.8, 0.8), (0.2, 0.8), (0.5, 0.5)]),
        ("Wide Tour", by("Wide"), [(0.3, 0.3), (0.5, 0.6), (0.7, 0.3), (0.7, 0.7), (0.5, 0.4), (0.3, 0.7)]),
    ]
    lines = ["// Generated by Tools/presets/make_map.py -- do not edit; edit the script and run it again.",
             "/// The routes that come with the instrument (Route.h): a name and the text form.",
             "const RoutePreset Routes[] = {"]
    for title, pool, places in routes:
        slow = title in ("Night Walk", "Stillness", "Dusk", "Slow Tour")
        text = route_text(points, pool, places, rng, travel=(120, 300) if slow else (60, 180),
                          hold=(60, 240) if slow else (30, 120))
        body = text.replace("\\", "\\\\").replace('"', '\\"')
        lines.append(f'    {{ "{title}", "{body}" }},')
    lines.append("};")
    OUT_ROUTES.write_bytes(("\n".join(lines) + "\n").encode("utf-8"))
    print(f"{len(xy)} presets on the map -> {OUT_MAP}; {len(routes)} routes -> {OUT_ROUTES}")


if __name__ == "__main__":
    main()
