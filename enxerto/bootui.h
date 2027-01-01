#pragma once
#include <stdint.h>

/*
 * Branded boot screen ("Bergamota Project"): logo, title, progress bar, status line and a small
 * log window at the bottom (con_str/con_hex* output goes there while it is up). Everything is
 * drawn with aligned 32-bit stores, so it is correct with the MMU off (Device) and on (NC).
 * Build with -DBOOTUI_LOG=0 to hide the log window. Exception screens use plain con_* text.
 */
/* scratch: FB-sized cached memory to compose in, or 0 to draw straight to the screen */
void bootui_init(volatile uint32_t *scratch, uint64_t (*now_ms)(void));	/* scratch: TR_ROOM bytes of cached memory, or 0 */
/* Advance the bar to `permille` (never moves back; only the new part is drawn), set the status line. */
void bootui_progress(unsigned permille, const char *status);
/* Status line "<label> <done> / <total> MiB", bar mapped linearly from `from` to `to` permille. */
void bootui_mib(const char *label, uint64_t done, uint64_t total, unsigned from, unsigned to);
/* Error: red status line, bar stays; the log stays readable. */
void bootui_fail(const char *msg);
int bootui_active(void);
const char *bootui_sub(void);	/* "iOS 18 di Poco F1, v75" */
/* Before bootui_init with the payload's device tree (the extra boot-args are in there): may the whole screen fill, and in another colour? Again with the copy the kernel gets, to tell it so. */
void bootui_isi(volatile char *args, int len);
const char *bootui_versi(void);	/* "Bergamota v75" */
/* The identity's background: ground, giant numerals, the portrait (width portrait_w at portrait_x, standing on the
 * bottom edge) and the wordmark. numerals_lift: how far the numerals start above the portrait's top. */
#include "artdraw.h"
void bootui_scene(int portrait_x, int portrait_w, int numerals_x, int numerals_lift, enum art_image numerals);
