# turnip-oom-guard.py IN OUT CODE: the output of turnip-oom.py plus turnip-oom-guard.s, placed in the empty space before __text and entered from the failure path of tu_cs_begin_sub_stream (its first instruction, a movi, moves along)
import struct,sys
d=bytearray(open(sys.argv[1],'rb').read()); k=open(sys.argv[3],'rb').read(); G=0x3c00; A=0x97020
assert struct.unpack_from('<I',d,A)[0]==0x6f00e400 and struct.unpack_from('<I',d,A+0x20)[0]==0x3dc00aa1,'not the output of turnip-oom.py'
assert not any(d[0x850:0x4000]) and len(k)==60 and struct.unpack_from('<I',k,48)[0]==0x6f00e400,'space in use, or other code'
d[G:G+len(k)]=k; struct.pack_into('<I',d,A,0x14000000|((G-A)>>2&0x3ffffff)); open(sys.argv[2],'wb').write(d); print('patched')
