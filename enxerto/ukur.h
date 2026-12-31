/*
 * Where the time goes, for `oem waktu` and the answer of `oem daftar`. Included by bergamota.c only, after proses.h.
 * Counter ticks since the last report. Drawing (layar) and the charging screen's key and battery poll (jaga) are taken out of
 * whatever they interrupt, so the parts add up to the total; what no part claims is "lain".
 */
#define DAFTAR_N	4096u			/* entries in one list */
#define DAFTAR_KEPALA	16u
#define DAFTAR_BESAR	(DAFTAR_KEPALA + 16 * DAFTAR_N)	/* a download this small is a list, not an image: the screen stays as it is */

static struct {
	uint64_t mulai, ufs, sidik, usb, layar, jaga, laptop;
	uint64_t b_ufs, b_usb;			/* bytes read from the storage by oem read and oem daftar; moved by data transfers */
	unsigned perintah;
} uk;
static uint64_t uk_tunggu;			/* waiting for a command since then; 0 = not waiting */

static uint64_t uk_t(void)
{
	uint64_t t;
	__asm__ volatile("isb; mrs %0, cntpct_el0" : "=r"(t) : : "memory");
	return t;
}

/* a clock that stands still while layar and jaga run */
static uint64_t uk_jam(void)
{
	return uk_t() - uk.layar - uk.jaga;
}

static void uk_baris(struct fb *fb, const char *nama, uint64_t v, const char *satuan)
{
	char l[56];
	struct sb b = { l, 0, sizeof l };

	l[0] = 0;
	sb_str(&b, nama);
	sb_str(&b, ": ");
	sb_u(&b, v);
	sb_str(&b, satuan);
	fb_info(fb, l);
}

static void waktu(struct fb *fb)
{
	uint64_t ms = rsr("cntfrq_el0") / 1000, total = uk_t() - uk.mulai;
	uint64_t bagian = uk.ufs + uk.sidik + uk.usb + uk.layar + uk.jaga + uk.laptop;

	uk_baris(fb, "waktu-total", total / ms, " ms");
	uk_baris(fb, "waktu-ufs", uk.ufs / ms, " ms");
	uk_baris(fb, "waktu-sidik", uk.sidik / ms, " ms");
	uk_baris(fb, "waktu-usb", uk.usb / ms, " ms");
	uk_baris(fb, "waktu-layar", uk.layar / ms, " ms");
	uk_baris(fb, "waktu-jaga", uk.jaga / ms, " ms");
	uk_baris(fb, "waktu-laptop", uk.laptop / ms, " ms");
	uk_baris(fb, "waktu-lain", (total > bagian ? total - bagian : 0) / ms, " ms");
	uk_baris(fb, "isi-ufs", uk.b_ufs >> 10, " KiB");
	uk_baris(fb, "isi-usb", uk.b_usb >> 10, " KiB");
	uk_baris(fb, "perintah", uk.perintah, "");
	uk.ufs = uk.sidik = uk.usb = uk.layar = uk.jaga = uk.laptop = uk.b_ufs = uk.b_usb = 0;
	uk.perintah = 0;
	uk.mulai = uk_t();
}
