# inject-signals.py IN OUT: crimson-inject, but backboardd's fatal-signal logger leaves SIGSEGV and SIGBUS alone (their two entries become SIGABRT again), so iOS's own crash report has the failing address, registers and thread
import struct,sys
d=bytearray(open(sys.argv[1],'rb').read()); A=0x7748
assert struct.unpack_from('<7i',d,A)==(6,11,10,4,5,15,8),'unknown list of signals'
struct.pack_into('<2i',d,A+4,6,6); open(sys.argv[2],'wb').write(d); print('patched')
