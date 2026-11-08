// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Routines the transliteration has reached but not carried yet, by the
// address they stand for. Each stub in pop_todo.c records the first hit
// (host) so a replay that runs into one is reported, not silently wrong.
// tools/coverage.py ignores this file. The list is empty since
// quiz_potion_taken (1000:69B6's level-15 branch) went; pop_fatal stays.
//

#ifndef POP_TODO_H
#define POP_TODO_H

#include <stdint.h>

void pop_todo_hit(const char *what);
void pop_fatal(const char *what);

#endif
