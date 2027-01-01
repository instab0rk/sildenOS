#!/usr/bin/env python3
"""driver.elf, linked for one address with its relocations kept (ld --emit-relocs), becomes driver.snv, which src/kernel/nv.c puts anywhere below 2 GB: "SNV1", then as 32 bits base, bytes in the file, bytes in memory,
number of places to correct, entry, size when unpacked; then with zstd: the bytes, and the places (distance to the one before * 2, + 1 for one of 64 bits)."""
import struct, subprocess, sys
b = open(sys.argv[1], 'rb').read(); entry, ph, sh = struct.unpack_from('<QQQ', b, 24); pe, pn, se, sn = struct.unpack_from('<HHHH', b, 54)
S = [struct.unpack_from('<IIQQQQIIQQ', b, sh + i * se) for i in range(sn)]; L = [p for p in (struct.unpack_from('<IIQQQQQQ', b, ph + i * pe) for i in range(pn)) if p[0] == 1]
base = min(p[3] for p in L) & ~4095; end = max(p[3] + p[6] for p in L); full = max(p[3] + p[5] for p in L) - base; img = bytearray(full)
for p in L: img[p[3] - base:p[3] - base + p[5]] = b[p[2]:p[2] + p[5]]
at = {}
for s in S:
    if s[1] != 4 or not S[s[7]][2] & 2: continue                                   # relocations for something that is in memory
    for o in range(s[4], s[4] + s[5], 24):
        w, t = struct.unpack_from('<QQ', b, o)[0:2]; t &= 0xffffffff
        if t in (2, 4, 0): continue                                                # relative: right wherever it is
        if t not in (1, 10, 11): sys.exit(f'a relocation of type {t} at {w:x}')
        at[w - base] = t == 1
last = 0; r = bytearray()
for w in sorted(at): d = w - last; last = w; r += struct.pack('<I', d * 2 + at[w])
raw = bytes(img) + bytes(-len(img) % 4) + bytes(r); quick = len(sys.argv) > 3
try:                                                                          # Python 3.14 brings it along; otherwise the program zstd
    from compression import zstd; P = zstd.CompressionParameter; z = zstd.compress(raw, options={P.compression_level: 3} if quick else {P.compression_level: 19, P.enable_long_distance_matching: 1, P.window_log: 27})
except ImportError: z = subprocess.run(['zstd', '-3', '--no-check', '-c'] if quick else ['zstd', '-19', '--ultra', '--long=27', '-T0', '--no-check', '-c'], input=raw, capture_output=True, check=True).stdout
open(sys.argv[2], 'wb').write(b'SNV1' + struct.pack('<IIIIII', base, len(img) + -len(img) % 4, (end - base + 4095) & ~4095, len(at), entry - base, len(raw)) + z); print(f'{sys.argv[2]}: {len(z) >> 10} KB, {end - base >> 10} KB in memory, {len(at)} places to correct')
