#!/usr/bin/env python3
"""Extract a SpriteTest EDIT export block from a BlastEm save.sram.

In the EDIT screen, pressing X dumps the current sprite's full tile set
(all 16 tiles, or fewer for smaller sprites) to cart SRAM at 0x7800:

    'P' 'X' 'E' 'X'  catIdx u16be  numTiles u16be  tile data (numTiles*32B,
    big-endian u32 rows, column-major hardware order)

This tool reads that block and emits a catalog-ready .inc in the
player_isometric_tiles.inc style (u32[N][8], 0x%08x rows) - paste it into
the source tree, add a g_catalog[] row and rebuild to persist an in-ROM
pixel edit. See docs/AI_EMULATOR_DRIVING.md for the full workflow.

Usage:
    python extract_export.py                       (reads BlastEm save.sram)
    python extract_export.py cap_15_edit_export.bin -o my_sprite.inc
    python extract_export.py save.sram --name tile_my_sprite -o out.inc
"""
import argparse
import os
import struct
import sys
from pathlib import Path

EXPORT_OFF = 0x7800

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from png2tiles import tiles_to_inc  # shared .inc emitter


def default_sram():
    return os.path.join(os.environ.get('LOCALAPPDATA', ''), 'blastem',
                        'rom_selftest', 'save.sram')


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('input', nargs='?', default=None,
                    help='save.sram or a cap_XX.bin capture '
                         '(default: BlastEm SRAM dir)')
    ap.add_argument('-o', '--output', type=Path, default=None,
                    help='.inc output path (default: <input>_export.inc)')
    ap.add_argument('--name', default='tile_export',
                    help='C array name (default: tile_export)')
    args = ap.parse_args(argv)

    src = args.input or default_sram()
    d = open(src, 'rb').read()
    if d[EXPORT_OFF:EXPORT_OFF + 4] != b'PXEX':
        raise SystemExit('%s: no PXEX export block at 0x%04X - press X in '
                         'the EDIT screen first' % (src, EXPORT_OFF))
    cat_idx, num_tiles = struct.unpack(
        '>HH', d[EXPORT_OFF + 4:EXPORT_OFF + 8])
    data = d[EXPORT_OFF + 8: EXPORT_OFF + 8 + num_tiles * 32]
    if len(data) != num_tiles * 32:
        raise SystemExit('%s: truncated export (%d of %d bytes)'
                         % (src, len(data), num_tiles * 32))

    values = [int.from_bytes(data[i:i + 4], 'big')
              for i in range(0, len(data), 4)]
    tiles = [values[i:i + 8] for i in range(0, len(values), 8)]

    out = args.output or Path(src).with_suffix('').with_name(
        Path(src).stem + '_export.inc')
    out.write_text(tiles_to_inc(tiles, args.name,
                                'EDIT export, catalog #%d' % cat_idx),
                   encoding='ascii')
    print('Wrote %s (catalog #%d, %d tiles)' % (out, cat_idx, num_tiles))


if __name__ == '__main__':
    main()
