# poster.py IN OUT: poster.dylib = crimson-inject.dylib without its built-in list of allowed apps (one branch becomes a nop). Only programs linked with it load it (root_tweaks18.py --link-dylib),
# and each still needs its own switch, /private/var/tmp/crimson.app.<bundle id>.
import struct,sys
d=bytearray(open(sys.argv[1],'rb').read()); assert struct.unpack_from('<I',d,0x4774)[0]==0x340053d6,'another crimson-inject'      # cbz w22: "bundle id not in the list: return"
struct.pack_into('<I',d,0x4774,0xd503201f); open(sys.argv[2],'wb').write(d); print('patched')
