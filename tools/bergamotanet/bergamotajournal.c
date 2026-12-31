/* bergamotajournal lihat|nyala|mati (show|on|off): HFS+ journal of the root volume, turned on and off the way Apple's hfs.util does. Exit 0 = done, 1 = refused or failed.
 * nyala: makes /.journal and /.journal_info_block (each one piece), tells the kernel, then syncs at once: until that sync a power cut can damage the volume.
 * The kernel refuses (errno 22) when the size of the catalog file is not a multiple of its node size, which is how tools/renegade-rs may write it.
 * The journal protects the metadata, not what is inside the files. Build: docs/ENHANCED.md. */
#include "rawsys.h"
#define J "/.journal"
#define I "/.journal_info_block"
#define SIZE (8ul << 20)	/* the size that was tested */
static unsigned char zero[1 << 18];
struct st { u32 bsize; int iosize; u64 blocks, bfree, bavail, files, ffree; int fsid[2]; u32 uid, type, flags, sub; char name[16], on[1024], from[1024]; u32 rest[8]; };	/* struct statfs64 */
static int fail(const char *s, u64 v) { sayn(s, v); return 1; }
static int journaled(struct st *s) { S(STATFS, "/", s, 0, 0); return bad ? -1 : !!(s->flags & 0x00800000); }
static int drop(void) { S(UNLINK, J, 0, 0, 0); S(UNLINK, I, 0, 0, 0); S(SYNC, 0, 0, 0, 0); return 1; }
static int flush(void) {	/* sync, then F_FULLFSYNC, twice: file data, metadata and the drive's cache */
	int fd = (int)S(OPEN, "/", 0, 0, 0); if (bad) return 1; int e = 0;
	for (int i = 0; i < 2; i++) { S(SYNC, 0, 0, 0, 0); S(FCNTL, fd, 51, 0, 0); e |= bad; } S(CLOSE, fd, 0, 0, 0); return e;
}
/* one contiguous file of zeros -> its first volume block, 0 on failure */
static u64 make(const char *name, u64 size) {
	int fd = (int)S(OPEN, name, 0x0002 | 0x0200 | 0x0800, 0400, 0); if (bad) return fail("cannot create a journal file, errno ", fd), 0;
	struct { u32 fl; int mode; s64 off, len, got; } p = {2 | 4, 3, 0, (s64)size, 0};
	S(FCNTL, fd, 42, &p, 0); if (bad || (u64)p.got < size) return fail("no contiguous space for ", size), 0;
	for (u64 o = 0; o < size; ) { s64 w = S(WRITE, fd, zero, size - o < sizeof zero ? size - o : sizeof zero, 0); if (bad || w <= 0) return fail("write stopped at ", o), 0; o += w; }
	S(FCNTL, fd, 51, 0, 0); if (bad) return fail("flush failed for a file of ", size), 0;
#pragma pack(4)
	struct { u32 fl; s64 contig, off; } l = {0, (s64)size, 0};
#pragma pack()
	S(FCNTL, fd, 65, &l, 0); if (bad || (u64)l.contig < size || l.off <= 0 || l.off % 4096) return fail("file is not in one piece: ", l.contig), 0;
	S(CLOSE, fd, 0, 0, 0); return (u64)l.off / 4096;
}
static int run(int argc, char **argv) {
	struct st s; int j = journaled(&s); char c = argc == 2 ? argv[1][0] : 0;
	if (j < 0) return fail("statfs failed", 0);
	if (s.name[0] != 'h' || s.name[1] != 'f' || s.name[2] != 's' || s.bsize != 4096) return fail("root is not HFS+ with 4096-byte blocks: ", s.bsize);
	sayn(j ? "journal is ON, free MiB " : "journal is OFF, free MiB ", s.bfree >> 8);
	if (c == 'l') return 0;
	if (c != 'n' && c != 'm') return fail("usage: bergamotajournal lihat|nyala|mati (show|on|off) ", 0);
	if (S(GETUID, 0, 0, 0, 0)) return fail("must run as root", 0);
	if (s.flags & 1) return fail("volume is read-only", 0);
	if (j == (c == 'n')) return 0;	/* already so */
	S(CHDIR, "/", 0, 0, 0); if (bad) return fail("chdir failed", 0);
	if (c == 'n') {
		if (s.bavail < 16384) return fail("less than 64 MiB free: blocks ", s.bavail);
		drop();	/* leftovers of an attempt that stopped before the kernel was told */
		u64 a = make(J, SIZE), b = a ? make(I, 4096) : 0; if (!a || !b) return drop();
		if (flush()) { drop(); return fail("sync failed, nothing changed", 0); }
		int n[6] = {3, (int)s.type, 0x082969, (int)b, (int)a, (int)SIZE}; s64 e = S(SYSCTL, n, 6, 0, 0);
		if (bad) { drop(); return fail("kernel refused the journal, errno ", e); }
	} else {
		if (flush()) return fail("sync failed, nothing changed", 0);
		int n[3] = {3, (int)s.type, 0x031272}; s64 e = S(SYSCTL, n, 3, 0, 0); if (bad) return fail("kernel refused, errno ", e);
	}
	int e = flush(); if (journaled(&s) != (c == 'n')) return fail("state did not change", 0);
	if (c == 'm') drop();
	if (e) return fail("DONE, but the last sync failed: run sync now", 0);
	sayn(c == 'n' ? "journal turned ON, free MiB " : "journal turned OFF, free MiB ", s.bfree >> 8); return 0;
}
__attribute__((used)) static void mulai(long *sp) { S(EXIT, run((int)sp[0], (char **)(sp + 1)), 0, 0, 0); }
__asm(".globl __start\n.p2align 2\n__start:\n mov x0, sp\n and x9, x0, #~15\n mov sp, x9\n mov x29, #0\n b _mulai\n");
