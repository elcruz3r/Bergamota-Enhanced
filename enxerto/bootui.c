/*
 * Branded boot screen, see bootui.h. Layout for a 1080-wide a8r8g8b8 framebuffer; all
 * positions derive from FB_W/FB_H so sweet (2400) and beryllium (2246) both work. The block
 * (logo, title, bar, status) is centred between the notch area and the log window.
 */
#include "bootui.h"
#include "console.h"

#include "artdraw.h"
#include "trans.h"

#ifndef BOOTUI_LOG
#define BOOTUI_LOG	0	/* logo only; the log is recorded and shown if the boot fails */
#endif

#define LOG_SCALE	2
#define LOG_ROWS	24
#define LOG_Y		(FB_H - 24 - LOG_ROWS * 16 * LOG_SCALE)

/* tools/identity/IDENTITY.md: wordmark, subtitle, progress and status at the top; the iOS generation's giant white
 * numerals behind the Newton portrait, which stands on the bottom edge. */
#define WORD_Y		205
#define SUB_Y		350
#define BOOT_SHARE	NF_BOOT
#define STATUS_Y	400		/* the stage, or why it failed */
#define PORTRAIT_W	1000
#define PORTRAIT_X	((FB_W - PORTRAIT_W) / 2)
#define NUM_LIFT	150

#ifdef BOARD_BERYLLIUM
#define DEVICE_NAME	"POCO F1"
#else
#define DEVICE_NAME	"REDMI NOTE 10 PRO"
#endif

static int active;
static unsigned filled;		/* permille of the numerals that is lime */
static int num_x, num_y;

/* The ground with the giant numerals and the portrait, as every identity screen starts. */
void bootui_scene(int portrait_x, int portrait_w, int numerals_x, int numerals_lift, enum art_image numerals)
{
	int ph = art_portrait_h(portrait_w), py = FB_H - ph;
	art_ground(0, 0, FB_W, FB_H);
	art_image(numerals, numerals_x, py - numerals_lift, NF_DIM);
	art_portrait(portrait_x, py, portrait_w);
	art_image(ART_WORDMARK, (FB_W - art_image_w(ART_WORDMARK)) / 2, WORD_Y, ID_PAPER);
}

static void status(uint32_t fg, const char *s)
{
	art_ground(0, STATUS_Y, FB_W, art_text_h(ART_MONO30));
	art_text_centered(ART_MONO30, STATUS_Y, fg, s);
}

void bootui_init(volatile uint32_t *scratch, uint64_t (*now_ms)(void))
{
	enum art_image num = art_ios_numerals();
	volatile uint32_t *fb = con_fb;
	if (scratch)
		con_fb = scratch;	/* compose in cached memory, then move to the finished picture */
	num_x = (FB_W - art_image_w(num)) / 2;
	num_y = FB_H - art_portrait_h(PORTRAIT_W) - NUM_LIFT;
	bootui_scene(PORTRAIT_X, PORTRAIT_W, num_x, NUM_LIFT, num);
	art_text_centered(ART_MONO30, SUB_Y, STAGE_MUTED, num == ART_NUM_18 ? "iOS 18 / " DEVICE_NAME : "iOS 26 / " DEVICE_NAME);
	art_text_centered(ART_MONO30, STATUS_Y, ID_PAPER, "Memuat iOS");
	if (scratch) {
		trans_show(fb, (const uint32_t *)scratch, (struct tr_work *)((uintptr_t)scratch + TR_BYTES), now_ms);
		for (unsigned i = 0; i < TR_ROOM / 8; i++)	/* the kernel's memory goes back empty */
			((volatile uint64_t *)scratch)[i] = 0;
		con_fb = fb;
	}
	filled = 0;
	con_set_bg(BG_BOOT);
	con_set_scale(LOG_SCALE);
	con_window(BOOTUI_LOG ? LOG_Y : 0, BOOTUI_LOG ? LOG_ROWS : -1);
	if (BOOTUI_LOG)
		con_replay();	/* lines printed before the boot screen existed (e.g. usb_power_up) */
	active = 1;
}

/* The bootloader is the first BOOT_SHARE permille of the wait; the kernel fills the rest (numfill.h). The picture stays. */
void bootui_progress(unsigned permille, const char *s)
{
	(void)s;
	unsigned now = permille * BOOT_SHARE / 1000;
	if (permille >= 1000 && filled < BOOT_SHARE)	/* the loader's last call, right before it jumps; stays until iOS draws */
		status(ID_PAPER, "Menyalakan iOS");
	now -= now % 10;	/* every step reads the numerals back from the slow panel memory: 10 steps, not 90 */
	if (now <= filled)
		return;
	nf_fill(con_fb, FB_STRIDE / 4, num_x, num_x + art_image_w(art_ios_numerals()), num_y, num_y + art_image_h(art_ios_numerals()), filled, now);
	filled = now;
}

void bootui_mib(const char *label, uint64_t done, uint64_t total, unsigned from, unsigned to)
{
	bootui_progress(total ? from + (unsigned)((uint64_t)(to - from) * (done > total ? total : done) / total) : from, label);
}

void bootui_fail(const char *msg)
{
	status(STAGE_ALERT, msg);
}

int bootui_active(void)
{
	return active;
}
