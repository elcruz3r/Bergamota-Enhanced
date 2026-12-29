#!/bin/bash
# bangun-ffmpeg.sh ios|arm64|x86|tsan: (WSL) static FFmpeg, H.264 decoder only, LGPL. The three test builds also get the mov demuxer.
set -e; H=$(cd "$(dirname "$0")"; pwd); B=${WORK:-$HOME/cpu-video-decoder}; A=$B/src/ffmpeg-9.0.3; S=${SDK:?set SDK to an iPhoneOS SDK folder}
grep -q dekoder_selesai $A/libavcodec/pthread_frame.c || python3 -I $H/ubah-ffmpeg.py $A
C="--disable-everything --disable-autodetect --disable-programs --disable-doc --disable-network --disable-avdevice --disable-avfilter --disable-swscale --disable-swresample --disable-debug --enable-pic --enable-decoder=h264 --enable-pthreads"
T="--enable-demuxer=mov --enable-protocol=file --enable-parser=h264"
case $1 in
 ios) O="--disable-avformat --enable-cross-compile --target-os=darwin --arch=aarch64 --ar=llvm-ar --ranlib=llvm-ranlib --nm=llvm-nm --strip=llvm-strip"; CC="clang -target arm64-apple-ios16.0 -isysroot $S -fuse-ld=lld";;
 arm64) O="$T --enable-cross-compile --target-os=linux --arch=aarch64 --cross-prefix=aarch64-linux-gnu-"; CC=aarch64-linux-gnu-gcc;;
 x86) O="$T --disable-x86asm"; CC=gcc;;
 tsan) O="$T --disable-asm --extra-cflags=-fsanitize=thread --extra-ldflags=-fsanitize=thread"; CC=clang;;
esac
mkdir -p $B/obj-$1; cd $B/obj-$1
[ -f config.h ] || $A/configure $C $O --cc="$CC" ${1:+$([ $1 = ios ] && echo --extra-cflags=-fvisibility=hidden)} > konfigurasi.txt 2>&1 || { tail -20 konfigurasi.txt ffbuild/config.log; exit 1; }
grep -E 'License|threading|^NEON|optimiz' konfigurasi.txt; grep -E 'define (CONFIG_GPL|CONFIG_NONFREE|HAVE_NEON|HAVE_PTHREADS|CONFIG_NETWORK) ' config.h
L="libavcodec libavutil"; [ $1 = ios ] || L="$L libavformat"
make -j3 $(for l in $L; do echo $l/$l.a; done) > bangun.txt 2>&1 || { grep -m5 -B2 -A5 error bangun.txt; exit 1; }
ls -l libav*/*.a
