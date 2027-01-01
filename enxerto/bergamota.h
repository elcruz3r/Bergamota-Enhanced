#pragma once
#include <stdint.h>

/*
 * Bergamota fastboot glue (docs/BERGAMOTA_FASTBOOT.md): USB + protocol + screen + boot/reset.
 *
 * Entry: /chosen bootargs "bergamota.fastboot=1" (boot.img cmdline) forces it, "=0" forbids it;
 * without the flag it runs when the ABL ramdisk holds no SWEETXNU payload.
 */
int bergamota_wanted(uintptr_t dtb);
/*
 * Serve fastboot. Returns only if it could not start (USB init failed, no buffer): the reason.
 * step != 0: serve behind another screen. step(BG_POLL) runs whenever USB is idle and must return quickly; the fastboot
 * screen takes over (after step(BG_LEAVE)) once the host downloads, writes, boots or reboots. BG_QUIT ends it: returns 0.
 */
enum { BG_POLL, BG_LEAVE, BG_STATUS, BG_GAMBAR };	/* step argument; BG_STATUS: bg_status changed, draw it; BG_GAMBAR: draw everything (another look, or back from the menu) */
/* What the laptop says it is doing (oem status, fastboot.h). kind FB_ST_*, permille < 0: no number. */
struct bg_status {
	int kind, permille;
	char text[48];
};
extern struct bg_status bg_status;
/* The card with what moves over the cable (proses.h): permille of the bytes or -1; draw it or take it away; the screen was painted anew. */
int proses_permille(void);
void proses_ui(int portrait_w, int show);
void proses_ui_ulang(void);
struct tema_isi;
void tema_muat(uintptr_t dtb);			/* the look that was chosen last, from storage: once, before the first screen */
int proses_isi(struct tema_isi *isi);	/* the same as rows of tema.h; 1: the transfer broke off */
/* What Volume Up shows on the charging screen, read from storage when it is pressed: never on the way to iOS, never written. */
#define BG_LOG_ROWS	50
#define BG_LOG_COLS	71
struct bg_info {
	char name[40], hash[40], last[40];	/* the image in `boot`; how iOS's last run ended */
	int alert;				/* it ended in a panic */
	int show;				/* it did not shut down by itself (panic, hang, power cut): only then the log page opens */
	int nlog;
	char log[BG_LOG_ROWS][BG_LOG_COLS + 1];	/* the end of iOS's kernel log, oldest first */
};
extern struct bg_info bg_info;
int bergamota_info(void);			/* 0: not now (fastboot is not running behind the screen) */
enum { BG_STAY, BG_QUIT, BG_FASTBOOT, BG_MENU, BG_BALIK };	/* step result; BG_MENU: the menu in front of this screen; BG_BALIK: from there back to it */
const char *bergamota_fastboot(uintptr_t dtb, int (*step)(int op));

/*
 * Run draw() (a whole screen) in cached memory and move the screen to the result (trans.h, < 0.5 s). With the MMU off every pixel is a slow
 * Device write and the painting shows. Draws straight to the screen when the MMU is on already or no memory is free.
 */
void bergamota_power_off(void);
void bergamota_compose(uintptr_t dtb, void (*draw)(void));
