#pragma once
/*
 * The looks of Bergamota's screens. Klasik is what fbui.c, charge.c and menu.c draw by themselves; Newton and Bersih are drawn
 * here, from one description of a screen for both. Nothing here reads the slow panel memory back: every pixel's ground is known.
 */
#include <stdint.h>

enum { TEMA_NEWTON, TEMA_BERSIH, TEMA_KLASIK, TEMA_N };
extern int tema;
const char *tema_nama(int t);		/* "Newton" */
int tema_cari(const char *s);		/* from "newton"; -1: none of them */
enum { WARNA_BERGAMOT, WARNA_JERUK, WARNA_LANGIT, WARNA_N };
extern int warna;
void warna_pakai(int w);
const char *warna_nama(int w);
int warna_cari(const char *s);

struct tema_isi {
	char besar[10];			/* "82%", or one of the words huruf8.h has the letters for */
	char judul[64], ket[96];
	char k[3][24], v[3][40];	/* rows: what, how much; an empty k: no row */
	char bawah[48], bawah2[48];	/* what the keys do */
	int pm;				/* the fill or the fall, permille */
	int gagal;			/* in red */
};
void tema_kosong(struct tema_isi *isi);
void tema_ulang(void);			/* the screen was painted over: the next tema_layar draws all of it */
void tema_layar(const struct tema_isi *isi);	/* only what differs from the last call */
void tema_kerja(struct tema_isi *isi);	/* what the laptop says it does (bg_status) and what moves over the cable */

void tema_menu(int n, const char *note, const char *b1, const char *b2);	/* the page without its rows */
void tema_menu_baris(int i, int terpilih, const char *kiri, const char *kanan);

/* Append to a string in an array of its own. */
#define TK(d, s)	tema_tambah(d, sizeof(d), s)
#define TKU(d, u)	tema_angka(d, sizeof(d), u)
#define TKP(d, u)	tema_persepuluh(d, sizeof(d), u)	/* 123: "12,3" */
void tema_tambah(char *d, unsigned max, const char *s);
void tema_angka(char *d, unsigned max, uint64_t u);
void tema_persepuluh(char *d, unsigned max, uint64_t u);
