"""The ear test of Phase 7.0 (docs/PLAN_SOUND.md, 5.0): four presets the user knows, as they are and moved offline to
Robert Rich's calm median -- the targets heard before any code is written for them.

    python Tools/audit/ear_test.py [--out work/renders/vorhoertest]

  A  as it is (work/renders/hoerprobe5: 120 s after a 20 s warm-up)
  B  its third-octave curve matched to the median of Rich's arhythmic recordings (Tools/audit/refs/rich_calm.json):
     the difference smoothed over three thirds, at most +-12 dB (+-8 left Choir Psalm's and Scan Bow's presence
     4 dB over his), measured again and corrected once more, then the wide bands' 3 s block medians to his, as one
     minimum-phase FIR -- the bass at his median (the user's choice, 18.11.2026), the presence and the sub with it
  C  B with wide lows: under 300 Hz the side raised to Rich's median width of 56-250 Hz by adding the mid turned by
     90 degrees (a Hilbert pair: the mid is untouched, nothing is lost in mono), the presence band's side +1.5 dB
  D  B with the bass (56-141 Hz) at Rich's upper quartile instead of his median: measured over all 159 calm
     recordings his median turned out to be where Zodiacal's bass already is (-8.6 against -8.1 dB), so the user's
     choice is checked by ear against one step more

and five one-minute excerpts of Rich's recordings as anchors (the user agreed to them, 18.11.2026). Everything at one
integrated loudness, -16.8 LUFS (the family's level: quieter, the bass is heard less), the few peaks over -1 dBFS
taken down by a 10 ms look-ahead limiter (the report says by how much), 24-bit WAV. The excerpts stay
in work/ (git ignores it): they are his recordings, for listening here only, never published.
"""
import argparse
import glob
import importlib.util
import json
import os
import subprocess

import numpy as np
from scipy import signal
import sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "family"))
from family_constants import PLAYED_LUFS, SAMPLE_RATE  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, '..', '..'))
SR = SAMPLE_RATE
TARGET_LUFS = PLAYED_LUFS
PRESETS = ['Choir Psalm', 'Haze Drone', 'Scan Bow', 'Cloud Bowl']
NAS = os.environ.get('RICH_ALBUMS', '')   # the folder of Robert Rich's albums, one folder per album
ANCHORS = [('Nest', '01 - Memories Of Wandering, Part 1'), ('Inner Landscapes', '04 - Part 4'),
           ('Humidity - Three Concerts', '1.01 - Lost Caverns Of Caryatis'),
           ('Perpetual - A Somnium Continuum', '02 - Perpetual Part 2'),
           ('Below Zero', '04 - Star Maker (The Myth Of Creation)')]
MAX_DB = 12.0
CEILING = 10.0 ** (-1.0 / 20.0)
LOW_SPLIT, PRES_LO, PRES_HI, PRES_SIDE_DB = 300.0, 1425.0, 5700.0, 1.5


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


sa = load('sound_audit', os.path.join(HERE, 'sound_audit.py'))
ma = sa.ma
LOG_THIRDS = np.log2(sa.THIRDS)


def lufs(x):
    """Integrated loudness, BS.1770-4 (400 ms blocks every 100 ms, gates at -70 LUFS and 10 LU under)."""
    k = ma.kweight(x, SR)
    n, hop = int(0.4 * SR), int(0.1 * SR)
    z = np.array([np.mean(k[:, s:s + n] ** 2, axis=1).sum() for s in range(0, k.shape[1] - n, hop)])
    lk = -0.691 + 10.0 * np.log10(np.maximum(z, 1e-20))
    z = z[lk > -70.0]
    rel = -0.691 + 10.0 * np.log10(np.mean(z)) - 10.0
    z = z[-0.691 + 10.0 * np.log10(np.maximum(z, 1e-20)) > rel]
    return float(-0.691 + 10.0 * np.log10(np.mean(z)))


def curve(x):
    """The third-octave curve against the whole, dB (sound_audit.norm_thirds of mix_audit's curve)."""
    f, p = ma.power(x, SR, 1 << 15)
    return sa.norm_thirds(ma.thirds(f, p))


def smooth(d):
    p = np.concatenate([[d[0]], d, [d[-1]]])
    return 0.25 * p[:-2] + 0.5 * p[1:-1] + 0.25 * p[2:]


def minphase(gain_db, n=1 << 17, taps=16384):
    """A minimum-phase FIR whose magnitude follows gain_db (per third octave, held beyond the ends): the real
    cepstrum of the log magnitude, folded."""
    f = np.fft.rfftfreq(n, 1.0 / SR)
    g = np.interp(np.log2(np.maximum(f, 1.0)), LOG_THIRDS, gain_db)
    logmag = g / 20.0 * np.log(10.0)
    cep = np.fft.irfft(logmag, n)
    w = np.zeros(n)
    w[0], w[n // 2] = 1.0, 1.0
    w[1:n // 2] = 2.0
    h = np.fft.irfft(np.exp(np.fft.rfft(cep * w)), n)[:taps]
    fade = int(taps * 0.1)
    h[-fade:] *= 0.5 * (1.0 + np.cos(np.linspace(0.0, np.pi, fade)))
    return h


def apply(x, h):
    return np.stack([signal.fftconvolve(c, h)[:x.shape[1]] for c in x])


#: the six wide bands (sound_audit.BANDS without low60_250) and the thirds each one holds
WIDE = [b for b in sa.BANDS if b[0] != 'low60_250']
WIDE_OF = np.array([next(i for i, (_, lo, hi) in enumerate(WIDE) if lo <= c < hi) for c in sa.THIRDS])


def block_medians(x):
    """The wide bands' shares (dB of the whole), the median over 3 s blocks -- the audit's own measure."""
    n3 = int(3.0 * SR)
    spec = []
    for k in range(x.shape[1] // n3):
        f, p = signal.welch(x[:, k * n3:(k + 1) * n3], SR, nperseg=8192, axis=-1)
        spec.append(p.sum(axis=0))
    blocks = np.array(spec).T
    total = blocks.sum(axis=0)
    keep = total > np.median(total) * 10 ** (-1.5)
    return np.array([np.median(10.0 * np.log10(np.maximum(blocks[(f >= lo) & (f < hi)].sum(axis=0)[keep] / total[keep],
                                                            1e-20))) for _, lo, hi in WIDE])


def match(x, target, wide):
    """B: x moved to the target curve (two passes over the thirds, smoothed), then the wide bands' block medians to
    Rich's (three passes): a long-term curve weighs the loud blocks, the audit reads the median block."""
    d = np.clip(smooth(target - curve(x)), -MAX_DB, MAX_DB)
    y = apply(x, minphase(d))
    d = np.clip(d + smooth(target - curve(y)), -MAX_DB, MAX_DB)
    for _ in range(3):
        y = apply(x, minphase(d))
        e = wide - block_medians(y)
        d = np.clip(d + smooth(e[WIDE_OF]), -MAX_DB, MAX_DB)
    return apply(x, minphase(d)), d


def zero_phase(x, kind, edges):
    sos = signal.butter(4, edges, btype=kind, fs=SR, output='sos')
    return signal.sosfiltfilt(sos, x, axis=-1)


def widen(x, width_db):
    """C: under LOW_SPLIT the side raised to width_db (side over mid) with the mid's Hilbert transform; the presence
    band's side up PRES_SIDE_DB."""
    low = zero_phase(x, 'low', LOW_SPLIT)
    rest = x - low
    m, s = 0.5 * (low[0] + low[1]), 0.5 * (low[0] - low[1])
    hm = np.imag(signal.hilbert(m))
    pm, ps, ph, cross = np.mean(m * m), np.mean(s * s), np.mean(hm * hm), np.mean(s * hm)
    want = pm * 10.0 ** (width_db / 10.0)
    k = 0.0
    if ps < want and ph > 0:   # ps + 2 k cross + k^2 ph = want
        k = (-cross + np.sqrt(cross * cross + ph * (want - ps))) / ph
    s2 = s + k * hm
    low = np.stack([m + s2, m - s2])
    pres = zero_phase(rest, 'band', [PRES_LO, PRES_HI])
    pm2, ps2 = 0.5 * (pres[0] + pres[1]), 0.5 * (pres[0] - pres[1]) * 10.0 ** (PRES_SIDE_DB / 20.0)
    return low + (rest - pres) + np.stack([pm2 + ps2, pm2 - ps2]), k


def limit(x):
    """x under CEILING: the gain each sample needs, its minimum over 10 ms around it, averaged over 10 ms (so the
    average never passes the need at a peak). Returns the limited signal and the deepest cut in dB."""
    from scipy.ndimage import minimum_filter1d, uniform_filter1d
    need = np.minimum(1.0, CEILING / np.maximum(np.max(np.abs(x), axis=0), 1e-12))
    if need.min() >= 1.0:
        return x, 0.0
    w = int(0.01 * SR)
    g = uniform_filter1d(minimum_filter1d(need, w), w)
    g = np.minimum(g, need)
    return x * g, float(-20.0 * np.log10(g.min()))


def write(path, x):
    cmd = [ma.ffmpeg(), '-v', 'error', '-y', '-f', 'f32le', '-ar', str(SR), '-ac', '2', '-i', '-', '-c:a', 'pcm_s24le',
           path]
    subprocess.run(cmd, input=np.ascontiguousarray(x.T, dtype=np.float32).tobytes(), check=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--out', default=os.path.join(REPO, 'work', 'renders', 'vorhoertest'))
    a = ap.parse_args()
    rows = sa.refs_rows()
    if not rows:
        raise SystemExit('no references: run sound_audit.py --refs first')
    target = np.median(np.array([sa.norm_thirds(r['thirds']) for r in rows if r.get('thirds')]), axis=0)
    width_db = float(np.median([r['width_low'] for r in rows if r.get('width_low') is not None]))
    wide = np.array([np.median([r[n + '_med'] for r in rows if r.get(n + '_med') is not None]) for n, _, _ in WIDE])
    more = float(np.percentile([r['bass_med'] for r in rows], 75)) - wide[1]   # D: the bass at his upper quartile
    target_d, wide_d = target.copy(), wide.copy()
    target_d[WIDE_OF == 1] += more
    wide_d[1] += more
    print("Rich's calm median: %d recordings, side over mid 56-250 Hz %.1f dB" % (len(rows), width_db))
    os.makedirs(a.out, exist_ok=True)
    made = {}
    for name in PRESETS:
        src = glob.glob(os.path.join(REPO, 'work', 'renders', 'hoerprobe5', '*_' + name.replace(' ', '_') + '.wav'))[0]
        x = ma.decode(src, SR)
        b, d = match(x, target, wide)
        c, k = widen(b, width_db)
        dd, _ = match(x, target_d, wide_d)
        stem = name.replace(' ', '_')
        made[stem + '_A'], made[stem + '_B'], made[stem + '_C'], made[stem + '_D'] = x, b, c, dd
        print('%-12s B: %s' % (name, ' '.join('%+.0f' % v for v in d)))
        print('%-12s C: the mid turned by 90 degrees added to the side at %.2f' % ('', k))
    for i, (album, track) in enumerate(ANCHORS):
        hits = [h for h in glob.glob(os.path.join(NAS, glob.escape(album), glob.escape(track) + '.*'))
                if h.lower().endswith(sa.AUDIO)]
        if not hits:
            print('anchor not found:', album, track)
            continue
        dur = ma.ebur128(hits[0], peak=False)[4][-1][0]
        start = max(0.0, 0.4 * dur - 30.0)
        x = ma.decode(hits[0], SR, start=start, dur=60.0)
        fade = np.ones(x.shape[1])
        nf = int(1.5 * SR)
        fade[:nf] = np.linspace(0.0, 1.0, nf)
        fade[-nf:] = np.linspace(1.0, 0.0, nf)
        made['Rich_%d_%s' % (i + 1, track.split(' - ', 1)[-1].replace(' ', '_').replace(',', ''))] = x * fade
        print('anchor %d: %s / %s from %.0f s' % (i + 1, album, track, start))
    loud = {k: lufs(v) for k, v in made.items()}
    print('every file at %.1f LUFS' % TARGET_LUFS)
    report = {}
    for k, v in made.items():
        y, cut = limit(v * 10.0 ** ((TARGET_LUFS - loud[k]) / 20.0))
        if cut > 0.0:
            print('  %-34s peaks limited by up to %.1f dB' % (k, cut))
        path = os.path.join(a.out, k + '.wav')
        write(path, y)
        if not k.startswith('Rich'):
            report[k] = sa.measure_stretch(y)
    json.dump(report, open(os.path.join(a.out, 'measures.json'), 'w', encoding='utf-8'), indent=0)
    print('D: the bass %+.1f dB over B (his upper quartile)' % more)
    keys = ('bass_med', 'low60_250_med', 'sub_med', 'pres_med', 'pres_p90', 'pres_over_low_med', 'corr_low',
            'width_low', 'width_pres', 'mono_loss_db')
    print('%-18s' % '' + ' '.join('%9s' % k[:9] for k in keys))
    rich = ' '.join('%9.2f' % np.median([r[k] for r in rows if r.get(k) is not None]) for k in keys)
    print('%-18s%s' % ('Rich median', rich))
    for k, r in report.items():
        print('%-18s' % k[:18] + ' '.join('%9.2f' % r[q] for q in keys))


if __name__ == '__main__':
    main()
