/* The Newton and Bersih looks, see tema.h. */
#include "artdraw.h"
#include "bergamota.h"
#include "bootui.h"
#include "console.h"
#include "fastboot.h"
#include "tema.h"

#ifndef TEMA_AWAL
#define TEMA_AWAL	TEMA_NEWTON
#endif

#define DASAR		NF_GROUND		/* the ground of the boot screen, so that nothing jumps between them */
#define KET		0xffc9c8bfU
#define TEPI		78
#define LEBAR		(FB_W - 2 * TEPI)
#define LOGO_Y		190
#define SUB_Y		306
#define BARIS_D		88
#define BAWAH_Y		(FB_H - 196)
#define BAWAH2_Y	(BAWAH_Y + 62)
#define BARIS_Y(i)	(BAWAH_Y - 28 - (3 - (i)) * BARIS_D)
/* Bersih: the screen itself fills up */
#define B_BESAR_Y	450
#define B_TEKS_Y	(B_BESAR_Y + 340)
/* Newton: the bergamot falls on his head */
#define N_BESAR_Y	410
#define N_TEKS_Y	640
#define N_TEKS_W	560
#define N_W		800			/* 200 cells: 4 whole pixels each */
#define N_X		384
#define N_Y		1010
#define N_ALAS		(BARIS_Y(0) - 40)
#define BUAH_X		690
#define BUAH_Y0		336
#define BUAH_Y1		(N_Y - 168 + 6)		/* touches the hair */
#define JALUR_X		(BUAH_X + 84)
#define JALUR_D		42
#define DAUN_GAGAL	0xffff8d80U
#define JALUR_SEPI	0xff5a5a53U
/* the menu */
#define M_X		36
#define M_H		(tema == TEMA_BERSIH ? 148 : 130)
#define M_Y		(tema == TEMA_BERSIH ? 640 : 540)

int tema = TEMA_AWAL;
int warna;
uint32_t id_lime = 0xffd7e98aU, id_daun = 0xffc6dc72U;

void warna_pakai(int w)
{
	warna = w;
	id_lime = w == WARNA_JERUK ? 0xffffb964U : w == WARNA_LANGIT ? 0xffa5d3ffU : 0xffd7e98aU;
	id_daun = w == WARNA_JERUK ? 0xfff39b36U : w == WARNA_LANGIT ? 0xff7ab8f2U : 0xffc6dc72U;
}

const char *warna_nama(int w)
{
	if (w == WARNA_BERGAMOT)
		return "Bergamot";
	return w == WARNA_JERUK ? "Jeruk" : "Langit";
}

/* if/else, not a table: no ABS64 relocations */
const char *tema_nama(int t)
{
	if (t == TEMA_NEWTON)
		return "Newton";
	return t == TEMA_BERSIH ? "Bersih" : "Klasik";
}

/* n, written small */
static int kecil(const char *n, const char *s)
{
	int i = 0;
	while (n[i] && s[i] == (i ? n[i] : n[i] + 32))
		i++;
	return !n[i] && !s[i];
}

int tema_cari(const char *s)
{
	for (int t = 0; t < TEMA_N; t++)
		if (kecil(tema_nama(t), s))
			return t;
	return -1;
}

int warna_cari(const char *s)
{
	for (int w = 0; w < WARNA_N; w++)
		if (kecil(warna_nama(w), s))
			return w;
	return -1;
}

void tema_tambah(char *d, unsigned max, const char *s)
{
	unsigned n = 0;

	while (d[n])
		n++;
	while (*s && n + 1 < max)
		d[n++] = *s++;
	d[n] = 0;
}

void tema_angka(char *d, unsigned max, uint64_t u)
{
	char t[21];
	int n = 20;

	t[n] = 0;
	do
		t[--n] = (char)('0' + u % 10);
	while ((u /= 10) && n);
	tema_tambah(d, max, t + n);
}

void tema_persepuluh(char *d, unsigned max, uint64_t u)
{
	tema_angka(d, max, u / 10);
	tema_tambah(d, max, ",");
	tema_angka(d, max, u % 10);
}

static int sama(const char *a, const char *b)
{
	while (*a && *a == *b)
		a++, b++;
	return *a == *b;
}

/* ---- drawing on a ground that changes colour at row `batas` (Bersih), only rows [r0, r1) ---- */

static struct tema_isi kini;
static int ada, batas, r0, r1, buah_y;
static uint32_t aksen;

static void kotak(int x, int y, int w, int h)
{
	int a = y > r0 ? y : r0, z = y + h < r1 ? y + h : r1, m = batas < a ? a : batas > z ? z : batas;

	if (m > a)
		con_rect(x, a, w, m - a, DASAR);
	if (z > m)
		con_rect(x, m, w, z - m, aksen);
}

static void tulis(enum art_huruf f, int x, int y, uint32_t fg, const char *s)
{
	art_kalimat_rows(f, x, y, DASAR, fg, s, r0, r1 < batas ? r1 : batas);
	art_kalimat_rows(f, x, y, aksen, ID_INK, s, r0 > batas ? r0 : batas, r1);
}

static void tulis_kanan(enum art_huruf f, int x, int y, uint32_t fg, const char *s)
{
	tulis(f, x - art_kalimat_w(f, s), y, fg, s);
}

/* Words into lines of at most w; draws them when `gambar`. Returns the number of lines; what does not fit into `paling` lines is left out. */
static int bungkus(enum art_huruf f, int x, int y, int d, int w, int paling, uint32_t fg, const char *s, int gambar)
{
	int n = 0;

	while (*s) {
		char l[96];
		int i = 0, akhir = 0, k;

		while (*s == ' ')
			s++;
		for (; s[i] && i < (int)sizeof l - 1; i++) {
			l[i] = s[i];
			l[i + 1] = 0;
			if (art_kalimat_w(f, l) > w)
				break;
			if (s[i + 1] == ' ' || !s[i + 1])
				akhir = i + 1;
		}
		if (!i)
			break;
		k = akhir ? akhir : i;		/* a word wider than the line is cut */
		l[k] = 0;
		if (gambar && n < paling)
			tulis(f, x, y + n * d, fg, l);
		s += k;
		n++;
	}
	return n;
}

static int huruf_angka(const char *s)
{
	return *s == '-' || (*s >= '0' && *s <= '9');
}

static void besar(const char *s)
{
	int angka = huruf_angka(s);

	if (tema == TEMA_BERSIH)
		tulis(angka ? HURUF_ANGKA : HURUF_KATA, TEPI - 10, B_BESAR_Y + (angka ? 0 : art_huruf_alas(HURUF_ANGKA) - art_huruf_alas(HURUF_KATA)), ID_PAPER, s);
	else
		tulis(angka ? HURUF_KATA : HURUF_SEDANG, TEPI - 6, N_BESAR_Y + (angka ? 0 : art_huruf_alas(HURUF_KATA) - art_huruf_alas(HURUF_SEDANG)), kini.gagal ? aksen : ID_PAPER, s);
}

static void teks(void)
{
	int bersih = tema == TEMA_BERSIH, w = bersih ? LEBAR : N_TEKS_W, y = bersih ? B_TEKS_Y : N_TEKS_Y, n;

	if (bungkus(HURUF_BESAR, 0, 0, 0, w, 0, 0, kini.judul, 0) <= (bersih ? 3 : 2)) {
		n = bungkus(HURUF_BESAR, TEPI, y, 82, w, 3, ID_PAPER, kini.judul, 1);
		y += n * 82 + 14;
	} else {
		n = bungkus(HURUF_TEBAL, TEPI, y, 54, w, 5, ID_PAPER, kini.judul, 1);
		y += n * 54 + 14;
	}
	bungkus(HURUF_KECIL, TEPI, y, 54, w, bersih ? 6 : (N_Y - 6 - y) / 54, KET, kini.ket, 1);
}

static void baris(int i)
{
	tulis(HURUF_KECIL, TEPI, BARIS_Y(i), KET, kini.k[i]);
	tulis_kanan(HURUF_TEBAL, FB_W - TEPI, BARIS_Y(i), ID_PAPER, kini.v[i]);
}

static void bawah(void)
{
	tulis(HURUF_TEBAL, TEPI, BAWAH_Y, tema == TEMA_BERSIH ? ID_PAPER : aksen, kini.bawah);
	tulis(HURUF_KECIL, TEPI, BAWAH2_Y, KET, kini.bawah2);
}

static void kepala(void)
{
	art_image_dasar(ART_WORDMARK, TEPI - 4, LOGO_Y, DASAR, ID_PAPER, r0, r1 < batas ? r1 : batas);
	art_image_dasar(ART_WORDMARK, TEPI - 4, LOGO_Y, aksen, ID_INK, r0 > batas ? r0 : batas, r1);
	tulis(HURUF_KECIL, TEPI, SUB_Y, KET, bootui_sub());
}

/* A dot of the fruit's path, on the plain ground. */
static void titik(int cy, int r, uint32_t fg)
{
	for (int y = -r; y < r; y++)
		for (int x = -r; x < r; x++) {
			int dx = 2 * x + 1, dy = 2 * y + 1, in = (4 * r * r - dx * dx - dy * dy) * 15 / (8 * r) + 8;
			if (in > 0)
				con_fb[(cy + y) * (FB_STRIDE / 4) + JALUR_X + x] = art_campur(DASAR, fg, in > 15 ? 15 : (unsigned)in);
		}
}

/* The path's dots clear of the fruit at `buah`: lime above it, grey below. */
static void jalur(int buah)
{
	for (int y = BUAH_Y0 + JALUR_D / 2; y < N_Y - 20; y += JALUR_D)
		if (y + 8 <= buah || y - 8 >= buah + 168)
			titik(y, y < buah ? 7 : 6, y < buah ? aksen : JALUR_SEPI);
}

static int buah_di(int pm)
{
	return BUAH_Y0 + (BUAH_Y1 - BUAH_Y0) * (pm < 0 ? 0 : pm > 1000 ? 1000 : pm) / 1000;
}

/* From where it was to `y`: the fruit first, then the strip it left and the dots it now cuts. */
static void buah(int y)
{
	int a = buah_y < 0 ? y : buah_y, z = a + 168;

	art_buah(BUAH_X, y, (y - BUAH_Y0) / 9 & 7, DASAR, aksen, kini.gagal ? DAUN_GAGAL : id_daun);
	if (a < y)
		con_rect(BUAH_X, a, 168, (z < y ? z : y) - a, DASAR);
	if (z > y + 168)
		con_rect(BUAH_X, a > y + 168 ? a : y + 168, 168, z - (a > y + 168 ? a : y + 168), DASAR);
	con_rect(JALUR_X - 8, y - 16, 16, 16, DASAR);
	z = z > y + 184 ? z : y + 184;			/* going up: the wider lime dots it had left behind as well */
	if (y + 168 < N_Y)
		con_rect(JALUR_X - 8, y + 168, 16, (z < N_Y ? z : N_Y) - y - 168, DASAR);
	jalur(y);
	buah_y = y;
}

static void semua(void)
{
	kotak(0, 0, FB_W, FB_H);
	kepala();
	besar(kini.besar);
	teks();
	for (int i = 0; i < 3; i++)
		baris(i);
	bawah();
}

void tema_kosong(struct tema_isi *isi)
{
	for (unsigned i = 0; i < sizeof *isi; i++)
		((char *)isi)[i] = 0;
}

void tema_ulang(void)
{
	ada = 0;
}

void tema_layar(const struct tema_isi *isi)
{
	int bersih = tema == TEMA_BERSIH, tepi = batas, gagal = kini.gagal, pm = isi->pm < 0 ? 0 : isi->pm > 1000 ? 1000 : isi->pm;
	int b_besar = !sama(isi->besar, kini.besar), b_teks = !sama(isi->judul, kini.judul) || !sama(isi->ket, kini.ket), b_baris[3];
	int b_bawah = !sama(isi->bawah, kini.bawah) || !sama(isi->bawah2, kini.bawah2), w = 0;

	for (int i = 0; i < 3; i++)
		b_baris[i] = !sama(isi->k[i], kini.k[i]) || !sama(isi->v[i], kini.v[i]);
	if (ada && b_besar) {
		int a = huruf_angka(kini.besar);
		w = art_kalimat_w(bersih ? (a ? HURUF_ANGKA : HURUF_KATA) : a ? HURUF_KATA : HURUF_SEDANG, kini.besar) + 60;
	}
	for (unsigned i = 0; i < sizeof kini; i++)		/* no memcpy here */
		((char *)&kini)[i] = ((const char *)isi)[i];
	aksen = kini.gagal ? STAGE_ALERT : ID_LIME;
	batas = bersih ? FB_H - FB_H * pm / 1000 : FB_H;
	r0 = 0;
	r1 = FB_H;
	if (!ada || gagal != kini.gagal) {
		ada = 1;
		semua();
		if (!bersih) {
			art_portrait_rows(N_X, N_Y, N_W, N_Y, N_ALAS);
			buah_y = -1;
			buah(buah_di(pm));
		}
		return;
	}
	if (b_besar) {
		kotak(TEPI - 40, bersih ? B_BESAR_Y : N_BESAR_Y, w, bersih ? 300 : 206);
		besar(kini.besar);
	}
	if (b_teks) {
		kotak(TEPI - 10, bersih ? B_TEKS_Y : N_TEKS_Y, bersih ? LEBAR + 20 : N_TEKS_W + 20, bersih ? BARIS_Y(0) - 20 - B_TEKS_Y : N_Y - N_TEKS_Y);
		teks();
	}
	for (int i = 0; i < 3; i++)
		if (b_baris[i]) {
			kotak(TEPI - 10, BARIS_Y(i), LEBAR + 20, 43);
			baris(i);
		}
	if (b_bawah) {
		kotak(TEPI - 10, BAWAH_Y, LEBAR + 20, 43);
		kotak(TEPI - 10, BAWAH2_Y, LEBAR + 20, 43);
		bawah();
	}
	if (bersih && tepi != batas) {		/* the band between the old edge and the new one changes colour */
		r0 = tepi < batas ? tepi : batas;
		r1 = tepi < batas ? batas : tepi;
		semua();
	}
	if (!bersih && buah_y != buah_di(pm))
		buah(buah_di(pm));
}

/* ---- the laptop's work ---- */

void tema_kerja(struct tema_isi *isi)
{
	int kind = bg_status.kind, pm = bg_status.permille, putus = proses_isi(isi);

	isi->judul[0] = 0;
	TK(isi->judul, bg_status.text);
	if (kind == FB_ST_RUN) {
		if (pm < 0)
			pm = proses_permille();
		isi->pm = pm;
		if (pm < 0) {
			TK(isi->besar, "Kerja");
		} else {
			TKU(isi->besar, (unsigned)pm / 10);
			TK(isi->besar, pm >= 1000 ? "" : "%");	/* three digits leave no room for it */
		}
		TK(isi->bawah, "Jangan cabut kabel");
	} else if (kind == FB_ST_OK) {
		isi->pm = 1000;
		TK(isi->besar, "Beres");
	} else {
		isi->gagal = 1;
		isi->pm = putus && proses_permille() >= 0 ? proses_permille() : 1000;
		TK(isi->besar, putus ? "Putus" : "Gagal");
	}
}

/* ---- the menu ---- */

void tema_menu(int n, const char *note, const char *b1, const char *b2)
{
	int bersih = tema == TEMA_BERSIH, y = M_Y + n * M_H + 30;

	ada = 0;
	batas = FB_H;
	aksen = ID_LIME;
	r0 = 0;
	r1 = FB_H;
	kotak(0, 0, FB_W, FB_H);
	kepala();
	tulis(HURUF_SEDANG, TEPI - 6, bersih ? 470 : 400, ID_PAPER, "Menu");
	if (!bersih)
		art_portrait_rows(N_X, y + 70, N_W, 0, BAWAH_Y - 40);
	bungkus(HURUF_KECIL, TEPI, y, 54, LEBAR, 1, ID_PAPER, note, 1);
	tulis(HURUF_TEBAL, TEPI, BAWAH_Y, bersih ? ID_PAPER : ID_LIME, b1);
	tulis(HURUF_KECIL, TEPI, BAWAH2_Y, KET, b2);
}

void tema_menu_baris(int i, int terpilih, const char *kiri, const char *kanan)
{
	int y = M_Y + i * M_H, h = M_H - 10;
	uint32_t bg = terpilih ? ID_LIME : DASAR;

	con_rect(M_X, y, FB_W - 2 * M_X, h, DASAR);
	if (terpilih)
		art_rrect(M_X, y, FB_W - 2 * M_X, h, 24, ID_LIME);
	art_kalimat(HURUF_BESAR, TEPI, y + (h - 60) / 2, bg, terpilih ? ID_INK : ID_PAPER, kiri);
	art_kalimat(HURUF_KECIL, FB_W - TEPI - art_kalimat_w(HURUF_KECIL, kanan), y + (h - 34) / 2, bg, terpilih ? ID_INK : KET, kanan);
}
