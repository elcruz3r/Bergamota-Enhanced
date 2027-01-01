/*
 * The boot menu: Volume Up held while the phone vendor's logo shows (enxerto.c). It is a screen in front of fastboot, exactly like the
 * charging screen (bergamota.h, step): "Fastboot", the info pages and a laptop on the cable all use the code that screen uses.
 * It never writes. Left alone it starts iOS, so a key line that is stuck cannot keep the phone from booting.
 * No static tables of pointers (build.sh rejects ABS64 relocations).
 */
#include <stdint.h>
#include "artdraw.h"
#include "bergamota.h"
#include "charge.h"
#include "charger.h"
#include "console.h"
#include "fastboot.h"
#include "menu.h"
#include "pmic.h"
#include "tema.h"
#include "usb_power.h"

#define POLL_MS		40
#define IDLE_MS		30000
#define PAGE_IDLE_MS	60000		/* the info and log pages are there to be read */
#define KEY_VOLUP	4u		/* next to PMIC_KEY_POWER and PMIC_KEY_VOLDN */

enum { M_IOS, M_INFO, M_FASTBOOT, M_TEMA, M_WARNA, M_OFF, M_ITEMS };

/* the cards of the info page (charge.c) */
#define CARD_X		104
#define CARD_Y(i)	(440 + (i) * 196)
#define CARD_W		(FB_W - 2 * CARD_X)
#define CARD_H		168
#define CARD_BG		0xff262624U
#define MARK_X		(CARD_X + 24)	/* the lime mark of the chosen card */
#define MARK_W		12
#define NOTE_Y		(CARD_Y(M_ITEMS) + 10)
#define HINT_Y		(FB_H - 150)
#define HINT2_Y		(FB_H - 50)

static uintptr_t g_dtb;
static int cas;				/* in front of the charging screen: the last card and 30 s without a key lead back there */
static int sel, page;			/* the chosen card; 0 = menu, 1 = info, 2 = log */
static char note[48];			/* why the last choice did not work (an array: no ABS64 pointer) */
static struct charge_view view;
static uint64_t last_poll, last_input;
static unsigned raw = ~0u, seen = ~0u;	/* last sample; keys seen down since all were up. ~0: down since before this screen */

static uint64_t ms_now(void)
{
	uint64_t t, f;
	__asm__ volatile("isb; mrs %0, cntpct_el0" : "=r"(t) : : "memory");
	__asm__ volatile("mrs %0, cntfrq_el0" : "=r"(f));
	return t / (f / 1000);
}

/* ---- drawing ---- */

/* The mark and the title: all that changes when the choice moves, small enough to draw in place with the MMU off. */
static const char *judul(int i)
{
	return i == M_IOS ? "Nyalakan iOS" : i == M_INFO ? "Info" : i == M_FASTBOOT ? "Fastboot" : i == M_TEMA ? "Tema" : i == M_WARNA ? "Warna" : cas ? "Kembali" : "Matikan HP";
}

static void draw_title(int i)
{
	int y = CARD_Y(i);

	if (tema != TEMA_KLASIK) {
		tema_menu_baris(i, i == sel, judul(i), i == M_TEMA ? tema_nama(tema) : i == M_WARNA ? warna_nama(warna) : "");
		return;
	}

	con_rect(MARK_X, y + 32, MARK_W, CARD_H - 64, i == sel ? ID_LIME : CARD_BG);
	con_rect(CARD_X + 64, y + 40, 320, art_text_h(ART_MONO30), CARD_BG);
	art_text(ART_MONO30, CARD_X + 64, y + 40, i == sel ? ID_LIME : ID_PAPER,
		 judul(i));
}

/* The keys in lime, what they do in paper. */
static void hint(const char *k1, const char *w1, const char *k2, const char *w2)
{
	int x = (FB_W - art_text_w(ART_MONO22, k1) - art_text_w(ART_MONO22, w1) - art_text_w(ART_MONO22, k2) - art_text_w(ART_MONO22, w2)) / 2;

	art_text(ART_MONO22, x, HINT_Y, ID_LIME, k1);
	art_text(ART_MONO22, x += art_text_w(ART_MONO22, k1), HINT_Y, ID_PAPER, w1);
	art_text(ART_MONO22, x += art_text_w(ART_MONO22, w1), HINT_Y, ID_LIME, k2);
	art_text(ART_MONO22, x += art_text_w(ART_MONO22, k2), HINT_Y, ID_PAPER, w2);
}

static void draw(void)
{
	if (page == 1 && tema != TEMA_KLASIK) {
		charge_tema_info(&view, bg_info.show ? "Power: log iOS" : "Power: kembali", "");
		return;
	}
	if (!page && tema != TEMA_KLASIK) {
		tema_menu(M_ITEMS, note, "Volume: pindah, Power: pilih", cas ? "30 detik tanpa tombol: kembali" : "30 detik tanpa tombol: masuk iOS");
		for (int i = 0; i < M_ITEMS; i++)
			draw_title(i);
		return;
	}
	if (page) {
		charge_ui_page(&view, page);
		con_rect(0, HINT_Y, FB_W, FB_H - HINT_Y, ID_INK);	/* that page's keys are the charging screen's */
		hint("Daya", page == 1 && bg_info.show ? " log" : " kembali", "", "");
		art_text_centered(ART_MONO22, HINT2_Y, STAGE_MUTED, cas ? "Tanpa tombol 60 detik: kembali ke layar cas" : "Tanpa tombol 60 detik: iOS dinyalakan");
		return;
	}
	art_ground(0, 0, FB_W, FB_H);
	art_dissolve(STAGE_PANEL_Y, STAGE_DISSOLVE_H, ID_INK, 0, FB_H);
	con_rect(0, STAGE_PANEL_Y + STAGE_DISSOLVE_H, FB_W, FB_H - STAGE_PANEL_Y - STAGE_DISSOLVE_H, ID_INK);
	art_image(ART_WORDMARK, (FB_W - art_image_w(ART_WORDMARK)) / 2, STAGE_WORD_Y, ID_PAPER);
	art_pill(FB_W / 2, STAGE_PILL_Y, ID_LEAF, ID_PAPER, "MENU");
	for (int i = 0; i < M_ITEMS; i++) {
		art_rrect(CARD_X, CARD_Y(i), CARD_W, CARD_H, 14, CARD_BG);
		draw_title(i);
		art_text(ART_MONO22, CARD_X + 64, CARD_Y(i) + 100, STAGE_MUTED,
			 i == M_IOS ? "lanjut seperti nyala biasa" : i == M_INFO ? "versi terpasang, iOS terakhir, baterai" :
			 i == M_FASTBOOT ? "terima perintah dari laptop" :
			 i == M_TEMA ? (tema == TEMA_NEWTON ? "Newton" : tema == TEMA_BERSIH ? "Bersih" : "Klasik, tekan Daya untuk ganti") :
			 i == M_WARNA ? warna_nama(warna) :
			 cas ? "ke layar cas" : "dengan kabel: bisa kembali ke layar cas");
	}
	art_text_centered(ART_MONO22, NOTE_Y, sel == M_TEMA || sel == M_WARNA ? ID_PAPER : STAGE_ALERT, note);
	hint("Vol - / +", " pindah      ", "Daya", " pilih");
	art_text_centered(ART_MONO22, HINT2_Y, STAGE_MUTED, cas ? "Tanpa tombol 30 detik: kembali ke layar cas" : "Tanpa tombol 30 detik: iOS dinyalakan");
}

static void show(int p, const char *why)
{
	unsigned i = 0;

	page = p;
	for (; why[i] && i < sizeof note - 1; i++)
		note[i] = why[i];
	note[i] = 0;
	bergamota_compose(g_dtb, draw);
	last_input = ms_now();		/* reading storage and drawing took time the user could not use */
}

static void move(int to)
{
	int was = sel;

	if (to < 0 || to >= M_ITEMS)
		return;
	sel = to;
	draw_title(was);
	draw_title(sel);
}

/* ---- keys ---- */

/*
 * A key counts when it is let go and was the only one down since all were up. So: held = once, two together = nothing,
 * held since before this screen (Volume Up, which opens it) = nothing.
 */
static unsigned released(unsigned down)
{
	unsigned k = seen;

	if (down) {
		seen |= down;
		return 0;
	}
	seen = 0;
	return k;
}

static int act(unsigned k)
{
	if (page) {
		if (k == PMIC_KEY_POWER)
			show(page == 1 && bg_info.show ? 2 : 0, "");
		return BG_STAY;
	}
	if (k == PMIC_KEY_VOLDN)
		move(sel + 1);
	if (k == KEY_VOLUP)
		move(sel - 1);
	if (k != PMIC_KEY_POWER)
		return BG_STAY;
	if (sel == M_IOS)
		return BG_QUIT;
	if (sel == M_FASTBOOT)
		return BG_FASTBOOT;
	if (sel == M_TEMA) {
		tema_pilih((tema + 1) % TEMA_N);
		return BG_STAY;
	}
	if (sel == M_WARNA) {
		warna_pilih((warna + 1) % WARNA_N);
		return BG_STAY;
	}
	if (sel == M_OFF && cas)
		return BG_BALIK;
	if (sel == M_OFF) {
		bergamota_power_off();		/* returns only if refused */
		show(0, "HP menolak dimatikan");
	} else if (bergamota_info()) {
		struct pmic_batt b;

		pmic_read_batt(&b);
		charge_view_from(&view, &b);
		show(1, "");
	} else {
		show(0, "Info tidak bisa dibaca");
	}
	return BG_STAY;
}

/* One pass, at most every POLL_MS and without waiting, as charge_step(). */
int menu_step(int op)
{
	uint64_t t = ms_now();

	if (op == BG_GAMBAR)
		show(page, page ? "" : tema_catatan());
	if (op != BG_POLL || t - last_poll < POLL_MS)
		return BG_STAY;
	last_poll = t;
	enxerto_charger_tick(0);
	unsigned k = pmic_keys();
	if (!(k & PMIC_KEY_ERR)) {
		if (pmic_volup())
			k |= KEY_VOLUP;
		if (k != raw) {			/* a state counts after two equal samples; now and then one reads wrong */
			raw = k;
		} else if ((k = released(k))) {
			last_input = t;
			return act(k);
		}
	}
	if (bg_status.kind == FB_ST_RUN)
		last_input = t;			/* the laptop is working on the phone */
	return t - last_input >= (page ? PAGE_IDLE_MS : IDLE_MS) ? (cas ? BG_BALIK : BG_QUIT) : BG_STAY;
}

void menu_awal(uintptr_t dtb, int dari_cas)
{
	g_dtb = dtb;
	cas = dari_cas;
	sel = 0;
	raw = seen = ~0u;
	con_window(0, -1);	/* the log is recorded, not drawn over the menu; the boot screen wants it so too */
	show(0, "");
}

void menu_run(uintptr_t dtb)
{
	int r;

	menu_awal(dtb, 0);
	if (!bergamota_fastboot(dtb, menu_step))
		return;
	show(0, "Fastboot tidak bisa dimulai");
	while ((r = menu_step(BG_POLL)) != BG_QUIT)
		if (r == BG_FASTBOOT) {
			usb_power_up();
			bergamota_fastboot(dtb, 0);	/* returns only when it could not start */
			show(0, "Fastboot tidak bisa dimulai");
		}
}
