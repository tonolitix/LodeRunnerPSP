/* All graphics are generated at start-up into one 256x64 texture atlas. */
#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspgu.h>
#include <stdio.h>
#include <string.h>
#include "render.h"

#define OFF_X 16
#define OFF_Y 16
#define TEX_W 256
#define TEX_H 64

#define WHITE  0xFFFFFFFFu          /* ABGR */
#define PURPLE 0xFFE040B0u
#define YELLOW 0xFF20D8FFu
#define GREY   0xFF909090u

enum { A_BRICK, A_SOLID, A_LADDER, A_BEAM, A_GOLD, A_BRACKET_L, A_BRACKET_R, A_WHITE };
enum { F_RUN0, F_RUN1, F_RUN2, F_RUN3, F_CLIMB0, F_CLIMB1, F_HANG0, F_HANG1, F_FALL, F_DIG, F_COUNT };

typedef struct { unsigned short u, v; unsigned int color; short x, y, z; } Vertex;

static unsigned int __attribute__((aligned(16))) atlas[TEX_W * TEX_H];
static unsigned int __attribute__((aligned(16))) list[65536];

/* ------------------------------- sprites --------------------------------- */

#define HEAD \
    "......####......", \
    ".....######.....", \
    ".....####.##....", \
    ".....########...", \
    "......#####....."

static const char *const sprites[F_COUNT][16] = {
    { HEAD,
      "......###.......", "......####......", ".....######.....", "....#.#####.##..",
      "...#..####.##...", "......####......", ".....###.##.....", "....##.....##...",
      "...##.......#...", "..##........#...", "..#.........##.." },
    { HEAD,
      "......###.......", "......####......", "......#####.....", ".....######.....",
      ".....#####.###..", "......####......", "......###.......", "......####......",
      ".....##.##......", ".....#..##......", "........###....." },
    { HEAD,
      "......###.......", "......####......", "....########....", "...#..####..##..",
      "......####...#..", "......####......", ".....##..##.....", ".....##...##....",
      "....##.....##...", "...##.......#...", "..##........##.." },
    { HEAD,
      "......###.......", "......####......", "......#####.....", ".....#####.##...",
      "......########..", "......####......", "......####......", "......##.#......",
      ".....##..#......", ".....#...##.....", "....##..........." },
    { "..##..####......", "..#..######.....", "..#..####.##....", "..#..########...",
      "..##..#####.....", "...##.###.......", "....########....", "......#####.....",
      "......####.##...", "......####..##..", "......####......", ".....##..##.....",
      "....##...####...", "....#...........", "....#...........", "...##..........." },
    { "......####..##..", ".....######..#..", ".....####.##.#..", ".....########.#.",
      "......#####..##.", "......###..##...", "....########....", "...#.#####......",
      "..##..####......", "..#...####......", "......####......", ".....##..##.....",
      "...####...##....", "...........#....", "...........#....", "...........##..." },
    { "...........##...", "..##.......#....", "...#......##....", "...#.####.#.....",
      "...#######.#....", "....#####.##....", ".....########...", ".....######.....",
      "......###.......", "......####......", "......####......", "......####......",
      ".....##.##......", "....##..##......", "....#....##.....", "...##..........." },
    { "...##...........", "....#......##...", "....##.....#....", ".....#####.#....",
      ".....#######....", ".....####.##....", ".....########...", ".....######.....",
      "......###.......", "......####......", "......####......", "......####......",
      "......##.##.....", "......##..##....", ".....##....#....", "...........##..." },
    { ".##...####...##.", ".##..######..##.", "..#..####.##.#..", "..##.########...",
      "...#..#####.#...", "...##.###..##...", "....########....", "......####......",
      "......####......", "......####......", "......####......", ".....##..##.....",
      "....##....##....", "...##......##...", "..##........##..", ".###........###." },
    { HEAD,
      "......###.......", "......####......", "......######....", ".....####..##...",
      "....#.####..##..", "......####...###", "......####..##.#", ".....##..##....#",
      ".....##...##....", "....##....##....", "...###....###..." }
};

static void px(int x, int y, unsigned int color)
{
    if (x >= 0 && x < TEX_W && y >= 0 && y < TEX_H) atlas[y * TEX_W + x] = color;
}

static void area(int x, int y, int w, int h, unsigned int color)
{
    int i, j;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++) px(x + i, y + j, color);
}

/* --------------------------------- font ---------------------------------- */

static const char glyph_set[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:/-";

static const unsigned char font[][7] = {
    {14,17,17,31,17,17,17}, {30,17,17,30,17,17,30}, {14,17,16,16,16,17,14}, {30,17,17,17,17,17,30},
    {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16}, {14,17,16,23,17,17,15}, {17,17,17,31,17,17,17},
    {14,4,4,4,4,4,14},      {7,2,2,2,2,18,12},      {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31},
    {17,27,21,21,17,17,17}, {17,25,21,19,17,17,17}, {14,17,17,17,17,17,14}, {30,17,17,30,16,16,16},
    {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17}, {15,16,16,14,1,1,30},   {31,4,4,4,4,4,4},
    {17,17,17,17,17,17,14}, {17,17,17,17,17,10,4},  {17,17,17,21,21,21,10}, {17,17,10,4,10,17,17},
    {17,17,10,4,4,4,4},     {31,1,2,4,8,16,31},
    {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14},      {14,17,1,2,4,8,31},     {31,2,4,2,1,17,14},
    {2,6,10,18,31,2,2},     {31,16,30,1,1,17,14},   {6,8,16,30,17,17,14},   {31,1,2,4,8,8,8},
    {14,17,17,14,17,17,14}, {14,17,17,15,1,2,12},
    {0,4,0,0,0,4,0},        {1,1,2,4,8,16,16},      {0,0,0,31,0,0,0}
};

static void build_atlas(void)
{
    int x, y, f, i;
    memset(atlas, 0, sizeof(atlas));

    /* brick */
    for (y = 0; y < 16; y++)
        for (x = 0; x < 16; x++) {
            int row = y / 4, shift = (row & 1) ? 4 : 0;
            unsigned int c = 0xFF2858C0u;
            if (y % 4 == 3 || (x + shift) % 8 == 7) c = 0xFF101828u;
            else if (y % 4 == 0) c = 0xFF4880E0u;
            else if (((x * 7 + y * 13) % 11) == 0) c = 0xFF2048A0u;
            px(A_BRICK * 16 + x, y, c);
        }
    /* riveted metal block */
    x = A_SOLID * 16;
    area(x, 0, 16, 16, 0xFF605850u);
    area(x, 0, 16, 2, 0xFFC0B8B0u);
    area(x, 0, 2, 16, 0xFFC0B8B0u);
    area(x, 14, 16, 2, 0xFF302820u);
    area(x + 14, 0, 2, 16, 0xFF302820u);
    for (i = 0; i < 4; i++) {
        int rx = x + ((i & 1) ? 11 : 3), ry = (i & 2) ? 11 : 3;
        area(rx, ry, 2, 2, 0xFFE0E0E0u);
        px(rx + 1, ry + 1, 0xFF202020u);
    }
    /* ladder (white, tinted when drawn) */
    x = A_LADDER * 16;
    area(x + 2, 0, 2, 16, WHITE);
    area(x + 12, 0, 2, 16, WHITE);
    for (y = 2; y < 16; y += 4) area(x + 4, y, 8, 2, WHITE);
    /* beam at y + 2 and its brackets */
    area(A_BEAM * 16, 2, 16, 2, 0xFFD0D0D0u);
    area(A_BEAM * 16, 4, 16, 1, 0xFF606060u);
    area(A_BRACKET_L * 16, 0, 2, 8, 0xFF909090u);
    area(A_BRACKET_L * 16 + 2, 5, 2, 2, 0xFF909090u);
    area(A_BRACKET_R * 16 + 14, 0, 2, 8, 0xFF909090u);
    area(A_BRACKET_R * 16 + 12, 5, 2, 2, 0xFF909090u);
    /* gold bar */
    x = A_GOLD * 16;
    area(x + 4, 9, 8, 2, 0xFF80FFFFu);
    area(x + 3, 11, 10, 2, 0xFF20D0FFu);
    area(x + 2, 13, 12, 3, 0xFF0098D0u);
    px(x + 5, 9, WHITE);
    px(x + 4, 11, WHITE);
    area(A_WHITE * 16, 0, 16, 16, WHITE);

    /* sprites: row 16 faces right, row 32 is the exact mirror */
    for (f = 0; f < F_COUNT; f++)
        for (y = 0; y < 16; y++)
            for (x = 0; x < 16; x++) {
                const char *s = sprites[f][y];
                if (x < (int)strlen(s) && s[x] == '#') {
                    px(f * 16 + x, 16 + y, WHITE);
                    px(f * 16 + 15 - x, 32 + y, WHITE);
                }
            }

    for (i = 0; glyph_set[i]; i++)
        for (y = 0; y < 7; y++)
            for (x = 0; x < 5; x++)
                if (font[i][y] & (16 >> x))
                    px((i % 32) * 8 + x, 48 + (i / 32) * 8 + y, WHITE);
}

/* ------------------------------- drawing --------------------------------- */

static void quad(int u, int v, int uw, int vh, int x, int y, int w, int h, unsigned int color)
{
    Vertex *q = (Vertex *)sceGuGetMemory(2 * sizeof(Vertex));
    q[0].u = u;      q[0].v = v;      q[0].color = color; q[0].x = x;     q[0].y = y;     q[0].z = 0;
    q[1].u = u + uw; q[1].v = v + vh; q[1].color = color; q[1].x = x + w; q[1].y = y + h; q[1].z = 0;
    sceGuDrawArray(GU_SPRITES,
                   GU_TEXTURE_16BIT | GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D,
                   2, 0, q);
}

static void rect(int x, int y, int w, int h, unsigned int color)
{
    quad(A_WHITE * 16 + 2, 2, 8, 8, x, y, w, h, color);
}

static void tile(int id, int x, int y, unsigned int color)
{
    quad(id * 16, 0, 16, 16, x, y, 16, 16, color);
}

static void text(const char *s, int x, int y, int scale, unsigned int color)
{
    for (; *s; s++, x += 6 * scale) {
        const char *p = strchr(glyph_set, *s);
        if (p && *s != ' ') {
            int i = (int)(p - glyph_set);
            quad((i % 32) * 8, 48 + (i / 32) * 8, 5, 7, x, y, 5 * scale, 7 * scale, color);
        }
    }
}

static void text_center(const char *s, int y, int scale, unsigned int color)
{
    text(s, (480 - ((int)strlen(s) * 6 - 1) * scale) / 2, y, scale, color);
}

static void frame_box(int x, int y, int w, int h, unsigned int color)
{
    rect(x, y, w, 2, color);
    rect(x, y + h - 2, w, 2, color);
    rect(x, y, 2, h, color);
    rect(x + w - 2, y, 2, h, color);
}

static void draw_actor(const Actor *a, int digging, unsigned int color)
{
    int f, step = (int)a->anim;
    if (a->is_falling) f = F_FALL;
    else if (digging) f = F_DIG;
    else if (a->is_hanging) f = F_HANG0 + (step & 1);
    else if (a->on_ladder) f = F_CLIMB0 + (step & 1);
    else f = F_RUN0 + (step & 3);
    quad(f * 16, a->facing < 0 ? 32 : 16, 16, 16,
         OFF_X + (int)(a->x + 0.5f), OFF_Y + (int)(a->y + 0.5f), 16, 16, color);
}

static int anchor(const Game *g, int c, int r)
{
    int t;
    if (c < 0 || c >= COLS) return 1;
    t = g->tile[r][c];
    return t == T_BRICK || t == T_SOLID || t == T_LADDER || t == T_BURIED || t == T_PHANTOM;
}

static void draw_field(const Game *g)
{
    int c, r, i;
    for (r = 0; r < ROWS; r++)
        for (c = 0; c < COLS; c++) {
            int x = OFF_X + c * 16, y = OFF_Y + r * 16, t = g->tile[r][c];
            float h = g->hole[r][c];
            if (h > 0.0f) {
                if (t == T_BURIED) tile(A_GOLD, x, y, WHITE);
                if (h < 0.8f) {   /* the brick grows back */
                    int k = (int)((0.8f - h) * 20.0f);
                    quad(A_BRICK * 16, 16 - k, 16, k, x, y + 16 - k, 16, k, WHITE);
                } else if (h > HOLE_TIME - 0.2f) {
                    for (i = 0; i < 6; i++)
                        rect(x + (i * 5) % 14, y + (i * 7) % 6 + (int)((HOLE_TIME - h) * 50.0f),
                             2, 2, 0xFF2858C0u);
                }
                continue;
            }
            switch (t) {
            case T_BRICK: case T_PHANTOM: case T_BURIED: tile(A_BRICK, x, y, WHITE); break;
            case T_SOLID: tile(A_SOLID, x, y, WHITE); break;
            case T_LADDER: tile(A_LADDER, x, y, 0xFFE0C040u); break;
            case T_EXIT: if (g->exit_open) tile(A_LADDER, x, y, 0xFF60FF60u); break;
            case T_BEAM:
                tile(A_BEAM, x, y, WHITE);
                if (anchor(g, c - 1, r)) tile(A_BRACKET_L, x, y, WHITE);
                if (anchor(g, c + 1, r)) tile(A_BRACKET_R, x, y, WHITE);
                break;
            case T_GOLD: tile(A_GOLD, x, y, WHITE); break;
            default: break;
            }
        }
    for (i = 0; i < g->enemy_count; i++)
        draw_actor(&g->enemy[i].a, 0, PURPLE);
    draw_actor(&g->player, g->dig_t > 0.0f, WHITE);
}

static void draw_hud(const Game *g)
{
    char s[24];
    snprintf(s, sizeof(s), "LVL %d", g->level);
    text(s, 20, 1, 2, WHITE);
    snprintf(s, sizeof(s), "GOLD %d", g->gold_left);
    text(s, 140, 1, 2, YELLOW);
    snprintf(s, sizeof(s), "LIVES %d", g->lives);
    text(s, 254, 1, 2, WHITE);
    snprintf(s, sizeof(s), "REC %d", g->record);
    text(s, 376, 1, 2, GREY);
}

static void banner(const char *s, unsigned int color)
{
    rect(120, 114, 240, 44, 0xFF000000u);
    frame_box(120, 114, 240, 44, color);
    text_center(s, 125, 3, color);
}

void render_frame(const Game *g)
{
    sceGuStart(GU_DIRECT, list);
    sceGuClearColor(0xFF000000u);
    sceGuClear(GU_COLOR_BUFFER_BIT);
    sceGuTexMode(GU_PSM_8888, 0, 0, GU_FALSE);
    sceGuTexImage(0, TEX_W, TEX_H, TEX_W, atlas);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuTexFilter(GU_NEAREST, GU_NEAREST);

    if (g->state == ST_MENU) {
        char s[24];
        snprintf(s, sizeof(s), "RECORD: %d / %d", g->record, LEVEL_COUNT);
        text_center(s, 92, 3, WHITE);
        frame_box(176, 144, 128, 44, YELLOW);
        text_center("PLAY", 155, 3, YELLOW);
    } else {
        draw_field(g);
        draw_hud(g);
        if (g->state == ST_PAUSE) {
            static const char *const items[3] = { "RESUME", "RESTART", "MENU" };
            int i;
            rect(160, 80, 160, 112, 0xFF000000u);
            frame_box(160, 80, 160, 112, WHITE);
            for (i = 0; i < 3; i++)
                text_center(items[i], 96 + i * 32, 2, i == g->pause_sel ? YELLOW : GREY);
        } else if (g->state == ST_OVER) {
            banner("GAME OVER", 0xFF4040FFu);
        }
    }
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuSwapBuffers();
}

void render_init(void)
{
    build_atlas();
    sceKernelDcacheWritebackAll();
    sceGuInit();
    sceGuStart(GU_DIRECT, list);
    sceGuDrawBuffer(GU_PSM_8888, (void *)0, 512);
    sceGuDispBuffer(480, 272, (void *)0x88000, 512);
    sceGuOffset(2048 - 240, 2048 - 136);
    sceGuViewport(2048, 2048, 480, 272);
    sceGuScissor(0, 0, 480, 272);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuEnable(GU_TEXTURE_2D);
    sceGuEnable(GU_ALPHA_TEST);
    sceGuAlphaFunc(GU_GREATER, 0, 0xFF);
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);
}

void render_shutdown(void)
{
    sceGuTerm();
}
