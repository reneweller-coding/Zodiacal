"""Writes Core/src/Presets.inc: Zodiacal's factory bank.

Forty groups, each a corner of Noctuary's library (one or two palettes), crossed with thirty-two archetypes -- the ways
a cloud of grains can behave: a slow cloud, a scan through one recording, a frozen moment, a mosaic chosen grain by
grain from the whole corpus, a swarm, the dust of thousands of tiny grains, the haze of a hundred thousand, rain,
an even pulse, bursts, glides, a choir that sings each voice's note, breathing, reverse, bright air, the deep; since
12.11.2026 also ebb and flow, blooms, shimmer, murmur, a lattice, a veil, cinders, drift, halos, a loom, canticles,
sediment, aurora, a monolith, mist and a lull -- and with eight moods: as it is, Deep, Far, Slow, Bright, Looping,
Night and Wide. 10,240 presets; the first 256 (the sixteen first groups and archetypes as they are) stay as they were.
Every value is drawn round the archetype's own by the preset's name, so the bank is the same on every run. Only the
values that differ from the parameters' defaults are written (Params.cpp's table, read here).

    python Tools/presets/make_presets.py [--levels work/levels.json] [--target -16.8]

With --levels (written by `zodi_render --measure-bank`), every preset's Master is set so that its loudest three
seconds, as played with the conductor, sit at the target (the family's level, Empyrean's TARGET_DB).
"""
import rich_pace   # 29.11.2026: the conductor at Rich's pace
import near_layer  # 29.11.2026: the near events in most of the bank
import argparse
import hashlib
import json
import math
import os
import random
import sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "family"))
from family_constants import PLAYED_LUFS  # noqa: E402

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
    # 12.11.2026: pairs of a tonal corner and a field, and the field palettes on their own (field: by the palette)
    ("Bells & Water", ["Bowls & Bells", "Water"], None, ["Fountain", "Well", "Basin", "Spring", "Pool", "Font"]),
    ("Glass & Weather", ["Glass & Ice", "Weather"], None, ["Hail", "Sleet", "Thaw", "Haze", "Gust", "Storm"]),
    ("Choir & Night", ["Choir & Chant", "Night Country"], None, ["Vigil", "Compline", "Lantern", "Owl", "Matins", "Nocturne"]),
    ("Strings & Earth", ["Strings", "Earth"], None, ["Root", "Loam", "Clay", "Furrow", "Quarry", "Moss"]),
    ("Organs & Space", ["Organs & Horns", "Deep Space"], None, ["Nave", "Apse", "Quasar", "Nebula", "Transept", "Comet"]),
    ("Drones & Industry", ["Pads & Drones", "Industrial"], None, ["Turbine", "Foundry", "Piston", "Boiler", "Kiln", "Dynamo"]),
    ("Keys & Rain", ["Keys & Mallets", "Water"], None, ["Droplet", "Puddle", "Gutter", "Eaves", "Drizzle", "Brook"]),
    ("Breath & Wind", ["Breath", "Weather"], None, ["Sigh", "Zephyr", "Draught", "Exhale", "Breeze", "Whisper"]),
    ("Metal & Harbour", ["Metal & Wire", "Cities & Ports"], None, ["Pier", "Chain", "Buoy", "Crane", "Anchor", "Dock"]),
    ("Tape & City", ["Tape & Radio", "Cities & Ports"], None, ["Tram", "Avenue", "Neon", "Subway", "Platform", "Arcade"]),
    ("Pure & Space", ["Pure & Just", "Deep Space"], None, ["Zenith", "Nadir", "Apogee", "Perigee", "Meridian", "Equinox"]),
    ("Ritual & Earth", ["Ritual", "Earth"], None, ["Cairn", "Dolmen", "Henge", "Barrow", "Totem", "Menhir"]),
    ("Bells & Glass", ["Bowls & Bells", "Glass & Ice"], None, ["Lens", "Facet", "Chandelier", "Icicle", "Glint", "Mirror"]),
    ("Choir & Strings", ["Choir & Chant", "Strings"], None, ["Requiem", "Motet", "Anthem", "Cantus", "Lament", "Elegy"]),
    ("Pads & Organs", ["Pads & Drones", "Organs & Horns"], None, ["Cathedral", "Loft", "Vault", "Crypt", "Cloister", "Undercroft"]),
    ("Plucked & Night", ["Plucked", "Night Country"], None, ["Lute", "Firefly", "Moth", "Dusk", "Lyre", "Glowworm"]),
    ("Deep Space", ["Deep Space"], None, ["Magnetar", "Corona", "Ion", "Plasma", "Parsec", "Redshift"]),
    ("Night Country", ["Night Country"], None, ["Meadow", "Marsh", "Heath", "Moor", "Fen", "Hollow"]),
    ("Weather", ["Weather"], None, ["Front", "Thunder", "Monsoon", "Cyclone", "Fog", "Lightning"]),
    ("Industrial", ["Industrial"], None, ["Rivet", "Gantry", "Silo", "Conveyor", "Pylon", "Smelter"]),
    ("Earth & Water", ["Earth", "Water"], None, ["Delta", "Estuary", "Fjord", "Lagoon", "Shoal", "Reef"]),
    ("Glass & Space", ["Glass & Ice", "Deep Space"], None, ["Nova", "Polaris", "Glacier", "Starlight", "Frostfire", "Lumen"]),
    ("Strings & Water", ["Strings", "Water"], None, ["Current", "Rapids", "Ripple", "Torrent", "Eddy", "Cascade"]),
    ("Archives", ["Tonal Mix", "Field Mix", "Everything"], None, ["Journal", "Almanac", "Ledger", "Chronicle", "Herbarium", "Anthology"]),
    # 02.12.2026 (Rene: "Mach das bitte auch noch fuer die anderen beiden Ambient-Synths" -- "Abwechslung ist Trumpf"):
    # eight groups of space, each with one or two of Zodiacal's own four sounds of space (Sky.h) -- see sky() below
    ("Saturn Radio", ["Tape & Radio", "Deep Space"], None, ["Cassini", "Kilometric", "Radiation", "Huygens", "Rhea", "Mimas"]),
    ("Perseus Deep", ["Pads & Drones", "Deep Space"], None, ["Perseus", "Cluster", "Abell", "Groan", "Pressure", "Cavity"]),
    ("Starlight", ["Glass & Ice", "Pure & Just"], None, ["Transit", "Lightcurve", "Kepler", "Photometer", "Exoplanet", "Occultation"]),
    ("Interstellar Plasma", ["Weather", "Deep Space"], None, ["Voyager", "Heliopause", "Plasmapause", "Langmuir", "Debye", "Shockfront"]),
    ("Ice Moons", ["Glass & Ice", "Water"], None, ["Europa", "Enceladus", "Ganymede", "Callisto", "Triton", "Titania"]),
    ("Solar Wind", ["Breath", "Deep Space"], None, ["Heliosphere", "Flare", "Prominence", "Gale", "Bowshock", "Coronagraph"]),
    ("Starships", ["Industrial", "Deep Space"], None, ["Ark", "Starship", "Freighter", "Cruiser", "Lander", "Habitat"]),
    ("Cosmic Dawn", ["Choir & Chant", "Pure & Just"], None, ["Dawn", "Sunrise", "Firstborn", "Kindling", "Morning", "Daybreak"]),
]
FIRST_SKY_GROUP = 40   # the first of the groups of space (02.12.2026)
FIELD_PALETTES = {"Water", "Weather", "Night Country", "Industrial", "Cities & Ports", "Earth", "Grain & Crackle",
                  "Field Mix"}

# archetype: (word, values); a value is a number or (lo, hi) drawn per preset
ARCHETYPES = [
    # a cloud that melts into one surface (12.11.2026: grains of 0.3-0.8 s chosen anew from everywhere sounded like
    # musique concrete): long, overlapping, reading on, few attacks, little freedom of choice
    ("Cloud", dict(density=(30, 90), length=(0.8, 2.0), coherence=(0.55, 0.8), harmony=(0.75, 0.9), chord=(0.4, 0.7),
                   swarm=(0.2, 0.35), drops=(0, 2), variety=(0.1, 0.25), spray=(0.02, 0.08), length_jitter=(0.1, 0.25),
                   flat=(0.3, 0.5), shape=(-0.1, 0.1), octaves=(0.0, 0.1), calm=(0.75, 0.95))),
    ("Scan", dict(density=(18, 40), length=(0.4, 1.2), coherence=(0.9, 0.98), scan=(0.15, 0.9), spray=(0.02, 0.12),
                  harmony=0.6, drops=(0, 3))),
    ("Frozen", dict(density=(20, 45), length=(0.6, 1.6), coherence=1.0, scan=0.0, spray=(0.15, 0.5), flat=(0.3, 0.6),
                    drops=(0, 2))),
    # a slow collage (12.11.2026: short grains from anywhere at a high variety sounded like noise, not ambient)
    ("Mosaic", dict(density=(14, 35), length=(0.35, 0.8), coherence=(0.0, 0.15), harmony=(0.85, 1.0),
                    chord=(0.8, 1.0), shift=(4, 7), variety=(0.15, 0.35), focus=(0.5, 0.7), flat=(0.3, 0.5))),
    ("Swarm", dict(density=(200, 600), length=(0.06, 0.16), swarm=(0.7, 0.95), swarm_rate=(0.08, 0.3), width=(0.8, 1.0),
                   coherence=(0.2, 0.5))),
    ("Dust", dict(density=(1500, 8000), length=(0.02, 0.06), bright=(0.6, 0.85), focus=(0.4, 0.7), width=1.0,
                  coherence=(0.0, 0.3), distance=(0.5, 0.75))),
    ("Haze", dict(density=(30000, 100000), length=(0.08, 0.25), coherence=(0.1, 0.4), variety=(0.5, 0.8),
                  width=1.0, swarm=(0.3, 0.6), distance=(0.45, 0.7))),
    # showers rather than a hail (12.11.2026: Rain River was hectic)
    ("Rain", dict(density=(5, 12), length=(0.12, 0.4), burst=(0.35, 0.6), shape=(-0.6, -0.3), drops=(4, 10),
                  coherence=(0.0, 0.2), width=1.0, calm=(0.0, 0.25))),
    ("Pulse", dict(density=(5, 12), pulse=(0.85, 1.0), length=(0.15, 0.4), shape=(-0.7, -0.3), coherence=(0.5, 0.8),
                   echo=(0.2, 0.4), calm=(0.0, 0.3))),
    ("Burst", dict(density=(6, 15), burst=(0.6, 0.85), length=(0.1, 0.25), shape=(-0.5, 0.0), coherence=(0.3, 0.6),
                   calm=(0.1, 0.4))),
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
    # 12.11.2026, for the bank of ten thousand
    ("Ebb", dict(density=(15, 40), length=(1.0, 2.5), coherence=(0.85, 0.97), scan=(-0.6, -0.15), reverse=(0.2, 0.5),
                 swarm=(0.2, 0.4), calm=(0.7, 0.9))),
    ("Bloom", dict(density=(20, 60), length=(0.6, 1.5), attack=(5, 10), release=(8, 14), chord=(0.6, 0.9),
                   resonance=(0.2, 0.45), calm=(0.6, 0.85))),
    ("Shimmer", dict(density=(60, 180), length=(0.15, 0.5), octaves=(0.5, 0.8), bright=(0.7, 0.9), auto_low=52,
                     auto_high=86, register=1.0, echo=(0.15, 0.35))),
    ("Murmur", dict(density=(80, 250), length=(0.2, 0.5), bright=(0.15, 0.35), noise=(0.3, 0.55), auto_low=31,
                    auto_high=60, swarm=(0.4, 0.6), distance=(0.4, 0.6))),
    ("Lattice", dict(density=(3, 8), pulse=(0.9, 1.0), length=(0.3, 0.8), coherence=(0.7, 0.9), echo=(0.25, 0.45),
                     calm=(0.3, 0.6), shape=(-0.4, -0.1))),
    ("Veil", dict(density=(200, 800), length=(0.6, 1.5), distance=(0.6, 0.8), hall_send=(0.3, 0.5), variety=(0.3, 0.5),
                  width=1.0, bright=(0.3, 0.5))),
    ("Cinder", dict(density=(2, 6), length=(1.0, 2.5), drops=(10, 20), drop_level=(0.5, 0.8), calm=(0.6, 0.9))),
    ("Drift", dict(density=(25, 70), length=(0.8, 1.6), swarm=(0.6, 0.85), swarm_rate=(0.02, 0.06), detune=(10, 25),
                   width=1.0)),
    ("Halo", dict(density=(40, 120), length=(0.3, 0.8), resonance=(0.5, 0.85), ring=(0.6, 0.9), noise=(0.3, 0.6))),
    ("Loom", dict(density=(20, 60), length=(0.5, 1.2), loop_mix=(0.3, 0.5), loop_feedback=(0.8, 0.93),
                  coherence=(0.5, 0.8))),
    ("Canticle", dict(density=(30, 70), length=(0.8, 1.8), harmony=1.0, chord=(0.0, 0.1), register=1.0, shift=(9, 12),
                      calm=(0.8, 0.95), coherence=(0.6, 0.85))),
    ("Sediment", dict(density=(10, 30), length=(1.5, 3.0), coherence=1.0, scan=(0.02, 0.15), bright=(0.1, 0.3),
                      auto_low=31, auto_high=60)),
    ("Aurora", dict(density=(50, 150), length=(0.5, 1.2), bright=(0.6, 0.8), swarm=(0.5, 0.75), swarm_rate=(0.03, 0.08),
                    resonance=(0.2, 0.4))),
    ("Monolith", dict(density=(4, 12), length=(2.5, 4.0), coherence=1.0, scan=0.0, spray=(0.05, 0.2), flat=(0.5, 0.8),
                      bright=(0.15, 0.35))),
    ("Mist", dict(density=(300, 1500), length=(0.1, 0.3), distance=(0.5, 0.8), calm=(0.6, 0.9), variety=(0.2, 0.4),
                  width=1.0)),
    ("Lull", dict(density=(15, 40), length=(1.0, 2.5), attack=(8, 15), release=(15, 25), auto_rate=(40, 90),
                  drops=(0, 1), calm=0.9, bright=(0.25, 0.45))),
]

def space(v, word, s):
    """The rest of Noctuary's mix (13.11.2026), drawn as often and as far as Noctuary's 14,336 presets use it (their
    quartiles); the blur more often than there -- grains are what it smooths -- and most of all on the dense clouds."""
    v.update(echo_time_r=v["echo_time"] * s.uniform(1.15, 1.5), echo_cross=s.uniform(0.25, 0.55),
             echo_damp=s.uniform(0.5, 0.72), echo_to_far=s.uniform(0.3, 0.58), ens_mix=s.uniform(0.29, 0.51),
             ens_depth=s.uniform(0.32, 0.57), ens_rate=draw(s, (0.05, 0.25)), hall_mode=s.choice([0, 1, 2, 2, 3]),
             hall_predelay=s.uniform(40, 90), hall_tail_cut=draw(s, (2200, 4500)), far_mid_lowcut=s.uniform(220, 350))
    if s.random() < (0.75 if word in DENSE else 0.45):
        v.update(blur=s.uniform(0.25, 0.5), blur_smear=s.uniform(0.45, 0.75))
    if s.random() < 0.3:
        t2 = s.uniform(0.8, 2.1)
        v.update(echo2=s.uniform(0.15, 0.28), echo2_time=t2, echo2_time_r=t2 * s.uniform(1.2, 1.5),
                 echo2_feedback=s.uniform(0.4, 0.64), echo2_damp=s.uniform(0.52, 0.77), echo2_to_far=s.uniform(0.35, 0.65))
    if s.random() < 0.35:
        v["echo_duck"] = s.uniform(0.39, 0.66)
    if s.random() < 0.25:
        v.update(haas=s.uniform(0.24, 0.42), haas_time=s.uniform(13, 19))
    if s.random() < 0.3:
        v["envelop"] = s.uniform(0.4, 0.74)
    if s.random() < 0.3:
        v["far_width"] = s.uniform(0.49, 0.7)
    if s.random() < 0.45:
        v["far_rotate"] = s.uniform(0.37, 0.65)
    if s.random() < 0.2:
        v["far_comod"] = s.uniform(0.3, 0.55)
    if s.random() < 0.5:
        v.update(room=s.uniform(0.27, 0.49), room_impulse=s.randrange(14), room_predelay=s.uniform(8, 40),
                 room_tone=draw(s, (3000, 7000)), room_to_far=s.uniform(0.1, 0.3))
    if s.random() < 0.2:
        v.update(fb_bus=s.uniform(0.08, 0.15), fb_tone=draw(s, (760, 2200)), fb_drive=s.uniform(0.49, 0.77))
        if s.random() < 0.6:
            v["fb_tape"] = s.uniform(0.38, 0.67)
    if s.random() < 0.25:
        v.update(patina=s.uniform(0.2, 0.41), patina_wow=s.uniform(0.23, 0.47), patina_hiss=s.uniform(0.07, 0.16),
                 patina_age=s.uniform(0.25, 0.55))


def conductor(v, word, b):
    """The conductor in Robert Rich's range (13.11.2026), as measured: his 162 arhythmic recordings
    (Tools/presets/rich_measure.py; the harmony stands 3.2 / 3.9 / 5.9 s, 7.5 - 15 moves a minute) against eight-minute
    renders of this instrument the same way. Noctuary's researched ranges for him (events every 40 - 180 s, holds of
    minutes) left the harmony standing 13 s and moving three times a minute; three to five notes, events every 8 - 20 s
    in Free mode and 12 - 30 s in Chords, holds of 1.5 - 7 times the gap brought it to 3 - 4 s and 15 moves (texture.py).
    The rest of the character from Noctuary's row for him (not measured); the bed under it all. Thirds 0.4 - 0.7 since
    Phase 7.5 (0.1 - 0.4: the set held fifths 0.39 of its pairs and thirds 0.28 against Rich's 0.23 and 0.36)."""
    u = v["auto_rate"]
    lo, hi = (12.0, 30.0) if v["auto_mode"] else (8.0, 20.0)
    rate = math.exp(math.log(lo) + u * (math.log(hi) - math.log(lo)))
    v["auto_rate"] = rate
    v.update(brain_hold_min=rate * b.uniform(1.5, 2.5), brain_hold_max=rate * b.uniform(4.0, 7.0),
             auto_lead=b.uniform(2, 5), auto_tension=b.uniform(0.1, 0.3), auto_root_move=b.uniform(0.05, 0.15),
             brain_smooth=b.uniform(0.5, 0.8), brain_harmonic=b.uniform(0.5, 0.8), brain_key=b.uniform(0.3, 0.6),
             brain_even=b.uniform(0.1, 0.3), brain_spacing=b.uniform(0.3, 0.6), brain_cascade=b.uniform(0.0, 0.2),
             brain_surprise=b.uniform(0.4, 0.55), brain_homeostat=b.uniform(0.3, 0.5), brain_dejavu=b.uniform(0.1, 0.3),
             brain_loop=b.randint(6, 10), brain_spread=b.uniform(0.5, 0.75), brain_bias=b.uniform(0.0, 0.2),
             brain_layers=b.uniform(0.6, 0.9), brain_bass_hold=b.uniform(2.0, 4.0), brain_top_soft=b.uniform(0.4, 0.7),
             brain_thirds=b.uniform(0.4, 0.7), brain_seventh=b.uniform(0.6, 0.9), bed=b.uniform(0.4, 0.65),
             bed_length=b.uniform(1.8, 3.5))


def mood_space(v, m, r):
    """What a mood does to the rest of the mix (13.11.2026), after mood() and with dice of its own."""
    if m == 1:   # Deep: a cave or a cathedral under it, enveloping
        v.update(room=max(v.get("room", 0.0), r.uniform(0.3, 0.5)), room_impulse=r.choice([4, 5, 6, 7]))
        v["envelop"] = max(v.get("envelop", 0.0), r.uniform(0.4, 0.7))
    elif m == 2:   # Far: a later hall, a narrower background, the room into it
        v["hall_predelay"] = min(500.0, v["hall_predelay"] + r.uniform(30, 80))
        v["far_width"] = r.uniform(0.5, 0.7)
        v["room_to_far"] = r.uniform(0.25, 0.45)
    elif m == 3:   # Slow: smeared, slower chorus
        v.update(blur=max(v.get("blur", 0.0), r.uniform(0.4, 0.6)), blur_smear=r.uniform(0.7, 0.85))
        v["ens_rate"] = max(0.02, v["ens_rate"] * 0.5)
    elif m == 4:   # Bright: an open tail, no age
        v["hall_tail_cut"] = r.uniform(5000, 8000)
        v["room_tone"] = max(v.get("room_tone", 5000.0), r.uniform(6000, 9000))
        v["patina"] = 0.0
    elif m == 5:   # Looping: a second delay and the feedback loop with its tape
        v.update(echo2=r.uniform(0.2, 0.3), echo2_time=r.uniform(1.2, 2.4), echo2_feedback=r.uniform(0.5, 0.68))
        v["echo2_time_r"] = v["echo2_time"] * r.uniform(1.2, 1.5)
        v.update(fb_bus=r.uniform(0.1, 0.16), fb_tone=r.uniform(900, 1800), fb_tape=r.uniform(0.4, 0.65))
        v["echo_feedback"] = min(0.8, v["echo_feedback"] + 0.1)
    elif m == 6:   # Night: dark, aged, smeared
        v.update(patina=r.uniform(0.2, 0.4), hall_tail_cut=r.uniform(1800, 2600))
        v.update(blur=max(v.get("blur", 0.0), r.uniform(0.35, 0.55)), blur_smear=max(v.get("blur_smear", 0.6), 0.65))
    elif m == 7:   # Wide: Haas, envelopment, a turning, wider background
        v.update(haas=r.uniform(0.3, 0.45), haas_time=r.uniform(13, 20), envelop=r.uniform(0.5, 0.8),
                 far_rotate=r.uniform(0.4, 0.7), far_width=r.uniform(1.2, 1.4))


# the moods: a word before the name, and what they change (drawn by their own dice, after the archetype)
MOODS = ["", "Deep", "Far", "Slow", "Bright", "Looping", "Night", "Wide"]
MOOD_TITLES = ["As It Is", "Deep", "Far", "Slow", "Bright", "Looping", "Night", "Wide"]


def mood(v, m, r):
    """Moves the values toward a mood (m an index of MOODS); r its dice."""
    def clamp(k, lo, hi):
        v[k] = max(lo, min(hi, v[k]))
    if m == 1:   # Deep: lower, darker, a longer floor
        v["auto_low"] = max(28, int(v["auto_low"]) - r.choice([5, 7]))
        v["auto_high"] = max(v["auto_low"] + 19, int(v["auto_high"]) - r.choice([7, 10]))
        v["bright"] *= r.uniform(0.6, 0.8)
        v["ground_length"] = min(4.0, v["ground_length"] * 1.3)
        v["hall_decay"] = min(30.0, v["hall_decay"] * 1.3)
    elif m == 2:   # Far: into the hall
        v["distance"] = min(0.85, v["distance"] + r.uniform(0.2, 0.3))
        v["hall_send"] = min(0.6, v["hall_send"] + r.uniform(0.1, 0.2))
        v["hall_decay"] = min(30.0, v["hall_decay"] * r.uniform(1.3, 1.8))
        v["diffuse"] = r.uniform(0.6, 0.85)
        v["unmask"] = r.uniform(0.4, 0.6)
        v["near_mix"] *= 0.5
    elif m == 3:   # Slow: everything takes longer
        v["attack"] = min(20.0, v["attack"] * 2.0)
        v["release"] = min(30.0, v["release"] * 1.8)
        v["auto_rate"] = min(300.0, v["auto_rate"] * 1.6)
        for k in ("lfo1_rate", "lfo2_rate", "lfo3_rate", "lfo4_rate", "swarm_rate"):
            v[k] *= 0.5
        v["chaos_period"] = min(600.0, v["chaos_period"] * 1.6)
        v["drops"] *= 0.5
        v["calm"] = min(1.0, v["calm"] + 0.15)
    elif m == 4:   # Bright: up, airy
        v["bright"] = min(0.95, v["bright"] + r.uniform(0.15, 0.25))
        v["octaves"] = min(1.0, v["octaves"] + r.uniform(0.1, 0.2))
        v["auto_high"] = min(96, int(v["auto_high"]) + 5)
        v["hall_damp"] *= 0.6
    elif m == 5:   # Looping: the long loop carries
        v["loop_mix"] = r.uniform(0.25, 0.45)
        v["loop_feedback"] = r.uniform(0.75, 0.92)
        v["loop_time"] = r.uniform(8, 16)
        v["echo"] = min(1.0, v["echo"] + 0.1)
    elif m == 6:   # Night: calm, slow, dark, few events
        v["calm"] = r.uniform(0.85, 1.0)
        v["attack"] = max(v["attack"], r.uniform(8, 15))
        v["release"] = max(v["release"], r.uniform(15, 25))
        v["auto_rate"] = max(v["auto_rate"], r.uniform(30, 60))
        v["drops"] = min(v["drops"], r.uniform(0, 2))
        v["bright"] *= 0.75
        v["variety"] *= 0.7
        v["burst"] *= 0.5
        for k in ("lfo1_rate", "lfo2_rate", "lfo3_rate", "lfo4_rate"):
            v[k] *= 0.4
    elif m == 7:   # Wide: the space opens
        v["stereo_width"] = r.uniform(1.3, 1.6)
        v["width"] = 1.0
        v["swarm"] = min(1.0, v["swarm"] + 0.2)
        v["source_width"] = r.uniform(0.8, 1.0)
    for k, lo, hi in (("bright", 0.0, 1.0), ("variety", 0.0, 1.0), ("calm", 0.0, 1.0)):
        clamp(k, lo, hi)

# Robert Rich's tunings (Noctuary's conductor ranges): Ptolemy's major, the 7-limit, the otonality 1-11
SCALES = [1, 3, 10]


def rng_for(name):
    return random.Random(int(hashlib.sha1(name.encode("utf-8")).hexdigest()[:12], 16))


def draw(r, v):
    if isinstance(v, tuple):
        lo, hi = v
        if lo > 0 and hi > 20 * lo:   # a wide range: drawn on a log axis
            return math.exp(r.uniform(math.log(lo), math.log(hi)))
        return r.uniform(lo, hi)
    return v


#: Phase 7.5: palettes whose sound is struck or plucked -- a figure there is a line of bells
FIGURE_STRUCK = {"Bowls & Bells", "Glass & Ice", "Keys & Mallets", "Plucked"}
#: ... and those that sing or hold -- a figure there is a sung note, seldom two
FIGURE_SUNG = {"Choir & Chant", "Pads & Drones", "Organs & Horns"}
#: the sparse archetypes: a line stands out over them by itself (Pulse Harp's lines added 3.5 - 4.3 LU at the level
#: the others needed to be heard at all) -- a third of the level
FIGURE_SPARSE = {"Pulse", "Lattice", "Burst", "Rain", "Cinder"}
#: the archetypes that are slow surfaces: sung as well
FIGURE_SUNG_WORDS = {"Choir", "Canticle", "Lull", "Breathing", "Monolith", "Sediment", "Deep", "Veil", "Bloom"}


def figure_rule(v, word, pal, field, mi, f):
    """The figures (Phase 7.5, Empyrean's of 11.11.2026, the near tones): measured as played, the set's harmony moved
    0.5 times a minute where Robert Rich's moves 7 - 15 -- four or five held voices, the bed and the ground change the
    pitch picture of two seconds hardly at all when one note comes or goes. In a little more than half of the tonal
    presets whose conductor plays, figures come round in front of the chord: lines of two to five notes where the
    palette is struck (a strike of the recordings begins each note), single sung notes where it sings or holds, in the
    slow and the night moods, and seldom over a noisy texture; none over a field palette. Empyrean's ranges, but the
    sung notes 0.6 - 0.95 (0.3 - 0.5: over Choir Psalm and Haze Drone, sung from the same palette in the same register,
    they added 0.2 LU and were not heard; work/audit/probe75g)."""
    if int(v.get("auto", 1)) < 1 or field:
        return
    noisy = word == "Dust" or v["noise"] >= 0.45
    struck = pal in FIGURE_STRUCK and not noisy
    slow = MOODS[mi] in ("Slow", "Night")
    sung = not struck and (noisy or slow or pal in FIGURE_SUNG or word in FIGURE_SUNG_WORDS)
    chance = 0.15 if noisy else 0.3 if slow else 0.7 if struck else 0.4 if sung else 0.6
    if f.random() >= chance:
        return
    if sung:
        v.update(figures=f.choice([1, 2, 2, 3]), figure_notes=f.choice([1, 1, 2]),
                 figure_every=math.exp(f.uniform(math.log(24), math.log(60))),
                 figure_pace=math.exp(f.uniform(math.log(2.5), math.log(6.0))),
                 figure_attack=math.exp(f.uniform(math.log(1.2), math.log(4.0))),
                 figure_release=math.exp(f.uniform(math.log(7), math.log(16))), figure_level=f.uniform(0.6, 0.95),
                 figure_depth=f.uniform(0.25, 0.5), figure_pure=f.uniform(0.4, 0.75), figure_change=f.uniform(0.05, 0.2))
    else:
        v.update(figures=f.choice([1, 2, 2, 3, 3, 4]), figure_notes=f.choice([2, 3, 3, 4, 4, 5]),
                 figure_every=math.exp(f.uniform(math.log(14), math.log(38))),
                 figure_pace=math.exp(f.uniform(math.log(0.5), math.log(2.4))),
                 figure_attack=math.exp(f.uniform(math.log(0.008), math.log(0.05)) if struck
                                        else f.uniform(math.log(0.04), math.log(0.6))),
                 figure_release=math.exp(f.uniform(math.log(3.5) if struck else math.log(3), math.log(9))),
                 figure_level=f.uniform(0.45, 0.8), figure_depth=f.uniform(0.08, 0.35), figure_pure=f.uniform(0.55, 0.9),
                 figure_change=f.uniform(0.15, 0.4))
    if f.random() < 0.3:
        v["figure_register"] = f.choice([-12, -7, -5, 5, 7, 12])
    if word in FIGURE_SPARSE:
        v["figure_level"] *= 0.35


def u(r, lo, hi):
    """A value drawn between lo and hi, rounded for the bank."""
    return round(r.uniform(lo, hi), 3)


def lg(r, lo, hi):
    """A value drawn between lo and hi on a log scale."""
    return round(math.exp(r.uniform(math.log(lo), math.log(hi))), 3)


def saturn(v, r, level=(0.3, 0.6), rate=(3, 20), storms=(0.3, 0.9)):
    """Saturn's radio (Sky.h): its chirps, their band, their storms."""
    v.update(saturn=u(r, *level), saturn_rate=lg(r, *rate), saturn_band=u(r, -1.0, 0.5), saturn_storms=u(r, *storms))


def perseus(v, r, level=(0.3, 0.6)):
    """The Perseus groan (Sky.h): its pressure waves, its bend."""
    v.update(perseus=u(r, *level), perseus_swell=lg(r, 10, 50), perseus_bend=u(r, 0.2, 0.7))


def kepler(v, r, level=(0.25, 0.5), flares=(0.2, 3.0)):
    """A star's light curve (Sky.h): its transits, their depth, its flares."""
    v.update(kepler=u(r, *level), kepler_transit=lg(r, 15, 90), kepler_depth=u(r, 0.3, 0.8),
             kepler_flares=lg(r, *flares))


def plasma(v, r, level=(0.25, 0.5), events=(0.2, 2.0)):
    """The interstellar plasma's hum (Sky.h): its width, its shocks."""
    v.update(plasma=u(r, *level), plasma_width=u(r, 0.1, 0.6), plasma_events=lg(r, *events))


def sky(v, gname, r):
    """The groups of space (02.12.2026): their sounds of space, on a stream of their own (the other groups draw
    nothing here, so the bank before stays as it was)."""
    if gname == "Saturn Radio":
        saturn(v, r)
    elif gname == "Perseus Deep":
        perseus(v, r)
    elif gname == "Starlight":
        kepler(v, r)
    elif gname == "Interstellar Plasma":
        plasma(v, r)
    elif gname == "Ice Moons":
        if r.random() < 0.5:
            plasma(v, r, level=(0.2, 0.4), events=(0.1, 0.6))
        if r.random() < 0.4 or "plasma" not in v:
            saturn(v, r, level=(0.2, 0.4), rate=(1, 6))
    elif gname == "Solar Wind":
        plasma(v, r, level=(0.25, 0.45), events=(0.8, 3.0))
        if r.random() < 0.3:
            saturn(v, r, level=(0.15, 0.3), rate=(2, 10))
    elif gname == "Starships":
        plasma(v, r, level=(0.15, 0.3), events=(0.1, 0.5))
        if r.random() < 0.4:
            kepler(v, r, level=(0.15, 0.3), flares=(0.1, 1.0))
    elif gname == "Cosmic Dawn":
        kepler(v, r, level=(0.2, 0.4))
        if r.random() < 0.3:
            perseus(v, r, level=(0.2, 0.35))


def preset(group, gi, arch, ai, mi=0):
    gname, palettes, field, nouns = group
    word, values = arch
    base = "%s %s" % (word, nouns[ai % len(nouns)])
    name = (MOODS[mi] + " " + base) if mi else base
    if field is None:
        field = palettes[ai % len(palettes)] in FIELD_PALETTES
    r = rng_for(gname + "/" + base)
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
        auto=1, auto_mode=1 if r.random() < 0.4 else 0, auto_notes=r.choice([3, 3, 4, 4, 5]),
        auto_rate=r.random(), auto_low=r.choice([31, 33, 34, 36]), auto_high=r.choice([79, 81, 84, 86]),
        consonance=r.uniform(0.7, 0.9), wander=r.uniform(0.1, 0.3),
        scale=r.choice(SCALES), root=r.randrange(12),
        distance=r.uniform(0.3, 0.55), hall_size=r.uniform(1.2, 2.2), hall_decay=r.uniform(5, 12),
        hall_damp=r.uniform(0.3, 0.6), hall_send=r.uniform(0.1, 0.3), echo=r.uniform(0.12, 0.28),
        echo_time=r.uniform(0.5, 1.6), echo_feedback=r.uniform(0.4, 0.62), master=0.0)
    if field:   # recordings: little transposition, the noise they are
        v.update(harmony=r.uniform(0.25, 0.5), shift=r.choice([0, 1, 2, 3]), register=0.0,
                 noise=r.uniform(0.45, 0.75), octaves=0.0, detune=r.uniform(0, 5))
    # the floor and the mix (12.11.2026): their own dice, so the values above stay as they were
    m = rng_for("mix/" + gname + "/" + base)
    v.update(calm=m.uniform(0.5, 0.8), floor=1.0, ground=0.5, ground_length=m.uniform(1.2, 2.4), sub=0.3,
             sub_tone=m.uniform(0.0, 0.3), near_mix=m.uniform(0.05, 0.2), near_decay=m.uniform(0.8, 2.5),
             early=m.uniform(0.05, 0.25), far_lowcut=m.uniform(120, 200), diffuse=m.uniform(0.3, 0.7),
             unmask=m.uniform(0.2, 0.5), loop_mix=0.0, loop_time=m.uniform(6, 14), loop_feedback=m.uniform(0.6, 0.9),
             loop_tone=m.uniform(1500, 5000), loop_to_far=m.uniform(0.3, 0.6), bass_mono=m.uniform(40, 60),
             stereo_width=m.uniform(0.9, 1.3), image=1.0, balance=1.0)
    if m.random() < 0.3:
        v["loop_mix"] = m.uniform(0.15, 0.35)
    if word == "Deep":
        v["ground_length"] = m.uniform(2.0, 3.5)
    space(v, word, rng_for("space/" + gname + "/" + base))
    conductor(v, word, rng_for("brain/" + gname + "/" + base))
    for k, x in values.items():
        v[k] = draw(r, x)
    if field and word in ("Choir", "Mosaic", "Canticle"):
        v["shift"] = min(v["shift"], 4)
    if field and word not in ("Mosaic", "Dust", "Haze", "Mist", "Veil", "Murmur"):
        # a recording lives by its course (gusts, waves, showers): the grains read on in it rather than scatter
        v["coherence"] = max(v["coherence"], r.uniform(0.7, 0.95))
        v["scan"] = r.uniform(0.5, 1.0)
        v["length"] = max(v["length"], r.uniform(0.25, 0.6))
        v["density"] = min(v["density"], r.uniform(25, 60))
    # the resonators on the chord: what makes noise tonal and moves it with the harmony
    if field:
        v["resonance"] = r.uniform(0.35, 0.75)
    elif word in ("Haze", "Dust"):
        v["resonance"] = r.uniform(0.2, 0.45)
    else:
        v["resonance"] = r.uniform(0.1, 0.35) if r.random() < 0.3 else 0.0
    v["ring"] = r.uniform(0.3, 0.8)
    if word in ("Bloom", "Halo", "Aurora"):   # their own resonance (drawn above with the archetype)
        v["resonance"] = draw(rng_for("res/" + gname + "/" + base), values["resonance"])
    if "ring" in values:
        v["ring"] = draw(rng_for("ring/" + gname + "/" + base), values["ring"])
    # the modulators: slow, so that the sound changes over minutes as well as seconds
    v.update(lfo1_shape=0, lfo1_rate=draw(r, (0.004, 0.02)), lfo2_shape=1, lfo2_rate=draw(r, (0.01, 0.05)),
             lfo3_shape=5, lfo3_rate=draw(r, (0.02, 0.12)), lfo4_shape=r.choice([5, 6]),
             lfo4_rate=draw(r, (0.008, 0.04)), env1_shape=r.choice([0, 2, 4, 5]), env1_rate=r.uniform(0.05, 0.25),
             env2_shape=r.choice([0, 1, 3]), env2_rate=r.uniform(0.1, 0.5), macro1=0.0, macro2=0.0, macro3=0.0,
             macro4=0.0, chaos_period=r.uniform(60, 300), coupling=r.uniform(0.1, 0.6), chord_fade=r.uniform(4, 15))
    f = rng_for("fields/" + gname + "/" + base)
    v.update(lfo5_shape=f.choice([0, 1, 5]), lfo5_rate=draw(f, (0.003, 0.015)), lfo6_shape=f.choice([1, 5, 6]),
             lfo6_rate=draw(f, (0.006, 0.03)), lfo7_shape=5, lfo7_rate=draw(f, (0.015, 0.08)), lfo8_shape=f.choice([0, 6]),
             lfo8_rate=draw(f, (0.002, 0.01)), env3_shape=f.choice([0, 2, 4]), env3_rate=f.uniform(0.03, 0.15),
             env4_shape=f.choice([1, 3, 5]), env4_rate=f.uniform(0.05, 0.3), env5_shape=f.choice([0, 4, 6]),
             env5_rate=f.uniform(0.02, 0.1), env6_shape=f.choice([2, 5, 7]), env6_rate=f.uniform(0.02, 0.08),
             lenia_rate=draw(f, (1.0, 8.0)), lenia_growth=f.uniform(0.13, 0.17), reservoir_chaos=f.uniform(0.9, 1.05),
             reservoir_memory=draw(f, (2.0, 12.0)), reservoir_input=f.uniform(0.5, 1.0),
             risset_rate=draw(f, (0.25, 1.0)), risset_time=draw(f, (40.0, 160.0)), risset_way=0 if f.random() < 0.8 else 1)
    for k in ("loop_mix", "loop_feedback"):   # the Loom's own loop (drawn above with the archetype)
        if k in values:
            v[k] = draw(rng_for("loop/" + gname + "/" + base), values[k])
    if mi:
        mood(v, mi, rng_for("mood/" + gname + "/" + name))
        mood_space(v, mi, rng_for("moodspace/" + gname + "/" + name))
    # Phase 7.1 (18.11.2026): the presence at the source -- every preset asks for darker units (Brightness 0.05-0.09
    # lower, its own dice) and holds to it (Focus at least 0.5); in the cause probe 0.1 of Brightness took the presence
    # 1-3 dB down, more than the tamer, Calm, the drops or the octaves did (0.08-0.12 left the set 1 dB under Rich)
    s = rng_for("bright71/" + gname + "/" + name)
    v["bright"] = max(0.0, v["bright"] - s.uniform(0.05, 0.09))
    v["focus"] = max(0.5, v["focus"])
    # Phase 7.2 (19.11.2026): the chord mask holds the far plane to the chord -- the tonal presets firmly, the noise ones
    # (a field palette or Dust, as the audit counts them) only tinted, so their weather stays weather; the voices play
    # their own note (the chord's share scaled into 0 .. 0.35, so the archetypes keep their order), the octaves double
    # less (0.4 at most)
    t = rng_for("mask72/" + gname + "/" + name)
    v["chord_mask"] = t.uniform(0.15, 0.35) if (field or word == "Dust") else t.uniform(0.5, 0.8)
    v["chord"] = 0.35 * v["chord"]
    v["octaves"] = min(v["octaves"], 0.4)
    # Phase 7.3 (19.11.2026): wide lows and a far plane that is far -- Bass Mono 40 - 60 Hz (90 - 150 before), the hall's
    # pre-delay 40 - 90 ms (20 - 110), the background wide (Far Width 1.05 - 1.3) where a mood did not set it (Far keeps
    # its narrower one, Wide its own)
    if "far_width" not in v:
        v["far_width"] = rng_for("planes73/" + gname + "/" + name).uniform(1.05, 1.3)
    # Depth (the planes, Phase 7.3): the tonal voices stand near and far, 0.5 - 0.75; a field palette, Dust or a noisy
    # texture (0.45 and more) hardly, 0.1 - 0.3 -- a near voice of rain stood dry in front (Rain River's and Night Burst
    # Cyclone's presence 5-6 dB up, a hundred ticks a minute more)
    d = rng_for("depth73/" + gname + "/" + name)
    v["planes"] = d.uniform(0.1, 0.3) if (field or word == "Dust" or v["noise"] >= 0.45) else d.uniform(0.5, 0.75)
    # Phase 7.5 (19.11.2026): the conductors as Noctuary's and Empyrean's -- the root may move after 40 - 120 s (Root
    # Every; Noctuary's Sleep Concert after Rich 40 - 80, four minutes fixed before), and in two fifths of the tonal
    # presets a second conductor in the background on the far plane: an octave under, a fifth or an octave over, one to
    # three notes, its events three to six times as far apart as the first one's
    c = rng_for("brain75/" + gname + "/" + name)
    v["brain_root_every"] = c.uniform(40.0, 120.0)
    if not (field or word == "Dust" or v["noise"] >= 0.45) and c.random() < 0.4:
        v["brain2_on"] = 1
        v["brain2_interval"] = c.choice([-12, -12, 7, 12])
        v["brain2_notes"] = c.choice([1, 2, 2, 3])
        v["brain2_rate"] = min(300.0, v["auto_rate"] * c.uniform(3.0, 6.0))
    figure_rule(v, word, palettes[ai % len(palettes)], field, mi, rng_for("figures75/" + gname + "/" + name))
    # ... and out again (25.11.2026, as in Empyrean). Rene: "Die Near-Melodien im Eno-Style klingen furchtbar ... der
    # reine Klang ist viel zu langweilig und passt nicht zum Rest, zum anderen aber auch die Melodie an fuer sich. Das
    # sollten wir weglassen, wenn wir es nicht substantiell verbessern koennen." The rule keeps its own stream.
    for k in [k for k in v if k.startswith("figure")]:
        v.pop(k)
    # 29.11.2026: the near events where they fit (near_layer.py: its own stream, from the name alone)
    near_layer.near(v, name, gname + "/" + MOOD_TITLES[mi])
    sky(v, gname, rng_for("sky/" + gname + "/" + name))   # the groups of space (02.12.2026)
    # Phase 7.3, session two: the slow form -- Env 6 one swell over 90 - 240 s (Swell: 8 shape seconds a round), the
    # rows in mod_text; its octave rows, where a preset drew Env 6 for them, swell along
    v["env6_shape"] = 0
    v["env6_rate"] = 8.0 / rng_for("form73/" + gname + "/" + name).uniform(90.0, 240.0)
    # the holds follow a conductor an archetype or a mood slowed (Lull, Slow, Night): a hold shorter than the gap
    # between events thins the cluster to a voice (Pulse Harp, 12.11.2026)
    v["brain_hold_min"] = min(600.0, max(v["brain_hold_min"], 1.5 * v["auto_rate"]))
    v["brain_hold_max"] = min(1200.0, max(v["brain_hold_max"], 4.0 * v["auto_rate"]))
    return name, gname + "/" + MOOD_TITLES[mi], v, field


# The matrix's pool: target -> (depth range on the normalised axis, the sources that suit it). Density's axis is
# steep (skew 0.18: +0.03 is about twice the grains), hence its small depths.
MOTION = {
    "bright": ((0.10, 0.25), ["lfo1", "lfo2", "random", "lorenz_x", "kura1", "env1", "lenia1", "reservoir1", "centroid"]),
    "noise": ((0.08, 0.20), ["lfo2", "rossler_x", "random", "kura2", "lorenz_y", "lenia2", "reservoir2", "flux"]),
    "density": ((0.02, 0.05), ["lfo3", "env1", "kura3", "rossler_z", "random", "env2", "risset", "reservoir3", "env4"]),
    "length": ((0.06, 0.15), ["lfo4", "kura4", "env2", "lorenz_z", "random", "lfo6", "lenia3"]),
    "coherence": ((0.15, 0.35), ["rossler_x", "lfo1", "kura1", "random", "reservoir4", "lfo5"]),
    "scan": ((0.05, 0.15), ["kura2", "lfo3", "lorenz_x", "lfo7"]),
    "spray": ((0.10, 0.25), ["lfo3", "kura3", "env1", "beat", "flux"]),
    "swarm": ((0.15, 0.35), ["kura4", "lfo2", "env2", "lorenz_y", "lenia4", "env3"]),
    "width": ((0.10, 0.25), ["lfo4", "kura1", "random", "lfo8", "distance"]),
    "distance": ((0.10, 0.25), ["lfo2", "rossler_z", "env1", "kura2", "lfo5", "env5"]),
    "detune": ((0.10, 0.20), ["lfo3", "lorenz_z", "random", "beat", "roughness"]),
    "shape": ((0.10, 0.30), ["lfo4", "kura3", "env2", "lfo6"]),
    "chord": ((0.10, 0.25), ["lfo1", "kura4", "random", "lenia2", "random_note"]),
    "variety": ((0.10, 0.20), ["lfo2", "rossler_y", "random", "reservoir1", "voice_env"]),
    "octaves": ((0.10, 0.20), ["lfo4", "kura2", "env1", "lfo8", "env6"]),
    "hall_send": ((0.10, 0.20), ["lfo1", "loudness", "env2", "lenia3", "lfo7"]),
    "echo": ((0.10, 0.20), ["lfo3", "kura1", "heard_bright", "drop", "reservoir2"]),
    "resonance": ((0.10, 0.30), ["lfo2", "rossler_x", "kura3", "env1", "roughness", "lenia4"]),
    "ring": ((0.10, 0.20), ["lfo4", "random", "kura4", "lfo6"]),
    # the mix moves too (13.11.2026): the blur, the room, the hall's tail, the envelopment, the ensemble
    "blur": ((0.10, 0.25), ["lfo5", "reservoir3", "env3", "lenia1", "flux"]),
    "room": ((0.08, 0.20), ["lfo6", "lenia2", "env5", "kura2"]),
    "hall_tail_cut": ((0.06, 0.15), ["lfo7", "reservoir4", "centroid", "lenia3"]),
    "envelop": ((0.10, 0.25), ["lfo8", "kura3", "env4"]),
    "ens_depth": ((0.10, 0.25), ["lfo5", "risset", "lenia4", "beat"]),
}
# 12.11.2026: the user heard the dense textures (Dust, Haze, Choir) as still too static; every depth up by a third
MOTION = {t: ((lo * 1.3, hi * 1.3), s) for t, ((lo, hi), s) in MOTION.items()}
# what the dense ones get besides: a brightness sweep and a near-far drift within a minute, a slow swell of the level
DENSE = {"Dust", "Haze", "Choir", "Swarm", "Cloud", "Veil", "Murmur", "Mist", "Aurora"}
DENSE_ROWS = [("lfo3", "bright", (0.25, 0.35)), ("kura2", "distance", (0.2, 0.35)), ("lfo1", "master", (0.06, 0.09))]
# always some of these: brightness and density move in every preset, the drops follow the chord changes
FIRST = ["bright", "density"]
# for the hands: the macros and the wheel (still at 0, nothing moves until they are turned)
HANDS = ["macro1>density:0.05", "macro2>bright:0.3", "macro3>resonance:0.6", "macro4>coherence:0.6",
         "macro5>blur:0.6", "macro6>room:0.5", "macro7>echo:0.5", "macro8>fb_bus:0.25", "wheel>spray:0.3"]


def mod_text(name, gname, word, field, v):
    """The preset's matrix: two or three moving dimensions it always has, four to six more drawn from the pool, the
    drops on the chord's changes, and the hands' rows."""
    r = rng_for("mod/" + gname + "/" + name)
    targets = list(FIRST)
    pool = [t for t in MOTION if t not in targets]
    if field:
        targets.append("noise")   # recordings: the noise moves, not only the light
    if v.get("resonance", 0.0) <= 0.0:
        pool = [t for t in pool if t not in ("resonance", "ring")]
    r.shuffle(pool)
    targets += [t for t in pool if t not in targets][:r.randint(7, 11)]
    rows = []
    for t in targets:
        (lo, hi), sources = MOTION[t]
        src = r.choice(sources)
        depth = r.uniform(lo, hi) * r.choice([-1, 1])
        via = ""
        if r.random() < 0.2:
            via = "*" + r.choice(["env1", "env2", "kura4", "lfo2"])
        rows.append("%s>%s:%.3g%s" % (src, t, depth, via))
    if word in DENSE:   # in place of the last drawn rows, so the hands keep theirs
        rows = rows[:max(len(FIRST), len(rows) - len(DENSE_ROWS))]
        for src, t, (lo, hi) in DENSE_ROWS:
            rows.append("%s>%s:%.3g" % (src, t, r.uniform(lo, hi) * (1 if t == "master" else r.choice([-1, 1]))))
    # Phase 7.3, session two: the form -- one swell on Env 6 (preset() sets its period), together: the level +3 .. +6
    # dB, the hall's send and lightly the brightness (today's lfo1>master rows stay as the small breath). Not the
    # density: more grains tipped the balance at every crest (Choir Psalm's presence +1.4 dB, its sub -3.2) and added
    # no range; the brightness halved (0.03 - 0.06 took the presence up 0.4 - 0.9 dB)
    f = rng_for("formrows73/" + gname + "/" + name)
    rows += ["env6>master:%.3g" % (f.uniform(3.0, 6.0) / 36.0), "env6>hall_send:%.3g" % f.uniform(0.05, 0.10),
             "env6>bright:%.3g" % f.uniform(0.015, 0.03)]
    rows.append("chord>drops:%.3g" % r.uniform(0.2, 0.45))
    rows += HANDS
    return ";".join(rows[:32])


def param_defaults():
    """Every parameter's default, read from Core/src/Params.cpp's table."""
    import re
    text = open(os.path.join(ROOT, "Core", "src", "Params.cpp"), encoding="utf-8").read()
    out = {}
    for m in re.finditer(r'\b([FICT])\( P::\w+, "(\w+)", "[^"]*", "[^"]*", ([^)]*)\)', text):
        kind, key, rest = m.group(1), m.group(2), [s.strip() for s in m.group(3).split(",")]
        num = lambda s: float(s.rstrip("f"))
        out[key] = num(rest[2]) if kind in "FI" else num(rest[0]) if kind == "T" else num(rest[2])
    return out


DEFAULTS = None


def fmt(v):
    global DEFAULTS
    if DEFAULTS is None:
        DEFAULTS = param_defaults()
    parts = []
    for k, x in v.items():
        assert k in DEFAULTS, k
        if abs(float(x) - DEFAULTS[k]) <= 1e-6 * max(1.0, abs(DEFAULTS[k])):
            continue
        if isinstance(x, float):
            parts.append("%s=%s" % (k, "%.5g" % x))
        else:
            parts.append("%s=%d" % (k, x))
    return ";".join(parts)


def shown(name):
    """The name the bank shows (02.12.2026, Rene: "Ja, bitte umbenennen"): the mood Deep on the archetype Deep made
    "Deep Deep Chime"; it is "Deepest Chime". Only the shown name -- the dice keep reading the old one, so not one value
    of the 54 presets moved and their measurements stay theirs."""
    return "Deepest " + name[len("Deep Deep "):] if name.startswith("Deep Deep ") else name


def build(first=0):
    """The bank in its order: (name, "Group/Mood", values, matrix text) per preset -- every group's moods in a row,
    every mood's thirty-two archetypes in a row (from the group `first` on)."""
    out, names = [], set()
    for gi, g in enumerate(GROUPS):
        if gi < first:
            continue
        for mi in range(len(MOODS)):
            for ai, a in enumerate(ARCHETYPES):
                name, gname, v, field = preset(g, gi, a, ai, mi)
                assert name not in names, name
                names.add(name)
                out.append((shown(name), gname, v, mod_text(name, g[0], a[0], field, v)))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--levels", help="JSON of name -> loudest 3 s LUFS, or [LUFS, ...] (zodi_render --measure-bank)")
    ap.add_argument("--target", type=float, default=PLAYED_LUFS)
    ap.add_argument("--space", action="store_true",
                    help="write only the groups of space (02.12.2026) into the bank as it is: their rows replaced or "
                         "added, every other row left as it stands (the bank was patched in place by rich_pace.py and "
                         "near_layer.py; regenerating all of it would move holds and levels)")
    args = ap.parse_args()
    levels = {}
    if args.levels:
        for path in args.levels.split(","):   # several files: the later ones win
            with open(path, encoding="utf-8") as f:
                levels.update(json.load(f))
    rows, names = [], set()
    for name, gname, v, mod in build(FIRST_SKY_GROUP if args.space else 0):
        names.add(name)
        lv = levels.get(name)
        if isinstance(lv, list):
            lv = lv[0]
        if lv is not None and lv > -80:
            v["master"] = max(-24.0, min(12.0, args.target - lv))
        rich_pace.paced(v)   # the conductor at Rich's pace (29.11.2026, rich_pace.py)
        rows.append('    { "%s", "%s", "%s", "%s" },' % (name, gname, fmt(v), mod))
    if args.space:
        with open(OUT, encoding="utf-8") as f:
            old = [line.rstrip("\n") for line in f if line.startswith('    { "')]
        mine = {row.split('"')[1]: row for row in rows}
        kept = [line for line in old if line.split('"')[1] not in mine]
        all_names = [line.split('"')[1] for line in kept] + list(mine)
        assert len(set(all_names)) == len(all_names), "preset names repeat"
        rows = kept + list(mine.values())
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write("// Zodiacal's factory bank: written by Tools/presets/make_presets.py -- do not edit.\n\n")
        f.write("/** @brief The factory presets: name, group, values and modulation matrix as text. */\n")
        f.write("constexpr FactoryPreset FactoryPresets[] = {\n" + "\n".join(rows) + "\n};\n")
        f.write("constexpr int NumFactoryPresets = %d;   ///< entries of FactoryPresets\n" % len(rows))
    print("%d presets -> %s (%d levelled, %.1f MB)" % (len(rows), OUT, sum(1 for n in names if n in levels),
                                                    os.path.getsize(OUT) / 1e6))


if __name__ == "__main__":
    main()
