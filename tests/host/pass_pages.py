#!/usr/bin/env python3
"""Do the IOMMU's tables reach for all memory of a Linux that has a real device? The functions come out of src/kernel/pass.c as they are, and are tried with 128 MB to 128 GB.   tests/host/pass_pages.py [pass.c]"""
import pathlib, re, subprocess, sys, tempfile
R = pathlib.Path(__file__).resolve().parent.parent.parent; s = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else R/'src/kernel/pass.c').read_text()
page = re.search(r'^static u64 \*pt_page\(void\).*$', s, re.M)[0]; dma = re.search(r'^int pass_dma\(.*?^}', s, re.M | re.S)[0]; most = re.search(r'I\.most = ([^;]+);', s)[1]; first = re.search(r'I\.npt = (\d+);', s)[1]; f = re.search(r'^static int pt_most\(.*$', s, re.M)
c = '''#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
typedef uint64_t u64; static struct { u64 *pt; int npt, most; } I;
''' + (f[0] if f else '') + '\n' + page + '\n' + dma + '''
static u64 walk(u64 g) { u64 *t = I.pt; int l; for (l = 3; l > 0; l--) { u64 e = t[g >> (12 + 9 * l) & 511]; if (!e) return 0; t = (u64 *)(e & 0xFFFFFFFFFF000ULL); } return t[g >> 12 & 511] & 0xFFFFFFFFFF000ULL; }
static int one(u64 mb) {
    u64 u, n = mb / 2, low = 1536; int bad = 0; I.most = ''' + most + '''; I.npt = ''' + first + '''; if (posix_memalign((void **)&I.pt, 4096, (size_t)I.most * 4096)) return 1; { char *p = (char *)I.pt; size_t i; for (i = 0; i < (size_t)I.most * 4096; i++) p[i] = 0; }
#define G(u) ((u) < low ? (u) * 0x200000ULL : ((u) - low) * 0x200000ULL + (1ULL << 32))
    for (u = 0; u < n; u++) if (!pass_dma(G(u), (u + 5000) * 0x200000ULL)) { printf("%llu MB: only %llu\\n", (unsigned long long)mb, (unsigned long long)u * 2); bad = 1; break; }
    if (!bad) for (u = 0; u < n; u++) if (walk(G(u) + 0x1234000 % 0x200000) != (u + 5000) * 0x200000ULL + 0x1234000 % 0x200000) { printf("%llu MB: a wrong address\\n", (unsigned long long)mb); bad = 1; break; }
    if (!bad && walk(G(n))) printf("%llu MB: more than its own\\n", (unsigned long long)mb), bad = 1; if (mb == 16010 && !bad) printf("16010 MB: %d of %d pages\\n", I.npt, I.most); free(I.pt); return bad; }
int main(void) { static const u64 m[] = { 128, 1024, 2048, 3072, 3074, 4498, 8192, 12288, 13998, 14000, 16010, 16384, 24576, 29900, 32768, 48000, 65536, 131072 }; int i, bad = 0; for (i = 0; i < 18; i++) bad |= one(m[i]); puts(bad ? "FAILED" : "ALL PASSED"); return bad; }
'''
with tempfile.TemporaryDirectory() as d:
    p = pathlib.Path(d); (p/'t.c').write_text(c); subprocess.run(['gcc', '-O1', '-w', '-o', str(p/'t'), str(p/'t.c')], check=True); sys.exit(subprocess.run([str(p/'t')]).returncode)
