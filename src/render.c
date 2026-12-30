#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspdebug.h>
#include <pspgu.h>
#include <pspgum.h>
#include <string.h>
#include <stdio.h>
#include "game.h"
#include "render.h"

#define BUF_WIDTH  512
#define SCR_WIDTH  480
#define SCR_HEIGHT 272

static unsigned int __attribute__((aligned(16))) list[262144];

static void *fbp0 = (void *)0;
static void *fbp1 = (void *)(0x44000);

typedef struct {
    unsigned int color;
    short x, y, z;
} Vertex2D;

/* ---------- low-level draw helpers (no textures: GU_SPRITES flat-fill) ---------- */

static void draw_rect(int x, int y, int w, int h, unsigned int color) {
    sceGuDisable(GU_TEXTURE_2D);
    Vertex2D *v = (Vertex2D *)sceGuGetMemory(2 * sizeof(Vertex2D));
    v[0].color = color; v[0].x = x;     v[0].y = y;     v[0].z = 0;
    v[1].color = color; v[1].x = x + w; v[1].y = y + h; v[1].z = 0;
    sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, 0, v);
}

static void draw_rect_outline(int x, int y, int w, int h, unsigned int color, int thick) {
    draw_rect(x, y, w, thick, color);
    draw_rect(x, y + h - thick, w, thick, color);
    draw_rect(x, y, thick, h, color);
    draw_rect(x + w - thick, y, thick, h, color);
}

/* ---------- Tile rendering (procedural textures via pixel-pattern rects) ---------- */

#define COL_BG          0xFF221108
#define COL_BRICK_BASE  0xFF1A5FBF
#define COL_BRICK_LINE  0xFF0F3C85
#define COL_SOLID_BASE  0xFF707070
#define COL_SOLID_RIVET 0xFF303030
#define COL_LADDER      0xFFDADA20
#define COL_POLE        0xFFB06A2A
#define COL_GOLD        0xFF20D0F0
#define COL_PHANTOM     COL_BRICK_BASE /* visually identical to brick by design */
#define COL_WHITE       0xFFFFFFFF
#define COL_PURPLE      0xFFD040A0
#define COL_HUD_BG      0xFF101010
#define COL_TEXT        0xFFFFFFFF

static void draw_tile_brick(int px, int py) {
    draw_rect(px, py, TILE_SIZE, TILE_SIZE, COL_BRICK_BASE);
    draw_rect(px, py + 7, TILE_SIZE, 1, COL_BRICK_LINE);
    draw_rect(px, py, 1, 7, COL_BRICK_LINE);
    draw_rect(px + 8, py + 7, 1, 8, COL_BRICK_LINE);
}

static void draw_tile_solid(int px, int py) {
    draw_rect(px, py, TILE_SIZE, TILE_SIZE, COL_SOLID_BASE);
    draw_rect_outline(px, py, TILE_SIZE, TILE_SIZE, COL_SOLID_RIVET, 2);
    draw_rect(px + 3, py + 3, 2, 2, COL_SOLID_RIVET);
    draw_rect(px + 11, py + 3, 2, 2, COL_SOLID_RIVET);
    draw_rect(px + 3, py + 11, 2, 2, COL_SOLID_RIVET);
    draw_rect(px + 11, py + 11, 2, 2, COL_SOLID_RIVET);
}

static void draw_tile_ladder(int px, int py) {
    draw_rect(px + 2, py, 2, TILE_SIZE, COL_LADDER);
    draw_rect(px + 12, py, 2, TILE_SIZE, COL_LADDER);
    draw_rect(px + 2, py + 3, 12, 2, COL_LADDER);
    draw_rect(px + 2, py + 10, 12, 2, COL_LADDER);
}

static void draw_tile_pole(int px, int py) {
    draw_rect(px, py + 6, TILE_SIZE, 3, COL_POLE);
}

static void draw_tile_gold(int px, int py) {
    draw_rect(px + 4, py + 4, 8, 8, COL_GOLD);
    draw_rect_outline(px + 4, py + 4, 8, 8, 0xFF107090, 1);
}

static void draw_tile(int gx, int gy, int t) {
    int px = FIELD_X + gx * TILE_SIZE;
    int py = FIELD_Y + gy * TILE_SIZE;
    switch (t) {
        case TILE_BRICK:      draw_tile_brick(px, py); break;
        case TILE_SOLID:      draw_tile_solid(px, py); break;
        case TILE_LADDER:     draw_tile_ladder(px, py); break;
        case TILE_EXIT_LADDER:draw_tile_ladder(px, py); break;
        case TILE_POLE:       draw_tile_pole(px, py); break;
        case TILE_PHANTOM:    draw_tile_brick(px, py); break; /* indistinguishable by design */
        case TILE_GOLD:       draw_tile_gold(px, py); break;
        case TILE_GOLD_BURIED:draw_tile_brick(px, py); break; /* looks like normal brick */
        default: break; /* empty */
    }
}

/* ---------- Entity (player/enemy) procedural silhouette ---------- */

static void draw_humanoid(int px, int py, int facing, unsigned int color,
                           AnimState anim, int frame) {
    /* bounding box 16x16, built from a handful of rectangles forming a running
       stick-silhouette; mirrored horizontally based on facing. */
    int f = (facing < 0) ? -1 : 1;
    int cx = px + 8;

    #define RX(off) (f > 0 ? (cx + (off)) : (cx - (off) - 2))

    /* head */
    draw_rect(RX(2) - 2, py, 6, 4, color);
    /* torso */
    draw_rect(cx - 2, py + 4, 4, 6, color);

    switch (anim) {
        case ANIM_RUN: {
            int phase = frame & 3;
            int legA = (phase == 0) ? 4 : (phase == 1) ? 2 : (phase == 2) ? 0 : 2;
            int legB = (phase == 0) ? 0 : (phase == 1) ? 2 : (phase == 2) ? 4 : 2;
            draw_rect(RX(-2), py + 10, 2, 6 - (legA > 3 ? 2 : 0), color);
            draw_rect(RX(1),  py + 10, 2, 6 - (legB > 3 ? 2 : 0), color);
            draw_rect(RX(-3), py + 5, 4, 2, color);  /* back arm */
            draw_rect(RX(2),  py + 5, 4, 2, color);  /* front arm */
            break;
        }
        case ANIM_CLIMB: {
            int phase = frame & 1;
            draw_rect(cx - 3, py + 10, 2, 6, color);
            draw_rect(cx + 1, py + 10, 2, 6, color);
            if (phase == 0) {
                draw_rect(cx - 4, py + 3, 3, 2, color);
                draw_rect(cx + 1, py + 6, 3, 2, color);
            } else {
                draw_rect(cx - 4, py + 6, 3, 2, color);
                draw_rect(cx + 1, py + 3, 3, 2, color);
            }
            break;
        }
        case ANIM_FALL: {
            draw_rect(cx - 5, py + 3, 4, 2, color);
            draw_rect(cx + 1, py + 3, 4, 2, color);
            draw_rect(cx - 4, py + 10, 3, 6, color);
            draw_rect(cx + 1, py + 10, 3, 6, color);
            break;
        }
        case ANIM_DIG: {
            draw_rect(RX(2), py + 6, 5, 2, color);
            draw_rect(cx - 2, py + 10, 2, 6, color);
            draw_rect(cx + 1, py + 10, 2, 6, color);
            break;
        }
        case ANIM_IDLE:
        default:
            draw_rect(cx - 2, py + 10, 2, 6, color);
            draw_rect(cx + 1, py + 10, 2, 6, color);
            draw_rect(cx - 3, py + 5, 2, 4, color);
            draw_rect(cx + 1, py + 5, 2, 4, color);
            break;
    }
    #undef RX
}

static void draw_entity(Entity *e, unsigned int color) {
    if (!e->alive) return;
    int px = FIELD_X + (int)e->x;
    int py = FIELD_Y + (int)e->y;
    draw_humanoid(px, py, e->facing, color, e->anim, e->anim_frame);
}

/* ---------- Animation timing (called once per frame before draw) ---------- */

static void tick_anim(Entity *e) {
    e->anim_timer++;
    int speed = (e->anim == ANIM_CLIMB) ? 10 : 8;
    if (e->anim_timer >= speed) {
        e->anim_timer = 0;
        e->anim_frame = (e->anim_frame + 1) & 3;
    }
}

/* ---------- HUD / text screens (pspdebug) ---------- */

static void draw_topbar(Game *g) {
    draw_rect(0, 0, SCR_WIDTH, TOPBAR_H, COL_HUD_BG);
}

static void print_topbar_text(Game *g) {
    pspDebugScreenSetXY(1, 0);
    pspDebugScreenPrintf("LVL:%03d  GOLD:%02d/%02d  REC:%03d",
                          g->current_level + 1,
                          g->gold_total - g->gold_collected,
                          g->gold_total,
                          g->record_level + 1);
}

/* ---------- Public API ---------- */

void render_init(void) {
    sceGuInit();
    sceGuStart(GU_DIRECT, list);
    sceGuDrawBuffer(GU_PSM_8888, fbp0, BUF_WIDTH);
    sceGuDispBuffer(SCR_WIDTH, SCR_HEIGHT, fbp1, BUF_WIDTH);
    sceGuDepthBuffer((void *)0x88000, BUF_WIDTH);
    sceGuOffset(2048 - (SCR_WIDTH / 2), 2048 - (SCR_HEIGHT / 2));
    sceGuViewport(2048, 2048, SCR_WIDTH, SCR_HEIGHT);
    sceGuDepthRange(65535, 0);
    sceGuScissor(0, 0, SCR_WIDTH, SCR_HEIGHT);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuFrontFace(GU_CW);
    sceGuShadeModel(GU_FLAT);
    sceGuFinish();
    sceGuSync(0, 0);

    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);

    pspDebugScreenInit();
}

void render_term(void) {
    sceGuTerm();
}

void render_frame(Game *g) {
    sceGuStart(GU_DIRECT, list);
    sceGuClearColor(COL_BG);
    sceGuClearDepth(0);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);

    switch (g->state) {
        case STATE_MENU: {
            /* field background stays clear; text drawn after GU flush below */
            break;
        }

        case STATE_PLAYING:
        case STATE_PAUSED:
        case STATE_LEVEL_COMPLETE: {
            draw_rect(FIELD_X - 2, FIELD_Y - 2, FIELD_W + 4, FIELD_H + 4, 0xFF000000);
            for (int y = 0; y < GRID_ROWS; y++)
                for (int x = 0; x < GRID_COLS; x++)
                    draw_tile(x, y, g->grid[y][x]);

            tick_anim(&g->player);
            draw_entity(&g->player, COL_WHITE);
            for (int i = 0; i < g->num_enemies; i++) {
                tick_anim(&g->enemies[i]);
                draw_entity(&g->enemies[i], COL_PURPLE);
            }

            draw_topbar(g);
            break;
        }
        case STATE_GAME_OVER:
            break;
    }

    sceGuFinish();
    sceGuSync(0, 0);

    /* Text overlay via pspdebug, written directly into the buffer we just
       finished rendering into (the current GU draw buffer, fbp0). */
    pspDebugScreenSetOffset((int)fbp0);

    switch (g->state) {
        case STATE_MENU:
            pspDebugScreenSetXY(14, 10);
            pspDebugScreenPrintf("RECORD: %d / %d", g->record_level + 1, TOTAL_LEVELS);
            pspDebugScreenSetXY(16, 13);
            pspDebugScreenPrintf("[ PLAY ]");
            pspDebugScreenSetXY(10, 15);
            pspDebugScreenPrintf("Press X (CROSS) to start");
            break;

        case STATE_PLAYING:
            print_topbar_text(g);
            break;

        case STATE_PAUSED:
            print_topbar_text(g);
            pspDebugScreenSetXY(16, 8);
            pspDebugScreenPrintf("PAUSED");
            pspDebugScreenSetXY(14, 10);
            pspDebugScreenPrintf("%c RESUME", g->pause_sel == 0 ? '>' : ' ');
            pspDebugScreenSetXY(14, 11);
            pspDebugScreenPrintf("%c RESTART", g->pause_sel == 1 ? '>' : ' ');
            pspDebugScreenSetXY(14, 12);
            pspDebugScreenPrintf("%c MENU", g->pause_sel == 2 ? '>' : ' ');
            break;

        case STATE_LEVEL_COMPLETE:
            pspDebugScreenSetXY(12, 10);
            pspDebugScreenPrintf("LEVEL %d COMPLETE!", g->current_level + 1);
            pspDebugScreenSetXY(10, 12);
            pspDebugScreenPrintf("Press X to continue");
            break;

        case STATE_GAME_OVER:
            pspDebugScreenSetXY(14, 10);
            pspDebugScreenPrintf("GAME OVER");
            break;
    }

    sceDisplayWaitVblankStart();
    fbp0 = sceGuSwapBuffers();
}
