#!/usr/bin/env bash
# Makes linux/steam.img: what Steam and the games need from Linux (window server, 3D drawing, fonts, the libraries for 32-bit programs). Steam itself is not in it: it comes from Valve
# when it is installed. From Ubuntu 24.04's packages, their versions in linux/steam-packages.txt. Needs root, mmdebstrap and squashfs-tools.
set -euo pipefail
cd "$(dirname "$0")"; say() { printf '\e[33m==>\e[0m %s\n' "$*"; }
[[ $EUID == 0 ]] || { echo "needs root"; exit 1; }
W=$(mktemp -d "${TMPDIR:-/var/tmp}/silden-steam.XXXXXX"); R=$W/root; trap '[[ $W == */silden-steam.* ]] && rm -rf --one-file-system "$W"' EXIT
export DEBIAN_FRONTEND=noninteractive; M=http://archive.ubuntu.com/ubuntu
P=bash,dash,coreutils,findutils,util-linux,mount,e2fsprogs,iproute2,udev,seatd,labwc,xwayland,wl-clipboard,diffutils,dbus,dbus-daemon,dbus-bin,dbus-user-session,procps,psmisc,sed,grep,hostname,passwd,curl,ca-certificates,xz-utils,zstd,bzip2,tar,gzip,dpkg,file,tzdata,libc-bin,mawk,perl-base,python3-minimal,python3
P+=,pulseaudio,pulseaudio-utils,x11-utils,x11-xserver-utils,xdg-utils,xdg-user-dirs,xterm,zenity,bubblewrap,lsof,pciutils,mesa-utils,vulkan-tools,fonts-dejavu-core,fonts-liberation,xkb-data,adwaita-icon-theme,shared-mime-info
# for both kinds of programs
for l in libc6 libstdc++6 libgcc-s1 libgl1 libgl1-mesa-dri libglx-mesa0 libegl1 libegl-mesa0 libgbm1 libvulkan1 mesa-vulkan-drivers libx11-6 libx11-xcb1 libxext6 libxrandr2 libxinerama1 libxi6 libxcursor1 libxss1 libxtst6 libxcomposite1 libxdamage1 libxfixes3 libsm6 libice6 \
  libasound2t64 libasound2-plugins libpulse0 libdbus-1-3 libudev1 libfontconfig1 libfreetype6 libnss3 libgtk-3-0t64 libglib2.0-0t64 zlib1g libcurl4t64 libusb-1.0-0 libva2 libva-x11-2 libva-drm2 libbz2-1.0 libdrm2; do P+=,$l:amd64,$l:i386; done
say "unpacking the packages"
mmdebstrap --mode=root --variant=extract --architectures=amd64,i386 --extract-hook='ls "$1"/var/cache/apt/archives/*.deb | sed "s,.*/,,; s,%3a,:," > '"$PWD"'/steam-packages.txt' --include=$P noble "$R" "deb $M noble main universe" "deb $M noble-updates main universe" "deb $M noble-security main universe"
say "setting it up"
cp -r --remove-destination system/etc/. "$R/etc/"; mkdir -p "$R/silden" "$R"/{proc,sys,dev,run,tmp,home,var,etc/ssl/certs}; install -m 755 steam/{init,session,start,games,library,progress,why} "$R/silden/"; install -m 755 system/clip "$R/silden/"
# steam/pictures.c, for both kinds of programs: the pictures of a graphics card without a screen. Built with the compiler of the same Ubuntu, so that it fits its C library. Not loaded without such a card
mmdebstrap --mode=root --variant=extract --include=base-files,gcc-multilib,libvulkan-dev,libxcb-shm0-dev noble "$W/cc" "deb $M noble main universe" "deb $M noble-updates main universe"; mkdir -p "$W/cc/tmp"; ln -sfn usr/lib32 "$W/cc/lib32"; ln -sf ../lib32/ld-linux.so.2 "$W/cc/usr/lib/"; cp steam/pictures.c "$W/cc/tmp/"
for a in 64:x86_64 32:i386; do chroot "$W/cc" gcc -m${a%:*} -O2 -Wall -Wno-misleading-indentation -shared -fPIC -fvisibility=hidden -s -o /tmp/p.so /tmp/pictures.c; install -m 644 "$W/cc/tmp/p.so" "$R/usr/lib/${a#*:}-linux-gnu/libsilden_pictures.so"; done
[[ -z ${D3D:-} ]] || { cp ../tests/host/pictures_test.c "$W/cc/tmp/"; chroot "$W/cc" gcc -O2 -s -o /tmp/pictures_test /tmp/pictures_test.c -lvulkan -lxcb; cp "$W/cc/tmp/pictures_test" ../tests/linux/pictures_stress.py "$R/silden/"; }      # only for tests
rm -rf --one-file-system "$W/cc"
mkdir -p "$R/usr/share/vulkan/implicit_layer.d"; install -m 644 steam/pictures.json "$R/usr/share/vulkan/implicit_layer.d/silden_pictures.json"
ln -sf mawk "$R/usr/bin/awk"                                          # Steam's script needs it; the link is made by a script of the package, and those do not run here
cat "$R"/usr/share/ca-certificates/mozilla/*.crt > "$R/etc/ssl/certs/ca-certificates.crt"
for a in x86_64 i386; do for c in "/usr/lib/$a-linux-gnu/gdk-pixbuf-2.0/gdk-pixbuf-query-loaders --update-cache"; do chroot "$R" $c || say "failed: $c"; done; done
for c in "/usr/bin/glib-compile-schemas /usr/share/glib-2.0/schemas" "/usr/lib/x86_64-linux-gnu/glib-2.0/glib-compile-schemas /usr/share/glib-2.0/schemas" "/usr/bin/update-mime-database /usr/share/mime" "/sbin/ldconfig"; do chroot "$R" $c 2>/dev/null || :; done
mkdir -p "$R/usr/lib/locale"; [[ -d $R/usr/lib/locale/C.utf8 ]] || cp -r /usr/lib/locale/C.utf8 "$R/usr/lib/locale/"
chmod u+s "$R/usr/bin/bwrap" 2>/dev/null || :
# drawing is the processor's work here (lavapipe): the drivers of real chips only find a screen they do not understand, and one of them crashes there
find "$R/usr/share/vulkan/icd.d" -name '*.json' ! -name 'lvp_icd*' -delete; ls "$R/usr/share/vulkan/icd.d"; cat "$R"/usr/share/vulkan/icd.d/*; rm -f "$R"/usr/lib/*/libvulkan_{asahi,gfxstream,intel,intel_hasvk,nouveau,radeon,virtio}.so
for b in d3d64.exe d3d32.exe d3d12.exe; do [[ -e ${D3D:-/nonexistent}/$b ]] && cp "$D3D/$b" "$R/silden/"; done
say "packing"
rm -f steam.img.new
mksquashfs "$R" steam.img.new -comp zstd -Xcompression-level 19 -b 256K -noappend -quiet -no-progress -wildcards -e 'boot/*' 'var/*' 'usr/share/doc' 'usr/share/man' 'usr/share/info' 'usr/share/locale' 'usr/share/lintian' 'usr/include' 'usr/share/icons/Humanity*'
mv steam.img.new steam.img; say "done: $(du -h steam.img | cut -f1), $(wc -l < steam-packages.txt) packages"
