#!/usr/bin/env python3
# tambal-v33.py IN OUT: v29 libcrimson without the zero-fill of the RGBA buffer that yuv() then writes completely (w*4*h bytes, both from the same registers)
import struct,sys
d=bytearray(open(sys.argv[1],'rb').read())
AT=0xc210; w=lambda a:struct.unpack_from('<I',d,a)[0]
bl=lambda a,to:0x94000000|((to-a)//4&0x3ffffff)
assert w(AT)==bl(AT,0xc86740),'bukan _bzero'                    # stub 0xc86740 = _bzero (indirect symbols)
assert w(0xc1d8)==0xd37ef788 and w(0xc1e0)==0x9b087f40,'ukuran'  # x8=x28*4 (width), x0=x26*x8 (height)
assert w(0xc22c)==0xaa1c03e3 and w(0xc230)==0xaa1a03e4 and w(0xc240)==bl(0xc240,0x1100),'yuv(w=x28,h=x26)'
struct.pack_into('<I',d,AT,0xd503201f)
open(sys.argv[2],'wb').write(d); print('ditambal')
