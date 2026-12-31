// torch-test.m: torch.m itself, together with the kernel driver's own text (torch-driver.inc, taken from patch 1194 by torch-test.sh) over a fake PMIC, and with FigFlashlight as read from CMCapture 18.7.8 (addresses at each function).
// Everything runs in real threads, 200 times faster. WRONG = a broken promise. Argument: which start to try (torch-test.sh).
#include "torch.m"
#undef usleep
#undef access
#include <stdio.h>
#define SPEED 200
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "WRONG %d: %s\n", __LINE__, #x); _exit(1); } } while (0)
void *_NSConcreteStackBlock[32], *_NSConcreteGlobalBlock[32];
_Atomic int alive;
static uint64_t clock_ns(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (t.tv_sec * 1000000000ull + t.tv_nsec) * SPEED; }
void test_sleep(uint64_t us) { usleep(us / SPEED + 1); }
@implementation NSObject
+ (void)initialize {}
+ (Class)class { return self; }
+ (id)new { NSObject *o = class_createInstance(self, 0); o->n = 1; alive++; return o; }
- (id)retain { CHECK(n > 0); n++; return self; }
- (void)release { int k = --n; CHECK(k >= 0); if (!k) [self dealloc]; }
- (void)dealloc { alive--; isa = Nil; }         // never given back: a later use trips over it
@end
@interface Text : NSObject { @public const char *t; float f; } @end
@implementation Text
- (const char *)UTF8String { return t; }
- (float)floatValue { return f; }
@end
static id text(const char *s, float f) { Text *t = [Text new]; t->t = s; t->f = f; return t; }

// ---- the kernel: driver text as in the image, a PMIC that only stores registers, its hardware timer left out
typedef int wait_result_t; typedef pthread_t thread_t;
#define KERN_SUCCESS 0
#define NSEC_PER_MSEC 1000000u
#define current_thread() pthread_self()
static uint8_t reg[256] = { [4] = 0x18, [5] = 3 }, alarm_[256] = { [4] = 9, [5] = 9, [8] = 0x80 }, bt[2] = { (35 + 273) * 4 & 255, (35 + 273) * 4 >> 8 };
static void delay(int d) { (void)d; } static void IOSleep(unsigned ms) { test_sleep(ms * 1000ull); }
static uint64_t mach_absolute_time(void) { return clock_ns(); } static void clock_interval_to_deadline(uint32_t i, uint32_t s, uint64_t *r) { *r = clock_ns() + (uint64_t)i * s; }
static int get_system_inshutdown(void) { return 0; } static int bergamota_spmi_init(void) { return 0; }
static int bergamota_spmi_read(unsigned sid, unsigned a, uint8_t *o) { *o = sid == 3 ? reg[a & 255] : a >> 8 == 0x24 ? alarm_[a & 255] : bt[a & 1]; return 0; }
static bool sp_torch_ok(unsigned addr, uint8_t v);
static int bergamota_spmi_write(unsigned sid, unsigned a, const uint8_t *d, unsigned n) { (void)n; if (sid != 3 || !sp_torch_ok(a, *d)) return -1; reg[a & 255] = *d; return 0; }
struct start_k { void (*f)(void *, wait_result_t); }; static void *k_thread(void *x) { struct start_k k = *(struct start_k *)x; free(x); k.f(NULL, 0); return NULL; }
static int kernel_thread_start(void (*f)(void *, wait_result_t), void *a, thread_t *t) { (void)a; struct start_k *k = malloc(sizeof(*k)); k->f = f; return pthread_create(t, NULL, k_thread, k); }
static void thread_deallocate(thread_t t) { pthread_detach(t); } static void thread_terminate(thread_t t) { (void)t; }
#define printf(...) ((void)0)
static bool sp_atomic;
#include "torch-driver.inc"
#undef printf
static bool is_lit(void) { return (reg[0x46] & 0x80) && (reg[0x4c] & 3) == 3; }
static int no_kernel, off_file, sb = 400, extra;
int sysctlbyname(const char *n, void *o, size_t *on, void *v, size_t vn) {
	CHECK(!strcmp(n, "kern.bergamota_torch"));
	if (no_kernel) { errno = ENOENT; return -1; }
	if (o) { CHECK(*on == 4); *(int *)o = tor_broken ? -1 : tor_level; }
	if (v) { CHECK(vn == 4); int e = tor_want(*(int *)v); if (e) { errno = e; return -1; } }
	return 0;
}
int test_access(const char *p) { CHECK(!strcmp(p, "/private/var/tmp/torch.off")); return off_file ? 0 : -1; }
int proc_listallpids(void *b, int n) { CHECK(n >= 12); int *p = b; p[0] = 1; p[1] = 300; if (!sb) return 2; p[2] = sb; return 3; }
int proc_name(int p, void *b, uint32_t n) { const char *s = p == 1 ? "launchd" : p == 300 ? "cameracaptured" : p == sb ? "SpringBoard" : NULL; if (!s) return 0; strncpy(b, s, n); return (int)strlen(s); }

// ---- Apple's classes: what the hooks sit on. The originals remember their arguments
static id apple_vendor; static int asked, priority;    // Apple's vendor: nil as on this phone, until the test gives one
@interface FigCaptureThermalMonitor : NSObject { @public void (^_thermalHandler)(id); float _m; } @end
@implementation FigCaptureThermalMonitor
- (float)maxTorchLevel { return _m; }
@end
@interface BWFigCaptureDeviceVendor : NSObject
+ (id)sharedCaptureDeviceVendor;
@end
#define NEVER CHECK(!"Apple's vendor was asked")
@implementation BWFigCaptureDeviceVendor
+ (id)sharedCaptureDeviceVendor { asked++; return apple_vendor; }
- (int)registerClientWithPID:(int)p clientDescription:(id)k clientPriority:(int)r canStealFromClientsWithSamePriority:(bool)c deviceSharingWithOtherClientsAllowed:(bool)b clientType:(int)j deviceAvailabilityChangedHandler:(void (^)(id))h { NEVER; return 0; }
- (id)copyDeviceForClient:(int)k informClientWhenDeviceAvailableAgain:(bool)i error:(int *)e { NEVER; return nil; }
- (id)copyStreamWithoutControlFromDevice:(id)d position:(int)p deviceType:(int)t error:(int *)e { NEVER; return nil; }
- (void)takeBackDevice:(id)d forClient:(int)k informClientWhenDeviceAvailableAgain:(bool)i prefersDeviceInvalidatedImmediately:(bool)s { NEVER; }
#ifdef OTHER_TYPES
- (int)activeDefaultDeviceEquals:(id)d { return 0; }
#else
- (bool)activeDefaultDeviceEquals:(id)d { NEVER; return false; }
#endif
- (int)activeClientPriority { return 9; }
@end
#define vendor ((BWFigCaptureDeviceVendor *)[BWFigCaptureDeviceVendor sharedCaptureDeviceVendor])
#define TORCH_CODE __attribute__((noinline, section("torchcode")))         // the code that stands for FigFlashlight's own addresses
extern char __start_torchcode[], __stop_torchcode[]; static int other_cm;
void *test_dlsym(const char *n) { return !strcmp(n, "FigFlashlightCreate") ? __start_torchcode : __start_torchcode - (CREATE - TYPEID) + other_cm; }

// ---- FigFlashlight. button/hot = what its notifications told SpringBoard: overheated YES makes SBUIFlashlightController switch off (SpringBoardUI+0x5f78)
struct torch { pthread_mutex_t k; float level; id dev, stream; int client; FigCaptureThermalMonitor *mon; float button; bool hot; int relit; struct { void *isa; int f, r; void (*invoke)(void *, id); void *d; struct torch *s; } block; };
static id LEVEL, WIDTH, ZERO, DESC;
TORCH_CODE static int fl_light(struct torch *s) {      // +0x1c68e4
	int e = 0; [s->dev release]; [s->stream release];
	s->client = [vendor registerClientWithPID:0 clientDescription:DESC clientPriority:3 canStealFromClientsWithSamePriority:true deviceSharingWithOtherClientsAllowed:false clientType:1 deviceAvailabilityChangedHandler:nil];
	s->dev = [vendor copyDeviceForClient:s->client informClientWhenDeviceAvailableAgain:false error:&e]; if (e) return e; if (!s->dev) return -12782;
	s->stream = [vendor copyStreamWithoutControlFromDevice:s->dev position:1 deviceType:2 error:&e]; CHECK(!e && s->dev);
	CHECK(![(BergamotaTorch *)s->stream supportedProperties]); return [(BergamotaTorch *)s->stream setProperty:WIDTH value:ZERO];
}
static int fl_set(struct torch *s, float t) {         // +0x1c6ae0
	id v = text("", t); int e = s->stream ? [(BergamotaTorch *)s->stream setProperty:LEVEL value:v] : 0; [v release];
	if (!e) { s->level = t; s->button = t; } return e;
}
TORCH_CODE static void fl_off(struct torch *s, bool tell) {   // +0x13b900
	id d = s->dev; s->dev = nil;
	if (d) { if (s->level > 0 && s->stream) [(BergamotaTorch *)s->stream setProperty:LEVEL value:ZERO]; [vendor takeBackDevice:d forClient:s->client informClientWhenDeviceAvailableAgain:false prefersDeviceInvalidatedImmediately:false]; [d release]; }
	[s->stream release]; s->stream = nil; if (s->level > 0) { s->level = 0; if (tell) s->button = 0; }
}
TORCH_CODE static bool available(struct torch *s) { return [vendor activeDefaultDeviceEquals:s->dev]; }     // +0x1c64dc
TORCH_CODE static void listener(struct torch *s) { pthread_mutex_lock(&s->k); priority = [vendor activeClientPriority]; if (![vendor activeDefaultDeviceEquals:s->dev]) fl_off(s, true); pthread_mutex_unlock(&s->k); }     // +0x6c500, when a camera comes or goes
static int level(struct torch *s, float t) {         // +0x1c6598
	int e = 0; pthread_mutex_lock(&s->k); float m = [s->mon maxTorchLevel]; if (t > 1) t = m;
	if (t > m) e = -16530; else { if (t > 0 && !s->stream) e = fl_light(s); if (!e && t != s->level) e = fl_set(s, t); }
	pthread_mutex_unlock(&s->k); return e;
}
static void power_off(struct torch *s) { pthread_mutex_lock(&s->k); if (s->level <= 0) fl_off(s, true); pthread_mutex_unlock(&s->k); }          // +0x13b8ac
static void block(void *b, id mon) {     // +0x1c5fe8
	struct torch *s = ((__typeof__(&s->block))b)->s; float m = [(FigCaptureThermalMonitor *)mon maxTorchLevel];
	pthread_mutex_lock(&s->k); if (s->level > m) CHECK(fl_set(s, m) == 0); if (m == 0) fl_off(s, false); s->hot = m < 1; if (s->hot) s->button = 0; pthread_mutex_unlock(&s->k);
}
static struct torch *torch(void) {    // +0x1c5aec
	struct torch *s = calloc(1, sizeof(*s)); pthread_mutex_init(&s->k, NULL); s->mon = [FigCaptureThermalMonitor new]; s->mon->_m = 1; s->block.isa = _NSConcreteStackBlock; s->block.invoke = block; s->block.s = s; s->mon->_thermalHandler = (id)&s->block; return s;
}
static float button(struct torch *s) { pthread_mutex_lock(&s->k); float t = s->button; CHECK(!s->hot || t == 0); pthread_mutex_unlock(&s->k); return t; }
static void rest(double seconds) { test_sleep((uint64_t)(seconds * 1e6)); }
static bool until(bool (*f)(struct torch *), struct torch *s, double seconds) { uint64_t a = clock_ns(); while (!f(s)) { if (clock_ns() - a > seconds * 1e9) return false; usleep(200); } return true; }
static bool dark(struct torch *s) { return !is_lit() && button(s) == 0 && !s->hot; } static bool bright(struct torch *s) { return is_lit() && button(s) > 0; }
#define WAIT 40       // generous: a busy laptop at 200 times the speed

static struct torch *A, *B; static _Atomic bool stop;
static void *random_use(void *x) {
	unsigned r = (unsigned)(uintptr_t)x; while (!stop) { struct torch *s = rand_r(&r) & 1 ? A : B; int k = rand_r(&r) % 8; if (k < 4) (void)level(s, (rand_r(&r) % 1000 + 1) / 1000.f); else if (k < 6) { level(s, 0); power_off(s); } else if (k == 6) __atomic_store_n(&tor_level, 0, __ATOMIC_SEQ_CST); else usleep(rand_r(&r) % 3000); } return NULL;
}
int main(int c, char **v) {
	const char *how = c > 1 ? v[1] : ""; sp_torch_ready = true; other_cm = !strcmp(how, "other-cm"); ranges[0] = (__typeof__(ranges[0])){ CREATE, CREATE + (__stop_torchcode - __start_torchcode) }; ranges[1] = ranges[2] = ranges[0];
	LEVEL = text("TorchLevel", 0); WIDTH = text("TorchBeamWidth", 0); ZERO = text("", 0); DESC = text("FigFlashlight", 0);
	no_kernel = !strcmp(how, "no-kernel"); off_file = !strcmp(how, "off");
	if (!no_kernel) { CHECK(!tor_want(500)); usleep(20000); CHECK(is_lit()); }           // cameracaptured died while lit
	[[BergamotaLimit new] release];      // GNU runtime only: replacing a method also lands in classes that never got a message
	start(); A = torch(); B = torch(); usleep(20000); CHECK(no_kernel || !is_lit());
	if (*how) { CHECK(!available(A) && level(A, 1) == -12782 && asked == 3 && !is_lit() && button(A) == 0); puts("PASS: idle, Apple's own answers untouched"); return 0; }
	int first = alive; CHECK(available(A));
	// on, brighter, dimmer, off; Apple's vendor hears nothing of it
	CHECK(!level(A, .5f)); CHECK(tor_level == 500 && button(A) == .5f && until(bright, A, WAIT)); CHECK(reg[0x43] == 2);
	CHECK(!level(A, 1)); CHECK(tor_level == 1000); rest(5); CHECK(is_lit() && reg[0x43] == 5 && reg[0x44] == 5); CHECK(!level(A, .0001f)); CHECK(tor_level == 1); rest(5); CHECK(is_lit() && reg[0x43] == 0);
	CHECK(available(A) && ![(BergamotaTorch *)A->dev invalidated]);
	CHECK(!level(A, 0)); CHECK(tor_level == 0 && until(dark, A, WAIT)); power_off(A); CHECK(!A->dev && alive == first); CHECK(!asked);
	pthread_mutex_lock(&A->k); CHECK(!fl_light(A)); pthread_mutex_unlock(&A->k); rest(5); CHECK(!is_lit()); power_off(A); CHECK(alive == first);      // warm-up alone lights nothing
	// anybody else (the camera), while the light is on: Apple's answer, first none, then a real vendor; FigFlashlight stays with ours, also when a camera comes
	CHECK(!level(A, 1) && until(bright, A, WAIT)); CHECK(!vendor && asked == 1); apple_vendor = [BWFigCaptureDeviceVendor new]; CHECK(vendor == apple_vendor && [vendor activeClientPriority] == 9 && asked == 3);
	listener(A); CHECK(priority == 0 && available(A) && asked == 3);
	rest(5); CHECK(bright(A) && tor_level == 1000);
	// the kernel's 300 s: the button goes off by itself and works again
	uint64_t t0 = clock_ns(); CHECK(until(dark, A, 400)); CHECK(clock_ns() - t0 > 200e9); CHECK(!A->dev && A->level == 0); CHECK(!level(A, .7f) && until(bright, A, WAIT));
	// heat while lit, and already hot when asked
	bt[0] = (48 + 273) * 4 & 255; bt[1] = (48 + 273) * 4 >> 8; CHECK(until(dark, A, WAIT)); CHECK(!level(A, 1)); CHECK(until(dark, A, WAIT)); CHECK(!A->dev); bt[0] = (35 + 273) * 4 & 255; bt[1] = (35 + 273) * 4 >> 8;
	// SpringBoard dies while lit; its number may already belong to somebody else
	CHECK(!level(A, 1) && until(bright, A, WAIT)); sb = 0; CHECK(until(dark, A, WAIT)); sb = 401; CHECK(!level(A, 1) && until(bright, A, WAIT)); rest(5); CHECK(bright(A));
	// the process list is closed to us: the light still works. iOS drops a lit flashlight (finalize, +0x1c632c): dark
	CHECK(!level(A, 0)); sb = 0; CHECK(!level(A, 1) && until(bright, A, WAIT)); rest(5); CHECK(bright(A)); sb = 401; pthread_mutex_lock(&A->k); fl_off(A, true); pthread_mutex_unlock(&A->k); CHECK(until(dark, A, WAIT) && tor_level == 0); CHECK(!level(A, 1) && until(bright, A, WAIT));
	// a second flashlight (FaceTime) takes the LED: the first button goes off, the light stays; the first one's late "off" must not touch it
	CHECK(!level(B, .3f)); uint64_t a = clock_ns(); while (button(A) != 0 || A->hot || A->dev) { CHECK(clock_ns() - a < WAIT * 1e9); usleep(200); } rest(5); CHECK(bright(B) && tor_level == 300); level(A, 0); power_off(A); CHECK(bright(B) && tor_level == 300); CHECK(!level(B, 0)); power_off(B); CHECK(until(dark, B, WAIT));
	// real heat, told by iOS itself
	CHECK(!level(A, 1) && until(bright, A, WAIT)); A->mon->_m = 0; A->mon->_thermalHandler(A->mon); CHECK(button(A) == 0 && A->hot && tor_level == 0); CHECK(level(A, 1) == -16530); A->mon->_m = 1; A->mon->_thermalHandler(A->mon); CHECK(!A->hot); CHECK(alive == first + 1);
	// everything at once, and the kernel ending the light at any moment: afterwards button and LED agree
	pthread_t p[4]; for (int i = 0; i < 4; i++) pthread_create(&p[i], NULL, random_use, (void *)(uintptr_t)(i + 1)); usleep(1500000); stop = true; for (int i = 0; i < 4; i++) pthread_join(p[i], NULL); rest(WAIT);
	CHECK((button(A) > 0) + (button(B) > 0) == (is_lit() ? 1 : 0)); CHECK(!A->hot && !B->hot); level(A, 0); power_off(A); level(B, 0); power_off(B); rest(WAIT); CHECK(!is_lit() && tor_level == 0); CHECK(alive == first + 1);
	// a fault locks the driver: button off, and it cannot be lit again
	CHECK(!level(A, 1) && until(bright, A, WAIT)); reg[8] = 4; CHECK(until(dark, A, WAIT)); reg[8] = 0; CHECK(level(A, 1) == -12780 && button(A) == 0 && !is_lit()); power_off(A); rest(5); CHECK(alive == first + 1);
	puts("PASS: on, brightness, off, other clients, 300 s, heat, SpringBoard gone, two flashlights, random, fault"); return 0;
}
