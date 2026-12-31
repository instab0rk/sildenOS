/* inotify(7) for the programs of lx.c: who asks is told what the programs in here do in a folder. What sildenOS itself changes there meanwhile (FILES, the shell) is not told, and neither is who
 * only reads (IN_ACCESS, IN_OPEN, IN_CLOSE_NOWRITE), nor a change of rights. */
#include "lx.h"
enum { MODIFY = 2, CLOSE_WRITE = 8, IGNORED = 0x8000, OVERFLOW = 0x4000, ISDIR = 0x40000000, ROOM = 1 << 16 };
typedef struct W { struct W *next; int wd; u32 mask; char *path; } W;
typedef struct Ears { struct Ears *next; File *f; W *w; int last, n, tail; u8 *b; } Ears;      /* tail: where the last event begins, which the same one again does not repeat */
static Ears *ears;
#define E(f) ((Ears *)(f)->x)
i64 wt_new(int fl) { File *f; Ears *e; if (fl & ~0x80800) return -EINVAL; if (!(e = calloc(1, sizeof *e)) || !(e->b = malloc(ROOM)) || !(f = file_new(F_WATCH))) { if (e) free(e->b); free(e); return -ENOMEM; } f->x = e; f->flags = fl & 0x800; e->f = f; e->tail = -1; e->next = ears; ears = e; return fd_put(f, 0, fl & 0x80000); }
void wt_close(File *f) { Ears **p, *e = E(f); W *w; for (p = &ears; *p && *p != e; p = &(*p)->next); if (*p) *p = e->next; while ((w = e->w)) e->w = w->next, free(w->path), free(w); free(e->b); }
int wt_has(File *f) { return E(f)->n; }
static void event(Ears *e, int wd, u32 mask, u32 cookie, const char *name) {
    u32 k = *name ? ((u32)strlen(name) + 16) & ~15u : 0; u8 *p; if (e->n + 16 + k > ROOM - 16) { if (e->tail >= 0 && ((u32 *)(e->b + e->tail))[1] == OVERFLOW) return; wd = -1; mask = OVERFLOW; cookie = k = 0; name = ""; }
    p = e->b + e->n; memset(p, 0, 16 + k); ((int *)p)[0] = wd; ((u32 *)p)[1] = mask; ((u32 *)p)[2] = cookie; ((u32 *)p)[3] = k; strcpy((char *)p + 16 - (k ? 0 : 1), name); if (!cookie && e->tail >= 0 && e->n - e->tail == (int)(16 + k) && !memcmp(e->b + e->tail, p, 16 + k)) return; e->tail = e->n; e->n += 16 + k; e->f->ntext++; lx_poke(&e->f->at);
}
static void drop(Ears *e, W *w) { W **p; for (p = &e->w; *p != w; p = &(*p)->next); *p = w->next; event(e, w->wd, IGNORED, 0, ""); free(w->path); free(w); }
/* something has happened with the file or folder p. gone: it, or this name of it, is no longer there */
void wt_tell(const char *p, u32 mask, u32 cookie, int dir) {
    Ears *e; W *w, *n; const char *s; size_t k; if (!ears || !p || !(s = strrchr(p, '/'))) return; k = s - p; if (!k) k = 1;
    for (e = ears; e; e = e->next) for (w = e->w; w; w = n) { n = w->next; if (!strncmp(w->path, p, k) && !w->path[k]) { if (w->mask & mask) { event(e, w->wd, mask | (dir ? ISDIR : 0), cookie, s + 1); if (w->mask >> 31) { drop(e, w); continue; } } }
        else if (!strcmp(w->path, p)) { if (mask == 0x200) { if (w->mask & 0x400) event(e, w->wd, 0x400, 0, ""); drop(e, w); } else if (mask == 0x40) { if (w->mask & 0x800) event(e, w->wd, 0x800, 0, ""); } else if (mask & w->mask & (MODIFY | CLOSE_WRITE)) event(e, w->wd, mask, 0, ""); } }
}
/* a folder has another name now: who watches it, or something in it, goes on doing so */
void wt_moved(const char *a, const char *b) { Ears *e; W *w; size_t k = strlen(a); for (e = ears; e; e = e->next) for (w = e->w; w; w = w->next) if (!strncmp(w->path, a, k) && (!w->path[k] || w->path[k] == '/')) { char t[2048]; snprintf(t, sizeof t, "%s%s", b, w->path + k); free(w->path); w->path = strdup(t); } }
i64 wt_add(File *f, const char *path, u32 mask) {
    Loc l; Ears *e = E(f); W *w; int r, n = 0; if (f->kind != F_WATCH || !(mask & 0xFFF)) return -EINVAL; if ((r = lx_find(&l, path, mask & 0x2000000 ? 0 : 1))) return r; if (mask & 0x1000000 && l.type != 1) return -ENOTDIR;
    for (w = e->w; w && strcmp(w->path, l.path); w = w->next) n++; if (w) { w->mask = mask & 0x20000000 ? w->mask | (mask & 0xFFF) : mask & 0x80000FFF; return w->wd; } if (n >= 65536) return -28; /* as many as /proc/sys/fs/inotify/max_user_watches says */ if (!(w = calloc(1, sizeof *w)) || !(w->path = strdup(l.path))) { free(w); return -ENOMEM; } w->wd = ++e->last; w->mask = mask & 0x80000FFF; w->next = e->w; e->w = w; return w->wd;
}
i64 wt_rm(File *f, int wd) { W *w; if (f->kind != F_WATCH) return -EINVAL; for (w = E(f)->w; w && w->wd != wd; w = w->next); if (!w) return -EINVAL; drop(E(f), w); return 0; }
/* whole events, as many as fit */
i64 wt_read(File *f, u64 a, u64 n) { Ears *e = E(f); int k = 0; if (!e->n) return WAITS(f); while (k < e->n) { int l = 16 + ((int *)(e->b + k))[3]; if ((u64)(k + l) > n) break; k += l; } if (!k) return -EINVAL; if (!uput(cur->m, a, e->b, k)) return -EFAULT; memmove(e->b, e->b + k, e->n - k); e->n -= k; e->tail = e->tail >= k ? e->tail - k : -1; return k; }
