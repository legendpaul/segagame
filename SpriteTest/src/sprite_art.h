/*
 * sprite_art.h - Non-player tile art and palettes for the SPRITE TEST catalog.
 *
 * Everything in this file is extracted VERBATIM from the sibling project
 * MicroRetroDodgeball (src/sprites_data.c) so the harness shows the exact
 * same bytes the game ships with. Only the C linkage changed: the arrays
 * were `static` there and are exported here so catalog.c can reference them.
 *
 * Tile encoding recap (same as the game):
 *   8x8 pixels, 4bpp, one u32 per row, 8 pixels x 4-bit nibbles,
 *   MSB nibble = leftmost pixel. Index 0 = transparent.
 *   Multi-tile sprites are stored in Genesis hardware column-major order
 *   (col0 top-to-bottom, then col1, ...), so a base VRAM index plus
 *   SPRITE_SIZE(w,h) reads numTiles consecutive tiles correctly.
 */
#ifndef _SPRITE_ART_H_
#define _SPRITE_ART_H_

#include "genesis.h"

/* ---- BALL sheet (PAL3) ------------------------------------------------ */

/* Ground shadow cast by the ball while airborne (single 8x8 tile). */
extern const u32 tile_ball_shadow[8];
/* Smaller, higher-altitude shadow variant. */
extern const u32 tile_ball_shadow_air[8];
/* Compact held-ball blob (single 8x8 tile). */
extern const u32 tile_ball_held[8];
/* Four 16x16 rotation frames packed as one 16-tile strip: frame f starts
 * at tile_ball16[f * 4]; each frame is a 2x2 (SPRITE_SIZE(2,2)) block in
 * column-major order. */
extern const u32 tile_ball16[16][8];

/* ---- RING sheet (PAL3) ------------------------------------------------ */

/* 24x16 elliptical selection rings, 3x2 hardware tiles (6 each). */
extern const u32 tile_ring_yellow[6][8];
extern const u32 tile_ring_red[6][8];

/* ---- IMPACT sheet (PAL3) ---------------------------------------------- */

/* 16x16 hit sparks, 2x2 hardware tiles (4 each). Gold marks player hits,
 * slate grey marks court/wall hits. */
extern const u32 tile_impact_burst[4][8];
extern const u32 tile_impact_grey[4][8];

/* ---- REFEREE sheet (PAL2) --------------------------------------------- */

/* ref_tiles.inc provides: 4 frames x 16 tiles of a 32x32 referee run
 * cycle (column-major), plus REF_FRAME_COUNT / REF_FRAME_TILE_COUNT /
 * REF_TILE_COUNT defines. It is included directly by catalog.c because it
 * also carries #defines. */

/* ---- Palettes ---------------------------------------------------------- */

/* Ball/ring/impact palette (PAL3) - verbatim from the game. */
extern const u16 pal_ball[16];

/* Team kit palettes (PAL1). Indices 2,5,6,7,12,13,14 are the hue-rotated
 * "kit ramp"; 1,3,4,8,9,10,11 are fixed skin/hair/outline tones. The
 * PALETTE test cycles these four. */
extern const u16 pal_team_red[16];
extern const u16 pal_team_blue[16];
extern const u16 pal_team_green[16];  /* was pal_team_portugal in the game */
extern const u16 pal_team_gold[16];

/* Referee palette (PAL2): idx1 white stripes, idx3 black, idx7 light skin,
 * idx15 skin shade - the slots the referee art's pixel remap writes into
 * (see sprites_data_load_referee_art in the game). */
extern const u16 pal_referee[16];

/* 8x8 1-pixel checker tile used by the VIEW/background toggle so sprite
 * transparency is readable on screenshots (PAL0 indices 1 and 2). */
extern const u32 tile_checker[8];

/* 8x8 solid fill (PAL0 index 1) used by the PLAIN background mode. */
extern const u32 tile_plain[8];

/* 8x8 L-bracket corner marker used by the COLLISION test to draw the AABB
 * outlines of both boxes (drawn 4x with h/v flip; PAL3 index 1). */
extern const u32 tile_corner[8];

/* ---- SCENE background tiles (all PAL0) --------------------------------- */

/* Solid court floor (PAL0 index 3, dark green - set at boot). */
extern const u32 tile_floor[8];
/* Court boundary variants: floor + 2-pixel white lines (PAL0 index 15)
 * on the named edge(s), so a bordered court rectangle can be assembled
 * on BG_B from nine tilemap placements. */
extern const u32 tile_court_top[8];
extern const u32 tile_court_bottom[8];
extern const u32 tile_court_left[8];
extern const u32 tile_court_right[8];
extern const u32 tile_court_tl[8];
extern const u32 tile_court_tr[8];
extern const u32 tile_court_bl[8];
extern const u32 tile_court_br[8];

/* Graph-paper ruler tile for the GRID background: black with a 1-pixel
 * line (PAL0 index 2) along the top and left edges - tiled it gives an
 * 8-pixel alignment grid. */
extern const u32 tile_grid[8];

/* EDIT screen cursor halves (PAL3 index 1, bright white): together they
 * draw a hollow 16x8 outline around the selected magnifier cell. */
extern const u32 tile_cursor_l[8];
extern const u32 tile_cursor_r[8];

#endif /* _SPRITE_ART_H_ */
