/* raw system calls and small text helpers for bergamotajournal.c (a static program, no libc) */
typedef unsigned long u64; typedef long s64; typedef unsigned int u32;
static int bad;	/* carry of the last call: set = failed, the result is then errno */
static s64 sc(long n, long a, long b, long c, long d, long e, long f) {
	register long x0 __asm("x0") = a, x1 __asm("x1") = b, x2 __asm("x2") = c, x3 __asm("x3") = d, x4 __asm("x4") = e, x5 __asm("x5") = f, x16 __asm("x16") = n, cs __asm("x9");
	__asm volatile("svc #0x80\n cset x9, cs" : "+r"(x0), "+r"(x1), "+r"(x16), "=r"(cs) : "r"(x2), "r"(x3), "r"(x4), "r"(x5) : "memory", "cc");
	bad = (int)cs; return x0;
}
#define S(n, a, b, c, d) sc(n, (long)(a), (long)(b), (long)(c), (long)(d), 0, 0)
enum { EXIT = 1, WRITE = 4, READ = 3, OPEN = 5, CLOSE = 6, WAIT4 = 7, UNLINK = 10, CHDIR = 12, GETUID = 24, SYNC = 36, MKDIR = 136, RENAME = 128, EXECVE = 59, FCNTL = 92, SELECT = 93, FSYNC = 95, SYSCTL = 202, SETXATTR = 236, STATFS = 345 };
static int con = 1;
static u64 len(const char *s) { u64 n = 0; while (s[n]) n++; return n; }
static char *put(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static char *num(char *p, u64 v) { char t[24]; int n = 0; do t[n++] = '0' + v % 10; while (v /= 10); while (n) *p++ = t[--n]; *p = 0; return p; }
static void sayn(const char *s, u64 v) { char b[200]; char *p = put(b, "journal: "); p = put(p, s); p = num(p, v); put(p, "\n"); int k = bad; S(WRITE, con, b, len(b), 0); bad = k; }
