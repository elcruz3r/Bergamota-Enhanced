/* uji-hp.c [W H N]: check on the phone: a real VTCompressionSession at W H, N frames; prints encoder, errors, key frames, speed */
#include <CoreMedia/CoreMedia.h>
#include <VideoToolbox/VideoToolbox.h>
#include <mach/mach_time.h>
#include <stdio.h>
#include <stdlib.h>
static int ok, galat, kunci; static size_t byte;
static void siap(void *a, void *b, OSStatus e, VTEncodeInfoFlags f, CMSampleBufferRef s) {
    if (e || !s) { if (!galat++) printf("galat pertama %d tanda %u\n", (int)e, (unsigned)f); return; }
    CFArrayRef x = CMSampleBufferGetSampleAttachmentsArray(s, false);
    ok++, byte += CMSampleBufferGetTotalSampleSize(s), kunci += !x || !CFDictionaryContainsKey(CFArrayGetValueAtIndex(x, 0), kCMSampleAttachmentKey_NotSync);
}
int main(int c, char **v) {
    int w = c > 1 ? atoi(v[1]) : 886, h = c > 2 ? atoi(v[2]) : 1920, n = c > 3 ? atoi(v[3]) : 120;
    VTCompressionSessionRef s = NULL; CFTypeRef id = NULL;
    OSStatus e = VTCompressionSessionCreate(NULL, w, h, kCMVideoCodecType_H264, NULL, NULL, NULL, siap, NULL, &s);
    printf("buat sesi %d\n", (int)e); if (e) return 1;
    VTSessionCopyProperty(s, kVTCompressionPropertyKey_EncoderID, NULL, &id); CFShow(id ?: CFSTR("tanpa EncoderID"));
    CVPixelBufferRef p; if (CVPixelBufferCreate(NULL, w, h, kCVPixelFormatType_32BGRA, NULL, &p)) return 1;
    mach_timebase_info_data_t t; mach_timebase_info(&t); uint64_t a = mach_absolute_time();
    for (int i = 0; i < n; i++) {
        CVPixelBufferLockBaseAddress(p, 0); uint8_t *b = CVPixelBufferGetBaseAddress(p); size_t r = CVPixelBufferGetBytesPerRow(p);
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) ((uint32_t *)(b + y * r))[x] = 0xff000000u | (uint32_t)((x + i * 4) & 255) << 16 | (uint32_t)((y + i * 7) & 255) << 8 | ((x ^ y) & 255);
        CVPixelBufferUnlockBaseAddress(p, 0);
        if ((e = VTCompressionSessionEncodeFrame(s, p, CMTimeMake(i, 60), CMTimeMake(1, 60), NULL, NULL, NULL))) { printf("kirim %d: %d\n", i, (int)e); break; }
    }
    e = VTCompressionSessionCompleteFrames(s, kCMTimeInvalid);
    double d = (mach_absolute_time() - a) * (double)t.numer / t.denom / 1e9;
    printf("tuntas %d, jadi %d/%d, galat %d, kunci %d, %zu byte, %.1f frame/detik\n%s\n", (int)e, ok, n, galat, kunci, byte, n / d, ok == n && !galat && kunci ? "LULUS" : "GAGAL");
    return ok != n;
}
