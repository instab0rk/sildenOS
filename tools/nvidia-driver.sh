#!/usr/bin/env bash
# nvidia/driver.snv for a release: fetches NVIDIA's open kernel modules (MIT and GPL) from NVIDIA, in the version of linux/gpu/sum and only with that checksum, builds their two parts that no Linux is needed for, and puts
# sildenOS's side around them (nvidia/build.sh). Who built it, where and when does not stand in it. Needs gcc, g++, make, python3, zstd, xz; about two minutes.
#   tools/nvidia-driver.sh [the source that is here already, .tar.xz]
set -euo pipefail
cd "$(dirname "$0")/.."; . linux/gpu/sum; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; N=NVIDIA-kernel-module-source-$VERSION; F=${1:-$T/src.tar.xz}
[[ -n ${1:-} ]] || curl -fsSL --retry 5 -o "$F" "https://download.nvidia.com/XFree86/NVIDIA-kernel-module-source/$N.tar.xz"
echo "$SOURCE  $F" | sha256sum -c --quiet; mkdir "$T/nv"; tar xf "$F" -C "$T/nv" --strip-components=1
for p in nvidia:nv-kernel.o nvidia-modeset:nv-modeset-kernel.o; do d=${p%%:*}; o=${p#*:}; echo "building $d"
  make -C "$T/nv/src/$d" -j"$(nproc)" NV_BUILD_USER=build NV_BUILD_HOST=sildenOS DATE='echo no date' > "$T/log" 2>&1 || { tail -20 "$T/log"; exit 1; }
  cp "$T/nv/src/$d/_out/Linux_x86_64/$o" "$T/nv/kernel-open/$d/$o"; done
nvidia/build.sh "$T/nv/kernel-open"; cmp "$T/nv/COPYING" linux/gpu/COPYING
