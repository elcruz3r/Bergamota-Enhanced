# turnip-oom.py IN OUT: libturnip, but the stand-in stream that tu_cs_begin_sub_stream hands out when GPU memory has run out keeps its device pointer (it was zeroed, and the depth-state writer reads through it: SIGSEGV at 0x1b18).
# Six instructions replace six: the pointer pair (name, device) at +0x20 is copied from the parent stream instead of zeroed. The slot for it comes from the scratch address, which now starts at the scratch's first whole page (one adrp, no add) and ends inside it.
import struct,sys
d=bytearray(open(sys.argv[1],'rb').read()); A=0x97040; S=0xead420
def adrp(rd,pc,t): i=(t>>12)-(pc>>12); return 0x90000000|(i&3)<<29|(i>>2&0x7ffff)<<5|rd
def add(rd,rn,imm,sh=0): return 0x91000000|sh<<22|imm<<10|rn<<5|rd
stp=0xa9000000|(8//8)<<15|9<<10|19<<5|8                      # stp x8,x9,[x19,#8]
lama=(0x3d800000|2<<10|19<<5|0, 0xb9000000|15<<10|19<<5|0, adrp(8,A+8,S), add(8,8,S&0xfff), add(9,8,0x10,1), stp)
baru=(0x3dc00000|2<<10|21<<5|1, 0x3d800000|2<<10|19<<5|1, 0xb9000000|15<<10|19<<5|0, adrp(8,A+12,0xeae000), add(9,8,0xf,1), stp)
assert struct.unpack_from('<6I',d,A)==lama,'another libturnip'
assert S<=0xeae000 and 0xeae000+0xf000<=S+0x10000
struct.pack_into('<6I',d,A,*baru); open(sys.argv[2],'wb').write(d); print('patched')
