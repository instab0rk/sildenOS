#!/bin/bash
# Builds the two programs that let Discord see a screen, into src/share, from where sildenOS copies them to /home/.discord/share: linux/share/build.sh [where to]
# Needs gcc and the headers of PipeWire 1.4 and D-Bus (Debian: libpipewire-0.3-dev, libspa-0.2-dev, libdbus-1-dev), or PW= and DB= with the folders where those packages lie unpacked. Only headers: nothing of PipeWire is in the result.
set -euo pipefail; cd "$(dirname "$0")/../.."; O=${1:-src/share}; mkdir -p "$O"
P="-I${PW:-}/usr/include/spa-0.2 -I${PW:-}/usr/include/pipewire-0.3"; D="-I${DB:-}/usr/include/dbus-1.0 -I${DB:-}/usr/lib/x86_64-linux-gnu/dbus-1.0/include"; W="-Wall -Wno-misleading-indentation"
gcc -O3 $W -shared -fPIC -fvisibility=hidden -s $P -Wl,-soname,libpipewire-0.3.so.0 -o "$O/libpipewire-0.3.so.0" linux/share/pipewire.c -lpthread
gcc -O2 $W -s $D -o "$O/silden-portal" linux/share/portal.c -l:libdbus-1.so.3
ls -l "$O"
