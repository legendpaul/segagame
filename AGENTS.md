# AGENTS.md

## Project overview

`segagame` is a Windows-oriented monorepo of Sega Mega Drive/Genesis homebrew
projects written in C and built with SGDK (`m68k-elf-gcc`). Each top-level
project is self-contained; there is no root-level source tree or shared build
entry point.

The repository currently contains:

- `MicroRetroDodgeball/`: the game, with exhibition, tournament, and
  eliminator modes plus one- and two-player options.
- `SpriteTest/`: an interactive and headless test harness for the game's
  sprites, animation, collision, palettes, scene composition, and stadium art.

Before changing `MicroRetroDodgeball`, read `docs/HANDOVER.md`, then inspect
the relevant source. Its `README.md` feature list and parts of the dated
`docs/planning.md` log predate tournament, eliminator, and two-player support;
`src/game_state.h` and `src/main.c` are the current truth. Before changing
`SpriteTest`, read its `README.md` and `docs/AI_EMULATOR_DRIVING.md`.

## How the projects work

`MicroRetroDodgeball/src/main.c` is a fixed scene dispatcher. `GameScene` in
`src/game_state.h` moves through boot, menu, eliminator or match, and game-over
scenes. Each scene has an `enter`/`update` pair. `GameMode` selects exhibition,
tournament, or eliminator, while `PlayerMode` independently selects one-player,
two-player versus, or two-player team play. Match gameplay and the loose-ball
state machine are primarily in `src/scene_match.c`; shared court geometry,
timing, scoring, and collision constants live in `src/game_state.h`.

`SpriteTest` is table-driven. Add catalog entries in `src/catalog.c`, composed
scenes in `src/scenes.c`, and animation sequences in `src/anims.c` instead of
adding one-off dispatch logic. Its player, referee, ball, and stadium art is
copied from `MicroRetroDodgeball`; keep those imports byte-for-byte consistent
with the game. The harness deliberately reserves rows 0-1 for header/help,
2-14 for art, 15-21 for information, and 22-27 for its persistent log.

## Setup and configuration

- Use Windows `cmd.exe` or PowerShell for the batch builds.
- Install SGDK at `C:\SGDK`. Both `build.bat` files set `GDK` to that exact
  path and invoke `C:\SGDK\bin\make` with SGDK's `makefile.gen`.
- Put Java on `PATH`; SGDK's final ROM padding/checksum step requires it.
- Install Python 3 and Pillow for the SpriteTest renderer and regression tools.
- Install BlastEm for headless SpriteTest capture. Pass its executable with
  `--blastem`, or set the `BLASTEM` environment variable. The checked-in tool
  contains an owner-machine fallback path, which is not portable.
- If a shell has removed `OS=Windows_NT`, SGDK selects the wrong toolchain.
  In `cmd.exe`, restore it with `set OS=Windows_NT` before invoking a build.

There is no dependency installer, root build script, linter, formatter, or
cross-platform build configuration in this repository.

## Development and usage commands

Run each command from the indicated project directory. In PowerShell:

```powershell
# Build the game -> MicroRetroDodgeball\out\rom.bin
Set-Location .\MicroRetroDodgeball
$env:OS = 'Windows_NT'
.\build.bat

# Build the interactive harness -> SpriteTest\out\rom.bin
Set-Location ..\SpriteTest
$env:OS = 'Windows_NT'
.\build.bat

# Build the scripted development ROM -> SpriteTest\out_st\rom_selftest.bin
.\build_selftest.bat

# Build, capture, render, and compare all SpriteTest screens
python .\tools\selftest\regress.py

# Reuse an existing self-test ROM
python .\tools\selftest\regress.py --no-build
```

Load a normal `out\rom.bin` in Fusion, BlastEm, Regen, Genesis Plus GX, or on
real hardware via a flash cart. `MicroRetroDodgeball/docs/hardware.md` describes
the hardware flow. For the existing Fusion automation workflow, use the
`FusionAutomator` runner documented in `MicroRetroDodgeball/docs/HANDOVER.md`;
do not invent raw coordinate-click or `keybd_event` automation.

Only update SpriteTest golden images for an intentional, reviewed visual
change:

```powershell
Set-Location .\SpriteTest
python .\tools\selftest\regress.py --update-baselines
```

## Code and asset style

- Match the surrounding C style: four-space indentation, braces on their own
  lines for functions and control blocks, SGDK integer types (`u8`, `u16`,
  `s16`, and so on), `UPPER_SNAKE_CASE` constants, and `snake_case` functions
  and locals.
- Keep public declarations in paired headers and file-local state/functions
  `static`. Preserve the existing module and scene boundaries.
- Use explanatory comments for Mega Drive constraints such as VRAM allocation,
  palette ownership, sprite links, projected court coordinates, and timing.
  Avoid comments that merely repeat the code.
- Follow existing SGDK calls and types. In particular, plane-taking APIs use
  `BG_A`, `BG_B`, or `WINDOW`; `VDP_BG_A` and `VDP_BG_B` are VRAM-address
  macros, not `VDPPlane` values.
- Do not hand-edit SGDK build products. `out/` and generated
  `**/src/boot/sega.s` are ignored and reproducible.
- Treat generated `.inc` tile data as output of the adjacent Python asset
  tools. Change the source asset/tool and regenerate where a pipeline exists,
  rather than making an unexplained manual data edit.
- Do not introduce a top-level `shared/` abstraction until at least two
  projects have demonstrated the same reusable requirement.

## Testing and verification

There are no unit tests or automated gameplay tests for
`MicroRetroDodgeball`. At minimum, build the ROM after code or generated-data
changes. Gameplay, input, audio, and visual claims must also be exercised in an
accurate emulator or on hardware; report what was actually run and do not call
a visual/gameplay fix verified from source inspection alone.

`SpriteTest` has automated visual regression coverage. For changes to its C
code, layouts, scenes, renderer, or imported art, run:

```powershell
Set-Location .\SpriteTest
$env:OS = 'Windows_NT'
python .\tools\selftest\regress.py
```

The command builds the `SELFTEST` ROM, runs scripted input under BlastEm,
renders VDP/SRAM captures, compares all frames with `tools/selftest/baselines/`,
and exits nonzero on failure. Read `tools/selftest/README.md` before adding a
test segment or changing a baseline. For documentation-only changes, inspect
links, paths, and commands and state that no ROM build was necessary.

## Commit and PR conventions

Recent history uses short, imperative, sentence-case subjects such as
`Fix missing player 2 ring in Eliminator`. Use a focused subject describing the
observable change. For nontrivial changes, add a body explaining the cause,
the implementation, and concrete verification evidence.

No pull-request template or repository-specific PR policy is present. Keep a
PR scoped to one coherent change, summarize player/developer impact, list the
commands and runtime checks performed, and attach screenshots or captures for
visual changes. Do not mix generated build output or unrelated local edits into
a commit.

## Known limitations

- Build scripts hardcode `C:\SGDK` and assume a Windows environment.
- `MicroRetroDodgeball` has no automated gameplay suite; emulator or hardware
  validation remains necessary.
- SpriteTest regression depends on Python/Pillow and an external BlastEm
  executable.
- Documentation can lag implementation. Confirm behavioral claims against
  source and recent git history.
- Root `.gitignore` ignores directories named `out`, but not `out_st`.
  `SpriteTest/out_st/` is generated development output and must not be
  committed unless the repository's ignore policy is deliberately changed.
