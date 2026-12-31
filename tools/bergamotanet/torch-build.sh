#!/bin/bash
# torch-build.sh CAMERACAPTURED OUT: (Linux or WSL) torch.dylib from torch.m, and your own /usr/libexec/cameracaptured of iOS 18.7.8 linked with it -> OUT, for torch-install.sh. Installs nothing.
# Needs clang with lld, ldid (RENEGADE_LDID=its path) and SDK=an iPhoneOS SDK folder. OUT holds an Apple program: do not share it.
# On the phone the library is /usr/local/lamp: the header of cameracaptured has room for a path of 15 characters, no more. The link is weak: a missing file must not stop the camera service.
set -euo pipefail; [ $# = 2 ] || { sed -n 2p "$0"; exit 2; }; H=$(cd "$(dirname "$0")"; pwd); A=$1; D=$2; R=$H/../renegade; L=/usr/local/lamp; mkdir -p "$D"
clang -target arm64-apple-ios16.0 -isysroot "${SDK:?set SDK to an iPhoneOS SDK folder}" -O2 -Wall -Werror -fno-objc-arc -fuse-ld=lld -dynamiclib -install_name $L "$H/torch.m" -framework Foundation -o "$D/torch.dylib"; ldid -S "$D/torch.dylib"
sha256sum "$A" | grep -q ^61347cc220deb4ca40410c660ca91de26fc1acac5237fd6f07c4b3cabbaa68d1 || { echo "not the cameracaptured of iOS 18.7.8 (22H352)"; exit 1; }
cp "$A" "$D/cameracaptured.orig"; python3 "$R/root_tweaks18.py" --link-dylib "$D/cameracaptured.orig" $L "$D/cameracaptured"
python3 -I - "$R" "$D/cameracaptured.orig" "$D/cameracaptured" $L <<'P'
import plistlib,struct,subprocess,sys
r,a,b,L=sys.argv[1:]; d=bytearray(open(b,'rb').read()); o=32; n=0
for _ in range(struct.unpack_from('<I',d,16)[0]):
    c,s=struct.unpack_from('<II',d,o)
    if c==0xc and L.encode() in d[o:o+s]: struct.pack_into('<I',d,o,0x80000018); n+=1
    o+=s
assert n==1; open(b,'wb').write(d); sys.path.insert(0,r); import pacstrip; pacstrip.sign(b)
h=[plistlib.loads(subprocess.run(['ldid','-e',f],capture_output=True,check=True).stdout) for f in (a,b)]; assert h[0]==h[1] and len(h[0])>20; print('PASS: the entitlements of cameracaptured did not change (%d)'%len(h[0]))
def info(d):
    o=32; f=1<<62; n=[]
    for _ in range(struct.unpack_from('<I',d,16)[0]):
        c,s=struct.unpack_from('<II',d,o)
        if c==0x1d: g=struct.unpack_from('<I',d,o+8)[0]
        if c==0x19: f=min([f]+[q for i in range(struct.unpack_from('<I',d,o+64)[0]) if (q:=struct.unpack_from('<I',d,o+72+80*i+48)[0])])
        if c in (0xc,0x80000018): n.append((c,d[o+struct.unpack_from('<I',d,o+8)[0]:o+s].rstrip(b'\0').decode()))
        o+=s
    return g,f,o,n
x,y=(open(f,'rb').read() for f in (a,b)); X,Y=info(x),info(y); assert Y[2]<=Y[1]==X[1],'load commands reach the code'; assert x[X[1]:X[0]]==y[Y[1]:Y[0]],'contents changed'
assert Y[3]==X[3]+[(0x80000018,L)]; print('PASS: the contents of cameracaptured did not change, only one weak library was added')
P
(cd "$D"; sha256sum torch.dylib cameracaptured cameracaptured.orig | tee SHA256)
