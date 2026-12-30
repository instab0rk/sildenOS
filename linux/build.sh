#!/usr/bin/env bash
# Builds the Linux that runs beside sildenOS from its source:  linux/build.sh /path/to/linux-6.12.60        and the one for Steam:  linux/build.sh /path/to/linux-6.12.60 steam
set -euo pipefail
H=$(cd "$(dirname "$0")" && pwd); cd "$1"; patch -p1 -N -r - < "$H/silden.patch" || true
make tinyconfig; ./scripts/kconfig/merge_config.sh -m .config "$H/silden.config"; [[ ${2:-} != steam ]] || ./scripts/kconfig/merge_config.sh -m .config "$H/steam.config"; make olddefconfig
export KBUILD_BUILD_USER=silden KBUILD_BUILD_HOST=sildenOS; make -j"$(nproc)" bzImage; [[ ${2:-} != steam ]] || { cp arch/x86/boot/bzImage "$H/kernel-steam"; exit; }; cp arch/x86/boot/bzImage "$H/kernel"
"$H/test.sh"
