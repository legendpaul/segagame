/*
 * anims.h - Data-driven animation definitions for the ANMLIST test screen.
 *
 * An animation is a named frame list: each frame is {catalog index,
 * duration in 60 Hz ticks}. The ANMLIST screen plays the selected
 * definition on the sprite under the anchor, with play/pause, single-step,
 * a speed multiplier (x1/x2/x4 divides durations) and a loop toggle.
 * Every transition is pushed to the on-screen LOG.
 *
 * ADDING AN ANIMATION (for future sessions):
 *   1. Add one row to g_anims[] in anims.c. Frame catalog indices are the
 *      absolute g_catalog[] positions (see catalog.c); durations are in
 *      1/60 s ticks. Nothing else changes.
 */
#ifndef _ANIMS_H_
#define _ANIMS_H_

#include "genesis.h"

#define ANIM_MAX_FRAMES 12

typedef struct {
    u16 cat;                /* catalog index of this frame's sprite   */
    u8  dur;                /* duration in 60 Hz ticks (before speed) */
} AnimFrm;

typedef struct {
    const char *name;       /* animation name (<= 18 chars)           */
    u8         count;       /* live frames (<= ANIM_MAX_FRAMES)       */
    u8         loop;        /* default loop flag (START toggles)      */
    AnimFrm    fr[ANIM_MAX_FRAMES];
} AnimDef;

extern const AnimDef g_anims[];
extern const u16     g_animCount;

#endif /* _ANIMS_H_ */
