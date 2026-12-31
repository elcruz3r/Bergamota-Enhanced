#!/bin/bash
# bangun.sh ios|x86: (WSL) OpenH264 v2.6.0 encoder + inti.c. ios makes enkoder-cpu.dylib, uji-hp and replay-bgra.dylib (needs SDK), x86 the test for the PC. First: unduh-openh264.sh
set -e; H=$(cd "$(dirname "$0")"; pwd); A=${WORK:-$HOME/cpu-video-encoder}/openh264; B=${WORK:-$HOME/cpu-video-encoder}/obj-$1; S=${SDK:-}; mkdir -p $B; cd $B
N="-DHAVE_NEON_AARCH64 -I$A/codec/common/arm64"
case $1 in ios) CC="clang -target arm64-apple-ios16.0 -isysroot $S"; CX="clang++ -target arm64-apple-ios16.0 -isysroot $S -stdlib=libc++"; AS=1;; x86) CC=gcc; CX=g++; N=; AS=;; *) sed -n 2p "$0"; exit 2;; esac
F="-O3 -fPIC -fvisibility=hidden -DNDEBUG -w -I$A/codec/api/wels -I$A/codec/common/inc -I$A/codec/encoder/core/inc -I$A/codec/encoder/plus/inc -I$A/codec/processing/interface -I$A/codec/processing/src/common $N"
{ find $A/codec/{common/src,encoder/core/src,encoder/plus/src,processing/src} -name '*.cpp' ! -name 'DllEntry.cpp'; [ -z "$AS" ] || find $A/codec/{common,encoder/core,processing/src}/arm64 -name '*.S' ! -name 'arm_arch64_common_macro.S'; } > src.txt
export CC CX F; [ -f enc.a ] || { xargs -P4 -I{} bash -c 'o=$(echo {} | tr / _).o; case {} in *.cpp) $CX $F -fno-exceptions -fno-rtti -c {} -o $o;; *) $CC $F -x assembler-with-cpp -c {} -o $o;; esac || { echo "FAILED {}"; exit 255; }' < src.txt; ${AR:-llvm-ar} rcs enc.a _*.o; }
$CC -O2 -Wall -fPIC -fvisibility=hidden -D_GNU_SOURCE -I$A/codec/api/wels -c $H/inti.c -o inti.o
if [ $1 = ios ]; then
 $CC -O2 -Wall -fvisibility=hidden -fblocks -c $H/plugin.c -o plugin.o
 $CX -fuse-ld=lld -dynamiclib -install_name /System/Library/VideoEncoders/ExampleIPB.videoencoder -Wl,-dead_strip -Wl,-exported_symbol,_ExampleIPBEncoderRegister plugin.o inti.o enc.a -framework CoreFoundation -framework CoreMedia -framework CoreVideo -framework VideoToolbox -Wl,-undefined,dynamic_lookup -o enkoder-cpu.dylib
 $CC -O2 -Wall -fuse-ld=lld $H/uji-hp.c -framework CoreFoundation -framework CoreMedia -framework CoreVideo -framework VideoToolbox -o uji-hp
 $CC -O2 -Wall -Wno-four-char-constants -fvisibility=hidden -fuse-ld=lld -dynamiclib -install_name /usr/local/lib/replay-bgra.dylib $H/replay-bgra.c -framework CoreFoundation -lobjc -o replay-bgra.dylib; ldid -S replay-bgra.dylib; cp replay-bgra.dylib $H/
 llvm-strip -x enkoder-cpu.dylib; ldid -S enkoder-cpu.dylib; ldid -S uji-hp; cp enkoder-cpu.dylib uji-hp $H/; file enkoder-cpu.dylib; ls -l enkoder-cpu.dylib; llvm-objdump --macho --exports-trie enkoder-cpu.dylib | tail -2; llvm-objdump --macho --dylibs-used enkoder-cpu.dylib
else $CC -O2 -Wall $H/uji.c inti.o enc.a -lstdc++ -lpthread -lm -o uji; fi; echo "built: $1"
