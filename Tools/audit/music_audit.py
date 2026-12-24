"""The music audit: what the two conductors and the figures play, counted over a fixed sample of the bank (20.11.2026).

Every measure began as a fault Rene heard in Noctuary and Empyrean in November 2026 (the conductors that did not
hear each other, a conductor on its own notes, notes struck again a few seconds after they were let go, notes let go
before their attack had brought them in, figures striking a pitch a figure still sounds). It is Empyrean's
Tools/presets/music_audit.py on Zodiacal's bank: `granular_brain_audit` (Engine::auditConductor) steps the engine's
conductors and figures without the card and prints every note with the frequency the tuning gives it; everything
here is measured in cents of that frequency, never in MIDI keys.

Per preset (a preset whose conductor is off is not drawn), over both conductors (sources 1 and 2):

  own_rub           share of the time a conductor sounds during which two of its own notes are a minor second or
                    minor ninth apart (25..150 or 1225..1350 cents)
  cross_rub         share of the time both sound during which a note of one and a note of the other, under two
                    octaves apart, are a semitone, major seventh or tritone apart (folded 25..150 or 550..650 cents)
  doubling          onsets within 25 cents of a pitch the other conductor holds at that moment
  restrike          onsets within 25 cents of a pitch the same conductor let go less than 30 s before
  self_unison       onsets within 25 cents of a pitch the same conductor still holds
  short             notes held for less than the preset's Attack: let go before the voice has reached its level
                    (Zodiacal's envelope rises linearly over Attack, the velocity does not change it; plan F1/F1b)
  short_half        of them, held for less than half the Attack
  changes_per_hour  onsets of both conductors per hour
  silence_s         seconds with no conductor note sounding, after the first note
  one_note          conductors that play a single pitch for the whole run

and of the figures (source 3):

  figure_ons                  their onsets
  figure_same_as_previous     onsets within 25 cents of the previous figure onset of any figure
  figure_restrike             onsets within 25 cents of a figure note still sounding: held, or let go less than
                              22/60 of Figure Release before (Zodiacal's release falls 60 dB over Figure Release, so
                              the note is 22 dB down then -- Empyrean's rule of 20.11.2026, d9c2fc3)
  figure_rub                  onsets a semitone, a major seventh or a tritone (folded) from a sounding conductor note,
                              and not themselves a chord tone
  figure_shorter_than_attack  figure notes held for less than twice Figure Attack (Empyrean f3cea79)

and as the engine counts them (the F line): figure_moved, figure_left.

What it cannot see (granular_brain_audit's header): the modulation matrix (parameters as set), and a figure note a
render leaves out because all eight figure voices still sound.

Usage:

  music_audit.py --sample 200 --seed 2011 [--hours 1] [--arrive 15] --out work/ueb/x.json
  music_audit.py --compare before.json after.json [--worst 12]
  music_audit.py --check Tests/golden/music_audit.json   the stored sample against its bands; exit 1 outside
  music_audit.py --update [--golden FILE]                 measure the golden sample afresh and write the file

Workers run at below-normal priority, one process at a time by default (--jobs). --out writes every preset's row and
the totals as JSON; --compare prints the totals side by side and the presets that changed most.

--check is the ctest music_audit (label slow, 21.11.2026; Empyrean's e0efcc7): 200 presets with a conductor, drawn
once with random.Random(2011) and stored by name, an hour each, stepped by one GPU block as a render steps. The
conductors and the figures are deterministic per preset, so the totals come back exactly on the same code; the bands
let activity move 15 % and give each fault room above its count (bands_for), so a fault that comes back -- a
conductor on the other's pitch, a pitch struck again, a note let go before it arrives -- turns the test red.
"""
import argparse
import concurrent.futures
import json
import math
import os
import random
import subprocess
import sys
import tempfile
import time
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "family"))
from family_constants import CONCERT_A, SAMPLE_RATE  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
GOLDEN = os.path.join(ROOT, "Tests", "golden", "music_audit.json")
GOLDEN_SEED = 2011
GOLDEN_N = 200
BLOCK = 128.0 / SAMPLE_RATE    # one GPU block: the step of a render, and of the golden
EXES = [os.path.join(ROOT, "build", "msvc", "Release", "granular_brain_audit.exe"),
        os.path.join(ROOT, "bin", "msvc", "granular_brain_audit.exe")]
REST_S = 30.0
SAME_C = 25.0
ROUND_C = 0.1             # the Hz are printed to a thousandth: keep two keys exactly 25 cents apart two pitches
RING = 22.0 / 60.0        # a figure note let go is heard until 22 dB down: this share of Figure Release
COUNTS = ["ons", "notes", "restrike", "doubling", "short", "short_half", "self_unison", "one_note", "figure_ons",
          "figure_same_as_previous", "figure_restrike", "figure_rub", "figure_shorter_than_attack", "figure_moved",
          "figure_left"]


def one_pitch(a, b):
    """Whether two pitches in cents are one, as the engine judges them (< SAME_C), less the printed Hz's rounding."""
    return abs(a - b) < SAME_C - ROUND_C


def cents(hz):
    """Cents above A 440."""
    return 1200.0 * math.log2(hz / CONCERT_A)


def folded(d):
    """An interval in cents folded into 0 .. 600."""
    c = math.fmod(abs(d), 1200.0)
    return min(c, 1200.0 - c)


def own_rubs(cs):
    """True when two of one conductor's notes are a minor second or ninth apart."""
    for i in range(len(cs)):
        for j in range(i + 1, len(cs)):
            d = abs(cs[i] - cs[j])
            if 25.0 < d < 150.0 or 1225.0 < d < 1350.0:
                return True
    return False


def cross_rubs(a, b):
    """True when a note of one and a note of the other, under two octaves apart, rub."""
    for x in a:
        for y in b:
            d = abs(x - y)
            if d >= 2400.0:
                continue
            c = folded(d)
            if 25.0 < c < 150.0 or 550.0 < c < 650.0:
                return True
    return False


def measure(name, attack, fig_attack, fig_release, lines, hours, tick):
    """One preset's row from its E lines."""
    end = hours * 3600.0
    held = {1: {}, 2: {}}
    offat = {1: [], 2: []}
    pitches = {1: set(), 2: set()}
    c_ = dict.fromkeys(COUNTS, 0)
    sound = {1: 0.0, 2: 0.0}
    own = {1: 0.0, 2: 0.0}
    both = cross = silence = 0.0
    state_own = {1: False, 2: False}
    state_cross = False
    first = None
    last_t = 0.0
    fig_on = {}
    fig_prev = None
    fig_ring = []

    def advance(t):
        nonlocal both, cross, silence
        dt = t - last_t
        if dt <= 0.0:
            return
        for w in (1, 2):
            if held[w]:
                sound[w] += dt
                if state_own[w]:
                    own[w] += dt
        if held[1] and held[2]:
            both += dt
            if state_cross:
                cross += dt
        if first is not None and not held[1] and not held[2]:
            silence += dt

    def close(w, note, t):
        on_t, c = held[w].pop(note)
        c_["notes"] += 1
        if t - on_t < attack:
            c_["short"] += 1
        if t - on_t < 0.5 * attack:
            c_["short_half"] += 1
        offat[w].append((t, c))

    for line in lines:
        if not line.startswith("E,"):
            continue
        _, ts, ws, on, note, _vel, hzs = line.split(",")
        t, w, note, hz = float(ts), int(ws), int(note), float(hzs)
        if hz <= 0.0:
            continue
        c = cents(hz)
        if w == 3:
            if on == "1":
                c_["figure_ons"] += 1
                if fig_prev is not None and one_pitch(c, fig_prev):
                    c_["figure_same_as_previous"] += 1
                fig_prev = c
                fig_ring = [x for x in fig_ring if x[0] > t + tick]
                if any(one_pitch(c, x[1]) for v in fig_on.values() for x in v) or any(
                        one_pitch(c, x[1]) for x in fig_ring):
                    c_["figure_restrike"] += 1
                chord = [x[1] for x in held[1].values()] + [x[1] for x in held[2].values()]
                tone = any(folded(c - x) <= SAME_C for x in chord)
                rub = any(25.0 < folded(c - x) < 150.0 or folded(c - x) > 550.0 for x in chord)
                if rub and not tone:
                    c_["figure_rub"] += 1
                fig_on.setdefault(note, []).append((t, c))
            elif fig_on.get(note):
                on_t, oc = fig_on[note].pop(0)
                if t - on_t < 2.0 * fig_attack - tick:
                    c_["figure_shorter_than_attack"] += 1
                fig_ring.append((t + RING * fig_release, oc))
            continue
        if w not in (1, 2):
            continue
        advance(t)
        last_t = t
        if on == "1":
            c_["ons"] += 1
            if first is None:
                first = t
            o = 3 - w
            if any(one_pitch(c, x[1]) for x in held[o].values()):
                c_["doubling"] += 1
            offat[w] = [x for x in offat[w] if t - x[0] < REST_S]
            if any(one_pitch(c, x[1]) for x in offat[w]):
                c_["restrike"] += 1
            if any(one_pitch(c, x[1]) for x in held[w].values()):
                c_["self_unison"] += 1
            if note in held[w]:
                close(w, note, t)
            held[w][note] = (t, c)
            pitches[w].add(round(c))
        elif note in held[w]:
            close(w, note, t)
        state_own[1] = own_rubs([x[1] for x in held[1].values()])
        state_own[2] = own_rubs([x[1] for x in held[2].values()])
        state_cross = bool(held[1] and held[2]) and cross_rubs([x[1] for x in held[1].values()],
                                                               [x[1] for x in held[2].values()])
    advance(end)
    snd = sound[1] + sound[2]
    c_["one_note"] = sum(1 for w in (1, 2) if len(pitches[w]) == 1)
    row = {"name": name, "attack": attack, "fig_attack": fig_attack}
    row.update(c_)
    row.update({"own_rub": (own[1] + own[2]) / snd if snd > 0 else 0.0,
                "cross_rub": cross / both if both > 0 else 0.0,
                "changes_per_hour": c_["ons"] / hours, "silence_s": silence,
                "sound_s": snd, "both_s": both, "own_s": own[1] + own[2], "cross_s": cross})
    return row


def low_priority():
    """Creation flags for a child at below-normal priority on Windows."""
    return 0x00004000 if os.name == "nt" else 0


def bank(exe):
    """The factory presets: name -> facts, from granular_brain_audit --list."""
    r = subprocess.run([exe, "--list"], capture_output=True, text=True, encoding="utf-8", errors="replace",
                       creationflags=low_priority())
    if r.returncode != 0:
        raise RuntimeError("granular_brain_audit --list failed")
    out = {}
    for line in r.stdout.splitlines():
        f = line.split("\t")
        out[f[1]] = {"index": int(f[0]), "group": f[2], "auto": int(f[3]), "mode": "Chords" if f[4] == "1" else "Free",
                     "scale": int(f[5]), "brain2": int(f[6]), "figures": int(f[7])}
    return out


def run_chunk(exe, names, hours, dt, arrive, seed):
    """Audits a list of presets in one process; returns their rows."""
    fd, path = tempfile.mkstemp(suffix=".txt", prefix="zodi_audit_")
    with os.fdopen(fd, "w", encoding="utf-8", newline="\n") as fh:
        fh.write("\n".join(names) + "\n")
    cmd = [exe, "--presets", path, "--hours", str(hours), "--dt", repr(dt), "--seed", str(seed)]
    if arrive is not None:
        cmd += ["--arrive", str(arrive)]
    try:
        r = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8", errors="replace",
                           creationflags=low_priority())
    finally:
        os.remove(path)
    if r.returncode != 0:
        raise RuntimeError("granular_brain_audit failed (%d): %s" % (r.returncode, r.stderr.strip()[:400]))
    rows, cur, lines, a = [], None, [], (3.0, 0.08, 5.0)
    for line in r.stdout.splitlines():
        if line.startswith("# preset "):
            cur, lines = line[len("# preset "):].split(" ", 1)[1], []
        elif line.startswith("A,"):
            a = tuple(float(x) for x in line.split(",")[1:4])
        elif line.startswith("F,"):
            row = measure(cur, a[0], a[1], a[2], lines, hours, dt)
            f = line.split(",")
            row["figure_moved"], row["figure_left"] = int(f[1]), int(f[2])
            rows.append(row)
        else:
            lines.append(line)
    if len(rows) != len(names):
        raise RuntimeError("expected %d presets, got %d" % (len(names), len(rows)))
    return rows


def totals(rows):
    """Counts summed, shares weighted by time."""
    snd = sum(r["sound_s"] for r in rows)
    both = sum(r["both_s"] for r in rows)
    t = {"presets": len(rows)}
    for k in COUNTS:
        t[k] = sum(r.get(k, 0) for r in rows)
    t["own_rub"] = sum(r["own_s"] for r in rows) / snd if snd else 0.0
    t["cross_rub"] = sum(r["cross_s"] for r in rows) / both if both else 0.0
    t["changes_per_hour"] = sum(r["changes_per_hour"] for r in rows) / max(1, len(rows))
    t["silence_s"] = sum(r["silence_s"] for r in rows)
    return t


def show(t):
    """The totals, readable."""
    ons, notes, fo = max(1, t["ons"]), max(1, t["notes"]), max(1, t["figure_ons"])
    print("presets %d, conductor onsets %d (%.1f per hour), notes %d" % (t["presets"], t["ons"],
                                                                         t["changes_per_hour"], t["notes"]))
    print("  own_rub %.2f %%  cross_rub %.2f %%" % (100 * t["own_rub"], 100 * t["cross_rub"]))
    print("  doubling %d (%.2f %%)  restrike %d (%.2f %%)  self_unison %d" % (
        t["doubling"], 100.0 * t["doubling"] / ons, t["restrike"], 100.0 * t["restrike"] / ons, t["self_unison"]))
    print("  short %d (%.2f %% of the notes), under half the attack %d" % (t["short"], 100.0 * t["short"] / notes,
                                                                           t["short_half"]))
    print("  silence %.0f s, one_note %d" % (t["silence_s"], t["one_note"]))
    print("  figures %d: on a pitch still sounding %d (%.2f %%), same as previous %d, rub %d, shorter than twice "
          "their attack %d (%.2f %%), moved %d, left out %d" % (
              t["figure_ons"], t["figure_restrike"], 100.0 * t["figure_restrike"] / fo, t["figure_same_as_previous"],
              t["figure_rub"], t["figure_shorter_than_attack"], 100.0 * t["figure_shorter_than_attack"] / fo,
              t["figure_moved"], t["figure_left"]))


def compare(a, b, worst):
    """Two runs side by side and the presets that moved most."""
    ta, tb = a["totals"], b["totals"]
    print("%-28s %14s %14s" % ("", os.path.basename(a["_file"]), os.path.basename(b["_file"])))
    for k in ["presets"] + COUNTS + ["own_rub", "cross_rub", "changes_per_hour", "silence_s"]:
        va, vb = ta[k], tb[k]
        if k.endswith("rub"):
            print("%-28s %13.3f%% %13.3f%%" % (k, 100 * va, 100 * vb))
        elif isinstance(va, float):
            print("%-28s %14.1f %14.1f" % (k, va, vb))
        else:
            print("%-28s %14d %14d" % (k, va, vb))
    rb = {r["name"]: r for r in b["rows"]}
    moved = []
    for r in a["rows"]:
        s = rb.get(r["name"])
        if s is None:
            continue
        score = (abs(s["ons"] - r["ons"]) + abs(s["short"] - r["short"]) + abs(s["figure_ons"] - r["figure_ons"]) / 4
                 + 3 * abs(s["figure_restrike"] - r["figure_restrike"]) / 4
                 + 3 * abs(s["figure_shorter_than_attack"] - r["figure_shorter_than_attack"]) / 4
                 + 3600 * abs(s["cross_rub"] - r["cross_rub"]) / 60 + 3600 * abs(s["own_rub"] - r["own_rub"]) / 60
                 + abs(s["restrike"] - r["restrike"]) + abs(s["doubling"] - r["doubling"]))
        moved.append((score, r, s))
    moved.sort(key=lambda x: -x[0])
    print("most changed (onsets, short, restrike, doubling, own/cross rub %, figure ons, fig restrike, fig short):")
    for score, r, s in moved[:worst]:
        print("  %-28s %5d>%-5d %4d>%-4d %3d>%-3d %3d>%-3d %4.1f>%-4.1f %4.1f>%-4.1f %5d>%-5d %4d>%-4d %4d>%-4d" % (
            r["name"][:28], r["ons"], s["ons"], r["short"], s["short"], r["restrike"], s["restrike"], r["doubling"],
            s["doubling"], 100 * r["own_rub"], 100 * s["own_rub"], 100 * r["cross_rub"], 100 * s["cross_rub"],
            r["figure_ons"], s["figure_ons"], r["figure_restrike"], s["figure_restrike"],
            r["figure_shorter_than_attack"], s["figure_shorter_than_attack"]))
    same = [r["name"] for sc, r, s in moved if sc == 0 and r["ons"] > 0]
    print("unchanged with a conductor playing: %d presets (first: %s)" % (len(same), ", ".join(same[:5])))


def audit(exe, names, hours, dt, arrive, seed, chunk, jobs):
    """Rows of the named presets, chunk presets per process, jobs processes at a time (each below normal)."""
    parts = [names[i:i + chunk] for i in range(0, len(names), chunk)]
    rows, t0, done = [], time.time(), 0
    with concurrent.futures.ThreadPoolExecutor(max(1, jobs)) as pool:
        for part in pool.map(lambda ns: run_chunk(exe, ns, hours, dt, arrive, seed), parts):
            rows += part
            done += len(part)
            print("  %d of %d presets, %.0f s" % (done, len(names), time.time() - t0), flush=True)
    return rows


def bands_for(t):
    """The tolerance bands stored with the golden totals: activity two-sided 15 %, a fault no lower bound and room
    above (Empyrean's music_audit.py, less figure_repeat_in_round and mute, which Zodiacal does not count)."""
    def act(v):
        return [round(v * 0.85, 4), round(v * 1.15, 4)]

    def fault(v, add, mul):
        return [0, round(max(v * mul, v + add), 4)]
    return {"ons": act(t["ons"]), "notes": act(t["notes"]), "changes_per_hour": act(t["changes_per_hour"]),
            "figure_ons": act(t["figure_ons"]),
            "restrike": fault(t["restrike"], 15, 2.0), "doubling": fault(t["doubling"], 15, 2.0),
            "short": fault(t["short"], 40, 1.3), "self_unison": fault(t["self_unison"], 50, 1.3),
            "own_rub": fault(t["own_rub"], 0.003, 2.0), "cross_rub": fault(t["cross_rub"], 0.01, 1.5),
            "silence_s": fault(t["silence_s"], 1800, 1.5), "one_note": fault(t["one_note"], 2, 1.0),
            "figure_same_as_previous": fault(t["figure_same_as_previous"], 50, 1.3),
            "figure_restrike": fault(t["figure_restrike"], 15, 2.0),
            "figure_rub": fault(t["figure_rub"], 30, 1.5),
            "figure_shorter_than_attack": fault(t["figure_shorter_than_attack"], 50, 1.3)}


def golden_check(exe, b, path, update, jobs):
    """--check (exit 1 when a measure leaves its band) or --update (writes the golden file)."""
    if update:
        names = random.Random(GOLDEN_SEED).sample(sorted(n for n, f in b.items() if f["auto"]), GOLDEN_N)
        hours, dt, seed = 1.0, BLOCK, 0x5EED
    else:
        with open(path, encoding="utf-8") as fh:
            golden = json.load(fh)
        names, hours, dt, seed = golden["presets"], golden["hours"], golden["dt"], golden["dice"]
        missing = [n for n in names if n not in b]
        if missing:
            print("music_audit: %d golden presets are no longer in the bank (first: %s); run music_audit.py --update "
                  "if that was meant" % (len(missing), missing[0]))
            return 1
    t0 = time.time()
    t = totals(audit(exe, names, hours, dt, None, seed, 25, jobs))
    show(t)
    print("(%.0f s)" % (time.time() - t0))
    if update:
        doc = {"_about": ["Golden totals of Tools/audit/music_audit.py, checked by the ctest music_audit.",
                          "Written by: python Tools/audit/music_audit.py --update (%s). %d presets with a conductor "
                          "drawn with random.Random(%d) from the sorted bank, stored by name; each audited for %g h "
                          "by granular_brain_audit, stepped by one GPU block, the engine's seed 0x5EED, parameters as "
                          "set (the matrix not moving them)." % (time.strftime("%Y-%m-%d"), len(names), GOLDEN_SEED,
                                                                 hours),
                          "Bands (bands_for): activity (ons, notes, changes_per_hour, figure_ons) may move 15 % either "
                          "way; faults have no lower bound (write the file again to tighten) and an upper one at a "
                          "multiple of the count or a small floor above it."],
               "hours": hours, "dt": dt, "dice": seed, "seed": GOLDEN_SEED, "presets": names, "totals": t,
               "bands": bands_for(t)}
        os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
        with open(path, "w", encoding="utf-8", newline="\n") as fh:
            json.dump(doc, fh, indent=1)
            fh.write("\n")
        print("music_audit: wrote %s" % path)
        return 0
    bad = 0
    for key, (lo, hi) in golden["bands"].items():
        v, g = t[key], golden["totals"].get(key)
        if v < lo or v > hi:
            print("music_audit: FAIL %s = %s outside [%s, %s] (golden %s)" % (key, v, lo, hi, g))
            bad += 1
        elif g is not None and lo == 0 and v < g:
            print("music_audit: %s = %s, better than the golden %s (--update tightens the band)" % (key, v, g))
    if bad:
        print("music_audit: %d measure(s) outside their bands" % bad)
        return 1
    print("music_audit: all measures inside their bands")
    return 0


def main():
    """Command line: --sample, --compare, --check or --update."""
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--sample", type=int)
    ap.add_argument("--seed", type=int, default=2011, help="the sample's draw")
    ap.add_argument("--dice", type=int, default=0x5EED, help="the engine's seed (zodi_render's default)")
    ap.add_argument("--hours", type=float, default=1.0)
    ap.add_argument("--dt", type=float, default=8 * 128.0 / SAMPLE_RATE)
    ap.add_argument("--arrive", type=int, default=None)
    ap.add_argument("--exe", default=None)
    ap.add_argument("--chunk", type=int, default=25)
    ap.add_argument("--out", default=None)
    ap.add_argument("--compare", nargs=2, metavar=("A", "B"))
    ap.add_argument("--worst", type=int, default=12)
    ap.add_argument("--check", metavar="GOLDEN", help="the golden sample against its bands; exit 1 outside")
    ap.add_argument("--update", action="store_true", help="measure the golden sample and write --golden")
    ap.add_argument("--golden", default=GOLDEN)
    ap.add_argument("--jobs", type=int, default=1, help="audit processes at a time, each below normal")
    a = ap.parse_args()
    if a.compare:
        runs = []
        for p in a.compare:
            with open(p, encoding="utf-8") as fh:
                d = json.load(fh)
            d["_file"] = p
            runs.append(d)
        compare(runs[0], runs[1], a.worst)
        return 0
    if not (a.sample or a.check or a.update):
        ap.error("--sample N, --compare A B, --check GOLDEN or --update")
    exe = os.path.abspath(a.exe or next((e for e in EXES if os.path.exists(e)), ""))
    if not os.path.exists(exe):
        print("music_audit: no granular_brain_audit (build it, or pass --exe)")
        return 2
    b = bank(exe)
    if a.check or a.update:
        return golden_check(exe, b, a.check or a.golden, a.update, a.jobs)
    names = sorted(n for n, f in b.items() if f["auto"])
    names = random.Random(a.seed).sample(names, min(a.sample, len(names)))
    t0 = time.time()
    rows = audit(exe, names, a.hours, a.dt, a.arrive, a.dice, a.chunk, a.jobs)
    for r in rows:
        r.update({k: b[r["name"]][k] for k in ("group", "mode", "brain2", "figures")})
    t = totals(rows)
    show(t)
    print("(%.0f s)" % (time.time() - t0))
    if a.out:
        os.makedirs(os.path.dirname(os.path.abspath(a.out)), exist_ok=True)
        with open(a.out, "w", encoding="utf-8", newline="\n") as fh:
            json.dump({"exe": exe, "seed": a.seed, "hours": a.hours, "dt": a.dt, "arrive": a.arrive,
                       "totals": t, "rows": rows}, fh, indent=1)
    return 0


if __name__ == "__main__":
    sys.exit(main())
