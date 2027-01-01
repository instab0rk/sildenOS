/* Reads the images as programs for Linux see them (src/kernel/sqfs.c, zstd.c), and compares every file and link with the folders that unsquashfs made of them.
     unsquashfs -d a linux/system.img; unsquashfs -d b linux/tools.img; gcc -O2 -w -DSQ_TEST -o t tests/host/sqfs_test.c; ./t linux/system.img a linux/tools.img b linux/games.img c */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64; typedef int16_t i16; typedef int32_t i32; typedef int64_t i64;
static struct { u64 mem_total; } sys = { 2ULL << 30 }; static u64 rdtsc_(void) { return 0; }
#define ZSTD_TEST
#include "../../src/kernel/zstd.c"
#include "../../src/kernel/sqfs.c"
static int fd[SQ_IMAGES]; static char *dir_[SQ_IMAGES]; static int nf, bad, only1;
static int raw(int im, u64 at, void *b, u64 n) { return pread(fd[im], b, n, at) == (ssize_t)n; }
static void walk(const SqNode *d, const char *p) {
    u32 at = 0, no; char nm[260], q[2000], r[2100], l[1100], m[1100]; int ty; SqNode n; struct stat s; static char seen[1];
    while (sq_list(d, &at, nm, &ty, &no)) { snprintf(q, sizeof q, "%s/%s", p, nm); nf++; if (!sq_find(d, nm, strlen(nm), &n)) { printf("not found: %s\n", q); bad++; continue; } if (n.no != no) printf("number: %s %u %u\n", q, n.no, no), bad++; only1 += n.im;
        snprintf(r, sizeof r, "%s%s", dir_[n.im], q); if (lstat(r, &s)) { printf("not in the folder: %s\n", r); bad++; continue; } if (n.type == 1) { walk(&n, q); continue; }
        if (n.type == 3) { int k = readlink(r, l, 1000); l[k < 0 ? 0 : k] = 0; now_((n.im + 1) % SQ_IMAGES); if (!sq_link(&n, m, sizeof m) || strcmp(l, m)) printf("link: %s\n", q), bad++; continue; } if (n.type != 2) continue;
        { u8 *a = malloc(s.st_size + 1), *b = malloc(s.st_size + 1); int f = open(r, O_RDONLY); i64 i, k; if (n.size != s.st_size) printf("size: %s\n", q), bad++; else { read(f, a, s.st_size); for (i = 0; i < s.st_size; i += 4096) { now_((n.im + 1) % SQ_IMAGES); k = sq_read(&n, i, b + i, 4096); if (k < 0 || memcmp(a + i, b + i, k)) { printf("%s %s at %lld of %lld, image %d\n", k < 0 ? "unreadable:" : "different:", q, (long long)i, (long long)s.st_size, n.im); bad++; break; } } } close(f); free(a); free(b); } }
}
int main(int c, char **v) { SqNode r; int i; sq_raw = raw; for (i = 0; i < SQ_IMAGES && i * 2 + 2 < c; i++) { fd[i] = open(v[i * 2 + 1], O_RDONLY); dir_[i] = v[i * 2 + 2]; if (!sq_mount(i)) { printf("%s cannot be read\n", v[i * 2 + 1]); return 1; } } if (!sq_root(&r, 1)) return 1; walk(&r, ""); printf("%d names, %d of the second image, %d wrong\n", nf, only1, bad); return bad != 0; }
