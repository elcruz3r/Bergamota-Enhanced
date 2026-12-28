#pragma once
#include <stdint.h>
/*
 * Microsoft OS 1.0 descriptors: Windows then binds its own WinUSB driver, no .inf needed. The interface GUID is the one
 * the Windows fastboot client looks for. Pure (host_test.c checks the layout).
 */
#define MSOS_VENDOR	0x42	/* bRequest Windows uses after reading string 0xee */

static inline unsigned msos_utf16(volatile uint8_t *o, unsigned n, const char *s, int nul)
{
	for (; *s; s++) {
		o[n++] = (uint8_t)*s;
		o[n++] = 0;
	}
	if (nul)
		o[n++] = 0, o[n++] = 0;
	return n;
}

/* string 0xee, "MSFT100" */
static inline unsigned msos_string(volatile uint8_t *o)
{
	unsigned n = msos_utf16(o, 2, "MSFT100", 0);
	o[n++] = MSOS_VENDOR;
	o[n++] = 0;
	o[0] = (uint8_t)n;
	o[1] = 3;
	return n;
}

/* wIndex 4: compatible ID "WINUSB" for interface 0; wIndex 5: DeviceInterfaceGUID. 0 = no such feature. */
static inline unsigned msos_feature(volatile uint8_t *o, unsigned index)
{
	unsigned n;

	if (index != 4 && index != 5)
		return 0;
	for (n = 0; n < 40; n++)
		o[n] = 0;
	o[5] = 1;		/* version 1.00 */
	o[6] = (uint8_t)index;
	o[8] = 1;		/* one section */
	if (index == 4) {
		static const char id[] = "WINUSB";
		o[17] = 1;
		for (unsigned i = 0; i < 6; i++)
			o[18 + i] = (uint8_t)id[i];
		n = 40;
	} else {
		o[14] = 1;	/* REG_SZ */
		o[18] = 40;	/* name bytes */
		n = msos_utf16(o, 20, "DeviceInterfaceGUID", 1);
		o[n++] = 78;	/* data bytes */
		o[n++] = 0; o[n++] = 0; o[n++] = 0;
		n = msos_utf16(o, n, "{F72FE0D4-CBCB-407d-8814-9ED673D0DD6B}", 1);
		o[10] = (uint8_t)(n - 10);
	}
	o[0] = (uint8_t)n;
	return n;
}
