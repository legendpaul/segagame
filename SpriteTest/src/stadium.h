/*
 * stadium.h - Imported MicroRetroDodgeball stadium for the SCENE screen.
 *
 * The full 320x224 stadium cannot fit SpriteTest's fixed text layout, so
 * the SCENE backgrounds SCN_BG_STADIUM_V1/V2 show a squeezed 320x104
 * "broadcast window" of the complete composition (stands + crowd + LED
 * ring + pitch + boundary + hoardings + net + roof canopy) inside the
 * display rows 2-14. V1 is the sibling's current art (byte-identical
 * tile data, proven by tools/build_stadium_v2.py); V2 is the improved
 * crowd/roof/pitch art with identical border/net pixels.
 *
 * VRAM: the window tile bank (BG tiles then FG overlay tiles) is too big
 * for the boot catalog region, so it is staged on scene entry at
 * g_stadiumStageBase (right after the helper tiles, below the font at
 * 1440). Only one stadium scene is ever active, so V1 and V2 share the
 * staging area. The small 32x32 catalog fragments (STADIUM/CROWD/ROOF/
 * PITCH sheets) are ordinary boot-loaded catalog tiles.
 *
 * Palette: stadium art lives on PAL0 with the sibling's court palette
 * (court_bg.c restore_colors()). PAL0 colour 0 stays pure black and 15
 * pure white, so the white-on-black text contract survives the swap.
 * main.c calls pal0_sync() to apply/restore PAL0 as the stadium UI is
 * entered and left.
 */
#ifndef _STADIUM_H_
#define _STADIUM_H_

#include "genesis.h"

/* VRAM tile index where stadium window banks are staged (set at boot,
 * right after the last helper tile). */
extern u16 g_stadiumStageBase;

/* Sibling court palette as 16 VDP colours (PAL0). */
extern const u16 pal_stadium[16];

/* True when bg is SCN_BG_STADIUM_V1 / SCN_BG_STADIUM_V2 (scenes.h). */
bool stadium_sceneBg(u8 bg);

/* Uploads window bank ver (1 or 2) to the staging area. FALSE when the
 * bank would cross the font tiles at 1440 (VRAM overflow guard). */
bool stadium_loadBank(u8 ver);

/* Paints the squeezed stadium into display rows 2-14: BG_B tilemap
 * (priority 0) plus the transparent roof/net overlay on BG_A with
 * priority 1, mirroring the sibling's two-plane composition.
 * Returns FALSE on VRAM overflow (nothing painted). */
bool stadium_paint(u8 ver);

/* PAL0 = stadium court palette. */
void stadium_applyPal0(void);

/* PAL0 = SpriteTest's default text/helper colours (the five colours the
 * boot sequence customises: 0, 1, 2, 3, 15). */
void pal0_applyDefault(void);

/* Conservative rectangle-vs-canopy test, ported from the sibling's
 * court_bg_spriteBehindRoof() with the y axis mapped back to full-res
 * stadium coordinates (window rows 2-14 show full-res y 0..223).
 * Sprites behind the roof must drop to priority 0 so the high-priority
 * BG_A canopy wins. */
bool stadium_spriteBehindRoof(s16 x, s16 y, u16 w, u16 h);

#endif /* _STADIUM_H_ */
