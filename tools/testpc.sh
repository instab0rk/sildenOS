#!/usr/bin/env bash
# A fast PC for testing sildenOS: Linux with KVM, also Ubuntu inside Windows (WSL 2). Run it as root.
#   testpc.sh setup [branch]        packages, the source in /root/silden, built once
#   testpc.sh firefox               Firefox' newest files into /root/moz, for the tests that install it
#   testpc.sh update [branch]       the newest source, built again
#   testpc.sh copy <name>           a fresh copy to test in, /root/w_<name>; an old one is replaced
#   testpc.sh test <name> <test>... tests/vm/<test>.py in that copy, one after the other; a line of verdict each
#   testpc.sh one <name> <test> [arguments]   the same for one, with arguments for it
#   testpc.sh go <branch> a:tools b:lx,selecting c:smoke    the newest source, a fresh copy for each letter, and all of them side by side; a : with nothing behind only makes the copy
# Every test has a network of its own, so that several copies can run side by side. NET=1 gives it the real one. SIZE=40G: a larger disk.
set -u; R=/root; SRC=$R/silden; URL=https://github.com/instab0rk/sildenOS; export DEBIAN_FRONTEND=noninteractive
die() { echo "$*" >&2; exit 1; }
[ "$(id -u)" = 0 ] || die "Run it as root."
one() { local c=$1 t=$2 l; shift 2; cd "$R/w_$c" || return 1; [ -f "tests/vm/$t.py" ] || { echo "there is no test $t"; return 1; }; mkdir -p build; l=build/$t.log
    if [ "${NET:-}" = 1 ]; then python3 "tests/vm/$t.py" "$@" >"$l" 2>&1 </dev/null; else unshare -n bash -c 'ip link set lo up; exec python3 "$@"' _ "tests/vm/$t.py" "$@" >"$l" 2>&1 </dev/null; fi; echo "exit $?" >>"$l"; tail -1 "$l" | grep -q "^exit 0$"; }
case "${1:-}" in
setup)
    apt-get update -qq && apt-get install -y -qq --no-install-recommends gcc libc6-dev git mtools xorriso gdisk squashfs-tools qemu-system-x86 qemu-utils ovmf ffmpeg python3 python3-numpy python3-pil python3-cryptography iproute2 xz-utils \
        curl ca-certificates zip mmdebstrap dosfstools exfatprogs ntfs-3g sleuthkit acpica-tools gnutls-bin wayland-protocols libwayland-dev libwayland-bin musl-tools >/tmp/testpc.log 2>&1 </dev/null || { tail -5 /tmp/testpc.log; die "The packages could not be installed."; }
    [ -d $SRC/.git ] || git clone -q "$URL" $SRC </dev/null || die "The source could not be fetched."
    "$0" update "${2:-main}" || exit 1; [ -w /dev/kvm ] && echo "KVM is there: tests run at full speed." || echo "No /dev/kvm: tests will be very slow. Turn on virtualisation (SVM or VT-x) in the firmware's settings." ;;
update) cd $SRC || die "First: testpc.sh setup"; git fetch -q origin "${2:-main}" </dev/null && git reset -q --hard FETCH_HEAD && { [ "$(cat $R/image.of 2>/dev/null)" = "$(cat linux/base.sh linux/cage linux/tools.sh linux/steam.sh $(find linux/system linux/steam -type f | sort) | sha256sum)" ] || rm -f linux/system.img linux/tools.img linux/steam.img; } && tools/linux-image.sh </dev/null >/tmp/testpc.log 2>&1 && cat linux/base.sh linux/cage linux/tools.sh linux/steam.sh $(find linux/system linux/steam -type f | sort) | sha256sum >$R/image.of && ./build.sh </dev/null >/tmp/testpc.log 2>&1 || { tail -5 /tmp/testpc.log; die "It could not be built."; }; echo "$(git log -1 --format='%h %s') is built." ;;
firefox)
    p=$(curl -fsSI 'https://download.mozilla.org/?product=firefox-latest-ssl&os=linux64&lang=en-US' | tr -d '\r' | sed -n 's/^[Ll]ocation: *https:\/\/[^/]*//p' | tail -1); case "$p" in /pub/firefox/releases/*.tar.xz) ;; *) die "Mozilla's answer was not understood." ;; esac
    v=${p#/pub/firefox/releases/}; v=${v%%/*}; d=$R/moz/pub/firefox/releases/$v; mkdir -p "$d/linux-x86_64/en-US"; curl -fsS -o "$d/SHA256SUMS" "https://ftp.mozilla.org/pub/firefox/releases/$v/SHA256SUMS" && curl -fsS -o "$R/moz$p" "https://ftp.mozilla.org$p" || die "Firefox could not be fetched."
    [ "$(sha256sum "$R/moz$p" | cut -d' ' -f1)" = "$(sed -n "s|^\([0-9a-f]*\)  linux-x86_64/en-US/firefox-$v.tar.xz\$|\1|p" "$d/SHA256SUMS")" ] || die "The checksum of Firefox is wrong."; echo "Firefox $v is in $R/moz." ;;
copy) [[ "${2:-}" =~ ^[a-z0-9]+$ ]] || die "A name of small letters and digits, please."; [ -d $SRC/build ] || die "First: testpc.sh setup"; rm -rf "$R/w_$2"; cp -r --sparse=always $SRC "$R/w_$2" ;;
one) [ $# -ge 3 ] || die "testpc.sh one <copy> <test> [arguments]"; shift; c=$1 t=$2; [ -d "$R/w_$c" ] || "$0" copy "$c" || exit 1; one "$@" && echo "$c $t: ok" || { echo "$c $t: FAILED"; tail -6 "$R/w_$c/build/$t.log" | cut -c1-220; exit 1; } ;;
test) [ $# -ge 3 ] || die "testpc.sh test <copy> <test>..."; c=$2; shift 2; bad=0; for t in "$@"; do "$0" one "$c" "$t" || bad=1; done; exit $bad ;;
go) [ $# -ge 3 ] || die "testpc.sh go <branch> <copy>:<test>,<test>..."; "$0" update "$2" || exit 1; shift 2; for x in "$@"; do "$0" copy "${x%%:*}" || exit 1; done
    bad=0; for x in "$@"; do t=${x#*:}; [ -z "$t" ] || "$0" test "${x%%:*}" ${t//,/ } & done; for x in "$@"; do wait -n || bad=1; done; exit $bad ;;
*) sed -n '2,11s/^# \{0,1\}//p' "$0" ;;
esac
