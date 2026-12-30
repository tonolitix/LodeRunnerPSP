#ifndef LEVELS_H
#define LEVELS_H

#include "game.h"

void levels_init(void);              /* must be called once at program start */
void levels_get(int index, Level *out);

#endif
