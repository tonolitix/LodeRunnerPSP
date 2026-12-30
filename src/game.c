#include <pspctrl.h>
#include <pspiofilemgr.h>
#include <stdlib.h>
#include "game.h"
#include "levels.h"
#include "audio.h"
#define SAVE "ms0:/PSP/GAME/LodeRunnerPSP/save.dat"
int map[H][W],hole[H][W],ne,lives,level,record,left,state,sel;
Actor pl,en[6];
static int tick;
int T(int c,int r){
 if(c<0||c>=W||r>=H)return 2;
 if(r<0||hole[r][c])return 0;
 return map[r][c]==8?(left?0:3):map[r][c];
}
static int solid(int c,int r){int t=T(c,r);return t==1||t==2||t==7;}
static int wall(int c,int r){return solid(c,r)||T(c,r)==5;}
static int head(int c,int r){
 for(int i=0;i<ne;i++)if(en[i].trap&&en[i].x/16==c&&en[i].y/16==r)return 1;
 return 0;
}
static int held_up(int c,int r){return T(c,r)==3||T(c,r)==4||solid(c,r+1)||T(c,r+1)==3||head(c,r+1);}
static void step(Actor*a,int dx,int dy){
 int c=(a->x+8)/16,r=(a->y+8)/16,ay=a->y%16==0;
 int ladder=T(c,r)==3||(!ay&&T(c,(a->y+15)/16)==3);
 if((a->fall&&!ay)||(ay&&!held_up(c,r))||(!ay&&!ladder)){a->fall=1;a->x=c*16;a->y++;return;}
 a->fall=0;
 if(dy){
  int ok=dy<0?ladder&&(!ay||!wall(c,r-1)):!ay||(!wall(c,r+1)&&(T(c,r+1)==3||T(c,r)==3||T(c,r)==4));
  if(ok){
   if(a->x!=c*16)a->x+=a->x<c*16?1:-1;
   else{if(dy>0&&T(c,r)==4)a->fall=1;a->y+=dy;if(a->y<0)a->y=0;a->anim++;}
   return;
  }
 }
 if(dx){
  a->face=dx;
  if(!ay){a->y+=a->y<r*16?1:-1;return;}
  int n=a->x+dx;
  if(n>=0&&n<=(W-1)*16&&!wall(dx>0?(n+15)/16:n/16,r)){a->x=n;a->anim++;}
 }
}
static void load(void){
 level_load(level,map);
 left=0;
 for(int r=0;r<H;r++)for(int c=0;c<W;c++){hole[r][c]=0;if(map[r][c]==6||map[r][c]==7)left++;}
 pl=(Actor){.x=13*16,.y=14*16,.face=1};
 ne=2+(level-1)/20;if(ne>6)ne=6;
 for(int i=0;i<ne;i++)en[i]=(Actor){.x=(2+i*9%24)*16,.y=(2+3*(i%3))*16,.face=1};
}
static int max_lives(void){return level<=20?5:level<=50?4:3;}
static void save(void){
 sceIoMkdir("ms0:/PSP/GAME/LodeRunnerPSP",0777);
 int f=sceIoOpen(SAVE,PSP_O_WRONLY|PSP_O_CREAT|PSP_O_TRUNC,0777);
 if(f>=0){sceIoWrite(f,&record,4);sceIoClose(f);}
}
void game_init(void){
 int f=sceIoOpen(SAVE,PSP_O_RDONLY,0);
 if(f>=0){sceIoRead(f,&record,4);sceIoClose(f);}
 if(record<0||record>100)record=0;
}
static void die(void){
 if(--lives<=0){audio_play(SND_OVER);lives=max_lives();}else audio_play(SND_DIE);
 load();
}
static void respawn(Actor*e){
 int c;
 do c=rand()%W;while(T(c,2));
 e->x=c*16;e->y=32;e->trap=e->out=e->fall=0;
}
static void think(Actor*e,int*dx,int*dy){
 int c=(e->x+8)/16,r=(e->y+8)/16,pc=(pl.x+8)/16,pr=(pl.y+8)/16,best=999,goal=pc;
 if(pr!=r)for(int s=-1;s<=1;s+=2)for(int k=c;k>=0&&k<W&&!wall(k,r);k+=s){
  int ok=pr<r?T(k,r)==3:!wall(k,r+1);
  int d=abs(k-c)+abs(k-pc)/4;
  if(ok&&d<best){best=d;goal=k;}
  if(!held_up(k,r))break;
 }
 if(pr!=r&&best<999&&abs(e->x-goal*16)<2){*dy=pr<r?-1:1;return;}
 if(e->y%16&&T(c,r)==3){*dy=e->move?e->move:-1;return;}
 *dx=goal*16>e->x?1:goal*16<e->x?-1:0;
}
static void enemy(Actor*e){
 int c=(e->x+8)/16,r=(e->y+8)/16;
 if(e->trap){if(!--e->trap)e->out=32;return;}
 if(e->out){
  if(e->out>16){e->y--;e->out--;return;}
  if(e->out==16){e->face=pl.x>e->x?1:-1;if(wall(c+e->face,r))e->face=-e->face;}
  if(!wall(c+e->face,r)||e->out<16)e->x+=e->face;
  e->out--;return;
 }
 if(hole[r][c]&&e->y%16==0){
  e->trap=150;e->fall=0;e->x=c*16;
  if(e->gold&&T(c,r-1)==0){map[r-1][c]=6;e->gold=0;e->cd=300;}
  return;
 }
 if(tick%8<5){
  int dx=0,dy=0;
  think(e,&dx,&dy);
  if(dy)e->move=dy;
  step(e,dx,dy);
 }
 c=(e->x+8)/16;r=(e->y+8)/16;
 if(e->cd)e->cd--;
 if(!e->gold&&!e->cd&&T(c,r)==6&&map[r+1][c]!=5){map[r][c]=0;e->gold=1;e->cd=300+rand()%300;}
 else if(e->gold&&!e->cd&&e->y%16==0&&T(c,r)==0&&solid(c,r+1)){map[r][c]=6;e->gold=0;e->cd=120;}
}
static void play(unsigned held,unsigned hit){
 int c=(pl.x+8)/16,r=(pl.y+8)/16;
 tick++;
 if(pl.dig)pl.dig--;
 else{
  int tc=c+pl.face,t=T(tc,r+1),a=T(tc,r);
  if((hit&PSP_CTRL_TRIANGLE)&&!pl.fall&&pl.y%16==0&&(t==1||t==7)&&(a==0||a==3||a==6)){
   if(t==7)map[r+1][tc]=6;else hole[r+1][tc]=270;
   pl.x=c*16;pl.dig=15;audio_play(SND_DIG);
  }else step(&pl,held&PSP_CTRL_LEFT?-1:held&PSP_CTRL_RIGHT?1:0,held&PSP_CTRL_UP?-1:held&PSP_CTRL_DOWN?1:0);
 }
 c=(pl.x+8)/16;r=(pl.y+8)/16;
 if(T(c,r)==6&&(map[r+1][c]!=5||pl.fall)){
  map[r][c]=0;
  audio_play(--left?SND_GOLD:SND_EXIT);
 }
 for(int i=0;i<ne;i++){
  enemy(&en[i]);
  if(!en[i].trap&&abs(en[i].x-pl.x)<10&&abs(en[i].y-pl.y)<10){die();return;}
 }
 for(int y=0;y<H;y++)for(int x=0;x<W;x++)if(hole[y][x]&&!--hole[y][x]){
  audio_play(SND_DIG);
  for(int i=0;i<ne;i++)if((en[i].x+8)/16==x&&(en[i].y+8)/16==y)respawn(&en[i]);
  if((pl.x+8)/16==x&&(pl.y+8)/16==y){die();return;}
 }
 if(!left&&pl.y<=0){
  if(level>record){record=level;save();}
  if(level<100){level++;lives=max_lives();load();}else state=0;
 }
}
void game_update(unsigned held,unsigned hit){
 if(state==0){
  if(hit&PSP_CTRL_CROSS){level=record<100?record+1:100;lives=max_lives();load();state=1;}
 }else if(state==1){
  if(hit&PSP_CTRL_START){state=2;sel=0;}else play(held,hit);
 }else{
  if(hit&PSP_CTRL_UP)sel=(sel+2)%3;
  if(hit&PSP_CTRL_DOWN)sel=(sel+1)%3;
  if(hit&PSP_CTRL_START)state=1;
  if(hit&PSP_CTRL_CROSS){if(sel==1)die();state=sel==2?0:1;}
 }
}
