/* src/kernel/ntfs.c on an image: "tree <image>" writes every file with its size and a sum, "rot <image> <n>" turns bytes over in what describes the files, n times: nothing may crash or hang. See ntfs_test.sh */
#define NTFS_TEST
#include <sys/mman.h>
#include "../../src/kernel/ntfs.c"
#include <assert.h>
static void committed(u64 gen) { (void)gen; }
static u8 *disk; static u64 dsize, nread; static BLK_MEDIA med; static u64 rng = 88172645463325252ULL; static u64 rnd(u64 n) { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return rng % n; }
static EFI_STATUS d_read(void *t, u32 m, u64 l, u64 n, void *p) { assert(!(n % med.BlockSize) && n <= BIG && l * med.BlockSize + n <= dsize); nread++; memcpy(p, disk + l * med.BlockSize, n); return 0; }
static EFI_STATUS d_write(void *t, u32 m, u64 l, u64 n, void *p) { abort(); } static EFI_BLK blk = { 1, &med, 0, d_read, d_write, 0 };
static u64 pulled = NONE; static void *proto(EFI_HANDLE h, EFI_GUID g) { if (nread < pulled) return &blk; blk.Media = 0; blk.Read = 0; return 0; }      /* pulled out after so many reads: whoever looks into it now crashes */
static void utf(char *o, const u16 *s) { for (; *s; s++) { u32 c = *s; if (c >= 0xD800 && c < 0xDC00 && s[1]) c = 0x10000 + ((c - 0xD800) << 10) + (*++s - 0xDC00); if (c < 0x80) *o++ = c; else if (c < 0x800) *o++ = 0xC0 | c >> 6, *o++ = 0x80 | (c & 63); else if (c < 0x10000) *o++ = 0xE0 | c >> 12, *o++ = 0x80 | (c >> 6 & 63), *o++ = 0x80 | (c & 63); else *o++ = 0xF0 | c >> 18, *o++ = 0x80 | (c >> 12 & 63), *o++ = 0x80 | (c >> 6 & 63), *o++ = 0x80 | (c & 63); } *o = 0; }
static int quiet, files, budget; static u8 buf[300000];
static void tree(EFI_FILE *d, const char *path, int deep) {
    u64 b[100], n; EFI_FILE_INFO *i = (void *)b; EFI_STATUS r; if (deep > 12) return;
    for (;;) {
        EFI_FILE *f; char nm[900], p[8000]; if (budget && !--budget) return; n = 88; r = d->Read(d, &n, i); if (EFI_ERR(r) && n == 700) n = sizeof b, r = d->Read(d, &n, i); if (EFI_ERR(r)) { if (!quiet) printf("damaged: %s\n", path); return; } if (!n) return;      /* first with too little room: nothing may be left out */
        utf(nm, i->Name); if (strlen(path) + strlen(nm) > 7000) return; sprintf(p, "%s/%s", path, nm); r = d->Open(d, &f, i->Name, 1, 0); if (EFI_ERR(r)) { if (!quiet) printf("closed: %s\n", p); continue; }
        if (i->Attr & 0x10) { if (!quiet) printf("dir: %s\n", p); tree(f, p, deep + 1); }
        else { u64 sum = 14695981039346656037ULL, len = 0, k, limit = quiet ? 4 << 20 : NONE; for (;;) { n = 1 + rnd(quiet ? 100000 : sizeof buf); r = f->Read(f, &n, buf); if (EFI_ERR(r)) { if (!quiet) printf("unreadable: %s\n", p); break; } if (!n) break; for (k = 0; k < n; k++) sum = (sum ^ buf[k]) * 1099511628211ULL; len += n; if (len > limit) break; }
            for (k = 0; k < 6 && len && !quiet; k++) { u64 at = rnd(len), m = 0; static u8 b2[70000]; n = 1 + rnd(65000); f->SetPosition(f, at); assert(!f->Read(f, &n, buf)); while (m < n) { u64 q = 1 + rnd(9000); if (q > n - m) q = n - m; f->SetPosition(f, at + m); assert(!f->Read(f, &q, b2) && q); assert(!memcmp(b2, buf + m, q)); m += q; } }
            if (!quiet) printf("file: %s %llu %016llx\n", p, len, sum); files++; }
        f->Close(f);
    }
}
int main(int c, char **v) {
    FILE *f = fopen(v[2], "rb"); int dirty; EFI_FILE *r; u64 b[80], n = sizeof b; char l[200]; EFI_GUID g = G_FSINFO; fseeko(f, 0, SEEK_END); dsize = ftello(f); disk = mmap(0, dsize, PROT_READ | PROT_WRITE, MAP_PRIVATE, fileno(f), 0); med.BlockSize = c > 3 && !strcmp(v[1], "tree") ? atoi(v[3]) : 512; med.Present = 1; med.LastBlock = dsize / med.BlockSize - 1;
    if (!strcmp(v[1], "tree")) { if (!(r = ntfs_open(0, &blk, &dirty))) { printf("not opened\n"); return 1; } r->GetInfo(r, &g, &n, b); utf(l, ((EFI_FS_INFO *)b)->Label); printf("label: %s free %llu dirty %d\n", l, ((EFI_FS_INFO *)b)->FreeSpace, dirty); tree(r, "", 0); ntfs_shut(r); return 0; }
    { int k, times = atoi(v[3]), opened = 0; u64 mft = *(u64 *)(disk + 48) * disk[13] * 512, x; static struct { u64 at; u8 was; } un[64]; static u64 idx[1 << 20]; int ni = 0; for (x = 0; x < dsize && ni < 1 << 20; x += 4096) if (!memcmp(disk + x, "INDX", 4) || !memcmp(disk + x, "FILE", 4)) idx[ni++] = x; quiet = 1; if (c > 4) rng ^= strtoull(v[4], 0, 10) * 0x9E3779B97F4A7C15ULL;
      for (k = 0; k < times; k++) { int i, m = 1 + (int)rnd(40), w = (int)rnd(8); for (i = 0; i < m; i++) { u64 a = !w ? rnd(84) : w < 4 ? mft + rnd(16 * 1024) : idx[rnd(ni)] + rnd(4096); static const u8 odd_[] = { 0, 1, 0xff, 0x7f, 0x80 }; un[i].at = a; un[i].was = disk[a]; disk[a] = rnd(2) ? odd_[rnd(5)] : disk[a] ^ 1 << rnd(8); }
        budget = 3000; if ((r = ntfs_open(0, &blk, &dirty))) { opened++; tree(r, "", 0); ntfs_shut(r); } while (i--) disk[un[i].at] = un[i].was; }
      for (k = 0; k < times; k++) { nread = 0; pulled = 1 + rnd(k % 2 ? 40 : 4000); budget = 3000; if ((r = ntfs_open(0, &blk, &dirty))) { tree(r, "", 0); ntfs_shut(r); } blk.Media = &med; blk.Read = d_read; pulled = NONE; }
      printf("%d times damaged, %d of them opened, %d files read, and %d times pulled out: nothing crashed\n", times, opened, files, times); } return 0;
}
