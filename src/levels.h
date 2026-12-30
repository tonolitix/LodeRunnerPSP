#ifndef LEVELS_H
#define LEVELS_H

#include <stdint.h>

#define COLS 28
#define ROWS 16
#define LEVEL_COUNT 100
#define MAX_ENEMIES 5

enum {
    T_EMPTY = 0, T_BRICK = 1, T_SOLID = 2, T_LADDER = 3, T_BEAM = 4,
    T_PHANTOM = 5, T_GOLD = 6, T_BURIED = 7, T_EXIT = 8
};

typedef struct {
    uint8_t tile[ROWS][COLS];
    int spawn_c, spawn_r;
    int enemy_count;
    int enemy_c[MAX_ENEMIES], enemy_r[MAX_ENEMIES];
} Level;

void level_build(int number, Level *out);   /* number: 1..LEVEL_COUNT */
int  level_validate(const Level *l);        /* 1 = all gold and the exit are reachable */
int  level_lives(int number);

#endif
