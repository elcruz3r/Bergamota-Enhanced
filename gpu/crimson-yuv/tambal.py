#!/usr/bin/env python3
# tambal.py IN YUV.o OUT: put yuv() in libcrimson's header padding and call it from both scalar 4:2:0 loops. Sites are checked word by word.
import struct,sys
from pathlib import Path
d=bytearray(Path(sys.argv[1]).read_bytes()); CAVE=0x1100
o=Path(sys.argv[2]).read_bytes(); i=o.index(b'__text\0'); n,at=struct.unpack_from('<Q',o,i+40)[0],struct.unpack_from('<I',o,i+48)[0]; b=o[at:at+n]  # Mach-O section_64
assert 800<=len(b)<0x2000 and CAVE+len(b)<0x4000 and not any(d[0x1010:0x4000]),'cave'
assert struct.unpack_from('<I',d,20)[0]+32<=0x1010
d[CAVE:CAVE+len(b)]=b
mov=lambda t,s:0xAA0003E0|s<<16|t
movw=lambda t,s:0x2A0003E0|s<<16|t
ldrsp=lambda t,o:0xF94003E0|(o//8)<<10|t
ldur=lambda t,o:0xF8400000|(o&0x1ff)<<12|29<<5|t
br=lambda op,a,to:op|((to-a)//4&0x3ffffff)
def site(at,end,first,last,args):
    w=lambda a:struct.unpack_from('<I',d,a)[0]
    assert w(at)==first and w(end-4)==last,(hex(at),hex(w(at)),hex(w(end-4)))
    c=args+[br(0x94000000,at+4*len(args),CAVE),br(0x14000000,at+4*len(args)+4,end)]
    assert at+4*len(c)<=end; struct.pack_into(f'<{len(c)}I',d,at,*c)
# registers and stack slots as read from the disassembly
site(0xc220,0xc350,0xd2800008,0x17ffffdb,[mov(0,27),ldrsp(1,0xd0),ldrsp(2,0xc0),mov(3,28),mov(4,26),mov(5,20),ldrsp(6,0xc8),movw(7,25)])
site(0x2282c,0x2295c,0xd2800009,0x17ffffdb,[ldur(0,-0xc0),mov(1,8),ldur(2,-0x88),mov(3,26),mov(4,30),mov(5,27),ldur(6,-0xc8),movw(7,24)])
Path(sys.argv[3]).write_bytes(d); print('ditambal',len(b),'byte')
