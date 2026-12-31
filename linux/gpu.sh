#!/usr/bin/env bash
# Makes linux/gpu.img, the small first part of the Linux that gets the NVIDIA card: linux/gpu/* and NVIDIA's open kernel modules, which linux/build.sh <linux> nvidia <modules' source> has put into linux/gpu/modules.
# Nothing of NVIDIA's other files is in it (steam install nvidia fetches them from NVIDIA)
set -euo pipefail
cd "$(dirname "$0")"; . gpu/sum; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; gcc -O2 -static -s -w -DVERSION="\"$VERSION\"" -o "$T/init" gpu/first.c
python3 - "$T/init" "$VERSION" <<'PY'
import sys, lzma, glob, os
b = b''; n = 0
def add(name, mode, data=b'', dev=(0, 0)):
    global b, n; n += 1; f = [n, mode, 0, 0, 1, 0, len(data), 0, 0, dev[0], dev[1], len(name) + 1, 0]; h = b'070701' + b''.join(b'%08X' % x for x in f) + name.encode() + b'\0'; h += b'\0' * (-len(h) % 4); b += h + data + b'\0' * (-len(data) % 4)
rd = lambda f: open(f, 'rb').read(); mods = {}
if not os.path.exists('gpu/modules/nvidia.ko.xz'):                              # not built here: they are taken out of the gpu.img that there is
    o = lzma.decompress(rd('gpu.img')); i = 0
    while o[i:i + 6] == b'070701':
        f = [int(o[i + 6 + k * 8:i + 14 + k * 8], 16) for k in range(13)]; name = o[i + 110:i + 109 + f[11]].decode(); i = i + 110 + f[11] + 3 & ~3
        if name.endswith('.ko'): mods[name] = o[i:i + f[6]]
        if name == 'gpu/version' and o[i:i + f[6]].decode().strip() != sys.argv[2]: sys.exit('gpu.img has modules of another version: linux/build.sh <linux> nvidia <source>')
        i = i + f[6] + 3 & ~3
for d in ('dev', 'gpu'): add(d, 0o40755)
add('dev/console', 0o20600, dev=(5, 1)); add('init', 0o100755, rd(sys.argv[1])); add('gpu/version', 0o100644, sys.argv[2].encode() + b'\n')
for f in ('init', 'guard', 'install', 'pretend', 'load', 'end', 'sum'): add('gpu/' + f, 0o100755, rd('gpu/' + f))
for f in ('nvidia', 'nvidia-uvm', 'nvidia-modeset', 'nvidia-drm'): add(f'gpu/{f}.ko', 0o100644, mods[f'gpu/{f}.ko'] if mods else lzma.decompress(rd(f'gpu/modules/{f}.ko.xz')))
add('gpu/COPYING', 0o100644, rd('gpu/COPYING')); add('TRAILER!!!', 0); open('gpu.img', 'wb').write(lzma.compress(b, format=lzma.FORMAT_XZ, check=lzma.CHECK_CRC32, filters=[{'id': lzma.FILTER_X86}, {'id': lzma.FILTER_LZMA2, 'preset': 9 | lzma.PRESET_EXTREME, 'dict_size': 1 << 25}]))
PY
ls -la gpu.img
