#!/bin/bash
# build.sh: appcontainer (arm64), the phone side of sideload.sh. Needs clang with lld, ldid and SDK=an iPhoneOS SDK folder.
set -euo pipefail; cd "$(dirname "$0")"
clang -target arm64-apple-ios16.0 -isysroot "${SDK:?set SDK to an iPhoneOS SDK folder}" -O2 -fobjc-arc -Wall -Wno-unused-value -fuse-ld=lld -framework Foundation -lobjc appcontainer.m -o appcontainer
ldid -Sappcontainer.ents appcontainer; ls -l appcontainer
