/*
 * anims.c - The animation table. See anims.h for the format.
 *
 * Frame catalog indices reference g_catalog[] rows in catalog.c:
 *   0 ISO_F_STAND 1 ISO_F_RUN 2 ISO_F_RUN_PASS 3 ISO_F_RUN_ALT
 *   4 ISO_F_THROW 5 ISO_F_PICKUP 6 ISO_F_HIT 7 ISO_F_FALL 8 ISO_F_CELEBRATE
 *  39..42 BALL ROT_0..3
 * Durations are in 1/60 s ticks (before the x1/x2/x4 speed multiplier).
 */
#include "anims.h"

/* {cat, dur} */
#define FR(c, d) { c, d }

const AnimDef g_anims[] = {
    {
        "RUN_CYCLE", 4, TRUE,
        { FR(1, 8), FR(3, 8), FR(2, 8), FR(3, 8) }
    },
    {
        "FULL_ACTION", 5, FALSE,
        { FR(0, 20), FR(5, 10), FR(1, 8), FR(4, 14), FR(8, 24) }
    },
    {
        "BALL_SPIN", 4, TRUE,
        { FR(39, 4), FR(40, 4), FR(41, 4), FR(42, 4) }
    },
    {
        "HIT_FALL", 2, FALSE,
        { FR(6, 10), FR(7, 50) }
    },
};

const u16 g_animCount = sizeof(g_anims) / sizeof(g_anims[0]);
