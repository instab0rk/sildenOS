/* The files that a program from Linux sees (lx.c):
 *   /            the image /system/linux/system.img, which cannot be changed (sqfs.c). When the tools are installed (tools.c), their image lies over it, but not for Firefox
 *   /home        /home of sildenOS, the only place of the PC that such a program can change
 *   /home/.games, /home/.discord what Steam and Wine, and Discord keep: folders like the others, in which programs also find links and names that the disk cannot have (below)
 *   /home/.games/steam/drives/<name>/steamapps   Steam's games on another drive of the PC, with what has changed since on top (gamelib.c, and "other drives" below)
 *   /programs    /programs of sildenOS, only to read
 *   /tmp, /run, /var/tmp, /var/cache, /dev/shm   in memory, gone when the last program of this run ends
 *   /dev, /proc  what programs expect to find there
 * Everything that can be read or mapped is a Node with pages of 4 KB, so two programs with the same library share its pages. All of this runs on the helper thread;
 * only talk() goes to the main core, which has the disks. */
#include "lx.h"
#define PG 4096ULL
int file_rename(const char *from, const char *to), path_ro(const char *p); u64 rdtsc_(void);
static Node *nodes; static u64 numbers; i64 lx_wall0; static u64 tsc_at; int lx_ntalk; EFI_FILE *file_open(const char *path, int write); void random_bytes(void *p, int n); i64 js_wall_ms(void), clock_skew(void);
typedef struct MemEnt { struct MemEnt *next, *hn; char *path, *link; Node *node; Pipe *pipe; int type, mode; u64 no; i64 mtime; } MemEnt; static MemEnt *mem; enum { NHASH = 4096 }; static MemEnt *mem_h[NHASH]; static Node *node_h[NHASH]; static int nspecial;      /* nspecial: pipes and sockets with names in /home/.games. They are only in memory: no disk of sildenOS knows such things */
 static const char *const memroot[] = { "/tmp", "/run", "/var/tmp", "/var/cache", "/dev/shm", "/etc/firefox", "/sys/devices", 0 };
static int under(const char *p, const char *d) { size_t n = strlen(d); return !strncmp(p, d, n) && (!p[n] || p[n] == '/'); }
static int below(const char *p, const char *d) { size_t n = strlen(d); return !strnicmp(p, d, n) && (!p[n] || p[n] == '/'); }      /* the disk does not tell .Discord from .discord */
/* Firefox, Discord and Steam: of /home each sees its own folder, and what the owner of the PC lets it see (browser share). To it everything else is not there: above all not the other one's folder,
 * with its passwords and sign-ins */
static int hidden(const char *p) {
    int v = cur ? job[cur->job].view : 0; if (!v || !below(p, "/home") || !p[5]) return 0; if (below(p, "/home/.discord")) return !(v & 4); if (below(p, "/home/.games")) return !(v & 8); if (below(p, "/home/.firefox")) return (v & 12) != 0; return (v & 3) != 3 && !((v & 3) == 1 && below(p, "/home/downloads"));
}
static int in_host(const char *p) { return (under(p, "/home") && !hidden(p)) || under(p, "/programs"); } static int in_home(const char *p) { return under(p, "/home") && !hidden(p) && !(cur && job[cur->job].view && below(p, "/home/programs")); }      /* where it may write. Firefox changes no programs */

/* ---- /home/.games. sildenOS's disks have no links, and some letters may not be in a name. Wine and Steam need both ("c:" is a link in every prefix), and Discord's installer makes links. There a link is a small file with where it
 * leads to in it, whose name ends with a letter that nobody types (U+E0FF), and a letter that the disk does not take is moved to U+F000 and what follows, as Cygwin does it. Programs see
 * neither; whatever copies the folder needs to know nothing about it ---- */
static int rich(const char *p) { return under(p, "/home/.games") || under(p, "/home/.discord"); } static const char LNK[] = "\xEE\x83\xBF", WHT[] = "\xEE\x83\xBE";
static char *disk_(const char *p, int link, char *o, int cap) {               /* what it is called on the disk */
    static const char bad[] = "\"*:<>?|\\"; int n = 0; if (!rich(p)) { snprintf(o, cap, "%s", p); return o; } for (; *p && n < cap - 8; p++) { u8 c = *p; if (c < 32 || strchr(bad, c) || ((c == '.' || c == ' ') && (!p[1] || p[1] == '/'))) o[n++] = '\xEF', o[n++] = (char)(0x80 | c >> 6), o[n++] = (char)(0x80 | (c & 63)); else o[n++] = (char)c; } o[n] = 0; if (link) strcpy(o + n, link == 2 ? WHT : LNK); return o;
}
/* and back, one name. 1: it is a link, 2: what the other drive has under this name is not to be seen */
static int from_disk(char *s) { char *o = s; size_t n = strlen(s); int l = n > 3 && !strcmp(s + n - 3, LNK) ? 1 : n > 3 && !strcmp(s + n - 3, WHT) ? 2 : 0; if (l) s[n - 3] = 0; for (; *s; s++) if ((u8)s[0] == 0xEF && ((u8)s[1] & 0xFE) == 0x80 && s[2]) *o++ = (char)((s[1] & 1) << 6 | (s[2] & 63)), s += 2; else *o++ = *s; *o = 0; return l; }

/* ---- what only the main core can do ---- */
typedef struct { int op; const char *a, *b; void *p; u64 at, n; int type; u64 size, all; i64 mtime; Entry *e; int ne, again; } Talk; enum { O_STAT = 1, O_READ, O_WRITE, O_LIST, O_MKDIR, O_REMOVE, O_RENAME, O_IMG, O_MOUNT, O_END, O_FREE, O_WRITABLE, O_RND, O_PATCH, O_PUT, O_ALL, O_SPACE };
static struct { EFI_FILE *f; int mapped, changed; u64 size; i64 time; } im_[SQ_IMAGES]; int fat_map(int m, const char *path); void fat_unmap(int m); u64 fat_size(int m); int fat_read(int m, u64 p, void *to, u64 n); enum { MAP = 4 };      /* the first of them */
static const char *const IMG[SQ_IMAGES] = { "/system/linux/system.img", "/system/linux/tools.img", "/system/linux/games.img" }; static EFI_FILE *held; static char held_path[512];
/* The disk that Firefox had in its virtual machine (data_rw in vmdev.c): a table says where in the file each megabyte of it is, 0: never written, zeros */
static const char OLD[] = "/system/linux/data.img"; enum { OPIECE = 1 << 20, OPIECES = 4096 };
static int old_read(u8 *o, u64 at, u64 n) {
    static u32 table[OPIECES]; u64 l = sizeof table; if (EFI_ERR(held->SetPosition(held, 0)) || EFI_ERR(held->Read(held, &l, table)) || l < sizeof table) return 0;
    while (n) { u64 i = at / OPIECE, k = OPIECE - at % OPIECE, g; if (k > n) k = n; if (i >= OPIECES || table[i] > OPIECES) return 0; if (!table[i]) memset(o, 0, k); else { g = k; if (EFI_ERR(held->SetPosition(held, sizeof table + (u64)(table[i] - 1) * OPIECE + at % OPIECE)) || EFI_ERR(held->Read(held, &g, o))) return 0; if (g < k) memset(o + g, 0, k - g); } o += k; at += k; n -= k; } return 1;
}
static i64 secs(EFI_TIME *t) { int y = t->Year, m = t->Month ? t->Month : 1; if (y < 1980) return 0; y -= m <= 2; { i64 era = y / 400; int yoe = (int)(y - era * 400), doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + (t->Day ? t->Day : 1) - 1; i64 days = era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468; return days * 86400 + t->Hour * 3600 + t->Minute * 60 + t->Second; } }
static i64 secs_c(Clock *c) { EFI_TIME t; memset(&t, 0, sizeof t); t.Year = c->year; t.Month = c->month; t.Day = c->day; t.Hour = c->hour; t.Minute = c->min; t.Second = c->sec; return secs(&t); }
static int img_fw(EFI_FILE *img, u64 at, void *b, u64 n) { u8 *o = b; while (n) { u64 l = n > 1 << 20 ? 1 << 20 : n; if (EFI_ERR(img->SetPosition(img, at)) || EFI_ERR(img->Read(img, &l, o)) || !l) return 0; at += l; o += l; n -= l; } return 1; }
static int img_get(int im, u64 at, void *b, u64 n) {                                 /* straight from the disk, in whole blocks, or through the firmware */
    static u8 *t; u64 s = at & ~(PG - 1), e = (at + n + PG - 1) & ~(PG - 1); if (im_[im].mapped && e <= fat_size(MAP + im)) { if (!t && !(t = page_alloc(256 << 10))) return 0; if (e - s <= 256 << 10 && fat_read(MAP + im, s, t, e - s)) { memcpy(b, t + (at - s), n); return 1; } } return im_[im].f && img_fw(im_[im].f, at, b, n);
}
static void let_go(void) { if (held) held->Close(held); held = 0; held_path[0] = 0; }
/* only what has changed goes to the disk. On STDfs all of it becomes true in one step, in the order in which it was written, a few seconds later at most: so there is no need to wait for the drive here,
 * and still nobody ever finds half of something. Firefox asks for that hundreds of times */
extern EFI_FILE *home_root; extern int stdfs_hold;
/* the file ends at `from`, and something comes behind `to`: on FAT whatever was on the disk before would be in between, so zeros are written there. STDfs gives zeros by itself */
static int zeros_to(EFI_FILE *f, u64 from, u64 to) { static u8 *z; u64 l; if (home_root || from >= to) return 1; if (!z && (z = page_alloc(65536))) memset(z, 0, 65536); if (!z || EFI_ERR(f->SetPosition(f, from))) return 0; while (from < to) { l = to - from > 65536 ? 65536 : to - from; if (EFI_ERR(f->Write(f, &l, z)) || !l) return 0; from += l; } return 1; }
static int patch_file(Node *n, Talk *t_) {                                   /* at most 4 MB at once, so that the main core gets to its other work; t_->n: go on there */
    EFI_FILE *f; u64 i, k, all = (n->size + PG - 1) / PG, b[160], z = sizeof b; EFI_FILE_INFO *in = (void *)b; EFI_GUID g = G_FINFO; int ok = 1, sent = 0; char dp[1200]; let_go(); if (!(f = file_open(disk_(n->path, 0, dp, sizeof dp), 1))) return 0; stdfs_hold++;
    if (EFI_ERR(f->GetInfo(f, &g, &z, in))) ok = 0; else if (in->FileSize > n->size) { in->FileSize = n->size; if (EFI_ERR(f->SetInfo(f, &g, in->Size, in))) ok = 0; }
    t_->n = 0; for (i = t_->at; ok && i < all; i = k + 1) { static u8 *t; u64 m, l; if (!t && !(t = page_alloc(4 << 20))) { ok = 0; break; }
#define HAS(x) ((x) < n->npg && n->pg[x] && (n->mapped || ((x) / 8 < n->ndb && n->db[(x) / 8] >> ((x) & 7) & 1)))
        for (k = i; k < all && k - i < 1024 && HAS(k); k++) memcpy(t + (k - i) * PG, (void *)n->pg[k], PG); if (k == i) continue; m = (k - i) * PG; if (i * PG + m > n->size) m = n->size - i * PG; l = m; if (i * PG > in->FileSize && !zeros_to(f, in->FileSize, i * PG)) ok = 0; if (i * PG + m > in->FileSize) in->FileSize = i * PG + m; if (!ok || EFI_ERR(f->SetPosition(f, i * PG)) || EFI_ERR(f->Write(f, &l, t)) || l != m) ok = 0; if (k < all && (sent += k - i) >= 1024) { t_->n = k; break; } k--; }
    if (ok && !t_->n) { z = sizeof b; if (EFI_ERR(f->GetInfo(f, &g, &z, in))) ok = 0; else if (in->FileSize != n->size) { u8 o = 0; z = 1; if (in->FileSize > n->size || !zeros_to(f, in->FileSize, n->size - 1) || EFI_ERR(f->SetPosition(f, n->size - 1)) || EFI_ERR(f->Write(f, &z, &o))) ok = 0; } }      /* longer, with nothing in it yet */
    f->Close(f); stdfs_hold--; return ok;
}
static int do_talk_(void *x);
/* ---- changes on their way to the disk. While somebody waits for the main core, which has the disks, he has the lock, and all programs stand still: also the one that plays sound. So what Firefox
 * changes in its folder and in the downloads goes into this queue, and the main core does it when it has time, in the same order. Before it answers a question (talk), the queue has to be empty,
 * so nobody ever sees an old state ---- */
typedef struct Dq { struct Dq *next, *prev; int op; char *a, *b; u8 *d; u64 at, n, size; } Dq; static Dq *volatile dq_first, *dq_last; static volatile int dq_lock, dq_bad; static volatile u64 dq_bytes; int xchg_(volatile int *p, int v); void pause_(void);
static EFI_FILE *put_f; static char put_path[512]; static void put_done(void) { u64 t = ticks_ms(); if (!put_f) return; put_f->Close(put_f); if ((t = ticks_ms() - t) > 300) klog("programs: the disk took %d ms to end %s\n", (int)t, put_path); put_f = 0; put_path[0] = 0; }
static int put_file(Dq *q) {                                                 /* some bytes of a file (n = 0: only its length). The file stays open for the next piece */
    u64 b[160], z = sizeof b, l = q->n; EFI_FILE_INFO *in = (void *)b; EFI_GUID g = G_FINFO; int ok = 1; let_go(); if (!put_f || strcmp(put_path, q->a)) { put_done(); if (!(put_f = file_open(q->a, 1))) return 0; snprintf(put_path, sizeof put_path, "%s", q->a); } stdfs_hold++;
    if (EFI_ERR(put_f->GetInfo(put_f, &g, &z, in))) ok = 0; else if (in->FileSize > q->size) { in->FileSize = q->size; if (EFI_ERR(put_f->SetInfo(put_f, &g, in->Size, in))) ok = 0; }
    if (ok && q->n) { if ((q->at > in->FileSize && !zeros_to(put_f, in->FileSize, q->at)) || EFI_ERR(put_f->SetPosition(put_f, q->at)) || EFI_ERR(put_f->Write(put_f, &l, q->d)) || l != q->n) ok = 0; } else if (ok && in->FileSize < q->size) { u8 o = 0; z = 1; if (!zeros_to(put_f, in->FileSize, q->size - 1) || EFI_ERR(put_f->SetPosition(put_f, q->size - 1)) || EFI_ERR(put_f->Write(put_f, &z, &o))) ok = 0; }
    stdfs_hold--; return ok;
}
static int dq_busy; static void dq_one(void) {
    Dq *q; int ok; Talk t; while (xchg_(&dq_lock, 1)) pause_(); if ((q = dq_first)) { dq_first = q->next; if (!dq_first) dq_last = 0; else dq_first->prev = 0; dq_bytes -= q->n + 200; } dq_lock = 0; if (!q) return; dq_busy++; { u64 t0 = ticks_ms();
    if (q->op == O_WRITE && exists(q->a) == 0) q->op = O_PUT, q->at = 0, q->size = q->n;      /* a new one: nothing can be lost, so it is written at once, and not first under another name */
    if (q->op == O_PUT) ok = put_file(q), lx_ntalk++; else { put_done(); memset(&t, 0, sizeof t); t.op = q->op; t.a = q->a; t.b = q->b; t.p = q->d ? (void *)q->d : ""; t.n = q->n; ok = do_talk_(&t); } if (!ok) klog("programs: %s could not be %s\n", q->a, q->op == O_REMOVE ? "removed" : q->op == O_RENAME ? "renamed" : "written"), dq_bad = q->op != O_REMOVE;
    if ((t0 = ticks_ms() - t0) > 300) klog("programs: the disk took %d ms for %d, %s, %d bytes at %d of %d\n", (int)t0, q->op, q->a, (int)q->n, (int)q->at, (int)q->size); }
    free(q->a); free(q->b); free(q->d); free(q); dq_busy--;
}
static void dq_down(u64 left) { if (dq_busy) return; while (dq_first && dq_bytes > left) dq_one(); if (!dq_first) put_done(); }      /* until only so much is left */
void lx_disk(int all) { u64 t = ticks_ms(); if (all) { dq_down(0); return; } if (dq_busy) return; while (dq_first && ticks_ms() - t < 3) dq_one(); if (!dq_first) put_done(); }      /* main, often: at most some milliseconds of it, or all */
static void dq_put_(int op, const char *a, const char *b, int link, u8 *d, u64 at, u64 n, u64 size) { char t[1200]; Dq *q = calloc(1, sizeof *q); if (!q) { free(d); dq_bad = 1; return; } q->op = op; q->a = strdup(disk_(a, link, t, sizeof t)); q->b = b ? strdup(disk_(b, link, t, sizeof t)) : 0; q->d = d; q->at = at; q->n = n; q->size = size; while (xchg_(&dq_lock, 1)) pause_(); if ((q->prev = dq_last)) dq_last->next = q; else dq_first = q; dq_last = q; dq_bytes += n + 200; dq_lock = 0; }
static void dq_put(int op, const char *a, const char *b, u8 *d, u64 at, u64 n, u64 size) { dq_put_(op, a, b, 0, d, at, n, size); }
int lx_queued(void) { return (int)(dq_bytes >> 10); }
static int own(const char *p) { return under(p, "/home/.firefox") || rich(p); } static int queued_(const char *p) { return own(p) || under(p, "/home/downloads"); }
/* does a question about p have to wait for the queue? Only if something in there is about the same file, a folder above it, or something below it */
static int near_(const char *p, const char *q) { size_t n, m; if (!p || !q) return 0; n = strlen(p); m = strlen(q); if (n > m) n = m; return !strnicmp(p, q, n) && ((!p[n] && !q[n]) || p[n] == '/' || q[n] == '/'); }
static int dq_about(const char *a) { Dq *q; int r = 0; while (xchg_(&dq_lock, 1)) pause_(); for (q = dq_first; q && !r; q = q->next) r = near_(a, q->a) || near_(a, q->b); dq_lock = 0; return r; }
/* How much may wait: 32 MB, more on a PC with much memory. Steam brings a thousand small files at once when it updates itself */
static u64 dq_room(void) { static u64 m; if (!m) { m = sys.mem_total / 64; if (m < 32 << 20) m = 32 << 20; if (m > 256 << 20) m = 256 << 20; } return m; }
/* n bytes of a file from at on, as they will be on the disk when all that waits is done: taken from what waits, so the disk is not asked and nobody waits for it. From the newest change back to the older ones: each page is the one that is
 * met first; a new name leads to the old one. 0: not all of it is there, or it is not simple */
u32 lx_fromq; static int dq_read(const char *path, u64 at, u8 *o, u64 n) {
    Dq *q; char name[1200]; u8 have[256]; u64 i, lim = ~0ull, np = (n + PG - 1) / PG, left = np; int r = 0; if (!dq_first || at & (PG - 1) || !n || np > 256 || strlen(path) >= sizeof name) return 0; strcpy(name, path); memset(have, 0, sizeof have); while (xchg_(&dq_lock, 1)) pause_();
    for (q = dq_last; q && left; q = q->prev) {
        if (q->op == O_RENAME) { if (q->b && !stricmp(q->b, name) && strlen(q->a) < sizeof name) { strcpy(name, q->a); continue; } if (near_(name, q->a) || near_(name, q->b)) break; continue; }
        if (!near_(name, q->a) || q->op == O_MKDIR) continue; if ((q->op != O_WRITE && q->op != O_PUT) || stricmp(q->a, name)) break;
        { u64 from = q->op == O_WRITE ? 0 : q->at, to = from + q->n, end = to < lim ? to : lim; if (from & (PG - 1)) break;
          for (i = 0; i < np; i++) { u64 p = at + i * PG, k = n - i * PG < PG ? n - i * PG : PG, m; if (have[i] || ((p < from || p >= to) && q->op == O_PUT)) continue; m = p < end ? end - p < k ? end - p : k : 0; if (m) memcpy(o + i * PG, q->d + (p - from), m); memset(o + i * PG + m, 0, k - m); have[i] = 1; left--; } }
        if (q->op == O_WRITE) q->size = q->n; if (q->size < lim) lim = q->size; }
    r = !left; dq_lock = 0; if (r) lx_fromq++; return r; }
u64 lx_diskt; volatile u64 lx_diskn;      /* how long the disk was asked, and for how much, since Firefox was started */
static int do_talk(void *x) { Talk *k = x; u64 a = rdtsc_(), t = ticks_ms(); int kb = (int)(dq_bytes >> 10); { u64 left = k->op == O_ALL ? k->n : 0; int all = k->op == O_ALL || k->op == O_END; while (dq_first && !dq_busy && (all ? dq_bytes > left : dq_about(k->a) || dq_about(k->b))) { if (ticks_ms() - t > 8) { k->again = 1; return 0; } dq_one(); } if (all && !dq_first && !dq_busy) put_done(); }      /* what waits for this file goes first, in its order; what comes after it can wait on. Only some milliseconds of it: then the main core looks after the keys and the screen, and is asked again */
    if (put_f && !dq_busy && (near_(k->a, put_path) || near_(k->b, put_path))) put_done();      /* still open from the piece before: a second look at it could see the old file */
    { int r = do_talk_(x); lx_diskt += rdtsc_() - a; if (k->op == O_READ || k->op == O_IMG) lx_diskn += k->n; if ((t = ticks_ms() - t) > 1000) klog("programs: the disk took %d ms for %d, %s, with %d KB on the way to it\n", (int)t, k->op, k->a ? k->a : "", kb); return r; } }
static int do_talk__(void *x); static int do_talk_(void *x) { extern int stdfs_lazy; int r; stdfs_lazy++; r = do_talk__(x); stdfs_lazy--; return r; }
static int do_talk__(void *x) {
    Talk *t = x; u64 b[160], n = sizeof b; EFI_FILE_INFO *i = (void *)b; EFI_FILE *f; EFI_GUID g = G_FINFO; lx_ntalk++;
    switch (t->op) {
    case O_STAT: if (!(f = file_open(t->a, 0))) return 0; if (EFI_ERR(f->GetInfo(f, &g, &n, i))) { f->Close(f); return 0; } t->type = i->Attr & 0x10 ? 1 : 2; t->size = i->FileSize; t->mtime = secs(&i->Modify) + clock_skew(); f->Close(f); return 1;
    case O_READ: if (!held || strcmp(held_path, t->a)) { let_go(); if (!(held = file_open(t->a, 0))) return 0; snprintf(held_path, sizeof held_path, "%s", t->a); } if (!strcmp(t->a, OLD)) return old_read(t->p, t->at, t->n); { u8 *o = t->p; u64 at = t->at, left = t->n, l; if (EFI_ERR(held->SetPosition(held, at))) return 0; while (left) { l = left; if (EFI_ERR(held->Read(held, &l, o))) return 0; if (!l) break; o += l; left -= l; } return 1; }
    case O_WRITE: let_go(); return write_file(t->a, t->p, t->n);
    case O_LIST: t->mtime = clock_skew(); t->ne = list_dir(t->a, &t->e); return t->ne >= 0;
    case O_MKDIR: return make_dir(t->a);
    case O_REMOVE: let_go(); return remove_path(t->a);
    case O_RENAME: { int ok; let_go(); stdfs_hold++; ok = !(exists(t->b) == 1 && !remove_path(t->b)) && file_rename(t->a, t->b); stdfs_hold--; return ok; }      /* hold: the old one goes and the new one comes in one step, also when the power fails */
    case O_IMG: return img_get((int)(t->at >> 60), t->at & ~(15ULL << 60), t->p, t->n);
    case O_MOUNT: { int im = (int)t->at, k = MAP + im; u8 *p; EFI_FILE *z; if (!im) lx_wall0 = js_wall_ms(), tsc_at = rdtsc_(); if (im_[im].f) return 1; if (!(z = im_[im].f = file_open(IMG[im], 0))) { im_[im].changed = 1; return 0; } if (EFI_ERR(z->GetInfo(z, &g, &n, i))) i->FileSize = 0; if (im_[im].mapped && im_[im].size == i->FileSize && im_[im].time == secs(&i->Modify)) return 1;      /* the same as last time: where it is on the disk is known */
        im_[im].size = i->FileSize; im_[im].time = secs(&i->Modify); im_[im].changed = 1; im_[im].mapped = fat_map(k, IMG[im]); if (im_[im].mapped && (p = page_alloc(16384))) { u64 e = fat_size(k) & ~(PG - 1); im_[im].mapped = e > 8192 && img_fw(z, 0, p, 4096) && fat_read(k, 0, p + 4096, 4096) && !memcmp(p, p + 4096, 4096) && img_fw(z, e - 4096, p, 4096) && fat_read(k, e - 4096, p + 4096, 4096) && !memcmp(p, p + 4096, 4096); page_free(p, 16384); } klog("programs: the image%s is read %s\n", im ? " with the tools" : "", im_[im].mapped ? "directly" : "through the firmware"); return 1; }
    case O_END: { int k; let_go(); for (k = 0; k < SQ_IMAGES; k++) { if (im_[k].f) im_[k].f->Close(im_[k].f); im_[k].f = 0; } return 1; }
    case O_PATCH: return patch_file(t->p, t);
    case O_SPACE: { u64 *o = t->p; int home_space(u64 *, u64 *); void fs_stat(void); if (!home_space(&o[0], &o[1])) fs_stat(), o[0] = sys.disk_total, o[1] = sys.disk_free; return 1; }
    case O_ALL: return 1; case O_RND: random_bytes(t->p, (int)t->n); return 1;
    case O_WRITABLE: return !path_ro(t->a);
    } return 0;
}
static int talk(int op, const char *a, const char *b, void *p, u64 at, u64 n, Talk *o) { Talk t; int r; char x[1200], y[1200]; memset(&t, 0, sizeof t); t.op = op; if (a && rich(a) && !strstr(a, LNK)) a = disk_(a, 0, x, sizeof x); if (b && rich(b) && !strstr(b, LNK)) b = disk_(b, 0, y, sizeof y); t.a = a; t.b = b; t.p = p; t.at = at; t.n = n; if (op == O_READ && a && dq_read(a, at, p, n)) return 1; u64 began = lx_ns(); for (;;) { t.again = 0; r = on_main(do_talk, &t); if (!t.again) break; if (thread_id()) { u64 z = rdtsc_(); while (rdtsc_() - z < tsc_ms()) pause_(); } } if ((i64)(lx_ns() - began) > 400000000) klog("programs: everybody waited %d ms for %d, %s, %d KB are on the way to the disk\n", (int)((lx_ns() - began) / 1000000), op, a ? a : "", lx_queued()); if (o) *o = t; return r; }
/* what is in the own folders of Firefox, Discord and the games, as far as somebody has asked: nobody else changes anything there while it runs */
typedef struct St { struct St *next, *sib; int type, known; u64 size; i64 mtime; char *link; u8 low, lt, wh; char path[1]; } St; enum { NST = 16384 }; static St *st_[NST], *sib_[NST];      /* sib_: the same ones once more, by the folder that they are in (sib): a folder is listed without looking at everything that is known, which Steam does a thousand times a second. link: where it leads to, once somebody has asked. lt: what the other drive has there, low: that is what a program sees, wh: it was deleted */ static int can_own = -1;
/* ---- other drives. A folder of /home/.games has another one under it, from a drive that is only read (mt_). What is in both is the one of our disk. Of what is only in the lower one, a program sees that too (low), until it
 * changes it: then a file is copied first, and the folders on the way are made. What it deletes is still there below, so a small file says that it is not to be seen (its name ends with U+E0FE). That one stays when something new
 * gets the name, so that an old folder does not shine through. Nothing here ever asks for a change of anything in `from` ---- */
static struct { char at[200], from[300]; } mt_[LX_MOUNTS]; static volatile int nmt, mt_new;
void lx_mounts(const char *at, const char *from) { if (!at) nmt = 0; else if (nmt < LX_MOUNTS) { snprintf(mt_[nmt].at, sizeof mt_[0].at, "%s", at); snprintf(mt_[nmt].from, sizeof mt_[0].from, "%s", from); nmt++; } mt_new = 1; }      /* main core, before Steam starts */
static int mount_of(const char *p) { int i; for (i = 0; i < nmt; i++) if (below(p, mt_[i].at)) return i; return -1; }
static int stat_(const char *p, Talk *t);
static const char *low_path(const char *p, char *o, int n) { int i = mount_of(p); if (i < 0) return 0; if (snprintf(o, n, "%s%s", mt_[i].from, p + strlen(mt_[i].at)) >= n) return 0; return o; }
static i64 now_s(void) { return lx_wall0 / 1000 + lx_ns() / 1000000000; }
static u32 st_hash(const char *p, size_t n) { u32 h = 5381; for (; n--; p++) h = h * 33 ^ (u8)(*p >= 'A' && *p <= 'Z' ? *p + 32 : *p); return h & (NST - 1); }
static St **st_at(const char *p) { u32 h = 5381; const char *q; St **s; for (q = p; *q; q++) h = h * 33 ^ (u8)(*q >= 'A' && *q <= 'Z' ? *q + 32 : *q); for (s = &st_[h & (NST - 1)]; *s && stricmp((*s)->path, p); s = &(*s)->next); return s; }
static void st_set(const char *p, int type, u64 size, i64 mtime) { St **s, *n; if (!own(p)) return; s = st_at(p); if (!(n = *s)) { if (!(n = calloc(1, sizeof *n + strlen(p)))) return; strcpy(n->path, p); *s = n; { const char *e = strrchr(p, '/'); St **q = &sib_[st_hash(p, e ? (size_t)(e - p) : 0)]; n->sib = *q; *q = n; } } free(n->link); n->link = 0; n->low = 0; n->type = type; n->size = size; n->mtime = mtime; if (type != 1) n->known = 0; }
static void st_drop(void) { int i; St *s; for (i = 0; i < NST; i++) while ((s = st_[i])) st_[i] = s->next, free(s->link), free(s); memset(sib_, 0, sizeof sib_); can_own = -1; }
static int is_link(const char *p) { St *s = rich(p) ? *st_at(p) : 0; return s && s->type == 3; }
/* known: everything in that folder is here, so what is not here is not there. Firefox often asks for names that are new */
static void st_known(const char *d) { St *s = *st_at(d); if (!s) st_set(d, 0, 0, 0), s = *st_at(d); if (s) s->known = 1; }
static int shines(const char *d) { int i = mount_of(d); St *s; Talk t; if (i < 0) return 0; if (!stricmp(d, mt_[i].at)) return 1; if (!*st_at(d)) stat_(d, &t); return (s = *st_at(d)) && s->lt == 1 && !s->wh; }      /* does a folder show what the one below has? */
static void st_list(const char *d) {
    Talk t; int i, sh = shines(d), up = 0, lo = 0; char q[1300], w[600]; St *s = *st_at(d); i64 when = s && s->low ? s->mtime : 0;
    if (!(s && s->low) && talk(O_LIST, d, 0, 0, 0, 0, &t)) { up = 1; for (i = 0; i < t.ne; i++) { int l = rich(d) ? from_disk(t.e[i].name) : 0; snprintf(q, sizeof q, "%s/%s", d, t.e[i].name); if (l == 2) { if (!*st_at(q)) st_set(q, 0, 0, 0); if ((s = *st_at(q))) s->wh = 1; continue; } if (!*st_at(q) || ((*st_at(q))->wh && !(*st_at(q))->type)) st_set(q, l ? 3 : t.e[i].dir ? 1 : 2, t.e[i].size, secs_c(&t.e[i].mod) + t.mtime); } free(t.e); }
    if (sh && low_path(d, w, sizeof w) && talk(O_LIST, w, 0, 0, 0, 0, &t)) { lo = 1; for (i = 0; i < t.ne; i++) { snprintf(q, sizeof q, "%s/%s", d, t.e[i].name); s = *st_at(q); if (!s || (!s->type && !s->wh)) { st_set(q, t.e[i].dir ? 1 : 2, t.e[i].size, secs_c(&t.e[i].mod) + t.mtime); if ((s = *st_at(q))) s->low = 1; } if (s) s->lt = t.e[i].dir ? 1 : 2; } free(t.e); }
    if (!up && !lo) st_set(d, 0, 0, 0); else { st_set(d, 1, 0, when ? when : now_s()); if (!up && (s = *st_at(d))) s->low = 1; } st_known(d);
}
static int stat_(const char *p, Talk *t) {
    St *s; char d[1024], *e; if (!own(p)) return talk(O_STAT, p, 0, 0, 0, 0, t); if (!(s = *st_at(p))) { snprintf(d, sizeof d, "%s", p); e = strrchr(d, '/'); *e = 0;
        if (own(d)) { if (!(s = *st_at(d)) || !s->known) st_list(d); s = *st_at(p); memset(t, 0, sizeof *t); if (!s) return 0; } else { int r = talk(O_STAT, p, 0, 0, 0, 0, t); st_set(p, r ? t->type : 0, t->size, t->mtime); return r; } }
    memset(t, 0, sizeof *t); t->type = s->type; t->size = s->size; t->mtime = s->mtime; return s->type != 0;
}
static int writable(const char *p) { if (!own(p)) return talk(O_WRITABLE, p, 0, 0, 0, 0, 0); if (can_own < 0) can_own = talk(O_WRITABLE, p, 0, 0, 0, 0, 0); return can_own; }
/* before something is made in folder d: when it is only on the other drive, it is made here too, and its contents are seen as before */
static int up_dirs(const char *d) { char p[1024], *e; St *s; if (mount_of(d) < 0 || !(s = *st_at(d)) || !s->low || s->type != 1) return 1; snprintf(p, sizeof p, "%s", d); if (!(e = strrchr(p, '/'))) return 0; *e = 0; if (!up_dirs(p)) return 0; dq_put_(O_MKDIR, d, 0, 0, 0, 0, 0, 0); s->low = 0; return 1; }
static int is_low(const char *p) { St *s = nmt && rich(p) ? *st_at(p) : 0; return s && s->low; }
static void hide(const char *p) { St *s = nmt && rich(p) ? *st_at(p) : 0; if (!s || !s->lt || s->wh) return; { char d[1024], *e; snprintf(d, sizeof d, "%s", p); if ((e = strrchr(d, '/'))) *e = 0; up_dirs(d); } dq_put_(O_WRITE, p, 0, 2, 0, 0, 0, 0); s->wh = 1; }
/* these change something: at once, or in the queue */
static int change(int op, const char *a, const char *b) {
    if (op == O_REMOVE && is_low(a)) { hide(a); st_set(a, 0, 0, 0); return 1; }
    int r = 1; if (queued_(a) && (!b || queued_(b))) dq_put_(op, a, b, op != O_WRITE && is_link(a), 0, 0, 0, 0); else r = talk(op, a, b, op == O_WRITE ? "" : 0, 0, 0, 0); if (!r) return 0;
    if (op == O_WRITE) st_set(a, 2, 0, now_s()); else if (op == O_MKDIR) st_set(a, 1, 0, now_s()), own(a) ? st_known(a) : (void)0; else if (op == O_REMOVE) hide(a), st_set(a, 0, 0, 0); else if (op == O_RENAME) { hide(a); St *s = own(a) && own(b) ? *st_at(a) : 0; if (s && s->type >= 2) { u64 z = s->size; i64 m = s->mtime; char *k = s->link; int ty = s->type; s->link = 0; st_set(b, ty, z, m); if ((s = *st_at(b))) s->link = k; else free(k); st_set(a, 0, 0, 0); } else { int c = can_own; st_drop(); can_own = c; } } return 1;
}
u64 lx_from(void) { return tsc_at; } u64 lx_ns(void) { u64 d = rdtsc_() - tsc_at, f = tsc_ms(); return d / f * 1000000 + d % f * 1000000 / f; }
static int from_img(int im, u64 at, void *b, u64 n) { return talk(O_IMG, 0, 0, b, at | (u64)im << 60, n, 0); }
/* what sildenOS wants from Firefox (linux/system/etc/firefox), made for the Linux of vm.c: here the downloads are in another place, and pages are kept in memory instead of on the disk */
static MemEnt *mem_add(const char *path, int type); Node *mem_node(void); static u64 nkept, kept_bytes;
static void policies(void) {
    static const char P[] = "/etc/firefox/policies/policies.json", D[] = "/home/silden/sildenOS/downloads"; char *t, *a; SqNode s, x; int i; static const char *const way[] = { "etc", "firefox", "policies", "policies.json", 0 }; MemEnt *m; if (!sq_root(&s, 0)) return; for (i = 0; way[i]; i++) { if (!sq_find(&s, way[i], (int)strlen(way[i]), &x)) return; s = x; }
    if (s.size > 60000 || !(t = calloc(1, s.size + 100))) return; if (sq_read(&s, 0, t, s.size) < 0) { free(t); return; } if ((a = strstr(t, D))) memmove(a + 15, a + sizeof D - 1, strlen(a + sizeof D - 1) + 1), memcpy(a, "/home/downloads", 15); if ((a = strstr(t, "\"browser.cache.disk.capacity\": { \"Value\": 262144"))) { static const char N[] = "\"browser.cache.disk.enable\"  : { \"Value\": false "; memcpy(a, N, sizeof N - 1); }
    lx_mkdir("/etc/firefox/policies"); if ((m = mem_add(P, 2)) && (m->node = mem_node())) m->node->no = m->no, m->node->mode = 0644, node_write(m->node, 0, t, strlen(t)); free(t);
}
/* the tools' image. It may arrive while Firefox runs, so everything that starts in the terminal looks for it */
void lxfs_tools(void) { int r, i; for (i = 1; i < SQ_IMAGES; i++) { if (sq_mounted(i) && im_[i].f) continue; r = talk(O_MOUNT, 0, 0, 0, i, 0, 0); if (im_[i].changed) sq_drop(i), im_[i].changed = 0; if (r && !sq_mount(i)) klog("programs: %s is damaged\n", IMG[i]); } }
/* what Linux says about the processor in /sys: how many threads there are for programs, and the caches. Wine asks for it, and a game that divides its work by that does not go on without an answer. Each of the CORES counts as a core of its own, as in
 * /proc/cpuinfo and sched_getaffinity. The caches are as the processor describes them (AMD 8000001D, Intel 4); the last one is everybody's */
static void sys_file(const char *d, const char *name, const char *t) { char p[200]; MemEnt *m; snprintf(p, sizeof p, "%s/%s", d, name); if ((m = mem_add(p, 2)) && (m->node = mem_node())) m->node->no = m->no, m->node->mode = 0444, node_write(m->node, 0, t, strlen(t)), node_write(m->node, strlen(t), "\n", 1); }
static void sys_cpus(void) {
    static const char C[] = "/sys/devices/system/cpu"; void cpuid2(u32 leaf, u32 sub, u32 *out); char d[120], t[80]; u32 r[4], leaf; int i, k; lx_mkdir("/sys/devices/system"); lx_mkdir(C); snprintf(t, sizeof t, "0-%d", CORES - 1); sys_file(C, "present", t); sys_file(C, "online", t); sys_file(C, "possible", t);
    lx_mkdir("/sys/devices/system/node"); sys_file("/sys/devices/system/node", "online", "0"); lx_mkdir("/sys/devices/system/node/node0"); snprintf(t, sizeof t, "%x", (1 << CORES) - 1); sys_file("/sys/devices/system/node/node0", "cpumap", t);
    cpuid2(0, 0, r); leaf = r[1] == 0x756E6547 ? 4 : 0x8000001D; if (leaf != 4) { cpuid2(0x80000000, 0, r); if (r[0] < leaf) leaf = 0; }
    for (i = 0; i < CORES; i++) {
        snprintf(d, sizeof d, "%s/cpu%d", C, i); lx_mkdir(d); snprintf(d, sizeof d, "%s/cpu%d/topology", C, i); lx_mkdir(d); sys_file(d, "physical_package_id", "0"); snprintf(t, sizeof t, "%d", i); sys_file(d, "core_id", t); snprintf(t, sizeof t, "%x", 1 << i); sys_file(d, "thread_siblings", t); snprintf(t, sizeof t, "%x", (1 << CORES) - 1); sys_file(d, "core_siblings", t);
        snprintf(d, sizeof d, "%s/cpu%d/cache", C, i); lx_mkdir(d); for (k = 0; leaf && k < 4; k++) { u32 kind, level, line, ways, sets; cpuid2(leaf, k, r); if (!(kind = r[0] & 31)) break; level = r[0] >> 5 & 7; line = (r[1] & 4095) + 1; ways = (r[1] >> 22) + 1; sets = r[2] + 1;
            snprintf(d, sizeof d, "%s/cpu%d/cache/index%d", C, i, k); lx_mkdir(d); sys_file(d, "type", kind == 1 ? "Data" : kind == 2 ? "Instruction" : "Unified"); snprintf(t, sizeof t, "%u", level); sys_file(d, "level", t); snprintf(t, sizeof t, "%u", line); sys_file(d, "coherency_line_size", t); snprintf(t, sizeof t, "%u", ways); sys_file(d, "ways_of_associativity", t);
            snprintf(t, sizeof t, "%uK", (u32)((u64)line * ((r[1] >> 12 & 1023) + 1) * ways * sets >> 10)); sys_file(d, "size", t); snprintf(t, sizeof t, "%x", level > 2 ? (1 << CORES) - 1 : 1 << i); sys_file(d, "shared_cpu_map", t); } }
}
int lxfs_start(char *why, int n) { st_drop(); nkept = kept_bytes = 0; dq_bad = 0; int r = talk(O_MOUNT, 0, 0, 0, 0, 0, 0), i; sq_raw = from_img; numbers = 1000000; if (im_[0].changed) sq_drop(0), im_[0].changed = 0; if (r && !sq_mount(0)) { snprintf(why, n, "%s is damaged", IMG[0]); return 0; } for (i = 0; memroot[i]; i++) lx_mkdir(memroot[i]); lx_mkdir("/run/user"); lx_mkdir("/run/user/1000"); lx_mode("/run/user/1000", 0700); policies(); sys_cpus(); return 1; }
static void unpipe(MemEnt *m);
void lxfs_end(void) { MemEnt *m; Node *n; while ((m = mem)) { mem = m->next; if (m->node) node_put(m->node); unpipe(m); free(m->path); free(m->link); free(m); } memset(mem_h, 0, sizeof mem_h); nspecial = 0; while ((n = nodes)) { u64 i; nodes = n->next; if (n->dirty && n->kind == N_HOME && !n->gone) lx_sync(n); for (i = 0; i < n->npg; i++) if (n->pg[i]) pg_free(n->pg[i]); free(n->pg); free(n->db); free(n->path); free(n->low); free(n); } memset(node_h, 0, sizeof node_h); talk(O_END, 0, 0, 0, 0, 0, 0); }      /* the lists of the image stay, for the next program */

/* ---- contents ---- */
static u32 hash_(const char *p, int fold);       /* node_h: those of /home that have a name, by it */
static void node_in(Node *n) { Node **h = &node_h[hash_(n->path, 1)]; n->hn = *h; *h = n; }
static void node_out(Node *n) { Node **h; if (n->kind != N_HOME || !n->path) return; for (h = &node_h[hash_(n->path, 1)]; *h && *h != n; h = &(*h)->hn); if (*h) *h = n->hn; n->hn = 0; }
static Node *node_new(int kind, u64 size) { Node *n = calloc(1, sizeof *n); if (!n) return 0; n->kind = kind; n->refs = 1; n->size = size; n->no = ++numbers; n->mtime = lx_wall0 / 1000 + lx_ns() / 1000000000; n->next = nodes; nodes = n; return n; }
Node *mem_node(void) { return node_new(N_MEM, 0); }
static void node_drop(Node *n) { Node **p; u64 i; node_out(n); for (p = &nodes; *p && *p != n; p = &(*p)->next); if (*p) *p = n->next; for (i = 0; i < n->npg; i++) if (n->pg[i]) pg_free(n->pg[i]); free(n->pg); free(n->db); free(n->path); free(n->low); free(n); }
/* files that Firefox has closed stay in memory for a while: it often opens them again */
enum { KEEP = 400, KEEP_MB = 64 }; static u64 keeps;
static void unkeep(Node *n) { if (n->kept) n->kept = 0, nkept--, kept_bytes -= n->size; }
static int keep(Node *n) { if (n->kind != N_HOME || n->gone || !n->path || !own(n->path) || n->size > 1 << 20) return 0; n->mapped = 0; n->kept = ++keeps; nkept++; kept_bytes += n->size; while (nkept > KEEP || kept_bytes > (u64)KEEP_MB << 20) { Node *o = 0, *q; for (q = nodes; q; q = q->next) if (q->kept && (!o || q->kept < o->kept)) o = q; if (!o) break; unkeep(o); if (o == n) return 0; node_drop(o); } return 1; }
void node_put(Node *n) { if (!n || --n->refs > 0 || n->kind == N_IMG) return; if (n->kind == N_DEV) { int share_unmap(Node *n); if (!share_unmap(n)) nvf_unmap(n); return; } if (n->kind == N_HOME && n->dirty && !n->gone) { n->refs = 1; lx_sync(n); n->refs = 0; } if (!keep(n)) node_drop(n); }
static int room(Node *n, u64 i) { u64 k; u64 *p; if (i < n->npg) return 1; k = i + 16 + i / 4; if (k > 1 << 26 || !(p = realloc(n->pg, k * 8))) return 0; memset(p + n->npg, 0, (k - n->npg) * 8); n->pg = p; n->npg = k; return 1; }
/* page i of it, with what belongs there. 0: no memory, or the disk did not answer. Behind the end: only zeros */
u64 node_page(Node *n, u64 i, int make) {
    u64 p, at = i * PG, k; if (i < n->npg && n->pg[i]) return n->pg[i]; pager_need(); if (!room(n, i)) return 0;
    if (n->kind == N_HOME && at < n->sq.size) {                              /* sq.size: how long it is on the disk. 256 KB at once, 1 MB of the large ones: Firefox' own */
        u64 m = n->sq.size > 8 << 20 ? 256 : 64, a = i & ~(m - 1), j; u8 *t; if (m == 256 && a && n->pg[a - 1]) m = 1024;      /* it is read from one end to the other: 4 MB, which a fast drive brings in a few pieces at the same time */
        if ((a + m) * PG > n->sq.size) m = (n->sq.size + PG - 1) / PG - a; if (!room(n, a + m)) return 0; { static u8 *four; if (!four && !(four = page_alloc(4 << 20))) return 0; t = four; }      /* everybody here has the lock, so one is enough */ k = n->sq.size - a * PG; if (k > m * PG) k = m * PG; memset(t + k, 0, m * PG - k); if (!talk(O_READ, n->low ? n->low : n->path, 0, t, a * PG, k, 0)) return 0;
        for (j = 0; j < m; j++) if (!n->pg[a + j]) { if (!(p = pg_new(0))) break; memcpy((void *)p, t + j * PG, PG); n->pg[a + j] = p; } return n->pg[i]; }
    if (!(p = pg_new(1))) return 0; if (n->kind == N_IMG && at < n->sq.size && sq_read(&n->sq, at, (void *)p, PG) < 0) { pg_free(p); return 0; } n->pg[i] = p; return p;
}
i64 node_read(Node *n, u64 at, void *b, u64 len) { u8 *o = b; u64 done = 0; if (at >= n->size) return 0; if (len > n->size - at) len = n->size - at; while (done < len) { u64 k = PG - ((at + done) & (PG - 1)), p; if (k > len - done) k = len - done; if (!(p = node_page(n, (at + done) / PG, 0))) return done ? (i64)done : -5; memcpy(o + done, (u8 *)p + ((at + done) & (PG - 1)), k); done += k; } return (i64)done; }
i64 node_write(Node *n, u64 at, const void *b, u64 len) { const u8 *o = b; u64 done = 0; if (at > 1ULL << 38 || at + len > 1ULL << 38) return -27; while (done < len) { u64 k = PG - ((at + done) & (PG - 1)), p; if (k > len - done) k = len - done; if (!(p = node_page(n, (at + done) / PG, 1))) break; memcpy((u8 *)p + ((at + done) & (PG - 1)), o + done, k); done += k; } if (at + done > n->size) n->size = at + done; n->dirty = 1; node_touch(n, at, done); n->mtime = lx_wall0 / 1000 + lx_ns() / 1000000000; return done ? (i64)done : len ? -28 : 0; }
i64 lx_size(Node *n, u64 size) { u64 i; if (n->kind == N_IMG) return -30; if (size > 1ULL << 38) return -27; if (size < n->size) { u64 p; if (size & (PG - 1) && (p = node_page(n, size / PG, 1))) memset((u8 *)p + (size & (PG - 1)), 0, PG - (size & (PG - 1))), node_touch(n, size, 1); for (i = (size + PG - 1) / PG; i < n->npg; i++) if (n->pg[i]) pg_free(n->pg[i]), n->pg[i] = 0; if (n->kind == N_HOME && n->sq.size > size) n->sq.size = size; } n->size = size; n->dirty = 1; return 0; }
#define HAS_(x) ((x) < n->npg && n->pg[x] && (n->mapped || ((x) / 8 < n->ndb && n->db[(x) / 8] >> ((x) & 7) & 1)))
static i64 sync_later(Node *n) {
    u64 i, k, all = (n->size + PG - 1) / PG; u8 *t; if (dq_bytes > dq_room()) talk(O_ALL, 0, 0, 0, 0, dq_room() - (1 << 20), 0);      /* everybody waits meanwhile: so only as much as has to be. A FAT disk needs seconds for all of it */
    if (!home_root && n->size <= 256 << 10) { if (!(t = malloc(n->size + 1))) return -12; if (node_read(n, 0, t, n->size) != (i64)n->size) { free(t); return -5; } dq_put(O_WRITE, n->path, 0, t, 0, n->size, 0); }
    else { for (i = 0; i < all; i = k) { u64 m, j; if (!HAS_(i)) { k = i + (!n->mapped && !(i & 7) && (i / 8 >= n->ndb || !n->db[i / 8]) ? 8 : 1); continue; } for (k = i; k < all && k - i < 1024 && HAS_(k); k++);      /* up to 4 MB in one piece: that is what an SSD is fast with, four times as fast as with 1 MB */ m = (k - i) * PG; if (!(t = malloc(m))) return -12; for (j = i; j < k; j++) memcpy(t + (j - i) * PG, (void *)n->pg[j], PG); if (i * PG + m > n->size) m = n->size - i * PG; dq_put(O_PUT, n->path, 0, t, i * PG, m, n->size); if (dq_bytes > dq_room() * 3 / 2) talk(O_ALL, 0, 0, 0, 0, dq_room() * 3 / 2 - (1 << 20), 0); }
        dq_put(O_PUT, n->path, 0, 0, 0, 0, n->size); }
    if (!n->mapped) n->dirty = 0; if (n->db) memset(n->db, 0, n->ndb); n->nd = 0; n->sq.size = n->size; st_set(n->path, 2, n->size, n->mtime); if (dq_bad) { dq_bad = 0; return -5; } return 0;
}
i64 lx_sync(Node *n) { if (n->path && !strcmp(n->path, OLD)) { n->dirty = 0; return 0; }      /* the old disk is mended in memory, for as long as somebody has it open. The file stays as it is */
    u8 *t; int ok; if (n->kind != N_HOME || !n->dirty || n->gone) return 0; if (n->path && queued_(n->path)) return sync_later(n); if (n->path && ((home_root && !strncmp(n->path, "/home/", 6)) || n->size > 256 << 10)) { Talk go; go.n = 0; do ok = talk(O_PATCH, n->path, 0, n, go.n, 0, &go); while (ok && go.n); if (!ok) { klog("programs: %s could not be written\n", n->path); return -5; } if (!n->mapped) n->dirty = 0; if (n->db) memset(n->db, 0, n->ndb); n->nd = 0; n->sq.size = n->size; return 0; } if (!(t = malloc(n->size + 1))) return -12; if (node_read(n, 0, t, n->size) != (i64)n->size) { free(t); return -5; } ok = talk(O_WRITE, n->path, 0, t, 0, n->size, 0); free(t); if (!ok) { klog("programs: %s could not be written\n", n->path); return -5; } n->dirty = 0; if (n->db) memset(n->db, 0, n->ndb); n->nd = 0; n->sq.size = n->size; return 0; }
void lx_random(void *b, u64 n) { random_bytes(b, (int)n); }
void node_touch(Node *n, u64 at, u64 len) { u64 i = at / PG, e = (at + len + PG - 1) / PG; if (n->kind != N_HOME) return; if ((e + 7) / 8 > n->ndb) { u64 k = (e + 7) / 8 + 64 + e / 32; u8 *p = realloc(n->db, k); if (!p) { n->mapped = 1; return; } memset(p + n->ndb, 0, k - n->ndb); n->db = p; n->ndb = k; } for (; i < e; i++) if (!(n->db[i / 8] >> (i & 7) & 1)) n->db[i / 8] |= 1 << (i & 7), n->nd++; if (n->nd >= 1024) lx_sync(n); }      /* not more than 4 MB of each file waits for the disk */
/* what programs are told about disks; about memory: lx_mem in lx.c */
u64 lx_free(u64 *all) { static u64 b[2], at; if (!at || lx_ns() - at > 10000000000ULL || lx_ns() < at) talk(O_SPACE, 0, 0, b, 0, 0, 0), at = lx_ns() + 1; *all = b[0]; return b[1] > 64 << 20 ? b[1] - (64 << 20) : 0; }

/* ---- names ---- */
/* Names are looked up in a table, not by going through everything: Steam's update asks for 50 files a second in folders that lie ten deep, and each folder on the way is looked up as well. Everybody waits meanwhile, also who plays a film */
static u32 hash_(const char *p, int fold) { u32 h = 5381; for (; *p; p++) h = h * 33 ^ (u8)(fold && *p >= 'A' && *p <= 'Z' ? *p + 32 : *p); return (h ^ h >> 12) & (NHASH - 1); }
static void mem_in(MemEnt *m) { MemEnt **h = &mem_h[hash_(m->path, 0)]; m->hn = *h; *h = m; }
static void mem_out(MemEnt *m) { MemEnt **h = &mem_h[hash_(m->path, 0)]; for (; *h && *h != m; h = &(*h)->hn); if (*h) *h = m->hn; m->hn = 0; }
static MemEnt *mem_at(const char *p) { MemEnt *m; for (m = mem_h[hash_(p, 0)]; m; m = m->hn) if (!strcmp(m->path, p)) return m; return 0; }
static MemEnt *mem_add(const char *p, int type) { MemEnt *m = calloc(1, sizeof *m); if (!m || !(m->path = strdup(p))) { free(m); return 0; } m->type = type; m->no = ++numbers; m->mtime = lx_wall0 / 1000 + lx_ns() / 1000000000; m->next = mem; mem = m; mem_in(m); return m; }
static int in_mem(const char *p) { int i; for (i = 0; memroot[i]; i++) if (under(p, memroot[i])) return 1; return 0; }
static const struct { const char *n; int kind; } devs[] = { { "null", F_NULL }, { "zero", F_ZERO }, { "full", F_FULL }, { "random", F_RANDOM }, { "urandom", F_RANDOM }, { "sound", F_SOUND }, { "mic", F_MIC }, { "tty", F_TTY }, { "console", F_TTY }, { "stdin", 0 }, { "stdout", 1 }, { "stderr", 2 }, { "fd", -1 }, { "shm", -2 }, { "nvidiactl", F_GPU }, { "nvidia0", F_GPU }, { "mic1", F_MIC }, { "mic2", F_MIC }, { "mic3", F_MIC }, { "mic4", F_MIC }, { "mic5", F_MIC }, { "mic6", F_MIC }, { "share", F_SHARE } };
enum { NDEV = sizeof devs / sizeof *devs };
static int dev_of(const char *p) { int i; if (strncmp(p, "/dev/", 5)) return -1; for (i = 0; i < NDEV; i++) if (!strcmp(p + 5, devs[i].n)) return (devs[i].kind == F_GPU && !nvf_may()) || (devs[i].kind == F_SHARE && !(cur && job[cur->job].desk == 1)) ? -1 : i; return -1; }      /* share: for Discord only (cast.c) */
static Node *open_home(const char *p) { Node *n; for (n = node_h[hash_(p, 1)]; n; n = n->hn) if (!n->gone && !stricmp(n->path, p)) return n; return 0; }
/* the number of a file of /home comes from its name, so an open one that gets another name gets another number: programs compare that of the open file with that of the name (cp does) */
static u64 no_of(const char *p) { char t[1024]; int i; for (i = 0; p[i] && i < 1023; i++) t[i] = p[i] >= 'A' && p[i] <= 'Z' ? p[i] + 32 : p[i]; return 1ULL << 32 | crc32(0, t, i); }
/* what is at l->path, a whole path without links in front of its last part */
static void look_at(Loc *l, const SqNode *dir, const char *name, int len) {
    const char *p = l->path; MemEnt *m; Talk t; int i; l->type = 0; l->node = 0; l->mode = 0; l->size = 0; l->mtime = 1700000000;
    if (!strcmp(p, "/run/old-firefox.img")) { strcpy(l->path, OLD); l->where = L_HOME; if (talk(O_STAT, l->path, 0, 0, 0, 0, &t)) l->type = t.type, l->size = (u64)OPIECES * OPIECE, l->no = 77, l->mode = 0444; return; }      /* the disk of the virtual machine that Firefox had until 1.81, only for reading (fox.c takes the profile out of it) */
    if (in_mem(p)) { l->where = L_MEM; if ((m = mem_at(p))) { l->type = m->type; l->no = m->no; l->mtime = m->mtime; l->node = m->node; if (m->node) l->size = m->node->size, l->mtime = m->node->mtime, l->mode = m->node->mode; else if (m->link) l->size = strlen(m->link); if (!l->mode) l->mode = m->mode ? m->mode & 07777 : m->type == 1 ? 0777 : m->type == 3 ? 0777 : 0644; } }
    else if (under(p, "/dev")) { l->where = L_DEV; if (!strcmp(p, "/dev")) l->type = 1, l->no = 3; else if ((i = dev_of(p)) >= 0) l->type = devs[i].kind == -2 ? 1 : devs[i].kind < 3 && devs[i].kind != F_TTY ? 3 : devs[i].kind == F_SOUND || devs[i].kind == F_MIC ? 6 : 5, l->no = 10 + i; l->mode = l->type >= 5 ? 0666 : 0755; }
    else if (under(p, "/proc")) { l->where = L_PROC; l->type = procfs_type(p); l->no = 5000 + crc32(0, p, strlen(p)); l->mode = l->type == 2 ? strcmp(p, "/proc/sildenos/ask") ? 0444 : 0200 : 0555; }
    else if (hidden(p)) l->where = L_HOME;
    else if (nspecial && rich(p) && (m = mem_at(p))) l->where = L_MEM, l->type = m->type, l->no = m->no, l->mtime = m->mtime, l->mode = m->mode ? m->mode & 07777 : 0755;
    else if (!strcmp(p, "/home")) l->where = L_HOME, l->type = 1, l->no = 2, l->mode = 0755;      /* it is on the way to every file of Firefox: nobody has to ask the disk */
    else if (in_host(p)) { l->where = L_HOME; if (stat_(p, &t)) { Node *n = open_home(p); l->type = t.type; l->size = n ? n->size : t.size; l->mtime = n && n->dirty ? n->mtime : t.mtime ? t.mtime : 1; l->no = no_of(p); l->mode = 0755; } }
    else { l->where = L_IMG; if (!dir) { if (sq_root(&l->sq, !cur || !job[cur->job].view || job[cur->job].view & 8)) l->type = 1; } else if (sq_find(dir, name, len, &l->sq)) l->type = l->sq.type; if (l->type) l->mode = l->sq.mode & 07777, l->size = l->type == 1 ? 4096 : l->sq.size, l->mtime = l->sq.mtime, l->no = l->sq.no; else if (!strcmp(p, "/")) l->type = 1, l->no = 1, l->mode = 0755; }
}
int lx_link(const Loc *l, char *o, int cap) { MemEnt *m; int i; if (l->type != 3) return -22; if (l->where == L_HOME) { St *s = *st_at(l->path); char t[1200], *k; if (!s || s->type != 3) return -2; if (!s->link) { if (s->size > 1023 || !(k = calloc(1, s->size + 1)) || !talk(O_READ, disk_(l->path, 1, t, sizeof t), 0, k, 0, s->size, 0)) return -5; s->link = k; } return snprintf(o, cap, "%s", s->link); }
    if (l->where == L_IMG) { SqNode s = l->sq; return sq_link(&s, o, cap); } if (l->where == L_MEM) { if (!(m = mem_at(l->path)) || !m->link) return -22; return snprintf(o, cap, "%s", m->link); } if (l->where == L_PROC) return procfs_link(l->path, o, cap); i = dev_of(l->path); if (i < 0) return -22; return devs[i].kind < 0 ? snprintf(o, cap, "/proc/self/fd") : snprintf(o, cap, "/proc/self/fd/%d", devs[i].kind); }
/* path is whole (it begins with /). follow: also when the last part is a link. 0, or an error */
int lx_find(Loc *l, const char *path, int follow) {
    if (mt_new) mt_new = 0, st_drop();
    static SqNode at[64]; char rest[2048], t[1024], *q, *e; int depth = 0, links = 0, n, k, last; Loc root; if (strlen(path) >= sizeof l->path) return -36; snprintf(rest, sizeof rest, "%s", path);
again:
    memset(l, 0, sizeof *l); strcpy(l->path, "/"); look_at(l, 0, 0, 0); at[0] = l->sq; depth = 0; q = rest; l->up = 1;
    for (;;) {
        while (*q == '/') q++; if (!*q) break; for (e = q; *e && *e != '/'; e++); n = (int)(e - q); { char *z = e; while (*z == '/' || (*z == '.' && z[-1] == '/' && (z[1] == '/' || !z[1]))) z++; last = !*z; }      /* "folder/." ends with the folder */
        if (n > 255) return -36; if (l->type != 1) { l->up = 0; return l->type ? -20 : -2; } if (n == 1 && *q == '.') { q = e; continue; }
        k = (int)strlen(l->path); if (n == 2 && q[0] == '.' && q[1] == '.') { char *s; if (k > 1) { s = strrchr(l->path, '/'); s[s == l->path] = 0; if (depth) depth--; look_at(l, depth ? &at[depth - 1] : 0, strrchr(l->path, '/') + 1, (int)strlen(strrchr(l->path, '/') + 1)); if (l->where == L_IMG) at[depth] = l->sq; } q = e; continue; }
        if (k > 1) l->path[k++] = '/'; if (k + n >= (int)sizeof l->path || depth > 61) return -36; memcpy(l->path + k, q, n); l->path[k + n] = 0;
        if (in_host(l->path) && strcmp(l->path, "/home") && !last && !strstr(e, "..") && (!rich(l->path) || !strchr(l->path + 6, '/'))) { q = e; l->type = 1; l->where = L_HOME; depth++; continue; }      /* no links there, so only the end of it is looked up */
        root.where = l->where; look_at(l, root.where == L_IMG ? &at[depth] : 0, q, n); if (l->where == L_IMG && root.where != L_IMG) l->type = 0; depth++; if (l->where == L_IMG) at[depth] = l->sq;
        if (l->type == 3 && (!last || follow || e[0] == '/')) { if (l->where == L_PROC && last && follow > 1) return 0; if (++links > 40) return -40; if ((k = lx_link(l, t, sizeof t)) < 0) return k; if (l->where == L_PROC && t[0] != '/') return -2; { char j[2048]; char *s = strrchr(l->path, '/'); if (t[0] == '/') snprintf(j, sizeof j, "%s%s", t, e); else { *s = 0; snprintf(j, sizeof j, "%s/%s%s", l->path, t, e); } if (strlen(j) > 2000) return -36; strcpy(rest, j); goto again; } }
        q = e;
    }
    n = (int)strlen(path); if (n > 1 && path[n - 1] == '/' && l->type && l->type != 1) return -20; return l->type ? 0 : -2;
}

/* ---- files that are open ---- */
File *file_new(int kind) { static u32 count = 1000; File *f = calloc(1, sizeof *f); if (f) f->refs = 1, f->no = ++count, f->kind = kind; return f; }
/* lx_find does not look whether the folders on the way exist (in /home). Who cannot make something there asks here: is the folder missing, or is it something else? */
static int no_folder(const char *p) { char d[1024], *e; Talk t; snprintf(d, sizeof d, "%s", p); e = strrchr(d, '/'); if (!e || e == d) return 0; *e = 0; if (!strcmp(d, "/home")) return 0; return !stat_(d, &t) ? -2 : t.type != 1 ? -20 : up_dirs(d) ? 0 : -5; }
/* a file that is only on the other drive is about to be changed: it is copied here. keep 0: nobody needs what is in it. Everybody waits meanwhile, a second for some hundred MB: Steam puts new versions together in a folder
 * of its own, so this comes for small files, and for large ones only when a game changes its own */
static int bring(const char *p, Node *n, int keep) {
    St *s = *st_at(p); u64 at, size, t0 = ticks_ms(); char w[600]; int r; if (!s || !s->low || !low_path(p, w, sizeof w)) return 0; size = s->size; if ((r = no_folder(p))) return r; if (!change(O_WRITE, p, 0)) return -5; if (!keep) size = 0;
    for (at = 0; at < size; ) { u64 k = size - at > 1 << 20 ? 1 << 20 : size - at; u8 *d = malloc(k); if (!d) return -12; if (!talk(O_READ, w, 0, d, at, k, 0)) { free(d); dq_put_(O_REMOVE, p, 0, 0, 0, 0, 0, 0); st_set(p, 2, size, now_s()); if ((s = *st_at(p))) s->low = 1; return -5; } at += k; dq_put(O_PUT, p, 0, d, at - k, k, at); if (dq_bytes > 32 << 20) talk(O_ALL, 0, 0, 0, 0, 31 << 20, 0); }
    st_set(p, 2, size, now_s()); if (n) { free(n->low); n->low = 0; n->sq.size = size; } if (dq_bad) { dq_bad = 0; return -28; } if (size >> 20 > 50) klog("programs: %s, %d MB, was copied from the other drive in %d ms, to be changed\n", p, (int)(size >> 20), (int)(ticks_ms() - t0)); return 0;
}
i64 lx_open(const char *path, int flags, int mode, File **out) {
    Loc l; int r = lx_find(&l, path, flags & 0x20000 ? 0 : 1), w = flags & 3, d; File *f; Node *n = 0; *out = 0;      /* 0x20000: O_NOFOLLOW */
    if (r == -2 && l.up && flags & 0x40) { MemEnt *m; if (l.where == L_HOME && in_home(l.path)) { if ((r = no_folder(l.path))) return r; if (!writable(l.path) || !change(O_WRITE, l.path, 0)) return -30; } else if (l.where == L_MEM) { if (!(m = mem_add(l.path, 2)) || !(m->node = mem_node())) return -28; m->node->mode = mode & 0777; m->node->no = m->no; } else return -30; r = lx_find(&l, l.path, 0); wt_tell(l.path, 0x100, 0, 0); } else if (!r && (flags & 0xC0) == 0xC0) return -17;
    if (r) return r; if (l.type == 3) return flags & 0x200000 ? ((f = file_new(F_DIR)) ? (f->path = strdup(l.path), f->flags = flags, *out = f, 0) : -12) : -40; if (l.type == 1) { if (w || flags & 0x40) return -21; if (!(f = file_new(F_DIR))) return -12; f->path = strdup(l.path); f->flags = flags; if (devs[d].kind == F_MIC && l.path[8]) f->sub = l.path[8] - '0'; *out = f; return 0; } if (flags & 0x10000) return -20;
    if (l.where == L_DEV) { d = dev_of(l.path); if (d < 0) return -2; if (!(f = devs[d].kind == F_GPU ? nvf_open(devs[d].n[6] == '0' ? 0 : 255) : file_new(devs[d].kind))) return -12; f->path = strdup(l.path); f->flags = flags; if (devs[d].kind == F_MIC && l.path[8]) f->sub = l.path[8] - '0'; *out = f; return 0; }
    if (l.where == L_PROC) { if (!strcmp(l.path, "/proc/sildenos/ask") || !strcmp(l.path, "/proc/sildenos/active")) { int ask_may(int asks); if ((flags & 3) != 1 || !ask_may(l.path[16] == 's')) return -13; if (!(f = file_new(F_ASK))) return -12; f->path = strdup(l.path); f->flags = flags; if (devs[d].kind == F_MIC && l.path[8]) f->sub = l.path[8] - '0'; *out = f; return 0; } if (w) return -13; if (!(f = file_new(F_TEXT))) return -12; f->path = strdup(l.path); f->flags = flags; f->text = procfs_text(l.path, &f->ntext); if (!f->text) { free(f->path); free(f); return -2; } *out = f; return 0; }
    if (l.type == 6 && l.where == L_MEM) { MemEnt *m = mem_at(l.path); Pipe *p; if (!m || !(p = m->pipe)) return -6; if (w == 1 && flags & 0x800 && !p->readers) return -6; if (!(f = file_new(F_PIPE))) return -12; f->p = p; f->path = strdup(l.path); f->flags = flags; f->sub = w == 1 ? 4 : w ? 7 : 5; if (w) p->came++, p->writers++; if (w != 1) p->readers++; f->a = p->came; lx_poke(&p->at); lx_poke(0); *out = f; return 0; }
    if (l.type != 2) return -6; if (w && (l.where == L_IMG || (l.where == L_HOME && !in_home(l.path) && strcmp(l.path, OLD)))) return -30;
    if (l.where == L_MEM) n = l.node, n->refs++;
    else if (l.where == L_HOME) { if ((n = open_home(l.path))) unkeep(n), n->refs++; else { if (!(n = node_new(N_HOME, l.size))) return -12; n->path = strdup(l.path); node_in(n); n->sq.size = l.size; n->mtime = l.mtime; n->mode = 0755; n->no = l.no; if (is_low(l.path)) { char t_[600]; if (low_path(l.path, t_, sizeof t_)) n->low = strdup(t_); } } if (w && is_low(l.path) && (r = bring(l.path, n, !(flags & 0x200)))) { node_put(n); return r; } }
    else { for (n = nodes; n && !(n->kind == N_IMG && n->no == l.sq.no); n = n->next); if (n) n->refs++; else { if (!(n = node_new(N_IMG, l.sq.size))) return -12; n->sq = l.sq; n->no = l.sq.no; n->mtime = l.sq.mtime; n->mode = l.sq.mode & 07777; } }
    if (!(f = file_new(F_NODE))) { node_put(n); return -12; } if (flags & 0x200 && w) lx_size(n, 0); f->node = n; f->path = strdup(l.path); f->flags = flags; *out = f; return 0;
}
void lx_close(File *f) {
    if (!f || --f->refs) return; if (f->kind == F_WATCH) wt_close(f); if (f->kind == F_GPU) nvf_close(f); if (f->node) { if (f->a && f->path) wt_tell(f->path, 8, 0, 0); if (f->node->kind == N_HOME && f->node->dirty && !f->node->gone && f->flags & 3) lx_sync(f->node); node_put(f->node); }
    if (f->p) { lx_poke(&f->p->at); if (f->sub & 1) f->p->readers--; if ((f->sub & 3) != 1) f->p->writers--; if (!f->p->readers && !f->p->writers) { if (f->p->named) f->p->n = f->p->r = 0; else free(f->p->b), free(f->p); } } if (f->q) { f->q->writers--; if (!f->q->readers && !f->q->writers) free(f->q->b), free(f->q); }
    if (f->kind == F_SOCK) sk_close(f); free(f->path); free(f->text); free(f->ent); if (f->kind == F_EPOLL) free(((void **)f->x)[1]); free(f->x); free(f);
}
/* a name for a socket. no: the number by which it is found again */
i64 lx_sock(const char *p, u64 *no) { Loc l; MemEnt *m; int r = lx_find(&l, p, 1); if (!no) return 0; if (!r) return l.type == 7 ? (*no = l.no, -EADDRINUSE) : -EADDRINUSE; if (r != -2 || !l.up) return r; if (l.where != L_MEM && (l.where != L_HOME || !rich(l.path) || !writable(l.path) || no_folder(l.path))) return -EACCES; if (!(m = mem_add(l.path, 7))) return -ENOMEM; if (l.where == L_HOME) nspecial++; *no = m->no; return 0; }
/* a pipe with a name (mkfifo) */
i64 lx_fifo(const char *p, int mode) { Loc l; MemEnt *m; Pipe *q; int r = lx_find(&l, p, 0); if (!r) return -17; if (r != -2 || !l.up) return r; if (l.where != L_MEM && (l.where != L_HOME || !rich(l.path) || !writable(l.path))) return l.where == L_HOME ? -1 : -30; if (l.where == L_HOME && (r = no_folder(l.path))) return r; if (!(q = calloc(1, sizeof *q)) || !(q->b = malloc(65536)) || !(m = mem_add(l.path, 6))) { if (q) free(q->b); free(q); return -12; } q->cap = 65536; q->named = 1; m->pipe = q; m->mode = mode & 0777 | 0x10000; if (l.where == L_HOME) nspecial++; wt_tell(l.path, 0x100, 0, 0); return 0; }
static void unpipe(MemEnt *m) { Pipe *q = m->pipe; if (!q) return; q->named = 0; if (!q->readers && !q->writers) free(q->b), free(q); }
/* a folder's names: the image's or the disk's, and what else stands there */
static int ent_add(File *f, const char *name, int type, u64 no) { Ent *e; int i; for (i = 0; i < f->nent; i++) if (f->nent < 400 && !strcmp(f->ent[i].name, name)) return 1; if (!(f->nent & 63)) { if (!(e = realloc(f->ent, (f->nent + 64) * sizeof *e))) return 0; f->ent = e; } e = &f->ent[f->nent++]; snprintf(e->name, sizeof e->name, "%s", name); e->type = type; e->no = no ? no : 1; return 1; }
int lx_list(File *f) {
    Loc l; int r, i; MemEnt *m; if (f->sub) return 0; f->sub = 1; if ((r = lx_find(&l, f->path, 1))) return r; ent_add(f, ".", 1, l.no); ent_add(f, "..", 1, l.no); { size_t n = strlen(l.path); for (m = mem; m; m = m->next) if ((n == 1 ? m->path[1] : !strncmp(m->path, l.path, n) && m->path[n] == '/') && !strchr(m->path + n + (n > 1), '/')) ent_add(f, m->path + n + (n > 1), m->type, m->no); }
    if (l.where == L_IMG && l.sq.type == 1) { u32 at = 0, no; char nm[260]; int ty; while (sq_list(&l.sq, &at, nm, &ty, &no)) ent_add(f, nm, ty, no); }
    if (!strcmp(l.path, "/")) { ent_add(f, "home", 1, 2); ent_add(f, "programs", 1, 4); ent_add(f, "dev", 1, 3); ent_add(f, "proc", 1, 5); }
    if (l.where == L_HOME && own(l.path)) { Talk t; size_t n = strlen(l.path); St *e; stat_(l.path, &t); if (!(e = *st_at(l.path)) || !e->known) st_list(l.path); for (e = sib_[st_hash(l.path, n)]; e; e = e->sib) if (e->type && !strnicmp(e->path, l.path, n) && e->path[n] == '/' && !strchr(e->path + n + 1, '/')) ent_add(f, e->path + n + 1, e->type, no_of(e->path)); }
    else if (l.where == L_HOME) { Talk t; if (talk(O_LIST, l.path, 0, 0, 0, 0, &t)) { for (i = 0; i < t.ne; i++) { char q[1300]; snprintf(q, sizeof q, "%s/%s", l.path, t.e[i].name); if (hidden(q)) continue; ent_add(f, t.e[i].name, t.e[i].dir ? 1 : 2, 1ULL << 32 | (u32)i + 7); } free(t.e); } }
    if (l.where == L_DEV) for (i = 0; i < NDEV; i++) if ((devs[i].kind != F_GPU || nvf_may()) && (devs[i].kind != F_SHARE || (cur && job[cur->job].desk == 1))) ent_add(f, devs[i].n, devs[i].kind == -2 ? 1 : devs[i].kind < 3 ? 3 : 5, 10 + i); if (l.where == L_PROC) { Ent *e = 0; int n = procfs_list(l.path, &e); for (i = 0; i < n; i++) ent_add(f, e[i].name, e[i].type, e[i].no); free(e); } return 0;
}
static i64 mkdir_(const char *p) { Loc l; int r = lx_find(&l, p, 0); if (!r) return -17; if (r != -2 || !l.up) { MemEnt *m; if (!strncmp(p, "/var/", 5) && !mem_at(p) && in_mem(p)) { m = mem_add(p, 1); return m ? 0 : -12; } return r; } if (l.where == L_MEM) return mem_add(l.path, 1) ? 0 : -12; if (l.where == L_HOME && in_home(l.path)) return (r = no_folder(l.path)) ? r : writable(l.path) && change(O_MKDIR, l.path, 0) ? 0 : -30; return -30; }
/* who may do what: only noted for folders in memory (a server like wineserver's wants its folder to be its own), files have it in their Node */
void lx_mode(const char *p, int mode) { Loc l; MemEnt *m; if (!lx_find(&l, p, 1) && l.where == L_MEM && (m = mem_at(l.path)) && !m->node) m->mode = mode & 07777 | 0x10000; }
static i64 symlink_(const char *to, const char *p) { Loc l; MemEnt *m; int r = lx_find(&l, p, 0); if (!r) return -17; if (r != -2 || !l.up) return r;
    if (l.where == L_HOME && rich(l.path)) { u64 n = strlen(to); u8 *d; if ((r = no_folder(l.path))) return r; if (n > 1023) return -36; if (!n) return -2; if (!writable(l.path)) return -30; if (!(d = malloc(n))) return -12; memcpy(d, to, n); dq_put_(O_WRITE, l.path, 0, 1, d, 0, n, 0); st_set(l.path, 3, n, now_s()); { St *s = *st_at(l.path); if (s) s->link = strdup(to); } return 0; }
    if (l.where != L_MEM) return -1; if (!(m = mem_add(l.path, 3)) || !(m->link = strdup(to))) return -12; return 0; }
/* a second name for a file. Only in memory (Python's and glibc's semaphores are made that way); the disks of sildenOS have none, and programs then copy */
i64 lx_hard(const char *a, const char *b) { Loc x, y; MemEnt *m; int r = lx_find(&x, a, 0); if (r) return r; r = lx_find(&y, b, 0); if (!r) return -17; if (r != -2 || !y.up) return r; if (x.where != y.where) return -18; if (x.where != L_MEM || x.type != 2 || !x.node) return -1; if (!(m = mem_add(y.path, 2))) return -12; m->node = x.node; m->node->refs++; m->no = x.no; return 0; }
static i64 unlink_(const char *p, int dir) {
    Loc l; int r = lx_find(&l, p, 0); MemEnt **q, *m; Node *n; if (r) return r; if (dir && l.type != 1) return -20; if (!dir && l.type == 1) return -21;
    if (l.where == L_MEM) { size_t k = strlen(l.path); int i; for (i = 0; memroot[i]; i++) if (!strcmp(l.path, memroot[i])) return -16; if (dir) for (m = mem; m; m = m->next) if (!strncmp(m->path, l.path, k) && m->path[k] == '/') return -39; for (q = &mem; (m = *q); q = &m->next) if (!strcmp(m->path, l.path)) { *q = m->next; mem_out(m); if (m->node) node_put(m->node); unpipe(m); if (under(l.path, "/home")) nspecial--; free(m->path); free(m->link); free(m); return 0; } return -2; }
    if (l.where != L_HOME || !in_home(l.path) || !strcmp(l.path, "/home")) return -30; if (dir && own(l.path)) { File f; int k; memset(&f, 0, sizeof f); f.path = l.path; lx_list(&f); k = f.nent; free(f.ent); if (k > 2) return -39; } else if (dir) { Talk t; if (talk(O_LIST, l.path, 0, 0, 0, 0, &t)) { free(t.e); if (t.ne) return -39; } } if ((n = open_home(l.path)) && n->kept) unkeep(n), node_drop(n); else if (n) { u64 i; for (i = 0; !n->low && i < (n->size + PG - 1) / PG; i++) node_page(n, i, 0); node_out(n); n->gone = 1; n->no = ++numbers; }      /* who has it open keeps it */
    return writable(l.path) && change(O_REMOVE, l.path, 0) ? 0 : -30;
}
/* a folder that is partly on the other drive gets a new name: what is only there is copied here first. Proton renames such a folder when it makes the one of a game, and gives up when that is refused.
 * left: how many bytes may still be copied; do_ 0 only counts. 0, or an error: -18 when it is too much, then the program copies by itself, as between two disks */
static int lift(const char *d, i64 *left, int do_) {
    File f; int i, r = 0; char *q; if (!shines(d)) return 0; if (do_ && !up_dirs(d)) return -5; if (!(q = malloc(1300))) return -12; memset(&f, 0, sizeof f); f.path = (char *)d; r = lx_list(&f);
    for (i = 0; i < f.nent && !r; i++) { Ent *e = &f.ent[i]; if (!strcmp(e->name, ".") || !strcmp(e->name, "..")) continue; if (snprintf(q, 1300, "%s/%s", d, e->name) >= 1000) { r = -36; break; }
        if (e->type == 1) r = lift(q, left, do_); else if (e->type == 2 && is_low(q)) { St *s = *st_at(q); if (do_) r = bring(q, open_home(q), 1); else if ((*left -= (i64)s->size + 4096) < 0) r = -18; } }
    free(f.ent); free(q); return r;
}
static i64 rename_(const char *a, const char *b, int no) {
    Loc x, y; int r = lx_find(&x, a, 0), r2; Node *n, *o; MemEnt *m; if (r) return r; r2 = lx_find(&y, b, 0); if (r2 && (r2 != -2 || !y.up)) return r2; if (!r2 && no) return -17; if (!strcmp(x.path, y.path)) return 0; if (x.where != y.where) return -18; if (!r2) { if (x.type != 1 && y.type == 1) return -21; if (x.type == 1 && y.type != 1) return -20; }
    if (x.where == L_MEM && under(x.path, "/home") != under(y.path, "/home")) return -18;      /* a pipe in /home is in memory too, but its name is not in the same place */
    if (x.where == L_MEM) { size_t k = strlen(x.path); if (!strncmp(y.path, x.path, k) && y.path[k] == '/') return -22; if (!r2 && (r = (int)unlink_(y.path, y.type == 1))) return r; for (m = mem; m; m = m->next) if (!strncmp(m->path, x.path, k) && (!m->path[k] || m->path[k] == '/')) { char t[2048]; snprintf(t, sizeof t, "%s%s", y.path, m->path + k); mem_out(m); free(m->path); m->path = strdup(t); mem_in(m); } return 0; }
    if (x.where != L_HOME || !in_home(x.path) || !in_home(y.path) || !writable(y.path)) return -30; if (x.type == 1 && below(y.path, x.path) && stricmp(x.path, y.path)) return -22;      /* into itself */
    if (x.type == 1 && shines(x.path)) { i64 left = 1LL << 30; if (mount_of(y.path) != mount_of(x.path) || !stricmp(x.path, mt_[mount_of(x.path)].at) || (r = lift(x.path, &left, 0)) == -18) return -18; if (r || (r = lift(x.path, &left, 1))) return r; }
    if (is_low(x.path) && (r = bring(x.path, open_home(x.path), 1))) return r; if ((n = open_home(x.path)) && n->dirty) lx_sync(n); if ((o = open_home(y.path)) && o->kept) unkeep(o), node_drop(o); else if (o) { u64 i; for (i = 0; !o->low && i < (o->size + PG - 1) / PG; i++) node_page(o, i, 0); node_out(o); o->gone = 1; o->no = ++numbers; }
    if (!r2 && y.type == 1 && (r = (int)unlink_(y.path, 1))) return r; if (x.type == 1) { for (o = nodes; o; ) { Node *z = o->next; if (o->kept) unkeep(o), node_drop(o); o = z; } n = open_home(x.path); }      /* n may have been one of them */
    if ((r2 || mount_of(y.path) >= 0) && (r = no_folder(y.path))) return r; if (!r2 && x.type != 1 && x.type != y.type && !change(O_REMOVE, y.path, 0)) return -5; if (x.type == 1) { size_t k = strlen(x.path); for (o = nodes; o; o = o->next) if (o->kind == N_HOME && !o->gone && o->path && !strnicmp(o->path, x.path, k) && o->path[k] == '/') { char t[2048]; if (o->dirty) lx_sync(o); snprintf(t, sizeof t, "%s%s", y.path, o->path + k); node_out(o); free(o->path); o->path = strdup(t); node_in(o); o->no = no_of(t); } }      /* a link and a file are called differently on the disk; and what is open in a folder moves with it */
    if (!change(O_RENAME, x.path, y.path)) return -5; if (n) node_out(n), free(n->path), n->path = strdup(y.path), node_in(n), n->no = no_of(y.path); return 0;
}
/* the same, and whoever watches the folder is told (lxwatch.c) */
static const char *at_(const char *p) { static Loc l; int r = lx_find(&l, p, 0); return !r || (r == -2 && l.up) ? l.path : 0; }
i64 lx_mkdir(const char *p) { i64 r = mkdir_(p); if (!r) wt_tell(at_(p), 0x100, 0, 1); return r; }
i64 lx_symlink(const char *to, const char *p) { i64 r = symlink_(to, p); if (!r) wt_tell(at_(p), 0x100, 0, 0); return r; }
i64 lx_unlink(const char *p, int dir) { char q[1024]; const char *w = at_(p); i64 r; snprintf(q, sizeof q, "%s", w ? w : p); r = unlink_(p, dir); if (!r) wt_tell(q, 0x200, 0, dir); return r; }
i64 lx_rename(const char *a, const char *b, int no) {
    static u32 cookie; char q[1024], z[1024]; Loc l; const char *w = at_(a); i64 r; int dir; snprintf(q, sizeof q, "%s", w ? w : a); w = at_(b); snprintf(z, sizeof z, "%s", w ? w : b); dir = !lx_find(&l, q, 0) && l.type == 1; r = rename_(a, b, no); if (r || !strcmp(q, z)) return r;
    cookie++; wt_tell(q, 0x40, cookie, dir); wt_tell(z, 0x80, cookie, dir); if (dir) wt_moved(q, z); return 0;
}
