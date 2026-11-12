"""Writes Core/src/Catalog.inc: Noctuary's sample library as Zodiacal sees it.

Zodiacal plays grains of Noctuary's clips (the tonal Textures and the FieldRecordings, 12.11.2026). What a clip is --
its category, world, gesture, harmony, the note it was made at and what clip_tonality.py measured -- comes from
Noctuary's own catalogue (AmbientSynth/Tools/library/clip_catalog.py), which also says which clips are kept out (a
hole, an offset, a clicking seam); those never reach the table.

    python Tools/corpus/make_catalog.py [--noctuary G:/Tools/VRAudio/AmbientSynth]

The audio is not part of this repository: the instrument finds it where Noctuary's installer put it (Corpus.cpp).
"""
import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
OUT = os.path.join(ROOT, "Core", "src", "Catalog.inc")


def c_string(s):
    """A C string literal of s."""
    return '"' + s.replace("\\", "/").replace('"', '\\"') + '"'


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--noctuary", default=os.path.normpath(os.path.join(ROOT, "..", "AmbientSynth")))
    args = ap.parse_args()
    sys.path.insert(0, os.path.join(args.noctuary, "Tools", "library"))
    import clip_catalog  # noqa: E402  (Noctuary's)

    clips = [c for c in clip_catalog.clips() if not c["unusable"] and c["measure"]]
    clips.sort(key=lambda c: c["rel"])
    cats, worlds, gestures, harmonies = [], [], [], []

    def index(table, value):
        value = value or "-"
        if value not in table:
            table.append(value)
        return table.index(value)

    # categories first in a stable order: textures, then field recordings
    for c in clips:
        name = c["category"] if c["kind"] == "texture" else "fr-" + c["category"]
        c["_cat"] = name
    for name in sorted({c["_cat"] for c in clips if c["kind"] == "texture"}) + \
            sorted({c["_cat"] for c in clips if c["kind"] == "field"}):
        index(cats, name)

    rows = []
    for c in clips:
        m = c["measure"]
        midi = c["midi"] if c["midi"] is not None else -1
        rows.append("    { %s, %d, %d, %d, %d, %d, %d, %.2ff, %.1ff, %.5ff, %.4ff }," % (
            c_string(c["rel"]), 0 if c["kind"] == "texture" else 1, index(cats, c["_cat"]),
            index(worlds, c["world"]), index(gestures, c["gesture"]), index(harmonies, c["harmony"]), midi,
            m.get("rms_db", -30.0), m.get("centroid", 1000.0), m.get("flat", 0.0), m.get("harm", 0.0)))

    def table(name, values):
        return "/** @brief The names of the %s. */\nconstexpr const char *%s[] = {\n%s\n};\nconstexpr int %s = %d;   ///< entries of %s\n" % (
            name[7:].lower(), name, "\n".join("    %s," % c_string(v) for v in values), "Num" + name, len(values), name)

    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write("// Noctuary's sample library as Zodiacal sees it: written by Tools/corpus/make_catalog.py from\n"
                "// AmbientSynth/Tools/library/clip_catalog.py -- do not edit. Clips the catalogue keeps out are not here.\n\n")
        f.write(table("CatalogCategories", cats) + "\n")
        f.write(table("CatalogWorlds", worlds) + "\n")
        f.write(table("CatalogGestures", gestures) + "\n")
        f.write(table("CatalogHarmonies", harmonies) + "\n")
        f.write("/** @brief Every usable clip: path in the library, kind (0 texture, 1 field), category, world, gesture,\n"
                " *         harmony, MIDI note made at (-1 none), and clip_tonality.py's RMS dB, centroid Hz, flatness,\n"
                " *         harmonicity. */\n")
        f.write("constexpr CatalogClip CatalogClips[] = {\n" + "\n".join(rows) + "\n};\n")
        f.write("constexpr int NumCatalogClips = %d;   ///< entries of CatalogClips\n" % len(rows))
    print("%d clips, %d categories, %d worlds, %d gestures, %d harmonies -> %s" % (
        len(rows), len(cats), len(worlds), len(gestures), len(harmonies), OUT))
    print("worlds:", worlds)
    print("gestures:", gestures)
    print("harmonies:", harmonies)


if __name__ == "__main__":
    main()
