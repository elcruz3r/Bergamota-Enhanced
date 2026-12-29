#include "config.h"
#include <pthread.h>
#include <stdlib.h>
#include "inti.h"
#include "libavcodec/h264_parse.h"
#include "libavcodec/h264_ps.h"
#include "libavutil/mem.h"

typedef struct Kerja {
    struct Kerja *lanjut;
    Dek *d;
    void *user, *hasil;
    AVFrame *f;
    int tanda, err, selesai;
} Kerja;
struct Dek {
    AVCodecContext *c;
    AVFrame *buang;
    DekPanggil p;
    void *ctx;
    Kerja *kepala, **ekor, *dipakai; /* dipakai: last job given to a worker (sender thread only) */
    int64_t masuk, keluar;
    int lebar, tinggi, kerja, pengirim, tutup, lepas, ada_utas, ada_kunci; /* kerja: samples being decoded; pengirim: threads inside dek_kirim */
    pthread_t utas;
    pthread_mutex_t kunci;
    pthread_cond_t tanda;
};

/* called by the patched pthread_frame.c, see ubah-ffmpeg.py */
void dekoder_mulai(void *kerja);
void dekoder_selesai(void *kerja);
void dekoder_mulai(void *kerja) { Kerja *k = kerja; if (k) k->d->dipakai = k; }
void dekoder_selesai(void *kerja) {
    Kerja *k = kerja;
    if (!k) return;
    Dek *d = k->d;
    k->err = AVERROR_INVALIDDATA;
    if (k->f && k->f->buf[0]) {
        k->err = 0;
        k->hasil = d->p.siap(d->ctx, k->user, k->tanda, k->f, &k->err);
    }
    av_frame_free(&k->f);
    pthread_mutex_lock(&d->kunci);
    k->selesai = 1, d->kerja--;
    pthread_cond_broadcast(&d->tanda);
    pthread_mutex_unlock(&d->kunci);
}

static void salurkan(Dek *d) {
    pthread_mutex_lock(&d->kunci);
    for (;;) {
        Kerja *k = d->kepala;
        if (!k && d->tutup && !d->pengirim) break;
        if (!k || !k->selesai) { pthread_cond_wait(&d->tanda, &d->kunci); continue; }
        if (!(d->kepala = k->lanjut)) d->ekor = &d->kepala;
        pthread_mutex_unlock(&d->kunci);
        d->p.keluar(d->ctx, k->user, k->tanda, k->err, k->hasil);
        av_free(k);
        pthread_mutex_lock(&d->kunci);
        d->keluar++;
        pthread_cond_broadcast(&d->tanda);
    }
    pthread_mutex_unlock(&d->kunci);
}
static void bebas(Dek *d) {
    if (d->ada_kunci) pthread_mutex_destroy(&d->kunci), pthread_cond_destroy(&d->tanda);
    av_frame_free(&d->buang);
    av_free(d);
}
/* Results leave from this thread, not from a worker: a client may call back into the decoder from its callback. */
static void *alir(void *a) {
    Dek *d = a;
#ifdef __APPLE__
    pthread_setname_np("dekoder-cpu-keluar");
    pthread_set_qos_class_self_np(QOS_CLASS_USER_INITIATED, 0);
#endif
    salurkan(d);
    if (d->lepas) bebas(d);
    return NULL;
}

static int ambil(AVCodecContext *c, AVFrame *f, int flags) {
    Dek *d = c->opaque;
    Kerja *k = f->opaque;
#ifdef __APPLE__
    static _Thread_local int qos;
    if (!qos) qos = 1, pthread_set_qos_class_self_np(QOS_CLASS_USER_INITIATED, 0);
#endif
    /* parameter sets inside the stream may not change what the session was opened for */
    if (f->width != d->lebar || f->height != d->tinggi || (f->format != AV_PIX_FMT_YUV420P && f->format != AV_PIX_FMT_YUVJ420P))
        return AVERROR_INVALIDDATA;
    int r = avcodec_default_get_buffer2(c, f, flags);
    if (r < 0 || !k) return r;
    if (!k->f && !(k->f = av_frame_alloc())) return AVERROR(ENOMEM);
    av_frame_unref(k->f); /* frame_num gaps ask for several pictures, the sample's own one is the last */
    return av_frame_ref(k->f, f);
}

static int cocok(const H264ParamSets *ps, int lebar, int tinggi, Dek *d, int *x0, int *y0) {
    int ada = 0, pps = 0;
    for (int i = 0; i < MAX_PPS_COUNT; i++) pps += !!ps->pps_list[i];
    for (int i = 0; i < MAX_SPS_COUNT; i++) {
        const SPS *s = ps->sps_list[i];
        if (!s) continue;
        int w = s->mb_width * 16, h = s->mb_height * 16;
        if ((s->profile_idc != 66 && s->profile_idc != 77 && s->profile_idc != 100) || s->chroma_format_idc != 1 ||
            s->bit_depth_luma != 8 || s->bit_depth_chroma != 8 || !s->frame_mbs_only_flag || (int64_t)w * h > 1920 * 1088 ||
            w - (int)(s->crop_left + s->crop_right) != lebar || h - (int)(s->crop_top + s->crop_bottom) != tinggi) return 0;
        if (ada++ && (w != d->lebar || h != d->tinggi || *x0 != (int)s->crop_left || *y0 != (int)s->crop_top)) return 0;
        d->lebar = w, d->tinggi = h, *x0 = s->crop_left, *y0 = s->crop_top;
    }
    return ada && pps;
}

Dek *dek_buka(const uint8_t *avcc, int n, int lebar, int tinggi, int utas, DekPanggil p, void *ctx, int *x0, int *y0) {
    Dek *d = av_mallocz(sizeof *d);
    H264ParamSets *ps = av_mallocz(sizeof *ps);
    const AVCodec *k = avcodec_find_decoder(AV_CODEC_ID_H264);
    int avc = 0, nal = 0, ok = 0;
    if (!d || !ps || !k || n < 7 || avcc[0] != 1 || !(d->c = avcodec_alloc_context3(k)) || !(d->buang = av_frame_alloc())) goto habis;
    AVCodecContext *c = d->c;
    if (!(c->extradata = av_mallocz(n + AV_INPUT_BUFFER_PADDING_SIZE))) goto habis;
    memcpy(c->extradata, avcc, c->extradata_size = n);
    if (ff_h264_decode_extradata(c->extradata, n, ps, &avc, &nal, 0, c) < 0 || !avc || !cocok(ps, lebar, tinggi, d, x0, y0)) goto habis;
    d->p = p, d->ctx = ctx, d->ekor = &d->kepala;
    c->opaque = d, c->get_buffer2 = ambil, c->flags |= AV_CODEC_FLAG_COPY_OPAQUE;
    c->thread_count = utas, c->thread_type = FF_THREAD_FRAME;
    pthread_mutex_init(&d->kunci, NULL), pthread_cond_init(&d->tanda, NULL), d->ada_kunci = 1;
    if (avcodec_open2(c, k, NULL) < 0) goto habis;
    ok = d->ada_utas = !pthread_create(&d->utas, NULL, alir, d);
habis:
    if (ps) ff_h264_ps_uninit(ps), av_free(ps);
    if (!ok && d) dek_tutup(d), d = NULL;
    return d;
}

int dek_kirim(Dek *d, AVPacket *p, void *user, int tanda, int tunggu, int *antre) {
    Kerja *k = av_mallocz(sizeof *k);
    if (!k) return -1;
    k->d = d, k->user = user, k->tanda = tanda;
    pthread_mutex_lock(&d->kunci);
    d->pengirim++;
    int diri = pthread_equal(pthread_self(), d->utas); /* called from keluar: waiting for a delivery would never end */
    while (!diri && !d->tutup && d->masuk - d->keluar >= DEK_BATAS) pthread_cond_wait(&d->tanda, &d->kunci);
    int tutup = d->tutup;
    *d->ekor = k, d->ekor = &k->lanjut, d->kerja++;
    int64_t nomor = ++d->masuk;
    pthread_mutex_unlock(&d->kunci);
    d->dipakai = NULL;
    if (!tutup && p && p->size > 0) { /* an empty packet would mean end of stream */
        p->opaque = k;
        avcodec_send_packet(d->c, p);
        /* FFmpeg's own (late, display order) output is not used; errors here can belong to an older sample */
        for (int i = 0, r = 0; i < 64 && r != AVERROR(EAGAIN) && r != AVERROR_EOF; i++) r = avcodec_receive_frame(d->c, d->buang);
        av_frame_unref(d->buang);
    }
    if (d->dipakai != k) dekoder_selesai(k); /* no worker has it: rejected, or a single-threaded context that is already done */
    pthread_mutex_lock(&d->kunci);
    while (tunggu && !diri && !d->tutup && d->keluar < nomor) pthread_cond_wait(&d->tanda, &d->kunci);
    int n = d->kerja;
    *antre = d->masuk - d->keluar;
    d->pengirim--;
    pthread_cond_broadcast(&d->tanda);
    pthread_mutex_unlock(&d->kunci);
    return n;
}

void dek_reset(Dek *d) { avcodec_flush_buffers(d->c); }

void dek_tutup(Dek *d) {
    if (d->ada_kunci) {
        pthread_mutex_lock(&d->kunci);
        d->tutup = 1;
        pthread_cond_broadcast(&d->tanda);
        while (d->pengirim) pthread_cond_wait(&d->tanda, &d->kunci);
        pthread_mutex_unlock(&d->kunci);
    }
    avcodec_free_context(&d->c); /* finishes what the workers still have */
    if (d->ada_utas && pthread_equal(pthread_self(), d->utas)) { /* closed from keluar: deliver the rest here, alir() frees d once keluar returns */
        salurkan(d);
        d->lepas = 1;
        pthread_detach(d->utas);
        return;
    }
    if (d->ada_utas) pthread_join(d->utas, NULL);
    bebas(d);
}
