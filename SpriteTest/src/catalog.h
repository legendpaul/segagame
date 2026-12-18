/*
 * catalog.h - Data-driven sprite registry for SPRITE TEST.
 *
 * THE key file of this project. Every testable sprite is one row in the
 * g_catalog[] table (see catalog.c): name, owning sheet, tile pointer,
 * tile count, hardware sprite dimensions (in 8x8 tiles) and palette line.
 *
 * ADDING A NEW SPRITE (for future sessions):
 *   1. Put the tile data somewhere reachable (a new .inc, sprite_art.c,
 *      or copy an existing block).
 *   2. Add ONE row to g_catalog[] in catalog.c. Keep rows grouped by sheet
 *      name - sheets are derived automatically by scanning for distinct
 *      sheet strings in row order, so contiguous grouping is required.
 *   3. Nothing else. The VRAM loader assigns base indices sequentially at
 *      boot and every screen/test reads from the table.
 *
 * Tile format: 8x8 4bpp, one u32 per row, MSB nibble = leftmost pixel,
 * index 0 transparent. Multi-tile sprites are column-major (col0
 * top-to-bottom first) so SPRITE_SIZE(wTiles,hTiles) + a base VRAM index
 * reads numTiles consecutive tiles correctly - see VDP_setSpriteFull().
 */
#ifndef _CATALOG_H_
#define _CATALOG_H_

#include "genesis.h"

typedef struct {
    const char *name;        /* e.g. "ISO_F_THROW" (<= 18 chars, on-screen) */
    const char *sheet;       /* e.g. "PLAYER_ISO", "BALL", "REFEREE"        */
    const u32  *tiles;       /* tile data, column-major hardware order      */
    u16         numTiles;    /* 16 for 4x4, 9 for 3x3, 6 for 3x2, ...       */
    u8          wTiles;      /* sprite width  in 8x8 tiles (SPRITE_SIZE w)  */
    u8          hTiles;      /* sprite height in 8x8 tiles (SPRITE_SIZE h)  */
    u8          palette;     /* PAL1 = team, PAL2 = referee, PAL3 = ball/FX */
} SpriteEntry;

typedef struct {
    const char *name;        /* sheet name (points into catalog rows)       */
    u16         first;       /* index of first catalog row in this sheet    */
    u16         count;       /* number of catalog rows in this sheet        */
} SheetInfo;

extern const SpriteEntry g_catalog[];
extern const u16         g_catalogCount;

/* VRAM base tile index per catalog row, filled by catalog_loadAll(). */
extern u16 g_vramBase[];

/* Sheet table, derived from g_catalog[] at boot by catalog_buildSheets(). */
extern SheetInfo g_sheets[];
extern u16 g_sheetCount;

/* Builds the sheet table. Call once before anything reads g_sheets. */
void catalog_buildSheets(void);

/* Uploads every catalog row's tiles to VRAM sequentially starting at
 * firstTile (pass TILE_USER_INDEX), filling g_vramBase[]. Returns the next
 * free tile index after the whole catalog (used for helper tiles). */
u16 catalog_loadAll(u16 firstTile);

/* Absolute catalog index for (sheetIdx, spriteInSheet). */
u16 catalog_indexOf(u16 sheetIdx, u16 spriteInSheet);

/* Inverse of catalog_indexOf(): maps an absolute index back to
 * (sheetIdx, spriteInSheet). */
void catalog_locate(u16 catalogIdx, u16 *sheetIdx, u16 *spriteInSheet);

/* Nonzero when the sheet is one of the stadium art sheets (STADIUM,
 * CROWD, ROOF, PITCH) - main.c swaps PAL0 to the stadium court palette
 * while one of those is selected. */
u8 catalog_isStadiumSheet(u16 sheetIdx);

#endif /* _CATALOG_H_ */
