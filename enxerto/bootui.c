/*
 * Branded boot screen, see bootui.h. Layout for a 1080-wide a8r8g8b8 framebuffer; all
 * positions derive from FB_W/FB_H so sweet (2400) and beryllium (2246) both work. The block
 * (logo, title, bar, status) is centred between the notch area and the log window.
 */
static unsigned nf_lime = 0xffd7e98aU;	/* the fill's colour: the chosen one if the kernel can go on with it */
#define NF_LIME nf_lime
#include "bootui.h"
#include "console.h"

#include "artdraw.h"
#include "tema.h"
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
/* The Newton look: plain ground, the header on the left, the sentences on a panel over Newton's coat. The 18 must stay
 * where bootui_scene had it: the kernel finds it at x 17..1062, y 696..1279 (BOOTFILL_* in BergamotaFramebuffer.cpp) and only then fills it and fades to iOS. */
#define TEPI		78
#define LOGO_Y		262
#define SUB7_Y		(LOGO_Y + 120)
#define NEWTON_W	1000		/* 200 cells: 5 whole pixels each, any other width makes a grid in the dots */
#define NEWTON_Y	1052
#define ALAS_Y		1934
#define KETERANGAN	0xffc9c8bfU
#ifndef VERSI
#define VERSI		"uji"	/* the release's number, -DVERSI; reading it from the storage would cost boot time */
#endif
#define BERSIH_Y	1420		/* the sentences of the Bersih look, right under the 18 */
#define KALIMAT_W	700		/* wider than every sentence but a reason of failure, which comes last */

#ifdef BOARD_BERYLLIUM
#define DEVICE_NAME	"Poco F1"
#define DEVICE_KLASIK	"POCO F1"
#else
#define DEVICE_NAME	"REDMI NOTE 10 PRO"
#define DEVICE_KLASIK	DEVICE_NAME
#endif

static int active;
static unsigned filled;		/* permille of the numerals that is lime */
static int num_x, num_y;
static int penuh;		/* the whole screen fills, not the 18 */

/* The ground with the giant numerals and the portrait, as every identity screen starts. */
void bootui_scene(int portrait_x, int portrait_w, int numerals_x, int numerals_lift, enum art_image numerals)
{
	int ph = art_portrait_h(portrait_w), py = FB_H - ph;
	art_ground(0, 0, FB_W, FB_H);
	art_image(numerals, numerals_x, py - numerals_lift, NF_DIM);
	art_portrait(portrait_x, py, portrait_w);
	art_image(ART_WORDMARK, (FB_W - art_image_w(ART_WORDMARK)) / 2, WORD_Y, ID_PAPER);
}

/* Behind the word m among the boot-args; -1: it is not there. */
static int cari(volatile char *args, int len, const char *m)
{
	for (int i = 1; i < len; i++) {
		int k = 0;
		while (m[k] && i + k < len && args[i + k] == m[k])
			k++;
		if (!m[k] && i + k < len && (args[i + k] == ' ' || !args[i + k]) && args[i - 1] == ' ')
			return i + k;
	}
	return -1;
}

void bootui_isi(volatile char *args, int len)
{
	int i = tema == TEMA_BERSIH ? cari(args, len, "bergamotafb_isi=0") : -1, w = cari(args, len, "bergamotafb_warna=0xd7e98a");

	penuh = i > 0;
	nf_lime = w > 0 ? ID_LIME : 0xffd7e98aU;
	if (active && penuh)
		args[i - 1] = '1';
	for (int k = 0; active && w > 0 && k < 6; k++)
		args[w - 1 - k] = "0123456789abcdef"[nf_lime >> 4 * k & 15];
}

const char *bootui_sub(void)
{
	return art_ios_numerals() == ART_NUM_18 ? "iOS 18 di " DEVICE_NAME ", " VERSI : "iOS 26 di " DEVICE_NAME ", " VERSI;
}

const char *bootui_versi(void)
{
	return "Bergamota " VERSI;
}

static void status(uint32_t fg, const char *s, const char *ket)
{
	int y = tema == TEMA_BERSIH ? BERSIH_Y : ALAS_Y + 72;

	if (tema == TEMA_KLASIK) {
		art_ground(0, STATUS_Y, FB_W, art_text_h(ART_MONO30));
		art_text_centered(ART_MONO30, STATUS_Y, fg, s);
		return;
	}
	con_rect(TEPI - 10, y, KALIMAT_W, 143, NF_GROUND);
	art_kalimat(HURUF_BESAR, TEPI, y, NF_GROUND, fg, s);
	art_kalimat(HURUF_KECIL, TEPI, y + 100, NF_GROUND, KETERANGAN, ket);
}

void bootui_init(volatile uint32_t *scratch, uint64_t (*now_ms)(void))
{
	enum art_image num = art_ios_numerals();
	volatile uint32_t *fb = con_fb;
	if (scratch)
		con_fb = scratch;	/* compose in cached memory, then move to the finished picture */
	num_x = (FB_W - art_image_w(num)) / 2;
	num_y = FB_H - art_portrait_h(PORTRAIT_W) - NUM_LIFT;
	if (tema == TEMA_KLASIK) {
		bootui_scene(PORTRAIT_X, PORTRAIT_W, num_x, NUM_LIFT, num);
		art_text_centered(ART_MONO30, SUB_Y, STAGE_MUTED, num == ART_NUM_18 ? "iOS 18 / " DEVICE_KLASIK : "iOS 26 / " DEVICE_KLASIK);
		art_text_centered(ART_MONO30, STATUS_Y, ID_PAPER, "Memuat iOS");
	} else {
	con_rect(0, 0, FB_W, FB_H, NF_GROUND);
	art_image(num, num_x, num_y, penuh ? ID_PAPER : NF_DIM);
	if (tema == TEMA_NEWTON) {
		art_portrait((FB_W - NEWTON_W) / 2 + 40, NEWTON_Y, NEWTON_W);
		con_rect(0, ALAS_Y, FB_W, FB_H - ALAS_Y, NF_GROUND);
	}
	art_image(ART_WORDMARK, TEPI - 4, LOGO_Y, ID_PAPER);
	art_kalimat(HURUF_KECIL, TEPI, SUB7_Y, NF_GROUND, KETERANGAN, bootui_sub());
	status(ID_PAPER, "Memuat iOS", "Menyalin sistem ke memori");
	}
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
		status(ID_PAPER, "Menyalakan iOS", "Layar kunci muncul sebentar lagi");
	now -= now % 10;	/* every step reads the numerals back from the slow panel memory: 10 steps, not 90 */
	if (now <= filled)
		return;
	if (penuh) {		/* the kernel's rule from the first row on (nf_scan_isi); nothing is written down there, so nothing is read back */
		for (int y = FB_H - (FB_H + NF_BAND) * (int)now / 1000; y < FB_H; y++)
			for (int x = 0; x < FB_W; x++)
				if (nf_on(x, y, 0, FB_H, now) && !(filled && nf_on(x, y, 0, FB_H, filled)))
					con_fb[(long)y * (FB_STRIDE / 4) + x] = NF_LIME;
		filled = now;
		return;
	}
	nf_fill(con_fb, FB_STRIDE / 4, num_x, num_x + art_image_w(art_ios_numerals()), num_y, num_y + art_image_h(art_ios_numerals()), filled, now);
	filled = now;
}

void bootui_mib(const char *label, uint64_t done, uint64_t total, unsigned from, unsigned to)
{
	bootui_progress(total ? from + (unsigned)((uint64_t)(to - from) * (done > total ? total : done) / total) : from, label);
}

void bootui_fail(const char *msg)
{
	if (tema == TEMA_KLASIK)
		status(STAGE_ALERT, msg, "");
	else
		status(STAGE_ALERT, "iOS gagal dimuat", msg);
}

int bootui_active(void)
{
	return active;
}
