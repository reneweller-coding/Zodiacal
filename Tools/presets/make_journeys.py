"""make_journeys.py: the journeys Zodiacal comes with -- into Core/src/Journeys.inc.

A journey (Core/include/granular/Journey.h) is presets in a row, each held for a while drawn from a range and glided
into the next. Each ends with its last one (25.12.2026: the sleep timer and the night's curve need a morning; the
listener can have them go round). After Empyrean's (12.11.2026): every preset a point in a space of what
is heard -- measured where work/bank10k/bank.json has it (brightness, motion, the floor's share), and from the
parameters (the grains' density and length, how they read, how calm, how noisy, how far, the hall, the resonance, the
conductor's pace), each normalised in its parameter's own domain.

How a journey is composed stands in one place for the three synths (Family/tools/journey_form.py, 31.12.2026;
docs/ARRANGEMENT.md in Noctuary's repository): along a curve of energy and one of brightness, in steps of a third to a
half of a random pair's distance with two or three doors in it, the last preset in the first one's colour, no two
neighbours equally long, and no pause anywhere. Before, twelve spread presets were chained by nearest neighbour.

For every group, two journeys of twelve:

  <Group> - Journey   twelve of the group's presets in one of four forms (out and home, a night drive, a slow descent,
                      two sides), seven minutes each in the mean, the longest at its height.
  <Group> - Night     from the stillest of its Night and Slow moods: down to its emptiest three quarters of the way,
                      slower and darker as it goes, eleven minutes a step in the mean.

And whole nights across groups: thirty-two presets of the Night and Slow moods of every group in a family, seven hours along the
night's curve -- its fullest hours early, its emptiest from the middle on, the morning at its end. And the voyages: a
story told by the groups of space in their order, two presets of each.

What a step costs beyond the sound: the tones the two scales do not share (Family/tools/scale_steps.py), the same
archetype twice running, a loudness that jumps by more than a decibel.

    python Tools/presets/make_journeys.py [--bank work/bank10k/bank.json]
"""
import argparse
import concurrent.futures
import json
import math
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = ROOT / "Core" / "src" / "Journeys.inc"
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import make_presets  # noqa: E402
# The composer lives in the family's repository; one() alone imports it, so that what else is read from here needs only
# this one.
sys.path.insert(0, "G:/Tools/VRAudio/Family/tools")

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
#: What a station holds absolutely, whatever its pool (02.01.2027, journey_form.compose's limits; the user: the bass
#: "praktisch wieder verschwunden", the journeys "DEUTLICH heller"): the bank's fourth and second columns, as played.
LOW_LEAST, LOW_WIDTH = 0.34, 0.05       # the share of the power under 141 Hz: the lower quartile of the journeys until 1.2.0
BRIGHT_MOST, BRIGHT_WIDTH = 8.25, 0.15  # log2 of the centroid: those journeys' upper quartile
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


JOURNEY_MEAN = 420.0   # seconds a journey's step stays, in the mean: twelve make an hour and twenty-four minutes
NIGHT_MEAN = 660.0     # a night's: two hours and twelve minutes
WHOLE_STEPS = 32       # a whole night's presets ...
WHOLE_MEAN = 790.0     # ... thirteen minutes each: seven hours


def journey(title, composed):
    lines = ["# Zodiacal journey: <preset> | <dwell m:ss or a range> | <glide m:ss or a range>",
             "# Made by Tools/presets/make_journeys.py; copy it and edit it freely.",
             f"# form: {composed.form}", f"journey {title}", "cyclic off"]
    lines += [f"{n} | {dwell} | {glide}" for n, (dwell, glide) in zip(composed.names, composed.ranges())]
    return "\n".join(lines) + "\n"


def energy(f):
    """How much goes on in a preset: how it moves (as heard, else as set), its noise and its drops -- not how bright it
    is: the brightness goes a way of its own."""
    moving = f["heard_moving"] if f["heard_moving"] is not None else 0.5 * (1.0 - f["calm"]) + 0.5 * f["swarm"]
    return moving + 0.3 * f["noise"] + 0.3 * f["drops"] + 0.2 * f["swarm"]


def one(job):
    """Composes one journey (a process's work): (title, its text)."""
    import journey_form
    import scale_steps
    title, kind, mood, pts, tuned, loud, holds, extra = job

    def cost(a, b):
        same = 0.25 if a.split()[-2:-1] == b.split()[-2:-1] and len(a.split()) > 2 else 0.0
        return same + 0.3 * (1.0 - scale_steps.shared(*tuned[a], *tuned[b]))
    j = journey_form.compose(title, list(pts), lambda a, b: distance(pts[a], pts[b]),
                             {n: energy(f) for n, f in pts.items()},
                             {n: f["heard_bright"] if f["heard_bright"] is not None else f["bright"] for n, f in pts.items()},
                             {n: f["heard_moving"] if f["heard_moving"] is not None else f["swarm"] for n, f in pts.items()},
                             kind=kind, mood=mood, cost=cost, loud=loud, rough={n: f["noise"] for n, f in pts.items()},
                             limits=[({n: h[3] for n, h in holds.items()}, LOW_LEAST, None, LOW_WIDTH),
                                     ({n: h[1] for n, h in holds.items()}, None, BRIGHT_MOST, BRIGHT_WIDTH)],
                             **extra)
    return title, journey(title, j)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--bank", default=str(ROOT / "work" / "bank10k" / "bank.json"))
    ap.add_argument("--out", default=str(OUT), help="a candidate, instead of Core/src/Journeys.inc")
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
    tuned = {name: (v.get("scale", 1), v.get("root", 0)) for name, _, v, _ in bank}

    def still(names, count):
        return sorted(names, key=lambda n: stillness(points[n]))[:count]

    jobs = []

    def ask(title, kind, pool, mood=None, **extra):
        names = sorted({n for p in extra["places"] for n in p}) if "places" in extra else pool
        extra.setdefault("mean", {"journey": JOURNEY_MEAN, "night": NIGHT_MEAN, "whole night": WHOLE_MEAN}[kind])
        jobs.append((title, kind, mood, {n: points[n] for n in names}, {n: tuned[n] for n in names},
                     {n: measured[n][0] if n in measured else -20.0 for n in names},
                     {n: measured[n] for n in names if n in measured}, extra))

    for group in [g[0] for g in make_presets.GROUPS]:
        names = groups[group]
        ask(f"{group} - Journey", "journey", names)
        calm = [n for n in names if moods[n] in ("Night", "Slow")]
        ask(f"{group} - Night", "night", still(calm if len(calm) >= 24 else names, max(24, len(calm) // 2)))
    for title, family in WHOLE_NIGHTS:
        pool = []
        for g in family:
            pool += [n for n in groups[g] if moods[n] in ("Night", "Slow") and n not in pool]
        ask(title, "whole night", pool, count=WHOLE_STEPS)
    for title, family in VOYAGES:
        ask(title, "journey", None, places=[groups[g] for g in family for _ in range(2)])
    # 04.12.2026 (Rene: "ca 128 Weltraum-Journeys pro Synth"): sixty-four themes of space, each a Journey and a Night
    # (Family/tools/space_themes.py: sixteen places, four moods), tagged "# group: Space" for the journey box.
    import space_themes as st  # noqa: E402
    clash = st.check_names("zodi", {j[0] for j in jobs})
    if clash:
        sys.exit(f"space themes collide with journeys there are: {clash}")

    def heard(n, k, fallback):
        return points[n][k] if points[n][k] is not None else points[n][fallback]

    region = {}
    for name, mood, pool in st.themes("zodi"):
        names = [n for g in pool for n in groups[g]]
        cand = st.candidates(names, {n: heard(n, "heard_bright", "bright") for n in names},
                             {n: heard(n, "heard_moving", "swarm") for n in names},
                             {n: points[n]["noise"] for n in names}, mood, least=48)
        ask(f"{name} - Journey", "journey", cand, mood)
        calm = [n for n in cand if moods[n] in ("Night", "Slow", "Deep", "Far")]
        ask(f"{name} - Night", "night", still(calm if len(calm) >= 24 else cand, max(24, len(cand) // 3)))
        region[f"{name} - Journey"] = region[f"{name} - Night"] = st.region_of("zodi", name)
    with concurrent.futures.ProcessPoolExecutor(3) as ex:
        journeys = [(t, st.tag(text, region[t]) if t in region else text) for t, text in ex.map(one, jobs, chunksize=4)]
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
    pathlib.Path(args.out).write_bytes(("\n".join(lines) + "\n").encode("utf-8"))
    print(f"{len(journeys)} journeys -> {args.out}")


if __name__ == "__main__":
    main()
