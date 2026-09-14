# What differs from the MS-DOS original

Anything not listed here is meant to be the original's behaviour; if you
find something that differs, it is a bug and worth reporting. Each entry
names the reason and, where one exists, the build switch that changes it.
The reference is the v1.3 release of 1992 (PRINCE.EXE dated 1992-04-02).

## Screen

- **Width.** The original draws 320x200; the Loopy shows 256 columns. The
  port drops every fifth source column (columns 4, 9, 14, ...) when the
  art is extracted, so the whole room is visible at a 4:5 ratio. Rows are
  not scaled: the 200 lines sit centred in the Loopy's 224-line field with
  12 blank rows above and below. (Decided 2026-09-14. A build that keeps
  1:1 pixels would have to scroll the room, hiding a fifth of it.)
- **Colour.** The VGA palette's 6-bit components become the Loopy's 5-bit
  ones by dropping the low bit.

## Copy protection

- The manual-lookup potion quiz that the original runs before level 1 is
  skipped; the game starts at level 1. The routine still exists in the
  notes; only the branch into it is not taken.

## Timing

- (M2) The game frame runs at the original's rate from a hardware timer;
  the display shows each frame at the next 60 Hz field, so a frame can
  appear up to 16.7 ms later than it would have on a PC.

## Controls

- (M2) The Loopy pad has no keyboard. The mapping, and the pause overlay
  that stands in for the keyboard-only commands (restart level, return to
  title, save, load), are listed here once they are settled.

## Sound

- (M4) The Loopy's synth has no sampled sound. Music the original plays
  through the Adlib is played from the same MIDI data on the Loopy's
  wavetable presets; digitised effects become short synthesised gestures
  (`SFX=gestures`, or `SFX=none` to drop them).

## Not confirmed

- Nothing yet.
