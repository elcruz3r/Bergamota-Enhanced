#!/bin/bash
# unduh.sh: fetch and check the FFmpeg source tarball, extract into its own directory
set -e; B=${WORK:-$HOME/cpu-video-decoder}; V=9.0.3; mkdir -p $B/unduh $B/gpg; chmod 700 $B/gpg; cd $B/unduh
[ -f ffmpeg-$V.tar.xz ] || curl -fsS -o ffmpeg-$V.tar.xz https://ffmpeg.org/releases/ffmpeg-$V.tar.xz
[ -f ffmpeg-$V.tar.xz.asc ] || curl -fsS -o ffmpeg-$V.tar.xz.asc https://ffmpeg.org/releases/ffmpeg-$V.tar.xz.asc
ls -l; sha256sum ffmpeg-$V.tar.xz
curl -fsS https://ffmpeg.org/ffmpeg-devel.asc | gpg --homedir $B/gpg -q --import || true
gpg --homedir $B/gpg --verify ffmpeg-$V.tar.xz.asc ffmpeg-$V.tar.xz
[ -d $B/src ] || { mkdir $B/src; tar -xJf ffmpeg-$V.tar.xz -C $B/src; }; ls $B/src/ffmpeg-$V
