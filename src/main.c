#include <pspkernel.h>
#include <pspctrl.h>
#include <pspdisplay.h>
#include <string.h>

#include "game.h"
#include "render.h"
#include "levels.h"

PSP_MODULE_INFO("LodeRunnerPSP", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);
PSP_HEAP_SIZE_KB(-1);

static int exit_callback(int arg1, int arg2, void *common) {
    sceKernelExitGame();
    return 0;
}

static int callback_thread(SceSize args, void *argp) {
    int cbid = sceKernelCreateCallback("Exit Callback", exit_callback, NULL);
    sceKernelRegisterExitCallback(cbid);
    sceKernelSleepThreadCB();
    return 0;
}

static int setup_callbacks(void) {
    int thid = sceKernelCreateThread("update_thread", callback_thread, 0x11, 0xFA0, 0, 0);
    if (thid >= 0) sceKernelStartThread(thid, 0, 0);
    return thid;
}

int main(void) {
    setup_callbacks();

    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);

    render_init();
    levels_init();

    Game game;
    game_init(&game);

    unsigned int prev_buttons = 0;

    while (1) {
        SceCtrlData pad;
        sceCtrlReadBufferPositive(&pad, 1);
        unsigned int buttons = pad.Buttons;
        unsigned int pressed = buttons & ~prev_buttons;
        prev_buttons = buttons;

        game_update(&game, buttons, pressed);
        render_frame(&game);
    }

    render_term();
    return 0;
}
