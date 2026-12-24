"""Zodiacal's sound audit (Phase 7, docs/PLAN_SOUND.md, 18.11.2026): renders held against Robert Rich's arhythmic
recordings, both measured the same way, row by row against the plan's targets.

    python Tools/audit/sound_audit.py --refs [--jobs 3]            # his calm recordings (NAS) -> refs/rich_calm.json
    python Tools/audit/sound_audit.py --tables                     # the engine's tables from them
    python Tools/audit/sound_audit.py --set work/audit/base_0.6.0  # a folder of renders: targets, pass or fail, worst
    python Tools/audit/sound_audit.py --report work/audit/base_0.6.0  # the table again from its audit.json
    python Tools/audit/sound_audit.py --compare work/audit/base_0.6.0 work/audit/after

The user, on 0.6.0: "noch immer extrem bassarm und höhenreich und leider wenig harmonisch. Auch die epische Breite und
Tiefe fehlt". Phase 6 had passed every band inside Rich's quartiles over all his recordings; this audit judges against
the arhythmic ones, around their median, in time (3 s blocks, not a long-term average), with the worst preset counted.

What is measured, per stretch of three minutes (Rich: three stretches per recording at 20, 50 and 80 % of it, the
recording's value their median; a render: its first five minutes as one stretch, the cold start included):

  shares        sub < 56 Hz, bass 56-141, warm 141-449, low60_250, mid 449-1425, presence 1425-5700, air > 5700: dB of
                the whole per 3 s block (blocks 15 dB under the median left out); the blocks' median, 10th and 90th
                percentile; pres_over_low = presence minus low60_250 per block
  bass_fill     of the sixteen sixth octaves 40-254 Hz, how many lie within 12 dB of the strongest (10 s blocks);
  bass_single   the strongest one's share
  pitch_*       the spectrum 220-3520 Hz folded to one octave at 10 cents (pink-compensated, 10 s blocks):
                top5 the share in the five strongest 30-cent classes (noise 0.125), top1 the strongest of those five
                against the five, sharp of a class's +-50 cents the share in its centre 10 cents (in tune and clean:
                high), entropy 0 one class .. 1 noise
  grit_*        the band's envelope modulation at 20-150 Hz over its mean (mid 449-1425, presence 1425-5700);
  ticks_*       times a minute the band's envelope jumps to twice its one-second median
  flat_hi       the spectral flatness of 2-8 kHz
  corr_*, width_*  the channels' correlation and side over mid (dB) of low 56-250, lowmid 250-700, presence
  the family's  mix_audit.py's own: the third-octave curve (thirds), corr_low120 / corr_all (400 ms windows), the mono
                fold-down loss, and the image per octave (width_oct, coh_oct, spread_oct; width_mid, coh_mid 250 Hz -
                8 kHz, spread_mid, flat_mid)
  per file      integrated loudness and LRA (ffmpeg), jump_max: how far a 3 s window stands over the median of the 30 s
                around it (the outliers Phase 6 caught), and for renders the conductor (rich_measure.py: how long the
                harmony stands, moves a minute)

--refs reads the recordings whose rhythm is 0.15 or less (work/refs/rich_conductor, Tools/presets/rich_measure.py) from
the NAS, three at a time at below-normal priority, one row each in work/audit/rich_calm_rows (resumable), then merges
them into Tools/audit/refs/rich_calm.json -- statistics only, no audio. The spoken introduction of the Sleep Concert
is left out (speech).

--set measures every WAV in the folder (files longer than 5.5 minutes in its subfolder long/ for the loudness range
only), reads set.json (render_set.py) for the presets' names and which are noise (exempt from the pitch rows), prints
the targets with Rich's quartiles, the set's median and its three worst, and writes <folder>/audit.json.
"""
import argparse
import glob
import importlib.util
import json
import multiprocessing
import os
import sys

import numpy as np
from scipy import signal
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "family"))
from family_constants import CONCERT_A, SAMPLE_RATE  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, '..', '..'))
TOOLS = os.path.normpath(os.path.join(REPO, '..', 'Family', 'tools'))   # the family's mix_audit.py
NAS = os.environ.get('RICH_ALBUMS', '')   # the folder of Robert Rich's albums, one folder per album
CONDUCTOR_ROWS = os.path.join(REPO, 'work', 'refs', 'rich_conductor')
ROWS = os.path.join(REPO, 'work', 'audit', 'rich_calm_rows')
REFS = os.path.join(HERE, 'refs', 'rich_calm.json')
SR = SAMPLE_RATE
STRETCH = 180.0          # seconds of a stretch
RENDER_SECONDS = 300.0   # a render's first five minutes
MAX_RHYTHM = 0.15
AUDIO = ('.flac', '.wav', '.mp3', '.m4a', '.ogg', '.aiff', '.aif')


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


ma = load('mix_audit', os.path.join(TOOLS, 'mix_audit.py'))
rm = load('rich_measure', os.path.join(REPO, 'Tools', 'presets', 'rich_measure.py'))
THIRDS = np.array(ma.THIRDS, dtype=float)

#: The bands of the time-resolved shares (name, low edge, high edge in Hz).
BANDS = (('sub', 0, 56), ('bass', 56, 141), ('warm', 141, 449), ('low60_250', 60, 250), ('mid', 449, 1425),
         ('pres', 1425, 5700), ('air', 5700, 24000))
#: BalanceMatch's bands (Balance.cpp): the third-octave curve folded at these edges.
BALANCE_EDGES = (0.0, 56.0, 141.0, 449.0, 1425.0, 5700.0, 1e9)
BALANCE_NAMES = ('sub', 'bass', 'lowmid', 'mid', 'pres', 'air')

#: The plan's targets (docs/PLAN_SOUND.md, section 3; recentred on the 159 calm recordings 18.11.2026): key, label, corridor low, high (None open), the limit no preset
#: may pass ('under' or 'over', value, or None), exempt for noise presets, where it is read ('set' or 'long').
TARGETS = [
    ('bass_med', 'bass 56-141 Hz, dB', -7.0, -5.4, ('under', -8.6), False, 'set'),  # the user's D, 18.11.2026
    ('low60_250_med', 'low 60-250 Hz, dB', -4.2, -2.8, ('under', -5.5), False, 'set'),
    ('sub_med', 'sub under 56 Hz, dB', -24.0, -18.5, ('over', -16.0), False, 'set'),
    ('pres_med', 'presence 1.4-5.7 kHz, dB', -25.0, -22.0, ('over', -19.0), False, 'set'),
    ('pres_p90', 'presence, loud tenth, dB', -18.5, -15.5, ('over', -13.5), False, 'set'),
    ('pres_over_low_med', 'presence over low, dB', -21.0, -17.5, ('over', -15.5), False, 'set'),
    ('air_med', 'air over 5.7 kHz, dB', -45.5, -38.5, ('under', -52.0), False, 'set'),  # Phase 7.1: it fell unseen
    ('pitch_sharp', 'pitch sharpness', 0.25, None, ('under', 0.20), True, 'set'),
    ('pitch_top5', 'energy in 5 pitch classes', 0.60, None, ('under', 0.48), True, 'set'),
    ('grit_pres', 'presence grit', None, 0.26, ('over', 0.32), False, 'set'),
    ('ticks_pres', 'presence ticks a minute', None, 165.0, ('over', 216.0), False, 'set'),
    ('corr_low', 'correlation 56-250 Hz', -0.1, 0.3, ('over', 0.5), False, 'set'),
    ('width_low', 'side/mid 56-250 Hz, dB', -3.0, 1.0, ('under', -5.0), False, 'set'),
    ('width_pres', 'side/mid 1.4-5.7 kHz, dB', -1.5, 1.5, ('under', -3.0), False, 'set'),
    ('coh_mid', 'coherence 250 Hz-8 kHz', 0.12, 0.28, ('under', 0.08), False, 'set'),
    ('mono_loss_db', 'mono fold-down loss, dB', -3.5, None, ('under', -4.5), False, 'set'),
    ('lra', 'loudness range (10 min), LU', 8.0, 13.0, ('under', 6.5), False, 'long'),
    ('jump_max', 'outlier over its 30 s, LU', None, 7.0, ('over', 9.0), False, 'set'),
    ('persist', 'harmony stands, s', 3.0, 6.0, None, False, 'set'),
    ('moves', 'harmony moves a minute', 7.0, 15.0, None, False, 'set'),
    # Phase 7.2 (5.2 step 5): the intervals among the notes sounding together (rich_measure.py), shares of their pairs
    ('iv_thirds', 'thirds of the pairs', 0.30, 0.42, None, True, 'set'),
    ('iv_fifths', 'fifths of the pairs', 0.18, 0.28, None, True, 'set'),
    ('iv_sevenths', 'minor sevenths of the pairs', 0.12, 0.25, None, True, 'set'),
]
#: the interval rows' keys in rich_measure.py's results
INTERVALS = {'iv_thirds': 'thirds', 'iv_fifths': 'fifths', 'iv_sevenths': 'sevenths'}


def low_priority():
    if sys.platform == 'win32':
        import ctypes
        ctypes.windll.kernel32.SetPriorityClass(ctypes.windll.kernel32.GetCurrentProcess(), 0x00004000)


def dbv(v):
    return 10.0 * np.log10(np.maximum(v, 1e-20))


def bandpass(x, lo, hi):
    sos = signal.butter(4, [lo, hi], btype='band', fs=SR, output='sos')
    return signal.sosfiltfilt(sos, x, axis=-1)


def band_shares(thirds):
    """BalanceMatch's six shares (dB of the whole) from a third-octave curve, the way mix_audit.balance_ranges folds it."""
    p = 10.0 ** (np.array(thirds, dtype=float) / 10.0)
    return [float(10.0 * np.log10(max(p[(THIRDS >= BALANCE_EDGES[k]) & (THIRDS < BALANCE_EDGES[k + 1])].sum() / p.sum(),
                                      1e-12))) for k in range(6)]


def norm_thirds(thirds):
    """The curve against the whole (dB), so that two recordings compare at equal loudness."""
    p = 10.0 ** (np.array(thirds, dtype=float) / 10.0)
    return 10.0 * np.log10(np.maximum(p / p.sum(), 1e-12))


def measure_stretch(x):
    """Every measure of one stretch (2, N) at SR."""
    x = x / (np.sqrt(np.mean(x ** 2)) + 1e-12) * 0.05
    mono = 0.5 * (x[0] + x[1])
    r = {}
    # the shares per 3 s block
    n3 = int(3.0 * SR)
    spec = []
    for k in range(x.shape[1] // n3):
        f, p = signal.welch(x[:, k * n3:(k + 1) * n3], SR, nperseg=8192, axis=-1)
        spec.append(p.sum(axis=0))
    blocks = np.array(spec).T
    total = blocks.sum(axis=0)
    keep = total > np.median(total) * 10 ** (-1.5)
    shares = {}
    for name, lo, hi in BANDS:
        s = dbv(blocks[(f >= lo) & (f < hi)].sum(axis=0)[keep] / total[keep])
        shares[name] = s
        r[name + '_med'] = float(np.median(s))
        r[name + '_p10'] = float(np.percentile(s, 10))
        r[name + '_p90'] = float(np.percentile(s, 90))
    tilt = shares['pres'] - shares['low60_250']
    r['pres_over_low_med'] = float(np.median(tilt))
    r['pres_over_low_p90'] = float(np.percentile(tilt, 90))
    # the bass's fill, 10 s blocks
    n10 = int(10.0 * SR)
    edges = 40.0 * 2.0 ** (np.arange(17) / 6.0)
    fills, single = [], []
    for k in range(x.shape[1] // n10):
        f, p = signal.welch(x[:, k * n10:(k + 1) * n10], SR, nperseg=32768, axis=-1)
        p = p.sum(axis=0)
        sixth = np.array([p[(f >= edges[i]) & (f < edges[i + 1])].sum() for i in range(16)])
        if sixth.max() <= 0:
            continue
        fills.append(int((sixth > sixth.max() * 10 ** (-1.2)).sum()))
        single.append(float(sixth.max() / sixth.sum()))
    r['bass_fill'] = float(np.median(fills)) if fills else None
    r['bass_single'] = float(np.median(single)) if single else None
    # how clearly pitches stand
    top5, top1, sharp, ent = [], [], [], []
    for k in range(mono.size // n10):
        ff, pp = signal.welch(mono[k * n10:(k + 1) * n10], SR, nperseg=65536, noverlap=32768)
        sel = (ff >= 220.0) & (ff < 3520.0)
        idx = np.round(120.0 * np.log2(ff[sel] / CONCERT_A)).astype(int) % 120
        prof = np.bincount(idx, weights=pp[sel] * ff[sel], minlength=120)
        if prof.sum() <= 0:
            continue
        prof = prof / prof.sum()
        sm = prof + np.roll(prof, 1) + np.roll(prof, -1)
        work, got, sh = sm.copy(), [], []
        for _ in range(5):
            i = int(np.argmax(work))
            got.append(sm[i])
            sh.append(prof[i] / max(sum(prof[(i + d) % 120] for d in range(-5, 6)), 1e-12))
            for d in range(-5, 6):
                work[(i + d) % 120] = 0.0
        top5.append(float(sum(got)))
        top1.append(float(got[0] / max(sum(got), 1e-12)))
        sharp.append(float(np.mean(sh)))
        ent.append(float(-(prof * np.log(prof + 1e-12)).sum() / np.log(120.0)))
    for key, v in (('pitch_top5', top5), ('pitch_top1', top1), ('pitch_sharp', sharp), ('pitch_entropy', ent)):
        r[key] = float(np.median(v)) if v else None
    # the grit and the ticks
    for name, lo, hi in (('mid', 449, 1425), ('pres', 1425, 5700)):
        env = np.abs(signal.hilbert(bandpass(mono, lo, hi)))
        env = signal.resample_poly(env, 1, 48)   # 1 kHz
        fe, pe = signal.welch(env, 1000.0, nperseg=2048)
        r['grit_' + name] = float(np.sqrt(pe[(fe >= 20) & (fe < 150)].sum() * (fe[1] - fe[0])) / (env.mean() + 1e-12))
        fast = env[::10]   # 100 Hz
        slow = signal.medfilt(fast, 101)
        over = fast > slow * 2.0
        r['ticks_' + name] = float(np.sum(over[1:] & ~over[:-1]) / (fast.size / 100.0 / 60.0))
    hi = bandpass(mono, 2000, 8000)
    fh, ph = signal.welch(hi, SR, nperseg=4096)
    selh = (fh >= 2000) & (fh < 8000)
    r['flat_hi'] = float(np.exp(np.mean(np.log(ph[selh] + 1e-30))) / (np.mean(ph[selh]) + 1e-30))
    # the image per band
    for name, lo, hi in (('low', 56, 250), ('lowmid', 250, 700), ('pres', 1425, 5700)):
        lr = bandpass(x, lo, hi)
        l, rr = lr[0], lr[1]
        r['corr_' + name] = float(np.sum(l * rr) / (np.sqrt(np.sum(l * l) * np.sum(rr * rr)) + 1e-20))
        r['width_' + name] = float(dbv(np.sum((l - rr) ** 2) / (np.sum((l + rr) ** 2) + 1e-20)))
    # the family's own
    f, p = ma.power(x, SR, 1 << 15)
    r['thirds'] = ma.thirds(f, p)
    for name, v in zip(BALANCE_NAMES, band_shares(r['thirds'])):
        r['share_' + name] = v
    r['corr_low120'], r['corr_all'] = ma.correlation(x, SR)
    r['mono_loss_db'] = float(ma.mono_loss(x, SR))
    r.update(ma.imaging(x, SR))
    return r


def jump(series):
    """How far a 3 s window stands over the median of the 30 s around it, at most (LU)."""
    t = np.array([a for a, _ in series])
    s = np.array([b for _, b in series])
    if len(s) < 300:
        return None
    grid = s[::10]   # one a second
    tg = t[::10]
    out = []
    for i in range(len(grid)):
        if grid[i] <= -60.0:
            continue
        sel = (tg >= tg[i] - 15.0) & (tg <= tg[i] + 15.0) & (grid > -60.0)
        out.append(grid[i] - np.median(grid[sel]))
    return float(np.max(out)) if out else None


def merge(stretches):
    """A recording's value per measure: the median over its stretches (lists element by element)."""
    out = {}
    for k in stretches[0]:
        vals = [s.get(k) for s in stretches]
        if isinstance(vals[0], list):
            cols = list(zip(*[v for v in vals if v is not None]))
            out[k] = [float(np.median([c for c in col if c is not None])) if any(c is not None for c in col) else None
                      for col in cols]
        else:
            num = [v for v in vals if v is not None]
            out[k] = float(np.median(num)) if num else None
    return out


# --------------------------------------------------------------------------------------------- Rich's recordings


def calm_recordings():
    """Rich's recordings whose rhythm is MAX_RHYTHM or less, as files on the NAS: [(album, track, path, conductor)]."""
    out = []
    for fpath in sorted(glob.glob(os.path.join(CONDUCTOR_ROWS, '*.json'))):
        d = json.load(open(fpath, encoding='utf-8'))
        if d.get('rhythm', 1.0) > MAX_RHYTHM or 'Spoken' in d.get('track', ''):
            continue
        hits = [h for h in glob.glob(os.path.join(NAS, glob.escape(d['album']), glob.escape(d['track']) + '.*'))
                if h.lower().endswith(AUDIO)]
        if hits:
            out.append((d['album'], d['track'], hits[0], d))
    return out


def measure_recording(item):
    low_priority()
    album, track, path, cond = item
    dest = os.path.join(ROWS, '%s__%s.json' % (album, track))
    if os.path.exists(dest):
        return track, 'kept'
    try:
        lufs, lra, tp, loud20, series = ma.ebur128(path)
        dur = series[-1][0] if series else 0.0
        if dur < 120.0:
            return track, 'too short'
        if dur >= 3 * STRETCH + 60.0:
            starts = [max(0.0, min(dur - STRETCH, c * dur - STRETCH / 2)) for c in (0.2, 0.5, 0.8)]
        elif dur >= 2 * STRETCH:
            starts = [0.0, dur - STRETCH]
        else:
            starts = [0.0]
        parts = []
        for s in starts:
            x = ma.decode(path, SR, start=s, dur=min(STRETCH, dur))
            if x.shape[1] >= 60 * SR and np.max(np.abs(x)) > 1e-4:
                parts.append(measure_stretch(x))
        if not parts:
            return track, 'silent'
        r = merge(parts)
        r.update(album=album, track=track, seconds=round(dur, 1), stretches=len(parts), lufs=lufs, lra=lra,
                 true_peak=tp, jump_max=jump(series), rhythm=cond.get('rhythm'), persist=cond.get('persist'),
                 moves=cond.get('moves'))
        os.makedirs(ROWS, exist_ok=True)
        json.dump(r, open(dest, 'w', encoding='utf-8'), indent=0)
        return track, 'bass %.1f pres %.1f sharp %.2f corr_low %.2f lra %.1f' % (
            r['bass_med'], r['pres_med'], r['pitch_sharp'] or -1, r['corr_low'], lra)
    except Exception as e:   # a file ffmpeg cannot read, said aloud
        return track, 'failed: %s' % str(e)[:160]


def build_refs(jobs):
    items = calm_recordings()
    print('%d calm recordings (rhythm <= %.2f) found on the NAS' % (len(items), MAX_RHYTHM), flush=True)
    low_priority()
    with multiprocessing.Pool(jobs) as pool:
        for i, (track, msg) in enumerate(pool.imap_unordered(measure_recording, items)):
            print('%4d/%d %-50s %s' % (i + 1, len(items), track[:50], msg), flush=True)
    rows = [json.load(open(p, encoding='utf-8')) for p in sorted(glob.glob(os.path.join(ROWS, '*.json')))]
    os.makedirs(os.path.dirname(REFS), exist_ok=True)
    json.dump({'name': 'Robert Rich, arhythmic', 'source': 'Tools/audit/sound_audit.py --refs: his recordings with a '
               'rhythm of %.2f or less (rich_measure.py), three stretches of %d s each' % (MAX_RHYTHM, STRETCH),
               'count': len(rows), 'rows': rows}, open(REFS, 'w', encoding='utf-8'), indent=0)
    print('%d rows -> %s' % (len(rows), REFS))


def refs_rows():
    if not os.path.exists(REFS):
        return []
    rows = json.load(open(REFS, encoding='utf-8'))['rows']
    # the intervals from his conductor rows (measured before the interval rows were in the audit)
    for r in rows:
        if 'iv_thirds' in r:
            continue
        cpath = os.path.join(CONDUCTOR_ROWS, '%s__%s.json' % (r.get('album'), r.get('track')))
        if os.path.exists(cpath):
            c = json.load(open(cpath, encoding='utf-8'))
            for key, src in INTERVALS.items():
                r[key] = c.get(src)
    return rows


# --------------------------------------------------------------------------------------------- the engine's tables


def tables():
    rows = refs_rows()
    if not rows:
        sys.exit('no references yet: run --refs first')
    sh = np.array([band_shares(r['thirds']) for r in rows if r.get('thirds')])
    q1, med, q3 = (np.percentile(sh, q, axis=0) for q in (25, 50, 75))
    fmt = lambda v: ', '.join('%.1ff' % x for x in v)
    print('Robert Rich, arhythmic: %d recordings (bands under 56, 56-141, 141-449, 449-1425, 1425-5700, over 5700)'
          % len(sh))
    print('  quartiles   BalanceLo = { %s };' % fmt(q1))
    print('              BalanceHi = { %s };' % fmt(q3))
    print('  medians                 { %s }' % fmt(med))
    # the plan's corridor: bass and low mids median -1 .. +1.5, presence and air q1 .. median, sub and mids quartiles
    lo = [q1[0], med[1] - 1.0, med[2] - 1.0, q1[3], q1[4], q1[5]]
    hi = [q3[0], med[1] + 1.5, med[2] + 1.5, q3[3], med[4], med[5]]
    print('  corridor    BalanceLo = { %s };' % fmt(lo))
    print('              BalanceHi = { %s };' % fmt(hi))
    img = []
    for octs in ma.IMAGE_BANDS:
        idx = [ma.OCTAVES.index(c) for c in octs]
        img.append([np.mean([r['width_oct'][i] for i in idx]) for r in rows
                    if r.get('width_oct') and all(r['width_oct'][i] is not None for i in idx)])
    print('image bands %s' % ', '.join('/'.join(str(c) for c in o) for o in ma.IMAGE_BANDS))
    print('  quartiles   ImageLo = { %s };' % fmt([np.percentile(v, 25) for v in img]))
    print('              ImageHi = { %s };' % fmt([np.percentile(v, 75) for v in img]))
    print('  medians               { %s }' % fmt([np.percentile(v, 50) for v in img]))
    for key, label in (('bass_med', 'floor: bass 56-141 (3 s blocks)'), ('sub_med', 'floor: sub under 56'),
                       ('pres_med', 'tamer: presence 1425-5700'), ('air_med', 'tamer: air over 5700')):
        v = np.percentile([r[key] for r in rows if r.get(key) is not None], [25, 50, 75])
        print('  %-36s q1 %6.1f  median %6.1f  q3 %6.1f' % (label, v[0], v[1], v[2]))
    print('  the tamer\'s aims (median + 1 dB): presence %.1f, air %.1f'
          % (np.median([r['pres_med'] for r in rows]) + 1.0, np.median([r['air_med'] for r in rows]) + 1.0))


# --------------------------------------------------------------------------------------------- a set of renders


def measure_render(item):
    low_priority()
    path, long_only = item
    try:
        lufs, lra, tp, loud20, series = ma.ebur128(path)
        r = {'lufs': lufs, 'lra': lra, 'true_peak': tp, 'seconds': series[-1][0] if series else 0.0,
             'jump_max': jump(series)}
        if not long_only:
            x = ma.decode(path, SR, start=0.0, dur=RENDER_SECONDS)
            r.update(measure_stretch(x))
            c = rm.measure_file(path)
            if c:
                r['persist'], r['moves'] = c.get('persist'), c.get('moves')
                for key, src in INTERVALS.items():
                    r[key] = c.get(src)
        return path, r
    except Exception as e:
        return path, {'error': str(e)[:200]}


def corridor_text(lo, hi):
    if lo is not None and hi is not None:
        return '%g .. %g' % (lo, hi)
    return ('>= %g' % lo) if lo is not None else ('<= %g' % hi)


def passes(v, lo, hi):
    return v is not None and (lo is None or v >= lo) and (hi is None or v <= hi)


def beyond(v, limit):
    if limit is None or v is None:
        return False
    side, x = limit
    return v < x if side == 'under' else v > x


def summarise(files, manifest):
    """Per target: the set's median, pass, the presets beyond the limit, the three worst."""
    out = {}
    for key, label, lo, hi, limit, exempt, where in TARGETS:
        vals = []
        for stem, r in files.items():
            if bool(r.get('long')) != (where == 'long'):
                continue
            if exempt and manifest.get(stem, {}).get('noise'):
                continue
            if r.get(key) is not None:
                vals.append((r[key], stem))
        if not vals:
            out[key] = None
            continue
        med = float(np.median([v for v, _ in vals]))
        centre = lo if hi is None else hi if lo is None else 0.5 * (lo + hi)
        if limit is not None:
            worst = sorted(vals, key=lambda t: t[0] if limit[0] == 'under' else -t[0])[:3]
        else:
            worst = sorted(vals, key=lambda t: -abs(t[0] - centre))[:3]
        out[key] = {'median': med, 'pass': passes(med, lo, hi), 'n': len(vals),
                    'beyond': [s for v, s in vals if beyond(v, limit)], 'worst': [[s, v] for v, s in worst]}
    return out


def short(stem, manifest):
    return manifest.get(stem, {}).get('name', stem)[:22]


def print_set(summary, manifest):
    rows = refs_rows()
    print('%-30s %-14s %-22s %8s  %-5s %s' % ('row', 'target', 'Rich q1 / med / q3', 'set', 'pass', 'beyond the limit, '
                                                                                         'and the worst three'))
    for key, label, lo, hi, limit, exempt, where in TARGETS:
        s = summary.get(key)
        rv = [r[key] for r in rows if r.get(key) is not None]
        rich = '%6.2f %6.2f %6.2f' % tuple(np.percentile(rv, [25, 50, 75])) if rv else '-'
        if s is None:
            print('%-30s %-14s %-22s %8s' % (label, corridor_text(lo, hi), rich, '-'))
            continue
        worst = ', '.join('%s %.2f' % (short(st, manifest), v) for st, v in s['worst'])
        lim = '' if limit is None else '%d of %d %s %g; ' % (len(s['beyond']), s['n'], limit[0], limit[1])
        print('%-30s %-14s %-22s %8.2f  %-5s %s%s' % (label, corridor_text(lo, hi), rich, s['median'],
                                                     'yes' if s['pass'] else 'NO', lim, worst))


def audit_set(folder, jobs):
    manifest = {}
    mpath = os.path.join(folder, 'set.json')
    if os.path.exists(mpath):
        manifest = json.load(open(mpath, encoding='utf-8')).get('files', {})
    items = [(p, False) for p in sorted(glob.glob(os.path.join(folder, '*.wav')))]
    items += [(p, True) for p in sorted(glob.glob(os.path.join(folder, 'long', '*.wav')))]
    print('%d renders in %s' % (len(items), folder), flush=True)
    low_priority()
    files = {}
    with multiprocessing.Pool(jobs) as pool:
        for path, r in pool.imap_unordered(measure_render, items):
            stem = os.path.splitext(os.path.basename(path))[0]
            if 'long' == os.path.basename(os.path.dirname(path)):
                stem = 'long/' + stem
                r['long'] = True
            files[stem] = r
            print('  measured %s%s' % (stem, ' -- ' + r['error'] if 'error' in r else ''), flush=True)
    summary = summarise(files, manifest)
    json.dump({'files': files, 'summary': summary}, open(os.path.join(folder, 'audit.json'), 'w', encoding='utf-8'),
              indent=0)
    print_set(summary, manifest)


def report(folder):
    """The table again from <folder>/audit.json (after the references or the targets changed)."""
    manifest = {}
    mpath = os.path.join(folder, 'set.json')
    if os.path.exists(mpath):
        manifest = json.load(open(mpath, encoding='utf-8')).get('files', {})
    path = os.path.join(folder, 'audit.json')
    files = json.load(open(path, encoding='utf-8'))['files']
    summary = summarise(files, manifest)
    json.dump({'files': files, 'summary': summary}, open(path, 'w', encoding='utf-8'), indent=0)
    print_set(summary, manifest)


def compare(a, b):
    A = json.load(open(os.path.join(a, 'audit.json'), encoding='utf-8'))['summary']
    B = json.load(open(os.path.join(b, 'audit.json'), encoding='utf-8'))['summary']
    print('%-30s %-14s %10s %10s   %s' % ('row', 'target', os.path.basename(a)[:10], os.path.basename(b)[:10],
                                         'beyond the limit'))
    for key, label, lo, hi, limit, exempt, where in TARGETS:
        sa, sb = A.get(key), B.get(key)
        fa = '%7.2f %s' % (sa['median'], '+' if sa['pass'] else '-') if sa else '-'
        fb = '%7.2f %s' % (sb['median'], '+' if sb['pass'] else '-') if sb else '-'
        na = '%d/%d' % (len(sa['beyond']), sa['n']) if sa else '-'
        nb = '%d/%d' % (len(sb['beyond']), sb['n']) if sb else '-'
        print('%-30s %-14s %10s %10s   %s -> %s' % (label, corridor_text(lo, hi), fa, fb, na, nb))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--refs', action='store_true', help="measure Rich's calm recordings from the NAS")
    ap.add_argument('--tables', action='store_true', help="the engine's tables from the references")
    ap.add_argument('--set', help='a folder of renders')
    ap.add_argument('--report', help="the table again from a folder's audit.json")
    ap.add_argument('--compare', nargs=2, metavar=('A', 'B'), help='two audited folders side by side')
    ap.add_argument('--jobs', type=int, default=3)
    a = ap.parse_args()
    if a.refs:
        build_refs(a.jobs)
    if a.tables:
        tables()
    if a.set:
        audit_set(a.set, a.jobs)
    if a.report:
        report(a.report)
    if a.compare:
        compare(*a.compare)


if __name__ == '__main__':
    main()
