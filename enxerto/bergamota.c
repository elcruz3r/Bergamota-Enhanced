/*
 * Bergamota fastboot glue: wires the protocol core (fastboot.c) to the polled
 * DWC3 driver (usb_dwc3.c), the UFS storage (ufs.c + storage.c), the text console,
 * the loader and the reset machinery.
 *
 * MMU stays off while USB runs (all memory is Device; the USB driver assumes that). It is turned on
 * only for a CACHED WINDOW around CPU-heavy storage work (BLAKE2b hashing of what the phone holds,
 * read-back compare): [window: mmu_enable_ranges with the scratch area and the compared image Normal
 * write-back] ... [mmu_off_ret cleans and invalidates everything again]. USB is never polled inside a
 * window. All DMA (UFS, USB) does its own cache maintenance (cache.h) so it is right in both states.
 * The cached MMU for the payload comes up inside loader_boot_payload, after usb_dwc3_stop().
 *
 * No static tables of pointers anywhere in this file (build.sh rejects ABS64
 * relocations): the transport/platform structs are filled in at run time.
 */
#include <stdint.h>
#include "board.h"
#include "bergamota.h"
#include "trans.h"
#include "artdraw.h"
#include "blake2b.h"
#include "bootui.h"
#include "cache.h"
#include "charger.h"
#include "console.h"
#include "fastboot.h"
#include "fbui.h"
#include "fdt.h"
#include "loader.h"
#include "mmu.h"
#include "pmic.h"
#include "storage.h"
#include "menu.h"
#include "tema.h"
#include "ufs.h"
#include "usb_dwc3.h"

/*
 * Download window. Derived from the live DT (dtb/beryllium/live.dts) and tools/mkadt.py:
 * every fixed carve-out ends below 0xb0400000 and the ADT's own pools are validated inside
 * 0x9f800000..0xfd000000 (mkadt.py LOWPOOL_MIN/MAX); the kernel payloads put phys_base at
 * 0x100000000 with mem_size 0xfcc00000 (whole upper DDR bank), so the buffer must live in the
 * low bank. 0xb8000000 + 1 GiB = 0xf8000000 keeps clear of ramoops/ramdump (<= 0xb0400000) and
 * of the ABL scratch area near the top of 4 GiB (its USB event buffer was at 0xfdfc8000).
 * It overlaps xnu's default zero-copy low pool (0xb0400000 + 252 MiB), which xnu only touches
 * after the buffer is dead (the loader has copied everything out by then).
 */
#define DL_BASE		0xb8000000UL
#define DL_SIZE		0x40000000UL	/* 1 GiB */
#define COMPOSE_SIZE	0x00b00000UL		/* bergamota_compose, before the storage scratch area */
#define DL_MIN		0x04000000UL	/* refuse to run with less than 64 MiB */

#define RESTART_BOOTLOADER	0x77665500U
#define RESTART_REBOOT		0x77665501U
#define PSCI_SYSTEM_RESET	0x84000009UL

_Static_assert(USB_LINK_LOST == FB_LINK_LOST, "transport codes");

#define rsr(r) ({ uint64_t _v; __asm__ volatile("mrs %0, " r : "=r"(_v)); _v; })

extern char _head[], _end[];

static uint64_t ms_now(void)
{
	uint64_t t, f;
	__asm__ volatile("isb; mrs %0, cntpct_el0" : "=r"(t) : : "memory");
	f = rsr("cntfrq_el0");
	return t / (f / 1000);
}

static void delay_ms(unsigned ms)
{
	uint64_t end = ms_now() + ms;
	while (ms_now() < end)
		;
}

static uint32_t be32(uintptr_t a)
{
	return __builtin_bswap32(*(volatile uint32_t *)a);
}

/* ---- boot.img cmdline options ---- */

static int starts(const char *s, const char *p)
{
	while (*p && *s == *p)
		s++, p++;
	return !*p;
}

/* Value of "key=" as a whole word of /chosen bootargs, or 0. */
static const char *cmdline_opt(uintptr_t dtb, const char *key)
{
	uint32_t len = 0;
	const char *a = (const char *)fdt_chosen_prop(dtb, "bootargs", &len);

	if (!a)
		return 0;
	for (uint32_t i = 0; i < len && a[i]; i++)
		if ((i == 0 || a[i - 1] == ' ') && starts(a + i, key)) {
			const char *v = a + i;
			while (*key++)
				v++;
			return v;
		}
	return 0;
}

#define RR_BERGAMOTA	0x42455247U	/* 'BERG': written by the kernel for `bergamotareboot bergamota` */

static char entry_why[16];	/* an array: a static string pointer would need an ABS64 relocation */

static void set_entry(const char *s)
{
	unsigned i = 0;
	while (*s && i < sizeof entry_why - 1)
		entry_why[i++] = *s++;
	entry_why[i] = 0;
}

int bergamota_wanted(uintptr_t dtb)
{
	volatile uint32_t *rr = (volatile uint32_t *)IMEM_RESTART_REASON;
	const char *v;

	if (*rr == RR_BERGAMOTA) {
		*rr = 0;	/* one-shot: the next reboot boots normally */
		__asm__ volatile("dsb sy" ::: "memory");
		set_entry("restart reason");
		con_str("ENXERTO", "entered via restart reason");
		return 1;
	}
	v = cmdline_opt(dtb, "bergamota.fastboot=");
	if (v) {
		set_entry("cmdline");
		return *v == '1';
	}
	set_entry("no payload");
	return !loader_has_payload(dtb);
}

/* ---- reset ---- */

static uint64_t smc(uint64_t fn)
{
	register uint64_t x0 __asm__("x0") = fn;
	register uint64_t x1 __asm__("x1") = 0;
	register uint64_t x2 __asm__("x2") = 0;
	register uint64_t x3 __asm__("x3") = 0;
	__asm__ volatile("smc #0" : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3) : : "x4", "x5", "x6", "x7", "x8",
			 "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17", "memory");
	return x0;
}

/* As the kernel (patch 0137): PON reboot reason, IMEM restart reason, PS_HOLD, then PSCI SYSTEM_RESET as the fallback. */
/* The secure firmware switches the PMIC off (as the kernel's shutdown does on this phone). Returns only if refused. */
void bergamota_power_off(void)
{
	smc(0x84000008);	/* PSCI SYSTEM_OFF */
}

static void __attribute__((noreturn)) hw_reset(uint32_t reason)
{
	usb_dwc3_stop();
	/* always written, so that an old reason cannot stick */
	if (pmic_reboot_mode(reason == RESTART_BOOTLOADER ? PMIC_REBOOT_BOOTLOADER : PMIC_REBOOT_NORMAL))
		con_str("RESET", "PON reboot reason not written");
	*(volatile uint32_t *)IMEM_RESTART_REASON = reason;
	__asm__ volatile("dsb sy" ::: "memory");
	*(volatile uint32_t *)PSHOLD = 0;
	__asm__ volatile("dsb sy" ::: "memory");
	delay_ms(2000);
	smc(PSCI_SYSTEM_RESET);
	for (;;)
		__asm__ volatile("wfe");
}

/* ---- screen (fbui.c) ---- */

static struct fb *g_fb;
static uint64_t ui_last_ms, ui_start_ms;
static uint64_t buf_base, buf_size;
static int (*bg_step)(int op);	/* another screen is up (set at run time: no ABS64 relocation) */
static int bg_quit;

static uintptr_t g_dtb;

struct bg_status bg_status;
static int st_lo, st_hi;
static uint64_t st_t_ms, up_done, up_len;
#define STATUS_LOST_MS	120000		/* the laptop's script is gone: say so instead of "working" forever */

static void status_set(int kind, int lo, int hi, const char *text)
{
	unsigned i = 0;

	bg_status.kind = kind;
	bg_status.permille = st_lo = lo;
	st_hi = hi;
	st_t_ms = ms_now();
	for (; text[i] && i < sizeof bg_status.text - 1; i++)
		bg_status.text[i] = text[i];
	bg_status.text[i] = 0;
	if (bg_step)
		bg_step(BG_STATUS);
}

static void proses_lupa(void);
static int (*bg_asal)(int);
static void menu_balik(void);
static int (*bg_cas)(int);		/* the charging screen, behind the fastboot screen */
static int ui_diam;			/* storage is at work for the choice of the look: nothing is drawn */
static const char *simpan_galat;
static int tema_simpanan, warna_simpanan;
static uint32_t simpan_ms;
static void simpan(int t);

static void p_status(void *ctx, int kind, int lo, int hi, const char *text)
{
	(void)ctx;
	if (bg_asal && kind == FB_ST_RUN)
		menu_balik();		/* the laptop's job is not hidden behind the menu */
	if (bg_status.kind != FB_ST_RUN || kind == FB_ST_NONE)
		proses_lupa();		/* the card belongs to the job before */
	status_set(kind, lo, hi, text);
}

/* oem read moves the bar over the first half of from..to, sending the data over the second. */
static void status_move(void)
{
	uint64_t half;

	if (bg_status.kind != FB_ST_RUN)
		return;
	if (up_len)
		half = 500 + up_done * 500 / up_len;
	else if (g_fb->op_kind == FB_OP_HASH && g_fb->op_total)
		half = (g_fb->op_done + g_fb->op_sub) * 500 / g_fb->op_total;
	else
		return;
	int pm = st_lo + (int)((uint64_t)(st_hi - st_lo) * (half > 1000 ? 1000 : half) / 1000);
	if (pm > bg_status.permille)
		bg_status.permille = pm;
	st_t_ms = ms_now();
}

static void ui_update(void);

static void draw_fastboot(void)
{
	fbui_init(entry_why);
	if (tema != TEMA_KLASIK) {
		ui_update();
		return;
	}
	proses_ui_ulang();
	proses_ui(STAGE_PORTRAIT_W, 1);
}

static void draw_starting(void)
{
	fbui_init(entry_why);
	proses_ui_ulang();
	fbui_status(tema == TEMA_KLASIK ? "STARTING" : "Memulai fastboot", "", FBUI_NOBAR, LABEL);
}

/* The fastboot screen takes over from the screen we were serving behind. */
static void bg_leave(void)
{
	int (*step)(int) = bg_step;

	if (!step)
		return;
	bg_cas = bg_asal ? bg_asal : step == menu_step ? 0 : step;
	bg_asal = 0;
	bg_step = 0;
	step(BG_LEAVE);
	bergamota_compose(g_dtb, draw_fastboot);
}

/* no lookup table of string pointers (ABS64 relocations): keep this a real switch */
__attribute__((optimize("no-tree-switch-conversion")))
static const char *usb_state_str(enum usb_state s)
{
	switch (s) {
	case USB_ST_DOWN: return "down";
	case USB_ST_RUNNING: return "no host";
	case USB_ST_RESET: return "reset";
	case USB_ST_ADDRESSED: return "addressed";
	case USB_ST_CONFIGURED: return "configured";
	}
	return "?";
}

static uint32_t le32p(const uint8_t *p)
{
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* tiny string builder, no libc */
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

static void sb_strn(struct sb *b, const char *s, unsigned n)
{
	while (*s && n-- && b->n + 1 < b->max)
		b->d[b->n++] = *s++;
	b->d[b->n] = 0;
}

static void sb_u(struct sb *b, uint64_t v)
{
	char t[20];
	int n = 0;
	do
		t[n++] = '0' + v % 10;
	while ((v /= 10) && n < 20);
	while (n && b->n + 1 < b->max)
		b->d[b->n++] = t[--n];
	b->d[b->n] = 0;
}

static void sb_hex(struct sb *b, uint32_t v)
{
	static const char hex[] = "0123456789abcdef";
	for (int i = 28; i >= 0 && b->n + 1 < b->max; i -= 4)
		b->d[b->n++] = hex[(v >> i) & 15];
	b->d[b->n] = 0;
}

/* bytes as "12.3" MiB */
static void sb_mib(struct sb *b, uint64_t bytes)
{
	uint64_t t = (bytes * 10) >> 20;
	sb_u(b, t / 10);
	sb_str(b, ".");
	sb_u(b, t % 10);
}

#include "proses.h"
#include "ukur.h"

static void ui_diag(enum usb_state st, int show)
{
	static char l0[96], l1[96], l2[96];
	struct usb_dwc3_info *u = &usb_info;
	struct fb *fb = g_fb;
	struct sb b0 = { l0, 0, sizeof l0 }, b1 = { l1, 0, sizeof l1 }, b2 = { l2, 0, sizeof l2 };

	if (!show) {
		fbui_diag(0, 0, 0);
		return;
	}
	l0[0] = l1[0] = l2[0] = 0;
	sb_str(&b0, "usb "); sb_str(&b0, usb_state_str(st));
	sb_str(&b0, "  ev "); sb_hex(&b0, u->events);
	sb_str(&b0, " rst "); sb_hex(&b0, u->resets);
	sb_str(&b0, " setup "); sb_hex(&b0, u->setups);
	sb_str(&b0, " last "); sb_hex(&b0, le32p(u->last_setup));
	sb_str(&b1, "dwc3 id "); sb_hex(&b1, u->gsnpsid);
	sb_str(&b1, " dsts "); sb_hex(&b1, u->dsts);
	sb_str(&b1, " gctl "); sb_hex(&b1, u->gctl_abl); sb_str(&b1, "/"); sb_hex(&b1, u->gctl_now);
	sb_str(&b1, " qusb "); sb_hex(&b1, u->qusb_pwr_before << 8 | u->qusb_pwr_after);
	sb_str(&b1, " pll "); sb_hex(&b1, u->qusb_pll_after);
	sb_str(&b1, " smmu "); sb_hex(&b1, (uint32_t)u->smmu_rc); sb_str(&b1, "/"); sb_hex(&b1, u->smmu_info);
	sb_str(&b2, "buf "); sb_hex(&b2, (uint32_t)buf_base); sb_str(&b2, "+"); sb_u(&b2, buf_size >> 20); sb_str(&b2, "MiB");
	if (fb) {
		sb_str(&b2, "  cmd "); sb_strn(&b2, fb->last_cmd, 24);
		sb_str(&b2, "  reply "); sb_strn(&b2, fb->last_resp, 24);
	}
	fbui_diag(l0, l1, l2);
}

/* "187 MB/s" from bytes over milliseconds (decimal MB like fastboot tools print) */
static void sb_rate(struct sb *b, uint64_t bytes, uint64_t ms)
{
	if (!ms)
		return;
	sb_u(b, bytes / 1000 / ms);
	sb_str(b, " MB/s");
}

static char last_summary[64];	/* result of the last flash/hash, shown while idle */
static uint64_t op_t0_ms;
static int op_prev_kind;

/* no lookup table of string pointers (ABS64 relocations) */
__attribute__((optimize("no-tree-switch-conversion")))
static const char *op_title(int kind)
{
	switch (kind) {
	case FB_OP_FLASH: return "FLASHING ";
	case FB_OP_ERASE: return "ERASING ";
	}
	return "READING ";	/* hash: the phone's partition is read and hashed */
}

static void upper(struct sb *b, const char *s)
{
	for (; *s && b->n + 1 < b->max; s++)
		b->d[b->n++] = (*s >= 'a' && *s <= 'z') ? (char)(*s - 32) : *s;
	b->d[b->n] = 0;
}

/* The fastboot screen in the looks of tema.h, from the same state as below. */
static void ui_tema(enum usb_state st, uint64_t now)
{
	struct tema_isi t;
	struct fb *fb = g_fb;

	tema_kosong(&t);
	if (fb && fb->op_kind != FB_OP_NONE && !(fb->op_kind == FB_OP_HASH && bg_status.kind == FB_ST_RUN)) {
		uint64_t done = fb->op_done + fb->op_sub, total = fb->op_total, ms = now - op_t0_ms;
		int tulis = fb->op_kind == FB_OP_FLASH;

		t.pm = total ? (int)(done >= total ? 1000 : done * 1000 / total) : 0;
		TKU(t.besar, (unsigned)t.pm / 10);
		TK(t.besar, t.pm >= 1000 ? "" : "%");
		TK(t.judul, tulis ? "Memasang " : fb->op_kind == FB_OP_ERASE ? "Menghapus " : "Membaca ");
		TK(t.judul, tulis && fb->label[0] ? fb->label : fb->op_name);
		TK(t.ket, fb->op_kind == FB_OP_HASH ? "Hanya membaca, data tidak diubah" : "Jangan tekan Power");
		TK(t.k[0], "Bagian HP");
		TK(t.v[0], fb->op_name);
		TK(t.k[1], tulis ? "Tertulis" : fb->op_kind == FB_OP_ERASE ? "Terhapus" : "Terbaca");
		TKP(t.v[1], done / 100000);
		TK(t.v[1], " dari ");
		TKP(t.v[1], total / 100000);
		TK(t.v[1], " MB");
		if (ms && done) {
			TK(t.k[2], "Kecepatan");
			TKP(t.v[2], done / ms * 1000 / 100000);
			TK(t.v[2], " MB/s");
		}
		TK(t.bawah, "Jangan cabut kabel");
	} else if (bg_status.kind) {
		tema_kerja(&t);
	} else if (pr.jalan || (fb && fb->dl_want > DAFTAR_BESAR)) {
		int pm = proses_permille();

		(void)proses_isi(&t);
		t.pm = pm;
		TKU(t.besar, pm < 0 ? 0 : (unsigned)pm / 10);
		TK(t.besar, pm >= 1000 ? "" : "%");
		TK(t.judul, pr.arah == PR_KIRIM ? "Mengirim ke laptop" : "Menerima file");
		TK(t.bawah, "Jangan cabut kabel");
	} else {
		int sudah = last_summary[0] == 'w';		/* p_flash_end: written, and read back if asked */

		TK(t.besar, sudah ? "Beres" : "Siap");
		if (st == USB_ST_CONFIGURED) {
			if (fb && fb->dl_len) {
				TK(t.judul, "File sudah diterima");
				TK(t.ket, "Ada di memori HP, belum dipasang");
				TK(t.k[2], "Ukuran");
				TKP(t.v[2], fb->dl_len / 100000);
				TK(t.v[2], " MB");
				t.pm = 1000;
			} else {
				TK(t.judul, sudah ? "Sudah ditulis" : "Mode fastboot");
				TK(t.ket, last_summary[0] ? last_summary : "Menunggu perintah dari laptop");
				t.pm = sudah ? 1000 : 0;
			}
			TK(t.k[1], "Perintah terakhir");
			TK(t.v[1], fb && fb->n_cmds ? "" : "Belum ada");
			for (unsigned i = 0; fb && i < 20 && fb->last_cmd[i]; i++)
				t.v[1][i] = fb->last_cmd[i], t.v[1][i + 1] = 0;
		} else {
			TK(t.judul, st == USB_ST_RESET || st == USB_ST_ADDRESSED ? "Menyambung" : "Sambungkan ke laptop");
			TK(t.ket, st == USB_ST_RESET || st == USB_ST_ADDRESSED ? "Laptop ditemukan" : "Colokkan kabel USB");
		}
		TK(t.k[0], "Laptop");
		TK(t.v[0], st == USB_ST_CONFIGURED ? "Tersambung" : "Menunggu");
		TK(t.bawah, "Tahan Power 10 detik untuk restart");
	}
	pr.baru = 0;
	tema_layar(&t);
}

/* Derive the status from USB + protocol state; fbui only redraws what changed. */
static void ui_update(void)
{
	static char text[48], detail[72];
	struct fb *fb = g_fb;
	enum usb_state st = usb_dwc3_state();
	struct sb bt = { text, 0, sizeof text }, bd = { detail, 0, sizeof detail };
	int permille = FBUI_NOBAR;
	uint32_t fg = FBUI_OK_COLOR;
	uint64_t now = ms_now();

	text[0] = detail[0] = 0;
	if (fb && fb->op_kind != op_prev_kind) {
		op_prev_kind = fb->op_kind;
		op_t0_ms = now;
	}
	if (tema != TEMA_KLASIK) {
		ui_tema(st, now);
		return;
	}
	if (fb && fb->op_kind != FB_OP_NONE && !(fb->op_kind == FB_OP_HASH && bg_status.kind == FB_ST_RUN)) {
		/* partition, MiB done, speed (Bergamota style: lime status, pale detail) */
		uint64_t done = fb->op_done + fb->op_sub, total = fb->op_total;
		unsigned pm = total ? (unsigned)(done * 1000 / total) : 0;
		if (pm > 1000)
			pm = 1000;
		sb_str(&bt, op_title(fb->op_kind));
		if (fb->op_kind == FB_OP_FLASH && fb->label[0]) {
			sb_str(&bt, fb->label); sb_str(&bt, " -> ");
		}
		upper(&bt, fb->op_name);
		sb_str(&bt, " "); sb_u(&bt, pm / 10); sb_str(&bt, "%");
		sb_mib(&bd, done); sb_str(&bd, " / "); sb_mib(&bd, total); sb_str(&bd, " MiB  ");
		sb_rate(&bd, done, now - op_t0_ms);
		if (fb->op_kind == FB_OP_FLASH) {
			sb_str(&bd, "  total "); sb_mib(&bd, fb->wr_bytes + fb->op_sub); sb_str(&bd, " MiB written");
		}
		permille = (int)pm;
		fg = TEXT;
	} else if (fb && fb->dl_want > DAFTAR_BESAR) {
		unsigned pm = (unsigned)(fb->dl_got * 1000 / fb->dl_want);
		sb_str(&bt, "BEKERJA");		/* the numbers are on the card */
		sb_str(&bd, "jangan cabut kabel");
		permille = (int)pm;
		fg = TEXT;
	} else if (bg_status.kind) {
		int run = bg_status.kind == FB_ST_RUN;
		sb_str(&bt, bg_status.text);
		if (run)
			permille = proses_permille();
		if (run && bg_status.permille >= 0) {
			permille = bg_status.permille;
			sb_str(&bt, " "); sb_u(&bt, (unsigned)permille / 10); sb_str(&bt, "%");
		}
		sb_str(&bd, run ? "BEKERJA, jangan cabut kabel" : bg_status.kind == FB_ST_OK ? "BERHASIL" : "GAGAL");
		fg = bg_status.kind == FB_ST_FAIL ? FBUI_ERR_COLOR : TEXT;
	} else if (pr.jalan) {
		sb_str(&bt, "BEKERJA");
		sb_str(&bd, "jangan cabut kabel");
		permille = proses_permille();
		fg = TEXT;
	} else if (st == USB_ST_CONFIGURED) {
		if (fb && fb->dl_len) {
			sb_str(&bt, "READY ");
			sb_str(&bt, fb->label);
			sb_str(&bd, "image in memory: "); sb_mib(&bd, fb->dl_len); sb_str(&bd, " MiB");
			permille = 1000;
		} else {
			sb_str(&bt, fb && fb->n_cmds ? "READY" : "CONNECTED");
			if (last_summary[0])
				sb_str(&bd, last_summary);
			else
				sb_str(&bd, "waiting for fastboot commands");
		}
		fg = TEXT;
	} else if (st == USB_ST_RESET || st == USB_ST_ADDRESSED) {
		sb_str(&bt, "CONNECTING");
		sb_str(&bd, "USB host found");
	} else {
		sb_str(&bt, "CONNECT TO YOUR LAPTOP");
		sb_str(&bd, "plug in the USB cable");
	}
	fbui_status(text, detail, permille, fg);
	proses_ui(STAGE_PORTRAIT_W, 1);
	{
		static char chg[48];

		enxerto_charger_line(chg, sizeof chg);	/* cached text, no hardware access */
		fbui_charge(chg);
	}
	ui_diag(st, st != USB_ST_CONFIGURED && now - ui_start_ms > 20000);
}

/* The menu in front of the charging screen; BG_BALIK leads back. */
static void menu_di_depan(void)
{
	bg_step(BG_LEAVE);		/* a dark screen lights up */
	bg_asal = bg_step;
	bg_step = menu_step;
	menu_awal(g_dtb, 1);
}

static void menu_balik(void)
{
	bg_step = bg_asal;
	bg_asal = 0;
	bg_step(BG_GAMBAR);
}

/* The keys and the laptop choose here. */
static void dipilih(void)
{
	simpan(tema);
	if (bg_step)
		bg_step(BG_GAMBAR);
	else
		bergamota_compose(g_dtb, draw_fastboot);
}

void tema_pilih(int t)
{
	tema = t;
	dipilih();
}

void warna_pilih(int w)
{
	warna_pakai(w);
	dipilih();
}

/* oem layar[:cas|fastboot|menu], oem tema[:<name>], oem warna[:<name>]; a space does as well as the colon. 0: not one of these */
static const char *oem_tema(struct fb *fb, const char *a)
{
	char l[96];
	struct sb b = { l, 0, sizeof l };
	int layar = starts(a, "layar"), w = starts(a, "warna"), n = layar || w ? 5 : 4;

	l[0] = 0;
	if ((!layar && !w && !starts(a, "tema")) || (a[n] && a[n] != ':' && a[n] != ' '))
		return 0;
	if (a[n] && bg_status.kind == FB_ST_RUN)
		return "HP sedang bekerja";
	if (layar) {
		const char *ke = a[n] ? a + n + 1 : "";
		int cas = starts(ke, "cas") && !ke[3], menu = starts(ke, "menu") && !ke[4];

		if (a[n] && !cas && !menu && !(starts(ke, "fastboot") && !ke[8]))
			return "usage: oem layar:<cas|fastboot|menu>";
		if (cas || menu) {
			if (!bg_step && !bg_cas)
				return "layar: HP tidak dinyalakan lewat layar cas";
			if (cas && bg_step == menu_step && !bg_asal)
				return "layar: menu ini dari logo, bukan dari layar cas";
			if (!bg_step)
				bg_step = bg_cas;
			else if (cas && bg_asal)
				bg_step = bg_asal;
			if (cas)
				bg_asal = 0;
			if (menu && bg_step != menu_step)
				menu_di_depan();
			else if (cas) {
				bg_step(BG_LEAVE);
				bg_step(BG_GAMBAR);
			}
		} else if (a[n]) {
			bg_leave();
		}
		sb_str(&b, "layar: ");
		sb_str(&b, !bg_step ? "fastboot" : bg_step == menu_step ? "menu" : "cas");
		fb_info(fb, l);
		if (bg_step == menu_step)
			fb_info(fb, bg_asal ? "30 detik tanpa tombol: ke layar cas" : "30 detik tanpa tombol: masuk iOS");
		return "";
	}
	if (a[n] && w) {
		int t = warna_cari(a + n + 1);
		if (t < 0)
			return "usage: oem warna:<bergamot|jeruk|langit>";
		warna_pilih(t);
	} else if (a[n]) {
		int t = tema_cari(a + n + 1);
		if (t < 0)
			return "usage: oem tema:<newton|bersih|klasik>";
		tema_pilih(t);
	}
	sb_str(&b, w ? "warna: " : "tema: ");
	sb_str(&b, w ? warna_nama(warna) : tema_nama(tema));
	fb_info(fb, l);
	fb_info(fb, w ? "pilihan: bergamot jeruk langit" : "pilihan: newton bersih klasik");
	b.n = 0;
	sb_str(&b, "tersimpan: ");
	sb_str(&b, !tema_simpanan ? "tidak" : w ? warna_nama(warna_simpanan) : tema_nama(tema_simpanan - 1));
	sb_str(&b, simpan_galat ? ", " : "");
	sb_str(&b, simpan_galat ? simpan_galat : "");
	fb_info(fb, l);
	b.n = 0;
	sb_str(&b, "saat nyala dibaca dalam ");
	sb_u(&b, simpan_ms);
	sb_str(&b, " ms");
	fb_info(fb, l);
	return "";
}

/* Cheap enough to call from every wait loop: updates at most every 250 ms. */
static void ui_tick_isi(void)
{
	if (ui_diam)
		return;
	status_move();
	if (bg_step) {
		/* reading (hash, oem read) leaves the charging screen alone, dark or lit */
		if (!g_fb || ((g_fb->op_kind == FB_OP_NONE || g_fb->op_kind == FB_OP_HASH) && g_fb->dl_want <= DAFTAR_BESAR)) {
			static int shown;
			if (bg_status.kind == FB_ST_RUN && (bg_status.permille != shown || pr.baru) && ms_now() - ui_last_ms >= 250) {
				bg_step(BG_STATUS);
				shown = bg_status.permille;
				ui_last_ms = ms_now();
			}
			return;
		}
		bg_leave();
	}
	uint64_t t = ms_now();
	if (t - ui_last_ms < 250)
		return;
	ui_last_ms = t;
	enxerto_charger_tick(0);	/* re-plug / APSD / temperature re-check, at most every 5 s */
	ui_update();
}

static void ui_tick(void)
{
	uint64_t t = uk_t();

	ui_tick_isi();
	uk.layar += uk_t() - t;
}

/* ---- transport + platform callbacks ---- */

static void p_charger(void *ctx, int raw, char *buf, unsigned n)
{
	(void)ctx;
	enxerto_charger_tick(1);	/* a getvar answers with fresh registers */
	if (raw)
		enxerto_charger_raw(buf, n);
	else
		enxerto_charger_status(buf, n);
}

static int t_recv_cmd(void *ctx, char *buf, unsigned max)
{
	(void)ctx;
	if (bg_quit)
		return FB_EOF;
	proses_selesai(0);	/* back to waiting for commands with a transfer still open: it broke off */
	if (!uk_tunggu)
		uk_tunggu = uk_jam();
	int r = usb_dwc3_cmd_poll(buf, max);
	if (r > 0) {
		uk.laptop += uk_jam() - uk_tunggu;
		uk_tunggu = 0;
		uk.perintah++;
	}
	return r;
}

static int t_send(void *ctx, const char *buf, unsigned len)
{
	(void)ctx;
	return usb_dwc3_bulk_in(buf, len);
}

static void usb_idle(void)
{
	ui_tick();
}

static int t_recv_data(void *ctx, uint8_t *dst, uint64_t len)
{
	int kartu = g_fb->dl_want > DAFTAR_BESAR;

	(void)ctx;
	if (kartu && !g_fb->dl_got)
		proses_mulai(PR_TERIMA, len, g_fb->label);
	uint64_t t = uk_jam();
	int r = usb_dwc3_bulk_out(dst, len, usb_idle);
	uk.usb += uk_jam() - t;
	if (r > 0)
		uk.b_usb += (uint64_t)r;
	if (kartu && r > 0 && (uint64_t)r <= len) {
		if (!g_fb->dl_got && !pr.umum && r >= 8 && starts((const char *)dst, "ANDROID!"))
			pr_nama(pr.nama, "image boot ", g_fb->label);
		proses_maju((uint64_t)r);
		if ((uint64_t)r == len)
			proses_selesai(1);
	}
	return r;
}

static int staged_diam;	/* what upload sends is a table of fingerprints: not part of the job on the card */

static int t_send_data(void *ctx, const uint8_t *src, uint64_t len)
{
	(void)ctx;
	int r = 0;
	uint64_t t = uk_jam();

	/* in pieces, for the bar; whole USB packets, so the host sees one transfer */
	up_len = len;
	if (!staged_diam)
		proses_mulai(PR_KIRIM, len, pr_staged);
	for (up_done = 0; !r && up_done < len;) {
		uint64_t n = len - up_done > 1u << 20 ? 1u << 20 : len - up_done;
		r = usb_dwc3_bulk_in_dma(src + up_done, n, usb_idle);
		up_done += n;
		if (!r)
			uk.b_usb += n;
		if (!r && !staged_diam)
			proses_maju(n);
	}
	if (!r)
		status_move();
	up_len = 0;
	uk.usb += uk_jam() - t;
	proses_selesai(!r);
	if (bg_step && bg_status.kind == FB_ST_RUN) {
		t = uk_t();
		bg_step(BG_STATUS);
		uk.layar += uk_t() - t;
	}
	return r;
}

static void p_idle(void *ctx, struct fb *fb)
{
	(void)ctx;
	(void)fb;
	if (bg_status.kind == FB_ST_RUN && ms_now() - st_t_ms > STATUS_LOST_MS)
		status_set(FB_ST_FAIL, -1, -1, "Laptop berhenti memberi kabar");
	if (bg_step) {
		uint64_t t = uk_t();
		int r = bg_step(BG_POLL);
		uk.jaga += uk_t() - t;
		if (r == BG_QUIT)
			bg_quit = 1;
		else if (r == BG_FASTBOOT)
			bg_leave();
		else if (r == BG_MENU)
			menu_di_depan();
		else if (r == BG_BALIK)
			menu_balik();
		return;
	}
	ui_tick();
}

/* [off, off + size) of the SWEETXNU payload inside the download, or a reason. */
static const char *payload_range(const uint8_t *img, uint64_t len, uintptr_t *lo, uintptr_t *hi)
{
	uint64_t off = 0, size = 0;
	const char *why = "bad image";

	if (!fb_find_payload(img, len, &off, &size, &why))
		return why;
	*lo = (uintptr_t)img + off;
	*hi = *lo + size;
	return 0;
}

static const char *p_check_boot(void *ctx, const uint8_t *img, uint64_t len)
{
	uintptr_t lo = 0, hi = 0;
	const char *why = payload_range(img, len, &lo, &hi);

	(void)ctx;
	if (why)
		return why;
	return loader_check(lo, hi);
}

static void __attribute__((noreturn)) boot_failed(const char *why)
{
	if (bootui_active()) {
		bootui_fail(why);
		delay_ms(8000);
	}
	tema = TEMA_KLASIK;		/* the page with the log exists in that look only */
	bergamota_compose(g_dtb, draw_fastboot);
	fbui_error(why, "back to ABL fastboot in 20 s");
	delay_ms(20000);
	hw_reset(RESTART_BOOTLOADER);
}

static void p_boot(void *ctx, const uint8_t *img, uint64_t len)
{
	uintptr_t lo = 0, hi = 0;
	const char *why = payload_range(img, len, &lo, &hi);

	(void)ctx;
	bg_leave();
	if (why)
		boot_failed(why);
	if (tema == TEMA_KLASIK)
		fbui_status("BOOTING PAYLOAD", "stopping USB, handing over", 1000, TEXT);
	else
		fbui_status("Menyalakan image dari laptop", "USB dimatikan", 1000, TEXT);
	con_str("BOOT", "downloaded image, stopping USB");
	usb_dwc3_stop();
	why = loader_boot_payload(lo, hi, 1);
	boot_failed(why);
}

static void p_reboot(void *ctx, int mode)
{
	(void)ctx;
	bg_leave();
	if (tema == TEMA_KLASIK)
		fbui_status("REBOOTING", mode ? "to the bootloader" : "", FBUI_NOBAR, LABEL);
	else
		fbui_status("Memulai ulang", mode ? "Ke FASTBOOT Poco" : "", FBUI_NOBAR, LABEL);
	con_str("RESET", mode ? "reboot-bootloader" : "reboot");
	delay_ms(300);		/* the OKAY has completed on the wire; give the host a moment */
	hw_reset(mode ? RESTART_BOOTLOADER : RESTART_REBOOT);
}

/* ---- storage: UFS + GPT allowlist (ufs.c, storage.c), lazily brought up on the first storage command ---- */

static struct stor g_stor;
static int stor_up;
static uint64_t scratch_base, compose_base;
static int win_depth;
static struct mmu_range win_r[3];
static uint64_t last_info_ms;

#define PAGE16K	0x4000UL

/*
 * Cached window (see the file comment): the scratch area and [lo, hi) become Normal write-back, the image
 * too. USB must not run inside. Nested requests share one window.
 */
static void st_cached(void *ctx, int on, const void *lo, const void *hi)
{
	(void)ctx;
	if (on) {
		if (win_depth++)
			return;
		struct mmu_range ex[2];
		unsigned n = 0;
		ex[n++] = (struct mmu_range){ scratch_base, scratch_base + STOR_SCRATCH };
		if (hi > lo)
			ex[n++] = (struct mmu_range){ (uintptr_t)lo, (uintptr_t)hi };
		struct mmu_info mi;
		if (mmu_enable_ranges(&mi, ex, (int)n)) {
			win_depth = 0;		/* no window: everything still works, only slow where the CPU reads data */
			return;
		}
		/* the ranges mmu_off_ret cleans: the image and the extra ranges, rounded like the mapping */
		win_r[0] = (struct mmu_range){ mi.img_lo, mi.img_hi };
		for (unsigned i = 0; i < 2; i++) {
			struct mmu_range r = ex[i < n ? i : 0];
			win_r[1 + i] = (struct mmu_range){ r.lo & ~(PAGE16K - 1), (r.hi + PAGE16K - 1) & ~(PAGE16K - 1) };
		}
		return;
	}
	if (win_depth && --win_depth == 0)
		mmu_off_ret(win_r);
}

static void st_progress(void *ctx, uint64_t bytes)
{
	(void)ctx;
	if (!g_fb)
		return;
	g_fb->op_sub += bytes;
	ui_tick();
	/* keep the host's fastboot client talking during long commands (not inside the cached window:
	   the USB driver assumes MMU off) */
	uint64_t t = ms_now();
	if (!win_depth && t - last_info_ms > 2000 && g_fb->op_total) {
		static char line[40];
		struct sb b = { line, 0, sizeof line };
		line[0] = 0;
		sb_str(&b, g_fb->op_name); sb_str(&b, " ");
		sb_u(&b, (g_fb->op_done + g_fb->op_sub) * 100 / g_fb->op_total); sb_str(&b, "%");
		fb_info(g_fb, line);
		last_info_ms = t;
	}
}

/* NULL when UFS and the GPT scan are usable, else why not. */
static const char *st_ensure(void)
{
	if (!stor_up) {
		int rc = ufs_init();
		if (rc)
			return ufs_errstr(rc);
		ufs_blkdev(&g_stor.bd);
		g_stor.ctx = 0;
		g_stor.scratch = (uint8_t *)scratch_base;
		g_stor.cached = st_cached;
		g_stor.progress = st_progress;
		ufs_set_idle(ui_tick);
		/* stale dirty lines ABL left in the scratch area must never be evicted over our data */
		dc_flush(g_stor.scratch, STOR_SCRATCH);
		stor_up = 1;
	}
	if (!g_stor.scanned) {
		const char *e = stor_scan(&g_stor);
		if (e && !g_stor.nparts)
			return e;
	}
	return 0;
}

static const char *p_part_info(void *ctx, const char *name, uint64_t *size)
{
	const char *why = st_ensure();
	const struct stor_part *p;

	(void)ctx;
	if (why)
		return why;
	p = stor_find(&g_stor, name, &why);
	if (!p)
		return why;
	*size = p->nblk * STOR_BLK;
	return 0;
}

static const struct stor_part *st_part(const char *name, const char **why)
{
	*why = st_ensure();
	return *why ? 0 : stor_find(&g_stor, name, why);
}

/* ---- the info and log pages of the charging screen ---- */

struct bg_info bg_info;

static uint32_t le32(const uint8_t *p)
{
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* The image in `boot`: the name in its header, and the SHA-256 that out/versi/SHA256SUMS lists. */
static const char *info_boot(void)
{
	const char *why;
	const struct stor_part *p = st_part("boot", &why);
	const uint8_t *h = g_stor.scratch;
	struct sb bn = { bg_info.name, 0, sizeof bg_info.name }, bh = { bg_info.hash, 0, sizeof bg_info.hash };
	uint8_t sum[32];

	if (!p)
		return why;
	g_stor.fill_len = 0;
	if ((why = g_stor.bd.read(g_stor.bd.ctx, p->lun, p->first, 1, g_stor.scratch)))
		return why;
	uint64_t k = le32(h + 8), r = le32(h + 16), len = 4096 + ((k + 4095) & ~4095UL) + ((r + 4095) & ~4095UL);
	if (!starts((const char *)h, "ANDROID!") || le32(h + 36) != 4096 || len > p->nblk * STOR_BLK)
		return "bukan image boot";
	for (int i = 48; i < 64 && h[i] >= ' ' && h[i] <= '~'; i++)
		bn.d[bn.n++] = (char)h[i];
	bn.d[bn.n] = 0;
	if (!bn.n)
		sb_str(&bn, "tanpa nama (image lama)");
	if ((why = stor_sha256(&g_stor, p, len, sum)))
		return why;
	sb_hex(&bh, (uint32_t)sum[0] << 24 | (uint32_t)sum[1] << 16 | (uint32_t)sum[2] << 8 | sum[3]);
	sb_str(&bh, "  ");
	sb_mib(&bh, len);
	sb_str(&bh, " MiB");
	return 0;
}

/*
 * The kernel keeps its console in the last 1 + 1024 blocks of userdata (patch 0047, tools/bergamota-log.py): a header, then a ring.
 * Shows the end of it, from the panic on if there is one. Without a panic, neighbours that start alike are shown once, the newest.
 */
#define RING		(4UL << 20)
#define TAIL		(256UL << 10)
static const char *info_log(void)
{
	const char *why;
	const struct stor_part *p = st_part("userdata", &why);
	uint8_t *b = g_stor.scratch;
	struct sb bl = { bg_info.last, 0, sizeof bg_info.last };

	if (!p)
		return why;
	if (p->nblk < 1 + RING / STOR_BLK)
		return "userdata terlalu kecil";
	uint64_t at = p->first + p->nblk - RING / STOR_BLK;	/* the ring's first block */
	if ((why = g_stor.bd.read(g_stor.bd.ctx, p->lun, at - 1, 1, b)))
		return why;
	uint64_t total = le32(b + 16) | (uint64_t)le32(b + 20) << 32;
	if (!starts((const char *)b, "SWEETLOG") || le32(b + 12) != RING || !total)
		return "belum ada log";
	/* whole blocks up to the one the log ends in; the ring may wrap in between */
	uint64_t last = (total - 1) / STOR_BLK, first = last >= TAIL / STOR_BLK ? last - TAIL / STOR_BLK + 1 : 0;
	for (uint64_t i = first, n; i <= last; i += n) {
		uint64_t r = i % (RING / STOR_BLK);
		n = last - i + 1;
		if (n > RING / STOR_BLK - r)
			n = RING / STOR_BLK - r;
		if ((why = g_stor.bd.read(g_stor.bd.ctx, p->lun, at + r, n, b + (i - first) * STOR_BLK)))
			return why;
	}
	int end = (int)(total - first * STOR_BLK), panic = -1, off = 0;
	b[end] = 0;		/* the scratch area is far bigger than TAIL */
	for (int i = 0; i < end; i++) {
		if (b[i] == 'p' && starts((const char *)b + i, "panic(cpu"))
			panic = i;
		if ((b[i] == 'M' && starts((const char *)b + i, "MACH Reboot")) || (b[i] == 'C' && starts((const char *)b + i, "CPU halted")))
			off = i;
	}
	bg_info.alert = panic >= 0;
	bg_info.show = panic >= 0 || !off || end - off >= 128;
	sb_str(&bl, panic >= 0 ? "PANIC, lihat log" : bg_info.show ? "terputus tanpa tanda mati" : "dimatikan dengan benar");
	/* backwards from the end, or from a screenful after the panic */
	int n = BG_LOG_ROWS, e = end, rows = 0;
	if (panic >= 0)
		for (e = panic; e < end; e++)
			if (b[e] == '\n' && ++rows == BG_LOG_ROWS)
				break;
	while (n && e > (panic >= 0 ? panic : 0)) {
		int s = e, len, same = 0;
		while (s && b[s - 1] != '\n')
			s--;
		len = e - s;
		e = s - 1;
		if (len && b[s + len - 1] == '\r')
			len--;
		if (!len)
			continue;
		if (panic < 0 && starts((const char *)b + s, "[System Event]"))
			continue;		/* launchd prints these twice; the other line has the date */
		if (panic < 0 && n < BG_LOG_ROWS)
			while (same < 24 && same < len && (char)b[s + same] == bg_info.log[n][same])
				same++;
		if (same == 24)
			continue;
		n--;
		for (int i = 0; i < BG_LOG_COLS; i++)
			bg_info.log[n][i] = i >= len ? 0 : b[s + i] < ' ' || b[s + i] > '~' ? '.' : (char)b[s + i];
	}
	bg_info.nlog = BG_LOG_ROWS - n;
	for (int i = 0; n && i < bg_info.nlog; i++)
		for (int j = 0; j <= BG_LOG_COLS; j++)
			bg_info.log[i][j] = bg_info.log[n + i][j];
	return 0;
}

int bergamota_info(void)
{
	const char *why;

	/* with step gone, waiting for the storage would draw the fastboot screen */
	if (!bg_step || !scratch_base)
		return 0;
	bg_info.name[0] = bg_info.hash[0] = bg_info.last[0] = 0;
	bg_info.alert = bg_info.show = bg_info.nlog = 0;
	if ((why = info_boot())) {
		struct sb b = { bg_info.name, 0, sizeof bg_info.name };
		sb_str(&b, why);
	}
	if ((why = info_log())) {
		struct sb b = { bg_info.last, 0, sizeof bg_info.last };
		bg_info.nlog = bg_info.show = 0;
		sb_str(&b, why);
	}
	return 1;
}

static uint64_t fl_t0_ms;

static const char *p_flash_begin(void *ctx, const char *name, const uint8_t *img, uint64_t img_len, uint64_t total)
{
	const char *why;

	(void)ctx;
	(void)total;
	if (!st_part(name, &why))
		return why;
	last_summary[0] = 0;
	fl_t0_ms = ms_now();
	if (g_stor.verify)
		st_cached(0, 1, img, img + img_len);
	return 0;
}

static const char *p_part_write(void *ctx, const char *name, uint64_t off, const uint8_t *src, uint64_t len)
{
	const char *why;
	const struct stor_part *p = st_part(name, &why);

	(void)ctx;
	return p ? stor_write(&g_stor, p, off, src, len) : why;
}

static const char *p_part_fill(void *ctx, const char *name, uint64_t off, uint64_t len, uint32_t pat)
{
	const char *why;
	const struct stor_part *p = st_part(name, &why);

	(void)ctx;
	return p ? stor_fill(&g_stor, p, off, len, pat) : why;
}

static const char *p_flash_end(void *ctx, const char *name, int ok)
{
	const char *why, *e = 0;
	const struct stor_part *p = st_part(name, &why);
	struct fb *fb = g_fb;

	(void)ctx;
	if (g_stor.verify)
		st_cached(0, 0, 0, 0);
	if (!p)
		return why;
	if (ok)
		e = stor_sync(&g_stor, p);	/* device write cache -> flash before anyone resets the phone */
	if (ok && !e && fb) {
		static char line[64];
		struct sb b = { line, 0, sizeof line };
		uint64_t ms = ms_now() - fl_t0_ms;
		line[0] = 0;
		sb_str(&b, "wrote ");
		if (fb->label[0]) {
			sb_str(&b, fb->label); sb_str(&b, " -> ");
		}
		sb_str(&b, name); sb_str(&b, " ");
		sb_mib(&b, fb->op_done); sb_str(&b, " MiB ");
		sb_rate(&b, fb->op_done, ms ? ms : 1);
		if (g_stor.verify)
			sb_str(&b, " (verified)");
		for (unsigned i = 0; i < sizeof last_summary - 1 && line[i]; i++)
			last_summary[i] = line[i], last_summary[i + 1] = 0;
	}
	return e;
}

static const char *p_part_erase(void *ctx, const char *name)
{
	const char *why;
	const struct stor_part *p = st_part(name, &why);

	(void)ctx;
	if (!p)
		return why;
	const char *e = stor_erase(&g_stor, p);
	return e ? e : stor_sync(&g_stor, p);
}

static const char *p_part_hash(void *ctx, const char *name, uint64_t off, uint64_t len, uint32_t bs, uint8_t *out)
{
	const char *why;
	const struct stor_part *p = st_part(name, &why);

	(void)ctx;
	if (!p)
		return why;
	/* the table is written with CPU stores into memory USB will DMA from: no stale dirty line may remain there */
	dc_flush(out, (len + bs - 1) / bs * STOR_HASH_LEN);
	last_summary[0] = 0;
	pr_nama(pr_staged, "sidik jari ", name);
	staged_diam = 0;
	uint64_t t0 = ms_now();
	const char *e = stor_hash(&g_stor, p, off, len, bs, out);
	if (!e && g_fb) {
		static char line[64];
		struct sb b = { line, 0, sizeof line };
		line[0] = 0;
		sb_str(&b, "hashed "); sb_str(&b, name); sb_str(&b, " "); sb_mib(&b, len); sb_str(&b, " MiB ");
		sb_rate(&b, len, ms_now() - t0 + 1);
		for (unsigned i = 0; i < sizeof last_summary - 1 && line[i]; i++)
			last_summary[i] = line[i], last_summary[i + 1] = 0;
	}
	return e;
}

static const char *p_part_read(void *ctx, const char *name, uint64_t off, uint64_t len, uint8_t *out)
{
	const char *why;
	const struct stor_part *p = st_part(name, &why);

	(void)ctx;
	if (!p)
		return why;
	staged_diam = 0;
	uint64_t t = uk_jam();
	why = stor_read(&g_stor, p, off, len, out);
	uk.ufs += uk_jam() - t;
	if (!why) {
		uk.b_ufs += len;
		pr_dibaca(name, out);
	}
	return why;
}

#include "daftar.h"

static const char *p_part_selftest(void *ctx, const char *name)
{
	const char *why;
	const struct stor_part *p = st_part(name, &why);

	(void)ctx;
	if (!p)
		return why;
	last_summary[0] = 0;
	return stor_selftest(&g_stor, p);
}

static void p_set_ufs_depth(void *ctx, int n)
{
	(void)ctx;
	ufs_set_depth(n);
}

static void p_set_verify(void *ctx, int on)
{
	(void)ctx;
	g_stor.verify = on;
}

static void p_gpt_info(void *ctx, struct fb *fb)
{
	static char line[64];
	const char *why = st_ensure();

	(void)ctx;
	if (why) {
		fb_info(fb, why);
		return;
	}
	stor_scan(&g_stor);	/* oem gpt re-reads the GPTs */
	for (unsigned l = 0; l < 8; l++) {
		struct sb b = { line, 0, sizeof line };
		if (!g_stor.lun_info[l].blocks)
			continue;
		line[0] = 0;
		sb_str(&b, "lun "); sb_u(&b, l);
		sb_str(&b, g_stor.lun_info[l].valid ? " gpt ok " : " no valid gpt ");
		sb_u(&b, g_stor.lun_info[l].blocks >> 8); sb_str(&b, " MiB");
		fb_info(fb, line);
	}
	for (unsigned i = 0; i < g_stor.nparts; i++) {
		const struct stor_part *p = &g_stor.parts[i];
		struct sb b = { line, 0, sizeof line };
		line[0] = 0;
		sb_str(&b, p->name); sb_str(&b, " lun "); sb_u(&b, p->lun);
		sb_str(&b, " lba "); sb_hex(&b, (uint32_t)p->first);
		sb_str(&b, " "); sb_u(&b, p->nblk >> 8); sb_str(&b, " MiB");
		if (p->dup)
			sb_str(&b, " AMBIGUOUS");
		fb_info(fb, line);
	}
}

__attribute__((optimize("no-tree-switch-conversion")))
static const char *p_usb_speed(void *ctx)
{
	(void)ctx;
	switch (usb_info.speed) {
	case 0: return "high";
	case 4: return "super";
	case 1: case 3: return "full";
	case 2: return "low";
	}
	return "unknown";
}

/* ---- download window ---- */

static void carve(uint64_t *base, uint64_t *end, uint64_t lo, uint64_t hi)
{
	if (hi <= *base || lo >= *end)
		return;
	if (lo > *base && lo - *base >= *end - hi)
		*end = lo;
	else
		*base = (hi + 0x1fffffUL) & ~0x1fffffUL;
}

static const char *pick_buffer(uintptr_t dtb)
{
	uint64_t base = DL_BASE, end = DL_BASE + DL_SIZE, a, b;

	carve(&base, &end, (uintptr_t)_head, (uintptr_t)_end);
	if (dtb && be32(dtb) == 0xd00dfeed)
		carve(&base, &end, dtb, dtb + be32(dtb + 4));
	if (fdt_chosen_u64(dtb, "linux,initrd-start", &a) && fdt_chosen_u64(dtb, "linux,initrd-end", &b))
		carve(&base, &end, a, b);
	if (end <= base || end - base < DL_MIN)
		return "no free download buffer";
	buf_base = base;
	buf_size = (end - base) & ~0xfffffUL;	/* whole MiB */
	if (buf_size < DL_MIN + COMPOSE_SIZE + STOR_SCRATCH)
		return "no free download buffer";
	buf_size -= COMPOSE_SIZE + STOR_SCRATCH;	/* not part of the download: the last 4 MiB are the storage scratch area */
	compose_base = buf_base + buf_size;
	scratch_base = compose_base + COMPOSE_SIZE;
	return 0;
}

_Static_assert(TR_ROOM <= COMPOSE_SIZE, "transition memory");

static struct tr_stat draw_st;
static uint32_t draw_n, draw_wr, draw_rd;

/* getvar bergamota-draw: the last screen change */
static void pl_draw(void *ctx, char *out, unsigned cap)
{
	struct sb b = { out, 0, cap };
	(void)ctx;
	sb_str(&b, "n"); sb_u(&b, draw_n);
	sb_str(&b, " ms"); sb_u(&b, draw_st.ms);
	sb_str(&b, " frame"); sb_u(&b, draw_st.frames);
	sb_str(&b, " kerja"); sb_u(&b, draw_st.work);
	sb_str(&b, " w"); sb_u(&b, draw_wr);
	sb_str(&b, " r"); sb_u(&b, draw_rd);
}

#include "simpan.h"

/* USB may be running: its rings and buffers in the image are neither read nor written in here, so no line of them gets dirty. */
void bergamota_compose(uintptr_t dtb, void (*draw)(void))
{
	struct mmu_range r[3];
	struct mmu_info mi;
	volatile uint32_t *fb = con_fb;

	/* on already (storage window, failed loader): writes are fast, and enabling it again would drop dirty lines */
	if (rsr("sctlr_el1") & 1 || pick_buffer(dtb)) {
		draw();
		return;
	}
	r[1] = (struct mmu_range){ compose_base, compose_base + COMPOSE_SIZE };
	if (mmu_enable_ranges(&mi, &r[1], 1)) {
		draw();
		return;
	}
	r[0] = (struct mmu_range){ mi.img_lo, mi.img_hi };
	r[2] = r[0];
	con_fb = (volatile uint32_t *)compose_base;
	draw();
	con_fb = fb;
	struct tr_stat st = trans_show(fb, (const uint32_t *)compose_base, (struct tr_work *)(compose_base + TR_BYTES), ms_now);
	uint32_t wr = 0, rd = 0;
#ifdef TR_BENCH
	{
		const volatile uint64_t *s = (const volatile uint64_t *)compose_base;
		volatile uint64_t *d = (volatile uint64_t *)fb;
		uint64_t a = rsr("cntpct_el0"), sum = 0;
		for (unsigned i = 0; i < FB_STRIDE * FB_H / 8; i++)
			d[i] = s[i];
		__asm__ volatile("dsb sy; isb");
		uint64_t b = rsr("cntpct_el0");
		for (unsigned i = 0; i < FB_STRIDE * FB_H / 8; i++)
			sum += d[i];
		__asm__ volatile("isb" : : "r"(sum));
		uint64_t c = rsr("cntpct_el0"), f = rsr("cntfrq_el0") / 1000000;
		wr = (uint32_t)((b - a) / f);
		rd = (uint32_t)((c - b) / f);
	}
#endif
	mmu_off_ret(r);
	draw_st = st;		/* only now: nothing of the image gets dirty while the caches are on */
	draw_n++;
	draw_wr = wr;
	draw_rd = rd;
}

const char *bergamota_fastboot(uintptr_t dtb, int (*step)(int op))
{
	static struct fb fb;
	static struct fb_transport tr;
	static struct fb_platform pl;
	g_dtb = dtb;
	bg_quit = 0;
	bg_step = step;
	if (step) {
		set_entry("charging");
	} else {
		bergamota_compose(dtb, draw_starting);
	}
	con_str("ENXERTO", "Bergamota fastboot " BOARD_NAME);
	const char *why = pick_buffer(dtb);

	if (why)
		return why;
	const char *smmu_opt = cmdline_opt(dtb, "bergamota.smmu=");
	int use_smmu = !(smmu_opt && *smmu_opt == '0');

	uk.mulai = uk_t();
	ui_start_ms = ms_now();
	con_str("USB", "starting controller...");
	int rc = usb_dwc3_init(use_smmu);
	if (rc) {
		usb_dwc3_stop();
		return usb_dwc3_errstr(rc);
	}

	tr.ctx = 0;
	tr.recv_cmd = t_recv_cmd;
	tr.send = t_send;
	tr.recv_data = t_recv_data;
	tr.send_data = t_send_data;
	pl.ctx = 0;
	pl.dl_buf = (uint8_t *)buf_base;
	pl.dl_max = buf_size;
	pl.idle = p_idle;
	pl.check_boot = p_check_boot;
	pl.boot = p_boot;
	pl.reboot = p_reboot;
	pl.part_info = p_part_info;
	pl.flash_begin = p_flash_begin;
	pl.part_write = p_part_write;
	pl.part_fill = p_part_fill;
	pl.flash_end = p_flash_end;
	pl.part_erase = p_part_erase;
	pl.part_hash = p_part_hash;
	pl.part_read = p_part_read;
	pl.set_verify = p_set_verify;
	pl.part_selftest = p_part_selftest;
	pl.set_ufs_depth = p_set_ufs_depth;
	pl.gpt_info = p_gpt_info;
	pl.usb_speed = p_usb_speed;
	pl.charger = p_charger;
	pl.status = p_status;
	pl.draw = pl_draw;
	pl.oem = p_oem_6;
	fb_init(&fb, &tr, &pl);
	g_fb = &fb;
	ui_last_ms = ms_now();
	if (!bg_step)
		ui_update();
	fb_run(&fb);
	usb_dwc3_stop();
	return bg_quit ? 0 : "fastboot ended";
}
