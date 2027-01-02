/* Looks into an STDfs from Linux, without changing it:   gcc -DSTDFS_TEST -Itests/host -O1 -w -o /tmp/stdfs_look tests/host/stdfs_look.c
 * stdfs_look <disk or image> check | ls [folder] | cat <file>        finds the partition by itself */
#include "../../src/kernel/stdfs.c"
#include <unistd.h>
#include <fcntl.h>
/* reading ahead and the work of several threads: not here */
int ssd_begin(EFI_BLK *b, u64 lba, u64 n, void *p) { return 0; } int ssd_end(void) { return 0; } int parallel_free(void) { return 0; } void parallel(void (*f)(void *, int), void *a, int n) { int i; for (i = 0; i < n; i++) f(a, i); }
static int fd; static u64 size; static void committed(u64 g) {}
static EFI_STATUS d_read(void *t, u32 m, u64 l, u64 n, void *p) { return pread(fd, p, n, l * 512) == (long)n ? 0 : E_(7); } static EFI_STATUS d_no(void *t, u32 m, u64 l, u64 n, void *p) { return E_(8); } static EFI_STATUS d_flush(void *t) { return 0; }
static BLK_MEDIA med; static EFI_BLK blk = { 1, &med, 0, d_read, d_no, d_flush }; static void w16_(u16 *o, const char *s) { while (*s) { int c = (u8)*s++; if (c >= 0xE0) c = (c & 15) << 12 | (s[0] & 63) << 6 | (s[1] & 63), s += 2; else if (c >= 0xC0) c = (c & 31) << 6 | (*s++ & 63); *o++ = c == '/' ? '\\' : c; } *o = 0; }
int main(int c, char **v) {
    static u8 g[17408]; static const u8 kind[16] = { 0x53, 0x54, 0x44, 0x66, 0x73, 0x00, 0x4f, 0x4d, 0x9b, 0x1e, 0x73, 0x69, 0x6c, 0x64, 0x65, 0x6e }; char why[200]; EFI_FILE *r = 0, *f; int i; u16 w[600]; u64 n, o[4]; if (c < 3 || (fd = open(v[1], O_RDONLY)) < 0) return 2; size = lseek(fd, 0, SEEK_END); med.BlockSize = 512; med.Present = med.ReadOnly = 1; med.LastBlock = size / 512 - 1; pread(fd, g, sizeof g, 0);
    for (i = 0; i < 128 && !r; i++) { u8 *e = g + 1024 + i * 128; if (!memcmp(e, kind, 16) && !(r = stdfs_open(&blk, *(u64 *)(e + 32), (*(u64 *)(e + 40) - *(u64 *)(e + 32) + 1) / 8, 1, why, 200))) { printf("not opened: %s\n", why); return 1; } } if (!r) { printf("no STDfs partition\n"); return 1; }
    if (!strcmp(v[2], "check")) { i = stdfs_check(r, 1, o, why, 200); printf(i ? "%s\n" : "clean: ", why); printf("%llu files, %llu folders, %llu bytes\n", o[0], o[1], o[2]); return i != 0; } w16_(w, c > 3 ? v[3] : "/"); if (EFI_ERR(r->Open(r, &f, w, 1, 0))) { printf("not there\n"); return 1; }
    if (!strcmp(v[2], "ls")) { u64 b[100]; EFI_FILE_INFO *x = (void *)b; u8 t[800]; for (;;) { n = sizeof b; if (f->Read(f, &n, x) || !n) return 0; t[name8(x->Name, t)] = 0; printf("%12llu %s%s\n", x->FileSize, t, x->Attr & 16 ? "/" : ""); } } for (;;) { static u8 b[1 << 20]; n = sizeof b; if (f->Read(f, &n, b)) return 1; if (!n) return 0; fwrite(b, 1, n, stdout); }
}
