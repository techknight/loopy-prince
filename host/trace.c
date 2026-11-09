// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// pophost trace LEVEL FRAMES [KEYS.txt] [SEED] [ORIGINAL.frames]: run the level's frames
// on the host and print one row per game frame in the format of
// notes/bizhawk/trace_align.py, so the two diff directly:
//
//   frame,kid,guard,room,ctrl,trobs,mobs,kidhp,guardhp,seed,range,next_room,fight
//
// KEYS.txt is trace.lua's "k KEY[,KEY]" list: the keys held from reset
// k to reset k+1, which game frame k reads (trace_align.py's numbering). SEED is the hex random
// seed the first frame starts with (the "start" line of the aligned
// trace); the original seeds from the clock, so the host takes it from
// the recording.
//

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pop_game.h"
#include "pop_kid.h"
#include "pop_char.h"
#include "pop_vars.h"
#include "pop_room.h"
#include "pop_draw.h"
#include "pop_render.h"
#include "pop_screen.h"
#include "pop_audio.h"
#include "pop_gfx.h"
#include "pop_cutscene.h"

int pophost_load_blob(void);

#define MAX_KEYS 4096

static struct {
	int frame;
	int8_t x, y, shift;
	int code;               // the ASCII the game's key read returns (1CC8:0E31), 0 for none
} keys[MAX_KEYS];
static int nkeys;

// input.md: the keys 1000:16C3 reads, as the scancodes of trace.lua's
// key names.
static void key_controls(const char *name, int8_t *x, int8_t *y, int8_t *shift)
{
	if (strcmp(name, "Up") == 0 || strcmp(name, "Home") == 0 || strcmp(name, "PageUp") == 0)
		*y = -1;
	if (strcmp(name, "Down") == 0 || strcmp(name, "Keypad5") == 0)
		if (*y == 0)
			*y = 1;
	if (strcmp(name, "Left") == 0 || strcmp(name, "Home") == 0)
		*x = -1;
	if (strcmp(name, "Right") == 0 || strcmp(name, "PageUp") == 0)
		if (*x == 0)
			*x = 1;
	// The BIOS flag byte's two Shift bits are both set for the emulator's
	// LeftShift (the recordings show [4EB6] = -2); the game only tests the
	// sign, but the traces compare the byte.
	if (strcmp(name, "LeftShift") == 0 || strcmp(name, "RightShift") == 0)
		*shift = (int8_t) (*shift - 2);
}

// A letter or a sign held for a reset is one key press (the BIOS
// buffer's typematic delay outlasts a game frame): its ASCII, upper
// case with a Shift, as the hotkeys (input.md) and the cheat keys see it.
static int key_code(const char *name, int shifted)
{
	if (strlen(name) == 1 && name[0] >= 'A' && name[0] <= 'Z')
		return shifted ? name[0] : name[0] + ('a' - 'A');
	if (strcmp(name, "Plus") == 0 || strcmp(name, "Equals") == 0)
		return '+';
	if (strcmp(name, "Minus") == 0)
		return '-';
	if (strcmp(name, "Space") == 0)
		return ' ';
	return 0;
}

static int load_keys(const char *path)
{
	FILE *fh = fopen(path, "r");
	char line[256];

	if (!fh) {
		perror(path);
		return 0;
	}
	while (fgets(line, sizeof line, fh) && nkeys < MAX_KEYS) {
		char names[200];
		int k;

		if (sscanf(line, "%d %199s", &k, names) == 2) {
			char *tok;
			int8_t x = 0, y = 0, shift = 0;
			int code = 0, shifted = strstr(names, "Shift") != NULL;

			for (tok = strtok(names, ","); tok; tok = strtok(NULL, ",")) {
				key_controls(tok, &x, &y, &shift);
				if (key_code(tok, shifted))
					code = key_code(tok, shifted);
			}
			keys[nkeys].frame = k;
			keys[nkeys].x = x;
			keys[nkeys].y = y;
			keys[nkeys].shift = shift;
			keys[nkeys].code = code;
			++nkeys;
		}
	}
	fclose(fh);
	return 1;
}

static int trace_frame;

// The original's sound state per frame (the "playing" column of the
// aligned recording): the host has no sound, so a replay follows the
// recording's timing of the tunes the game waits on.
static uint8_t playing_at[MAX_KEYS];
static uint32_t seed_at[MAX_KEYS];      // the recording's seed after each frame (POP_SEED_FOLLOW=1 re-seeds every frame from it)
static int cutscene_mode;               // pophost cutscene: the tune state is the frame's end
static int before_scene;                // pophost cutscene: 1000:3638's wait for silence (the recording starts after it)
static uint8_t start_kid[16], start_guard[16];  // the recording's records at its start (a level's scene keeps the level's)
static int have_start;
static int nplaying = -1;

static void load_playing(const char *path)
{
	FILE *fh = fopen(path, "r");
	char line[512];

	if (!fh) {
		perror(path);
		return;
	}
	nplaying = 0;
	while (fgets(line, sizeof line, fh)) {
		int f, v;
		char *p;
		int n = 0;

		if (strncmp(line, "start", 5) == 0) {
			// start SEED KID GUARD ROOM PLAYING
			char *k = strchr(line + 6, ' ');
			char *g = k ? strchr(k + 1, ' ') : NULL;

			if (k && g && g - k == 33) {
				int i;

				for (i = 0; i < 16; ++i) {
					unsigned a, b;

					sscanf(k + 1 + 2 * i, "%2x", &a);
					sscanf(g + 1 + 2 * i, "%2x", &b);
					start_kid[i] = (uint8_t) a;
					start_guard[i] = (uint8_t) b;
				}
				have_start = 1;
			}
			p = line;
			for (n = 0; n < 5 && p; ++n)
				p = strchr(p + 1, ' ');
			playing_at[0] = (uint8_t) (p ? atoi(p + 1) : 0);
			continue;
		}
		if (sscanf(line, "%d,", &f) != 1)
			continue;
		p = line;
		for (n = 0; n < 13 && p; ++n)
			p = strchr(p + 1, ',');
		v = p ? atoi(p + 1) : 0;
		if (f > 0 && f < MAX_KEYS) {
			char *q = line;
			int m;

			for (m = 0; m < 9 && q; ++m)
				q = strchr(q + 1, ',');
			seed_at[f] = q ? (uint32_t) strtoul(q + 1, NULL, 16) : 0;
			playing_at[f] = (uint8_t) v;
			if (f >= nplaying)
				nplaying = f + 1;
		}
	}
	fclose(fh);
}

// The core's sound hooks (pop_char.h). Two models of the sound state:
// the recording's "playing" column (the default when a recording is
// given), or, with POP_TRACE_DUR set, the resources' lengths
// (pop_audio.h): a sound started at the end of frame f is heard from
// then for its length; frame f + k's check comes at that frame's start,
// the periods of the frames between having passed (5 or 6 ticks of
// 1/60 s each), less the work time of frame f before the start
// (POP_TRACE_WORK_MS, 10 by default).
static int use_durations;
static int work_ms = 10;
static uint32_t clock_ticks;            // the frame's start, in 60 Hz ticks
static uint32_t sound_end_ticks;        // when the current sound ends, in the same
static int sound_on;

void sound_stop_all(void)
{
	sound_on = 0;
}

void sound_start(int id)
{
	uint32_t ms;

	if (id < 0 || id >= POP_SOUNDS || pop_sound_kind[id] == POP_SOUND_NONE) {
		sound_on = 0;
		return;
	}
	ms = pop_sound_ms[id];
	if (pop_sound_kind[id] == POP_SOUND_DIGI && id >= 0x14 && id <= 0x16 && creak_rate > 0)
		ms = (uint32_t) pop_sound_samples[id] * 1000u / (uint32_t) creak_rate;    // 1000:9852's rate
	// started at this frame's end: this frame's start plus the work
	sound_end_ticks = clock_ticks + (uint32_t) (((uint32_t) work_ms + ms) * 60u + 999u) / 1000u;
	sound_on = 1;
}

int sound_playing(void)
{
	if (use_durations)
		return sound_on && clock_ticks < sound_end_ticks;
	if (nplaying < 0 || before_scene)
		return 0;
	// a game frame's logic sees the state before it (row f - 1); the
	// attract loop's silence checks come after the frame's work (row f)
	{
		int i = cutscene_mode ? trace_frame : trace_frame - 1;

		return playing_at[i < nplaying ? i : nplaying - 1];
	}
}

// The core's input hook (1000:1650 through 1000:16C3): the controls
// game frame `trace_frame` reads are the keys held during reset
// trace_frame of the recording (trace_align.py: game frame n starts at
// reset n + 1, and the keys of reset r are held until then).
void input_read(void)
{
	int i;

	int code = 0;

	next_room_request = 0;
	control_shift = 0;
	control_y = 0;
	control_x = 0;
	for (i = 0; i < nkeys; ++i) {
		if (keys[i].frame == trace_frame) {
			control_x = keys[i].x;
			control_y = keys[i].y;
			control_shift = keys[i].shift;
			code = keys[i].code;
		}
	}
	hotkeys_05a1(code);
	pause_507a = 0;                             // 1000:1650's pause loop: no one to wait for
}

static void hex16(const uint8_t *p)
{
	int i;

	for (i = 0; i < 16; ++i)
		printf("%02x", p[i]);
}

static void row(int frame)
{
	printf("%d,", frame);
	hex16((const uint8_t *) &Kid);
	printf(",");
	hex16((const uint8_t *) &Guard);
	printf(",%d,%02x%02x%02x,%d,%d,%d,%d,%08x,%d,%d,%d,%d,%d,", drawn_room,
	       (uint8_t) control_x, (uint8_t) control_y, (uint8_t) control_shift,
	       trob_count, mob_count, kid_hp, guard_hp, rng_seed, guard_range, next_room_request, need_fight,
	       sound_playing(), saved_state_451e);
	{
		int i;

		for (i = 0; i < 30; ++i)
			printf("%02x", pop_level.mods[drawn_room][i]);
	}
	printf(",%d,%d,%d", text_frames2, text_frames, start_level_arg);
	// POP_TRACE_EXTRA=1: the kid's sword ([369E]) and the level, for
	// authoring routes (the recordings have no such column)
	if (getenv("POP_TRACE_EXTRA"))
		printf(",%d,%d,%d,%d", have_sword, current_level, next_level, leave_dir_4ee8);
	// POP_TRACE_TROBS=1: the trob records (tile, room, type), as [4582]
	if (getenv("POP_TRACE_TROBS")) {
		int i;

		printf(",");
		for (i = 0; i < trob_count; ++i)
			printf("%02x%02x%02x", trobs[i][0], trobs[i][1], trobs[i][2]);
	}
	printf("\n");
}

// pophost trace LEVEL FRAMES KEYS SEED ORIGINAL OUT.bin: the frame after
// FRAMES game frames (the canvas as the frames left it, drawn the
// original's way: the room on entry, then the marked tiles and the
// sprites each frame), written as the palette (256 RGB555 words)
// followed by the 256x200 canvas, for tools/pop_frame_png.py.
static const char *frame_out;

static void dump_frame(void)
{
	FILE *fh = fopen(frame_out, "wb");

	if (!fh) {
		perror(frame_out);
		return;
	}
	fwrite(pop_dac, 2, 256, fh);
	fwrite(pop_canvas, 1, POP_SCREEN_W * POP_SCREEN_H, fh);
	fclose(fh);
}

// The attract's intro cutscene (1000:2F3C) as notes/bizhawk/intro.lua
// records it: one row per attract frame, the recording's tune state, the
// seed it started with.
int Cutscene(int frames, const char *seed, const char *playing, const char *out, int level, int minutes)
{
	int f;

	frame_out = out;
	if (playing)
		load_playing(playing);
	if (!pophost_load_blob())
		return 1;
	rng_seeded = 1;
	{
		extern int pop_blit_debug;
		const char *b = getenv("POP_TRACE_BLITS");

		pop_blit_debug = b != NULL && *b != '0';
	}
	pop_cutscene_skip = 0;
	cutscene_mode = 1;
	// a level's scene reads the minutes left for the hourglass (313D)
	remaining_minutes = (int16_t) minutes;
	// and keeps the records as the level left them (attract_init clears
	// the frames only; Char is the kid's, the last one 0AA3 loaded)
	if (have_start) {
		// the sequence pointer (bytes 14-15, DS:1A80 + the host's offset)
		unsigned k = start_kid[14] | (start_kid[15] << 8), g = start_guard[14] | (start_guard[15] << 8);

		if (k >= 0x1A80) {
			k -= 0x1A80;
			start_kid[14] = (uint8_t) k;
			start_kid[15] = (uint8_t) (k >> 8);
		}
		if (g >= 0x1A80) {
			g -= 0x1A80;
			start_guard[14] = (uint8_t) g;
			start_guard[15] = (uint8_t) (g >> 8);
		}
		memcpy(&Kid, start_kid, sizeof Kid);
		memcpy(&Guard, start_guard, sizeof Guard);
		Char = Kid;
	}
	// a level's scene keeps the game's slot 2, KID.DAT's set in bank 7
	// (1000:1EFA): the mouse's frames (charid 0x18, the kid's frame
	// table) draw its images 0x82..0x84; the ending's prince is the kid
	if (level != 0) {
		int i;

		pop_slots[2].set = &pop_set_kid;
		pop_slots[2].bank = 7;
		for (i = 0; i < 16; ++i)
			pop_dac[16 * 7 + i] = pop_set_kid.pal[i];
	}
	pop_cutscene_begin(level);
	// 1000:3638's wait for silence is no attract frame: the recording's
	// reset 1 is the scene's first
	trace_frame = 1;
	before_scene = 1;
	while (pop_cutscene_waiting())
		if (pop_cutscene_frame())
			break;
	before_scene = 0;
	// POP_SKIP_FRAMES=N: the recording's first row is N attract frames
	// in (ending.lua's first sample lands inside the ending's first
	// frame, which the countdown's reset then does not mark): run them,
	// then take the recording's seed for what follows
	if (getenv("POP_SKIP_FRAMES")) {
		int n = atoi(getenv("POP_SKIP_FRAMES"));

		while (n-- > 0)
			pop_cutscene_frame();
	}
	if (seed)
		rng_seed = (uint32_t) strtoul(seed, NULL, 16);
	printf("start %08x ", rng_seed);
	hex16((const uint8_t *) &Kid);
	printf(" ");
	hex16((const uint8_t *) &Guard);
	printf(" 0\n");
	for (f = 1; f <= frames; ++f) {
		int done;

		trace_frame = f;
		pop_render_debug = (f == frames && frame_out != NULL);
		if (getenv("POP_TRACE_BLITS"))
			fprintf(stderr, "== frame %d\n", f);
		// POP_SEED_FOLLOW=1: each frame starts from the recording's seed
		// before it, so a fade that ends a frame apart (its steps follow
		// the clocks' phase) does not put every later random pick -- the
		// stars, the torches -- off the recording's
		// (POP_SEED_FOLLOW=N: from row f - 1 + N - 1, for a compare that
		// pairs host frame f with the recording's f + N - 1)
		if (f > 1 && f - 1 < nplaying && getenv("POP_SEED_FOLLOW")) {
			int r = f - 1 + atoi(getenv("POP_SEED_FOLLOW")) - 1;

			if (r >= 1)
				rng_seed = seed_at[r < nplaying ? r : nplaying - 1];
		}
		done = pop_cutscene_frame();
		row(f);
		if (done) {
			printf("done at %d\n", f);
			break;
		}
	}
	if (frame_out)
		dump_frame();
	return 0;
}

int Trace(int level, int frames, const char *keyfile, const char *seed, const char *playing, const char *out)
{
	int f;

	frame_out = out;

	if (playing)
		load_playing(playing);

	if (keyfile && !load_keys(keyfile))
		return 1;
	if (!pophost_load_blob())
		return 1;
	rng_seeded = 1;
	cheats = 1;                                 // "prince improved N", as the recordings run
	{
		extern int pop_blit_debug;
		const char *b = getenv("POP_TRACE_BLITS");

		pop_blit_debug = b != NULL && *b != '0';
	}
	pop_cutscene_skip = 1;                      // the recordings begin after the cutscene
	start_level_arg = level;
	pop_game_new(level);
	if (seed) {
		// The recording's seed is the one the first frame starts with;
		// the level's start drew before that (the torches, potions and
		// swords of the first room). Count the start's draws and step the
		// generator back that far, so the start draws what the original
		// drew, then start again.
		uint32_t want = (uint32_t) strtoul(seed, NULL, 16);
		uint32_t n = rng_draws, s = want;

		while (n-- > 0)
			s = (s - 2531011u) * 3115528533u;   // the inverse of 214013 modulo 2^32
		rng_seed = s;
		pop_game_new(level);
		if (rng_seed != want)
			fprintf(stderr, "seed after the start %08x, wanted %08x\n", rng_seed, want);
	}
	// POP_LAST_CREAK=N: the last creak ([6174]) the level starts with. A game
	// played from level 1 carries it over from the level before (1000:9852
	// redraws a creak that repeats it), so a level reached in one sitting
	// draws differently from the same level started alone.
	if (getenv("POP_LAST_CREAK"))
		last_creak = (int16_t) atoi(getenv("POP_LAST_CREAK"));
	printf("start %08x ", rng_seed);
	hex16((const uint8_t *) &Kid);
	printf(" ");
	hex16((const uint8_t *) &Guard);
	printf(" %d\n", drawn_room);
	if (getenv("POP_TRACE_DUR")) {
		use_durations = 1;
		if (getenv("POP_TRACE_WORK_MS"))
			work_ms = atoi(getenv("POP_TRACE_WORK_MS"));
	}
	for (f = 1; f <= frames; ++f) {
		int e;

		trace_frame = f;
		pop_render_debug = (f == frames && frame_out != NULL);
		// 1000:5176: the frame's period, from the sword's state at its start
		clock_ticks += Kid.sword == 2 ? 6u : 5u;
		if (getenv("POP_TRACE_BLITS"))
			fprintf(stderr, "== frame %d\n", f);
		pop_level_frame();
		e = pop_level_exit();
		if (e == 1) {
			// The level restarts. The recording's sample for this frame
			// already shows the reloaded level (the loop leaves without
			// its spin and the reload runs at once), and the opening wait
			// is one more countdown: two rows of the fresh state.
			pop_level_begin(current_level);
			row(f);
			++f;
			row(f);
			continue;
		}
		if (e == 2) {
			// The next level, as the restart above: the recording's sample
			// for this frame already shows it loaded (the cutscene skipped,
			// as the recordings begin after it).
			pop_level_begin(next_level);
			row(f);
			printf("exit at %d: next level %d\n", f, next_level);
			break;
		}
		row(f);
	}
	if (frame_out)
		dump_frame();
	return 0;
}
