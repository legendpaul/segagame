# AI Emulator Driving Guide

How an AI model (or a human without a working gamepad) drives SpriteTest:
keymaps, the fixed screen layout contract, the headless selftest
workflow, LOG interpretation, and the pixel-export workflow.

## Emulator keymaps

### Fusion 3.64 (Windows)

From `Fusion.ini` (`Player1Keys=200,208,203,205,30,31,32,28,44,45,46,47,0,0,0,0`,
DirectInput scan codes):

| Mega Drive | Keyboard |
|------------|----------|
| D-pad      | Arrow keys (200/208/203/205) |
| A button   | `A` key (30) |
| B button   | `S` key (31) |
| C button   | `D` key (32) |
| Start      | `Enter` (28) |
| X button   | `Z` key (44) |
| Y button   | `X` key (45) |
| Z button   | `C` key (46) |
| Mode       | `V` key (47) |

### BlastEm

Defaults: arrows = d-pad, `Z`/`X`/`C` = A/B/C, `Enter` = Start
(configurable in `default.cfg`, `ui.exit` quits). Headless batch mode:
`blastem.exe rom.bin -b N` — **N is milliseconds of wall clock, not
frames** (see the selftest section).

## Screen layout contract (inviolable)

320x224, 40x28 text cells. **All text is white on black, always.**

| Rows    | Content |
|---------|---------|
| 0       | Header: `SPRITETEST V2 S:<SCR> SH:<n/N> SP:<n/N>` — read this first, it always tells you where you are |
| 1       | Help: the current screen's joypad mapping — read before pressing anything |
| 2 - 14  | Display area: menus, sprite anchor, scene background, EDIT magnifier. The ONLY place bright art may appear |
| 15 - 21 | INFO block: every state variable as text, redrawn every frame |
| 22 - 27 | LOG: last 6 events, `LOG>`/`HEX` prefixes, newest at bottom, **never cleared** |

Screens: `SHEET` → `SPRIT` → `MENU` → tests: `VIEW`, `ANIM`, `ANML`,
`MOVE`, `COLL`, `SCEN`, `EDIT`, `PAL`.

Sprite anchor: tests draw the sprite centred at **(160, 68)**; MOVE/COLL
let it roam (X/Y always in INFO row 17).

Inputs are **edge-triggered** in menus (send discrete press+release);
MOVE/COLL/SCENE use held d-pad deliberately.

## Selftest workflow (the verification path)

Session note: on some machines emulator video presentation and window
input injection are broken (Fusion AND BlastEm render blank white while
running at full speed; synthetic key events never reach the emulator).
Visual verification then MUST go through the selftest harness — never
emulator window screenshots. Fallback if the harness itself is blocked:
**savestate forensics** — drive blindly, save a state, parse VRAM/CRAM
out of the state file offline (`stv1/render_state.py` did this).

The harness lives in `tools/selftest/` (see its README):

1. `build_selftest.bat` — builds with `-DSELFTEST` to
   `out_st\rom_selftest.bin`. Dev-only; the shipped `out\rom.bin` never
   contains SELFTEST code.
2. `python run_selftest.py --out <dir>` — wipes BlastEm's SRAM dir, runs
   the ROM headless once per segment (22 screens). Each run's frame
   script drives the pad and dumps VDP state to cart SRAM; a persisted
   segment counter advances screens between runs. Every capture is
   verified: magic, segment, expected screen id, and heartbeat (SRAM
   0x7000 = last frame ticked) ≥ the script's dump frame.
3. `python render_dump.py cap_XX.bin XX.png [--ascii]` — reconstructs a
   640x448 PNG from the dump: BG_B/BG_A nametables + sprite table +
   CRAM, composed like the VDP with full priority-bit handling.
   `--ascii` prints an 80x28 luminance map for quick checks without
   opening an image. Stadium scene backgrounds are too big for the dump
   windows; pass the generated bank so the renderer can resolve those
   tile indices (staging base is read from the dump header):
   `--bank=<repo>/src/stadium_win_v1.inc` (or v2).

**Visual regression:** `python tools/selftest/regress.py` does all of
the above and diffs every frame against the golden baselines in
`tools/selftest/baselines/` (exit 0 iff all match; `--no-build`,
`--tolerance N`, `--max-diff-frac F`, `--update-baselines` to bless
intentional changes). Run it before and after any art or layout change;
diff reports name the failing screens with pixel counts.

**BlastEm `-b` warning:** the budget is wall-clock milliseconds. A run
dies mid-whatever when the budget expires — captures must be validated
via the heartbeat, and budgets should be ~3x the nominal frame count
plus margin. Diagnostics at SRAM 0x7000+ (heartbeat, dump phase, region
progress, tail markers) pinpoint any stop.

## LOG interpretation

Every state change pushes a line. If a `LOG>` line appears, your input
worked; if nothing changed, it didn't. Vocabulary:

```
LOG>SPRITETEST BOOT OK          boot
LOG>CATALOG 63 SPRITES 10 SHEETS catalog summary
LOG>VRAM TILES 16..790 SCENES 4 ANIMS 4
LOG>SCR>VIEW                    screen transition
LOG>SHEET>PLAYER_ISO            sheet opened
LOG>SPRITE>ISO_F_STAND          sprite opened / browsed (VIEW L/R)
LOG>TEST>SCENE                  test launched from MENU
LOG>BG>CHECKER                  VIEW preview-box background (C)
LOG>FPS>12                      ANIM speed (L/R)
LOG>ANIM PAUSE / RESUME         ANIM pause (A)
LOG>MOVE END X=204 Y=82         MOVE burst end (d-pad release)
LOG>BOX A 40x32 / BOX B 40x32   COLL box resize (X/Y/Z/MODE)
LOG>OVERLAP YES 200,52..232,84  COLL overlap begin (with rect)
LOG>OVERLAP NO                  COLL overlap end
LOG>SWEEP START X=152           COLL sweep begin (START)
LOG>SWEEP ENTER X=161           sweep: AABB became true at this x
LOG>SWEEP EXIT X=240            sweep: AABB became false at this x
LOG>SWEEP DONE / ABORT          sweep finished / cancelled
LOG>PALETTE>BLUE                PAL team palette (L/R)
LOG>SCENE>MATCH_3V3             SCENE switched scene (Y; also LINEUP,
                                STADIUM_V1, STADIUM_V2)
LOG>SEL 1 ISO_F_RUN             SCENE placement selected (UP/DOWN)
LOG>PLC 1 X=108 Y=69            SCENE placement move end
LOG>PLC 1 SPR>ISO_F_RUN_PASS    SCENE sprite swap in slot (C)
LOG>PLC 1 PAL>1                 SCENE palette override (X: DEF/1/2/3)
LOG>PLC 1 HFLIP>1               SCENE hflip toggle (Z)
LOG>LINK>REV                    SCENE layering demo (START)
LOG>ANIM>RUN_CYCLE              ANML animation selected (UP/DOWN)
LOG>ANML PLAY / PAUSE           ANML play/pause (A)
LOG>FRM 3/4                     ANML frame step (L/R)
LOG>SPD x2                      ANML speed multiplier (C: x1/x2/x4)
LOG>LOOP>N                      ANML loop toggle (START)
LOG>ANIM END                    ANML non-loop animation finished
LOG>TILE 2/16                   EDIT tile step (Y)
LOG>T1 P1,1 0>1                 EDIT pixel change (A): tile, x,y, old>new
LOG>TILE 1 FILL 2               EDIT tile fill (START)
HEX 00000000 02000000           EDIT export: 2 tile rows per line (4 lines)
LOG>EXPORT SRAM 0x7800          EDIT export done (X)
```

## Pixel editing workflow (non-destructive)

The EDIT screen writes pixels **directly into the sprite's VRAM tiles** —
every screen (VIEW, SCENE, animations) shows the edit live. Nothing is
persisted: a reset restores ROM data. To keep an edit:

1. In EDIT, press `X` (export). This writes the sprite's full tile set
   to cart SRAM at 0x7800 (`PXEX` block) AND pushes the current tile's 8
   hex rows into the LOG (4 `HEX` lines, screenshot-extractable).
2. Off-device: `python tools/extract_export.py save.sram -o sprite.inc`
   (works on a live `save.sram` or any `cap_*.bin` capture).
3. Paste the `.inc` into the source tree, add a `g_catalog[]` row (see
   `src/catalog.h`), rebuild. The edit is now in the ROM.

Reverse direction (draw off-device, put on-device): author an indexed
PNG (≤16 colours, tile-multiple dimensions), then
`python tools/png2tiles.py sprite.png --pal pal_sprite -o sprite.inc`
and add a catalog row. `tools/tiles2png.py` renders any catalog sprite
back to PNG for inspection. The png→tiles→png round trip is
byte-identical (verified against a real catalog sprite).

## Adding content

- **Sprite**: one row in `g_catalog[]` (`src/catalog.c`), rows grouped by
  sheet. Nothing else changes.
- **Scene**: one row in `g_scenes[]` (`src/scenes.c`): name, background
  id (DARK/COURT/GRID), up to 8 placements `{catalog index, x, y,
  palette override, hflip}`.
- **Animation**: one row in `g_anims[]` (`src/anims.c`): name, frame list
  `{catalog index, duration in 1/60 s ticks}`, default loop flag.
- **Selftest segment**: one script in `stSegments[]` (`src/main.c`,
  `#ifdef SELFTEST`) + one row in `run_selftest.py`'s `NAMES`/`DUMP_AT`/
  `SCREENS`.
