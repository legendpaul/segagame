#!/usr/bin/env python3
"""Visual regression test for SpriteTest.

Builds the SELFTEST ROM, captures every screen segment headless via
run_selftest.py, renders each capture with render_dump.py, and diffs the
frames pixel-by-pixel against the golden baselines in
tools/selftest/baselines/ (the verified stv3 frame set).

Usage:
    python regress.py                      # build + capture + render + diff
    python regress.py --no-build           # reuse out_st/rom_selftest.bin
    python regress.py --tolerance 8        # allow per-channel diff <= 8
    python regress.py --max-diff-frac 0.01 # allow <=1% differing pixels
    python regress.py --update-baselines   # bless current renders as golden

Exit code 0 iff every segment matches its baseline within tolerance.
"""
import argparse
import os
import shutil
import subprocess
import sys

from PIL import Image, ImageChops

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
BASELINES = os.path.join(HERE, 'baselines')
RUNNER = os.path.join(HERE, 'run_selftest.py')
RENDERER = os.path.join(HERE, 'render_dump.py')

sys.path.insert(0, HERE)
from run_selftest import NAMES  # segment names are the single source of truth

# Segments whose backgrounds need a companion tile bank (stadium scene
# backgrounds are too big for the dump windows; the renderer maps the
# bank at the staging base stored in the dump header).
BANKS = {
    '17_scene_stadium_v1': ['--bank=%s' % os.path.join(REPO, 'src',
                                                       'stadium_win_v1.inc')],
    '18_scene_stadium_v2': ['--bank=%s' % os.path.join(REPO, 'src',
                                                       'stadium_win_v2.inc')],
}


def build_selftest():
    env = ('set OS=Windows_NT&& set PATH=C:\\Program Files\\Java\\jdk-24\\bin;'
           '%PATH%&& build_selftest.bat')
    r = subprocess.run(['cmd', '//c', env], cwd=REPO,
                       capture_output=True, text=True)
    sys.stdout.write(r.stdout[-2000:])
    if r.returncode != 0:
        sys.stdout.write(r.stderr[-2000:])
        sys.exit('selftest build FAILED')
    if 'Warning' in r.stdout or 'warning' in r.stdout:
        print('NOTE: build emitted warnings (see above)')


def diff_images(render_path, base_path):
    """Return (n_diff_pixels, max_channel_diff, total_pixels)."""
    a = Image.open(render_path).convert('RGB')
    b = Image.open(base_path).convert('RGB')
    if a.size != b.size:
        return (-1, 255, a.size[0] * a.size[1])
    diff = ImageChops.difference(a, b)
    data = diff.tobytes()
    n_diff = 0
    max_d = 0
    for i in range(0, len(data), 3):
        d = max(data[i], data[i + 1], data[i + 2])
        if d:
            n_diff += 1
            if d > max_d:
                max_d = d
    return (n_diff, max_d, a.size[0] * a.size[1])


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--no-build', action='store_true',
                    help='skip the selftest rebuild')
    ap.add_argument('--tolerance', type=int, default=0,
                    help='max allowed per-channel pixel difference (default 0)')
    ap.add_argument('--max-diff-frac', type=float, default=0.0,
                    help='max allowed fraction of differing pixels (default 0)')
    ap.add_argument('--update-baselines', action='store_true',
                    help='copy current renders over the golden baselines')
    ap.add_argument('--out', default=os.path.join(HERE, 'regress_captures'),
                    help='scratch dir for captures+renders')
    args = ap.parse_args()

    if not args.no_build:
        print('== building selftest ROM ==')
        build_selftest()

    print('== capturing %d segments headless ==' % len(NAMES))
    r = subprocess.run([sys.executable, RUNNER, '--out', args.out],
                       capture_output=True, text=True)
    sys.stdout.write(r.stdout)
    if r.returncode != 0:
        sys.stdout.write(r.stderr[-2000:])
        sys.exit('capture FAILED')

    print('== rendering + diffing against baselines ==')
    os.makedirs(args.out, exist_ok=True)
    failures = []
    for name in NAMES:
        cap = os.path.join(args.out, 'cap_%s.bin' % name)
        png = os.path.join(args.out, '%s.png' % name)
        r = subprocess.run([sys.executable, RENDERER, cap, png]
                           + BANKS.get(name, []),
                           capture_output=True, text=True)
        if r.returncode != 0:
            print('%s: render FAILED' % name)
            print(r.stdout[-300:], r.stderr[-300:])
            failures.append(name)
            continue
        base = os.path.join(BASELINES, '%s.png' % name)
        if args.update_baselines:
            shutil.copy(png, base)
            print('%s: baseline updated' % name)
            continue
        if not os.path.exists(base):
            print('%s: NO BASELINE (run --update-baselines)' % name)
            failures.append(name)
            continue
        n_diff, max_d, total = diff_images(png, base)
        if n_diff < 0:
            print('%s: FAIL size mismatch vs baseline' % name)
            failures.append(name)
            continue
        frac = n_diff / total if total else 0.0
        ok = max_d <= args.tolerance and frac <= args.max_diff_frac
        print('%s: diff_pixels=%d (%.4f%%) max_channel_diff=%d %s'
              % (name, n_diff, 100 * frac, max_d,
                 'OK' if ok else 'FAIL'))
        if not ok:
            failures.append(name)

    if args.update_baselines:
        print('baselines updated in %s' % BASELINES)
        return
    if failures:
        print('REGRESSION FAIL: %s' % ', '.join(failures))
        sys.exit(1)
    print('REGRESSION PASS: all %d screens match baselines' % len(NAMES))


if __name__ == '__main__':
    main()
