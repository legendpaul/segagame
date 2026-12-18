/*
 * sprite_art.c - Non-player tile art and palettes for the SPRITE TEST catalog.
 *
 * All game art below is copied VERBATIM from
 * MicroRetroDodgeball/src/sprites_data.c (same bytes, `static` removed so the
 * catalog can link against it). See that project for the full authoring
 * history of each block; the short comments kept here are the ones that sat
 * directly above each array there.
 */
#include "sprite_art.h"

#define P(rgb24) RGB24_TO_VDPCOLOR(rgb24)

/* ---- BALL ------------------------------------------------------------- */

/* Ground shadow cast by the ball while it's airborne - a soft dark
 * blob, not a full circle, so it reads as "on the grass" rather than a
 * second ball. */
const u32 tile_ball_shadow[8] = {
    0x00000000,
    0x00000000,
    0x00033000,
    0x00333300,
    0x03333330,
    0x00333300,
    0x00033000,
    0x00000000
};

const u32 tile_ball_shadow_air[8] = {
    0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00033000, 0x00333300, 0x00033000, 0x00000000
};

/* A compact, mathematically symmetric held ball. Keeping it separate from
 * the large flight frames prevents a teammate's torso from clipping the
 * outline into an irregular white blob. */
const u32 tile_ball_held[8] = {
    0x00033000,
    0x00311300,
    0x03111130,
    0x31121113,
    0x31112113,
    0x03111130,
    0x00311300,
    0x00033000
};

/* Native 16x16 containers holding one consistent compact 10px ball.
 * The thick dark contour survives both the pale court stripe and the white
 * divider; the warm two-pixel highlight gives the eye a stable orientation
 * while the grey seam rotates. Tiles are column-major for SPRITE_SIZE(2,2). */
const u32 tile_ball16[16][8] = {
    {0x00000000,0x00000000,0x00000000,0x00000333,0x00003344,0x00033111,0x00031111,0x00031122},
    {0x00031211,0x00032111,0x00033111,0x00003311,0x00000333,0x00000000,0x00000000,0x00000000},
    {0x00000000,0x00000000,0x00000000,0x33300000,0x11330000,0x11133000,0x11113000,0x22113000},
    {0x11213000,0x11123000,0x11133000,0x11330000,0x33300000,0x00000000,0x00000000,0x00000000},
    {0x00000000,0x00000000,0x00000000,0x00000333,0x00003344,0x00033111,0x00032222,0x00031111},
    {0x00031111,0x00031111,0x00033111,0x00003311,0x00000333,0x00000000,0x00000000,0x00000000},
    {0x00000000,0x00000000,0x00000000,0x33300000,0x11330000,0x11133000,0x11113000,0x21113000},
    {0x12113000,0x12113000,0x12133000,0x12330000,0x33300000,0x00000000,0x00000000,0x00000000},
    {0x00000000,0x00000000,0x00000000,0x00000333,0x00003344,0x00033112,0x00031111,0x00031111},
    {0x00031111,0x00031111,0x00033112,0x00003321,0x00000333,0x00000000,0x00000000,0x00000000},
    {0x00000000,0x00000000,0x00000000,0x33300000,0x11330000,0x11133000,0x21113000,0x21113000},
    {0x21113000,0x21113000,0x11133000,0x11330000,0x33300000,0x00000000,0x00000000,0x00000000},
    {0x00000000,0x00000000,0x00000000,0x00000333,0x00003344,0x00033111,0x00031111,0x00031111},
    {0x00031111,0x00032222,0x00033111,0x00003311,0x00000333,0x00000000,0x00000000,0x00000000},
    {0x00000000,0x00000000,0x00000000,0x33300000,0x12330000,0x12133000,0x12113000,0x12113000},
    {0x21113000,0x11113000,0x11133000,0x11330000,0x33300000,0x00000000,0x00000000,0x00000000}
};

/* ---- RING ------------------------------------------------------------- */

/* 24x16 rings; unlike the old solid star these leave the feet readable. */
const u32 tile_ring_yellow[6][8] = {
    {0x00000000,0x00000000,0x00000033,0x00033444,0x00344400,0x03440000,0x34400000,0x34400000},
    {0x34400000,0x34400000,0x03440000,0x00344400,0x00033444,0x00000033,0x00000000,0x00000000},
    {0x00000000,0x00033000,0x44444444,0,0,0,0,0},{0,0,0,0,0,0x44444444,0x00033000,0},
    {0,0,0x33000000,0x44433000,0x00444300,0x00004430,0x00000443,0x00000443},
    {0x00000443,0x00000443,0x00004430,0x00444300,0x44433000,0x33000000,0,0}
};
const u32 tile_ring_red[6][8] = {
    {0,0,0x00000033,0x00033555,0x00355500,0x03550000,0x35500000,0x35500000},
    {0x35500000,0x35500000,0x03550000,0x00355500,0x00033555,0,0,0},
    {0,0x00033000,0x55555555,0,0,0,0,0},{0,0,0,0,0,0x55555555,0x00033000,0},
    {0,0,0x33000000,0x55533000,0x00555300,0x00005530,0x00000553,0x00000553},
    {0x00000553,0x00000553,0x00005530,0x00555300,0x55533000,0x33000000,0,0}
};

/* ---- IMPACT ------------------------------------------------------------ */

/* A 10x10 visible star centred in a 16x16 hardware container: approximately
 * 60% of the former silhouette, without changing its carefully aligned anchor.
 * Gold marks player hits; slate grey marks court and wall hits. */
const u32 tile_impact_burst[4][8] = {
    { 0x00000000, 0x00000000, 0x00000000, 0x00000004,
      0x00000046, 0x00046666, 0x00004666, 0x00000466 },
    { 0x00000466, 0x00004640, 0x00046400, 0x00044000,
      0x00040000, 0x00000000, 0x00000000, 0x00000000 },
    { 0x00000000, 0x00000000, 0x00000000, 0x40000000,
      0x64000000, 0x66640000, 0x66400000, 0x64000000 },
    { 0x64000000, 0x06400000, 0x00640000, 0x00440000,
      0x00040000, 0x00000000, 0x00000000, 0x00000000 }
};

const u32 tile_impact_grey[4][8] = {
    { 0x00000000, 0x00000000, 0x00000000, 0x00000004,
      0x0000004d, 0x0004dddd, 0x00004ddd, 0x000004dd },
    { 0x000004dd, 0x00004d40, 0x0004d400, 0x00044000,
      0x00040000, 0x00000000, 0x00000000, 0x00000000 },
    { 0x00000000, 0x00000000, 0x00000000, 0x40000000,
      0xd4000000, 0xddd40000, 0xdd400000, 0xd4000000 },
    { 0xd4000000, 0x0d400000, 0x00d40000, 0x00440000,
      0x00040000, 0x00000000, 0x00000000, 0x00000000 }
};

/* ---- Palettes ---------------------------------------------------------- */

/* Per-team jersey palettes. Indices 2,5,6,7,12,13,14 are the "kit ramp".
 * Every country follows one semantic layout: 2/5/12 light, 6 mid, and
 * 7/13/14 dark. Indices 1,3,4,8,9,10,11 are fixed skin/hair/outline tones,
 * identical across every team. */
const u16 pal_team_red[16] = {
    0x0000, P(0xE1A48E), P(0xFF5848), P(0xD2775A), P(0xBA7061), P(0xFF5848),
    P(0xD82028), P(0x781018), P(0xCA5B18), P(0x875051), P(0x953C20),
    P(0x6A2822), P(0xFF5848), P(0x781018), P(0x781018)
};

const u16 pal_team_blue[16] = {
    0x0000, P(0xE1A48E), P(0x7090F8), P(0xD2775A), P(0xBA7061), P(0x7090F8),
    P(0x2850C8), P(0x102868), P(0xCA5B18), P(0x875051), P(0x953C20),
    P(0x6A2822), P(0x7090F8), P(0x102868), P(0x102868)
};

const u16 pal_team_green[16] = {
    0x0000, P(0xE1A48E), P(0x58D878), P(0xD2775A), P(0xBA7061), P(0x58D878),
    P(0x20A850), P(0x086030), P(0xCA5B18), P(0x875051), P(0x953C20),
    P(0x6A2822), P(0x58D878), P(0x086030), P(0x086030)
};

const u16 pal_team_gold[16] = {
    0x0000, P(0xE1A48E), P(0xFFE850), P(0xD2775A), P(0xBA7061), P(0xFFE850),
    P(0xE8B818), P(0x806408), P(0xCA5B18), P(0x875051), P(0x953C20),
    P(0x6A2822), P(0xFFE850), P(0x806408), P(0x806408)
};

/* Referee: stripes white (1), outline/shorts black (3), skin light (7) and
 * shade (15) - matches the remap in sprites_data_load_referee_art(). */
const u16 pal_referee[16] = {
    0x0000, P(0xF8F8F8), 0x0000, P(0x181820), 0x0000, 0x0000, 0x0000,
    P(0xE1A48E), 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
    P(0xBA7061)
};

/* Ball/ring/impact palette, verbatim from the game. Rings key off the
 * gold (4) / red (5) entries; impacts off 4/6 (burst) and 4/13 (grey). */
const u16 pal_ball[16] = {
    0x0000, P(0xF8F8F8), P(0x9098A0), P(0x101010),
    P(0xF8D020), P(0xE82828), P(0xF08020), 0,
    P(0xD82830), P(0x2048B0), P(0xF8C820), P(0x101018),
    P(0x70C0E8), P(0x189048), P(0xE87018), 0
};

/* ---- Harness helper tiles ---------------------------------------------- */

/* 1-pixel checkerboard in a single tile (alternating nibbles 1/2, row phase
 * flipped every line). Drawn on BG_B behind the sprite anchor so index-0
 * transparency is readable in screenshots. PAL0[1]/PAL0[2] are set to two
 * light greys at boot. */
const u32 tile_checker[8] = {
    0x12121212, 0x21212121, 0x12121212, 0x21212121,
    0x12121212, 0x21212121, 0x12121212, 0x21212121
};

/* Solid fill of palette index 1 - the PLAIN background mode. */
const u32 tile_plain[8] = {
    0x11111111, 0x11111111, 0x11111111, 0x11111111,
    0x11111111, 0x11111111, 0x11111111, 0x11111111
};

/* L-bracket corner marker (top-left corner); the COLLISION test draws it at
 * each box corner with the appropriate h/v flip, PAL3 index 1 (white). */
const u32 tile_corner[8] = {
    0x11100000,
    0x11000000,
    0x10000000,
    0x00000000,
    0x00000000,
    0x00000000,
    0x00000000,
    0x00000000
};

/* ---- SCENE background tiles (PAL0) -------------------------------------- */

/* Court floor: solid dark green (PAL0 index 3). */
const u32 tile_floor[8] = {
    0x33333333, 0x33333333, 0x33333333, 0x33333333,
    0x33333333, 0x33333333, 0x33333333, 0x33333333
};

/* Court boundary variants: floor plus 2-pixel white lines (index 15). */
const u32 tile_court_top[8] = {
    0xFFFFFFFF, 0xFFFFFFFF, 0x33333333, 0x33333333,
    0x33333333, 0x33333333, 0x33333333, 0x33333333
};
const u32 tile_court_bottom[8] = {
    0x33333333, 0x33333333, 0x33333333, 0x33333333,
    0x33333333, 0x33333333, 0xFFFFFFFF, 0xFFFFFFFF
};
const u32 tile_court_left[8] = {
    0xFF333333, 0xFF333333, 0xFF333333, 0xFF333333,
    0xFF333333, 0xFF333333, 0xFF333333, 0xFF333333
};
const u32 tile_court_right[8] = {
    0x333333FF, 0x333333FF, 0x333333FF, 0x333333FF,
    0x333333FF, 0x333333FF, 0x333333FF, 0x333333FF
};
const u32 tile_court_tl[8] = {
    0xFFFFFFFF, 0xFFFFFFFF, 0xFF333333, 0xFF333333,
    0xFF333333, 0xFF333333, 0xFF333333, 0xFF333333
};
const u32 tile_court_tr[8] = {
    0xFFFFFFFF, 0xFFFFFFFF, 0x333333FF, 0x333333FF,
    0x333333FF, 0x333333FF, 0x333333FF, 0x333333FF
};
const u32 tile_court_bl[8] = {
    0xFF333333, 0xFF333333, 0xFF333333, 0xFF333333,
    0xFF333333, 0xFF333333, 0xFFFFFFFF, 0xFFFFFFFF
};
const u32 tile_court_br[8] = {
    0x333333FF, 0x333333FF, 0x333333FF, 0x333333FF,
    0x333333FF, 0x333333FF, 0xFFFFFFFF, 0xFFFFFFFF
};

/* GRID ruler: 1-pixel line (PAL0 index 2) on top and left edges. */
const u32 tile_grid[8] = {
    0x22222222, 0x20000000, 0x20000000, 0x20000000,
    0x20000000, 0x20000000, 0x20000000, 0x20000000
};

/* EDIT cursor halves: hollow 16x8 cell outline (PAL3 index 1). */
const u32 tile_cursor_l[8] = {
    0x11111111, 0x10000000, 0x10000000, 0x10000000,
    0x10000000, 0x10000000, 0x10000000, 0x11111111
};
const u32 tile_cursor_r[8] = {
    0x11111111, 0x00000001, 0x00000001, 0x00000001,
    0x00000001, 0x00000001, 0x00000001, 0x11111111
};
