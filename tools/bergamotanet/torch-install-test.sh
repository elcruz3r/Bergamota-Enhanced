#!/bin/bash
# torch-install-test.sh: (Linux or WSL, needs dash) torch-install.sh against a pretend phone: a folder, dash, and only commands the phone has; never a real one. The programs are stand-ins, no Apple file.
set -euo pipefail; unset PHONE; H=$(cd "$(dirname "$0")"; pwd); W=$(mktemp -d); trap 'rm -rf "$W"' EXIT; D=$W/out; R=$W/r; M=$R/private/var/containers/Shared/SystemGroup/systemgroup.com.apple.mobilegestaltcache/Library/Caches; mkdir -p $W/bin $D $R/usr/{libexec,local} $R/private/var/tmp $R/var/root $M
for f in torch.dylib cameracaptured cameracaptured.orig; do head -c 5000 /dev/urandom > $D/$f; done; (cd $D; sha256sum torch.dylib cameracaptured cameracaptured.orig > SHA256)
for c in base64 cat chmod cmp cp cut grep head mkdir mv rm rmdir sed sha256sum sync tail touch; do ln -s "$(command -v $c)" $W/bin/$c; done
cat > $W/ssh.sh <<S
c=\$(printf '%s' "\$1" | sed -E 's#(^|[ ;>])/(usr|private|var)/#\1$R/\2/#g'); [ ! -f $W/gone ] || exit 1; case "\$c" in *"cat > "*lamp.new*) [ ! -f $W/cut ] || { head -c 1000 | PATH=$W/bin /usr/bin/dash -c "\$c"; exit; };; esac
PATH=$W/bin exec /usr/bin/dash -c ". $W/kill.inc; \$c"
S
printf '#!/bin/dash\nexit 0\n' > $W/bin/chown; printf '#!/bin/dash\n[ -f %s/dead ] || echo " 42 /usr/libexec/cameracaptured"\n' $W > $W/bin/ps; chmod 755 $W/bin/{chown,ps}
P=$R/usr/libexec/cameracaptured; G=$M/com.apple.MobileGestalt.plist; t=$R/private/var/tmp; A=$R/var/root/torch
printf 'kill() { if cmp -s %s %s && [ -f %s ] && [ ! -f %s/torch.off ]; then if [ -f %s/mute ]; then echo "x idle: kernel without the torch (2)"; else echo "x ready"; fi >> %s/torch.log; fi; }\n' $P $D/cameracaptured $R/usr/local/lamp $t $W $t > $W/kill.inc
sed 's/^N, SLOT = 658, 27;/N, SLOT = 658, 69;/' "$H/mg-ambient-light.py" > $W/mg.py; new() { python3 -I - $G $1 <<'Q'
import plistlib,sys
d=bytearray(9*658); d[8*658+69]=int(sys.argv[2]); d[8*27]=1; d[8*658+27]=1; open(sys.argv[1],'wb').write(plistlib.dumps({'CacheData':bytes(d),'CacheVersion':'22H352','CacheExtra':{'n':3}},fmt=plistlib.FMT_BINARY))
Q
}
shows() { python3 -I $W/mg.py lihat $G; }; p() { HPSSH=$W/ssh.sh PAUSE=0 bash "$H/torch-install.sh" "$1" $D > $W/o; }; has() { grep -q "$1" $W/o || { cat $W/o; echo "FAILED: no '$1'"; exit 1; }; }
clean() { cmp $P $D/cameracaptured.orig; [ ! -e $R/usr/local/lamp ]; [ ! -e $t/torch.off ]; }; cp $D/cameracaptured.orig $P; new 1; cp $G $W/g0
p check; has "cameracaptured.orig"; has "a flash: no"; p install; has INSTALLED; cmp $P $D/cameracaptured; cmp $R/usr/local/lamp $D/torch.dylib; [ $(shows) = yes ]; cmp $A/cameracaptured $D/cameracaptured.orig; cmp $A/MobileGestalt.plist $W/g0; p install; has INSTALLED; cmp $A/cameracaptured $D/cameracaptured.orig; p check; has "a flash: yes"
p remove; clean; [ $(shows) = no ]; python3 -I -c 'import plistlib,sys; a,b=[plistlib.load(open(f,"rb")) for f in sys.argv[1:]]; assert a==b' $G $W/g0; [ -z "$(find $R -name '*torch*')" ]; echo "PASS: install, install again, check, remove down to what was there before"
new 0; p install; has INSTALLED; [ $(shows) = yes ]; p remove; clean; cp $W/g0 $G
touch $W/mute; ! p install; has undone; clean; [ $(shows) = no ]; rm $W/mute; touch $W/dead; ! p install; has "not running"; cmp $P $D/cameracaptured.orig; rm $W/dead; p remove; clean; touch $W/cut; ! p install; has "other hash"; clean; rm $W/cut; echo "PASS: undoes itself when the library stays idle, the program dies, or a copy is broken"
echo other > $P; ! p install; has "not a known one"; [ "$(cat $P)" = other ]; cp $D/cameracaptured.orig $P; echo junk > $G; ! p install; has "is not known"; clean; [ "$(cat $G)" = junk ]; touch $W/gone; ! p install; has "does not answer"; ! p remove; has "does not answer"; echo "PASS: refuses another program, another cache, and a phone that is silent"
