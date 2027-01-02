/* A Wayland server for the programs of lx.c: windows, menus, the pointer, keys, fingers, the clipboard and dragging. Every message is <object, length and number, arguments>;
 * the numbers are those of wayland.xml and xdg-shell.xml, in their order. A window fills its view (wl.h), a dialog is in the middle of one. What a program sends is
 * never trusted: a wrong message ends its connection. */
#ifdef WL_HOST
#include "wl_host.h"
#else
#include "kernel.h"
#endif
#include "wl.h"
enum { O_FREE, O_DISPLAY, O_REGISTRY, O_CALLBACK, O_COMPOSITOR, O_SUBCOMPOSITOR, O_SHM, O_POOL, O_BUFFER, O_SURFACE, O_REGION, O_SUBSURFACE, O_SEAT, O_POINTER, O_KEYBOARD, O_TOUCH, O_OUTPUT, O_WMBASE, O_POSITIONER, O_XSURFACE, O_TOPLEVEL, O_POPUP, O_DDM, O_SOURCE, O_DEVICE, O_OFFER, O_DECOMAN, O_DECO,
    O_VPORTER, O_VPORT, O_XOUTMAN, O_XOUT, O_RELMAN, O_REL, O_CONMAN, O_LOCK };
typedef struct { int x, y, w, h; } Box; typedef struct { int all, n; Box b[24]; } Region;      /* all: everywhere */
typedef struct { void *o; u64 size; int refs; } Pool; typedef struct Obj Obj; typedef struct Surf Surf;
struct Obj { int kind; u32 id; Wl *c; union { Surf *s; Pool *pool; struct { Pool *pool; u32 off; int w, h, stride, fmt; } buf; Region *r; struct { int w, h, anchor, gravity, adjust, ox, oy; Box a; } pos; struct { char *mime[24]; int n, actions; } *src; struct { Obj *src; int dragged, dropped, action; } off; struct { Surf *s; int confine, once, on; } lock; } u; int ver; };
struct Surf { Obj *o, *xs, *role; Surf *up, *sub[32], *of; int view; int nsub, below, x, y;              /* of: the window that this one belongs to. view: 1 more than its view, 0: none yet. up: whose part or menu it is; x, y: where in it */
    u32 *px; int w, h, opaque, scale, pscale, mapped, ismenu, dialog, grab, asked; Box geo, pgeo; int hasgeo; Region in, pin, solid, psolid; Obj *pend; int newbuf; Box dmg; u32 cb[16]; int ncb; int cw, ch, full, told, most[2][2]; char title[80];
    Obj *vp; int from[4], to[2], pfrom[4], pto[2], rw, rh; u32 *raw; int game, nw, nh; };      /* nw, nh: how large it is for its program, when it is shown larger or smaller (0: as it is) */      /* a viewport: which part of the picture (in 256ths) is shown, and how large; raw: the picture as it came */
      /* dialog: 1 it belongs to a window, 2 it has one size and no other (most: the largest and the smallest it can be): both are in the middle */
struct Wl { Obj **o, **so; int n, sn, dead, desk; u8 *in, *out; int nin, nout, cout; void *fin[64], *fout[64]; int nfin, nfout; };
WlPic wl_desk[WL_DESKS]; WlView wl_views[WL_DESKS][WL_VIEWS]; u32 wl_back; int wl_on; u32 wl_pictures; static int hz_; static Wl *cl[32]; static u32 serial = 1;
/* all that belongs to one picture. ax, ay: where the pointer was last, also while a program holds it (lock) */
static struct Desk {
    int ax, ay; Obj *lock; int dy0, dy1, ntop, av, sw, sh, px, py, nheld, chx, chy, active, hidden, ohas; Surf *top[64], *pfocus, *kfocus, *held, *cursor, *tfocus[10]; u8 kdown[256]; u32 mods, locked, osize;
    struct { Obj *src; Surf *icon, *over; Obj *off; int on; } drag; Obj *sel; char omime[2][32]; void *odata; char *keymap; struct { void *o; u8 *d; u32 n, at; } giving[8]; struct { void *o; u8 *d; u32 n, cap; char mime[40]; } taking;
} desk_[WL_DESKS];
#define DK(x) (desk_[wl_on].x)
#define V_ (wl_views[wl_on])
#define px_ DK(px)
#define py_ DK(py)
#define hidden_ DK(hidden)
#define locked_ DK(locked)
#define keymap_ DK(keymap)
#define dy0 DK(dy0)
#define dy1 DK(dy1)
#define ntop DK(ntop)
#define nheld DK(nheld)
#define chx DK(chx)
#define chy DK(chy)
#define active DK(active)
#define ohas DK(ohas)
#define top DK(top)
#define pfocus DK(pfocus)
#define kfocus DK(kfocus)
#define held DK(held)
#define cursor DK(cursor)
#define tfocus DK(tfocus)
#define kdown DK(kdown)
#define mods DK(mods)
#define osize DK(osize)
#define drag DK(drag)
#define sel DK(sel)
#define omime DK(omime)
#define odata DK(odata)
#define giving DK(giving)
#define taking DK(taking)
int wl_use(int d) { int was = wl_on; wl_on = d >= 0 && d < WL_DESKS ? d : 0; return was; }

/* ---- sending ---- */
static int more(Wl *c, int n) { if (c->nout + n > c->cout) { int k = c->cout ? c->cout * 2 : 8192; u8 *p; while (k < c->nout + n) k *= 2; if (k > 4 << 20 || !(p = realloc(c->out, k))) { c->dead = 1; return 0; } c->out = p; c->cout = k; } return 1; }
/* f: u a number, s a text, f a file, a an array (pointer, bytes) */
static void ev(Wl *c, u32 id, int op, const char *f, ...) {
    u8 b[1024]; int n = 8; va_list a; if (!c || c->dead || !id) return; va_start(a, f);
    for (; *f; f++) if (*f == 'u') *(u32 *)(b + n) = va_arg(a, u32), n += 4; else if (*f == 'f') { void *o = va_arg(a, void *); if (c->nfout < 64) c->fout[c->nfout++] = o; else c->dead = 1; }
        else { const char *s = va_arg(a, const char *); int l = *f == 's' ? (int)strlen(s) + 1 : va_arg(a, int); if (l > 700 || n + l > 1000) l = 0; *(u32 *)(b + n) = l; n += 4; memset(b + n, 0, (l + 3) & ~3); memcpy(b + n, s, l); n += (l + 3) & ~3; }
    va_end(a); *(u32 *)b = id; *(u32 *)(b + 4) = (u32)n << 16 | op; if (more(c, n)) memcpy(c->out + c->nout, b, n), c->nout += n;
}
static void gone_id(Wl *c, u32 id) { if (id < 0xFF000000u) ev(c, 1, 1, "u", id); }
static void bad(Wl *c, u32 id, const char *why) { wlx_log("window: %s\n", why); ev(c, 1, 0, "uus", id, 0, why); c->dead = 1; }

/* ---- objects ---- */
static Obj *obj(Wl *c, u32 id) { if (id >= 0xFF000000u) { id -= 0xFF000000u; return id < (u32)c->sn ? c->so[id] : 0; } return id < (u32)c->n ? c->o[id] : 0; }
static Obj *obj_as(Wl *c, u32 id, int kind) { Obj *o = obj(c, id); return o && o->kind == kind ? o : 0; }
static Obj *add(Wl *c, u32 id, int kind) {
    Obj *o; if (!id || id >= 1 << 20 || obj(c, id)) { bad(c, id, "an object that cannot be"); return 0; } if (id >= (u32)c->n) { int k = c->n * 2 > (int)id ? c->n * 2 : id + 256; Obj **p = realloc(c->o, k * sizeof *p); if (!p) { c->dead = 1; return 0; } memset(p + c->n, 0, (k - c->n) * sizeof *p); c->o = p; c->n = k; }
    if (!(o = calloc(1, sizeof *o))) { c->dead = 1; return 0; } o->kind = kind; o->id = id; o->c = c; return c->o[id] = o;
}
static Obj *add_own(Wl *c, int kind) { Obj *o; int i; for (i = 0; i < c->sn && c->so[i]; i++); if (i == c->sn) { Obj **p = realloc(c->so, (c->sn + 32) * sizeof *p); if (!p) return 0; memset(p + c->sn, 0, 32 * sizeof *p); c->so = p; c->sn += 32; } if (!(o = calloc(1, sizeof *o))) return 0; o->kind = kind; o->id = 0xFF000000u + i; o->c = c; return c->so[i] = o; }
static void pool_put(Pool *q) { if (q && !--q->refs) wlx_put(q->o), free(q); }

/* ---- the picture ---- */
static void dirty(int y0, int y1) { if (y0 < 0) y0 = 0; if (y1 > wl_h) y1 = wl_h; if (y0 >= y1) return; if (dy0 >= dy1) dy0 = y0, dy1 = y1; else { if (y0 < dy0) dy0 = y0; if (y1 > dy1) dy1 = y1; } }
static int cut(Box *a, int x, int y, int w, int h) { int r = a->x + a->w, b = a->y + a->h; if (a->x < x) a->x = x; if (a->y < y) a->y = y; if (r > x + w) r = x + w; if (b > y + h) b = y + h; a->w = r - a->x; a->h = b - a->y; return a->w > 0 && a->h > 0; }
static void join(Box *a, int x, int y, int w, int h) { int r, b; if (w <= 0 || h <= 0) return; if (a->w <= 0) { a->x = x; a->y = y; a->w = w; a->h = h; return; } r = a->x + a->w > x + w ? a->x + a->w : x + w; b = a->y + a->h > y + h ? a->y + a->h : y + h; if (x < a->x) a->x = x; if (y < a->y) a->y = y; a->w = r - a->x; a->h = b - a->y; }
static void where_(Surf *s, int *x, int *y) { int i; *x = *y = 0; for (i = 0; s && i < 40; i++) { *x += s->x; *y += s->y; if (s->ismenu) { *x -= s->hasgeo ? s->geo.x : 0; *y -= s->hasgeo ? s->geo.y : 0; if (s->up && s->up->hasgeo) *x += s->up->geo.x, *y += s->up->geo.y; } s = s->up; } }
static void blend(u32 *d, const u32 *s, int n) { while (n--) { u32 a = *s >> 24, p = *s++; if (a == 255) *d = p; else if (p) { u32 q = *d, k = 256 - a - (a >> 7); *d = p + ((q & 0xFF00FF) * k >> 8 & 0xFF00FF) + ((q >> 8 & 0xFF00FF) * k & 0xFF00FF00); } d++; } }
/* where the picture is being made: the one that is seen, or a strip beside it (compose) */
static u32 *to_; static int toy_;
static void draw(Surf *s, int x, int y, Box c) { int i, k; if (!s->px || !cut(&c, x, y, s->w, s->h)) return; for (k = c.y; k < c.y + c.h; k++) { u32 *from = s->px + (size_t)(k - y) * s->w + (c.x - x), *to = to_ + (size_t)(k - toy_) * wl_w + c.x; if (s->opaque) memcpy(to, from, c.w * 4); else blend(to, from, c.w); } (void)i; }
static WlView *view_of(Surf *s);
/* a game that has the whole screen: its window is made as large as fits, in its own shape */
static int zooms(Surf *s) { return s->role && s->role->kind == O_TOPLEVEL && !s->up && !s->of && s->view && view_of(s)->gw > 0; }
/* from a place on the screen to one in the window, as the program counts them, in 256ths */
static i32 inx(Surf *s, int d) { return s->nw > 0 && s->w > 0 ? (i32)((i64)d * 256 * s->nw / s->w) : d * 256; } static i32 iny(Surf *s, int d) { return s->nh > 0 && s->h > 0 ? (i32)((i64)d * 256 * s->nh / s->h) : d * 256; }
static WlView *view_of(Surf *s) { int i; for (i = 0; s && s->up && i < 40; i++) s = s->up; return s && s->view ? &V_[s->view - 1] : V_; }      /* V_[0] for what has none */
static void tree(Surf *s, int x, int y, Box c) { int i; for (i = 0; i < s->nsub; i++) if (s->sub[i]->below && !s->sub[i]->ismenu) tree(s->sub[i], x + s->sub[i]->x, y + s->sub[i]->y, c); draw(s, x, y, c); for (i = 0; i < s->nsub; i++) if (!s->sub[i]->below && !s->sub[i]->ismenu) tree(s->sub[i], x + s->sub[i]->x, y + s->sub[i]->y, c); }
static void menus(Surf *s, Box c) { int i, x, y; for (i = 0; i < s->nsub; i++) { if (s->sub[i]->ismenu) { if (!s->sub[i]->mapped) continue; where_(s->sub[i], &x, &y); tree(s->sub[i], x, y, c); } menus(s->sub[i], c); } }
static int covers(Surf *s, Box c) { int i, x, y; where_(s, &x, &y); if (s->px && s->opaque && c.x >= x && c.y >= y && c.x + c.w <= x + s->w && c.y + c.h <= y + s->h) return 1; for (i = 0; i < s->nsub; i++) if (!s->sub[i]->ismenu && covers(s->sub[i], c)) return 1; return 0; }
/* While a large part is made the lock is open, and the main core may show the picture at any moment. So where the background or something that is not solid comes first, it is made in a strip of 64 rows beside it, and copied when it is complete. Until then Steam's window flickered */
static void compose(Box all) {
    static u32 *strip; static int cap;
    int i, j, k, x, y, v, big; Box c = all; if (!wl_pic || !cut(&c, 0, 0, wl_w, wl_h)) return; all = c; big = c.w * c.h > 16384; if (big) wlx_free(1);
    for (v = 0; v < WL_VIEWS; v++) { WlView *q = &V_[v]; if (!q->on && v) continue; c = all; if (!cut(&c, 0, q->y, q->w, q->h)) continue;      /* nothing of a window gets out of its view */
        for (i = ntop - 1; i >= 0 && !(top[i]->mapped && view_of(top[i]) == q && covers(top[i], c)); i--);
        { int from = i < 0 ? 0 : i, y0 = c.y, end = c.y + c.h, rows = 64; Box b = c; int alone = i >= 0 && !top[i]->nsub && top[i]->opaque && !drag.on; for (j = i + 1; alone && j < ntop; j++) if (top[j]->mapped && view_of(top[j]) == q) alone = 0;      /* one solid window over all of it, a game: straight there */
          if (cap < wl_w) { free(strip); cap = (strip = malloc((size_t)wl_w * 64 * 4)) ? wl_w : 0; } if (!strip || alone) rows = c.h;
          for (; y0 < end; y0 += rows) { b.y = y0; b.h = end - y0 < rows ? end - y0 : rows; to_ = strip && !alone ? strip : wl_pic; toy_ = strip && !alone ? y0 : 0;
            if (i < 0) for (k = b.y; k < b.y + b.h; k++) { u32 *d = to_ + (size_t)(k - toy_) * wl_w + b.x; for (j = 0; j < b.w; j++) d[j] = q->gw > 0 ? 0xFF000000 : wl_back; }
            for (j = from; j < ntop; j++) if (top[j]->mapped && view_of(top[j]) == q) { where_(top[j], &x, &y); tree(top[j], x, y, b); menus(top[j], b); }
            if (drag.on && drag.icon && py_ >= q->y && py_ < q->y + q->h) tree(drag.icon, px_ + drag.icon->x, py_ + drag.icon->y, b);
            if (strip && !alone) for (k = b.y; k < b.y + b.h; k++) memcpy(wl_pic + (size_t)k * wl_w + b.x, strip + (size_t)(k - y0) * wl_w + b.x, (size_t)b.w * 4); } } }
    if (big) wlx_free(0); dirty(all.y, all.y + all.h); wl_pictures++;
}
static void around(Surf *s, Box *b) { int i, x, y; where_(s, &x, &y); if (s->px) join(b, x, y, s->w, s->h); for (i = 0; i < s->nsub; i++) around(s->sub[i], b); }
static void redo(Surf *s) { Box b; memset(&b, 0, sizeof b); around(s, &b); compose(b); }
static Surf *root_of(Surf *s) { int i; for (i = 0; s && s->up && i < 40; i++) s = s->up; return s; }
static int shown(Surf *s) { int i; s = root_of(s); if (s && s == drag.icon) return 1; for (i = 0; i < ntop; i++) if (top[i] == s) return s->mapped; return 0; }
static int is_in(const Region *r, int x, int y) { int i, k = r->all; for (i = 0; i < r->n; i++) if (x >= r->b[i].x && y >= r->b[i].y && x < r->b[i].x + abs(r->b[i].w) && y < r->b[i].y + r->b[i].h) k = r->b[i].w > 0; return k; }      /* a negative width takes away */
static Surf *hit(Surf *s, int x, int y, int *ox, int *oy) { int i, sx, sy; Surf *r; for (i = s->nsub - 1; i >= 0; i--) if (s->sub[i]->ismenu && s->sub[i]->mapped && (r = hit(s->sub[i], x, y, ox, oy))) return r; for (i = s->nsub - 1; i >= 0; i--) if (!s->sub[i]->ismenu && (r = hit(s->sub[i], x, y, ox, oy))) return r; where_(s, &sx, &sy); if (!s->px || x < sx || y < sy || x >= sx + s->w || y >= sy + s->h || !is_in(&s->in, inx(s, x - sx) >> 8, iny(s, y - sy) >> 8)) return 0; *ox = sx; *oy = sy; return s; }
static Surf *under(int x, int y, int *ox, int *oy) { int i; Surf *r; for (i = ntop - 1; i >= 0; i--) if (top[i]->mapped && y >= view_of(top[i])->y && y < view_of(top[i])->y + view_of(top[i])->h && x < view_of(top[i])->w && (r = hit(top[i], x, y, ox, oy))) return r; return 0; }

/* s->raw, or the part of it that is wanted, becomes as large as it shall be. A game draws 1280 x 720 and has it shown on the whole screen */
static int fit(Surf *s) {
    int x0 = s->from[0], y0 = s->from[1], fw = s->from[2], fh = s->from[3], w, h, x, y; u32 *o; if (fw <= 0) x0 = y0 = 0, fw = s->rw * 256, fh = s->rh * 256; if (x0 < 0 || y0 < 0 || fh <= 0 || (i64)x0 + fw > s->rw * 256 || (i64)y0 + fh > s->rh * 256) return 0; w = s->to[0] > 0 ? s->to[0] : (fw + 255) / 256; h = s->to[1] > 0 ? s->to[1] : (fh + 255) / 256; if (w > 16384 || h > 16384) return 0; s->nw = s->nh = 0;
    if (zooms(s) && w >= 320 && h >= 200) { WlView *v = view_of(s); int a, b; if ((i64)w * v->h >= (i64)h * v->w) a = v->w, b = (int)((i64)h * v->w / w); else b = v->h, a = (int)((i64)w * v->h / h); if (a > 0 && b > 0 && (a != w || b != h)) s->nw = w, s->nh = h, w = a, h = b; }
    if (w != s->w || h != s->h || !s->px) { if (!(o = malloc((size_t)w * h * 4))) return 0; free(s->px); s->px = o; s->w = w; s->h = h; }
    if (s->nw) {      /* a whole screen, for every picture of a game: no mixing, a line that comes twice is copied, and twice as large has a way of its own */
        static int col[16384]; int last = -1, two = w == s->nw * 2 && fw == s->nw * 256; for (x = 0; x < w; x++) { int q = (int)((x0 + (i64)(2 * x + 1) * fw / (2 * w)) >> 8); col[x] = q < s->rw ? q : s->rw - 1; }
        for (y = 0; y < h; y++) { int r = (int)((y0 + (i64)(2 * y + 1) * fh / (2 * h)) >> 8); const u32 *p; if (r >= s->rh) r = s->rh - 1; o = s->px + (size_t)y * w; if (r == last) { memcpy(o, o - w, (size_t)w * 4); continue; } last = r; p = s->raw + (size_t)r * s->rw; if (two) { u64 *d = (u64 *)o; p += x0 / 256; for (x = 0; x < s->nw; x++) { u64 k = p[x]; d[x] = k | k << 32; } } else for (x = 0; x < w; x++) o[x] = p[col[x]]; }
        return 1;
    }
    for (y = 0; y < h; y++) { i64 a = (i64)y0 + ((i64)(2 * y + 1) * fh / h - 256) / 2; int r, r2, ky; u32 *p, *q; if (a < 0) a = 0; r = (int)(a >> 8); ky = (int)(a & 255); r2 = r + 1 < s->rh ? r + 1 : r; p = s->raw + (size_t)r * s->rw; q = s->raw + (size_t)r2 * s->rw; o = s->px + (size_t)y * w; if (fw == w * 256 && !ky) { memcpy(o, p + x0 / 256, w * 4); continue; }
        for (x = 0; x < w; x++) { i64 b = (i64)x0 + ((i64)(2 * x + 1) * fw / w - 256) / 2; int c, c2, kx; u32 m, n, e, f; if (b < 0) b = 0; c = (int)(b >> 8); kx = (int)(b & 255); c2 = c + 1 < s->rw ? c + 1 : c;
#define MIX(A, B, K) ((((A) & 0xFF00FF) * (256 - (K)) + ((B) & 0xFF00FF) * (K) >> 8 & 0xFF00FF) | (((A) >> 8 & 0xFF00FF) * (256 - (K)) + ((B) >> 8 & 0xFF00FF) * (K) & 0xFF00FF00))
            m = p[c]; n = p[c2]; e = MIX(m, n, kx); if (ky) { m = q[c]; n = q[c2]; f = MIX(m, n, kx); e = MIX(e, f, ky); } o[x] = e; } } return 1;
}

/* ---- keys, pointer, fingers ---- */
#define EACH(s, k) for (int i_ = 0; (s) && i_ < (s)->o->c->n; i_++) if ((s)->o->c->o[i_] && (s)->o->c->o[i_]->kind == (k))
#define ID ((u32)i_)
int wl_mac;      /* Apple's keyboard: both Option keys are AltGr */
static void set_mods(Surf *s) { EACH(s, O_KEYBOARD) ev(s->o->c, ID, 4, "uuuuu", serial++, mods, 0, locked_, 0); }
static void offer_sel(Wl *c);
static void kfocus_to(Surf *s) {
    if (!active) s = 0; if (s == kfocus) return; if (kfocus) EACH(kfocus, O_KEYBOARD) ev(kfocus->o->c, ID, 2, "uu", serial++, kfocus->o->id);
    { Wl *was = kfocus ? kfocus->o->c : 0; kfocus = s; if (!s) return; if (s->o->c != was) offer_sel(s->o->c); } EACH(s, O_KEYBOARD) ev(s->o->c, ID, 1, "uua", serial++, s->o->id, "", 0); set_mods(s);
}
static Surf *grabbing(Surf *s) { int i; Surf *r; for (i = s->nsub - 1; i >= 0; i--) if ((r = grabbing(s->sub[i]))) return r; return s->ismenu && s->mapped && s->grab ? s : 0; }
static void configure(Surf *s);
/* A game holds the pointer: it stays where it is, and only its way counts. That ends when the window is not in front any more */
static void relock(void) {
    Obj *k = DK(lock); if (k && (k->u.lock.s != pfocus || !kfocus || root_of(pfocus) != root_of(kfocus))) { k->u.lock.on = k->u.lock.once ? 2 : 0; ev(k->c, k->id, 1, ""); DK(lock) = k = 0; }
    if (!k && pfocus && kfocus && root_of(pfocus) == root_of(kfocus)) EACH(pfocus, O_LOCK) { k = pfocus->o->c->o[i_]; if (k->u.lock.s == pfocus && !k->u.lock.on) { k->u.lock.on = 1; ev(k->c, k->id, 0, ""); DK(lock) = k; break; } }
}
int wl_holds(void) { return DK(lock) && !DK(lock)->u.lock.confine; }
static void refocus(void) { int i; Surf *s = 0, *g; static Surf *last; for (i = ntop - 1; i >= 0; i--) if (top[i]->mapped && view_of(top[i]) == &V_[DK(av)]) { s = top[i]; break; } if (s && (g = grabbing(s))) s = g; kfocus_to(s); relock(); (void)last; }
static void pframe(Surf *s) { EACH(s, O_POINTER) ev(s->o->c, ID, 5, ""); }
static void pfocus_to(Surf *s, int ox, int oy) {
    if (s == pfocus) return; if (pfocus) { EACH(pfocus, O_POINTER) ev(pfocus->o->c, ID, 1, "uu", serial++, pfocus->o->id); pframe(pfocus); } pfocus = s; cursor = 0; hidden_ = 0;
    if (s) { EACH(s, O_POINTER) ev(s->o->c, ID, 0, "uuuu", serial++, s->o->id, inx(s, px_ - ox), iny(s, py_ - oy)); pframe(s); } relock();
}
static void drag_over(void); static void drag_end(int drop);
static void repoint(void) { int ox = 0, oy = 0; Surf *s; if (nheld || drag.on) return; s = under(px_, py_, &ox, &oy); pfocus_to(s, ox, oy); }
/* how far the hand went, whatever the pointer can do, in 1/256 pixels */
static int went(int dx, int dy) { int n = 0; if (!pfocus || (!dx && !dy)) return 0; EACH(pfocus, O_REL) { u64 t = (u64)wlx_ms() * 1000; ev(pfocus->o->c, ID, 0, "uuuuuu", (u32)(t >> 32), (u32)t, dx, dy, dx, dy); n++; } return n; }
int wl_held(void) { return (DK(lock) ? DK(lock)->u.lock.confine ? 2 : 1 : 0) | (hidden_ && pfocus ? 4 : 0); }      /* and 4: the program draws none, or one of its own */
void wl_motion(int x, int y) { wl_move(x, y, 0, 0); }
/* dx, dy: the way of the hand, also where the pointer stands at the edge of the screen or is held. Nothing is known of it: then it is how far the pointer went */
void wl_move(int x, int y, int dx, int dy) {
    int ox, oy, far; Surf *s; far = dx || dy ? went(dx, dy) : DK(ax) < 0 ? 0 : went((x - DK(ax)) * 256, (y - DK(ay)) * 256); DK(ax) = x; DK(ay) = y; if (wl_holds()) { if (far) pframe(pfocus); return; } if (x == px_ && y == py_ && pfocus) { if (far) pframe(pfocus); return; } if (drag.on) { if (drag.icon) { Box b; memset(&b, 0, sizeof b); join(&b, px_ + drag.icon->x, py_ + drag.icon->y, drag.icon->w, drag.icon->h); px_ = x; py_ = y; join(&b, px_ + drag.icon->x, py_ + drag.icon->y, drag.icon->w, drag.icon->h); compose(b); } px_ = x; py_ = y; drag_over(); return; }
    px_ = x; py_ = y; if (nheld && held) { where_(held, &ox, &oy); s = held; } else { if (!(s = under(x, y, &ox, &oy))) { pfocus_to(0, 0, 0); return; } if (s != pfocus) { pfocus_to(s, ox, oy); return; } } EACH(s, O_POINTER) ev(s->o->c, ID, 2, "uuu", wlx_ms(), inx(s, x - ox), iny(s, y - oy)); pframe(s);
}
void wl_button(int code, int on) {
    Surf *s = held && nheld ? held : pfocus; if (on) { if (!nheld) held = pfocus; nheld++; { int i; Surf *r = root_of(pfocus); if (r) for (i = 0; i < ntop - 1; i++) if (top[i] == r && (r->dialog || top[ntop - 1]->dialog)) { memmove(top + i, top + i + 1, (ntop - 1 - i) * sizeof *top); top[ntop - 1] = r; redo(r); break; } } refocus(); } else if (nheld) nheld--;
    if (drag.on) { if (!on && !nheld) drag_end(1), held = 0, repoint(); return; } if (s) { EACH(s, O_POINTER) ev(s->o->c, ID, 3, "uuuu", serial++, wlx_ms(), code, on); pframe(s); } if (!nheld) held = 0, repoint();
}
/* v120: 120 is a notch of a wheel; smooth: two fingers on a touchpad, v120 = 0 when they are gone */
void wl_wheel(int across, int v120, int smooth) { Surf *s = pfocus; int v = v120 * 15 * 256 / 120; if (!s) return; EACH(s, O_POINTER) { ev(s->o->c, ID, 6, "u", smooth == 1 ? 1 : 0); if (!v120) ev(s->o->c, ID, 7, "uu", wlx_ms(), across); else { if (!smooth) ev(s->o->c, ID, 8, "uu", across, v120 / 120); ev(s->o->c, ID, 4, "uuu", wlx_ms(), across, v); } ev(s->o->c, ID, 5, ""); } }
void wl_key(int code, int on) {
    static const struct { u8 k, m; } md[] = { { 42, 1 }, { 54, 1 }, { 29, 4 }, { 97, 4 }, { 56, 8 }, { 100, 128 }, { 125, 64 }, { 126, 64 } }; int i; u32 m = 0, was = mods, wl = locked_; if (code < 1 || code > 255 || kdown[code] == on) return; kdown[code] = on; if (kfocus) { Surf *s = kfocus; EACH(s, O_KEYBOARD) ev(s->o->c, ID, 3, "uuuu", serial++, wlx_ms(), code, on); }
    for (i = 0; i < 8; i++) if (kdown[md[i].k]) m |= wl_mac && md[i].k == 56 ? 128 : md[i].m; mods = m; if (code == 58 && on) locked_ ^= 2; if (code == 69 && on) locked_ ^= 16; if ((mods != was || locked_ != wl) && kfocus) set_mods(kfocus);
}
/* state: 1 down, 2 moved, 0 up */
void wl_finger(int id, int st, int x, int y) { int ox, oy; Surf *s; if (id < 0 || id > 9) return; if (st == 1) { s = tfocus[id] = under(x, y, &ox, &oy); if (!s) return; refocus(); EACH(s, O_TOUCH) ev(s->o->c, ID, 0, "uuuuuu", serial++, wlx_ms(), s->o->id, id, inx(s, x - ox), iny(s, y - oy)), ev(s->o->c, ID, 3, ""); return; } if (!(s = tfocus[id])) return; where_(s, &ox, &oy); EACH(s, O_TOUCH) { if (st) ev(s->o->c, ID, 2, "uuuu", wlx_ms(), id, inx(s, x - ox), iny(s, y - oy)); else ev(s->o->c, ID, 1, "uuu", serial++, wlx_ms(), id); ev(s->o->c, ID, 3, ""); } if (!st) tfocus[id] = 0; }
void wl_leave(void) { DK(ax) = -1; if (!nheld) pfocus_to(0, 0, 0), px_ = py_ = -1; }
void wl_focus(int on) { int i; if (active == on) return; if (!on) for (i = 1; i < 256; i++) if (kdown[i]) wl_key(i, 0); active = on; for (i = 0; i < ntop; i++) if (top[i]->mapped) configure(top[i]); refocus(); }

/* ---- windows ---- */
static void configure(Surf *s) {
    u32 st[4]; int n = 0, w = s->dialog ? 0 : view_of(s)->w, h = s->dialog ? 0 : view_of(s)->h; if (!s->xs || !s->role) return; if (zooms(s)) w = view_of(s)->gw, h = view_of(s)->gh; if (!s->dialog) st[n++] = 1; if (s->full) st[n++] = 2; if (active && view_of(s) == &V_[DK(av)]) st[n++] = 4; if (s->dialog && s->cw) w = s->cw, h = s->ch;
    if (s->role->ver >= 5 && !s->told) { static const u32 can[] = { 2, 3 }; s->told = 1; ev(s->o->c, s->role->id, 3, "a", can, 8); }
    ev(s->o->c, s->role->id, 0, "uua", w, h, st, n * 4); ev(s->o->c, s->xs->id, 0, "u", serial++);
}
static void place_dialog(Surf *s) { int w = s->hasgeo ? s->geo.w : s->w, h = s->hasgeo ? s->geo.h : s->h, gx = s->hasgeo ? s->geo.x : 0, gy = s->hasgeo ? s->geo.y : 0; WlView *v = view_of(s); if (zooms(s)) { s->x = (v->w - s->w) / 2; s->y = v->y + (v->h - s->h) / 2; return; } if (!s->dialog) { s->x = -gx; s->y = v->y - gy; return; } s->x = (v->w - w) / 2 - gx; s->y = v->y + (v->h - h) / 2 - gy; if (s->y + gy < v->y) s->y = v->y - gy; if (s->x + gx < 0) s->x = -gx; }
/* ---- views ---- */
static int held_by(int v) { int i, k, n = 0; for (k = 0; k < 32; k++) if (cl[k] && cl[k]->desk == wl_on) for (i = 0; i < cl[k]->n; i++) { Obj *o = cl[k]->o[i]; if (o && o->kind == O_TOPLEVEL && o->u.s && o->u.s->view == v + 1) n++; } return n; }
/* where they lie, and a picture that has room for all of them */
static void layout(void) {
    int i, w = 1, h = 0; u32 *p; Box b; for (i = 0; i < WL_VIEWS; i++) { WlView *v = &V_[i]; if (i && !v->on) continue; v->y = h; h += v->h; if (v->w > w) w = v->w; }
    if (!wl_pic || !(p = calloc((size_t)w * h + 8192, 4))) return; wlx_old(wl_pic); wl_pic = p; wl_w = w; wl_h = h; for (i = 0; i < ntop; i++) place_dialog(top[i]); b.x = b.y = 0; b.w = w; b.h = h; compose(b);
}
/* the one it had is free again when nobody else is in there */
static void view_drop(Surf *s) { int v = s->view - 1; s->view = 0; if (v < 0 || held_by(v)) return; V_[v].on = V_[v].game = V_[v].gw = V_[v].gh = 0; V_[v].title[0] = 0; if (DK(av) == v) DK(av) = 0; if (v) layout(); }
/* a window is about to be seen for the first time: it gets a view, or comes into that of the window it belongs to */
static void view_take(Surf *s) {
    int v = 0; if (s->of && s->of != s && s->of->view) { if (s->view != s->of->view) { view_drop(s); s->view = s->of->view; } return; } if (s->view) return;
    for (v = 0; v < WL_VIEWS && V_[v].on; v++); if (v == WL_VIEWS) v = 0; s->view = v + 1; if (s->game) V_[v].game = 1; if (V_[v].on) return; V_[v].on = 1; snprintf(V_[v].title, sizeof V_[v].title, "%s", s->title); if (v) V_[v].w = V_[0].w, V_[v].h = V_[0].h, layout();
}
static void float_(Surf *s, int how) { Box b; if (s->dialog == how) return; s->dialog = how; if (!s->mapped) { if (s->asked) configure(s); return; } memset(&b, 0, sizeof b); around(s, &b); place_dialog(s); around(s, &b); compose(b); configure(s); }
static void forget(Surf *s) { int i; if (DK(lock) && DK(lock)->u.lock.s == s) ev(DK(lock)->c, DK(lock)->id, 1, ""), DK(lock)->u.lock.on = 2, DK(lock) = 0; if (pfocus == s) pfocus = 0; if (kfocus == s) kfocus = 0; if (held == s) held = 0; if (cursor == s) cursor = 0; for (i = 0; i < 10; i++) if (tfocus[i] == s) tfocus[i] = 0; if (drag.icon == s) drag.icon = 0; if (drag.over == s) drag.over = 0; }
static void unmap(Surf *s) { Box b; int i; if (!s->mapped) return; memset(&b, 0, sizeof b); around(s, &b); s->mapped = 0; for (i = 0; i < ntop; i++) if (top[i] == s) { memmove(top + i, top + i + 1, (ntop - 1 - i) * sizeof *top); ntop--; break; } forget(s); compose(b); refocus(); repoint(); }
static void detach(Surf *s) { int i; Surf *u = s->up; if (!u) return; for (i = 0; i < u->nsub; i++) if (u->sub[i] == s) { memmove(u->sub + i, u->sub + i + 1, (u->nsub - 1 - i) * sizeof *u->sub); u->nsub--; break; } s->up = 0; }
static void surf_end(Surf *s) { Box b; int i, k; memset(&b, 0, sizeof b); for (k = 0; k < 32; k++) if (cl[k]) for (i = 0; i < cl[k]->n; i++) if (cl[k]->o[i] && cl[k]->o[i]->kind == O_SURFACE && cl[k]->o[i]->u.s && cl[k]->o[i]->u.s->of == s) cl[k]->o[i]->u.s->of = 0; if (shown(s)) around(s, &b); s->mapped = s->mapped && !s->ismenu; if (s->mapped) unmap(s); detach(s); for (i = 0; i < s->nsub; i++) s->sub[i]->up = 0; forget(s); if (s->xs) s->xs->u.s = 0; if (s->role) s->role->u.s = 0; if (s->vp) s->vp->u.s = 0; for (i = 0; i < s->o->c->n; i++) if (s->o->c->o[i] && s->o->c->o[i]->kind == O_LOCK && s->o->c->o[i]->u.lock.s == s) s->o->c->o[i]->u.lock.s = 0; if (s->view) { if (s->role) s->role->u.s = 0; view_drop(s); } free(s->raw); free(s->px); free(s); if (b.w > 0) compose(b); refocus(); repoint(); }
/* where a menu goes: at a corner or side of a part of its window; on the other side, or moved, when there is no room */
static void menu_place(Surf *s, Obj *p) {
    int k, ax, ay, x, y, px, py, vw, vh, w = p->u.pos.w, h = p->u.pos.h, an = p->u.pos.anchor, gr = p->u.pos.gravity; static const i8 hx[] = { 0, 0, 0, -1, 1, -1, -1, 1, 1 }, hy[] = { 0, -1, 1, 0, 0, -1, 1, -1, 1 }; if (an > 8) an = 0; if (gr > 8) gr = 0; { Surf *u = s->up; where_(u, &px, &py); if (u && u->hasgeo) px += u->geo.x, py += u->geo.y; vw = view_of(u)->w; vh = view_of(u)->h; py -= view_of(u)->y; }
#define AT(A, G, C, Z, ZC, O) (p->u.pos.a.C + (p->u.pos.a.ZC * ((A) + 1)) / 2 + (Z) * ((G) - 1) / 2 + (O))
    ax = hx[an]; ay = hy[an]; x = AT(ax, hx[gr], x, w, w, p->u.pos.ox); y = AT(ay, hy[gr], y, h, h, p->u.pos.oy); k = p->u.pos.adjust;
    if (k & 4 && (px + x < 0 || px + x + w > vw)) { int q = AT(-ax, -hx[gr], x, w, w, -p->u.pos.ox); if (px + q >= 0 && px + q + w <= vw) x = q; } if (k & 8 && (py + y < 0 || py + y + h > vh)) { int q = AT(-ay, -hy[gr], y, h, h, -p->u.pos.oy); if (py + q >= 0 && py + q + h <= vh) y = q; }
    if (k & 1) { if (px + x + w > vw) x = vw - w - px; if (px + x < 0) x = -px; } if (k & 2) { if (py + y + h > vh) y = vh - h - py; if (py + y < 0) y = -py; } if (k & 16 && px + x + w > vw) w = vw - px - x; if (k & 32 && py + y + h > vh) h = vh - py - y; if (w < 1) w = 1; if (h < 1) h = 1;
    s->x = x; s->y = y; s->cw = w; s->ch = h;
}
static void menu_configure(Surf *s) { if (!s->xs) return; ev(s->o->c, s->role->id, 0, "uuuu", s->x, s->y, s->cw, s->ch); ev(s->o->c, s->xs->id, 0, "u", serial++); }
static int solid(Surf *s, int argb) { int i; if (!argb) return 1; for (i = 0; i < s->solid.n; i++) if (s->solid.b[i].x <= 0 && s->solid.b[i].y <= 0 && s->solid.b[i].x + s->solid.b[i].w >= s->w && s->solid.b[i].y + s->solid.b[i].h >= s->h) return 1; return 0; }
/* what was announced becomes true */
static void commit(Surf *s) {
    Box old, now; int was = s->mapped, full = 0, argb = 0, refit = 0, fitted; Wl *c = s->o->c; memset(&old, 0, sizeof old); s->in = s->pin; s->solid = s->psolid; if (s->pgeo.w > 0 && memcmp(&s->pgeo, &s->geo, sizeof s->geo)) { if (shown(s)) around(s, &old); s->geo = s->pgeo; s->hasgeo = 1; full = 1; }
    if (memcmp(s->pfrom, s->from, 24)) { memcpy(s->from, s->pfrom, 24); refit = 1; } fitted = s->from[2] > 0 || s->to[0] > 0 || (s->newbuf && s->pend && zooms(s)); if (!fitted && s->raw) { if (s->pend && s->newbuf) free(s->raw), s->raw = 0; else fitted = 1; }
    if (s->newbuf) {
        s->newbuf = 0; if (!s->pend) { if (s->px) { Box b; memset(&b, 0, sizeof b); if (shown(s)) around(s, &b); free(s->px); s->px = 0; free(s->raw); s->raw = 0; s->w = s->h = 0; if (s->ismenu) { s->mapped = 0; forget(s); refocus(); } else if (s->role && was) unmap(s), s->asked = 0, view_drop(s); if (b.w > 0) compose(b); } }
        else {
            Obj *b = s->pend; Pool *p = b->u.buf.pool; int k = s->pscale > 0 && s->pscale < 5 ? s->pscale : 1, w = b->u.buf.w, h = b->u.buf.h; Box d; (void)k;
            if (fitted) {
                if (w != s->rw || h != s->rh || !s->raw) { free(s->raw); if (!(s->raw = malloc((size_t)w * h * 4))) { c->dead = 1; return; } s->rw = w; s->rh = h; } if (shown(s)) around(s, &old); wlx_copy(p->o, (u64)b->u.buf.off, b->u.buf.stride, s->raw, w * 4, w * 4, h); argb = b->u.buf.fmt == 0; if (!fit(s)) { bad(c, s->o->id, "a part that is not in the picture"); return; } s->opaque = solid(s, argb); ev(c, b->id, 0, ""); s->pend = 0; full = 1; refit = 0; goto rest;
            }
            if (refit || w != s->w || h != s->h || !s->px) { if (s->px && shown(s)) around(s, &old); free(s->px); s->px = malloc((size_t)w * h * 4); if (!s->px) { s->w = s->h = 0; c->dead = 1; return; } s->w = w; s->h = h; full = 1; } argb = b->u.buf.fmt == 0; s->nw = s->nh = 0; d = s->dmg; if (full) d.x = d.y = 0, d.w = w, d.h = h;
            if (cut(&d, 0, 0, w, h)) wlx_copy(p->o, (u64)b->u.buf.off + (u64)d.y * b->u.buf.stride + d.x * 4, b->u.buf.stride, s->px + (size_t)d.y * w + d.x, w * 4, d.w * 4, d.h);
            s->opaque = solid(s, argb); ev(c, b->id, 0, ""); s->pend = 0; if (!full) { int x, z; where_(s, &x, &z); now = d; now.x += x; now.y += z; s->dmg.w = 0; if (shown(s)) compose(now); goto rest; }
        }
    }
    s->dmg.w = 0;
rest:
    if (refit && s->raw) { if (shown(s)) around(s, &old); if (!fit(s)) { bad(c, s->o->id, "a part that is not in the picture"); return; } full = 1; }
    else if (refit && s->px && fitted && (s->raw = malloc((size_t)s->w * s->h * 4))) { memcpy(s->raw, s->px, (size_t)s->w * s->h * 4); s->rw = s->w; s->rh = s->h; if (shown(s)) around(s, &old); if (!fit(s)) { bad(c, s->o->id, "a part that is not in the picture"); return; } full = 1; }
    if (s->role && s->role->kind == O_TOPLEVEL) { if (!s->px && !s->asked) { s->asked = 1; view_take(s); configure(s); } else if (s->px && !was) { s->mapped = 1; view_take(s); if (ntop < 64) top[ntop++] = s; place_dialog(s); redo(s); refocus(); repoint(); if (s->role->ver >= 5 && !s->dialog && (s->w != view_of(s)->w * s->scale || s->h != view_of(s)->h * s->scale)) configure(s); return; }      /* once more, when it came in another size: some do not hear the first one */ else if (full && was) { if (old.w > 0) { place_dialog(s); around(s, &old); compose(old); } else place_dialog(s), redo(s); return; } }
    else if (s->role && s->role->kind == O_POPUP) { if (!s->px && !s->asked) { s->asked = 1; menu_configure(s); } else if (s->px && !was) { s->mapped = 1; redo(s); refocus(); repoint(); return; } }
    if (full && shown(s)) { around(s, &old); compose(old); }
}
static void done_all(Surf *s) { int i; Wl *c = s->o->c; for (i = 0; i < s->ncb; i++) { ev(c, s->cb[i], 0, "u", wlx_ms()); { Obj *o = obj_as(c, s->cb[i], O_CALLBACK); if (o) { c->o[o->id] = 0; free(o); } } gone_id(c, s->cb[i]); } s->ncb = 0; }

/* ---- the clipboard and dragging ---- */
static void send_offer(Wl *c, u32 dev, Obj *src, int dragging, u32 *id) { Obj *f = add_own(c, O_OFFER); int i; if (!f) return; f->u.off.src = src; f->u.off.dragged = dragging; ev(c, dev, 0, "u", f->id); if (src) for (i = 0; i < src->u.src->n; i++) ev(c, f->id, 0, "s", src->u.src->mime[i]); else for (i = 0; i < 2; i++) if (omime[i][0]) ev(c, f->id, 0, "s", omime[i]); if (dragging && src) ev(c, f->id, 1, "u", src->u.src->actions); *id = f->id; }
static void offer_sel(Wl *c) { int i; for (i = 0; i < c->n; i++) if (c->o[i] && c->o[i]->kind == O_DEVICE) { u32 id = 0; if (sel || ohas) send_offer(c, i, sel, 0, &id); ev(c, i, 5, "u", id); } }
void wl_copy(const char *mime, const void *d, u32 n) { void *p = malloc(n + 1); if (!p) return; memcpy(p, d, n); free(odata); odata = p; osize = n; memset(omime, 0, sizeof omime); snprintf(omime[0], 32, "%s", mime); if (!strncmp(mime, "text/plain", 10)) strcpy(omime[0], "text/plain;charset=utf-8"), strcpy(omime[1], "UTF8_STRING"); ohas = 1; if (sel) { ev(sel->c, sel->id, 2, ""); sel = 0; } if (kfocus) offer_sel(kfocus->o->c); }
/* what a program has copied is fetched at once, so that it is there when the program is not */
static void fetch(Obj *src) { static const char *const want[] = { "image/png", "text/plain;charset=utf-8", "UTF8_STRING", "text/plain", 0 }; int i, k; void *their; if (taking.o) wlx_put(taking.o), free(taking.d); memset(&taking, 0, sizeof taking); for (k = 0; want[k]; k++) for (i = 0; i < src->u.src->n; i++) if (!strcmp(src->u.src->mime[i], want[k])) { if (!(taking.o = wlx_pipe(&their))) return; snprintf(taking.mime, 40, "%s", k ? "text/plain" : want[0]); ev(src->c, src->id, 1, "sf", want[k], their); return; } }
static int give(void *o, const void *d, u32 n) { int i; for (i = 0; i < 8; i++) if (!giving[i].o) { if (!(giving[i].d = malloc(n + 1))) break; memcpy(giving[i].d, d, n); giving[i].o = o; giving[i].n = n; giving[i].at = 0; return 1; } wlx_put(o); return 0; }
static void pipes(void) {
    int i, r; u8 b[4096]; for (i = 0; i < 8; i++) if (giving[i].o) { while (giving[i].at < giving[i].n && (r = wlx_give(giving[i].o, giving[i].d + giving[i].at, giving[i].n - giving[i].at)) > 0) giving[i].at += r; if (giving[i].at >= giving[i].n || r < 0) { wlx_put(giving[i].o); free(giving[i].d); giving[i].o = 0; } }
    if (taking.o) { while ((r = wlx_take(taking.o, b, sizeof b)) > 0) { if (taking.n + r > taking.cap) { u32 k = (taking.n + r) * 2; u8 *p = k > 128u << 20 ? 0 : realloc(taking.d, k); if (!p) { r = -1; taking.n = 0; break; } taking.d = p; taking.cap = k; } memcpy(taking.d + taking.n, b, r); taking.n += r; } if (r != -2) { if (taking.n) wlx_copied(taking.mime, taking.d, taking.n); wlx_put(taking.o); free(taking.d); memset(&taking, 0, sizeof taking); } }
}
static void drag_leave(void) { if (drag.over) { Surf *s = drag.over; EACH(s, O_DEVICE) ev(s->o->c, ID, 2, ""); drag.over = 0; } }
static void drag_over(void) {
    int ox = 0, oy = 0; Surf *s = under(px_, py_, &ox, &oy); u32 id = 0; if (s && !drag.src && drag.icon && s->o->c != drag.icon->o->c) s = 0;
    if (s != drag.over) { drag_leave(); drag.over = s; if (s) EACH(s, O_DEVICE) { if (drag.src) send_offer(s->o->c, ID, drag.src, 1, &id), drag.off = obj(s->o->c, id); ev(s->o->c, ID, 1, "uuuuu", serial++, s->o->id, (px_ - ox) * 256, (py_ - oy) * 256, id); } }
    else if (s) EACH(s, O_DEVICE) ev(s->o->c, ID, 3, "uuu", wlx_ms(), (px_ - ox) * 256, (py_ - oy) * 256);
}
static void drag_end(int drop) {
    Box b; Obj *f = drag.off; memset(&b, 0, sizeof b); if (drag.icon) join(&b, px_ + drag.icon->x, py_ + drag.icon->y, drag.icon->w, drag.icon->h);
    if (drop && drag.over && (!drag.src || (f && f->u.off.action))) { Surf *s = drag.over; if (f) f->u.off.dropped = 1; EACH(s, O_DEVICE) ev(s->o->c, ID, 4, ""); if (drag.src) ev(drag.src->c, drag.src->id, 3, ""); } else { if (drag.src) ev(drag.src->c, drag.src->id, 2, ""); }
    drag_leave(); drag.on = 0; drag.src = 0; drag.icon = 0; drag.off = 0; if (b.w > 0) compose(b);
}

/* ---- messages ---- */
/* ver: for Firefox and Discord. games: for Steam and for programs from a terminal: what Wine wants, which does not start with less; 0: it is not told of it at all. What works today stays as it is that way */
static const struct { const char *name; int ver, kind, games; } G[] = { { "wl_compositor", 4, O_COMPOSITOR, 4 }, { "wl_subcompositor", 1, O_SUBCOMPOSITOR, 1 }, { "wl_shm", 1, O_SHM, 1 }, { "wl_output", 2, O_OUTPUT, 4 }, { "wl_seat", 5, O_SEAT, 5 }, { "xdg_wm_base", 2, O_WMBASE, 5 }, { "wl_data_device_manager", 3, O_DDM, 3 }, { "zxdg_decoration_manager_v1", 1, O_DECOMAN, 1 },
    { "wp_viewporter", 0, O_VPORTER, 1 }, { "zxdg_output_manager_v1", 0, O_XOUTMAN, 3 }, { "zwp_relative_pointer_manager_v1", 0, O_RELMAN, 1 }, { "zwp_pointer_constraints_v1", 0, O_CONMAN, 1 } }; static int ver_(Wl *c, int i) { return c->desk >= 2 ? G[i].games : G[i].ver; }
#define SW_ (DK(sw) ? DK(sw) : V_[0].w)                                          /* how large the screen is, for them */
#define SH_ (DK(sh) ? DK(sh) : V_[0].h)
#define NG (int)(sizeof G / sizeof *G)
static void end_obj(Obj *o) {                                                /* the object goes; its number may be used again */
    Wl *c = o->c; u32 id = o->id; int i;
    switch (o->kind) {
    case O_SURFACE: { Surf *s = o->u.s; int k; for (k = 0; k < s->ncb; k++) { Obj *q = obj_as(c, s->cb[k], O_CALLBACK); if (q) c->o[q->id] = 0, free(q); gone_id(c, s->cb[k]); } surf_end(s); break; }
    case O_XSURFACE: if (o->u.s) o->u.s->xs = 0; break;
    case O_TOPLEVEL: case O_POPUP: if (o->u.s) { Surf *s = o->u.s; Box b; memset(&b, 0, sizeof b); if (shown(s)) around(s, &b); if (o->kind == O_POPUP) { s->mapped = 0; detach(s); s->ismenu = 0; forget(s); } else { unmap(s); o->u.s = 0; view_drop(s); s->of = 0; } s->role = 0; s->asked = 0; if (b.w > 0) compose(b); refocus(); repoint(); } break;
    case O_SUBSURFACE: if (o->u.s) { Surf *s = o->u.s; Box b; memset(&b, 0, sizeof b); if (shown(s)) around(s, &b); detach(s); s->role = 0; if (b.w > 0) compose(b); } break;
    case O_POOL: pool_put(o->u.pool); break; case O_REGION: free(o->u.r); break;
    case O_BUFFER: pool_put(o->u.buf.pool); for (i = 0; i < c->n; i++) if (c->o[i] && c->o[i]->kind == O_SURFACE && c->o[i]->u.s->pend == o) c->o[i]->u.s->pend = 0, c->o[i]->u.s->newbuf = 0; break;
    case O_SOURCE: { int k; if (sel == o) { sel = 0; if (kfocus) offer_sel(kfocus->o->c); } if (drag.src == o) drag.src = 0, drag_end(0); for (k = 0; k < 32; k++) if (cl[k]) for (i = 0; i < cl[k]->sn; i++) if (cl[k]->so[i] && cl[k]->so[i]->u.off.src == o) cl[k]->so[i]->u.off.src = 0, cl[k]->so[i]->u.off.dragged = 2; for (i = 0; i < o->u.src->n; i++) free(o->u.src->mime[i]); free(o->u.src); break; }
    case O_OFFER: if (drag.off == o) drag.off = 0; break;
    case O_VPORT: if (o->u.s) o->u.s->vp = 0, memset(o->u.s->pfrom, 0, 24); break; case O_LOCK: if (DK(lock) == o) DK(lock) = 0; break;
    } if (id >= 0xFF000000u) c->so[id - 0xFF000000u] = 0; else c->o[id] = 0; free(o); gone_id(c, id);
}
static int near(u32 v) { i32 i = (i32)v; return i < -100000 ? -100000 : i > 100000 ? 100000 : i; }
static const char *str(const u32 *a, int n, int at, int *next) { u32 l; if (at >= n) return 0; l = a[at]; if (l > (u32)(n - at - 1) * 4) return 0; *next = at + 1 + (l + 3) / 4; if (!l) return ""; return ((const char *)(a + at + 1))[l - 1] ? 0 : (const char *)(a + at + 1); }
static void region_add(Region *r, int x, int y, int w, int h, int plus) { if (w <= 0 || h <= 0) return; if (plus && !r->n) ; if (r->n == 24) { if (plus) r->all = 1; return; } r->b[r->n].x = x; r->b[r->n].y = y; r->b[r->n].w = plus ? w : -w; r->b[r->n++].h = h; }
static void message(Wl *c, u32 id, int op, const u32 *a, int n) {
    Obj *o = obj(c, id), *q; int i, nx; const char *s; Surf *f; if (!o) { if (id >= 0xFF000000u) return; bad(c, id, "a message to something that is not there"); return; }
#define NEED(k) if (n < (k)) { bad(c, id, "a message that is too short"); return; }
#define SURF if (!(f = o->u.s)) { if (op == 0) end_obj(o); return; }
    switch (o->kind) {
    case O_DISPLAY: NEED(1) if (op == 0) { ev(c, a[0], 0, "u", serial); gone_id(c, a[0]); } else if (op == 1) { if (!add(c, a[0], O_REGISTRY)) return; for (i = 0; i < NG; i++) if (ver_(c, i)) ev(c, a[0], 0, "usu", i + 1, G[i].name, ver_(c, i)); } return;
    case O_REGISTRY: { u32 v, nid; NEED(4) s = str(a, n, 1, &nx); if (!s || nx + 2 > n || a[0] < 1 || a[0] > NG || strcmp(s, G[a[0] - 1].name)) { bad(c, id, "something that is not offered"); return; } v = a[nx]; nid = a[nx + 1]; if (!v || v > (u32)ver_(c, (int)a[0] - 1)) { bad(c, id, "a version that is not offered"); return; } if (!(q = add(c, nid, G[a[0] - 1].kind))) return; q->ver = (int)v;
        switch (G[a[0] - 1].kind) { case O_SHM: ev(c, nid, 0, "u", 0); ev(c, nid, 0, "u", 1); break; case O_SEAT: ev(c, nid, 0, "u", 7); if (v > 1) ev(c, nid, 1, "s", "seat0"); break; case O_OUTPUT: ev(c, nid, 0, "uuuuussu", 0, 0, SW_ * 254 / 960, SH_ * 254 / 960, 0, "sildenOS", "screen", 0); ev(c, nid, 1, "uuuu", 3, SW_, SH_, hz_); if (v > 3) ev(c, nid, 4, "s", "SILDEN-1"), ev(c, nid, 5, "s", "the screen of sildenOS"); if (v > 1) ev(c, nid, 3, "u", 1), ev(c, nid, 2, ""); } return; }
    case O_COMPOSITOR: NEED(1) if (op == 0) { if (!(q = add(c, a[0], O_SURFACE))) return; if (!(f = q->u.s = calloc(1, sizeof *f))) { c->o[a[0]] = 0; free(q); c->dead = 1; return; } f->o = q; f->in.all = f->pin.all = 1; f->pscale = 1; } else if (op == 1) { if ((q = add(c, a[0], O_REGION)) && !(q->u.r = calloc(1, sizeof(Region)))) q->kind = O_CALLBACK, c->dead = 1; } return;
    case O_REGION: if (op == 0) { end_obj(o); return; } NEED(4) region_add(o->u.r, near(a[0]), near(a[1]), near(a[2]), near(a[3]), op == 1); return;
    case O_SHM: if (op == 0) { Pool *p; NEED(2) if (!c->nfin) { bad(c, id, "memory without a file"); return; } if (!(q = add(c, a[0], O_POOL))) return; if (!(p = calloc(1, sizeof *p))) { q->kind = O_CALLBACK; c->dead = 1; return; } p->o = c->fin[0]; memmove(c->fin, c->fin + 1, --c->nfin * sizeof *c->fin); p->size = a[1]; p->refs = 1; q->u.pool = p; } return;
    case O_POOL: if (op == 1) { end_obj(o); return; } if (op == 2) { NEED(1) if (a[0] > o->u.pool->size) o->u.pool->size = a[0]; return; } NEED(6) { i32 w = a[2], h = a[3], st = a[4]; if (w < 1 || h < 1 || w > 16384 || h > 16384 || st < w * 4 || st > 1 << 20 || a[5] > 1 || (u64)a[1] + (u64)st * (h - 1) + w * 4 > o->u.pool->size) { bad(c, id, "a picture outside of its memory"); return; } if (!(q = add(c, a[0], O_BUFFER))) return; q->u.buf.pool = o->u.pool; o->u.pool->refs++; q->u.buf.off = a[1]; q->u.buf.w = w; q->u.buf.h = h; q->u.buf.stride = st; q->u.buf.fmt = a[5]; } return;
    case O_BUFFER: if (op == 0) end_obj(o); return;
    case O_SURFACE: f = o->u.s; switch (op) {
        case 0: end_obj(o); return; case 1: NEED(3) if (a[0] && !obj_as(c, a[0], O_BUFFER)) { bad(c, id, "a picture that is not there"); return; } if (f->pend && f->newbuf && f->pend->id != a[0]) ev(c, f->pend->id, 0, ""); f->pend = a[0] ? obj(c, a[0]) : 0; f->newbuf = 1; if (f == cursor) chx -= near(a[1]), chy -= near(a[2]); return;
        case 2: case 9: NEED(4) { int k = op == 2 ? f->pscale : 1; join(&f->dmg, near(a[0]) * k, near(a[1]) * k, near(a[2]) * k, near(a[3]) * k); return; } case 3: NEED(1) if (!add(c, a[0], O_CALLBACK)) return; if (f->ncb == 16) { ev(c, f->cb[0], 0, "u", wlx_ms()); q = obj_as(c, f->cb[0], O_CALLBACK); if (q) c->o[q->id] = 0, free(q); gone_id(c, f->cb[0]); memmove(f->cb, f->cb + 1, 15 * 4); f->ncb--; } f->cb[f->ncb++] = a[0]; return;
        case 4: case 5: NEED(1) { Region *r = op == 4 ? &f->psolid : &f->pin; memset(r, 0, sizeof *r); if (a[0]) { if (!(q = obj_as(c, a[0], O_REGION))) { bad(c, id, "a part that is not there"); return; } *r = *q->u.r; } else r->all = op == 5; return; } case 6: commit(f); return; case 8: NEED(1) f->pscale = a[0] > 0 && a[0] < 5 ? a[0] : 1; return; } return;
    case O_SUBCOMPOSITOR: if (op == 0) { end_obj(o); return; } NEED(3) { Obj *p = obj_as(c, a[2], O_SURFACE); int d = 0; Surf *u; q = obj_as(c, a[1], O_SURFACE); if (!q || !p || q->u.s->role || q->u.s->up) { bad(c, id, "a part that belongs elsewhere"); return; } for (u = p->u.s; u; u = u->up, d++) if (u == q->u.s || d > 16) { bad(c, id, "a part of itself"); return; } if (p->u.s->nsub == 32) { bad(c, id, "too many parts"); return; } f = q->u.s; if (!(q = add(c, a[0], O_SUBSURFACE))) return; q->u.s = f; f->role = q; f->up = p->u.s; f->x = f->y = 0; f->below = 0; f->up->sub[f->up->nsub++] = f; return; }
    case O_SUBSURFACE: SURF if (op == 0) { end_obj(o); return; } if (op == 1) { Box b; NEED(2) if (f->x == near(a[0]) && f->y == near(a[1])) return; memset(&b, 0, sizeof b); if (shown(f)) around(f, &b); f->x = near(a[0]); f->y = near(a[1]); if (shown(f)) around(f, &b), compose(b); return; }
        if (op == 2 || op == 3) { Surf *u = f->up; NEED(1) q = obj_as(c, a[0], O_SURFACE); if (!q || !u) return; detach(f); f->up = u; for (i = 0; i < u->nsub && u->sub[i] != q->u.s; i++); if (i == u->nsub) f->below = op == 3, i = op == 3 ? u->nsub : 0; else f->below = u->sub[i]->below, i += op == 2; memmove(u->sub + i + 1, u->sub + i, (u->nsub - i) * sizeof *u->sub); u->sub[i] = f; u->nsub++; if (shown(f)) redo(f); } return;
    case O_SEAT: if (op == 3) { end_obj(o); return; } NEED(1) if (op > 2 || !add(c, a[0], op == 0 ? O_POINTER : op == 1 ? O_KEYBOARD : O_TOUCH)) return;
        if (op == 1) { int l = (int)strlen(keymap_) + 1; void *k = wlx_text(keymap_, l); if (k) ev(c, a[0], 0, "ufu", 1, k, l); ev(c, a[0], 5, "uu", 33, 400); if (kfocus && kfocus->o->c == c) ev(c, a[0], 1, "uua", serial++, kfocus->o->id, "", 0), ev(c, a[0], 4, "uuuuu", serial++, mods, 0, locked_, 0); } if (op == 0 && pfocus && pfocus->o->c == c) { int x, y; where_(pfocus, &x, &y); ev(c, a[0], 0, "uuuu", serial++, pfocus->o->id, (px_ - x) * 256, (py_ - y) * 256); ev(c, a[0], 5, ""); } return;
    case O_POINTER: if (op == 1) end_obj(o); else if (op == 0) { NEED(4) if (!pfocus || pfocus->o->c != c) return; q = a[1] ? obj_as(c, a[1], O_SURFACE) : 0; cursor = q ? q->u.s : 0; hidden_ = !q; chx = near(a[2]); chy = near(a[3]); } return;
    case O_KEYBOARD: case O_TOUCH: case O_OUTPUT: if (op == 0) end_obj(o); return;
    case O_WMBASE: if (op == 0) { end_obj(o); return; } if (op == 1) { NEED(1) add(c, a[0], O_POSITIONER); return; } if (op == 2) { NEED(2) q = obj_as(c, a[1], O_SURFACE); if (!q || q->u.s->xs || q->u.s->up) { bad(c, id, "a window that is one already"); return; } f = q->u.s; if ((q = add(c, a[0], O_XSURFACE))) q->u.s = f, f->xs = q, q->ver = o->ver; } return;
    case O_POSITIONER: if (op == 0) { end_obj(o); return; } NEED(1) if (op == 2) { NEED(4) o->u.pos.a.x = near(a[0]); o->u.pos.a.y = near(a[1]); o->u.pos.a.w = near(a[2]); o->u.pos.a.h = near(a[3]); } else if (op == 1 || op == 6) { NEED(2) if (op == 1) o->u.pos.w = near(a[0]), o->u.pos.h = near(a[1]); else o->u.pos.ox = near(a[0]), o->u.pos.oy = near(a[1]); } else if (op == 3) o->u.pos.anchor = a[0] & 15; else if (op == 4) o->u.pos.gravity = a[0] & 15; else if (op == 5) o->u.pos.adjust = a[0]; return;
    case O_XSURFACE: SURF if (op == 0) { end_obj(o); return; } if (op == 1) { NEED(1) if (f->role) { bad(c, id, "a window that is one already"); return; } if ((q = add(c, a[0], O_TOPLEVEL))) q->ver = o->ver, q->u.s = f, f->role = q, f->asked = 0; } else if (op == 3) { NEED(4) f->pgeo.x = near(a[0]); f->pgeo.y = near(a[1]); f->pgeo.w = near(a[2]); f->pgeo.h = near(a[3]); }
        else if (op == 2) { Obj *p, *u; int d = 0; Surf *z; NEED(3) u = obj_as(c, a[1], O_XSURFACE); p = obj_as(c, a[2], O_POSITIONER); if (!u || !u->u.s || !p || f->role || u->u.s->nsub == 32) { bad(c, id, "a menu of nothing"); return; } for (z = u->u.s; z; z = z->up, d++) if (z == f || d > 16) { bad(c, id, "a menu of itself"); return; } if (!(q = add(c, a[0], O_POPUP))) return; q->u.s = f; f->role = q; f->asked = 0; f->ismenu = 1; f->grab = 0; f->up = u->u.s; f->up->sub[f->up->nsub++] = f; menu_place(f, p); } return;
    case O_TOPLEVEL: SURF if (op == 0) { end_obj(o); return; } if (op == 1) { NEED(1) q = a[0] ? obj_as(c, a[0], O_TOPLEVEL) : 0; f->of = q && q->u.s != f ? q->u.s : 0; if (f->of && f->of->view && f->view && f->view != f->of->view) { Box b; memset(&b, 0, sizeof b); view_take(f); if (f->mapped) place_dialog(f), b.w = wl_w, b.h = wl_h, compose(b); } float_(f, (f->dialog & 2) | (f->of != 0)); } else if (op == 7 || op == 8) { NEED(2) f->most[op - 7][0] = near(a[0]); f->most[op - 7][1] = near(a[1]); float_(f, (f->dialog & 1) | (f->most[0][0] > 0 && f->most[0][1] > 0 && !memcmp(f->most[0], f->most[1], 8)) << 1); } else if (op == 2) { s = str(a, n, 0, &nx); if (s) { snprintf(f->title, sizeof f->title, "%s", s); if (f->view && !f->of) snprintf(V_[f->view - 1].title, 80, "%s", s); } } else if (op == 3) { s = str(a, n, 0, &nx); if (s && !strncmp(s, "steam_app_", 10)) { f->game = 1; if (f->view) V_[f->view - 1].game = 1; } } else if (op == 11 || op == 12) { f->full = op == 11; if (f->asked) configure(f); } else if ((op == 9 || op == 10) && f->asked) configure(f); return;
    case O_POPUP: SURF if (op == 0) { end_obj(o); return; } if (op == 1) f->grab = 1, refocus(); else if (op == 2) { Obj *p; Box b; NEED(2) if (!(p = obj_as(c, a[0], O_POSITIONER))) { bad(c, id, "a menu of nothing"); return; } memset(&b, 0, sizeof b); if (shown(f) && f->mapped) around(f, &b); menu_place(f, p); ev(c, id, 2, "u", a[1]); menu_configure(f); if (shown(f) && f->mapped) around(f, &b), compose(b), repoint(); } return;
    case O_DDM: NEED(1) if (op == 0) { if ((q = add(c, a[0], O_SOURCE)) && !(q->u.src = calloc(1, sizeof *q->u.src))) q->kind = O_CALLBACK, c->dead = 1; } else if (op == 1) { if (add(c, a[0], O_DEVICE) && kfocus && kfocus->o->c == c && (sel || ohas)) { u32 k = 0; send_offer(c, a[0], sel, 0, &k); ev(c, a[0], 5, "u", k); } } return;
    case O_SOURCE: if (op == 0) { s = str(a, n, 0, &nx); if (s && strlen(s) < 200 && o->u.src->n < 24 && (o->u.src->mime[o->u.src->n] = strdup(s))) o->u.src->n++; } else if (op == 1) end_obj(o); else { NEED(1) o->u.src->actions = a[0] & 7; } return;
    case O_DEVICE: if (op == 2) { end_obj(o); return; } if (op == 1) { NEED(2) q = a[0] ? obj_as(c, a[0], O_SOURCE) : 0; if (sel == q) return; if (sel) ev(sel->c, sel->id, 2, ""); sel = q; ohas = 0; offer_sel(c); if (sel) fetch(sel); return; }
        NEED(4) if (!nheld || drag.on) { if ((q = obj_as(c, a[0], O_SOURCE))) ev(c, q->id, 2, ""); return; } drag.src = a[0] ? obj_as(c, a[0], O_SOURCE) : 0; q = a[2] ? obj_as(c, a[2], O_SURFACE) : 0; drag.icon = q ? q->u.s : 0; drag.over = 0; drag.off = 0; { int k = nheld; nheld = 0; pfocus_to(0, 0, 0); nheld = k; } held = 0; drag.on = 1; drag_over(); return;
    case O_OFFER: if (op == 2) { end_obj(o); return; } if (op == 1) { void *w; s = str(a, n, 0, &nx); if (!c->nfin) { bad(c, id, "nowhere to write to"); return; } w = c->fin[0]; memmove(c->fin, c->fin + 1, --c->nfin * sizeof *c->fin); if (!s) { wlx_put(w); return; } if (o->u.off.src) { ev(o->u.off.src->c, o->u.off.src->id, 1, "sf", s, w); return; } if (o->u.off.dragged || !odata) { wlx_put(w); return; } give(w, odata, osize); return; }
        q = o->u.off.src; if (op == 0) { if (q && o->u.off.dragged == 1) { s = str(a, n, 1, &nx); ev(q->c, q->id, 0, "s", s ? s : ""); } } else if (op == 3) { if (q && o->u.off.dragged == 1) ev(q->c, q->id, 4, ""); } else if (op == 4) { int k, can; NEED(2) if (!q || o->u.off.dragged != 1) return; can = a[0] & q->u.src->actions; k = can & a[1] ? a[1] & 7 : can & 1 ? 1 : can & 2 ? 2 : can & 4; if (k != o->u.off.action) { o->u.off.action = k; ev(c, id, 2, "u", k); ev(q->c, q->id, 5, "u", k); } } return;
    case O_DECOMAN: if (op == 0) { end_obj(o); return; } NEED(2) if (add(c, a[0], O_DECO)) ev(c, a[0], 0, "u", 2); return; case O_DECO: if (op == 0) end_obj(o); else ev(c, id, 0, "u", 2); return;
    case O_VPORTER: if (op == 0) { end_obj(o); return; } NEED(2) q = obj_as(c, a[1], O_SURFACE); if (!q || q->u.s->vp) { bad(c, id, "a view of nothing, or a second one"); return; } f = q->u.s; if ((q = add(c, a[0], O_VPORT))) q->u.s = f, f->vp = q; return;
    case O_VPORT: SURF if (op == 0) { end_obj(o); return; } if (op == 1) { NEED(4) for (i = 0; i < 4; i++) f->pfrom[i] = (int)a[i]; if ((int)a[2] <= 0 || (int)a[3] <= 0) memset(f->pfrom, 0, 16); } else if (op == 2) { NEED(2) f->pto[0] = near(a[0]); f->pto[1] = near(a[1]); if (f->pto[0] <= 0 || f->pto[1] <= 0) f->pto[0] = f->pto[1] = 0; } return;
    case O_XOUTMAN: if (op == 0) { end_obj(o); return; } NEED(2) if (!(q = add(c, a[0], O_XOUT))) return; q->ver = o->ver; ev(c, a[0], 0, "uu", 0, 0); ev(c, a[0], 1, "uu", SW_, SH_); ev(c, a[0], 3, "s", "SILDEN-1"); if (o->ver < 3) ev(c, a[0], 2, ""); else ev(c, a[1], 2, ""); return; case O_XOUT: if (op == 0) end_obj(o); return;
    case O_RELMAN: if (op == 0) { end_obj(o); return; } NEED(2) add(c, a[0], O_REL); return; case O_REL: if (op == 0) end_obj(o); return;
    case O_CONMAN: if (op == 0) { end_obj(o); return; } NEED(5) if (!(q = obj_as(c, a[1], O_SURFACE))) { bad(c, id, "a pointer held by nothing"); return; } f = q->u.s; EACH(f, O_LOCK) if (c->o[i_]->u.lock.s == f) { bad(c, id, "a pointer that is held already"); return; } if ((q = add(c, a[0], O_LOCK))) q->u.lock.s = f, q->u.lock.confine = op == 2, q->u.lock.once = a[4] == 1, relock(); return;
    case O_LOCK: if (op == 0) end_obj(o), relock(); return;
    }
}
void wl_in(Wl *c, const u8 *b, int n, void **f, int nf) {
    int at = 0; u8 *p; wl_use(c->desk); while (nf--) { if (c->nfin < 64) c->fin[c->nfin++] = *f++; else wlx_put(*f++), c->dead = 1; } if (c->dead) return; if (!(p = realloc(c->in, c->nin + n + 1))) { c->dead = 1; return; } c->in = p; memcpy(p + c->nin, b, n); c->nin += n;
    while (!c->dead && c->nin - at >= 8) { u32 id, h, l; memcpy(&id, p + at, 4); memcpy(&h, p + at + 4, 4); l = h >> 16; if (l < 8 || l & 3) { bad(c, id, "a message of an impossible length"); break; } if ((u32)(c->nin - at) < l) break; { static u32 a[16384]; memcpy(a, p + at + 8, l - 8); message(c, id, h & 0xFFFF, a, (l - 8) / 4); } at += l; }
    memmove(p, p + at, c->nin - at); c->nin -= at;
}

/* ---- from outside ---- */
Wl *wl_new(int desk) { int i; Wl *c; for (i = 0; i < 32 && cl[i]; i++); if (i == 32 || !(c = calloc(1, sizeof *c))) return 0; c->desk = desk >= 0 && desk < WL_DESKS ? desk : 0; cl[i] = c; if (!add(c, 1, O_DISPLAY)) { cl[i] = 0; free(c); return 0; } return c; }
int wl_waits(Wl *c) { return c->nout; } int wl_dead(Wl *c) { return c->dead; }
/* files go with the first byte that is taken */
int wl_out(Wl *c, u8 *b, int cap, void **f, int *nf) { int n = c->nout < cap ? c->nout : cap; if (!n) { *nf = 0; return 0; } memcpy(b, c->out, n); memmove(c->out, c->out + n, c->nout - n); c->nout -= n; { int k = c->nfout < *nf ? c->nfout : *nf; memcpy(f, c->fout, k * sizeof *f); memmove(c->fout, c->fout + k, (c->nfout - k) * sizeof *f); c->nfout -= k; *nf = k; } return n; }
void wl_gone(Wl *c) {
    static const int first[] = { O_POPUP, O_TOPLEVEL, O_SUBSURFACE, O_XSURFACE, O_SURFACE, O_BUFFER, O_POOL, O_SOURCE, 0 }; int i, k; wl_use(c->desk); c->dead = 1; for (k = 0; first[k]; k++) for (i = 0; i < c->n; i++) if (c->o[i] && c->o[i]->kind == first[k]) end_obj(c->o[i]); for (i = 0; i < c->n; i++) if (c->o[i]) end_obj(c->o[i]); for (i = 0; i < c->sn; i++) if (c->so[i]) end_obj(c->so[i]);
    for (i = 0; i < c->nfin; i++) wlx_put(c->fin[i]); for (i = 0; i < c->nfout; i++) wlx_put(c->fout[i]); for (i = 0; i < 32; i++) if (cl[i] == c) cl[i] = 0; free(c->o); free(c->so); free(c->in); free(c->out); free(c);
}
void wl_start(int w, int h, int mhz, const char *keymap) { hz_ = mhz; free(keymap_); keymap_ = strdup(keymap); wl_w = w; wl_h = h; wl_pic = calloc((size_t)w * h + 8192, 4); memset(V_, 0, sizeof V_); V_[0].w = w; V_[0].h = h; DK(av) = 0; dy0 = dy1 = 0; ntop = 0; px_ = py_ = DK(ax) = -1; DK(lock) = 0; nheld = 0; active = 1; mods = 0; locked_ = 16; memset(kdown, 0, sizeof kdown); }
void wl_stop(void) { int i, d; for (i = 0; i < 32; i++) if (cl[i]) wl_gone(cl[i]); for (d = 0; d < WL_DESKS; d++) { wl_use(d); for (i = 0; i < 8; i++) if (giving[i].o) wlx_put(giving[i].o), free(giving[i].d), giving[i].o = 0; if (taking.o) wlx_put(taking.o), free(taking.d), memset(&taking, 0, sizeof taking); free(wl_pic); wl_pic = 0; wl_w = wl_h = 0; memset(V_, 0, sizeof V_); } wl_use(0); }
void wl_rate(int mhz) { hz_ = mhz; }                                           /* another screen, before wl_resize() tells it */
void wl_resize(int view, int w, int h) {
    int i, k; WlView *v; if (view < 0 || view >= WL_VIEWS || !wl_pic || w < 1 || h < 1) return; v = &V_[view]; if ((view && !v->on) || (v->w == w && v->h == h)) return; v->w = w; v->h = h; layout();
    if (!view) for (k = 0; k < 32; k++) if (cl[k] && cl[k]->desk == wl_on) for (i = 0; i < cl[k]->n; i++) if (cl[k]->o[i] && cl[k]->o[i]->kind == O_OUTPUT) ev(cl[k], i, 1, "uuuu", 3, SW_, SH_, hz_), ev(cl[k], i, 2, ""); for (i = 0; i < ntop; i++) if (view_of(top[i]) == v) configure(top[i]);
}
/* once for every picture that the screen shows: programs may draw the next one. How many wait for it */
static int all_done(Surf *s) { int i, n = s->ncb; done_all(s); for (i = 0; i < s->nsub; i++) n += all_done(s->sub[i]); return n; }
int wl_tick(void) { int i, n = 0; pipes(); for (i = 0; i < ntop; i++) n += all_done(top[i]); if (cursor) n += all_done(cursor); if (drag.icon) n += all_done(drag.icon); return n; }
int wl_news(int *y0, int *y1) { if (dy0 >= dy1) return 0; *y0 = dy0; *y1 = dy1; dy0 = dy1 = 0; return 1; }
int wl_windows(void) { return ntop; } const char *wl_title(void) { int i; for (i = ntop - 1; i > 0 && view_of(top[i]) != V_; i--); return ntop ? top[i]->title : ""; }
void wl_close_top(int v) { int i; for (i = ntop - 1; i >= 0; i--) if (top[i]->role && view_of(top[i]) == &V_[v]) { ev(top[i]->o->c, top[i]->role->id, 1, ""); return; } }
void wl_game(int v, int w, int h) {
    WlView *q; int i; Box b; if (v < 0 || v >= WL_VIEWS || !(q = &V_[v])->on || w < 0 || h < 0 || w > 16384 || h > 16384 || (q->gw == w && q->gh == h)) return; q->gw = h ? w : 0; q->gh = w ? h : 0;
    for (i = 0; i < ntop; i++) if (view_of(top[i]) == q) { Surf *s = top[i]; if (s->raw && s->px) fit(s); place_dialog(s); configure(s); } b.x = 0; b.y = q->y; b.w = wl_w; b.h = q->h; compose(b); repoint();
}
/* which of them has the keys */
void wl_front(int v) { int i, was = DK(av); if (v < 0 || v >= WL_VIEWS || v == was) return; DK(av) = v; for (i = 0; i < ntop; i++) if (top[i]->mapped && (view_of(top[i]) == &V_[v] || view_of(top[i]) == &V_[was])) configure(top[i]); refocus(); }
void wl_first(int v) { int i, k; if (v < 1 || v >= WL_VIEWS || !V_[v].on || V_[0].on) return; for (k = 0; k < 32; k++) if (cl[k] && cl[k]->desk == wl_on) for (i = 0; i < cl[k]->n; i++) { Obj *o = cl[k]->o[i]; if (o && o->kind == O_TOPLEVEL && o->u.s && o->u.s->view == v + 1) o->u.s->view = 1; }
    V_[0].on = 1; V_[0].w = V_[v].w; V_[0].h = V_[v].h; V_[0].game = V_[v].game; V_[0].gw = V_[v].gw; V_[0].gh = V_[v].gh; memcpy(V_[0].title, V_[v].title, sizeof V_[0].title); V_[v].on = V_[v].game = V_[v].gw = V_[v].gh = 0; V_[v].title[0] = 0; if (DK(av) == v) DK(av) = 0; layout(); for (i = 0; i < ntop; i++) if (view_of(top[i]) == V_) configure(top[i]); refocus(); }
void wl_screen(int w, int h) { DK(sw) = w; DK(sh) = h; }
/* the pointer that the program wants. 0: the usual one, -1: none */
int wl_cursor(const u32 **p, int *w, int *h, int *hx, int *hy) { if (hidden_) return -1; if (!pfocus || !cursor || !cursor->px) return 0; *p = cursor->px; *w = cursor->w; *h = cursor->h; *hx = chx; *hy = chy; return 1; }
