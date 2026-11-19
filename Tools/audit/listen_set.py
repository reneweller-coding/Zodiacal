"""A phase's listening set (docs/PLAN_SOUND.md): the audit set's renders of the fifteen the user knows, as played from
a cold start, each at -16.8 LUFS integrated, Rich's five anchors from the ear test beside them.

    python Tools/audit/listen_set.py work/audit/p71 work/renders/hoerprobe6 [--seconds 180] [--long "Choir Psalm"]

The renders are levelled one by one so the user compares sound, not level (the bank's own gains wait for Phase 7.4);
the few peaks over -1 dBFS go through ear_test.py's 10 ms limiter. --long adds one of the set's ten-minute renders whole
(Phase 7.3: the slow form is heard over minutes). The anchors (work/renders/vorhoertest/Rich_*.wav,
his recordings) are copied, never published.
"""
import argparse
import glob
import json
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import ear_test as et  # noqa: E402  (its loudness, limiter and writer)

REPO = et.REPO
ANCHORS = os.path.join(REPO, 'work', 'renders', 'vorhoertest')


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('renders', help='a folder render_set.py wrote')
    ap.add_argument('out')
    ap.add_argument('--seconds', type=float, default=180.0, help='from the start; the first minute counts')
    ap.add_argument('--long', help="a preset of the set's ten-minute renders, added whole")
    a = ap.parse_args()
    files = json.load(open(os.path.join(a.renders, 'set.json'), encoding='utf-8'))['files']
    heard = json.load(open(os.path.join(HERE, 'audit_set.json'), encoding='utf-8'))['presets']
    names = [p['name'] for p in heard if p['why'] == 'hoerprobe5']
    os.makedirs(a.out, exist_ok=True)
    report = {}
    for k, name in enumerate(names, 1):
        stem = next(s for s, f in files.items() if f['name'] == name)
        x = et.ma.decode(os.path.join(a.renders, stem + '.wav'), et.SR, start=0.0, dur=a.seconds)
        before = et.lufs(x)
        x = x * 10.0 ** ((et.TARGET_LUFS - before) / 20.0)
        x, cut = et.limit(x)
        dest = os.path.join(a.out, '%02d_%s.wav' % (k, name.replace(' ', '_')))
        et.write(dest, x)
        report[os.path.basename(dest)] = {'played_lufs': round(before, 2), 'limiter_db': round(cut, 2)}
        print('%-26s played at %6.1f LUFS, limiter %.1f dB' % (os.path.basename(dest), before, cut), flush=True)
    if a.long:
        path = next(iter(glob.glob(os.path.join(a.renders, 'long', '*_%s.wav' % a.long.replace(' ', '_')))), None)
        if path is None:
            print('no ten-minute render of %s in %s' % (a.long, os.path.join(a.renders, 'long')))
            return 1
        x = et.ma.decode(path, et.SR, start=0.0, dur=None)
        before = et.lufs(x)
        x, cut = et.limit(x * 10.0 ** ((et.TARGET_LUFS - before) / 20.0))
        dest = os.path.join(a.out, '%02d_%s_10min.wav' % (len(names) + 1, a.long.replace(' ', '_')))
        et.write(dest, x)
        report[os.path.basename(dest)] = {'played_lufs': round(before, 2), 'limiter_db': round(cut, 2)}
        print('%-26s played at %6.1f LUFS, limiter %.1f dB' % (os.path.basename(dest), before, cut), flush=True)
    for p in sorted(glob.glob(os.path.join(ANCHORS, 'Rich_*.wav'))):
        shutil.copy2(p, os.path.join(a.out, os.path.basename(p)))
    json.dump(report, open(os.path.join(a.out, 'levels.json'), 'w', encoding='utf-8'), indent=1)
    print('%d renders and the anchors at %.1f LUFS -> %s' % (len(names), et.TARGET_LUFS, a.out))
    return 0


if __name__ == '__main__':
    sys.exit(main())
