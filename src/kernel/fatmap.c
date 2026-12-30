/* Where a large file is on the disk. The firmware looks for every place in a file from the file's start, cluster by cluster, and the whole PC waits for it.
 * So for the files that Linux reads (vmdev.c) that is looked up once, and then they are read straight from the disk. The disk of Linux is written that way too: only
 * inside the file, whose size and place the firmware has settled before (fat_own). FAT32 only; everything that does not look right means "no map", and then
 * the firmware does it as before. (Microsoft's FAT specification of 2000: chapters 3 to 7) */
#include "kernel.h"
typedef struct { u32 at; u64 lba; } Run;                                       /* from which cluster of the file on, and where that is */
typedef struct { EFI_BLK *b; Run *r; int n; u32 clusters, per; u64 size; } Map; enum { MAPS = 6, RUNS = 60000 };
static Map map[MAPS]; static EFI_BLK *bk; static u32 bs, spc, fat0, data0, nclus; static u8 *fb; static u64 fb_at; enum { FB = 65536 };
static int get(u64 lba, void *to, u64 n) { return !EFI_ERR(bk->Read(bk, bk->Media->MediaId, lba, n, to)); }
static u32 next(u32 c) { u64 s = fat0 + (u64)c * 4 / FB * (FB / bs), left; if (fb_at != s) { left = data0 - s; fb_at = 0; if (!get(s, fb, left * bs < FB ? left * bs : FB)) return 0; fb_at = s; } return *(u32 *)(fb + (u64)c * 4 % FB) & 0x0FFFFFFF; }
static u64 lba_of(u32 c) { return data0 + (u64)(c - 2) * spc; }
/* the first cluster of a name in the folder that starts at cluster c. 0: not there */
static u32 look(u32 c, const char *name, int len, u8 *buf, u64 *size) {
    char l[264]; int i, k, seen = 0, turns = 0; u32 cb = spc * bs; l[0] = 0;
    for (; c >= 2 && c < nclus + 2 && turns < 4096; c = next(c), turns++) { if (!get(lba_of(c), buf, cb)) return 0;
        for (i = 0; i < (int)cb; i += 32) { u8 *e = buf + i; if (!e[0]) return 0; if (e[0] == 0xE5) { seen = 0; continue; }
            if (e[11] == 15) { static const u8 pos[] = { 1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30 }; int o = ((e[0] & 31) - 1) * 13; if (o < 0 || o > 247) { seen = 0; continue; } if (e[0] & 0x40) memset(l, 0, sizeof l), seen = 1; for (k = 0; k < 13; k++) { u16 x = *(u16 *)(e + pos[k]); l[o + k] = x == 0xFFFF ? 0 : x > 126 ? '?' : (char)x; } continue; }
            if (e[11] & 8) { seen = 0; continue; }
            if (!seen) { int o = 0; for (k = 0; k < 8 && e[k] != ' '; k++) l[o++] = e[k]; if (e[8] != ' ') { l[o++] = '.'; for (k = 8; k < 11 && e[k] != ' '; k++) l[o++] = e[k]; } l[o] = 0; } seen = 0;
            if ((int)strlen(l) == len && !strnicmp(l, name, len)) { *size = *(u32 *)(e + 28); return *(u16 *)(e + 20) << 16 | *(u16 *)(e + 26); } } }
    return 0;
}
void fat_unmap(int m) { free(map[m].r); memset(&map[m], 0, sizeof map[m]); }
/* 1: from now on fat_read(m, ...) can read it */
const char *own_path(const char *p, char *b, int n);
int fat_map(int m, const char *path) {
    EFI_LOADED *li = proto(IH, (EFI_GUID)G_LOADED); u8 *b = 0, *dir = 0; Map *d = &map[m]; u32 c, k = 0, last = 0; u64 size = 0; int ok = 0, max = 256; Run *r = 0; char other[600]; fat_unmap(m); path = own_path(path, other, sizeof other);
    if (!li || !(bk = proto(li->Device, (EFI_GUID)G_BLK)) || !bk->Media || !bk->Media->Present) return 0; bs = bk->Media->BlockSize; if (bs != 512 && bs != 4096) return 0; if (!(b = page_alloc(4096)) || (!fb && !(fb = page_alloc(FB)))) goto out; fb_at = 0;
    if (!get(0, b, bs) || b[510] != 0x55 || b[511] != 0xAA || *(u16 *)(b + 11) != bs || *(u16 *)(b + 17) || *(u16 *)(b + 22) || !b[13] || !*(u32 *)(b + 36)) goto out;
    spc = b[13]; fat0 = *(u16 *)(b + 14); data0 = fat0 + b[16] * *(u32 *)(b + 36); if (*(u32 *)(b + 32) <= data0 || spc * bs > 65536) goto out; nclus = (*(u32 *)(b + 32) - data0) / spc; c = *(u32 *)(b + 44); if (!(dir = page_alloc(65536))) goto out;
    while (*path) { const char *e; while (*path == '/') path++; for (e = path; *e && *e != '/'; e++); if (e == path) break; if (!(c = look(c, path, (int)(e - path), dir, &size))) goto out; path = e; }
    if (!size || !(r = malloc(max * sizeof *r))) goto out;
    for (; c >= 2 && c < nclus + 2; k++, last = c, c = next(c)) { if (k > nclus) goto out; if (!k || c != last + 1) { if (d->n == max) { Run *q; if (max >= RUNS || !(q = realloc(r, max * 4 * sizeof *r))) goto out; r = q; max *= 4; } r[d->n].at = k; r[d->n++].lba = lba_of(c); } }
    if (c < 0x0FFFFFF8 || (u64)k * spc * bs < size) goto out;                  /* it has to end as a file ends, and be long enough */
    d->b = bk; d->r = r; d->clusters = k; d->per = spc; d->size = size; r = 0; ok = 1; klog("disk: %d MB in %d pieces\n", (int)(size >> 20), d->n);
out: if (!ok) d->n = 0; free(r); if (b) page_free(b, 4096); if (dir) page_free(dir, 65536); return ok;
}
void fat_take(int m, int from) { fat_unmap(m); map[m] = map[from]; memset(&map[from], 0, sizeof map[from]); }
u64 fat_size(int m) { return map[m].n ? map[m].size : 0; }
/* the run that holds place p of the file; where it ends */
static int run_of(Map *d, u64 p, u64 *end) { u32 cb = d->per * d->b->Media->BlockSize, c = (u32)(p / cb); int lo = 0, hi = d->n - 1; while (lo < hi) { int k = (lo + hi + 1) / 2; if (d->r[k].at <= c) lo = k; else hi = k - 1; } *end = (u64)(lo + 1 < d->n ? d->r[lo + 1].at : d->clusters) * cb; return lo; }
/* p and n: whole clusters are not needed, whole blocks of the disk are. 1: done; 0: not here, ask the firmware */
static int io(int m, u64 p, void *to, u64 n, int write) {
    Map *d = &map[m]; u32 b, cb; u8 *t = to; if (!d->n) return 0; b = d->b->Media->BlockSize; cb = d->per * b; if (p + n > d->size || p % b || n % b || (d->b->Media->IoAlign > 1 && (u64)to % d->b->Media->IoAlign)) return 0;
    while (n) { u64 end, l, lba; int k = run_of(d, p, &end); l = end - p; if (l > n) l = n; lba = d->r[k].lba + (p - (u64)d->r[k].at * cb) / b;
        if (EFI_ERR(write ? d->b->Write(d->b, d->b->Media->MediaId, lba, l, t) : d->b->Read(d->b, d->b->Media->MediaId, lba, l, t))) return 0; p += l; t += l; n -= l; }
    return 1;
}
int fat_read(int m, u64 p, void *to, u64 n) { return io(m, p, to, n, 0); }
int fat_write(int m, u64 p, void *from, u64 n) { return io(m, p, from, n, 1); }
u32 fat_sum(int m) { Map *d = &map[m]; u8 *p = (u8 *)d; u32 h = 2166136261u; size_t i; if (!d->n) return 0; for (i = 0; i < sizeof *d; i++) h = (h ^ p[i]) * 16777619u; if (!mapped((u64)d->r)) return 0; for (p = (u8 *)d->r, i = 0; i < d->n * sizeof *d->r; i++) h = (h ^ p[i]) * 16777619u; return h | 1; }      /* is it still as it was? */
int fat_sync(int m) { return map[m].n && !EFI_ERR(map[m].b->Flush(map[m].b)); }
/* The firmware keeps pieces of the disk in its memory, 64 KB each, and may write a whole one back when something small beside our file changes. So only
 * those 128 KB of the disk are ours alone that lie completely in the file; whatever is beside another file goes through the firmware, always.
 * 1: ours, 0: the firmware's; *l: for how many of the n bytes from p on that holds */
enum { OURS = 131072 };
int fat_own(int m, u64 p, u64 n, u64 *l) {
    Map *d = &map[m]; u64 a, e, from, to, end; u32 b, cb; int k; *l = n; if (!d->n || p >= d->size) return 0; b = d->b->Media->BlockSize; cb = d->per * b; k = run_of(d, p, &end); a = (u64)d->r[k].at * cb;
    from = (d->r[k].lba - data0) * b; to = (from + (end - a)) / OURS * OURS; e = from; from = (from + OURS - 1) / OURS * OURS; if (end > d->size) end = d->size; if (n > end - p) *l = n = end - p; p = p - a + e;      /* from here on: places on the disk */
    if (from >= to || p >= to) return 0; if (p < from) { if (n > from - p) *l = from - p; return 0; } if (n > to - p) *l = to - p; return 1;
}
