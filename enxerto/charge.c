/*
 * Off-mode charging screen, see charge.h. The stage of artdraw.h, like the Bergamota fastboot screen (fbui.c), with
 * the state of charge as its giant numerals; everything below the 128 px notch area of the 1080-wide a8r8g8b8 FB.
 */
#include "artdraw.h"
#include "bergamota.h"
#include "charge.h"
#include "console.h"
#include "fastboot.h"
#include "fbui.h"
#include "bootui.h"
#include "tema.h"

#define PORTRAIT_W	1000			/* smaller than fastboot's: the percentage stays clear of the hair */
#define NUM_Y		(FB_H - 1710)		/* the giant percentage; its foot just touching the hair */
#define NUM_GAP		6
#define DIGIT_DIM	0xff43473aU	/* the part of the percentage that is not charged yet */
#define PCT_GAP		18
#define IN_X		96
#define IN_W		(FB_W - 2 * IN_X)
#define STATUS_Y	(STAGE_PANEL_Y + 24)
#define SEGS		20			/* the charge bar: 5 % a segment */
#define SEG_GAP		8
#define SEG_W		((IN_W - (SEGS - 1) * SEG_GAP) / SEGS)
#define SEG_H		28
#define SEG_X		((FB_W - SEGS * SEG_W - (SEGS - 1) * SEG_GAP) / 2)
#define BAR_Y		(STATUS_Y + 54)
#define CARD_Y		(BAR_Y + SEG_H + 20)
#define CARD_H		98
#define CARD_GAP	16
#define CARD_W		((SEGS * SEG_W + (SEGS - 1) * SEG_GAP - 2 * CARD_GAP) / 3)
#define CARD_BG		0xff262624U	/* a step above the ink */
#define CARD_AMBER	0xffffc45cU
#define DOT		16
#define NOTICE_Y	(CARD_Y + CARD_H + 14)
#define HINT_Y		(FB_H - 150)
#define DIAG_Y		(FB_H - 96)
#define INFO_HINT_Y	(FB_H - 50)		/* below everything the screen had before */

#define STR_MAX		96

static int cur_valid;			/* numerals/pill/bar/status cache valid */
static unsigned cur_soc;
static enum charge_state cur_state;
static int cur_avail, cur_low, cur_segs, cur_red, cur_proc;
static char cur_status[STR_MAX], cur_card[3][STR_MAX], cur_notice[STR_MAX], cur_diag[2][STR_MAX];
static uint32_t cur_notice_fg, cur_card_color[3];

static void copy(char *d, const char *s)
{
	int i = 0;
	while (s && s[i] && i < STR_MAX - 1) {
		d[i] = s[i];
		i++;
	}
	d[i] = 0;
}

static int same(const char *a, const char *b)
{
	while (*a && *a == *b)
		a++, b++;
	return *a == *b;
}

/* ---- tiny string builder ---- */

struct sb {
	char *d;
	unsigned n, max;
};

static void sb_str(struct sb *b, const char *s)
{
	while (*s && b->n + 1 < b->max)
		b->d[b->n++] = *s++;
	b->d[b->n] = 0;
}

static void sb_u(struct sb *b, unsigned v)
{
	char t[12];
	int n = 0;
	do
		t[n++] = '0' + v % 10;
	while ((v /= 10) && n < 12);
	while (n && b->n + 1 < b->max)
		b->d[b->n++] = t[--n];
	b->d[b->n] = 0;
}

/* "a | b | c" centred, in one mono size. */
static void parts_line(int y, enum art_font f, uint32_t fg, const char *const *p, int n)
{
	char buf[STR_MAX];
	struct sb b = { buf, 0, sizeof buf };
	buf[0] = 0;
	for (int i = 0; i < n; i++) {
		if (i)
			sb_str(&b, "  |  ");
		sb_str(&b, p[i]);
	}
	art_text_centered(f, y, fg, buf);
}

/* ---- the giant percentage: Archivo digits and a small %, in front of the ground, behind the portrait ---- */

static void numerals(const char *digits, int avail, unsigned soc, uint32_t lit)
{
	int dw = art_big_w(digits, NUM_GAP), pw = art_image_w(ART_PCT);
	int with_pct = avail && dw + PCT_GAP + pw <= FB_W - 2 * 40;	/* "100" leaves no room for it */
	int w = dw + (with_pct ? PCT_GAP + pw : 0), x = (FB_W - w) / 2, h = art_big_h();

	art_ground(0, NUM_Y, FB_W, h);
	int full = NUM_Y + h - h * (int)soc / 100;	/* filled from the bottom like the boot screen */
	art_big(x, NUM_Y, NUM_GAP, DIGIT_DIM, digits, NUM_Y, full);
	art_big(x, NUM_Y, NUM_GAP, lit, digits, full, NUM_Y + h);
	if (with_pct)
		art_image(ART_PCT, x + dw + PCT_GAP, NUM_Y + 8, lit == DIGIT_DIM ? lit : ID_PAPER);
	art_stage_front(PORTRAIT_W, NUM_Y, NUM_Y + h);
}

/* The state on the pill, on its band of plain ground. */
static void pill(enum charge_state st, int low, int proc)
{
	int h = art_pill_h();

	art_ground(0, STAGE_PILL_Y, FB_W, h);
	if (proc == FB_ST_RUN)
		art_pill(FB_W / 2, STAGE_PILL_Y, ID_LEAF, ID_PAPER, "BEKERJA");
	else if (proc == FB_ST_OK)
		art_pill(FB_W / 2, STAGE_PILL_Y, ID_LIME, ID_INK, "BERHASIL");
	else if (proc)
		art_pill(FB_W / 2, STAGE_PILL_Y, ID_ALERT, ID_PAPER, "GAGAL");
	else if (st == CHARGE_CHARGING)
		art_pill(FB_W / 2, STAGE_PILL_Y, ID_LEAF, ID_PAPER, "CHARGING");
	else if (st == CHARGE_FULL)
		art_pill(FB_W / 2, STAGE_PILL_Y, ID_LIME, ID_INK, "CHARGED");
	else if (st == CHARGE_UNAVAILABLE)
		art_pill(FB_W / 2, STAGE_PILL_Y, STAGE_TRACK, ID_PAPER, "BATTERY");
	else if (low)
		art_pill(FB_W / 2, STAGE_PILL_Y, ID_ALERT, ID_PAPER, "LOW BATTERY");
	else
		art_pill(FB_W / 2, STAGE_PILL_Y, STAGE_TRACK, ID_PAPER, "NOT CHARGING");
}

/* 20 segments of 5 %, lit in lime (alert red when low and not charging). */
static void bar(int lit, int low, int dari)
{
	/* dari > 0: only the segments that light up now; the whole bar is dear while data moves */
	if (!dari)
		con_rect(IN_X - 8, BAR_Y, IN_W + 16, SEG_H, ID_INK);
	else
		con_rect(SEG_X + dari * (SEG_W + SEG_GAP), BAR_Y, (lit - dari) * (SEG_W + SEG_GAP), SEG_H, ID_INK);
	for (int i = dari; i < (dari ? lit : SEGS); i++)
		art_rrect(SEG_X + i * (SEG_W + SEG_GAP), BAR_Y, SEG_W, SEG_H, 6,
			  i < lit ? (low ? STAGE_ALERT : ID_LIME) : STAGE_TRACK);
}

/* Key hints: the key in lime, what it does in paper. */
static void hints(void)
{
	const char *p[4];	/* filled at run time: a static pointer table would need ABS64 relocations */
	int w = 0, x;

	p[0] = "Vol -";
	p[1] = " fastboot      ";
	p[2] = "hold Power";
	p[3] = " start iOS";
	for (int i = 0; i < 4; i++)
		w += art_text_w(ART_MONO22, p[i]);
	x = (FB_W - w) / 2;
	for (int i = 0; i < 4; i++) {
		art_text(ART_MONO22, x, HINT_Y, i & 1 ? ID_PAPER : ID_LIME, p[i]);
		x += art_text_w(ART_MONO22, p[i]);
	}
}

/* ---- the looks of tema.h ---- */

static struct charge_view tema_v;		/* the last one, for a notice */

static void tema_suhu(char *d, unsigned max, int dc)
{
	tema_tambah(d, max, dc < 0 ? "-" : "");
	tema_persepuluh(d, max, (unsigned)(dc < 0 ? -dc : dc));
	tema_tambah(d, max, " \x7f" "C");
}

static void tema_volt(char *d, unsigned max, unsigned mv)
{
	tema_angka(d, max, mv / 1000);
	tema_tambah(d, max, ",");
	tema_angka(d, max, mv % 1000 / 100);
	tema_angka(d, max, mv / 10 % 10);
	tema_tambah(d, max, " V");
}

static void charge_tema(void)
{
	const struct charge_view *v = &tema_v;
	struct tema_isi t;
	int ada = v->state != CHARGE_UNAVAILABLE, ngecas = v->state == CHARGE_CHARGING, i = 0;
	unsigned soc = v->soc > 100 ? 100 : v->soc;

	tema_kosong(&t);
	if (bg_status.kind) {
		tema_kerja(&t);
	} else if (ada) {
		t.pm = (int)soc * 10;
		t.gagal = soc <= 15 && !ngecas;
		TKU(t.besar, soc);
		TK(t.besar, soc < 100 ? "%" : "");
		TK(t.judul, ngecas ? "Mengecas" : v->state == CHARGE_FULL ? "Baterai penuh" : t.gagal ? "Baterai lemah" : "Tidak mengecas");
		if (v->mv)
			tema_volt(t.ket, sizeof t.ket, v->mv);
		if (v->cpu_dc_valid) {
			TK(t.ket, t.ket[0] ? ", CPU " : "CPU ");
			tema_suhu(t.ket, sizeof t.ket, v->cpu_dc);
		}
	} else {
		TK(t.besar, "--");
		TK(t.judul, "Baterai tidak terbaca");
	}
	if (cur_notice[0] && !bg_status.kind) {
		t.ket[0] = 0;
		TK(t.ket, cur_notice);
	}
	if (!t.k[0][0]) {		/* a job's own rows go first */
		if (ada && ngecas && v->ma_valid && v->mv) {
			unsigned ma = (unsigned)(v->ma < 0 ? -v->ma : v->ma);
			TK(t.k[i], "Daya ke baterai");
			TKP(t.v[i], (v->mv * ma / 1000 + 50) / 100);
			TK(t.v[i++], " W");
		}
		if (ada && v->dc_valid) {
			TK(t.k[i], "Suhu baterai");
			tema_suhu(t.v[i++], sizeof t.v[0], v->dc);
		}
		TK(t.k[i], "Laptop");
		TK(t.v[i], v->link == CHARGE_LINK_UP ? "Tersambung" : v->link == CHARGE_LINK_WAITING ? "Menunggu" : "Mati");
	}
	if (!t.bawah[0]) {
		TK(t.bawah, "Tahan Power untuk masuk iOS");
		TK(t.bawah2, "Volume atas: menu, volume bawah: fastboot");
	}
	proses_ui(PORTRAIT_W, 0);	/* drawn: no news left */
	tema_layar(&t);
}

/* The info page; b1, b2: what the keys do on it. */
void charge_tema_info(const struct charge_view *v, const char *b1, const char *b2)
{
	struct tema_isi t;

	tema_kosong(&t);
	TK(t.besar, "Info");
	TK(t.judul, bg_info.name);
	TK(t.ket, "iOS terakhir: ");
	TK(t.ket, bg_info.last);
	TK(t.k[0], "Sidik jari");
	TK(t.v[0], bg_info.hash[0] ? bg_info.hash : "--");
	TK(t.k[1], "Baterai");
	if (v->state == CHARGE_UNAVAILABLE) {
		TK(t.v[1], "--");
	} else {
		TKU(t.v[1], v->soc);
		TK(t.v[1], "%, ");
		tema_volt(t.v[1], sizeof t.v[1], v->mv);
		if (v->dc_valid) {
			TK(t.v[1], ", ");
			tema_suhu(t.v[1], sizeof t.v[1], v->dc);
		}
	}
	TK(t.k[2], "Bootloader");
	TK(t.v[2], bootui_versi());
	TK(t.bawah, b1);
	TK(t.bawah2, b2);
	tema_ulang();
	tema_layar(&t);
}

/* ---- public ---- */

void charge_ui_init(void)
{
	proses_ui_ulang();
	if (tema != TEMA_KLASIK) {
		tema_ulang();
		cur_valid = 0;
		cur_notice[0] = 0;
		con_set_bg(BG_INK);
		con_set_scale(2);
		con_window(0, -1);
		return;
	}
	art_ground(0, 0, FB_W, FB_H);
	art_stage_front(PORTRAIT_W, 0, FB_H);
	hints();
	art_text_centered(ART_MONO22, INFO_HINT_Y, STAGE_MUTED, "Vol + info");
	cur_valid = 0;
	cur_status[0] = cur_notice[0] = 0;
	cur_diag[0][0] = cur_diag[1][0] = 0;
	con_set_bg(BG_INK);
	con_set_scale(2);
	con_window(0, -1);	/* con_* log lines are recorded, not drawn */
}

/* The static picture of the logo partition's charging slot (ABL shows it before Enxerto runs): the stage with the
 * CHARGING pill and an empty bar, no numbers, no key hints (those are Enxerto's, not ABL's). */
void charge_ui_splash(void)
{
	charge_ui_init();
	con_rect(0, HINT_Y, FB_W, art_text_h(ART_MONO22), ID_INK);
	con_rect(0, INFO_HINT_Y, FB_W, art_text_h(ART_MONO22), ID_INK);
	pill(CHARGE_CHARGING, 0, 0);
	bar(0, 0, 0);
	art_text_centered(ART_MONO30, STATUS_Y, ID_PAPER, "Charging");
}

/* ---- the cards: battery, CPU, fastboot ---- */

static void card(int i, const char *label, const char *value, uint32_t color, int dot)
{
	int x = SEG_X + i * (CARD_W + CARD_GAP), tw = art_text_w(ART_MONO30, value), dw = dot ? DOT + 12 : 0;

	if (cur_valid && color == cur_card_color[i] && same(value, cur_card[i]))
		return;
	art_rrect(x, CARD_Y, CARD_W, CARD_H, 14, CARD_BG);
	art_text(ART_MONO22, x + (CARD_W - art_text_w(ART_MONO22, label)) / 2, CARD_Y + 14, STAGE_MUTED, label);
	x += (CARD_W - tw - dw) / 2;
	if (dot)
		art_rrect(x, CARD_Y + 50 + (art_text_h(ART_MONO30) - DOT) / 2, DOT, DOT, DOT / 2, color);
	art_text(ART_MONO30, x + dw, CARD_Y + 50, color, value);
	copy(cur_card[i], value);
	cur_card_color[i] = color;
}

/* 0.1 C; lime, amber from `warm`, red from `hot` */
static void temp_card(int i, const char *label, int valid, int dc, int warm, int hot)
{
	char t[16];
	struct sb b = { t, 0, sizeof t };
	unsigned a = (unsigned)(dc < 0 ? -dc : dc);

	t[0] = 0;
	if (!valid) {
		card(i, label, "--", STAGE_MUTED, 0);
		return;
	}
	sb_str(&b, dc < 0 ? "-" : "");
	sb_u(&b, a / 10);
	sb_str(&b, ".");
	sb_u(&b, a % 10);
	sb_str(&b, " C");
	card(i, label, t, dc >= hot ? STAGE_ALERT : dc >= warm ? CARD_AMBER : ID_LIME, 0);
}

void charge_ui_update(const struct charge_view *v)
{
	char digits[8], status[STR_MAX], volt[12], amp[12], step[64];
	struct sb bd = { digits, 0, sizeof digits }, bs = { status, 0, sizeof status };
	struct sb bv = { volt, 0, sizeof volt }, ba = { amp, 0, sizeof amp };
	const char *parts[3];
	int np = 0, avail = v->state != CHARGE_UNAVAILABLE;
	unsigned soc = v->soc > 100 ? 100 : v->soc;
	int charging = v->state == CHARGE_CHARGING;
	int low = avail && soc <= 15 && !charging;
	int segs = avail ? (int)(soc * SEGS + 99) / 100 : 0;	/* any charge lights the first segment */
	uint32_t scol = ID_PAPER;

	if (tema != TEMA_KLASIK) {
		for (unsigned i = 0; i < sizeof tema_v; i++)		/* no memcpy here */
			((char *)&tema_v)[i] = ((const char *)v)[i];
		charge_tema();
		return;
	}
	digits[0] = status[0] = volt[0] = amp[0] = 0;
	if (avail) {
		sb_u(&bd, soc);
		sb_u(&bv, v->mv / 1000);
		sb_str(&bv, ".");
		sb_u(&bv, (v->mv % 1000) / 100);
		sb_u(&bv, (v->mv % 1000) / 10 % 10);
		sb_str(&bv, " V");
		unsigned ma = (unsigned)(v->ma < 0 ? -v->ma : v->ma);
		unsigned dec = (ma + 50) / 100;
		sb_u(&ba, dec / 10);
		sb_str(&ba, ".");
		sb_u(&ba, dec % 10);
		sb_str(&ba, " A");
		parts[np++] = v->state == CHARGE_CHARGING ? "Charging" : v->state == CHARGE_FULL ? "Charged" : "Not charging";
		if (v->mv)
			parts[np++] = volt;
		if (v->ma_valid && charging)
			parts[np++] = amp;
		if (low)
			scol = STAGE_ALERT;
	} else {
		sb_str(&bd, "--");
		parts[np++] = "Battery info unavailable";
		scol = STAGE_MUTED;
	}
	/* while the laptop works on the phone: its step and progress in place of the battery's line and bar */
	int proc = bg_status.kind, red = proc ? proc == FB_ST_FAIL : low;
	if (proc) {
		struct sb bp = { step, 0, sizeof step };
		int pm = bg_status.permille;

		step[0] = 0;
		sb_str(&bp, bg_status.text);
		if (proc == FB_ST_RUN && pm >= 0) {
			sb_str(&bp, " ");
			sb_u(&bp, (unsigned)pm / 10);
			sb_str(&bp, "%");
		}
		parts[0] = step;
		np = 1;
		if (pm < 0)
			pm = proses_permille();
		segs = proc != FB_ST_RUN ? SEGS : pm < 0 ? 0 : pm * SEGS / 1000;
		scol = red ? STAGE_ALERT : ID_PAPER;
	}
	for (int i = 0; i < np; i++) {
		if (i)
			sb_str(&bs, "|");
		sb_str(&bs, parts[i]);
	}

	/* the battery goes grey during a job, so that its percentage is not taken for the job's */
	if (!cur_valid || soc != cur_soc || avail != cur_avail || low != cur_low || !proc != !cur_proc)
		numerals(digits, avail, soc, proc ? DIGIT_DIM : low ? STAGE_ALERT : ID_LIME);
	if (!cur_valid || v->state != cur_state || low != cur_low || proc != cur_proc)
		pill(v->state, low, proc);
	if (!cur_valid || segs != cur_segs || red != cur_red)
		bar(segs, red, cur_valid && red == cur_red && segs > cur_segs ? cur_segs : 0);
	if (!cur_valid || !same(status, cur_status) || red != cur_red) {
		con_rect(0, STATUS_Y, FB_W, art_text_h(ART_MONO30), ID_INK);
		parts_line(STATUS_Y, ART_MONO30, scol, parts, np);
		copy(cur_status, status);
	}
	temp_card(0, "BATTERY", avail && v->dc_valid, v->dc, 400, 450);
	temp_card(1, "CPU", v->cpu_dc_valid, v->cpu_dc, 650, 800);
	card(2, "FASTBOOT", v->link == CHARGE_LINK_UP ? "Connected" : v->link == CHARGE_LINK_WAITING ? "Waiting" : "Off",
	     v->link == CHARGE_LINK_UP ? ID_LIME : STAGE_MUTED, 1);
	proses_ui(PORTRAIT_W, proc);
	cur_soc = soc;
	cur_state = v->state;
	cur_avail = avail;
	cur_low = low;
	cur_segs = segs;
	cur_red = red;
	cur_proc = proc;
	cur_valid = 1;
}

/* ---- the info and log pages ---- */

#define PAGE_X		40
#define PAGE_Y		180
#define LOG_ROW_H	36
#define ROW_Y		440
#define ROW_H		196
#define ROW_CARD_H	168

static void info_row(int i, const char *label, const char *value, uint32_t color)
{
	int y = ROW_Y + i * ROW_H;

	art_rrect(SEG_X, y, FB_W - 2 * SEG_X, ROW_CARD_H, 14, CARD_BG);
	art_text(ART_MONO22, SEG_X + 40, y + 36, STAGE_MUTED, label);
	art_text(ART_MONO30, SEG_X + 40, y + 84, color, value);
}

void charge_ui_page(const struct charge_view *v, int page)
{
	char batt[48];
	struct sb b = { batt, 0, sizeof batt };

	proses_ui_ulang();
	if (page == 1 && tema != TEMA_KLASIK) {
		charge_tema_info(v, bg_info.show ? "Volume atas: log iOS" : "Volume atas: kembali", "");
		return;
	}
	if (page == 1) {
		art_ground(0, 0, FB_W, FB_H);
		art_dissolve(STAGE_PANEL_Y, STAGE_DISSOLVE_H, ID_INK, 0, FB_H);
		con_rect(0, STAGE_PANEL_Y + STAGE_DISSOLVE_H, FB_W, FB_H - STAGE_PANEL_Y - STAGE_DISSOLVE_H, ID_INK);
		art_image(ART_WORDMARK, (FB_W - art_image_w(ART_WORDMARK)) / 2, STAGE_WORD_Y, ID_PAPER);
		art_pill(FB_W / 2, STAGE_PILL_Y, ID_LEAF, ID_PAPER, "INFO");
		info_row(0, "TERPASANG DI BOOT", bg_info.name, ID_LIME);
		info_row(1, "SHA-256 (8 HURUF PERTAMA) DAN UKURAN", bg_info.hash[0] ? bg_info.hash : "--", ID_PAPER);
		info_row(2, "iOS TERAKHIR KALI", bg_info.last, bg_info.alert ? STAGE_ALERT : ID_PAPER);
		batt[0] = 0;
		if (v->state == CHARGE_UNAVAILABLE) {
			sb_str(&b, "--");
		} else {
			sb_u(&b, v->soc);
			sb_str(&b, "%  ");
			sb_u(&b, v->mv / 1000);
			sb_str(&b, ".");
			sb_u(&b, v->mv % 1000 / 100);
			sb_u(&b, v->mv / 10 % 10);
			sb_str(&b, " V");
			if (v->dc_valid && v->dc >= 0) {
				sb_str(&b, "  ");
				sb_u(&b, (unsigned)v->dc / 10);
				sb_str(&b, ".");
				sb_u(&b, (unsigned)v->dc % 10);
				sb_str(&b, " C");
			}
		}
		info_row(3, "BATERAI SAAT HALAMAN INI DIBUKA", batt, ID_PAPER);
		info_row(4, "BOOTLOADER YANG SEDANG JALAN", bootui_versi(), ID_PAPER);
	} else {
		con_rect(0, 0, FB_W, FB_H, ID_INK);
		art_pill(FB_W / 2, PAGE_Y, ID_LEAF, ID_PAPER, "LOG iOS TERAKHIR");
		for (int i = 0; i < bg_info.nlog; i++)
			art_text(ART_MONO22, PAGE_X, PAGE_Y + 90 + i * LOG_ROW_H, bg_info.alert && !i ? STAGE_ALERT : ID_PAPER, bg_info.log[i]);
	}
	hints();
	art_text_centered(ART_MONO22, INFO_HINT_Y, STAGE_MUTED, page == 1 && bg_info.show ? "Vol + log" : "Vol + kembali");
}

void charge_ui_notice(const char *s, uint32_t fg)
{
	if (!s)
		s = "";
	if (same(cur_notice, s) && fg == cur_notice_fg)
		return;
	cur_notice_fg = fg;
	if (tema != TEMA_KLASIK) {
		copy(cur_notice, s);
		charge_tema();
		return;
	}
	con_rect(0, NOTICE_Y, FB_W, art_text_h(ART_MONO22), ID_INK);
	/* callers pass colours for the paper (ink, alert red): on the ink they are lime and the lightened alert */
	if (*s)
		art_text_centered(ART_MONO22, NOTICE_Y, fg == FBUI_ERR_COLOR ? STAGE_ALERT : fg == TEXT ? ID_LIME : fg, s);
	copy(cur_notice, s);
}

void charge_ui_redraw(const struct charge_view *v)
{
	static char keep[STR_MAX];
	uint32_t fg = cur_notice_fg;

	copy(keep, cur_notice);
	charge_ui_init();
	charge_ui_update(v);
	charge_ui_notice(keep, fg);
}

void charge_ui_diag(const char *l0, const char *l1)
{
	const char *l[2] = { l0, l1 };

	if (tema != TEMA_KLASIK)
		return;
	for (int i = 0; i < 2; i++) {
		const char *s = l[i] ? l[i] : "";
		if (same(cur_diag[i], s))
			continue;
		con_rect(0, DIAG_Y + i * 18, FB_W, 16, ID_INK);
		con_text((FB_W - con_text_w(s, 1, 0)) / 2, DIAG_Y + i * 18, 1, 0, STAGE_MUTED, s);
		copy(cur_diag[i], s);
	}
}

void charge_view_from(struct charge_view *v, const struct pmic_batt *b)
{
	v->soc = b->soc;
	v->mv = b->mv;
	v->ma = b->ma;
	v->ma_valid = b->ma_valid;
	v->dc = b->dc;
	v->dc_valid = b->dc_valid;
	v->cpu_dc = v->cpu_dc_valid = 0;	/* not PMIC readings: the caller adds these */
	v->link = CHARGE_LINK_OFF;
	if (!b->valid)
		v->state = CHARGE_UNAVAILABLE;
	else if (b->chg == PMIC_CHG_CHARGING)
		v->state = CHARGE_CHARGING;
	else if (b->chg == PMIC_CHG_FULL || (b->usb_present && b->soc >= 100))
		v->state = CHARGE_FULL;
	else
		v->state = CHARGE_NOT_CHARGING;
}
