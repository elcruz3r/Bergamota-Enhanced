"""photos-auto.py IN OUT: the Auto button in Photos. IN is iOS 18.7.8's own /System/Library/CoreImage/PortraitFilters.cifilter/PortraitFilters (rewritten by Renegade); OUT is still Apple's: do not publish it.
PortraitFilters then builds its kernels from their CIKL source only. The three +PFKernelWithString: methods pass portrait_filters.metallib to +[CIKernel kernelWithString:fromMetalLibraryData:];
Crimson's MTLFunction has no -arguments, so CoreImage copies N argument types into an empty vector and Photos ends. With nil data CoreImage itself falls back to +kernelWithString:."""
import os, struct, sys
sys.dont_write_bytecode = True; H = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [H, H + '/../../tools/renegade']
import mo, pacstrip
SRC, N = sys.argv[1:3]
m = mo.MO(SRC); d = bytearray(m.d); at = sorted(a for a, n in m.M.items() if n.endswith(' PFKernelWithString:]')); assert len(at) == 3, at
stub = {a for a, n in m.stubs().items() if n == 'kernelWithString:fromMetalLibraryData:'}
for a in at:
    o = m.off(a) + 0x30; w = struct.unpack_from('<9I', d, o)
    assert w[0] == 0xf9458903, hex(w[0])                       # ldr x3, [x8, #0xb10]  (metalLibData)
    t = w[8] & 0x3ffffff; t -= (t >> 25) << 26; assert w[8] >> 26 == 5 and a + 0x30 + 32 + 4 * t in stub, 'tail call'
    struct.pack_into('<I', d, o, 0xd2800003)                   # mov x3, #0
open(N, 'wb').write(d); os.chmod(N, 0o755); pacstrip.sign(N)
b = mo.MO(N); lim = min(v[2] for v in b.S.values() if v[2]); x = open(SRC, 'rb').read(); y = b.d
diff = [i for i in range(lim, 611792) if x[i] != y[i]]
assert {i & ~3 for i in diff} == {m.off(a) + 0x30 for a in at}, [hex(i) for i in diff[:20]]
print('patched at', [hex(a + 0x30) for a in at])
