#include <pspkernel.h>
#include <pspctrl.h>
#include <psppower.h>
#include <string.h>
#include "game.h"
#include "render.h"
#include "audio.h"

PSP_MODULE_INFO("LodeRunnerPSP", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

#define SAVE_DIR  "ms0:/PSP/GAME/LodeRunnerPSP"
#define SAVE_FILE SAVE_DIR "/save.dat"
#define SAVE_MAGIC 0x5652534Cu   /* "LSRV" */

typedef struct { uint32_t magic, level, check; } SaveData;

static volatile int alive = 1;
static Game game;

static int exit_callback(int a, int b, void *common)
{
    (void)a; (void)b; (void)common;
    alive = 0;
    return 0;
}

static int callback_thread(SceSize args, void *argp)
{
    int id = sceKernelCreateCallback("exit", exit_callback, 0);
    (void)args; (void)argp;
    sceKernelRegisterExitCallback(id);
    sceKernelSleepThreadCB();
    return 0;
}

static int load_record(void)
{
    SaveData s;
    SceUID f = sceIoOpen(SAVE_FILE, PSP_O_RDONLY, 0777);
    int n;
    if (f < 0) return 1;
    n = sceIoRead(f, &s, sizeof(s));
    sceIoClose(f);
    if (n != (int)sizeof(s) || s.magic != SAVE_MAGIC || s.check != (s.level ^ SAVE_MAGIC)
        || s.level < 1 || s.level > LEVEL_COUNT) return 1;
    return (int)s.level;
}

static void save_record(int level)
{
    SaveData s;
    SceUID f;
    s.magic = SAVE_MAGIC;
    s.level = (uint32_t)level;
    s.check = s.level ^ SAVE_MAGIC;
    sceIoMkdir("ms0:/PSP", 0777);
    sceIoMkdir("ms0:/PSP/GAME", 0777);
    sceIoMkdir(SAVE_DIR, 0777);
    f = sceIoOpen(SAVE_FILE, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (f < 0) return;
    sceIoWrite(f, &s, sizeof(s));
    sceIoClose(f);
}

int main(void)
{
    unsigned int previous = 0xFFFFFFFFu;
    int t = sceKernelCreateThread("callbacks", callback_thread, 0x11, 0xFA0, 0, 0);
    if (t >= 0) sceKernelStartThread(t, 0, 0);

    scePowerSetClockFrequency(333, 333, 166);
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_DIGITAL);
    render_init();
    audio_init();
    game_init(&game, load_record());

    while (alive) {
        SceCtrlData in;
        Pad pad;
        unsigned int now, hit;
        memset(&pad, 0, sizeof(pad));
        sceCtrlPeekBufferPositive(&in, 1);
        now = in.Buttons;
        hit = now & ~previous;
        previous = now;
        pad.up = (now & PSP_CTRL_UP) != 0;
        pad.down = (now & PSP_CTRL_DOWN) != 0;
        pad.left = (now & PSP_CTRL_LEFT) != 0;
        pad.right = (now & PSP_CTRL_RIGHT) != 0;
        pad.hit_up = (hit & PSP_CTRL_UP) != 0;
        pad.hit_down = (hit & PSP_CTRL_DOWN) != 0;
        pad.hit_cross = (hit & PSP_CTRL_CROSS) != 0;
        pad.hit_triangle = (hit & PSP_CTRL_TRIANGLE) != 0;
        pad.hit_start = (hit & PSP_CTRL_START) != 0;

        game_update(&game, &pad, 1.0f / 60.0f);
        if (game.record_dirty) {
            save_record(game.record);
            game.record_dirty = 0;
        }
        render_frame(&game);
    }

    audio_shutdown();
    render_shutdown();
    sceKernelExitGame();
    return 0;
}
