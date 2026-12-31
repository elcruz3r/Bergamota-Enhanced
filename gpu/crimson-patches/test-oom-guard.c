// test-oom-guard.c LIB: libturnip's own tu_cs_begin_sub_stream after failed allocations, in real time: a single one, 2.5 s of them, a pause of 2.3 s, 2.5 s more (all must return); then on without a pause: must end the process between 3.0 and 3.4 s. Static aarch64, under qemu-aarch64.
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
static double mulai; static double kini(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static void henti(int s) { double d = kini() - mulai; printf("ended (signal %d) after %.1f s: %s\n", s, d, s == SIGTRAP && d >= 2.95 && d < 3.4 ? "ok" : "FAILED"); fflush(stdout); _exit(s == SIGTRAP && d >= 2.95 && d < 3.4 ? 0 : 1); }
static uint8_t *b; static uint64_t induk[32], anak[32];
static void gagal(double lama) { mulai = kini(); do { int r = ((int (*)(void *, uint32_t, uint32_t, void *))(b + 0x96fcc))(induk, 15, 1, anak); if (r != -2 || anak[5] != induk[5] || ((int *)anak)[15] != -2) { puts("FAILED: another answer"); _exit(1); } usleep(50000); } while (kini() - mulai < lama); }
int main(int n, char **v) {
	int fd = open(v[1], O_RDONLY); b = mmap(0, 0xec8000, 7, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); if (n < 2 || fd < 0 || pread(fd, b, 0xeb0000, 0) < 0xeac000) return 1;
	memset(b + 0xead418, 0, 0xec8000 - 0xead418); __builtin___clear_cache((char *)b, (char *)b + 0xec8000); signal(SIGTRAP, henti); signal(SIGSEGV, henti); signal(SIGILL, henti);
	induk[4] = 0x1234; induk[5] = 0x5678; ((int *)induk)[15] = -2; setvbuf(stdout, 0, _IONBF, 0);
	gagal(0); puts("one failure: goes on"); sleep(3); gagal(2.5); puts("2.5 s of failures: goes on"); usleep(2300000); gagal(2.5); puts("a pause and 2.5 s more: goes on"); usleep(2300000); gagal(6); puts("FAILED: never ended"); return 1; }
