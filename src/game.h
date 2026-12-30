#ifndef GAME_H
#define GAME_H

#include <stdint.h>
#include "levels.h"

#define TILE 16
#define FIELD_MAX_X ((COLS - 1) * TILE)   /* 432 */
#define FIELD_MAX_Y ((ROWS - 1) * TILE)   /* 240 */
#define HOLE_TIME 4.5f
#define TRAP_TIME 2.5f
#define DIG_TIME 0.22f

/* Set to 0 to make PLAY always start from level 1. */
#define START_FROM_RECORD 1

typedef struct {
    float x, y;              /* top-left corner of the 16x16 sprite, field space */
    int facing;              /* -1 left, +1 right */
    int is_falling, is_hanging, on_ladder;
    float vy;
    int fall_from;           /* row where the current fall started */
    float grace;             /* no re-grab of the released beam */
    int grace_row;
    float anim;
} Actor;

enum { EN_WALK, EN_TRAPPED, EN_CLIMB_OUT };

typedef struct {
    Actor a;
    int state;
    float trap_t;
    int hole_c, hole_r, out_dir;
    int carry;
    float carry_t, pickup_cd;
    float pause, think;
    float blocked_t, yield_t;
    int yield_dx, yield_dy;
    int last_c, last_r, next_c, next_r;
    int avoid_cell;
    float avoid_t;
    uint8_t route[ROWS * COLS];
} Enemy;

enum { ST_MENU, ST_PLAY, ST_PAUSE, ST_CAUGHT, ST_CLEAR, ST_OVER };

typedef struct {
    int up, down, left, right;                      /* held */
    int hit_up, hit_down, hit_cross, hit_triangle, hit_start;  /* pressed now */
} Pad;

typedef struct {
    int state, level, lives, record, record_dirty, pause_sel;
    float timer;
    Level lv;
    uint8_t tile[ROWS][COLS];
    float hole[ROWS][COLS];  /* > 0: brick is dug, seconds until it returns */
    Actor player;
    float dig_t;
    int enemy_count;
    Enemy enemy[MAX_ENEMIES];
    int gold_left, exit_open;
    uint32_t rng;
} Game;

void game_init(Game *g, int record);
void game_start_level(Game *g, int level, int reset_lives);
void game_update(Game *g, const Pad *pad, float dt);

#endif
