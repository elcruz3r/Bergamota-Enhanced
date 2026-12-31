/* uji.c W H FPS BITRATE THREADS FORCE: NV12 on stdin -> Annex B on stdout. Checks key frames and lengths, prints speed. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "inti.h"
static void nal(const uint8_t *p, size_t n) { fwrite("\0\0\0\1", 1, 4, stdout), fwrite(p, 1, n, stdout); }
int main(int c, char **v) {
    assert(c == 7);
    int w = atoi(v[1]), h = atoi(v[2]), paksa = atoi(v[6]), n = 0, kunci = 0; size_t s = (w + 1) & ~1, by = 0;
    EnkAtur a = {w, h, 0, atoi(v[4]), 30, atoi(v[5]), atof(v[3])};
    assert(!enk_buka(&(EnkAtur){16, 16, 0, 1000, 0, 1, 30})); /* refused, not crashed */
    Enk *e = enk_buka(&a); assert(e);
    uint8_t *b = malloc((size_t)w * h + s * ((h + 1) / 2)); double t = 0; struct timespec p, q; EnkHasil o;
    while (fread(b, 1, (size_t)w * h + s * ((h + 1) / 2), stdin) == (size_t)w * h + s * ((h + 1) / 2)) {
        clock_gettime(CLOCK_MONOTONIC, &p);
        assert(!enk_kirim(e, b, w, b + (size_t)w * h, s, n * 1000LL / atoi(v[3]), n == paksa, &o));
        clock_gettime(CLOCK_MONOTONIC, &q), t += q.tv_sec - p.tv_sec + (q.tv_nsec - p.tv_nsec) / 1e9;
        assert(o.n && o.nsps && o.npps);
        assert(n || o.kunci); if (paksa > 0 && n == paksa) assert(o.kunci);
        if (o.kunci) kunci++, nal(o.sps, o.nsps), nal(o.pps, o.npps);
        size_t i = 0;
        while (i < o.n) { size_t k = (size_t)o.data[i] << 24 | o.data[i + 1] << 16 | o.data[i + 2] << 8 | o.data[i + 3]; assert(k && i + 4 + k <= o.n); nal(o.data + i + 4, k), i += 4 + k; }
        by += o.n; n++;
        if (n == 45) assert(!enk_ubah(e, a.bitrate / 2, a.fps));
    }
    enk_tutup(e), free(b); fprintf(stderr, "%dx%d %d frame, %d kunci, %.0f kbit/s, %.1f frame/detik\n", w, h, n, kunci, by * 8. * atof(v[3]) / n / 1000, n / t); return !n;
}
