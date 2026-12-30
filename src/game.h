#pragma once
#define W 28
#define H 16
typedef struct{int x,y,face,fall,anim,trap,out,gold,cd,dig,move;}Actor;
extern int map[H][W],hole[H][W],ne,lives,level,record,left,state,sel;
extern Actor pl,en[6];
void game_init(void);
void game_update(unsigned held,unsigned hit);
int T(int c,int r);
