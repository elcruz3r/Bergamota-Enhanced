// test-dead-man.c FILE: runs the dead-man's own instructions (qemu-aarch64). Its callees are replaced at their entry by functions here; the launch code is entered at the count check with a made-up frame.
#include <fcntl.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
static uint8_t *B; static jmp_buf J; static char C[400]; static int tidur, gpu; static uint8_t K[0x1000] __attribute__((aligned(16)));
static void kait(unsigned a, void *f) { uint32_t c[4] = {0x58000050, 0xd61f0200}; memcpy(c + 2, &f, 8); memcpy(B + a, c, 16); }
static void tulis(int u, int a) { sprintf(C + strlen(C), "state(%d,%d) ", u, a); }
static void log1(const char *f) { sprintf(C + strlen(C), "log[%.29s] ", f); }
static void lanjut(void) { strcat(C, "GPU"); longjmp(J, 1); }
static void biasa(void) { strcat(C, "NO-GPU"); longjmp(J, 1); }
static void quit(int k) { sprintf(C + strlen(C), "exit(%d)", k); longjmp(J, 1); }
static void *buka(const char *p, const char *m) { if (!*p) return 0; sprintf(C + strlen(C), "file(%s) ", p); return C; }
static int nol(void) { return 1; }
static int detik(int s) { if (++tidur > 40) longjmp(J, 1); return 0; }
static void hidup(int u, int a) { sprintf(C + strlen(C), "%d,%d@%d ", u, a, tidur); }
static int info(int fd, uint32_t *p) { p[1] = gpu == 2 && tidur > 5 ? 2 : 1; return 0; }
static void mulai(int n) { C[0] = 0; *(uint32_t *)(K + 0x800 + 0x2c) = n; if (!setjmp(J)) __asm__ volatile("mov sp, %0\n br %1" : : "r"(K + 0x800), "r"(B + 0x4ca0) : "memory"); }
int main(int c, char **v) {
    struct stat s; int f = open(v[1], O_RDONLY); fstat(f, &s); B = mmap(0, s.st_size + 0x10000, 7, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); if (read(f, B, s.st_size) != s.st_size) return 2;
    static uint8_t asli[0x10000]; memcpy(asli, B, 0x8000); int n = 0;
    kait(0x409c, log1); kait(0x41d0, tulis); kait(0x4cb4, lanjut); kait(0x51ec, biasa); kait(0x6258, quit); kait(0x6278, nol); kait(0x6378, buka); kait(0x6388, nol); kait(0x6358, nol);
    memset(B + 0xc000, 0, 0x1000); strcpy((char *)B + 0xc108, "/off.app");
    for (int i = 1; i <= 5; i++) { mulai(i); printf("bad start %d: %s\n", i, C); }
    // life of an app that never lives long enough: what the file says is what the next launch reads (alive=0 adds one)
    char r[64] = ""; int u = 0; for (int i = 0; i < 12; i++) { mulai(++u); int g = strstr(C, "NO-") == 0; r[i] = g ? 'G' : '-'; if (!g) u = strstr(C, "state(0,1)") ? 0 : 99; } printf("12 times opened and closed at once: %s\n", r);
    C[0] = 0; if (!setjmp(J)) ((void (*)(const char *))(B + 0x4398))("uji"); printf("trip of an app: %s\n", C);
    *(int *)(B + 0xc038) = 1; C[0] = 0; if (!setjmp(J)) ((void (*)(const char *))(B + 0x4398))("uji"); printf("trip of backboardd: %s\n", C); *(int *)(B + 0xc038) = 0;
    kait(0x41d0, hidup); kait(0x6508, detik); kait(0x62b8, info); kait(0x409c, nol);
    for (gpu = 1; gpu <= 2; gpu++) { C[0] = 0; tidur = 0; if (!setjmp(J)) ((void *(*)(void *))(B + 0x59ec))(0); printf("watch, GPU %s: %s\n", gpu == 1 ? "healthy" : "lost at second 6", C); }
    return 0; }
