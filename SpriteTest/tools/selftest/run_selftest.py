#!/usr/bin/env python3
"""Run the SELFTEST build of SpriteTest headless in BlastEm, one run per
screen segment.

The SELFTEST ROM (out_st/rom_selftest.bin, built by build_selftest.bat)
scripts its own joypad input and dumps VDP state to cart SRAM. A segment
counter persisted in the SRAM file makes consecutive emulator runs advance
through the 22 screen scripts (see src/main.c, #ifdef SELFTEST). This
runner wipes the SRAM directory, runs the emulator once per segment, and
copies each resulting save.sram to <out>/cap_<NN>_<name>.bin.

IMPORTANT - BlastEm batch mode: `blastem rom -b N` runs N MILLISECONDS of
wall clock, NOT N frames, and then kills the emulation wherever it is
(discovered the hard way: runs die mid-dump when the budget expires).
Budgets below are sized generously (~1300 emulated frames per 1000 ms for
this ROM) and every capture is verified two ways:
  * header magic + segment number + expected screen id;
  * heartbeat (SRAM 0x7000, last frame the ROM ticked) must be past the
    segment's dump frame - proves the ROM was alive when it dumped.

Usage:
    python run_selftest.py [--out DIR] [--blastem PATH] [--list]

Paths default to repo-relative locations; the BlastEm binary path can
also come from the BLASTEM environment variable.
"""
import argparse
import os
import shutil
import subprocess
import sys

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
ROM = os.path.join(REPO, 'out_st', 'rom_selftest.bin')
DEFAULT_BLASTEM = os.environ.get(
    'BLASTEM',
    r'C:\Emulators\Sega\blastem\blastem.exe')

# One entry per SELFTEST segment (src/main.c stSegments). DUMP_AT is the
# frame of the segment's ST_DUMP_MARK; BUDGET_MS is the wall-clock budget
# passed to blastem -b (milliseconds, NOT frames - see module docstring).
NAMES = ['01_sheet', '02_sprite', '03_menu', '04_view_checker',
         '05_view_browse', '06_anim', '07_anml_run', '08_anml_step',
         '09_move', '10_coll_overlap', '11_coll_sweep', '12_scene',
         '13_scene_edit', '14_edit', '15_edit_export', '16_palette',
         '17_scene_stadium_v1', '18_scene_stadium_v2', '19_view_stadium',
         '20_view_crowd', '21_view_roof', '22_view_pitch']
DUMP_AT = [40, 60, 80, 120, 130, 150, 180, 130,
           190, 160, 230, 150, 180, 140, 160, 130,
           160, 170, 170, 170, 170, 170]
SCREENS = [0, 1, 2, 3, 3, 4, 9, 9,
           5, 6, 6, 8, 8, 10, 10, 7,
           8, 8, 3, 3, 3, 3]
BUDGET_MS = [d * 3 + 600 for d in DUMP_AT]


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--out', default=os.path.join(
        os.path.dirname(os.path.abspath(__file__)), 'captures'),
        help='capture output directory (default: tools/selftest/captures)')
    ap.add_argument('--blastem', default=DEFAULT_BLASTEM,
                    help='path to blastem.exe (or set BLASTEM env var)')
    ap.add_argument('--list', action='store_true',
                    help='list segment names and exit')
    args = ap.parse_args()

    if args.list:
        for n, d_, b in zip(NAMES, DUMP_AT, BUDGET_MS):
            print('%s (dump frame %d, budget %d ms)' % (n, d_, b))
        return

    if not os.path.exists(ROM):
        sys.exit('ROM missing: %s - run build_selftest.bat first' % ROM)
    if not os.path.exists(args.blastem):
        sys.exit('BlastEm missing: %s - set --blastem or BLASTEM' %
                 args.blastem)
    os.makedirs(args.out, exist_ok=True)

    # BlastEm names the SRAM file after the ROM file basename.
    sram_dir = os.path.join(os.environ.get('LOCALAPPDATA', ''), 'blastem',
                            'rom_selftest')
    sram = os.path.join(sram_dir, 'save.sram')

    if os.path.isdir(sram_dir):
        shutil.rmtree(sram_dir)          # clean counter -> segment 0

    for i, (name, dump_at, budget) in enumerate(zip(NAMES, DUMP_AT,
                                                    BUDGET_MS)):
        r = subprocess.run([args.blastem, ROM, '-b', str(budget)],
                           cwd=os.path.dirname(args.blastem),
                           capture_output=True, text=True, timeout=120)
        if r.returncode != 0:
            print('run', i, 'FAILED rc=', r.returncode)
            print(r.stdout[-500:], r.stderr[-500:])
            sys.exit(1)
        if not os.path.exists(sram):
            print('run', i, ': save.sram missing!')
            print(r.stdout[-500:])
            sys.exit(1)
        dst = os.path.join(args.out, 'cap_%s.bin' % name)
        shutil.copy(sram, dst)
        d = open(dst, 'rb').read()
        heartbeat = (d[0x7000] << 8) | d[0x7001]
        ok = (d[:4] == b'STV2' and d[4] == i and d[5] == SCREENS[i]
              and heartbeat >= dump_at)
        print('%s: magic=%s seg=%d screen=%d catIdx=%d heartbeat=%d '
              '(dump at %d) %s' %
              (name, d[:4], d[4], d[5], (d[6] << 8) | d[7], heartbeat,
               dump_at, 'OK' if ok else 'BAD'))
        if not ok:
            sys.exit(1)
    print('all %d captures done -> %s' % (len(NAMES), args.out))


if __name__ == '__main__':
    main()
