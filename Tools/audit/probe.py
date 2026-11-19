"""A phase's cause probe (docs/PLAN_SOUND.md): presets rendered with single stages changed, measured like the audit.

Every variant of every preset is rendered from a cold start for --seconds, three at once at below-normal priority with
the GPU flag held (render_set.py's way), and measured with sound_audit.py's time-resolved rows; the table prints each
variant's rows and its change against the first variant.

    python Tools/audit/probe.py work/audit/probe71 --preset "Choir Psalm" --preset "Scan Bow" --seconds 120
        --variant base --variant tame0:tame=0 --variant bright-:bright+=-0.1 [--rows bass_med,pres_med]

A variant is name[:key=value,key=value,...]; key+=d adds d to the preset's own value (read from Presets.inc);
mod=<matrix> replaces the preset's modulation (mod= alone: none); exe=<file in bin/msvc> renders it with another
build (a diagnostic one, copied beside zodi_render.exe so it finds its libraries). A variant with nothing changed renders the preset
again: two of them show how far a cold start scatters by itself.
Renders are kept: a rerun measures what is there and renders only what is missing.
"""
import argparse
import importlib.util
import json
import os
import re
import subprocess
import sys
import time
from concurrent.futures import ProcessPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, '..', '..'))
PRESETS_INC = os.path.join(REPO, 'Core', 'src', 'Presets.inc')
ROWS = ('lufs', 'bass_med', 'low60_250_med', 'sub_med', 'pres_med', 'pres_p90', 'pres_over_low_med', 'grit_pres',
        'ticks_pres', 'pitch_sharp', 'pitch_top5')


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


rs = load('render_set', os.path.join(HERE, 'render_set.py'))


def presets():
    """Presets.inc as [(name, {key: value})] in the bank's order."""
    out = []
    pat = re.compile(r'^\s*\{ "([^"]+)", "[^"]*", "([^"]*)"')
    for line in open(PRESETS_INC, encoding='utf-8'):
        m = pat.match(line)
        if m:
            vals = {}
            for kv in m.group(2).split(';'):
                if '=' in kv:
                    k, v = kv.split('=', 1)
                    vals[k] = float(v)
            out.append((m.group(1), vals))
    return out


def resolve(sets, own):
    """key=value and key+=d (against the preset's own value) into --set arguments."""
    out = []
    for kv in sets:
        if '+=' in kv:
            k, d = kv.split('+=', 1)
            if k not in own:
                raise SystemExit('%s is not in the preset: give it as %s=value' % (k, k))
            out.append('%s=%.6g' % (k, own[k] + float(d)))
        else:
            out.append(kv)
    return out


def measure(path):
    sa = load('sound_audit', os.path.join(HERE, 'sound_audit.py'))
    sa.low_priority()
    lufs, lra, tp, loud20, series = sa.ma.ebur128(path)
    r = {'lufs': lufs, 'lra': lra, 'jump_max': sa.jump(series)}
    r.update(sa.measure_stretch(sa.ma.decode(path, sa.SR, start=0.0, dur=sa.RENDER_SECONDS)))
    return path, r


def render(jobs, workers):
    todo = [j for j in jobs if not os.path.exists(j[1])]
    if not todo:
        return True
    if os.path.exists(rs.PAUSE):
        print('GPU_PAUSE.txt stands: nothing rendered')
        return False
    if os.path.exists(rs.FLAG):
        print('GPU busy:', open(rs.FLAG, encoding='utf-8', errors='replace').read().strip())
        return False
    with open(rs.FLAG, 'w', encoding='utf-8') as f:
        f.write('Zodiacal (GranularSynth) cause probe, Tools/audit/probe.py, started %s\n' % time.ctime())
    running, lowered = [], set()
    print('%d renders to do' % len(todo), flush=True)
    try:
        while todo or running:
            if os.path.exists(rs.PAUSE):
                for proc, dest in running:
                    proc.kill()
                    proc.wait()
                print('paused by GPU_PAUSE.txt', flush=True)
                return False
            while todo and len(running) < workers:
                cmd, dest = todo.pop(0)
                proc = subprocess.Popen(cmd + ['--out', dest + '.part.wav'], cwd=REPO, stdout=subprocess.DEVNULL,
                                        stderr=subprocess.DEVNULL, creationflags=rs.BELOW_NORMAL | rs.NO_WINDOW)
                running.append((proc, dest))
            for item in list(running):
                proc, dest = item
                if proc.pid not in lowered and proc.poll() is None and rs.gpu_class_below_normal(proc.pid):
                    lowered.add(proc.pid)
                if proc.poll() is not None:
                    running.remove(item)
                    if proc.returncode == 0 and os.path.exists(dest + '.part.wav'):
                        os.replace(dest + '.part.wav', dest)
                        print('  ', os.path.basename(dest), flush=True)
                    else:
                        print('  FAILED', os.path.basename(dest), proc.returncode, flush=True)
            time.sleep(1.0)
    finally:
        for proc, dest in running:
            proc.kill()
        if os.path.exists(rs.FLAG) and 'cause probe' in open(rs.FLAG, encoding='utf-8', errors='replace').read():
            os.remove(rs.FLAG)
    return True


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('out')
    ap.add_argument('--preset', action='append', required=True, help='a name or an index')
    ap.add_argument('--variant', action='append', required=True, help='name[:key=value,key+=d,...]')
    ap.add_argument('--seconds', type=float, default=120.0)
    ap.add_argument('--workers', type=int, default=3)
    ap.add_argument('--rows', default=','.join(ROWS))
    a = ap.parse_args()
    bank = presets()
    index = {n: i for i, (n, _) in enumerate(bank)}
    out = os.path.abspath(a.out)
    os.makedirs(out, exist_ok=True)
    jobs, cells = [], []
    for p in a.preset:
        i = int(p) if p.isdigit() else index[p]
        name, own = bank[i]
        for v in a.variant:
            vname, _, spec = v.partition(':')
            sets = resolve([s for s in spec.split(',') if s], own)
            dest = os.path.join(out, '%05d_%s__%s.wav' % (i, name.replace(' ', '_'), vname))
            exe = rs.EXE
            for kv in [s for s in sets if s.startswith('exe=')]:
                exe = os.path.join(os.path.dirname(rs.EXE), kv[4:])
            cmd = [exe, '--preset', str(i), '--seconds', '%g' % a.seconds]
            for kv in sets:
                if kv.startswith('exe='):
                    continue
                cmd += ['--mod', kv[4:]] if kv.startswith('mod=') else ['--set', kv]
            jobs.append((cmd, dest))
            cells.append((name, vname, ' '.join(sets), dest))
    if not render(jobs, a.workers):
        return 3
    with ProcessPoolExecutor(max_workers=a.workers) as ex:
        results = dict(ex.map(measure, [c[3] for c in cells]))
    rows = a.rows.split(',')
    print('%-14s %-10s' % ('preset', 'variant') + ''.join('%11s' % r[:11] for r in rows))
    base = {}
    for name, vname, sets, dest in cells:
        r = results[dest]
        base.setdefault(name, r)
        b = base[name]
        line = '%-14s %-10s' % (name[:14], vname[:10])
        for k in rows:
            v = r.get(k)
            if v is None:
                line += '%11s' % '-'
            elif b is r:
                line += '%11.2f' % v
            else:
                line += '%+11.2f' % (v - b[k]) if b.get(k) is not None else '%11.2f' % v
        print(line)
    json.dump({os.path.basename(c[3]): {'preset': c[0], 'variant': c[1], 'sets': c[2], 'rows': results[c[3]]}
               for c in cells}, open(os.path.join(out, 'probe.json'), 'w', encoding='utf-8'), indent=1)
    print('the first variant absolute, the others as changes against it; probe.json beside the renders')
    return 0


if __name__ == '__main__':
    sys.exit(main())
