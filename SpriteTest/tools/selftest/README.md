# SpriteTest selftest harness

Headless verification for the SpriteTest ROM: the emulator's video and
input don't need to work at all. A special SELFTEST build scripts its own
joypad input and dumps VDP state (CRAM, tile data, nametables, sprite
table) into cart SRAM; the Python renderer reconstructs 640x448 PNG
frames from that SRAM dump.

## Files

- `run_selftest.py` - runs the SELFTEST ROM in headless BlastEm, once per
  screen segment, and copies each `save.sram` to `cap_<NN>_<name>.bin`.
  Verifies magic, segment, expected screen id, and the **heartbeat**
  (proof the ROM was alive at dump time).
- `render_dump.py` - renders one capture to PNG; `--ascii` also prints a
  coarse 80x28 luminance map for quick checks without opening the image.
- `regress.py` - one-command visual regression: builds the SELFTEST ROM,
  captures + renders all segments, and diffs every frame pixel-by-pixel
  against the golden baselines. Exit code 0 iff all screens match.
- `baselines/` - golden frames (the verified stv3 set). Treat as
  read-only; refresh only via `regress.py --update-baselines`.
- `captures/` - default output directory (git-ignored work area).

## Visual regression

```sh
cd SpriteTest
python tools/selftest/regress.py                 # build + capture + diff
python tools/selftest/regress.py --no-build      # reuse out_st ROM
python tools/selftest/regress.py --tolerance 8 --max-diff-frac 0.01
python tools/selftest/regress.py --update-baselines   # bless new goldens
```

Every mismatching screen is named with its differing-pixel count,
percentage, and max per-channel difference; the script exits nonzero if
any screen fails. Run this before and after any art/layout change.
Intentional visual changes are blessed with `--update-baselines`
(verified working: a single flipped baseline pixel is caught and named).

## Quick start

```sh
# 1. build the SELFTEST variant (never shipped)
cd SpriteTest
cmd //c "set OS=Windows_NT&& set PATH=C:\Program Files\Java\jdk-24\bin;%PATH%&& build_selftest.bat"

# 2. capture all 22 screen segments
cd tools/selftest
python run_selftest.py --out captures

# 3. render frames (stadium scenes need their companion bank)
for f in captures/cap_*.bin; do
  python render_dump.py "$f" "captures/$(basename "$f" .bin | sed s/cap_//).png"
done
python render_dump.py captures/cap_17_scene_stadium_v1.bin captures/17_scene_stadium_v1.png \
  --bank=../../src/stadium_win_v1.inc
python render_dump.py captures/cap_18_scene_stadium_v2.bin captures/18_scene_stadium_v2.png \
  --bank=../../src/stadium_win_v2.inc
```

BlastEm path: `--blastem PATH` or the `BLASTEM` env var (default:
`C:\Emulators\Sega\blastem\blastem.exe`).

## How it works

- `build_selftest.bat` compiles with `-DSELFTEST` into `out_st\` and
  copies the result to `out_st\rom_selftest.bin` (the distinct basename
  matters: BlastEm names the SRAM directory after it).
- In the SELFTEST build (`src/main.c`, `#ifdef SELFTEST`), a frame script
  replaces the physical joypad. A segment counter persisted in SRAM makes
  consecutive emulator runs advance through the 22 screen scripts.
- At each script's `ST_DUMP_MARK`, the ROM dumps CRAM + the tile ranges
  of every live sprite + the VRAM region 0xB400-0xFFFF (font, BG
  nametables, sprite table) into SRAM. The renderer rebuilds the frame
  from the nametables + sprite table + palettes, exactly as the VDP
  would compose it.
- **BlastEm `-b N` is a MILLISECOND wall-clock budget, not a frame
  count** (measured: `-b 5000` ran ~4949 frames; `-b 220` died at
  ~110-170 frames, sometimes mid-dump). Budgets in `run_selftest.py` are
  `dump_frame*3 + 600` ms and every capture is verified via the heartbeat
  at SRAM 0x7000.

## Adding a segment

1. Add a `ScriptEvent` array + `stSegments` entry in `src/main.c`
   (`#ifdef SELFTEST`) and bump `ST_MAX_SEG`.
2. Add matching entries to `NAMES`, `DUMP_AT`, `SCREENS` in
   `run_selftest.py` (`BUDGET_MS` is derived).
3. If the segment shows a stadium scene background, add its companion
   bank to `BANKS` in `regress.py` (the background tiles are too big for
   the dump windows; `render_dump.py --bank=<inc>` resolves them at the
   staging base stored in the dump header, SRAM 0x7010).
4. Rebuild `build_selftest.bat`, rerun the harness.

There are currently 22 segments: 16 screen tests (01-16), two stadium
scenes (17/18 = STADIUM_V1/V2) and four stadium-sheet VIEWs (19-22 =
STADIUM/CROWD/ROOF/PITCH).

Diagnostics in every capture (SRAM 0x7000+): heartbeat (u16, last frame
ticked), dump phase (u8), region-loop progress (u16), main-loop tail
markers (3x u16). If a capture fails, these say exactly where the ROM
stopped.

See `docs/AI_EMULATOR_DRIVING.md` for the full driving guide.
