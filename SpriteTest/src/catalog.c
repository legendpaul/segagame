/*
 * catalog.c - The sprite registry itself. See catalog.h for the format and
 * the "how to add a sprite" recipe.
 *
 * Sheets (rows must stay grouped in this order):
 *   PLAYER_ISO  18 near-field player poses, 32x32 (4x4), PAL1 team colours
 *   PLAYER_FAR  18 far-field reductions,    24x24 (3x3), PAL1 team colours
 *   BALL         7 ball/shadow pieces,      8x8 and 16x16, PAL3
 *   RING         2 selection rings,         24x16 (3x2), PAL3
 *   IMPACT       2 hit sparks,              16x16 (2x2), PAL3
 *   REFEREE      4 referee run frames,      32x32 (4x4), PAL2
 *
 * All tile data is copied verbatim from MicroRetroDodgeball - the whole
 * point of this ROM is to exercise the exact bytes the game ships.
 */
#include "catalog.h"
#include "sprite_art.h"
#include <string.h>

/* Verbatim tile blocks from the sibling project (static linkage, so they
 * are included here directly rather than exported). */
#include "player_isometric_tiles.inc"
#include "ref_tiles.inc"
/* 32x32 (4x4) crops of the V2 stadium window for the STADIUM/CROWD/
 * ROOF/PITCH sheets (tools/build_stadium_v2.py). These are the exact
 * bytes the SCENE stadium backgrounds use, so the VIEW/EDIT screens can
 * inspect the imported art tile-by-tile. Palette: PAL0 (stadium court
 * palette - main.c swaps PAL0 while a stadium sheet is selected). */
#include "stadium_frags_v2.inc"

/* name, sheet, tiles, numTiles, wTiles, hTiles, palette */
#define ROW(n, s, t, nt, w, h, p) { n, s, (const u32 *)(t), nt, w, h, p }

const SpriteEntry g_catalog[] = {
    /* ---- PLAYER_ISO: 32x32 near-field poses (PAL1) ---- */
    ROW("ISO_F_STAND",     "PLAYER_ISO", tile_iso_front_stand,     16, 4, 4, PAL1),
    ROW("ISO_F_RUN",       "PLAYER_ISO", tile_iso_front_run,       16, 4, 4, PAL1),
    ROW("ISO_F_RUN_PASS",  "PLAYER_ISO", tile_iso_front_run_pass,  16, 4, 4, PAL1),
    ROW("ISO_F_RUN_ALT",   "PLAYER_ISO", tile_iso_front_run_alt,   16, 4, 4, PAL1),
    ROW("ISO_F_THROW",     "PLAYER_ISO", tile_iso_front_throw,     16, 4, 4, PAL1),
    ROW("ISO_F_PICKUP",    "PLAYER_ISO", tile_iso_front_pickup,    16, 4, 4, PAL1),
    ROW("ISO_F_HIT",       "PLAYER_ISO", tile_iso_front_hit,       16, 4, 4, PAL1),
    ROW("ISO_F_FALL",      "PLAYER_ISO", tile_iso_front_fall,      16, 4, 4, PAL1),
    ROW("ISO_F_CELEBRATE", "PLAYER_ISO", tile_iso_front_celebrate, 16, 4, 4, PAL1),
    ROW("ISO_B_STAND",     "PLAYER_ISO", tile_iso_back_stand,      16, 4, 4, PAL1),
    ROW("ISO_B_RUN",       "PLAYER_ISO", tile_iso_back_run,        16, 4, 4, PAL1),
    ROW("ISO_B_RUN_PASS",  "PLAYER_ISO", tile_iso_back_run_pass,   16, 4, 4, PAL1),
    ROW("ISO_B_RUN_ALT",   "PLAYER_ISO", tile_iso_back_run_alt,    16, 4, 4, PAL1),
    ROW("ISO_B_THROW",     "PLAYER_ISO", tile_iso_back_throw,      16, 4, 4, PAL1),
    ROW("ISO_B_PICKUP",    "PLAYER_ISO", tile_iso_back_pickup,     16, 4, 4, PAL1),
    ROW("ISO_B_HIT",       "PLAYER_ISO", tile_iso_back_hit,        16, 4, 4, PAL1),
    ROW("ISO_B_FALL",      "PLAYER_ISO", tile_iso_back_fall,       16, 4, 4, PAL1),
    ROW("ISO_B_CELEBRATE", "PLAYER_ISO", tile_iso_back_celebrate,  16, 4, 4, PAL1),

    /* ---- PLAYER_FAR: 24x24 far-side reductions (PAL1) ---- */
    ROW("FAR_F_STAND",     "PLAYER_FAR", tile_iso_far_front_stand,     9, 3, 3, PAL1),
    ROW("FAR_F_RUN",       "PLAYER_FAR", tile_iso_far_front_run,       9, 3, 3, PAL1),
    ROW("FAR_F_RUN_PASS",  "PLAYER_FAR", tile_iso_far_front_run_pass,  9, 3, 3, PAL1),
    ROW("FAR_F_RUN_ALT",   "PLAYER_FAR", tile_iso_far_front_run_alt,   9, 3, 3, PAL1),
    ROW("FAR_F_THROW",     "PLAYER_FAR", tile_iso_far_front_throw,     9, 3, 3, PAL1),
    ROW("FAR_F_PICKUP",    "PLAYER_FAR", tile_iso_far_front_pickup,    9, 3, 3, PAL1),
    ROW("FAR_F_HIT",       "PLAYER_FAR", tile_iso_far_front_hit,       9, 3, 3, PAL1),
    ROW("FAR_F_FALL",      "PLAYER_FAR", tile_iso_far_front_fall,      9, 3, 3, PAL1),
    ROW("FAR_F_CELEBRATE", "PLAYER_FAR", tile_iso_far_front_celebrate, 9, 3, 3, PAL1),
    ROW("FAR_B_STAND",     "PLAYER_FAR", tile_iso_far_back_stand,      9, 3, 3, PAL1),
    ROW("FAR_B_RUN",       "PLAYER_FAR", tile_iso_far_back_run,        9, 3, 3, PAL1),
    ROW("FAR_B_RUN_PASS",  "PLAYER_FAR", tile_iso_far_back_run_pass,   9, 3, 3, PAL1),
    ROW("FAR_B_RUN_ALT",   "PLAYER_FAR", tile_iso_far_back_run_alt,    9, 3, 3, PAL1),
    ROW("FAR_B_THROW",     "PLAYER_FAR", tile_iso_far_back_throw,      9, 3, 3, PAL1),
    ROW("FAR_B_PICKUP",    "PLAYER_FAR", tile_iso_far_back_pickup,     9, 3, 3, PAL1),
    ROW("FAR_B_HIT",       "PLAYER_FAR", tile_iso_far_back_hit,        9, 3, 3, PAL1),
    ROW("FAR_B_FALL",      "PLAYER_FAR", tile_iso_far_back_fall,       9, 3, 3, PAL1),
    ROW("FAR_B_CELEBRATE", "PLAYER_FAR", tile_iso_far_back_celebrate,  9, 3, 3, PAL1),

    /* ---- BALL: shadows, held blob, rotation frames (PAL3) ---- */
    ROW("SHADOW",     "BALL", tile_ball_shadow,     1, 1, 1, PAL3),
    ROW("SHADOW_AIR", "BALL", tile_ball_shadow_air, 1, 1, 1, PAL3),
    ROW("HELD",       "BALL", tile_ball_held,       1, 1, 1, PAL3),
    ROW("ROT_0",      "BALL", tile_ball16[0],       4, 2, 2, PAL3),
    ROW("ROT_1",      "BALL", tile_ball16[4],       4, 2, 2, PAL3),
    ROW("ROT_2",      "BALL", tile_ball16[8],       4, 2, 2, PAL3),
    ROW("ROT_3",      "BALL", tile_ball16[12],      4, 2, 2, PAL3),

    /* ---- RING: 24x16 selection rings (PAL3) ---- */
    ROW("YELLOW", "RING", tile_ring_yellow, 6, 3, 2, PAL3),
    ROW("RED",    "RING", tile_ring_red,    6, 3, 2, PAL3),

    /* ---- IMPACT: 16x16 hit sparks (PAL3) ---- */
    ROW("BURST", "IMPACT", tile_impact_burst, 4, 2, 2, PAL3),
    ROW("GREY",  "IMPACT", tile_impact_grey,  4, 2, 2, PAL3),

    /* ---- REFEREE: 32x32 run cycle (PAL2) ---- */
    ROW("RUN_0", "REFEREE", ref_tiles +  0, 16, 4, 4, PAL2),
    ROW("RUN_1", "REFEREE", ref_tiles + 16, 16, 4, 4, PAL2),
    ROW("RUN_2", "REFEREE", ref_tiles + 32, 16, 4, 4, PAL2),
    ROW("RUN_3", "REFEREE", ref_tiles + 48, 16, 4, 4, PAL2),

    /* ---- STADIUM/CROWD/ROOF/PITCH: 32x32 V2 window fragments (PAL0) ---- */
    ROW("OVERVIEW_FAR",  "STADIUM", stfrag_stadium_overview_far,  16, 4, 4, PAL0),
    ROW("OVERVIEW_NEAR", "STADIUM", stfrag_stadium_overview_near, 16, 4, 4, PAL0),
    ROW("FAR",   "CROWD", stfrag_crowd_far,   16, 4, 4, PAL0),
    ROW("LEFT",  "CROWD", stfrag_crowd_left,  16, 4, 4, PAL0),
    ROW("TIER",  "CROWD", stfrag_crowd_tier,  16, 4, 4, PAL0),
    ROW("RIGHT", "CROWD", stfrag_crowd_right, 16, 4, 4, PAL0),
    ROW("RIBS",   "ROOF", stfrag_roof_ribs,   16, 4, 4, PAL0),
    ROW("FASCIA", "ROOF", stfrag_roof_fascia, 16, 4, 4, PAL0),
    ROW("RIGHT",  "ROOF", stfrag_roof_right,  16, 4, 4, PAL0),
    ROW("STRIPES", "PITCH", stfrag_pitch_stripes, 16, 4, 4, PAL0),
    ROW("CORNER",  "PITCH", stfrag_pitch_corner,  16, 4, 4, PAL0),
    ROW("NET",     "PITCH", stfrag_pitch_net,     16, 4, 4, PAL0),
};

const u16 g_catalogCount = sizeof(g_catalog) / sizeof(g_catalog[0]);

u16 g_vramBase[sizeof(g_catalog) / sizeof(g_catalog[0])];

SheetInfo g_sheets[16];
u16 g_sheetCount = 0;

void catalog_buildSheets(void)
{
    u16 i;
    g_sheetCount = 0;
    for (i = 0; i < g_catalogCount; i++)
    {
        if (g_sheetCount == 0 ||
            g_catalog[i].sheet != g_sheets[g_sheetCount - 1].name)
        {
            /* Rows are grouped by sheet, so a pointer change starts a new
             * sheet. strcmp is unnecessary - the sheet strings are shared
             * literals from the same table. */
            g_sheets[g_sheetCount].name  = g_catalog[i].sheet;
            g_sheets[g_sheetCount].first = i;
            g_sheets[g_sheetCount].count = 1;
            g_sheetCount++;
        }
        else
        {
            g_sheets[g_sheetCount - 1].count++;
        }
    }
}

u16 catalog_loadAll(u16 firstTile)
{
    u16 i;
    u16 base = firstTile;
    for (i = 0; i < g_catalogCount; i++)
    {
        g_vramBase[i] = base;
        VDP_loadTileData(g_catalog[i].tiles, base, g_catalog[i].numTiles, DMA);
        base = (u16)(base + g_catalog[i].numTiles);
    }
    return base;
}

u16 catalog_indexOf(u16 sheetIdx, u16 spriteInSheet)
{
    return (u16)(g_sheets[sheetIdx].first + spriteInSheet);
}

u8 catalog_isStadiumSheet(u16 sheetIdx)
{
    const char *n = g_sheets[sheetIdx].name;
    return (u8)(!strcmp(n, "STADIUM") || !strcmp(n, "CROWD") ||
                !strcmp(n, "ROOF")    || !strcmp(n, "PITCH"));
}

void catalog_locate(u16 catalogIdx, u16 *sheetIdx, u16 *spriteInSheet)
{
    u16 s;
    for (s = 0; s < g_sheetCount; s++)
    {
        if (catalogIdx >= g_sheets[s].first &&
            catalogIdx <  g_sheets[s].first + g_sheets[s].count)
        {
            *sheetIdx      = s;
            *spriteInSheet = (u16)(catalogIdx - g_sheets[s].first);
            return;
        }
    }
    *sheetIdx = 0;
    *spriteInSheet = 0;
}
