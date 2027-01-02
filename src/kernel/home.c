/* Where /home is. On STDfs (stdfs.c), in a partition of its own behind the one that the firmware starts from; or, as before 1.77, on the FAT32 partition with everything else.
 * Two folders lead there: /home, and /system/trash, so that throwing something away is only another name for it. fs.c asks home_path().
 * Since 2.26 the source is there too: /src, and /system/snap/<name>/src of every snapshot that was made since then. Hundreds of small files each, which FAT is slow with, and which a power cut could leave half done. What stays on FAT: the boot
 * manager and the kernels, what both of them read before this volume is open, the password (safe mode does not open it, and has to ask), the settings, and the large images, which are read straight from the disk anyway.
 * "stdfs setup" makes the partition in the part of the disk that no partition uses, copies /home, compares every byte, and only then notes in /system/home.cfg which partition it is. The old folder stays. */
#include "kernel.h"
int stdfs_make(EFI_BLK *b, u64 base, u64 blocks, const u8 *uuid, const char *label); EFI_FILE *stdfs_open(EFI_BLK *b, u64 base, u64 blocks, int ro, char *why, int nwhy); int stdfs_rest(EFI_FILE *root, int now_); void stdfs_shut(EFI_FILE *root); const char *stdfs_facts(EFI_FILE *root, u64 *o); int stdfs_check(EFI_FILE *root, int deep, u64 *o, char *say, int nsay);
int copy_between(EFI_FILE *from, const char *src, EFI_FILE *to, const char *dst, int depth); int copy_tree(const char *a, const char *b, int quiet); int file_rename(const char *from, const char *to); EFI_FILE *file_open(const char *path, int write); int web_running(void); void web_goodbye(void); u64 rdtsc_(void); extern int *nobreak;
void notify(int col, const char *cmd, const char *title, const char *f, ...);
#define CFG "/system/home.cfg"
#define OLD "/home-before-stdfs"
EFI_FILE *home_root, *home_for; static char why_[120]; static const EFI_GUID gb = G_BLK, gd = G_DP; enum { MB = 1 << 20 };
static const u8 kind_[16] = { 0x53, 0x54, 0x44, 0x66, 0x73, 0x00, 0x4f, 0x4d, 0x9b, 0x1e, 0x73, 0x69, 0x6c, 0x64, 0x65, 0x6e };      /* the kind of partition: ours alone */
/* the folder a path is in on STDfs. home_for: the disk whose /home it is; the installer works on another one for a while */
static int in_(const char *a, const char *f) { int n = (int)strlen(f); return !strnicmp(a, f, n) && (!a[n] || a[n] == '/'); }
/* moved: /src is on STDfs. every: for a while all paths lead there (1), or none (-1). fats: the snapshots whose source is on FAT, as older versions made them; nfat -1: not looked at yet */
static int moved, every, nfat = -1; enum { FATS = 256 }; static char fats[FATS][32]; 
static void fats_now(void) { Entry *e; int i, n, was = every; char p[300]; nfat = 0; every = -1; n = list_dir("/system/snap", &e); for (i = 0; i < n; i++) if (e[i].dir && strlen(e[i].name) < 32 && nfat < FATS) { snprintf(p, sizeof p, "/system/snap/%s/src", e[i].name); if (exists(p) == 2) strcpy(fats[nfat++], e[i].name); } if (n >= 0) free(e); every = was; }
static int snap_here(const char *a);
/* the folder of a snapshot is on FAT; for its source it has to be here as well */
void home_above(const char *a) { char t[200], *q; if (every || !moved || strlen(a) > 190 || !snap_here(a)) return; strcpy(t, a); if (!(q = strchr(t + 13, '/'))) return; *q = 0; every = 1; make_dir(t); every = 0; }
void home_snap_gone(const char *d) { nfat = -1; if (!moved || !home_root || root != home_for || every) return; every = 1; if (exists(d)) remove_path(d); every = 0; }      /* a snapshot was deleted: nothing of it stays here */
static int snap_here(const char *a) { const char *n = a + 13, *q; int i, l; if (strnicmp(a, "/system/snap/", 13) || !(q = strchr(n, '/')) || !in_(q, "/src") || (l = (int)(q - n)) > 31) return 0; if (nfat < 0) fats_now(); for (i = 0; i < nfat; i++) if (!strnicmp(fats[i], n, l) && !fats[i][l]) return 0; return 1; }
int home_path(const char **a) { if (!home_root || root != home_for) return 0; if (every) return every > 0; if (moved && (in_(*a, "/src") || snap_here(*a))) return 1; if (in_(*a, "/home")) return 1; if (in_(*a, "/system/trash")) { *a += 7; return 1; } return 0; }

/* ---- the disk and its list of partitions (GPT: UEFI specification 2.10, chapter 5) ---- */
typedef struct { EFI_BLK *b; u32 bs; u8 *h, *e; u64 gap, ngap; } Disk_;
static int upto(EFI_DP *d) { int n = 0; while (d->Type != 0x7f && d->Type != 4 && d->Len >= 4) n += d->Len, d = (EFI_DP *)((u8 *)d + d->Len); return n; }
static EFI_BLK *whole(EFI_HANDLE part) {
    EFI_DP *me = proto(part, gd), *p; EFI_HANDLE *h; EFI_GUID g = gb; u64 n = 0, i; EFI_BLK *b, *r = 0; int l; if (!me || EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) return 0; l = upto(me);
    for (i = 0; i < n && !r; i++) if ((b = proto(h[i], gb)) && b->Media->Present && !b->Media->LogicalPartition && (p = proto(h[i], gd)) && upto(p) == l && !memcmp(p, me, l)) r = b; BS->FreePool(h); return r;
}
static int rd(Disk_ *d, u64 at, u32 n, void *p) { return !EFI_ERR(d->b->Read(d->b, d->b->Media->MediaId, at, n, p)); }
static int wr(Disk_ *d, u64 at, u32 n, void *p) { return !EFI_ERR(d->b->Write(d->b, d->b->Media->MediaId, at, n, p)); }
static void done_(Disk_ *d) { if (d->h) page_free(d->h, 4096); if (d->e) page_free(d->e, 16384); d->h = d->e = 0; }
static int head_ok(u8 *h, u64 at) { u8 t[92]; if (memcmp(h, "EFI PART", 8) || *(u32 *)(h + 12) != 92 || *(u64 *)(h + 24) != at || *(u32 *)(h + 80) != 128 || *(u32 *)(h + 84) != 128) return 0; memcpy(t, h, 92); *(u32 *)(t + 16) = 0; return crc32(0, t, 92) == *(u32 *)(h + 16); }
/* the list, and the largest part of the disk that is in none of them. 0: something is not as it should be, and then nothing is changed */
static int parts(EFI_HANDLE part, Disk_ *d) {
    u64 first, last, at; int i, again; memset(d, 0, sizeof *d); if (!(d->b = whole(part))) return 0; d->bs = d->b->Media->BlockSize; if (d->bs < 512 || d->bs > 4096 || !(d->h = page_alloc(4096)) || !(d->e = page_alloc(16384))) return 0;
    if (!rd(d, 1, d->bs, d->h) || !head_ok(d->h, 1) || !rd(d, *(u64 *)(d->h + 72), 16384, d->e) || crc32(0, d->e, 16384) != *(u32 *)(d->h + 88)) return 0; first = *(u64 *)(d->h + 40); last = *(u64 *)(d->h + 48); if (last > d->b->Media->LastBlock || first >= last) return 0;
    for (at = first; at <= last; at++) { u64 end = last; for (again = 1; again; ) for (again = i = 0; i < 128; i++) { u8 *e = d->e + i * 128; u64 a = *(u64 *)(e + 32), z = *(u64 *)(e + 40); if (!*(u64 *)e && !*(u64 *)(e + 8)) continue; if (a > z) return 0; if (at >= a && at <= z) at = z + 1, again = 1; } if (at > last) break; for (i = 0; i < 128; i++) { u8 *e = d->e + i * 128; u64 a = *(u64 *)(e + 32); if ((*(u64 *)e || *(u64 *)(e + 8)) && a > at && a - 1 < end) end = a - 1; } if (end - at + 1 > d->ngap) d->gap = at, d->ngap = end - at + 1; at = end; }
    { u64 one = MB / d->bs, a = (d->gap + one - 1) / one * one, z = (d->gap + d->ngap) / one * one; d->ngap = z > a ? z - a : 0; d->gap = a; } return 1;
}
static u8 *entry(Disk_ *d, const u8 *id) { int i; for (i = 0; i < 128; i++) if (!memcmp(d->e + i * 128, kind_, 16) && !memcmp(d->e + i * 128 + 16, id, 16)) return d->e + i * 128; return 0; }
/* one more in the list: first in the copy at the end of the disk, then in the one at the beginning. At any moment one of them is right */
static int add_part(Disk_ *d, u64 at, u64 n, const u8 *id) {
    u8 *e = 0, *h = page_alloc(4096); int i, ok = 1; const char *nm = "sildenOS home"; u64 other = *(u64 *)(d->h + 32); u32 sum; if (!h) return 0; for (i = 0; i < 128 && !e; i++) if (!*(u64 *)(d->e + i * 128) && !*(u64 *)(d->e + i * 128 + 8)) e = d->e + i * 128; if (!e || other <= *(u64 *)(d->h + 48) || other > d->b->Media->LastBlock) { page_free(h, 4096); return 0; }
    memset(e, 0, 128); memcpy(e, kind_, 16); memcpy(e + 16, id, 16); *(u64 *)(e + 32) = at; *(u64 *)(e + 40) = at + n - 1; for (i = 0; nm[i]; i++) e[56 + i * 2] = nm[i]; sum = crc32(0, d->e, 16384);
    for (i = 0; i < 2 && ok; i++) { u64 me = i ? 1 : other, tab = i ? *(u64 *)(d->h + 72) : other - 16384 / d->bs; memset(h, 0, 4096); memcpy(h, d->h, 92); *(u64 *)(h + 24) = me; *(u64 *)(h + 32) = i ? other : 1; *(u64 *)(h + 72) = tab; *(u32 *)(h + 88) = sum; *(u32 *)(h + 16) = 0; *(u32 *)(h + 16) = crc32(0, h, 92); ok = wr(d, tab, 16384, d->e) && wr(d, me, d->bs, h) && !EFI_ERR(d->b->Flush(d->b)); }
    page_free(h, 4096); return ok;
}
static void newid(u8 *g) { u64 x = rdtsc_(); Clock c = now(); int i; x ^= (u64)c.sec << 40 ^ (u64)c.min << 48 ^ (u64)c.day << 32; for (i = 0; i < 16; i++) { x ^= x << 13; x ^= x >> 7; x ^= x << 17; g[i] = (u8)(x >> 24); } g[7] = g[7] & 15 | 0x40; g[8] = g[8] & 63 | 0x80; }

/* ---- opening it ---- */
static EFI_FILE *open_on(EFI_HANDLE dev, const u8 *id, char *w, int n) {
    Disk_ d; EFI_FILE *r = 0; u8 *e; if (!parts(dev, &d)) snprintf(w, n, "the disk's list of partitions cannot be read"); else if (!(e = entry(&d, id))) snprintf(w, n, "its partition is no longer there"); else r = stdfs_open(d.b, *(u64 *)(e + 32), (*(u64 *)(e + 40) - *(u64 *)(e + 32) + 1) / (4096 / d.bs), 0, w, n); done_(&d); return r;
}
static int noted(u8 *id) { char *t = read_file(CFG, 0), v[40]; int i, ok = 0; if (t && cfg_get(t, "partition", v, 40) && strlen(v) == 32) { for (i = 0, ok = 1; i < 16; i++) { char x[3]; x[0] = v[i * 2]; x[1] = v[i * 2 + 1]; x[2] = 0; id[i] = (u8)strtoul(x, 0, 16); } } free(t); return ok; }
static int note_it(const u8 *id) { char b[80]; int i, n = sprintf(b, "partition="); for (i = 0; i < 16; i++) n += sprintf(b + n, "%02x", id[i]); n += sprintf(b + n, "\n"); return write_file(CFG, b, n); }
/* The source on FAT stays where it is, for the versions from before 2.26: the boot manager goes back to one of them by itself when a new one does not start. /system/src.cfg says when the folder was made that was copied last. With another one there
 * (an older version or an installer has put it there) that one counts, and comes here at the next start */
#define MARK "/system/src.cfg"
static void fat_made(char *o) { u64 b[80], n = sizeof b; EFI_FILE *f; EFI_FILE_INFO *i = (void *)b; const EFI_GUID g = G_FINFO; int was = every; o[0] = 0; every = -1; if (exists("/src") == 2 && (f = file_open("/src", 0))) { if (!EFI_ERR(f->GetInfo(f, (EFI_GUID *)&g, &n, b))) sprintf(o, "%04d%02d%02d%02d%02d%02d", i->Create.Year, i->Create.Month, i->Create.Day, i->Create.Hour, i->Create.Minute, i->Create.Second); f->Close(f); } every = was; }
static void moved_now(void) { char a[40], v[40] = "", *t; int mine, fat; moved = 0; every = 1; mine = exists("/src") == 2; every = -1; fat = exists("/src") == 2; every = 0; fat_made(a); if ((t = read_file(MARK, 0))) cfg_get(t, "made", v, 40); free(t); moved = mine && (!fat || (v[0] && !strcmp(a, v))); }
/* the source is on STDfs, and that is not open (safe mode, or it is damaged) */
int src_away(void) { return !home_root && !sys.installer && exists(MARK) == 1; }
/* the /home that belongs to the disk that "root" is now. 1: it is open, 0: it has none of its own, -1: it cannot be opened (home_why) */
int home_open(EFI_HANDLE dev) { u8 id[16]; EFI_FILE *r; why_[0] = 0; if (!noted(id)) return 0; if (!(r = open_on(dev, id, why_, sizeof why_))) { klog("home: %s\n", why_); return -1; } home_root = r; home_for = root; nfat = -1; moved_now(); return 1; }
void home_close(void) { void swap_lost(void); if (home_root) swap_lost(), stdfs_shut(home_root); home_root = home_for = 0; moved = 0; nfat = -1; }
/* is the folder src of this folder ("/" or /system/snap/<name>) here, so that a list of it has to name it? */
int home_lists(const char *a) { const char *p; char t[200]; if (!moved || !home_root || root != home_for || every || strlen(a) > 180) return 0; snprintf(t, sizeof t, "%s/src", strcmp(a, "/") ? a : ""); p = t; if (strcmp(a, "/") && !snap_here(t)) return 0; return exists(t) == 2; }
static void src_move(void); /* /drives/sildenOS: what is on each of the two partitions, as it lies there: STDfs and FAT32. Only to look at (fs.c, writes_to): a wrong key there could take the boot manager away. 1: that folder itself, 2: something in it, and r is 0 when there is no such one */
int own_view(const char *a, EFI_FILE **r, const char **rest) {
    static const char *const n[] = { "/STDfs", "/FAT32" }; int i, l; if (!in_(a, "/drives/sildenOS")) return 0; for (a += 16; *a == '/' && (!a[1] || a[1] == '/'); a++); if (r) *r = 0; if (rest) *rest = ""; if (!*a) return 1;
    for (i = 0; i < 2; i++) if (in_(a, n[i])) { l = (int)strlen(n[i]); if (r) *r = i ? root : home_root; if (rest) *rest = a + l; } return 2;
}
void home_init(void) { EFI_LOADED *li = proto(IH, (EFI_GUID)G_LOADED); u64 o[8]; int k; if (sys.installer || sys.safemode) return; k = home_open(li->Device); if (k == 1) { stdfs_facts(home_root, o); klog("home: on STDfs, %d GB, state %d\n", (int)(o[0] / 1000000000), (int)o[2]); src_move(); } }
void home_tick(void) { static int told; static u64 at; u64 o[8], t = ticks_ms(); const char *w; if (!told && why_[0] && t > 8000 && !home_root) { told = 1; notify(C_BAD, "", "Your files", "/home could not be opened: %s. Nothing on it was changed. The command stdfs says more", why_); } if (!home_root || t - at < 200) return; at = t; if (!stdfs_rest(home_root, 0) && !told) { told = 1; w = stdfs_facts(home_root, o); if (*w) notify(C_BAD, "", "Your files", "/home can only be read now: %s. stdfs check looks closer", w); } }
EFI_BLK *stdfs_blk(EFI_FILE *root); EFI_BLK *home_blk(void) { return home_root ? stdfs_blk(home_root) : 0; }
void home_sync(void) { if (home_root) stdfs_rest(home_root, 1); }
const char *home_bad(void) { u64 o[8]; return home_root ? stdfs_facts(home_root, o) : why_; }      /* why /home takes nothing, or "" */
int home_space(u64 *total, u64 *free_) { u64 o[8]; if (!home_root || root != home_for) return 0; stdfs_facts(home_root, o); *total = o[0]; *free_ = o[1]; return 1; }
/* for the installer: the rest of a new disk. root is its first partition already. 0: too small, or it did not work; then /home is an ordinary folder there */
int home_new(EFI_HANDLE dev) {
    Disk_ d; u8 id[16]; int ok = 0; if (parts(dev, &d) && d.ngap / (MB / d.bs) >= 2048) { newid(id); ok = stdfs_make(d.b, d.gap, d.ngap / (4096 / d.bs), id, "home") && add_part(&d, d.gap, d.ngap, id) && note_it(id); } done_(&d); if (!ok) return 0; if (home_open(dev) != 1) { remove_path(CFG); return 0; } { EFI_FILE *f; u16 w[] = { 'h','o','m','e',0 }; if (EFI_ERR(home_root->Open(home_root, &f, w, 0x8000000000000003ULL, 0x10))) return 0; f->Close(f); } return 1;
}

/* ---- the command ---- */
static u64 amount(const char *p, int *n) { Entry *e; int k = list_dir(p, &e), i; u64 s = 0; char *b; if (k < 0) return 0; b = malloc(600); for (i = 0; i < k; i++) { ++*n; if (e[i].dir) { snprintf(b, 600, "%s/%s", p, e[i].name); s += amount(b, n); } else s += (e[i].size + 4095) & ~4095ULL; } free(b); free(e); return s; }
static EFI_FILE *at_(EFI_FILE *r, const char *p) { EFI_FILE *k = root, *kh = home_for, *f; root = r; home_for = 0; f = file_open(p, 0); root = k; home_for = kh; return f; }
int gpu_busy(void); void gpu_alive(void); static int cmp_file(EFI_FILE *a, EFI_FILE *b) { static u8 *x; int ok; if (!x && !(x = page_alloc(2 * MB))) return 0; for (;;) { u64 n = MB, m = MB; gpu_alive(); if (EFI_ERR(a->Read(a, &n, x)) || EFI_ERR(b->Read(b, &m, x + MB)) || n != m) return 0; if (!n) return 1; ok = !memcmp(x, x + MB, n); if (!ok) return 0; } }
/* every file of p on FAT is the same in q there. The number of those that are not */
static int quiet;
static int differ(const char *p, EFI_FILE *to, const char *q, int *n) {
    Entry *e; int k = list_dir(p, &e), i, bad = 0; char *a, *b; if (k < 0) return 1; a = malloc(1200); b = a + 600; for (i = 0; i < k; i++) { snprintf(a, 600, "%s/%s", p, e[i].name); snprintf(b, 600, "%s/%s", q, e[i].name); if (e[i].dir) bad += differ(a, to, b, n); else { EFI_FILE *f = file_open(a, 0), *g = at_(to, b); ++*n; if (!f || !g || !cmp_file(f, g)) { bad++; if (!quiet) printf(T_BAD "  not the same: %s" T_TEXT "\n", a); } if (f) f->Close(f); if (g) g->Close(g); } } free(a); free(e); return bad;
}
/* are two folders on STDfs different? (every is 1) */
static int dirs_differ(const char *a, const char *b) { int n = 0, m = 0, r; quiet = 1; r = differ(a, home_root, b, &n) || differ(b, home_root, a, &m) || n != m; quiet = 0; return r; }
/* /src on FAT comes here: at the first start of a version that can do this, and again whenever an installer or an older version has put another one there. It is copied, every file is compared, then it gets its name here, and only then it is noted.
 * Until that has happened it starts anew the next time. What was here before, and is different, is kept in /home/before-move */
static void src_move(void) {
    char a[40], b[60]; int fat, mine, n = 0, ok; u64 t0 = ticks_ms(); if (!home_root || sys.readonly || moved) return; every = -1; fat = exists("/src") == 2; every = 1; mine = exists("/src") == 2; if (exists("/src.new")) remove_path("/src.new"); every = 0; if (!fat) return;
    ok = copy_between(root, "/src", home_root, "/src.new", 0) && stdfs_rest(home_root, 1); if (ok) { every = -1; ok = !differ("/src", home_root, "/src.new", &n) && n; every = 0; } if (!ok) { klog("home: /src could not be copied to STDfs, so it stays on FAT\n"); every = 1; remove_path("/src.new"); every = 0; return; }
    every = 1; if (mine) { if (!dirs_differ("/src", "/src.new")) ok = remove_path("/src"); else { make_dir("/home"); if (exists("/home/before-move")) remove_path("/home/before-move"); ok = file_rename("/src", "/home/before-move"); } } ok = ok && file_rename("/src.new", "/src"); every = 0; ok = stdfs_rest(home_root, 1) && ok; if (!ok) { klog("home: /src did not get its name on STDfs\n"); return; }
    fat_made(a); ok = a[0] && write_file(MARK, b, sprintf(b, "made=%s\n", a)); moved_now(); klog("home: /src is on STDfs now, %d files, %d ms%s\n", n, (int)(ticks_ms() - t0), ok && moved ? "" : ", but that could not be noted, so the one on FAT still counts");
}
/* an older version is going to start, which looks for /src on FAT. When a newer one starts again, it comes here from there */
int src_for_old(const char *from) { int ok; if (!moved) return 1; remove_path(MARK); every = -1; ok = exists("/src") != 2 || remove_path("/src"); every = 0; return copy_between(root, from, root, "/src", 0) && ok; }
int snap_is_old(const char *name) { char p[200]; snprintf(p, sizeof p, "/system/snap/%s/src", name); return moved && !snap_here(p); }
/* the old copy on FAT. 1: there is one, and it is not needed */
static int src_old(int del) { int r; if (!moved) return 0; every = -1; r = exists("/src") == 2 && (!del || remove_path("/src")); every = 0; return r; }
static void gb_(char *o, u64 n) { if (n < 1000000000) sprintf(o, "%d MB", (int)((n + 999999) / 1000000)); else if (n >= 10000000000ULL) sprintf(o, "%d GB", (int)(n / 1000000000)); else sprintf(o, "%d.%d GB", (int)(n / 1000000000), (int)(n / 100000000 % 10)); }
static int fail(Disk_ *d, const char *t) { done_(d); (*nobreak)--; printf(T_BAD "%s" T_TEXT " Your files are where they were, and nothing uses the new partition.\n", t); return 1; }
static int setup(void) {
    EFI_LOADED *li = proto(IH, (EFI_GUID)G_LOADED); Disk_ d; char a[24], b[24], *t; u8 id[16]; u64 need; int n = 0, k = 0; EFI_FILE *to; static const char note[] = "Your files are on a partition of their own now, with STDfs. sildenOS 1.77 and newer show it as /home.\nIf you read this in /home, an older version was started, or the partition could not be opened: the command stdfs says more.\n";
    if (home_root) { printf("/home is on STDfs already.\n"); return 0; } if (sys.installer || sys.safemode || sys.readonly) { printf("Not from the USB stick, and not in safe mode.\n"); return 1; } if (exists(CFG)) { printf("There is one already, but it could not be opened: %s.\n", why_); return 1; }
    if (!parts(li->Device, &d)) { done_(&d); printf("The list of partitions on this disk is not as sildenOS writes it, so it is left alone.\n"); return 1; } if (d.ngap / (MB / d.bs) < 1024) { done_(&d); printf("There is no room for it: STDfs needs a part of the disk that no partition uses, 1 GB or more.\nsildenOS leaves such a part when it is installed on a disk of more than 34 GB.\n"); return 1; }
    printf("Looking at /home ...\n"); redraw(); need = amount("/home", &n) + amount("/system/trash", &n) + (u64)n * 1024; gb_(a, d.ngap * d.bs); gb_(b, need);
    printf("\n" T_HI "%s" T_TEXT " of this disk belong to no partition. sildenOS can make one there, with STDfs, and keep " T_HI "/home" T_TEXT " on it.\n%d files and folders (%s) are copied and compared. The old /home stays, as " T_HI OLD T_TEXT ".\nNo other partition is touched. If something from an earlier system is left in that unused part, it is lost.\n" T_SUB "STDfs is new: keep a copy of what you cannot lose somewhere else." T_TEXT "\n", a, n, b);
    if (need + need / 20 + ((u64)64 << 20) > d.ngap * d.bs) { done_(&d); printf(T_BAD "That is not enough room for /home." T_TEXT "\n"); return 1; } t = read_line(T_HI "Do it, then restart? (y/n) "); if (*t != 'y' && *t != 'Y') { done_(&d); printf("Nothing was changed.\n"); return 1; }
    if (web_running()) { printf("Closing Firefox ...\n"); redraw(); web_goodbye(); } (*nobreak)++; newid(id); printf("  1/4 making the partition ...\n"); redraw(); if (!stdfs_make(d.b, d.gap, d.ngap / (4096 / d.bs), id, "home")) return fail(&d, "That part of the disk cannot be written."); if (!add_part(&d, d.gap, d.ngap, id)) return fail(&d, "The list of partitions could not be written."); done_(&d);
    if (!(to = open_on(li->Device, id, why_, sizeof why_))) { printf("%s. ", why_); return fail(&d, "It cannot be opened."); } printf("  2/4 copying /home ...\n"); redraw(); k = copy_between(root, "/home", to, "/home", 0); if (k && exists("/system/trash") == 2) k = copy_between(root, "/system/trash", to, "/trash", 0); if (!k || !stdfs_rest(to, 1)) { stdfs_shut(to); return fail(&d, "Copying failed."); }
    printf("  3/4 comparing every file ...\n"); redraw(); stdfs_shut(to); n = 0; if (!(to = open_on(li->Device, id, why_, sizeof why_))) return fail(&d, "It could not be opened again."); k = differ("/home", to, "/home", &n); if (exists("/system/trash") == 2) k += differ("/system/trash", to, "/trash", &n); { u64 o[4]; char s[100]; if (stdfs_check(to, 0, o, s, sizeof s)) { printf("%s. ", s); k++; } } if (k) { stdfs_shut(to); return fail(&d, "Not everything arrived as it was."); } printf("      %d files are the same\n  4/4 changing over ...\n", n); redraw();
    if (!note_it(id)) { stdfs_shut(to); return fail(&d, "The note about it could not be written."); } if (!file_rename("/home", OLD)) printf(T_SUB "  the old folder keeps its name; it is not seen any more" T_TEXT "\n"); else { make_dir("/home"); write_file("/home/WHERE ARE MY FILES.txt", note, sizeof note - 1); } home_root = to; home_for = root; (*nobreak)--;
    printf(T_OK "/home is on STDfs now." T_TEXT " When you have seen that everything is there, " T_HI "stdfs tidy" T_TEXT " deletes the old copy.\nPress a key to restart."); redraw(); getkey(1); reboot(0); return 0;
}
static int speed(void) {
    static const char *const f[] = { "/home/speed-test.tmp", "/system/speed-test.tmp" }; int i, j, k, ok = 1; u8 *b = page_alloc(MB); u64 t, n, w, r, s; if (!b) return 1; for (i = 0; i < MB; i++) b[i] = (u8)(i * 7 ^ i >> 9); printf("Writing and reading 256 MB, and 300 small files ...\n"); redraw(); (*nobreak)++;
    for (k = 0; k < 2 && ok; k++) { char p[80]; EFI_FILE *h = file_open(f[k], 1); if (!h) { ok = 0; break; } t = ticks_us(); for (i = 0; i < 256 && ok; i++) { *(u32 *)b = i; n = MB; if (EFI_ERR(h->Write(h, &n, b))) ok = 0; } if (EFI_ERR(h->Flush(h))) ok = 0; w = ticks_us() - t; h->Close(h); if (!(h = file_open(f[k], 0))) { ok = 0; break; } t = ticks_us(); for (i = 0; i < 256 && ok; i++) { n = MB; if (EFI_ERR(h->Read(h, &n, b)) || n != MB || *(u32 *)b != (u32)i) ok = 0; } r = ticks_us() - t; h->Close(h); remove_path(f[k]);
        snprintf(p, sizeof p, "%s.d", f[k]); make_dir(p); t = ticks_us(); for (j = 0; j < 300 && ok; j++) { snprintf(p, sizeof p, "%s.d/%d", f[k], j); ok = write_file_raw(p, b, 700); } home_sync(); s = ticks_us() - t; snprintf(p, sizeof p, "%s.d", f[k]); remove_path(p); if (ok) printf("%-22s" T_HI "%6d" T_TEXT " MB/s written, " T_HI "%6d" T_TEXT " MB/s read, a small file in " T_HI "%d.%02d" T_TEXT " ms\n", k ? "/system, FAT32" : home_root ? "/home, STDfs" : "/home, FAT32", (int)(268435456ULL / (w + 1)), (int)(268435456ULL / (r + 1)), (int)(s / 300000), (int)(s / 3000 % 100)); redraw(); }
    (*nobreak)--; page_free(b, MB); if (!ok) printf(T_BAD "That did not work: is there room for 256 MB?" T_TEXT "\n"); return !ok;
}
static int c_stdfs(int c, char **v) {
    const char *a = c > 1 ? v[1] : "", *w; u64 o[8]; char x[24], y[24], s[160]; EFI_LOADED *li = proto(IH, (EFI_GUID)G_LOADED); if ((!strcmp(a, "setup") || !strcmp(a, "check")) && gpu_busy()) return 1; if (!strcmp(a, "setup")) return setup(); if (!strcmp(a, "speed")) return speed();
    if (!strcmp(a, "on")) { if (home_root) printf("It is open.\n"); else if (home_open(li->Device) == 1) printf(T_OK "/home is open." T_TEXT "\n"); else { printf("%s\n", why_[0] ? why_ : "This disk has no STDfs."); return 1; } return 0; }
    if (!home_root) { if (why_[0]) printf(T_BAD "/home could not be opened: %s." T_TEXT "\nWhat you see in /home is only the old folder. Nothing on the partition was changed. " T_HI "stdfs on" T_TEXT " tries again.\n", why_); else if (sys.safemode) printf("In safe mode /home is not opened. " T_HI "stdfs on" T_TEXT " does it.\n"); else printf("/home is an ordinary folder on FAT32. " T_HI "stdfs setup" T_TEXT " gives it a partition of its own with STDfs, in the unused part of this disk.\nUntil you say yes there, nothing is changed.\n"); return 0; }
    if (!strcmp(a, "check")) { u64 t = ticks_ms(); int k; printf("Reading everything on it ...\n"); redraw(); k = stdfs_check(home_root, 1, o, s, sizeof s); gb_(x, o[2]); printf(k ? T_BAD "%d things are not in order; the first: %s" T_TEXT "\n" : T_OK "Everything is in order." T_TEXT "\n", k, s); printf("%d files and %d folders, %s, in %d s\n", (int)o[0], (int)o[1], x, (int)((ticks_ms() - t) / 1000)); return k != 0; }
    if (!strcmp(a, "tidy")) { char *t; if (src_old(0)) { t = read_line("Delete the old copy of /src on FAT? Snapshots from before 2.26 need it; rollback makes it again for them. (y/n) "); if (*t == 'y' || *t == 'Y') printf(src_old(1) ? "Deleted.\n" : T_BAD "It could not be deleted." T_TEXT "\n"); } if (exists(OLD) != 2) { printf("There is no old copy of /home.\n"); return 0; } t = read_line("Delete the old copy of /home, as it was before STDfs? (y/n) "); if (*t != 'y' && *t != 'Y') return 1; { EFI_FILE *k = home_for; home_for = 0; remove_path("/system/trash"); home_for = k; } printf(remove_path(OLD) ? "Deleted.\n" : "Not everything could be deleted.\n"); fs_stat(); return 0; }
    if (*a) { printf("usage: stdfs [setup | check | speed | tidy | on]\n"); return 1; } w = stdfs_facts(home_root, o); gb_(x, o[0]); gb_(y, o[1]); printf(T_SUB "/home     " T_TEXT "STDfs, %s, %s free%s\n" T_SUB "state     " T_TEXT "%d, %d since the start; index %d high, %d parts of it in memory\n" T_SUB "damage    " T_TEXT "%s\n", x, y, o[7] ? ", read-only" : "", (int)o[2], (int)o[3], (int)o[5], (int)o[6], *w ? w : o[4] ? "some was found, see log" : "none seen");
    if (moved) printf("The source (/src, and that of new snapshots) is there too.\n"); if (exists(OLD) == 2 || src_old(0)) printf("An old copy of %s is still on FAT: " T_HI "stdfs tidy" T_TEXT " deletes it, after asking.\n", exists(OLD) != 2 ? "/src" : src_old(0) ? "/home and /src" : "/home"); printf(T_SUB "stdfs check reads and checks everything, stdfs speed measures it" T_TEXT "\n"); return 0;
}
void home_cmds(void) { add_command("stdfs", "the file system of /home: stdfs [setup | check | speed | tidy]", c_stdfs); { void swap_cmds(void); swap_cmds(); } }
