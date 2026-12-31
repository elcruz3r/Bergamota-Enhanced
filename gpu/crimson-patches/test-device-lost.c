// test-device-lost.c LIB device|queue [twice]: runs libturnip's own "device lost" (0x151324) or "queue lost" (0x15e700) out of the file, with the environment empty and only the outside calls replaced. Prints whether the process would end. Static aarch64, under qemu-aarch64.
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
static uint8_t *b; static uint64_t jaga = 0x1122334455667788; static uint64_t *jagap = &jaga;
static void jatuh(int s) { write(1, "CRASH\n", 6); _exit(3); }
static void habis(void) { write(1, "PROCESS ENDS\n", 13); _exit(9); }
static long nol(void) { return 0; }
static void ganti(uint32_t di, void *ke) { uint32_t k[4] = { 0x58000050, 0xd61f0200 }; memcpy(b + di, k, 8); memcpy(b + di + 8, &ke, 8); }
int main(int n, char **v) {
	signal(SIGSEGV, jatuh); signal(SIGBUS, jatuh); signal(SIGILL, jatuh); signal(SIGTRAP, jatuh);
	int fd = open(v[1], O_RDONLY); b = mmap(0, 0xec8000, 7, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); if (n < 3 || fd < 0 || pread(fd, b, 0xeb0000, 0) < 0xeac000) return 1;
	memset(b + 0xead418, 0, 0xec8000 - 0xead418); *(uint64_t **)(b + 0xdfc820) = jagap;
	uint32_t *env = (uint32_t *)(b + 0x277a90), *cetak = (uint32_t *)(b + 0x283c58); (void)cetak;
	ganti(0x277a90, nol); ganti(0x15c3d0, nol); ganti(0x15bf8c, nol); ganti(0x151210, nol); (void)env;       // getenv, the two loggers
	ganti(0x49d954, habis);                                                                                  // _abort
	static uint8_t dev[0x3000]; static uint64_t antre[0x100]; antre[2] = (uint64_t)dev;
	uint32_t *vs = (uint32_t *)(b + 0x49e704); (void)vs; ganti(0x49e704, nol);                               // _vsnprintf
	__builtin___clear_cache((char *)b, (char *)b + 0xec8000);
	int q = !strcmp(v[2], "queue"), r = 0; for (int i = 0; i < (n > 3 ? 2 : 1); i++) r = q ? ((int (*)(void *, const char *, int, const char *))(b + 0x15e700))(antre, "x", 1, "y") : ((int (*)(void *, const char *, int, const char *))(b + 0x151324))(dev, "x", 1, "y");
	printf("GOES ON, answer %d, lost %d\n", r, *(int *)(dev + 0x1890)); return 0; }
