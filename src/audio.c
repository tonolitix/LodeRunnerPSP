#include <pspaudio.h>
#include <pspkernel.h>
#include "audio.h"
static const short seq[5][9]={{900,700,500,350,250,180},{1200,1800},{523,659,784,1047,784,1047,1319},{800,600,450,300,200,120},{392,392,370,330,0,294,262,196}};
static const int len[5]={25,50,90,80,250};
static volatile int cur=-1,restart;
static int thread(SceSize n,void*p){
 static short buf[1024];
 int ch=sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL,512,PSP_AUDIO_FORMAT_STEREO),t=0,ph=0;
 while(1){
  for(int i=0;i<512;i++){
   int v=0;
   if(restart){restart=0;t=0;}
   if(cur>=0){
    int k=t++/(len[cur]*44);
    if(k>=9||(!seq[cur][k]&&!(cur==4&&k==4)))cur=-1;
    else if(seq[cur][k]){ph=(ph+seq[cur][k])%44100;v=ph<22050?5000:-5000;}
   }
   buf[2*i]=buf[2*i+1]=v;
  }
  sceAudioOutputBlocking(ch,PSP_AUDIO_VOLUME_MAX,buf);
 }
 return 0;
}
void audio_init(void){
 int id=sceKernelCreateThread("beeper",thread,0x12,0x4000,PSP_THREAD_ATTR_USER,0);
 if(id>=0)sceKernelStartThread(id,0,0);
}
void audio_play(int id){cur=id;restart=1;}
