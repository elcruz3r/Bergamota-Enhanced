#!/bin/bash
# uji.sh: (Linux, after "bangun.sh x86") encodes a test picture and lets FFmpeg decode it: every frame must come back without an error
set -euo pipefail; U=${WORK:-$HOME/cpu-video-encoder}/obj-x86/uji; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
ffmpeg -v error -f lavfi -i testsrc2=s=886x1920:r=60:d=1,format=nv12 -f rawvideo "$T/a.nv12"; "$U" 886 1920 60 8000000 4 30 < "$T/a.nv12" > "$T/a.h264"
ffmpeg -v error -xerror -i "$T/a.h264" -fps_mode passthrough -pix_fmt yuv420p -f rawvideo "$T/a.yuv"; [ "$(stat -c%s "$T/a.nv12")" = "$(stat -c%s "$T/a.yuv")" ] && echo ok
