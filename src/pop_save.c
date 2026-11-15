// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// See pop_save.h.
//

#include <string.h>

#include "pop_save.h"
#include "pop_vars.h"
#include "pop_kid.h"
#include "pop_text.h"
#include "pop_draw.h"
#include "pop_tables.h"

int16_t pop_hof_count;
pop_hof_entry_t pop_hof[POP_HOF_MAX];

static void put16(uint8_t *p, int v)
{
	p[0] = (uint8_t) v;
	p[1] = (uint8_t) (v >> 8);
}

static int16_t get16(const uint8_t *p)
{
	return (int16_t) (p[0] | (p[1] << 8));
}

// 1000:1F13: PRINCE.SAV is written as [516E], [5172], [10B0], [4806];
// then "GAME SAVED" (or "UNABLE TO SAVE GAME") for 0x18 frames.
void save_game_1f13(void)
{
	uint8_t rec[POP_SAVE_BYTES];

	put16(rec + 0, remaining_minutes);
	put16(rec + 2, remaining_frames);
	put16(rec + 4, current_level);
	put16(rec + 6, flag_4806);
	pop_storage_write(0, rec, POP_SAVE_BYTES);
	text_show_c758(0xBA2, 0);
	text_frames2 = 0x18;
}

// 1000:1FF3: the four words back into [516E], [5172], [44B2] and [4806];
// with the quiz pending ([12E] > 0) it moves to the loaded level; [44AE]
// = 1: the game keeps its time.
int load_game(void)
{
	uint8_t rec[POP_SAVE_BYTES];

	if (!pop_storage_read(0, rec, POP_SAVE_BYTES))
		return 0;
	remaining_minutes = get16(rec + 0);
	remaining_frames = get16(rec + 2);
	start_level_arg = get16(rec + 4);
	flag_4806 = get16(rec + 6);
	if (quiz_after_level_12e > 0)
		quiz_after_level_12e = start_level_arg;
	loaded_game_44ae = 1;
	return 1;
}

// The port's pause screen (DIFFERENCES.md "Save file"): the level the
// saved game starts on, 0 when there is none.
int pop_saved_level(void)
{
	uint8_t rec[POP_SAVE_BYTES];
	int level;

	if (!pop_storage_read(0, rec, POP_SAVE_BYTES))
		return 0;
	level = get16(rec + 4);
	return level >= 1 && level <= 14 ? level : 0;
}

// 1000:38DB: [4258] then the six entries from PRINCE.HOF; none without it.
void pop_hof_load(void)
{
	uint8_t buf[POP_HOF_BYTES];
	int i;

	pop_hof_count = 0;
	memset(pop_hof, 0, sizeof pop_hof);
	if (!pop_storage_read(1, buf, POP_HOF_BYTES))
		return;
	pop_hof_count = get16(buf);
	if (pop_hof_count < 0 || pop_hof_count > POP_HOF_MAX)
		pop_hof_count = 0;
	for (i = 0; i < POP_HOF_MAX; ++i) {
		const uint8_t *e = buf + 2 + i * POP_HOF_ENTRY;

		memcpy(pop_hof[i].name, e, POP_HOF_NAME);
		pop_hof[i].name[POP_HOF_NAME - 1] = 0;
		pop_hof[i].minutes = get16(e + 0x19);
		pop_hof[i].frames = get16(e + 0x1B);
	}
}

// 1000:3886
void pop_hof_store(void)
{
	uint8_t buf[POP_HOF_BYTES];
	int i;

	memset(buf, 0, sizeof buf);
	put16(buf, pop_hof_count);
	for (i = 0; i < POP_HOF_MAX; ++i) {
		uint8_t *e = buf + 2 + i * POP_HOF_ENTRY;

		memcpy(e, pop_hof[i].name, POP_HOF_NAME);
		put16(e + 0x19, pop_hof[i].minutes);
		put16(e + 0x1B, pop_hof[i].frames);
	}
	pop_storage_write(1, buf, POP_HOF_BYTES);
}

// 1000:333A: the first entry with less time left than [516E]:[5172]
// (or none: the count), a rank when below 6.
int pop_hof_rank(void)
{
	int i;

	for (i = 0; i < pop_hof_count; ++i) {
		if (pop_hof[i].minutes < remaining_minutes
		    || (pop_hof[i].minutes == remaining_minutes
		        && (uint16_t) pop_hof[i].frames < (uint16_t) remaining_frames))
			break;
	}
	return i;
}

void pop_hof_insert(int rank)
{
	int k;

	for (k = POP_HOF_MAX - 1; k >= rank + 1; --k)
		pop_hof[k] = pop_hof[k - 1];
	pop_hof[rank].name[0] = 0;
	pop_hof[rank].minutes = remaining_minutes;
	pop_hof[rank].frames = remaining_frames;
	if (pop_hof_count < POP_HOF_MAX)
		++pop_hof_count;
}

// DS:0F2F "%d:%02d" with (minutes - 1, frames / 12): the time left as
// m:ss (a minute is 719 frames, 1000:3803).
void pop_hof_time(char *out, int minutes, int frames)
{
	int m = minutes - 1, s = frames / 12, i = 0;
	char d[8];
	int n = 0;

	if (m < 0) {
		out[i++] = '-';
		m = -m;
	}
	do {
		d[n++] = (char) ('0' + m % 10);
		m /= 10;
	} while (m);
	while (n)
		out[i++] = d[--n];
	out[i++] = ':';
	out[i++] = (char) ('0' + (s / 10) % 10);
	out[i++] = (char) ('0' + s % 10);
	out[i] = 0;
}

// 1000:3932: the text in the rect DS:0EA4 + 8 rank (top, left, bottom,
// right), first in colour 0 one pixel right and down (1CC8:3A41), then
// in 0xB7 (bank 11's 7 on VGA); `halign` -1 the name at the left, 1 the
// time at the right.
static void hof_text(int rank, const char *s, int halign)
{
	const int16_t *r = &pop_hof_rects[rank * 4];

	pop_text_colour(0);
	pop_text_draw(s, r[1] + 1, r[0] + 1, r[3] + 1, r[2] + 1, 0, halign);
	pop_text_colour(0xB7);
	pop_text_draw(s, r[1], r[0], r[3], r[2], 0, halign);
	pop_text_colour(0xF);
}

void pop_hof_name_draw(int rank, const char *name)
{
	hof_text(rank, name, -1);
}

// 1000:3803
void pop_hof_draw(void)
{
	int i;
	char t[16];

	for (i = 0; i < pop_hof_count; ++i) {
		pop_hof_time(t, pop_hof[i].minutes, pop_hof[i].frames);
		hof_text(i, pop_hof[i].name, -1);
		hof_text(i, t, 1);
	}
}
