#!/usr/bin/env bash
# src/kernel/ntfs.c against ntfs-3g: every file of an image that is full of oddities must be the same. Then damaged images. Needs root, ntfs-3g and /dev/fuse.   tests/host/ntfs_test.sh [times]
set -euo pipefail; cd "$(dirname "$0")/../.."; T=$(mktemp -d); trap 'umount "$T/m" 2>/dev/null || :; rm -rf --one-file-system "$T"' EXIT; mkdir "$T/m"
gcc -Itests/host -O1 -g -fsanitize=address,undefined -fno-sanitize=alignment -w -o "$T/t" tests/host/ntfs_test.c
image() {  # name, options for mkntfs, letters for how much
  truncate -s "$3" "$T/$1"; mkntfs -q -F -Q -C -L "GAMES ÆØ" $2 "$T/$1" >/dev/null 2>&1; ntfs-3g -o compression "$T/$1" "$T/m"
  python3 - "$T/m" <<'P'
import os, random, sys
R = random.Random(7); m = sys.argv[1]; w = lambda p, d: (os.makedirs(os.path.dirname(f'{m}/{p}'), exist_ok=True), open(f'{m}/{p}', 'wb').write(d))
for n in (0, 1, 500, 700, 4095, 4096, 4097, 65536, 3000001): w(f'sizes/{n}.bin', R.randbytes(n))
w('Größe Ελλ 游戏 🎮/' + 'n' * 240 + '.txt', b'long'); w('Case/MiXeD.TXT', b'x')
for i in range(3000): w(f'many/file number {i:05} with a longer name.dat', b'%d' % i)
for i in range(0, 3000, 3): os.remove(f'{m}/many/file number {i:05} with a longer name.dat')
# one after the other, a little each time: in very many pieces, so that the list of them does not fit into one record
fs = [open(f'{m}/pieces{k}', 'wb') for k in range(2)]; os.makedirs(f'{m}/fill')
for i in range(6000):
    for f in fs: f.write(R.randbytes(4096)); f.flush(); os.fsync(f.fileno()) if i % 50 == 0 else None
[f.close() for f in fs]
with open(f'{m}/holes', 'wb') as f:
    for i in range(400): f.seek(i * 300000 + R.randrange(9999)); f.write(R.randbytes(R.randrange(1, 9000)))
    f.truncate(130000000)
import struct
try:                                                                     # a folder whose new files are compressed
    os.makedirs(f'{m}/packed'); os.setxattr(f'{m}/packed', 'system.ntfs_attrib', struct.pack('<I', 0x810))
    t = b''.join(b'line %d of something that repeats, repeats, repeats\n' % (i % 977) for i in range(60000)); w('packed/text', t); w('packed/random', R.randbytes(700000)); w('packed/zeros', bytes(900000)); w('packed/mixed', b''.join(R.choice((bytes(70000), t[:50000], R.randbytes(30000))) for _ in range(60))); w('packed/short', b'abc' * 2000)
except OSError as e: print('no compression here:', e)
os.link(f'{m}/sizes/4097.bin', f'{m}/a second name'); os.makedirs(f'{m}/link')
t = 'C:\\sizes'.encode('utf-16le'); s = '\\??\\'.encode('utf-16le') + t; d = struct.pack('<HHHH', 0, len(s), len(s) + 2, len(t)) + s + b'\0\0' + t + b'\0\0'
os.setxattr(f'{m}/link', 'system.ntfs_reparse_data', struct.pack('<IHH', 0xA0000003, len(d), 0) + d)      # a junction, as Windows makes them
P
  sync; python3 - "$T/m" > "$T/want" <<'P'
import os, sys, subprocess
m = sys.argv[1]
for d, ds, fs in os.walk(m):
    for n in ds: p = f'{d}/{n}'; print(('closed: ' if os.path.islink(p) else 'dir: ') + p[len(m):])
    for n in fs: p = f'{d}/{n}'; print(p if not os.path.islink(p) else 'closed: ' + p[len(m):])
P
  local free; free=$(stat -f -c '%f %S' "$T/m" | awk '{print $1*$2}')
  # the sums, by the same program for the files as ntfs-3g reads them
  cat > "$T/sum.c" <<'C'
#include <stdio.h>
#include <string.h>
int main(int c, char **v) { static char l[9000]; static unsigned char b[1 << 20]; while (fgets(l, 9000, stdin)) { l[strcspn(l, "\n")] = 0; if (*l != '/') { puts(l); continue; } FILE *f = fopen(l, "rb"); unsigned long long s = 14695981039346656037ULL, n = 0; size_t k, i; while ((k = fread(b, 1, sizeof b, f))) { for (i = 0; i < k; i++) s = (s ^ b[i]) * 1099511628211ULL; n += k; } fclose(f); printf("file: %s %llu %016llx\n", l + strlen(v[1]), n, s); } }
C
  gcc -O2 -w -o "$T/sum" "$T/sum.c"; "$T/sum" "$T/m" < "$T/want" | sort > "$T/la"; umount "$T/m"; "$T/t" tree "$T/$1" ${4:-512} > "$T/b0"; head -1 "$T/b0"; tail -n +2 "$T/b0" | sort > "$T/lb"
  cmp "$T/la" "$T/lb" || { diff "$T/la" "$T/lb" | head -20 | cut -c1-300; exit 1; }; [[ $(head -1 "$T/b0") == "label: GAMES ÆØ free $free dirty 0" ]] || { echo "free space should be $free"; exit 1; }
  echo "ok   $1: $(wc -l < "$T/la") files and folders are the same, $(grep -c '^file: /packed' "$T/la" || :) of them compressed"; }
image a "-c 4096" 400M; image b "-c 65536" 700M; image c "-c 1024" 400M; image d "-c 4096 -s 4096" 400M 4096
N=${1:-300}; for i in 1 2 3 4; do timeout 100 "$T/t" rot "$T/a" "$N" $i & P[i]=$!; done; for i in 1 2 3 4; do wait ${P[i]}; done; echo "ALL PASSED"
