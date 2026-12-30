#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "audio.h"

#define NODES (ROWS * COLS)
#define PLAYER_RUN 72.0f
#define PLAYER_CLIMB 64.0f
#define FALL_SPEED 100.0f
#define INF 1000000

static int sgn(float v) { return v > 0.01f ? 1 : v < -0.01f ? -1 : 0; }
static int cell_c(const Actor *a) { return (int)((a->x + 8.0f) / TILE); }
static int cell_r(const Actor *a) { return (int)((a->y + 8.0f) / TILE); }
static int inside(int c, int r) { return c >= 0 && c < COLS && r >= 0 && r < ROWS; }

static int rnd(Game *g, int n)
{
    g->rng = g->rng * 1103515245u + 12345u;
    return (int)((g->rng >> 16) % (uint32_t)n);
}

static int tile_at(const Game *g, int c, int r)
{
    if (c < 0 || c >= COLS || r >= ROWS) return T_SOLID;
    if (r < 0) return T_EMPTY;
    return g->tile[r][c];
}

static int is_dug(const Game *g, int c, int r) { return inside(c, r) && g->hole[r][c] > 0.0f; }

/* a surface that carries weight right now */
static int solid_floor(const Game *g, int c, int r)
{
    int t = tile_at(g, c, r);
    if (t == T_SOLID) return 1;
    return (t == T_BRICK || t == T_BURIED) && !is_dug(g, c, r);
}

/* blocks horizontal and upward movement (phantom looks like brick) */
static int blocks(const Game *g, int c, int r)
{
    return solid_floor(g, c, r) || tile_at(g, c, r) == T_PHANTOM;
}

static int is_ladder(const Game *g, int c, int r)
{
    int t = tile_at(g, c, r);
    return t == T_LADDER || (t == T_EXIT && g->exit_open);
}

static int trapped_at(const Game *g, int c, int r)
{
    int i;
    for (i = 0; i < g->enemy_count; i++) {
        const Enemy *e = &g->enemy[i];
        if (e->state == EN_TRAPPED && e->hole_c == c && e->hole_r == r) return 1;
    }
    return 0;
}

static int supported(const Game *g, const Actor *a, int c, int r)
{
    if (is_ladder(g, c, r)) return 1;
    if (tile_at(g, c, r) == T_BEAM && !(a->grace > 0.0f && a->grace_row == r)) return 1;
    return solid_floor(g, c, r + 1) || is_ladder(g, c, r + 1) || trapped_at(g, c, r + 1)
        || r >= ROWS - 1;
}

static float approach(float v, float target, float step)
{
    if (v < target) return v + step > target ? target : v + step;
    return v - step < target ? target : v - step;
}

/* Shared physics of the runner and the robots. */
static void actor_move(Game *g, Actor *a, int dx, int dy, float run, float climb, float dt)
{
    int c = cell_c(a), r = cell_r(a);
    float ox = a->x, oy = a->y;
    int aligned = fabsf(a->y - r * TILE) < 0.01f;

    if (a->grace > 0.0f) a->grace -= dt;

    if (aligned) {
        a->y = (float)(r * TILE);
        if (!supported(g, a, c, r)) {
            if (!a->is_falling) { a->is_falling = 1; a->fall_from = r; }
        } else {
            a->is_falling = 0;
        }
    }

    if (a->is_falling) {
        float ny = a->y + FALL_SPEED * dt;
        float edge = (float)(((int)(a->y / TILE) + 1) * TILE);
        a->x = approach(a->x, (float)(c * TILE), 160.0f * dt);
        a->y = ny >= edge ? edge : ny;
        a->vy = FALL_SPEED;
        a->is_hanging = a->on_ladder = 0;
        a->anim += dt * 8.0f;
        return;
    }
    a->vy = 0.0f;

    if (dx) a->facing = dx;

    if (dy > 0 && aligned && tile_at(g, c, r) == T_BEAM && !is_ladder(g, c, r + 1)
        && !blocks(g, c, r + 1) && !trapped_at(g, c, r + 1)) {
        /* let go of the beam */
        a->grace = 0.18f;
        a->grace_row = r;
        a->is_falling = 1;
        a->fall_from = r;
        a->x = (float)(c * TILE);
        a->is_hanging = 0;
        return;
    }

    {
        int can_up = dy < 0 && (!aligned || (is_ladder(g, c, r) && r > 0 && !blocks(g, c, r - 1)));
        int can_down = dy > 0 && (!aligned || (!blocks(g, c, r + 1)
                       && (is_ladder(g, c, r + 1) || is_ladder(g, c, r))));
        if (can_up || can_down) {
            float target;
            if (fabsf(a->x - c * TILE) > 0.01f) {
                a->x = approach(a->x, (float)(c * TILE), run * dt);
            } else {
                if (dy < 0) target = (float)(((int)ceilf(a->y / TILE - 0.001f) - 1) * TILE);
                else target = (float)(((int)floorf(a->y / TILE + 0.001f) + 1) * TILE);
                a->y = approach(a->y, target, climb * dt);
            }
        } else if (dx) {
            if (!aligned) {
                a->y = approach(a->y, (float)(r * TILE), climb * dt);
            } else {
                float nx = a->x + dx * run * dt;
                int edge = dx > 0 ? (int)((nx + 15.99f) / TILE) : (int)floorf(nx / TILE);
                if (edge != c && blocks(g, edge, r)) nx = (float)(c * TILE);
                if (nx < 0.0f) nx = 0.0f;
                if (nx > FIELD_MAX_X) nx = FIELD_MAX_X;
                a->x = nx;
            }
        } else if (dy > 0 && aligned && a->facing) {
            /* DOWN at the edge of a drop: step off */
            int n = c + a->facing;
            if (!blocks(g, n, r) && !blocks(g, n, r + 1) && !is_ladder(g, n, r + 1)
                && tile_at(g, n, r) != T_BEAM && !trapped_at(g, n, r + 1)
                && solid_floor(g, c, r + 1)) {
                a->x = approach(a->x, (float)(n * TILE), run * dt);
            }
        }
    }

    if (a->y < 0.0f) a->y = 0.0f;
    c = cell_c(a);
    r = cell_r(a);
    aligned = fabsf(a->y - r * TILE) < 0.01f;
    a->is_hanging = aligned && tile_at(g, c, r) == T_BEAM && !a->is_falling;
    a->on_ladder = !aligned || (is_ladder(g, c, r) && !solid_floor(g, c, r + 1));
    a->anim += (fabsf(a->x - ox) + fabsf(a->y - oy)) / 6.0f;
}

/* ----------------------------- level state ------------------------------- */

static void actor_reset(Actor *a, int c, int r, int facing)
{
    memset(a, 0, sizeof(*a));
    a->x = (float)(c * TILE);
    a->y = (float)(r * TILE);
    a->facing = facing;
    a->fall_from = r;
}

static void enemy_reset(Enemy *e, int c, int r, int facing)
{
    int carry = e->carry;
    memset(e, 0, sizeof(*e));
    actor_reset(&e->a, c, r, facing);
    e->carry = carry;
    e->last_c = e->last_r = -1;
    e->next_c = c;
    e->next_r = r;
    e->avoid_cell = -1;
}

static void count_gold(Game *g)
{
    int c, r, n = 0, i;
    for (r = 0; r < ROWS; r++)
        for (c = 0; c < COLS; c++)
            if (g->tile[r][c] == T_GOLD || g->tile[r][c] == T_BURIED) n++;
    for (i = 0; i < g->enemy_count; i++) n += g->enemy[i].carry;
    g->gold_left = n;
    if (n == 0 && !g->exit_open) {
        g->exit_open = 1;
        audio_play(SFX_EXIT);
    }
}

void game_start_level(Game *g, int level, int reset_lives)
{
    int i;
    if (level < 1) level = 1;
    if (level > LEVEL_COUNT) level = LEVEL_COUNT;
    if (g->lv.enemy_count == 0 || level != g->level) level_build(level, &g->lv);
    g->level = level;
    if (reset_lives) g->lives = level_lives(level);
    if (level > g->record) { g->record = level; g->record_dirty = 1; }
    memcpy(g->tile, g->lv.tile, sizeof(g->tile));
    memset(g->hole, 0, sizeof(g->hole));
    memset(g->enemy, 0, sizeof(g->enemy));
    actor_reset(&g->player, g->lv.spawn_c, g->lv.spawn_r, 1);
    g->enemy_count = g->lv.enemy_count;
    for (i = 0; i < g->enemy_count; i++) {
        enemy_reset(&g->enemy[i], g->lv.enemy_c[i], g->lv.enemy_r[i], (i & 1) ? -1 : 1);
        g->enemy[i].think = 0.05f * i;
    }
    g->exit_open = 0;
    g->dig_t = 0.0f;
    g->timer = 0.0f;
    g->state = ST_PLAY;
    count_gold(g);
}

void game_init(Game *g, int record)
{
    memset(g, 0, sizeof(*g));
    g->record = record < 1 ? 1 : record > LEVEL_COUNT ? LEVEL_COUNT : record;
    g->level = 1;
    g->rng = 0x1984u;
    g->state = ST_MENU;
}

static void lose_life(Game *g)
{
    if (g->state != ST_PLAY) return;
    if (g->lives > 0) g->lives--;
    if (g->lives > 0) {
        g->state = ST_CAUGHT;
        g->timer = 1.4f;
        audio_play(SFX_CAUGHT);
    } else {
        g->state = ST_OVER;
        g->timer = 3.2f;
        audio_play(SFX_GAMEOVER);
    }
}

/* ------------------------------ respawn ---------------------------------- */

static void respawn(Game *g, int idx)
{
    static const struct { int max_row, dist, gap; } pass[4] = {
        { 2, 5, 32 }, { 5, 5, 32 }, { 13, 3, 24 }, { 13, 0, 16 }
    };
    int pc = cell_c(&g->player), pr = cell_r(&g->player);
    int cand[NODES], n = 0, p, c, r, i;
    for (p = 0; p < 4 && n == 0; p++)
        for (r = 1; r <= pass[p].max_row; r++)
            for (c = 0; c < COLS; c++) {
                int t = tile_at(g, c, r), ok = 1;
                if (t != T_EMPTY && t != T_LADDER && t != T_BEAM) continue;
                if (!(t == T_LADDER || t == T_BEAM || solid_floor(g, c, r + 1)
                      || is_ladder(g, c, r + 1))) continue;
                if (abs(c - pc) < pass[p].dist && abs(r - pr) < pass[p].dist) continue;
                for (i = 0; i < g->enemy_count; i++) {
                    float ex, ey;
                    if (i == idx) continue;
                    ex = g->enemy[i].a.x - c * TILE;
                    ey = g->enemy[i].a.y - r * TILE;
                    if (ex * ex + ey * ey < (float)(pass[p].gap * pass[p].gap)) ok = 0;
                }
                if (ok) cand[n++] = r * COLS + c;
            }
    i = n ? cand[rnd(g, n)] : COLS + 1;
    enemy_reset(&g->enemy[idx], i % COLS, i / COLS, (i % COLS) < pc ? 1 : -1);
    g->enemy[idx].pause = 0.6f;
}

/* ------------------------------ path search ------------------------------ */

static int node_open(const Game *g, int c, int r)
{
    int t = tile_at(g, c, r);
    return t != T_BRICK && t != T_SOLID && t != T_BURIED && t != T_PHANTOM;
}

/* robots see dug bricks as floor, which is why they fall into traps */
static int ai_floor(const Game *g, int c, int r)
{
    int t = tile_at(g, c, r);
    return t == T_BRICK || t == T_SOLID || t == T_BURIED || t == T_PHANTOM
        || is_ladder(g, c, r) || trapped_at(g, c, r);
}

static int ai_supported(const Game *g, int c, int r)
{
    return is_ladder(g, c, r) || tile_at(g, c, r) == T_BEAM || ai_floor(g, c, r + 1);
}

static int ai_neighbours(const Game *g, int c, int r, int *out)
{
    int n = 0;
    int below = tile_at(g, c, r + 1);
    int can_drop = r + 1 < ROWS && below != T_SOLID && below != T_BRICK
                   && below != T_BURIED && below != T_PHANTOM;
    if (!ai_supported(g, c, r)) {
        if (r + 1 < ROWS && below != T_SOLID) out[n++] = (r + 1) * COLS + c;
        return n;
    }
    if (c > 0 && node_open(g, c - 1, r)) out[n++] = r * COLS + c - 1;
    if (c < COLS - 1 && node_open(g, c + 1, r)) out[n++] = r * COLS + c + 1;
    if (r > 0 && is_ladder(g, c, r) && node_open(g, c, r - 1)) out[n++] = (r - 1) * COLS + c;
    if (can_drop) out[n++] = (r + 1) * COLS + c;
    return n;
}

static void build_costs(const Game *g, int self, uint8_t *cost)
{
    int i, u, k;
    static const int ox[4] = { -1, 1, 0, 0 }, oy[4] = { 0, 0, -1, 1 };
    uint8_t route[NODES], occ[NODES], near_[NODES];
    memset(route, 0, sizeof(route));
    memset(occ, 0, sizeof(occ));
    memset(near_, 0, sizeof(near_));
    for (i = 0; i < g->enemy_count; i++) {
        const Enemy *e = &g->enemy[i];
        int c = cell_c(&e->a), r = cell_r(&e->a);
        if (i == self) continue;
        for (u = 0; u < NODES; u++) route[u] |= e->route[u];
        if (!inside(c, r)) continue;
        occ[r * COLS + c] = 1;
        for (k = 0; k < 4; k++)
            if (inside(c + ox[k], r + oy[k])) near_[(r + oy[k]) * COLS + c + ox[k]] = 1;
    }
    for (u = 0; u < NODES; u++)
        cost[u] = (uint8_t)(1 + (route[u] ? 6 : 0) + (occ[u] ? 8 : 0) + (near_[u] ? 4 : 0)
                  + (tile_at(g, u % COLS, u / COLS + 1) == T_PHANTOM ? 12 : 0));
}

/* queue-based weighted BFS over passable cells */
static void search(const Game *g, int start, const uint8_t *cost, int blocked, int *dist, int *prev)
{
    int q[NODES], head = 0, count = 0, u, i, n, nb[6];
    uint8_t queued[NODES];
    memset(queued, 0, sizeof(queued));
    for (u = 0; u < NODES; u++) { dist[u] = INF; prev[u] = -1; }
    dist[start] = 0;
    q[0] = start;
    count = 1;
    queued[start] = 1;
    while (count) {
        u = q[head];
        head = (head + 1) % NODES;
        count--;
        queued[u] = 0;
        n = ai_neighbours(g, u % COLS, u / COLS, nb);
        for (i = 0; i < n; i++) {
            int v = nb[i], d = dist[u] + cost[v];
            if (v == blocked || d >= dist[v]) continue;
            dist[v] = d;
            prev[v] = u;
            if (!queued[v]) {
                q[(head + count) % NODES] = v;
                count++;
                queued[v] = 1;
            }
        }
    }
}

/* flanking roles: chaser, interceptor, rear guard */
static int choose_target(const Game *g, int idx, int c, int r, const int *dist)
{
    int pc = cell_c(&g->player), pr = cell_r(&g->player);
    int direct = pr * COLS + pc, role = idx % 3, k, dr;
    static const int reach[3] = { 4, 5, 3 };
    int side;
    if (role == 0 || (abs(c - pc) <= 5 && abs(r - pr) <= 5)) return direct;
    side = role == 1 ? g->player.facing : -g->player.facing;
    for (k = 0; k < 3; k++) {
        int tc = pc + side * reach[k];
        if (inside(tc, pr) && node_open(g, tc, pr) && ai_supported(g, tc, pr)
            && dist[pr * COLS + tc] < INF && !(tc == c && pr == r))
            return pr * COLS + tc;
    }
    if (role == 2) {
        /* take a ladder or a beam behind the runner */
        for (k = 2; k <= 7; k++)
            for (dr = -2; dr <= 2; dr++) {
                int tc = pc + side * k, tr = pr + dr;
                if (inside(tc, tr) && (is_ladder(g, tc, tr) || tile_at(g, tc, tr) == T_BEAM)
                    && dist[tr * COLS + tc] < INF && !(tc == c && tr == r))
                    return tr * COLS + tc;
            }
    }
    return direct;
}

static void enemy_think(Game *g, int idx)
{
    Enemy *e = &g->enemy[idx];
    int c = cell_c(&e->a), r = cell_r(&e->a);
    int start, goal, u, best, bestd = INF, pc, pr, dist[NODES], prev[NODES];
    uint8_t cost[NODES];
    if (!inside(c, r)) return;
    start = r * COLS + c;
    build_costs(g, idx, cost);
    search(g, start, cost, e->avoid_t > 0.0f ? e->avoid_cell : -1, dist, prev);
    goal = choose_target(g, idx, c, r, dist);
    pc = goal % COLS;
    pr = goal / COLS;
    best = goal;
    if (dist[goal] >= INF) {
        best = start;
        for (u = 0; u < NODES; u++) {
            int d;
            if (dist[u] >= INF) continue;
            d = abs(u % COLS - pc) + 3 * abs(u / COLS - pr);
            if (d < bestd) { bestd = d; best = u; }
        }
    }
    memset(e->route, 0, sizeof(e->route));
    u = best;
    e->next_c = c;
    e->next_r = r;
    while (u >= 0 && u != start) {
        e->route[u] = 1;
        if (prev[u] == start) { e->next_c = u % COLS; e->next_r = u / COLS; }
        u = prev[u];
    }
    e->last_c = c;
    e->last_r = r;
    e->think = 0.20f;
}

/* ------------------------------ separation ------------------------------- */

/* returns the robot that the move of `idx` would run into, or -1 */
static int collides(const Game *g, int idx, float ox, float oy)
{
    const Enemy *e = &g->enemy[idx];
    int j;
    for (j = 0; j < g->enemy_count; j++) {
        const Enemy *o = &g->enemy[j];
        float dx, dy, odx, ody, lim = 12.0f;
        if (j == idx || o->state != EN_WALK) continue;
        if (tile_at(g, cell_c(&e->a), cell_r(&e->a)) == T_LADDER
            || tile_at(g, cell_c(&o->a), cell_r(&o->a)) == T_LADDER) lim = 16.0f;
        dx = fabsf(e->a.x - o->a.x);
        dy = fabsf(e->a.y - o->a.y);
        odx = fabsf(ox - o->a.x);
        ody = fabsf(oy - o->a.y);
        if (dx < lim - 0.01f && dy < lim - 0.01f && dx + dy < odx + ody) return j;
    }
    return -1;
}

static void enemy_drop_gold(Game *g, Enemy *e, int c, int r)
{
    if (e->carry && inside(c, r) && g->tile[r][c] == T_EMPTY) {
        g->tile[r][c] = T_GOLD;
        e->carry = 0;
        e->pickup_cd = 3.0f;
    }
}

static void enemy_update(Game *g, int idx, float dt)
{
    Enemy *e = &g->enemy[idx];
    Actor *a = &e->a;
    int c = cell_c(a), r = cell_r(a), dx = 0, dy = 0, hit;
    float run = 44.0f + g->level * 0.16f, ox, oy;

    if (e->pickup_cd > 0.0f) e->pickup_cd -= dt;
    if (e->avoid_t > 0.0f) e->avoid_t -= dt;

    if (e->state == EN_TRAPPED) {
        e->trap_t -= dt;
        if (e->trap_t <= 0.0f && !blocks(g, e->hole_c, e->hole_r - 1)) {
            int d = sgn(g->player.x - a->x);
            if (!d) d = 1;
            if (blocks(g, e->hole_c + d, e->hole_r - 1)) d = -d;
            e->out_dir = blocks(g, e->hole_c + d, e->hole_r - 1) ? 0 : d;
            e->state = EN_CLIMB_OUT;
        }
        return;
    }
    if (e->state == EN_CLIMB_OUT) {
        float ty = (float)((e->hole_r - 1) * TILE);
        float tx = (float)((e->hole_c + e->out_dir) * TILE);
        a->on_ladder = 1;
        a->anim += dt * 8.0f;
        if (a->y > ty) {
            a->y = approach(a->y, ty, 36.0f * dt);
        } else {
            if (e->out_dir) a->facing = e->out_dir;
            a->x = approach(a->x, tx, run * dt);
            if (fabsf(a->x - tx) < 0.01f) {
                e->state = EN_WALK;
                a->on_ladder = 0;
                e->think = 0.0f;
            }
        }
        return;
    }

    /* fell into a dug brick */
    if (is_dug(g, c, r) && fabsf(a->y - r * TILE) < 0.5f) {
        e->state = EN_TRAPPED;
        e->trap_t = TRAP_TIME;
        e->hole_c = c;
        e->hole_r = r;
        a->x = (float)(c * TILE);
        a->y = (float)(r * TILE);
        a->is_falling = a->is_hanging = 0;
        memset(e->route, 0, sizeof(e->route));
        enemy_drop_gold(g, e, c, r - 1);
        return;
    }

    e->think -= dt;
    if (e->think <= 0.0f || c != e->last_c || r != e->last_r) enemy_think(g, idx);

    if (e->pause > 0.0f && !a->is_falling) {
        e->pause -= dt;
        return;
    }

    if (e->yield_t > 0.0f) {
        e->yield_t -= dt;
        dx = e->yield_dx;
        dy = e->yield_dy;
    } else if (e->next_c != c || e->next_r != r) {
        dx = e->next_c - c;
        dy = e->next_r - r;
        dx = dx > 0 ? 1 : dx < 0 ? -1 : 0;
        dy = dy > 0 ? 1 : dy < 0 ? -1 : 0;
    } else {
        /* same cell as the target: close the last pixels */
        dx = sgn(g->player.x - a->x);
        if (is_ladder(g, c, r) || a->on_ladder) dy = sgn(g->player.y - a->y);
        if (dy) dx = 0;
    }

    ox = a->x;
    oy = a->y;
    {
        Actor before = *a;
        actor_move(g, a, dx, dy, run, run * 0.85f, dt);
        hit = a->is_falling ? -1 : collides(g, idx, ox, oy);
        if (hit >= 0) {
            float limit = idx > hit ? 0.20f : 0.70f;
            *a = before;
            e->blocked_t += dt;
            if (e->blocked_t >= limit) {
                /* wait, then step aside and look for another way */
                e->yield_dx = sgn(a->x - g->enemy[hit].a.x);
                e->yield_dy = e->yield_dx ? 0 : sgn(a->y - g->enemy[hit].a.y);
                e->yield_t = 0.35f;
                e->pause = 0.20f;
                e->avoid_cell = cell_r(&g->enemy[hit].a) * COLS + cell_c(&g->enemy[hit].a);
                e->avoid_t = 0.8f;
                e->blocked_t = 0.0f;
                e->think = 0.0f;
            }
        } else {
            e->blocked_t = 0.0f;
        }
    }

    c = cell_c(a);
    r = cell_r(a);
    if (inside(c, r) && !e->carry && e->pickup_cd <= 0.0f && g->tile[r][c] == T_GOLD
        && tile_at(g, c, r + 1) != T_PHANTOM) {
        g->tile[r][c] = T_EMPTY;
        e->carry = 1;
        e->carry_t = 5.0f + rnd(g, 7);
    }
    if (e->carry) {
        e->carry_t -= dt;
        if (e->carry_t <= 0.0f && !a->is_falling && inside(c, r)
            && (tile_at(g, c, r + 1) == T_BRICK || tile_at(g, c, r + 1) == T_SOLID)
            && !is_dug(g, c, r + 1))
            enemy_drop_gold(g, e, c, r);
    }
}

/* two robots that still overlap (e.g. after a fall) are pushed apart */
static void separate(Game *g)
{
    int i, j;
    for (i = 0; i < g->enemy_count; i++)
        for (j = i + 1; j < g->enemy_count; j++) {
            Enemy *a = &g->enemy[i], *b = &g->enemy[j];
            int d, c, r;
            if (a->state != EN_WALK || b->state != EN_WALK || b->yield_t > 0.0f) continue;
            if (fabsf(a->a.x - b->a.x) >= 12.0f || fabsf(a->a.y - b->a.y) >= 12.0f) continue;
            c = cell_c(&b->a);
            r = cell_r(&b->a);
            d = b->a.x >= a->a.x ? 1 : -1;
            if (blocks(g, c + d, r)) d = -d;
            b->yield_dx = d;
            b->yield_dy = 0;
            b->yield_t = 0.30f;
            b->think = 0.0f;
        }
}

/* ------------------------------- player ---------------------------------- */

static void try_dig(Game *g)
{
    Actor *p = &g->player;
    int c = cell_c(p), r = cell_r(p), tc = c + p->facing, tr = r + 1, above, t;
    if (p->is_falling || fabsf(p->y - r * TILE) > 1.0f || !inside(tc, tr)) return;
    t = g->tile[tr][tc];
    above = g->tile[r][tc];
    if ((t != T_BRICK && t != T_BURIED) || is_dug(g, tc, tr)) return;
    if (above == T_LADDER || above == T_GOLD || is_ladder(g, tc, r)) return;
    if (blocks(g, tc, r)) return;
    g->hole[tr][tc] = HOLE_TIME;
    g->dig_t = DIG_TIME;
    p->x = (float)(c * TILE);
    audio_play(SFX_DIG);
}

static void collect(Game *g)
{
    Actor *p = &g->player;
    int c = cell_c(p), r = cell_r(p);
    if (!inside(c, r) || fabsf(p->x - c * TILE) > 9.0f) return;
    if (g->tile[r][c] == T_GOLD) {
        /* gold over a phantom block can only be taken while falling from above */
        if (tile_at(g, c, r + 1) == T_PHANTOM
            && !(p->is_falling && p->vy > 0.0f && p->fall_from < r)) return;
        g->tile[r][c] = T_EMPTY;
        audio_play(SFX_GOLD);
    } else if (g->tile[r][c] == T_BURIED && is_dug(g, c, r)) {
        g->tile[r][c] = T_BRICK;
        audio_play(SFX_GOLD);
    }
}

static void update_holes(Game *g, float dt)
{
    int c, r, i;
    for (r = 0; r < ROWS; r++)
        for (c = 0; c < COLS; c++) {
            if (g->hole[r][c] <= 0.0f) continue;
            g->hole[r][c] -= dt;
            if (g->hole[r][c] > 0.0f) continue;
            g->hole[r][c] = 0.0f;
            audio_play(SFX_FILL);
            for (i = 0; i < g->enemy_count; i++)
                if (cell_c(&g->enemy[i].a) == c && cell_r(&g->enemy[i].a) == r)
                    respawn(g, i);
            if (cell_c(&g->player) == c && cell_r(&g->player) == r) lose_life(g);
        }
}

static void play_frame(Game *g, const Pad *pad, float dt)
{
    Actor *p = &g->player;
    int i, c, r;

    update_holes(g, dt);
    if (g->state != ST_PLAY) return;

    if (g->dig_t > 0.0f) {
        g->dig_t -= dt;
    } else {
        int dx = pad->right - pad->left, dy = pad->down - pad->up;
        if (pad->hit_triangle) try_dig(g);
        if (g->dig_t <= 0.0f) actor_move(g, p, dx, dy, PLAYER_RUN, PLAYER_CLIMB, dt);
    }
    collect(g);

    for (i = 0; i < g->enemy_count; i++) enemy_update(g, i, dt);
    separate(g);

    for (i = 0; i < g->enemy_count; i++) {
        const Actor *a = &g->enemy[i].a;
        if (!(a->x >= 0.0f && a->x <= FIELD_MAX_X && a->y >= 0.0f && a->y <= FIELD_MAX_Y))
            respawn(g, i);   /* also catches NaN */
    }
    if (!(p->x >= 0.0f && p->x <= FIELD_MAX_X && p->y >= 0.0f && p->y <= FIELD_MAX_Y)) {
        lose_life(g);
        return;
    }

    for (i = 0; i < g->enemy_count; i++) {
        const Enemy *e = &g->enemy[i];
        if (e->state == EN_TRAPPED) continue;
        if (fabsf(e->a.x - p->x) < 10.0f && fabsf(e->a.y - p->y) < 10.0f) {
            lose_life(g);
            return;
        }
    }

    count_gold(g);
    c = cell_c(p);
    r = cell_r(p);
    if (g->exit_open && r == 0 && p->y < 0.5f && inside(c, r) && g->tile[r][c] == T_EXIT) {
        g->state = ST_CLEAR;
        g->timer = 1.6f;
        audio_play(SFX_CLEAR);
    }
}

void game_update(Game *g, const Pad *pad, float dt)
{
    switch (g->state) {
    case ST_MENU:
        if (pad->hit_cross)
            game_start_level(g, START_FROM_RECORD ? g->record : 1, 1);
        break;
    case ST_PLAY:
        if (pad->hit_start) { g->state = ST_PAUSE; g->pause_sel = 0; break; }
        play_frame(g, pad, dt);
        break;
    case ST_PAUSE:
        if (pad->hit_up) g->pause_sel = (g->pause_sel + 2) % 3;
        if (pad->hit_down) g->pause_sel = (g->pause_sel + 1) % 3;
        if (pad->hit_start) g->state = ST_PLAY;
        else if (pad->hit_cross) {
            if (g->pause_sel == 0) g->state = ST_PLAY;
            else if (g->pause_sel == 1) game_start_level(g, g->level, 0);
            else g->state = ST_MENU;
        }
        break;
    case ST_CAUGHT:
        g->timer -= dt;
        if (g->timer <= 0.0f) game_start_level(g, g->level, 0);
        break;
    case ST_CLEAR:
        g->timer -= dt;
        if (g->timer <= 0.0f) {
            if (g->level >= LEVEL_COUNT) g->state = ST_MENU;
            else game_start_level(g, g->level + 1, 1);
        }
        break;
    case ST_OVER:
        g->timer -= dt;
        if (g->timer <= 0.0f) g->state = ST_MENU;
        break;
    }
}
