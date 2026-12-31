#!/usr/bin/env bash
# Makes linux/system.img, the Linux programs behind the WEB tab: everything Firefox needs, but not Firefox itself, which sildenOS
# fetches from Mozilla when the button is pressed, and what Discord's own program needs beside that (libnss3, libatomic1). Built from Ubuntu 24.04's packages, with their versions in linux/packages.txt.
# Needs root, mmdebstrap and squashfs-tools. Only needed to change or renew the image: a finished one is included.
set -euo pipefail
cd "$(dirname "$0")"; say() { printf '\e[33m==>\e[0m %s\n' "$*"; }
[[ $EUID == 0 ]] || { echo "needs root"; exit 1; }
W=$(mktemp -d "${TMPDIR:-/var/tmp}/silden-base.XXXXXX"); R=$W/root; trap '[[ $W == */silden-base.* ]] && rm -rf --one-file-system "$W"' EXIT
export DEBIAN_FRONTEND=noninteractive; M=http://archive.ubuntu.com/ubuntu
P=bash,dash,coreutils,util-linux,mount,e2fsprogs,iproute2,udev,seatd,cage,wl-clipboard,diffutils,dbus,dbus-daemon,dbus-bin,procps,sed,grep,hostname,passwd,curl,ca-certificates,xz-utils,bzip2,tar,gzip,tzdata,libc-bin,mawk
P+=,libgtk-3-0t64,libdbus-1-3,libasound2t64,pulseaudio,pulseaudio-utils,libx11-xcb1,libxt6t64,libxtst6,libxcomposite1,libxdamage1,libxrandr2,libxcursor1,libxi6,libpci3,libpixman-1-0,libnss3,libnspr4,libatomic1
P+=,fonts-dejavu-core,fonts-liberation,fonts-noto-color-emoji,xkb-data,adwaita-icon-theme,shared-mime-info,gsettings-desktop-schemas
say "unpacking the packages"
mmdebstrap --mode=root --variant=extract --extract-hook='ls "$1"/var/cache/apt/archives/*.deb | sed "s,.*/,,; s,%3a,:," > '"$PWD"'/packages.txt' --include=$P noble "$R" "deb $M noble main universe" "deb $M noble-updates main universe" "deb $M noble-security main universe" >"$W/log" 2>&1 || { tail -20 "$W/log"; exit 1; }
say "setting it up"
cp -r --remove-destination system/etc/. "$R/etc/"; mkdir -p "$R/silden" "$R"/{proc,sys,dev,run,tmp,home,var,etc/ssl/certs}; install -m 755 system/{init,install,session,clip,folders,filetest,soundtest,report} "$R/silden/"; install -m 644 system/{autoconfig.js,firefox.cfg} "$R/silden/"; install -m 755 cage "$R/usr/bin/cage"      # cage with cage.patch
cat "$R"/usr/share/ca-certificates/mozilla/*.crt > "$R/etc/ssl/certs/ca-certificates.crt"
# what the packages' own scripts would do
for c in "/usr/lib/x86_64-linux-gnu/gdk-pixbuf-2.0/gdk-pixbuf-query-loaders --update-cache" "/usr/lib/x86_64-linux-gnu/glib-2.0/glib-compile-schemas /usr/share/glib-2.0/schemas" "/usr/bin/update-mime-database /usr/share/mime"; do chroot "$R" $c || say "failed: $c"; done
mkdir -p "$R/usr/lib/locale"; [[ -d $R/usr/lib/locale/C.utf8 ]] || cp -r /usr/lib/locale/C.utf8 "$R/usr/lib/locale/"
say "packing"
rm -f system.img.new
mksquashfs "$R" system.img.new -comp zstd -Xcompression-level 19 -b 128K -noappend -no-xattrs -quiet -no-progress -wildcards -e 'boot/*' 'var/*' 'usr/share/doc' 'usr/share/doc-base' 'usr/share/man' 'usr/share/info' \
  'usr/share/locale' 'usr/share/lintian' 'usr/share/bug' 'usr/share/bash-completion' 'usr/share/zsh' 'usr/share/perl*' 'usr/lib/x86_64-linux-gnu/perl*' 'usr/lib/x86_64-linux-gnu/libLLVM*' 'usr/lib/x86_64-linux-gnu/dri' 'usr/lib/x86_64-linux-gnu/libgallium*' \
  'usr/lib/x86_64-linux-gnu/libz3*' 'usr/lib/x86_64-linux-gnu/libperl*' 'usr/share/icons/Adwaita/cursors' 'usr/lib/systemd/system' 'usr/lib/udev/hwdb.d' 'usr/share/zoneinfo/right' 'usr/share/zoneinfo/posix' 'usr/share/gtk-3.0/emoji' 'usr/include' 'usr/lib/firmware' 'usr/lib/modules' 'usr/share/fonts/truetype/liberation/*Narrow*' 'usr/bin/perl*' 'usr/bin/Xwayland' 'usr/lib/x86_64-linux-gnu/gconv' \
  'usr/share/icons/Humanity*' 'usr/share/iso-codes' 'usr/share/xml' 'usr/share/json' 'usr/lib/x86_64-linux-gnu/libgst*' 'usr/lib/x86_64-linux-gnu/gstreamer*' 'usr/lib/x86_64-linux-gnu/libfftw3*' 'usr/lib/x86_64-linux-gnu/alsa-lib' 'usr/share/pulseaudio' 'etc/alsa' 'usr/share/misc/pci.ids' 'usr/lib/systemd/systemd-networkd'
mv system.img.new system.img; say "done: $(du -h system.img | cut -f1), $(wc -l < packages.txt) packages"
