/* plugin.c: H.264 encoder on the CPU (OpenH264) for iOS 18.7.8 VideoToolbox, loaded from the unused slot
   /System/Library/VideoEncoders/ExampleIPB.videoencoder (VideoToolbox+0x2df2c8). iOS itself only has encoders for Apple's hardware:
   VCPAVCRegisterEncoder in H264SW.videocodec is an empty function. Table layout read from VCH263.videoencoder (0x26c677da0). */
#include <CoreMedia/CoreMedia.h>
#include <VideoToolbox/VideoToolbox.h>
#include <fcntl.h>
#include <mach/mach_time.h>
#include <math.h>
#include <os/log.h>
#include <stdarg.h>
#include <stdio.h>
#include <unistd.h>
#include "inti.h"

typedef struct OpaqueVTVideoEncoder *Enkoder;
typedef struct OpaqueVTVideoEncoderSession *Sesi;
typedef struct OpaqueVTVideoEncoderFrame *Bingkai;
typedef struct OpaqueCMBaseObject *Obyek;
typedef struct {
    size_t version, derivedStorageSize;
    void *equal;
    OSStatus (*invalidate)(Obyek);
    void (*finalize)(Obyek);
    CFStringRef (*copyDebugDescription)(Obyek);
    OSStatus (*copyProperty)(Obyek, CFStringRef, CFAllocatorRef, void *);
    OSStatus (*setProperty)(Obyek, CFStringRef, CFTypeRef);
    void *notificationBarrier, *protocolTable;
} KelasDasar;
typedef struct {
    size_t version;
    OSStatus (*startSession)(Enkoder, Sesi, CMVideoDimensions, CFDictionaryRef);
    OSStatus (*encodeFrame)(Enkoder, Bingkai, CVPixelBufferRef, CMTime, CMTime, CFDictionaryRef, VTEncodeInfoFlags *);
    OSStatus (*completeFrames)(Enkoder, CMTime);
    OSStatus (*copySupportedPropertyDictionary)(Enkoder, CFDictionaryRef *);
    void *lain[9];
} KelasEnkoder;
typedef struct { void *reserved; const KelasDasar *dasar; const KelasEnkoder *enkoder; void *protokol; } Tabel;
extern OSStatus CMDerivedObjectCreate(CFAllocatorRef, const Tabel *, CFTypeID, void *);
extern void *CMBaseObjectGetDerivedStorage(Obyek);
extern Obyek VTVideoEncoderGetCMBaseObject(Enkoder);
extern CFTypeID VTVideoEncoderGetClassID(void);
extern OSStatus VTRegisterVideoEncoderWithInfo(FourCharCode, CFDictionaryRef, OSStatus (*)(FourCharCode, CFAllocatorRef, Enkoder *));
extern OSStatus VTEncoderSessionSetPixelBufferAttributes(Sesi, CFDictionaryRef);
extern OSStatus VTEncoderSessionEmitEncodedFrame(Sesi, Bingkai, OSStatus, VTEncodeInfoFlags, CMSampleBufferRef);
extern const CFStringRef kVTVideoEncoder_Rating, kVTVideoEncoder_IsHardwareAccelerated, kVTVideoEncoder_CodecNameKey, kVTVideoEncoder_EncoderNameKey, kVTVideoEncoder_AllowSandboxedEncode;

enum { UTAS = 4 };
typedef struct {
    Enk *e;
    Sesi sesi;
    CFMutableDictionaryRef sifat; /* every property a client set, as it was given */
    CMFormatDescriptionRef format;
    CMTime kunci; /* time of the last key frame */
    int lebar, tinggi, bitrate, berubah;
    float fps;
    int64_t bingkai;
    double kerja; /* seconds spent encoding */
} Isi;
static Isi *isi(Enkoder v) { return CMBaseObjectGetDerivedStorage(VTVideoEncoderGetCMBaseObject(v)); }

static void catat(const char *f, ...) {
    char b[300], t[1024] = "", p[1100];
    va_list a;
    va_start(a, f), vsnprintf(b, sizeof b, f, a), va_end(a);
    os_log(OS_LOG_DEFAULT, "ENKODER-CPU %{public}s", b);
    confstr(_CS_DARWIN_USER_TEMP_DIR, t, sizeof t);
    const char *d[] = {"/private/var/tmp", t, "/tmp"};
    for (int i = 0; i < 3; i++) {
        snprintf(p, sizeof p, "%s/enkoder-cpu.%s.%d.txt", d[i], getprogname(), getpid());
        int h = open(p, O_CREAT | O_WRONLY | O_APPEND | O_CLOEXEC | O_NOFOLLOW, 0644);
        if (h < 0) continue;
        dprintf(h, "%s\n", b), close(h);
        return;
    }
}

static double angka(Isi *s, CFStringRef k, double jika) {
    CFTypeRef x = CFDictionaryGetValue(s->sifat, k);
    double d;
    return x && CFGetTypeID(x) == CFNumberGetTypeID() && CFNumberGetValue(x, kCFNumberDoubleType, &d) && d > 0 && isfinite(d) ? d : jika;
}
static void hitung(Isi *s) {
    s->fps = fmin(angka(s, kVTCompressionPropertyKey_ExpectedFrameRate, 60), 120);
    s->bitrate = fmin(fmax(angka(s, kVTCompressionPropertyKey_AverageBitRate, 0.08 * s->lebar * s->tinggi * s->fps), 100e3), 50e6);
}

static OSStatus mulai(Enkoder v, Sesi sesi, CMVideoDimensions u, CFDictionaryRef sumber) {
    Isi *s = isi(v);
    if (s->sesi) return kVTInvalidSessionErr;
    if (u.width < 32 || u.height < 32 || u.width > 4096 || u.height > 4096 || (long)u.width * u.height > 3840L * 2160) return kVTVideoEncoderNotAvailableNowErr;
    s->sifat = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!s->sifat) return kVTAllocationFailedErr;
    s->sesi = sesi, s->lebar = u.width, s->tinggi = u.height, s->kunci = kCMTimeInvalid;
    int32_t n[] = {kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange, kCVPixelFormatType_420YpCbCr8BiPlanarFullRange, u.width, u.height};
    CFNumberRef x[4];
    for (int i = 0; i < 4; i++) x[i] = CFNumberCreate(NULL, kCFNumberSInt32Type, &n[i]);
    CFArrayRef f = CFArrayCreate(NULL, (const void **)x, 2, &kCFTypeArrayCallBacks);
    CFDictionaryRef m = CFDictionaryCreate(NULL, (const void *[]){kCVPixelBufferPixelFormatTypeKey, kCVPixelBufferWidthKey, kCVPixelBufferHeightKey}, (const void *[]){f, x[2], x[3]}, 3,
                                           &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    OSStatus e = VTEncoderSessionSetPixelBufferAttributes(sesi, m);
    CFRelease(m), CFRelease(f);
    for (int i = 0; i < 4; i++) CFRelease(x[i]);
    catat("sesi %dx%d, hasil %d", u.width, u.height, (int)e);
    return e;
}

static OSStatus bungkus(Isi *s, const EnkHasil *h, CMTime t, CMTime lama, CMSampleBufferRef *o) {
    CMBlockBufferRef b = NULL;
    OSStatus e = 0;
    if (h->kunci) { /* SPS and PPS only change with a key frame */
        CMFormatDescriptionRef f = NULL;
        e = CMVideoFormatDescriptionCreateFromH264ParameterSets(NULL, 2, (const uint8_t *[]){h->sps, h->pps}, (size_t[]){h->nsps, h->npps}, 4, &f);
        if (e) return e;
        if (s->format && CFEqual(s->format, f)) CFRelease(f);
        else { if (s->format) CFRelease(s->format); s->format = f; }
    }
    if (!s->format) return kVTVideoEncoderMalfunctionErr;
    e = CMBlockBufferCreateWithMemoryBlock(NULL, NULL, h->n, NULL, NULL, 0, h->n, kCMBlockBufferAssureMemoryNowFlag, &b);
    if (!e) e = CMBlockBufferReplaceDataBytes(h->data, b, 0, h->n);
    CMSampleTimingInfo w = {lama, t, kCMTimeInvalid}; /* no reordering: decode order is display order */
    if (!e) e = CMSampleBufferCreate(NULL, b, true, NULL, NULL, s->format, 1, 1, &w, 1, &h->n, o);
    if (b) CFRelease(b);
    if (e) return e;
    CFArrayRef a = CMSampleBufferGetSampleAttachmentsArray(*o, true);
    if (a && !h->kunci) {
        CFMutableDictionaryRef d = (CFMutableDictionaryRef)CFArrayGetValueAtIndex(a, 0);
        CFDictionarySetValue(d, kCMSampleAttachmentKey_NotSync, kCFBooleanTrue), CFDictionarySetValue(d, kCMSampleAttachmentKey_DependsOnOthers, kCFBooleanTrue);
    }
    return 0;
}

/* shortcut: encodes inside the call, so the client waits for each frame; move to a queue if the phone shows dropped capture frames */
static OSStatus enkode(Enkoder v, Bingkai b, CVPixelBufferRef p, CMTime t, CMTime lama, CFDictionaryRef opsi, VTEncodeInfoFlags *info) {
    Isi *s = isi(v);
    EnkHasil h = {0};
    CMSampleBufferRef o = NULL;
    OSStatus e = 0;
    OSType f = CVPixelBufferGetPixelFormatType(p);
    if (!s->sesi) return kVTInvalidSessionErr;
    if ((f != kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange && f != kCVPixelFormatType_420YpCbCr8BiPlanarFullRange) || CVPixelBufferGetWidth(p) != s->lebar || CVPixelBufferGetHeight(p) != s->tinggi)
        return kVTPixelTransferNotSupportedErr;
    if (!s->e || s->berubah) hitung(s);
    if (!s->e) {
        s->e = enk_buka(&(EnkAtur){s->lebar, s->tinggi, f == kCVPixelFormatType_420YpCbCr8BiPlanarFullRange, s->bitrate, (int)fmin(angka(s, kVTCompressionPropertyKey_MaxKeyFrameInterval, 0), 100000), UTAS, s->fps});
        if (!s->e) { catat("OpenH264 menolak %dx%d", s->lebar, s->tinggi); return kVTVideoEncoderMalfunctionErr; }
        catat("dipakai %dx%d %s %.0f fps %d bit/detik utas %d", s->lebar, s->tinggi, f == kCVPixelFormatType_420YpCbCr8BiPlanarFullRange ? "420f" : "420v", s->fps, s->bitrate, UTAS);
    } else if (s->berubah) enk_ubah(s->e, s->bitrate, s->fps);
    s->berubah = 0;
    CFTypeRef x = opsi ? CFDictionaryGetValue(opsi, kVTEncodeFrameOptionKey_ForceKeyFrame) : NULL;
    double jarak = angka(s, kVTCompressionPropertyKey_MaxKeyFrameIntervalDuration, 0);
    int paksa = (x && CFEqual(x, kCFBooleanTrue)) || CFDictionaryGetValue(s->sifat, kVTCompressionPropertyKey_AllowTemporalCompression) == kCFBooleanFalse ||
                (jarak > 0 && CMTIME_IS_NUMERIC(s->kunci) && CMTIME_IS_NUMERIC(t) && CMTimeGetSeconds(CMTimeSubtract(t, s->kunci)) >= jarak);
    mach_timebase_info_data_t tb;
    uint64_t t0 = mach_absolute_time();
    if (CVPixelBufferLockBaseAddress(p, kCVPixelBufferLock_ReadOnly)) return kVTAllocationFailedErr;
    int k = enk_kirim(s->e, CVPixelBufferGetBaseAddressOfPlane(p, 0), CVPixelBufferGetBytesPerRowOfPlane(p, 0), CVPixelBufferGetBaseAddressOfPlane(p, 1), CVPixelBufferGetBytesPerRowOfPlane(p, 1),
                      CMTIME_IS_NUMERIC(t) ? llround(CMTimeGetSeconds(t) * 1000) : s->bingkai * 16, paksa, &h);
    CVPixelBufferUnlockBaseAddress(p, kCVPixelBufferLock_ReadOnly);
    mach_timebase_info(&tb), s->kerja += (mach_absolute_time() - t0) * (double)tb.numer / tb.denom / 1e9;
    if (k) e = kVTVideoEncoderMalfunctionErr;
    else if (h.n) e = bungkus(s, &h, t, lama, &o);
    if (h.kunci) s->kunci = t;
    if (e) catat("bingkai %lld galat %d", s->bingkai, (int)e);
    if (++s->bingkai % 600 == 0) catat("jalan: %lld bingkai, %.1f ms per bingkai", s->bingkai, s->kerja * 1000 / s->bingkai);
    VTEncodeInfoFlags g = !e && !o ? kVTEncodeInfo_FrameDropped : 0;
    if (info) *info |= g;
    VTEncoderSessionEmitEncodedFrame(s->sesi, b, e, g, o); /* exactly once per frame, errors included */
    if (o) CFRelease(o);
    return 0;
}
static OSStatus tuntas(Enkoder v, CMTime sampai) { return 0; } /* nothing is ever pending */

static void akhir(Obyek o) {
    Isi *s = CMBaseObjectGetDerivedStorage(o);
    if (s->bingkai) catat("selesai: %lld bingkai, %.1f ms per bingkai", s->bingkai, s->kerja * 1000 / s->bingkai);
    enk_tutup(s->e), s->e = NULL;
    if (s->sifat) CFRelease(s->sifat), s->sifat = NULL;
    if (s->format) CFRelease(s->format), s->format = NULL;
}

static CFDictionaryRef sifat_didukung(void) {
    static CFDictionaryRef d;
    static dispatch_once_t sekali;
    dispatch_once(&sekali, ^{
        const void *k[] = {kVTCompressionPropertyKey_AverageBitRate, kVTCompressionPropertyKey_DataRateLimits, kVTCompressionPropertyKey_ExpectedFrameRate, kVTCompressionPropertyKey_ExpectedDuration,
            kVTCompressionPropertyKey_MaxKeyFrameInterval, kVTCompressionPropertyKey_MaxKeyFrameIntervalDuration, kVTCompressionPropertyKey_AllowTemporalCompression, kVTCompressionPropertyKey_AllowFrameReordering,
            kVTCompressionPropertyKey_ProfileLevel, kVTCompressionPropertyKey_H264EntropyMode, kVTCompressionPropertyKey_RealTime, kVTCompressionPropertyKey_Quality, kVTCompressionPropertyKey_MaxFrameDelayCount,
            kVTCompressionPropertyKey_ColorPrimaries, kVTCompressionPropertyKey_TransferFunction, kVTCompressionPropertyKey_YCbCrMatrix, kVTCompressionPropertyKey_SourceFrameCount};
        enum { N = sizeof k / sizeof *k };
        CFDictionaryRef x = CFDictionaryCreate(NULL, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        const void *n[N];
        for (int i = 0; i < N; i++) n[i] = x;
        d = CFDictionaryCreate(NULL, k, n, N, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    });
    return d;
}
static OSStatus daftar_sifat(Enkoder v, CFDictionaryRef *o) { *o = CFRetain(sifat_didukung()); return 0; }
static OSStatus baca_sifat(Obyek o, CFStringRef k, CFAllocatorRef al, void *out) {
    Isi *s = CMBaseObjectGetDerivedStorage(o);
    if (!CFDictionaryContainsKey(sifat_didukung(), k)) return kVTPropertyNotSupportedErr;
    CFTypeRef x = s->sifat ? CFDictionaryGetValue(s->sifat, k) : NULL;
    *(CFTypeRef *)out = x ? CFRetain(x) : NULL;
    return 0;
}
static OSStatus tulis_sifat(Obyek o, CFStringRef k, CFTypeRef x) {
    Isi *s = CMBaseObjectGetDerivedStorage(o);
    if (!s->sifat || !CFDictionaryContainsKey(sifat_didukung(), k)) return kVTPropertyNotSupportedErr;
    if (x) CFDictionarySetValue(s->sifat, k, x); else CFDictionaryRemoveValue(s->sifat, k);
    s->berubah = 1;
    return 0;
}
static CFStringRef uraian(Obyek o) { return CFStringCreateWithFormat(NULL, NULL, CFSTR("enkoder-cpu %p"), o); }

static const KelasDasar dasar = {1, sizeof(Isi), NULL, NULL, akhir, uraian, baca_sifat, tulis_sifat, NULL, NULL};
static const KelasEnkoder kelas = {1, mulai, enkode, tuntas, daftar_sifat, {NULL}};
static const Tabel tabel = {NULL, &dasar, &kelas, NULL};
static OSStatus buat(FourCharCode c, CFAllocatorRef al, Enkoder *o) { return CMDerivedObjectCreate(al, &tabel, VTVideoEncoderGetClassID(), o); }

__attribute__((visibility("default"))) void ExampleIPBEncoderRegister(void) {
    if (!access("/private/var/tmp/enkoder.off", F_OK) || !access("/System/Library/VideoEncoders/enkoder.off", F_OK)) return;
    int nilai = 1000;
    CFNumberRef r = CFNumberCreate(NULL, kCFNumberIntType, &nilai);
    CFDictionaryRef d = CFDictionaryCreate(NULL, (const void *[]){kVTVideoEncoder_Rating, kVTVideoEncoder_IsHardwareAccelerated, kVTVideoEncoder_AllowSandboxedEncode, kVTVideoEncoder_CodecNameKey, kVTVideoEncoder_EncoderNameKey, CFSTR("CMClassImplementationID")},
        (const void *[]){r, kCFBooleanFalse, kCFBooleanTrue, CFSTR("H.264"), CFSTR("OpenH264 (CPU)"), CFSTR("local.enkoder-cpu")}, 6, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    OSStatus e = VTRegisterVideoEncoderWithInfo(kCMVideoCodecType_H264, d, buat);
    CFRelease(d), CFRelease(r);
    catat("terdaftar, hasil %d", (int)e);
}
