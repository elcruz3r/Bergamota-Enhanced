/* inti.h: OpenH264 behind a small C interface: NV12 in, one AVCC access unit out. No Apple headers, so it runs on the laptop too. */
#pragma once
#include <stddef.h>
#include <stdint.h>
typedef struct Enk Enk;
typedef struct { int lebar, tinggi, penuh, bitrate, kunci, utas; float fps; } EnkAtur; /* kunci: key frame interval in frames, 0 = first only */
typedef struct { uint8_t *data; size_t n; int kunci; const uint8_t *sps, *pps; size_t nsps, npps; } EnkHasil; /* data: 4-byte lengths, no SPS/PPS; valid until the next call */
Enk *enk_buka(const EnkAtur *a);
int enk_ubah(Enk *e, int bitrate, float fps); /* while running */
int enk_kirim(Enk *e, const uint8_t *y, size_t by, const uint8_t *uv, size_t buv, int64_t ms, int paksa, EnkHasil *h); /* 0 = ok; h->n 0 = dropped */
void enk_tutup(Enk *e);
