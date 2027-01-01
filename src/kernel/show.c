/* The screens on the graphics card's own connectors, lit by NVIDIA's driver inside sildenOS (nvidia/show.c does the work on a core of its own, nv.c starts and guards it). For the rest of sildenOS each of them is a screen like
 * those of the firmware: a GOP with a list of sizes and a picture to write to (screen.c). They come only when somebody asks (gpu native screens), and go when the driver ends, for whatever reason; then the firmware's screens go on.
 *  - The mode is the screen's own size at the chosen rate. A smaller size is a smaller picture in it: the card enlarges it, with black bars beside it (0), over the whole screen (1), or leaves it as it is, in the middle (2).
 *  - A rate that the screen only has in a smaller size than its own is offered there too; the screen itself shows that one its own way. */
#include "kernel.h"
#include "edid.h"
#include "nvapi.h"
enum { MOST = 4, SIZES = 40 }; typedef struct { u32 MaxMode, Mode; GOP_INFO *Info; u64 InfoSize, FbBase, FbSize; } CardMode;
typedef struct { int lit, times, rigid, fit, hz, nw, nh, n; struct { int w, h; } size[SIZES]; GOP g; CardMode m; GOP_INFO i; EFI_EDID e; u8 ed[2048]; } Card_;
static Card_ cards[SCREENS]; static Show S; static u32 seen; static int taken; int card_mhz = 60000;      /* rigid: the card does not enlarge here; card_mhz: how many pictures a second Firefox and Steam are to make, * 1000: as many as the screen with the keys shows, or every second one above 144 (they are drawn by the processor) */
int nv_goes(void), nv_real(void); void nv_beat(void), nv_stop(const char *why); void pause_(void); int wc_range(u64 base, u64 size, int on); int screens_take(GOP **g, EFI_EDID **e, int n); void screens_back(void); GOP *screen_gop(void); void set_status(int c, const char *f, ...);
Show *cards_show(void) { memset(&S, 0, sizeof S); memset(cards, 0, sizeof cards); seen = 0; taken = 0; return &S; }
/* the wish, and its answer. The driver answers within a second or two; the guard watches it meanwhile */
static int wish(int what, int which, int way, int w, int h, int x, int y, int ow, int oh) {
    u64 t = ticks_ms(); if (!S.ready || !nv_goes()) return 0; S.what = what; S.which = which; S.way = way; S.w = w; S.h = h; S.x = x; S.y = y; S.ow = ow; S.oh = oh; S.why[0] = 0; S.ask++; while (S.got != S.ask) { nv_beat(); if (!nv_goes()) return 0; if (ticks_ms() - t > 9000) { nv_stop("the card does not set the mode"); return 0; } BS->Stall(100); } return S.ok; }
int card_at(GOP *g) { int i; for (i = 0; i < SCREENS; i++) if (g == &cards[i].g) return i; return -1; }
static int tenth(int mhz) { return (mhz + 50) / 100; }
/* Where a picture of w x h goes on a screen of W x H */
void card_place_(int w, int h, int W, int H, int fit, int *x, int *y, int *ow, int *oh) {
    *ow = W; *oh = H; if (fit == 2) *ow = w < W ? w : W, *oh = h < H ? h : H; else if (!fit && (i64)w * H > (i64)W * h) *oh = (int)((i64)W * h / w) & ~1; else if (!fit) *ow = (int)((i64)H * w / h) & ~1; if (*ow < 2) *ow = 2; if (*oh < 2) *oh = 2; *x = (W - *ow) / 2 & ~1; *y = (H - *oh) / 2 & ~1; }
/* The size that a screen is made for. What it says of itself, but some very wide ones put a narrower one there for old PCs: then the largest one that has the shape of the glass (its centimetres) */
static int shape(int w, int h, int a, int b) { i64 x = (i64)w * b, y = (i64)a * h; x -= y; if (x < 0) x = -x; return a && b && x * 12 < y; }
int card_native_of(const u8 *ed, int size, const Way *v, int n, int *w, int *h) {
    int i, a = 0, b = 0, big = -1; *w = *h = 0; if (!n) return 0; if (size >= 128 && edid_native(ed, size, &a, &b)) for (i = 0; i < n; i++) if (v[i].w == a && v[i].h == b) *w = a, *h = b; if (!*w) for (i = 0; i < n; i++) if (v[i].first) *w = v[i].w, *h = v[i].h;
    for (i = 0; i < n; i++) if (big < 0 || (i64)v[i].w * v[i].h > (i64)v[big].w * v[big].h) big = i; if (!*w || (size >= 128 && !shape(*w, *h, ed[21], ed[22]) && shape(v[big].w, v[big].h, ed[21], ed[22]))) *w = v[big].w, *h = v[big].h; return 1; }
/* the rates for a size, * 10, the fastest first. Those of the screen's own size, and above them those that it has only in this one */
static int put_rate(int *o, int n, int max, int r) { int k; for (k = 0; k < n; k++) if (abs(o[k] - r) < 5) return n; if (n == max) return n; for (k = n; k && o[k - 1] < r; k--) o[k] = o[k - 1]; o[k] = r; return n + 1; }
static int rates_of(int i, int w, int h, int *o, int max) { Card_ *c = &cards[i]; Screen *s = &S.s[i]; int k, n = 0, top; for (k = 0; k < s->nway; k++) if (s->way[k].w == c->nw && s->way[k].h == c->nh) n = put_rate(o, n, max, tenth(s->way[k].mhz)); top = n ? o[0] : 0; for (k = 0; k < s->nway; k++) if (s->way[k].w == w && s->way[k].h == h && tenth(s->way[k].mhz) > top + 9) n = put_rate(o, n, max, tenth(s->way[k].mhz)); return n; }
static int way_of(int i, int w, int h, int hz) { Card_ *c = &cards[i]; Screen *s = &S.s[i]; int k, p, best = -1; for (p = 0; p < 2 && best < 0; p++) for (k = 0; k < s->nway; k++) if (s->way[k].w == (p ? w : c->nw) && s->way[k].h == (p ? h : c->nh) && abs(tenth(s->way[k].mhz) - hz) < (p ? 5 : 6) && (best < 0 || abs(tenth(s->way[k].mhz) - hz) < abs(tenth(s->way[best].mhz) - hz))) best = k; return best; }
int card_rates(GOP *g, int w, int h, int *o, int max) { return rates_of(card_at(g), w, h, o, max); }
int card_now(GOP *g, int *hz, int *fit, int *nw, int *nh, int *most) { int i = card_at(g), k; Card_ *c = &cards[i]; if (i < 0) return 0; *hz = c->hz; *fit = c->rigid && c->fit != 2 ? 2 : c->fit; *nw = c->nw; *nh = c->nh; *most = 0; for (k = 0; k < S.s[i].nway; k++) if (tenth(S.s[i].way[k].mhz) > *most) *most = tenth(S.s[i].way[k].mhz); return 1; }
static int index_of(Card_ *c, int w, int h) { int k; for (k = 0; k < c->n; k++) if (c->size[k].w == w && c->size[k].h == h) return k; return -1; }
/* hz 0: the fastest that the card takes. 1: it is so, and the old picture is no more. 0: everything is as it was, and cards_why() says why */
int card_use(GOP *g, int w, int h, int hz, int fit) {
    int i = card_at(g), k, n = 1, r = 0, o[32], x, y, ow, oh, way = -1, f = fit; Card_ *c = &cards[i]; Screen *s = &S.s[i]; u64 at = c->m.FbBase, z = c->m.FbSize; if (i < 0 || index_of(c, w, h) < 0) return 0; o[0] = hz; if (!hz) n = rates_of(i, w, h, o, 32);
    for (k = 0; k < n && !r && nv_goes() && c->lit <= s->lit; k++) { if ((way = way_of(i, w, h, o[k])) < 0) continue; f = fit; if (c->rigid && f != 2) f = 2; card_place_(w, h, s->way[way].w, s->way[way].h, f, &x, &y, &ow, &oh); r = wish(S_SET, i, way, w, h, x, y, ow, oh);
        if (r < 0) { klog("cards: %s\n", S.why); c->rigid = 1; card_place_(w, h, s->way[way].w, s->way[way].h, 2, &x, &y, &ow, &oh); r = wish(S_SET, i, way, w, h, x, y, ow, oh) > 0; } if (!r) klog("cards: %s: not %dx%d at %d.%d a second: %s\n", s->plug, w, h, o[k] / 10, o[k] % 10, S.why); }
    if (c->lit && !s->lit) { c->m.FbBase = c->m.FbSize = 0; c->lit = 0; if (nv_real() && z) wc_range(at, z, 0); nv_stop("a screen went dark while its mode was changed"); return 0; }      /* its picture is no more, and nobody may be left without one */
    if (r <= 0) return 0; if (nv_real()) { if (z) wc_range(at, z, 0); if (!wc_range(s->at, s->bytes, 1)) klog("cards: the picture's memory is not fast\n"); }
    c->lit = 1; c->fit = fit; c->hz = tenth(s->way[way].mhz); memset(&c->i, 0, sizeof c->i); c->i.HRes = w; c->i.VRes = h; c->i.PixelFormat = 1; c->i.PixelsPerScanLine = s->pitch / 4; c->m.Mode = index_of(c, w, h); c->m.FbBase = s->at; c->m.FbSize = s->bytes; return 1;
}
const char *cards_why(void) { return S.why; }
static EFI_STATUS c_query(void *g, u32 m, u64 *n, GOP_INFO **f) { int i = card_at(g); if (i < 0 || m >= (u32)cards[i].n || EFI_ERR(BS->AllocatePool(4, sizeof **f, (void **)f))) return 1ULL << 63 | 2; **f = cards[i].i; (*f)->HRes = cards[i].size[m].w; (*f)->VRes = cards[i].size[m].h; *n = sizeof **f; return 0; }
static EFI_STATUS c_set(void *g, u32 m) { int i = card_at(g); if (i < 0 || m >= (u32)cards[i].n) return 1ULL << 63 | 3; return m == cards[i].m.Mode || card_use(g, cards[i].size[m].w, cards[i].size[m].h, 0, cards[i].fit) ? 0 : 1ULL << 63 | 7; }
static EFI_STATUS c_blt(void *g, u32 *b, int op, u64 sx, u64 sy, u64 dx, u64 dy, u64 w, u64 h, u64 delta) { return 1ULL << 63 | 3; }
static void size_in(Card_ *c, int w, int h) { int k; if (w < 800 || h < 600 || w > c->nw || h > c->nh || index_of(c, w, h) >= 0 || c->n == SIZES) return; for (k = c->n++; k && (i64)c->size[k - 1].w * c->size[k - 1].h < (i64)w * h; k--) c->size[k] = c->size[k - 1]; c->size[k].w = w; c->size[k].h = h; }
/* a screen that has just come */
static void tell(const Screen *s) {      /* all that it says of itself, without its serial number: for finding out why a size is missing */
    char o[140]; int i, k, n, big = 0; for (i = 1; i < s->nway; i++) if ((i64)s->way[i].w * s->way[i].h * 1000 + s->way[i].mhz / 1000 > (i64)s->way[big].w * s->way[big].h * 1000 + s->way[big].mhz / 1000) big = i; if (s->nway) klog("cards: %s: %d modes, the largest %dx%d at %d.%d a second\n", s->plug, s->nway, s->way[big].w, s->way[big].h, tenth(s->way[big].mhz) / 10, tenth(s->way[big].mhz) % 10);
    for (i = 0; i < s->size && i < (int)sizeof s->ed; i += 32) { for (n = k = 0; k < 32 && i + k < s->size; k++) { int at = i + k, d = at >= 54 && at < 126 ? 54 + (at - 54) / 18 * 18 : 0; n += sprintf(o + n, (at >= 12 && at < 16) || (d && !s->ed[d] && !s->ed[d + 1] && s->ed[d + 3] == 0xFF && at > d + 4) ? "--" : "%02x", s->ed[at]); } klog("cards: %s %3d %s\n", s->plug, i, o); }
}
static int learn(int i) {
    static const u16 usual[][2] = { { 3840, 2160 }, { 3440, 1440 }, { 3840, 1600 }, { 3840, 1080 }, { 2560, 1440 }, { 2560, 1080 }, { 1920, 1200 }, { 1920, 1080 }, { 1600, 900 }, { 1280, 720 } }; Card_ *c = &cards[i]; Screen *s = &S.s[i]; int k; memset(c, 0, sizeof *c); c->times = s->times; if (!card_native_of(s->ed, s->size, s->way, s->nway, &c->nw, &c->nh)) return 0; tell(s);
    size_in(c, c->nw, c->nh); if (!c->n) c->size[0].w = c->nw, c->size[0].h = c->nh, c->n = 1; for (k = 0; k < s->nway; k++) size_in(c, s->way[k].w, s->way[k].h); for (k = 0; k < (int)(sizeof usual / sizeof *usual); k++) size_in(c, usual[k][0], usual[k][1]);
    memcpy(c->ed, s->ed, sizeof c->ed); c->e.Size = s->size; c->e.Edid = c->ed; c->i.HRes = c->nw; c->i.VRes = c->nh; c->i.PixelFormat = 1; c->m.Mode = ~0u; c->m.MaxMode = c->n; c->m.Info = &c->i; c->m.InfoSize = sizeof c->i; c->g.QueryMode = c_query; c->g.SetMode = c_set; c->g.Blt = c_blt; *(void **)&c->g.Mode = &c->m; return 1;
}
static void lose(int i) { Card_ *c = &cards[i]; u64 at = c->m.FbBase, z = c->m.FbSize; c->m.FbBase = c->m.FbSize = 0; c->n = 0; if (!c->lit) return; c->lit = 0; if (nv_real() && z) wc_range(at, z, 0); wish(S_DARK, i, 0, 0, 0, 0, 0, 0, 0); }      /* first: from then on to_screen() leaves it alone. What it was stays readable, for screen.c lets go of it only in screens_take() */
/* all that are plugged in now, the largest first, become sildenOS's screens. How many */
static int gather(void) {
    GOP *g[MOST]; EFI_EDID *e[MOST]; int i, k, n = 0, id[SCREENS], new_[SCREENS]; do { for (; S.news & 1; nv_beat()) if (!nv_goes()) return 0; seen = S.news; for (i = 0; i < S.n; i++) new_[i] = S.s[i].there && (!cards[i].n || S.s[i].times != cards[i].times); } while (S.news != seen);
    for (i = 0; i < S.n; i++) { if (cards[i].n && (new_[i] || !S.s[i].there)) klog("cards: %s was unplugged\n", S.s[i].plug), lose(i); if (!S.s[i].there || (new_[i] && !learn(i))) continue; for (k = n++; k && (i64)cards[id[k - 1]].nw * cards[id[k - 1]].nh < (i64)cards[i].nw * cards[i].nh; k--) id[k] = id[k - 1]; id[k] = i; }
    if (n > MOST) n = MOST; for (k = 0; k < n; k++) g[k] = &cards[id[k]].g, e[k] = &cards[id[k]].e; return n ? screens_take(g, e, n) : 0;
}
/* A large monitor that wakes up goes away for a moment, and comes back saying more about itself (a Samsung LC49G95T on a real RTX 5080: gone 0.7 s after its first picture). So the last one may be gone for a while.
 * lost: since when there is none, 0: there is one. times: how often that was since then, for one that never stays */
int screens_blind(void); enum { BACK = 12000 }; static u64 lost, tried, since; static int times, ending; int cards_lost(void) { return taken && lost; }
/* from nv.c, when the driver runs and has said what is there. 0: nothing could be lit */
int cards_begin(char *why, int wn) { int i, any = 0; for (i = 0; i < S.n; i++) any += S.s[i].there && S.s[i].nway; if (!any) { snprintf(why, wn, "no screen is plugged into the graphics card, or it says nothing"); return 0; } taken = 1; lost = tried = since = 0; times = ending = 0; if (gather()) return 1; taken = 0; S.gone = 1; snprintf(why, wn, "the card lights none of its screens%s%s", S.why[0] ? ": " : "", S.why); return 0; }
int cards_on(void) { return taken; } int cards_plugged(void) { int i, n = 0; for (i = 0; i < S.n; i++) n += S.s[i].there; return n; }
/* the firmware's screens again. The driver may do away with the pictures from now on */
void cards_end(void) { int i; if (taken) { taken = 0; screens_back(); if (nv_real()) for (i = 0; i < SCREENS; i++) if (cards[i].m.FbSize) wc_range(cards[i].m.FbBase, cards[i].m.FbSize, 0); klog("cards: the firmware's screens have the picture again\n"); } S.gone = 1; card_mhz = 60000; }
/* main loop: did somebody plug something in or out? */
static void changed(void) {
    u64 t = ticks_ms(); if (S.news & 1 || (S.news == seen && (!lost || t - tried < 1000))) { if (lost && t - lost > BACK && !screens_blind()) goto end; return; } tried = t;
    if (gather()) { if (lost) klog("cards: back after %d ms\n", (int)(t - lost)); lost = 0; set_status(C_TEXT, "The screens on the graphics card have changed: Start+Shift+M arranges them"); redraw(); return; }
    if (!lost) { lost = t; if (t - since > 60000) since = t, times = 0; if (++times > 4 && !screens_blind()) { nv_stop("the screen on the graphics card goes away again and again"); return; } klog("cards: no screen is left. Waiting for one to come back\n"); return; }
    if (t - lost <= BACK || screens_blind()) return;      /* a monitor that somebody has switched off: there is no other, so it is waited for, however long that takes */
end: if (!ending) ending = 1, nv_stop("no screen is left on the graphics card");
}
void cards_tick(void) { int i = card_at(screen_gop()); if (!taken) return; if (i >= 0) { int hz = cards[i].hz * 100, k = (hz + 144499) / 144500; card_mhz = hz / (k < 1 ? 1 : k); } if (!screen_hold) changed(); }
/* how often a second they really begin anew */
int cards_rate(void) { int i, any = 0; for (i = 0; i < S.n; i++) if (cards[i].lit) { any = 1; if (wish(S_RATE, i, 0, 0, 0, 0, 0, 0, 0) > 0) printf("%-8s %4d x %-4d at %d.%d Hz as chosen, %d.%02d pictures a second counted\n", S.s[i].plug, cards[i].i.HRes, cards[i].i.VRes, cards[i].hz / 10, cards[i].hz % 10, S.s[i].rate / 1000, S.s[i].rate / 10 % 100); else printf(T_BAD "%-8s %s" T_TEXT "\n", S.s[i].plug, S.why); } return any; }
int cards_play(int which, int on) { return wish(S_PLAY, which, on, 0, 0, 0, 0, 0, 0) > 0; }
