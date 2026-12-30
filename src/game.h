#ifndef GAME_H
#define GAME_H

#include <stdint.h>

#define SCREEN_W        480
#define SCREEN_H        272
#define TILE_SIZE       16
#define GRID_COLS       28
#define GRID_ROWS       16
#define FIELD_W         (GRID_COLS * TILE_SIZE)   /* 448 */
#define FIELD_H         (GRID_ROWS * TILE_SIZE)    /* 256 */
#define FIELD_X         ((SCREEN_W - FIELD_W) / 2) /* 16 */
#define FIELD_Y         ((SCREEN_H - FIELD_H) / 2 + 8) /* leave room for HUD bar */

#define TOPBAR_H        16

#define TILE_EMPTY        0
#define TILE_BRICK        1
#define TILE_SOLID         2
#define TILE_LADDER        3
#define TILE_POLE          4
#define TILE_PHANTOM       5
#define TILE_GOLD          6
#define TILE_GOLD_BURIED   7
#define TILE_EXIT_LADDER   8

#define DIG_REGEN_TICKS    270   /* 4.5s at 60fps */
#define ENEMY_ESCAPE_TICKS 150   /* 2.5s at 60fps */

#define MAX_ENEMIES        8
#define MAX_DIGHOLES       64
#define TOTAL_LEVELS       100

typedef struct {
    int x, y;            /* grid cell of dig */
    int timer;           /* ticks remaining until regen, -1 if inactive */
    int orig_tile;       /* tile type before dig (always TILE_BRICK) */
    int trapped_enemy;   /* index of enemy trapped here, -1 if none */
} DigHole;

typedef enum {
    ANIM_IDLE = 0,
    ANIM_RUN,
    ANIM_CLIMB,
    ANIM_FALL,
    ANIM_DIG
} AnimState;

typedef struct {
    float x, y;        /* pixel position, top-left of sprite, within field space */
    float vx, vy;
    int facing;        /* -1 left, +1 right */
    int on_ladder;
    int on_pole;
    int is_falling;
    int carrying_gold;  /* for enemies: 1 if holding a gold piece */
    AnimState anim;
    int anim_timer;
    int anim_frame;
    int alive;
    int in_pit;         /* trapped in a dig hole */
    int pit_timer;
    int pit_hole_idx;
} Entity;

typedef struct {
    char rows[GRID_ROWS][GRID_COLS + 1]; /* +1 for NUL */
    int num_enemies;
    int enemy_start_x[MAX_ENEMIES];
    int enemy_start_y[MAX_ENEMIES];
    int player_start_x;
    int player_start_y;
} Level;

typedef enum {
    STATE_MENU = 0,
    STATE_PLAYING,
    STATE_PAUSED,
    STATE_LEVEL_COMPLETE,
    STATE_GAME_OVER
} GameState;

typedef struct {
    GameState state;
    int current_level;     /* 0-indexed */
    int record_level;       /* highest level index reached (0-indexed), persisted */
    int gold_total;
    int gold_collected;
    int ticks;
    int pause_sel;          /* 0=resume,1=restart,2=menu */
    char grid[GRID_ROWS][GRID_COLS];
    Entity player;
    Entity enemies[MAX_ENEMIES];
    int num_enemies;
    DigHole holes[MAX_DIGHOLES];
    int num_holes;
    int exit_open;
} Game;

/* game.c */
void game_init(Game *g);
void game_start_level(Game *g, int level_index);
void game_update(Game *g, unsigned int pad_buttons, unsigned int pad_pressed);
void game_load_record(Game *g);
void game_save_record(Game *g);

/* levels.c */
void levels_init(void);
void levels_get(int index, Level *out);

/* render.c */
void render_init(void);
void render_frame(Game *g);
void render_term(void);

#endif /* GAME_H */
