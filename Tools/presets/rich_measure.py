"""What a conductor does, measured from recordings (13.11.2026): Robert Rich's corpus, and Zodiacal's renders the same way.

The user: the conductor should come into Rich's range -- from measurements of his recordings, not Noctuary's researched
ranges, and with the weight on the arhythmic ones. Per recording (mono, 11025 Hz, up to three stretches of eight minutes):

  rhythm      how strongly a pulse stands: the onset envelope's (spectral flux, 46 ms) highest autocorrelation between
              0.25 and 2 s against its mean, 0 none .. 1 a metronome
  notes       the notes sounding per half second: a semitone spectrum (MIDI 28 .. 96, 0.74 s frames) through a harmonic
              sieve (the lowest strong peak explains its next seven harmonics), averaged over four seconds, peaks within 15 dB of
              the frame's strongest; a note is on after two seconds and off after two
  events      notes beginning or ending, a minute
  holds       how long a note stands (seconds; quartiles)
  low, high   the lowest and the highest note sounding (MIDI; the 10th and 90th percentile of the frames)
  chords      the share of events in which two or more notes change within two seconds of each other
  thirds, sevenths, fifths
              among the notes sounding together, the share of interval classes 3/4 (thirds), 10 (minor seventh),
              7 (fifth) of all their pairs

    python Tools/presets/rich_measure.py --corpus "<the albums' folder>" [--jobs 3]
    python Tools/presets/rich_measure.py --files work/renders/conductor/*.wav --out work/refs/zodiacal_conductor.json
    python Tools/presets/rich_measure.py --summary [--max-rhythm 0.25]

Rows go to work/refs/rich_conductor/ (one JSON each, resumable; statistics only -- no audio is kept).
"""
import argparse
import glob
import json
import os
import subprocess
import sys

import numpy as np
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "family"))
from family_constants import CONCERT_A  # noqa: E402

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(ROOT, "work", "refs", "rich_conductor")
SR = 11025
AUDIO = (".flac", ".wav", ".mp3", ".m4a", ".ogg", ".aiff", ".aif")
STRETCH = 480.0   # seconds of a stretch
LOW, HIGH = 28, 96
SMOOTH = 8          # frames (half a second each) the semitone spectrum is averaged over
THRESHOLD_DB = 15.0   # a note within this of the frame's strongest


def probe_seconds(path):
    r = subprocess.run(["ffprobe", "-v", "quiet", "-show_entries", "format=duration", "-of", "csv=p=0", path],
                       capture_output=True, text=True)
    try:
        return float(r.stdout.strip())
    except ValueError:
        return 0.0


def decode(path, start, seconds):
    r = subprocess.run(["ffmpeg", "-v", "quiet", "-ss", "%.1f" % start, "-t", "%.1f" % seconds, "-i", path, "-ac", "1",
                        "-ar", str(SR), "-f", "f32le", "-"], capture_output=True)
    return np.frombuffer(r.stdout, np.float32).astype(np.float64)


def stretches(total):
    """Where to read: the whole of a piece up to 24 min, else three stretches of eight (at 10, 45 and 75 %)."""
    if total <= 3 * STRETCH:
        return [(0.0, total)]
    return [(total * f, STRETCH) for f in (0.10, 0.45, 0.75)]


def rhythm(x):
    """The pulse's strength: the onset envelope's highest autocorrelation from 0.25 to 2 s, 0 .. 1."""
    hop, win = 512, 1024
    if len(x) < 20 * SR:
        return 0.0
    frames = (len(x) - win) // hop
    idx = np.arange(win)[None, :] + hop * np.arange(frames)[:, None]
    spec = np.abs(np.fft.rfft(x[idx] * np.hanning(win), axis=1))
    logs = np.log1p(100.0 * spec)
    flux = np.maximum(np.diff(logs, axis=0), 0.0).sum(axis=1)
    flux -= flux.mean()
    if flux.std() < 1e-12:
        return 0.0
    ac = np.correlate(flux, flux, "full")[len(flux) - 1:]
    ac /= ac[0]
    dt = hop / SR
    lo, hi = int(0.25 / dt), int(2.0 / dt)
    seg = ac[lo:hi]
    return float(max(0.0, seg.max() - np.median(seg)))


def semitone_frames(x):
    """The notes sounding per half second: a semitone spectrum through a harmonic sieve. Returns a list of sets."""
    win, hop = 8192, SR // 2
    if len(x) < win:
        return [], None
    frames = (len(x) - win) // hop
    f = np.fft.rfftfreq(win, 1.0 / SR)
    midi = np.full(len(f), -1)
    ok = f > 30
    midi[ok] = np.round(69 + 12 * np.log2(f[ok] / CONCERT_A)).astype(int)
    keep = (midi >= LOW) & (midi <= HIGH + 36)
    bins = midi[keep] - LOW
    nsemi = HIGH + 36 - LOW + 1
    w = np.hanning(win)
    spec = np.zeros((frames, nsemi))
    for k in range(frames):
        p = np.abs(np.fft.rfft(x[k * hop:k * hop + win] * w)) ** 2
        spec[k] = np.bincount(bins, weights=p[keep], minlength=nsemi)[:nsemi]
    raw = spec.copy()
    # a conductor's notes stand for seconds: the spectrum averaged over four (a grain, a breath, a pluck are not notes)
    kern = np.ones(SMOOTH) / SMOOTH
    spec = np.apply_along_axis(lambda c: np.convolve(c, kern, mode="same"), 0, spec)
    out = []
    for k in range(frames):
        r = spec[k].copy()
        top = r[:HIGH - LOW + 1].max()
        if top <= 1e-14:
            out.append(set())
            continue
        notes = set()
        thr = top * 10 ** (-THRESHOLD_DB / 10.0)
        for m in range(HIGH - LOW + 1):
            v = r[m]
            if v < thr:
                continue
            # a peak against its neighbours (a semitone each side)
            if m > 0 and r[m - 1] > v or m + 1 < len(r) and r[m + 1] > v:
                continue
            notes.add(m + LOW)
            for h, st in ((2, 12), (3, 19), (4, 24), (5, 28), (6, 31), (7, 34), (8, 36)):
                j = m + st
                if j < len(r):
                    r[j] = max(0.0, r[j] - v * (1.5 / h))   # a harmonic explained (generously: drones are rich)
        out.append(notes)
    return out, raw


def harmony_time(raw):
    """How long the harmony stands, from the chroma (MIDI 36 .. 84, half-second frames, the piece's own mean taken
    away): the lag at which the frames' mean correlation has fallen to half of a second's -- and the moves a minute
    (two-second frames whose correlation with the one before falls under 0.8, as Family/tools/texture.py counts them)."""
    lo, hi = 36 - LOW, 84 - LOW + 1
    sub = raw[:, lo:hi]
    chroma = np.zeros((len(sub), 12))
    for j in range(sub.shape[1]):
        chroma[:, (j + 36) % 12] += sub[:, j]
    loud = chroma.sum(axis=1) > 1e-12
    c = np.log1p(chroma / (chroma.sum(axis=1, keepdims=True) + 1e-20) * 12.0)
    two = np.array([c[k:k + 4].mean(axis=0) for k in range(0, len(c) - 3, 4)])
    moves = 0
    for k in range(1, len(two)):
        a, b = two[k - 1] - two[k - 1].mean(), two[k] - two[k].mean()
        den = np.sqrt((a * a).sum() * (b * b).sum())
        if den > 1e-12 and (a * b).sum() / den < 0.8:
            moves += 1
    d = c - c[loud].mean(axis=0) if loud.any() else c
    n = np.linalg.norm(d, axis=1)
    lags = [2, 4, 8, 16, 32, 64, 128, 256, 512]   # frames: 1 s .. 256 s
    corr = []
    for L in lags:
        if L >= len(d) // 2:
            break
        a, b = d[:-L], d[L:]
        ok = (n[:-L] > 1e-9) & (n[L:] > 1e-9)
        corr.append(float(np.mean((a[ok] * b[ok]).sum(axis=1) / (n[:-L][ok] * n[L:][ok]))) if ok.any() else 0.0)
    persist = None
    if corr and corr[0] > 0.05:
        half = 0.5 * corr[0]
        persist = lags[len(corr) - 1] * 0.5
        for i in range(1, len(corr)):
            if corr[i] <= half:
                x0, x1 = np.log(lags[i - 1]), np.log(lags[i])
                f = (corr[i - 1] - half) / max(corr[i - 1] - corr[i], 1e-9)
                persist = float(np.exp(x0 + f * (x1 - x0)) * 0.5)
                break
    return persist, moves / max(len(two) * 2.0 / 60.0, 1e-6)


def tracks_from(frames, hop=0.5, on=4, off=4):
    """Notes with two seconds' hysteresis: (note, start, end) in seconds."""
    onrun, offrun, start, done = {}, {}, {}, []
    seen = set()
    for k, notes in enumerate(frames):
        seen |= notes
        for m in seen:
            if m in notes:
                onrun[m] = onrun.get(m, 0) + 1
                offrun[m] = 0
            else:
                offrun[m] = offrun.get(m, 0) + 1
                onrun[m] = 0
            if m not in start and onrun[m] >= on:
                start[m] = (k - on + 1) * hop
            elif m in start and offrun[m] >= off:
                done.append((m, start.pop(m), (k - off + 1) * hop))
    end = len(frames) * hop
    for m, s in start.items():
        done.append((m, s, end))
    return done, end


def measure_audio(x):
    rh = rhythm(x)
    frames, raw = semitone_frames(x)
    if not frames:
        return None
    persist, moves = harmony_time(raw)
    notes, length = tracks_from(frames)
    per = [len(n) for n in frames]
    lows = [min(n) for n in frames if n]
    highs = [max(n) for n in frames if n]
    events = sorted([s for _, s, _ in notes] + [e for _, _, e in notes if e < length])
    holds = [e - s for _, s, e in notes if e < length and s > 0]
    near = sum(1 for i, t in enumerate(events) if (i > 0 and t - events[i - 1] <= 2.0) or
               (i + 1 < len(events) and events[i + 1] - t <= 2.0))
    pairs = np.zeros(7)
    for n in frames:
        n = sorted(n)
        for i in range(len(n)):
            for j in range(i + 1, len(n)):
                ic = (n[j] - n[i]) % 12
                pairs[min(ic, 12 - ic)] += 1
    tot = pairs[1:].sum() if pairs[1:].sum() > 0 else 1.0
    minutes = length / 60.0
    return {
        "minutes": minutes, "rhythm": rh, "persist": persist, "moves": moves, "notes": float(np.median(per)), "notes_mean": float(np.mean(per)),
        "events_min": len(events) / max(minutes, 1e-6), "holds": [float(np.percentile(holds, q)) for q in (25, 50, 75, 90)]
        if holds else None, "low": float(np.percentile(lows, 10)) if lows else None,
        "high": float(np.percentile(highs, 90)) if highs else None, "chords": near / max(len(events), 1),
        "thirds": float((pairs[3] + pairs[4]) / tot), "sevenths": float(pairs[2] / tot), "fifths": float(pairs[5] / tot),
    }


def measure_file(path):
    total = probe_seconds(path)
    if total < 60:
        return None
    rows = []
    for start, secs in stretches(total):
        x = decode(path, start, secs)
        if len(x) < 30 * SR:
            continue
        r = measure_audio(x)
        if r:
            rows.append(r)
    if not rows:
        return None
    w = np.array([r["minutes"] for r in rows])
    out = {"seconds": total, "minutes_read": float(w.sum())}
    for k in ("rhythm", "persist", "moves", "notes", "notes_mean", "events_min", "low", "high", "chords", "thirds", "sevenths", "fifths"):
        vals = [(r[k], r["minutes"]) for r in rows if r[k] is not None]
        out[k] = float(sum(v * m for v, m in vals) / sum(m for _, m in vals)) if vals else None
    hs = [r["holds"] for r in rows if r["holds"]]
    out["holds"] = [float(np.median([h[i] for h in hs])) for i in range(4)] if hs else None
    return out


def low_priority():
    if sys.platform == "win32":
        import ctypes
        ctypes.windll.kernel32.SetPriorityClass(ctypes.windll.kernel32.GetCurrentProcess(), 0x00004000)


def work(item):
    low_priority()
    path, dest = item
    if os.path.exists(dest):
        return dest, "kept"
    try:
        r = measure_file(path)
    except Exception as e:   # a file ffmpeg cannot read
        return dest, "failed: %s" % e
    if r is None:
        return dest, "too short"
    r["album"] = os.path.basename(os.path.dirname(path))
    r["track"] = os.path.splitext(os.path.basename(path))[0]
    os.makedirs(os.path.dirname(dest), exist_ok=True)
    json.dump(r, open(dest, "w", encoding="utf-8"), indent=1)
    return dest, "rhythm %.2f stands %.1f s moves %.1f notes %.1f events %.1f/min holds %s low %s high %s" % (
        r["rhythm"], r["persist"] or -1, r["moves"], r["notes"], r["events_min"], r["holds"] and "%.0f/%.0f/%.0f" % tuple(r["holds"][:3]),
        r["low"] and "%.0f" % r["low"], r["high"] and "%.0f" % r["high"])


def summary(rows, label):
    def q(k, sub=None):
        v = [r[k][sub] if sub is not None else r[k] for r in rows if r.get(k) is not None]
        return np.percentile(v, [25, 50, 75]) if v else [float("nan")] * 3
    print("%s: %d recordings, %.0f minutes read" % (label, len(rows), sum(r["minutes_read"] for r in rows)))
    for k, sub, name in (("rhythm", None, "rhythm"), ("persist", None, "harmony stands s"), ("moves", None, "moves/min"), ("notes", None, "notes sounding"), ("events_min", None, "events/min"),
                         ("holds", 0, "hold q25 s"), ("holds", 1, "hold median s"), ("holds", 2, "hold q75 s"),
                         ("holds", 3, "hold q90 s"), ("low", None, "lowest note"), ("high", None, "highest note"),
                         ("chords", None, "events in chords"), ("thirds", None, "thirds"),
                         ("sevenths", None, "minor sevenths"), ("fifths", None, "fifths")):
        a, b, c = q(k, sub)
        print("  %-18s %8.2f %8.2f %8.2f" % (name, a, b, c))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--corpus", help="a folder of albums")
    ap.add_argument("--files", nargs="*", help="recordings or renders")
    ap.add_argument("--out", help="with --files: one JSON for all of them")
    ap.add_argument("--jobs", type=int, default=3)
    ap.add_argument("--summary", action="store_true")
    ap.add_argument("--max-rhythm", type=float, default=None, help="the arhythmic ones only")
    args = ap.parse_args()
    if args.corpus:
        from multiprocessing import Pool
        items = []
        for root, _, names in os.walk(args.corpus):
            for n in sorted(names):
                if n.lower().endswith(AUDIO):
                    album = os.path.basename(root)
                    dest = os.path.join(OUT, ("%s__%s.json" % (album, os.path.splitext(n)[0])).replace("/", "_"))
                    items.append((os.path.join(root, n), dest))
        print("%d recordings" % len(items), flush=True)
        with Pool(args.jobs) as pool:
            for i, (dest, msg) in enumerate(pool.imap_unordered(work, items), 1):
                print("[%d/%d] %s: %s" % (i, len(items), os.path.basename(dest)[:70], msg), flush=True)
    if args.files:
        low_priority()
        rows = []
        for f in args.files:
            r = measure_file(f)
            if r:
                r["track"] = os.path.basename(f)
                rows.append(r)
                print("%-34s rhythm %.2f stands %5.1f s moves %4.1f notes %.1f events %.1f/min holds %s low %.0f high %.0f chords %.2f" % (
                    r["track"][:34], r["rhythm"], r["persist"] or -1, r["moves"], r["notes"], r["events_min"],
                    r["holds"] and "%.0f/%.0f/%.0f" % tuple(r["holds"][:3]), r["low"] or 0, r["high"] or 0, r["chords"]))
        if args.out:
            json.dump(rows, open(args.out, "w", encoding="utf-8"), indent=1)
        summary(rows, "these")
    if args.summary:
        rows = [json.load(open(p, encoding="utf-8")) for p in glob.glob(os.path.join(OUT, "*.json"))]
        summary(rows, "Robert Rich, all")
        if args.max_rhythm is not None:
            summary([r for r in rows if r["rhythm"] <= args.max_rhythm], "Robert Rich, rhythm <= %.2f" % args.max_rhythm)
        albums = {}
        for r in rows:
            albums.setdefault(r["album"], []).append(r["rhythm"])
        print("rhythm by album (median):")
        for a, v in sorted(albums.items(), key=lambda kv: np.median(kv[1])):
            print("  %-45s %5.2f  (%d)" % (a[:45], float(np.median(v)), len(v)))


if __name__ == "__main__":
    main()
