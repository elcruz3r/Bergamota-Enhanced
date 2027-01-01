/*
 * What moves over the cable, for the screen: direction, what it is, bytes done / total, percent, speed; and `oem telemetri`.
 * The implementation, included by bergamota.c only (like trans.h). Every number is bytes whose USB transfer this bootloader saw
 * finish; what is not known (the total, the speed of a clock that stands still) is left out, never guessed.
 */
enum { PR_KIRIM = 1, PR_TERIMA };	/* to the laptop, from it */

static struct {
	int ada, arah, jalan, putus;	/* something to show; PR_*; a transfer is running; the last one broke off */
	int umum, tahu;			/* announced by oem data: one count over several transfers; the total is known */
	uint64_t total, dasar, n;	/* dasar: transfers that finished; n: the one now, or the one that broke off */
	uint64_t t0, t1;		/* ms: the first transfer began, the last bytes arrived */
	char nama[FB_ST_TEXT];
	int baru;			/* changed since the charging screen drew it */
} pr;
static char pr_staged[FB_ST_TEXT];	/* what `upload` would send */

static void pr_nama(char *d, const char *a, const char *b)
{
	struct sb s = { d, 0, FB_ST_TEXT };

	d[0] = 0;
	sb_str(&s, a);
	sb_str(&s, b);
}

static void proses_lupa(void)
{
	pr.ada = pr.arah = pr.jalan = pr.putus = pr.umum = pr.tahu = 0;
	pr.total = pr.dasar = pr.n = pr.t0 = pr.t1 = 0;
	pr.nama[0] = 0;
	pr.baru = 1;
}

static void proses_mulai(int arah, uint64_t len, const char *nama)
{
	if (!pr.umum || (pr.arah && pr.arah != arah)) {	/* on its own: its length is the total */
		proses_lupa();
		pr.tahu = 1;
		pr.total = len;
		pr_nama(pr.nama, nama, "");
	} else if (len > pr.total - pr.dasar) {		/* more than was announced: that total is wrong */
		pr.tahu = 0;
	}
	if (!pr.arah)
		pr.t0 = pr.t1 = ms_now();
	pr.arah = arah;
	pr.n = 0;		/* what broke off is sent again, so it counts once */
	pr.putus = 0;
	pr.jalan = pr.ada = pr.baru = 1;
}

static void proses_maju(uint64_t n)
{
	pr.n += n;
	pr.t1 = ms_now();
	pr.baru = 1;
}

static void proses_selesai(int ok)
{
	if (!pr.jalan)
		return;
	if (ok) {
		pr.dasar += pr.n;
		pr.n = 0;
	}
	pr.jalan = 0;
	pr.putus = !ok;
	pr.baru = 1;
}

int proses_permille(void)
{
	return pr.ada && pr.tahu && pr.total ? (int)((pr.dasar + pr.n) * 1000 / pr.total) : -1;	/* total <= PR_MAX: no overflow */
}

/* ---- the card: the same on the charging and the fastboot screen, over the portrait's coat, right above the panel ---- */

#define PR_X		96
#define PR_W		(FB_W - 2 * PR_X)
#define PR_H		188
#define PR_Y		(STAGE_PANEL_Y - PR_H - 12)
#define PR_COLS		45			/* mono30 */
#define PR_TX		((FB_W - PR_COLS * 18) / 2)
#define PR_BG		0xff262624U		/* CARD_BG, charge.c */

static int pr_kartu;				/* the card is on the screen */
static char pr_sel[3][PR_COLS + 1];
static uint32_t pr_warna[3];

/* Only the characters that differ: reading the panel back under a glyph is what costs time. */
static void pr_baris(int i, enum art_font f, int y, uint32_t fg, const char *s)
{
	int w = art_text_w(f, "0"), h = art_text_h(f), semua = fg != pr_warna[i], habis = 0;
	char baru[PR_COLS + 1], potong[PR_COLS + 1];

	for (int k = 0; k < PR_COLS; k++) {
		habis = habis || !s[k];
		baru[k] = habis ? ' ' : s[k];
	}
	for (int k = 0; k < PR_COLS;) {
		int n = 0;
		while (k + n < PR_COLS && (baru[k + n] != pr_sel[i][k + n] || (semua && baru[k + n] != ' '))) {
			potong[n] = pr_sel[i][k + n] = baru[k + n];
			n++;
		}
		if (n) {
			potong[n] = 0;
			con_rect(PR_TX + k * w, y, n * w, h, PR_BG);
			art_text(f, PR_TX + k * w, y, fg, potong);
		}
		k += n + 1;
	}
	pr_warna[i] = fg;
}

/* "12.3" MB (10^6, as fastboot counts), rounded down: the total stands there only when all of it went */
static void pr_mb(struct sb *b, uint64_t bytes)
{
	sb_u(b, bytes / 1000000);
	sb_str(b, ".");
	sb_u(b, bytes / 100000 % 10);
}

static void pr_kanan(char *baris, int ujung, const char *s)
{
	int n = 0;

	while (s[n])
		n++;
	for (int i = 0; i < n; i++)
		baris[ujung - n + i] = s[i];
}

/* The screen was painted anew: the card is gone from it. */
void proses_ui_ulang(void)
{
	pr_kartu = 0;
}

void proses_ui(int portrait_w, int tampil)
{
	char angka[PR_COLS + 1], t[24];
	struct sb a = { angka, 0, sizeof angka }, b = { t, 0, sizeof t };
	uint64_t n = pr.dasar + pr.n;
	int pm = proses_permille();

	pr.baru = 0;
	if (tema != TEMA_KLASIK)
		return;
	if (!tampil || !pr.ada) {
		if (pr_kartu) {
			art_ground(0, PR_Y, FB_W, PR_H);
			art_stage_front(portrait_w, PR_Y, PR_Y + PR_H);
		}
		pr_kartu = 0;
		return;
	}
	if (!pr_kartu) {
		art_rrect(PR_X, PR_Y, PR_W, PR_H, 14, PR_BG);
		for (int i = 0; i < 3; i++)
			for (int k = 0; k < PR_COLS; k++)
				pr_sel[i][k] = ' ';
		pr_kartu = 1;
	}
	pr_baris(0, ART_MONO22, PR_Y + 20, pr.putus ? STAGE_ALERT : STAGE_MUTED,
		 pr.arah == PR_KIRIM ? (pr.putus ? "TERPUTUS SAAT MEMBACA DARI HP" : "MEMBACA DARI HP") :
				       (pr.putus ? "TERPUTUS SAAT MENERIMA DARI LAPTOP" : "MENERIMA DARI LAPTOP"));
	pr_baris(1, ART_MONO30, PR_Y + 62, ID_PAPER, pr.nama);
	angka[0] = t[0] = 0;
	pr_mb(&a, n);
	if (pr.tahu) {
		sb_str(&a, " / ");
		pr_mb(&a, pr.total);
	}
	sb_str(&a, " MB");
	while (a.n < PR_COLS)
		angka[a.n++] = ' ';
	angka[PR_COLS] = 0;
	/* the laptop's own percentage is in the status line: never two on one screen */
	if (pm >= 0 && !(bg_status.kind == FB_ST_RUN && bg_status.permille >= 0)) {
		sb_u(&b, (unsigned)pm / 10);
		sb_str(&b, "%");
		pr_kanan(angka, 30, t);
	}
	if (n && pr.t1 > pr.t0) {
		b.n = 0;
		pr_mb(&b, n * 1000 / (pr.t1 - pr.t0));
		sb_str(&b, " MB/s");
		pr_kanan(angka, PR_COLS, t);
	}
	pr_baris(2, ART_MONO30, PR_Y + 122, ID_LIME, angka);
}

int proses_isi(struct tema_isi *t)
{
	uint64_t n = pr.dasar + pr.n, ms = pr.t1 - pr.t0;
	int i = 0;

	if (!pr.ada)
		return 0;
	TK(t->ket, pr.nama);
	TK(t->k[i], pr.arah == PR_KIRIM ? "Terbaca" : "Diterima");
	TKP(t->v[i], n / 100000);
	if (pr.tahu) {
		TK(t->v[i], " dari ");
		TKP(t->v[i], pr.total / 100000);
	}
	TK(t->v[i++], " MB");
	if (n && pr.t1 > pr.t0) {
		TK(t->k[i], "Kecepatan");
		TKP(t->v[i], n * 1000 / ms / 100000);
		TK(t->v[i++], " MB/s");
		if (pr.jalan && pr.tahu && pr.total >= n) {	/* at the speed so far */
			uint64_t s = ((pr.total - n) / 1000 * ms / (n / 1000 + 1) + 999) / 1000;
			TK(t->k[i], "Sisa waktu");
			TKU(t->v[i], s > 90 ? (s + 59) / 60 : s);
			TK(t->v[i], s > 90 ? " menit" : " detik");
		}
	}
	return pr.putus;
}

/* ---- names Bergamota can tell by itself ---- */

static void pr_dibaca(const char *part, const uint8_t *d)
{
	if (starts((const char *)d, "ANDROID!"))
		pr_nama(pr_staged, "image ", part);
	else if (starts((const char *)d, "SWEETLOG"))
		pr_nama(pr_staged, "log kernel", "");
	else
		pr_nama(pr_staged, "isi ", part);
}

/* ---- oem telemetri, oem data ---- */

/*
 * The hottest CPU sensor, exactly as the charging screen reads it (cpu_temp, charge_mode.c; a second copy, so that the object of that
 * screen stays the same byte for byte): two kinds of 32-bit loads from TSENS0's status block, no store.
 */
static int suhu_cpu(int *dc)
{
	int ok = 0;

	if (!(*(volatile uint32_t *)0x0c2630e4UL & 8))
		return 0;
	for (unsigned i = 1; i < 11; i++) {
		if (!(0x79eu >> i & 1))
			continue;
		uint32_t s = *(volatile uint32_t *)(0x0c2630a0UL + 4 * i);
		int t = (int)(s & 0xfff) - (s & 0x800 ? 4096 : 0);
		if (!(s & 1u << 21) || t < -400 || t > 1500)
			continue;
		if (!ok || t > *dc)
			*dc = t;
		ok = 1;
	}
	return ok;
}

/* "label: 38.5 C" or "label: tidak terbaca"; v in 1/10^desimal */
static void pr_info(struct fb *fb, const char *label, int ok, int v, int desimal, const char *satuan)
{
	char l[56];
	struct sb b = { l, 0, sizeof l };
	unsigned u = (unsigned)(v < 0 ? -v : v), bagi = 1;

	l[0] = 0;
	sb_str(&b, label);
	sb_str(&b, ": ");
	if (!ok) {
		sb_str(&b, "tidak terbaca");
	} else {
		for (int i = 0; i < desimal; i++)
			bagi *= 10;
		sb_str(&b, v < 0 ? "-" : "");
		sb_u(&b, u / bagi);
		if (desimal)
			sb_str(&b, ".");
		for (u %= bagi; bagi > 1; u %= bagi) {
			bagi /= 10;
			sb_u(&b, u / bagi);
		}
		sb_str(&b, satuan);
	}
	fb_info(fb, l);
}

static void telemetri(struct fb *fb)
{
	struct pmic_batt b;
	int cpu = 0;

	pmic_read_batt(&b);	/* clears b first: what does not answer now is not shown from before */
	pr_info(fb, "suhu-baterai", b.valid && b.dc_valid, b.dc, 1, " C");
	pr_info(fb, "tegangan", b.valid, (int)b.mv, 3, " V");
	pr_info(fb, "arus", b.valid && b.ma_valid, b.ma, 0, " mA (minus = terpakai)");
	pr_info(fb, "isi", b.valid, (int)b.soc, 0, " %");
	int ok = suhu_cpu(&cpu);
	pr_info(fb, "suhu-cpu", ok, cpu, 1, " C");
}

#define PR_MAX	(1ULL << 40)

/* oem data:<total bytes, hex|->:<text>: the transfers from here on are one piece of work. Only for the screen. */
static const char *oem_data(const char *a)
{
	uint64_t v = 0;
	unsigned n = 0;
	int tahu = *a != '-';

	if (!tahu)
		a++;
	else
		for (; *a != ':'; a++, n++) {
			unsigned d = *a >= '0' && *a <= '9' ? (unsigned)(*a - '0') : *a >= 'a' && *a <= 'f' ? (unsigned)(*a - 'a') + 10 : 16;
			if (d > 15 || n > 10)
				goto bad;
			v = v << 4 | d;
		}
	if (*a++ != ':' || (tahu && !n) || v > PR_MAX)
		goto bad;
	for (n = 0; a[n] >= ' ' && a[n] <= '~'; n++)
		;
	if (a[n] || !n || n >= FB_ST_TEXT)
		goto bad;
	proses_lupa();
	pr.umum = 1;
	pr.tahu = tahu;
	pr.total = tahu ? v : ~0ULL;
	pr_nama(pr.nama, a, "");
	return "";
bad:
	return "usage: oem data:<total bytes, hex|->:<text>";
}

static const char *p_oem(void *ctx, struct fb *fb, const char *a)
{
	(void)ctx;
	if (starts(a, "data:"))
		return oem_data(a + 5);
	if (starts(a, "telemetri") && !a[9]) {
		telemetri(fb);
		return "";
	}
	return 0;
}
