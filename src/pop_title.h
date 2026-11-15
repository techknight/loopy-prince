// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The title (1000:19B8, reached through 1000:0417 when [44B2] is 0: at
// start, after the demo, after a death's message, Ctrl-R, the time
// running out): TITLE.DAT's two sets (40: the ornate frame and four
// 1-bit text pages; 50: the palace, "Broderbund presents", "a game by
// Jordan Mechner", the logo, the copyright line), the tunes 54 and 55,
// the story told by the intro cutscene (1000:2F3C), the credits, the
// hall of fame, then the demo (level 0). notes/docs/title.md.
//
// The platform drives it: pop_title_begin, then pop_title_step until it
// answers POP_TITLE_DEMO, doing between the steps what each answer asks
// (the canvas holds the picture the step drew; any key during any of
// it starts the game: 1000:1650 -> 05A1 with [44B2] = 0).
//

#ifndef POP_TITLE_H
#define POP_TITLE_H

enum {
	POP_TITLE_WAIT,         // show the canvas, wait *ticks 60 Hz ticks ([34C6]), step again
	POP_TITLE_FADE,         // show the canvas; every *ticks ticks pop_title_fade() until it is 1; step again
	POP_TITLE_WAIT_SOUND,   // show the canvas, wait until sound_playing() is 0, step again
	POP_TITLE_CUTSCENE,     // run the intro cutscene (pop_cutscene_begin(0) .. end), step again
	POP_TITLE_DEMO,         // over: the demo, 1000:4C70(0)
	POP_TITLE_WAIT_SOUND_OR_KEY,    // show; wait until nothing plays or a key (the ending's last wait), step again
	POP_TITLE_ENTER_NAME,   // the hall of fame's name entry (1CC8:0538): the platform reads it, then step again
	POP_TITLE_OVER,         // the ending is over: the title (1000:0417 with [44B2] = 0)
};

void pop_title_begin(void);
int pop_title_step(int *ticks);
int pop_title_fade(void);               // one step of the pending fade: 1 when done

// The ending after the scene (1000:333A after cutscene_run): the last
// story page, the palace, the hall of fame with the name entry, the
// title. The same answers; the name entry draws through
// pop_ending_name_draw (the entry box in colour 0xB7, the letters in
// 0xBE, the cursor '_' when `cursor`) and ends with pop_ending_name_done.
void pop_ending_begin(void);
int pop_ending_step(int *ticks);
int pop_ending_rank(void);              // the entry's rank (POP_HOF_MAX: none)
void pop_ending_name_draw(const char *name, int cursor);
void pop_ending_name_done(const char *name);
int pop_ending_name_fits(const char *s);    // the port's: s and the cursor fit the entry box

#endif
