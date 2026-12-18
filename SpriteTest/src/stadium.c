/*
 * stadium.c - see stadium.h for the design notes.
 */
#include "stadium.h"
#include "scenes.h"

/* Generated banks (tools/build_stadium_v2.py). Each file defines
 * STvN_BG_COUNT, STvN_BANK_COUNT, stvN_bank[], stvN_tilemap[13][40] and
 * stvN_fg_tilemap[13][40] (FG entries are absolute bank offsets, 0 =
 * no overlay tile). */
#include "stadium_win_v1.inc"
#include "stadium_win_v2.inc"

u16 g_stadiumStageBase = 0;

/* Sibling court palette (MicroRetroDodgeball court_bg.c
 * restore_colors(), palette pass 2026-07-22). Colour 0 = black and
 * 15 = white keep the text contract intact. */
const u16 pal_stadium[16] = {
    RGB24_TO_VDPCOLOR(0x000000),  /*  0 outline / backdrop black      */
    RGB24_TO_VDPCOLOR(0xF8F8F0),  /*  1 line off-white                */
    RGB24_TO_VDPCOLOR(0x54C862),  /*  2 grass - light stripe          */
    RGB24_TO_VDPCOLOR(0x1E7434),  /*  3 grass - dark stripe           */
    RGB24_TO_VDPCOLOR(0x081830),  /*  4 deep navy (HUD/shadow)        */
    RGB24_TO_VDPCOLOR(0x405878),  /*  5 slate                         */
    RGB24_TO_VDPCOLOR(0xF0C028),  /*  6 gold accent                   */
    RGB24_TO_VDPCOLOR(0x3AA850),  /*  7 grass - mid stripe            */
    RGB24_TO_VDPCOLOR(0x0C1220),  /*  8 stand backdrop                */
    RGB24_TO_VDPCOLOR(0xB83840),  /*  9 crowd red                     */
    RGB24_TO_VDPCOLOR(0xD8A840),  /* 10 warm stadium gold             */
    RGB24_TO_VDPCOLOR(0x345890),  /* 11 crowd blue                    */
    RGB24_TO_VDPCOLOR(0x58D8F0),  /* 12 cyan accent                   */
    RGB24_TO_VDPCOLOR(0x788898),  /* 13 grey-blue structure           */
    RGB24_TO_VDPCOLOR(0x1E2630),  /* 14 dark structure                */
    RGB24_TO_VDPCOLOR(0xF8F8F8),  /* 15 pure white                    */
};

bool stadium_sceneBg(u8 bg)
{
    return bg == SCN_BG_STADIUM_V1 || bg == SCN_BG_STADIUM_V2;
}

bool stadium_loadBank(u8 ver)
{
    const u32 *bank;
    u16 count;
    if (ver == 2)
    {
        bank = stv2_bank[0];
        count = STV2_BANK_COUNT;
    }
    else
    {
        bank = stv1_bank[0];
        count = STV1_BANK_COUNT;
    }
    if (g_stadiumStageBase + count > 1440)
        return FALSE;
    VDP_loadTileData(bank, g_stadiumStageBase, count, DMA);
    return TRUE;
}

bool stadium_paint(u8 ver)
{
    const u16 (*tm)[40] = (ver == 2) ? stv2_tilemap : stv1_tilemap;
    const u16 (*fg)[40] = (ver == 2) ? stv2_fg_tilemap : stv1_fg_tilemap;
    u16 x, y;

    if (!stadium_loadBank(ver))
        return FALSE;
    for (y = 0; y < 13; y++)
        for (x = 0; x < 40; x++)
        {
            VDP_setTileMapXY(BG_B,
                TILE_ATTR_FULL(PAL0, 0, FALSE, FALSE,
                    g_stadiumStageBase + tm[y][x]), x, (u16)(y + 2));
            if (fg[y][x])
                VDP_setTileMapXY(BG_A,
                    TILE_ATTR_FULL(PAL0, 1, FALSE, FALSE,
                        g_stadiumStageBase + fg[y][x]), x, (u16)(y + 2));
        }
    return TRUE;
}

void stadium_applyPal0(void)
{
    PAL_setPalette(PAL0, pal_stadium, DMA);
}

void pal0_applyDefault(void)
{
    /* The five colours main() customises at boot; the rest of PAL0 is
     * black in both palettes. */
    PAL_setColor(0,  RGB24_TO_VDPCOLOR(0x000000));
    PAL_setColor(1,  RGB24_TO_VDPCOLOR(0xE8E8E8));
    PAL_setColor(2,  RGB24_TO_VDPCOLOR(0x909090));
    PAL_setColor(3,  RGB24_TO_VDPCOLOR(0x2E7D46));   /* court floor green */
    PAL_setColor(15, RGB24_TO_VDPCOLOR(0xF8F8F8));
}

bool stadium_spriteBehindRoof(s16 x, s16 y, u16 w, u16 h)
{
    /* The window shows full-res y 0..223 in screen y 16..119
     * (scale 224/104 = 28/13); x is untouched (full width). The test
     * itself is the sibling's conservative canopy mask verbatim. */
    s16 right = (s16)(x + (s16)w - 1);
    s16 bottom = (s16)(y + (s16)h - 1);
    s32 fullBottom = ((s32)(bottom - 16) * 28) / 13;
    s32 fullX = x;
    s16 nearEdge = (s16)(163 + (fullX >> 2));

    if (fullBottom >= nearEdge)
        return TRUE;
    /* Right canopy inner edge: y ~= 684 - 1.75x. */
    return ((s32)7 * right + (s32)4 * fullBottom) >= 2736;
}
