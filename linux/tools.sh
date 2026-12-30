#!/usr/bin/env bash
# Makes linux/tools.img: git, gcc, Python and more, for "tools install" in sildenOS (src/kernel/update.c). It lies over system.img (lxfs.c), so only what is not
# in there, or is different, is in it. From Ubuntu 24.04's packages, with their versions in linux/tools-packages.txt. Needs root, mmdebstrap, squashfs-tools and system.img.
set -euo pipefail
cd "$(dirname "$0")"; say() { printf '\e[33m==>\e[0m %s\n' "$*"; }
[[ $EUID == 0 ]] || { echo "needs root"; exit 1; }; [[ -s system.img ]] || { echo "needs linux/system.img: tools/linux-image.sh"; exit 1; }
W=$(mktemp -d "${TMPDIR:-/var/tmp}/silden-base.XXXXXX"); R=$W/root; trap '[[ $W == */silden-base.* ]] && rm -rf --one-file-system "$W"' EXIT
export DEBIAN_FRONTEND=noninteractive; M=http://archive.ubuntu.com/ubuntu; eval "$(grep -E '^P\+?=' base.sh)"      # the same packages as in there, and:
P+=,git,gcc,g++,libc6-dev,make,patch,python3,python3-cryptography,openssh-client,less,zip,unzip,mtools,xorriso,gdisk,debianutils
say "unpacking the packages"
mmdebstrap --mode=root --variant=extract --extract-hook='ls "$1"/var/cache/apt/archives/*.deb | sed "s,.*/,,; s,%3a,:," > '"$PWD"'/tools-packages.txt' --include=$P noble "$R" "deb $M noble main universe" "deb $M noble-updates main universe" "deb $M noble-security main universe" >"$W/log" 2>&1 || { tail -20 "$W/log"; exit 1; }
say "setting it up"
l() { [[ -e $R/usr/bin/$2 || -L $R/usr/bin/$2 ]] || ln -s "$1" "$R/usr/bin/$2"; }; l gcc cc; l g++ c++; l mawk awk; l which.debianutils which; l less pager
# git shall not look for a program that is not there, nor go on in the background when it has ended
printf '[gc]\n\tautoDetach = false\n[maintenance]\n\tautoDetach = false\n[core]\n\tpager = cat\n[init]\n\tdefaultBranch = main\n[advice]\n\tdefaultBranchName = false\n' > "$R/etc/gitconfig"
unsquashfs -q -n -d "$W/base" system.img >/dev/null
python3 - "$R" "$W/base" <<'P'
import filecmp, os, sys
new, base = sys.argv[1:]; gone = 0
for d, dirs, files in os.walk(new, topdown=False):
    for f in files + [x for x in dirs if os.path.islink(os.path.join(d, x))]:
        a = os.path.join(d, f); b = os.path.join(base, os.path.relpath(a, new))
        if not os.path.lexists(b): continue
        if os.path.islink(a) or os.path.islink(b): same = os.path.islink(a) and os.path.islink(b) and os.readlink(a) == os.readlink(b)
        else: same = os.path.isfile(a) and os.path.isfile(b) and filecmp.cmp(a, b, False)
        if same or os.path.relpath(a, new).startswith('etc/ssl/'): os.unlink(a); gone += 1
print(f'    {gone} files are in system.img already')
P
say "packing"
rm -rf "$R"/{boot,var,proc,sys,dev,run,tmp,home,media,mnt,opt,srv,root}; X=$R/usr/lib/gcc/x86_64-linux-gnu/13
rm -rf "$R"/usr/share/{doc,doc-base,man,info,locale,lintian,bug,bash-completion,zsh,perl*,icons,iso-codes,xml,json,mime,fonts,gitweb,gdb,applications,glib-2.0,X11,alsa,pulseaudio,polkit-1,systemd,gtk-3.0,gtk-4.0,misc/pci.ids,gcc} "$R"/usr/share/git-core/contrib \
  "$R"/usr/lib/x86_64-linux-gnu/{perl*,libperl*,libLLVM*,dri,libgallium*,libz3*,libgst*,gstreamer*,libfftw3*,alsa-lib} "$R"/usr/lib/{systemd,udev,firmware,modules,python3.12/test,valgrind} "$R"/usr/bin/{perl*,Xwayland,*lto-dump*,*gp-*,*-gold,*dwp} "$R"/etc/{alsa,systemd,init.d,cron.d,cron.daily} \
  "$R"/usr/libexec/gcc/x86_64-linux-gnu/13/{lto1,lto-dump} "$X"/{lib{a,l,t,ub,hwa}san*,*.spec} "$R"/usr/lib/x86_64-linux-gnu/lib{a,l,t,ub,hwa}san*
G=$R/usr/lib/x86_64-linux-gnu/gconv; find "$G" -name "*.so" ! -name "IBM850.so" ! -name "IBM437.so" ! -name "CP1252.so" ! -name "ISO8859-1*.so" ! -name "UTF-*.so" ! -name "UNICODE.so" -delete      # mtools wants 850
find "$R" -name __pycache__ -prune -exec rm -rf {} +; find "$R" -type d -empty -delete
rm -f tools.img.new
mksquashfs "$R" tools.img.new -comp zstd -Xcompression-level 19 -b 128K -noappend -no-xattrs -quiet -no-progress
[[ -z ${KEEP:-} ]] || du -xah "$R" | sort -rh | sed -n '1,60p'
mv tools.img.new tools.img; say "done: $(du -h tools.img | cut -f1), $(wc -l < tools-packages.txt) packages"
