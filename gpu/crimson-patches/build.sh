#!/bin/bash
# build.sh CRIMSON_OUT OUT: (Linux or WSL) patches your own Crimson build (libturnip.dylib, crimson-inject.dylib; Crimson commit 2d7455b9) -> OUT/{libturnip,crimson-inject,poster}.dylib, re-signed ad hoc (needs ldid).
# The offsets belong to one build: every script checks the instructions it replaces and stops at another one. With aarch64-linux-gnu-gcc and qemu-aarch64 the patched code is also run. Installs nothing.
set -euo pipefail; [ $# = 2 ] || { sed -n 2p "$0"; exit 2; }; H=$(cd "$(dirname "$0")"; pwd); A=$1; O=$2; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; mkdir -p "$O"; p() { python3 -B "$H/$1.py" "${@:2}"; }
aarch64-linux-gnu-as "$H/turnip-oom-guard.s" -o $T/j.o; aarch64-linux-gnu-ld -Ttext=0x3c00 --defsym=keadaan=0xec7000 --defsym=kembali=0x97024 -e jaga $T/j.o -o $T/j; aarch64-linux-gnu-objcopy -O binary -j .text $T/j $T/j.bin
p turnip-oom "$A/libturnip.dylib" $T/1; p turnip-oom-guard $T/1 $T/2 $T/j.bin; p turnip-device-lost $T/2 $T/3; p turnip-startup $T/3 $T/libturnip.dylib; p turnip-startup --check $T/3 $T/libturnip.dylib
p inject-signals "$A/crimson-inject.dylib" $T/i; p inject-dead-man $T/i $T/crimson-inject.dylib; p poster "$A/crimson-inject.dylib" $T/q; p inject-dead-man $T/q $T/poster.dylib
for f in libturnip crimson-inject poster; do cp --no-preserve=mode $T/$f.dylib "$O/"; chmod 755 "$O/$f.dylib"; python3 -B - "$H/../../tools/renegade" "$O/$f.dylib" <<'P'
import sys; sys.path.insert(0,sys.argv[1]); import pacstrip; pacstrip.sign(sys.argv[2])
P
done; (cd "$O"; sha256sum libturnip.dylib crimson-inject.dylib poster.dylib)
command -v aarch64-linux-gnu-gcc qemu-aarch64 >/dev/null || { echo "not run: aarch64-linux-gnu-gcc or qemu-aarch64 missing"; exit 0; }
for t in oom oom-guard device-lost dead-man; do aarch64-linux-gnu-gcc -static -O1 -w -o $T/$t "$H/test-$t.c"; done; L=$O/libturnip.dylib; q() { qemu-aarch64 -cpu ${C:-cortex-a57} "$@" || true; }
q $T/oom "$L" | tee $T/o; grep -q 'DONE, written in the stand-in stream' $T/o; q $T/oom "$L" room | tee $T/o; grep -q 'DONE, written in command memory' $T/o; qemu-aarch64 $T/oom-guard "$L"
for m in device queue; do C=neoverse-n1 q $T/device-lost "$L" $m | tee $T/o; grep -q '^PROCESS ENDS' $T/o; done
for f in crimson-inject poster; do q $T/dead-man "$O/$f.dylib" | diff - "$H/test-dead-man.txt"; done; echo "ok: all tests"
