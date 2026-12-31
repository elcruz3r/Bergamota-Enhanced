// torch.dylib, linked into cameracaptured (iOS 18.7.8, 22H352): iOS's own flashlight (Control Center, lock screen, Shortcuts) on the phone's LED, kern.bergamota_torch (kernel with bergamotatorch=3).
// Without a camera iOS has no BWFigCaptureDeviceVendor at all (+sharedCaptureDeviceVendor = nil), so FigFlashlight is given one of ours, known by the address it asks from; everybody else gets Apple's answer untouched.
// (That Apple's vendor is missing, and telling FigFlashlight by its address: learnt from joyeuse-hakios-ios18, components/camera/src/inject_capture.c, Apple Public Source License 2.0; no code taken.)
// The kernel puts the LED out by itself (300 s, heat, a fault) and tells nobody: while it is lit, watch() looks twice a second and then takes the way iOS itself takes when a phone gets too hot
// (the flashlight's own thermal handler, first with limit 0, then 1), so the button goes off and can be pressed again. The same when SpringBoard, which shows the button, is gone.
// Does nothing without the kernel part or with the file /private/var/tmp/torch.off. Log: /private/var/tmp/torch.log. No ARC: torch-test.sh runs this file on a PC with the GNU runtime.
#ifdef TORCH_TEST
#include "torch-test.h"
#else
#import <Foundation/Foundation.h>
#import <objc/runtime.h>
int proc_listallpids(void *, int);       // libproc, not in the iPhoneOS SDK
int proc_name(int, void *, uint32_t);
#include <sys/sysctl.h>
extern void *objc_autoreleasePoolPush(void);
extern void objc_autoreleasePoolPop(void *);
#endif
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#define CLIENT 1
#define LOOK_US 500000

@interface NSObject (Torch)
- (const char *)UTF8String;
- (float)floatValue;
@end
@interface BergamotaTorch : NSObject { @public id monitor; pid_t screen; }     // the camera device and its stream in one
@end
@interface BergamotaLimit : NSObject { @public float limit; }
@end

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t woken = PTHREAD_COND_INITIALIZER;
static BergamotaTorch *lit;  // whose light it is now (retained), under lock
static __thread id last_read;     // the thermal monitor read last on this thread: FigFlashlight reads its own right before it sets a level (CMCapture+0x1c65cc, then +0x1c6b40)
static Ivar handler;

static void note(const char *f, ...) {
	static int n;
	char s[200]; time_t t = time(NULL); struct tm u; va_list a;
	if (++n > 1000) return;
	size_t k = strftime(s, sizeof(s), "%F %T ", localtime_r(&t, &u));
	va_start(a, f); vsnprintf(s + k, sizeof(s) - k - 1, f, a); va_end(a); strcat(s, "\n");
	int d = open("/private/var/tmp/torch.log", O_WRONLY | O_CREAT | O_APPEND | O_NOFOLLOW, 0644);
	if (d >= 0) { (void)!write(d, s, strlen(s)); close(d); }
}

// kernel: 0..1000, 0 = off; reads back 0 when the driver ended the light, -1 when it locked itself after a fault
static int write_level(int v) { return sysctlbyname("kern.bergamota_torch", NULL, NULL, &v, sizeof(v)) ? errno : 0; }
static int read_level(void) { int v = -1; size_t n = sizeof(v); return sysctlbyname("kern.bergamota_torch", &v, &n, NULL, 0) ? -1 : v; }

static bool springboard(pid_t p) { char s[64] = ""; return p > 0 && proc_name(p, s, sizeof(s)) > 0 && strcmp(s, "SpringBoard") == 0; }
static pid_t find(void) {
	static pid_t p[4096]; static pthread_mutex_t k = PTHREAD_MUTEX_INITIALIZER; pid_t r = 0;
	pthread_mutex_lock(&k);
	for (int n = proc_listallpids(p, sizeof(p)); n-- > 0 && !r;) if (springboard(p[n])) r = p[n];
	pthread_mutex_unlock(&k);
	return r;
}

static void put_out(BergamotaTorch *s) {
	pthread_mutex_lock(&lock);
	bool mine = lit == s; int e = 0;
	if (mine) { lit = nil; e = write_level(0); }
	pthread_mutex_unlock(&lock);
	if (mine) { note(e ? "FAILED to put the LED out (%d)" : "off", e); [s release]; }
}

// iOS learns that this light is off; never under lock: the handler takes the flashlight's own lock and comes back through setProperty
static void *tell_ios(void *x) {
	BergamotaTorch *s = x; void *pool = objc_autoreleasePoolPush();
	void (^h)(id) = (id)object_getIvar(s->monitor, handler);
	BergamotaLimit *b = [BergamotaLimit new];
	if (h) { h(b); b->limit = 1; h(b); }
	[b release]; [s release];
	objc_autoreleasePoolPop(pool);
	return NULL;
}

static void *watch(void *x) {
	for (;;) {
		pthread_mutex_lock(&lock);
		while (!lit) pthread_cond_wait(&woken, &lock);
		BergamotaTorch *s = lit; int v = read_level();
		const char *why = v <= 0 ? "the kernel put the LED out" : s->screen && !springboard(s->screen) ? "SpringBoard is gone" : NULL;
		if (why) { lit = nil; write_level(0); }
		pthread_mutex_unlock(&lock);
		if (why) { note("%s (%d): iOS was told", why, v); tell_ios(s); } else usleep(LOOK_US);
	}
	return NULL;
}

@implementation BergamotaLimit
- (float)maxTorchLevel { return limit; }
@end

@implementation BergamotaTorch
- (bool)invalidated { return false; }
- (id)supportedProperties { return nil; }
- (int)setProperty:(id)p value:(id)v {
	if (strcmp([p UTF8String], "TorchLevel")) return 0;
	float x = [v floatValue];
	if (!(x > 0)) { put_out(self); return 0; }
	id m = last_read; last_read = nil; pthread_t t;
	int n = x >= 1 ? 1000 : x < .001f ? 1 : (int)(x * 1000), e = m && object_getIvar(m, handler) ? 0 : ENXIO;      // a light we could not report as ended is not lit
	pid_t sb = e ? 0 : find();
	pthread_mutex_lock(&lock);
	BergamotaTorch *before = lit;
	if (!e) e = write_level(n);
	if (!e) {
		[m retain]; [monitor release]; monitor = m; screen = sb;
		if (before != self) lit = [self retain];
		pthread_cond_signal(&woken);
	}
	pthread_mutex_unlock(&lock);
	note(e ? "FAILED to light %d (%d)" : sb ? "on %d" : "on %d, SpringBoard not seen: its end is not watched", n, e);
	if (e) return -12780;
	if (before && before != self) { if (pthread_create(&t, NULL, tell_ios, before)) note("FAILED to tell the one that had it"); else pthread_detach(t); }      // one LED: the flashlight that had it goes off
	return 0;
}
- (void)dealloc { [monitor release]; [super dealloc]; }
@end

static float (*apple_max)(id, SEL);
static float max_level(id s, SEL c) { last_read = s; return apple_max(s, c); }

// the vendor FigFlashlight talks to: all six messages it sends one, in all ten places
@interface BergamotaVendor : NSObject @end
@implementation BergamotaVendor
- (int)registerClientWithPID:(int)pid clientDescription:(id)what clientPriority:(int)prio canStealFromClientsWithSamePriority:(bool)steal deviceSharingWithOtherClientsAllowed:(bool)share clientType:(int)type deviceAvailabilityChangedHandler:(id)h { return CLIENT; }
- (id)copyDeviceForClient:(int)client informClientWhenDeviceAvailableAgain:(bool)tell error:(int *)e { if (e) *e = 0; return [BergamotaTorch new]; }
- (id)copyStreamWithoutControlFromDevice:(id)d position:(int)position deviceType:(int)type error:(int *)e { if (e) *e = 0; return [d retain]; }
- (void)takeBackDevice:(id)d forClient:(int)client informClientWhenDeviceAvailableAgain:(bool)tell prefersDeviceInvalidatedImmediately:(bool)now { if (d) put_out(d); }
- (bool)activeDefaultDeviceEquals:(id)d { return true; }        // = the flashlight is available
- (int)activeClientPriority { return 0; }
@end

// FigFlashlight's code in CMCapture, addresses as in the 22H352 cache: the availability listener, giving back, and everything from FigFlashlightCreate on
#define CREATE 0x1a6395aecul
#define TYPEID 0x1a630bf90ul     // FigFlashlightGetTypeID
static struct { uintptr_t from, to; } ranges[] = { { 0x1a623c500, 0x1a623ce60 }, { 0x1a630b900, 0x1a630bac4 }, { CREATE, 0x1a6396bb0 } };
static uintptr_t slide;
static id our_vendor;
static id (*apple_shared)(id, SEL);
static id shared(id s, SEL c) {
	uintptr_t a = (uintptr_t)__builtin_return_address(0) - slide;
	for (unsigned i = 0; i < sizeof(ranges) / sizeof(ranges[0]); i++) if (a > ranges[i].from && a < ranges[i].to) return our_vendor;
	return apple_shared(s, c);
}

__attribute__((constructor)) static void start(void) {
	static const struct { const char *cls, *name, *types; void *ours, **apple; } T[] = {     // types without the frame offsets, as in the cache; + = class method; ours NULL = only checked: BergamotaVendor answers for it
		{ "FigCaptureThermalMonitor", "maxTorchLevel", "f@:", max_level, (void **)&apple_max },
		{ "BWFigCaptureDeviceVendor", "+sharedCaptureDeviceVendor", "@@:", shared, (void **)&apple_shared },
		{ "BWFigCaptureDeviceVendor", "registerClientWithPID:clientDescription:clientPriority:canStealFromClientsWithSamePriority:deviceSharingWithOtherClientsAllowed:clientType:deviceAvailabilityChangedHandler:", "i@:i@iBBi@?" },
		{ "BWFigCaptureDeviceVendor", "copyDeviceForClient:informClientWhenDeviceAvailableAgain:error:", "@@:iB^i" },
		{ "BWFigCaptureDeviceVendor", "copyStreamWithoutControlFromDevice:position:deviceType:error:", "@@:@ii^i" },
		{ "BWFigCaptureDeviceVendor", "takeBackDevice:forClient:informClientWhenDeviceAvailableAgain:prefersDeviceInvalidatedImmediately:", "v@:@iBB" },
		{ "BWFigCaptureDeviceVendor", "activeDefaultDeviceEquals:", "B@:@" },
		{ "BWFigCaptureDeviceVendor", "activeClientPriority", "i@:" },
	};
	enum { N = sizeof(T) / sizeof(T[0]) }; Method m[N]; pthread_t t;
	int e = write_level(0);       // after a crash of this process the LED may still be lit
	if (e) { note("idle: kernel without the torch (%d)", e); return; }
	if (access("/private/var/tmp/torch.off", F_OK) == 0) { note("idle: torch.off"); return; }
	for (int i = 0; i < N; i++) {
		bool meta = T[i].name[0] == '+'; Class c = objc_getClass(T[i].cls); SEL n = sel_registerName(T[i].name + meta);
		m[i] = meta ? class_getClassMethod(c, n) : class_getInstanceMethod(c, n);
		char s[64] = ""; int k = 0;
		for (const char *p = m[i] ? method_getTypeEncoding(m[i]) : ""; *p && k < 63; p++) if (*p < '0' || *p > '9') s[k++] = *p;
		if (strcmp(s, T[i].types)) { note("idle: %.60s not known (%s)", T[i].name, s); return; }
	}
	handler = class_getInstanceVariable(objc_getClass("FigCaptureThermalMonitor"), "_thermalHandler");
	uintptr_t b = (uintptr_t)dlsym(RTLD_DEFAULT, "FigFlashlightCreate"), j = (uintptr_t)dlsym(RTLD_DEFAULT, "FigFlashlightGetTypeID");
	if (!b || !j || b - j != CREATE - TYPEID) { note("idle: another CMCapture"); return; }
	slide = b - CREATE; our_vendor = [BergamotaVendor new];
	if (!handler || pthread_create(&t, NULL, watch, NULL)) { note("idle: cannot watch the LED"); return; }
	pthread_detach(t);
	for (int i = 0; i < N; i++) if (T[i].ours) *T[i].apple = (void *)method_getImplementation(m[i]);
	for (int i = 0; i < N; i++) if (T[i].ours) method_setImplementation(m[i], (IMP)T[i].ours);
	note("ready");
}
