# SpriteTest - design log

## Brief

Create a second project in the segagame monorepo: an interactive sprite test
harness ROM that builds with the same SGDK toolchain as MicroRetroDodgeball
and exercises that game's actual sprite art. Primary consumer: AI models
watching emulator screenshots and sending joypad inputs, so machine-readable
on-screen state is a first-class requirement, not a nice-to-have.

## Decisions

- **Verbatim art reuse.** `build.bat`, `src/boot/sega.s`,
  `player_isometric_tiles.inc` and `ref_tiles.inc` are byte-identical copies
  from the sibling. Ball/ring/impact tiles and the team/ball palettes were
  extracted verbatim from `sprites_data.c` into `sprite_art.c` (`static`
  removed so the catalog can link them). `rom_head.c` only changes the ROM
  name strings to "SPRITE TEST" (48-char field preserved) and bumps the
  serial to `GM 00000002-00`.
- **Data-driven catalog.** One `g_catalog[]` table row per sprite. Sheets are
  derived by scanning the table (rows must stay grouped), VRAM base indices
  are assigned sequentially at boot by `catalog_loadAll()`. Adding a sprite
  = one table row. 51 entries in 6 sheets: PLAYER_ISO (18 x 4x4),
  PLAYER_FAR (18 x 3x3), BALL (7), RING (2), IMPACT (2), REFEREE (4).
  553 catalog tiles + 3 helper tiles, starting at TILE_USER_INDEX.
- **Palettes.** PAL0 = font + checkerboard greys; PAL1 = team palettes
  (RED/BLUE/GREEN/GOLD cycled by the PALETTE test, applied live with
  `PAL_setPalette`); PAL2 = referee (white stripes / black / skin, matching
  the remap in the game's `sprites_data_load_referee_art`); PAL3 = ball
  palette, shared by BALL/RING/IMPACT exactly as in the game.
- **Screen model.** 8 screens: SHEET, SPRITE, MENU, VIEW, ANIM, MOVE, COLL,
  PAL. A single `enter_screen()` wipes text rows 0-21 and redraws chrome;
  the 6-line LOG (rows 22-27) survives every transition.
- **Observability.** Fixed layout: header row 0, joypad help row 1, INFO
  block rows 15-21 redrawn every frame with `VDP_drawTextFill` (no stale
  characters), LOG rows 22-27. Every state change pushes a `LOG>` line.
- **Header format deviation.** The brief's
  `SPRITETEST V1 | SCR:<name> | SHEET:<n/N> | SPR:<n/N>` does not fit 40
  columns (worst case 43 chars), so the ROM uses
  `SPRITETEST V1 S:<SCR> SH:<n/N> SP:<n/N>` (max 37 chars). Documented in
  the README.
- **Input.** Legacy `JOY_readJoypad(JOY_1)` with prev/cur edge detection,
  same pattern as the sibling's `input_mgr.c`. Menus are edge-triggered;
  MOVE/COLLISION use held input.
- **Sprites.** Slots 0-15 only. Slot 0 = sprite under test (slot 1 = fixed
  sprite B in COLLISION, slots 2-9 = AABB corner markers). Unused slots are
  parked at y=-32 with the same terminating link-chain pattern as the
  sibling's `sprites_data_hide_all_sprites()`. `VDP_updateSprites(16, DMA)`
  + `SYS_doVBlankProcess()` per frame. Sprites drawn at priority 1 so they
  pass over the prio-0 text plane.
- **ANIMATE** cycles the poses of the current sheet (all 18 for the player
  sheets, 4 rotation frames for BALL, 4 run frames for REFEREE) at
  1-30 fps in 11 steps. 60 Hz assumed.
- **COLLISION** uses AABB boxes of `wTiles*8 x hTiles*8` pixels; box B is the
  next catalog entry, fixed at x=216 centre. Overlap transitions and the
  overlap rectangle are logged; L-bracket corner tiles (with h/v flips)
  outline both boxes.
- **VIEW** LEFT/RIGHT steps through the whole catalog without leaving the
  test (updates sheet/sprite indices via `catalog_locate`), and C toggles
  NONE/CHECKER/PLAIN backgrounds on BG_B so index-0 transparency is readable.

## Build notes

- `cmd //c build.bat` from Git Bash in an environment where `OS` is unset
  makes SGDK's `common.mk` take its Linux branch (`m68k-elf-gcc`). Fixed for
  this session by `set OS=Windows_NT&& build.bat` - `build.bat` itself is
  untouched, identical to the sibling's.
- The pad+checksum step (`sizebnd.jar`) needs `java` on PATH; JDK 24 at
  `C:\Program Files\Java\jdk-24` was used.
- Result: clean compile (no warnings shown, `-Wall -Wextra`), link OK,
  `out\rom.bin` = 131072 bytes (128 KB, size-aligned + checksummed).

## Revision 2 - readability fix (emulator-verified)

Fusion 3.64 screenshots showed the first build rendered the whole screen as
a light-grey checkerboard with white text on top - unreadable, defeating the
ROM's purpose. Root cause: `bg_apply()` filled the entire BG_B plane
(40x28 tiles) and the boot default was `BG:CHECKER`.

Fixes (all in `src/main.c`):

- Boot default is now `BG:NONE`; PAL0 colour 0 is explicitly forced to pure
  black, so the whole screen is white-on-black by default.
- `bg_apply()` now (1) wipes the whole BG_B plane to empty tiles on every
  mode change - so the INFO/LOG regions can never retain stale bright
  tiles - then (2) fills CHECKER/PLAIN only inside a bounded preview box
  (tiles x 12..27, rows 2..14, i.e. the sprite display area). Header, help,
  INFO and LOG stay white-on-black in every BG mode.
- README's layout table, joypad table and FOR AI MODELS section updated to
  document the preview-box semantics and the dark default.

## Revision 3 - AI authoring tools (harness-verified)

Goal: make the ROM a complete AI sprite workshop - draw sprites, build
sprite lists, define animations, test collisions, preview full scenes -
all observable/controllable via the selftest harness.

- **New screens (11 total).** `ANML` (data-table animation player),
  `SCEN` (scene composer), `EDIT` (VRAM pixel editor). TEST MENU grows to
  8 entries; header bumps to `SPRITETEST V2`.
- **`src/scenes.c/h`.** Scene table: {name, bg id, up to 8 placements
  {catalog index, x, y, palette override, hflip}}. Backgrounds generated
  from tiles at load: COURT (floor + white boundary + centre line), GRID
  (8px rulers), DARK - all confined to rows 2-14. In-ROM editing: Y scene,
  UP/DOWN select, d-pad move (A fast), C sprite swap, X palette override,
  Z hflip, START link-order/layering demo. Ships MATCH_3V3 (6 players,
  two palette teams, ball, ring, court) and LINEUP (contact sheet, GRID).
- **`src/anims.c/h`.** Animation table: {name, frames[{catalog index,
  60Hz duration}], loop}. Ships RUN_CYCLE, FULL_ACTION, BALL_SPIN,
  HIT_FALL. A play/pause, L/R step, C speed x1/x2/x4, START loop,
  UP/DOWN select anim.
- **EDIT.** Cursor pixel editor writing directly into the sprite's VRAM
  tiles (live in every screen). Magnifier on BG_B from 15 generated
  solid-colour tiles in the sprite's own palette (transparency = PAL0
  checker); 2x1 zoom (16x8 px per pixel) because a square 2x2 zoom of an
  8x8 tile needs 16 tile rows and the display area has 13 - documented
  tradeoff. Y steps tile n/16, A cycles pixel colour (LOG old>new),
  START fills, X exports: full tile hex to SRAM 0x7800 (`PXEX`) plus the
  current tile's 8 hex rows as 4 LOG lines. Non-destructive: VRAM only;
  persistence = `tools/extract_export.py` -> paste .inc -> rebuild.
  Session edit buffer survives screen switches, dies at reset.
- **COLLISION+.** Adjustable boxes: X/Y = A width/height, Z/MODE = B
  width/height (8..64 px, 8 px steps, logged). SWEEP sub-mode (START):
  sprite A slides across B at 1 px/frame logging exact ENTER/EXIT x
  (verified: ENTER X=161 = collBX - boxW + 1, EXIT X=240 = collBX + boxW).
- **Selftest harness into repo** (`tools/selftest/`): runner + renderer +
  README; 16 segments covering every screen old and new. Renderer dumps
  tile windows for **every live sprite in the VDP sprite table** (SCENE
  needs 8) - window format is now [count][{base,count,data}...], VRAM
  region moved to 0x1800.
- **BlastEm `-b` discovery (important).** `blastem rom -b N` runs N
  **milliseconds of wall clock**, not N frames, then kills the emulation
  wherever it is. Measured: `-b 5000` -> ~4949 frames; `-b 220` -> dies at
  ~110-170 frames, repeatedly mid-dump (misdiagnosed for a while as a
  VDP port hang - heartbeat/dump-phase/region-progress diagnostics at
  SRAM 0x7000+ pinned it down). Budgets are now `dump_frame*3+600` ms and
  every capture is verified via the heartbeat. Region dump switched to
  arm-once bulk auto-increment reads; dump runs with interrupts off.
- **PC tools.** `png2tiles.py` (indexed PNG -> .inc + `--pal` VDP palette
  snippet), `tiles2png.py` (inverse), `extract_export.py` (SRAM `PXEX`
  -> .inc). Round trip export->inc->png->bin verified **byte-identical**
  (512 bytes) against a real catalog sprite, including an in-ROM edit.
- **VRAM budget.** Catalog 553 tiles at 16..568; helpers 569..598
  (checker/plain/corner, 15 solids, 9 court, grid, 2 cursor) - far below
  the font tiles at 1440, no bank overlap needed.
- **Docs.** `docs/AI_EMULATOR_DRIVING.md` (keymaps, layout contract,
  selftest workflow, LOG vocabulary, export workflow), README rewrite,
  this log. Verified frames: `stv3/NN_name.png` (16 frames).

## Revision 4 - visual regression + stadium import/improvement

- **Visual regression harness** (`tools/selftest/regress.py`): one command
  builds the SELFTEST ROM, captures every segment, renders each dump and
  diffs frames pixel-by-pixel against golden baselines in
  `tools/selftest/baselines/`. Options: `--no-build`, `--tolerance N`
  (per-channel), `--max-diff-frac F`, `--update-baselines` (bless).
  Exit 0 iff all screens match. Negative-tested: a single flipped
  baseline pixel is caught and the screen named. Every old screen's
  baseline change in this revision was verified to be text-only
  (header SH:x/10, INFO CAT:x/63 + VRAM base, boot-log counts, sheet
  list rows) before blessing.
- **Stadium import (V1, proven faithful).** The sibling's stadium is
  100% programmatic (the source photo is fully painted over by the
  authored fill), so `tools/build_stadium_v2.py` re-draws it asset-free
  and PROVES fidelity: generated standard-match tiles + tilemaps are
  byte-identical to the prefix of MicroRetroDodgeball's
  `src/stadium_tiles.inc` (439 BG + 75 FG tiles; the remaining 103 BG
  tiles are eliminator-only and intentionally not imported).
- **Stadium improvement (V2).** Same composition code with pluggable
  crowd/roof/pitch steps: packed varied spectators (deterministic hash
  picks outfit colour / empty seat / head pixel / raised arm, depth-
  thinned density, kept aisle + tier structure), corrugated roof decks
  with structural struts (canopy polygons and fascia coordinates
  untouched), pitch mowing seams + sparse deterministic grass dither.
  Protected elements (boundary, hoardings, net incl. FG mesh) are drawn
  through a mask; the pipeline asserts all 8820 BG + 2346 FG protected
  pixels and the 10347-px canopy silhouette are unchanged. Palette
  untouched (16 colours, same values as the sibling's live court pass).
- **SpriteTest integration.** SCENE backgrounds SCN_BG_STADIUM_V1/V2
  show a squeezed 320x104 broadcast window (rows 2-14; the full 320x224
  cannot coexist with the text contract - documented tradeoff). Two-plane
  composition mirrors the sibling: BG_B base + transparent priority
  roof/net overlay on BG_A rows 2-14; placements behind the canopy drop
  to priority 0 via a y-rescaled port of court_bg_spriteBehindRoof().
  Banks stage at tile 791 on scene entry (runtime guard vs the font at
  1440). PAL0 swaps between the default text colours and the sibling
  court palette while stadium UI is active (0 stays black, 15 white).
  Four new catalog sheets (STADIUM/CROWD/ROOF/PITCH, 12 x 4x4 fragments
  of the V2 window) make the art browsable in VIEW/EDIT. Catalog grows
  to 63 entries / 745 tiles; helpers shift to 761..790.
- **Harness upgrades.** render_dump.py honours VDP priority bits in full
  (old frames render byte-identical; verified) and resolves stadium tile
  indices from `--bank` companion .inc files at the staging base stored
  in the dump header (0x7010). Helper window base in selftest_dump() is
  no longer hardcoded 569. Six new segments (17-22): stadium V1/V2
  scenes + one VIEW per stadium sheet. 22 segments total.
- **Export for port-back.** `export/stadium_v2_tiles.inc` (full-res,
  sibling .inc shape, standard-match set) + previews + `docs/stadium_v2.md`.
