# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this
repository.

## What this repository is

`segagame` is a monorepo of Sega Mega Drive (Genesis) homebrew ROMs, each built with
[SGDK](https://github.com/Stephane-D/SGDK) (C, m68k-elf-gcc). Every game/tool lives in its own
top-level folder with its own `src/`, `assets/`, `tools/`, `docs/` and `build.bat`, so multiple
projects can be developed side by side without a shared build system. There's no root-level
source — treat each top-level folder as its own project.

## Project index

- **[MicroRetroDodgeball](MicroRetroDodgeball/)** — the actual game: a 3-a-side isometric
  dodgeball match for two national teams. Read
  [MicroRetroDodgeball/docs/HANDOVER.md](MicroRetroDodgeball/docs/HANDOVER.md) before touching its
  code — it's a purpose-written "pick this back up" doc covering architecture, the Fusion
  emulator automation loop, the AI art-generation pipeline and the current backlog.
  [MicroRetroDodgeball/docs/planning.md](MicroRetroDodgeball/docs/planning.md) is the living,
  dated design log; read its last few dated sections for the most recent implementation detail.
  **`MicroRetroDodgeball/README.md`'s "What's implemented" list is stale** — it predates the
  Tournament and Eliminator game modes and two-player support that are live in `src/` today (see
  Architecture below); don't take it as current truth, read `game_state.h`/`main.c` instead.
- **[SpriteTest](SpriteTest/)** — not a game, a sprite/scene test harness. It imports
  MicroRetroDodgeball's tile art **verbatim** and lets you browse, animate, collide, compose into
  scenes and pixel-edit any sprite, with every state change logged as on-screen text so an AI
  model can drive it purely from screenshots + joypad input. Its own
  [README.md](SpriteTest/README.md) is comprehensive and current (screen layout, joypad map per
  screen, catalog format, "FOR AI MODELS" driving guide) — read it in full before working here
  rather than re-deriving conventions from source. See also
  [SpriteTest/docs/AI_EMULATOR_DRIVING.md](SpriteTest/docs/AI_EMULATOR_DRIVING.md) (keymaps/layout
  contract/headless-harness guide) and
  [SpriteTest/docs/stadium_v2.md](SpriteTest/docs/stadium_v2.md) (stadium art import/improvement
  report).
- **`<next game>/`** — future games follow the same per-folder layout. If a second game shows
  real overlap with the first (shared sprite/tile pipeline, UI font, physics), promote that code
  into a top-level `shared/` folder at that point rather than duplicating or pre-abstracting now
  (explicit decision recorded in the root `README.md` and `planning.md`'s "Monorepo restructure"
  entry — this hasn't happened yet, so there is currently no `shared/` folder).

## Commands

Requires [SGDK](https://github.com/Stephane-D/SGDK) installed locally — both games are built and
tested against an SGDK install at `C:\SGDK`. Each `build.bat` hardcodes that path and does
`cd /d %~dp0`, so it must be run from (or naming) its own project folder, not the repo root.

```bash
# Build a game/tool
cd MicroRetroDodgeball && build.bat
cd SpriteTest && build.bat

# SpriteTest also has a dev-only SELFTEST variant for headless verification
cd SpriteTest && build_selftest.bat        # -> out_st\rom_selftest.bin

# SpriteTest visual regression (build + headless BlastEm capture + pixel diff vs golden baselines)
cd SpriteTest
python tools/selftest/regress.py                    # build + capture + diff, exit 0 iff all pass
python tools/selftest/regress.py --no-build          # reuse existing out_st ROM
python tools/selftest/regress.py --update-baselines  # bless intentional visual changes
```

Every `build.bat` produces `out\rom.bin` — a checksummed, real Mega Drive ROM. Open it in an
accurate emulator (Fusion, BlastEm, Regen, Genesis Plus GX) or flash it to a Mega Drive flash cart
to run on real hardware; `MicroRetroDodgeball/docs/hardware.md` covers the flash-cart flow.

**Windows shell gotcha (both `build.bat` scripts):** if the invoking shell strips the
`OS=Windows_NT` environment variable, SGDK's `makefile.gen` picks its Linux toolchain branch and
fails with `m68k-elf-gcc: command not found`. Run `set OS=Windows_NT&& build.bat` instead. The
final pad+checksum step also needs `java` on `PATH`.

**Verifying a build visually (MicroRetroDodgeball):** don't drive the Fusion emulator via raw
screen-coordinate clicks or synthetic `keybd_event` scripts — both were tried and are unreliable
(see `HANDOVER.md` §4). Use the `FusionAutomator` C# class in the sibling repo instead:
`C:\svn\git\LPUtils25\FlaUIAutoRunner\FlaUIAutoRunner\Applications\Emulators\Fusion\FusionAutomator.cs`,
wrapped by a runner project at `C:\svn\git\LPUtils25\FlaUIAutoRunner\FusionRunner\`:
```powershell
cd 'C:\svn\git\LPUtils25\FlaUIAutoRunner\FusionRunner'
dotnet run --no-build -- 'C:\svn\git\segagame\MicroRetroDodgeball\out\rom.bin'
```
For gameplay input after loading, use the official `mcp__computer-use__key`/`hold_key` tools, not
a custom `keybd_event` script (confirmed unreliable for sustained input in `HANDOVER.md` §4).

**Verifying a build headlessly (SpriteTest):** prefer `tools/selftest/regress.py` over manual
emulator screenshots — it needs no working emulator video/input, since the SELFTEST ROM scripts
its own joypad input and dumps VDP state to SRAM for the Python renderer to reconstruct. Run it
before and after any art/layout change.

There is no linter or formatter configured for either project — match the surrounding file's
style.

## High-level architecture

### MicroRetroDodgeball — scene/mode structure

`src/main.c` runs a fixed scene dispatcher driven by `GameScene` (`game_state.h`):
`GS_BOOT → GS_MENU → GS_ELIMINATOR | GS_MATCH → GS_GAMEOVER`, each with a `scene_X_enter()` /
`scene_X_update()` pair. `GS_MENU` (`scene_menu.c`) branches on `GameMode`:
- `MODE_EXHIBITION` — pick both teams, single match (the originally-designed, README-documented
  flow: `title → Player 1 country → Player 2 country → matchup card → match`).
- `MODE_TOURNAMENT` — pick your team, gauntlet an 8-team single-elimination bracket
  (`CUP_ROUNDS = 3` in `teams.h`) to be champion; `gCupStage` tracks the round, `gMenuEntry` lets a
  mid-cup match win return to the ladder instead of the title screen.
- `MODE_ELIMINATOR` — every nation, one player each, no net, two balls
  (`scene_eliminator.c`/`.h`), entered via `GS_ELIMINATOR` instead of `GS_MATCH`.

`PlayerMode` (`PLAYERS_1P` / `PLAYERS_2P_VS` / `PLAYERS_2P_TEAM`) is orthogonal to `GameMode` and
controls how a second joypad joins in (opposing side vs. sharing the near side); not valid for
Eliminator, which has no teams. Read `game_state.h` top-to-bottom before changing menu/mode flow —
every constant that governs court geometry, hit/pickup windows, AI timing and scoring lives there
with inline rationale comments.

Match gameplay (`scene_match.c`, the largest file) owns per-frame player depth-sorting, the
hardware sprite link chain, and the loose-ball state machine (`throw → hit or miss → loose
rebound → physical pickup`; there is deliberately no catch action and no teleporting possession
change — see `HANDOVER.md` §11 before changing this). `HANDOVER.md` §3 documents the VRAM tile
budget layout, the 4-palette-line scheme (`PAL0` court/font, `PAL1`/`PAL2` team slots, `PAL3`
ball), and the specific palette-index and sprite-link-chain traps that have caused real shipped
bugs — read it before touching `sprites_data.*` or the sprite chain in `scene_match.c`.

### SpriteTest — data-driven catalog/scene/anim tables

Everything testable is one row in a table, not a bespoke code path: `g_catalog[]`
(`src/catalog.c`) for sprites, `g_scenes[]` (`src/scenes.c`) for composed backgrounds, `g_anims[]`
(`src/anims.c`) for authored animation sequences. Adding a sprite/scene/animation means adding one
row and rebuilding — nothing else changes. All player/referee/ball art and the stadium tile
fragments are imported **verbatim** from `MicroRetroDodgeball` (via the `.inc` files and a
generated stadium window) — SpriteTest never re-authors art, it re-displays the game's own tiles.
The screen contract (header/help line always row 0-1, bright art confined to rows 2-14, INFO block
rows 15-21, a never-cleared LOG at rows 22-27) is deliberate so any state is readable as on-screen
text — see the "FOR AI MODELS" section of `SpriteTest/README.md` before writing any code that
changes what's drawn where.

## Known cross-cutting gotchas

- **Docs drift from code in this repo — verify against source, not just the doc.**
  `MicroRetroDodgeball/README.md`'s feature list and `docs/planning.md`'s dated log both predate
  Tournament mode, Eliminator mode and two-player support, all of which are live in `src/`
  (confirmed via `git log` and `game_state.h`). `HANDOVER.md` and `SpriteTest/README.md` are kept
  current and are the more reliable starting points.
- **SGDK plane-taking APIs need `VDPPlane` enum values (`BG_A`/`BG_B`/`WINDOW`), not
  `VDP_BG_A`/`VDP_BG_B`** — in the installed SGDK those are VRAM address macros, not plane enum
  values, and passing them silently selects the wrong plane (root-caused a real UI-clears-pitch
  bug in `MicroRetroDodgeball`, see `HANDOVER.md` §10).
- **`build.bat` in either project must be run from its own folder** (both hardcode `C:\SGDK` and
  `cd /d %~dp0`); there is no root-level build entry point.
- **`out/` and `out_st/` are git-ignored build output** (see `.gitignore`) — regenerate with
  `build.bat`/`build_selftest.bat`, don't hand-edit or expect them to be committed.
  `**/src/boot/sega.s` is also ignored — it's auto-copied from `C:\SGDK\src\boot\sega.s` by the
  build, not authored in this repo.
- **The user wants actually-verified changes, not claims** — every fix documented in
  `MicroRetroDodgeball/HANDOVER.md` was rebuilt, reloaded into an emulator (or run through
  SpriteTest's headless selftest) and confirmed via a real screenshot/pixel-crop or regression diff
  before being called done. Follow the same standard: don't report a visual or gameplay change as
  fixed from code review alone.
