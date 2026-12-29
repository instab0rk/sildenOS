#!/usr/bin/env python3
"""The queue through which Firefox's files go to the disk (src/kernel/lxfs.c): a program does thousands of random things to files in /home/.firefox and knows what has to come out. It asks at once,
then a second run asks the disk, and a third one after a new start. With SIZE=40G /home is on STDfs, otherwise on FAT.    tests/vm/lxqueue.py [seed]"""
from vm import *
import sys; seed = next((a for a in sys.argv[1:] if a.isdigit()), '1'); sys.argv = [a for a in sys.argv if not a.isdigit()]
from ffdisk import disk, prepare, put
prepare('none'); D = B/'lxq'; D.mkdir(exist_ok=True)
(D/'q.c').write_text(r'''
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <dirent.h>
#include <sys/mman.h>
#include <sys/stat.h>
enum { N = 48, MAX = 700000 }; static struct { int on, size; unsigned char *d; } f[N]; static char p[N][100]; static unsigned char *t; static int op, fd[N];
static unsigned r_ = 1; static unsigned rnd(unsigned n) { r_ ^= r_ << 13; r_ ^= r_ >> 17; r_ ^= r_ << 5; return r_ % n; }
static unsigned sum(const unsigned char *d, int n) { unsigned h = 5381; while (n--) h = h * 33 ^ *d++; return h; }
static void die(const char *w, int i) { printf("WRONG at %d: %s, file %d %s, errno %d\n", op, w, i, p[i], errno); fflush(stdout); _exit(1); }
static void look(int i) { struct stat s; int k, x, n = 0; if (stat(p[i], &s)) { if (f[i].on) die("is not there", i); return; } if (!f[i].on) die("should not be there", i); if (s.st_size != f[i].size) die("its size", i); if ((k = open(p[i], O_RDONLY)) < 0) die("open", i); while ((x = read(k, t + n, MAX + 1 - n)) > 0) n += x; close(k); if (n != f[i].size) die("its length", i); if (memcmp(t, f[i].d, n)) { for (x = 0; t[x] == f[i].d[x]; x++); printf("byte %d of %d\n", x, n); die("its contents", i); } }
static void folders(void) { int d, i, n, m; for (d = 0; d < 6; d++) { char q[100]; DIR *o; struct dirent *e; sprintf(q, "/home/.firefox/q/d%d", d); if (!(o = opendir(q))) die("a folder", d); n = m = 0; while ((e = readdir(o))) if (e->d_name[0] != '.') n++; closedir(o); for (i = 0; i < N; i++) if (i % 6 == d) m += f[i].on; if (n != m) { printf("%d instead of %d\n", n, m); die("the names in a folder", d); } } }
int main(int c, char **v) {
    int i, j, k, n; t = malloc(MAX + 4096); for (i = 0; i < N; i++) f[i].d = calloc(1, MAX + 4096), sprintf(p[i], "/home/.firefox/q/d%d/file %d.dat", i % 6, i), fd[i] = -1;
    if (!strcmp(v[1], "check")) { FILE *m = fopen("/home/qlist.txt", "r"); unsigned h; if (!m) return 3; for (i = 0; i < N; i++) { struct stat s; if (fscanf(m, "%d %d %u", &f[i].on, &f[i].size, &h) != 3) return 4; if (stat(p[i], &s)) { if (f[i].on) die("is not on the disk", i); continue; } if (!f[i].on) die("is on the disk", i); if (s.st_size != f[i].size) die("its size on the disk", i); k = open(p[i], O_RDONLY); for (n = 0; (j = read(k, t + n, MAX + 1 - n)) > 0; n += j); close(k); if (n != f[i].size || sum(t, n) != h) die("its contents on the disk", i); } folders(); printf("the disk has all of it\n"); return 0; }
    r_ = atoi(v[1]) * 7919 + 1; mkdir("/home/.firefox", 0700); if (mkdir("/home/.firefox/q", 0700)) die("mkdir", 0); for (i = 0; i < 6; i++) { char q[100]; sprintf(q, "/home/.firefox/q/d%d", i); if (mkdir(q, 0700)) die("mkdir", i); }
    for (op = 0; op < atoi(v[2]); op++) { i = rnd(N); switch (rnd(12)) {
        case 0: case 1: case 2: case 3: { int at = rnd(4) ? rnd(f[i].size + 1) : rnd(MAX / 2), e; n = rnd(3) ? rnd(6000) + 1 : rnd(MAX / 3) + 1; if (at + n > MAX) n = MAX - at; k = fd[i] >= 0 ? fd[i] : open(p[i], O_RDWR | O_CREAT, 0600); if (k < 0) die("open to write", i); if (!f[i].on) f[i].on = 1, f[i].size = 0, memset(f[i].d, 0, MAX); for (j = 0; j < n; j++) f[i].d[at + j] = rnd(256); if (pwrite(k, f[i].d + at, n, at) != n) die("write", i); if (at + n > f[i].size) f[i].size = at + n; if (rnd(3) == 0 && fsync(k)) die("fsync", i); if (fd[i] < 0) { if (rnd(4)) close(k); else fd[i] = k; } break; }
        case 4: if (fd[i] >= 0) close(fd[i]), fd[i] = -1; break;
        case 5: if (f[i].on) { if (fd[i] >= 0) close(fd[i]), fd[i] = -1; if (unlink(p[i])) die("unlink", i); f[i].on = 0; memset(f[i].d, 0, MAX); f[i].size = 0; } break;
        case 6: case 7: j = rnd(N); if (j != i && f[i].on) { void *d = f[j].d; if (fd[i] >= 0) close(fd[i]), fd[i] = -1; if (fd[j] >= 0) close(fd[j]), fd[j] = -1; if (rename(p[i], p[j])) die("rename", i); f[j] = f[i]; f[i].d = d; f[i].on = f[i].size = 0; memset(d, 0, MAX); if (rnd(2)) look(j), look(i); } break;
        case 8: if (f[i].on) { n = rnd(3) ? rnd(f[i].size + 1) : rnd(MAX); if (truncate(p[i], n)) die("truncate", i); if (n < f[i].size) memset(f[i].d + n, 0, f[i].size - n); f[i].size = n; } break;
        case 9: if (f[i].on && f[i].size > 5000) { unsigned char *m; int at = rnd(f[i].size / 4096) * 4096; if ((k = open(p[i], O_RDWR)) < 0) die("open to map", i); m = mmap(0, 4096, 3, MAP_SHARED, k, at); if (m == MAP_FAILED) die("mmap", i); for (j = 0; j < 100; j++) n = rnd(4096), n = at + n < f[i].size ? n : 0, m[n] = f[i].d[at + n] = rnd(256); munmap(m, 4096); close(k); } break;
        case 10: look(i); break; case 11: if (!rnd(6)) folders(); break; } }
    for (i = 0; i < N; i++) if (fd[i] >= 0 && rnd(2)) close(fd[i]); for (i = 0; i < N; i++) look(i); folders(); { FILE *m = fopen("/home/qlist.txt", "w"); for (n = i = 0; i < N; i++) n += f[i].on, fprintf(m, "%d %d %u\n", f[i].on, f[i].size, sum(f[i].d, f[i].size)); fclose(m); } printf("%d things done, %d files\n", op, n); return 0;
}
''')
subprocess.run(['gcc', '-O1', '-w', '-static', '-o', str(D/'q'), str(D/'q.c')], check=True); subprocess.run(['mmd', '-D', 's', '-i', disk(), '::/programs'], capture_output=True); put('/programs/q', (D/'q').read_bytes()); v = VM('disk', '--mem', '2000'); v.wait('READY', 300); v.wait('$ ', 60); v.run('keymap us', '$ ', 120)
def run(a, want, t):
    n = len(v.text()); v.type(f'run /programs/q {a}\n'); e = time.time() + t
    while time.time() < e and want not in v.text()[n:] and 'WRONG' not in v.text()[n:]: time.sleep(.3)
    o = v.text()[n:]; assert want in o and 'could not be' not in o, o[-1500:]; print('  ok  ', a, '->', want, flush=True); time.sleep(1)
run(f'{seed} 6000', 'things done', 300); run('check', 'the disk has all of it', 90); v.quit(); v = VM('disk', '--mem', '2000'); v.wait('READY', 300); v.wait('$ ', 60); run('check', 'the disk has all of it', 90); assert 'could not be' not in v.text(); v.quit(); print('ALL PASSED')
