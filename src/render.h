#ifndef RENDER_H
#define RENDER_H

#include "game.h"

void render_init(void);
void render_frame(const Game *g);
void render_shutdown(void);

#endif
