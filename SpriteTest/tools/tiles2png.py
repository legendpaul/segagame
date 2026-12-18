"""Convert Genesis 4bpp tile data (.inc or .bin) into an indexed PNG.

Inverse of png2tiles.py - same conventions as the MicroRetroDodgeball
tools: 8x8 tiles, 4bpp, one u32 per row, MSB nibble = leftmost pixel,
index 0 transparent, column-major hardware tile order. The output PNG is
mode "P" so pixel values ARE the Genesis colour indices 0..15 (a grey
ramp palette is attached for viewing); png2tiles.py reads them back
losslessly, making the round trip byte-identical.

Usage:
  python tiles2png.py sprite.inc -o sprite.png --width-tiles 4
  python tiles2png.py sprite.bin -o sprite.png --width-tiles 2
"""

import argparse
from pathlib import Path

import numpy as np
from PIL import Image

from png2tiles import parse_inc  # shared .inc parser


def bin_to_tiles(path: Path) -> list:
    data = path.read_bytes()
    if not data or len(data) % 32:
        raise SystemExit(f"{path}: {len(data)} bytes - not a multiple of 32")
    values = [int.from_bytes(data[i:i + 4], "big") for i in range(0, len(data), 4)]
    return [values[i:i + 8] for i in range(0, len(values), 8)]


def tiles_to_indices(tiles: list, width_tiles: int) -> np.ndarray:
    """Unpack column-major tiles into a (h, w) index canvas."""
    n = len(tiles)
    if width_tiles < 1 or n % width_tiles:
        raise SystemExit(f"{n} tiles cannot fill a {width_tiles}-tile-wide "
                         "canvas")
    height_tiles = n // width_tiles
    arr = np.zeros((height_tiles * 8, width_tiles * 8), dtype=np.uint8)
    for i, rows in enumerate(tiles):
        tx, ty = i // height_tiles, i % height_tiles   # column-major
        for y, value in enumerate(rows):
            for x in range(8):
                arr[ty * 8 + y][tx * 8 + x] = (value >> (28 - x * 4)) & 0xF
    return arr


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("input", type=Path, help=".inc (C text) or .bin (raw)")
    ap.add_argument("-o", "--output", type=Path, required=True)
    ap.add_argument("--width-tiles", type=int, required=True,
                    help="sprite width in 8x8 tiles (SPRITE_SIZE w)")
    args = ap.parse_args(argv)

    if args.input.suffix.lower() == ".bin":
        tiles = bin_to_tiles(args.input)
    else:
        tiles = parse_inc(args.input)
    arr = tiles_to_indices(tiles, args.width_tiles)

    img = Image.fromarray(arr, mode="P")
    # Grey ramp viewing palette; index 0 stays black (transparent on hardware).
    img.putpalette([c for i in range(16) for c in (i * 16, i * 16, i * 16)]
                   + [0] * (768 - 48))
    img.save(args.output)
    print(f"Wrote {args.output} ({len(tiles)} tiles, "
          f"{arr.shape[1]}x{arr.shape[0]}, mode 'P')")


if __name__ == "__main__":
    main()
