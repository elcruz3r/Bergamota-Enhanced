#!/bin/bash
# torch-install.sh check|install|remove OUT: (Linux or WSL, iOS up) the Torch button of iOS 18.7.8. OUT is the folder torch-build.sh filled. The kernel needs patch 1194 and the boot-arg bergamotatorch=3.
#   install  puts in cameracaptured linked with torch.dylib, and changes MobileGestalt's stored answer to "camera-flash" to yes, so that Control Center shows the button after a normal restart
#   remove   puts Apple's program back and changes back only that one answer. The originals stay on the phone in /var/root/torch until then.
# Installing iOS again removes all of it. Reaches the phone as PHONE=root@ADDRESS with your ssh setup, or through HPSSH=SCRIPT, which runs its one argument on the phone.
set -uo pipefail; H=$(cd "$(dirname "$0")"; pwd); m=${1:-}; D=${2:-}; P=/usr/libexec/cameracaptured; L=/usr/local/lamp; A=/var/root/torch; T=/private/var/tmp; [ -n "$D" ] || { sed -n 2,5p "$0"; exit 2; }
F=/private/var/containers/Shared/SystemGroup/systemgroup.com.apple.mobilegestaltcache/Library/Caches/com.apple.MobileGestalt.plist; C=$A/MobileGestalt.plist; K=$A/cameracaptured; X=$(mktemp -d); trap 'rm -r "$X"' EXIT
remote() { if [ -n "${HPSSH:-}" ]; then timeout $1 bash "$HPSSH" "$2"; else timeout $1 ssh -o BatchMode=yes -o ConnectTimeout=20 "$PHONE" "$2"; fi; }
hp() { remote 90 "$1" </dev/null 2>/dev/null | tr -d '\r' || true; }; sha() { sha256sum "$1" | cut -d' ' -f1; }; there() { hp "sha256sum $1 2>/dev/null" | cut -d' ' -f1; }
# put FILE TARGET OWNER MODE: the copy is checked before it takes the place, and once more after
put() { remote 180 "cat > $2.new" < "$1" 2>/dev/null; [ "$(there $2.new)" = "$(sha "$1")" ] || { echo "FAILED: other hash, $2 not replaced"; hp "rm -f $2.new"; return 1; }; hp "chown $3 $2.new && chmod $4 $2.new && mv $2.new $2 && sync"; [ "$(there $2)" = "$(sha "$1")" ] || { echo "WARNING: $2 does not hold what was sent"; return 1; }; }
# keep FILE COPY: the first original stays; a copy is only trusted when it is equal
keep() { hp "[ -e $2 ] || { cp -p $1 $2.x && cmp $1 $2.x && mv $2.x $2; }; [ -s $2 ] && echo THERE" | grep -q THERE || { echo "STOPPED: backup $2 failed"; return 1; }; }
pid() { hp "ps -A -o pid=,comm= | grep '/cameracaptured\$' | sed 's/^ *//; s/ .*//'" | tail -1; }
again() { local a b; a=$(pid); [ -z "$a" ] || hp "kill -9 $a"; sleep ${PAUSE:-8}; a=$(pid); sleep ${PAUSE:-8}; b=$(pid); [ -n "$a" ] && [ "$a" = "$b" ]; }     # KeepAlive starts it again; the same pid twice = it stays up
# the same cached answers as for "ambient-light-sensor", another slot
sed 's/^N, SLOT = 658, 27;/N, SLOT = 658, 69;/' "$H/mg-ambient-light.py" > $X/mg.py; grep -q '^N, SLOT = 658, 69;' $X/mg.py && python3 -I $X/mg.py --uji > /dev/null || { echo "STOPPED: mg-ambient-light.py changed"; exit 1; }
gestalt() { hp "base64 $F" | base64 -d > $X/a 2>/dev/null; [ -s $X/a ] && [ "$(there $F)" = "$(sha $X/a)" ] || { echo "STOPPED: MobileGestalt's cache is not readable in one piece"; return 1; }; s=$(python3 -I $X/mg.py lihat $X/a 2>/dev/null) || { echo "STOPPED: MobileGestalt's cache is not known"; return 1; }; }
answer() { gestalt || return 1; [ "$s:$1" != yes:true ] && [ "$s:$1" != no:false ] || return 0; python3 -I $X/mg.py ubah $X/a $X/b $1 && put $X/b $F mobile:nobody 644; }
back() { hp "touch $T/torch.off"; [ "$(there $P)" = "$(sha "$D/cameracaptured.orig")" ] || put "$D/cameracaptured.orig" $P root:wheel 755 || { echo "LOOK: Apple's cameracaptured is not back yet; the library is switched off by $T/torch.off"; return 1; }
	again && echo "Apple's cameracaptured is running" || { echo "LOOK: cameracaptured is not running"; return 1; }; hp "rm -f $L $T/torch.off"; }
[ -n "${HPSSH:-}${PHONE:-}" ] || { echo "set PHONE=root@ADDRESS or HPSSH=SCRIPT"; exit 2; }
(cd "$D" && sha256sum -c --quiet SHA256) || exit 1; h=$(there $P); [ -n "$h" ] || { echo "STOPPED: the phone does not answer"; exit 1; }
case $m in
check) for f in cameracaptured cameracaptured.orig; do [ "$h" = "$(sha "$D/$f")" ] && echo "on the phone: $f"; done; gestalt && echo "iOS believes there is a flash: $s"; hp "tail -20 $T/torch.log";;
install) [ "$h" = "$(sha "$D/cameracaptured.orig")" ] || [ "$h" = "$(sha "$D/cameracaptured")" ] || { echo "STOPPED: cameracaptured on the phone is not a known one ($h); nothing replaced"; exit 1; }
	gestalt || exit 1; hp "mkdir -p $A"; [ "$h" = "$(sha "$D/cameracaptured")" ] || keep $P $K || exit 1; keep $F $C || exit 1
	hp "rm -f $T/torch.log $T/torch.off"; put "$D/torch.dylib" $L root:wheel 755 || exit 1; put "$D/cameracaptured" $P root:wheel 755 || { back; exit 1; }
	if again && hp "cat $T/torch.log" | grep -q ' ready$'; then echo "PASS: cameracaptured is running and its library is ready"; else echo "FAILED: cameracaptured does not stay up or the library is not ready; undone"; hp "cat $T/torch.log"; back; exit 1; fi
	answer true && echo "INSTALLED: restart iOS normally, then the Torch button appears" || { echo "FAILED: the camera-flash answer could not be changed; undone"; back; exit 1; };;
remove) back; r=$?; if [ "$(hp "[ -e $C ] && echo THERE")" = THERE ]; then answer false && echo "camera-flash answer: no; restart iOS normally, then the button is gone" && hp "rm -f $C" || r=1; fi; [ $r != 0 ] || hp "rm -f $K $T/torch.log; rmdir $A"; exit $r;;
*) sed -n 2,5p "$0"; exit 2;; esac
