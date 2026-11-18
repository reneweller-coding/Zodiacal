"""Renders the audit set (Tools/audit/audit_set.json) as played from a cold start, for sound_audit.py --set.

Every preset five minutes from its first sample (stepping through presets sounds like this: the first minute counts),
its own gain, the ceiling on; four of them ten minutes into <out>/long for the loudness range. Three renders at once at
below-normal priority, their GPU class below normal (D3DKMT); G:/Tools/Games/GPU_BELEGT.txt is held while they run, and
G:/Tools/Games/GPU_PAUSE.txt stops them between renders (a rerun resumes: finished files are kept). Writes set.json
beside the renders (file -> preset, index, noise) for the audit.

    python Tools/audit/render_set.py work/audit/base_0.6.0 [--workers 3] [--set key=value ...]

The set (written once by --make, kept in git so every phase renders the same presets): the fifteen of hoerprobe5 by
name, and nine drawn with the seed 7 from the rest of the bank, one from every mood and one more. A preset is "noise"
(exempt from the audit's pitch rows) when its palette is a field palette or its archetype is Dust.
"""
import argparse
import ctypes
import importlib.util
import json
import os
import random
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, '..', '..'))
EXE = os.path.join(REPO, 'bin', 'msvc', 'zodi_render.exe')
SET = os.path.join(HERE, 'audit_set.json')
FLAG, PAUSE = 'G:/Tools/Games/GPU_BELEGT.txt', 'G:/Tools/Games/GPU_PAUSE.txt'
BELOW_NORMAL, NO_WINDOW = 0x00004000, 0x08000000
SECONDS, LONG_SECONDS = 300, 600
#: hoerprobe5's fifteen (13.11.2026), the presets the user has heard most
HEARD = ['Cloud Bowl', 'Mosaic Chime', 'Dust Shard', 'Choir Psalm', 'Scan Bow', 'Haze Drone', 'Pulse Harp',
         'Scan River', 'Rain River', 'Breathing Night', 'Dust Hull', 'Breathing Engine', 'Frozen Ritual',
         'Haze Crackle', 'Mosaic Archive']
#: the ten-minute renders: the ear test's four
LONG = ['Choir Psalm', 'Haze Drone', 'Scan Bow', 'Cloud Bowl']


def bank():
    """The bank in Presets.inc's order: [(name, group, archetype word, field)] from make_presets.py."""
    spec = importlib.util.spec_from_file_location('make_presets', os.path.join(REPO, 'Tools', 'presets', 'make_presets.py'))
    mp = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mp)
    out = []
    for gi, g in enumerate(mp.GROUPS):
        for mi in range(len(mp.MOODS)):
            for ai, a in enumerate(mp.ARCHETYPES):
                name, gname, v, field = mp.preset(g, gi, a, ai, mi)
                out.append((name, gname, a[0], bool(field)))
    return out


def make_set():
    b = bank()
    index = {name: i for i, (name, _, _, _) in enumerate(b)}
    chosen = [index[n] for n in HEARD]
    r = random.Random(7)
    moods = sorted({g.split('/')[1] for _, g, _, _ in b})
    for mood in moods + [None]:
        pool = [i for i, (_, g, _, _) in enumerate(b) if i not in chosen and (mood is None or g.endswith('/' + mood))]
        chosen.append(r.choice(pool))
    presets = []
    for i in chosen:
        name, group, word, field = b[i]
        presets.append({'index': i, 'name': name, 'group': group, 'noise': field or word == 'Dust',
                        'why': 'hoerprobe5' if name in HEARD else 'drawn'})
    json.dump({'about': __doc__.split('\n')[0], 'seed': 7, 'seconds': SECONDS, 'long': LONG, 'presets': presets},
              open(SET, 'w', encoding='utf-8'), indent=1)
    print('%d presets -> %s' % (len(presets), SET))


def gpu_class_below_normal(pid):
    """D3DKMTSetProcessSchedulingPriorityClass(handle, BELOW_NORMAL); true once the process has opened the card."""
    k32 = ctypes.windll.kernel32
    h = k32.OpenProcess(0x0200 | 0x0400, False, pid)
    if not h:
        return False
    try:
        return ctypes.windll.gdi32.D3DKMTSetProcessSchedulingPriorityClass(h, 1) == 0
    finally:
        k32.CloseHandle(h)


def stem(p):
    return '%05d_%s' % (p['index'], p['name'].replace(' ', '_'))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('out', nargs='?')
    ap.add_argument('--workers', type=int, default=3)
    ap.add_argument('--set', action='append', default=[], help='key=value for every render')
    ap.add_argument('--make', action='store_true', help='write audit_set.json (once)')
    a = ap.parse_args()
    if a.make:
        make_set()
        return 0
    s = json.load(open(SET, encoding='utf-8'))
    out = os.path.abspath(a.out)
    os.makedirs(os.path.join(out, 'long'), exist_ok=True)
    jobs = []
    for p in s['presets']:
        jobs.append((p, os.path.join(out, stem(p) + '.wav'), s['seconds']))
    for p in s['presets']:
        if p['name'] in s['long']:
            jobs.append((p, os.path.join(out, 'long', stem(p) + '.wav'), LONG_SECONDS))
    json.dump({'files': {stem(p): {'index': p['index'], 'name': p['name'], 'noise': p['noise']} for p in s['presets']},
               'sets': a.set}, open(os.path.join(out, 'set.json'), 'w', encoding='utf-8'), indent=1)
    if os.path.exists(FLAG):
        print('GPU busy:', open(FLAG, encoding='utf-8', errors='replace').read().strip())
        return 3
    with open(FLAG, 'w', encoding='utf-8') as f:
        f.write('Zodiacal (GranularSynth) audit renders, Tools/audit/render_set.py, started %s\n' % time.ctime())
    running, lowered = [], set()
    todo = [j for j in jobs if not os.path.exists(j[1])]
    print('%d renders to do into %s' % (len(todo), out), flush=True)
    try:
        while todo or running:
            if os.path.exists(PAUSE):
                for proc, dest, _ in running:
                    proc.kill()
                    proc.wait()
                    if os.path.exists(dest + '.part.wav'):
                        os.remove(dest + '.part.wav')
                print('paused by GPU_PAUSE.txt %s' % time.ctime(), flush=True)
                return 4
            while todo and len(running) < a.workers:
                p, dest, secs = todo.pop(0)
                cmd = [EXE, '--preset', str(p['index']), '--seconds', str(secs), '--out', dest + '.part.wav']
                for kv in a.set:
                    cmd += ['--set', kv]
                proc = subprocess.Popen(cmd, cwd=REPO, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                                        creationflags=BELOW_NORMAL | NO_WINDOW)
                running.append((proc, dest, p['name']))
            for item in list(running):
                proc, dest, name = item
                if proc.pid not in lowered and proc.poll() is None and gpu_class_below_normal(proc.pid):
                    lowered.add(proc.pid)
                if proc.poll() is not None:
                    running.remove(item)
                    if proc.returncode == 0 and os.path.exists(dest + '.part.wav'):
                        os.replace(dest + '.part.wav', dest)
                        print('  %-40s done %s' % (os.path.relpath(dest, out), time.strftime('%H:%M:%S')), flush=True)
                    else:
                        print('  %-40s FAILED (%s)' % (os.path.relpath(dest, out), proc.returncode), flush=True)
            time.sleep(1)
    finally:
        if os.path.exists(FLAG) and 'audit renders' in open(FLAG, encoding='utf-8', errors='replace').read():
            os.remove(FLAG)
    return 0


if __name__ == '__main__':
    sys.exit(main())
