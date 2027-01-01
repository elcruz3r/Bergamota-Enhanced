#pragma once
/*
 * The boot progress of the dark theme: the giant numerals are drawn in NF_DIM and turn lime from the bottom up, the
 * edge in halftone dots. The picture itself says what to recolour: only NF_DIM is greener than blue and this dark, so
 * no coverage map is needed. Integer only and no includes but stdint: Enxerto and the kernel can share this file.
 */
#include <stdint.h>

#define NF_GROUND	0xff0b0b0bU
#define NF_DIM		0xff2a2e1bU	/* g - b = 19: the blend weight of an anti-aliased pixel is (g - b) / 19 */
#ifndef NF_LIME
#define NF_LIME		0xffd7e98aU
#endif
#define NF_CAMPUR(s, a)	((uint32_t)(0x0b + ((int)(NF_LIME >> (s) & 255) - 0x0b) * (a) / 19) << (s))
#define NF_BAND		160
#define NF_CELL		20
#define NF_BOOT		100	/* permille Enxerto fills; the kernel does the rest */

/* Is (x, y) lime when the rows top..bot are `permille` full? */
static inline int nf_on(int x, int y, int top, int bot, unsigned permille)
{
	int front = bot - (int)((unsigned)(bot - top + NF_BAND) * permille / 1000);	/* first row with dots */
	int d = y - front, dx, dy, r;

	if (d >= NF_BAND)
		return 1;
	if (d <= 0)
		return 0;
	dy = y % NF_CELL;
	dx = (x + (y / NF_CELL & 1) * (NF_CELL / 2)) % NF_CELL * 2 + 1 - NF_CELL;	/* half px from the dot's centre */
	dy = dy * 2 + 1 - NF_CELL;
	r = d * 30 / NF_BAND;		/* half px; past the cell's corner (28.3) at the end of the band */
	return dx * dx + dy * dy <= r * r;
}

/* Fill from `was` to `now` permille. Pixels already lime at `was` are left alone, so it can be called any number of times. */
static inline void nf_fill(volatile uint32_t *fb, int stride_px, int x0, int x1, int top, int bot, unsigned was, unsigned now)
{
	int y0;

	if (now > 1000)
		now = 1000;
	if (now <= was)
		return;
	y0 = bot - (int)((unsigned)(bot - top + NF_BAND) * now / 1000);
	for (int y = y0 > top ? y0 : top; y < bot; y++) {
		volatile uint32_t *row = fb + (long)y * stride_px;
		if (was && nf_on(0, y, top, bot, was) && y - (bot - (int)((unsigned)(bot - top + NF_BAND) * was / 1000)) >= NF_BAND)
			break;		/* this row and all below were full already */
		for (int x = x0; x < x1; x++) {
			uint32_t p = row[x];
			int g = p >> 8 & 255, b = p & 255, a = g - b;
			if (a <= 0 || a > 19 || g > 0x2e || !nf_on(x, y, top, bot, now) || (was && nf_on(x, y, top, bot, was)))
				continue;
			row[x] = 0xff000000U | NF_CAMPUR(16, a) | NF_CAMPUR(8, a) | NF_CAMPUR(0, a);
		}
	}
}

/*
 * The kernel's half. Reading the panel's memory is slow, so its first part copies the blend weights of the dim pixels to
 * `mask` (w bytes a row) a few rows at a time; filling then only writes to the panel. A lit pixel leaves the mask.
 */
static inline unsigned nf_scan(const volatile uint32_t *fb, int stride_px, int x0, int x1, int top, int bot, int row0, int row1, uint8_t *mask)
{
	unsigned n = 0;

	for (int y = row0; y < row1; y++)
		for (int x = x0; x < x1; x++) {
			uint32_t p = fb[(long)y * stride_px + x];
			int g = p >> 8 & 255, b = p & 255, a = g - b;
			if (a <= 0 || a > 19 || g > 0x2e || nf_on(x, y, top, bot, NF_BOOT))
				a = 0;
			mask[(long)(y - top) * (x1 - x0) + x - x0] = (uint8_t)a;
			n += a == 19;
		}
	return n;
}

static inline void nf_fill_mask(volatile uint32_t *fb, int stride_px, int x0, int x1, int top, int bot, uint8_t *mask, unsigned was, unsigned now)
{
	int y0 = bot - (int)((unsigned)(bot - top + NF_BAND) * now / 1000);
	int y1 = bot - (int)((unsigned)(bot - top + NF_BAND) * was / 1000) + NF_BAND;	/* full already from here down */

	for (int y = y0 > top ? y0 : top; y < bot && y < y1; y++) {
		uint8_t *m = mask + (long)(y - top) * (x1 - x0);
		for (int x = x0; x < x1; x++, m++) {
			int a = *m;
			if (!a || !nf_on(x, y, top, bot, now))
				continue;
			*m = 0;
			fb[(long)y * stride_px + x] = 0xff000000U | (uint32_t)(0x0b + (0xd7 - 0x0b) * a / 19) << 16 |
				(uint32_t)(0x0b + (0xe9 - 0x0b) * a / 19) << 8 | (uint32_t)(0x0b + (0x8a - 0x0b) * a / 19);
		}
	}
}

/* Permille shown `ms` after the kernel's display driver started. iOS draws first about 32 s in; slower near the end, so
 * a slow boot does not stand at full for long. An estimate, not real progress. */
static inline unsigned nf_curve(unsigned ms)
{
	if (ms < 28000)
		return NF_BOOT + (950 - NF_BOOT) * ms / 28000;
	return ms < 40000 ? 950 + 50 * (ms - 28000) / 12000 : 1000;
}
