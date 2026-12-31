"""mo.py: ObjC methods and stub selectors of an arm64e disk Mach-O (vmaddr base 0 in dylibs, 0x100000000 in programs)."""
import struct,bisect,re
class MO:
    def __init__(s,p):
        s.d=d=open(p,'rb').read(); s.S={}; s.seg=[]; o=32
        assert struct.unpack_from('<I',d)[0]==0xfeedfacf
        for _ in range(struct.unpack_from('<I',d,16)[0]):
            c,n=struct.unpack_from('<II',d,o)
            if c==0x19:
                va,vs,fo,fs=struct.unpack_from('<4Q',d,o+24); s.seg.append((va,vs,fo,fs))
                if d[o+8:o+24].rstrip(b'\0')==b'__TEXT': s.base=va
                for i in range(struct.unpack_from('<I',d,o+64)[0]):
                    q=o+72+80*i; s.S[d[q:q+16].rstrip(b'\0').decode()+('@'+d[q+16:q+32].rstrip(b'\0').decode())]=struct.unpack_from('<QQI',d,q+32)
            o+=n
        s.M={}
        cl=[v for k,v in s.S.items() if k.startswith('__objc_classlist')]
        for a,n,_ in cl:
            for i in range(n//8):
                c=s.p(a+8*i)
                for x,pre in((c,'-'),(s.p(c),'+')):
                    if not x: continue
                    ro=s.p(x+32)&~7; nm=s.cs(s.p(ro+24)); s.meth(s.p(ro+32),pre,nm)
        for a,n,_ in [v for k,v in s.S.items() if k.startswith('__objc_catlist')]:
            for i in range(n//8):
                c=s.p(a+8*i); s.meth(s.p(c+16),'-','(cat)'); s.meth(s.p(c+24),'+','(cat)')
        s.K=sorted(s.M)
    def off(s,a):
        for va,vs,fo,fs in s.seg:
            if va<=a<va+fs: return a-va+fo
    def q(s,a):
        o=s.off(a); return struct.unpack_from('<Q',s.d,o)[0] if o is not None else 0
    def p(s,a):
        v=s.q(a)
        if not v or v>>62&1: return 0          # null or bind
        t=v&0xffffffff if v>>63 else v&0x7ffffffffff
        return t if s.base==0 or t>=s.base else t+s.base
    def cs(s,a):
        o=s.off(a)
        return s.d[o:s.d.index(b'\0',o)].decode('utf8','replace') if o is not None else '?'
    def meth(s,l,pre,nm):
        if not l: return
        e,n=struct.unpack_from('<II',s.d,s.off(l))
        if n>5000: return
        for i in range(n):
            if e>>31:
                a=l+8+12*i; r=struct.unpack_from('<3i',s.d,s.off(a)); sel=s.cs(s.p(a+r[0])); imp=a+8+r[2]
            else:
                a=l+8+24*i; sel=s.cs(s.p(a)); imp=s.p(a+16)
            s.M[imp]='%s[%s %s]'%(pre,nm,sel)
    def own(s,a):
        i=bisect.bisect_right(s.K,a)-1; return '%s+%#x'%(s.M[s.K[i]],a-s.K[i]) if i>=0 else '?'
    def stubs(s):
        a,n,o=s.S['__objc_stubs@__TEXT']; r={}
        for x in range(a,a+n,32):
            w1,w2=struct.unpack_from('<II',s.d,s.off(x))
            if w1&0x9f00001f==0x90000001 and w2&0xffc003ff==0xf9400021:
                i=((w1>>5&0x7ffff)<<2|w1>>29&3); i-=(i>>20)<<21; r[x]=s.cs(s.p((x&~0xfff)+(i<<12)+(w2>>10&0xfff)*8))
        return r
    def calls(s,rx):
        st={x:n for x,n in s.stubs().items() if re.search(rx,n)}; a,n,o=s.S['__text@__TEXT']
        for i,v in enumerate(struct.unpack_from('<%dI'%(n//4),s.d,s.off(a))):
            if v>>26 in(0x25,5):
                t=v&0x3ffffff; t-=(t>>25)<<26; t=a+4*i+4*t
                if t in st: yield a+4*i,st[t]
    def callers(s,want):
        a,n,o=s.S['__text@__TEXT']
        for i,v in enumerate(struct.unpack_from('<%dI'%(n//4),s.d,s.off(a))):
            if v>>26 in(0x25,5):
                t=v&0x3ffffff; t-=(t>>25)<<26
                if a+4*i+4*t==want: yield a+4*i
if __name__=='__main__':
    import sys
    m=MO(sys.argv[1]); print(len(m.M),'methods')
    for a in sys.argv[2:]:
        if a.startswith('0x'): print(a,m.own(int(a,16)),[hex(c)+' '+m.own(c) for c in m.callers(int(a,16))][:12])
        else:
            for c,n in m.calls(a): print(hex(c),n,'<-',m.own(c))
