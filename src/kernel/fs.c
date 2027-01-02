/* Files: a thin layer over the firmware's FAT driver, which also brings USB, SATA and NVMe. */
#include "kernel.h"
EFI_FILE *root;
static EFI_GUID gfi = G_FINFO, gfs = G_FSINFO;
int utf8_next(const char **s);

static void to16(u16 *o, const char *s, int slash) { while (*s) { int c = utf8_next(&s); *o++ = slash && c == '/' ? '\\' : c; } *o = 0; }
static void from16(char *o, const u16 *s, int n) {
    char *e = o + n - 4;
    for (; *s && o < e; s++) { int c = *s; if (c < 0x80) *o++ = c; else if (c < 0x800) *o++ = 0xC0 | c >> 6, *o++ = 0x80 | c & 63; else *o++ = 0xE0 | c >> 12, *o++ = 0x80 | c >> 6 & 63, *o++ = 0x80 | c & 63; }
    *o = 0;
}
/* make a clean absolute path: handles relative paths, "." and ".." */
void abs_path(char *out, const char *p) {
    char t[700], *s, *q; int n = 0;
    if (*p == '/' || *p == '\\') snprintf(t, sizeof t, "%s", p); else snprintf(t, sizeof t, "%s/%s", sys.cwd, p);
    out[0] = 0;
    for (s = t; *s; s = q) {
        while (*s == '/' || *s == '\\') s++;
        for (q = s; *q && *q != '/' && *q != '\\'; q++);
        if (q == s || (q - s == 1 && *s == '.')) continue;
        if (q - s == 2 && s[0] == '.' && s[1] == '.') { while (n && out[--n] != '/'); out[n] = 0; continue; }
        if (n + (q - s) + 2 > 480) break;
        out[n++] = '/'; memcpy(out + n, s, q - s); n += q - s; out[n] = 0;
    }
    if (!n) strcpy(out, "/");
}
EFI_FILE *open_root(EFI_HANDLE h) { EFI_SFS *v = proto(h, (EFI_GUID)G_SFS); EFI_FILE *r; return v && !EFI_ERR(v->OpenVolume(v, &r)) ? r : 0; }
int copy_between(EFI_FILE *from, const char *src, EFI_FILE *to, const char *dst, int depth); int copy_tree(const char *a, const char *b, int quiet); int remove_path(const char *path);
char file_locked[2][64];                                        /* the disk of Linux (vmdev.c) and the log (cpu.c) are written without the firmware: nobody may change or delete them meanwhile */
/* The folder with what sildenOS needs (/system) was called /silden before 1.68. Which name a disk has depends on the version that is started there: the boot manager
 * gives it the one that version knows (name_folder). Until then, on other disks, and for programs that say the old name, both names lead to the one that is there. */
static EFI_FILE *own; static int own_new;                       /* the disk we started from, and whether it is known to have the new name */
static int there(EFI_FILE *r, const char *n) { u16 w[16]; EFI_FILE *f; to16(w, n, 0); if (EFI_ERR(r->Open(r, &f, w, 1, 0))) return 0; f->Close(f); return 1; }
static int in_folder(const char *p, const char *n) { return !strnicmp(p, n, 6) && (!p[6] || p[6] == '/'); }
/* p: without the first "/"; b: room for the other name */
static const char *real_path(EFI_FILE *r, const char *p, char *b, int n) {
    const char *o = 0;
    if (!r) return p;
    if (in_folder(p, "system")) { if (r == own && own_new) return p; if (there(r, "system")) { if (r == own) own_new = 1; } else if (there(r, "silden")) o = "silden"; }
    else if (in_folder(p, "silden") && !there(r, "silden") && there(r, "system")) o = "system";
    if (!o) return p;
    snprintf(b, n, "%s%s", o, p + 6); return b;
}
const char *own_path(const char *p, char *b, int n) { while (*p == '/') p++; return real_path(own, p, b, n); }      /* for fatmap.c, which reads the disk itself */
static int locked(const char *p, const char *l) { l++; return l[-1] && (!stricmp(p, l) || (in_folder(p, "silden") && in_folder(l, "system") && !stricmp(p + 6, l + 6))); }
static EFI_FILE *fopen_in(EFI_FILE *r, const char *path, u64 mode, u64 attr) {
    u16 w[600]; EFI_FILE *f; const char *p = path; char other[600];
    while (*p == '/') p++;
    p = real_path(r, p, other, sizeof other);
    to16(w, *p ? p : "\\", 1);
    if (r == root && mode & 2 && (locked(p, file_locked[0]) || locked(p, file_locked[1]))) return 0;
    if (!r || EFI_ERR(r->Open(r, &f, w, mode, attr))) return 0;
    return f;
}
#ifdef BOOTMGR
static int drive_path(const char *a, EFI_FILE **r, const char **rest, int *ro) { return 0; }
static int drive_in(int in, int i, char *name, u64 *size, u64 *free_, int *ex, int *ro) { return 0; }
static int home_path(const char **a) { return 0; } static int home_lists(const char *a) { return 0; } static void home_above(const char *a) { } static int own_view(const char *a, EFI_FILE **r, const char **q) { return 0; } static EFI_FILE *home_root; static int stdfs_hold;
EFI_STATUS file_rw(EFI_FILE *f, u64 *n, void *p, int wr) { return wr ? f->Write(f, n, p) : f->Read(f, n, p); }      /* the kernel has a longer one (disk.c) */
static void disk_test(void) { }
static Clock today(void) { Clock c; memset(&c, 0, sizeof c); return c; }
#else
#define today now
void disk_test(void);                                                          /* disk.c */
int home_path(const char **a), home_lists(const char *a); void home_above(const char *a); int own_view(const char *a, EFI_FILE **r, const char **rest); extern EFI_FILE *home_root; extern int stdfs_hold;      /* home.c, stdfs.c */
int drive_path(const char *a, EFI_FILE **r, const char **rest, int *ro); int drive_in(int in, int i, char *name, u64 *size, u64 *free_, int *ex, int *ro);
#endif
/* which disk a whole path is on: ours, the one of /home (home.c), or one in /usb or /drives (drives.c); *a is then the path there. 0: on none */
static EFI_FILE *disk_of(const char **a) { EFI_FILE *r; const char *q; if (!drive_path(*a, &r, &q, 0)) return home_path(a) ? home_root : root; *a = q; return r; }
int path_ro(const char *p) { char a[512]; EFI_FILE *r; const char *q; int ro; abs_path(a, p); return drive_path(a, &r, &q, &ro) ? !r || ro : sys.readonly; }
/* the same, for what is going to be changed */
static EFI_FILE *writes_to(const char **a) { return own_view(*a, 0, 0) ? 0 : disk_of(a); }
static EFI_FILE *fo(const char *p, u64 mode, u64 attr) { char a[512]; const char *q = a; EFI_FILE *r; abs_path(a, p); if ((mode & 2) && own_view(a, 0, 0)) return 0; r = disk_of(&q); return fopen_in(r, q, mode, attr); }
static int info(EFI_FILE *f, EFI_FILE_INFO *i, u64 cap) { return !EFI_ERR(f->GetInfo(f, &gfi, &cap, i)); }

static char *slurp(EFI_FILE *f, size_t *len) {
    u64 b[80]; EFI_FILE_INFO *i = (void *)b; char *p; u64 n, done = 0;
    if (!info(f, i, sizeof b) || (i->Attr & 0x10)) { f->Close(f); return 0; }
    p = malloc(i->FileSize + 1);
    while (p && done < i->FileSize) { n = i->FileSize - done; if (n > 1 << 20) n = 1 << 20; if (EFI_ERR(file_rw(f, &n, p + done, 0)) || !n) { free(p); p = 0; } done += n; }
    f->Close(f);
    if (p) { p[done] = 0; if (len) *len = done; }
    return p;
}
EFI_FILE *file_open(const char *path, int write) { return write == 1 ? fo(path, 0x8000000000000003ULL, 0) : fo(path, write ? 3 : 1, 0); }     /* write 2: only if it is there */
/* also into another folder of the same disk; the new name must be free */
int file_rename(const char *from, const char *to) {
    char a[512], b[512]; u64 u[200]; EFI_FILE_INFO *i = (void *)u; EFI_FILE *f; int ok = 0, n, same, k; abs_path(a, from); abs_path(b, to); if (!(f = fo(a, 3, 0))) return 0; { const char *x = a, *y = b; EFI_FILE *ra = disk_of(&x), *rb = writes_to(&y); if (ra != rb) { f->Close(f); return rb && copy_between(ra, x, rb, y, 0) && remove_path(a); } if (!*x || !*y) { f->Close(f); return 0; } to = y; }
    k = (int)(strrchr(a, '/') - a); same = k == (int)(strrchr(b, '/') - b) && !strnicmp(a, b, k); if (info(f, i, sizeof u)) { to16(i->Name, same ? b + k + 1 : to, 1); for (n = 0; i->Name[n]; n++); i->Size = 80 + 2 * (n + 1); ok = !EFI_ERR(f->SetInfo(f, &gfi, i->Size, i)); } f->Close(f);
    if (!ok && !same && copy_tree(a, b, 1)) ok = remove_path(a); return ok;
}
/* for the boot manager: the folder gets the name that the version about to start knows; 0: the disk did not want to */
int name_folder(int old) { const char *to = old ? "silden" : "system", *from = old ? "system" : "silden"; if (there(root, to) || !there(root, from)) return 1; own_new = 0; return file_rename(from[1] == 'y' ? "/system" : "/silden", to[1] == 'y' ? "/system" : "/silden"); }
char *read_file(const char *path, size_t *len) { EFI_FILE *f = fo(path, 1, 0); return f ? slurp(f, len) : 0; }

static int many;                                                  /* one of many files: the disk is not asked to confirm each */
static int spill(EFI_FILE *f, const char *d, size_t len) {
    u64 n; int ok = 1;
    while (len && ok) { n = len > 1 << 20 ? 1 << 20 : len; ok = !EFI_ERR(file_rw(f, &n, (void *)d, 1)) && n; d += n; len -= n; }
    if (!many && EFI_ERR(f->Flush(f))) ok = 0;
    if (EFI_ERR(f->Close(f))) ok = 0;
    return ok;
}
static int write_in(EFI_FILE *r, const char *path, const void *d, size_t len) {
    EFI_FILE *f = fopen_in(r, path, 3, 0);
    if (f) f->Delete(f);                                        /* start from an empty file */
    f = fopen_in(r, path, 0x8000000000000003ULL, 0);
    return f ? spill(f, d, len) : 0;
}
static int write_at(const char *a, const void *d, size_t len) { EFI_FILE *r = writes_to(&a); return r && write_in(r, a, d, len); }
int write_file_raw(const char *path, const void *d, size_t len) { char a[512]; int ok; abs_path(a, path); many++; ok = write_at(a, d, len); many--; return ok; }
static int over(const char *a, const void *d, size_t len) { EFI_FILE *f = fo(a, 3, 0); u64 n = len; int ok; if (!f) return 0; ok = !EFI_ERR(f->Write(f, &n, (void *)d)) && n == len && !EFI_ERR(f->Flush(f)); if (EFI_ERR(f->Close(f))) ok = 0; return ok; }
/* a note that changes at every start ("trying", "ok"): empty lines make it always as long */
int write_note(const char *path, const char *t) { char b[640]; int n = (int)strlen(t), k = (n + 63) & ~63; if (n > 512) return write_file(path, t, n); memset(b, '\n', k); memcpy(b, t, n); return write_file(path, b, k); }
/* write to a temporary name first, so a power cut never leaves half a file under the real name */
/* how often a file was written since the first question about it */
static struct { char path[120]; int n; } seen_[8]; static int nseen_;
void file_written(const char *a) { int i; for (i = 0; i < nseen_; i++) if (!stricmp(seen_[i].path, a)) seen_[i].n++; }
int file_changes(const char *path) { char a[512]; int i; abs_path(a, path); for (i = 0; i < nseen_; i++) if (!stricmp(seen_[i].path, a)) return seen_[i].n; if (nseen_ < 8 && strlen(a) < 120) strcpy(seen_[nseen_++].path, a); return 0; }
static int write_file_(const char *path, const void *d, size_t len);
int write_file(const char *path, const void *d, size_t len) { int ok = write_file_(path, d, len); if (ok && nseen_) { char a[512]; abs_path(a, path); file_written(a); } return ok; }
static int write_file_(const char *path, const void *d, size_t len) {
    char a[512], t[520]; u64 b[160]; EFI_FILE_INFO *i = (void *)b; EFI_FILE *f; int ok = 0;
    abs_path(a, path); snprintf(t, sizeof t, "%s~", a);
    if (path_ro(a) || exists(a) == 2) return 0; if (len <= 65536) { size_t n; char *o = read_file(a, &n); int same = o && n == len; if (same) same += !memcmp(o, d, len); free(o); if (same == 2 || (same && len <= 4096 && over(a, d, len))) return 1; }      /* nothing new: the disk is left alone. As long as before, and short: right over it, which is one step for the disk; everything else takes a dozen */
    { const char *q = a; if (len <= 1 << 20 && home_path(&q) && home_root) { u64 n = 72, b2[80]; if (!EFI_ERR(home_root->GetInfo(home_root, &gfs, &n, b2)) && ((EFI_FS_INFO *)b2)->FreeSpace > len + (4 << 20)) { stdfs_hold++; ok = write_at(a, d, len); stdfs_hold--; return ok; } } }      /* there the old one and the new one change places in one step */
    if (len <= 4096 && !exists(a)) return write_at(a, d, len);      /* nothing to lose */
    if (!write_at(t, d, len)) { remove_path(t); return 0; }
    if ((f = fo(a, 3, 0))) f->Delete(f);
    if ((f = fo(t, 3, 0))) {
        if (info(f, i, sizeof b)) { to16(i->Name, strrchr(a, '/') + 1, 0); { int n = 0; while (i->Name[n]) n++; i->Size = 80 + 2 * (n + 1); } ok = !EFI_ERR(f->SetInfo(f, &gfi, i->Size, i)); }
        f->Close(f);
    }
    if (!ok) { ok = write_at(a, d, len); remove_path(t); }
    return ok;
}
int exists(const char *path) { u64 b[80]; EFI_FILE_INFO *i = (void *)b; EFI_FILE *f; char a[512]; const char *q; abs_path(a, path); if (drive_path(a, &f, &q, 0) == 1) return 2; f = fo(a, 1, 0); int r = 0; if (f) { r = 1; if (info(f, i, sizeof b) && (i->Attr & 0x10)) r = 2; f->Close(f); } return r; }
int make_dir(const char *path) {
    char a[512], *p; EFI_FILE *f; abs_path(a, path); home_above(a);
    for (p = a + 1;; p++) if (*p == '/' || !*p) { char c = *p; *p = 0; if (!exists(a)) { f = fo(a, 0x8000000000000003ULL, 0x10); if (!f) return 0; f->Close(f); } *p = c; if (!c) break; }
    return exists(a) == 2;
}
static int by_name(const void *a, const void *b) { const Entry *x = a, *y = b; return x->dir != y->dir ? y->dir - x->dir : stricmp(x->name, y->name); }
static int list_in(EFI_FILE *d, Entry **out) {
    u64 b[160], n; EFI_FILE_INFO *i = (void *)b; int k = 0, cap = 32; Entry *e = malloc(cap * sizeof *e);
    d->SetPosition(d, 0);
    for (;;) {
        n = sizeof b; if (EFI_ERR(d->Read(d, &n, i)) || !n) break;
        if (i->Name[0] == '.' && (!i->Name[1] || (i->Name[1] == '.' && !i->Name[2]))) continue;
        if (k == cap) e = realloc(e, (cap *= 2) * sizeof *e);
        memset(&e[k], 0, sizeof *e);
        from16(e[k].name, i->Name, sizeof e[k].name); e[k].size = i->FileSize; e[k].dir = (i->Attr & 0x10) != 0;
        e[k].mod.year = i->Modify.Year; e[k].mod.month = i->Modify.Month; e[k].mod.day = i->Modify.Day; e[k].mod.hour = i->Modify.Hour; e[k].mod.min = i->Modify.Minute; e[k].mod.sec = i->Modify.Second;
        k++;
    }
    qsort(e, k, sizeof *e, by_name);
    *out = e; return k;
}
int list_dir(const char *path, Entry **out) {
    EFI_FILE *d; int n, i, k = 0, ex, ro; char a[512], name[40]; const char *q; u64 s, f; abs_path(a, path);
    if (drive_path(a, &d, &q, 0) == 1) { Entry *e = calloc(18, sizeof *e); if (own_view(a, 0, 0)) { strcpy(e[0].name, "FAT32"); strcpy(e[1].name, "STDfs"); k = home_root ? 2 : 1; for (i = 0; i < k; i++) e[i].dir = 1, e[i].mod = today(); *out = e; return k; }
        if (a[1] == 'd' || a[1] == 'D') { strcpy(e[0].name, "sildenOS"); e[0].dir = 1; e[0].mod = today(); k = 1; } for (i = 0; k < 16 && (n = drive_in(a[1] == 'd' || a[1] == 'D', i, name, &s, &f, &ex, &ro)); i++) if (n > 0) { Clock c = today(); e[k].dir = 1; strcpy(e[k].name, name); e[k].mod = c; k++; } *out = e; return k; }
    if (exists(a) != 2 || !(d = fo(a, 1, 0))) return -1; n = list_in(d, out); d->Close(d);
    if (!strcmp(a, "/")) for (k = 0; k < 2; k++) if (k || drive_in(k, 0, name, &s, &f, &ex, &ro)) { static const char *const at_[] = { "usb", "drives" }; for (i = 0; i < n && stricmp((*out)[i].name, at_[k]); i++); if (i == n) { *out = realloc(*out, (n + 1) * sizeof **out); memset(&(*out)[n], 0, sizeof **out); strcpy((*out)[n].name, at_[k]); (*out)[n].dir = 1; (*out)[n++].mod = today(); } }      /* the drives stand in the first folder too */
    if (n >= 0 && home_lists(a)) { for (i = 0; i < n && stricmp((*out)[i].name, "src"); i++); if (i == n) { *out = realloc(*out, (n + 1) * sizeof **out); memset(&(*out)[n], 0, sizeof **out); strcpy((*out)[n].name, "src"); (*out)[n].dir = 1; (*out)[n++].mod = today(); } }      /* the source is on STDfs (home.c), and its folder stands here all the same */
    return n;
}
int remove_path(const char *path) {
    char a[512], b[700]; Entry *e; int n, i; EFI_FILE *f;
    abs_path(a, path);
    if (!strcmp(a, "/")) return 0; { const char *q = a; EFI_FILE *r = disk_of(&q); if (!r || !*q) return 0; }      /* nor a whole drive */
    if (exists(a) == 2) { n = list_dir(a, &e); for (i = 0; i < n; i++) { snprintf(b, sizeof b, "%s/%s", a, e[i].name); if (!remove_path(b)) { free(e); return 0; } } if (n >= 0) free(e); }
    f = fo(a, 3, 0);
    return f && f->Delete(f) == 0;
}
/* copy a file or directory between two volumes (used by snapshots and the installer) */
void gpu_alive(void), breathe(void);
#ifdef BOOTMGR
void breathe(void) { }
#endif
int copy_between(EFI_FILE *from, const char *src, EFI_FILE *to, const char *dst, int depth) {
    u64 b[80]; EFI_FILE_INFO *i = (void *)b; EFI_FILE *f = fopen_in(from, src, 1, 0), *d; Entry *e; int n, k, ok = 1;
    if (!f || !info(f, i, sizeof b)) return 0;
    if (i->Attr & 0x10) {
        if (!(d = fopen_in(to, dst, 0x8000000000000003ULL, 0x10))) { f->Close(f); return 0; }
        d->Close(d);
        n = list_in(f, &e); f->Close(f);
        for (k = 0; k < n && ok && depth < 12; k++) { char *a = malloc(1200); snprintf(a, 600, "%s/%s", src, e[k].name); snprintf(a + 600, 600, "%s/%s", dst, e[k].name); ok = copy_between(from, a, to, a + 600, depth + 1); free(a); breathe(); }
        free(e); return ok;
    }
    if (i->FileSize > 16 << 20) {                                /* a large one: in pieces */
        u64 left = i->FileSize; char *p = malloc(1 << 20); if (!p || !write_in(to, dst, "", 0) || !(d = fopen_in(to, dst, 3, 0))) { free(p); f->Close(f); return 0; }
        while (left && ok) { u64 m = 1 << 20; gpu_alive(); if (EFI_ERR(file_rw(f, &m, p, 0)) || !m) ok = 0; else { u64 w = m; if (EFI_ERR(file_rw(d, &w, p, 1)) || w != m) ok = 0; left -= m; } }
        free(p); f->Close(f); if (EFI_ERR(d->Flush(d))) ok = 0; if (EFI_ERR(d->Close(d))) ok = 0; return ok;
    }
    { size_t len; char *p = slurp(f, &len); if (!p) return 0; many++; ok = write_in(to, dst, p, len); many--; free(p); }
    return ok;
}
/* from another disk to where that path is here */
int copy_here(EFI_FILE *from, const char *src, const char *b) { char y[512]; const char *q = y; EFI_FILE *to; abs_path(y, b); home_above(y); to = writes_to(&q); return to && *q && copy_between(from, src, to, q, 0); }
/* and the other way */
int copy_out(const char *a, EFI_FILE *to, const char *dst) { char x[512]; const char *p = x; EFI_FILE *from; abs_path(x, a); from = disk_of(&p); return from && copy_between(from, p, to, dst, 0); }
int copy_tree(const char *a, const char *b, int quiet) { char x[512], y[512]; const char *p = x, *q = y; EFI_FILE *from, *to; abs_path(x, a); abs_path(y, b); home_above(y); from = disk_of(&p); to = writes_to(&q); return from && to && *q && copy_between(from, p, to, q, 0); }

void fs_stat(void) {
    u64 b[80], n = sizeof b; EFI_FS_INFO *i = (void *)b;
    if (!root || EFI_ERR(root->GetInfo(root, &gfs, &n, i))) return;
    sys.disk_total = i->VolSize; sys.disk_free = i->FreeSpace; if (i->ReadOnly) sys.readonly = 1;
}
int fs_init(EFI_HANDLE dev) {
    EFI_BLK *blk = proto(dev, (EFI_GUID)G_BLK);
    strcpy(sys.cwd, "/src");
    if (!(root = open_root(dev))) return 0;
    own = root; own_new = 0;
    if (blk && blk->Media->ReadOnly) sys.readonly = 1;
    fs_stat(); disk_test();
    if (!sys.readonly) { if (!write_file_raw("/system/rwtest", "x", 1)) sys.readonly = 1; else remove_path("/system/rwtest"); }
    return 1;
}

/* ---- settings: "key=value" lines ---- */
char *cfg_get(const char *t, const char *key, char *out, int n) {
    int k = strlen(key), i = 0; const char *p = t;
    out[0] = 0;
    while (p && *p) { if (!strncmp(p, key, k) && p[k] == '=') { for (p += k + 1; *p && *p != '\n' && *p != '\r' && i < n - 1; ) out[i++] = *p++; out[i] = 0; return out; } p = strchr(p, '\n'); if (p) p++; }
    return 0;
}
#ifdef BOOTMGR
static int notify_wanted = 1;                                      /* the boot manager has no notifications */
#endif
const char *res_word(void); int res_load(int w, int h);
void settings_save(void) {
    char b[700]; int n;
    if (sys.readonly || sys.safemode) return;
    n = snprintf(b, sizeof b, "theme=%s\nresolution=%s\nfont=%d\nkeymap=%s\nnotify=%s\n", sys.theme, res_word(), font_choice, sys.keymap, notify_wanted ? "on" : "off");
#ifndef BOOTMGR
    { const char *letters_word(void); extern int scan_wish, bar_mid; n += snprintf(b + n, sizeof b - n, "letters=%s\nscanlines=%s\ntopbar=%s\n", letters_word(), scan_wish ? "on" : "off", bar_mid ? "centered" : "edges"); }
#endif
    write_file("/system/settings.cfg", b, n);
}
void settings_load(void) {
    char *t = read_file("/system/settings.cfg", 0), v[40], *x;
    if (!t) t = read_file("/src/config/settings.cfg", 0);
    if (!t) return;
#ifndef BOOTMGR
    { extern int scan_wish, bar_mid; if (cfg_get(t, "scanlines", v, 40)) scan_wish = !strcmp(v, "on"); if (cfg_get(t, "topbar", v, 40)) bar_mid = !strcmp(v, "centered"); }
#endif
    if (cfg_get(t, "font", v, 40)) font_choice = atoi(v);
    if (cfg_get(t, "resolution", v, 40) && (x = strchr(v, 'x'))) { if (!res_load(atoi(v), atoi(x + 1))) set_font(font_choice); } else set_font(font_choice);
    if (cfg_get(t, "theme", v, 40) && !set_theme(v)) theme_want(v);       /* themes.wren may not have run yet */
    if (cfg_get(t, "keymap", v, 40)) set_keymap(v);
    if (cfg_get(t, "notify", v, 40)) notify_wanted = strcmp(v, "off") != 0;
    free(t);
}
int copy_path(const char *a, const char *b) { char x[512], y[512]; int n; abs_path(x, a); abs_path(y, b); n = strlen(x); if (path_ro(y) || (!strnicmp(x, y, n) && (!y[n] || y[n] == 47))) return 0; n = copy_tree(x, y, 1); file_written(y); return n; }
