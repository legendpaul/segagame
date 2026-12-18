/*
 * main.c - SPRITE TEST entry point and screen state machine.
 *
 * An interactive sprite test harness for the MicroRetroDodgeball art set.
 * It is designed to be driven by an AI model watching emulator screenshots
 * and sending joypad inputs: every screen has a fixed text layout, every
 * state transition appends a line to a persistent 6-line on-screen LOG
 * (rows 22-27), and the current joypad mapping is always shown on row 1.
 *
 * Fixed screen layout (320x224, 40x28 text cells):
 *   row  0     header: SPRITETEST V2 S:<SCR> SH:<n/N> SP:<n/N>
 *   row  1     help:   current joypad mapping
 *   rows 2-14  list area (menus) / sprite anchor area (tests)
 *   rows 15-21 INFO block: name, sheet, size, tiles, VRAM base, palette,
 *              X/Y, catalog position, team palette, background, and
 *              per-test state (frame/FPS, overlap rect, placements,
 *              animation frame, editor tile/cursor, ...)
 *   rows 22-27 LOG: last 6 events, newest at the bottom. Never cleared.
 *
 * Sprite anchor: the sprite under test is drawn centred at (160,68) so a
 * screenshot reader always knows where to look. MOVE/COLLISION let it roam.
 *
 * Background rule: the screen is always DARK (white text on black) except
 * for bounded display-area art that never touches text rows: the VIEW
 * preview box (tiles x 12..27, rows 2..14), the SCENE backgrounds (rows
 * 2-14 only) and the EDIT magnifier (cols 2..17, rows 2..9). No background
 * mode ever puts bright tiles behind header/help/INFO/LOG text.
 *
 * Only legacy SGDK calls are used (same style as MicroRetroDodgeball):
 * VDP_loadTileData for the one-time boot upload, VDP_setSpriteFull for the
 * 16 sprite slots, VDP_updateSprites + SYS_doVBlankProcess per frame.
 */
#include "genesis.h"
#include "catalog.h"
#include "sprite_art.h"
#include "scenes.h"
#include "anims.h"
#include "stadium.h"

/* ------------------------------------------------------------------ */
/* Screen ids. Names are capped at 5 chars so the header fits 40 cols. */
/* ------------------------------------------------------------------ */
enum {
    SCR_SHEET = 0,  /* sheet select          */
    SCR_SPRITE,     /* sprite select         */
    SCR_MENU,       /* test menu             */
    SCR_VIEW,       /* static view + info    */
    SCR_ANIM,       /* animation cycle       */
    SCR_MOVE,       /* d-pad movement        */
    SCR_COLL,       /* AABB collision+sweep  */
    SCR_PAL,        /* team palette cycle    */
    SCR_SCEN,       /* scene composer        */
    SCR_ANML,       /* animation list player */
    SCR_EDIT        /* pixel editor          */
};

static const char *const scrNames[] = {
    "SHEET", "SPRIT", "MENU", "VIEW", "ANIM", "MOVE", "COLL", "PAL",
    "SCEN", "ANML", "EDIT"
};

static const char *const helpLines[] = {
    "UD=SEL A/START=OPEN",                /* SCR_SHEET  */
    "UD=SEL LR=PAGE A=OPEN B=BACK",       /* SCR_SPRITE */
    "UD=SEL A=RUN B=BACK",                /* SCR_MENU   */
    "LR=SPRITE C=BG B=BACK",              /* SCR_VIEW  */
    "LR=FPS A=PAUSE B=BACK",              /* SCR_ANIM   */
    "DPAD=MOVE A=FAST B=BACK",            /* SCR_MOVE   */
    "DPAD=MV XYZM=BOX ST=SWEEP B=BACK",   /* SCR_COLL   */
    "LR=TEAM-PAL(PAL1) B=BACK",           /* SCR_PAL    */
    "UD=SEL C=SPR X=PAL Z=FLIP ST=LINK",  /* SCR_SCEN   */
    "UD=ANIM A=PLAY LR=STEP C=SPD ST=LP", /* SCR_ANML   */
    "A=COL Y=TILE X=EXP ST=FILL B=BACK"   /* SCR_EDIT   */
};

/* Test menu entries -> screen ids. */
#define TEST_COUNT 8
static const char *const testNames[TEST_COUNT] = {
    "VIEW", "ANIMATE", "ANMLIST", "MOVE", "COLLISION", "SCENE", "EDIT",
    "PALETTE"
};
static const u8 testScreens[TEST_COUNT] = {
    SCR_VIEW, SCR_ANIM, SCR_ANML, SCR_MOVE, SCR_COLL, SCR_SCEN, SCR_EDIT,
    SCR_PAL
};

/* Team palettes cycled by the PALETTE test (applied to PAL1). */
#define TEAM_PAL_COUNT 4
static const u16 *const teamPals[TEAM_PAL_COUNT] = {
    pal_team_red, pal_team_blue, pal_team_green, pal_team_gold
};
static const char *const teamPalNames[TEAM_PAL_COUNT] = {
    "RED", "BLUE", "GREEN", "GOLD"
};

/* Background modes for the C-key toggle in VIEW. */
#define BG_COUNT 3
static const char *const bgNames[BG_COUNT] = { "NONE", "CHECKER", "PLAIN" };

/* ANIMATE speed steps (frames per second at 60 Hz). */
#define FPS_COUNT 11
static const u8 fpsSteps[FPS_COUNT] = { 1, 2, 3, 4, 6, 8, 10, 12, 15, 20, 30 };

/* Sprite anchor (screen centre of the display area, rows 2-14). */
#define ANCHOR_X 160
#define ANCHOR_Y 68

/* COLLISION adjustable box steps (pixels, 8..64). */
#define BOX_MIN 8
#define BOX_MAX 64

/* EDIT magnifier placement: source pixel (cx,cy) occupies BG_B tilemap
 * cells (2+cx*2, 2+cy) and (3+cx*2, 2+cy) - a 2x1 squashed zoom (16x8 px
 * per source pixel). A square 2x2 zoom would need 16 tile rows; the
 * display area has 13, so 2x1 is the largest full-tile fit. */
#define EDIT_MAG_COL 2
#define EDIT_MAG_ROW 2
#define EDIT_HEX_COL 20
#define EDIT_PREVIEW_X 264
#define EDIT_PREVIEW_Y 40

/* SCENE court rectangle (BG_B tilemap cells, rows 2-14 display area). */
#define COURT_X0 6
#define COURT_Y0 3
#define COURT_X1 33
#define COURT_Y1 13
#define COURT_MID 20

/* SRAM offset of the EDIT export block ('PXEX' + catIdx + numTiles +
 * numTiles*32 bytes of tile data, big-endian, odd byte lane). */
#define EXPORT_SRAM_OFF 0x7800

/* ------------------------------------------------------------------ */
/* State                                                               */
/* ------------------------------------------------------------------ */
static u8  screen = SCR_SHEET;
static u8  enteredScreen = 0xFF;    /* != screen forces enter on 1st loop */

static u16 sheetIdx = 0;            /* current sheet                     */
static u16 sprIdx = 0;              /* sprite index inside current sheet */
static u16 catIdx = 0;              /* absolute catalog index            */

static u16 menuIdx = 0;             /* TEST MENU cursor                  */
static u16 listPage = 0;            /* SPRITE SELECT page                */

static s16 posX = 0, posY = 0;      /* MOVE/COLL sprite A top-left       */
static u8  moveFast = 0;            /* MOVE: A held during last motion   */

static u16 animFrame = 0;           /* ANIMATE: frame index within sheet */
static u16 animFpsIdx = 7;          /* -> 12 fps default                 */
static u16 animTick = 0;
static u8  animPaused = FALSE;

static u8  teamPalIdx = 0;          /* PALETTE: current team palette     */
static u8  bgMode = 0;              /* VIEW: background mode (NONE=dark) */

static u8  collOverlap = FALSE;     /* COLLISION: current AABB result    */
static s16 collBX = 0, collBY = 0;  /* COLLISION: fixed sprite B top-left*/
static u16 collBIdx = 0;            /* COLLISION: catalog index of B     */
static u16 collAW = 0, collAH = 0;  /* COLLISION: adjustable box A px    */
static u16 collBW = 0, collBH = 0;  /* COLLISION: adjustable box B px    */
static u8  sweep = 0;               /* COLLISION: sweep sub-mode active  */

static u16 sceneIdx = 0;            /* SCENE: current scene              */
static ScenePl scnPl[SCENE_MAX_PL]; /* SCENE: RAM working placements     */
static u8  scnSel = 0;              /* SCENE: selected placement         */
static u8  scnLinkRev = 0;          /* SCENE: link-order demo toggle     */

static u16 anmlIdx = 0;             /* ANMLIST: current anim definition  */
static u16 anmlFrame = 0;           /* ANMLIST: frame index in anim      */
static u16 anmlTick = 0;
static u8  anmlPaused = FALSE;
static u8  anmlSpeed = 0;           /* 0=x1 1=x2 2=x4                    */
static u8  anmlLoop = TRUE;

static u16 editTileIdx = 0;         /* EDIT: tile within the sprite      */
static u8  editCurX = 0, editCurY = 0;   /* EDIT: cursor in the tile    */
static u32 editBuf[16][8];          /* EDIT: session tile working copy   */
static u16 editCat = 0xFFFF;        /* catalog index loaded in editBuf   */

static u16 joyCur = 0, joyPrev = 0, joyPressed = 0;
static u32 frameTick = 0;           /* global frame counter (cursor blink) */

/* Helper tile VRAM indices (loaded right after the catalog). */
static u16 tileIdxChecker = 0, tileIdxPlain = 0, tileIdxCorner = 0;
static u16 tileIdxSolid = 0;        /* base of 15 solid tiles (idx 1-15) */
static u16 tileIdxFloor = 0;        /* court floor                       */
static u16 tileIdxCourtTop = 0, tileIdxCourtBottom = 0;
static u16 tileIdxCourtLeft = 0, tileIdxCourtRight = 0;
static u16 tileIdxCourtTL = 0, tileIdxCourtTR = 0;
static u16 tileIdxCourtBL = 0, tileIdxCourtBR = 0;
static u16 tileIdxGrid = 0;         /* 8px ruler                         */
static u16 tileIdxCursorL = 0, tileIdxCursorR = 0;   /* EDIT cell cursor */

/* ------------------------------------------------------------------ */
/* LOG: 6 persistent lines on rows 22-27. Never cleared on screen      */
/* changes - this is the primary machine-readable event stream.        */
/* ------------------------------------------------------------------ */
#define LOG_LINES 6
#define LOG_ROW   22
static char logBuf[LOG_LINES][41];
static char strBuf[48];             /* scratch for sprintf               */

static void log_redraw(void)
{
    u8 i;
    for (i = 0; i < LOG_LINES; i++)
        VDP_drawTextFill(logBuf[i], 0, (u16)(LOG_ROW + i), 40);
}

static void log_push(const char *s)
{
    u8 i;
    for (i = 0; i + 1 < LOG_LINES; i++)
        strcpy(logBuf[i], logBuf[i + 1]);
    strncpy(logBuf[LOG_LINES - 1], s, 40);
    logBuf[LOG_LINES - 1][40] = 0;
    log_redraw();
}

/* ------------------------------------------------------------------ */
/* Sprite slot helpers. Slots 0..15 only; the link chain always ends   */
/* with a parked slot whose link is 0 (same terminating pattern as     */
/* sprites_data_hide_all_sprites() in the sibling project).            */
/* ------------------------------------------------------------------ */
static void park_from(u8 firstSlot)
{
    u8 i;
    for (i = firstSlot; i < 16; i++)
        VDP_setSpriteFull(i, 0, -32, SPRITE_SIZE(1, 1),
                          TILE_ATTR_FULL(PAL0, 0, FALSE, FALSE, 0),
                          (u8)(i < 15 ? i + 1 : 0));
}

static void draw_entry(u8 slot, u16 idx, s16 x, s16 y, u8 link)
{
    const SpriteEntry *e = &g_catalog[idx];
    VDP_setSpriteFull(slot, x, y, SPRITE_SIZE(e->wTiles, e->hTiles),
                      TILE_ATTR_FULL(e->palette, 1, FALSE, FALSE,
                                     g_vramBase[idx]),
                      link);
}

/* SCENE variant with palette override and hflip. */
static void draw_entry_ex(u8 slot, u16 idx, s16 x, s16 y, u8 palOv,
                          u8 hflip, u8 prio, u8 link)
{
    const SpriteEntry *e = &g_catalog[idx];
    u8 pal = (palOv == SCN_PAL_DEF) ? e->palette : palOv;
    VDP_setSpriteFull(slot, x, y, SPRITE_SIZE(e->wTiles, e->hTiles),
                      TILE_ATTR_FULL(pal, prio, FALSE, hflip,
                                     g_vramBase[idx]),
                      link);
}

/* PAL0 serves two masters: SpriteTest's default text/helper colours and
 * the stadium court palette (stadium.c). Stadium colours apply while a
 * stadium SCENE background is active OR while a stadium sheet
 * (STADIUM/CROWD/ROOF/PITCH) is selected for browsing. Colour 0 stays
 * black and 15 white in both palettes, so text is unaffected. */
static void pal0_sync(void)
{
    bool stadium = (screen == SCR_SCEN &&
                    stadium_sceneBg(g_scenes[sceneIdx].bg)) ||
                   catalog_isStadiumSheet(sheetIdx);
    if (stadium)
        stadium_applyPal0();
    else
        pal0_applyDefault();
}

/* One L-bracket corner of an AABB outline (COLLISION test). */
static void draw_corner(u8 slot, s16 x, s16 y, bool hflip, bool vflip, u8 link)
{
    VDP_setSpriteFull(slot, x, y, SPRITE_SIZE(1, 1),
                      TILE_ATTR_FULL(PAL3, 1, vflip, hflip, tileIdxCorner),
                      link);
}

/* ------------------------------------------------------------------ */
/* Background (BG_B). Readability rule: the screen default is DARK     */
/* (empty tiles over PAL0 colour 0, which is set to pure black at      */
/* boot), so white text always sits on black. CHECKER/PLAIN exist only */
/* to make sprite transparency readable, so they fill ONLY a bounded   */
/* preview box around the sprite anchor - never behind any text.       */
/* Preview box: tiles x 12..27 (128px), rows 2..14 (104px) - exactly   */
/* the sprite display area, leaving header (row 0), help (row 1),      */
/* INFO (rows 15-21) and LOG (rows 22-27) white-on-dark in every mode. */
/* ------------------------------------------------------------------ */
#define BG_BOX_X 12
#define BG_BOX_Y 2
#define BG_BOX_W 16
#define BG_BOX_H 13

static void bg_apply(void)
{
    /* 1. Wipe the whole BG_B plane back to empty (dark). This also       */
    /*    guarantees the INFO/LOG regions stay dark after leaving         */
    /*    CHECKER/PLAIN - no stale bright tiles can survive a mode change. */
    VDP_fillTileMapRect(BG_B, TILE_ATTR_FULL(PAL0, 0, FALSE, FALSE, 0),
                        0, 0, 40, 28);

    /* 2. CHECKER/PLAIN: fill only the bounded preview box behind the     */
    /*    sprite under test. Text rows are untouched.                     */
    if (bgMode == 1)
        VDP_fillTileMapRect(BG_B,
                            TILE_ATTR_FULL(PAL0, 0, FALSE, FALSE,
                                           tileIdxChecker),
                            BG_BOX_X, BG_BOX_Y, BG_BOX_W, BG_BOX_H);
    else if (bgMode == 2)
        VDP_fillTileMapRect(BG_B,
                            TILE_ATTR_FULL(PAL0, 0, FALSE, FALSE,
                                           tileIdxPlain),
                            BG_BOX_X, BG_BOX_Y, BG_BOX_W, BG_BOX_H);
}

/* ------------------------------------------------------------------ */
/* SCENE backgrounds. Fill ONLY the display area (rows 2-14); header,  */
/* help, INFO and LOG rows always stay empty (white-on-black text).    */
/* ------------------------------------------------------------------ */
static void scene_drawBg(u8 bg)
{
    u8 x, y;

    /* Wipe the whole plane first - no stale tiles from other screens. */
    VDP_fillTileMapRect(BG_B, TILE_ATTR_FULL(PAL0, 0, FALSE, FALSE, 0),
                        0, 0, 40, 28);
    /* The stadium roof/net overlay lives on BG_A rows 2-14. Wipe those
     * cells for EVERY background so a previous stadium scene can never
     * leave stale priority tiles behind (rows 2-14 carry no text). */
    VDP_fillTileMapRect(BG_A, TILE_ATTR_FULL(PAL0, 0, FALSE, FALSE, 0),
                        0, 2, 40, 13);

    if (bg == SCN_BG_STADIUM_V1 || bg == SCN_BG_STADIUM_V2)
    {
        if (!stadium_paint(bg == SCN_BG_STADIUM_V2 ? 2 : 1))
            log_push("LOG>STADIUM VRAM OVERFLOW");
    }
    else if (bg == SCN_BG_GRID)
    {
        VDP_fillTileMapRect(BG_B,
                            TILE_ATTR_FULL(PAL0, 0, FALSE, FALSE,
                                           tileIdxGrid),
                            0, 2, 40, 13);
    }
    else if (bg == SCN_BG_COURT)
    {
        /* Floor. */
        VDP_fillTileMapRect(BG_B,
                            TILE_ATTR_FULL(PAL0, 0, FALSE, FALSE,
                                           tileIdxFloor),
                            COURT_X0, COURT_Y0,
                            (u16)(COURT_X1 - COURT_X0 + 1),
                            (u16)(COURT_Y1 - COURT_Y0 + 1));
        /* Edges. */
        for (x = (u8)(COURT_X0 + 1); x < COURT_X1; x++)
        {
            VDP_setTileMapXY(BG_B, TILE_ATTR_FULL(PAL0, 0, FALSE, FALSE,
                             tileIdxCourtTop), x, COURT_Y0);
            VDP_setTileMapXY(BG_B, TILE_ATTR_FULL(PAL0, 0, FALSE, FALSE,
                             tileIdxCourtBottom), x, COURT_Y1);
        }
        for (y = (u8)(COURT_Y0 + 1); y < COURT_Y1; y++)
        {
            VDP_setTileMapXY(BG_B, TILE_ATTR_FULL(PAL0, 0, FALSE, FALSE,
                             tileIdxCourtLeft), COURT_X0, y);
            VDP_setTileMapXY(BG_B, TILE_ATTR_FULL(PAL0, 0, FALSE, FALSE,
                             tileIdxCourtRight), COURT_X1, y);
        }
        /* Corners. */
        VDP_setTileMapXY(BG_B, TILE_ATTR_FULL(PAL0, 0, FALSE, FALSE,
                         tileIdxCourtTL), COURT_X0, COURT_Y0);
        VDP_setTileMapXY(BG_B, TILE_ATTR_FULL(PAL0, 0, FALSE, FALSE,
                         tileIdxCourtTR), COURT_X1, COURT_Y0);
        VDP_setTileMapXY(BG_B, TILE_ATTR_FULL(PAL0, 0, FALSE, FALSE,
                         tileIdxCourtBL), COURT_X0, COURT_Y1);
        VDP_setTileMapXY(BG_B, TILE_ATTR_FULL(PAL0, 0, FALSE, FALSE,
                         tileIdxCourtBR), COURT_X1, COURT_Y1);
        /* Centre line (white left-edge of column COURT_MID = x 160). */
        for (y = (u8)(COURT_Y0 + 1); y < COURT_Y1; y++)
            VDP_setTileMapXY(BG_B, TILE_ATTR_FULL(PAL0, 0, FALSE, FALSE,
                             tileIdxCourtLeft), COURT_MID, y);
    }
    /* SCN_BG_DARK: wipe only. */
}

/* ------------------------------------------------------------------ */
/* Text chrome: header (row 0), help (row 1), INFO block (15-21).      */
/* ------------------------------------------------------------------ */
static void draw_header(void)
{
    sprintf(strBuf, "SPRITETEST V2 S:%s SH:%d/%d SP:%d/%d",
            scrNames[screen],
            sheetIdx + 1, g_sheetCount,
            sprIdx + 1, g_sheets[sheetIdx].count);
    VDP_drawTextFill(strBuf, 0, 0, 40);
}

/* Rows 15-21. Fully overwritten every frame with VDP_drawTextFill so    */
/* stale characters can never survive a state change.                    */
static void draw_info(void)
{
    const SpriteEntry *e = &g_catalog[catIdx];
    u16 wpx = (u16)(e->wTiles * 8);
    u16 hpx = (u16)(e->hTiles * 8);

    sprintf(strBuf, "NAME:%s", e->name);
    VDP_drawTextFill(strBuf, 0, 15, 40);

    sprintf(strBuf, "SHT:%s SIZE:%dx%d T:%d", e->sheet, wpx, hpx, e->numTiles);
    VDP_drawTextFill(strBuf, 0, 16, 40);

    sprintf(strBuf, "VRAM:%d PAL:%d X:%d Y:%d",
            g_vramBase[catIdx], e->palette, posX, posY);
    VDP_drawTextFill(strBuf, 0, 17, 40);

    sprintf(strBuf, "CAT:%d/%d TEAM:%s BG:%s",
            catIdx + 1, g_catalogCount,
            teamPalNames[teamPalIdx], bgNames[bgMode]);
    VDP_drawTextFill(strBuf, 0, 18, 40);

    /* Per-test state lines. */
    switch (screen)
    {
        case SCR_ANIM:
        {
            const SpriteEntry *f =
                &g_catalog[catalog_indexOf(sheetIdx, animFrame)];
            sprintf(strBuf, "FRM:%d/%d FPS:%d %s",
                    animFrame + 1, g_sheets[sheetIdx].count,
                    fpsSteps[animFpsIdx], animPaused ? "PAUSED" : "RUN");
            VDP_drawTextFill(strBuf, 0, 19, 40);
            sprintf(strBuf, "POSE:%s", f->name);
            VDP_drawTextFill(strBuf, 0, 20, 40);
            break;
        }
        case SCR_MOVE:
            sprintf(strBuf, "SPD:%dPX/FRAME", moveFast ? 4 : 1);
            VDP_drawTextFill(strBuf, 0, 19, 40);
            VDP_drawTextFill("", 0, 20, 40);
            break;
        case SCR_COLL:
        {
            const SpriteEntry *b = &g_catalog[collBIdx];
            sprintf(strBuf, "OVERLAP:%s B:%s",
                    collOverlap ? "YES" : "NO", b->name);
            VDP_drawTextFill(strBuf, 0, 19, 40);
            if (collOverlap)
            {
                s16 ax1 = (s16)(posX + collAW), ay1 = (s16)(posY + collAH);
                s16 bx1 = (s16)(collBX + collBW);
                s16 by1 = (s16)(collBY + collBH);
                s16 rx0 = posX > collBX ? posX : collBX;
                s16 ry0 = posY > collBY ? posY : collBY;
                s16 rx1 = ax1 < bx1 ? ax1 : bx1;
                s16 ry1 = ay1 < by1 ? ay1 : by1;
                sprintf(strBuf, "RECT:%d,%d..%d,%d", rx0, ry0, rx1, ry1);
            }
            else strBuf[0] = 0;
            VDP_drawTextFill(strBuf, 0, 20, 40);
            sprintf(strBuf, "BOXA:%dx%d BOXB:%dx%d%s",
                    collAW, collAH, collBW, collBH,
                    sweep ? " SWEEP" : "");
            VDP_drawTextFill(strBuf, 0, 21, 40);
            break;
        }
        case SCR_PAL:
            sprintf(strBuf, "TEAM PALETTE:%s", teamPalNames[teamPalIdx]);
            VDP_drawTextFill(strBuf, 0, 19, 40);
            VDP_drawTextFill("(APPLIES TO PAL1 ART)", 0, 20, 40);
            break;
        case SCR_SCEN:
        {
            u8 k;
            u8 count = g_scenes[sceneIdx].count;
            for (k = 0; k < 3; k++)
            {
                u8 n = (u8)((scnSel + count - 1 + k) % count);
                const ScenePl *pl = &scnPl[n];
                sprintf(strBuf, "%c%d:%s %d,%d",
                        n == scnSel ? '>' : ' ', n,
                        g_catalog[pl->cat].name, pl->x, pl->y);
                VDP_drawTextFill(strBuf, 0, (u16)(19 + k), 40);
            }
            break;
        }
        case SCR_ANML:
        {
            const AnimDef *ad = &g_anims[anmlIdx];
            const SpriteEntry *f = &g_catalog[ad->fr[anmlFrame].cat];
            sprintf(strBuf, "ANIM:%s F:%d/%d D:%d x%d",
                    ad->name, anmlFrame + 1, ad->count,
                    ad->fr[anmlFrame].dur, 1 << anmlSpeed);
            VDP_drawTextFill(strBuf, 0, 19, 40);
            sprintf(strBuf, "ENT:%s LP:%s %s",
                    f->name, anmlLoop ? "Y" : "N",
                    anmlPaused ? "PAUSED" : "RUN");
            VDP_drawTextFill(strBuf, 0, 20, 40);
            break;
        }
        case SCR_EDIT:
        {
            u32 w = editBuf[editTileIdx][editCurY];
            u8 pix = (u8)((w >> (28 - editCurX * 4)) & 0xF);
            sprintf(strBuf, "TILE:%d/%d CUR:%d,%d C:%X",
                    editTileIdx + 1, e->numTiles, editCurX, editCurY, pix);
            VDP_drawTextFill(strBuf, 0, 19, 40);
            VDP_drawTextFill("X=EXPORT(SRAM+LOG) ST=FILL", 0, 20, 40);
            break;
        }
        default:
            VDP_drawTextFill("", 0, 19, 40);
            VDP_drawTextFill("", 0, 20, 40);
            break;
    }
    if (screen != SCR_COLL)
        VDP_drawTextFill("", 0, 21, 40);
}

/* ------------------------------------------------------------------ */
/* Menu list drawing (sheet select / sprite select / test menu).       */
/* ------------------------------------------------------------------ */
#define LIST_ROW 3
#define LIST_ROWS 12

static void draw_sheet_list(void)
{
    u16 i;
    VDP_clearTextArea(0, 2, 40, 13);
    for (i = 0; i < g_sheetCount; i++)
    {
        sprintf(strBuf, "%c%s (%d)", i == sheetIdx ? '>' : ' ',
                g_sheets[i].name, g_sheets[i].count);
        VDP_drawText(strBuf, 1, (u16)(LIST_ROW + i));
    }
}

static void draw_sprite_list(void)
{
    u16 i;
    u16 count = g_sheets[sheetIdx].count;
    u16 base = (u16)(listPage * LIST_ROWS);
    u16 shown = count - base;
    if (shown > LIST_ROWS) shown = LIST_ROWS;
    VDP_clearTextArea(0, 2, 40, 13);
    for (i = 0; i < shown; i++)
    {
        u16 idx = (u16)(base + i);
        sprintf(strBuf, "%c%s", idx == sprIdx ? '>' : ' ',
                g_catalog[g_sheets[sheetIdx].first + idx].name);
        VDP_drawText(strBuf, 1, (u16)(LIST_ROW + i));
    }
    sprintf(strBuf, "PAGE %d/%d", listPage + 1,
            (count + LIST_ROWS - 1) / LIST_ROWS);
    VDP_drawTextFill(strBuf, 28, 2, 12);
}

static void draw_test_menu(void)
{
    u16 i;
    VDP_clearTextArea(0, 2, 40, 13);
    VDP_drawText("SELECT TEST:", 1, LIST_ROW);
    for (i = 0; i < TEST_COUNT; i++)
    {
        sprintf(strBuf, "%c%s", i == menuIdx ? '>' : ' ', testNames[i]);
        VDP_drawText(strBuf, 1, (u16)(LIST_ROW + 2 + i));
    }
}

/* ------------------------------------------------------------------ */
/* EDIT helpers: session working copy, magnifier, hex readout, export. */
/* ------------------------------------------------------------------ */

/* Loads the current catalog sprite's tiles from ROM into the editable
 * session buffer (only when the sprite changed - edits survive screen
 * exits, so the whole session is non-destructive VRAM/RAM only). */
static void edit_ensureLoaded(void)
{
    u16 t;
    if (editCat == catIdx)
        return;
    for (t = 0; t < g_catalog[catIdx].numTiles; t++)
        memcpy(editBuf[t], &g_catalog[catIdx].tiles[t * 8], 32);
    editCat = catIdx;
    editTileIdx = 0;
    editCurX = 0;
    editCurY = 0;
}

/* Writes one edited tile back to the sprite's VRAM (live everywhere). */
static void edit_uploadTile(void)
{
    VDP_loadTileData((const u32 *)editBuf[editTileIdx],
                     (u16)(g_vramBase[catIdx] + editTileIdx), 1, DMA);
}

/* Magnifier: each source pixel of the current tile is a 16x8 px solid
 * block on BG_B (2 tilemap cells), drawn with a solid tile in the
 * SPRITE's own palette so colours match hardware exactly. Index 0 is
 * shown as the checker tile (transparency). */
static void edit_drawMagnifier(void)
{
    const SpriteEntry *e = &g_catalog[catIdx];
    u8 cx, cy;
    for (cy = 0; cy < 8; cy++)
    {
        for (cx = 0; cx < 8; cx++)
        {
            u32 w = editBuf[editTileIdx][cy];
            u8 pix = (u8)((w >> (28 - cx * 4)) & 0xF);
            u16 tile = pix ? (u16)(tileIdxSolid + pix - 1) : tileIdxChecker;
            /* Coloured pixels use the sprite's own palette (so colours
             * match hardware exactly); transparent pixels use the PAL0
             * grey checker, same as the VIEW preview box. */
            u16 attr = TILE_ATTR_FULL(pix ? e->palette : PAL0, 0,
                                      FALSE, FALSE, tile);
            VDP_setTileMapXY(BG_B, attr, (u16)(EDIT_MAG_COL + cx * 2),
                             (u16)(EDIT_MAG_ROW + cy));
            VDP_setTileMapXY(BG_B, attr, (u16)(EDIT_MAG_COL + cx * 2 + 1),
                             (u16)(EDIT_MAG_ROW + cy));
        }
    }
}

/* Persistent hex readout of the current tile (rows 2-9, cols 20-29):
 * always on screen, so a screenshot alone carries the full tile data. */
static void edit_drawHex(void)
{
    u8 r;
    for (r = 0; r < 8; r++)
    {
        sprintf(strBuf, "0x%08lX", editBuf[editTileIdx][r]);
        VDP_drawTextFill(strBuf, EDIT_HEX_COL, (u16)(EDIT_MAG_ROW + r), 11);
    }
}

/* EXPORT: dumps the sprite's full tile set to cart SRAM at
 * EXPORT_SRAM_OFF (pull it with tools/extract_export.py) AND pushes the
 * current tile's 8 hex rows into the LOG (2 rows per line, so all 8 fit
 * in the 6-line window together with the marker). */
static void edit_export(void)
{
    const SpriteEntry *e = &g_catalog[catIdx];
    vu8 *sram = (vu8 *)0x200001;      /* odd byte lane (see rom_head.c) */
    u32 off = EXPORT_SRAM_OFF;
    u16 t, r;

    *((vu8 *)0xA130F1) = 1;           /* enable cart SRAM (TIME reg)    */
    sram[(off + 0) * 2] = 'P';
    sram[(off + 1) * 2] = 'X';
    sram[(off + 2) * 2] = 'E';
    sram[(off + 3) * 2] = 'X';
    sram[(off + 4) * 2] = (u8)(catIdx >> 8);
    sram[(off + 5) * 2] = (u8)catIdx;
    sram[(off + 6) * 2] = (u8)(e->numTiles >> 8);
    sram[(off + 7) * 2] = (u8)e->numTiles;
    off += 8;
    for (t = 0; t < e->numTiles; t++)
    {
        for (r = 0; r < 8; r++)
        {
            u32 w = editBuf[t][r];
            sram[(off + 0) * 2] = (u8)(w >> 24);
            sram[(off + 1) * 2] = (u8)(w >> 16);
            sram[(off + 2) * 2] = (u8)(w >> 8);
            sram[(off + 3) * 2] = (u8)w;
            off += 4;
        }
    }
    *((vu8 *)0xA130F1) = 0;

    for (r = 0; r < 8; r = (u16)(r + 2))
    {
        sprintf(strBuf, "HEX %08lX %08lX",
                editBuf[editTileIdx][r], editBuf[editTileIdx][r + 1]);
        log_push(strBuf);
    }
    log_push("LOG>EXPORT SRAM 0x7800");
}

/* ------------------------------------------------------------------ */
/* Screen entry: wipe text rows 0-21 (the LOG survives), redraw        */
/* chrome, reset per-screen state, and log the transition.             */
/* ------------------------------------------------------------------ */
static void enter_screen(void)
{
    const SpriteEntry *e;

    enteredScreen = screen;
    VDP_clearTextArea(0, 0, 40, 22);
    VDP_drawTextFill(helpLines[screen], 0, 1, 40);

    /* Keep catIdx/sheetIdx/sprIdx consistent, then reset test state. */
    catIdx = catalog_indexOf(sheetIdx, sprIdx);

    switch (screen)
    {
        case SCR_SHEET:
            draw_sheet_list();
            break;
        case SCR_SPRITE:
            listPage = (u16)(sprIdx / LIST_ROWS);
            draw_sprite_list();
            break;
        case SCR_MENU:
            draw_test_menu();
            break;
        case SCR_SCEN:
            scene_loadPlacements(sceneIdx, scnPl);
            scnSel = 0;
            scnLinkRev = 0;
            catIdx = scnPl[0].cat;
            posX = scnPl[0].x;
            posY = scnPl[0].y;
            scene_drawBg(g_scenes[sceneIdx].bg);
            break;
        case SCR_EDIT:
            edit_ensureLoaded();
            e = &g_catalog[catIdx];
            posX = EDIT_PREVIEW_X;
            posY = EDIT_PREVIEW_Y;
            bg_apply();                 /* dark wipe, then magnifier     */
            edit_drawMagnifier();
            edit_drawHex();
            break;
        case SCR_ANML:
            anmlFrame = 0;
            anmlTick = 0;
            anmlPaused = FALSE;
            anmlSpeed = 0;
            anmlLoop = g_anims[anmlIdx].loop;
            e = &g_catalog[catIdx];
            posX = (s16)(ANCHOR_X - e->wTiles * 4);
            posY = (s16)(ANCHOR_Y - e->hTiles * 4);
            bg_apply();
            break;
        case SCR_VIEW:
        case SCR_ANIM:
        case SCR_MOVE:
        case SCR_PAL:
            e = &g_catalog[catIdx];
            posX = (s16)(ANCHOR_X - e->wTiles * 4);
            posY = (s16)(ANCHOR_Y - e->hTiles * 4);
            if (screen == SCR_ANIM)
            {
                animFrame = 0;
                animTick = 0;
                animPaused = FALSE;
            }
            if (screen == SCR_MOVE)
                moveFast = 0;
            bg_apply();
            break;
        case SCR_COLL:
            collBIdx = (u16)((catIdx + 1) % g_catalogCount);
            {
                const SpriteEntry *b = &g_catalog[collBIdx];
                e = &g_catalog[catIdx];
                collBX = (s16)(216 - b->wTiles * 4);
                collBY = (s16)(ANCHOR_Y - b->hTiles * 4);
                collBW = (u16)(b->wTiles * 8);
                collBH = (u16)(b->hTiles * 8);
                collAW = (u16)(e->wTiles * 8);
                collAH = (u16)(e->hTiles * 8);
                posX = (s16)(88 - e->wTiles * 4);
                posY = (s16)(ANCHOR_Y - e->hTiles * 4);
            }
            collOverlap = FALSE;
            sweep = 0;
            bg_apply();
            break;
    }

    /* Screen changes can enter/leave the stadium UI (stadium scene or a
     * stadium sheet selected) - settle PAL0 accordingly. */
    pal0_sync();

    sprintf(strBuf, "LOG>SCR>%s", scrNames[screen]);
    log_push(strBuf);
}

/* Go to a screen, logging the reason where useful. */
static void go_screen(u8 s)
{
    screen = s;
}

/* ------------------------------------------------------------------ */
/* Per-screen input handlers.                                          */
/* ------------------------------------------------------------------ */
static void update_sheet(void)
{
    if (joyPressed & BUTTON_UP)
        sheetIdx = (u16)((sheetIdx + g_sheetCount - 1) % g_sheetCount);
    if (joyPressed & BUTTON_DOWN)
        sheetIdx = (u16)((sheetIdx + 1) % g_sheetCount);
    if (joyPressed & (BUTTON_UP | BUTTON_DOWN))
    {
        sprIdx = 0;
        catIdx = catalog_indexOf(sheetIdx, sprIdx);
        pal0_sync();    /* stadium sheets use the stadium PAL0 */
        draw_sheet_list();
    }
    if (joyPressed & (BUTTON_A | BUTTON_START))
    {
        sprIdx = 0;
        sprintf(strBuf, "LOG>SHEET>%s", g_sheets[sheetIdx].name);
        log_push(strBuf);
        go_screen(SCR_SPRITE);
    }
}

static void update_sprite_select(void)
{
    u16 count = g_sheets[sheetIdx].count;
    u16 pages = (u16)((count + LIST_ROWS - 1) / LIST_ROWS);

    if (joyPressed & BUTTON_UP)
        sprIdx = (u16)((sprIdx + count - 1) % count);
    if (joyPressed & BUTTON_DOWN)
        sprIdx = (u16)((sprIdx + 1) % count);
    if (joyPressed & BUTTON_LEFT)
        sprIdx = (u16)((sprIdx + count - LIST_ROWS) % count);
    if (joyPressed & BUTTON_RIGHT)
        sprIdx = (u16)((sprIdx + LIST_ROWS) % count);
    if (joyPressed & (BUTTON_UP | BUTTON_DOWN | BUTTON_LEFT | BUTTON_RIGHT))
    {
        u16 newPage = (u16)(sprIdx / LIST_ROWS);
        catIdx = catalog_indexOf(sheetIdx, sprIdx);
        if (newPage != listPage)
        {
            listPage = newPage;
            draw_sprite_list();
        }
        else
        {
            draw_sprite_list();
        }
        (void)pages;
    }
    if (joyPressed & (BUTTON_A | BUTTON_START))
    {
        catIdx = catalog_indexOf(sheetIdx, sprIdx);
        sprintf(strBuf, "LOG>SPRITE>%s", g_catalog[catIdx].name);
        log_push(strBuf);
        go_screen(SCR_MENU);
    }
    if (joyPressed & BUTTON_B)
        go_screen(SCR_SHEET);
}

static void update_menu(void)
{
    if (joyPressed & BUTTON_UP)
        menuIdx = (u16)((menuIdx + TEST_COUNT - 1) % TEST_COUNT);
    if (joyPressed & BUTTON_DOWN)
        menuIdx = (u16)((menuIdx + 1) % TEST_COUNT);
    if (joyPressed & (BUTTON_UP | BUTTON_DOWN))
        draw_test_menu();
    if (joyPressed & (BUTTON_A | BUTTON_START))
    {
        sprintf(strBuf, "LOG>TEST>%s", testNames[menuIdx]);
        log_push(strBuf);
        go_screen(testScreens[menuIdx]);
    }
    if (joyPressed & BUTTON_B)
        go_screen(SCR_SPRITE);
}

static void update_view(void)
{
    if (joyPressed & BUTTON_LEFT)
        catIdx = (u16)((catIdx + g_catalogCount - 1) % g_catalogCount);
    if (joyPressed & BUTTON_RIGHT)
        catIdx = (u16)((catIdx + 1) % g_catalogCount);
    if (joyPressed & (BUTTON_LEFT | BUTTON_RIGHT))
    {
        const SpriteEntry *e = &g_catalog[catIdx];
        catalog_locate(catIdx, &sheetIdx, &sprIdx);
        posX = (s16)(ANCHOR_X - e->wTiles * 4);
        posY = (s16)(ANCHOR_Y - e->hTiles * 4);
        sprintf(strBuf, "LOG>SPRITE>%s", e->name);
        log_push(strBuf);
    }
    if (joyPressed & BUTTON_C)
    {
        bgMode = (u8)((bgMode + 1) % BG_COUNT);
        bg_apply();
        sprintf(strBuf, "LOG>BG>%s", bgNames[bgMode]);
        log_push(strBuf);
    }
    if (joyPressed & BUTTON_B)
        go_screen(SCR_MENU);
}

static void update_anim(void)
{
    u16 count = g_sheets[sheetIdx].count;

    if (joyPressed & BUTTON_LEFT)
    {
        if (animFpsIdx > 0) animFpsIdx--;
        sprintf(strBuf, "LOG>FPS>%d", fpsSteps[animFpsIdx]);
        log_push(strBuf);
    }
    if (joyPressed & BUTTON_RIGHT)
    {
        if (animFpsIdx + 1 < FPS_COUNT) animFpsIdx++;
        sprintf(strBuf, "LOG>FPS>%d", fpsSteps[animFpsIdx]);
        log_push(strBuf);
    }
    if (joyPressed & BUTTON_A)
    {
        animPaused = !animPaused;
        log_push(animPaused ? "LOG>ANIM PAUSE" : "LOG>ANIM RESUME");
    }
    if (joyPressed & BUTTON_B)
    {
        animFrame = 0;
        go_screen(SCR_MENU);
        return;
    }

    if (!animPaused)
    {
        u16 dur = (u16)(60 / fpsSteps[animFpsIdx]);
        if (dur == 0) dur = 1;
        animTick++;
        if (animTick >= dur)
        {
            animTick = 0;
            animFrame = (u16)((animFrame + 1) % count);
        }
    }

    /* Draw the current frame of the sheet cycle. */
    {
        u16 fIdx = catalog_indexOf(sheetIdx, animFrame);
        const SpriteEntry *f = &g_catalog[fIdx];
        s16 fx = (s16)(ANCHOR_X - f->wTiles * 4);
        s16 fy = (s16)(ANCHOR_Y - f->hTiles * 4);
        draw_entry(0, fIdx, fx, fy, 1);
        park_from(1);
    }
}

static void update_move(void)
{
    const SpriteEntry *e = &g_catalog[catIdx];
    s16 maxX = (s16)(320 - e->wTiles * 8);
    s16 maxY = (s16)(224 - e->hTiles * 8);
    s16 step = (joyCur & BUTTON_A) ? 4 : 1;
    bool moved = FALSE;

    moveFast = (joyCur & BUTTON_A) ? 1 : 0;

    if (joyCur & BUTTON_LEFT)  { posX = (s16)(posX - step); moved = TRUE; }
    if (joyCur & BUTTON_RIGHT) { posX = (s16)(posX + step); moved = TRUE; }
    if (joyCur & BUTTON_UP)    { posY = (s16)(posY - step); moved = TRUE; }
    if (joyCur & BUTTON_DOWN)  { posY = (s16)(posY + step); moved = TRUE; }

    if (posX < 0) posX = 0;
    if (posY < 0) posY = 0;
    if (posX > maxX) posX = maxX;
    if (posY > maxY) posY = maxY;

    /* Log once per motion burst, on D-pad release, to avoid log spam. */
    if (!moved && (joyPrev & (BUTTON_LEFT | BUTTON_RIGHT |
                              BUTTON_UP | BUTTON_DOWN)))
    {
        sprintf(strBuf, "LOG>MOVE END X=%d Y=%d", posX, posY);
        log_push(strBuf);
    }

    if (joyPressed & BUTTON_B)
        go_screen(SCR_MENU);

    draw_entry(0, catIdx, posX, posY, 1);
    park_from(1);
}

static void update_collision(void)
{
    bool nowOverlap;

    /* Adjustable boxes: X/Y cycle sprite A width/height, Z/MODE cycle
     * sprite B width/height (8..64 px in 8 px steps, wraps). */
    if (joyPressed & BUTTON_X)
    {
        collAW = (u16)(collAW >= BOX_MAX ? BOX_MIN : collAW + 8);
        sprintf(strBuf, "LOG>BOX A %dx%d", collAW, collAH);
        log_push(strBuf);
    }
    if (joyPressed & BUTTON_Y)
    {
        collAH = (u16)(collAH >= BOX_MAX ? BOX_MIN : collAH + 8);
        sprintf(strBuf, "LOG>BOX A %dx%d", collAW, collAH);
        log_push(strBuf);
    }
    if (joyPressed & BUTTON_Z)
    {
        collBW = (u16)(collBW >= BOX_MAX ? BOX_MIN : collBW + 8);
        sprintf(strBuf, "LOG>BOX B %dx%d", collBW, collBH);
        log_push(strBuf);
    }
    if (joyPressed & BUTTON_MODE)
    {
        collBH = (u16)(collBH >= BOX_MAX ? BOX_MIN : collBH + 8);
        sprintf(strBuf, "LOG>BOX B %dx%d", collBW, collBH);
        log_push(strBuf);
    }

    /* SWEEP sub-mode: START toggles. Sprite A slides across B at
     * 1 px/frame from just left of B to just right of it, logging the
     * exact ENTER/EXIT x coordinates of the AABB overlap. */
    if (joyPressed & BUTTON_START)
    {
        sweep = !sweep;
        if (sweep)
        {
            posX = (s16)(collBX - (s16)collAW - 8);
            posY = (s16)(collBY + ((s16)collBH - (s16)collAH) / 2);
            collOverlap = FALSE;
            sprintf(strBuf, "LOG>SWEEP START X=%d", posX);
        }
        else
        {
            sprintf(strBuf, "LOG>SWEEP ABORT");
        }
        log_push(strBuf);
    }

    if (sweep)
    {
        posX = (s16)(posX + 1);
        if (posX > (s16)(collBX + (s16)collBW + 8))
        {
            sweep = 0;
            log_push("LOG>SWEEP DONE");
        }
    }
    else
    {
        if (joyCur & BUTTON_LEFT)  posX = (s16)(posX - 2);
        if (joyCur & BUTTON_RIGHT) posX = (s16)(posX + 2);
        if (joyCur & BUTTON_UP)    posY = (s16)(posY - 2);
        if (joyCur & BUTTON_DOWN)  posY = (s16)(posY + 2);
        if (posX < 0) posX = 0;
        if (posY < 0) posY = 0;
        if (posX > (s16)(320 - collAW)) posX = (s16)(320 - collAW);
        if (posY > (s16)(224 - collAH)) posY = (s16)(224 - collAH);
    }

    nowOverlap = (posX < collBX + (s16)collBW) &&
                 (posX + (s16)collAW > collBX) &&
                 (posY < collBY + (s16)collBH) &&
                 (posY + (s16)collAH > collBY);

    if (nowOverlap != collOverlap)
    {
        collOverlap = nowOverlap;
        if (sweep)
        {
            sprintf(strBuf, "LOG>SWEEP %s X=%d",
                    nowOverlap ? "ENTER" : "EXIT", posX);
        }
        else if (nowOverlap)
        {
            s16 rx0 = posX > collBX ? posX : collBX;
            s16 ry0 = posY > collBY ? posY : collBY;
            s16 rx1 = (s16)(posX + collAW) < (s16)(collBX + collBW)
                      ? (s16)(posX + collAW) : (s16)(collBX + collBW);
            s16 ry1 = (s16)(posY + collAH) < (s16)(collBY + collBH)
                      ? (s16)(posY + collAH) : (s16)(collBY + collBH);
            sprintf(strBuf, "LOG>OVERLAP YES %d,%d..%d,%d", rx0, ry0, rx1, ry1);
        }
        else
        {
            sprintf(strBuf, "LOG>OVERLAP NO");
        }
        log_push(strBuf);
    }

    if (joyPressed & BUTTON_B)
        go_screen(SCR_MENU);

    /* Sprite A (slot 0), sprite B (slot 1), 4 AABB corners each. */
    draw_entry(0, catIdx, posX, posY, 1);
    draw_entry(1, collBIdx, collBX, collBY, 2);
    draw_corner(2, posX, posY, FALSE, FALSE, 3);
    draw_corner(3, (s16)(posX + collAW - 8), posY, TRUE, FALSE, 4);
    draw_corner(4, posX, (s16)(posY + collAH - 8), FALSE, TRUE, 5);
    draw_corner(5, (s16)(posX + collAW - 8), (s16)(posY + collAH - 8),
                TRUE, TRUE, 6);
    draw_corner(6, collBX, collBY, FALSE, FALSE, 7);
    draw_corner(7, (s16)(collBX + collBW - 8), collBY, TRUE, FALSE, 8);
    draw_corner(8, collBX, (s16)(collBY + collBH - 8), FALSE, TRUE, 9);
    draw_corner(9, (s16)(collBX + collBW - 8), (s16)(collBY + collBH - 8),
                TRUE, TRUE, 10);
    park_from(10);
}

static void update_palette(void)
{
    if (joyPressed & BUTTON_LEFT)
        teamPalIdx = (u8)((teamPalIdx + TEAM_PAL_COUNT - 1) % TEAM_PAL_COUNT);
    if (joyPressed & BUTTON_RIGHT)
        teamPalIdx = (u8)((teamPalIdx + 1) % TEAM_PAL_COUNT);
    if (joyPressed & (BUTTON_LEFT | BUTTON_RIGHT))
    {
        PAL_setPalette(PAL1, teamPals[teamPalIdx], DMA);
        sprintf(strBuf, "LOG>PALETTE>%s", teamPalNames[teamPalIdx]);
        log_push(strBuf);
    }
    if (joyPressed & BUTTON_B)
        go_screen(SCR_MENU);
}

static void update_scene(void)
{
    const SceneDef *sd = &g_scenes[sceneIdx];
    ScenePl *p = &scnPl[scnSel];
    s16 step = (joyCur & BUTTON_A) ? 4 : 1;
    bool moved = FALSE;
    u8 i;

    /* Y cycles the whole scene (reloads the working copy). */
    if (joyPressed & BUTTON_Y)
    {
        sceneIdx = (u16)((sceneIdx + 1) % g_sceneCount);
        scene_loadPlacements(sceneIdx, scnPl);
        scnSel = 0;
        scnLinkRev = 0;
        catIdx = scnPl[0].cat;
        scene_drawBg(g_scenes[sceneIdx].bg);
        pal0_sync();    /* stadium scenes use the stadium PAL0 */
        sprintf(strBuf, "LOG>SCENE>%s", g_scenes[sceneIdx].name);
        log_push(strBuf);
        sd = &g_scenes[sceneIdx];
        p = &scnPl[scnSel];
    }

    /* UP/DOWN edge selects the placement; movement on the same frame is
     * suppressed so a selection tap never nudges the sprite. */
    if (joyPressed & BUTTON_UP)
    {
        scnSel = (u8)((scnSel + sd->count - 1) % sd->count);
        p = &scnPl[scnSel];
        catIdx = p->cat;
        sprintf(strBuf, "LOG>SEL %d %s", scnSel, g_catalog[p->cat].name);
        log_push(strBuf);
    }
    if (joyPressed & BUTTON_DOWN)
    {
        scnSel = (u8)((scnSel + 1) % sd->count);
        p = &scnPl[scnSel];
        catIdx = p->cat;
        sprintf(strBuf, "LOG>SEL %d %s", scnSel, g_catalog[p->cat].name);
        log_push(strBuf);
    }
    if (!(joyPressed & (BUTTON_UP | BUTTON_DOWN)))
    {
        if (joyCur & BUTTON_LEFT)  { p->x = (s16)(p->x - step); moved = TRUE; }
        if (joyCur & BUTTON_RIGHT) { p->x = (s16)(p->x + step); moved = TRUE; }
        if (joyCur & BUTTON_UP)    { p->y = (s16)(p->y - step); moved = TRUE; }
        if (joyCur & BUTTON_DOWN)  { p->y = (s16)(p->y + step); moved = TRUE; }
    }
    if (moved)
    {
        const SpriteEntry *e = &g_catalog[p->cat];
        s16 maxX = (s16)(320 - e->wTiles * 8);
        s16 maxY = (s16)(224 - e->hTiles * 8);
        if (p->x < 0) p->x = 0;
        if (p->y < 0) p->y = 0;
        if (p->x > maxX) p->x = maxX;
        if (p->y > maxY) p->y = maxY;
    }
    /* Log once per motion burst, on D-pad release. */
    if (!moved && !(joyCur & (BUTTON_LEFT | BUTTON_RIGHT |
                              BUTTON_UP | BUTTON_DOWN)) &&
        (joyPrev & (BUTTON_LEFT | BUTTON_RIGHT |
                    BUTTON_UP | BUTTON_DOWN)) &&
        !(joyPressed & (BUTTON_UP | BUTTON_DOWN)))
    {
        sprintf(strBuf, "LOG>PLC %d X=%d Y=%d", scnSel, p->x, p->y);
        log_push(strBuf);
    }

    if (joyPressed & BUTTON_C)
    {
        p->cat = (u16)((p->cat + 1) % g_catalogCount);
        catIdx = p->cat;
        sprintf(strBuf, "LOG>PLC %d SPR>%s", scnSel, g_catalog[p->cat].name);
        log_push(strBuf);
    }
    if (joyPressed & BUTTON_X)
    {
        static const u8 palCycle[4] = { SCN_PAL_DEF, PAL1, PAL2, PAL3 };
        u8 k;
        for (k = 0; k < 4; k++)
            if (palCycle[k] == p->pal)
                break;
        p->pal = palCycle[(k + 1) & 3];
        sprintf(strBuf, "LOG>PLC %d PAL>%s", scnSel,
                p->pal == SCN_PAL_DEF ? "DEF" :
                (p->pal == PAL1 ? "1" : (p->pal == PAL2 ? "2" : "3")));
        log_push(strBuf);
    }
    if (joyPressed & BUTTON_Z)
    {
        p->hflip = !p->hflip;
        sprintf(strBuf, "LOG>PLC %d HFLIP>%d", scnSel, p->hflip);
        log_push(strBuf);
    }
    if (joyPressed & BUTTON_START)
    {
        scnLinkRev = !scnLinkRev;
        sprintf(strBuf, "LOG>LINK>%s", scnLinkRev ? "REV" : "FWD");
        log_push(strBuf);
    }
    if (joyPressed & BUTTON_B)
        go_screen(SCR_MENU);

    posX = p->x;
    posY = p->y;

    /* Draw placements in slot order; the LINK demo reverses which
     * placement sits in which slot, flipping on-screen layering.
     * Stadium scenes drop placements behind the roof canopy to
     * priority 0 so the high-priority BG_A overlay wins. */
    {
        u8 stadiumBg = stadium_sceneBg(sd->bg);
        for (i = 0; i < sd->count; i++)
        {
            u8 n = scnLinkRev ? (u8)(sd->count - 1 - i) : i;
            const ScenePl *q = &scnPl[n];
            u8 prio = 1;
            if (stadiumBg)
            {
                const SpriteEntry *e = &g_catalog[q->cat];
                prio = stadium_spriteBehindRoof(q->x, q->y,
                       (u16)(e->wTiles * 8), (u16)(e->hTiles * 8)) ? 0 : 1;
            }
            draw_entry_ex(i, q->cat, q->x, q->y, q->pal, q->hflip, prio,
                          (u8)(i + 1));
        }
    }
    park_from(sd->count);
}

static void update_anml(void)
{
    const AnimDef *ad = &g_anims[anmlIdx];

    if (joyPressed & BUTTON_UP)
    {
        anmlIdx = (u16)((anmlIdx + g_animCount - 1) % g_animCount);
        ad = &g_anims[anmlIdx];
        anmlFrame = 0;
        anmlTick = 0;
        anmlPaused = FALSE;
        anmlLoop = ad->loop;
        sprintf(strBuf, "LOG>ANIM>%s", ad->name);
        log_push(strBuf);
    }
    if (joyPressed & BUTTON_DOWN)
    {
        anmlIdx = (u16)((anmlIdx + 1) % g_animCount);
        ad = &g_anims[anmlIdx];
        anmlFrame = 0;
        anmlTick = 0;
        anmlPaused = FALSE;
        anmlLoop = ad->loop;
        sprintf(strBuf, "LOG>ANIM>%s", ad->name);
        log_push(strBuf);
    }
    if (joyPressed & BUTTON_A)
    {
        anmlPaused = !anmlPaused;
        log_push(anmlPaused ? "LOG>ANML PAUSE" : "LOG>ANML PLAY");
    }
    if (joyPressed & BUTTON_LEFT)
    {
        anmlFrame = (u16)((anmlFrame + ad->count - 1) % ad->count);
        anmlTick = 0;
        sprintf(strBuf, "LOG>FRM %d/%d", anmlFrame + 1, ad->count);
        log_push(strBuf);
    }
    if (joyPressed & BUTTON_RIGHT)
    {
        anmlFrame = (u16)((anmlFrame + 1) % ad->count);
        anmlTick = 0;
        sprintf(strBuf, "LOG>FRM %d/%d", anmlFrame + 1, ad->count);
        log_push(strBuf);
    }
    if (joyPressed & BUTTON_C)
    {
        anmlSpeed = (u8)((anmlSpeed + 1) % 3);
        sprintf(strBuf, "LOG>SPD x%d", 1 << anmlSpeed);
        log_push(strBuf);
    }
    if (joyPressed & BUTTON_START)
    {
        anmlLoop = !anmlLoop;
        sprintf(strBuf, "LOG>LOOP>%s", anmlLoop ? "Y" : "N");
        log_push(strBuf);
    }
    if (joyPressed & BUTTON_B)
    {
        go_screen(SCR_MENU);
        return;
    }

    if (!anmlPaused)
    {
        u16 dur = (u16)(ad->fr[anmlFrame].dur >> anmlSpeed);
        if (dur == 0) dur = 1;
        anmlTick++;
        if (anmlTick >= dur)
        {
            anmlTick = 0;
            if (anmlFrame + 1 < ad->count)
                anmlFrame++;
            else if (anmlLoop)
                anmlFrame = 0;
            else
            {
                anmlPaused = TRUE;
                log_push("LOG>ANIM END");
            }
        }
    }

    /* Draw the current anim frame centred at the anchor. */
    {
        u16 fIdx = ad->fr[anmlFrame].cat;
        const SpriteEntry *f = &g_catalog[fIdx];
        s16 fx = (s16)(ANCHOR_X - f->wTiles * 4);
        s16 fy = (s16)(ANCHOR_Y - f->hTiles * 4);
        draw_entry(0, fIdx, fx, fy, 1);
        park_from(1);
    }
}

static void update_edit(void)
{
    const SpriteEntry *e = &g_catalog[catIdx];
    u8 curCol = EDIT_MAG_COL + editCurX * 2;
    u8 curRow = EDIT_MAG_ROW + editCurY;

    if (joyPressed & BUTTON_Y)
    {
        editTileIdx = (u16)((editTileIdx + 1) % e->numTiles);
        edit_drawMagnifier();
        edit_drawHex();
        sprintf(strBuf, "LOG>TILE %d/%d", editTileIdx + 1, e->numTiles);
        log_push(strBuf);
    }
    if (joyPressed & BUTTON_LEFT  && editCurX > 0) editCurX--;
    if (joyPressed & BUTTON_RIGHT && editCurX < 7) editCurX++;
    if (joyPressed & BUTTON_UP    && editCurY > 0) editCurY--;
    if (joyPressed & BUTTON_DOWN  && editCurY < 7) editCurY++;
    if (joyPressed & BUTTON_A)
    {
        u32 *wp = &editBuf[editTileIdx][editCurY];
        u8 shift = (u8)(28 - editCurX * 4);
        u8 oldPix = (u8)((*wp >> shift) & 0xF);
        u8 newPix = (u8)((oldPix + 1) & 0xF);
        *wp = (*wp & ~((u32)0xF << shift)) | ((u32)newPix << shift);
        edit_uploadTile();
        edit_drawMagnifier();
        edit_drawHex();
        sprintf(strBuf, "LOG>T%d P%d,%d %X>%X", editTileIdx,
                editCurX, editCurY, oldPix, newPix);
        log_push(strBuf);
    }
    if (joyPressed & BUTTON_START)
    {
        u32 w = editBuf[editTileIdx][editCurY];
        u8 pix = (u8)((w >> (28 - editCurX * 4)) & 0xF);
        u8 r;
        for (r = 0; r < 8; r++)
            editBuf[editTileIdx][r] = (u32)pix * 0x11111111UL;
        edit_uploadTile();
        edit_drawMagnifier();
        edit_drawHex();
        sprintf(strBuf, "LOG>TILE %d FILL %X", editTileIdx, pix);
        log_push(strBuf);
    }
    if (joyPressed & BUTTON_X)
        edit_export();
    if (joyPressed & BUTTON_B)
        go_screen(SCR_MENU);

    /* Live preview of the whole sprite (slot 0, top-right corner). */
    draw_entry(0, catIdx, EDIT_PREVIEW_X, EDIT_PREVIEW_Y, 1);
    park_from(1);

    /* Blinking cursor: slots 14-15 (links preserved from park_from). */
    if (frameTick & 0x10)
    {
        u16 cx = (u16)(curCol * 8);
        u16 cy = (u16)(curRow * 8);
        VDP_setSpriteFull(14, cx, cy, SPRITE_SIZE(1, 1),
                          TILE_ATTR_FULL(PAL3, 1, FALSE, FALSE,
                                         tileIdxCursorL), 15);
        VDP_setSpriteFull(15, (u16)(cx + 8), cy, SPRITE_SIZE(1, 1),
                          TILE_ATTR_FULL(PAL3, 1, FALSE, FALSE,
                                         tileIdxCursorR), 0);
    }
    /* else: slots 14/15 stay parked at y=-32 by park_from(1) above. */
}

/* ------------------------------------------------------------------ */
/* Selftest harness (compiled only with -DSELFTEST; never part of the   */
/* shipped ROM). Replaces joypad input with a frame script and dumps    */
/* VDP state (CRAM, sprite tiles, nametables, sprite table) into cart   */
/* SRAM so an off-device renderer can verify every screen without       */
/* emulator input or video. Which script runs is selected by a counter  */
/* persisted in SRAM, so consecutive emulator runs advance screens.     */
/* ------------------------------------------------------------------ */
#ifdef SELFTEST

#define ST_MAX_SEG   22
#define ST_DUMP_MARK 0x8000
#define ST_END       0xFFFF

typedef struct { u16 frame; u16 mask; } ScriptEvent;

static u8  stSegment;
static u16 stFrame;
static u16 stMask;
static const ScriptEvent *stScript;

/* Screen drive scripts. Masks persist until the next event; A=open,
 * B=back, C=bg-toggle, d-pad navigation per the on-screen help lines.
 * TEST MENU order: VIEW ANIMATE ANMLIST MOVE COLLISION SCENE EDIT
 * PALETTE, so reaching entry N takes N DOWN taps after entering MENU. */
static const ScriptEvent seg0[] = {   /* 01 SHEET boot screen */
    {40, ST_DUMP_MARK}, {0, ST_END} };
static const ScriptEvent seg1[] = {   /* 02 SPRITE SELECT (PLAYER_ISO) */
    {20, BUTTON_A}, {22, 0}, {60, ST_DUMP_MARK}, {0, ST_END} };
static const ScriptEvent seg2[] = {   /* 03 TEST MENU */
    {20, BUTTON_A}, {22, 0}, {40, BUTTON_A}, {42, 0},
    {80, ST_DUMP_MARK}, {0, ST_END} };
static const ScriptEvent seg3[] = {   /* 04 VIEW + CHECKER background */
    {20, BUTTON_A}, {22, 0}, {40, BUTTON_A}, {42, 0},
    {60, BUTTON_A}, {62, 0},
    {80, BUTTON_C}, {82, 0}, {120, ST_DUMP_MARK}, {0, ST_END} };
static const ScriptEvent seg4[] = {   /* 05 VIEW after 3x RIGHT browse */
    {20, BUTTON_A}, {22, 0}, {40, BUTTON_A}, {42, 0},
    {60, BUTTON_A}, {62, 0},
    {80, BUTTON_RIGHT}, {82, 0}, {86, BUTTON_RIGHT}, {88, 0},
    {92, BUTTON_RIGHT}, {94, 0}, {130, ST_DUMP_MARK}, {0, ST_END} };
static const ScriptEvent seg5[] = {   /* 06 ANIMATE running */
    {20, BUTTON_A}, {22, 0}, {40, BUTTON_A}, {42, 0},
    {50, BUTTON_DOWN}, {52, 0}, {60, BUTTON_A}, {62, 0},
    {150, ST_DUMP_MARK}, {0, ST_END} };
static const ScriptEvent seg6[] = {   /* 07 ANMLIST RUN_CYCLE playing */
    {20, BUTTON_A}, {22, 0}, {40, BUTTON_A}, {42, 0},
    {50, BUTTON_DOWN}, {52, 0}, {55, BUTTON_DOWN}, {57, 0},
    {60, BUTTON_A}, {62, 0},
    {180, ST_DUMP_MARK}, {0, ST_END} };
static const ScriptEvent seg7[] = {   /* 08 ANMLIST stepped + loop off */
    {20, BUTTON_A}, {22, 0}, {40, BUTTON_A}, {42, 0},
    {50, BUTTON_DOWN}, {52, 0}, {55, BUTTON_DOWN}, {57, 0},
    {60, BUTTON_A}, {62, 0},
    {70, BUTTON_A}, {72, 0},                    /* pause            */
    {80, BUTTON_RIGHT}, {82, 0}, {86, BUTTON_RIGHT}, {88, 0}, /* 2 steps */
    {95, BUTTON_START}, {97, 0},                /* loop toggle      */
    {130, ST_DUMP_MARK}, {0, ST_END} };
static const ScriptEvent seg8[] = {   /* 09 MOVE right+down */
    {20, BUTTON_A}, {22, 0}, {40, BUTTON_A}, {42, 0},
    {50, BUTTON_DOWN}, {52, 0}, {55, BUTTON_DOWN}, {57, 0},
    {58, BUTTON_DOWN}, {60, 0},
    {65, BUTTON_A}, {67, 0},
    {75, BUTTON_RIGHT}, {135, 0}, {140, BUTTON_DOWN}, {170, 0},
    {190, ST_DUMP_MARK}, {0, ST_END} };
static const ScriptEvent seg9[] = {   /* 10 COLLISION overlap YES */
    {20, BUTTON_A}, {22, 0}, {40, BUTTON_A}, {42, 0},
    {50, BUTTON_DOWN}, {52, 0}, {55, BUTTON_DOWN}, {57, 0},
    {58, BUTTON_DOWN}, {60, 0}, {61, BUTTON_DOWN}, {63, 0},
    {70, BUTTON_A}, {72, 0},
    {80, BUTTON_RIGHT}, {145, 0}, {160, ST_DUMP_MARK}, {0, ST_END} };
static const ScriptEvent seg10[] = {  /* 11 COLLISION box + SWEEP */
    {20, BUTTON_A}, {22, 0}, {40, BUTTON_A}, {42, 0},
    {50, BUTTON_DOWN}, {52, 0}, {55, BUTTON_DOWN}, {57, 0},
    {58, BUTTON_DOWN}, {60, 0}, {61, BUTTON_DOWN}, {63, 0},
    {70, BUTTON_A}, {72, 0},
    {76, BUTTON_X}, {78, 0},                      /* A width 32->40 */
    {80, BUTTON_Z}, {82, 0},                      /* B width 32->40 */
    {90, BUTTON_START}, {92, 0},                  /* sweep start    */
    {230, ST_DUMP_MARK}, {0, ST_END} };
static const ScriptEvent seg11[] = {  /* 12 SCENE MATCH_3V3 (court) */
    {20, BUTTON_A}, {22, 0}, {40, BUTTON_A}, {42, 0},
    {50, BUTTON_DOWN}, {52, 0}, {55, BUTTON_DOWN}, {57, 0},
    {58, BUTTON_DOWN}, {60, 0}, {61, BUTTON_DOWN}, {63, 0},
    {64, BUTTON_DOWN}, {66, 0},
    {70, BUTTON_A}, {72, 0},
    {150, ST_DUMP_MARK}, {0, ST_END} };
static const ScriptEvent seg12[] = {  /* 13 SCENE edited */
    {20, BUTTON_A}, {22, 0}, {40, BUTTON_A}, {42, 0},
    {50, BUTTON_DOWN}, {52, 0}, {55, BUTTON_DOWN}, {57, 0},
    {58, BUTTON_DOWN}, {60, 0}, {61, BUTTON_DOWN}, {63, 0},
    {64, BUTTON_DOWN}, {66, 0},
    {70, BUTTON_A}, {72, 0},
    {80, BUTTON_DOWN}, {82, 0},                   /* select pl 1    */
    {90, BUTTON_RIGHT}, {110, 0},                 /* move +20px     */
    {115, BUTTON_C}, {117, 0},                    /* cycle sprite   */
    {120, BUTTON_X}, {122, 0},                    /* palette cycle  */
    {126, BUTTON_Z}, {128, 0},                    /* hflip          */
    {132, BUTTON_START}, {134, 0},                /* link reverse   */
    {180, ST_DUMP_MARK}, {0, ST_END} };
static const ScriptEvent seg13[] = {  /* 14 EDIT magnifier + 2 edits */
    {20, BUTTON_A}, {22, 0}, {40, BUTTON_A}, {42, 0},
    {50, BUTTON_DOWN}, {52, 0}, {55, BUTTON_DOWN}, {57, 0},
    {58, BUTTON_DOWN}, {60, 0}, {61, BUTTON_DOWN}, {63, 0},
    {64, BUTTON_DOWN}, {66, 0}, {67, BUTTON_DOWN}, {69, 0},
    {72, BUTTON_A}, {74, 0},
    {80, BUTTON_Y}, {82, 0},                      /* tile 2/16      */
    {88, BUTTON_RIGHT}, {90, 0}, {92, BUTTON_DOWN}, {94, 0}, /* cur 1,1 */
    {100, BUTTON_A}, {102, 0}, {106, BUTTON_A}, {108, 0}, /* 2 cycles */
    {140, ST_DUMP_MARK}, {0, ST_END} };
static const ScriptEvent seg14[] = {  /* 15 EDIT export (SRAM + LOG) */
    {20, BUTTON_A}, {22, 0}, {40, BUTTON_A}, {42, 0},
    {50, BUTTON_DOWN}, {52, 0}, {55, BUTTON_DOWN}, {57, 0},
    {58, BUTTON_DOWN}, {60, 0}, {61, BUTTON_DOWN}, {63, 0},
    {64, BUTTON_DOWN}, {66, 0}, {67, BUTTON_DOWN}, {69, 0},
    {72, BUTTON_A}, {74, 0},
    {80, BUTTON_Y}, {82, 0},
    {88, BUTTON_RIGHT}, {90, 0}, {92, BUTTON_DOWN}, {94, 0},
    {100, BUTTON_A}, {102, 0}, {106, BUTTON_A}, {108, 0},
    {116, BUTTON_X}, {118, 0},                    /* export         */
    {160, ST_DUMP_MARK}, {0, ST_END} };
static const ScriptEvent seg15[] = {  /* 16 PALETTE cycled to BLUE */
    {20, BUTTON_A}, {22, 0}, {40, BUTTON_A}, {42, 0},
    {50, BUTTON_DOWN}, {52, 0}, {55, BUTTON_DOWN}, {57, 0},
    {58, BUTTON_DOWN}, {60, 0}, {61, BUTTON_DOWN}, {63, 0},
    {64, BUTTON_DOWN}, {66, 0}, {67, BUTTON_DOWN}, {69, 0},
    {70, BUTTON_DOWN}, {72, 0},
    {76, BUTTON_A}, {78, 0}, {88, BUTTON_RIGHT}, {90, 0},
    {130, ST_DUMP_MARK}, {0, ST_END} };
static const ScriptEvent seg16[] = {  /* 17 SCENE STADIUM_V1 (Y x2) */
    {20, BUTTON_A}, {22, 0}, {40, BUTTON_A}, {42, 0},
    {50, BUTTON_DOWN}, {52, 0}, {55, BUTTON_DOWN}, {57, 0},
    {58, BUTTON_DOWN}, {60, 0}, {61, BUTTON_DOWN}, {63, 0},
    {64, BUTTON_DOWN}, {66, 0},
    {70, BUTTON_A}, {72, 0},
    {80, BUTTON_Y}, {82, 0}, {86, BUTTON_Y}, {88, 0},
    {160, ST_DUMP_MARK}, {0, ST_END} };
static const ScriptEvent seg17[] = {  /* 18 SCENE STADIUM_V2 (Y x3) */
    {20, BUTTON_A}, {22, 0}, {40, BUTTON_A}, {42, 0},
    {50, BUTTON_DOWN}, {52, 0}, {55, BUTTON_DOWN}, {57, 0},
    {58, BUTTON_DOWN}, {60, 0}, {61, BUTTON_DOWN}, {63, 0},
    {64, BUTTON_DOWN}, {66, 0},
    {70, BUTTON_A}, {72, 0},
    {80, BUTTON_Y}, {82, 0}, {86, BUTTON_Y}, {88, 0},
    {92, BUTTON_Y}, {94, 0},
    {170, ST_DUMP_MARK}, {0, ST_END} };
static const ScriptEvent seg18[] = {  /* 19 VIEW stadium sheet (STADIUM) */
    {10, BUTTON_DOWN}, {12, 0}, {14, BUTTON_DOWN}, {16, 0},
    {18, BUTTON_DOWN}, {20, 0}, {22, BUTTON_DOWN}, {24, 0},
    {26, BUTTON_DOWN}, {28, 0}, {30, BUTTON_DOWN}, {32, 0},
    {40, BUTTON_A}, {42, 0}, {60, BUTTON_A}, {62, 0},
    {80, BUTTON_A}, {82, 0},
    {170, ST_DUMP_MARK}, {0, ST_END} };
static const ScriptEvent seg19[] = {  /* 20 VIEW stadium sheet (CROWD) */
    {10, BUTTON_DOWN}, {12, 0}, {14, BUTTON_DOWN}, {16, 0},
    {18, BUTTON_DOWN}, {20, 0}, {22, BUTTON_DOWN}, {24, 0},
    {26, BUTTON_DOWN}, {28, 0}, {30, BUTTON_DOWN}, {32, 0},
    {34, BUTTON_DOWN}, {36, 0},
    {40, BUTTON_A}, {42, 0}, {60, BUTTON_A}, {62, 0},
    {80, BUTTON_A}, {82, 0},
    {170, ST_DUMP_MARK}, {0, ST_END} };
static const ScriptEvent seg20[] = {  /* 21 VIEW stadium sheet (ROOF) */
    {10, BUTTON_DOWN}, {12, 0}, {14, BUTTON_DOWN}, {16, 0},
    {18, BUTTON_DOWN}, {20, 0}, {22, BUTTON_DOWN}, {24, 0},
    {26, BUTTON_DOWN}, {28, 0}, {30, BUTTON_DOWN}, {32, 0},
    {34, BUTTON_DOWN}, {36, 0}, {38, BUTTON_DOWN}, {40, 0},
    {46, BUTTON_A}, {48, 0}, {60, BUTTON_A}, {62, 0},
    {80, BUTTON_A}, {82, 0},
    {170, ST_DUMP_MARK}, {0, ST_END} };
static const ScriptEvent seg21[] = {  /* 22 VIEW stadium sheet (PITCH) */
    {10, BUTTON_DOWN}, {12, 0}, {14, BUTTON_DOWN}, {16, 0},
    {18, BUTTON_DOWN}, {20, 0}, {22, BUTTON_DOWN}, {24, 0},
    {26, BUTTON_DOWN}, {28, 0}, {30, BUTTON_DOWN}, {32, 0},
    {34, BUTTON_DOWN}, {36, 0}, {38, BUTTON_DOWN}, {40, 0},
    {42, BUTTON_DOWN}, {44, 0},
    {50, BUTTON_A}, {52, 0}, {60, BUTTON_A}, {62, 0},
    {80, BUTTON_A}, {82, 0},
    {170, ST_DUMP_MARK}, {0, ST_END} };

static const ScriptEvent *const stSegments[ST_MAX_SEG] = {
    seg0, seg1, seg2, seg3, seg4, seg5, seg6, seg7,
    seg8, seg9, seg10, seg11, seg12, seg13, seg14, seg15,
    seg16, seg17, seg18, seg19, seg20, seg21
};

/* Cart SRAM lives on the odd byte lane at 0x200001 (see rom_head.c). */
static vu8 *const stSram = (vu8 *)0x200001;
static void st_w8(u32 off, u8 v)  { stSram[off * 2] = v; }
static u8  st_r8(u32 off)         { return stSram[off * 2]; }
static void st_w16(u32 off, u16 v){ st_w8(off, (u8)(v >> 8)); st_w8(off + 1, (u8)v); }

/* VDP port reads. BlastEm returns the armed word on the FIRST data read
 * (no prefetch dummy) and auto-increments afterwards, so read once per
 * re-armed address. CRAM addresses are byte addresses (color * 2). */
static u16 st_vram_read(u16 addr)
{
    vu16 *ctrl = (vu16 *)0xC00004;
    vu16 *data = (vu16 *)0xC00000;
    ctrl[0] = (u16)(addr & 0x3FFF);
    ctrl[1] = (u16)((addr >> 14) & 3);      /* code: VRAM read */
    return data[0];
}
static u16 st_cram_read(u16 color)
{
    vu16 *ctrl = (vu16 *)0xC00004;
    vu16 *data = (vu16 *)0xC00000;
    ctrl[0] = (u16)((color << 1) & 0x7F);
    ctrl[1] = 0x0020;                       /* code: CRAM read */
    return data[0];
}

/* SRAM map:
 *  0x0000  'S''T''V''2', segment, screen, catIdx, state vars (32B)
 *  0x0020  CRAM (128B)
 *  0x00A0  tile windows: [count u8] then per window {base u16, count
 *          u16, count*32B data}. Window 0 = helper tiles (base =
 *          tileIdxChecker, after the grown catalog); the
 *          rest are the tile ranges of every LIVE sprite in the VDP
 *          sprite table, so multi-sprite screens (SCENE, COLLISION) are
 *          fully reconstructable off-device. Area capped at 0x1800.
 *          Stadium scene backgrounds are NOT windowed (too big) - the
 *          renderer resolves those tile indices from the generated
 *          stadium_win_vN.inc banks at g_stadiumStageBase (0x7010).
 *  0x1800  VRAM region 0xB400..0xFFFF (font tiles 1440+, BG nametables,
 *          sprite table) - 19456 bytes, ends 0x6400
 *  0x7800  EDIT export block (only when X was pressed; 'PXEX' magic)
 *  0x7000  diagnostics (dev-only, never in the shipped ROM):
 *          0x7000 u16 heartbeat (last frame ticked - run_selftest.py
 *                 verifies liveness: heartbeat >= the segment's dump frame)
 *          0x7002 u8  dump phase (0=idle, 1..4 inside dump)
 *          0x7004 u16 region-loop progress address
 *          0x7006/8/A u16 main-loop tail markers (before draw_header /
 *                 after draw_info / after VDP_updateSprites)
 *
 * NOTE on BlastEm batch mode: `blastem rom -b N` runs N MILLISECONDS of
 * wall clock (not N frames) and then exits, killing the emulation wherever
 * it is - a run can die mid-dump. Budgets in tools/selftest/run_selftest.py
 * are sized generously (~1300 emulated frames per 1000 ms for this ROM)
 * and every capture is verified via the heartbeat. */
static void selftest_dump(void)
{
    /* Hygiene for the long raw-port dump: interrupts off so no VInt can
     * interleave its own VDP traffic with the two-word control-port
     * sequences below. ~8 frames of VInt are skipped;
     * SYS_doVBlankProcess resyncs on the next frame after re-enable. */
    SYS_disableInts();
    st_w8(0x7002, 1);
    u32 p;
    u16 i, a;
    u8 k;

    st_w8(0, 'S'); st_w8(1, 'T'); st_w8(2, 'V'); st_w8(3, '2');
    st_w8(4, stSegment);
    st_w8(5, screen);
    st_w16(6, catIdx);
    st_w16(8, (u16)posX);  st_w16(10, (u16)posY);
    st_w16(12, (u16)collBX); st_w16(14, (u16)collBY);
    st_w16(16, sheetIdx);  st_w16(18, sprIdx);
    st_w16(20, menuIdx);   st_w16(22, animFrame);
    st_w8(24, teamPalIdx); st_w8(25, bgMode);
    st_w8(26, collOverlap); st_w8(27, animFpsIdx);
    st_w16(28, collBIdx);
    st_w8(30, (u8)sceneIdx); st_w8(31, (u8)anmlIdx);
    /* Diagnostics: stadium bank staging base, so the off-device renderer
     * can resolve stadium tile indices from the generated .inc banks. */
    st_w16(0x7010, g_stadiumStageBase);

    st_w8(0x7002, 2);
    p = 0x20;
    for (i = 0; i < 64; i++) { st_w16(p, st_cram_read(i)); p += 2; }

    st_w8(0x7002, 3);
    /* Tile windows: helper tiles first, then one window per LIVE sprite
     * (attr != 0) found by walking the VDP sprite table link chain, so
     * multi-sprite screens (SCENE with 8 placements, COLLISION with 2
     * sprites + 8 corner markers) are fully reconstructable off-device.
     * Deduplicated by exact base; writes stop at the 0x1800 area cap. */
    {
        u16 wbase[17], wcount[17];
        u8 nw = 1, cur = 0, seen;
        wbase[0] = tileIdxChecker; wcount[0] = 31;
        for (seen = 0; seen < 16; seen++)
        {
            u16 sl = st_vram_read((u16)(0xF400 + cur * 8 + 2));
            u16 at = st_vram_read((u16)(0xF400 + cur * 8 + 4));
            u8 link = (u8)(sl & 0x7F);
            if (at)
            {
                u8 sz = (u8)((sl >> 8) & 0xF);
                u16 base = (u16)(at & 0x7FF);
                u16 n = (u16)((((sz >> 2) & 3) + 1) * ((sz & 3) + 1));
                for (k = 0; k < nw; k++)
                    if (wbase[k] == base)
                        break;
                if (k == nw && nw < 17)
                {
                    wbase[nw] = base;
                    wcount[nw] = n;
                    nw++;
                }
            }
            if (link == 0 || link > 15)
                break;
            cur = link;
        }
        p = 0xA0;
        st_w8(p, nw);
        p++;
        for (k = 0; k < nw; k++)
        {
            if (p + 4 + (u32)wcount[k] * 32 > 0x1800)
                break;                      /* window area cap */
            st_w16(p, wbase[k]);
            st_w16(p + 2, wcount[k]);
            p += 4;
            for (i = 0; i < wcount[k]; i++)
            {
                u16 a2 = (u16)((u16)(wbase[k] + i) * 32), j;
                for (j = 0; j < 32; j = (u16)(j + 2))
                    st_w16((u16)(p + j), st_vram_read((u16)(a2 + j)));
                p += 32;
            }
        }
    }

    st_w8(0x7002, 4);
    p = 0x1800;
    /* Arm 0xB400 once, then bulk-read with auto-increment: 2 control
     * writes total instead of 3 port accesses per word. */
    {
        vu16 *ctrl = (vu16 *)0xC00004;
        vu16 *data = (vu16 *)0xC00000;
        ctrl[0] = 0xB400 & 0x3FFF;
        ctrl[1] = (0xB400 >> 14) & 3;
        for (a = 0xB400; a != 0; a = (u16)(a + 2)) {
            if ((a & 0xFF) == 0) st_w16(0x7004, a);   /* progress */
            st_w16(p, data[0]); p += 2;
        }
    }
    SYS_enableInts();
    st_w8(0x7002, 0);
}

static void selftest_init(void)
{
    *((vu8 *)0xA130F1) = 1;             /* enable cart SRAM (TIME reg) */
    if (st_r8(0) == 'S' && st_r8(1) == 'T' && st_r8(2) == 'V' && st_r8(3) == '2')
        stSegment = (u8)(st_r8(4) + 1); /* continue after last dump    */
    else
        stSegment = 0;
    stFrame = 0;
    stMask  = 0;
    stScript = (stSegment < ST_MAX_SEG) ? stSegments[stSegment] : NULL;
}

static void selftest_tick(void)
{
    if (stScript)
    {
        while (stScript->mask != ST_END && stFrame >= stScript->frame)
        {
            if (stScript->mask == ST_DUMP_MARK)
                selftest_dump();
            else
                stMask = stScript->mask;
            stScript++;
        }
    }
    st_w16(0x7000, stFrame);   /* heartbeat: last frame reached */
    stFrame++;
}

#endif /* SELFTEST */

/* ------------------------------------------------------------------ */
/* main                                                                */
/* ------------------------------------------------------------------ */
int main(bool hardReset)
{
    u16 nextFree;
    u16 c, r;
    static u32 solidTiles[15][8];
    (void)hardReset;

    /* SGDK auto-initialises the joypad subsystem at reset (same as the
     * sibling project, which also skips JOY_init). */
    JOY_setSupport(PORT_1, JOY_SUPPORT_6BTN);
#ifdef SELFTEST
    selftest_init();
#endif

    /* All text on BG_A so clearing is predictable; sprites use priority 1
     * so they always pass over the prio-0 text plane. */
    VDP_setTextPlane(BG_A);
    VDP_setTextPalette(PAL0);
    VDP_setTextPriority(0);

    /* One-time VRAM upload of the whole catalog, sequentially from
     * TILE_USER_INDEX. g_vramBase[] records each entry's base index and
     * is shown in the INFO block. Helper tiles follow immediately
     * (indices shown for the current 63-entry catalog):
     *   761 checker / plain / corner            (VIEW + COLLISION)
     *   764..778 solid colour tiles 1..15       (EDIT magnifier)
     *   779..787 court floor/edges/corners      (SCENE COURT bg)
     *   788 grid ruler                          (SCENE GRID bg)
     *   789/790 cursor halves                   (EDIT cursor)
     * Stadium window banks stage at 791+ on scene entry (stadium.c).
     * All well below the font tiles at 1440. */
    catalog_buildSheets();
    nextFree = catalog_loadAll(TILE_USER_INDEX);
    tileIdxChecker     = nextFree;
    tileIdxPlain       = (u16)(nextFree + 1);
    tileIdxCorner      = (u16)(nextFree + 2);
    tileIdxSolid       = (u16)(nextFree + 3);
    tileIdxFloor       = (u16)(tileIdxSolid + 15);
    tileIdxCourtTop    = (u16)(tileIdxFloor + 1);
    tileIdxCourtBottom = (u16)(tileIdxFloor + 2);
    tileIdxCourtLeft   = (u16)(tileIdxFloor + 3);
    tileIdxCourtRight  = (u16)(tileIdxFloor + 4);
    tileIdxCourtTL     = (u16)(tileIdxFloor + 5);
    tileIdxCourtTR     = (u16)(tileIdxFloor + 6);
    tileIdxCourtBL     = (u16)(tileIdxFloor + 7);
    tileIdxCourtBR     = (u16)(tileIdxFloor + 8);
    tileIdxGrid        = (u16)(tileIdxFloor + 9);
    tileIdxCursorL     = (u16)(tileIdxFloor + 10);
    tileIdxCursorR     = (u16)(tileIdxFloor + 11);

    VDP_loadTileData(tile_checker, tileIdxChecker, 1, DMA);
    VDP_loadTileData(tile_plain,   tileIdxPlain,   1, DMA);
    VDP_loadTileData(tile_corner,  tileIdxCorner,  1, DMA);

    /* 15 solid tiles (all pixels = colour index c) for the EDIT
     * magnifier, generated once in RAM then uploaded. */
    for (c = 1; c < 16; c++)
        for (r = 0; r < 8; r++)
            solidTiles[c - 1][r] = (u32)c * 0x11111111UL;
    VDP_loadTileData((const u32 *)solidTiles, tileIdxSolid, 15, DMA);

    VDP_loadTileData(tile_floor,        tileIdxFloor,       1, DMA);
    VDP_loadTileData(tile_court_top,    tileIdxCourtTop,    1, DMA);
    VDP_loadTileData(tile_court_bottom, tileIdxCourtBottom, 1, DMA);
    VDP_loadTileData(tile_court_left,   tileIdxCourtLeft,   1, DMA);
    VDP_loadTileData(tile_court_right,  tileIdxCourtRight,  1, DMA);
    VDP_loadTileData(tile_court_tl,     tileIdxCourtTL,     1, DMA);
    VDP_loadTileData(tile_court_tr,     tileIdxCourtTR,     1, DMA);
    VDP_loadTileData(tile_court_bl,     tileIdxCourtBL,     1, DMA);
    VDP_loadTileData(tile_court_br,     tileIdxCourtBR,     1, DMA);
    VDP_loadTileData(tile_grid,         tileIdxGrid,        1, DMA);
    VDP_loadTileData(tile_cursor_l,     tileIdxCursorL,     1, DMA);
    VDP_loadTileData(tile_cursor_r,     tileIdxCursorR,     1, DMA);

    /* Stadium window banks are staged on scene entry, right after the
     * helper tiles. Budget check against the font tiles at 1440 (the
     * SCENE screen re-checks at paint time and logs on overflow). */
    g_stadiumStageBase = (u16)(tileIdxCursorR + 1);

    /* Palettes: PAL0 = font + checker greys + court green; PAL1 = team
     * (cycled); PAL2 = referee; PAL3 = ball/ring/impact.
     * PAL0 colour 0 is the screen background: force it to pure black so
     * the default dark screen is deterministic and white text (index 15)
     * always has maximum contrast. */
    PAL_setColor(0,  RGB24_TO_VDPCOLOR(0x000000));
    PAL_setColor(1,  RGB24_TO_VDPCOLOR(0xE8E8E8));
    PAL_setColor(2,  RGB24_TO_VDPCOLOR(0x909090));
    PAL_setColor(3,  RGB24_TO_VDPCOLOR(0x2E7D46));   /* court floor green */
    PAL_setColor(15, RGB24_TO_VDPCOLOR(0xF8F8F8));
    PAL_setPalette(PAL1, teamPals[teamPalIdx], DMA);
    PAL_setPalette(PAL2, pal_referee, DMA);
    PAL_setPalette(PAL3, pal_ball, DMA);

    bg_apply();

    /* Boot log. */
    log_push("LOG>SPRITETEST BOOT OK");
    sprintf(strBuf, "LOG>CATALOG %d SPRITES %d SHEETS",
            g_catalogCount, g_sheetCount);
    log_push(strBuf);
    sprintf(strBuf, "LOG>VRAM TILES %d..%d SCENES %d ANIMS %d",
            TILE_USER_INDEX, tileIdxCursorR, g_sceneCount, g_animCount);
    log_push(strBuf);

    while (TRUE)
    {
        /* Edge-detected input (same prev/cur pattern as the sibling's
         * input_mgr.c). */
        joyPrev = joyCur;
        joyCur = JOY_readJoypad(JOY_1);
#ifdef SELFTEST
        selftest_tick();
        joyCur = stMask;    /* scripted pad state replaces hardware pad */
#endif
        joyPressed = (u16)(joyCur & (u16)~joyPrev);
        frameTick++;

        if (screen != enteredScreen)
            enter_screen();

        switch (screen)
        {
            case SCR_SHEET:  update_sheet();         park_from(0); break;
            case SCR_SPRITE: update_sprite_select(); park_from(0); break;
            case SCR_MENU:   update_menu();          park_from(0); break;
            case SCR_VIEW:
                update_view();
                draw_entry(0, catIdx, posX, posY, 1);
                park_from(1);
                break;
            case SCR_ANIM:   update_anim();          break;
            case SCR_MOVE:   update_move();          break;
            case SCR_COLL:   update_collision();     break;
            case SCR_PAL:
                update_palette();
                draw_entry(0, catIdx, posX, posY, 1);
                park_from(1);
                break;
            case SCR_SCEN:   update_scene();         break;
            case SCR_ANML:   update_anml();          break;
            case SCR_EDIT:   update_edit();          break;
        }

#ifdef SELFTEST
        st_w16(0x7006, stFrame);
#endif
        draw_header();
        draw_info();
#ifdef SELFTEST
        st_w16(0x7008, stFrame);
#endif
        VDP_updateSprites(16, DMA);
#ifdef SELFTEST
        st_w16(0x700A, stFrame);
#endif
        SYS_doVBlankProcess();
    }

    return 0;
}
