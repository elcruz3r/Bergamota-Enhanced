/*
 * simpan.h: the choice of the look kept in the last two 4 KiB blocks of `boot`. Included by bergamota.c only.
 * Two records; the valid one with the higher number counts, and a new one replaces the other, so there is always one whole record. The bytes in
 * `sisa` are kept for later and are carried along. The addresses are made here, from the partition's end: nothing else can be reached.
 * Without SIMPAN_TULIS there is no code that writes.
 */
#define SIMPAN_BOOT	16384u			/* blocks: `boot` is 64 MiB on this phone, anything else is refused */
struct catatan {
	char tanda[8];
	uint32_t panjang, urut, tema, warna;
	uint8_t sisa[STOR_BLK - 24 - 32], sidik[32];	/* BLAKE2b-256 of all before it */
};
_Static_assert(sizeof(struct catatan) == STOR_BLK, "one block");

static const char *simpan_galat;	/* why the last read or write gave nothing */
static int tema_simpanan;		/* 1 + what storage holds; 0: nothing known */
static int warna_simpanan;
static uint32_t simpan_ms;		/* what reading it added to this start */

static int catatan_sah(const struct catatan *c)
{
	uint8_t s[32];
	unsigned beda = 0;

	if (!starts(c->tanda, "BGMTCAT1") || c->panjang != STOR_BLK)
		return 0;
	blake2b(s, 32, (const uint8_t *)c, STOR_BLK - 32);
	for (int i = 0; i < 32; i++)
		beda |= s[i] ^ c->sidik[i];
	return !beda;
}

/* Both records into the scratch area. The newest valid one, or -1. */
static int simpan_baca(const struct stor_part **p, const char **why)
{
	const struct catatan *c = (const struct catatan *)g_stor.scratch;

	*p = st_part("boot", why);
	if (!*p)
		return -1;
	if ((*p)->nblk != SIMPAN_BOOT) {
		*why = "ukuran boot bukan 64 MiB";
		return -1;
	}
	c = (const struct catatan *)g_stor.scratch;
	g_stor.fill_len = 0;
	if ((*why = g_stor.bd.read(g_stor.bd.ctx, (*p)->lun, (*p)->first + SIMPAN_BOOT - 2, 2, g_stor.scratch)))
		return -1;
	int a = catatan_sah(&c[0]), b = catatan_sah(&c[1]);
	if (a && b)
		return c[1].urut > c[0].urut;
	return a ? 0 : b ? 1 : -1;
}

/* Before the first screen of every start: one read, never repeated, and whatever is wrong the start goes on with the default look. */
void tema_muat(uintptr_t dtb)
{
	const struct stor_part *p;
	const struct catatan *c;
	int i;

	if (rsr("sctlr_el1") & 1 || pick_buffer(dtb)) {
		simpan_galat = "tidak ada tempat membaca";
		return;
	}
	ui_diam = 1;
	uint64_t t = ms_now();
	i = simpan_baca(&p, &simpan_galat);
	simpan_ms = (uint32_t)(ms_now() - t);
	ui_diam = 0;
	c = (const struct catatan *)g_stor.scratch + (i > 0);
	if (simpan_galat)
		return;
	if (i < 0 || c->tema >= TEMA_N) {
		simpan_galat = "belum pernah dipilih";
		return;
	}
	tema = (int)c->tema;
	tema_simpanan = tema + 1;
	warna_pakai(c->warna < WARNA_N ? (int)c->warna : 0);
	warna_simpanan = warna;
}

#ifdef SIMPAN_TULIS
/* A block may be replaced when it is empty, a record, or a record whose writing broke off. */
static int catatan_kita(const uint8_t *b)
{
	const char *t = "BGMTCAT1";
	unsigned n = 0, isi = 0;

	while (n < 8 && b[n] == (uint8_t)t[n])
		n++;
	for (unsigned i = n; i < STOR_BLK; i++)
		isi |= b[i];
	return n == 8 || !isi;
}

static const char *simpan_tulis_isi(int t)
{
	const struct stor_part *p;
	const char *why;
	uint8_t *s, *h;
	struct catatan *baru;
	int i = simpan_baca(&p, &why), ke = i == 0;
	uint64_t lba;

	if (why)
		return why;
	s = g_stor.scratch;
	h = s + 2 * STOR_BLK;
	if (i >= 0 && ((struct catatan *)s)[i].tema == (uint32_t)t && ((struct catatan *)s)[i].warna == (uint32_t)warna)
		return 0;
	if (!catatan_kita(s + (unsigned)ke * STOR_BLK))
		return "ujung boot berisi data lain";
	if ((why = g_stor.bd.read(g_stor.bd.ctx, p->lun, p->first, 1, h)))
		return why;
	if (!starts((const char *)h, "ANDROID!") || le32(h + 36) != 4096 ||
	    4096 + (((uint64_t)le32(h + 8) + 4095) & ~4095UL) + (((uint64_t)le32(h + 16) + 4095) & ~4095UL) > (32u << 20))
		return "isi boot tidak dikenal atau terlalu besar";
	baru = (struct catatan *)h;
	for (unsigned k = 0; k < STOR_BLK; k++)
		h[k] = i < 0 ? 0 : s[(unsigned)i * STOR_BLK + k];
	for (int k = 0; k < 8; k++)
		baru->tanda[k] = "BGMTCAT1"[k];
	baru->panjang = STOR_BLK;
	baru->urut++;
	baru->tema = (uint32_t)t;
	baru->warna = (uint32_t)warna;
	blake2b(baru->sidik, 32, h, STOR_BLK - 32);
	lba = p->first + SIMPAN_BOOT - 2 + (unsigned)ke;
	if ((why = g_stor.bd.write(g_stor.bd.ctx, p->lun, lba, 1, h)) || (why = g_stor.bd.sync(g_stor.bd.ctx, p->lun)))
		return why;
	s += 3 * STOR_BLK;
	for (unsigned k = 0; k < STOR_BLK; k++)		/* what was there must not pass for the storage's */
		((volatile uint8_t *)s)[k] = (uint8_t)~h[k];
	if ((why = g_stor.bd.read(g_stor.bd.ctx, p->lun, lba, 1, s)))
		return why;
	for (unsigned k = 0; k < STOR_BLK; k++)
		if (s[k] != h[k])
			return "yang terbaca beda dari yang ditulis";
	return 0;
}
#endif

/* Only when somebody chose: the menu's key or the laptop, both while no command is at work. */
static void simpan(int t)
{
#ifdef SIMPAN_TULIS
	if (g_fb && (g_fb->op_kind != FB_OP_NONE || g_fb->dl_want)) {
		simpan_galat = "HP sedang bekerja";
		return;
	}
	ui_diam = 1;
	simpan_galat = simpan_tulis_isi(t);
	ui_diam = 0;
	if (!simpan_galat) {
		tema_simpanan = t + 1;
		warna_simpanan = warna;
	}
#else
	(void)t;
#endif
}

const char *tema_catatan(void)
{
#ifdef SIMPAN_TULIS
	return !simpan_galat && tema_simpanan == tema + 1 && warna_simpanan == warna ? "Tersimpan" : "Tidak tersimpan, berlaku sampai HP dimatikan";
#else
	return "Berlaku sampai HP dimatikan";
#endif
}
