#!/usr/bin/env bash
# packs init.c, the test program, for the small Linux
set -euo pipefail
cd "$(dirname "$0")"; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; gcc -O2 -static -pthread -s -o "$T/init" init.c
python3 - "$T/init" <<'PY'
import sys, gzip
b = b''; n = 0
def add(name, mode, data=b'', dev=(0, 0)):
    global b, n; n += 1; f = [n, mode, 0, 0, 1, 0, len(data), 0, 0, dev[0], dev[1], len(name) + 1, 0]; h = b'070701' + b''.join(b'%08X' % x for x in f) + name.encode() + b'\0'; h += b'\0' * (-len(h) % 4); b += h + data + b'\0' * (-len(data) % 4)
for d in ('dev', 'proc', 'sys', 'tmp'): add(d, 0o40755)
add('dev/console', 0o20600, dev=(5, 1)); add('init', 0o100755, open(sys.argv[1], 'rb').read()); add('TRAILER!!!', 0)
open('test.img', 'wb').write(gzip.compress(b, 9, mtime=0))
PY
ls -la test.img
