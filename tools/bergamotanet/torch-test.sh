#!/bin/bash
# torch-test.sh [bergamota_spmi.c]: (Linux or WSL) torch.m against the kernel driver's own text (default: patch 1194) and FigFlashlight as read from CMCapture; then broken variants that must be caught.
# Needs clang and the GNU Objective-C runtime (gobjc). No phone, no Apple file.
set -euo pipefail; H=$(cd "$(dirname "$0")"; pwd); T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
if [ $# = 1 ]; then cp "$1" $T/driver.c; else sed -n 's/^[+ ]//p' "$H"/../../xnu/patches-11215/1194-*.patch > $T/driver.c; fi
{ sed -n '/^\/\* TORCH GATE BEGIN/,/^\/\* TORCH GATE END/p' $T/driver.c; sed -n '/^\/\* TORCH BEGIN/,/^\/\* TORCH END/p' $T/driver.c; } > $T/torch-driver.inc; [ $(wc -l < $T/torch-driver.inc) -gt 300 ]; cp "$H"/torch-test.{h,m} $T/
G=$(ls -d /usr/lib/gcc/x86_64-linux-gnu/*/include | tail -1)
build() { clang -x objective-c -DTORCH_TEST "$@" -w -g -O1 -fblocks -fobjc-runtime=gcc -I$G -I$T $T/torch-test.m -L$G/.. -lobjc -lpthread; }
m() { sed "$2" "$H/torch.m" > $T/torch.m; ! cmp -s "$H/torch.m" $T/torch.m || { echo "FAILED: variant '$1' changes nothing"; exit 1; }; build -o $T/r; if timeout 100 $T/r > $T/log 2>&1; then echo "FAILED: broken variant '$1' passed"; exit 1; fi; echo "PASS: broken variant '$1' caught ($(grep -m1 -oE 'WRONG [0-9]+.*' $T/log | cut -c1-80))"; }
cp "$H/torch.m" $T/; build -fsanitize=address,undefined -fno-sanitize-recover=all -o $T/u; for i in 1 2 3; do ASAN_OPTIONS=detect_leaks=0 timeout 100 $T/u; done; for c in no-kernel off other-cm; do ASAN_OPTIONS=detect_leaks=0 $T/u $c; done
build -DOTHER_TYPES -o $T/j; $T/j other-types
m "LED not watched" 's/v <= 0 ? "the kernel/0 ? "the kernel/'
m "SpringBoard not watched" 's/s->screen && !springboard(s->screen) ?/0 ?/'
m "button stays locked" 's/if (h) { h(b); .*/if (h) h(b);/'
m "every client taken" 's/if (a > ranges.*) return our_vendor;/return our_vendor;/'
m "Apple's vendor used" 's/^\t\(for .*\) return our_vendor;/\t\1 return apple_shared(s, c);/'
m "off does not reach the kernel" 's/lit = nil; e = write_level(0);/lit = nil;/'
m "the one that had it is not told" 's/if (before \&\& before != self) {/if (0) {/'
m "its end puts out the new one" 's/bool mine = lit == s;/bool mine = lit != nil; s = lit;/'
m "not put out at the start" 's/int e = write_level(0);  .*/int e = 0;/'
