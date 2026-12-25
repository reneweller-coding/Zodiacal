"""The user manual, built out of the program itself (after Empyrean's Tools/manual/make_manual.py).

    python Tools/manual/make_shots.py EXE                  -> docs/screenshots/page-<page>.png
    python Tools/manual/make_manual.py [--render EXE]      -> docs/manual/Zodiacal-Manual.html (and .pdf)

Nothing is written twice. The prose is the help's, Plugin/Resources/chapters.txt; a knob's sentence is its tooltip's,
Core/src/Help.cpp, and comes with its range and default out of `zodi_render --dump-params`. Each box of the parameter
table (Core/src/Params.cpp) is printed under the chapter that names it in its heading's third field. A box no chapter
names is a hole, and the manual is not printed until it is placed (--allow-holes prints anyway). The rows of the eight
LFOs, six envelopes and eight macros are alike and stand there once.

The PDF is printed by Edge or Chrome in headless mode; without a browser the HTML is still written and prints by hand.
"""
import argparse
import html
import json
import os
import re
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
SHOTS = os.path.join(ROOT, "docs", "screenshots")
PRODUCT = "Zodiacal"

CSS = """
@page { size: A4; margin: 17mm 15mm 15mm 15mm; }
body { font: 10.5pt/1.55 "Segoe UI", "Helvetica Neue", Arial, sans-serif; color: #15171c; background: #fff; margin: 0 auto; max-width: 190mm; }
h1 { font-size: 26pt; margin: 0 0 2mm 0; letter-spacing: 1.5pt; color: #8a5a1c; }
h2 { font-size: 16pt; margin: 0 0 3mm 0; padding-bottom: 2mm; border-bottom: 1px solid #e0d6c6; color: #8a5a1c; }
h3 { font-size: 10.5pt; margin: 5mm 0 1mm 0; color: #4b5a7a; letter-spacing: 0.6pt; text-transform: uppercase; break-after: avoid; }
p { margin: 0 0 3.2mm 0; }
pre { font: 9pt/1.45 Consolas, monospace; background: #f6f2ea; padding: 2.5mm 4mm; margin: 0 0 3.2mm 0; border-radius: 3px; }
.cover { page-break-after: always; text-align: center; padding-top: 22mm; }
.cover img.logo { width: 34mm; border: none; margin: 0 auto 6mm auto; display: block; }
.cover p { text-align: center; }
.cover img.front { width: 100%; margin-top: 10mm; border: 1px solid #e0d6c6; border-radius: 3px; }
.sub { color: #555b66; font-size: 12pt; margin: 0; }
.facts { margin-top: 7mm; color: #555b66; font-size: 9.5pt; }
.toc { page-break-after: always; }
.toc li { margin: 1.2mm 0; }
.toc a { color: inherit; text-decoration: none; }
.chapter { page-break-before: always; }
.shot { width: auto; max-width: 100%; max-height: 240mm; display: block; margin: 2mm auto 4mm auto; border: 1px solid #e0d6c6; border-radius: 3px; }
table { border-collapse: collapse; width: 100%; font-size: 9pt; line-height: 1.4; margin: 2mm 0 5mm 0; }
th { text-align: left; color: #555b66; font-weight: 600; border-bottom: 1px solid #bfb39d; padding: 1mm 1.5mm; }
td { border-bottom: 1px solid #eee7da; padding: 1mm 1.5mm; vertical-align: top; }
tr { break-inside: avoid; }
thead { display: table-header-group; break-inside: avoid; }
tbody tr:first-child { break-before: avoid; }
.whole { break-inside: avoid; }
td.name { width: 27mm; font-weight: 600; }
td.range { width: 36mm; color: #555b66; }
"""

# The families whose members are alike: the key's beginning -> how many there are (Core/src/Params.cpp).
FAMILIES = {"lfo": 8, "env": 6, "macro": 8}
# The longest box a page break may not go through, in rows.
WHOLE = 10

APPENDIX_MIDI = [
    ("Notes", "play beside the conductor; velocity changes the level as Velocity says and is a source of the matrix"),
    ("Pitch wheel", "bends the played notes, as far as Bend Range says"),
    ("Controller 1 (modulation wheel)", "a source of the matrix"),
    ("Channel or key pressure", "a source of the matrix; Press Level, Press Bright and Press Near say what it does to a played note"),
    ("Controller 74 (slide)", "the filter's cutoff, as far as Slide Filter says"),
    ("All notes off (123)", "every played note is released"),
    ("All sound off (120)", "everything silent at once, as the panic"),
    ("Every knob", "is a parameter of the host: automate it, or bind a controller to it there"),
]

APPENDIX_NEEDS = [
    ("Graphics card", "NVIDIA GeForce RTX 20 or newer with a current driver; the grains are chosen and played there, and "
                      "without one the instrument is silent and says so"),
    ("Recordings", "Noctuary's full sample library, about 100 GB, free (the chapter \"The library and the card\")"),
    ("System", "Windows 10 or 11, 64-bit, a processor with AVX2"),
    ("Formats", "standalone program and VST3 plug-in; Zodiacal Journeys, which renders journeys into WAV, FLAC, Ogg Vorbis "
                "or MP3; the renderer zodi_render for the command line"),
]


def version():
    """The version from the project() line of CMakeLists.txt, the one source of truth."""
    text = open(os.path.join(ROOT, "CMakeLists.txt"), encoding="utf-8").read()
    m = re.search(r"project\(\s*\w+\s+VERSION\s+([0-9.]+)", text)
    return m.group(1) if m else "?"


def chapters():
    """The help's chapters: [{title, pages: [tab], boxes: [box of the parameter table], parts: [("p" | "pre" | "picture",
    text)]}]."""
    out, kind, text = [], None, []

    def flush():
        """Closes the paragraph being read."""
        nonlocal kind, text
        if out and kind:
            out[-1]["parts"].append((kind, "\n".join(text) if kind == "pre" else " ".join(text)))
        kind, text = None, []

    for line in open(os.path.join(ROOT, "Plugin", "Resources", "chapters.txt"), encoding="utf-8").read().splitlines():
        head = re.match(r"^==\s*(.*?)\s*\|\s*(.*?)\s*\|\s*(.*?)\s*==\s*$", line)
        picture = re.match(r"^\[(.+)\]\s*$", line)
        if head:
            flush()
            split = lambda s: [x.strip() for x in s.split(",") if x.strip()]
            out.append({"title": head.group(1), "pages": split(head.group(2)), "boxes": split(head.group(3)), "parts": []})
        elif line.startswith("#"):
            continue
        elif picture:
            flush()
            out[-1]["parts"].append(("picture", picture.group(1)))
        elif not line.strip():
            flush()
        else:
            now = "pre" if line.startswith("    ") else "p"
            if kind not in (None, now):
                flush()
            kind = now
            text.append(line[4:] if now == "pre" else line.strip())
    flush()
    return out


def pages():
    """The panel's pages: the names its tabs are made with (Plugin/PluginEditor.cpp)."""
    text = open(os.path.join(ROOT, "Plugin", "PluginEditor.cpp"), encoding="utf-8").read()
    order = text[text.index("> order = {"):]
    order = order[:order.index("};")]
    return {n for group in re.findall(r"\{ \"[^\"]+\", \{(.*?)\}", order) for n in re.findall(r'"([^"]+)"', group)}


def number(x):
    """A number as a table shows it: short, a large whole one written out."""
    return "%d" % x if abs(x) >= 1000 and x == int(x) else "%.4g" % x


def prose(s):
    """A text as HTML, the sources' " -- " as a dash."""
    return re.sub(r"(?<=\s)--(?=[\s,.;:)])", "\u2013", html.escape(s))


def range_text(p):
    """A parameter's range and default: its choices, on / off, or min .. max with the unit."""
    unit = (" " + p["unit"]) if p["unit"] else ""
    if p["kind"] == "choice":
        i = int(round(p["default"]))
        names = p["choices"]
        shown = ", ".join(names) if len(names) <= 14 else "%d of them" % len(names)
        return "%s; at first %s" % (shown, names[i] if 0 <= i < len(names) else i)
    if p["kind"] == "switch":
        return "off / on; at first " + ("on" if p["default"] >= 0.5 else "off")
    return "%s .. %s%s; at first %s" % (number(p["min"]), number(p["max"]), unit, number(p["default"]))


def rows(params):
    """A box's parameters as table rows, a family's members once ("LFO 1 .. 8", their number an N in the sentences)."""
    out = []
    for p in params:
        m = re.match(r"^(%s)(\d)(.*)$" % "|".join(FAMILIES), p["key"])
        name, text = p["name"], p["help"]
        if m:
            if m.group(2) != "1":
                continue
            of = {"lfo": "LFO", "env": "nvelope", "macro": "Macro"}[m.group(1)]   # Envelope, envelope
            name = re.sub(r"\b1\b", "1 .. %d" % FAMILIES[m.group(1)], name)
            text = text.replace(of + " 1", of + " N")
        out.append("<tr><td class='name'>%s</td><td class='range'>%s</td><td>%s</td></tr>"
                   % (html.escape(name), html.escape(range_text(p)), prose(text)))
    return "".join(out)


def table(box, params):
    """One box's parameters as a table: a small one stays on one page, a long one repeats its head on the next."""
    body = rows(params)
    return ("<div%s><h3>%s</h3><table><thead><tr><th>Knob</th><th>Range</th><th>What it does</th></tr></thead><tbody>%s"
            "</tbody></table></div>" % (" class='whole'" if body.count("<tr>") <= WHOLE else "", html.escape(box), body))


def bank():
    """The factory bank's corners and how many presets each has, and the moods, out of Core/src/Presets.inc."""
    corners, moods = {}, []
    for name, group in re.findall(r'^\s*\{ "([^"]+)", "([^"]+)",', open(os.path.join(ROOT, "Core", "src", "Presets.inc"), encoding="utf-8").read(), re.M):
        corner, _, mood = group.partition("/")
        corners.setdefault(corner, []).append(name)
        if mood not in moods:
            moods.append(mood)
    return corners, moods


def find_browser():
    """Edge or Chrome, for the PDF."""
    for p in [r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe", r"C:\Program Files\Microsoft\Edge\Application\msedge.exe",
              r"C:\Program Files\Google\Chrome\Application\chrome.exe", r"C:\Program Files (x86)\Google\Chrome\Application\chrome.exe"]:
        if os.path.exists(p):
            return p
    return None


def print_pdf(source, pdf):
    """Prints the HTML into a PDF. The old one goes first, so that a PDF there is this one; the browser gets a profile of
    its own, or it hands the job to one already running and returns without a file; it is waited for until the file's
    size holds, for it returns before its child has written it (Empyrean's and Totality's lessons)."""
    browser = find_browser()
    if browser is None:
        print("no Edge or Chrome: the HTML prints by hand")
        return
    if os.path.exists(pdf):
        os.remove(pdf)
    with tempfile.TemporaryDirectory(prefix="granular_manual_", ignore_cleanup_errors=True) as profile:
        subprocess.run([browser, "--headless=new", "--disable-gpu", "--no-pdf-header-footer", "--user-data-dir=" + profile,
                        "--print-to-pdf=" + pdf, "file:///" + os.path.abspath(source).replace("\\", "/")],
                       check=False, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=180)
        size = -1
        for _ in range(120):
            now = os.path.getsize(pdf) if os.path.exists(pdf) else -1
            if now > 0 and now == size:
                break
            size = now
            time.sleep(0.5)
    print(("wrote " + pdf) if os.path.exists(pdf) else "the browser wrote no PDF")


def main():
    """Writes the manual. Returns 0 on success, 1 when a box or a page has no place in it."""
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--render", default=os.path.join(ROOT, "bin", "msvc", "zodi_render.exe"))
    ap.add_argument("--out", default=os.path.join(ROOT, "docs", "manual", PRODUCT + "-Manual.html"))
    ap.add_argument("--allow-holes", action="store_true")
    ap.add_argument("--no-pdf", action="store_true")
    a = ap.parse_args()

    params = json.loads(subprocess.run([a.render, "--dump-params"], capture_output=True, text=True, check=True).stdout)
    params = [p for p in params if p["panel"]]   # what has no knob is not in the tables
    boxes = {}
    for p in params:
        boxes.setdefault(p["section"], []).append(p)
    chs, tabs = chapters(), pages()
    faults = ["a page the panel has not: " + t for c in chs for t in c["pages"] if t not in tabs]
    faults += ["a page no chapter names: " + t for t in sorted(tabs - {t for c in chs for t in c["pages"]})]
    faults += ["a box the table has not: " + b for c in chs for b in c["boxes"] if b not in boxes]
    named = [b for c in chs for b in c["boxes"]]
    faults += ["a box no chapter names: " + b for b in boxes if b not in named]
    faults += ["a box two chapters name: " + b for b in sorted({b for b in named if named.count(b) > 1})]
    faults += ["a knob without a sentence: " + p["key"] for p in params if not p["help"]]
    if faults:
        print("\n".join(faults))
        if not a.allow_holes:
            return 1

    out_dir = os.path.dirname(os.path.abspath(a.out))
    os.makedirs(out_dir, exist_ok=True)
    rel = lambda path: html.escape(os.path.relpath(path, out_dir).replace("\\", "/"), quote=True)
    pictured = set()

    def shot(name):
        """A picture of docs/screenshots, once in the manual."""
        path = os.path.join(SHOTS, name + ".png")
        if name in pictured:
            return ""
        if not os.path.exists(path):
            print("no picture " + name + " (python Tools/manual/make_shots.py)")
            return ""
        pictured.add(name)
        return "<img class='shot' alt='%s' src='%s'>" % (html.escape(name, quote=True), rel(path))

    corners, moods = bank()
    count = sum(len(n) for n in corners.values())
    front = os.path.join(SHOTS, "Panel.png")
    parts = ["<!DOCTYPE html><html lang='en'><head><meta charset='utf-8'><title>%s Manual</title><style>%s</style></head><body>" % (PRODUCT, CSS)]
    parts.append("<div class='cover'><img class='logo' alt='' src='%s'><h1>%s</h1>"
                 "<p class='sub'>A granular ambient synthesizer: Noctuary's recordings, grain by grain, on the graphics card</p>"
                 "<p class='facts'>Version %s &middot; %d knobs &middot; %s presets &middot; manual built %s</p>%s</div>"
                 % (rel(os.path.join(ROOT, "Deploy", "zodiacal.png")), PRODUCT.upper(), version(), len(params),
                    format(count, ","), time.strftime("%d.%m.%Y"),
                    ("<img class='front' alt='The panel' src='%s'>" % rel(front)) if os.path.exists(front) else ""))
    titles = [c["title"] for c in chs] + ["MIDI", "The bank's corners", "What it needs", "Licence"]
    parts.append("<div class='toc'><h2>Contents</h2><ol>%s</ol></div>"
                 % "".join("<li><a href='#c%d'>%s</a></li>" % (i, html.escape(t)) for i, t in enumerate(titles)))
    for i, c in enumerate(chs):
        parts.append("<div class='chapter' id='c%d'><h2>%s</h2>" % (i, html.escape(c["title"])))
        for kind, text in c["parts"]:
            parts.append(shot(text) if kind == "picture" else "<%s>%s</%s>" % (kind, prose(text) if kind == "p" else html.escape(text), kind))
        for page in c["pages"]:
            parts.append(shot("page-" + page))
        for b in c["boxes"]:
            if b in boxes:
                parts.append(table(b, boxes[b]))
        parts.append("</div>")
    n = len(chs)
    pairs = lambda what: "".join("<tr><td class='name'>%s</td><td>%s</td></tr>" % (html.escape(k), html.escape(v)) for k, v in what)
    parts.append("<div class='chapter' id='c%d'><h2>MIDI</h2><table><tr><th>Message</th><th>What it does</th></tr>%s</table></div>"
                 % (n, pairs(APPENDIX_MIDI)))
    parts.append("<div class='chapter' id='c%d'><h2>The bank's corners</h2><p>%s presets: each corner of the library with %d of them, "
                 "in the moods %s. The browser in the program lists them all.</p><table><thead><tr><th>Corner</th><th>Some of its presets</th></tr></thead><tbody>%s</tbody></table></div>"
                 % (n + 1, format(count, ","), count // max(1, len(corners)), html.escape(", ".join(moods)),
                    pairs([(k, ", ".join(v[:6]) + ", ...") for k, v in corners.items()])))
    parts.append("<div class='chapter' id='c%d'><h2>What it needs</h2><table>%s</table></div>" % (n + 2, pairs(APPENDIX_NEEDS)))
    parts.append("<div class='chapter' id='c%d'><h2>Licence</h2><p>%s is free software under the GNU Affero General Public "
                 "License, version 3 (LICENSE.txt beside the program). It is built with JUCE and NVIDIA's CUDA; the CUDA runtime "
                 "is linked into the program under NVIDIA's licence for it.</p></div>" % (n + 3, PRODUCT))
    parts.append("</body></html>")
    with open(a.out, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(parts) + "\n")
    print("wrote " + a.out)
    if not a.no_pdf:
        print_pdf(a.out, os.path.splitext(a.out)[0] + ".pdf")
    return 0


if __name__ == "__main__":
    sys.exit(main())
