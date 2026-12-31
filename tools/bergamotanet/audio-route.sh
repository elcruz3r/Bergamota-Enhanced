#!/bin/bash
# audio-route.sh HAKIOS_CHECKOUT OUT: builds HakiosAudio.driver, the HAL plug-in that lets Apple's VirtualAudio.plugin start. That one routes sound, Bluetooth included.
# The source stays in HakiOS (https://github.com/oosexgang/hakios-xnu-kernel, components/audio, APSL 2.0). Our kernel has no /dev/hakios-audio, so the phone's own speaker stays silent.
# Built for the iPhone 11's four microphones (HAKIOS_IOS27): the iPhone XR identity of this port refuses a codec with fewer channels than its route.
# On the phone: OUT/HakiosAudio.driver to /System/Library/Audio/Plug-Ins/HAL/, VirtualAudio.plugin back from /Library/Audio/Plug-Ins/HAL.disabled/ to HAL/,
# then restart audiomxd. Undo both if audiomxd does not stay up. Video needs bergamotatb24=1 (kernel patch 1174) with this route.
set -euo pipefail; [ $# = 2 ] || { sed -n 2p "$0"; exit 2; }; S=$1/components/audio; O=$2/HakiosAudio.driver; mkdir -p "$O"
clang -target arm64-apple-ios16.0 -isysroot "${SDK:?set SDK to an iPhoneOS SDK folder}" -O1 -DHAKIOS_IOS27 -fuse-ld=lld -bundle -framework CoreFoundation -o "$O/HakiosAudio" "$S/audio_plugin.c"
ldid -S "$O/HakiosAudio"; cp "$S/audio_plugin.plist" "$O/Info.plist"; ls -l "$O"
