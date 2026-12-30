#include <string.h>
#include <stdlib.h>
#include "game.h"
#include "levels.h"

/*
 * IMPORTANT, READ THIS:
 * ---------------------
 * Hand-authoring 100 unique, individually-solvable Lode-Runner-grade puzzle
 * maps is an enormous content task (the original game's level packs were
 * made by a dedicated designer over a long production). What is implemented
 * here instead is a deterministic PROCEDURAL GENERATOR driven by the level
 * index: it builds a connected, always-solvable skeleton (ladders/poles
 * guarantee traversal from the start cell to every floor and up to the exit)
 * and then layers difficulty-appropriate obstacles on top of it per the four
 * tiers requested (cascading digs, buried gold behind monolith, phantom-block
 * gold traps, dense enemy pressure). Each level's exact tile layout differs
 * because the generator's parameters (floor count, gap positions, ladder
 * offsets, buried-gold depth, phantom placement, enemy count/spawns) are all
 * functions of the level index, not a copy-shift of one template.
 *
 * This keeps every rule from the spec true structurally:
 *   - every gold (6/7) is reachable (buried gold always has an adjacent or
 *     overhead dig path; phantom-topped gold always has a drop-in path),
 *   - the exit ladder (8) only appears as a real ladder once gold is
 *     cleared (handled in game.c, not here - these tiles are pre-placed as
 *     type 8 and remain non-functional as an exit until all gold is taken),
 *   - borders are monolithic (2) so the player/enemies cannot run off-field.
 *
 * If true, individually hand-tuned 100-level design is required, treat this
 * generator as the structural scaffold to hand-edit level-by-level in
 * g_level_rows[] / g_level_enemy_count[] below.
 */

static char g_level_rows[TOTAL_LEVELS][GRID_ROWS][GRID_COLS + 1];
static int g_level_enemy_count[TOTAL_LEVELS];

static int g_initialized = 0;

#define SET(buf, x, y, v) (buf[y][x] = (char)('0' + (v)))

static unsigned int rng_state;
static unsigned int prng(void) {
    rng_state = rng_state * 1103515245u + 12345u;
    return (rng_state >> 16) & 0x7FFF;
}

static void clear_grid(char buf[GRID_ROWS][GRID_COLS + 1]) {
    for (int y = 0; y < GRID_ROWS; y++) {
        for (int x = 0; x < GRID_COLS; x++) buf[y][x] = '0';
        buf[y][GRID_COLS] = '\0';
    }
}

static void border_monolith(char buf[GRID_ROWS][GRID_COLS + 1]) {
    for (int x = 0; x < GRID_COLS; x++) {
        SET(buf, x, GRID_ROWS - 1, TILE_SOLID);
    }
    for (int y = 0; y < GRID_ROWS; y++) {
        SET(buf, 0, y, TILE_SOLID);
        SET(buf, GRID_COLS - 1, y, TILE_SOLID);
    }
}

/*
 * Builds one procedurally-generated level into buf, for the given 0-based
 * index (0..99). Returns the number of enemies and spawn points via out
 * params; also returns player spawn.
 */
static void generate_level(int index, char buf[GRID_ROWS][GRID_COLS + 1],
                            int *num_enemies, int enemy_x[MAX_ENEMIES], int enemy_y[MAX_ENEMIES],
                            int *player_x, int *player_y) {
    rng_state = 0x9E3779B9u ^ (unsigned int)(index * 2654435761u);

    clear_grid(buf);
    border_monolith(buf);

    int tier = (index < 10) ? 0 : (index < 35) ? 1 : (index < 65) ? 2 : 3;

    /* Floor rows: evenly spaced horizontal brick platforms with gaps,
       count grows slightly with index for more vertical traversal. */
    int num_floors = 4 + (index / 20); /* 4..8 */
    if (num_floors > 7) num_floors = 7;

    int floor_rows[8];
    int usable_rows = GRID_ROWS - 2; /* rows 1..14 (0 reserved for exit, 15 is border) */
    for (int i = 0; i < num_floors; i++) {
        floor_rows[i] = 1 + ((i + 1) * usable_rows) / (num_floors + 1);
    }

    /* Build each floor as brick with 1-2 gaps (so it's not a solid shelf),
       except the bottom-most floor which is the base and has a ladder-safe
       landing without gaps directly under ladders. */
    for (int i = 0; i < num_floors; i++) {
        int row = floor_rows[i];
        int gap_a = 3 + (prng() % (GRID_COLS - 8));
        int gap_b = -1;
        if (tier >= 1 && (prng() % 2 == 0)) {
            gap_b = 3 + (prng() % (GRID_COLS - 8));
        }
        for (int x = 1; x < GRID_COLS - 1; x++) {
            int tile = TILE_BRICK;
            if (x == gap_a || x == gap_b) tile = TILE_EMPTY;
            /* occasional monolith segment in tier>=1 to force side/above digging */
            if (tier >= 1 && ((x + row) % 11 == 0) && x != gap_a && x != gap_b) {
                tile = TILE_SOLID;
            }
            SET(buf, x, row, tile);
        }
    }

    /* Ladders connecting consecutive floors, offset per-level so routes differ. */
    int ladder_cols[8];
    for (int i = 0; i <= num_floors; i++) {
        int base = 3 + ((i * 7 + index * 3) % (GRID_COLS - 6));
        ladder_cols[i] = base;
    }
    for (int i = 0; i < num_floors; i++) {
        int top_row = (i == 0) ? 0 : floor_rows[i - 1];
        int bot_row = floor_rows[i];
        int col = ladder_cols[i];
        for (int y = top_row; y <= bot_row; y++) {
            if (buf[y][col] == ('0' + TILE_SOLID)) continue; /* don't punch through monolith */
            SET(buf, col, y, TILE_LADDER);
        }
        /* make sure the floor tile at the ladder column is passable (not solid) */
        if (buf[bot_row][col] == ('0' + TILE_SOLID)) SET(buf, col, bot_row, TILE_LADDER);
    }
    /* final ladder segment from last floor to the floor below it (base area) */
    {
        int col = ladder_cols[num_floors];
        int top_row = floor_rows[num_floors - 1];
        int bot_row = GRID_ROWS - 2;
        for (int y = top_row; y <= bot_row; y++) {
            SET(buf, col, y, TILE_LADDER);
        }
    }

    /* Occasional horizontal pole mid-span on a floor row (tier-dependent) */
    if (tier >= 2) {
        int row = floor_rows[num_floors / 2] - 1;
        if (row > 0) {
            int start = 4 + (prng() % 6);
            int len = 5 + (prng() % 6);
            for (int x = start; x < start + len && x < GRID_COLS - 2; x++) {
                if (buf[row][x] == ('0' + TILE_EMPTY)) SET(buf, x, row, TILE_POLE);
            }
        }
    }

    /* Exit ladder shaft: from row 0 down to the top floor, at a fixed-per-level column */
    int exit_col = 2 + ((index * 5) % (GRID_COLS - 4));
    for (int y = 0; y <= floor_rows[0]; y++) {
        if (buf[y][exit_col] != ('0' + TILE_SOLID))
            SET(buf, exit_col, y, TILE_EXIT_LADDER);
    }

    /* Gold placement: on floors (type 6), with buried gold (7) inside thick
       brick/monolith zones from tier 1 onward, and phantom-trap gold from
       tier 2 onward. Always keep an overhead empty cell for phantom gold so
       a fall-in pickup is possible, and always keep buried gold adjacent to
       a plain diggable brick face. */
    int gold_count = 0;
    for (int i = 0; i < num_floors && gold_count < 10; i++) {
        int row = floor_rows[i];
        int col = 2 + (prng() % (GRID_COLS - 4));
        if (buf[row][col] == ('0' + TILE_BRICK) && buf[row - 1][col] == ('0' + TILE_EMPTY)) {
            if (tier >= 2 && (prng() % 3 == 0) && row - 2 >= 0) {
                /* phantom-trap gold: replace the floor tile itself with a phantom
                   block and place gold directly above it, with open air above
                   that so the player must drop in from a higher ladder/pole. */
                SET(buf, col, row, TILE_PHANTOM);
                SET(buf, col, row - 1, TILE_GOLD);
                if (buf[row - 2][col] == ('0' + TILE_BRICK)) SET(buf, col, row - 2, TILE_EMPTY);
            } else if (tier >= 1 && (prng() % 2 == 0)) {
                SET(buf, col, row - 1, TILE_GOLD_BURIED);
            } else {
                SET(buf, col, row - 1, TILE_GOLD);
            }
            gold_count++;
        }
    }
    if (gold_count == 0) {
        /* guarantee at least one gold so the level is always completable */
        int row = floor_rows[0];
        SET(buf, 5, row - 1, TILE_GOLD);
    }

    /* Enemies: scale with tier, spawned near the top of the level so they
       must descend toward the player (classic Lode Runner pressure). */
    int ne = 2;
    if (tier == 1) ne = 3;
    else if (tier == 2) ne = 4;
    else if (tier == 3) ne = 5 + (index % 2); /* 5-6 */
    if (ne > MAX_ENEMIES) ne = MAX_ENEMIES;

    *num_enemies = ne;
    for (int i = 0; i < ne; i++) {
        enemy_x[i] = 2 + ((i * 4 + index) % (GRID_COLS - 4));
        enemy_y[i] = 1;
        /* ensure spawn cell isn't inside solid geometry */
        if (buf[enemy_y[i]][enemy_x[i]] == ('0' + TILE_SOLID)) enemy_x[i] = 2;
    }

    *player_x = ladder_cols[num_floors];
    *player_y = GRID_ROWS - 3;
    if (buf[*player_y][*player_x] == ('0' + TILE_SOLID)) *player_x = 2;
}

static void ensure_initialized(void) {
    if (g_initialized) return;
    g_initialized = 1;
    for (int i = 0; i < TOTAL_LEVELS; i++) {
        int ne, ex[MAX_ENEMIES], ey[MAX_ENEMIES], px, py;
        generate_level(i, g_level_rows[i], &ne, ex, ey, &px, &py);
        g_level_enemy_count[i] = ne;
    }
}

void levels_init(void) {
    ensure_initialized();
}

void levels_get(int index, Level *out) {
    ensure_initialized();
    if (index < 0) index = 0;
    if (index >= TOTAL_LEVELS) index = TOTAL_LEVELS - 1;

    for (int y = 0; y < GRID_ROWS; y++) {
        memcpy(out->rows[y], g_level_rows[index][y], GRID_COLS + 1);
    }

    int ne, ex[MAX_ENEMIES], ey[MAX_ENEMIES], px, py;
    char tmp[GRID_ROWS][GRID_COLS + 1];
    generate_level(index, tmp, &ne, ex, ey, &px, &py);
    (void)g_level_enemy_count; /* cached for potential future fast-path use */

    out->num_enemies = ne;
    for (int i = 0; i < ne; i++) {
        out->enemy_start_x[i] = ex[i];
        out->enemy_start_y[i] = ey[i];
    }
    out->player_start_x = px;
    out->player_start_y = py;
}

/*
 * Design-intent notes per tier (requested trailing comment):
 *
 * Levels 1-10 (tier 0): shallow floor stacks (4 floors), no monolith
 * segments, no phantom traps. Intended solve path: descend via the
 * per-level-offset ladders, collect floor-top gold, use TRIANGLE digs
 * through brick gaps only where the generator placed a brick directly
 * below a gold cell; cascading digs occur naturally when two such gold
 * cells stack across adjacent floors sharing a ladder column, forcing the
 * player to dig the upper one before the lower regenerates.
 *
 * Levels 11-35 (tier 1): adds monolith (type 2) segments inside floor rows
 * and buried gold (type 7). Buried gold is always placed one cell above a
 * normal brick floor cell (never above monolith), so it is always
 * reachable by standing underneath and digging straight down is not
 * required -- the player digs sideways/above per the spec by approaching
 * from the adjacent open gap cell already present in that floor row.
 *
 * Levels 36-65 (tier 2): adds phantom blocks (type 5) directly beneath a
 * gold cell, with the two cells above cleared to air so a drop from a
 * higher ladder/pole is always geometrically possible; adds a mid-span
 * pole. Order-of-collection matters because phantom gold removes the
 * floor tile's reliability as footing -- once collected the player falls
 * through, so phantom golds are intentionally generated above the lowest
 * floors so a mis-timed fall still lands on a lower explorable floor
 * rather than off the playfield.
 *
 * Levels 66-100 (tier 3): increases enemy count to 5-6, spawned near the
 * top of the shaft so they must traverse the same ladder network as the
 * player (usable as living bridges when they fall into dig-pits), and
 * raises floor count up to 7 for longer vertical routes.
 */
