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
enum { BG_POLL, BG_LEAVE };		/* step argument */
enum { BG_STAY, BG_QUIT, BG_FASTBOOT };	/* step result */
const char *bergamota_fastboot(uintptr_t dtb, int (*step)(int op));
