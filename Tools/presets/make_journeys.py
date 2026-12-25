"""make_journeys.py: the journeys Zodiacal comes with -- into Core/src/Journeys.inc.

A journey (Core/include/granular/Journey.h) is presets in a row, each held for a while drawn from a range and glided
into the next. Each ends with its last one (25.12.2026: the sleep timer and the night's curve need a morning; the
listener can have them go round). After Empyrean's (12.11.2026): every preset a point in a space of what
is heard -- measured where work/bank10k/bank.json has it (brightness, motion, the floor's share), and from the
parameters (the grains' density and length, how they read, how calm, how noisy, how far, the hall, the resonance, the
conductor's pace), each normalised in its parameter's own domain.

For every group, two journeys of twelve:

  <Group> - Journey   twelve presets spread across the group (farthest-point sampling from its medoid, so they are its
                      different faces), ordered as a chain of nearest neighbours, so every glide is a step to something
                      close. Six to twelve minutes each, glides of one to two and a half minutes.
  <Group> - Night     the twelve stillest of its Night and Slow moods, chained the same way, ten to eighteen minutes
                      each, glides of two to four: the version for falling asleep.

And eight whole nights across groups (and three voyages through the groups of space): twenty-four presets, the stillest few of every group in a family, chained,
twelve to twenty minutes each with glides of two and a half to five -- about six and a half hours before the first
comes round again.

    python Tools/presets/make_journeys.py [--bank work/bank10k/bank.json]
"""
import argparse
import json
import math
import pathlib
import sys

import numpy as np

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = ROOT / "Core" / "src" / "Journeys.inc"
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import make_presets  # noqa: E402

# what is set, and how much each counts in the distance: (weight, low, high, log axis)
FEATURES = {
    "density": (1.0, 2.0, 100000.0, True), "length": (1.0, 0.02, 4.0, True), "coherence": (0.7, 0.0, 1.0, False),
    "calm": (0.6, 0.0, 1.0, False), "noise": (1.0, 0.0, 1.0, False), "bright": (1.0, 0.0, 1.0, False),
    "distance": (0.8, 0.0, 1.0, False), "hall_decay": (0.5, 0.5, 30.0, True), "resonance": (0.7, 0.0, 1.0, False),
    "attack": (0.6, 0.01, 20.0, True), "auto_rate": (0.5, 2.0, 120.0, True), "swarm": (0.6, 0.0, 1.0, False),
    "drops": (0.5, 0.0, 30.0, False), "loop_mix": (0.4, 0.0, 1.0, False),
}
# what is heard (bank.json): (weight, index in the row, low, high)
HEARD = {"heard_bright": (1.5, 1, 7.0, 12.0), "heard_moving": (1.5, 2, -4.0, -0.5), "heard_low": (0.7, 3, 0.0, 0.8)}
# the stillness: what moves, brightens or hurries (lower is stiller)
STILL = {"heard_moving": 1.5, "heard_bright": 1.0, "drops": 0.5, "swarm": 0.5, "calm": -1.0, "attack": -0.7,
         "auto_rate": -0.7}
WHOLE_NIGHTS = [
    ("Whole Night: Bells and Glass", ["Bowls & Bells", "Glass & Ice", "Bells & Glass", "Bells & Water", "Glass & Space"]),
    ("Whole Night: Voices", ["Voices", "Choir & Night", "Choir & Strings", "Breath & Wind", "Organs & Horns"]),
    ("Whole Night: Drones", ["Drones", "Pads & Organs", "Drones & Industry", "Organs & Space", "Pure & Just"]),
    ("Whole Night: Water and Weather", ["Water & Weather", "Weather", "Earth & Water", "Keys & Rain", "Strings & Water"]),
    ("Whole Night: Night Country", ["Night & Earth", "Night Country", "Plucked & Night", "Ritual & Earth", "Strings & Earth"]),
    ("Whole Night: Deep Space", ["Space & Ritual", "Deep Space", "Pure & Space", "Organs & Space", "Glass & Space"]),
    # 02.12.2026: the groups of space
    ("Whole Night: Far Worlds", ["Ice Moons", "Starlight", "Interstellar Plasma", "Perseus Deep", "Cosmic Dawn"]),
    ("Whole Night: Radio Sky", ["Saturn Radio", "Solar Wind", "Starships", "Interstellar Plasma", "Deep Space"]),
]
#: Voyages (02.12.2026; Rene: "mehr (Weltraum-orientierte) Journeys"): a story told by groups in their order -- two
#: presets of each, each the nearest to the one before (the first its group's medoid), timed as a journey.
VOYAGES = [
    ("Voyage: Out of the Solar System", ["Solar Wind", "Ice Moons", "Saturn Radio", "Interstellar Plasma", "Starlight",
                                         "Perseus Deep"]),
    ("Voyage: The Long Flight", ["Starships", "Solar Wind", "Saturn Radio", "Ice Moons", "Interstellar Plasma",
                                 "Starlight", "Cosmic Dawn"]),
    ("Voyage: Before the Stars", ["Perseus Deep", "Deep Space", "Cosmic Dawn", "Starlight", "Pure & Space",
                                  "Glass & Space"]),
]


def point(v, heard):
    """A preset's point: every feature normalised."""
    out = {}
    for k, (w, lo, hi, logax) in FEATURES.items():
        x = float(v.get(k, 0.0))
        if logax:
            x = (math.log(max(x, lo)) - math.log(lo)) / (math.log(hi) - math.log(lo))
        else:
            x = (x - lo) / (hi - lo)
        out[k] = min(1.0, max(0.0, x))
    for k, (w, i, lo, hi) in HEARD.items():
        if heard is None:
            out[k] = None
            continue
        x = heard[i] if k != "heard_moving" else math.log(max(heard[i], 1e-4))
        out[k] = min(1.0, max(0.0, (x - lo) / (hi - lo)))
    return out


def distance(a, b):
    s = sum(FEATURES[k][0] * (a[k] - b[k]) ** 2 for k in FEATURES)
    s += sum(HEARD[k][0] * (a[k] - b[k]) ** 2 for k in HEARD if a[k] is not None and b[k] is not None)
    return math.sqrt(s)


def stillness(f):
    s = 0.0
    for k, w in STILL.items():
        x = f[k] if f[k] is not None else 0.5
        s += w * x if w > 0 else -w * (1.0 - x)
    return s


def spread(points, names, count):
    """Farthest-point sampling from the medoid: count names, the group's different faces."""
    sample = names if len(names) <= 300 else names[::max(1, len(names) // 300)]
    medoid = min(sample, key=lambda n: sum(distance(points[n], points[m]) for m in sample))
    chosen = [medoid]
    best = {n: distance(points[n], points[medoid]) for n in names}
    while len(chosen) < min(count, len(names)):
        nxt = max((n for n in names if n not in chosen), key=lambda n: best[n])
        chosen.append(nxt)
        for n in names:
            best[n] = min(best[n], distance(points[n], points[nxt]))
    return chosen


def chain(points, names):
    """The names as a chain of nearest neighbours, from the first."""
    left = list(names[1:])
    out = [names[0]]
    while left:
        nxt = min(left, key=lambda n: distance(points[out[-1]], points[n]))
        out.append(nxt)
        left.remove(nxt)
    return out


def journey(title, names, dwell, glide):
    lines = ["# Zodiacal journey: <preset> | <dwell m:ss or a range> | <glide m:ss or a range>",
             "# Made by Tools/presets/make_journeys.py; copy it and edit it freely.",
             f"journey {title}", "cyclic off"]
    lines += [f"{n} | {dwell} | {glide}" for n in names]
    return "\n".join(lines) + "\n"


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--bank", default=str(ROOT / "work" / "bank10k" / "bank.json"))
    args = ap.parse_args()
    measured = {}
    if pathlib.Path(args.bank).exists():
        measured = json.loads(pathlib.Path(args.bank).read_text(encoding="utf-8"))
    bank = make_presets.build()
    points, groups, moods = {}, {}, {}
    for name, gname, v, _ in bank:
        group, mood = gname.split("/")
        points[name] = point(v, measured.get(name))
        groups.setdefault(group, []).append(name)
        moods[name] = mood
    print(f"{sum(1 for n in points if points[n]['heard_bright'] is not None)} of {len(points)} presets measured")
    journeys = []
    for group in [g[0] for g in make_presets.GROUPS]:
        names = groups[group]
        journeys.append((f"{group} - Journey",
                         journey(f"{group} - Journey", chain(points, spread(points, names, 12)), "6:00-12:00", "1:00-2:30")))
        calm = [n for n in names if moods[n] in ("Night", "Slow")]
        still = sorted(calm, key=lambda n: stillness(points[n]))[:12]
        journeys.append((f"{group} - Night", journey(f"{group} - Night", chain(points, still), "10:00-18:00", "2:00-4:00")))
    for title, family in WHOLE_NIGHTS:
        per = math.ceil(24 / len(family))
        still = []
        for g in family:
            calm = [n for n in groups[g] if moods[n] in ("Night", "Slow") and n not in still]
            still += sorted(calm, key=lambda n: stillness(points[n]))[:per]
        still = still[:24]
        start = min(still, key=lambda n: stillness(points[n]))
        still.remove(start)
        journeys.append((title, journey(title, chain(points, [start] + still), "12:00-20:00", "2:30-5:00")))
    for title, family in VOYAGES:
        picks = []
        for g in family:
            for _ in range(2):
                left = [n for n in groups[g] if n not in picks]
                # the nearest -- of another archetype than the step before, so the story changes its ways too
                # (without it the nearest was the same archetype in every group: Halo Ark, Halo Heliosphere, ...)
                picks.append(spread(points, left, 1)[0] if not picks else
                             min(left, key=lambda n: distance(points[picks[-1]], points[n]) +
                                 (1.0 if n.split()[-2] == picks[-1].split()[-2] else 0.0)))
        journeys.append((title, journey(title, picks, "6:00-12:00", "1:00-2:30")))
    # 04.12.2026 (Rene: "ca 128 Weltraum-Journeys pro Synth"): sixty-four themes of space, each a Journey and a Night
    # (Family/tools/space_themes.py: sixteen places, four moods), tagged "# group: Space" for the journey box.
    sys.path.insert(0, "G:/Tools/VRAudio/Family/tools")
    import space_themes as st  # noqa: E402
    clash = st.check_names("zodi", {t for t, _ in journeys})
    if clash:
        sys.exit(f"space themes collide with journeys there are: {clash}")

    def tagged(text):
        return text.replace("\njourney ", "\n" + st.GROUP_LINE + "\njourney ", 1)

    def heard(n, k, fallback):
        return points[n][k] if points[n][k] is not None else points[n][fallback]

    for name, mood, pool in st.themes("zodi"):
        names = [n for g in pool for n in groups[g]]
        cand = st.candidates(names, {n: heard(n, "heard_bright", "bright") for n in names},
                             {n: heard(n, "heard_moving", "swarm") for n in names},
                             {n: points[n]["noise"] for n in names}, mood)
        journeys.append((f"{name} - Journey", st.tag(journey(f"{name} - Journey", chain(points, spread(points, cand, 12)),
                                                             "6:00-12:00", "1:00-2:30"), st.region_of("zodi", name))))
        calm = [n for n in cand if moods[n] in ("Night", "Slow", "Deep", "Far")]
        still = sorted(calm if len(calm) >= 12 else cand, key=lambda n: stillness(points[n]))[:12]
        journeys.append((f"{name} - Night", st.tag(journey(f"{name} - Night", chain(points, still), "10:00-18:00",
                                                           "2:00-4:00"), st.region_of("zodi", name))))
    # Every journey under a heading of the journey box (04.12.2026, Rene: "eine noch kleinteiligere Unterteilung"):
    # the themes of space by their region, the voyages under Space too, the whole nights together, every group's two
    # under its family (the whole night that names the group, else a keyword's, Family/tools/space_themes.py).
    families = {g: t.split(": ", 1)[1] for t, fam in WHOLE_NIGHTS for g in fam}
    retagged = []
    for title, text in journeys:
        if "# group:" not in text:
            if title.startswith("Voyage"):
                cat = "Space: Voyages"
            elif title.startswith("Whole Night"):
                cat = "Whole Nights"
            else:
                cat = st.family_of(title.rsplit(" - ", 1)[0], families)
            text = st.tag(text, cat)
        retagged.append((title, text))
    journeys = retagged
    lines = ["// Generated by Tools/presets/make_journeys.py -- do not edit; edit the script and run it again.",
             "/// The journeys the instrument comes with (Journey.h), each as its file would read.",
             "const char *const Journeys[] = {"]
    for title, text in journeys:
        body = text.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n")
        lines.append(f'    "{body}",')
    lines.append("};")
    OUT.write_bytes(("\n".join(lines) + "\n").encode("utf-8"))
    print(f"{len(journeys)} journeys -> {OUT}")


if __name__ == "__main__":
    main()
