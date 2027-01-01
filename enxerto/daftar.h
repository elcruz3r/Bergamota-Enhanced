/*
 * oem daftar:<hash|baca>:<boot|userdata>: many pieces of a partition in one command. Included by bergamota.c only. Reads only.
 *
 * The list is what was downloaded just before (fastboot stage), little endian: "BGDAFTAR", u32 1, u32 n, then n times u64 offset,
 * u64 length, in bytes. It comes from outside: all of it is checked before the first block is read (whole blocks, inside the
 * partition, ascending without overlap, at most DAFTAR_N pieces and DAFTAR_ISI bytes).
 * hash: stages BLAKE2b-128 of the list as it arrived, then BLAKE2b-128 of every piece (at most 1 MiB each), in the list's order.
 * baca: stages the pieces' contents, one after the other.
 * The answer carries the temperature and the times (oem telemetri, oem waktu), so the laptop needs no command for them between two lists.
 */
#define DAFTAR_ISI	(64u << 20)
#define DAFTAR_POTONG	(1u << 20)


static const char *daftar_cek(const uint8_t *d, uint64_t besar, uint64_t psize, uint64_t paling, unsigned *n, uint64_t *jumlah)
{
	const uint64_t *e = (const uint64_t *)(d + DAFTAR_KEPALA);
	uint64_t akhir = 0;

	if (besar < DAFTAR_KEPALA + 16 || besar > DAFTAR_BESAR || !starts((const char *)d, "BGDAFTAR") || le32(d + 8) != 1)
		return "daftar: bukan daftar";
	*n = le32(d + 12);
	if (!*n || *n > DAFTAR_N || besar != DAFTAR_KEPALA + 16 * (uint64_t)*n)
		return "daftar: jumlah tidak cocok dengan ukurannya";
	*jumlah = 0;
	for (unsigned i = 0; i < *n; i++) {
		uint64_t off = e[2 * i], len = e[2 * i + 1];
		if ((off | len) & (STOR_BLK - 1))
			return "daftar: bukan kelipatan 4096";
		if (!len || len > paling)
			return "daftar: panjang potongan";
		if (off > psize || len > psize - off)
			return "daftar: di luar partisi";
		if (off < akhir)
			return "daftar: tidak urut atau tumpang tindih";
		akhir = off + len;
		*jumlah += len;
		if (*jumlah > DAFTAR_ISI)
			return "daftar: terlalu banyak isi";
	}
	return 0;
}

/* Inside the cached window; piece i + 1 is read while piece i is hashed. Fingerprint i takes the place of entry i, which is no longer needed. */
static const char *daftar_sidik(const struct stor_part *p, uint8_t *d, unsigned n)
{
	volatile uint64_t *e = (volatile uint64_t *)(d + DAFTAR_KEPALA);
	uint8_t *buf[2] = { g_stor.scratch, g_stor.scratch + STOR_HALF };
	uint64_t h[2], len = e[1], t = uk_jam();
	const char *why = g_stor.bd.read_start(g_stor.bd.ctx, p->lun, p->first + e[0] / STOR_BLK, len / STOR_BLK, buf[0]);

	for (unsigned i = 0; !why && i < n; i++) {
		uint64_t ini = len;
		why = g_stor.bd.read_wait(g_stor.bd.ctx);
		if (!why && i + 1 < n) {
			len = e[2 * i + 3];
			why = g_stor.bd.read_start(g_stor.bd.ctx, p->lun, p->first + e[2 * i + 2] / STOR_BLK, len / STOR_BLK, buf[(i + 1) & 1]);
		}
		uk.ufs += uk_jam() - t;
		t = uk_jam();
		if (why)
			break;
		blake2b((uint8_t *)h, STOR_HASH_LEN, buf[i & 1], ini);
		e[2 * i] = h[0];
		e[2 * i + 1] = h[1];
		uk.sidik += uk_jam() - t;
		uk.b_ufs += ini;
		proses_maju(ini);
		ui_tick();
		t = uk_jam();
	}
	return why;
}

static const char *daftar_baca(const struct stor_part *p, uint8_t *d, unsigned n)
{
	const uint64_t *asal = (const uint64_t *)(d + DAFTAR_KEPALA);
	uint64_t *e = (uint64_t *)g_stor.scratch, t = uk_jam(), pos = 0;	/* the contents overwrite the download */
	const char *why = 0;

	for (unsigned i = 0; i < 2 * n; i++)
		e[i] = asal[i];
	for (unsigned i = 0; !why && i < n; i++) {
		why = stor_read(&g_stor, p, e[2 * i], e[2 * i + 1], d + pos);
		pos += e[2 * i + 1];
	}
	uk.ufs += uk_jam() - t;
	if (!why)
		uk.b_ufs += pos;
	return why;
}

static const char *daftar(struct fb *fb, const char *a)
{
	int sidik = starts(a, "hash:");
	uint64_t besar = fb->dl_len, jumlah = 0, h[2];
	uint8_t *d = fb->p->dl_buf;
	unsigned n = 0;
	const char *why, *nama = starts(a + 5, "boot") && !a[9] ? "boot" : starts(a + 5, "userdata") && !a[13] ? "userdata" : 0;

	if ((!sidik && !starts(a, "baca:")) || !nama)
		return "usage: oem daftar:<hash|baca>:<boot|userdata>";
	fb->dl_len = fb->staged_len = 0;	/* both ways overwrite the download; after a failure there is nothing to fetch */
	staged_diam = 0;
	if (!besar)
		return "daftar: belum dikirim";
	const struct stor_part *p = st_part(nama, &why);
	if (!p)
		return why;
	why = daftar_cek(d, besar, p->nblk * STOR_BLK, sidik ? DAFTAR_POTONG : DAFTAR_ISI, &n, &jumlah);
	if (why)
		return why;
	g_stor.fill_len = 0;		/* the scratch area is about to be overwritten */
	if (sidik) {
		blake2b((uint8_t *)h, STOR_HASH_LEN, d, besar);
		dc_flush(d, besar);	/* CPU stores into memory USB will read: no stale dirty line may remain there */
		pr_nama(pr_staged, "sidik jari ", nama);
		proses_mulai(PR_KIRIM, jumlah, pr_staged);
		st_cached(0, 1, 0, 0);
		why = daftar_sidik(p, d, n);
		st_cached(0, 0, 0, 0);
		proses_selesai(!why);
		((volatile uint64_t *)d)[0] = h[0];
		((volatile uint64_t *)d)[1] = h[1];
	} else {
		why = daftar_baca(p, d, n);
		pr_nama(pr_staged, "isi ", nama);
	}
	if (why)
		return why;
	staged_diam = sidik;
	fb->staged_len = sidik ? besar : jumlah;
	telemetri(fb);
	waktu(fb);
	return "";
}

static const char *p_oem_6(void *ctx, struct fb *fb, const char *a)
{
	if (starts(a, "daftar:"))
		return daftar(fb, a + 7);
	if (starts(a, "waktu") && !a[5]) {
		waktu(fb);
		return "";
	}
	const char *e = oem_tema(fb, a);
	return e ? e : p_oem(ctx, fb, a);
}
