# turnip-device-lost.py IN OUT: the output of turnip-oom-guard.py with Mesa's own switch MESA_VK_ABORT_ON_DEVICE_LOSS on by default (w1 = the default, 0 -> 1, at its two callers). A lost Vulkan device never comes back, so its process has to start again.
import struct,sys
d=bytearray(open(sys.argv[1],'rb').read())
for a in (0x151408,0x15e768):
    assert struct.unpack_from('<4I',d,a-8)[2]==0x52800001 and bytes(d[0x4ad2c6:0x4ad2c6+29])==b'MESA_VK_ABORT_ON_DEVICE_LOSS\0','not the output of turnip-oom-guard.py'
    struct.pack_into('<I',d,a,0x52800021)
open(sys.argv[2],'wb').write(d); print('patched')
