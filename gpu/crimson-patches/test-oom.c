// test-oom.c LIB [room]: runs libturnip's own tu_cs_begin_sub_stream (0x96fcc) and the depth-state writer (0xdea4c) out of the file, after an allocation of the parent stream failed (status -2, out of device memory); "room": with room left. Prints the crash address, or that both returned. Static aarch64, under qemu-aarch64.
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <ucontext.h>
#include <unistd.h>
static uint8_t *b;
static void jatuh(int s, siginfo_t *i, void *u) { ucontext_t *c = u; char m[160]; int n = snprintf(m, sizeof m, "CRASH at %#lx, pc %#lx, lr %#lx\n", (long)i->si_addr, (long)(c->uc_mcontext.pc - (uint64_t)b), (long)(c->uc_mcontext.regs[30] - (uint64_t)b)); write(1, m, n); _exit(3); }
int main(int n, char **v) {
	struct sigaction a = { .sa_sigaction = jatuh, .sa_flags = SA_SIGINFO }; sigaction(SIGSEGV, &a, 0); sigaction(SIGBUS, &a, 0);
	int fd = open(v[1], O_RDONLY); b = mmap(0, 0xec8000, 7, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); if (fd < 0 || pread(fd, b, 0xeb0000, 0) < 0xeac000) return 1;
	memset(b + 0xead418, 0, 0xec8000 - 0xead418); __builtin___clear_cache((char *)b, (char *)b + 0xec8000);      // __common and __bss
	static uint8_t dev[0x2000], fis[0x3000], info[0x1000], cmd[0x2000]; static uint64_t induk[32], anak[32]; static uint32_t isi[256]; static struct { uint64_t x[8]; } bo; uint64_t bos[1] = { (uint64_t)&bo }; uint32_t ent[64];
	*(void **)(dev + 0x1b18) = fis; *(void **)(fis + 0x2080) = info; induk[4] = 0x1234; induk[5] = (uint64_t)dev; memset(anak, 0xa5, sizeof anak);
	if (n > 2) { bo.x[3] = (uint64_t)isi; induk[0] = induk[1] = induk[2] = (uint64_t)isi; induk[3] = (uint64_t)(isi + 256); induk[8] = (uint64_t)ent; ((uint32_t *)induk)[0x4c / 4] = 4; induk[10] = (uint64_t)bos; ((uint32_t *)induk)[0x58 / 4] = 1; ((uint32_t *)induk)[0x5c / 4] = 1; }
	else ((int *)induk)[0x3c / 4] = -2;
	int r = ((int (*)(void *, uint32_t, uint32_t, void *))(b + 0x96fcc))(induk, 15, 1, anak);
	printf("begin %d, device %s, status %d\n", r, anak[5] == (uint64_t)dev ? "present" : anak[5] ? "RANDOM" : "MISSING", ((int *)anak)[0x3c / 4]); fflush(stdout);
	((void (*)(void *, void *, void *, int, int, int))(b + 0xdea4c))(anak, cmd + 0x3d0, cmd + 0xb0, 1, 0, 0);
	uint64_t p = anak[1] - (uint64_t)b; printf("DONE, written %s\n", p >= 0xead420 && p <= 0xebd420 ? "in the stand-in stream" : anak[1] > (uint64_t)isi && anak[1] <= (uint64_t)(isi + 256) ? "in command memory" : "ASTRAY"); return 0; }
