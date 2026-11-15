// Prince of Persia for the Casio Loopy
// Copyright (C) 2026 Derek Quenneville
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The scenes the platform layer can run. Each returns when it is done
// (none does yet: the gallery loops for ever).
//

#ifndef LP_SCENE_H
#define LP_SCENE_H

#ifndef LP_LEVEL
#define LP_LEVEL 1
#endif

int LP_SceneGallery(void);
int LP_SceneGame(void);                 // LEVEL=0: the title, its demo, then the game
void LP_SceneGameShow(void);            // the game's frame published now (the pause holds inside a frame)
extern int lp_load_requested;           // the pause screen loaded the saved game: start it (lp_game_input.c)
int LP_SceneBringup(void);

#endif
