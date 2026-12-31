/*
 * bergamota-bridge.c: bergamota-sensorbridge.dylib for backboardd = upstream's sensorbridge.c (sensors to HID events, rotation) unchanged, plus the
 * brightness slider. CoreBrightness finds no Apple panel here, so what backboardd sets on its BrightnessSystem goes nowhere; its two methods
 * are wrapped: "DisplayBrightness" also goes to kern.bergamota_bl (boot-arg bergamotabl=1). Same idea as HakiOS's inject_brightness.c.
 * Off: no boot-arg, or the file /private/var/tmp/bergamota-bl.off. Automatic brightness only with the file bergamota-bl.auto (untuned curve),
 * and only while iOS's own Auto-Brightness switch is on (mg-ambient-light.py makes iOS show it). Test: bergamota-bridge-test.c.
 * snapshot-wait.c, included at the end, is a separate fix for app snapshots.
 */
#include "sensorbridge.c"

#define BL_SYSCTL "kern.bergamota_bl"

static uintptr_t (*bl_set0)(id, SEL, CFTypeRef, CFTypeRef);
static CFTypeRef (*bl_copy0)(id, SEL, CFTypeRef);
static pthread_mutex_t bl_lock = PTHREAD_MUTEX_INITIALIZER;
static struct rb_policy bl_policy;
static bool bl_auto, bl_auto_ok;
static id bl_self;                                       /* backboardd's BrightnessSystem, once seen */
static double bl_now = -1;                              /* slider position shown, 0..1 */

static bool
bl_write(double s)
{
	int v = (int)(s * 1000 + .5);
	return sysctlbyname(BL_SYSCTL, NULL, NULL, &v, sizeof(v)) == 0;
}

static double bl_nits(double s) { return 2 + 418 * pow(s, 2.2); }       /* nominal, as brightness_policy.h */
static double bl_position(int level) { return level > 40 ? fmin(1, sqrt((level - 40) / 4055.)) : 0; }    /* kernel: 40 + 4055 s^2 */
static double bl_slider(double n) { return pow(fmax(0, fmin(1, (n - 2) / 418)), 1 / 2.2); }

static void
bl_seen(id self)
{
	pthread_mutex_lock(&bl_lock);
	if (bl_self == NULL && self != NULL) {
		bl_self = (id)CFRetain((CFTypeRef)self);
	}
	pthread_mutex_unlock(&bl_lock);
}

/* The level in a DisplayBrightness value: a number, or {Brightness, Commit} as backboardd sends it; -1 if neither. */
static double
bl_level(CFTypeRef v)
{
	double d = -1;
	if (v != NULL && CFGetTypeID(v) == CFDictionaryGetTypeID()) {
		v = CFDictionaryGetValue(v, CFSTR("Brightness"));
	}
	if (v == NULL || CFGetTypeID(v) != CFNumberGetTypeID() || !CFNumberGetValue(v, kCFNumberDoubleType, &d) || !(d >= 0)) {
		return -1;
	}
	return d > 1 ? 1 : d;
}

static uintptr_t
bl_set(id self, SEL sel, CFTypeRef value, CFTypeRef key)
{
	static int told;
	bl_seen(self);
	if (key != NULL && CFGetTypeID(key) == CFStringGetTypeID()) {
		double s = CFEqual(key, CFSTR("DisplayBrightness")) || CFEqual(key, CFSTR("DisplayInitialBrightness")) ? bl_level(value) : -1;
		if (s >= 0) {
			double lux;
			pthread_mutex_lock(&lock);
			lux = automatic_sample_at ? automatic_lux : -1;
			pthread_mutex_unlock(&lock);
			pthread_mutex_lock(&bl_lock);
			bool ok = bl_write(s);
			bl_now = s;
			if (bl_auto && lux >= 0) {
				rb_manual(&bl_policy, micros(mach_absolute_time()) / 1e6, lux, bl_nits(s));
			}
			pthread_mutex_unlock(&bl_lock);
			if (told < 8 || !ok) {
				told++;
				if (told < 40) {
					say("bergamota-bl: slider %.3f%s\n", s, ok ? "" : " REFUSED by the kernel");
				}
			}
		} else if (bl_auto_ok && value != NULL && CFEqual(key, CFSTR("DisplayBrightnessAuto"))) {
			int on = 0;
			if (CFGetTypeID(value) == CFBooleanGetTypeID()) {
				on = CFBooleanGetValue(value);
			} else if (CFGetTypeID(value) == CFNumberGetTypeID()) {
				CFNumberGetValue(value, kCFNumberIntType, &on);
			}
			pthread_mutex_lock(&bl_lock);
			bl_auto = on != 0;
			pthread_mutex_unlock(&bl_lock);
			say("bergamota-bl: automatic %d\n", on);
		}
	}
	return bl_set0(self, sel, value, key);
}

static CFTypeRef
bl_copy(id self, SEL sel, CFTypeRef key)
{
	bl_seen(self);
	if (key != NULL && CFGetTypeID(key) == CFStringGetTypeID() && (CFEqual(key, CFSTR("CBBrightnessControlAvailable")) ||
	    (bl_auto_ok && CFEqual(key, CFSTR("CBAutoBrightnessAvailable"))))) {
		return CFRetain(kCFBooleanTrue);
	}
	return bl_copy0(self, sel, key);
}

/* The light sensor reports on change only, so the last lux stays valid however old it is. */
static void *
bl_auto_thread(__unused void *arg)
{
	pthread_setname_np("bergamota brightness");
	for (int shown = -1, tick = 0;; tick++) {
		usleep(100000);
		if (tick % 10 == 0) {
			/* what iOS itself holds: the setting survives a restart without anybody moving the switch. Asked without our lock. */
			pthread_mutex_lock(&bl_lock);
			id system = bl_self;
			pthread_mutex_unlock(&bl_lock);
			CFTypeRef v = system ? bl_copy0(system, sel_registerName("copyPropertyForKey:"), CFSTR("DisplayBrightnessAuto")) : NULL;
			int on = -1, level = 0;
			size_t size = sizeof(level);
			if (v != NULL && CFGetTypeID(v) == CFBooleanGetTypeID()) {
				on = CFBooleanGetValue(v);
			} else if (v != NULL && CFGetTypeID(v) == CFNumberGetTypeID()) {
				CFNumberGetValue(v, kCFNumberIntType, &on);
			}
			if (v != NULL) {
				CFRelease(v);
			}
			pthread_mutex_lock(&bl_lock);
			if (on >= 0 && (on != 0) != bl_auto) {
				bl_auto = on != 0;
				say("bergamota-bl: automatic %d (iOS's setting)\n", on);
			}
			if (bl_now < 0 && sysctlbyname(BL_SYSCTL, &level, &size, NULL, 0) == 0) {
				bl_now = bl_position(level);
			}
			pthread_mutex_unlock(&bl_lock);
		}
		pthread_mutex_lock(&lock);
		double lux = automatic_sample_at ? automatic_lux : -1;
		pthread_mutex_unlock(&lock);
		pthread_mutex_lock(&bl_lock);
		if (bl_auto && lux >= 0 && bl_now >= 0) {
			if (bl_policy.target == 0) {
				rb_wake(&bl_policy, micros(mach_absolute_time()) / 1e6, bl_nits(bl_now));
			}
			double to = bl_slider(rb_observe(&bl_policy, micros(mach_absolute_time()) / 1e6, lux));
			bl_now += (to - bl_now) * .1;
			int v = (int)(bl_now * 1000 + .5);
			if (abs(v - shown) >= 3 && bl_write(bl_now)) {
				static uint64_t said;
				uint64_t t = micros(mach_absolute_time());
				shown = v;
				if (t - said > 5000000) {
					said = t;
					say("bergamota-bl: %.0f lux -> slider %.3f, going to %.3f\n", lux, bl_now, to);
				}
			}
		}
		pthread_mutex_unlock(&bl_lock);
	}
	return NULL;
}

__attribute__((constructor)) static void
bl_init(void)
{
	int level = 0;
	size_t size = sizeof(level);
	pthread_t thread;

	if (strcmp(getprogname(), "backboardd") != 0 || access("/private/var/tmp/bergamota-bl.off", F_OK) == 0 ||
	    sysctlbyname(BL_SYSCTL, &level, &size, NULL, 0) != 0) {
		return;
	}
	mach_timebase_info(&timebase);
	Class cls = objc_getClass("BrightnessSystem");
	Method set = cls ? class_getInstanceMethod(cls, sel_registerName("setProperty:forKey:")) : NULL;
	Method copy = cls ? class_getInstanceMethod(cls, sel_registerName("copyPropertyForKey:")) : NULL;
	if (set == NULL || copy == NULL || method_getNumberOfArguments(set) != 4 || method_getNumberOfArguments(copy) != 3) {
		say("bergamota-bl: BrightnessSystem not as expected (%p %p %p): left alone\n", (void *)cls, (void *)set, (void *)copy);
		return;
	}
	bl_auto_ok = access("/private/var/tmp/bergamota-bl.auto", F_OK) == 0;
	bl_set0 = (uintptr_t (*)(id, SEL, CFTypeRef, CFTypeRef))method_getImplementation(set);
	bl_copy0 = (CFTypeRef (*)(id, SEL, CFTypeRef))method_getImplementation(copy);
	method_setImplementation(set, (IMP)bl_set);
	method_setImplementation(copy, (IMP)bl_copy);
	say("bergamota-bl: ready, WLED level %d, automatic %s\n", level, bl_auto_ok ? "available" : "off");
	if (bl_auto_ok && pthread_create(&thread, NULL, bl_auto_thread, NULL) == 0) {
		pthread_detach(thread);
	}
}

/*
 * backboardd makes no wrapper for a proximity service whose "Placement" does not read 1 at that moment (0x100062410), and bs_map: then puts
 * NSNull in its list, which gets every BKHIDUISensorConfiguring message: -[NSNull applyUIMode:], SIGABRT (0x1000047c8). Let NSNull ignore them.
 */
static uintptr_t
null_ignore(__unused id self, SEL sel)
{
	static int told;
	if (told++ < 4) {
		say("bergamota-null: a sensor without a wrapper got %s\n", sel_getName(sel));
	}
	return 0;
}

__attribute__((constructor)) static void
null_init(void)
{
	static const char *names[][2] = { { "applyUIMode:", "v@:@" }, { "updateCharacteristics:", "v@:@" }, { "resetCalibration", "v@:" },
	    { "proximityDidUnoccludeAfterScreenWake", "v@:" }, { "supportsProximityLPAEventTransitions", "B@:" }, { "service", "@@:" } };
	Class cls = objc_getClass("NSNull");
	int n = 0;

	if (strcmp(getprogname(), "backboardd") != 0 || cls == NULL) {
		return;
	}
	for (unsigned i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
		n += class_addMethod(cls, sel_registerName(names[i][0]), (IMP)null_ignore, names[i][1]);
	}
	say("bergamota-null: %d of 6 methods added\n", n);
}

#include "snapshot-wait.c"
