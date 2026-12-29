#!/bin/bash
# bangun.sh: (WSL) plugin.c + inti.c + static FFmpeg -> gpu/cpu-video-decoder/dekoder-cpu.dylib (arm64, ad-hoc signed). First: unduh-ffmpeg.sh, bangun-ffmpeg.sh ios
set -e; H=$(cd "$(dirname "$0")"; pwd); B=${WORK:-$HOME/cpu-video-decoder}; A=$B/src/ffmpeg-9.0.3; O=$B/obj-ios; S=${SDK:?set SDK to an iPhoneOS SDK folder}; mkdir -p $B/plugin; cd $B/plugin
C="clang -target arm64-apple-ios16.0 -isysroot $S -O2 -Wall -fvisibility=hidden -I$O -I$A"
$C -DHAVE_AV_CONFIG_H -c $H/inti.c -o inti.o; $C -c $H/plugin.c -o plugin.o
$C -fuse-ld=lld -dynamiclib -install_name /System/Library/VideoDecoders/ExampleIPB.videodecoder -Wl,-dead_strip -Wl,-exported_symbol,_ExampleIPBDecoderRegister plugin.o inti.o $O/libavcodec/libavcodec.a $O/libavutil/libavutil.a -framework CoreFoundation -framework CoreMedia -framework CoreVideo -framework VideoToolbox -o dekoder-cpu.dylib
llvm-strip -x dekoder-cpu.dylib; ldid -S dekoder-cpu.dylib; cp dekoder-cpu.dylib $H/; file $H/dekoder-cpu.dylib; ls -l $H/dekoder-cpu.dylib; sha256sum $H/dekoder-cpu.dylib
llvm-objdump --macho --exports-trie dekoder-cpu.dylib; llvm-objdump --macho --dylibs-used dekoder-cpu.dylib
