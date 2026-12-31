// torch-test.h: what torch.m needs from iOS, for a PC (GNU Objective-C runtime): a counted root class, libproc, sysctl. The kernel side is the real driver text in torch-test.m.
#pragma once
#include <objc/runtime.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <sys/types.h>
#define constructor used        // torch-test.m calls start() itself
#define usleep(us) test_sleep(us)
#define access(p, m) test_access(p)
#define dlsym(h, n) test_dlsym(n)
#undef RTLD_DEFAULT
#define RTLD_DEFAULT 0
extern _Atomic int alive;       // objects alive
void test_sleep(uint64_t us);    // SPEED times faster than the clock
int test_access(const char *p);
void *test_dlsym(const char *n);
int sysctlbyname(const char *n, void *o, size_t *on, void *v, size_t vn);
int proc_listallpids(void *b, int n);
int proc_name(int p, void *b, uint32_t n);
static inline void *objc_autoreleasePoolPush(void) { return NULL; }
static inline void objc_autoreleasePoolPop(void *p) { (void)p; }
__attribute__((objc_root_class)) @interface NSObject { Class isa; _Atomic int n; }
+ (id)new;
+ (Class)class;
- (id)retain;
- (void)release;
- (void)dealloc;
@end
