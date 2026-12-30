/* A folder of sildenOS inside Linux, and the common clipboard. Linux asks for files over 9P (version 9P2000.L), a small protocol of
 * messages for finding, opening, reading and writing; vmdev.c brings them here, on the main core. Nothing outside the shared folder
 * can be named: paths are put together here, a name at a time, and names with separators do not exist.
 * What Linux mounts has two folders: "home", the shared one, and "clip" with two files, "clipboard" for text and "image" for a picture (PNG): reading
 * them gives what was copied in sildenOS (one of the two is empty), writing them copies. */
#include "vm.h"
#include "net.h"
int linux_focus(void);
EFI_FILE *file_open(const char *path, int write); int file_rename(const char *from, const char *to); i64 clock_skew(void); long long js_wall_ms(void); void fs_stat(void); extern u32 clip_count;
enum { FILE_, CLIPDIR, CLIP, IMAGE, TOP }; enum { MAXF = 1024, MSIZE = 262144 };
enum { E_PERM = 1, E_NOENT = 2, E_IO = 5, E_BADF = 9, E_EXIST = 17, E_NOTDIR = 20, E_ISDIR = 21, E_INVAL = 22, E_NOSPC = 28, E_ROFS = 30, E_NOTEMPTY = 39, E_NODATA = 61, E_NOSUP = 95 };
typedef struct { u32 id; u8 used, kind, open, dir, wrote, append; u64 flushed; char *path; EFI_FILE *f; u64 pos; Entry *e; int n; char *buf; u32 len, room; } Fid;
static Fid fid[MAXF]; static char shared[200] = "/home"; static u8 *tb, *rb; u32 clip_linux; void linux_clipped(void);                          /* the state of the clipboard that Linux knows */
/* reading and writing messages */
typedef struct { u8 *p, *e; int bad; } Msg;
static u64 get(Msg *m, int n) { u64 x = 0; if (m->e - m->p < n) { m->bad = 1; return 0; } memcpy(&x, m->p, n); m->p += n; return x; }
static void name_(Msg *m, char *o, int cap) { int n = (int)get(m, 2), i; if (m->bad || m->e - m->p < n) { m->bad = 1; o[0] = 0; return; } for (i = 0; i < n && i < cap - 1; i++) o[i] = m->p[i]; o[i] = 0; if (n >= cap) m->bad = 1; m->p += n; }
static void put_(Msg *m, u64 x, int n) { memcpy(m->p, &x, n); m->p += n; }
static void qid(Msg *m, const char *path, int dir) { u64 h = 14695981039346656037ULL; for (; *path; path++) h = (h ^ (u8)tolower((u8)*path)) * 1099511628211ULL; put_(m, dir ? 0x80 : 0, 1); put_(m, 0, 4); put_(m, h, 8); }
static Fid *find(u32 id) { int i; for (i = 0; i < MAXF; i++) if (fid[i].used && fid[i].id == id) return &fid[i]; return 0; }
static void drop(Fid *f) {
    if (f->kind == IMAGE && f->wrote) { int n; const u8 *d = clip_image(&n); if (is_png((u8 *)f->buf, (int)f->len) && !(n == (int)f->len && !memcmp(d, f->buf, n))) { klog("Linux: copied a picture, %d KB\n", (int)(f->len >> 10)); set_clip_image((u8 *)f->buf, (int)f->len); f->buf = 0; } linux_clipped(); }
    if (f->kind == CLIP && f->wrote) { f->buf[f->len] = 0; if (strcmp(f->buf, clipboard())) set_clipboard(f->buf); linux_clipped(); }
    if (f->f) f->f->Close(f->f); free(f->path); free(f->e); free(f->buf); memset(f, 0, sizeof *f);
}
static Fid *make(u32 id, int kind, const char *path) { int i; Fid *f = find(id); if (f) drop(f); for (i = 0; i < MAXF && fid[i].used; i++); if (i == MAXF) return 0; f = &fid[i]; f->used = 1; f->id = id; f->kind = kind; f->path = strdup(path); return f; }
/* a name from Linux behind a path of ours. What FAT cannot have in a name becomes _ ; ".." ends at the shared folder */
static int join(const char *dir, const char *n, char *o, int cap) {
    int k, l = (int)strlen(shared); char *c; if (!*n || strchr(n, '/')) return 0; if (!strcmp(n, ".")) { snprintf(o, cap, "%s", dir); return 1; }
    if (!strcmp(n, "..")) { snprintf(o, cap, "%s", dir); if ((int)strlen(o) > l && (c = strrchr(o, '/'))) *c = 0; if ((int)strlen(o) < l) snprintf(o, cap, "%s", shared); return 1; }
    k = (int)strlen(dir); if (k + (int)strlen(n) + 2 > cap || strlen(n) > 250) return 0; snprintf(o, cap, "%s/%s", dir, n); for (c = o + k + 1; *c; c++) if ((u8)*c < 32 || strchr("\\:*?\"<>|", *c)) *c = '_'; for (c--; c > o + k && (*c == '.' || *c == ' '); c--) *c = '_'; return 1;
}
/* programs run in sildenOS itself: Linux may read them, not change them */
static int closed(const char *p) { return sys.readonly || (!strnicmp(p, "/home/programs", 14) && (!p[14] || p[14] == '/')); }
static i64 unix_(EFI_TIME *t) { int y = t->Year, m = t->Month ? t->Month : 1; if (y < 1980) return 0; y -= m <= 2; { i64 era = y / 400; int yoe = (int)(y - era * 400), doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + (t->Day ? t->Day : 1) - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy; return (era * 146097 + doe - 719468) * 86400 + t->Hour * 3600 + t->Minute * 60 + t->Second + clock_skew(); } }
static EFI_GUID g_info = G_FINFO; static u64 ibuf[160];
/* The directory entry of a file that is being written has an old size until Flush, so the size is asked for in another way: the end of
 * the file. That moves the handle's position (pos = none of ours) */
static u64 size_(EFI_FILE *h) { u64 p = 0; if (EFI_ERR(h->SetPosition(h, ~0ULL))) return 0; h->GetPosition(h, &p); return p; }
static u64 st_size; static int st_dir;
static EFI_FILE_INFO *stat_(Fid *f, const char *path) {
    EFI_FILE *h = f && f->f ? f->f : file_open(path, 0); u64 l = sizeof ibuf; int ok; EFI_FILE_INFO *i = (void *)ibuf; if (!h) return 0;
    ok = !EFI_ERR(h->GetInfo(h, &g_info, &l, i)); if (ok) { st_dir = (i->Attr & 0x10) != 0; st_size = st_dir ? 0 : size_(h); } if (f && h == f->f) f->pos = ~0ULL; else h->Close(h); return ok ? i : 0;
}
static int resize(EFI_FILE *h, u64 n) { u64 l = sizeof ibuf; EFI_FILE_INFO *i = (void *)ibuf; if (size_(h) == n) return 1; h->Flush(h); if (EFI_ERR(h->GetInfo(h, &g_info, &l, i))) return 0; i->FileSize = n; return !EFI_ERR(h->SetInfo(h, &g_info, l, i)); }
static void flush_(Fid *f) { if (f->f && f->wrote) f->f->Flush(f->f); f->wrote = 0; f->flushed = ticks_ms(); }
static void flush_path(const char *p) { int i; for (i = 0; i < MAXF; i++) if (fid[i].used && fid[i].f && fid[i].wrote && !stricmp(fid[i].path, p)) flush_(&fid[i]); }
static void moved(const char *a, const char *b) { int i, l = (int)strlen(a); for (i = 0; i < MAXF; i++) if (fid[i].used && fid[i].kind == FILE_ && !strnicmp(fid[i].path, a, l) && (!fid[i].path[l] || fid[i].path[l] == '/')) { char *p = malloc(strlen(b) + strlen(fid[i].path + l) + 1); strcpy(p, b); strcat(p, fid[i].path + l); free(fid[i].path); fid[i].path = p; } }
static int rename_(const char *a, const char *b) {
    int t; if (closed(a) || closed(b)) return E_ROFS; if (!exists(a)) return E_NOENT; if (!strcmp(a, b)) return 0; flush_path(a); flush_path(b); t = stricmp(a, b) ? exists(b) : 0; if (t == 2) { Entry *e; int n = list_dir(b, &e); if (n >= 0) free(e); if (n > 0) return E_NOTEMPTY; } if (t && !remove_path(b)) return E_PERM;
    if (!file_rename(a, b)) return E_IO; moved(a, b);
    if ((t = (int)strlen(a)) > 5 && !strcmp(a + t - 5, ".part")) { const char *n = strrchr(b, '/'); klog("Linux: downloaded %s\n", b); if (!linux_focus()) { char c[420]; snprintf(c, sizeof c, "open:%s", b); notify(C_OK, strlen(b) < 400 ? c : "", "Download finished", "%s", n ? n + 1 : b); } }      /* Firefox calls it something.part until it is complete */
    return 0;
}
static int unlink_(const char *p, int dir) { int t = exists(p); if (closed(p)) return E_ROFS; if (!t) return E_NOENT; if (t == 2) { Entry *e; int n = list_dir(p, &e); if (n >= 0) free(e); if (!dir) return E_ISDIR; if (n > 0) return E_NOTEMPTY; } else if (dir) return E_NOTDIR; if (!strcmp(p, shared)) return E_PERM; return remove_path(p) ? 0 : E_IO; }
static int open_(Fid *f, u32 flags) {
    f->append = (flags & 02000) != 0;
    if (f->kind == CLIPDIR || f->kind == TOP) { f->open = f->dir = 1; return 0; }
    if (f->kind == CLIP) { f->open = 1; free(f->buf); f->buf = strdup(flags & 01000 ? "" : clipboard()); f->len = (u32)strlen(f->buf); f->wrote = (flags & 01000) != 0; return 0; }
    if (f->kind == IMAGE) { int n = 0; const u8 *d = flags & 01000 ? 0 : clip_image(&n); f->open = 1; free(f->buf); f->buf = malloc(n + 1); if (!f->buf) return E_IO; if (n) memcpy(f->buf, d, n); f->len = f->room = n; f->wrote = (flags & 01000) != 0; return 0; }
    { int t = exists(f->path); if (!t) return E_NOENT; if (t == 2) { f->open = f->dir = 1; return 0; } if (flags & 3 && closed(f->path)) return E_ROFS; if (f->f) f->f->Close(f->f); if (!(f->f = file_open(f->path, flags & 3 ? 2 : 0))) return E_PERM; f->pos = 0; if (flags & 01000 && flags & 3 && !resize(f->f, 0)) return E_IO; f->pos = ~0ULL; f->open = 1; return 0; }
}
/* one message: tb holds n bytes, the answer goes to rb. Its length */
static u32 answer(u32 n, u32 room) {
    Msg q, r; int type, tag, err = 0; char a[260], b[260], p[600], o[600]; Fid *f = 0, *d; u32 id; q.p = tb; q.e = tb + n; q.bad = 0; get(&q, 4); type = (int)get(&q, 1); tag = (int)get(&q, 2); r.p = rb + 7;
    if (type != 100 && type != 108) { id = (u32)get(&q, 4); f = find(id); if (type != 104 && type != 102 && !f) { err = E_BADF; goto out; } }
    switch (type) {
    case 100: { u32 m = (u32)get(&q, 4); int i; name_(&q, a, 40); for (i = 0; i < MAXF; i++) if (fid[i].used) drop(&fid[i]); put_(&r, m > MSIZE ? MSIZE : m, 4); if (strncmp(a, "9P2000.L", 8)) { put_(&r, 7, 2); memcpy(r.p, "unknown", 7); r.p += 7; } else { put_(&r, 8, 2); memcpy(r.p, "9P2000.L", 8); r.p += 8; } break; }
    case 104: get(&q, 4); name_(&q, a, 100); name_(&q, b, 100); if (!(f = make(id, TOP, "top:"))) { err = E_NOSPC; break; } qid(&r, f->path, 1); break;
    case 110: { u32 to = (u32)get(&q, 4); int c = (int)get(&q, 2), i, k = f->kind; u8 *cnt = r.p; put_(&r, 0, 2); snprintf(p, sizeof p, "%s", f->path);
        for (i = 0; i < c && i < 16; i++) { int t; name_(&q, a, sizeof a); if (q.bad) { err = E_INVAL; break; }
            if (k == TOP) { if (!strcmp(a, "clip")) k = CLIPDIR, strcpy(p, "clip:"); else if (!strcmp(a, "home") && shared[0] && (exists(shared) == 2 || make_dir(shared))) k = FILE_, strcpy(p, shared); else if (strcmp(a, "..") && strcmp(a, ".")) { err = E_NOENT; break; } qid(&r, p, 1); continue; }
            if (k == CLIPDIR && !strcmp(a, "clipboard")) { k = CLIP; strcpy(p, "clip:/clipboard"); qid(&r, p, 0); continue; } if (k == CLIPDIR && !strcmp(a, "image")) { k = IMAGE; strcpy(p, "clip:/image"); qid(&r, p, 0); continue; } if (k != FILE_) { if (strcmp(a, "..") && strcmp(a, ".")) { err = E_NOENT; break; } k = CLIPDIR; strcpy(p, "clip:"); qid(&r, p, 1); continue; }
            if (!join(p, a, o, 512) || !(t = exists(o))) { err = E_NOENT; break; } strcpy(p, o); qid(&r, p, t == 2); }
        if (err && i) { err = 0; *(u16 *)cnt = i; break; } if (err) break; *(u16 *)cnt = i; if (!make(to, k, p)) err = E_NOSPC; break; }
    case 12: { u32 fl = (u32)get(&q, 4); if ((err = open_(f, fl))) break; qid(&r, f->path, f->dir); put_(&r, 0, 4); break; }
    case 14: { u32 fl; name_(&q, a, sizeof a); fl = (u32)get(&q, 4); if (f->kind != FILE_) { err = E_PERM; break; } if (closed(f->path)) { err = E_ROFS; break; } if (!join(f->path, a, o, 512) || q.bad) { err = E_INVAL; break; } if (exists(o)) { if (fl & 0200) { err = E_EXIST; break; } } if (!(f->f = file_open(o, 1))) { err = E_IO; break; } if (fl & 01000) resize(f->f, 0); free(f->path); f->path = strdup(o); f->append = (fl & 02000) != 0; f->open = 1; f->pos = ~0ULL; qid(&r, o, 0); put_(&r, 0, 4); break; }
    case 24: { u64 size = 0; i64 t = js_wall_ms() / 1000; int dir = f->kind == CLIPDIR || f->kind == TOP; if (f->kind == CLIP) size = f->open ? f->len : strlen(clipboard()); else if (f->kind == IMAGE) { int n; clip_image(&n); size = f->open ? f->len : (u32)n; } else if (f->kind == FILE_) { EFI_FILE_INFO *i = stat_(f, f->path); if (!i) { err = E_NOENT; break; } dir = st_dir; size = st_size; t = unix_(&i->Modify); }
        put_(&r, 0x7ff, 8); qid(&r, f->path, dir); put_(&r, dir ? 040755 : 0100644, 4); put_(&r, 1000, 4); put_(&r, 1000, 4); put_(&r, 1, 8); put_(&r, 0, 8); put_(&r, size, 8); put_(&r, 65536, 8); put_(&r, (size + 511) / 512, 8); { int k; for (k = 0; k < 3; k++) put_(&r, t, 8), put_(&r, 0, 8); } put_(&r, 0, 8); put_(&r, 0, 8); put_(&r, 0, 8); put_(&r, 0, 8); break; }
    case 26: { u32 v = (u32)get(&q, 4); u64 size; get(&q, 8); get(&q, 4); size = get(&q, 8); if (!(v & 8)) break; if (f->kind == CLIP || f->kind == IMAGE) { if (!f->buf) f->buf = strdup(""); if (size < f->len) f->len = (u32)size; f->wrote = f->open; break; } if (f->kind != FILE_) { err = E_ISDIR; break; } if (closed(f->path)) { err = E_ROFS; break; } { EFI_FILE *h = file_open(f->path, 2); if (!h) { err = E_NOENT; break; } if (!resize(h, size)) err = E_NOSPC; h->Close(h); } { int k; for (k = 0; k < MAXF; k++) if (fid[k].used && fid[k].f && !stricmp(fid[k].path, f->path)) fid[k].pos = ~0ULL; } break; }
    case 116: { u64 at = get(&q, 8); u32 c = (u32)get(&q, 4); u8 *l = r.p; if (c > room - 11) c = room - 11; if (c > MSIZE - 11) c = MSIZE - 11; if (f->kind == CLIP || f->kind == IMAGE) { u32 k = at < f->len ? f->len - (u32)at : 0; if (k > c) k = c; put_(&r, k, 4); if (k) memcpy(r.p, f->buf + at, k); r.p += k; break; }
        if (!f->f) { err = f->dir ? E_ISDIR : E_BADF; break; } if (f->pos != at) { u64 e = size_(f->f); f->pos = ~0ULL; if (at >= e) { put_(&r, 0, 4); break; } if (EFI_ERR(f->f->SetPosition(f->f, at))) { err = E_IO; break; } } put_(&r, 0, 4); { u64 k = c; if (EFI_ERR(f->f->Read(f->f, &k, r.p))) { err = E_IO; f->pos = ~0ULL; break; } f->pos = at + k; *(u32 *)l = (u32)k; r.p += k; } break; }
    case 118: { u64 at = get(&q, 8); u32 c = (u32)get(&q, 4); if ((u64)(q.e - q.p) < c) { err = E_INVAL; break; } if (f->kind == IMAGE) { if (at > 64 << 20 || at + c > 64 << 20) { err = E_NOSPC; break; } if (at + c > f->room || !f->buf) { u32 m = (u32)(at + c) * 2 + 65536; char *z = calloc(1, m); if (!z) { err = E_NOSPC; break; } if (f->buf) memcpy(z, f->buf, f->len); free(f->buf); f->buf = z; f->room = m; } memcpy(f->buf + at, q.p, c); if (at + c > f->len) f->len = (u32)(at + c); f->wrote = 1; put_(&r, c, 4); break; }
        if (f->kind == CLIP) { if (at + c > 4 << 20) { err = E_NOSPC; break; } if (at + c > f->len || !f->buf) { char *z = calloc(1, (size_t)(at + c) + 1); if (f->buf) memcpy(z, f->buf, f->len); free(f->buf); f->buf = z; f->len = (u32)(at + c); } memcpy(f->buf + at, q.p, c); f->wrote = 1; put_(&r, c, 4); break; }
        if (!f->f) { err = E_BADF; break; } if (f->append) at = size_(f->f), f->pos = at;          /* "at" may be old: Linux loses count when somebody asks for the size meanwhile */
        if (f->pos != at) { u64 e = size_(f->f); f->pos = ~0ULL; if (at > e && !resize(f->f, at)) { err = E_NOSPC; break; } if (EFI_ERR(f->f->SetPosition(f->f, at))) { err = E_IO; break; } } { u64 k = c; if (EFI_ERR(f->f->Write(f->f, &k, q.p))) { err = E_NOSPC; f->pos = ~0ULL; break; } f->pos = at + k; put_(&r, k, 4); f->wrote = 1; if (ticks_ms() - f->flushed > 3000) flush_(f); } break; }
    case 40: { u64 at = get(&q, 8); u32 c = (u32)get(&q, 4); u8 *l = r.p, *e; if (c > room - 11) c = room - 11; if (c > MSIZE - 11) c = MSIZE - 11; put_(&r, 0, 4); e = r.p + c;
        if (f->kind == TOP) ; else if (f->kind == CLIPDIR) { if (!at) { qid(&r, "clip:/clipboard", 0); put_(&r, 1, 8); put_(&r, 8, 1); put_(&r, 9, 2); memcpy(r.p, "clipboard", 9); r.p += 9; } if (at < 2) { qid(&r, "clip:/image", 0); put_(&r, 2, 8); put_(&r, 8, 1); put_(&r, 5, 2); memcpy(r.p, "image", 5); r.p += 5; } } else { if (!at || !f->e) { free(f->e); f->e = 0; f->n = list_dir(f->path, &f->e); if (f->n < 0) { f->n = 0; err = E_NOENT; break; } } for (; at < (u64)f->n; at++) { Entry *x = &f->e[at]; int k = (int)strlen(x->name); if (r.p + 24 + k > e) break; if (!join(f->path, x->name, o, 512)) continue; qid(&r, o, x->dir); put_(&r, at + 1, 8); put_(&r, x->dir ? 4 : 8, 1); put_(&r, k, 2); memcpy(r.p, x->name, k); r.p += k; } }
        *(u32 *)l = (u32)(r.p - l - 4); break; }
    case 72: name_(&q, a, sizeof a); if (f->kind != FILE_) err = E_PERM; else if (closed(f->path)) err = E_ROFS; else if (!join(f->path, a, o, 512) || q.bad) err = E_INVAL; else if (exists(o)) err = E_EXIST; else if (closed(o)) err = E_ROFS; else if (!make_dir(o)) err = E_IO; else qid(&r, o, 1); break;
    case 74: name_(&q, a, sizeof a); d = find((u32)get(&q, 4)); name_(&q, b, sizeof b); if (!d || q.bad || f->kind != FILE_ || d->kind != FILE_ || !join(f->path, a, p, 512) || !join(d->path, b, o, 512)) err = E_INVAL; else err = rename_(p, o); break;
    case 20: d = find((u32)get(&q, 4)); name_(&q, b, sizeof b); if (!d || q.bad || f->kind != FILE_ || d->kind != FILE_ || !join(d->path, b, o, 512)) err = E_INVAL; else { snprintf(p, sizeof p, "%s", f->path); err = rename_(p, o); } break;
    case 76: { u32 fl; name_(&q, a, sizeof a); fl = (u32)get(&q, 4); if (f->kind != FILE_ || q.bad || !join(f->path, a, o, 512)) err = E_PERM; else err = unlink_(o, (fl & 0x200) != 0); break; }
    case 122: snprintf(o, sizeof o, "%s", f->path); err = f->kind != FILE_ ? E_PERM : unlink_(o, exists(o) == 2); drop(f); break;
    case 120: drop(f); break; case 108: break; case 50: flush_(f); break; case 52: put_(&r, 0, 1); break;
    case 54: { u64 s, l; u32 pid; get(&q, 1); s = get(&q, 8); l = get(&q, 8); pid = (u32)get(&q, 4); name_(&q, a, sizeof a); put_(&r, 2, 1); put_(&r, s, 8); put_(&r, l, 8); put_(&r, pid, 4); put_(&r, strlen(a), 2); memcpy(r.p, a, strlen(a)); r.p += strlen(a); break; }
    case 8: { static u64 at; u64 bl; if (!at || ticks_ms() - at > 600000) fs_stat(), at = ticks_ms(); { u64 ht = sys.disk_total, hf = sys.disk_free; int home_space(u64 *, u64 *); home_space(&ht, &hf); bl = hf / 4096; put_(&r, 0x01021997, 4); put_(&r, 4096, 4); put_(&r, ht / 4096, 8); } put_(&r, bl, 8); put_(&r, bl, 8); put_(&r, 1 << 20, 8); put_(&r, 1 << 19, 8); put_(&r, 0, 8); put_(&r, 250, 4); break; }
    case 16: case 18: case 70: err = E_PERM; break; default: err = E_NOSUP; }
out: if (err) { r.p = rb + 7; put_(&r, err, 4); type = 6; }
    n = (u32)(r.p - rb); r.p = rb; put_(&r, n, 4); put_(&r, type + 1, 1); put_(&r, tag, 2); return n;
}
/* from vmdev.c: a request of n bytes was put into *share_in(); gives the answer */
u8 *share_in(void) { if (!tb) tb = malloc(MSIZE + 4096), rb = malloc(MSIZE + 4096); return tb && rb ? tb : 0; }
u8 *share_ask(u32 n, u32 room, u32 *len) { *len = n < 7 ? 0 : answer(n, room); return rb; }
void share_folder(const char *path) { snprintf(shared, sizeof shared, "%s", path); }
void share_end(void) { int i; for (i = 0; i < MAXF; i++) if (fid[i].used) { fid[i].wrote = 0; drop(&fid[i]); } free(tb); free(rb); tb = rb = 0; }
