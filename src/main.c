#include <pspkernel.h>
#include <pspctrl.h>
#include <psppower.h>
#include "game.h"
#include "render.h"
#include "audio.h"
PSP_MODULE_INFO("LodeRunner",0,1,0);
PSP_MAIN_THREAD_ATTR(PSP_THREAD_ATTR_USER);
static int running=1;
static int on_exit_cb(int a,int b,void*c){running=0;return 0;}
static int cb_thread(SceSize n,void*p){
 sceKernelRegisterExitCallback(sceKernelCreateCallback("exit",on_exit_cb,0));
 sceKernelSleepThreadCB();
 return 0;
}
int main(void){
 int id=sceKernelCreateThread("cb",cb_thread,0x11,0x1000,0,0);
 if(id>=0)sceKernelStartThread(id,0,0);
 scePowerSetClockFrequency(222,222,111);
 audio_init();render_init();game_init();
 SceCtrlData pad;
 unsigned old=PSP_CTRL_CROSS;
 while(running){
  sceCtrlReadBufferPositive(&pad,1);
  game_update(pad.Buttons,pad.Buttons&~old);
  old=pad.Buttons;
  render_frame();
 }
 sceKernelExitGame();
 return 0;
}
