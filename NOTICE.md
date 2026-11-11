# Notices and attribution

This port is licensed **GPL-2.0-or-later**; the full text is in `LICENSE`.

Nothing from Prince of Persia -- code, art, levels, tables, music or sound
-- is in this repository but three screenshots of the port in `docs/`
(`title.png`, `dungeon.png`, `palace.png`) for the README. Everything else
is extracted at build time from the user's own copy of the MS-DOS game
(see README.md). The port's own
code reproduces what the original's program does, as read from its machine
code; it contains none of that code.

## Third-party code

| Path | Origin | Licence |
|---|---|---|
| `boot/`, `include/`, `tools/*.ld`, `tools/fixrom.py`, `platform/serial.c`, the SCI1 setup in `platform/lps/lps_port.h` | [Kasami's loopy-homebrew-template](https://github.com/kasamikona/loopy-homebrew-template), altered for this port | zlib (notice in `LICENSE-loopy-template.txt`); alterations GPL-2.0-or-later |
| the event-stream sequencer and sounding-note bitmaps in `platform/lps/lps_seq.*` and `platform/lps/lps_midi.*` | adapted from [LoopyDOOM](https://github.com/ThroatyMumbo/LoopyDOOM)'s `platform/i_music_loopy.c` | GPL-2.0-or-later |
| the splash's lettering in `platform/lp_splash_art.h` | [Home Video](https://ggbot.itch.io/home-video-font) and [Public Pixel](https://ggbot.itch.io/public-pixel-font) by GGBotNet, from the author's loopy-photo-cart's tables of them | CC0 1.0 |
| the Sticker Shock mark (`platform/lp_splash_art.h`) and the README's badge (`docs/badge-event.svg`) | the author's Sticker Shock event (loopystickershock.com) | the author's own |

Everything else -- the sound library (`platform/lps/`, `tools/lps_*.py`,
`tools/programs.json`), the video backend (`platform/lp_video.c`,
`platform/lp_band.c`, from the author's SimCity and Shanghai ports), the
console cost model (`tools/lp_cost.py`, from the author's Loopy Attorney), the
extraction tools and the game core -- is this port's own work,
GPL-2.0-or-later.

The Casio Loopy BIOS and the uPD937 sample ROM are proprietary and are
never vendored or redistributed. Prince of Persia is Broderbund's; the
emulators used for verification (LoopyMSE, BizHawk, DOSBox) are separate
projects with their own licences and are not part of this repository.
