/* salin.h: planar 4:2:0 picture -> NV12, crop origin x0,y0 (even) */
#pragma once
#include <string.h>
#include <libavutil/frame.h>
static void salin_nv12(const AVFrame *f, int x0, int y0, int w, int h, uint8_t *y, size_t ys, uint8_t *c, size_t cs) {
    for (int i = 0; i < h; i++) memcpy(y + i * ys, f->data[0] + (ptrdiff_t)(y0 + i) * f->linesize[0] + x0, w);
    for (int i = 0; i < (h + 1) / 2; i++) {
        const uint8_t *u = f->data[1] + (ptrdiff_t)(y0 / 2 + i) * f->linesize[1] + x0 / 2, *v = f->data[2] + (ptrdiff_t)(y0 / 2 + i) * f->linesize[2] + x0 / 2;
        uint8_t *restrict d = c + i * cs;
        for (int j = 0; j < (w + 1) / 2; j++) d[2 * j] = u[j], d[2 * j + 1] = v[j];
    }
}
