/* uji-trans.c: host check + preview frames of trans.h with a fake clock: raw rgb24 540x1123 frames at 60 fps on stdout */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bootui.h"
#include "console.h"
#include "fbui.h"
#include "charge.h"
#include "artdraw.h"
#include "host_stub.h"
#include "trans.h"
static uint32_t fb[FB_W * FB_H] __attribute__((aligned(16))), next[TR_BYTES / 4] __attribute__((aligned(16))), guard[4]; static struct tr_work room[1]; static uint64_t clk, last;
static void frame(void) { static unsigned char o[540 * 1123 * 3]; unsigned char *p = o;
	for (int y = 0; y < 1123; y++) for (int x = 0; x < 540; x++) { uint32_t *q = &fb[y * 2 * FB_W + x * 2]; for (int s = 16; s >= 0; s -= 8) *p++ = ((q[0] >> s & 255) + (q[1] >> s & 255) + (q[FB_W] >> s & 255) + (q[FB_W + 1] >> s & 255)) / 4; }
	fwrite(o, 1, sizeof o, stdout); }
static uint64_t tick(void) { uint64_t c = clk; if (c >= last + 16) { frame(); last = c; } clk += 8; return c; }
static uint64_t stuck(void) { return 5; }
static void hold(int n) { while (n--) frame(); }
static void show(void) { con_fb = fb; clk = last = 1000; trans_show(fb, next, room, tick); assert(!memcmp(fb, next, sizeof fb)); fprintf(stderr, "transisi %d ms, hasil sama\n", (int)(clk - 1000)); }
int main(void) { struct charge_view v = { CHARGE_CHARGING, 62, 4120, 1100, 1 };
	guard[0] = 0x55; hold(20);
	con_fb = next; charge_ui_redraw(&v); show(); hold(50);
	v.soc = 63; con_fb = next; charge_ui_redraw(&v); show(); hold(40);
	con_fb = next; fbui_init("charging"); show(); hold(50);
	con_fb = next; bootui_init(0, 0); show(); hold(50);
	memset(fb, 0x11, sizeof fb); trans_show(fb, next, room, stuck); assert(!memcmp(fb, next, sizeof fb)); fprintf(stderr, "jam macet: selesai\n"); return 0; }
