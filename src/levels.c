/* Deterministic generator of 100 levels (6 architectural archetypes) with a
 * reachability check: every gold bar must be reachable from the spawn AND the
 * player must be able to get back, so bars can be collected in any order. */
#include <string.h>
#include "levels.h"

#define NODES (COLS * ROWS)
#define ID(c, r) ((r) * COLS + (c))

static uint32_t seed_state;

static int rnd(int n)
{
    seed_state ^= seed_state << 13;
    seed_state ^= seed_state >> 17;
    seed_state ^= seed_state << 5;
    return n > 0 ? (int)(seed_state % (uint32_t)n) : 0;
}

static int get(const Level *l, int c, int r)
{
    if (c < 0 || c >= COLS || r >= ROWS) return T_SOLID;
    if (r < 0) return T_EMPTY;
    return l->tile[r][c];
}

static void put(Level *l, int c, int r, int t)
{
    if (c >= 0 && c < COLS && r >= 0 && r < ROWS) l->tile[r][c] = (uint8_t)t;
}

/* ---------------------------- reachability ------------------------------- */

static int floor_t(int t)  { return t == T_BRICK || t == T_SOLID || t == T_BURIED; }
static int enter_side(int t) { return !floor_t(t) && t != T_PHANTOM; }
static int enter_top(int t)  { return !floor_t(t); }
static int ladder_t(int t, int exit_open) { return t == T_LADDER || (exit_open && t == T_EXIT); }
static int air_t(int t)    { return t == T_EMPTY || t == T_EXIT || t == T_GOLD; }

static int supported(const Level *l, int c, int r, int ex)
{
    int t = get(l, c, r), b = get(l, c, r + 1);
    return ladder_t(t, ex) || t == T_BEAM || floor_t(b) || ladder_t(b, ex);
}

/* Cascade vault: two brick layers, the gold sits in the lower one. */
static int vault_ok(const Level *l, int c, int y, int d, int ex)
{
    return get(l, c, y) == T_BURIED
        && get(l, c, y - 1) == T_BRICK && get(l, c + d, y - 1) == T_BRICK
        && air_t(get(l, c, y - 2)) && air_t(get(l, c + d, y - 2))
        && floor_t(get(l, c + d, y)) && enter_top(get(l, c, y + 1))
        && enter_side(get(l, c + 2 * d, y - 2))
        && supported(l, c + 2 * d, y - 2, ex);
}

static int neighbours(const Level *l, int c, int r, int ex, int *out)
{
    int n = 0, d;
    if (r + 1 < ROWS && enter_top(get(l, c, r + 1))) out[n++] = ID(c, r + 1);
    if (!supported(l, c, r, ex)) return n;
    if (c > 0 && enter_side(get(l, c - 1, r))) out[n++] = ID(c - 1, r);
    if (c < COLS - 1 && enter_side(get(l, c + 1, r))) out[n++] = ID(c + 1, r);
    if (r > 0 && ladder_t(get(l, c, r), ex) && enter_side(get(l, c, r - 1)))
        out[n++] = ID(c, r - 1);
    for (d = -1; d <= 1; d += 2) {
        int t = get(l, c + d, r + 1);
        /* dig diagonally and drop through a one-brick floor */
        if ((t == T_BRICK || t == T_BURIED) && air_t(get(l, c + d, r))
            && r + 2 < ROWS && enter_top(get(l, c + d, r + 2)))
            out[n++] = ID(c + d, r + 2);
        /* stand cell is (c, r), vault gold at (c - 2d, r + 2) */
        if (r + 3 < ROWS && vault_ok(l, c - 2 * d, r + 2, d, ex))
            out[n++] = ID(c - 2 * d, r + 3);
    }
    return n;
}

static void reach_from(const Level *l, int start, int ex, uint8_t *seen)
{
    int q[NODES], head = 0, tail = 0, nb[10], i, n;
    memset(seen, 0, NODES);
    seen[start] = 1;
    q[tail++] = start;
    while (head < tail) {
        int u = q[head++];
        n = neighbours(l, u % COLS, u / COLS, ex, nb);
        for (i = 0; i < n; i++)
            if (!seen[nb[i]]) { seen[nb[i]] = 1; q[tail++] = nb[i]; }
    }
}

/* set of nodes from which `goal` can be reached */
static void reach_to(const Level *l, int goal, uint8_t *seen)
{
    int changed = 1, u, i, n, nb[10];
    memset(seen, 0, NODES);
    seen[goal] = 1;
    while (changed) {
        changed = 0;
        for (u = NODES - 1; u >= 0; u--) {
            if (seen[u] || floor_t(get(l, u % COLS, u / COLS))) continue;
            n = neighbours(l, u % COLS, u / COLS, 0, nb);
            for (i = 0; i < n; i++)
                if (seen[nb[i]]) { seen[u] = 1; changed = 1; break; }
        }
    }
}

static int buried_ok(const Level *l, int c, int r, const uint8_t *fwd, const uint8_t *back)
{
    int d;
    if (r + 1 >= ROWS || r < 2 || !enter_top(get(l, c, r + 1)) || !back[ID(c, r + 1)])
        return 0;
    for (d = -1; d <= 1; d += 2) {
        if (air_t(get(l, c, r - 1)) && enter_side(get(l, c - d, r - 1))
            && supported(l, c - d, r - 1, 0) && fwd[ID(c - d, r - 1)])
            return 1;
        if (vault_ok(l, c, r, d, 0) && fwd[ID(c + 2 * d, r - 2)])
            return 1;
    }
    return 0;
}

static int phantom_gold_ok(const Level *l, int c, int r, const uint8_t *fwd, const uint8_t *back)
{
    int above = get(l, c, r - 1);
    return r > 0 && (above == T_EMPTY || above == T_BEAM || above == T_EXIT)
        && fwd[ID(c, r - 1)] && back[ID(c, r - 1)];
}

int level_validate(const Level *l)
{
    uint8_t fwd[NODES], back[NODES], open[NODES];
    int c, r, spawn = ID(l->spawn_c, l->spawn_r), gold = 0, exit_found = 0;
    reach_from(l, spawn, 0, fwd);
    reach_to(l, spawn, back);
    reach_from(l, spawn, 1, open);
    for (r = 0; r < ROWS; r++) {
        for (c = 0; c < COLS; c++) {
            int t = l->tile[r][c];
            if (t == T_GOLD) {
                gold++;
                if (get(l, c, r + 1) == T_PHANTOM) {
                    if (!phantom_gold_ok(l, c, r, fwd, back)) return 0;
                } else if (!fwd[ID(c, r)] || !back[ID(c, r)]) return 0;
            } else if (t == T_BURIED) {
                gold++;
                if (!buried_ok(l, c, r, fwd, back)) return 0;
            } else if (t == T_EXIT && r == 0 && open[ID(c, r)]) {
                exit_found = 1;
            } else if (t == T_LADDER && r == 0) {
                return 0;
            }
        }
    }
    return gold > 0 && exit_found;
}

/* ------------------------------ building --------------------------------- */

static void platform(Level *l, int r, int a, int b)
{
    int c;
    for (c = a; c <= b; c++)
        if (c >= 0 && c < COLS) put(l, c, r, T_BRICK);
}

static void beam(Level *l, int r, int a, int b)
{
    int c;
    for (c = a; c <= b; c++)
        if (c >= 0 && c < COLS && get(l, c, r) == T_EMPTY) put(l, c, r, T_BEAM);
}

/* ladder from the platform row p down to the first surface below */
static void ladder(Level *l, int c, int p)
{
    int r;
    for (r = p; r < ROWS - 2; r++) {
        int t = get(l, c, r);
        if (r > p && (floor_t(t) || t == T_PHANTOM)) break;
        put(l, c, r, T_LADDER);
    }
}

/* phantom ledge in column c with gold above it, reached by a beam from ladder la */
static void trap_ledge(Level *l, int p, int c, int la)
{
    if (c < 0 || c >= COLS || la < 0 || la >= COLS) return;
    put(l, c, p, T_PHANTOM);
    put(l, c, p - 1, T_EMPTY);
    put(l, la, p - 1, T_LADDER);
    put(l, la, p - 2, T_LADDER);
    beam(l, p - 2, c < la ? c : la, c < la ? la : c);
}

static void arch_arena(Level *l)
{
    static const int rows[3] = { 11, 8, 5 };
    int w[2][3], s, i, k;
    for (s = 0; s < 2; s++)
        for (i = 0; i < 3; i++) {
            w[s][i] = 4 + rnd(3);
            if (s == 0) platform(l, rows[i], 1, w[s][i]);
            else platform(l, rows[i], 27 - w[s][i], 26);
        }
    for (s = 0; s < 2; s++)
        for (i = 0; i < 3; i++) {
            int off = rnd(w[s][i] - 1);
            ladder(l, s == 0 ? 1 + off : 26 - off, rows[i]);
        }
    beam(l, 4, 5, 22);
    beam(l, 10, 5, 22);
    for (k = 0; k < 3; k++) {
        int c = 8 + k * 4 + rnd(2);
        int flip = rnd(2);
        put(l, c + flip, 7, T_BRICK);
        put(l, c + 1 - flip, 7, T_PHANTOM);
        if (rnd(2)) put(l, c + 2, 7, T_PHANTOM);
    }
}

static void arch_towers(Level *l)
{
    static const int rows[3] = { 11, 8, 5 };
    int i, a[3], b[3];
    for (i = 0; i < 3; i++) {
        a[i] = 7 + rnd(2);
        b[i] = 19 + rnd(2);
        platform(l, rows[i], 1, a[i]);
        platform(l, rows[i], b[i], 26);
    }
    for (i = 0; i < 3; i++) {
        ladder(l, (i & 1) ? 1 + rnd(2) : a[i] - 1 - rnd(2), rows[i]);
        ladder(l, (i & 1) ? 26 - rnd(2) : b[i] + 1 + rnd(2), rows[i]);
        put(l, 3 + rnd(2), rows[i], get(l, 3, rows[i]) == T_LADDER ? T_LADDER : T_SOLID);
        if (get(l, 23, rows[i]) == T_BRICK) put(l, 23, rows[i], T_SOLID);
    }
    beam(l, 4, 8, 20);
    beam(l, 7, 8, 20);
    if (rnd(2)) beam(l, 10, 9, 18);
}

static void arch_pyramid(Level *l, int variant)
{
    int j = rnd(3) - 1;
    if (!variant) {
        platform(l, 11, 4 + j, 23 + j);
        platform(l, 8, 8 + j, 19 + j);
        platform(l, 5, 11 + j, 16 + j);
        ladder(l, 6 + j, 11);
        ladder(l, 21 + j - rnd(2), 11);
        ladder(l, 9 + j + rnd(2), 8);
        ladder(l, 17 + j, 8);
        ladder(l, 12 + j + rnd(4), 5);
        trap_ledge(l, 8, 20 + j, 17 + j);
        trap_ledge(l, 11, 3 + j, 6 + j);
        beam(l, 4, 3, 10 + j);
        beam(l, 4, 17 + j, 24);
    } else {
        int i;
        static const int rows[3] = { 5, 8, 11 };
        int w[3];
        for (i = 0; i < 3; i++) {
            w[i] = 4 + i * 3 + rnd(2);
            platform(l, rows[i], 1, w[i]);
            platform(l, rows[i], 27 - w[i], 26);
        }
        for (i = 2; i >= 0; i--) {
            ladder(l, w[i] - 1 - rnd(2), rows[i]);
            ladder(l, 28 - w[i] + rnd(2), rows[i]);
        }
        trap_ledge(l, 8, w[1] + 1, w[1] - 2);
        trap_ledge(l, 5, 26 - w[0], 29 - w[0]);
        beam(l, 4, 2, 25);
        beam(l, 7, w[1] + 1, 26 - w[1]);
    }
}

static void arch_shafts(Level *l, int number)
{
    static const int rows[3] = { 11, 8, 5 };
    int wall[5], i, k, r, j = rnd(3) - 1;
    wall[0] = 0; wall[1] = 7 + j; wall[2] = 14 + j; wall[3] = 20 + j; wall[4] = 27;
    for (i = 1; i <= 3; i++)
        for (r = 4; r <= 11; r++)
            put(l, wall[i], r, ((i + number / 6) & 1) || r % 3 == 0 ? T_SOLID : T_BRICK);
    for (k = 0; k < 4; k++) {
        int s = k == 0 ? 1 : wall[k] + 1;
        int e = k == 3 ? 26 : wall[k + 1] - 1;
        for (i = 0; i < 3; i++) {
            int side = (i + k) & 1;
            int a = s + side, b = e - (1 - side);
            platform(l, rows[i], a, b);
            ladder(l, a + rnd(b - a + 1), rows[i]);
        }
    }
    for (k = 1; k < 3; k++) {
        int s = wall[k] + 1, e = wall[k + 1] - 1;
        int gap = ((1 + k) & 1) ? s : e;
        trap_ledge(l, 8, gap, gap == s ? e - 1 : s + 1);
    }
}

static void arch_islands(Level *l)
{
    static const int rows[3] = { 11, 8, 5 };
    int i;
    for (i = 0; i < 3; i++) {
        int x = 1 + rnd(3), p = rows[i];
        while (x < 24) {
            int len = 3 + rnd(3), gap = 2 + rnd(3), end = x + len - 1;
            if (end > 26) end = 26;
            platform(l, p, x, end);
            ladder(l, x + rnd(end - x + 1), p);
            if (rnd(2)) beam(l, p - 1, end + 1, end + gap);
            x += len + gap;
        }
    }
    for (i = 1; i < 3; i++) {
        int c, p = rows[i];
        for (c = 3; c < 25; c++)
            if (get(l, c - 3, p) == T_BRICK && get(l, c - 1, p) == T_BRICK
                && get(l, c, p) == T_EMPTY && rnd(3) == 0) {
                trap_ledge(l, p, c, c - 3);
                break;
            }
    }
}

static int in_range(int c, int a, int b) { return b >= 0 && c >= a && c <= b; }

static void arch_bunker(Level *l, int number)
{
    static const int rows[3] = { 11, 8, 5 };
    int lo[3] = { -1, -1, -1 }, hi[3] = { -1, -1, -1 };
    int i, k, c, d, y;
    for (i = 0; i < 3; i++) platform(l, rows[i], 1, 26);

    /* vaults: gold in the lower layer, locked in by monolith on both sides */
    for (k = 0; k < (number >= 36 ? 2 : 1); k++) {
        int fi = k == 0 ? 1 : 0;              /* floor row 8, then row 11 */
        y = rows[fi] + 1;
        d = rnd(2) ? 1 : -1;
        c = k == 0 ? 5 + rnd(7) : 17 + rnd(6);
        put(l, c, y, T_BURIED);
        put(l, c + d, y, T_BRICK);
        put(l, c - d, y, T_SOLID);
        put(l, c + 2 * d, y, T_SOLID);
        lo[fi] = c - 3;
        hi[fi] = c + 3;
    }
    for (i = 0; i < 3; i++) {
        for (k = 0; k < 2; k++) {
            int tries;
            for (tries = 0; tries < 60; tries++) {
                c = 1 + k * 13 + rnd(13);
                if (in_range(c, lo[i], hi[i])) continue;
                if (i == 2 && in_range(c, lo[1], hi[1])) continue;
                if (i == 1 && in_range(c, lo[0], hi[0])) continue;
                ladder(l, c, rows[i]);
                break;
            }
        }
        for (k = 0; k < 3; k++) {
            c = 1 + rnd(25);
            if (!in_range(c, lo[i], hi[i]) && get(l, c, rows[i]) == T_BRICK)
                put(l, c, rows[i], T_SOLID);
        }
    }
}

static void place_exit(Level *l, int c)
{
    int r;
    for (r = 0; r < ROWS - 2; r++) {
        int t = get(l, c, r);
        if (t != T_EMPTY && t != T_BEAM) break;
        put(l, c, r, T_EXIT);
    }
}

static int choose_exit(Level *l)
{
    uint8_t seen[NODES];
    Level copy;
    int i, start = rnd(COLS);
    for (i = 0; i < COLS; i++) {
        int c = (start + i * 5) % COLS;       /* 5 is coprime with 28 */
        copy = *l;
        place_exit(l, c);
        if (get(l, c, 0) == T_EXIT && get(l, c, 1) == T_EXIT) {
            reach_from(l, ID(l->spawn_c, l->spawn_r), 1, seen);
            if (seen[ID(c, 0)]) return 1;
        }
        *l = copy;
    }
    return 0;
}

static int pick_gold(Level *l, int kind, int want, const uint8_t *fwd, const uint8_t *back)
{
    int cand[NODES], n = 0, c, r, placed = 0;
    for (r = 2; r <= 13; r++)
        for (c = 0; c < COLS; c++) {
            int t = get(l, c, r), b = get(l, c, r + 1), ok = 0;
            if (kind == 0) ok = t == T_EMPTY && b == T_PHANTOM && phantom_gold_ok(l, c, r, fwd, back);
            if (kind == 1) ok = t == T_BRICK && r < 13 && buried_ok(l, c, r, fwd, back);
            if (kind == 2) ok = t == T_EMPTY && (b == T_BRICK || b == T_SOLID)
                             && fwd[ID(c, r)] && back[ID(c, r)]
                             && !(r == l->spawn_r && c > l->spawn_c - 3 && c < l->spawn_c + 3);
            if (ok) cand[n++] = ID(c, r);
        }
    while (placed < want && n > 0) {
        int i = rnd(n), u = cand[i], uc = u % COLS, ur = u / COLS;
        cand[i] = cand[--n];
        if (get(l, uc - 1, ur) == T_GOLD || get(l, uc + 1, ur) == T_GOLD) continue;
        if (get(l, uc, ur) == T_BRICK && kind != 1) continue;
        put(l, uc, ur, kind == 1 ? T_BURIED : T_GOLD);
        placed++;
    }
    return placed;
}

static void place_enemies(Level *l, int number, const uint8_t *fwd)
{
    int want = number <= 4 ? 2 : number <= 24 ? 3 : number <= 64 ? 4 : 5;
    int cand[NODES], n = 0, c, r, i;
    for (r = 1; r <= 10; r++)
        for (c = 0; c < COLS; c++) {
            int t = get(l, c, r);
            int dist = (c > l->spawn_c ? c - l->spawn_c : l->spawn_c - c) + l->spawn_r - r;
            if ((t == T_EMPTY || t == T_BEAM || t == T_LADDER) && dist >= 9
                && supported(l, c, r, 0) && (fwd[ID(c, r)] || r <= 2))
                cand[n++] = ID(c, r);
        }
    l->enemy_count = 0;
    while (l->enemy_count < want && n > 0) {
        int k = rnd(n), u = cand[k], ok = 1;
        cand[k] = cand[--n];
        for (i = 0; i < l->enemy_count; i++) {
            int dc = u % COLS - l->enemy_c[i], dr = u / COLS - l->enemy_r[i];
            if (dc * dc + dr * dr < 9) ok = 0;
        }
        if (!ok) continue;
        l->enemy_c[l->enemy_count] = u % COLS;
        l->enemy_r[l->enemy_count] = u / COLS;
        l->enemy_count++;
    }
}

static int build_once(int number, int attempt, Level *l)
{
    uint8_t fwd[NODES], back[NODES];
    int arch = number % 6, c, want, have = 0, i;

    seed_state = 0x9E3779B9u ^ ((uint32_t)number * 2654435761u) ^ ((uint32_t)attempt * 40503u);
    if (!seed_state) seed_state = 1;
    for (i = 0; i < 8; i++) rnd(2);

    memset(l, 0, sizeof(*l));
    platform(l, 14, 0, COLS - 1);
    for (c = 0; c < COLS; c++) put(l, c, 15, T_SOLID);
    for (i = 0; i < 3; i++) put(l, 1 + rnd(26), 14, T_SOLID);

    switch (arch) {
    case 0: arch_arena(l); break;
    case 1: arch_towers(l); break;
    case 2: arch_pyramid(l, (number / 6) & 1); break;
    case 3: arch_shafts(l, number); break;
    case 4: arch_islands(l); break;
    default: arch_bunker(l, number); break;
    }
    beam(l, 2, 2 + rnd(4), 11 + rnd(3));
    beam(l, 2, 15 + rnd(3), 22 + rnd(4));

    l->spawn_r = 13;
    l->spawn_c = 13;
    for (i = 0; i < COLS; i++) {
        c = 13 + ((i & 1) ? (i + 1) / 2 : -(i / 2));
        if (get(l, c, 13) == T_EMPTY && floor_t(get(l, c, 14))) { l->spawn_c = c; break; }
    }

    if (!choose_exit(l)) return 0;

    reach_from(l, ID(l->spawn_c, l->spawn_r), 0, fwd);
    reach_to(l, ID(l->spawn_c, l->spawn_r), back);

    for (c = 0; c < NODES; c++)                 /* pre-built vaults */
        if (l->tile[c / COLS][c % COLS] == T_BURIED) {
            if (!buried_ok(l, c % COLS, c / COLS, fwd, back)) return 0;
            have++;
        }

    want = 6 + number / 14;
    have += pick_gold(l, 0, 2, fwd, back);
    have += pick_gold(l, 1, (arch == 1 || arch == 5) ? 3 : 1, fwd, back);
    have += pick_gold(l, 2, want - have, fwd, back);
    place_enemies(l, number, fwd);

    return have >= want - 1 && l->enemy_count >= 2 && level_validate(l);
}

void level_build(int number, Level *out)
{
    int attempt;
    if (number < 1) number = 1;
    if (number > LEVEL_COUNT) number = LEVEL_COUNT;
    for (attempt = 0; attempt < 200; attempt++)
        if (build_once(number, attempt, out)) return;
}

int level_lives(int number)
{
    return number <= 20 ? 5 : number <= 50 ? 4 : 3;
}
