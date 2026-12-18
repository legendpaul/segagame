# SpriteTest

An interactive **sprite test harness** ROM for the Sega Mega Drive (Genesis),
built with [SGDK](https://github.com/Stephane-D/SGDK). It is *not a game* - it
is a tool that exists so an AI model (or a human) can browse the
[MicroRetroDodgeball](../MicroRetroDodgeball/) sprite set on real hardware /
an emulator, select individual sprites, and run animation, movement,
collision, palette, **scene composition** and **pixel editing** tests against
them, with **every state change logged as on-screen text**.

All tile art and palettes are copied **verbatim** from MicroRetroDodgeball, so
what you see here is exactly what the game ships.

## Building

Requires SGDK at `C:\SGDK` (same as the sibling project).

```
cd SpriteTest
build.bat
```

Produces `out\rom.bin` (checksummed). Load it in Fusion / BlastEm /
Regen / Genesis Plus GX, or flash it to a cart.

`build_selftest.bat` builds the dev-only SELFTEST variant
(`out_st\rom_selftest.bin`) used by the headless verification harness in
`tools/selftest/` - see `docs/AI_EMULATOR_DRIVING.md`.

Troubleshooting: `build.bat` is identical to the sibling project's. If your
shell strips the `OS=Windows_NT` environment variable, `makefile.gen` picks
its Linux toolchain branch and fails with `m68k-elf-gcc: command not found` -
run `set OS=Windows_NT&& build.bat` instead. The final pad+checksum step
needs `java` on PATH.

## Screen layout (fixed, 40x28 text cells, 320x224)

| Rows     | Content |
|----------|---------|
| 0        | Header: `SPRITETEST V2 S:<SCR> SH:<sheet n/N> SP:<sprite n/N>` |
| 1        | Help line: the current screen's joypad mapping |
| 2 - 14   | Display area: menus / sprite anchor / scene backgrounds / EDIT magnifier |
| 15 - 21  | INFO block: NAME, SHT, SIZE, TILES, VRAM base, PAL, X, Y, CAT position, TEAM, BG, and per-test state |
| 22 - 27  | LOG: last 6 events, newest at bottom. **Never cleared.** |

In tests, the sprite under test is drawn centred at anchor **(160, 68)**
(MOVE and COLLISION let it roam; X/Y is always in the INFO block).

**Background rule (readability):** the screen is always **dark** - white
text on a pure black background (PAL0 colour 0). Bright art exists only in
the bounded display area (rows 2-14), never behind the header, help line,
INFO block or LOG - those stay white-on-black in every mode. That covers
the VIEW preview box (tiles x 12..27, rows 2..14), the SCENE backgrounds
(COURT/GRID fill rows 2-14) and the EDIT magnifier (cols 2..17, rows 2..9).

## Screens and joypad map

| Screen | Purpose | Joypad |
|--------|---------|--------|
| SHEET  | Pick a sprite sheet | UP/DOWN select, A/START open |
| SPRIT  | Pick a sprite in the sheet | UP/DOWN select, LEFT/RIGHT page, A open, B back |
| MENU   | Pick a test (VIEW/ANIMATE/ANMLIST/MOVE/COLLISION/SCENE/EDIT/PALETTE) | UP/DOWN select, A run, B back |
| VIEW   | Static sprite + full info | LEFT/RIGHT = prev/next sprite **in the whole catalog**, C = cycle preview-box background NONE/CHECKER/PLAIN, B back |
| ANIM   | Cycle all poses in the current sheet | LEFT/RIGHT = slower/faster (FPS shown), A = pause/resume, B back |
| ANML   | Play data-table animations (`src/anims.c`: RUN_CYCLE, FULL_ACTION, BALL_SPIN, HIT_FALL) | UP/DOWN = select animation, A = play/pause, LEFT/RIGHT = step frame, C = speed x1/x2/x4, START = loop toggle, B back |
| MOVE   | D-pad movement | 1 px/frame, hold A for 4 px/frame; X/Y shown; `MOVE END X=.. Y=..` logged on D-pad release; B back |
| COLL   | AABB collision + sweep | D-pad moves sprite A (2 px/frame); **X/Y = sprite A box width/height, Z/MODE = sprite B box width/height** (8..64 px, 8 px steps); **START = SWEEP sub-mode** (A auto-slides across B at 1 px/frame, logging exact ENTER/EXIT x); L-bracket corners outline both boxes; OVERLAP transitions + rect logged; B back |
| SCEN   | Scene composer (`src/scenes.c`: MATCH_3V3 on COURT, LINEUP on GRID, STADIUM_V1/STADIUM_V2 on the imported sibling stadium) | Y = switch scene; UP/DOWN = select placement; D-pad = move (A = fast); C = swap catalog sprite in slot; X = palette override DEF/1/2/3; Z = hflip; START = link-order/layering demo; B back. INFO rows 19-21 show placements around the selection |
| EDIT   | Pixel editor writing **directly to the sprite's VRAM tiles** (live everywhere) | D-pad = cursor, A = cycle pixel colour 0-15, Y = step tile n/16, START = fill tile with cursor colour, **X = EXPORT** (full tile hex to SRAM 0x7800 + current tile's 8 hex rows into the LOG), B back. Edits are VRAM-only: persistence = `tools/extract_export.py` + paste hex + rebuild |
| PAL    | Palette test | LEFT/RIGHT cycles RED/BLUE/GREEN/GOLD team palettes applied to PAL1, live; B back |

Input is edge-detected (`cur & ~prev`), so holding a button never repeats a
menu action; MOVE/COLLISION/SCENE use level (held) input deliberately.
In SCENE, an UP/DOWN *tap* selects a placement without moving it; keeping
the direction held resumes movement (a 2-frame tap may nudge y by 1 px -
logged, so always observable).

EDIT magnifier note: each source pixel is shown as a 16x8 px solid block
(2x1 zoom) in the sprite's own palette; transparency is the PAL0 grey
checker. A square 2x2 zoom of an 8x8 tile needs 16 tile rows but the
display area has 13, so 2x1 is the largest full-tile fit. The current
tile's 8 hex rows are always on screen (cols 20-29, rows 2-9).

## The sprite catalog (`src/catalog.h`, `src/catalog.c`)

Everything testable is one row in `g_catalog[]`:

```c
typedef struct {
    const char *name;        /* e.g. "ISO_F_THROW"   */
    const char *sheet;       /* e.g. "PLAYER_ISO"    */
    const u32  *tiles;       /* column-major tiles   */
    u16         numTiles;
    u8          wTiles, hTiles;   /* SPRITE_SIZE() dims, in 8x8 tiles */
    u8          palette;     /* PAL1/PAL2/PAL3       */
} SpriteEntry;
```

Current contents (63 sprites in 10 sheets):

| Sheet | Entries | Size | Palette | Source |
|-------|---------|------|---------|--------|
| PLAYER_ISO | 18 poses (front/back x stand/run/run_pass/run_alt/throw/pickup/hit/fall/celebrate) | 32x32 (4x4) | PAL1 team | `player_isometric_tiles.inc` (verbatim) |
| PLAYER_FAR | same 18 poses, far-side reduction | 24x24 (3x3) | PAL1 team | `player_isometric_tiles.inc` (verbatim) |
| BALL | SHADOW, SHADOW_AIR, HELD, ROT_0..3 | 8x8 / 16x16 | PAL3 | `sprite_art.c` (verbatim extract) |
| RING | YELLOW, RED | 24x16 (3x2) | PAL3 | `sprite_art.c` (verbatim extract) |
| IMPACT | BURST, GREY | 16x16 (2x2) | PAL3 | `sprite_art.c` (verbatim extract) |
| REFEREE | RUN_0..3 | 32x32 (4x4) | PAL2 | `ref_tiles.inc` (verbatim) |
| STADIUM | OVERVIEW_FAR, OVERVIEW_NEAR | 32x32 (4x4) | PAL0 stadium | `stadium_frags_v2.inc` (generated) |
| CROWD | FAR, LEFT, TIER, RIGHT | 32x32 (4x4) | PAL0 stadium | `stadium_frags_v2.inc` (generated) |
| ROOF | RIBS, FASCIA, RIGHT | 32x32 (4x4) | PAL0 stadium | `stadium_frags_v2.inc` (generated) |
| PITCH | STRIPES, CORNER, NET | 32x32 (4x4) | PAL0 stadium | `stadium_frags_v2.inc` (generated) |

The four stadium sheets are 32x32 crops of the V2 stadium window (the
exact bytes the STADIUM_V2 scene uses), so VIEW/EDIT can inspect the
imported art tile-by-tile. While a stadium sheet is selected, PAL0 is
swapped to the sibling's court palette (`stadium.c`); colour 0 stays
black and 15 white, so text is unaffected.

At boot, `catalog_loadAll()` uploads every row's tiles to VRAM sequentially
from `TILE_USER_INDEX` and records each row's base index in `g_vramBase[]`
(shown in the INFO block). 745 catalog tiles + 30 helper tiles (checker,
plain, corner, 15 solid colours for the EDIT magnifier, 9 court tiles,
grid, 2 cursor halves) - indices 16..790. The stadium scene banks (544
tiles for V1, 622 for V2) are staged on scene entry at 791..1334 /
791..1412 - still below the font tiles at 1440, with a runtime overflow
guard.

**To add a sprite:** add one row to `g_catalog[]` (keep rows grouped by
sheet - sheets are derived automatically) and rebuild. Nothing else changes.
**To add a scene:** one row in `g_scenes[]` (`src/scenes.c`).
**To add an animation:** one row in `g_anims[]` (`src/anims.c`).

Tile format: 8x8 4bpp, one `u32` per row, MSB nibble = leftmost pixel,
index 0 = transparent, multi-tile sprites column-major.

## FOR AI MODELS

How to drive this ROM from screenshots + joypad inputs:

- **Read row 0 first.** It always tells you the current screen
  (`S:SHEET/SPRIT/MENU/VIEW/ANIM/ANML/MOVE/COLL/SCEN/EDIT/PAL`), sheet
  position and sprite position. You always know where you are.
- **Everything text is white on black.** If a screenshot looks light-grey
  everywhere, you are not looking at this build.
- **Bright art is confined to rows 2-14.** The checkerboard preview box
  (VIEW, toggled with C), the SCENE court/grid backgrounds and the EDIT
  magnifier never cover any text row.
- **Read row 1 before pressing anything.** It is the joypad mapping for
  the current screen.
- **All state is text.** The INFO block (rows 15-21) carries every variable,
  including per-test state (frame/FPS, overlap flag + rect + box sizes,
  scene placements, animation frame/duration/loop, editor tile/cursor).
- **Every transition is logged.** Rows 22-27 are a persistent event stream
  (`LOG>` prefix; `HEX` lines for the EDIT export). Full vocabulary in
  `docs/AI_EMULATOR_DRIVING.md`. If a log line appears, your input worked.
- **Inputs are edge-triggered.** Send discrete presses for menus.
  MOVE/COLLISION/SCENE are the exception: hold to move continuously.
- **The sprite is always at (160, 68) centre** in VIEW/ANIM/ANML/PAL.
  Boot background is `BG:NONE` (dark); press C in VIEW to put a CHECKER or
  PLAIN preview box behind it. Transparency is index 0.
- **Emulator video/input broken?** Use the headless selftest harness in
  `tools/selftest/` - it scripts inputs in-ROM and reconstructs frames
  from SRAM dumps. See `docs/AI_EMULATOR_DRIVING.md`.
- **Browsing everything:** SHEET -> PLAYER_ISO -> any sprite -> VIEW, then
  LEFT/RIGHT walks the entire 63-entry catalog without leaving the test.
- **Stadium A/B:** SCENE, then Y cycles MATCH_3V3 -> LINEUP -> STADIUM_V1
  -> STADIUM_V2. Identical placements over the current and improved
  stadium art; sprites entering the roof canopy drop to priority 0 and
  pass under it, exactly like the sibling game.
- **Animation check:** ANIM cycles the sheet's poses; ANML plays authored
  animation tables with step/speed/loop control.
- **Collision check:** COLL drives sprite A into fixed sprite B; resize
  both boxes with X/Y/Z/MODE; START sweeps A across B and logs exact
  ENTER/EXIT x coordinates for boundary data.
- **Scene check:** SCENE composes up to 8 placements on a generated
  background; every edit (move/swap/palette/flip/layering) is logged.
- **Pixel check:** EDIT magnifies one tile of the current sprite, writes
  pixel changes straight into VRAM (watch VIEW/SCENE update live) and
  exports hex to SRAM + LOG with X.

## Repo files

```
SpriteTest/
├── build.bat                   identical to the sibling project's
├── build_selftest.bat          dev-only SELFTEST variant build
├── src/
│   ├── boot/sega.s             SGDK boot (verbatim from sibling)
│   ├── boot/rom_head.c         ROM header ("SPRITE TEST")
│   ├── main.c                  screen state machine, LOG, input, drawing
│   ├── catalog.h / catalog.c   the data-driven sprite registry
│   ├── scenes.h / scenes.c     data-driven scene table (SCENE screen)
│   ├── anims.h / anims.c       data-driven animation table (ANML screen)
│   ├── sprite_art.h / .c       ball/ring/impact tiles + palettes + helper tiles
│   ├── stadium.h / stadium.c   imported sibling stadium: banks, palette, roof mask
│   ├── player_isometric_tiles.inc   36 player poses (verbatim)
│   ├── ref_tiles.inc           4 referee run frames (verbatim)
│   ├── stadium_win_v1.inc      squeezed stadium window, current art (generated)
│   ├── stadium_win_v2.inc      squeezed stadium window, improved art (generated)
│   └── stadium_frags_v2.inc    32x32 catalog fragments of the V2 window (generated)
├── export/
│   ├── stadium_v2_tiles.inc    full-res V2 stadium, sibling format (port-back)
│   ├── stadium_v1_reference.inc full-res V1 (byte-verified vs sibling prefix)
│   └── stadium_*_preview.png   full-res + window previews
├── docs/
│   ├── planning.md             design log
│   ├── stadium_v2.md           stadium import + improvement report
│   └── AI_EMULATOR_DRIVING.md  keymaps, layout contract, harness guide
├── tools/
│   ├── png2tiles.py            indexed PNG -> catalog-ready .inc + palette
│   ├── tiles2png.py            catalog sprite -> PNG
│   ├── extract_export.py       EDIT export block (SRAM) -> .inc
│   ├── build_stadium_v2.py     stadium pipeline (V1 proof + V2 generation)
│   └── selftest/               headless verification harness
│       ├── README.md
│       ├── run_selftest.py     22-segment BlastEm runner
│       ├── render_dump.py      SRAM dump -> PNG frame renderer
│       ├── regress.py          visual regression vs golden baselines
│       └── baselines/          golden frames (22)
└── out/rom.bin                 build output
```
