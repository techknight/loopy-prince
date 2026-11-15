# Loopy Prince

[![Part of Sticker Shock](docs/badge-event.svg)](https://loopystickershock.com/)

A port of Prince of Persia to the Casio Loopy: Broderbund's MS-DOS
release, version 1.3 (1992).

The ROM this builds boots as the PC does -- the title with its story and
its attract demo, then the fourteen levels, the princess's scenes between
them, the ending and the hall of fame -- and runs the game's own logic,
read from PRINCE.EXE's machine code, from there (`src/`), with the tunes
and effects baked for the Loopy's synth (`tools/pop_audio.py`). A whole
game played on the original in an emulator plays out the same on the
cartridge, frame for frame, on every level.

This is **version 1.0** (tag `v1.0`), the whole game. The Sticker Shock
screen before the title shows the version a ROM was built from.

![A game by Jordan Mechner](docs/title.png) ![The kid raises the sword in level 1's dungeon](docs/dungeon.png) ![A sword fight in the palace](docs/palace.png)

Nothing from the game is in this repository but the three screenshots in
`docs/`: no code, art, levels, tables, music or sound. Everything is
extracted at build time from a copy of the game you supply.

## New features

Things the Loopy does that the PC did not:

- **Save and load from the pause, on any level.** Start pauses, and the
  text line says which button saves and which loads, and which level is
  saved; both ask before they act. The original saves only on levels 3
  to 13, from the keyboard, and loads only at the title.
  ([DIFFERENCES.md](DIFFERENCES.md), "Controls", "Save file".)

## On the Loopy

What the port does its own way, because the Loopy is not a PC:

- **The whole room on a narrower screen.** The original draws 320
  columns; the Loopy shows 256. The art drops every fifth column as it
  is extracted, so every room is seen whole, and the 200 rows sit in the
  Loopy's 224 unscaled. Thin lines such as a sword's tip are kept joined,
  and the story pages' letters keep their shapes.
  ([DIFFERENCES.md](DIFFERENCES.md), "Screen".)
- **A pad for the keyboard.** The game is played with the Loopy's pad;
  the keyboard commands it needs (pause, restart the level, the time
  left, the sound) are on its buttons, and the hall of fame's name is
  picked letter by letter. ([DIFFERENCES.md](DIFFERENCES.md),
  "Controls".)
- **Saves on the cartridge.** The saved game and the hall of fame keep
  the bytes PRINCE.SAV and PRINCE.HOF hold, in the cartridge's battery
  RAM. ([DIFFERENCES.md](DIFFERENCES.md), "Save file".)
- **The tunes and effects on the Loopy's synth.** The game's MIDI files
  play on the synth's presets, chosen from the Adlib instruments, and
  the digitised effects become short synthesised sounds.
  ([DIFFERENCES.md](DIFFERENCES.md), "Sound".)

The rest -- the Sticker Shock screen before the title, the copy
protection's potion quiz left out -- is in
[DIFFERENCES.md](DIFFERENCES.md) with everything else that differs from
the PC.

## What you need

- Your own copy of **Prince of Persia** for MS-DOS, **version 1.3**. The
  build checks each file by SHA-1 and reads nothing else:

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
  release is a different program and is refused; a cracked PRINCE.EXE
  of version 1.3 is accepted with a warning (the port does not run the
  copy-protection level it patches). Put the files, a zip holding
  them, or the game's floppy disk images (`.img`, `.ima`: a two-disk
  set's images together in one folder) in `../resources` (beside this
  repository), or point `POP_DOS_DIR` at them;
  `python3 tools/pop_files.py --info` says whether they were recognised,
  and names the release it found when it is not v1.3.
- Linux, macOS or WSL2 with GNU make 4.3+, Python 3.11+, git, rsync, dd,
  and a native C compiler (`cc`; `scripts/check.sh` builds the host
  tests with it under the address and undefined-behaviour sanitisers).
  On Windows, clone and build from a WSL2 shell.
- The [Wonderful Toolchain](https://wonderful.asie.pl/)'s `sh-elf-gcc`;
  `scripts/setup-toolchain.sh` installs it. The build finds it in
  `/opt/wonderful` or `~/wonderful`.

## Building

    scripts/build.sh

produces

- `LoopyPrince.bin`: native byte order, for LoopyMSE and the Floopy Drive
- `LoopyPrince-little-endian.bin`: little endian, for MAME
- `obj/LoopyPrince.elf`: the same with DWARF, for debugging

and files the same ROM under `release/`, named by the
[No-Intro](https://wiki.no-intro.org/index.php?title=Naming_Convention)
convention with the version from the newest `v*` tag:
`Prince of Persia (USA) (v1.0) (Aftermarket) (Unl).bin`, with the
little-endian copy of the same name in `release/LittleEndian-for-MAME/`.
A build given any argument is a test build and leaves `release/` alone.
A release build ends by saying whether its ROM is byte-identical to the
released one of that version (`tools/pop_releases.txt` lists their
SHA-1s): the ROM is reproducible, so the same source, the same copy of
the game and the same `sh-elf-gcc` give the same bytes. The version
comes from git, or, in a copy downloaded as a zip from GitHub, from
`tools/pop_version_archive.txt`, which GitHub fills in.

The ROM holds the game's art, levels and music, extracted from your copy:
it is for your own cartridge or emulator. Please don't post it or attach
it to a release; share this repository instead.

Arguments go on to make: `scripts/build.sh LEVEL=4` starts in level 4
instead of the title, `SPLASH=0` leaves out the Sticker Shock screen,
`PROFILE=1` reports each frame's work on the debug serial, and
`PROFLOG=1` logs it into the cartridge's SRAM instead, for
`tools/proflog.py` to read from a dump. A tree on a
Windows drive (`/mnt/...`) is built from a copy in
`~/.cache/loopy-prince-build`, because compiling on the Windows drive is
slow; the ROMs are copied back.

`scripts/check.sh` runs everything that must pass before a commit.
`scripts/setup-hooks.sh` installs the pre-commit guard that keeps
game-derived bytes and screenshots (all but the three in `docs/`) out of
the repository.

## Playing

Write the ROM in `release/` to a Floopy Drive, or open it in LoopyMSE
(`scripts/run-emu.sh LoopyPrince.bin`, the same bytes; LoopyMSE and the
Loopy BIOS images it needs are not part of this repository). MAME takes
the copy in `release/LittleEndian-for-MAME/`. The game saves to the
cartridge's battery RAM; the ROM's header declares 8 KB of it.

| Loopy | What it does |
|---|---|
| D-pad | the arrow keys: run, jump, climb, crouch; Up+Left and Up+Right are the diagonal jumps |
| A or B | Shift: step carefully, grab a ledge, pick up, drink; strike with the sword |
| C | the time left (Space) |
| D | sound on or off |
| Start | pause: the save and load screen |

While paused, the text line says what you can do: C saves the game, on
any level, and D loads the saved one (the line shows its level); each
asks first, and a second press of the same button confirms. R restarts
the level; any other button carries on.

Any button starts the game from the title or the demo.
[DIFFERENCES.md](DIFFERENCES.md), "Controls", has the whole mapping.

## When the build fails

- **"not a complete copy of Prince of Persia"**: the build lists each
  file it could not find by its size and SHA-1; the names do not matter,
  only the contents. `python3 tools/pop_files.py --info` shows what it
  found where. The usual causes are the 1990 release (a different
  program) or files changed by an installer or a patch.
- **"the uncracked executable is preferred"**: a cracked PRINCE.EXE of
  version 1.3 is being used. That's fine; the build goes on, because the
  port never runs the copy-protection level the crack patches.
- **"Wonderful Toolchain not found"**: run `scripts/setup-toolchain.sh`.
  It installs to `~/wonderful`, or to `WONDERFUL_TOOLCHAIN` if set.
- **"GNU make ... 4.3 or newer is needed"** or **"Python 3.11 or newer is
  needed"**: the build checks both before it starts. On macOS, install
  GNU make with `brew install make`; the build uses it as `gmake`.
- **The ROM doesn't match the released one**: the release build names the
  `sh-elf-gcc` the release was built with and the one you have. Any other
  difference means the source or the game files differ.
- **Which file goes where**: the file in `release/` (big endian) is for
  the Floopy Drive and LoopyMSE. The copy in
  `release/LittleEndian-for-MAME/` is for MAME.

## The rules of this port

- **The port is driven by the original's code.** Every behaviour, timing,
  animation and table is traced to the routine or data it came from in
  PRINCE.EXE, and cited where it is implemented (`1000:XXXX` addresses in
  the unpacked executable as Ghidra loads it). Emulator observation only
  ever verifies a result derived from the code; it is never the source.
  Comments that name a `*.md` file such as `render.md` point to the
  author's research notes, which are not part of this repository; the
  addresses beside them are the citation.
- **One room, one screen.** Every room is shown whole, a fifth of its
  columns dropped, never scrolled.
- **The pad.** Everything the game needs from the keyboard is on the
  Loopy's buttons.
- **Every deviation is declared** in [DIFFERENCES.md](DIFFERENCES.md).
- **One 4 MB cartridge.** The SH7021's cartridge window is 4 MB and the
  whole game has to fit it.

## Layout

    boot/       SH-1 startup and vector table (loopy-homebrew-template)
    include/    Loopy hardware and BIOS headers
    platform/   the Loopy backend: video, input, clock, save, sound glue
    platform/lps/   the sound library: MIDI driver, sequencer, effects
    src/        the game core, free of hardware dependencies
    src/pop_gen/    generated from your copy at build time; never committed
    host/       native harness for the core (pophost: sanitisers, tests)
    tools/      linker scripts, ROM checksum, identity gate, unpacker,
                extractors, bake tools, the Ghidra harness
    assets/     hand-made inputs only (instrument and effect maps)
    test/       goldens: hashes only; replay inputs
    scripts/    build, check, emulator capture, hooks

## Licence

GPL-2.0-or-later; see [LICENSE](LICENSE) and [NOTICE.md](NOTICE.md) for the
third-party parts: the start-up code and hardware headers are Kasami's
loopy-homebrew-template (zlib), and the music sequencer is adapted from
LoopyDOOM (GPL). Prince of Persia was created by Jordan Mechner and
published by Broderbund; the name is Ubisoft's trademark. This project is
not affiliated with or endorsed by Ubisoft, Jordan Mechner or Casio.
