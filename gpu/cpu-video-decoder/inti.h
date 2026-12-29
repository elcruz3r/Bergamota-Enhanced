/* inti.h: H.264 (avcC samples) -> 4:2:0 pictures with FFmpeg frame threading; one result per sample, in decode order. */
#pragma once
#include <stdint.h>
#include <libavcodec/avcodec.h>
typedef struct Dek Dek;
/* siap: worker thread, several at once; turns the finished picture into the caller's object (or sets *err). Not called without a picture.
   keluar: one private thread, decode order, exactly once per dek_kirim, err != 0 means no picture. */
typedef struct {
    void *(*siap)(void *ctx, void *user, int tanda, const AVFrame *f, int *err);
    void (*keluar)(void *ctx, void *user, int tanda, int err, void *hasil);
} DekPanggil;
/* NULL when the stream is not one this decoder should take (H264SW then gets it). x0,y0 = crop origin of siap's frame. */
Dek *dek_buka(const uint8_t *avcc, int n, int lebar, int tinggi, int utas, DekPanggil p, void *ctx, int *x0, int *y0);
/* Takes p's data. An empty or NULL p still gives one (error) result. Waits while DEK_BATAS results are undelivered.
   Returns samples still being decoded, -1 if out of memory (then no result); *antre = samples not yet delivered, finished ones included. */
enum { DEK_BATAS = 8 };
int dek_kirim(Dek *d, AVPacket *p, void *user, int tanda, int tunggu, int *antre);
void dek_reset(Dek *d);
/* Every result has left through keluar when this returns. May be called from keluar, and while another thread is inside dek_kirim. */
void dek_tutup(Dek *d);
