#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <pspkernel.h>
#include <pspctrl.h>
#include <pspiofilemgr.h>
#include "game.h"

#define SAVE_DIR  "ms0:/PSP/GAME/LodeRunnerPSP"
#define SAVE_PATH SAVE_DIR "/save.dat"

#define PLAYER_SPEED   1.2f
#define ENEMY_SPEED    0.9f
#define GRAVITY        0.35f
#define MAX_FALL_SPEED 4.0f
#define CLIMB_SPEED    1.0f

static int tile_at(Game *g, int cx, int cy) {
    if (cx < 0 || cx >= GRID_COLS || cy < 0 || cy >= GRID_ROWS) return TILE_SOLID;
    return g->grid[cy][cx];
}

static void set_tile(Game *g, int cx, int cy, int t) {
    if (cx < 0 || cx >= GRID_COLS || cy < 0 || cy >= GRID_ROWS) return;
    g->grid[cy][cx] = (char)t;
}

static int is_solid_ground(int t) {
    /* tiles an entity can stand on (not fall through) */
    return (t == TILE_BRICK || t == TILE_SOLID || t == TILE_LADDER ||
            t == TILE_GOLD_BURIED || t == TILE_EXIT_LADDER);
}

static int is_climbable(int t) {
    return (t == TILE_LADDER || t == TILE_EXIT_LADDER);
}

static int cell_x(float px) { return (int)(px / TILE_SIZE); }
static int cell_y(float py) { return (int)(py / TILE_SIZE); }

/* ---------- Save / Load ---------- */

void game_load_record(Game *g) {
    g->record_level = 0;
    SceUID fd = sceIoOpen(SAVE_PATH, PSP_O_RDONLY, 0777);
    if (fd < 0) return;
    int rec = 0;
    if (sceIoRead(fd, &rec, sizeof(rec)) == (int)sizeof(rec)) {
        if (rec >= 0 && rec < TOTAL_LEVELS) g->record_level = rec;
    }
    sceIoClose(fd);
}

void game_save_record(Game *g) {
    sceIoMkdir(SAVE_DIR, 0777);
    SceUID fd = sceIoOpen(SAVE_PATH, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (fd < 0) return;
    sceIoWrite(fd, &g->record_level, sizeof(g->record_level));
    sceIoClose(fd);
}

/* ---------- Setup ---------- */

void game_init(Game *g) {
    memset(g, 0, sizeof(*g));
    g->state = STATE_MENU;
    g->current_level = 0;
    game_load_record(g);
}

static void spawn_entity(Entity *e, int gx, int gy) {
    memset(e, 0, sizeof(*e));
    e->x = (float)(gx * TILE_SIZE);
    e->y = (float)(gy * TILE_SIZE);
    e->facing = 1;
    e->alive = 1;
    e->pit_hole_idx = -1;
}

void game_start_level(Game *g, int level_index) {
    if (level_index < 0) level_index = 0;
    if (level_index >= TOTAL_LEVELS) level_index = TOTAL_LEVELS - 1;

    Level lvl;
    levels_get(level_index, &lvl);

    g->current_level = level_index;
    g->ticks = 0;
    g->num_holes = 0;
    g->exit_open = 0;
    g->gold_total = 0;
    g->gold_collected = 0;

    for (int y = 0; y < GRID_ROWS; y++) {
        for (int x = 0; x < GRID_COLS; x++) {
            int t = lvl.rows[y][x] - '0';
            g->grid[y][x] = (char)t;
            if (t == TILE_GOLD || t == TILE_GOLD_BURIED) g->gold_total++;
        }
    }

    spawn_entity(&g->player, lvl.player_start_x, lvl.player_start_y);

    g->num_enemies = lvl.num_enemies;
    for (int i = 0; i < g->num_enemies; i++) {
        spawn_entity(&g->enemies[i], lvl.enemy_start_x[i], lvl.enemy_start_y[i]);
    }

    for (int i = 0; i < MAX_DIGHOLES; i++) {
        g->holes[i].timer = -1;
        g->holes[i].trapped_enemy = -1;
    }

    g->state = STATE_PLAYING;
}

/* ---------- Dig holes ---------- */

static DigHole *find_hole_at(Game *g, int cx, int cy) {
    for (int i = 0; i < g->num_holes; i++) {
        if (g->holes[i].timer >= 0 && g->holes[i].x == cx && g->holes[i].y == cy)
            return &g->holes[i];
    }
    return NULL;
}

static void dig_tile(Game *g, int cx, int cy) {
    if (cx < 0 || cx >= GRID_COLS || cy < 0 || cy >= GRID_ROWS) return;
    if (g->grid[cy][cx] != TILE_BRICK) return;
    if (find_hole_at(g, cx, cy)) return;

    int idx = -1;
    for (int i = 0; i < MAX_DIGHOLES; i++) {
        if (g->holes[i].timer < 0) { idx = i; break; }
    }
    if (idx < 0) return;

    g->holes[idx].x = cx;
    g->holes[idx].y = cy;
    g->holes[idx].timer = DIG_REGEN_TICKS;
    g->holes[idx].orig_tile = TILE_BRICK;
    g->holes[idx].trapped_enemy = -1;
    if (idx >= g->num_holes) g->num_holes = idx + 1;

    set_tile(g, cx, cy, TILE_EMPTY);
}

/* returns 1 if level should restart because player got trapped in regen */
static int update_holes(Game *g) {
    int player_cx = cell_x(g->player.x + TILE_SIZE / 2);
    int player_cy = cell_y(g->player.y + TILE_SIZE / 2);

    for (int i = 0; i < g->num_holes; i++) {
        DigHole *h = &g->holes[i];
        if (h->timer < 0) continue;
        h->timer--;
        if (h->timer <= 0) {
            /* regen: check for trapped occupants first */
            int player_inside = (player_cx == h->x && player_cy == h->y && g->player.in_pit);
            int enemy_inside_idx = -1;
            for (int e = 0; e < g->num_enemies; e++) {
                if (g->enemies[e].alive && g->enemies[e].in_pit &&
                    g->enemies[e].pit_hole_idx == i) {
                    enemy_inside_idx = e;
                    break;
                }
            }
            set_tile(g, h->x, h->y, TILE_BRICK);
            h->timer = -1;

            if (player_inside) {
                return 1; /* restart level */
            }
            if (enemy_inside_idx >= 0) {
                Entity *en = &g->enemies[enemy_inside_idx];
                /* enemy dies, respawns at top of level */
                int rx = 1, ry = 1;
                /* find first empty-ish cell near top row */
                for (int yy = 0; yy < GRID_ROWS; yy++) {
                    int found = 0;
                    for (int xx = 0; xx < GRID_COLS; xx++) {
                        if (g->grid[yy][xx] == TILE_EMPTY ||
                            g->grid[yy][xx] == TILE_LADDER) {
                            rx = xx; ry = yy; found = 1; break;
                        }
                    }
                    if (found) break;
                }
                spawn_entity(en, rx, ry);
            }
        }
    }
    return 0;
}

/* ---------- Physics helper ---------- */

static int standing_on_ground(Game *g, Entity *e) {
    int cx = cell_x(e->x + TILE_SIZE / 2);
    int cy_below = cell_y(e->y + TILE_SIZE); /* cell just below feet */
    int t_below = tile_at(g, cx, cy_below);
    int cy_here = cell_y(e->y);
    int t_here = tile_at(g, cx, cy_here);

    if (is_climbable(t_here) || tile_at(g, cx, cy_here) == TILE_POLE) return 1;
    if (t_below == TILE_PHANTOM) return 0; /* falls through */
    return is_solid_ground(t_below) || t_below == TILE_GOLD || t_below == TILE_GOLD_BURIED;
}

static int on_pole(Game *g, Entity *e) {
    int cx = cell_x(e->x + TILE_SIZE / 2);
    int cy = cell_y(e->y);
    return tile_at(g, cx, cy) == TILE_POLE;
}

static int on_ladder(Game *g, Entity *e) {
    int cx = cell_x(e->x + TILE_SIZE / 2);
    int cy = cell_y(e->y + TILE_SIZE / 2);
    return is_climbable(tile_at(g, cx, cy));
}

/* collect gold at entity's current cell; respects phantom-block fall rule */
static void try_collect_gold(Game *g, Entity *e, int is_player) {
    int cx = cell_x(e->x + TILE_SIZE / 2);
    int cy = cell_y(e->y + TILE_SIZE / 2);
    int t = tile_at(g, cx, cy);
    if (t != TILE_GOLD) return;

    int below = tile_at(g, cx, cy + 1);
    if (below == TILE_PHANTOM) {
        /* must be falling onto it from above */
        if (!(e->is_falling && e->vy > 0)) return;
    }

    set_tile(g, cx, cy, TILE_EMPTY);
    if (is_player) {
        g->gold_collected++;
    } else {
        e->carrying_gold = 1;
    }

    if (g->gold_collected >= g->gold_total) {
        g->exit_open = 1;
        for (int y = 0; y < GRID_ROWS; y++)
            for (int x = 0; x < GRID_COLS; x++)
                if (g->grid[y][x] == TILE_EXIT_LADDER) {
                    /* already marked as exit ladder tile, becomes walkable via is_climbable */
                }
    }
}

/* drop carried gold when enemy falls into a pit */
static void enemy_drop_gold_if_trapped(Game *g, Entity *e) {
    if (e->carrying_gold && e->in_pit) {
        int cx = cell_x(e->x + TILE_SIZE / 2);
        int cy = cell_y(e->y + TILE_SIZE / 2);
        if (tile_at(g, cx, cy) == TILE_EMPTY) {
            set_tile(g, cx, cy, TILE_GOLD);
            g->gold_total++; /* re-counted, keeps exit condition consistent */
        }
        e->carrying_gold = 0;
    }
}

/* ---------- Player update ---------- */

static void update_player(Game *g, unsigned int buttons, unsigned int pressed) {
    Entity *p = &g->player;
    if (!p->alive) return;

    if (p->in_pit) {
        /* can still move within pit minimally but essentially stuck; player cannot escape pit here
           (only enemies climb out after timer). To keep game winnable we don't trap player long-term:
           pit only occurs if player stood on a dug hole tile before brick regen, handled in update_holes. */
        p->anim = ANIM_FALL;
        return;
    }

    int moving_x = 0;
    p->on_ladder = on_ladder(g, p);
    p->on_pole = on_pole(g, p);

    if (buttons & PSP_CTRL_LEFT) {
        p->vx = -PLAYER_SPEED;
        p->facing = -1;
        moving_x = 1;
    } else if (buttons & PSP_CTRL_RIGHT) {
        p->vx = PLAYER_SPEED;
        p->facing = 1;
        moving_x = 1;
    } else {
        p->vx = 0;
    }

    int grounded = standing_on_ground(g, p);

    if (p->on_ladder) {
        if (buttons & PSP_CTRL_UP) {
            p->vy = -CLIMB_SPEED;
            p->anim = ANIM_CLIMB;
        } else if (buttons & PSP_CTRL_DOWN) {
            p->vy = CLIMB_SPEED;
            p->anim = ANIM_CLIMB;
        } else {
            p->vy = 0;
            if (moving_x) p->anim = ANIM_RUN; else p->anim = ANIM_IDLE;
        }
        p->is_falling = 0;
    } else if (p->on_pole) {
        p->vy = 0;
        if (buttons & PSP_CTRL_DOWN) {
            p->vy = GRAVITY; /* drop off pole */
            p->on_pole = 0;
        } else {
            if (moving_x) p->anim = ANIM_RUN; else p->anim = ANIM_IDLE;
        }
        p->is_falling = 0;
    } else if (grounded) {
        p->vy = 0;
        p->is_falling = 0;
        /* DOWN to drop through ladder-top / ledge edge */
        if ((pressed & PSP_CTRL_DOWN)) {
            int cx = cell_x(p->x + TILE_SIZE / 2);
            int cy = cell_y(p->y + TILE_SIZE);
            int t_below = tile_at(g, cx, cy);
            if (t_below == TILE_EMPTY || is_climbable(tile_at(g, cx, cell_y(p->y)))) {
                p->is_falling = 1;
                p->vy = GRAVITY;
            }
        }
        if (moving_x) p->anim = ANIM_RUN; else p->anim = ANIM_IDLE;
    } else {
        /* falling */
        p->vy += GRAVITY;
        if (p->vy > MAX_FALL_SPEED) p->vy = MAX_FALL_SPEED;
        p->is_falling = 1;
        p->anim = ANIM_FALL;
    }

    if (pressed & PSP_CTRL_TRIANGLE) {
        int dx = p->facing;
        int cx = cell_x(p->x + TILE_SIZE / 2) + dx;
        int cy = cell_y(p->y + TILE_SIZE / 2) + 1;
        dig_tile(g, cx, cy);
        p->anim = ANIM_DIG;
    }

    /* integrate position with simple per-axis collision against field bounds */
    float nx = p->x + p->vx;
    float ny = p->y + p->vy;

    if (nx < 0) nx = 0;
    if (nx > (GRID_COLS - 1) * TILE_SIZE) nx = (GRID_COLS - 1) * TILE_SIZE;
    if (ny < 0) ny = 0;
    if (ny > (GRID_ROWS - 1) * TILE_SIZE) ny = (GRID_ROWS - 1) * TILE_SIZE;

    p->x = nx;
    p->y = ny;

    try_collect_gold(g, p, 1);

    /* check falling into dig hole -> in_pit */
    int cx = cell_x(p->x + TILE_SIZE / 2);
    int cy = cell_y(p->y + TILE_SIZE / 2);
    DigHole *h = find_hole_at(g, cx, cy);
    if (h && p->is_falling) {
        p->in_pit = 1;
    } else if (!h) {
        p->in_pit = 0;
    }

    /* exit check */
    if (g->exit_open && is_climbable(tile_at(g, cx, cy)) &&
        tile_at(g, cx, cy) == TILE_EXIT_LADDER && cy == 0) {
        g->state = STATE_LEVEL_COMPLETE;
        if (g->current_level > g->record_level) {
            g->record_level = g->current_level;
            game_save_record(g);
        }
    }
}

/* ---------- Enemy AI ---------- */

static void update_enemy(Game *g, Entity *e, int idx) {
    if (!e->alive) return;

    if (e->in_pit) {
        e->pit_timer--;
        e->anim = ANIM_FALL;
        if (e->pit_timer <= 0) {
            /* climb out to a free adjacent cell above */
            int cx = cell_x(e->x + TILE_SIZE / 2);
            int cy = cell_y(e->y + TILE_SIZE / 2);
            if (tile_at(g, cx, cy - 1) == TILE_EMPTY) {
                e->y -= TILE_SIZE;
                e->in_pit = 0;
                e->pit_hole_idx = -1;
            } else {
                e->pit_timer = 30; /* retry shortly */
            }
        }
        return;
    }

    Entity *p = &g->player;
    int ex = cell_x(e->x + TILE_SIZE / 2);
    int ey = cell_y(e->y + TILE_SIZE / 2);
    int px = cell_x(p->x + TILE_SIZE / 2);
    int py = cell_y(p->y + TILE_SIZE / 2);

    int grounded = standing_on_ground(g, e);
    int ladder_here = on_ladder(g, e);
    int pole_here = on_pole(g, e);

    e->vx = 0;

    if (ladder_here && ey != py) {
        e->vy = (py < ey) ? -CLIMB_SPEED : CLIMB_SPEED;
        e->anim = ANIM_CLIMB;
    } else if (pole_here) {
        e->vy = 0;
        if (ex < px) { e->vx = ENEMY_SPEED; e->facing = 1; }
        else if (ex > px) { e->vx = -ENEMY_SPEED; e->facing = -1; }
        e->anim = ANIM_RUN;
    } else if (grounded) {
        e->vy = 0;
        if (ex < px) { e->vx = ENEMY_SPEED; e->facing = 1; }
        else if (ex > px) { e->vx = -ENEMY_SPEED; e->facing = -1; }
        e->is_falling = 0;
        e->anim = (e->vx != 0) ? ANIM_RUN : ANIM_IDLE;
    } else {
        e->vy += GRAVITY;
        if (e->vy > MAX_FALL_SPEED) e->vy = MAX_FALL_SPEED;
        e->is_falling = 1;
        e->anim = ANIM_FALL;
    }

    float nx = e->x + e->vx;
    float ny = e->y + e->vy;
    if (nx < 0) nx = 0;
    if (nx > (GRID_COLS - 1) * TILE_SIZE) nx = (GRID_COLS - 1) * TILE_SIZE;
    if (ny < 0) ny = 0;
    if (ny > (GRID_ROWS - 1) * TILE_SIZE) ny = (GRID_ROWS - 1) * TILE_SIZE;
    e->x = nx;
    e->y = ny;

    try_collect_gold(g, e, 0);

    int cx = cell_x(e->x + TILE_SIZE / 2);
    int cy = cell_y(e->y + TILE_SIZE / 2);
    DigHole *h = find_hole_at(g, cx, cy);
    if (h && e->is_falling) {
        e->in_pit = 1;
        e->pit_timer = ENEMY_ESCAPE_TICKS;
        e->pit_hole_idx = (int)(h - g->holes);
        enemy_drop_gold_if_trapped(g, e);
    }
}

/* ---------- Collision between player and enemies ---------- */

static int enemy_in_any_pit_at(Game *g, int ex, int ey, int *who) {
    for (int i = 0; i < g->num_enemies; i++) {
        Entity *e = &g->enemies[i];
        if (e->alive && e->in_pit &&
            cell_x(e->x + TILE_SIZE / 2) == ex && cell_y(e->y + TILE_SIZE / 2) == ey) {
            if (who) *who = i;
            return 1;
        }
    }
    return 0;
}

static void check_player_enemy_collision(Game *g) {
    Entity *p = &g->player;
    int px = cell_x(p->x + TILE_SIZE / 2);
    int py = cell_y(p->y + TILE_SIZE / 2);

    for (int i = 0; i < g->num_enemies; i++) {
        Entity *e = &g->enemies[i];
        if (!e->alive) continue;
        int ex = cell_x(e->x + TILE_SIZE / 2);
        int ey = cell_y(e->y + TILE_SIZE / 2);

        if (ex == px && ey == py) {
            if (e->in_pit) {
                /* player runs over trapped enemy's head: allowed, no death */
                continue;
            }
            /* touch -> restart level */
            game_start_level(g, g->current_level);
            return;
        }
    }
}

/* ---------- Public update ---------- */

void game_update(Game *g, unsigned int buttons, unsigned int pressed) {
    switch (g->state) {
        case STATE_MENU:
            if (pressed & PSP_CTRL_CROSS) {
                game_start_level(g, g->record_level);
            }
            return;

        case STATE_PAUSED:
            if (pressed & PSP_CTRL_UP) g->pause_sel = (g->pause_sel + 2) % 3;
            if (pressed & PSP_CTRL_DOWN) g->pause_sel = (g->pause_sel + 1) % 3;
            if (pressed & PSP_CTRL_CROSS) {
                if (g->pause_sel == 0) g->state = STATE_PLAYING;
                else if (g->pause_sel == 1) game_start_level(g, g->current_level);
                else { g->state = STATE_MENU; }
            }
            if (pressed & PSP_CTRL_START) g->state = STATE_PLAYING;
            return;

        case STATE_LEVEL_COMPLETE:
            if (pressed & PSP_CTRL_CROSS) {
                if (g->current_level + 1 < TOTAL_LEVELS)
                    game_start_level(g, g->current_level + 1);
                else
                    g->state = STATE_MENU;
            }
            return;

        case STATE_GAME_OVER:
            if (pressed & PSP_CTRL_CROSS) g->state = STATE_MENU;
            return;

        case STATE_PLAYING:
            if (pressed & PSP_CTRL_START) {
                g->state = STATE_PAUSED;
                g->pause_sel = 0;
                return;
            }
            break;
    }

    g->ticks++;

    update_player(g, buttons, pressed);
    for (int i = 0; i < g->num_enemies; i++) update_enemy(g, &g->enemies[i], i);

    if (update_holes(g)) {
        /* player trapped in regenerating hole */
        game_start_level(g, g->current_level);
        return;
    }

    check_player_enemy_collision(g);
}
