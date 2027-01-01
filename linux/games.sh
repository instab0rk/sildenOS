#!/usr/bin/env bash
# Makes linux/games.img: what Steam and Wine need besides what Firefox needs: an X server (Xwayland), drawing with OpenGL and Vulkan (Mesa, also by the processor alone), Python for Proton's
# script. It lies over system.img (src/kernel/lxfs.c), so only what is not in there, or is different, is in it. Nothing of Valve's is in it, nor Wine: Steam brings those itself.
# From Ubuntu 24.04's packages, with their versions in linux/games-packages.txt; libwayland, for Wine 11, from Debian 13. Needs root, mmdebstrap, squashfs-tools and system.img,
# and cargo, clang, libxcb1-dev and libxcb-cursor-dev for xwayland-satellite (https://github.com/Supreeeme/xwayland-satellite, MPL-2.0, unchanged): it gives each window of a program for X11 a window of its own in sildenOS.
set -euo pipefail
cd "$(dirname "$0")"; say() { printf '\e[33m==>\e[0m %s\n' "$*"; }
[[ $EUID == 0 ]] || { echo "needs root"; exit 1; }; [[ -s system.img ]] || { echo "needs linux/system.img: tools/linux-image.sh"; exit 1; }
W=$(mktemp -d "${TMPDIR:-/var/tmp}/silden-base.XXXXXX"); R=$W/root; trap '[[ $W == */silden-base.* ]] && rm -rf --one-file-system "$W"' EXIT
export DEBIAN_FRONTEND=noninteractive; M=http://archive.ubuntu.com/ubuntu; eval "$(grep -E '^P\+?=' base.sh)"      # the same packages as in there, and:
P+=,xwayland,xkb-data,x11-xkb-utils,libgl1,libglx-mesa0,libegl1,libegl-mesa0,libgles2,libgl1-mesa-dri,libgbm1,mesa-vulkan-drivers,libvulkan1,python3,libsdl2-2.0-0,libopenal1,libudev1,xz-utils,unzip,file,libcups2t64,libnss3,libgnutls30t64,libpulse0,libfreetype6,libfontconfig1,lsof,libxcb-cursor0,x11-utils
say "unpacking the packages"
mmdebstrap --mode=root --variant=extract --extract-hook='ls "$1"/var/cache/apt/archives/*.deb | sed "s,.*/,,; s,%3a,:," > '"$PWD"'/games-packages.txt' --include=$P noble "$R" "deb $M noble main universe" "deb $M noble-updates main universe" "deb $M noble-security main universe" >"$W/log" 2>&1 || { tail -20 "$W/log"; exit 1; }
# Wine 11 asks for a newer libwayland than Ubuntu 24.04 has (1.23). It needs nothing but the C library
while read -r sum f; do curl -fsSL -o "$W/w.deb" "https://deb.debian.org/debian/pool/main/w/wayland/$f"; echo "$sum  $W/w.deb" | sha256sum -c --quiet; dpkg-deb -x "$W/w.deb" "$W/w"; rm -rf "$W/w/usr/share"; cp -a "$W/w/." "$R/"; rm -rf "$W/w"; echo "$f" >> games-packages.txt; done <<'L'
d1607e1db1a7c5378a2e5c6ae7b20f64dc6acf134f953d84a7f5204b74339f33 libwayland-client0_1.23.1-3_amd64.deb
26fccae2b1228744de0cad6c688550b8d13cd4e8d4ccf0cfdae015634ece673f libwayland-cursor0_1.23.1-3_amd64.deb
7c5c3429028b39b9432792db08cb218c43891df439ebc648b83ebee676a80ec5 libwayland-egl1_1.23.1-3_amd64.deb
L
rm -f "$R"/usr/lib/x86_64-linux-gnu/libwayland-client.so.0.22.0 "$R"/usr/lib/x86_64-linux-gnu/libwayland-cursor.so.0.22.0 "$R"/usr/lib/x86_64-linux-gnu/libwayland-egl.so.1.22.0
say "building xwayland-satellite"
C=b07912ded57dfbddfc1621cfafddcf88b4912f07; mkdir "$W/s"; curl -fsSL -o "$W/s.tgz" "https://codeload.github.com/Supreeeme/xwayland-satellite/tar.gz/$C"; echo "929a38bfe7b76b5021badebd7d015e78404c1dc66cb677a9e6bced92e2e810f8  $W/s.tgz" | sha256sum -c --quiet
tar xf "$W/s.tgz" -C "$W/s" --strip-components=1; chmod 755 "$W"; [[ -z ${SUDO_USER:-} ]] || chown -R "$SUDO_USER" "$W/s"      # not as root when somebody else has asked: cargo is theirs
${SUDO_USER:+sudo -u "$SUDO_USER" -H} bash -c 'export PATH="$HOME/.cargo/bin:$PATH"; cd "$1" && cargo build --release --locked' - "$W/s" >"$W/log" 2>&1 || { tail -20 "$W/log"; exit 1; }
install -Dm755 "$W/s/target/release/xwayland-satellite" "$R/usr/bin/xwayland-satellite"; strip "$R/usr/bin/xwayland-satellite"; echo "xwayland-satellite $C" >> games-packages.txt
say "setting it up"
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
L=$R/usr/lib/x86_64-linux-gnu; rm -rf "$R"/{boot,var,proc,sys,dev,run,tmp,home,media,mnt,opt,srv,root}
rm -rf "$R"/usr/share/{doc,doc-base,man,info,locale,lintian,bug,bash-completion,zsh,perl*,icons,iso-codes,xml,json,mime,fonts,gdb,applications,glib-2.0,alsa,pulseaudio,polkit-1,systemd,gtk-3.0,gtk-4.0,misc/pci.ids,gcc,apport,python3/runtime.d} \
  "$L"/{perl*,libperl*,libgst*,gstreamer*,libfftw3*} "$R"/usr/lib/{systemd,udev,firmware,modules,python3.12/test,python3.12/idlelib,python3.12/ensurepip,python3.12/pydoc_data,python3.12/sitecustomize.py} "$R"/usr/bin/perl* "$R"/etc/{fonts,pulse,hostname,resolv.conf,rmt,alsa,systemd,init.d,cron.d,cron.daily,apt,python3*} \
  "$L"/libvulkan_{gfxstream,asahi,panfrost,freedreno,broadcom,powervr*}.so "$R"/usr/share/vulkan/icd.d/{gfxstream,asahi,panfrost,freedreno,broadcom,powervr*}*.json
G=$L/gconv; [[ ! -d $G ]] || find "$G" -name "*.so" ! -name "CP1252.so" ! -name "ISO8859-1*.so" ! -name "UTF-*.so" ! -name "UNICODE.so" ! -name "SJIS.so" ! -name "BIG5.so" ! -name "GBK.so" ! -name "EUC-KR.so" -delete
find "$R" -name __pycache__ -prune -exec rm -rf {} +; find "$R" -type d -empty -delete
rm -f games.img.new
mksquashfs "$R" games.img.new -comp zstd -Xcompression-level 19 -b 128K -noappend -no-xattrs -quiet -no-progress
[[ -z ${KEEP:-} ]] || du -xah "$R" | sort -rh | sed -n '1,60p'
mv games.img.new games.img; say "done: $(du -h games.img | cut -f1), $(wc -l < games-packages.txt) packages"
