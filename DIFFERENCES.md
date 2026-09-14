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

- The manual-lookup potion quiz that the original runs before level 2
  (the level loop's head routes level 2 through level 15 when the
  registration word is missing, `1000:4DEE`) is skipped: the port goes
  straight to level 2. The routine still exists in the notes; only the
  branch into it is not taken.

## Timing

- The original's clock is the PC timer reprogrammed to 60 Hz (19886
  counts of 1193181.67 Hz = 16.6667 ms) and a game frame is 5 of its
  ticks, 6 while the kid's sword is out (notes: frame.md). The port
  keeps those periods from its own hardware timer (F_CPU/8 counts, so
  a 5-tick frame is 166666.7 counts); the display shows each frame at
  the next 60 Hz field, so a frame can appear up to 16.7 ms later than
  it would have on a PC.
- A frame whose work takes longer than its ticks runs late and the
  next one starts its countdown afresh, as in the original (no
  catch-up). Whether any frame on the console is that slow is measured
  with `PROFILE=1`; nothing is known to be yet.

## Controls

- The Loopy pad has no keyboard. The d-pad is the four arrows (the
  original's Home and PgUp diagonals are Up+Left and Up+Right); A and
  B are Shift (the original counts the Shift keys held, but only ever
  tests the count as nonzero, so two buttons or one are the same);
  Start is Esc (pause); C is Space (the time left); D is Ctrl-S (sound
  on/off). Notes: input.md.
- The keyboard-only commands -- Ctrl-A restart the level, Ctrl-R return
  to the title, Ctrl-G save, Ctrl-L load, Ctrl-J/K (joystick or
  keyboard) -- live in the pause overlay (M5); the joystick path is not
  carried, the pad is a keyboard.
- The cheat mode (`prince improved`) and its keys are not carried.

## Sound

- (M4) The Loopy's synth has no sampled sound. Music the original plays
  through the Adlib is played from the same MIDI data on the Loopy's
  wavetable presets; digitised effects become short synthesised gestures
  (`SFX=gestures`, or `SFX=none` to drop them).

## Not confirmed

- Nothing yet.
