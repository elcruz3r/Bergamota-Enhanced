/* snapshot-wait-test.c: snapshot-wait.c, unchanged, over a tiny ObjC runtime, a GPU that needs time and a CPU cache holding old black. On Linux:
 * mkdir -p i/libkern && : > i/libkern/OSCacheControl.h && gcc -w -Ii snapshot-wait-test.c -lpthread && ./a.out */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
/* a = first member (texture, surface...), b = resolve; surface: drawn = in memory, stale = the cache still has the old black */
typedef struct obj { struct obj *a, *b; void *seen, *fresh; int drawn, stale, committed, refused, submitted, hold; } *id;
typedef const char *SEL; typedef void *IMP; typedef id Class; typedef struct m { IMP f; } *Method;
#define __unused __attribute__((unused))
#define OBJC_ASSOCIATION_ASSIGN 0
#define OBJC_ASSOCIATION_RETAIN 1
#define CLOCK_UPTIME_RAW 0
#undef CLOCK_REALTIME
#define CLOCK_REALTIME 0
static const char *utas = "com.apple.coreanimation.render-server";
#define pthread_getname_np(t, b, n) snprintf(b, n, "%s", utas)
#define libkern_OSCacheControl_h 1
static uint64_t jam; static uint64_t clock_gettime_nsec_np(int c) { return jam += 1000; }
static int kata, tunggu, bersih, muncul, macet, lengkap = 1; static char akhir[200];
static void say(const char *f, ...) { va_list v; va_start(v, f); vsnprintf(akhir, sizeof akhir, f, v); va_end(v); kata++; }
static const char *getprogname(void) { return "uji"; }	/* the constructor leaves other processes alone; main() starts the thread */
static SEL sel_registerName(const char *s) { return s; }
static void *objc_getAssociatedObject(id o, const void *k);
static void objc_setAssociatedObject(id o, const void *k, id v, int p);
static struct m m_pass, m_wait, m_lain; static struct obj kelas;
static Class objc_getClass(const char *n) { return muncul && !strcmp(n, "NBCommandBuffer") ? &kelas : NULL; }
static Method class_getInstanceMethod(Class c, SEL s) { return !strcmp(s, "waitUntilScheduled") ? &m_wait : !strcmp(s, "renderCommandEncoderWithDescriptor:") ? &m_pass : lengkap ? &m_lain : NULL; }
static IMP method_getImplementation(Method m) { return m->f; }
static IMP method_setImplementation(Method m, IMP f) { IMP o = m->f; m->f = f; return o; }
static int gpu(void *h, uint64_t ms) { id cb = h; if (!cb->submitted || ms != 1000) { puts("FAILED: not submitted to the GPU"); exit(3); } tunggu++; if (macet) return 1; if (cb->a) cb->a->drawn = 1; return 0; }
static void sys_dcache_flush(void *p, size_t n) { id sf = p; if (n != 11) exit(4); bersih++; if (sf->drawn) sf->stale = 0; }
#define dlsym(h, s) ((void *)(strcmp(s, "nmb_command_buffer_wait") ? NULL : gpu))
static id objc_msgSend(id o, SEL s, ...)
{
	if (!strcmp(s, "colorAttachments") || !strcmp(s, "objectAtIndexedSubscript:") || !strcmp(s, "texture") || !strcmp(s, "iosurface")) return o->a;
	if (!strcmp(s, "resolveTexture")) return o->b;
	if (!strcmp(s, "baseAddress") || !strcmp(s, "handle")) return o;
	if (!strcmp(s, "width") || !strcmp(s, "height")) return (id)7;
	if (!strcmp(s, "allocationSize")) return (id)11;
	if (!strcmp(s, "committed")) return (id)(uintptr_t)o->committed;
	if (!strcmp(s, "failedLocally")) return (id)(uintptr_t)o->refused;
	if (!strcmp(s, "chlSettle")) { o->submitted = 1; return 0; }
	printf("FAILED: unknown message %s\n", s); exit(1);
}
#include "snapshot-wait.c"
static void *objc_getAssociatedObject(id o, const void *k) { return k == &pr_seen ? o->seen : o->fresh; }
static void objc_setAssociatedObject(id o, const void *k, id v, int p) { if (k == &pr_seen) o->seen = v; else { if (p == OBJC_ASSOCIATION_RETAIN) v->hold++; o->fresh = v; } }
static id buat(id self, SEL s, id d) { return d; }
static void asli(id self, SEL s) { }		/* crimson-bb-nowait: returns at once */
static id O(id a, id b) { id o = calloc(1, sizeof *o); o->a = a; o->b = b; return o; }
static id W(void) { id o = O(0, 0); o->stale = 1; return o; }
static id D(id sf, int lewat_resolve) { id t = O(sf, 0); return O(O(O(lewat_resolve ? O(0, 0) : t, lewat_resolve ? t : 0), 0), 0); }
/* one QuartzCore submit of `passes` passes into sf; does the CPU read the finished picture when it returns? */
static int kirim(id sf, int passes, int resolve)
{
	id cb = O(sf, 0);
	if (sf) { sf->drawn = 0; sf->stale = 1; }
	for (int i = 0; i < passes; i++) { id d = D(sf, resolve); if (((id (*)(id, SEL, id))m_pass.f)(cb, "p", d) != d) exit(2); }
	cb->committed = 1; ((void (*)(id, SEL))m_wait.f)(cb, "w");
	return sf && sf->drawn && !sf->stale;
}
#define CEK(c) do { if (!(c)) { printf("FAILED line %d: %s\n", __LINE__, #c); return 1; } n++; } while (0)
static void nyala(void) { pthread_t t; pthread_create(&t, 0, pr_thread, 0); usleep(250000); if (m_wait.f != (IMP)asli) exit(5); muncul = 1; pthread_join(t, 0); }
int main(void)
{
	int n = 0; m_pass.f = (IMP)buat; m_wait.f = (IMP)asli;
	CEK(!kirim(W(), 3, 0));						/* before the fix: black */
	lengkap = 0; nyala(); CEK(m_wait.f == (IMP)asli && m_pass.f == (IMP)buat && strstr(akhir, "as before")); lengkap = 1; muncul = 0;	/* another Crimson: left alone */
	nyala(); CEK(!strcmp(akhir, "bergamota-snapshot: on\n"));
	CEK(kirim(W(), 3, 0)); CEK(kirim(W(), 40, 0)); CEK(kirim(W(), 1, 1));	/* snapshots: small, heavy, through a resolve */
	utas = "com.apple.coreanimation.display.primary";
	id layar[3] = { W(), W(), W() }; int t0 = tunggu, bingkai = 0; for (int i = 0; i < 6000; i++) bingkai += kirim(layar[i % 3], 4, 0);
	CEK(bingkai == 0 && tunggu == t0 && strstr(akhir, "7x7 0 us display, no wait"));	/* 100 s of screen: no frame waits */
	utas = "com.apple.coreanimation.render-server"; CEK(!kirim(layar[0], 4, 0)); CEK(kirim(W(), 5, 0)); CEK(strstr(akhir, "us waited [com.apple.coreanimation.render-server]"));		/* a snapshot between two frames */
	t0 = tunggu; int b0 = bersih; CEK(!kirim(0, 4, 0)); CEK(tunggu == t0 && bersih == b0);	/* no surface at all */
	id cb = O(0, 0), sf = W(); ((id (*)(id, SEL, id))m_pass.f)(cb, "p", D(sf, 0)); ((void (*)(id, SEL))m_wait.f)(cb, "w"); CEK(tunggu == t0 && sf->hold == 1);	/* not committed */
	cb->committed = cb->refused = 1; ((void (*)(id, SEL))m_wait.f)(cb, "w"); CEK(tunggu == t0 && strstr(akhir, "refused"));
	macet = 1; CEK(!kirim(W(), 2, 0)); CEK(strstr(akhir, "NOT DONE")); macet = 0;	/* a lost GPU: goes on after the limit */
	int k0 = kata; for (int i = 0; i < 1000; i++) CEK(kirim(W(), 2, 0)); CEK(kata - k0 < 420);
	printf("ok (%d checks)\n", n); return 0;
}
