/*
 * snapshot-wait.c, included by bergamota-bridge.c, in backboardd: an app's snapshot is drawn into a new IOSurface and turned into a JPEG by the
 * CPU as soon as QuartzCore's submit returns. QuartzCore only waits until the drawing is scheduled, which on Apple's GPU is enough; here the
 * switch file /private/var/tmp/crimson-bb-nowait makes even that wait empty, so the JPEG held what the GPU had drawn by then: black bands while an
 * app opens. Crimson also leaves the CPU cache alone in backboardd after the GPU wrote.
 * The first passes into a surface therefore wait for the GPU and clean the cache, except on QuartzCore's display thread: what that draws is
 * shown by the kernel's swap, which waits by itself. Each wait is logged with its time. The GPU only, never waitUntilCompleted: that also waits
 * for completion handlers, which may need this very thread. Needs a libcrimson that exports nmb_command_buffer_wait; with another one it does
 * nothing. Test: snapshot-wait-test.c.
 */
#include <dlfcn.h>
#include <libkern/OSCacheControl.h>

enum { PR_NEW = 8 /* passes */, PR_LOG = 400 /* lines */, PR_MS = 1000 /* a lost GPU must not stop the display */ };
static id (*pr_pass0)(id, SEL, id);
static void (*pr_wait0)(id, SEL);
static int (*pr_gpu)(void *, uint64_t);	/* nmb_command_buffer_wait: 0 = done */
static char pr_seen, pr_new;		/* their addresses are the keys */

static id pr_get(id o, const char *sel) { return o ? ((id (*)(id, SEL))objc_msgSend)(o, sel_registerName(sel)) : NULL; }
static bool pr_is(id o, const char *sel) { return ((bool (*)(id, SEL))objc_msgSend)(o, sel_registerName(sel)); }

static void
pr_clean(id sf)
{
	void *base = pr_get(sf, "baseAddress");
	if (base != NULL) {
		sys_dcache_flush(base, (size_t)pr_get(sf, "allocationSize"));
	}
}

static bool
pr_display(char name[64])
{
	name[0] = 0;
	pthread_getname_np(pthread_self(), name, 64);
	return strncmp(name, "com.apple.coreanimation.display", 31) == 0;
}

static void
pr_say(id sf, const char *name, int us, const char *what)
{
	static _Atomic unsigned count;
	unsigned n = ++count;
	if (n <= PR_LOG || n % 50 == 0) {
		say("bergamota-snapshot: #%u %.3f %zux%zu %d us %s [%s]\n", n, clock_gettime_nsec_np(CLOCK_REALTIME) / 1e9, (size_t)pr_get(sf, "width"),
		    (size_t)pr_get(sf, "height"), us, what, name);
	}
}

static id
pr_pass(id self, SEL sel, id d)
{
	id a = pr_get(d, "colorAttachments");
	a = a ? ((id (*)(id, SEL, unsigned long))objc_msgSend)(a, sel_registerName("objectAtIndexedSubscript:"), 0) : NULL;
	id t = pr_get(a, "resolveTexture");
	id sf = pr_get(t ? t : pr_get(a, "texture"), "iosurface");
	uintptr_t n = sf ? (uintptr_t)objc_getAssociatedObject(sf, &pr_seen) : PR_NEW;

	char name[64];
	if (n < PR_NEW && pr_display(name)) {	/* a surface of the screen: never looked at again */
		objc_setAssociatedObject(sf, &pr_seen, (id)PR_NEW, OBJC_ASSOCIATION_ASSIGN);
		pr_say(sf, name, 0, "display, no wait");
	} else if (n < PR_NEW) {
		objc_setAssociatedObject(sf, &pr_seen, (id)(n + 1), OBJC_ASSOCIATION_ASSIGN);
		/* kept by the buffer: Crimson drops its surfaces at completion. shortcut: one surface a buffer, the last; a list if one draws several */
		objc_setAssociatedObject(self, &pr_new, sf, OBJC_ASSOCIATION_RETAIN);
	}
	return pr_pass0(self, sel, d);
}

static void
pr_wait(id self, SEL sel)
{
	id sf = objc_getAssociatedObject(self, &pr_new);
	char name[64];

	pr_wait0(self, sel);
	if (sf == NULL || !pr_is(self, "committed")) {
		return;
	}
	uint64_t t = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
	pr_get(self, "chlSettle");		/* the worker has submitted it */
	int r = pr_is(self, "failedLocally") ? -1 : pr_gpu(pr_get(self, "handle"), PR_MS);
	pr_clean(sf);
	pr_display(name);
	pr_say(sf, name, (int)((clock_gettime_nsec_np(CLOCK_UPTIME_RAW) - t) / 1000), r == 0 ? "waited" : r == 1 ? "NOT DONE" : "refused");
}

/* libcrimson is loaded by another library, before or after this one */
static void *
pr_thread(__unused void *arg)
{
	Class cls = NULL;

	for (int i = 0; i < 600 && (cls = objc_getClass("NBCommandBuffer")) == NULL; i++) {
		usleep(100000);
	}
	Method pass = cls ? class_getInstanceMethod(cls, sel_registerName("renderCommandEncoderWithDescriptor:")) : NULL;
	Method wait = cls ? class_getInstanceMethod(cls, sel_registerName("waitUntilScheduled")) : NULL;
	bool rest = cls && class_getInstanceMethod(cls, sel_registerName("chlSettle")) && class_getInstanceMethod(cls, sel_registerName("handle")) &&
	    class_getInstanceMethod(cls, sel_registerName("failedLocally")) && class_getInstanceMethod(cls, sel_registerName("committed"));
	pr_gpu = (int (*)(void *, uint64_t))dlsym(RTLD_DEFAULT, "nmb_command_buffer_wait");
	bool ok = pass != NULL && wait != NULL && rest && pr_gpu != NULL;
	if (ok) {
		pr_pass0 = (id (*)(id, SEL, id))method_getImplementation(pass);
		pr_wait0 = (void (*)(id, SEL))method_getImplementation(wait);
		method_setImplementation(wait, (IMP)pr_wait);
		method_setImplementation(pass, (IMP)pr_pass);
	}
	say("bergamota-snapshot: %s\n", ok ? "on" : "Crimson not as expected, snapshots as before");
	return NULL;
}

__attribute__((constructor)) static void
pr_init(void)
{
	pthread_t thread;

	if (strcmp(getprogname(), "backboardd") == 0 && pthread_create(&thread, NULL, pr_thread, NULL) == 0) {
		pthread_detach(thread);
	}
}
