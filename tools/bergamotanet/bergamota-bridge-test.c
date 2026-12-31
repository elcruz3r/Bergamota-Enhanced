/* bergamota-bridge-test.c: the loop of bl_auto_thread with a made-up room and clock: bridge.c's own conversions, upstream's own policy. On Linux:
 * grep -hE '^static double bl_(nits|position|slider)\(' bergamota-bridge.c > maps.inc && gcc -w -I. bergamota-bridge-test.c -lm && ./a.out */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "brightness_policy.h"
#include "maps.inc"
static struct rb_policy p; static double now=100, t; static int level=364;
static double jalan(double lux,double detik){ for(double e=t+detik;t<e;t+=.1){ if(p.target==0) rb_wake(&p,t,bl_nits(now)); now+=(bl_slider(rb_observe(&p,t,lux))-now)*.1; } level=40+4055*(int)(now*1000+.5)/1000*(int)(now*1000+.5)/1000; return now; }
int main(void){
	for(int q=0;q<=1000;q++){ int l=40+4055*q/1000*q/1000; assert(fabs(bl_position(l)-q/1000.)<.02); } assert(bl_position(0)==0);
	now=bl_position(364); t=1000; double a=jalan(85,10),b=jalan(1,10),c=jalan(2000,10),d=jalan(85,10); printf("room 85 lux %.3f, covered %.3f, lit %.3f, room again %.3f\n",a,b,c,d);
	assert(b<a*.5&&c>a*1.3&&fabs(d-a)<.02&&b>0); double x=now; jalan(90,5); assert(fabs(now-x)<.02);   /* small change: no flicker */
	rb_manual(&p,t,85,bl_nits(.9)); now=.9; jalan(85,20); assert(fabs(now-.9)<.02); puts("a hand-set level is kept"); jalan(1,10); assert(now<.4); puts("ok"); return 0; }
