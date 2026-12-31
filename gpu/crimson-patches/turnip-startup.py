# turnip-startup.py IN OUT | --check OLD NEW: Mesa's weak entry points that nobody defines are bound "flat" in libturnip, so dyld asks every loaded image for each of the 5533 names at every start.
# Their library ordinal goes from -2 (flat) to 0 (this image): same answer, NULL (dyld 18.7.8 +0x3a6f4 for 0, +0x3a64c for -2; a missing weak import ends in the same "absolute 0"), asked of one image.
import struct,sys,re
FLAT,SELF,N=0xfe,0,5533; NAMA=re.compile(rb'_(_Z\d+)?(vk_|tu_|wsi_)')
def impor(b):
    n=struct.unpack_from('<I',b,16)[0]; o=32
    for _ in range(n):
        c,s=struct.unpack_from('<II',b,o)
        if c==0x80000034:                                     # LC_DYLD_CHAINED_FIXUPS
            f=struct.unpack_from('<I',b,o+8)[0]; _,_,im,sy,k,fmt,sf=struct.unpack_from('<7I',b,f); assert fmt==1 and sf==0
            for i in range(k):
                p=f+im+4*i; w=struct.unpack_from('<I',b,p)[0]; q=f+sy+(w>>9); yield p,w&0xff,w>>8&1,bytes(b[q:b.index(0,q)])
        o+=s
if sys.argv[1]=='--check':
    a,b=(open(f,'rb').read() for f in sys.argv[2:4]); A,B=list(impor(a)),list(impor(b)); x=[(p,q) for p,q in zip(A,B) if p!=q]
    assert len(A)==len(B) and len(x)==N and all(p[1]==FLAT and p[2] and q==(p[0],SELF)+p[2:] for p,q in x) and not any(p[1]==FLAT for p in B); print('ok: %d of %d imports moved from "every image" to "this image", the rest unchanged'%(N,len(A)))
else:
    b=bytearray(open(sys.argv[1],'rb').read()); L=[x for x in impor(b) if x[1]==FLAT]; assert len(L)==N and all(w and NAMA.match(s) for _,_,w,s in L),'not the expected imports'
    for p,*_ in L: b[p]=SELF
    open(sys.argv[2],'wb').write(b); print(len(L),'patched')
