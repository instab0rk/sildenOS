/* Zip files, and longer work with files in the background: packing, unpacking, and copying from and to USB drives. One job at a time, in a fiber, so that everything else goes on; the
 * sums are made on other cores. The line at the bottom says how far it is, "jobs stop" (Esc in FILES) ends it and removes what is half done.
 * Reading: stored and deflated files, also the large kind (zip64), with names in UTF-8 or as old DOS programs write them. Names that lead out of the folder are bent back into it.
 * Writing: files up to 4 GB. Nothing that is there is ever replaced: the new file gets another name. Test: tests/vm/zip.py */
#include "kernel.h"
#include "fiber.h"
i64 inflate_into(const u8 *in, size_t n, u8 *out, size_t size); u32 deflate_part(const u8 *s, int n, u8 *o); EFI_FILE *file_open(const char *path, int write); int path_ro(const char *p); int drive_path(const char *a, EFI_FILE **r, const char **rest, int *ro); int drive_large(const char *a); int drive_space(const char *a, u64 *f); void notify(int col, const char *cmd, const char *title, const char *f, ...); int file_rename(const char *from, const char *to); void file_written(const char *a);
typedef struct { char *name; u64 size, packed, at; u32 crc; u16 how, flags; u8 dir, link; } Item;
typedef struct { Item *e; int n; u64 total; } Zip;
enum { PIECE = 256 << 10, PARTS = 8 };
#define G16(p) (*(u16 *)(p))
#define G32(p) (*(u32 *)(p))
#define G64(p) (*(u64 *)(p))

/* ---- the job ---- */
enum { COPY_, MOVE_, ZIP_, UNZIP_ }; typedef struct { int what; char **from; int n; char to[512]; } Job;
static Job *wait_[16]; static int nwait, busy, stop_, nparts; static u64 doing, all_, began; static char now_[200], why[160], result[512], last_[300]; static int last_ok; int job_count;      /* job_count: how many have ended */
int job_on(void) { return busy + nwait; }
void job_stop(void) { stop_ = 1; }
const char *job_line(char *o, int n) { if (!busy) { o[0] = 0; return o; } snprintf(o, n, "%s: %d%%%s", now_, all_ ? (int)(doing * 100 / all_) : 0, nwait ? ", more after it" : ""); return o; }
const char *job_last(int *ok, const char **made) { *ok = last_ok; *made = result; return last_; }
/* a turn for the others, after 8 ms at the most. 0: it is over */
static int turn(void) { static u64 said, had; char s[260]; if (ticks_ms() - had < 8 && !stop_) return 1; if (ticks_ms() - said > 300 && ticks_ms() - began > 700) { said = ticks_ms(); set_status(C_GW, "%s", job_line(s, sizeof s)); } fib_yield(); had = ticks_ms(); if (stop_ || fib_cancelled()) { strcpy(why, "stopped"); return 0; } return 1; }
static int no(const char *f, const char *a) { if (!why[0]) snprintf(why, sizeof why, f, a); return 0; }
static const char *base(const char *p) { const char *s = strrchr(p, '/'); return s ? s + 1 : p; }
/* a name that is still free: name, name-2, name-3 ... before the last dot */
static void vacant(char *p, int cap) { char o[512]; const char *d; int i; if (!exists(p)) return; snprintf(o, sizeof o, "%s", p); d = strrchr(o, '.'); if (!d || d <= strrchr(o, '/') + 1 || exists(o) == 2) d = o + strlen(o); for (i = 2; i < 10000; i++) { snprintf(p, cap, "%.*s-%d%s", (int)(d - o), o, i, d); if (!exists(p)) return; } }
/* how much is read or written at a time: the firmware stops everything else meanwhile, so on a slow drive it is little */
static u64 piece = 65536; static void pace(u64 t0) { u64 t = ticks_ms() - t0; if (t > 20 && piece > 16384) piece >>= 1; else if (t < 6 && piece < PIECE) piece <<= 1; }
static EFI_FILE *fresh(const char *p) { EFI_FILE *f = file_open(p, 1); if (!f) no("%s cannot be written", base(p)); return f; }
static int put_to(EFI_FILE *f, const void *d, u64 n) { while (n) { u64 k = n > piece ? piece : n, w = k, t = ticks_ms(); if (EFI_ERR(f->Write(f, &w, (void *)d)) || w != k) return no("the disk is full, or gone", ""); d = (const u8 *)d + k; n -= k; pace(t); if (!turn()) return 0; } return 1; }
static int get(EFI_FILE *f, void *d, u64 n) { while (n) { u64 k = n > piece ? piece : n, t = ticks_ms(); if (EFI_ERR(f->Read(f, &k, d)) || !k) return no("it cannot be read", ""); d = (u8 *)d + k; n -= k; pace(t); if (n && fib_on() && !turn()) return 0; } return 1; }
static int shut(EFI_FILE *f, int ok) { if (EFI_ERR(f->Flush(f))) ok = 0; if (EFI_ERR(f->Close(f))) ok = 0; return ok ? 1 : no("the disk is full, or gone", ""); }
static u64 length(EFI_FILE *f) { u64 n = 0; if (EFI_ERR(f->SetPosition(f, ~(u64)0)) || EFI_ERR(f->GetPosition(f, &n))) return 0; f->SetPosition(f, 0); return n; }
static int fits(const char *to, u64 n) { u64 f; if (drive_space(to, &f) && f != ~(u64)0 && f < n) return no("there is not enough room", ""); return 1; }
static u64 weigh(const char *p, int depth) { Entry *e; int n, i; u64 s = 0; char a[512]; EFI_FILE *f; if (exists(p) == 2) { if (depth > 24 || (n = list_dir(p, &e)) < 0) return 0; for (i = 0; i < n && !stop_; i++) { if (strlen(p) + strlen(e[i].name) > 500) continue; snprintf(a, sizeof a, "%s/%s", p, e[i].name); s += e[i].dir ? weigh(a, depth + 1) : e[i].size; } free(e); if (fib_on()) fib_yield(); return s; } if (!(f = file_open(p, 0))) return 0; s = length(f); f->Close(f); return s; }

/* ---- copying ---- */
static int copy_one(const char *a, const char *b, int depth) {
    if (exists(a) == 2) {
        Entry *e; int n, i, ok = 1; char *x; if (depth > 24 || !make_dir(b) || (n = list_dir(a, &e)) < 0) return no("%s cannot be copied", base(a)); x = malloc(1200);
        for (i = 0; i < n && ok; i++) { if (strlen(a) + strlen(e[i].name) > 478 || strlen(b) + strlen(e[i].name) > 478) { ok = no("the path of %s is too long", e[i].name); break; } snprintf(x, 600, "%s/%s", a, e[i].name); snprintf(x + 600, 600, "%s/%s", b, e[i].name); ok = copy_one(x, x + 600, depth + 1); } free(x); free(e); return ok;
    } else {
        EFI_FILE *f = file_open(a, 0), *g; u64 n; u8 *p; int ok = 1; if (!f) return no("%s cannot be read", base(a)); n = length(f); if (n >> 32 && !drive_large(b)) { f->Close(f); return no("%s has more than 4 GB, which FAT cannot hold", base(a)); }
        p = malloc(PIECE); if (!p || !(g = fresh(b))) { free(p); f->Close(f); return no("not enough memory", ""); }
        while (n && ok) { u64 k = n > piece ? piece : n, w = k, t = ticks_ms(); if (EFI_ERR(f->Read(f, &k, p)) || k != w) ok = no("%s cannot be read", base(a)); else if (EFI_ERR(g->Write(g, &w, p)) || w != k) ok = no("the disk is full, or gone", ""); else { n -= k; doing += k; pace(t); ok = turn(); } }
        f->Close(f); ok = shut(g, ok); free(p); file_written(b); return ok;
    }
}
static int copying(Job *j) {
    EFI_FILE *ra, *rb; const char *q; const char *a = j->from[0]; int k = (int)strlen(a), ok; u64 n; char s[80]; snprintf(s, sizeof s, "%.60s", base(a)); if (!strnicmp(a, j->to, k) && (!j->to[k] || j->to[k] == '/')) return no("something cannot be copied into itself", "");
    snprintf(now_, sizeof now_, "%s %s", j->what == MOVE_ ? "Moving" : "Copying", s); vacant(j->to, sizeof j->to); if (path_ro(j->to)) return no("the disk can only be read", ""); if (!exists(a)) return no("%s is not there", s); if (j->what == MOVE_ && path_ro(a)) return no("the disk can only be read", "");
    ra = rb = 0; drive_path(a, &ra, &q, 0); drive_path(j->to, &rb, &q, 0); if (j->what == MOVE_ && ra == rb) return file_rename(a, j->to) ? 1 : no("the disk did not do it", "");
    all_ = n = weigh(a, 0); if (!all_) all_ = 1; if (!fits(j->to, n)) return 0; ok = copy_one(a, j->to, 0); if (!ok) { remove_path(j->to); return 0; } if (j->what == MOVE_ && !remove_path(a)) return no("everything was copied, but the old one could not be deleted", ""); return 1;
}

/* ---- what is in a zip file ---- */
static const u16 dos[128] = { 0xC7,0xFC,0xE9,0xE2,0xE4,0xE0,0xE5,0xE7,0xEA,0xEB,0xE8,0xEF,0xEE,0xEC,0xC4,0xC5,0xC9,0xE6,0xC6,0xF4,0xF6,0xF2,0xFB,0xF9,0xFF,0xD6,0xDC,0xF8,0xA3,0xD8,0xD7,0x192,0xE1,0xED,0xF3,0xFA,0xF1,0xD1,0xAA,0xBA,0xBF,0xAE,0xAC,0xBD,0xBC,0xA1,0xAB,0xBB };
static int utf8_ok(const u8 *s, int n) { int i = 0; while (i < n) { int c = s[i++], k = c < 0x80 ? 0 : c >> 5 == 6 ? 1 : c >> 4 == 14 ? 2 : c >> 3 == 30 ? 3 : -1; if (k < 0) return 0; while (k--) if (i >= n || s[i++] >> 6 != 2) return 0; } return 1; }
/* a path that stays where it belongs, or 0. Room for 3 * n + 2 */
static char *tame(const u8 *s, int n, int utf) {
    char *t = malloc(3 * n + 2), *o = t, *w, *r; int i; if (!t) return 0; if (!utf) utf = utf8_ok(s, n);
    for (i = 0; i < n; i++) { int c = s[i]; if (c == '\\') c = '/'; if (c < 32 || strchr(":*?\"<>|", c)) c = '_'; if (c < 0x80 || utf) *o++ = (char)c; else { c = dos[c - 128]; if (!c) c = '_'; if (c < 0x80) *o++ = (char)c; else *o++ = 0xC0 | c >> 6, *o++ = 0x80 | (c & 63); } } *o = 0;
    for (r = w = t; *r; ) { char *e = r, *z; int k; while (*e && *e != '/') e++; z = e; while (z > r && (z[-1] == ' ' || z[-1] == '.')) z--; k = (int)(z - r); if (k > 0) { if (w > t) *w++ = '/'; memmove(w, r, k); w += k; } r = *e ? e + 1 : e; } *w = 0;      /* "", "." and ".." fall away here */
    if (!*t) { free(t); return 0; } return t;
}
static void zip_drop(Zip *z) { int i; for (i = 0; i < z->n; i++) free(z->e[i].name); free(z->e); memset(z, 0, sizeof *z); }
static int zip_look(EFI_FILE *f, Zip *z) {
    u64 size = length(f), at, cd, len, num, shift = 0; u32 n; u8 *b, *p, *e; int i, big = 0; memset(z, 0, sizeof *z); if (size < 22) return no("it is not a zip file", ""); n = size > 65600 ? 65600 : (u32)size; if (!(b = malloc(n))) return no("not enough memory", "");
    f->SetPosition(f, size - n); if (!get(f, b, n)) { free(b); return 0; } for (i = n - 22; i >= 0 && G32(b + i) != 0x06054b50; i--); if (i < 0) { free(b); return no("it is not a zip file, or not all of it is there", ""); }
    at = size - n + i; num = G16(b + i + 10); len = G32(b + i + 12); cd = G32(b + i + 16);
    if ((num == 0xffff || len == 0xffffffff || cd == 0xffffffff) && i >= 20 && G32(b + i - 20) == 0x07064b50) { u8 h[56]; u64 q = G64(b + i - 12); if (q + 56 <= size) { f->SetPosition(f, q); if (get(f, h, 56) && G32(h) == 0x06064b50) num = G64(h + 32), len = G64(h + 40), cd = G64(h + 48), at = q, big = 1; } } free(b);
    if (len > 256 << 20 || len > at || cd > at - len || num > len / 46) return no("it is damaged", ""); if (!big && cd + len < at) shift = at - len - cd;      /* something stands in front of it: a program that unpacks itself */
    if (!(b = malloc(len + 1)) || !(z->e = calloc(num + 1, sizeof(Item)))) { free(b); return no("not enough memory", ""); } f->SetPosition(f, cd + shift); if (!get(f, b, len)) { free(b); zip_drop(z); return 0; }
    for (p = b, e = b + len; z->n < (int)num && e - p >= 46 && G32(p) == 0x02014b50; ) {
        Item *t = &z->e[z->n]; int nl = G16(p + 28), xl = G16(p + 30), cl = G16(p + 32); u8 *x = p + 46 + nl, *xe = x + xl; if (e - p < 46 + nl + xl + cl) break; t->flags = G16(p + 8); t->how = G16(p + 10); t->crc = G32(p + 16); t->packed = G32(p + 20); t->size = G32(p + 24); t->at = G32(p + 42);
        while (xe - x >= 4) { int k = G16(x + 2); u8 *q = x + 4, *qe = q + k; if (qe > xe) break; if (G16(x) == 1) { if (t->size == 0xffffffff && qe - q >= 8) t->size = G64(q), q += 8; if (t->packed == 0xffffffff && qe - q >= 8) t->packed = G64(q), q += 8; if (t->at == 0xffffffff && qe - q >= 8) t->at = G64(q); } x = qe; }
        t->at += shift; t->dir = nl && (p[46 + nl - 1] == '/' || p[46 + nl - 1] == '\\'); t->link = p[5] == 3 && (G32(p + 38) >> 28) == 10; if ((t->name = tame(p + 46, nl, t->flags >> 11 & 1))) { if (!t->dir) z->total += t->size; z->n++; } p += 46 + nl + xl + cl;
    } free(b); return 1;
}
/* for the preview: a line for each, and at the end how many and how large. The caller frees it; 0: it is none, and why says what is wrong */
char *zip_list(const char *path, int most, char *err, int en) {
    EFI_FILE *f = file_open(path, 0); Zip z; char *t, *o; int i; why[0] = busy ? why[0] : 0; if (!f) { snprintf(err, en, "it cannot be read"); return 0; } { char keep[160]; int ok; strcpy(keep, why); why[0] = 0; ok = zip_look(f, &z); f->Close(f); if (!ok) { snprintf(err, en, "%s", why); strcpy(why, keep); return 0; } strcpy(why, keep); }
    if (most > z.n || most < 0) most = z.n; { size_t n = 100; for (i = 0; i < most; i++) n += strlen(z.e[i].name) + 40; if (!(o = t = malloc(n))) { zip_drop(&z); return 0; } } o += sprintf(o, "%d\t%llu\t%d\n", z.n, z.total, z.n && z.e[0].flags & 1); for (i = 0; i < most; i++) o += sprintf(o, "%llu\t%s%s\n", z.e[i].size, z.e[i].name, z.e[i].dir ? "/" : ""); zip_drop(&z); return t;
}

/* ---- unpacking ---- */
typedef struct { const u8 *in; u8 *out; u64 n, size; u32 crc; } Un;
static int un_(void *a) { Un *u = a; i64 k = inflate_into(u->in, u->n, u->out, u->size); if (k != (i64)u->size) return 0; u->crc = crc32(0, u->out, u->size); return 1; }
static int one_out(EFI_FILE *f, Item *t, const char *to) {
    u8 h[30]; EFI_FILE *g; int ok; const char *n = base(t->name); u8 *a = 0, *b = 0; if (t->flags & 1) return no("%s has a password, and sildenOS cannot open such files", n); if (t->how && t->how != 8) return no("%s is packed in a way that sildenOS does not know", n); if (t->size >> 32 && !drive_large(to)) return no("%s has more than 4 GB, which FAT cannot hold", n);
    f->SetPosition(f, t->at); if (!get(f, h, 30)) return 0; if (G32(h) != 0x04034b50) return no("it is damaged at %s", n); f->SetPosition(f, t->at + 30 + G16(h + 26) + G16(h + 28));
    if (!t->how) { u32 crc = 0; u64 left = t->size; if (t->packed != t->size) return no("it is damaged at %s", n); if (!(b = malloc(PIECE)) || !(g = fresh(to))) { free(b); return no("not enough memory", ""); } for (ok = 1; left && ok; ) { u64 k = left > PIECE ? PIECE : left; ok = get(f, b, k); if (ok) crc = crc32(crc, b, k), ok = put_to(g, b, k); left -= k; doing += k; } if (ok && crc != t->crc) ok = no("it is damaged at %s", n); ok = shut(g, ok); free(b); return ok; }
    if (t->size / 1100 > t->packed) return no("it is damaged at %s", n);                      /* deflate cannot make it that small */
    { Un u; a = malloc(t->packed + 1); b = malloc(t->size + 1); if (!a || !b) ok = no("not enough memory for %s", n); else if ((ok = get(f, a, t->packed))) { u.in = a; u.out = b; u.n = t->packed; u.size = t->size; u.crc = 0; ok = t->size > 16384 ? fib_offload(un_, &u) : un_(&u); if (!ok || u.crc != t->crc) ok = no("it is damaged at %s", n); } free(a); if (ok && !(g = fresh(to))) ok = 0; else if (ok) { ok = put_to(g, b, t->size); ok = shut(g, ok); } free(b); doing += t->size; return ok; }
}
static int unpacking(Job *j) {
    EFI_FILE *f; Zip z; int i, ok, had = exists(j->to), skipped = 0; char p[512], *s; snprintf(now_, sizeof now_, "Unpacking %.60s", base(j->from[0])); if (path_ro(j->to)) return no("the disk can only be read", ""); if (!(f = file_open(j->from[0], 0))) return no("it cannot be read", ""); if (!zip_look(f, &z)) { f->Close(f); return 0; }
    all_ = z.total ? z.total : 1; ok = fits(j->to, z.total) && (had == 2 || make_dir(j->to) || no("the folder cannot be made", "")); nparts = 0;
    for (i = 0; i < z.n && ok; i++) {
        Item *t = &z.e[i]; if (t->link) { skipped++; continue; } if (strlen(j->to) + strlen(t->name) > 470) { ok = no("the path of %s is too long", base(t->name)); break; } snprintf(p, sizeof p, "%s/%s", j->to, t->name); if (t->dir) { make_dir(p); continue; }
        s = strrchr(p, '/'); *s = 0; if (exists(p) != 2 && !make_dir(p)) { ok = no("the folder %s cannot be made", base(p)); break; } *s = '/'; vacant(p, sizeof p); if (!(ok = one_out(f, t, p))) remove_path(p); else nparts++; if (ok) ok = turn();
    }
    f->Close(f); zip_drop(&z); if (!ok && had != 2) remove_path(j->to); if (ok && skipped) klog("zip: %d links left out\n", skipped); return ok;
}

/* ---- packing ---- */
typedef struct { u8 *b; size_t n, cap; int count; } Dir; typedef struct { u8 *in, *out; int n; u32 got; } Part;
static int part_(void *a) { Part *p = a; p->got = deflate_part(p->in, p->n, p->out); return 1; }
static int store(const char *n) { static const char *const x[] = { ".zip", ".gz", ".xz", ".zst", ".7z", ".rar", ".jpg", ".jpeg", ".png", ".webp", ".avif", ".mp3", ".mp4", ".mkv", ".webm", ".m4a", ".ogg", ".opus", ".flac", ".docx", ".xlsx", ".pptx", ".odt", ".woff2", 0 }; const char *d = strrchr(n, '.'); int i; for (i = 0; d && x[i]; i++) if (!stricmp(d, x[i])) return 1; return 0; }
static int one_in(EFI_FILE *g, Dir *d, const char *path, const char *name, int dir, const Clock *c) {
    u8 h[30], *r; int nl = (int)strlen(name) + dir, ok = 1, how = 8, i, k; u64 at, size = 0, packed = 0, n = 0, end; u32 crc = 0; EFI_FILE *f = 0; static Part pt[PARTS]; u32 when = (u32)(c->year < 1980 ? 0 : c->year - 1980) << 25 | c->month << 21 | c->day << 16 | c->hour << 11 | c->min << 5;
    g->GetPosition(g, &at); if (at >> 32) return no("it would have more than 4 GB", ""); if (!dir) { if (!(f = file_open(path, 0))) return no("%s cannot be read", base(path)); n = length(f); if (n >= 0xff000000) { f->Close(f); return no("%s is too large: up to 4 GB fit in a zip file", base(path)); } } if (dir || !n || store(name)) how = 0;
    memset(h, 0, 30); G32(h) = 0x04034b50; G16(h + 4) = 20; G16(h + 6) = 0x800; G32(h + 10) = when; G16(h + 26) = nl; if (d->n + 46 + nl > d->cap) { size_t cap = d->cap * 2 + 65536; u8 *q = realloc(d->b, cap); if (!q) { if (f) f->Close(f); return no("not enough memory", ""); } d->b = q; d->cap = cap; }
    ok = put_to(g, h, 30) && put_to(g, name, nl - dir) && (!dir || put_to(g, "/", 1)); if (n && ok) for (i = 0; i < PARTS; i++) { pt[i].in = malloc(PIECE); pt[i].out = malloc(PIECE * 9 / 8 + 64); if (!pt[i].in || !pt[i].out) ok = no("not enough memory", ""); }
    while (n && ok) {
        int id[PARTS]; for (k = 0; k < PARTS && n && ok; k++) { pt[k].n = n > PIECE ? PIECE : (int)n; if ((ok = get(f, pt[k].in, pt[k].n))) crc = crc32(crc, pt[k].in, pt[k].n), n -= pt[k].n, size += pt[k].n; ok = ok && turn(); } if (!ok) break;
        if (how) { for (i = 0; i < k; i++) if (!smp_active() || (id[i] = spawn(part_, &pt[i])) < 0) part_(&pt[i]), id[i] = -1; for (i = 0; i < k; i++) if (id[i] >= 0) { while (!task_done(id[i])) fib_sleep(ticks_ms() + 1); task_join(id[i]); } }
        for (i = 0; i < k && ok; i++) { u32 m = how ? pt[i].got : (u32)pt[i].n; if (how && !m) { ok = no("not enough memory", ""); break; } ok = put_to(g, how ? pt[i].out : pt[i].in, m); packed += m; doing += pt[i].n; }
    }
    if (size || n) for (i = 0; i < PARTS; i++) { free(pt[i].in); free(pt[i].out); pt[i].in = pt[i].out = 0; } if (f) f->Close(f); if (ok && how) ok = put_to(g, "\1\0\0\xff\xff", 5), packed += 5; if (!ok) return 0; g->GetPosition(g, &end); if (end >> 32) return no("it would have more than 4 GB", "");
    G16(h + 8) = how; G32(h + 14) = crc; G32(h + 18) = (u32)packed; G32(h + 22) = (u32)size; g->SetPosition(g, at); if (!put_to(g, h, 30)) return 0; g->SetPosition(g, end);      /* now it is known */
    r = d->b + d->n; memset(r, 0, 46); G32(r) = 0x02014b50; G16(r + 4) = G16(r + 6) = 20; memcpy(r + 8, h + 6, 22); G32(r + 38) = dir ? 0x10 : 0x20; G32(r + 42) = (u32)at; memcpy(r + 46, name, nl - dir); if (dir) r[46 + nl - 1] = '/'; d->n += 46 + nl; d->count++; return 1;
}
static int tree_in(EFI_FILE *g, Dir *d, const char *path, const char *name, const Clock *c, const char *self, int depth) {
    Entry *e; int n, i, ok; char *x; if (!stricmp(path, self)) return 1; if (exists(path) != 2) return one_in(g, d, path, name, 0, c); if (depth > 24 || (n = list_dir(path, &e)) < 0) return no("%s cannot be read", base(path)); ok = one_in(g, d, path, name, 1, c); x = malloc(1200);
    for (i = 0; i < n && ok; i++) { if (strlen(path) + strlen(e[i].name) > 478) { ok = no("the path of %s is too long", e[i].name); break; } snprintf(x, 600, "%s/%s", path, e[i].name); snprintf(x + 600, 600, "%s/%s", name, e[i].name); ok = tree_in(g, d, x, x + 600, &e[i].mod, self, depth + 1); } free(x); free(e); return ok;
}
static int packing(Job *j) {
    EFI_FILE *g; Dir d; int i, ok = 1; u8 e[22]; u64 at; Clock c = now(); memset(&d, 0, sizeof d); snprintf(now_, sizeof now_, "Packing %.60s", base(j->to)); if (path_ro(j->to)) return no("the disk can only be read", ""); vacant(j->to, sizeof j->to); all_ = 1; for (i = 0; i < j->n; i++) { if (!exists(j->from[i])) return no("%s is not there", base(j->from[i])); all_ += weigh(j->from[i], 0); }
    if (!(g = fresh(j->to))) return 0; for (i = 0; i < j->n && ok; i++) ok = tree_in(g, &d, j->from[i], base(j->from[i]), &c, j->to, 0); if (ok && d.count > 65534) ok = no("there are more than 65534 files", ""); g->GetPosition(g, &at); if (ok && (at + d.n) >> 32) ok = no("it would have more than 4 GB", "");
    if (ok) { memset(e, 0, 22); G32(e) = 0x06054b50; G16(e + 8) = G16(e + 10) = d.count; G32(e + 12) = (u32)d.n; G32(e + 16) = (u32)at; ok = put_to(g, d.b, d.n) && put_to(g, e, 22); } free(d.b); ok = shut(g, ok); nparts = d.count; file_written(j->to); if (!ok) remove_path(j->to); return ok;
}

/* ---- one after the other ---- */
static void free_job(Job *j) { int i; for (i = 0; i < j->n; i++) free(j->from[i]); free(j->from); free(j); }
static void crashed(void *a) { (void)a; busy = 0; strcpy(last_, "The work with files stopped after an error"); last_ok = 0; job_count++; set_status(C_BAD, "%s", last_); }
static void worker(void *a) {
    (void)a; while (nwait) {
        static const char *const did[] = { "Copied", "Moved", "Packed into", "Unpacked into" }; Job *j = wait_[0]; int ok; memmove(wait_, wait_ + 1, --nwait * sizeof *wait_); stop_ = 0; why[0] = 0; doing = all_ = 0; began = ticks_ms();
        ok = j->what == ZIP_ ? packing(j) : j->what == UNZIP_ ? unpacking(j) : copying(j); last_ok = ok; snprintf(result, sizeof result, "%s", ok ? j->to : ""); if (ok) snprintf(last_, sizeof last_, "%s %.200s", did[j->what], j->what < ZIP_ ? base(j->to) : j->to); else snprintf(last_, sizeof last_, "%.80s: %s", base(j->what == ZIP_ ? j->to : j->from[0]), why);
        klog("jobs: %s, %d ms\n", last_, (int)(ticks_ms() - began)); set_status(ok ? C_OK : C_BAD, "%s", last_); if (ticks_ms() - began > 5000 || (!ok && strcmp(why, "stopped"))) { char c[420]; snprintf(c, sizeof c, "open:%.400s", j->to); notify(ok ? C_OK : C_BAD, ok ? c : "", ok ? "Done" : "That did not work", "%s", last_); } free_job(j); job_count++;
    } busy = 0;
}
/* what: c copy, m move, z pack, u unpack. The paths are whole ones. 0: too much is waiting */
int job_add(int what, const char **from, int n, const char *to) {
    Job *j; int i; Fib *f; if (nwait == 16 || n < 1 || !(j = calloc(1, sizeof *j))) return 0; j->what = what == 'z' ? ZIP_ : what == 'u' ? UNZIP_ : what == 'm' ? MOVE_ : COPY_; j->n = n; j->from = calloc(n, sizeof *j->from); for (i = 0; i < n; i++) j->from[i] = strdup(from[i]); snprintf(j->to, sizeof j->to, "%s", to); wait_[nwait++] = j; if (busy) return 1; busy = 1; if (!(f = fib_go(worker, 0))) { busy = nwait = 0; free_job(j); return 0; } fib_dead(f, crashed); return 1;
}

/* ---- commands: short work is waited for, longer work goes on by itself ---- */
static int started(int before) { u64 t = ticks_ms(); while (job_count == before && ticks_ms() - t < 2000) { fib_run(); if (job_count == before) BS->Stall(500); } if (job_count == before) { printf("This goes on in the background: the line at the bottom says how far it is. " T_HI "jobs stop" T_TEXT " ends it.\n"); return 0; } printf("%s%s." T_TEXT "\n", last_ok ? T_OK : T_BAD, last_); return !last_ok; }
static int c_zip(int c, char **v) {
    char to[512], a[24][512]; const char *p[24]; int i, b = job_count; if (c < 2) { printf("usage: zip <file or folder> ...           makes a zip file with that name\n       zip <new.zip> <file or folder> ...\n"); return 1; } i = c > 2 && strlen(v[1]) > 4 && !stricmp(v[1] + strlen(v[1]) - 4, ".zip") && !exists(v[1]) ? 2 : 1; if (c - i > 24) { printf("At most 24 names: put them in a folder.\n"); return 1; }
    { int k; for (k = i; k < c; k++) { abs_path(a[k - i], v[k]); if (!exists(a[k - i])) { printf(T_BAD "%s is not there" T_TEXT "\n", v[k]); return 1; } p[k - i] = a[k - i]; } } if (i == 2) abs_path(to, v[1]); else snprintf(to, sizeof to, "%.500s.zip", a[0]); if (!job_add('z', p, c - i, to)) return 1; return started(b);
}
/* the folder for a zip file: called like it */
void unzip_place(const char *zip, char *to, int n) { const char *b = base(zip), *d = strrchr(b, '.'); snprintf(to, n, "%.*s", (int)((d && d > b ? d : b + strlen(b)) - zip), zip); if (!d || d == b) snprintf(to + strlen(to), n - strlen(to), "-files"); vacant(to, n); }
static int c_unzip(int c, char **v) {
    char a[512], to[512], err[160]; const char *p = a; int b = job_count, l = c > 1 && !strcmp(v[1], "-l"); if (c < 2 + l) { printf("usage: unzip <file.zip> [folder]      into a new folder with its name, or into that one\n       unzip -l <file.zip>            what is in it\n"); return 1; } abs_path(a, v[1 + l]); if (exists(a) != 1) { printf(T_BAD "%s is not there" T_TEXT "\n", v[1 + l]); return 1; }
    if (l) { char *t = zip_list(a, -1, err, sizeof err), *s, *e; int n, pw; u64 size; if (!t) { printf(T_BAD "%s: %s" T_TEXT "\n", v[2], err); return 1; } n = atoi(t); s = strchr(t, '\t') + 1; size = strtoull(s, 0, 10); s = strchr(s, '\t') + 1; pw = *s == '1'; for (s = strchr(s, '\n') + 1; *s; s = e) { char *tab = strchr(s, '\t'); e = strchr(s, '\n'); *e++ = 0; *tab = 0; printf("%12s  %s\n", s, tab + 1); } printf(T_SUB "%d files and folders, %llu bytes%s" T_TEXT "\n", n, size, pw ? ", with a password" : ""); free(t); return 0; }
    if (c > 2) abs_path(to, v[2]); else unzip_place(a, to, sizeof to); if (!job_add('u', &p, 1, to)) return 1; return started(b);
}
static int c_jobs(int c, char **v) { char s[260]; if (c > 1 && !strcmp(v[1], "stop")) { if (!busy) { printf("Nothing is going on.\n"); return 0; } job_stop(); printf("It stops, and what is half done is removed.\n"); return 0; } if (busy) printf("%s. " T_SUB "jobs stop ends it" T_TEXT "\n", job_line(s, sizeof s)); else printf("Nothing is going on.%s%s\n", *last_ ? " The last: " : "", last_); return 0; }
void zip_init(void) { add_command("zip", "pack files and folders into a zip file: zip <folder>", c_zip); add_command("unzip", "unpack a zip file: unzip [-l] <file.zip> [folder]", c_unzip); add_command("jobs", "copying, packing and unpacking in the background: jobs stop", c_jobs); }
