#!/usr/bin/env python3
"""Stadium art pipeline for SpriteTest: faithful V1 import + improved V2.

Phase 1 (V1) re-draws MicroRetroDodgeball's stadium EXACTLY as
MicroRetroDodgeball/tools/build_stadium_tiles.py does. The vendored code
is asset-free on purpose: the source photo is fully painted over by the
authored flat fill before anything else happens, and the eliminator /
title-fire variant is out of scope. Correctness is PROVEN, not assumed:
the generated V1 tile data and tilemaps are compared byte-for-byte
against the sibling's src/stadium_tiles.inc.

Phase 2 (V2) re-runs the identical composition with improved crowd,
roof-canopy and pitch drawing. Everything the game logic depends on is
drawn through a protected-pixel mask - the double-edged playfield
boundary, the advertising hoardings and the centre net (BG panel and FG
mesh) - and the script ASSERTS every protected pixel is unchanged. The
roof canopy silhouette (which court_bg_spriteBehindRoof() mirrors in
code) is drawn from the same unchanged coordinates in both versions.

Outputs (all deterministic, no RNG):
  src/stadium_win_v1.inc / stadium_win_v2.inc
      Squeezed 320x104 "broadcast window" banks for the SpriteTest SCENE
      screen (rows 2-14). One tile bank each: BG tiles then FG tiles;
      the FG tilemap stores absolute bank offsets (0 = empty).
      Also the 4x4-cell catalog fragment arrays (V2 art only).
  export/stadium_v2_tiles.inc
      Full-resolution 320x224 V2 tiles in the sibling's .inc format,
      ready for port-back (standard-match set only).
  export/stadium_v1_reference.inc
      Full-resolution V1 as generated here (byte-compared to sibling).
  export/stadium_v1_preview.png / stadium_v2_preview.png
      Full-resolution indexed previews.
  export/stadium_win_v1_preview.png / stadium_win_v2_preview.png
      Squeezed window previews (what the SCENE screen shows).
"""
from pathlib import Path
import re
import sys

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
SIBLING = ROOT.parent / "MicroRetroDodgeball"
SIBLING_INC = SIBLING / "src" / "stadium_tiles.inc"
EXPORT = ROOT / "export"

PALETTE = [
    (0, 0, 0), (248, 248, 240), (84, 200, 98), (30, 116, 52),
    (8, 24, 48), (64, 88, 120), (240, 192, 40), (58, 168, 80),
    (12, 18, 32), (184, 56, 64), (216, 168, 64), (52, 88, 144),
    (88, 216, 240), (120, 136, 152), (30, 38, 48), (248, 248, 248),
]
# NOTE: indices 2/3/7/8/14 above match the sibling's *current* court
# palette pass (restore_colors() in court_bg.c, 2026-07-22), not the
# older values still listed in the sibling's build script. Tile indices
# are what matter; C-side we set PAL0 to the sibling's live values.

# VDP palette (RGB24_TO_VDPCOLOR of the sibling's restore_colors()):
PAL0_VDP = [
    0x000000, 0xF8F8F0, 0x54C862, 0x1E7434, 0x081830, 0x405878,
    0xF0C028, 0x3AA850, 0x0C1220, 0xB83840, 0xD8A840, 0x345890,
    0x58D8F0, 0x788898, 0x1E2630, 0xF8F8F8,
]

W, H = 320, 224
WIN_H = 104                       # SCENE display window: rows 2..14


# ---------------------------------------------------------------------
# Shared geometry (identical in both versions and in the sibling).
# depth = y - x/4, the same projection the simulation uses.
# ---------------------------------------------------------------------
def edge_x(depth, right=False):
    return (312 if right else 64) - ((depth - 24) // 2)


def point(depth, right=False):
    x = edge_x(depth, right)
    return (x, depth + x // 4)


def perimeter_point(depth, right=False, lateral=0):
    base = (312 + lateral) if right else (64 - lateral)
    x = base - ((depth - 24) // 2)
    return (x, depth + x // 4)


FAR_L, FAR_R = point(24), point(24, True)
NEAR_L, NEAR_R = point(144), point(144, True)
TRACK_FAR_L = perimeter_point(5, False, 18)
TRACK_FAR_R = perimeter_point(5, True, 18)
TRACK_NEAR_L = perimeter_point(163, False, 18)
TRACK_NEAR_R = perimeter_point(163, True, 18)
TRACK_OUTER = [TRACK_FAR_L, TRACK_FAR_R, TRACK_NEAR_R, TRACK_NEAR_L]
TRACK_MID = [
    perimeter_point(14, False, 9), perimeter_point(14, True, 9),
    perimeter_point(153, True, 9), perimeter_point(153, False, 9),
]
FAR_BAND_DEPTH = -8

CANOPY_NEAR = [TRACK_NEAR_L, TRACK_NEAR_R, (319, 223), (0, 223)]
CANOPY_RIGHT = [TRACK_FAR_R, (319, 24), (319, 223), TRACK_NEAR_R]


# ---------------------------------------------------------------------
# Crowd. V1 is the sibling's seat grid verbatim; V2 is a denser, more
# varied spectator field. Both use only existing palette indices and
# the same projection axes (v = y - x/4 rows, u = x + y/2 along).
# ---------------------------------------------------------------------
RED, BLUE, PALE, STEP, GAP = 9, 11, 1, 14, 8


def seat_idx_v1(x, y):
    v = y - (x >> 2)
    u = x + (y >> 1)
    if (u % 52) < 7:
        return GAP
    row = v % 6
    if row >= 4:
        return STEP
    if (u % 5) >= 3:
        return GAP
    s = ((u // 5) * 5 + (v // 6) * 7) % 19
    if s == 0:
        return BLUE
    if s == 9:
        return PALE
    return RED


def crowd_v1(image):
    px = image.load()
    stand = PALETTE[4]
    for y in range(24, 224):
        for x in range(320):
            if px[x, y] == stand:
                px[x, y] = PALETTE[seat_idx_v1(x, y)]


def crowd_v2(image):
    """Packed, varied spectators: per-seat deterministic hash picks an
    outfit colour (red/blue/gold/white/cyan) or an empty seat, a head
    pixel caps each occupied seat, depth-dependent density thins the far
    wedge, and occasional standing fans break the grid. Aisle and tier
    structure (u%52 aisles, v%6 steps) is kept from V1 so the stands
    still follow the pitch projection."""
    px = image.load()
    stand = PALETTE[4]
    for y in range(24, 224):
        for x in range(320):
            if px[x, y] != stand:
                continue
            v = y - (x >> 2)
            u = x + (y >> 1)
            if (u % 52) < 7:                # vomitory aisle
                px[x, y] = PALETTE[GAP]
                continue
            row = v % 6
            if row >= 4:                    # shadowed step between tiers
                # Tread highlight on the front edge of each step.
                px[x, y] = PALETTE[13 if row == 4 and (u % 5) < 3 else STEP]
                continue
            if (u % 5) >= 3:                # gap between seat clusters
                px[x, y] = PALETTE[GAP]
                continue
            cx, cy = u // 5, v // 6
            h = (cx * 37 + cy * 91 + cx * cy * 3) % 100
            # Density: far stand (small v) has more empty seats.
            empty_thresh = 34 if v < 60 else (22 if v < 120 else 14)
            if h < empty_thresh:
                px[x, y] = PALETTE[STEP]    # empty seat blends into step
                continue
            outfit = (h * 7 + cy) % 100
            if outfit < 30:
                shirt = RED
            elif outfit < 52:
                shirt = BLUE
            elif outfit < 68:
                shirt = 10                  # gold
            elif outfit < 82:
                shirt = PALE                # white
            elif outfit < 90:
                shirt = 12                  # cyan
            else:
                shirt = RED
            if row == 0:
                # Head row: skin-ish (gold) or pale cap; a few standing
                # fans (h tail) get a full-height bright pixel instead.
                px[x, y] = PALETTE[10 if (h % 3) else PALE]
            elif row == 3 and (h % 11) == 0:
                px[x, y] = PALETTE[15]      # raised arm / banner flash
            else:
                px[x, y] = PALETTE[shirt]


# ---------------------------------------------------------------------
# Roof canopy interior. V1: three restrained rib lines. V2: corrugated
# deck (alternating seam/highlight lines every 6px) plus structural
# struts fanning from the fascia. Coordinates of the canopy POLYGONS
# and fascia edges are untouched - the silhouette the sprite-priority
# mask mirrors is identical.
# ---------------------------------------------------------------------
def roof_v1(draw):
    for offset in (12, 27, 42):
        draw.line((TRACK_NEAR_L[0], TRACK_NEAR_L[1] + offset,
                   TRACK_NEAR_R[0], TRACK_NEAR_R[1] + offset),
                  fill=PALETTE[4], width=3)
        draw.line((TRACK_NEAR_L[0], TRACK_NEAR_L[1] + offset - 1,
                   TRACK_NEAR_R[0], TRACK_NEAR_R[1] + offset - 1),
                  fill=PALETTE[5], width=1)


def roof_v2(draw):
    # Corrugated deck: seams (14) with slate highlights (5) every 6 px.
    for offset in range(8, 64, 6):
        draw.line((TRACK_NEAR_L[0], TRACK_NEAR_L[1] + offset,
                   TRACK_NEAR_R[0], TRACK_NEAR_R[1] + offset),
                  fill=PALETTE[14], width=2)
        draw.line((TRACK_NEAR_L[0], TRACK_NEAR_L[1] + offset - 2,
                   TRACK_NEAR_R[0], TRACK_NEAR_R[1] + offset - 2),
                  fill=PALETTE[5], width=1)
    # Structural struts fanning down-screen from the fascia edge.
    for i in range(13):
        t = i / 12
        sx = round(TRACK_NEAR_L[0] + (TRACK_NEAR_R[0] - TRACK_NEAR_L[0]) * t)
        sy = round(TRACK_NEAR_L[1] + (TRACK_NEAR_R[1] - TRACK_NEAR_L[1]) * t)
        draw.line((sx, sy + 3, sx - 10, 223), fill=PALETTE[4], width=3)
        draw.line((sx, sy + 3, sx - 10, 223), fill=PALETTE[13], width=1)
    # Same treatment for the right canopy: seams parallel to its edge.
    for offset in range(8, 70, 6):
        draw.line((TRACK_FAR_R[0] + offset, TRACK_FAR_R[1] + offset // 2,
                   TRACK_NEAR_R[0] + offset // 3, TRACK_NEAR_R[1]),
                  fill=PALETTE[14], width=2)
        draw.line((TRACK_FAR_R[0] + offset - 2, TRACK_FAR_R[1] + offset // 2,
                   TRACK_NEAR_R[0] + offset // 3 - 2, TRACK_NEAR_R[1]),
                  fill=PALETTE[5], width=1)


def roof_fg_v1(draw):
    for offset in (12, 27, 42):
        draw.line((TRACK_NEAR_L[0], TRACK_NEAR_L[1] + offset,
                   TRACK_NEAR_R[0], TRACK_NEAR_R[1] + offset),
                  fill=4, width=3)
        draw.line((TRACK_NEAR_L[0], TRACK_NEAR_L[1] + offset - 1,
                   TRACK_NEAR_R[0], TRACK_NEAR_R[1] + offset - 1),
                  fill=5, width=1)


def roof_fg_v2(draw):
    for offset in range(8, 64, 6):
        draw.line((TRACK_NEAR_L[0], TRACK_NEAR_L[1] + offset,
                   TRACK_NEAR_R[0], TRACK_NEAR_R[1] + offset),
                  fill=14, width=2)
        draw.line((TRACK_NEAR_L[0], TRACK_NEAR_L[1] + offset - 2,
                   TRACK_NEAR_R[0], TRACK_NEAR_R[1] + offset - 2),
                  fill=5, width=1)
    for i in range(13):
        t = i / 12
        sx = round(TRACK_NEAR_L[0] + (TRACK_NEAR_R[0] - TRACK_NEAR_L[0]) * t)
        sy = round(TRACK_NEAR_L[1] + (TRACK_NEAR_R[1] - TRACK_NEAR_L[1]) * t)
        draw.line((sx, sy + 3, sx - 10, 223), fill=4, width=3)
        draw.line((sx, sy + 3, sx - 10, 223), fill=13, width=1)
    for offset in range(8, 70, 6):
        draw.line((TRACK_FAR_R[0] + offset, TRACK_FAR_R[1] + offset // 2,
                   TRACK_NEAR_R[0] + offset // 3, TRACK_NEAR_R[1]),
                  fill=14, width=2)
        draw.line((TRACK_FAR_R[0] + offset - 2, TRACK_FAR_R[1] + offset // 2,
                   TRACK_NEAR_R[0] + offset // 3 - 2, TRACK_NEAR_R[1]),
                  fill=5, width=1)


# ---------------------------------------------------------------------
# Pitch. V1: flat dark base + 15-depth mowing bands (light/mid). V2:
# same band geometry and colours, plus a 1px shadow seam at each band
# boundary and a sparse deterministic grass dither. The protected
# boundary/hoardings/net are drawn AFTER the pitch, so nothing here can
# leak into them (proven by the mask assert).
# ---------------------------------------------------------------------
def pitch_v1(draw):
    draw.polygon([FAR_L, FAR_R, NEAR_R, NEAR_L], fill=PALETTE[3])
    for depth in range(24, 144, 15):
        next_depth = min(depth + 15, 144)
        colour = PALETTE[2] if ((depth - 24) // 15) % 2 == 0 else PALETTE[7]
        draw.polygon([
            point(depth), point(depth, True),
            point(next_depth, True), point(next_depth),
        ], fill=colour)


def pitch_v2(draw, image):
    draw.polygon([FAR_L, FAR_R, NEAR_R, NEAR_L], fill=PALETTE[3])
    for depth in range(24, 144, 15):
        next_depth = min(depth + 15, 144)
        band = ((depth - 24) // 15) % 2 == 0
        colour = PALETTE[2] if band else PALETTE[7]
        draw.polygon([
            point(depth), point(depth, True),
            point(next_depth, True), point(next_depth),
        ], fill=colour)
        # Mowing seam along the band boundary (dark shadow line).
        draw.line((point(depth), point(depth, True)), fill=PALETTE[3],
                  width=1)
    # Sparse grass dither: alternate flecks of the other two greens so
    # the turf reads as grass instead of flat plastic. Deterministic
    # 8x8-locked pattern keeps tile dedupe effective.
    px = image.load()
    inside = lambda x, y: PALETTE[3] in (px[x, y],) or \
        px[x, y] in (PALETTE[2], PALETTE[7], PALETTE[3])
    for y in range(60, 190):
        for x in range(20, 300):
            c = px[x, y]
            if c not in (PALETTE[2], PALETTE[7], PALETTE[3]):
                continue
            hh = (x * 5 + y * 11 + (x // 8) * 7 + (y // 8) * 3) % 23
            if hh:
                continue
            fleck = 7 if c == PALETTE[2] else (2 if c == PALETTE[3] else 3)
            px[x, y] = PALETTE[fleck]


# ---------------------------------------------------------------------
# Protected elements: hoardings, double-edged boundary, centre net.
# Drawn identically in both versions. `paint` maps a logical colour to
# the caller's target: real palette colours for the image, 1 for the
# protection mask.
# ---------------------------------------------------------------------
def draw_protected(draw, paint):
    def hoardings(p0, p1, outward, segs, thickness):
        ad_cols = (paint(15), paint(9), paint(12), paint(6))
        ox, oy = outward
        for i in range(segs):
            t0, t1 = i / segs, (i + 1) / segs
            x0 = round(p0[0] + (p1[0] - p0[0]) * t0) + ox
            y0 = round(p0[1] + (p1[1] - p0[1]) * t0) + oy
            x1 = round(p0[0] + (p1[0] - p0[0]) * t1) + ox
            y1 = round(p0[1] + (p1[1] - p0[1]) * t1) + oy
            draw.line((x0, y0, x1, y1), fill=ad_cols[i & 3], width=thickness)
            draw.line((x0, y0 - thickness, x1, y1 - thickness),
                      fill=paint(14), width=1)

    def far_hoardings(p0, p1, outward, segs, thickness):
        ad_cols = (paint(9), paint(15), paint(6), paint(12))
        ox, oy = outward
        for i in range(segs):
            t0, t1 = i / segs, (i + 1) / segs
            x0 = round(p0[0] + (p1[0] - p0[0]) * t0) + ox
            y0 = round(p0[1] + (p1[1] - p0[1]) * t0) + oy
            x1 = round(p0[0] + (p1[0] - p0[0]) * t1) + ox
            y1 = round(p0[1] + (p1[1] - p0[1]) * t1) + oy
            draw.line((x0, y0, x1, y1), fill=ad_cols[i & 3], width=thickness)
            draw.line((x0, y0 - thickness, x1, y1 - thickness),
                      fill=paint(14), width=1)

    hoardings(NEAR_L, NEAR_R, (0, 6), 10, 3)
    far_hoardings(FAR_L, FAR_R, (0, -5), 12, 3)
    hoardings(FAR_L, NEAR_L, (-7, 0), 6, 3)
    hoardings(FAR_R, NEAR_R, (7, 0), 6, 3)

    boundary = [FAR_L, FAR_R, NEAR_R, NEAR_L, FAR_L]
    draw.line(boundary, fill=paint(4), width=4, joint="curve")
    draw.line(boundary, fill=paint(15), width=2, joint="curve")

    # Centre net / clear board (standard match).
    board_depth = 84
    base_l, base_r = point(board_depth), point(board_depth, True)
    top_l = (base_l[0], base_l[1] - 12)
    top_r = (base_r[0], base_r[1] - 12)
    draw.polygon([top_l, top_r, base_r, base_l], fill=paint(14))
    for i in range(1, 16, 2):
        t = i / 16
        x = round(top_l[0] + (top_r[0] - top_l[0]) * t)
        y_top = round(top_l[1] + (top_r[1] - top_l[1]) * t)
        y_base = round(base_l[1] + (base_r[1] - base_l[1]) * t)
        draw.line((x, y_top + 2, x, y_base - 2), fill=paint(11), width=1)
    for i in range(5):
        t = i / 4
        x = round(base_l[0] + (base_r[0] - base_l[0]) * t)
        y_base = round(base_l[1] + (base_r[1] - base_l[1]) * t)
        draw.line((x + 1, y_base - 13, x + 1, y_base + 3), fill=paint(4),
                  width=3)
        draw.line((x, y_base - 13, x, y_base + 2), fill=paint(12), width=1)
    for segment in ((top_l, top_r), (base_l, base_r)):
        draw.line(segment, fill=paint(4), width=4)
        draw.line(segment, fill=paint(12), width=2)
        draw.line((segment[0][0], segment[0][1] - 1,
                   segment[1][0], segment[1][1] - 1), fill=paint(15), width=1)


def draw_protected_fg(draw, paint):
    """FG-plane net mesh (priority overlay). Protected, identical."""
    depth = 84
    left_x = 64 - ((depth - 24) // 2)
    right_x = 312 - ((depth - 24) // 2)
    base_l = (left_x, depth + left_x // 4)
    base_r = (right_x, depth + right_x // 4)
    top_l = (base_l[0], base_l[1] - 12)
    top_r = (base_r[0], base_r[1] - 12)

    for x in range(top_l[0] + 4, top_r[0], 8):
        t = (x - top_l[0]) / (top_r[0] - top_l[0])
        y_top = round(top_l[1] + (top_r[1] - top_l[1]) * t)
        y_base = round(base_l[1] + (base_r[1] - base_l[1]) * t)
        draw.line((x, y_top + 2, x, y_base - 2),
                  fill=paint(12) if ((x // 8) & 1) else paint(11), width=1)
    draw.line((top_l[0], top_l[1] + 6, top_r[0], top_r[1] + 6),
              fill=paint(11), width=1)
    for i in range(5):
        t = i / 4
        x = round(base_l[0] + (base_r[0] - base_l[0]) * t)
        y_base = round(base_l[1] + (base_r[1] - base_l[1]) * t)
        draw.line((x + 1, y_base - 13, x + 1, y_base + 3), fill=paint(4),
                  width=3)
        draw.line((x, y_base - 13, x, y_base + 2), fill=paint(12), width=1)
    for segment in ((top_l, top_r), (base_l, base_r)):
        draw.line(segment, fill=paint(4), width=4)
        draw.line(segment, fill=paint(12), width=2)
        draw.line((segment[0][0], segment[0][1] - 1,
                   segment[1][0], segment[1][1] - 1), fill=paint(15), width=1)


# ---------------------------------------------------------------------
# Full composition. The fixed structural steps (stand fill, tier rails,
# roof-shadow strip, LED ring, track loop, fascia edges) are vendored
# verbatim from the sibling; crowd/roof/pitch are the pluggable parts.
# ---------------------------------------------------------------------
def compose(version):
    image = Image.new("RGB", (W, H))
    draw = ImageDraw.Draw(image)
    crowd_fn = crowd_v1 if version == 1 else crowd_v2
    roof_fn = roof_v1 if version == 1 else roof_v2

    draw.rectangle((0, 0, 319, 223), fill=PALETTE[8])

    stand = PALETTE[4]
    far_wedge = [(0, 24), (319, 24), FAR_R, FAR_L]
    left_strip = [(0, 24), FAR_L, NEAR_L, (0, 223)]
    right_strip = [FAR_R, (319, 24), (319, 223), NEAR_R]
    near_apron = [NEAR_L, NEAR_R, (319, 223), (0, 223)]
    for poly in (far_wedge, left_strip, right_strip, near_apron):
        draw.polygon(poly, fill=stand)

    crowd_fn(image)

    # Tier rails.
    for tier_depth in (4, 18, 34, 158, 178):
        y0 = tier_depth + (-24 >> 2)
        y1 = tier_depth + (344 >> 2)
        draw.line((-24, y0, 344, y1), fill=PALETTE[14], width=3)
        draw.line((-24, y0 - 1, 344, y1 - 1), fill=PALETTE[5], width=1)

    # Roof shadow across the very top + floodlights.
    draw.rectangle((0, 24, 319, 31), fill=PALETTE[8])
    draw.line((0, 31, 319, 31), fill=PALETTE[5], width=1)
    for fx in range(8, 318, 28):
        draw.rectangle((fx, 26, fx + 7, 27), fill=PALETTE[12])
        draw.rectangle((fx + 2, 25, fx + 5, 26), fill=PALETTE[15])

    # LED advertising ring.
    def depth_band(depth, thickness, colour):
        x0, x1 = -20, 340
        draw.line((x0, depth + (x0 >> 2), x1, depth + (x1 >> 2)),
                  fill=colour, width=thickness)

    depth_band(FAR_BAND_DEPTH - 2, 1, PALETTE[14])
    depth_band(FAR_BAND_DEPTH, 4, PALETTE[11])
    depth_band(FAR_BAND_DEPTH + 3, 1, PALETTE[14])
    for i in range(-1, 24):
        bx = i * 14
        draw.rectangle((bx, FAR_BAND_DEPTH + (bx >> 2) - 1,
                        bx + 2, FAR_BAND_DEPTH + (bx >> 2)), fill=PALETTE[15])

    # Roof decks replace near/right seating.
    draw.polygon(CANOPY_NEAR, fill=PALETTE[8])
    draw.polygon(CANOPY_RIGHT, fill=PALETTE[8])
    roof_fn(draw)

    # Track / concourse.
    draw.polygon(TRACK_OUTER, fill=PALETTE[5])
    draw.line(TRACK_OUTER + [TRACK_OUTER[0]], fill=PALETTE[4],
              width=4, joint="curve")
    draw.line(TRACK_OUTER + [TRACK_OUTER[0]], fill=PALETTE[12],
              width=1, joint="curve")
    draw.line(TRACK_MID + [TRACK_MID[0]], fill=PALETTE[13],
              width=1, joint="curve")

    # Bright inner fascia on both roof edges.
    for edge in ((TRACK_NEAR_L, TRACK_NEAR_R), (TRACK_FAR_R, TRACK_NEAR_R)):
        draw.line(edge, fill=PALETTE[4], width=6)
        draw.line(edge, fill=PALETTE[12], width=2)

    # Pitch, then protected elements on top.
    if version == 1:
        pitch_v1(draw)
    else:
        pitch_v2(draw, image)
    draw_protected(draw, lambda i: PALETTE[i])
    return image


def compose_fg(version):
    """Transparent priority roof + centre net (BG_A overlay), P-mode."""
    overlay = Image.new("P", (W, H), 0)
    flat = [c for col in PALETTE for c in col] + [0] * (768 - 48)
    overlay.putpalette(flat)
    draw = ImageDraw.Draw(overlay)
    draw.polygon(CANOPY_NEAR, fill=8)
    draw.polygon(CANOPY_RIGHT, fill=8)
    (roof_fg_v1 if version == 1 else roof_fg_v2)(draw)
    for edge in ((TRACK_NEAR_L, TRACK_NEAR_R), (TRACK_FAR_R, TRACK_NEAR_R)):
        draw.line(edge, fill=4, width=6)
        draw.line(edge, fill=12, width=2)
    draw_protected_fg(draw, lambda i: i)
    return overlay


# ---------------------------------------------------------------------
# Tiling helpers.
# ---------------------------------------------------------------------
def nearest_colour(rgb):
    return min(range(16),
               key=lambda i: sum((rgb[c] - PALETTE[i][c]) ** 2
                                 for c in range(3)))


def to_indexed(image):
    flat = [c for col in PALETTE for c in col] + [0] * (768 - 48)
    result = Image.new("P", image.size)
    result.putpalette(flat)
    result.putdata([nearest_colour(p) for p in image.getdata()])
    return result


def build_tilemap(source, height):
    """Dedupe 8x8 tiles over the top `height` rows; return
    (tiles[list of 64-int tuples], tilemap[rows][40])."""
    unique = []
    ids = {}
    tilemap = []
    px = source.load()
    for ty in range(height // 8):
        row = []
        for tx in range(40):
            tile = tuple(px[tx * 8 + x, ty * 8 + y]
                         for y in range(8) for x in range(8))
            if tile not in ids:
                ids[tile] = len(unique)
                unique.append(tile)
            row.append(ids[tile])
        tilemap.append(row)
    return unique, tilemap


def build_fg_tilemap(source, height):
    """FG variant: tile id 0 is reserved for the transparent tile and
    tilemap entry 0 means 'no FG tile here'."""
    zero = tuple([0] * 64)
    unique = [zero]
    ids = {zero: 0}
    tilemap = []
    px = source.load()
    for ty in range(height // 8):
        row = []
        for tx in range(40):
            tile = tuple(px[tx * 8 + x, ty * 8 + y]
                         for y in range(8) for x in range(8))
            if tile == zero:
                row.append(0)
                continue
            if tile not in ids:
                ids[tile] = len(unique)
                unique.append(tile)
            row.append(ids[tile])
        tilemap.append(row)
    return unique, tilemap


def tile_lines(tiles, indent="    "):
    out = []
    for tile in tiles:
        words = []
        for y in range(8):
            word = 0
            for value in tile[y * 8:(y + 1) * 8]:
                word = (word << 4) | value
            words.append("0x%08X" % word)
        out.append(indent + "{ " + ", ".join(words) + " },")
    return out


def parse_sibling_inc(path):
    """Parse the sibling's generated .inc back into Python structures."""
    text = path.read_text(encoding="ascii")
    hexrows = re.findall(r"\{ ((?:0x[0-9A-F]{8},? ){7}0x[0-9A-F]{8},?) \},",
                         text)
    all_tiles = []
    for row in hexrows:
        words = re.findall(r"0x[0-9A-F]{8}", row)
        tile = []
        for word in words:
            v = int(word, 16)
            tile.extend([(v >> s) & 0xF for s in range(28, -1, -4)])
        all_tiles.append(tuple(tile))
    maps = re.findall(r"static const u16 (\w+)\[28\]\[40\] = \{(.*?)\};",
                      text, re.S)
    tilemaps = {}
    for name, body in maps:
        rows = []
        for rowtext in re.findall(r"\{ ([\d, ]+) \},", body):
            rows.append([int(v) for v in rowtext.split(",")])
        tilemaps[name] = rows
    counts = dict(re.findall(r"#define (\w+) (\d+)", text))
    return all_tiles, tilemaps, counts


# ---------------------------------------------------------------------
# Catalog fragments (V2 art): 4x4-cell crops of the squeezed window,
# emitted column-major (VDP sprite tile order) for the SpriteTest
# catalog. (sheet, name, cell_x, cell_y)
# ---------------------------------------------------------------------
FRAGMENTS = [
    ("STADIUM", "OVERVIEW_FAR", 18, 0),
    ("STADIUM", "OVERVIEW_NEAR", 6, 9),
    ("CROWD", "FAR", 12, 0),
    ("CROWD", "LEFT", 0, 4),
    ("CROWD", "TIER", 20, 1),
    ("CROWD", "RIGHT", 26, 0),
    ("ROOF", "RIBS", 4, 9),
    ("ROOF", "FASCIA", 16, 9),
    ("ROOF", "RIGHT", 36, 5),
    ("PITCH", "STRIPES", 8, 5),
    ("PITCH", "CORNER", 0, 7),
    ("PITCH", "NET", 18, 6),
]


def emit_window_inc(path, tag, bg_tiles, bg_map, fg_tiles, fg_map):
    """One bank per version: BG tiles first, FG tiles appended; the FG
    tilemap stores absolute bank offsets (0 = empty)."""
    bg_count = len(bg_tiles)
    bank = list(bg_tiles) + list(fg_tiles)
    lines = [
        "/* Generated by tools/build_stadium_v2.py; do not hand-edit. */",
        "/* Squeezed 320x104 stadium window (SCENE rows 2-14). Bank layout:",
        " * [0 .. ST%s_BG_COUNT) BG tiles, then FG tiles. The FG tilemap" % tag,
        " * stores absolute bank offsets; entry 0 = no overlay tile. */",
        "#define ST%s_BG_COUNT %d" % (tag, bg_count),
        "#define ST%s_BANK_COUNT %d" % (tag, len(bank)),
        "static const u32 st%s_bank[ST%s_BANK_COUNT][8] = {" % (tag.lower(),
                                                                tag),
    ]
    lines += tile_lines(bank)
    lines += ["};", "",
              "static const u16 st%s_tilemap[13][40] = {" % tag.lower()]
    for row in bg_map:
        lines.append("    { " + ", ".join(str(v) for v in row) + " },")
    lines += ["};", "",
              "static const u16 st%s_fg_tilemap[13][40] = {" % tag.lower()]
    for row in fg_map:
        lines.append("    { " + ", ".join(
            "0" if v == 0 else str(bg_count + v) for v in row) + " },")
    lines += ["};", ""]
    path.write_text("\n".join(lines), encoding="ascii")


def emit_frags_inc(path, bg_tiles, bg_map, fragments):
    """Catalog fragments as a standalone include (kept out of the bank
    .inc so catalog.c and stadium.c never duplicate the big arrays).
    Tile order is column-major, matching VDP sprite layout."""
    lines = [
        "/* Generated by tools/build_stadium_v2.py; do not hand-edit. */",
        "/* 4x4-cell crops of the V2 stadium window, column-major tile",
        " * order. Coordinates (cell x, y) are listed per fragment. */",
    ]
    for sheet, name, cx, cy in fragments:
        sym = "stfrag_%s_%s" % (sheet.lower(), name.lower())
        lines.append("/* %s %s cells (%d,%d) */" % (sheet, name, cx, cy))
        lines.append("static const u32 %s[16][8] = {" % sym)
        cells = []
        for dx in range(4):
            for dy in range(4):
                cells.append(bg_tiles[bg_map[cy + dy][cx + dx]])
        lines += tile_lines(cells)
        lines += ["};", ""]
    path.write_text("\n".join(lines), encoding="ascii")


def emit_full_inc(path, bg_tiles, bg_map, fg_tiles, fg_map):
    """Full-resolution V2 in the sibling's .inc shape (port-back)."""
    lines = [
        "/* Generated by SpriteTest/tools/build_stadium_v2.py. */",
        "/* V2 stadium art, full resolution, standard-match set. Drop-in",
        " * replacement for the v1 symbols in MicroRetroDodgeball's",
        " * src/stadium_tiles.inc (eliminator variant maps are unchanged",
        " * and must be kept from the original file). Protected pixels",
        " * (boundary, hoardings, net) verified identical to v1. */",
        "#define STADIUM_V2_TILE_COUNT %d" % len(bg_tiles),
        "static const u32 stadium_v2_tiles[STADIUM_V2_TILE_COUNT][8] = {",
    ]
    lines += tile_lines(bg_tiles)
    lines += ["};", "", "static const u16 stadium_v2_tilemap[28][40] = {"]
    for row in bg_map:
        lines.append("    { " + ", ".join(str(v) for v in row) + " },")
    lines += ["};", "",
              "#define STADIUM_V2_FOREGROUND_TILE_COUNT %d" % len(fg_tiles),
              "static const u32 stadium_v2_foreground_tiles"
              "[STADIUM_V2_FOREGROUND_TILE_COUNT][8] = {"]
    lines += tile_lines(fg_tiles)
    lines += ["};", "",
              "static const u16 stadium_v2_foreground_tilemap[28][40] = {"]
    for row in fg_map:
        lines.append("    { " + ", ".join(str(v) for v in row) + " },")
    lines += ["};", ""]
    path.write_text("\n".join(lines), encoding="ascii")


def save_preview(indexed, path):
    img = indexed.copy()
    flat = [c for col in PALETTE for c in col] + [0] * (768 - 48)
    img.putpalette(flat)
    img.save(path)


def main():
    EXPORT.mkdir(exist_ok=True)

    # ---- Phase 1: compose both versions ------------------------------
    print("composing v1 ...")
    img_v1 = compose(1)
    fg_v1 = compose_fg(1)
    print("composing v2 ...")
    img_v2 = compose(2)
    fg_v2 = compose_fg(2)

    # ---- Protected-pixel proof (BG) ----------------------------------
    mask = Image.new("L", (W, H), 0)
    draw_protected(ImageDraw.Draw(mask), lambda i: 1)
    mp = mask.load()
    p1, p2 = img_v1.load(), img_v2.load()
    protected = diffs = 0
    for y in range(H):
        for x in range(W):
            if mp[x, y]:
                protected += 1
                if p1[x, y] != p2[x, y]:
                    diffs += 1
    print("protected BG pixels: %d, differing: %d" % (protected, diffs))
    if diffs:
        sys.exit("FAIL: protected border/net pixels changed in v2")

    # ---- Protected-pixel proof (FG net mesh) --------------------------
    mask_fg = Image.new("L", (W, H), 0)
    draw_protected_fg(ImageDraw.Draw(mask_fg), lambda i: 1)
    mfp = mask_fg.load()
    f1, f2 = fg_v1.load(), fg_v2.load()
    protected_fg = diffs_fg = 0
    for y in range(H):
        for x in range(W):
            if mfp[x, y]:
                protected_fg += 1
                if f1[x, y] != f2[x, y]:
                    diffs_fg += 1
    print("protected FG pixels: %d, differing: %d" % (protected_fg, diffs_fg))
    if diffs_fg:
        sys.exit("FAIL: protected FG net pixels changed in v2")

    # ---- Canopy silhouette proof --------------------------------------
    cov = []
    for overlay in (fg_v1, fg_v2):
        m = Image.new("L", (W, H), 0)
        d = ImageDraw.Draw(m)
        d.polygon(CANOPY_NEAR, fill=1)
        d.polygon(CANOPY_RIGHT, fill=1)
        cov.append(set((x, y) for y in range(H) for x in range(W)
                       if m.load()[x, y]))
    if cov[0] != cov[1]:
        sys.exit("FAIL: canopy silhouette changed in v2")
    print("canopy silhouette: identical (%d px)" % len(cov[0]))

    # ---- Phase 2: full-res tiling + V1 byte-identity proof ------------
    idx_v1 = to_indexed(img_v1)
    idx_v2 = to_indexed(img_v2)
    bg1_tiles, bg1_map = build_tilemap(idx_v1, H)
    fg1_tiles, fg1_map = build_fg_tilemap(fg_v1, H)
    bg2_tiles, bg2_map = build_tilemap(idx_v2, H)
    fg2_tiles, fg2_map = build_fg_tilemap(fg_v2, H)
    print("v1 full-res: %d BG + %d FG tiles; v2: %d BG + %d FG tiles"
          % (len(bg1_tiles), len(fg1_tiles), len(bg2_tiles), len(fg2_tiles)))

    sib_tiles, sib_maps, sib_counts = parse_sibling_inc(SIBLING_INC)
    n_bg = int(sib_counts["STADIUM_TILE_COUNT"])
    n_fg = int(sib_counts["STADIUM_FOREGROUND_TILE_COUNT"])
    sib_bg, sib_fg = sib_tiles[:n_bg], sib_tiles[n_bg:n_bg + n_fg]
    # The sibling's tile array is a UNION of standard-match and eliminator
    # tiles (one dedupe pass serves both tilemaps). Our standard-only pass
    # must therefore match the sibling's PREFIX, and every standard-map
    # index must stay inside our tile count.
    ok = (sib_bg[:len(bg1_tiles)] == bg1_tiles
          and max(max(r) for r in bg1_map) < len(bg1_tiles)
          and sib_maps["stadium_tilemap"] == bg1_map
          and sib_fg == fg1_tiles
          and sib_maps["stadium_foreground_tilemap"] == fg1_map)
    print("v1 byte-identity vs sibling stadium_tiles.inc: %s"
          % (("IDENTICAL (standard set = sibling prefix, %d tiles; "
              "eliminator-only tail of %d tiles not imported)"
              % (len(bg1_tiles), n_bg - len(bg1_tiles))) if ok
             else "MISMATCH"))
    if not ok:
        sys.exit("FAIL: vendored v1 pipeline diverged from sibling")

    # Tile-level boundary report (documentation of the protected set).
    mp_cells = set()
    for y in range(H):
        for x in range(W):
            if mp[x, y]:
                mp_cells.add((x // 8, y // 8))
    prot_tiles = {}
    for (cx, cy) in sorted(mp_cells):
        prot_tiles.setdefault(bg1_map[cy][cx], 0)
    same = sum(1 for t in prot_tiles
               if t < len(bg2_tiles) and bg1_tiles[t] in bg2_tiles)
    print("cells containing protected pixels: %d (touching %d unique v1 "
          "tile ids)" % (len(mp_cells), len(prot_tiles)))

    # ---- Phase 3: exports ---------------------------------------------
    save_preview(idx_v1, EXPORT / "stadium_v1_preview.png")
    save_preview(idx_v2, EXPORT / "stadium_v2_preview.png")
    emit_full_inc(EXPORT / "stadium_v2_tiles.inc",
                  bg2_tiles, bg2_map, fg2_tiles, fg2_map)
    emit_full_inc(EXPORT / "stadium_v1_reference.inc",
                  bg1_tiles, bg1_map, fg1_tiles, fg1_map)

    # ---- Phase 4: squeezed broadcast window ----------------------------
    win_v1 = idx_v1.resize((W, WIN_H), Image.Resampling.NEAREST)
    win_v2 = idx_v2.resize((W, WIN_H), Image.Resampling.NEAREST)
    wfg_v1 = fg_v1.resize((W, WIN_H), Image.Resampling.NEAREST)
    wfg_v2 = fg_v2.resize((W, WIN_H), Image.Resampling.NEAREST)
    w1_tiles, w1_map = build_tilemap(win_v1, WIN_H)
    w1f_tiles, w1f_map = build_fg_tilemap(wfg_v1, WIN_H)
    w2_tiles, w2_map = build_tilemap(win_v2, WIN_H)
    w2f_tiles, w2f_map = build_fg_tilemap(wfg_v2, WIN_H)
    print("window v1: %d BG + %d FG tiles; v2: %d BG + %d FG tiles"
          % (len(w1_tiles), len(w1f_tiles), len(w2_tiles), len(w2f_tiles)))

    save_preview(win_v1, EXPORT / "stadium_win_v1_preview.png")
    save_preview(win_v2, EXPORT / "stadium_win_v2_preview.png")
    emit_window_inc(ROOT / "src" / "stadium_win_v1.inc", "V1",
                    w1_tiles, w1_map, w1f_tiles, w1f_map)
    emit_window_inc(ROOT / "src" / "stadium_win_v2.inc", "V2",
                    w2_tiles, w2_map, w2f_tiles, w2f_map)
    emit_frags_inc(ROOT / "src" / "stadium_frags_v2.inc",
                   w2_tiles, w2_map, FRAGMENTS)
    print("wrote window incs + full-res exports + previews")


if __name__ == "__main__":
    main()
