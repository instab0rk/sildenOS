#!/usr/bin/env bash
# Builds the Linux that runs beside SildenOS from its source:  linux/build.sh /path/to/linux-6.12.60
set -euo pipefail
H=$(cd "$(dirname "$0")" && pwd); cd "$1"; patch -p1 -N -r - < "$H/silden.patch" || true
make tinyconfig; ./scripts/kconfig/merge_config.sh -m .config "$H/silden.config"; make olddefconfig; make -j"$(nproc)" bzImage; cp arch/x86/boot/bzImage "$H/kernel"
"$H/test.sh"
