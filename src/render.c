#include <pspgu.h>
#include <pspdisplay.h>
#include <stdio.h>
#include <string.h>
#include "game.h"
#include "render.h"
typedef struct{unsigned c;short x,y,z;}V;
static unsigned __attribute__((aligned(16)))list[262144];
static void box(int x,int y,int w,int h,unsigned c){
 V*v=sceGuGetMemory(2*sizeof(V));
 v[0]=(V){c,x,y,0};v[1]=(V){c,x+w,y+h,0};
 sceGuDrawArray(GU_SPRITES,GU_COLOR_8888|GU_VERTEX_16BIT|GU_TRANSFORM_2D,2,0,v);
}
static void text(int x,int y,int k,const char*s){
 static const char*set="ACDEGILMNOPRSTUVY0123456789/:";
 static const short f[]={025755,074447,065556,074647,074557,072227,044447,057755,065555,075557,075744,065655,074717,072222,055557,055552,055222,075557,026227,071747,071717,055711,074717,074757,071111,075757,075717,011244,002020};
 for(;*s;s++,x+=4*k){
  const char*p=strchr(set,*s);
  if(p)for(int i=0;i<15;i++)if(f[p-set]>>(14-i)&1)box(x+i%3*k,y+i/3*k,k,k,0xFFFFFFFF);
 }
}
static void man(const Actor*a,unsigned col){
 int x=16+a->x,y=16+a->y,f=(a->anim/4)&3,d=f==1?3:f==3?1:2;
 int lad=T((a->x+8)/16,(a->y+8)/16)==3&&a->y%16;
 box(x+6,y+1,4,4,col);box(x+6,y+5,4,6,col);
 if(a->fall){box(x+3,y+2,2,6,col);box(x+11,y+2,2,6,col);box(x+5,y+11,2,5,col);box(x+9,y+11,2,5,col);}
 else if(lad){int u=f&1?3:0;box(x+3,y+2+u,3,2,col);box(x+10,y+5-u,3,2,col);box(x+4,y+10+u,3,3,col);box(x+9,y+13-u,3,3,col);}
 else{box(x+3,y+4+d,3,2,col);box(x+10,y+8-d,3,2,col);box(x+6-d,y+11,2,5,col);box(x+8+d,y+11,2,5,col);}
 if(a->dig)box(a->face>0?x+10:x-2,y+7,8,2,col);
}
static void tile(int x,int y,int t){
 if(t==1||t==5||t==7){box(x,y,16,16,0xFF2244AA);for(int i=3;i<16;i+=4){box(x,y+i,16,1,0xFF000000);box(x+((i/4&1)?4:11),y+i-3,1,3,0xFF000000);}}
 if(t==2){box(x,y,16,16,0xFF888888);box(x+1,y+1,14,14,0xFFAAAAAA);for(int i=0;i<4;i++)box(x+3+(i&1)*8,y+3+(i/2)*8,2,2,0xFF444444);}
 if(t==3){box(x+2,y,2,16,0xFFDDDD00);box(x+12,y,2,16,0xFFDDDD00);for(int i=2;i<16;i+=5)box(x+4,y+i,8,2,0xFFDDDD00);}
 if(t==4)box(x,y+2,16,2,0xFFDDDDDD);
 if(t==6){box(x+3,y+10,10,6,0xFF00BBEE);box(x+5,y+8,6,2,0xFF66EEFF);}
}
void render_init(void){
 sceGuInit();sceGuStart(GU_DIRECT,list);
 sceGuDrawBuffer(GU_PSM_8888,(void*)0,512);
 sceGuDispBuffer(480,272,(void*)0x88000,512);
 sceGuScissor(0,0,480,272);sceGuEnable(GU_SCISSOR_TEST);
 sceGuFinish();sceGuSync(0,0);sceDisplayWaitVblankStart();sceGuDisplay(GU_TRUE);
}
void render_frame(void){
 char b[64];
 sceGuStart(GU_DIRECT,list);sceGuClearColor(0xFF000000);sceGuClear(GU_COLOR_BUFFER_BIT);
 if(!state){
  sprintf(b,"RECORD: %d / 100",record?record:1);text(144,80,3,b);
  box(188,150,104,36,0xFF2244AA);text(216,160,3,"PLAY");
 }else{
  sprintf(b,"LVL:%d  GOLD:%d  LIVES:%d  REC:%d",level,left,lives,record);text(20,3,2,b);
  for(int r=0;r<H;r++)for(int c=0;c<W;c++)tile(16+c*16,16+r*16,T(c,r));
  for(int i=0;i<ne;i++)man(&en[i],0xFFFF22AA);
  man(&pl,0xFFFFFFFF);
  if(state==2){
   const char*m[]={"RESUME","RESTART","MENU"};
   box(172,86,136,100,0xFF222222);
   for(int i=0;i<3;i++){if(i==sel)box(180,96+i*28,120,22,0xFF2244AA);text(196,102+i*28,2,m[i]);}
  }
 }
 sceGuFinish();sceGuSync(0,0);sceDisplayWaitVblankStart();sceGuSwapBuffers();
}
