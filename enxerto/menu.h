#pragma once
#include <stdint.h>

/* The boot menu (menu.c). Returns to start iOS; "Fastboot" and "Matikan HP" do not return. */
void menu_run(uintptr_t dtb);
/* In front of the charging screen (bergamota.c): start it, then menu_step as the step of bergamota_fastboot. */
void menu_awal(uintptr_t dtb, int dari_cas);
int menu_step(int op);
void tema_pilih(int t);			/* bergamota.c: another look, kept if it can be, and the screen drawn in it */
void warna_pilih(int w);
const char *tema_catatan(void);		/* simpan.h: is it kept */
