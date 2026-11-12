"""Writes Core/src/Presets.inc: Zodiacal's factory bank.

Sixteen groups, each a corner of Noctuary's library (one or two palettes), crossed with sixteen archetypes -- the ways
a cloud of grains can behave: a slow cloud, a scan through one recording, a frozen moment, a mosaic chosen grain by
grain from the whole corpus, a swarm, the dust of thousands of tiny grains, the haze of a hundred thousand, rain,
an even pulse, bursts, glides, a choir that sings each voice's note, breathing, reverse, bright air, the deep.
Every value is drawn round the archetype's own by the preset's name, so the bank is the same on every run.

    python Tools/presets/make_presets.py [--levels work/levels.json] [--target -16.8]

With --levels (written by `zodi_render --measure-bank`), every preset's Master is set so that its loudest three
seconds, as played with the conductor, sit at the target (the family's level, Empyrean's TARGET_DB).
"""
import argparse
import hashlib
import json
import math
import os
import random

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
OUT = os.path.join(ROOT, "Core", "src", "Presets.inc")

# palettes (Catalog.cpp's order)
P = {name: i for i, name in enumerate([
    "Bowls & Bells", "Glass & Ice", "Choir & Chant", "Strings", "Organs & Horns", "Pads & Drones", "Keys & Mallets",
    "Plucked", "Breath", "Metal & Wire", "Tape & Radio", "Pure & Just", "Water", "Weather", "Night Country",
    "Industrial", "Deep Space", "Ritual", "Grain & Crackle", "Cities & Ports", "Earth", "Tonal Mix", "Field Mix",
    "Everything"])}

# group: (name, palettes, field-heavy, nouns for names)
GROUPS = [
    ("Bowls & Bells", ["Bowls & Bells"], False, ["Bowl", "Bell", "Gong", "Chime", "Tine", "Temple"]),
    ("Glass & Ice", ["Glass & Ice"], False, ["Glass", "Ice", "Frost", "Crystal", "Rime", "Shard"]),
    ("Voices", ["Choir & Chant"], False, ["Choir", "Chant", "Voice", "Hymn", "Breath", "Psalm"]),
    ("Strings", ["Strings"], False, ["Strings", "Bow", "Cello", "Viol", "Thread", "Chord"]),
    ("Organs & Horns", ["Organs & Horns"], False, ["Organ", "Horn", "Reed", "Pipe", "Chorale", "Bellows"]),
    ("Drones", ["Pads & Drones"], False, ["Drone", "Pad", "Hum", "Field", "Tide", "Floor"]),
    ("Keys & Strings Plucked", ["Keys & Mallets", "Plucked"], False, ["Keys", "Mallet", "Harp", "Zither", "Piano", "Strum"]),
    ("Breath & Metal", ["Breath", "Metal & Wire"], False, ["Flute", "Wire", "Vessel", "Tank", "Whistle", "Rod"]),
    ("Tape & Radio", ["Tape & Radio"], False, ["Tape", "Radio", "Signal", "Static", "Reel", "Carrier"]),
    ("Pure & Just", ["Pure & Just"], False, ["Ratio", "Overtone", "Fifth", "Sine", "Just", "Partial"]),
    ("Water & Weather", ["Water", "Weather"], True, ["Rain", "River", "Sea", "Wind", "Squall", "Tide"]),
    ("Night & Earth", ["Night Country", "Earth"], True, ["Night", "Cricket", "Cave", "Desert", "Ember", "Stone"]),
    ("Machines & Cities", ["Industrial", "Cities & Ports"], True, ["Engine", "Harbour", "Hall", "Tunnel", "Vent", "Hull"]),
    ("Space & Ritual", ["Deep Space", "Ritual"], False, ["Orbit", "Void", "Ritual", "Rite", "Pulsar", "Altar"]),
    ("Grain & Crackle", ["Grain & Crackle"], True, ["Crackle", "Sand", "Ash", "Leaves", "Grit", "Spark"]),
    ("Mosaics", ["Tonal Mix", "Field Mix", "Everything"], False, ["Mosaic", "Atlas", "Collage", "Archive", "Catalogue", "Prism"]),
]

# archetype: (word, values); a value is a number or (lo, hi) drawn per preset
ARCHETYPES = [
    ("Cloud", dict(density=(50, 160), length=(0.3, 0.8), coherence=(0.2, 0.45), harmony=(0.7, 0.9), chord=(0.4, 0.7),
                   swarm=(0.2, 0.4), drops=(1, 4))),
    ("Scan", dict(density=(18, 40), length=(0.4, 1.2), coherence=(0.9, 0.98), scan=(0.15, 0.9), spray=(0.02, 0.12),
                  harmony=0.6, drops=(0, 3))),
    ("Frozen", dict(density=(20, 45), length=(0.6, 1.6), coherence=1.0, scan=0.0, spray=(0.15, 0.5), flat=(0.3, 0.6),
                    drops=(0, 2))),
    ("Mosaic", dict(density=(50, 120), length=(0.1, 0.25), coherence=0.0, harmony=(0.85, 1.0), chord=(0.8, 1.0),
                    shift=(5, 9), variety=(0.5, 0.75))),
    ("Swarm", dict(density=(200, 600), length=(0.06, 0.16), swarm=(0.7, 0.95), swarm_rate=(0.2, 0.6), width=(0.8, 1.0),
                   coherence=(0.2, 0.5))),
    ("Dust", dict(density=(1500, 8000), length=(0.02, 0.06), bright=(0.6, 0.85), focus=(0.4, 0.7), width=1.0,
                  coherence=(0.0, 0.3), distance=(0.5, 0.75))),
    ("Haze", dict(density=(30000, 100000), length=(0.08, 0.25), coherence=(0.1, 0.4), variety=(0.5, 0.8),
                  width=1.0, swarm=(0.3, 0.6), distance=(0.45, 0.7))),
    ("Rain", dict(density=(6, 16), length=(0.08, 0.3), burst=(0.5, 0.75), shape=(-0.8, -0.5), drops=(8, 16),
                  coherence=(0.0, 0.2), width=1.0)),
    ("Pulse", dict(density=(5, 12), pulse=(0.85, 1.0), length=(0.15, 0.4), shape=(-0.7, -0.3), coherence=(0.5, 0.8),
                   echo=(0.2, 0.4))),
    ("Burst", dict(density=(10, 25), burst=(0.8, 0.95), length=(0.08, 0.2), shape=(-0.5, 0.0), coherence=(0.3, 0.6))),
    ("Glide", dict(density=(40, 100), length=(0.3, 0.7), swarm=(0.55, 0.8), swarm_rate=(0.03, 0.08), detune=(18, 35),
                   octaves=(0.2, 0.4))),
    ("Choir", dict(density=(40, 90), length=(0.25, 0.6), chord=(0.0, 0.1), harmony=1.0, shift=(9, 12), register=1.0,
                   coherence=(0.3, 0.6))),
    ("Breathing", dict(density=(30, 80), length=(0.4, 0.9), attack=(6, 12), release=(10, 18), swarm=(0.35, 0.55),
                       swarm_rate=(0.05, 0.12))),
    ("Reverse", dict(density=(20, 50), length=(0.5, 1.2), reverse=(0.5, 0.8), shape=(0.3, 0.7), coherence=(0.4, 0.7))),
    ("Air", dict(density=(80, 250), length=(0.12, 0.35), bright=(0.75, 0.95), octaves=(0.4, 0.6), auto_low=55,
                 auto_high=84)),
    ("Deep", dict(density=(25, 60), length=(0.5, 1.2), bright=(0.1, 0.25), auto_low=31, auto_high=62,
                  hall_decay=(10, 18))),
]

SCALES = [0, 1, 2, 3, 5, 6]


def rng_for(name):
    return random.Random(int(hashlib.sha1(name.encode("utf-8")).hexdigest()[:12], 16))


def draw(r, v):
    if isinstance(v, tuple):
        lo, hi = v
        if lo > 0 and hi > 20 * lo:   # a wide range: drawn on a log axis
            return math.exp(r.uniform(math.log(lo), math.log(hi)))
        return r.uniform(lo, hi)
    return v


def preset(group, gi, arch, ai):
    gname, palettes, field, nouns = group
    word, values = arch
    name = "%s %s" % (word, nouns[ai % len(nouns)])
    r = rng_for(gname + "/" + name)
    v = dict(
        palette=P[palettes[ai % len(palettes)]],
        palette_clips=r.choice([32, 40, 48, 56, 64]),
        palette_seed=r.randrange(1000),
        density=40, length=0.3, length_jitter=r.uniform(0.15, 0.45), shape=r.uniform(-0.2, 0.2),
        flat=r.uniform(0.1, 0.35), reverse=0.0,
        coherence=0.4, scan=r.uniform(0.5, 1.0), spray=r.uniform(0.05, 0.2),
        harmony=r.uniform(0.6, 0.85), chord=r.uniform(0.3, 0.7), shift=r.choice([3, 4, 5, 7]),
        register=r.uniform(0.6, 0.95), bright=r.uniform(0.35, 0.65), noise=r.uniform(0.05, 0.3),
        focus=r.uniform(0.3, 0.55), variety=r.uniform(0.3, 0.55), detune=r.uniform(4, 14), octaves=r.uniform(0.05, 0.25),
        swarm=r.uniform(0.15, 0.4), swarm_rate=r.uniform(0.08, 0.25), width=r.uniform(0.55, 0.9),
        source_width=r.uniform(0.3, 0.8), burst=0.0, pulse=0.0,
        drops=r.uniform(1, 6), drop_length=r.uniform(0.8, 2.0), drop_level=r.uniform(0.35, 0.65),
        drop_height=r.choice([7, 12, 12, 19, 24]),
        attack=r.uniform(2, 5), release=r.uniform(5, 10), velocity=0.5,
        auto=1, auto_mode=1 if r.random() < 0.75 else 0, auto_notes=r.choice([3, 3, 4, 4, 5]),
        auto_rate=r.uniform(12, 32), auto_low=r.choice([36, 38, 40, 43]), auto_high=r.choice([72, 74, 76, 79]),
        consonance=r.uniform(0.6, 0.85), wander=r.uniform(0.2, 0.45),
        scale=r.choice(SCALES), root=r.randrange(12),
        distance=r.uniform(0.3, 0.55), hall_size=r.uniform(1.2, 2.2), hall_decay=r.uniform(5, 12),
        hall_damp=r.uniform(0.3, 0.6), hall_send=r.uniform(0.1, 0.3), echo=r.uniform(0.0, 0.25),
        echo_time=r.uniform(0.3, 0.9), echo_feedback=r.uniform(0.35, 0.6), master=0.0)
    if field:   # recordings: little transposition, the noise they are
        v.update(harmony=r.uniform(0.25, 0.5), shift=r.choice([0, 1, 2, 3]), register=0.0,
                 noise=r.uniform(0.4, 0.75), octaves=0.0, detune=r.uniform(0, 5))
    for k, x in values.items():
        v[k] = draw(r, x)
    if field and word in ("Choir", "Mosaic"):
        v["shift"] = min(v["shift"], 4)
    return name, gname, v


def fmt(v):
    parts = []
    for k, x in v.items():
        if isinstance(x, float):
            parts.append("%s=%s" % (k, ("%.4f" % x).rstrip("0").rstrip(".")))
        else:
            parts.append("%s=%d" % (k, x))
    return ";".join(parts)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--levels", help="JSON of name -> loudest 3 s LUFS (zodi_render --measure-bank)")
    ap.add_argument("--target", type=float, default=-16.8)
    args = ap.parse_args()
    levels = {}
    if args.levels:
        with open(args.levels, encoding="utf-8") as f:
            levels = json.load(f)
    rows, names = [], set()
    for gi, g in enumerate(GROUPS):
        for ai, a in enumerate(ARCHETYPES):
            name, gname, v = preset(g, gi, a, ai)
            assert name not in names, name
            names.add(name)
            if name in levels and levels[name] is not None and levels[name] > -80:
                v["master"] = max(-24.0, min(12.0, args.target - levels[name]))
            rows.append('    { "%s", "%s", "%s" },' % (name, gname, fmt(v)))
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write("// Zodiacal's factory bank: written by Tools/presets/make_presets.py -- do not edit.\n\n")
        f.write("/** @brief The factory presets: name, group, values as text. */\n")
        f.write("constexpr FactoryPreset FactoryPresets[] = {\n" + "\n".join(rows) + "\n};\n")
        f.write("constexpr int NumFactoryPresets = %d;   ///< entries of FactoryPresets\n" % len(rows))
    print("%d presets -> %s (%d levelled)" % (len(rows), OUT, sum(1 for n in names if n in levels)))


if __name__ == "__main__":
    main()
