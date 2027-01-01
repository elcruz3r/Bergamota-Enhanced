/*
 * Off-mode charging: glue between the PMIC readers (pmic.c), the screen (charge.c), the WLED
 * backlight, the keys and the existing Bergamota fastboot. MMU off, polled, no interrupts.
 * Charging itself is done by the PMIC hardware; this code never touches the charger config.
 *
 * No static tables of pointers anywhere (build.sh rejects ABS64 relocations).
 */
#include <stdint.h>
#include "bergamota.h"
#include "charge.h"
#include "charge_mode.h"
#include "tema.h"
#include "charger.h"
#include "console.h"
#include "fastboot.h"
#include "fbui.h"
#include "fdt.h"
#include "pmic.h"
#include "usb_dwc3.h"
#include "usb_power.h"

#define POLL_MS		40
#define BATT_MS		2000
#define IDLE_MS		20000
#define PAGE_IDLE_MS	60000		/* the info and log pages are there to be read */
#define HOLD_MS		2000
#define OFF_MS		120000		/* no cable and no key for this long: switch the phone off, the screen would drain the battery */
#define BLACK		0xff000000U

static uint64_t ms_now(void)
{
	uint64_t t, f;
	__asm__ volatile("isb; mrs %0, cntpct_el0" : "=r"(t) : : "memory");
	__asm__ volatile("mrs %0, cntfrq_el0" : "=r"(f));
	return t / (f / 1000);
}

static void delay_ms(unsigned ms)
{
	uint64_t end = ms_now() + ms;
	while (ms_now() < end)
		;
}

static int starts(const char *s, const char *p)
{
	while (*p && *s == *p)
		s++, p++;
	return !*p;
}

static char how[24];	/* what triggered charging mode (an array: no ABS64 pointer) */

static void set_how(const char *s)
{
	unsigned i = 0;
	while (*s && i < sizeof how - 1)
		how[i++] = *s++;
	how[i] = 0;
}

int charge_wanted(uintptr_t dtb)
{
	const char *v = fdt_cmdline_opt(dtb, "bergamota.charge=");

	if (v) {
		set_how("bergamota.charge");
		return *v == '1';
	}
	/* Volume Down held while the phone vendor's logo shows: the same screen as a menu, no cable needed */
	if (!pmic_init()) {
		unsigned k = pmic_keys();
		if (!(k & PMIC_KEY_ERR) && k & PMIC_KEY_VOLDN) {
			set_how("volume down");
			return 1;
		}
	}
	v = fdt_cmdline_opt(dtb, "androidboot.mode=");
	if (v && starts(v, "charger") && (v[7] == ' ' || v[7] == 0)) {
		set_how("mode=charger");
		return 1;
	}
	return 0;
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

static void sb_hex(struct sb *b, uint32_t v, int digits)
{
	static const char hex[] = "0123456789abcdef";
	for (int i = 4 * (digits - 1); i >= 0 && b->n + 1 < b->max; i -= 4)
		b->d[b->n++] = hex[(v >> i) & 15];
	b->d[b->n] = 0;
}

/* ---- state ---- */

static struct pmic_batt batt;
static struct charge_view view;
static int pmic_rc;
static int screen_on = 1, pixel_blank, have_wled;
static uint16_t wled_on[2];

static void draw_diag(void)
{
	static char l0[96], l1[96];
	struct sb b0 = { l0, 0, sizeof l0 }, b1 = { l1, 0, sizeof l1 };
	int pon = pmic_pon_reason();
	uint16_t w[2] = { 0, 0 };

	l0[0] = l1[0] = 0;
	sb_str(&b0, pmic_rc ? "pmic arbiter unavailable" : "pmic ok");
	sb_str(&b0, "  msoc "); sb_hex(&b0, batt.msoc_raw, 2);
	sb_str(&b0, "  chg "); sb_hex(&b0, batt.chg_state, 1);
	sb_str(&b0, "  usbin "); sb_str(&b0, batt.usb_present ? "1" : "0");
	sb_str(&b0, "  apsd "); sb_hex(&b0, batt.apsd, 2);
	sb_str(&b0, "  pon "); if (pon < 0) sb_str(&b0, "--"); else sb_hex(&b0, (uint32_t)pon, 2);
	if (have_wled && pmic_wled_get(w) == 0) {
		sb_str(&b1, "wled "); sb_hex(&b1, w[0], 4); sb_str(&b1, "/"); sb_hex(&b1, w[1], 4);
	} else {
		sb_str(&b1, "wled n/a (pixel blank)");
	}
	sb_str(&b1, "  entered via "); sb_str(&b1, how);
	charge_ui_diag(l0, l1);
}

/*
 * SDM845 TSENS0, read only (reg in the DTB, tsens2xxx.c): TRDY bit 3 = first round done, Sn_STATUS bit 21 = valid,
 * [11:0] signed 0.1 C. Sensors 1-4 are the A55 cores, 7-10 the A75 cores. Only here, never on the way to iOS.
 */
#define TSENS0_TM	0x0c263000UL
#define TSENS_CPUS	0x79eu

static int cpu_temp(int *dc)
{
	int ok = 0;

	if (!(*(volatile uint32_t *)(TSENS0_TM + 0xe4) & 8))
		return 0;
	for (unsigned i = 0; i < 11; i++) {
		if (!(TSENS_CPUS >> i & 1))
			continue;
		uint32_t s = *(volatile uint32_t *)(TSENS0_TM + 0xa0 + 4 * i);
		int t = (int)(s & 0xfff) - (s & 0x800 ? 4096 : 0);
		if (!(s & 1u << 21) || t < -400 || t > 1500)
			continue;
		if (!ok || t > *dc)
			*dc = t;
		ok = 1;
	}
	return ok;
}

/* The controller is told VBUS is always there and never sees an unplug: ask the charger too. */
static enum charge_link link_now(void)
{
	enum usb_state st = usb_dwc3_state();

	return st == USB_ST_DOWN ? CHARGE_LINK_OFF :
	       st == USB_ST_CONFIGURED && batt.usb_present ? CHARGE_LINK_UP : CHARGE_LINK_WAITING;
}

static uintptr_t g_dtb;
static int drawn;
static int page;	/* 0 = charging, 1 = info, 2 = log */
static unsigned drawn_soc;
static enum charge_state drawn_state;

static void draw_screen(void)
{
	charge_ui_redraw(&view);
	draw_diag();
}

static void draw_page(void)
{
	charge_ui_page(&view, page);
}

static void draw_black(void)
{
	con_rect(0, 0, FB_W, FB_H, BLACK);
}

/* The whole screen in one go; the small texts alone are quick enough to draw in place. */
static void redraw(void)
{
	page = 0;
	bergamota_compose(g_dtb, draw_screen);
	drawn = 1;
	drawn_soc = view.soc;
	drawn_state = view.state;
}

static void refresh(void)
{
	pmic_read_batt(&batt);
	charge_view_from(&view, &batt);
	view.cpu_dc_valid = cpu_temp(&view.cpu_dc);
	view.link = link_now();
	if (page)
		return;
	if (screen_on || !pixel_blank) {
		if (!drawn || view.soc != drawn_soc || view.state != drawn_state) {
			redraw();
			return;
		}
		charge_ui_update(&view);
		draw_diag();
	}
}

/* ---- backlight ---- */

static void backlight_init(void)
{
	uint16_t w[2];

	have_wled = 0;
	if (pmic_rc || pmic_wled_get(w) || !pmic_wled_enabled())
		return;
	have_wled = 1;
	if (w[0] & 0xfff || w[1] & 0xfff) {
		wled_on[0] = w[0];
		wled_on[1] = w[1];
	} else {
		/* ABL left the driver enabled but at 0: light it at half the 12-bit range */
		wled_on[0] = wled_on[1] = 0x7ff;
		if (pmic_wled_set(wled_on))
			have_wled = 0;
	}
}

static void blank(void)
{
	if (have_wled) {
		/* quadratic ramp down, same shape as the kernel's fade; any failed write -> pixel fallback */
		for (unsigned s = 5; s > 0 && have_wled; s--) {
			uint16_t v[2] = { (uint16_t)((wled_on[0] & 0xfff) * s * s / 36),
					  (uint16_t)((wled_on[1] & 0xfff) * s * s / 36) };
			if (pmic_wled_set(v))
				have_wled = 0;
			else
				delay_ms(25);
		}
		if (have_wled) {
			uint16_t z[2] = { 0, 0 };
			if (pmic_wled_set(z))
				have_wled = 0;
			else
				(void)pmic_wled_power(0);	/* refused: dim at level 0, as before */
		}
		if (!have_wled) {
			/* put back what we found before falling back to black pixels */
			(void)pmic_wled_set(wled_on);
		}
	}
	if (!have_wled) {
		bergamota_compose(g_dtb, draw_black);
		pixel_blank = 1;
	}
	screen_on = 0;
}

static void wake(void)
{
	if (pixel_blank) {
		pixel_blank = 0;
		redraw();
	} else {
		/* a screen that stays dark is the worst outcome: three tries, like the kernel */
		for (int i = 0; i < 3 && (pmic_wled_set(wled_on) || pmic_wled_power(1)); i++)
			;
	}
	screen_on = 1;
}

/* ---- fastboot ---- */

static char notice_buf[96];

static void fastboot_failed(const char *why)
{
	struct sb nb = { notice_buf, 0, sizeof notice_buf };

	notice_buf[0] = 0;
	sb_str(&nb, tema == TEMA_KLASIK ? "fastboot stopped: " : "Fastboot berhenti: ");
	sb_str(&nb, why ? why : "?");
	charge_ui_notice(notice_buf, FBUI_ERR_COLOR);
	draw_diag();
}

static void enter_fastboot(uintptr_t dtb)
{
	const char *why;

	charge_ui_notice(tema == TEMA_KLASIK ? "Starting fastboot..." : "Memulai fastboot", TEXT);
	usb_power_up();
	why = bergamota_fastboot(dtb, 0);	/* returns only when it could not start / ended */
	redraw();
	fastboot_failed(why);
}

/* ---- main loop ---- */

static uint64_t last_poll, last_batt, last_input, last_cable, pw_t0;
static unsigned raw_prev, stable, pw, vd;
static unsigned held = PMIC_KEY_POWER | PMIC_KEY_VOLDN;	/* down since before this screen: not a press until released */
static int pw_woke, keys_ok, key_errs, no_keys_told;
static int key_dark, proc_was;	/* switched off with the key; the last bg_status.kind */

static int up_n = 2;		/* samples in a row with Volume Up down; it counts at the second, once per press */

/* Volume Up: charging -> info -> (log, unless iOS shut down by itself) -> charging. Apart from the other keys, so that a bad reading of it cannot disturb them. */
static int volup_step(uint64_t t)
{
	if (!pmic_volup()) {
		up_n = 0;
		return BG_STAY;
	}
	if (up_n >= 2 || ++up_n < 2)
		return BG_STAY;
	last_input = t;
	if (!screen_on)
		wake();
	else if (bg_status.kind == FB_ST_RUN)
		return BG_STAY;		/* the laptop's job keeps the screen */
	else if (tema != TEMA_KLASIK)
		return BG_MENU;		/* the info page is in there */
	else if (page == 2 || (page && !bg_info.show))
		redraw();
	else if (page || bergamota_info()) {
		page++;
		bergamota_compose(g_dtb, draw_page);
	}
	return BG_STAY;
}

/* One pass, at most every POLL_MS and without waiting: USB is served between two calls (bergamota.h). */
static int charge_step(int op)
{
	uint64_t t = ms_now();

	if (op == BG_LEAVE) {
		if (!screen_on)
			wake();
		return BG_STAY;
	}
	if (op == BG_STATUS) {
		/* a new job lights a screen that went dark by itself, never one the user switched off */
		if (bg_status.kind == FB_ST_RUN && proc_was != FB_ST_RUN && !screen_on && !key_dark)
			wake();
		proc_was = bg_status.kind;
		if (page && (screen_on || !pixel_blank))
			redraw();
		if (screen_on)
			last_input = t;
		if (screen_on || !pixel_blank)
			charge_ui_update(&view);
		return BG_STAY;
	}
	if (op == BG_GAMBAR) {
		up_n = 2;		/* a key that is still down is no press here */
		held = PMIC_KEY_POWER | PMIC_KEY_VOLDN;
		pw = vd = raw_prev = stable = 0;
		last_input = last_cable = t;
		if (screen_on || !pixel_blank)
			redraw();
		return BG_STAY;
	}
	if (t - last_poll < POLL_MS)
		return BG_STAY;
	last_poll = t;
	if (volup_step(t) == BG_MENU)
		return BG_MENU;

	/* keys: a new state counts after two equal samples (40 ms) */
	unsigned raw = pmic_keys();
	if (raw & PMIC_KEY_ERR) {
		if (++key_errs >= 5 && !keys_ok && !no_keys_told) {
			/* no input possible: keep the screen on and tell the user how to leave */
			no_keys_told = 1;
			charge_ui_notice(tema == TEMA_KLASIK ? "keys unavailable: hold Power 10 s to restart" : "Tombol tidak terbaca. Tahan Power 10 detik untuk restart", FBUI_ERR_COLOR);
		}
	} else {
		held &= raw;
		raw &= ~held;
		key_errs = 0;
		keys_ok = 1;
		stable = raw == raw_prev ? stable + 1 : 0;
		raw_prev = raw;
		if (stable >= 1) {
			unsigned npw = raw & PMIC_KEY_POWER, nvd = raw & PMIC_KEY_VOLDN;
			int fastboot = 0;

			if (npw && !pw) {		/* power pressed */
				pw_t0 = t;
				pw_woke = !screen_on;
				last_input = t;
				if (!screen_on)
					wake();
			} else if (!npw && pw) {	/* power released */
				last_input = t;
				if (t - pw_t0 < HOLD_MS && !pw_woke && screen_on) {
					blank();
					key_dark = 1;
					if (bg_status.kind != FB_ST_RUN)
						bg_status.kind = FB_ST_NONE;	/* the result was seen */
				}
			}
			if (nvd && !vd) {		/* volume down pressed */
				last_input = t;
				if (!screen_on)
					wake();
				else
					fastboot = 1;
				raw_prev = stable = 0;
			}
			pw = npw;
			vd = nvd;
			if (fastboot)
				return BG_FASTBOOT;
			if (pw && t - pw_t0 >= HOLD_MS) {
				charge_ui_notice(tema == TEMA_KLASIK ? "Starting iOS..." : "Menyalakan iOS", TEXT);
				return BG_QUIT;
			}
		}
	}

	if (t - last_batt >= BATT_MS || link_now() != view.link) {
		last_batt = t;
		enxerto_charger_tick(0);
		refresh();
	}
	if (screen_on && keys_ok && t - last_input >= (page ? PAGE_IDLE_MS : IDLE_MS) && bg_status.kind != FB_ST_RUN) {
		blank();
		key_dark = 0;
	}
	if (!batt.valid || batt.usb_present || link_now() == CHARGE_LINK_UP)
		last_cable = t;
	if (t - last_cable >= OFF_MS && t - last_input >= OFF_MS) {
		bergamota_power_off();
		last_cable = t;		/* refused: try again later */
	}
	return BG_STAY;
}

void charge_run(uintptr_t dtb)
{
	const char *why;
	int r;

	con_str("ENXERTO", "off-mode charging");
	pmic_rc = pmic_init();
	backlight_init();
	con_window(0, -1);	/* the USB log is recorded, not drawn over the charging screen */
	g_dtb = dtb;
	refresh();
	last_batt = last_input = last_cable = ms_now();

	/* fastboot behind this screen: a laptop on the cable finds the phone without a key press or a re-plug */
	usb_power_up();
	why = bergamota_fastboot(dtb, charge_step);
	if (why) {
		fastboot_failed(why);
		while ((r = charge_step(BG_POLL)) != BG_QUIT)
			if (r == BG_FASTBOOT) {
				enter_fastboot(dtb);
				last_input = ms_now();
			}
	}
	if (have_wled)
		wake();		/* iOS drives the backlight only when it finds it lit */
	con_window(0, 0);
}
