#!/bin/bash
# sideload.sh check [APP]|install APP|remove NAME.app [data]: (Linux or WSL, iOS up) install your own App.ipa or App.app in /Applications.
#   check  reads only    remove  takes off only what install put there; the app's data stays unless "data" is given. New version of an app: remove, then install.
# No restart. On the phone $R holds a record per app (NAME.app.list: "# ID EXE", then hashes), container.ID (a container made by us) and appcontainer.
# Needs python3, unzip, ldid; appcontainer beside this script (build.sh); /usr/local/bin/lswadah on the phone (tools/bergamotanet/lswadah.m).
# Talks to root@192.168.7.2 with your ssh setup, or through HPSSH=SCRIPT, which runs its one argument on the phone.
set -uo pipefail; H=$(cd "$(dirname "$0")"; pwd); export LC_ALL=C
D=$H; R=/var/root/sideload; T=$R/appcontainer; B=/usr/local/bin; O=$(mktemp -d) || exit 1; trap 'rm -rf "${O:?}"' EXIT
remote() { if [ -n "${HPSSH:-}" ]; then timeout $1 bash "$HPSSH" "$2"; else timeout $1 ssh -o BatchMode=yes -o ConnectTimeout=20 root@192.168.7.2 "$2"; fi; }
hp() { remote ${W:-60} "$1" </dev/null; }; henti() { echo "STOPPED: $*" >&2; exit 1; }; sha() { sha256sum "$1" | cut -d' ' -f1; }
kirim() { remote 60 "cat > '$2.baru'" < "$1" && [ "$(hp "sha256sum '$2.baru'" | cut -d' ' -f1)" = "$(sha "$1")" ] && hp "chmod $3 '$2.baru' && mv '$2.baru' '$2' && sync"; }
siapkan() { # APP -> $O/p/$N signed, $O/daftar; sets N I E K
	local s; mkdir $O/p; case $1 in *.ipa) unzip -q "$1" 'Payload/*' -d $O/x || henti "cannot open $1"; s=$(ls -d $O/x/Payload/*.app); [ -d "$s" ] || henti "there must be exactly one Payload/*.app" ;; *.app|*.app/) s=${1%/} ;; *) henti "not an .ipa or .app: $1" ;; esac
	cp -r "$s" $O/p/ && s=$O/p/$(basename "$s") && python3 -I $H/check-app.py "$s" > $O/siap || exit 1
	{ read -r N; read -r I; read -r E; mapfile -t M; } < $O/siap
	rm -rf "${s:?}/_CodeSignature" "${s:?}/embedded.mobileprovision"
	python3 -I $H/../renegade/pacstrip.py "${M[@]}" > $O/pac || henti "pacstrip failed: $(tail -1 $O/pac)"
	ldid -M -S "$s" || henti "ldid could not sign"
	find "$s" -type d -exec chmod 755 {} +; find "$s" -type f -exec chmod 644 {} +; chmod 755 "${M[@]}"
	(cd "$s" && find . -type f -exec sha256sum {} + | sort -k2) > $O/daftar; K=$(du -sk "$s" | cut -f1); echo "$N: $I, $(wc -l < $O/daftar) files, $K KB, signed again"; }
keadaan() { # the phone answers, has the tools this needs; F = free KB
	local a; a=$(hp "[ -x $B/lswadah ] && echo ada; df -k /Applications | tail -1; echo selesai") && [ "${a##*$'\n'}" = selesai ] || henti "the phone does not answer"
	[ "${a%%$'\n'*}" = ada ] || henti "no $B/lswadah on the phone"
	F=$(tail -2 <<<"$a" | head -1 | tr -s ' ' | cut -d' ' -f4); [[ $F =~ ^[0-9]+$ ]] || henti "free space not readable"; echo "the phone answers, $((F/1024)) MB free"; }
bentrok() { # refuse a folder name or bundle ID that is already there
	local a; [ $((K*2+51200)) -lt $F ] || henti "not enough free space"
	a=$(hp "if [ -f $R/$N.list ]; then echo catatan; elif [ -e /Applications/$N ]; then echo ada; else echo kosong; fi") || henti "the phone does not answer"
	case $a in kosong) ;; catatan) henti "$N is already installed (or half of it); first run: sideload.sh remove $N" ;; *) henti "/Applications/$N exists and is not from this tool" ;; esac
	hp 'cd / && set -- && for f in Applications/*/Info.plist System/Library/CoreServices/*.app/Info.plist private/var/containers/Bundle/Application/*/*.app/Info.plist; do [ -f "$f" ] && set -- "$@" "$f"; done; tar cf - "$@"' > $O/plist.tar || henti "the list of apps on the phone is not readable"
	python3 -I - $O/plist.tar $I <<'P' || henti "bundle ID $I cannot be used"
import sys,tarfile,plistlib
n=0; t=tarfile.open(sys.argv[1])
for m in t:
    if not m.isfile(): continue
    n+=1; i=plistlib.load(t.extractfile(m)).get('CFBundleIdentifier','')
    if i.lower()==sys.argv[2].lower(): sys.exit(f'bundle ID {i} is already used by /{m.name}')
print(f'{n} apps on the phone, bundle ID {sys.argv[2]} is free') if n else sys.exit('the list of apps on the phone is empty')
P
}
bersih() { hp "rm -rf ${R:?}/baru; rm -f ${R:?}/*.baru; for f in ${R:?}/*.list ${R:?}/container.*; do [ ! -e \$f ] || exit 0; done; rm -f ${R:?}/appcontainer; [ ! -d ${R:?} ] || rmdir ${R:?}"; }
lepas() { # NAME [data]
	local c a l; [[ $1 =~ ^[A-Za-z0-9][A-Za-z0-9._-]*\.app$ ]] || { echo "name: Example.app"; return 1; }
	c=$(hp "[ -f $R/$1.list ] && head -1 $R/$1.list || echo tidak-ada") || { echo "the phone does not answer"; return 1; }
	[[ $c =~ ^'# '([A-Za-z0-9.-]+)' '([A-Za-z0-9._-]+)$ ]] || { echo "no record of installing $1; nothing removed"; return 1; }
	local i=${BASH_REMATCH[1]} e=${BASH_REMATCH[2]}; a=/Applications/$1
	hp "[ ! -e $a/Info.plist ] || [ \"\$(sha256sum $a/Info.plist | cut -d' ' -f1)\" = \"\$(grep '  ./Info.plist\$' $R/$1.list | cut -d' ' -f1)\" ]" || { echo "$a is not what this tool installed (or the phone does not answer); nothing removed"; return 1; }
	[ "$(hp "sha256sum $T 2>/dev/null" | cut -d' ' -f1)" = "$(sha $D/appcontainer)" ] || kirim $D/appcontainer $T 755 || { echo "appcontainer is not on the phone"; return 1; }
	l=$(hp "$T show $i") || { echo "LaunchServices record not readable"; return 1; }
	case $l in "registered $a "*) hp "for p in \$(ps -A -o pid=,comm= | grep '$a/$e\$' | sed 's/^ *//; s/ .*//'); do kill -9 \$p; done; $T unregister $a"
		l=$(hp "$T show $i"); [ "$l" = "not registered" ] || { echo "still registered: $l; files left alone"; return 1; } ;;
	"not registered") ;; *) echo "$i now belongs to another app ($l); its record is left alone" ;; esac
	if [ "${2:-}" = data ]; then hp "[ ! -f $R/container.$i ] || { { $T -m remove $i || $T remove $i; } && rm -f ${R:?}/container.${i:?}; }" || { echo "data folder not removed yet; the app is no longer registered, run remove again"; return 1; }; fi
	hp "if [ -d $a ]; then cd $a && sed 1d $R/$1.list | while read -r h f; do rm -f \"\${f:?}\"; done; cd /; find $a -depth -type d -exec rmdir {} \\; ; fi; if [ -e $a ]; then echo 'files that are not from this tool, left alone:'; find $a -type f; exit 1; fi; rm -f ${R:?}/${1:?}.list && sync" || { echo "$a is not completely gone"; return 1; }
	bersih; l=$(hp "ls $R/container.$i 2>/dev/null"); echo "$1 removed${l:+; data folder kept (to delete it too: remove NAME data)}"; }
gagal() { echo "FAILED: $*; undoing" >&2
	if [ "${C:-}" = 1 ]; then lepas $N $X || echo "WARNING: not clean yet. When the phone answers: sideload.sh remove $N $X" >&2; else bersih || echo "leftovers in $R only; the next install cleans them" >&2; fi; exit 1; }
pasang() {
	local a o w l; X=; C=0; hp "mkdir -p $R && rm -rf ${R:?}/baru && mkdir $R/baru" || gagal "work folder"
	hp "[ ! -f $R/container.$I ]" && X=data   # a container made by this run holds nothing yet: undo removes it
	kirim $D/appcontainer $T 755 || gagal "sending appcontainer"
	l=$(hp "$T show $I") && [ "$l" = "not registered" ] || gagal "$I is already registered, or not readable: ${l:-}"
	(cd $O/p && tar --owner=0 --group=0 --numeric-owner -cf - $N) | remote 600 "cd $R/baru && tar xf -" || gagal "copy interrupted"
	W=300 hp "cd $R/baru/$N && find . -type f -exec sha256sum {} +" | sort -k2 | cmp -s - $O/daftar || gagal "the copy has another hash"
	{ echo "# $I $E"; cat $O/daftar; } > $O/catatan; C=1; kirim $O/catatan $R/$N.list 644 || gagal "record"
	hp "chown -R root:wheel $R/baru/$N && [ ! -e /Applications/$N ] && mv $R/baru/$N /Applications/$N && sync" || gagal "move to /Applications"
	for o in "-m " ""; do w=$(hp "w=\$($T ${o}make $I); echo \"\$w\"; case \$w in 'container new=1 '*) echo \"\$w\" > $R/container.$I ;; esac"); echo "$w"; [[ $w = "container new="* ]] && break; done
	[[ $w = "container new="* ]] || gagal "containermanagerd gave no data folder"; w=${w#container new=? }
	hp "$B/lswadah /Applications/$N"; l=$(hp "$T show $I" | sed 's|container=/private/|container=/|')
	[ "$l" = "registered /Applications/$N container=${w#/private}" ] || gagal "registration: ${l:-not readable}"
	hp "rmdir $R/baru; sync"; echo "$N INSTALLED. Data folder: $w"; }
m=${1:-}; case $m in
check) [ -z "${2:-}" ] || siapkan "$2"; keadaan; hp "for f in $R/*.app.list; do [ -f \$f ] && echo \"installed by this tool: \${f##*/} \$(head -1 \$f)\"; done; true"; [ -z "${2:-}" ] || { bentrok; echo "READY to install"; } ;;
install) [ -n "${2:-}" ] || henti "install APP.ipa"; [ -f $D/appcontainer ] || henti "run build.sh first"; siapkan "$2"; keadaan; bentrok; pasang ;;
remove) [ -n "${2:-}" ] || henti "remove NAME.app"; keadaan; lepas "$2" "${3:-}" ;;
*) sed -n 2,3p "$0"; exit 2 ;; esac
