/*
 * scenes.h - Data-driven scene definitions for the SCENE test screen.
 *
 * A scene is a named background plus up to SCENE_MAX_PL sprite placements
 * (catalog index, top-left position, palette override, hflip). The SCENE
 * screen loads a scene into a RAM working copy and lets you edit every
 * field in-ROM with the joypad (see README): move placements, swap the
 * catalog sprite in a slot, cycle palette overrides, flip, and toggle a
 * link-order/layering demo. Every change is pushed to the on-screen LOG.
 *
 * ADDING A SCENE (for future sessions):
 *   1. Add one row to g_scenes[] in scenes.c. Nothing else changes.
 *   2. Background ids are SCN_BG_DARK / SCN_BG_COURT / SCN_BG_GRID
 *      (tile generation lives in main.c; backgrounds fill ONLY text rows
 *      2-14, so header/help/INFO/LOG stay white-on-black) plus
 *      SCN_BG_STADIUM_V1 / SCN_BG_STADIUM_V2 (the imported sibling
 *      stadium; tile staging and palette swap live in stadium.c).
 *
 * Palette override: SCN_PAL_DEF keeps the catalog entry's own palette;
 * otherwise the value is the hardware palette line (PAL1/PAL2/PAL3) forced
 * for that placement (team-recolour demos: PAL1 = team kit, PAL2 =
 * referee black/white, PAL3 = ball/FX colours).
 */
#ifndef _SCENES_H_
#define _SCENES_H_

#include "genesis.h"

#define SCENE_MAX_PL 8
#define SCN_PAL_DEF  0xFF

enum { SCN_BG_DARK = 0, SCN_BG_COURT = 1, SCN_BG_GRID = 2,
       SCN_BG_STADIUM_V1 = 3, SCN_BG_STADIUM_V2 = 4 };

typedef struct {
    u16 cat;                /* catalog index of the sprite            */
    s16 x, y;               /* top-left screen position               */
    u8  pal;                /* SCN_PAL_DEF or PAL1/PAL2/PAL3          */
    u8  hflip;              /* horizontal flip flag                   */
} ScenePl;

typedef struct {
    const char *name;       /* scene name (<= 18 chars, on-screen)    */
    u8         bg;          /* SCN_BG_* background id                 */
    u8         count;       /* number of live placements (<= 8)       */
    ScenePl    pl[SCENE_MAX_PL];
} SceneDef;

extern const SceneDef g_scenes[];
extern const u16      g_sceneCount;

/* Copies scene idx's placements into dst (RAM working copy the SCENE
 * screen edits). */
void scene_loadPlacements(u16 idx, ScenePl *dst);

#endif /* _SCENES_H_ */
