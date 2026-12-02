"""The near events in most of the bank (29.11.2026; Rene: "schalte die Nah-Ebene bei Zodiacal ein bei der Mehrzahl der
Presets, wo sie passt").

Zodiacal's near events (Noctuary's Near.h on the figure voices, docs/PLAN_SOUND.md 14) were off in every preset since
26.11.2026, set by hand only for hoerprobe2611. This rule gives them to the presets they fit, from the preset alone --
its name, its group and its values -- so the bank is the same on every run:

- only where the conductor plays (the events answer it: Autoplay on); a tonal preset in 85 of 100, a field palette's
  or a noisy texture's (Noise 0.45 or more) in 55, Dust's thousands of tiny grains in 25;
- a colour that belongs to the palette (NearColourNames): bowls and bells over Bowls & Bells and Water, a voice over
  Choir & Chant, a bow over Strings, a flute over Breath, Night Country and the drones, piano and mallets over Keys,
  a guitar over Plucked, the radio over Tape & Radio, the cities and the machines -- or now and then the palette's own
  grains;
- a Phrase (a few notes that slide, arriving from the horizon) where the colour sings or holds, a Sequence (a ring of
  steps, mutating) mostly where it is struck; never a Sequence over the sparse archetypes (Pulse, Lattice, Burst,
  Rain, Cinder), whose own rhythm a ring would fight; Slow and Night play Phrases mostly and seldom;
- the values round hoerprobe2611's hand settings: a Phrase every 40 - 100 s, 10 - 18 s long, its attack half a second
  to a second, its release 4 - 7 s; a Sequence every 50 - 120 s, 18 - 32 s long, five to eleven steps of 0.35 - 0.65 s,
  struck; both near the ear (Depth 0.1 - 0.3; Far further), pure (0.7 - 0.9).

make_presets.py runs near() on every preset; run this file to bring Core/src/Presets.inc there without regenerating
(the bank as checked in -- its levels and its pace -- stays as it is, the near events are added or replaced).

    python Tools/presets/near_layer.py [--check]
"""
import hashlib
import math
import os
import random
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
#: the palettes in Catalog.cpp's order (make_presets.py's P)
PALETTES = ["Bowls & Bells", "Glass & Ice", "Choir & Chant", "Strings", "Organs & Horns", "Pads & Drones",
            "Keys & Mallets", "Plucked", "Breath", "Metal & Wire", "Tape & Radio", "Pure & Just", "Water", "Weather",
            "Night Country", "Industrial", "Deep Space", "Ritual", "Grain & Crackle", "Cities & Ports", "Earth",
            "Tonal Mix", "Field Mix", "Everything"]
FIELD = {"Water", "Weather", "Night Country", "Industrial", "Cities & Ports", "Earth", "Grain & Crackle", "Field Mix"}
MOODS = ["Deep", "Far", "Slow", "Bright", "Looping", "Night", "Wide"]
#: NearColourNames' indices
PALETTE, FLUTE, VOICE, BOWED, BOWL, BELL, MALLET, PIANO, GUITAR, RADIO = range(10)
STRUCK = {BELL, MALLET, PIANO, GUITAR}
#: a palette's colours and their weights
COLOURS = {
    "Bowls & Bells": {BOWL: 3, BELL: 3, FLUTE: 2, PALETTE: 1},
    "Glass & Ice": {BELL: 3, MALLET: 2, BOWL: 2, PALETTE: 1},
    "Choir & Chant": {VOICE: 3, FLUTE: 2, BOWL: 1, PALETTE: 1},
    "Strings": {BOWED: 3, FLUTE: 2, GUITAR: 1, PALETTE: 1},
    "Organs & Horns": {FLUTE: 3, VOICE: 2, BOWED: 1, PALETTE: 1},
    "Pads & Drones": {FLUTE: 2, BOWED: 2, BOWL: 2, VOICE: 1, PALETTE: 1},
    "Keys & Mallets": {PIANO: 3, MALLET: 3, BELL: 1, PALETTE: 1},
    "Plucked": {GUITAR: 3, MALLET: 2, PIANO: 1, PALETTE: 1},
    "Breath": {FLUTE: 4, VOICE: 1, PALETTE: 1},
    "Metal & Wire": {BELL: 3, BOWL: 2, MALLET: 1, PALETTE: 1},
    "Tape & Radio": {RADIO: 4, PIANO: 2, GUITAR: 1},
    "Pure & Just": {BELL: 2, FLUTE: 2, BOWL: 2, PALETTE: 1},
    "Water": {BOWL: 3, BELL: 2, FLUTE: 1},
    "Weather": {FLUTE: 2, BOWL: 2, BELL: 1, RADIO: 1},
    "Night Country": {FLUTE: 3, VOICE: 2, BOWED: 1},
    "Industrial": {RADIO: 3, BELL: 1, BOWL: 1},
    "Deep Space": {BOWL: 2, RADIO: 2, BELL: 2, VOICE: 1},
    "Ritual": {BOWL: 3, VOICE: 2, FLUTE: 2, BELL: 1},
    "Grain & Crackle": {RADIO: 2, MALLET: 1, BOWL: 1},
    "Cities & Ports": {RADIO: 3, GUITAR: 1, PIANO: 1},
    "Earth": {FLUTE: 2, BOWL: 2, VOICE: 1, BOWED: 1},
    "Tonal Mix": {PALETTE: 2, FLUTE: 1, BELL: 1, BOWED: 1, VOICE: 1},
    "Field Mix": {PALETTE: 1, RADIO: 1, FLUTE: 1, BOWL: 1},
    "Everything": {PALETTE: 2, FLUTE: 1, BELL: 1, RADIO: 1},
}
STRUCK_PALETTES = {"Bowls & Bells", "Glass & Ice", "Keys & Mallets", "Plucked", "Metal & Wire"}
SPARSE = {"Pulse", "Lattice", "Burst", "Rain", "Cinder"}
#: what the rule writes (and replaces where a preset had it)
KEYS = ("near_kind", "near_colour", "near_rate", "near_length", "near_steps", "near_step", "near_approach",
        "near_glide", "near_mutation", "near_scatter", "figure_attack", "figure_release", "figure_depth",
        "figure_pure")


def rng_for(text):
    """A random stream from a text alone (make_presets.py's rng_for)."""
    return random.Random(int(hashlib.sha1(text.encode("utf-8")).hexdigest()[:16], 16))


def logu(r, lo, hi):
    """Uniform on a log scale."""
    return math.exp(r.uniform(math.log(lo), math.log(hi)))


def near(v, name, path):
    """
    A preset's near events, where they fit.
    @param[in,out] v     the preset's values, key -> number (missing keys at their defaults)
    @param[in]     name  its name ("Night Cloud Bowl")
    @param[in]     path  its group and mood ("Bowls & Bells/Night")
    @return v
    """
    for k in KEYS:
        v.pop(k, None)
    words = name.split()
    mood = words[0] if len(words) > 2 and words[0] in MOODS else ""
    word = words[1] if mood else words[0]
    pal = PALETTES[int(round(float(v.get("palette", 0))))]
    noise = float(v.get("noise", 0.2))
    if int(round(float(v.get("auto", 1)))) < 1:
        return v   # the events answer the conductor: none without it
    r = rng_for("near2911/" + path + "/" + name)
    noisy = word == "Dust" or noise >= 0.45
    chance = 0.25 if word == "Dust" else 0.55 if (noisy or pal in FIELD) else 0.85
    if r.random() >= chance:
        return v
    cols = COLOURS[pal]
    colour = r.choices(list(cols), weights=list(cols.values()))[0]
    struck = colour in STRUCK or (colour == PALETTE and pal in STRUCK_PALETTES)
    seq_chance = 0.0 if word in SPARSE else 0.65 if struck else 0.0
    if mood in ("Slow", "Night"):
        seq_chance *= 0.4
    sequence = r.random() < seq_chance
    slow = 1.4 if mood in ("Slow", "Night") else 1.2 if mood == "Deep" else 1.0
    if sequence:
        v.update(near_kind=2, near_rate=min(600.0, logu(r, 50, 120) * slow), near_length=r.uniform(18, 32),
                 near_steps=r.choice([5, 7, 7, 9, 11]), near_step=min(2.0, r.uniform(0.35, 0.65) * slow),
                 near_approach=r.uniform(0.15, 0.3), near_mutation=r.uniform(0.08, 0.18),
                 near_scatter=r.uniform(0.15, 0.35),
                 figure_attack=logu(r, 0.008, 0.03) if struck else logu(r, 0.05, 0.2),
                 figure_release=r.uniform(2.0, 3.5), figure_depth=r.uniform(0.15, 0.3))
    else:
        v.update(near_kind=1, near_rate=min(600.0, logu(r, 40, 100) * slow), near_length=r.uniform(10, 18),
                 near_approach=r.uniform(0.1, 0.3),
                 figure_attack=logu(r, 0.01, 0.05) if colour in STRUCK else logu(r, 0.5, 1.2),
                 figure_release=r.uniform(4.0, 7.0), figure_depth=r.uniform(0.1, 0.25))
        if r.random() < 0.3:
            v["near_glide"] = r.uniform(1.5, 5.0)
    v["near_colour"] = colour
    v["figure_pure"] = r.uniform(0.7, 0.9)
    if mood == "Far":
        v["figure_depth"] = min(0.6, v["figure_depth"] + 0.15)
    return v


def number(x):
    """A value as the bank writes it."""
    if isinstance(x, int):
        return "%d" % x
    return "%.5g" % x


def dice_name(name):
    """The name a preset's dice read: make_presets.shown() backwards ("Deepest Chime" was "Deep Deep Chime" until
    02.12.2026, and its draws stay that name's)."""
    return "Deep Deep " + name[len("Deepest "):] if name.startswith("Deepest ") else name


def main():
    path = os.path.join(ROOT, "Core", "src", "Presets.inc")
    text = open(path, encoding="utf-8", newline="").read()
    count = {"presets": 0, "near": 0, "phrase": 0, "sequence": 0}
    colours = [0] * 10

    def fix(m):
        name, group, body = m.group(2), m.group(3), m.group(4)
        vals = dict(kv.split("=", 1) for kv in body.split(";") if "=" in kv)
        keep = {k: x for k, x in vals.items() if k not in KEYS}
        num = {k: float(x) for k, x in keep.items()}
        near(num, dice_name(name), group)
        out = dict(keep)
        for k in KEYS:
            if k in num:
                out[k] = number(num[k])
        count["presets"] += 1
        if "near_kind" in num:
            count["near"] += 1
            count["phrase" if num["near_kind"] == 1 else "sequence"] += 1
            colours[int(num["near_colour"])] += 1
        return m.group(1) + ";".join("%s=%s" % kv for kv in out.items()) + m.group(5)

    text = re.sub(r'(\{ "([^"]+)", "([^"]*)", ")([^"]*)(")', fix, text)
    if "--check" not in sys.argv:
        open(path, "w", encoding="utf-8", newline="").write(text)
    names = ["Palette", "Flute", "Voice", "Bowed", "Bowl", "Bell", "Mallet", "Piano", "Guitar", "Radio"]
    print("%d presets, %d with near events (%.0f %%): %d Phrases, %d Sequences; colours %s" % (
        count["presets"], count["near"], 100.0 * count["near"] / max(1, count["presets"]), count["phrase"],
        count["sequence"], ", ".join("%s %d" % (n, c) for n, c in zip(names, colours))))


if __name__ == "__main__":
    main()
