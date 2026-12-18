#!/usr/bin/env python3
"""Render a SpriteTest SELFTEST SRAM dump (cap_XX.bin) back to a
640x448 PNG frame, entirely off-device.

SRAM map (written by selftest_dump() in src/main.c):
    0x0000  header: 'STV2', segment, screen, catIdx, state vars (32B)
    0x0020  CRAM (64 colours, 128B)
    0x00A0  tile windows: [count u8] then per window
            {base u16, count u16, count*32B data}; window 0 = helper
            tiles (checker/plain/corner, solids, court, grid, cursor),
            the rest = tile ranges of every live sprite
    0x1800  VRAM region 0xB400..0xFFFF (font tiles 1440+, BG nametables,
            sprite table)
    0x7010  u16 stadium bank staging base (tile index)
    0x7800  EDIT export block (only when X was pressed; see
            tools/extract_export.py)

Stadium scene backgrounds are too large for the window area, so their
tile pixels are NOT dumped. Pass the generated bank instead:
    python render_dump.py cap_17.bin 17.png --bank ../src/stadium_win_v1.inc
The bank's tiles are mapped starting at the staging base read from the
dump header (0x7010); use --bank path:BASE to override.

Compositing honours VDP priority bits, back to front:
    BG_B prio0, BG_A prio0, sprites prio0, BG_B prio1, BG_A prio1,
    sprites prio1. (For all pre-stadium segments every plane entry is
    prio 0 and every sprite prio 1, so this reproduces the old renderer
    exactly while supporting the stadium roof overlay.)

--ascii additionally prints a coarse 80x28 luminance map so quick checks
can be done without opening the PNG.
"""
import re
import struct
import sys

from PIL import Image

cap_path, out_path = sys.argv[1], sys.argv[2]
want_ascii = '--ascii' in sys.argv[3:]

# --bank path[:BASE] (repeatable): companion tile banks for indices that
# are not part of the dump (stadium window banks staged below 1440).
banks = []          # list of (base, [tile_bytes...])
for arg in sys.argv[3:]:
    if not arg.startswith('--bank='):
        continue
    spec = arg[len('--bank='):]
    path, _, base_s = spec.rpartition(':')
    if not path or not base_s.isdigit():   # no numeric :BASE suffix
        path, base_s = spec, None
    text = open(path, encoding='ascii').read()
    tiles = []
    for row in re.findall(r"\{ ((?:0x[0-9A-Fa-f]{8},? ){7}0x[0-9A-Fa-f]{8},?) \},",
                          text):
        words = re.findall(r"0x[0-9A-Fa-f]{8}", row)
        tiles.append(b''.join(struct.pack('>I', int(w, 16)) for w in words))
    banks.append((int(base_s) if base_s else None, tiles))
    print('bank %s: %d tiles (base %s)' % (path, len(tiles),
                                           base_s or 'AUTO'))

d = open(cap_path, 'rb').read()
assert d[:4] == b'STV2', 'bad magic'

segment, screen = d[4], d[5]
catIdx = struct.unpack('>H', d[6:8])[0]
posX = struct.unpack('>h', d[8:10])[0]
posY = struct.unpack('>h', d[10:12])[0]
collBX = struct.unpack('>h', d[12:14])[0]
collBY = struct.unpack('>h', d[14:16])[0]
menuIdx = struct.unpack('>H', d[20:22])[0]
animFrame = struct.unpack('>H', d[22:24])[0]
teamPalIdx, bgMode, collOverlap = d[24], d[25], d[26]
collBIdx = struct.unpack('>H', d[28:30])[0]
sceneIdx, anmlIdx = d[30], d[31]
stadiumBase = struct.unpack('>H', d[0x7010:0x7012])[0]

CRAM = d[0x20:0x20 + 128]
REGION_OFF = 0x1800
REGION_BASE = 0xB400

nwin = d[0xA0]
windows = []
p = 0xA1
for _ in range(nwin):
    base, count = struct.unpack('>HH', d[p:p + 4])
    windows.append((base, count, d[p + 4: p + 4 + count * 32]))
    p += 4 + count * 32

w0base, w0count, w0data = windows[0]
print('windows=%d window0 base=%d count=%d' % (nwin, w0base, w0count))
print('  first helper tile =', w0data[0:32].hex())

resolved_banks = []
for base, tiles in banks:
    resolved_banks.append((stadiumBase if base is None else base, tiles))
for base, tiles in resolved_banks:
    print('  bank mapped at tile %d..%d' % (base, base + len(tiles) - 1))


def tile_bytes(tile):
    if tile >= REGION_BASE // 32:
        off = REGION_OFF + tile * 32 - REGION_BASE
        return d[off:off + 32]
    for (base, count, data) in windows:
        if base <= tile < base + count:
            off = (tile - base) * 32
            return data[off:off + 32]
    for (base, tiles) in resolved_banks:
        if base <= tile < base + len(tiles):
            return tiles[tile - base]
    return bytes(32)


def region_word(addr):
    off = REGION_OFF + (addr - REGION_BASE)
    return struct.unpack('>H', d[off:off + 2])[0]


def color(idx):
    v = struct.unpack('>H', CRAM[idx * 2:idx * 2 + 2])[0]
    r = ((v >> 1) & 7) * 255 // 7
    g = ((v >> 5) & 7) * 255 // 7
    b = ((v >> 9) & 7) * 255 // 7
    return (r, g, b)


def tile_pixel(tile_idx, x, y):
    tb = tile_bytes(tile_idx)
    row = struct.unpack('>I', tb[y * 4:y * 4 + 4])[0]
    return (row >> (28 - x * 4)) & 0xF


W, H = 320, 224
img = Image.new('RGB', (W, H))
px = img.load()

BG_A, BG_B, SPR = 0xE000, 0xC000, 0xF400

sprites = []
cur, seen = 0, 0
while seen < 80:
    y = region_word(SPR + cur * 8)
    sl = region_word(SPR + cur * 8 + 2)
    attr = region_word(SPR + cur * 8 + 4)
    x = region_word(SPR + cur * 8 + 6)
    link = sl & 0x7F
    sz = (sl >> 8) & 0xF
    sprites.append((x - 128, y - 128, ((sz >> 2) & 3) + 1, (sz & 3) + 1, attr))
    if link == 0 or link > 79:
        break
    cur = link
    seen += 1
sprites_r = list(reversed(sprites))


def plane_pixel(plane, prio, pxx, py):
    """Opaque colour at (pxx,py) on `plane` with the given priority, or
    None. Plane entries with the other priority are invisible here."""
    e = region_word(plane + (py // 8 * 64 + pxx // 8) * 2)
    if ((e >> 15) & 1) != prio:
        return None
    pix = tile_pixel(e & 0x7FF, pxx % 8, py % 8)
    if not pix:
        return None
    return color(((e >> 13) & 3) * 16 + pix)


def sprite_pixel(prio, pxx, py):
    """Topmost opaque sprite colour at the given priority, or None."""
    best = None
    for (sx, sy, wt, ht, attr) in sprites_r:
        if (attr >> 15) & 1 != prio:
            continue
        if sx <= pxx < sx + wt * 8 and sy <= py < sy + ht * 8:
            lx, ly = pxx - sx, py - sy
            if attr & 0x1000:
                lx = wt * 8 - 1 - lx
            if attr & 0x0800:
                ly = ht * 8 - 1 - ly
            t = (attr & 0x7FF) + (lx // 8) * ht + (ly // 8)
            pix = tile_pixel(t, lx % 8, ly % 8)
            if pix:
                best = color(((attr >> 13) & 3) * 16 + pix)
    return best


for py in range(H):
    for pxx in range(W):
        # VDP layer order, front to back (first opaque layer wins).
        best = (sprite_pixel(1, pxx, py) or
                plane_pixel(BG_A, 1, pxx, py) or
                plane_pixel(BG_B, 1, pxx, py) or
                sprite_pixel(0, pxx, py) or
                plane_pixel(BG_A, 0, pxx, py) or
                plane_pixel(BG_B, 0, pxx, py))
        px[pxx, py] = best if best else color(0)

img2 = img.resize((W * 2, H * 2), Image.NEAREST)
img2.save(out_path)
print('rendered %s | seg=%d screen=%d catIdx=%d pos=(%d,%d) animFrame=%d '
      'team=%d bg=%d overlap=%d scene=%d anml=%d sprites=%d stadiumBase=%d'
      % (out_path, segment, screen, catIdx, posX, posY, animFrame,
         teamPalIdx, bgMode, collOverlap, sceneIdx, anmlIdx, len(sprites),
         stadiumBase))

if want_ascii:
    small = img.convert('L').resize((80, 28))
    ramp = ' .:-=+*#%@'
    sp = small.load()
    for yy in range(28):
        print(''.join(ramp[min(9, sp[xx, yy] * 10 // 256)]
                      for xx in range(80)))
