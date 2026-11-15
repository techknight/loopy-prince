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
- **Thin lines kept joined.** A steep one-pixel stroke -- a sword's tip,
  a skeleton's bone -- can hold a single pixel in a dropped column, and
  dropping it split the stroke with a gap (seen in the duels). In every
  image but the full-width paintings, the pixels of such a column move
  into its left neighbour where the neighbours would otherwise not touch
  (`tools/pop_emit_gfx.py` bridge): about 170 pixels over all their
  variants, nearly all in the swords and the skeleton.
- **The text pictures.** The story pages, the credits, the title's two
  captions and its copyright line are text drawn as pictures, and the
  plain drop cut letters (JAFFAR's A, the y's, "1990" read as "1970").
  In them each group of five columns still loses one, so the letters stay
  where they were, but which one is chosen for each line of text the
  group crosses: the one whose loss leaves the four columns nearest a
  true 4:5 shrink of the five, with a hole opened, a one-pixel gap
  closed or a line split counted heavily against it; the plain rule's on
  a tie, never two side by side (`text_keep`). A one-pixel diagonal that
  crosses a whole group loses a pixel whichever column goes; that pixel
  moves into the kept column beside it (`text_rescue`). Where a letter
  still looked wrong, a pixel is set by hand (`TEXT_TOUCHUPS`: one, in
  JAFFAR's A on the first story page).
- Everything else is the original's picture with the columns dropped.
- **Colour.** The VGA palette's 6-bit components become the Loopy's 5-bit
  ones by dropping the low bit.
- **The cutscene room's bottom rows.** In the game the original's
  offscreen page is the play area's 192 rows, so a level's cutscene
  and the ending show the princess's room without its bottom eight
  rows (black there); the intro and the time-out show them. The port
  does the same.
- **A star in a dropped column.** The cutscene window's six flickering
  stars are single pixels; the one at column 24 falls on a dropped
  column and is not shown. The other five are.

## Copy protection

- The manual-lookup potion quiz that the original runs before level 2
  (the level loop's head routes level 2 through level 15 when the
  registration word is missing, `1000:4DEE`) is skipped: the port goes
  straight to level 2. Only the branch into it is not taken.

## Timing

- The original's clock is the PC timer reprogrammed to 60 Hz (19886
  counts of 1193181.67 Hz = 16.6667 ms) and a game frame is 5 of its
  ticks, 6 while the kid's sword is out (`1CC8:7376`, its ISR `1CC8:74D3`). The port
  keeps those periods from its own 2 ms hardware tick, counted in
  thirds (a 60 Hz tick is exactly 8 1/3 of them, a 5-tick frame 41 2/3),
  so the long-run rate is the original's and each frame ends within
  2 ms of where it would have; the display shows each frame at the
  next 60 Hz field, so a frame can appear up to 16.7 ms later than it
  would have on a PC.
- A frame whose work takes longer than its ticks runs late and the
  next one starts its countdown afresh, as in the original (no
  catch-up). `PROFILE=1` measures it (the debug serial), as does
  `PROFLOG=1` (into the cart's SRAM; `tools/proflog.py`). Measured on a
  console (2026-11-14: the whole game played by a `PROFLOG=1 FULLRUN=1`
  cartridge, frame for frame the same game as the same cartridge under
  LoopyMSE): a playing frame's work averages 13-18 ms, level by level,
  and it is on screen 25-30 ms after it starts, of its 83 ms. The frames
  that run late are the entries into a room, which draw the room afresh
  in 65-219 ms (145 ms the median), and a cutscene's first frame; the
  original spends that time on a room's entry too. The console takes
  about 1.5 times LoopyMSE's time for the same work.
- **The cutscenes' fades.** The original steps a fade as fast as the
  VGA's vertical retrace lets it (two retraces a step, 28.5 ms), inside
  the 100 ms attract frame, so a frame gets 3 or 4 steps and lasts as
  long as its last step, by the phase of the retrace against the 60 Hz
  tick. The port reproduces that with a model of the two clocks whose
  phases are the ones a DOSBox-X recording of the intro showed (the
  fade in takes 18 frames, 1.83 s; the steps show at their times
  between frames). A real PC's phases vary from run to run; any one
  run of the original would show one of the patterns the model can.
  The port keeps the intro's phase for every scene, so in the scenes
  before levels 2, 4, 6, 8, 9 and 12 the fade's last step lands in frame
  18 where the recordings of those scenes had it in frame 17: one frame,
  within what the original varies by.

## Controls

- The Loopy pad has no keyboard. The d-pad is the four arrows (the
  original's Home and PgUp diagonals are Up+Left and Up+Right); A and
  B are Shift (the original counts the Shift keys held, but only ever
  tests the count as nonzero, so two buttons or one are the same);
  Start is Esc (pause); C is Space (the time left); D is Ctrl-S (sound
  on/off) (`platform/lp_game_input.c`).
- The pause (Esc, 1000:066C) is Start, and it is where the game is saved
  and loaded. The original holds the frame with "GAME PAUSED" in the
  text line until a key (1000:1650); the port holds it with the commands
  there instead: "PAUSED  C:SAVE  D:LOAD LEVEL n", n the saved game's
  level (D:LOAD is left out when nothing is saved). C saves (Ctrl-G)
  and D loads the saved game (Ctrl-L), each only after the line asks
  ("SAVE OVER LEVEL n? C:YES", "LOAD LEVEL n? D:YES") and the same
  button is pressed again; any other button goes back to the pause. R
  restarts the level (Ctrl-A); any other button resumes. The clock does
  not run while paused in either. The original loads only at the title
  or in the demo (Ctrl-L there); the port only from the pause, and a
  game loaded there starts as one loaded at the title does, at the start
  of the saved level with its time and hit points. Ctrl-R (return to the
  title) has no button (a death or the time running out gets there).
  Ctrl-J/K (joystick or keyboard) have no meaning on the pad; the
  joystick path is not carried, the pad is a keyboard.
- The cheat mode (`prince improved`, `[12C]`) and its keys are carried
  in the core (the host's scripted walks use them to reach rooms and
  states), but the pad has no keys for them, so on the console
  the game runs without them.

## Title, demo, ending

- **A Sticker Shock screen before the game.** The port's own: before the
  title, the screen fades in to the Sticker Shock event's mark, its name and
  its address (loopystickershock.com), with the build's version at the lower
  right, holds two seconds and fades out. The version is the newest `vX.Y`
  tag in the repository's history (`tools/pop_version.py`; v0.0 before the
  first). (`platform/lp_splash.c`; `SPLASH=0` leaves it out.)
- The original's title and ending reveal each picture by copying it
  from an offscreen page (a rectangle, or a 160-strip wipe with no
  delay between the strips); the port draws the picture straight into
  the screen at the same moment. On the DOS machine the wipe took
  whatever the copy took; here it is one frame.
- Any button starts the game from the title, its intro or the demo, as
  any key does there (the saved game is loaded from the pause instead,
  "Controls").
- The hall of fame's name entry (the ending, a keyboard line editor in
  the original: up to 24 printable characters, Backspace, Enter) is a
  letter picker on the pad: Up and Down choose the letter under the
  cursor, Right or A takes it, Left or B takes one back, Start ends
  the name. The letters are A-Z, space, . - ' and the digits. A name
  ends where it fills the entry box (about 18 ordinary letters, 14
  W's), not at the original's 24 characters whatever their width: a
  longer one wrapped in the box and ran into its time in the list. A
  letter under the cursor that would not fit is not shown.

## Save file

- PRINCE.SAV (the saved game: the time left, the level, the hit points)
  and PRINCE.HOF (the hall of fame) live in the cart's battery-backed
  RAM as the same bytes the files hold.
- The game can be saved on any level, 1 to 14; the original allows
  levels 3 to 13 only (1000:06B0's caller). Saving and loading are on
  the pause screen ("Controls"); a save shows "GAME SAVED" in the text
  line as the original does.

## Sound

- The Loopy's synth (a uPD937 wavetable reached as MIDI bytes) is not an
  OPL2 and has no sampled sound. The set-up reproduced is Sound Blaster
  + Adlib: the 22 tunes are the original's standard
  MIDI files played on the synth's presets, one preset per Adlib
  instrument chosen from the instrument's operator parameters
  (`assets/audio/instruments.toml`, `tools/pop_audio.py --opl`); the
  synth's four channels hold a tune's three most-played instruments
  (the rest of its notes are dropped, `tools/pop_audio.py --report`
  says which), six, four and four notes at once with the oldest stolen
  beyond that, and velocity is dropped. The digitised effects become
  short synthesised gestures on the fourth channel, designed from each
  sample's length, envelope and pitch (`assets/audio/sfx.toml`,
  `--features`); a looping sample (the level door's rumble) plays once.
  The four ids the reference set-up plays through the PC speaker (31,
  34, 42 are empty; 38 is not requested by the game) are silent.
- What the game hears back: a tune "plays" until its end of track, as
  the original's sequencer reports (1CC8:682F); an effect for its
  sample's length at the Sound Blaster's rate (1CC8:D399), whatever the
  gesture's own length, so the waits and the priority rule (1000:1480 /
  14BF) run to the original's timing.

## Not confirmed

- The picture is drawn the original's way (the room on entry, then
  each frame the peels of the sprites put back and the marked tiles and
  the sprites drawn again, `src/pop_render.c`) and matches it pixel for
  pixel on the level-1 walk. Two edges are the port's own: the original
  stops with "Peels OverFlow" past 50 peels in a frame, the port keeps
  a 32 KB store and, should it ever fill, starts the next frame with the
  room drawn afresh on a cleared play area (the picture only; no game
  state moves). Forced with a 64-byte store (`CFLAGS_EXTRA=-DPEEL_BYTES=64`),
  every frame takes that path and draws the same pictures as the normal
  store; no frame of the demo or the level walks tried fills even 4 KB.
  And the ledge image drawn over a climbing kid (1000:BF06)
  is looked up only for the climbing frames 0x89..0x90, where the
  original indexes a table whose other entries are the error strings
  around it (a shadow climbing while the kid is in another frame would
  read them; the port draws nothing there).
- As the kid finishes the exit's stairs his frame becomes 0, which has
  no image (0xFF). The original measures it anyway (1000:786B), reading
  entry 255 of KID.DAT's 219-entry image table, which is whatever heap lies
  past it; the port measures an empty image there (the draw already skips
  it). The frame lasts until the exit's tune ends and the level changes
  (about 150 frames). What the original measures (height 0x8F4E, half
  width 2678 in BizHawk) gives a span to x 2784, whose columns 1000:7538
  reads past its table, from the C runtime's stdio records, which change
  as the game runs. At level 8's exit (room 3) that span raises spikes in
  rooms 4 and 23, off screen, in those last frames; the port raises none.
  Nothing of it outlives the level.
