#pragma once
/*
 * The move from one Bergamota screen to the next: halftone dots of the new picture grow in a wave from Newton outwards, each
 * with a dim lime rim. The screen is only written, never read (measured on the phone: 3.6 ms to write it all, 322 ms to read it), and
 * frames are never skipped: a slow CPU makes the wave longer, it can not turn into painting from top to bottom.
 * Which pixels of a dot appear in which of its frames is worked out once, as runs, so a frame costs only the pixels it changes.
 */
#include <stdint.h>
#include "board.h"

#define TR_CELL		36			/* 30 x 63 dots */
#define TR_COLS		((FB_W + TR_CELL - 1) / TR_CELL)
#define TR_ROWS		((FB_H + TR_CELL - 1) / TR_CELL)
#define TR_WAVE		16			/* frames until the farthest dot starts */
#define TR_GROW		9			/* frames a dot grows */
#define TR_RIM		2			/* frames the rim stays */
#define TR_FRAMES	(TR_WAVE + TR_GROW + TR_RIM)
#define TR_FRAME_MS	12
#define TR_LIME		0xffd7e98aU		/* = ID_LIME */
#define TR_BYTES	0x00a00000UL		/* one screen, rounded up */
#define TR_ROOM		(TR_BYTES + 0x4000)	/* what the caller provides: the new picture, then trans_show's own memory */

struct tr_stat { uint32_t ms, frames, work; };	/* last animation: time, frames, the longest frame's own work (ms) */

struct tr_run { uint8_t y, x, n; };
struct tr_work {
	struct tr_run run[TR_GROW + 1][TR_CELL * 4];
	uint16_t runs[TR_GROW + 1];
	uint8_t start[TR_ROWS][TR_COLS];
};

_Static_assert(FB_STRIDE * FB_H <= TR_BYTES, "one screen");
_Static_assert(sizeof(struct tr_work) <= TR_ROOM - TR_BYTES, "work area");
_Static_assert(FB_W % TR_CELL == 0, "whole dots across");

static inline uint32_t tr_rim(uint32_t p)	/* 5/16 lime */
{
	return 0xff000000U | ((((p & 0xff00ff) * 11 + (TR_LIME & 0xff00ff) * 5) >> 4) & 0xff00ff) |
	       ((((p & 0x00ff00) * 11 + (TR_LIME & 0x00ff00) * 5) >> 4) & 0x00ff00);
}

static inline void tr_dot(volatile uint32_t *fb, const uint32_t *next, const struct tr_work *w, int n, int x0, int y0, int rim)
{
	for (int i = 0; i < w->runs[n]; i++) {
		const struct tr_run *q = &w->run[n][i];
		if (i + 8 < w->runs[n])		/* every run is another cache line of next */
			__builtin_prefetch(&next[(y0 + q[8].y) * FB_W + x0 + q[8].x]);
		int y = y0 + q->y, p = y * FB_W + x0 + q->x;
		if (y >= FB_H)
			return;		/* runs go downwards */
		for (int e = p + q->n; p < e; p++)
			fb[p] = rim ? tr_rim(next[p]) : next[p];
	}
}

/* next: the new picture in cached memory; w: cached memory too. */
static inline struct tr_stat trans_show(volatile uint32_t *fb, const uint32_t *next, struct tr_work *w, uint64_t (*now_ms)(void))
{
	const int cx = FB_W / 2, cy = 1000, far = (FB_H - 1000) * (FB_H - 1000) + cx * cx;
	struct tr_stat st = { 0, TR_FRAMES, 0 };
	uint64_t t0 = now_ms();

	for (int n = 0; n <= TR_GROW; n++)
		w->runs[n] = 0;
	for (int y = 0; y < TR_CELL; y++)
		for (int x = 0, was = 0; x < TR_CELL; x++) {
			int dx = 2 * x + 1 - TR_CELL, dy = 2 * y + 1 - TR_CELL, d = dx * dx + dy * dy, n = 1;
			while (n < TR_GROW && n * n * 2 * TR_CELL * TR_CELL < d * TR_GROW * TR_GROW)
				n++;		/* the frame of its dot in which this pixel appears, 1..TR_GROW */
			if (n != was) {
				struct tr_run *q = &w->run[n][w->runs[n]++];
				q->y = (uint8_t)y;
				q->x = (uint8_t)x;
				q->n = 0;
			}
			w->run[n][w->runs[n] - 1].n++;
			was = n;
		}
	for (int r = 0; r < TR_ROWS; r++)
		for (int c = 0; c < TR_COLS; c++) {
			int dx = c * TR_CELL + TR_CELL / 2 - cx, dy = r * TR_CELL + TR_CELL / 2 - cy, d = dx * dx + dy * dy, s = 0;
			while (s < TR_WAVE && s * s * (far / (TR_WAVE * TR_WAVE)) < d)
				s++;
			w->start[r][c] = (uint8_t)s;
		}
	for (int f = 1; f <= TR_FRAMES; f++) {
		uint64_t a = now_ms();
		for (int r = 0; r < TR_ROWS; r++)
			for (int c = 0; c < TR_COLS; c++) {
				int n = f - w->start[r][c];	/* this dot's own frame */
				if (n >= 1 && n <= TR_GROW)
					tr_dot(fb, next, w, n, c * TR_CELL, r * TR_CELL, 1);
				if (n > TR_RIM && n <= TR_GROW + TR_RIM)
					tr_dot(fb, next, w, n - TR_RIM, c * TR_CELL, r * TR_CELL, 0);
			}
		uint64_t b = now_ms();
		if (b - a > st.work)
			st.work = (uint32_t)(b - a);
		/* the frame's time; a clock that stands still must not hang the boot */
		for (int i = 0; i < 2000000 && now_ms() - t0 < (uint64_t)f * TR_FRAME_MS; i++)
			;
	}
	st.ms = (uint32_t)(now_ms() - t0);
	return st;
}
