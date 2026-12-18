/*
 * scenes.c - The scene table. See scenes.h for the format.
 *
 * Catalog indices reference g_catalog[] rows in catalog.c:
 *   0 ISO_F_STAND  1 ISO_F_RUN   4 ISO_F_THROW   5 ISO_F_PICKUP
 *   7 ISO_F_FALL   9 ISO_B_STAND 10 ISO_B_RUN    13 ISO_B_THROW
 *  18 FAR_F_STAND 38 HELD       39 ROT_0        43 RING YELLOW
 *  45 IMPACT BURST 47 REF RUN_0
 *
 * Coordinates are sprite top-left. The COURT background rectangle spans
 * pixels x 48..271, y 24..111 (see scene_drawBg in main.c), so placements
 * inside it read as "on the pitch". Display area is rows 2-14
 * (y 16..119); nothing may cover text rows.
 */
#include "scenes.h"

/* name, bg, count, { {cat, x, y, pal, hflip}, ... } */
#define PL(c, px, py, p, f) { c, px, py, p, f }

const SceneDef g_scenes[] = {
    {
        "MATCH_3V3", SCN_BG_COURT, 8,
        {
            /* Team A: PAL1 kit colours, facing right (no flip). */
            PL( 0,  56, 36, SCN_PAL_DEF, FALSE),  /* ISO_F_STAND  */
            PL( 1,  88, 68, SCN_PAL_DEF, FALSE),  /* ISO_F_RUN    */
            PL( 4, 120, 36, SCN_PAL_DEF, FALSE),  /* ISO_F_THROW  */
            /* Team B: PAL2 (referee black/white) kit, facing left. */
            PL( 9, 232, 36, PAL2,        TRUE ),  /* ISO_B_STAND  */
            PL(10, 200, 68, PAL2,        TRUE ),  /* ISO_B_RUN    */
            PL(13, 168, 36, PAL2,        TRUE ),  /* ISO_B_THROW  */
            /* Ball at the centre, selection ring under the runner. */
            PL(38, 152, 58, SCN_PAL_DEF, FALSE),  /* BALL HELD    */
            PL(43,  88, 84, SCN_PAL_DEF, FALSE),  /* RING YELLOW  */
        }
    },
    {
        "LINEUP", SCN_BG_GRID, 8,
        {
            /* Contact-sheet row of one sprite per sheet flavour, all
             * sitting on a common pixel baseline y=72 (GRID rulers make
             * alignment checks trivial). */
            PL( 0,   8, 40, SCN_PAL_DEF, FALSE),  /* ISO_F_STAND  32px */
            PL(18,  46, 48, SCN_PAL_DEF, FALSE),  /* FAR_F_STAND  24px */
            PL(38,  84, 64, SCN_PAL_DEF, FALSE),  /* BALL HELD     8px */
            PL(43, 100, 56, SCN_PAL_DEF, FALSE),  /* RING YELLOW 24x16 */
            PL(45, 132, 56, SCN_PAL_DEF, FALSE),  /* IMPACT BURST 16px */
            PL(47, 156, 40, SCN_PAL_DEF, FALSE),  /* REF RUN_0    32px */
            PL( 4, 196, 40, SCN_PAL_DEF, FALSE),  /* ISO_F_THROW  32px */
            PL( 7, 236, 40, SCN_PAL_DEF, FALSE),  /* ISO_F_FALL   32px */
        }
    },
    /* Stadium A/B pair: identical placements over the V1 (current
     * sibling) and V2 (improved) stadium windows, so Y toggles a direct
     * before/after. Positions sit on the squeezed pitch (y ~46..100,
     * x ~8..280 inside the window). Placements that slide into the near
     * or right canopy automatically drop to priority 0 and pass under
     * the roof (stadium_spriteBehindRoof). */
#define STADIUM_PL \
            PL( 0,  60, 52, SCN_PAL_DEF, FALSE),  /* ISO_F_STAND  */ \
            PL( 1,  92, 66, SCN_PAL_DEF, FALSE),  /* ISO_F_RUN    */ \
            PL( 4, 124, 50, SCN_PAL_DEF, FALSE),  /* ISO_F_THROW  */ \
            PL( 9, 220, 50, PAL2,        TRUE ),  /* ISO_B_STAND  */ \
            PL(10, 190, 66, PAL2,        TRUE ),  /* ISO_B_RUN    */ \
            PL(13, 156, 48, PAL2,        TRUE ),  /* ISO_B_THROW  */ \
            PL(38, 140, 60, SCN_PAL_DEF, FALSE),  /* BALL HELD    */ \
            PL(43,  92, 78, SCN_PAL_DEF, FALSE)   /* RING YELLOW  */
    {
        "STADIUM_V1", SCN_BG_STADIUM_V1, 8, { STADIUM_PL }
    },
    {
        "STADIUM_V2", SCN_BG_STADIUM_V2, 8, { STADIUM_PL }
    },
};

const u16 g_sceneCount = sizeof(g_scenes) / sizeof(g_scenes[0]);

void scene_loadPlacements(u16 idx, ScenePl *dst)
{
    u8 i;
    for (i = 0; i < SCENE_MAX_PL; i++)
        dst[i] = g_scenes[idx].pl[i];
}
