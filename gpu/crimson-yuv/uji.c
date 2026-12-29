// Every Y/Cb/Cr value plus odd sizes, against the original scalar loop; the output buffer is guarded.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
void yuv(const uint8_t*,const uint8_t*,uint8_t*,size_t,size_t,size_t,size_t,uint32_t);
static void ref(const uint8_t *y,const uint8_t *c,uint8_t *o,size_t ow,size_t oh,size_t yrow,size_t crow,uint32_t pf){const int video=pf=='420v'||pf=='x420';
 for(size_t j=0;j<oh;j++){const uint8_t *yr=y+yrow*j,*cr=c+crow*(j/2);for(size_t i=0;i<ow;i++){int yy=yr[i],cb=cr[(i/2)*2]-128,cv=cr[(i/2)*2+1]-128;
  if(video){yy=(yy-16)*298;cb=cb*292/256;cv=cv*292/256;}else yy<<=8;const int r=(yy+359*cv+128)>>8,g=(yy-88*cb-183*cv+128)>>8,b=(yy+454*cb+128)>>8;
  o[0]=r<0?0:r>255?255:r;o[1]=g<0?0:g>255?255:g;o[2]=b<0?0:b>255?255:b;o[3]=255;o+=4;}}}
static uint8_t y[512*64],c[512*64],a[512*64*4+64],b[512*64*4+64];
int main(){uint32_t f[]={'420v','420f','x420'};long n=0;
 for(int k=0;k<3;k++)for(int cb=0;cb<256;cb++)for(int cv=0;cv<256;cv++){for(int i=0;i<256;i++){y[i]=i;c[i&~1]=cb;c[i|1]=cv;}
  yuv(y,c,a,256,1,256,256,f[k]);ref(y,c,b,256,1,256,256,f[k]);if(memcmp(a,b,1024)){printf("BEDA %d %d %d\n",k,cb,cv);return 1;}n+=256;}
 for(int t=0;t<4000;t++){size_t w=rand()%300,h=rand()%60;for(size_t i=0;i<sizeof y;i++){y[i]=rand();c[i]=rand();}memset(a,0xA5,sizeof a);memset(b,0xA5,sizeof b);
  yuv(y,c,a,w,h,w+rand()%200,w+2+rand()%200,f[t%3]);srand(t);(void)0;size_t ys=w+7,cs=w+9;memset(a,0xA5,sizeof a);yuv(y,c,a,w,h,ys,cs,f[t%3]);ref(y,c,b,w,h,ys,cs,f[t%3]);
  if(memcmp(a,b,sizeof a)){printf("BEDA ukuran %zux%zu\n",w,h);return 1;}}
 printf("sama persis: %ld piksel semua nilai, 4000 ukuran acak\n",n);}
