#include "inti.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "codec_api.h"

struct Enk {
    ISVCEncoder *w;
    int lebar, tinggi, l, t; /* source; encoded (even: 4:2:0 H.264 has no odd sizes) */
    uint8_t *yuv, *au, sps[256], pps[256];
    size_t kap, nsps, npps;
};

Enk *enk_buka(const EnkAtur *a) {
    Enk *e;
    if (a->lebar < 32 || a->tinggi < 32 || a->lebar > 4096 || a->tinggi > 4096 || (long)a->lebar * a->tinggi > 3840L * 2160 || !(e = calloc(1, sizeof *e))) return NULL;
    e->lebar = a->lebar, e->tinggi = a->tinggi, e->l = (a->lebar + 1) & ~1, e->t = (a->tinggi + 1) & ~1;
    e->yuv = malloc((size_t)e->l * e->t * 3 / 2);
    if (!e->yuv || WelsCreateSVCEncoder(&e->w) || !e->w) { enk_tutup(e); return NULL; }
    int diam = WELS_LOG_QUIET, fmt = videoFormatI420;
    (*e->w)->SetOption(e->w, ENCODER_OPTION_TRACE_LEVEL, &diam);
    SEncParamExt p;
    (*e->w)->GetDefaultParams(e->w, &p);
    p.iUsageType = CAMERA_VIDEO_REAL_TIME; /* the screen-content mode is slower and drops to intra on scrolling */
    p.iPicWidth = e->l, p.iPicHeight = e->t, p.fMaxFrameRate = a->fps, p.iTargetBitrate = a->bitrate, p.iMaxBitrate = UNSPECIFIED_BIT_RATE;
    p.iRCMode = RC_BITRATE_MODE, p.bEnableFrameSkip = false, p.iComplexityMode = LOW_COMPLEXITY, p.uiIntraPeriod = (unsigned)a->kunci;
    p.iMultipleThreadIdc = (unsigned short)a->utas, p.eSpsPpsIdStrategy = CONSTANT_ID, p.bPrefixNalAddingCtrl = false, p.iEntropyCodingModeFlag = 0;
    p.bEnableSceneChangeDetect = false, p.bEnableAdaptiveQuant = false, p.bEnableBackgroundDetection = false, p.iTemporalLayerNum = 1, p.iSpatialLayerNum = 1;
    SSpatialLayerConfig *s = &p.sSpatialLayers[0];
    s->iVideoWidth = e->l, s->iVideoHeight = e->t, s->fFrameRate = a->fps, s->iSpatialBitrate = a->bitrate, s->iMaxSpatialBitrate = UNSPECIFIED_BIT_RATE;
    s->uiProfileIdc = PRO_BASELINE, s->uiLevelIdc = LEVEL_UNKNOWN;
    s->sSliceArgument.uiSliceMode = SM_FIXEDSLCNUM_SLICE, s->sSliceArgument.uiSliceNum = (unsigned)a->utas; /* threads work on slices */
    s->bVideoSignalTypePresent = true, s->uiVideoFormat = VF_UNDEF, s->bFullRange = a->penuh, s->bColorDescriptionPresent = true;
    s->uiColorPrimaries = CP_BT709, s->uiTransferCharacteristics = TRC_BT709, s->uiColorMatrix = CM_BT709;
    if ((*e->w)->InitializeExt(e->w, &p) || (*e->w)->SetOption(e->w, ENCODER_OPTION_DATAFORMAT, &fmt)) { enk_tutup(e); return NULL; }
    return e;
}

int enk_ubah(Enk *e, int bitrate, float fps) {
    SBitrateInfo b = {SPATIAL_LAYER_ALL, bitrate};
    return (*e->w)->SetOption(e->w, ENCODER_OPTION_FRAME_RATE, &fps) | (*e->w)->SetOption(e->w, ENCODER_OPTION_BITRATE, &b);
}

/* NV12 -> I420, an odd last column or row is repeated */
static void muat(Enk *e, const uint8_t *y, size_t by, const uint8_t *uv, size_t buv) {
    uint8_t *u = e->yuv + (size_t)e->l * e->t, *v = u + (size_t)e->l * e->t / 4;
    for (int i = 0; i < e->t; i++) {
        uint8_t *d = e->yuv + (size_t)i * e->l;
        memcpy(d, y + by * (i < e->tinggi ? i : e->tinggi - 1), e->lebar);
        if (e->l > e->lebar) d[e->lebar] = d[e->lebar - 1];
    }
    for (int i = 0, n = e->l / 2; i < e->t / 2; i++, u += n, v += n) {
        const uint8_t *restrict s = uv + buv * i;
        uint8_t *restrict du = u, *restrict dv = v;
        for (int x = 0; x < n; x++) du[x] = s[2 * x], dv[x] = s[2 * x + 1];
    }
}

static int simpan(uint8_t *d, size_t *n, const uint8_t *s, size_t k) { return k > 256 ? -1 : (memcpy(d, s, k), *n = k, 0); }

int enk_kirim(Enk *e, const uint8_t *y, size_t by, const uint8_t *uv, size_t buv, int64_t ms, int paksa, EnkHasil *h) {
    SSourcePicture g = {0};
    SFrameBSInfo o;
    memset(&o, 0, sizeof o), memset(h, 0, sizeof *h);
    muat(e, y, by, uv, buv);
    g.iColorFormat = videoFormatI420, g.iPicWidth = e->l, g.iPicHeight = e->t, g.uiTimeStamp = ms;
    g.iStride[0] = e->l, g.iStride[1] = g.iStride[2] = e->l / 2;
    g.pData[0] = e->yuv, g.pData[1] = e->yuv + (size_t)e->l * e->t, g.pData[2] = g.pData[1] + (size_t)e->l * e->t / 4;
    if (paksa && (*e->w)->ForceIntraFrame(e->w, true)) return -1;
    if ((*e->w)->EncodeFrame(e->w, &g, &o)) return -1;
    if (o.eFrameType == videoFrameTypeSkip || o.eFrameType == videoFrameTypeInvalid) return o.eFrameType == videoFrameTypeSkip ? 0 : -1;
    size_t n = 0, perlu = (size_t)(o.iFrameSizeInBytes > 0 ? o.iFrameSizeInBytes : 0) + 4096; /* 3-byte start codes grow by one: 4096 NALs of room */
    if (perlu > e->kap) {
        uint8_t *b = realloc(e->au, perlu);
        if (!b) return -1;
        e->au = b, e->kap = perlu;
    }
    for (int i = 0; i < o.iLayerNum; i++) {
        const uint8_t *s = o.sLayerInfo[i].pBsBuf;
        for (int j = 0; j < o.sLayerInfo[i].iNalCount; j++) {
            size_t k = (size_t)o.sLayerInfo[i].pNalLengthInByte[j], a = k > 3 && !s[0] && !s[1] && s[2] == 1 ? 3 : 4;
            const uint8_t *p = s + a;
            s += k;
            if (k <= a || p[-1] != 1 || p[-2] || p[-3]) return -1;
            k -= a;
            int jenis = p[0] & 31;
            if (jenis == 7) { if (simpan(e->sps, &e->nsps, p, k)) return -1; continue; }
            if (jenis == 8) { if (simpan(e->pps, &e->npps, p, k)) return -1; continue; }
            if (n + 4 + k > e->kap) return -1;
            e->au[n] = k >> 24, e->au[n + 1] = k >> 16, e->au[n + 2] = k >> 8, e->au[n + 3] = k;
            memcpy(e->au + n + 4, p, k), n += 4 + k;
            h->kunci |= jenis == 5;
        }
    }
    h->data = e->au, h->n = n, h->sps = e->sps, h->nsps = e->nsps, h->pps = e->pps, h->npps = e->npps;
    return 0;
}

void enk_tutup(Enk *e) {
    if (!e) return;
    if (e->w) (*e->w)->Uninitialize(e->w), WelsDestroySVCEncoder(e->w);
    free(e->yuv), free(e->au), free(e);
}
