#!/bin/bash
# unduh-openh264.sh: fetch OpenH264 v2.6.0 (BSD-2-Clause, Cisco) into $WORK (default ~/cpu-video-encoder)
set -e; B=${WORK:-$HOME/cpu-video-encoder}; mkdir -p "$B"; [ -d "$B/openh264" ] || git -c advice.detachedHead=false clone -q --depth 1 -b v2.6.0 https://github.com/cisco/openh264 "$B/openh264"; git -C "$B/openh264" log -1 --oneline
