#!/usr/bin/env python3
"""A program writes thousands of small files, as Steam does when it updates itself, and reads many of them at once while they are still on their way to the disk (dq_read() in src/kernel/lxfs.c): under another name first, written over,
made shorter and longer, renamed. All of them must be right, at once and after a new start, and the PC must go on meanwhile. With SIZE=40G /home is on STDfs, otherwise on FAT. Needs gcc.    tests/vm/lxmany.py"""
from vm import *
from ffdisk import disk, prepare, put, ok, clean
import re
prepare('none'); D = B/'lxm'; D.mkdir(exist_ok=True)
(D/'m.c').write_text(r'''
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include <errno.h>
#include <sys/stat.h>
enum { N = 2500, MAX = 300000 }; static unsigned char w[MAX], r[MAX]; static int ver[N], len[N]; static unsigned s_ = 7; static unsigned rnd(unsigned n) { s_ ^= s_ << 13; s_ ^= s_ >> 17; s_ ^= s_ << 5; return s_ % n; }
static void name(char *o, int i) { sprintf(o, "/home/.firefox/many/d%d/File %d.Dat", i % 20, i); }
static void fill(int i, int v, int n) { unsigned x = i * 7919 + v * 104729 + 1; int k; for (k = 0; k < n; k++) x = x * 1103515245 + 12345, w[k] = x >> 16; }
static void bad(const char *s, int i) { printf("WRONG: %s, file %d version %d length %d errno %d\n", s, i, ver[i], len[i], errno); fflush(stdout); _exit(1); }
static void wr(const char *p, int n, int fl, int i) { int f = open(p, O_WRONLY | O_CREAT | fl, 0600), k, d = 0; if (f < 0) bad("open", i); while (d < n) { k = write(f, w + d, n - d > 7000 ? 7000 : n - d); if (k <= 0) bad("write", i); d += k; } close(f); }
static void look(int i) { char p[200]; int f, n = 0, k; name(p, i); if (!ver[i]) return; if ((f = open(p, O_RDONLY)) < 0) bad("is not there", i); while ((k = read(f, r + n, MAX - n)) > 0) n += k; close(f); if (n != len[i]) { printf("%d bytes\n", n); bad("its length", i); } fill(i, ver[i] & 0xffff, n); if (ver[i] >> 16) memset(w + (ver[i] >> 16), 0, n - (ver[i] >> 16)); if (memcmp(w, r, n)) { for (k = 0; w[k] == r[k]; k++); printf("byte %d of %d\n", k, n); bad("its contents", i); } }
int main(int c, char **v) { char p[200], q[200]; int i, k, round; struct timespec a, b; double top = 0, t; FILE *l;
    if (c > 1) { if (!(l = fopen("/home/mlist.txt", "r"))) return 2; for (i = 0; i < N; i++) if (fscanf(l, "%d %d", &ver[i], &len[i]) != 2) return 3; for (i = 0; i < N; i++) look(i); printf("the disk has all of them\n"); return 0; }
    mkdir("/home/.firefox", 0700); mkdir("/home/.firefox/many", 0700); for (i = 0; i < 20; i++) sprintf(p, "/home/.firefox/many/d%d", i), mkdir(p, 0700);
    for (round = 1; round <= 2; round++) for (i = 0; i < N; i++) { if (round == 2 && rnd(3)) continue; name(p, i); len[i] = rnd(8) ? rnd(30000) + 1 : rnd(MAX - 1) + 1; ver[i] = round; fill(i, round, len[i]);
        if (rnd(2)) { sprintf(q, "%s.tmp%d", p, round); wr(q, len[i], O_TRUNC, i); if (rename(q, p)) bad("rename", i); } else wr(p, len[i], O_TRUNC, i);
        if (!rnd(6) && len[i] > 9000) { k = rnd(len[i] - 1) + 1; if (truncate(p, k)) bad("shorter", i); len[i] = k; if (rnd(2)) { int z = k + rnd(20000); if (truncate(p, z)) bad("longer", i); ver[i] |= k << 16 > 0 && k < 32768 ? k << 16 : 0; if (!(ver[i] >> 16)) { if (truncate(p, k)) bad("shorter again", i); } else len[i] = z; } }
        clock_gettime(CLOCK_MONOTONIC, &a); look(rnd(round == 1 ? i + 1 : N)); if (i > 600) look(i - 500 - rnd(100)); clock_gettime(CLOCK_MONOTONIC, &b); t = (b.tv_sec - a.tv_sec) * 1e3 + (b.tv_nsec - a.tv_nsec) / 1e6; if (t > top) top = t; }
    printf("written, the longest look took %d ms\n", (int)top); fflush(stdout); for (i = 0; i < N; i++) look(i); l = fopen("/home/mlist.txt", "w"); for (i = 0; i < N; i++) fprintf(l, "%d %d\n", ver[i], len[i]); fclose(l); printf("all of them are right\n"); return 0; }
''')
subprocess.run(['gcc', '-O1', '-w', '-static', '-o', str(D/'m'), str(D/'m.c')], check=True); subprocess.run(['mmd', '-D', 's', '-i', disk(), '::/programs'], capture_output=True); put('/programs/m', (D/'m').read_bytes())
def start(): v = VM('disk', '--mem', '4000', '--kbd', 'ps2'); v.wait('READY', 300); v.wait('$ ', 60); v.run('keymap us', '$ ', 120); return v
def run(c, want, t):
    n = len(v.text()); t0 = time.time(); v.type(c + '\n')
    while time.time() - t0 < t and want not in v.text()[n:] and 'WRONG' not in v.text()[n:]: time.sleep(.3)
    o = clean(v.text()[n:]); assert want in o and 'could not be' not in o, o[-2500:]; print('       %s: %.0f s' % (c, time.time() - t0)); return o
v = start(); o = run('run /programs/m', 'all of them are right', 900); print('      ', re.findall(r'written, .*', o)); ok('thousands of files, read while they are on their way')
time.sleep(4); o = clean(v.text()); slow = [int(x) for x in re.findall(r"slow: .* took (\d+) ms", o)]; print('       pauses of the main core:', sorted(slow)[-5:])
run('run /programs/m check', 'the disk has all of them', 300); v.quit(); v = start(); run('run /programs/m check', 'the disk has all of them', 300); ok('and after a new start'); assert 'could not be' not in v.text(); v.quit(); assert sum(slow) < 4000, slow      # 2.22: 45 seconds of them in all
ok('the PC goes on meanwhile'); print('ALL PASSED')
