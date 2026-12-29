/* plugin.c: multi-threaded CPU H.264 decoder for iOS 18.7.8 VideoToolbox, loaded from the unused slot
   /System/Library/VideoDecoders/ExampleIPB.videodecoder (VideoToolbox+0x2d8968). Everything it refuses goes to H264SW:
   session creation tries the next registered decoder when StartSession fails (VideoToolbox+0x51c94..0x51d04). */
#include <CoreMedia/CoreMedia.h>
#include <VideoToolbox/VideoToolbox.h>
#include <errno.h>
#include <fcntl.h>
#include <mach/mach_time.h>
#include <os/log.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "inti.h"
#include "salin.h"
#include <libavutil/log.h>

/* private VideoToolbox/CoreMedia interface, layout read from H264SW's tables at 0x26b155b58 and the calls in VideoToolbox */
typedef struct OpaqueVTVideoDecoder *Dekoder;
typedef struct OpaqueVTVideoDecoderSession *Sesi;
typedef struct OpaqueVTVideoDecoderFrame *Bingkai;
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
    OSStatus (*startSession)(Dekoder, Sesi, CMVideoFormatDescriptionRef);
    OSStatus (*decodeFrame)(Dekoder, Bingkai, CMSampleBufferRef, VTDecodeFrameFlags, VTDecodeInfoFlags *);
    OSStatus (*copySupportedPropertyDictionary)(Dekoder, CFDictionaryRef *);
    OSStatus (*setProperties)(Dekoder, CFDictionaryRef);
    OSStatus (*copySerializableProperties)(Dekoder, CFDictionaryRef *);
    Boolean (*canAcceptFormatDescription)(Dekoder, CMVideoFormatDescriptionRef);
    OSStatus (*finishDelayedFrames)(Dekoder);
    void *lain[6];
} KelasDekoder;
typedef struct { void *reserved; const KelasDasar *dasar; const KelasDekoder *dekoder; void *protokol; } Tabel;
extern OSStatus CMDerivedObjectCreate(CFAllocatorRef, const Tabel *, CFTypeID, void *);
extern void *CMBaseObjectGetDerivedStorage(Obyek);
extern Obyek VTVideoDecoderGetCMBaseObject(Dekoder);
extern CFTypeID VTVideoDecoderGetClassID(void);
extern OSStatus VTRegisterVideoDecoderWithInfo(FourCharCode, CFDictionaryRef, OSStatus (*)(FourCharCode, CFAllocatorRef, Dekoder *));
extern OSStatus VTDecoderSessionSetPixelBufferAttributes(Sesi, CFDictionaryRef);
extern CVPixelBufferPoolRef VTDecoderSessionGetPixelBufferPool(Sesi);
extern OSStatus VTDecoderSessionEmitDecodedFrame(Sesi, Bingkai, OSStatus, VTDecodeInfoFlags, CVImageBufferRef);
extern const CFStringRef kVTDecompressionPropertyKey_EnableVideoToolboxQoS, kVTVideoDecoderInfo_Rating, kVTVideoDecoder_IsHardwareAccelerated;

enum { UTAS = 4 }; /* CPUs 0 and 4-7 are in use on this phone */
typedef struct {
    Dek *d;
    Sesi sesi;
    CFDataRef avcc;
    int lebar, tinggi, penuh, x0, y0, dalam, antre; /* dalam: most samples decoding at once; antre: most samples not yet delivered */
    int64_t bingkai;
    _Atomic int galat;
    uint64_t mulai;
} Isi;

static Isi *isi(Dekoder v) { return CMBaseObjectGetDerivedStorage(VTVideoDecoderGetCMBaseObject(v)); }

/* One line to os_log and to a small file, because the kernel log never shows os_log. */
static void catat(const char *f, ...) {
    char b[300], t[1024] = "", p[1100];
    va_list a;
    va_start(a, f), vsnprintf(b, sizeof b, f, a), va_end(a);
    os_log(OS_LOG_DEFAULT, "DEKODER-CPU %{public}s", b);
    confstr(_CS_DARWIN_USER_TEMP_DIR, t, sizeof t);
    const char *d[] = {"/private/var/tmp", t, "/tmp"};
    for (int i = 0; i < 3; i++) {
        snprintf(p, sizeof p, "%s/dekoder-cpu.%s.%d.txt", d[i], getprogname(), getpid());
        int h = open(p, O_CREAT | O_WRONLY | O_APPEND | O_CLOEXEC | O_NOFOLLOW, 0644);
        if (h < 0) continue;
        dprintf(h, "%s\n", b), close(h);
        return;
    }
}

static int penuh(CMFormatDescriptionRef f) { return CMFormatDescriptionGetExtension(f, kCMFormatDescriptionExtension_FullRangeVideo) == kCFBooleanTrue; }
static CFDataRef avcc(CMFormatDescriptionRef f) {
    CFTypeRef a = CMFormatDescriptionGetExtension(f, kCMFormatDescriptionExtension_SampleDescriptionExtensionAtoms);
    if (!a || CFGetTypeID(a) != CFDictionaryGetTypeID()) return NULL;
    a = CFDictionaryGetValue(a, CFSTR("avcC"));
    if (a && CFGetTypeID(a) == CFArrayGetTypeID()) a = CFArrayGetCount(a) == 1 ? CFArrayGetValueAtIndex(a, 0) : NULL;
    return a && CFGetTypeID(a) == CFDataGetTypeID() ? a : NULL;
}

static void *siap(void *ctx, void *user, int tanda, const AVFrame *f, int *err) {
    Isi *s = ctx;
    CVPixelBufferRef b = NULL;
    if (tanda & kVTDecodeFrame_DoNotOutputFrame) return NULL;
    CVPixelBufferPoolRef kolam = VTDecoderSessionGetPixelBufferPool(s->sesi);
    if (!kolam || CVPixelBufferPoolCreatePixelBuffer(NULL, kolam, &b)) { *err = kVTAllocationFailedErr; return NULL; }
    if (CVPixelBufferGetPlaneCount(b) != 2 || CVPixelBufferGetWidth(b) != s->lebar || CVPixelBufferGetHeight(b) != s->tinggi || CVPixelBufferLockBaseAddress(b, 0)) {
        CVPixelBufferRelease(b), *err = kVTVideoDecoderMalfunctionErr;
        return NULL;
    }
    salin_nv12(f, s->x0, s->y0, s->lebar, s->tinggi, CVPixelBufferGetBaseAddressOfPlane(b, 0), CVPixelBufferGetBytesPerRowOfPlane(b, 0),
               CVPixelBufferGetBaseAddressOfPlane(b, 1), CVPixelBufferGetBytesPerRowOfPlane(b, 1));
    CVPixelBufferUnlockBaseAddress(b, 0);
    return b;
}
static void keluar(void *ctx, void *user, int tanda, int err, void *hasil) {
    Isi *s = ctx;
    if (err) s->galat++, err = err == kVTAllocationFailedErr || err == kVTVideoDecoderMalfunctionErr ? err : kVTVideoDecoderBadDataErr;
    VTDecoderSessionEmitDecodedFrame(s->sesi, user, err, (tanda & kVTDecodeFrame_EnableAsynchronousDecompression ? kVTDecodeInfo_Asynchronous : 0) | (!err && !hasil ? kVTDecodeInfo_FrameDropped : 0), hasil);
    CVPixelBufferRelease(hasil);
}

static OSStatus mulai(Dekoder v, Sesi sesi, CMVideoFormatDescriptionRef f) {
    Isi *s = isi(v);
    CFDataRef a = avcc(f);
    CMVideoDimensions u = CMVideoFormatDescriptionGetDimensions(f);
    if (s->d) return kVTInvalidSessionErr;
    s->sesi = sesi, s->lebar = u.width, s->tinggi = u.height, s->penuh = penuh(f);
    if (a) s->d = dek_buka(CFDataGetBytePtr(a), (int)CFDataGetLength(a), u.width, u.height, UTAS, (DekPanggil){siap, keluar}, s, &s->x0, &s->y0);
    if (!s->d) { catat("menolak %dx%d, diserahkan ke H264SW", u.width, u.height); return kVTVideoDecoderUnsupportedDataFormatErr; }
    s->avcc = CFDataCreateCopy(NULL, a);
    int32_t n[] = {s->penuh ? kCVPixelFormatType_420YpCbCr8BiPlanarFullRange : kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange, u.width, u.height};
    CFStringRef k[] = {kCVPixelBufferPixelFormatTypeKey, kCVPixelBufferWidthKey, kCVPixelBufferHeightKey};
    CFMutableDictionaryRef m = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    for (int i = 0; i < 3; i++) { CFNumberRef x = CFNumberCreate(NULL, kCFNumberSInt32Type, &n[i]); CFDictionarySetValue(m, k[i], x), CFRelease(x); }
    OSStatus e = VTDecoderSessionSetPixelBufferAttributes(sesi, m);
    CFRelease(m);
    s->mulai = mach_absolute_time();
    catat("dipakai %dx%d %s utas %d", u.width, u.height, s->penuh ? "420f" : "420v", UTAS);
    return e;
}

static void hitung(Isi *s, const char *kata) {
    mach_timebase_info_data_t b;
    mach_timebase_info(&b);
    double d = (mach_absolute_time() - s->mulai) * (double)b.numer / b.denom / 1e9;
    catat("%s %dx%d bingkai %lld galat %d detik %.1f = %.1f/detik, terbanyak serentak %d, antre %d", kata, s->lebar, s->tinggi, s->bingkai, s->galat, d, s->bingkai / d, s->dalam, s->antre);
}

static OSStatus dekode(Dekoder v, Bingkai b, CMSampleBufferRef sb, VTDecodeFrameFlags tanda, VTDecodeInfoFlags *info) {
    Isi *s = isi(v);
    int serentak = !!(tanda & kVTDecodeFrame_EnableAsynchronousDecompression);
    if (!s->d) return kVTInvalidSessionErr;
    if (info && serentak) *info |= kVTDecodeInfo_Asynchronous;
    CFTypeRef r = CMGetAttachment(sb, kCMSampleBufferAttachmentKey_ResetDecoderBeforeDecoding, NULL);
    if (r == kCFBooleanTrue) dek_reset(s->d);
    CMBlockBufferRef data = CMSampleBufferGetDataBuffer(sb);
    size_t n = data ? CMBlockBufferGetDataLength(data) : 0;
    AVPacket *p = av_packet_alloc();
    if (p && n && n < (64 << 20) && (av_new_packet(p, (int)n) || CMBlockBufferCopyDataBytes(data, 0, n, p->data))) av_packet_unref(p);
    int antre = 0, k = dek_kirim(s->d, p, b, (int)tanda, !serentak, &antre);
    av_packet_free(&p);
    if (k < 0) { /* every frame must be emitted once, or the session waits for it forever */
        VTDecoderSessionEmitDecodedFrame(s->sesi, b, kVTAllocationFailedErr, 0, NULL);
        return kVTAllocationFailedErr;
    }
    if (k > s->dalam) s->dalam = k;
    if (antre > s->antre) s->antre = antre;
    if (!s->bingkai++) catat("bingkai pertama, tanda 0x%x", tanda);
    if (s->bingkai % 600 == 0) hitung(s, "jalan");
    return 0;
}

static OSStatus berhenti(Obyek o) {
    Isi *s = CMBaseObjectGetDerivedStorage(o);
    Dek *d = s->d;
    s->d = NULL; /* first: closing delivers frames, and their callback may come back here */
    if (d) dek_tutup(d), hitung(s, "selesai");
    if (s->avcc) CFRelease(s->avcc), s->avcc = NULL;
    return 0;
}
static void akhir(Obyek o) { berhenti(o); }

static Boolean terima(Dekoder v, CMVideoFormatDescriptionRef f) {
    Isi *s = isi(v);
    CFDataRef a = avcc(f);
    return s->avcc && a && CFEqual(s->avcc, a) && penuh(f) == s->penuh;
}
static OSStatus tuntas(Dekoder v) { return 0; } /* nothing is held back; the session itself waits for frames in work */

/* EnableVideoToolboxQoS lets the session do OnlyTheseFrames/ReducedFrameDelivery itself (VideoToolbox+0x51e60) */
static OSStatus daftar_sifat(Dekoder v, CFDictionaryRef *o) {
    CFDictionaryRef x = CFDictionaryCreate(NULL, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFStringRef k[] = {kVTDecompressionPropertyKey_EnableVideoToolboxQoS, kVTDecompressionPropertyKey_RealTime, kVTDecompressionPropertyKey_ThreadCount};
    CFDictionaryRef n[] = {x, x, x};
    *o = CFDictionaryCreate(NULL, (const void **)k, (const void **)n, 3, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFRelease(x);
    return *o ? 0 : kVTAllocationFailedErr;
}
static OSStatus baca_sifat(Obyek o, CFStringRef k, CFAllocatorRef al, void *out) {
    int u = UTAS;
    if (CFEqual(k, kVTDecompressionPropertyKey_EnableVideoToolboxQoS) || CFEqual(k, kVTDecompressionPropertyKey_RealTime)) *(CFTypeRef *)out = CFRetain(kCFBooleanTrue);
    else if (CFEqual(k, kVTDecompressionPropertyKey_ThreadCount)) *(CFTypeRef *)out = CFNumberCreate(al, kCFNumberIntType, &u);
    else return kVTPropertyNotSupportedErr;
    return 0;
}
static OSStatus tulis_sifat(Obyek o, CFStringRef k, CFTypeRef x) { /* accepted like H264SW does, without effect */
    return CFEqual(k, kVTDecompressionPropertyKey_RealTime) || CFEqual(k, kVTDecompressionPropertyKey_ThreadCount) ? 0 : kVTPropertyNotSupportedErr;
}
static CFStringRef uraian(Obyek o) { return CFStringCreateWithFormat(NULL, NULL, CFSTR("dekoder-cpu %p"), o); }

static const KelasDasar dasar = {1, sizeof(Isi), NULL, berhenti, akhir, uraian, baca_sifat, tulis_sifat, NULL, NULL};
static const KelasDekoder kelas = {2, mulai, dekode, daftar_sifat, NULL, NULL, terima, tuntas, {NULL}};
static const Tabel tabel = {NULL, &dasar, &kelas, NULL};

static OSStatus buat(FourCharCode c, CFAllocatorRef al, Dekoder *o) {
    return CMDerivedObjectCreate(al, &tabel, VTVideoDecoderGetClassID(), o); /* storage comes zeroed (CoreMedia+0x101c8) */
}

__attribute__((visibility("default"))) void ExampleIPBDecoderRegister(void) {
    if (!access("/private/var/tmp/dekoder.off", F_OK) || !access("/System/Library/VideoDecoders/dekoder.off", F_OK)) return;
    av_log_set_level(AV_LOG_QUIET);
    int nilai = 1000; /* H264SW registers without a rating = 0; higher is tried first (VideoToolbox+0x3ea340) */
    CFNumberRef r = CFNumberCreate(NULL, kCFNumberIntType, &nilai);
    CFStringRef k[] = {kVTVideoDecoderInfo_Rating, kVTVideoDecoder_IsHardwareAccelerated, CFSTR("CMClassImplementationID")};
    CFTypeRef v[] = {r, kCFBooleanFalse, CFSTR("local.dekoder-cpu")};
    CFDictionaryRef d = CFDictionaryCreate(NULL, (const void **)k, v, 3, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    OSStatus e = VTRegisterVideoDecoderWithInfo(kCMVideoCodecType_H264, d, buat);
    CFRelease(d), CFRelease(r);
    catat("terdaftar, hasil %d", (int)e);
}
