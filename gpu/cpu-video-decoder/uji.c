/* uji.c: laptop test of inti.c + salin.h. uji FILE THREADS [sinkron|potong|reset|tutup|lambat|dalam|luar|balik]: prints "pts md5|error" per sample, checks one result per sample in order. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <pthread.h>
#include <unistd.h>
#include <libavformat/avformat.h>
#include <libavutil/md5.h>
#include <libavutil/mem.h>
#include "inti.h"
#include "salin.h"
static int L, T, X0, Y0;
static int64_t kirim[1 << 16];
static _Atomic int nk, nm, galat, tertutup;
static int v;
static const char *m;
static Dek *d;
static AVFormatContext *f;
static double detik(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static void *siap(void *ctx, void *user, int tanda, const AVFrame *f, int *err) {
    size_t s = (L + 63) & ~63, n = s * T + s * ((T + 1) / 2);
    uint8_t *b = calloc(1, n);
    salin_nv12(f, X0, Y0, L, T, b, s, b + s * T, s);
    uint8_t *r = malloc(16), *p = malloc(L * T + (L + 1) / 2 * 2 * ((T + 1) / 2)), *q = p;
    for (int i = 0; i < T; i++, q += L) memcpy(q, b + i * s, L);
    for (int i = 0; i < (T + 1) / 2; i++, q += (L + 1) / 2 * 2) memcpy(q, b + s * T + i * s, (L + 1) / 2 * 2);
    if (!getenv("TANPA_MD5")) av_md5_sum(r, p, q - p);
    free(p), free(b);
    return r;
}
static void *tutup(void *a) { dek_tutup(d); return NULL; }
static void keluar(void *ctx, void *user, int tanda, int err, void *hasil) {
    assert((int64_t)(intptr_t)user == nm); /* decode order, nothing lost or doubled */
    assert(!!err == !hasil);
    printf("%lld ", (long long)kirim[nm++]);
    if (err) { galat++; puts("error"); }
    else { for (int i = 0; i < 16; i++) printf("%02x", ((uint8_t *)hasil)[i]); puts(""); free(hasil); }
    if (!strcmp(m, "lambat")) usleep(nm < 20 ? 200000 : 1000); /* receiver stalls first, slower than any test build decodes */
    if (nm == 1 && (!strcmp(m, "dalam") || !strcmp(m, "luar"))) { /* close from the callback (or beside it) while the sender waits for room */
        while (nk <= DEK_BATAS) usleep(1000);
        usleep(200000);
        tertutup = 1;
        pthread_t t;
        if (*m == 'd') tutup(NULL); else pthread_create(&t, NULL, tutup, NULL), pthread_detach(t), usleep(200000);
    }
    if (!strcmp(m, "balik")) { /* the callback sends the next sample, synchronously */
        AVPacket *p = av_packet_alloc();
        int r, antre;
        while ((r = av_read_frame(f, p)) >= 0 && p->stream_index != v) av_packet_unref(p);
        if (r < 0) tertutup = 1;
        else kirim[nk] = p->pts, r = nk++, assert(dek_kirim(d, p, (void *)(intptr_t)r, 0, 1, &antre) >= 0);
        av_packet_free(&p);
    }
}
int main(int argc, char **argv) {
    m = argc > 3 ? argv[3] : "";
    assert(!avformat_open_input(&f, argv[1], NULL, NULL) && avformat_find_stream_info(f, NULL) >= 0);
    v = av_find_best_stream(f, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
    AVCodecParameters *c = f->streams[v]->codecpar;
    L = c->width, T = c->height;
    d = dek_buka(c->extradata, c->extradata_size, L, T, atoi(argv[2]), (DekPanggil){siap, keluar}, NULL, &X0, &Y0);
    if (!d) { puts("ditolak"); return 3; }
    AVPacket *p = av_packet_alloc();
    double t = detik();
    int dalam = 0, antrean = 0;
    for (int putar = 0; putar < (!strcmp(m, "reset") ? 3 : 1); putar++) {
        if (putar) { dek_reset(d); assert(av_seek_frame(f, v, putar == 1 ? f->streams[v]->duration / 2 : 0, AVSEEK_FLAG_BACKWARD) >= 0); }
        for (int n = 0; av_read_frame(f, p) >= 0; av_packet_unref(p)) {
            if (p->stream_index != v) continue;
            if (!strcmp(m, "reset") && putar < 2 && n == 40) { av_packet_unref(p); break; }
            if (!strcmp(m, "tutup") && n == 20) break;
            if (!strcmp(m, "potong") && n % 7 == 3) av_shrink_packet(p, n % 2 ? p->size / 2 : n % 4 ? 3 : 0);
            kirim[nk] = p->pts;
            int antre, i = nk++, r = dek_kirim(d, p, (void *)(intptr_t)i, 0, !strcmp(m, "sinkron"), &antre);
            assert(r >= 0 && r <= antre && (strcmp(m, "sinkron") || !antre));
            if (antre > antrean) antrean = antre;
            if (r > dalam) dalam = r;
            n++;
            if (tertutup || !strcmp(m, "balik")) { av_packet_unref(p); break; }
        }
    }
    if (!strcmp(m, "balik")) while (!tertutup) usleep(1000);
    if (!strcmp(m, "dalam") || !strcmp(m, "luar")) { assert(tertutup); while (nm < nk) usleep(1000); usleep(100000); }
    else dek_tutup(d);
    assert(nm == nk && antrean <= DEK_BATAS + tertutup /* a waiting sender still queues its sample when the decoder closes */ && (strcmp(m, "lambat") || antrean == DEK_BATAS));
    av_packet_free(&p), avformat_close_input(&f);
    fprintf(stderr, "%d samples, %d errors, at most %d decoding, %d undelivered, %.1f ms/sample\n", (int)nm, (int)galat, dalam, antrean, (detik() - t) * 1000 / nm);
    return 0;
}
