# inject-dead-man.py IN OUT: crimson-inject or poster.dylib (poster.py) whose dead-man heals by itself. It took an app for broken after two launches in a row that ended within 16 s (open, look, swipe away) and
# then wrote crimson.off.<bundle id>: no GPU for that app, for good. A lost GPU did the same to every open app. Now: healthy after 4 s, four launches in a row, stock for that one launch only, no file.
import struct,sys
b=bytearray(open(sys.argv[1],'rb').read()); w=lambda a:struct.unpack_from('<I',b,a)[0]
def ins(a,lama,baru): assert w(a)==lama,(hex(a),hex(w(a)),hex(lama)); struct.pack_into('<I',b,a,baru)
def teks(a,lama,baru): assert len(lama)==len(baru) and b[a:a+len(lama)]==lama,(hex(a),bytes(b[a:a+40])); b[a:a+len(lama)]=baru
adrp=lambda r,a,t:0x90000000|((t>>12)-(a>>12)&3)<<29|((t>>12)-(a>>12)>>2&0x7ffff)<<5|r
add=lambda r,t:0x91000000|(t&0xfff)<<10|r<<5|r
adr=lambda r,a,t:0x10000000|(t-a&3)<<29|(t-a>>2&0x7ffff)<<5|r
br=lambda op,a,t:op|((t-a)//4&0x3ffffff)
KOSONG=0x668e; assert b[KOSONG]==0
ins(0x4ca4,0x7100081f,0x7100101f)                                   # cmp w0,#2 -> #4
ins(0x5878,adrp(0,0x5878,0x69a8),adr(0,0x5878,0x69a8))              # x0 = the message, in one instruction
ins(0x587c,add(0,0x69a8),0xb9002fff)                                # str wzr,[sp,#0x2c]: the count starts again
ins(0x5880,br(0x94000000,0x5880,0x4398),br(0x14000000,0x5880,0x51dc)) # bl trip -> log it, write_state(0, 1), return: stock this time
ins(0x43c0,adrp(20,0x43c0,0xc108),adrp(20,0x43c0,KOSONG)); ins(0x43c4,add(20,0x108),add(20,KOSONG))  # trip() of an app: no off file ("" does not open); backboardd's own path stays
if w(0x5a04)!=0x52800074: ins(0x5a04,0x528001f4,0x52800074)        # (app.dylib has it already) mov w20,#15 -> #3 (one more sleep before the first check)
teks(0x69a8,b'two unclean launches in a row',b'4 bad starts: stock this once'); teks(0x771f,b'alive for 15 s',b'alive for  4 s')
open(sys.argv[2],'wb').write(b); print('patched')
