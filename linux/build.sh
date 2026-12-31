#!/usr/bin/env bash
# Builds the Linux that runs beside sildenOS from its source:  linux/build.sh /path/to/linux-6.12.60        and the one for Steam:  linux/build.sh /path/to/linux-6.12.60 steam   (or pass: the one that may get a real PCI device)
# the one for Steam with an NVIDIA card, and NVIDIA's modules for it:  linux/build.sh /path/to/linux-6.12.60 nvidia /path/to/NVIDIA-kernel-module-source-<version>.tar.xz   (download.nvidia.com/XFree86/NVIDIA-kernel-module-source)
set -euo pipefail
H=$(cd "$(dirname "$0")" && pwd); cd "$1"; patch -p1 -N -r - < "$H/silden.patch" || true
make tinyconfig; ./scripts/kconfig/merge_config.sh -m .config "$H/silden.config"; add=${2:-}; [[ $add != nvidia ]] || add="steam pass nvidia"; for c in $add; do ./scripts/kconfig/merge_config.sh -m .config "$H/$c.config"; done; make olddefconfig
export KBUILD_BUILD_USER=silden KBUILD_BUILD_HOST=sildenOS; make -j"$(nproc)" bzImage; [[ ! ${2:-} ]] || cp arch/x86/boot/bzImage "$H/kernel-$2"
# NVIDIA's open modules (MIT and GPL), for exactly this kernel, and in exactly the version of the files that "steam install nvidia" fetches
if [[ ${2:-} == nvidia ]]; then . "$H/gpu/sum"; echo "$SOURCE  $3" | sha256sum -c; make -j"$(nproc)" modules; L=$PWD; M=$(mktemp -d); tar xf "$3" -C "$M" --strip-components=1; (cd "$M"; make modules -j"$(nproc)" SYSSRC="$L"); mkdir -p "$H/gpu/modules"
  for m in nvidia nvidia-uvm nvidia-modeset nvidia-drm; do strip --strip-debug -o "$M/$m.ko" "$M/kernel-open/$m.ko"; xz -9e -c "$M/$m.ko" > "$H/gpu/modules/$m.ko.xz"; done; cp "$M/COPYING" "$H/gpu/COPYING"; rm -rf "$M"; "$H/gpu.sh"; fi
[[ ! ${2:-} ]] || exit 0
 cp arch/x86/boot/bzImage "$H/kernel"
"$H/test.sh"
