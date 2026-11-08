# Prince of Persia for the Casio Loopy

A port of Broderbund's Prince of Persia (MS-DOS, v1.3, 1992) to the Casio
Loopy.

**This repository contains no part of the game.** The build extracts the
art, levels, tables and sound from your own copy of the MS-DOS release,
identified by SHA-1; nothing from it is committed here, and the ROM the
build writes is yours alone. The files it needs:

| File | Bytes | SHA-1 |
|---|---|---|
| PRINCE.EXE (uncracked v1.3) | 125115 | `205252335e188b1a56c3fb170da8c124955a9af4` |
| PRINCE.DAT | 25600 | `57fede2fbf1bb4a211066393353b6a2e0060b9bd` |
| KID.DAT | 37149 | `c7e841443c247bf65ff94c13a4b01fdaca767dca` |
| GUARD.DAT | 6950 | `900c3b2eb4d84dc45e6fd086ae15b93347694103` |
| FAT.DAT | 6521 | `cabacc01e292a54bae75a7c3514b10231a575454` |
| SKEL.DAT | 3868 | `b02ddff312ed99ef529d3651fffd475e6f27c540` |
| SHADOW.DAT | 4715 | `cbc976a65730ca2b8f14a7cf79ca14f413701053` |
| VIZIER.DAT | 6111 | `f3bbe710982bbcdb51f43ab5c97d0e23efd0f633` |
| PV.DAT | 25829 | `da20d2c8ed3da6e93cc882e7023bd502e0fc7bf9` |
| VDUNGEON.DAT | 10933 | `9f71fa4d364175035fb07b4396aae21e2cfdf41b` |
| VPALACE.DAT | 14212 | `09f261c0493c90d8fa16123c5215a881e138fa58` |
| TITLE.DAT | 36799 | `8c6e587317b34f6a7e79798df38731b693138b42` |
| LEVELS.DAT | 37031 | `2cd58bb1eece062ef98fd8411377b58f3c72c031` |
| GUARD1.DAT, GUARD2.DAT | 117 | `1f3bd8b5…`, `32540281…` |
| MIDISND1.DAT, MIDISND2.DAT | 7096, 18958 | `30bbcc0c…`, `8320c091…` |
| DIGISND1.DAT, DIGISND2.DAT, DIGISND3.DAT | 50101, 32426, 31008 | `27dc74b6…`, `cb5b90c5…`, `41cb8eaf…` |
| IBM_SND1.DAT, IBM_SND2.DAT | 3684, 3784 | `92f68afe…`, `cf74cae4…` |

The full list with every hash is `tools/pop_manifest.json`. The 1990
release is a different program and is refused. A cracked PRINCE.EXE from
the same release is accepted with a warning (the port does not run the
copy-protection level it patches).

## The rules of the port

Everything the port does, it does because the original's program does it:
the game's machine code is read (Ghidra, on the unpacked executable) and
its data files decoded as that code decodes them. Emulator observation
verifies what the reading found; it is never the source. Every routine the
port reproduces is cited by address in the code that reproduces it. What
the Loopy cannot do the original's way is listed in `DIFFERENCES.md`.
Comments that name a `*.md` file such as `frame.md` or `render.md` point
to the author's research notes, which are not part of this repository; the
addresses beside them are the citation.

## Getting started

What you need: Linux, WSL2 on Windows, or macOS; GNU make 4.3+; Python 3.11+;
the game's files.

1. Install the compiler: `scripts/setup-toolchain.sh` (the Wonderful
   Toolchain's `gcc-sh-elf`, into `~/wonderful`).
2. Put the game where the build can find it: a directory or a zip holding
   the files above, at `../resources` beside this repository, or anywhere
   `POP_DOS_DIR` points. `python3 tools/pop_files.py --info` says whether
   it was recognised.
3. Build: `scripts/build.sh`. It writes `LoopyPrince.bin` (for LoopyMSE and
   the Floopy Drive) and `LoopyPrince-byteswapped.bin`.
4. Run it: `scripts/run-emu.sh LoopyPrince.bin` with LoopyMSE and the BIOS
   in `../emu` (or `LOOPYMSE_PATH`).

## Checks, and hooks for contributors

`scripts/check.sh` runs the host build's selftests under the sanitisers,
verifies the game files and the extraction, and scans the tree for
anything derived from the game. `scripts/setup-hooks.sh` installs the
pre-commit hook that refuses such files.

## Status

M0 done: the build, the identity gate, the EXEPACK unpacker (verified
against the running game's memory), the Ghidra harness and the BizHawk
probes. M1 done: the DAT archives, the image formats, the levels and
the executable's tables are read from the code and extracted at build
time; `SCENE=gallery` composes every room on the console with the
original's tile drawers (dungeon and palace, with the per-level
palettes), and every room of levels 1 and 4 matches the running game
pixel for pixel apart from the animated things (guards, flames,
bubbles). M2 and M3: the timer, the input, the sequence tables, the
kid, the guards, the traps, the fights and the level flow run in
lockstep with the original over 900-frame recordings of every level from 1 to 13
(`pophost trace`, the sound ids included), and the frame is drawn the
original's way (the room on entry, then the peels and the marked tiles
each frame, the text line in the executable's font), pixel for pixel
against the running game at fourteen points of the level-1 and 2
recordings and at every tenth frame of the level-3 to 13 ones (nearly
a thousand screenshots; the dozen that differ are frames the
original's display had half-updated when the emulator sampled them);
`SCENE=game LEVEL=N` plays the level on the console at the original's
pace with the pause on Start. M4: the tunes and the effects play on the
Loopy's synth from the game's MIDI files and its digitised samples
(`tools/pop_audio.py`, `assets/audio/*.toml`: chosen by numbers, not
yet by ear; the intro cutscene and the scenes before levels 2, 4, 6,
8, 9 and 12 match recordings of the original frame for frame, state
and picture, the fades stepping on the original's retrace clock). M5:
the cutscenes before the levels, the title with its
story and its attract demo (the ROM boots into it; `LEVEL=N` starts
in a level instead), the ending with the hall of fame, the save game
and the hall of fame in the cart's SRAM (C while paused saves, C at
the title loads). M6: `PROFILE=1` reports the frame work on the debug
serial. What a real console must still settle: the tick against a
stopwatch, the frame budget, the sound maps by ear.

## Layout

```
boot/        SH-1 startup and vector table (Kasami's template)
include/     Loopy hardware and BIOS headers
platform/    the Casio Loopy backend; platform/lps/ the sound library
src/         the game core, hardware-free; src/pop_gen/ is generated
host/        the native harness (pophost)
tools/       the identity gate, the unpacker, the extractors, the Ghidra harness
assets/      the port's own hand-made data (instrument and effect maps)
test/        golden hashes and replay inputs
scripts/     build, run, capture, check
```

## Licence

GPL-2.0-or-later; `NOTICE.md` lists what came from where.
