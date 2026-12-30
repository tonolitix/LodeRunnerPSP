#include <string.h>
#include "levels.h"
static unsigned s;
static int rnd(int n){s=s*1103515245u+12345u;return (s>>16)%n;}
void level_load(int n,int m[H][W]){
 int L[4];
 s=n*7919u;
 memset(m,0,sizeof(int)*W*H);
 for(int c=0;c<W;c++){m[15][c]=2;for(int r=3;r<=12;r+=3)m[r][c]=1;}
 for(int i=0;i<4;i++){
  int r=14-3*i;
  L[i]=1+rnd(8);
  int R=18+rnd(9);
  for(int y=r-2;y<=r;y++)m[y][L[i]]=m[y][R]=3;
 }
 int e=10+rnd(3);
 for(int y=0;y<=2;y++)m[y][e]=8;
 for(int k=0;k<n/12;k++){
  int r=3+3*rnd(4),c=1+rnd(25);
  if(m[r][c]==1)m[r][c]=2;
 }
 int traps=n<10?0:1+n/40;
 for(int i=1;i<4&&traps;i++){
  int r=14-3*i,c=L[i]+3+rnd(3);
  if(m[r][c]||m[r+1][c]!=1)continue;
  for(int x=L[i]+1;x<=c+2;x++)if(!m[r-1][x])m[r-1][x]=4;
  m[r][c]=6;m[r+1][c]=5;traps--;
 }
 for(int k=0;k<1+n/25;k++){
  int r=2+3*rnd(4),c=2+rnd(20),ok=1;
  for(int x=c;x<c+4;x++)if(m[r][x]||m[r+1][x]!=1||(r>2&&m[r-1][x]==3))ok=0;
  if(ok)for(int x=c;x<c+4;x++){m[r][x]=4;m[r+1][x]=0;}
 }
 for(int g=0,t=0;g<5+n/10&&t<999;t++){
  int r=2+3*rnd(5),c=rnd(W);
  if(!m[r][c]&&(m[r+1][c]==1||m[r+1][c]==2)){m[r][c]=6;g++;}
 }
 for(int b=0,t=0;n>=5&&b<1+n/30&&t<999;t++){
  int r=3+3*rnd(4),c=2+rnd(24);
  if(m[r][c]==1&&!m[r-1][c]){m[r][c]=7;b++;}
 }
}
