/* Scripts of the page in the WEB tab. Part of page.c, which includes it: the engine (src/vendor/js, src/web/js.c) runs in a fiber of
 * its own with a large stack. While a script works, that fiber gives the others a turn every 8 ms, so the pointer, scrolling and
 * the network go on. What the mouse and the keyboard do to the page is put in a queue (js_do) and handed to the scripts there;
 * what scripts want from us (open a page, press a link, open a list) is put in another one (js_want) and done in page_tick(). */
#include "../web/js.h"
void cookie_put(const char *url, const char *line, int script); void cookie_list(const char *url, char *out, int n, int script); int at_home(const char *host); int kbd_layout_no(void); u64 ticks_us(void);
typedef struct Ev { struct Ev *next; char type[12]; Node *n; char *init; Key k; int key, x, y; } Ev;
typedef struct { HReq *q; int id, tries; char *url; } Ask;           /* id > 0: fetch(); 0: a <script>, url: the pointer from js_next(); -1: a module, url: ours */
typedef struct Want { struct Want *next; int what, how; Node *a, *b; char *s; } Want;
enum { W_NAV = 1, W_PRESS, W_SUBMIT, W_SCROLL, W_SAY };
#define JLOG 60
static struct { int on, x, y, told; Page *p; Fib *f; int state, close; Ev *ev; Want *want; Ask ask[300]; int nask; char *log[JLOG]; int nlog; u64 began, synced; int took, relaid; u64 used, hot; char *ask_code, *answer; } J = { -1 };      /* state: 1 is starting, 2 runs, 3 broke down */
static void js_do(const char *type, Node *n, const char *init, int x, int y, Key *k); static int key_now(Key k, int typed); static void press(Node *n); static void submit(Node *form, Node *by); static void focus(Node *n); static int typable(Node *n); static const char *value_of(Node *n);
/* did somebody just click or type? What scripts do on their own gets less */
static int by_hand(void) { return ticks_ms() - J.used < 5000; }
/* a script that has been at it for a while without a pause; Esc ends it, and with it all scripts of the page */
static int js_long(void) { return J.hot && !J.close && ticks_ms() - J.hot > 1500; }
static void js_halt(void) { if (js_long()) { J.close = 1; fib_wake(J.f); say(C_GW, "The scripts of this page were stopped"); } }
static int js_live(void) { return !J.close && J.p && J.p == V.p && !V.np && (J.state == 1 || J.state == 2); }

/* ---- the time: the PC's clock may show UTC or the time here; what web servers say settles it ---- */
static i64 skew; static int skewed, new_;
i64 clock_skew(void) { return skew; }
static i64 rtc_s(void) { Clock c = now(); int y = c.year, m = c.month ? c.month : 1; y -= m <= 2; { i64 era = y / 400; int yoe = (int)(y - era * 400), doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + (c.day ? c.day : 1) - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy; return (era * 146097 + doe - 719468) * 86400 + c.hour * 3600 + c.min * 60 + c.sec; } }
void clock_hint(i64 utc) { i64 d = utc - rtc_s(); if (d > -86400 && d < 86400) skew = (d + (d < 0 ? -450 : 450)) / 900 * 900, skewed = new_ = 1; }
long long js_wall_ms(void) { static u64 at; static i64 base; u64 t = ticks_ms(); if (!at || t - at > 60000) { base = rtc_s() * 1000 - (i64)t; at = t; } return base + (i64)t + skew * 1000; }
static int zone_of(i64 ms) {                                         /* minutes ahead of UTC: central Europe with a Norwegian keyboard, or by the clock */
    i64 s = ms / 1000, d = s / 86400; int y, m, day, lsun; if (!kbd_layout_no()) return skewed && skew ? (int)(-skew / 60) : 0; { i64 z = d + 719468, era = z / 146097; int doe = (int)(z - era * 146097), yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153; day = doy - (153 * mp + 2) / 5 + 1; m = mp < 10 ? mp + 3 : mp - 9; y = (int)(yoe + era * 400) + (m <= 2); (void)y; }
    if (m < 3 || m > 10) return 60; if (m > 3 && m < 10) return 120; lsun = day - (int)((d + 4) % 7); { int last = lsun; while (last + 7 <= 31) last += 7; { int past = day > last || (day == last && s % 86400 >= 3600); return (m == 3) == past ? 120 : 60; } }
}
/* What the servers said is kept, for Firefox talks to them without us and would otherwise start with the wrong time: that the PC's clock shows the time here, or how far it is off */
static const char CLOCKF[] = "/system/clock.cfg"; static int kept_, loaded_; static char said_[24];
int clock_known(void) { return skewed || kept_; }
void clock_tick(void) {                                                /* from getkey() */
    char v[24], *t; if (sys.installer) return;
    if (!loaded_) { loaded_ = 1; if ((t = read_file(CLOCKF, 0))) { if (cfg_get(t, "clock", v, sizeof v)) { strcpy(said_, v); kept_ = 1; if (!skewed) { if (!strcmp(v, "here")) { i64 u = rtc_s(); u -= zone_of(u * 1000) * 60; skew = -(i64)zone_of(u * 1000) * 60; } else skew = atoi(v); if (skew <= -86400 || skew >= 86400) skew = 0; klog("clock: from last time: %s, %d s\n", v, (int)skew); } } free(t); } }
    if (!new_) return; new_ = 0; { i64 u = rtc_s() + skew; if (kbd_layout_no() && skew == -(i64)zone_of(u * 1000) * 60) strcpy(v, "here"); else snprintf(v, sizeof v, "%d", (int)skew); }
    if (strcmp(v, said_)) { char l[40]; strcpy(said_, v); snprintf(l, sizeof l, "clock=%s\n", v); if (!sys.readonly) write_file(CLOCKF, l, strlen(l)); klog("clock: %s\n", l + 6); }
}
void js_random(void *b, int n) { random_bytes(b, n); }
void js_fatal(void) { asm(".byte 0x0f,0x0b"); for (;;); }                /* the fiber ends, as after any crash: js_broke() */

/* ---- what js.c needs ---- */
static void h_yield(void) { fib_yield(); } static int h_stop(Page *p) { return J.close; } static double h_ms(void) { return ticks_us() / 1000.; } static double h_wall(void) { return (double)js_wall_ms(); } static int h_zone(long long ms) { return zone_of(ms); } static void h_rnd(void *b, int n) { random_bytes(b, n); }
static void js_want(int what, int how, Node *a, Node *b, const char *s) { Want *w = calloc(1, sizeof *w), **p; int n = 0; for (p = &J.want; *p; p = &(*p)->next) n++; if (n > 200) { free(w); return; } w->what = what; w->how = how; w->a = a; w->b = b; w->s = s ? strdup(s) : 0; *p = w; }
static void h_log(int l, const char *s) { static const char *mark[] = { "", "warning: ", "error: ", "says: " }; char *b = malloc(strlen(s) + 20); sprintf(b, "%s%.900s", mark[l & 3], s); if (J.nlog == JLOG) free(J.log[0]), memmove(J.log, J.log + 1, sizeof J.log - sizeof *J.log), J.nlog--; J.log[J.nlog++] = b; if (l == 3) js_want(W_SAY, 0, 0, 0, s); }
static void host_part(const char *u, char *o, int n) { const char *h = strstr(u, "://"); int i = 0; h = h ? h + 3 : u; while (*h && *h != '/' && *h != '?' && *h != '#' && i < n - 1) o[i++] = tolower((u8)*h++); o[i] = 0; }
static void put_ask(HReq *q, int id, char *url) { Ask *a; if (J.nask == 300) { http_drop(q); return; } a = &J.ask[J.nask++]; a->q = q; a->id = id; a->url = url; }
static void h_http(Page *p, int id, const char *m, const char *u, const char *h, const char *b, int n, int fl) { char me[200]; host_part(p->url, me, 200); if (J.nask > 250) return; put_ask(http_ask(m, u, h, b, n, (fl & 1 && same_site(p->url, u) ? 0 : H_NOCOOKIE) | (fl & 2 ? H_STAY : 0) | (fl & 4 ? H_NEAR : 0) | (strnicmp(p->url, "http", 4) || !at_home(me) ? H_PUBLIC : 0)), id, 0); }
/* scripts and modules: like the other parts of a page */
static HReq *ask_script(Page *p, const char *url) {
    char ex[1200] = "", u[4100], a[200], b[200]; int fl = H_QUIET | H_KEEP | (V.reload ? H_RELOAD : 0); snprintf(u, sizeof u, "%s", url); if (!strnicmp(u, "http://", 7) && !strnicmp(p->url, "https://", 8)) { memmove(u + 5, u + 4, strlen(u + 4) + 1); u[4] = 's'; }
    if (strnicmp(u, "http", 4)) return 0; host_part(p->url, a, 200); host_part(u, b, 200); if (at_home(b) && !at_home(a) && strcmp(a, b)) return 0; if (same_site(p->url, u)) snprintf(ex, sizeof ex, "Referer: %.1000s\r\n", p->url); else if (!strnicmp(p->url, "http", 4)) { fl |= H_NOCOOKIE; snprintf(ex, sizeof ex, "Referer: %.*s://%s/\r\n", (int)(strstr(p->url, "://") - p->url), p->url, a); } return http_start(u, 0, ex[0] ? ex : 0, "*/*", fl);
}
static char *local_file(Page *p, const char *u, int *n) { size_t k; char *t; if (strncmp(u, "file://", 7) || strncmp(p->url, "file://", 7)) return 0; if ((t = read_file(u + 7, &k))) *n = (int)k; return t; }
static int mod_at(const char *u) { int i; for (i = 0; i < J.nask; i++) if (J.ask[i].id == -1 && !strcmp(J.ask[i].url, u)) return i; return -1; }
static void h_hint(Page *p, const char *u) { HReq *q; if (mod_at(u) >= 0 || J.nask > 250 || !(q = ask_script(p, u))) return; put_ask(q, -1, strdup(u)); }
static void ask_gone(int i) { if (J.ask[i].id == -1) free(J.ask[i].url); J.ask[i] = J.ask[--J.nask]; }
static char *h_load(Page *p, const char *u, int *n) {
    int i; HReq *q; char *t, ty[64]; if ((t = local_file(p, u, n))) return t; if (!strncmp(u, "data:", 5)) return (char *)data_url(u, n, ty, sizeof ty); if ((i = mod_at(u)) < 0) { h_hint(p, u); i = mod_at(u); if (i < 0) return 0; }
    q = J.ask[i].q; while (q->state != 2) { if (J.close) return 0; fib_sleep(ticks_ms() + 2); } i = mod_at(u); if (i >= 0) ask_gone(i); t = q->ok && q->r.status / 100 == 2 ? q->r.data : 0; if (t) { *n = (int)q->r.len; q->r.data = 0; V.bytes += *n; } http_drop(q); return t;
}
static void h_nav(Page *p, const char *u, int how) { js_want(W_NAV, how, 0, 0, u); } static void h_view(Page *p, float *o) { o[0] = V.sx / p->zoom; o[1] = V.sy / p->zoom; } static void h_scroll(Page *p, float x, float y) { V.hold = 0; V.glide = 0; if (!V.px || p != V.p) return; go_to((int)(y * p->zoom + .5f)); js_want(W_SCROLL, 0, 0, 0, 0); }
static char *h_cookie(Page *p, const char *s) { char *o; if (strnicmp(p->url, "http", 4)) return 0; if (s) { cookie_put(p->url, s, 1); return 0; } o = malloc(8192); o[0] = 0; cookie_list(p->url, o, 8192, 1); return o; }
/* localStorage: a file for each site in /system/storage */
static void store_name(Page *p, char *f, int n) { char h[200], *q; host_part(p->url, h, 200); for (q = h; *q; q++) if (!isalnum((u8)*q) && *q != '.' && *q != '-') *q = '_'; snprintf(f, n, "/system/storage/%s%s", !strnicmp(p->url, "https", 5) ? "" : strnicmp(p->url, "http", 4) ? "file_" : "http_", h); }
static char *h_store(Page *p, const char *s) { char f[300]; size_t n; if (sys.safemode) return 0; store_name(p, f, sizeof f); if (!s) return read_file(f, &n); if (sys.readonly) return 0; make_dir("/system/storage"); if (!strcmp(s, "[]")) remove_path(f); else write_file(f, s, strlen(s)); return 0; }
static void h_focus(Page *p, Node *n) { if (p == V.p) focus(n); } static void h_submit(Page *p, Node *f, Node *by) { js_want(W_SUBMIT, 0, f, by, 0); } static void h_press(Page *p, Node *n) { js_want(W_PRESS, 0, n, 0, 0); }
static char *h_source(int *n) { static const char *f[] = { "1-tree", "2-elements", "3-window" }; char *o = 0, q[80], *d; size_t l; int k = 0, i; for (i = 0; i < 3; i++) { snprintf(q, sizeof q, "/src/web/dom/%s.js", f[i]); if (!(d = read_file(q, &l))) { free(o); return 0; } o = realloc(o, k + l + 1); memcpy(o + k, d, l); k += (int)l; o[k] = 0; free(d); } *n = k; return o; }

/* ---- the fiber ---- */
static void js_do(const char *type, Node *n, const char *init, int x, int y, Key *k) {
    Ev *e, **q; int c = 0; if (!js_live()) return; if (!strcmp(type, "click") || !strcmp(type, "key") || !strcmp(type, "picked")) J.used = ticks_ms(); for (q = &J.ev; *q; q = &(*q)->next) { c++; if (!strcmp(type, "over") && !strcmp((*q)->type, "over")) { (*q)->n = n; free((*q)->init); (*q)->init = init ? strdup(init) : 0; return; } } if (c > 300) return;
    e = calloc(1, sizeof *e); snprintf(e->type, sizeof e->type, "%s", type); e->n = n; e->init = init ? strdup(init) : 0; e->x = x; e->y = y; if (k) e->k = *k, e->key = 1; *q = e; fib_wake(J.f);
}
static void one_event(Page *p, Ev *e) {
    int stop; J.x = e->x; J.y = e->y; if (!strcmp(e->type, "moved") || !e->n || e->n->type) { stop = js_event(p, e->type, e->n, e->init); if (e->key && !stop && p == V.p) { Node *n = p->focus; char *was = n && typable(n) ? strdup(value_of(n)) : 0; key_now(e->k, 1); if (was && n == p->focus && strcmp(was, value_of(n))) { char b[40] = "", c[8]; int m = 0, u = e->k.ch; if (u >= 32 && u < 0x10000) { if (u < 0x80) c[m++] = u; else if (u < 0x800) c[m++] = 0xC0 | u >> 6, c[m++] = 0x80 | (u & 63); else c[m++] = 0xE0 | u >> 12, c[m++] = 0x80 | (u >> 6 & 63), c[m++] = 0x80 | (u & 63); c[m] = 0; sprintf(b, "{\"data\":\"%s%s\"}", u == '"' || u == '\\' ? "\\" : "", c); } js_event(p, "typed", n, b[0] ? b : 0); } free(was); } } free(e->init); free(e);
}
static int all_there(Page *p) { int i; if (job_running() || V.todo || V.dec) return 0; for (i = 0; i < p->nsheet; i++) if (p->sheet[i].state < 2) return 0; return 1; }
static void js_main(void *a) {
    Page *p = a; Ev *e; int i, did; u64 t; if (!js_open(p)) { J.state = 3; h_log(2, js_error(p)[0] ? js_error(p) : "the files in /src/web/dom are missing"); return; } J.state = 2;
    while (!J.close) {
        t = ticks_ms(); did = 0; while ((e = J.ev) && !J.close) { J.ev = e->next; one_event(p, e); did = 1; if (ticks_ms() - t > 12) break; }
        if (J.ask_code) { char *o = malloc(4000), *s = J.ask_code; J.ask_code = 0; js_run(p, s, o, 4000); free(s); J.answer = o; did = 1; }
        for (i = 0; i < J.nask && !J.close; i++) if (J.ask[i].id > 0 && J.ask[i].q->state == 2) { Ask k = J.ask[i]; HReq *q = k.q; ask_gone(i); V.bytes += q->r.len; js_http(p, k.id, q->ok ? q->r.status : 0, q->head, q->r.data, (int)q->r.len, q->r.url); if (!q->ok && q->r.error[0]) { char b[1400]; snprintf(b, sizeof b, "%s: %s", q->url, q->r.error); h_log(1, b); } http_drop(q); did = 1; break; }
        while (!J.close && ticks_ms() - t < 12 && js_step(p, all_there(p))) did = 1; if (J.close) break;
        if (did) { fib_yield(); continue; }
        { double w = js_wait(p); u64 n = ticks_ms(); if (w > 100) w = 100; if (w < 1) w = 1; if (!on_top() && w < 100) w = 100; fib_sleep(n + (u64)w); }
    }
}
static void js_broke(void *a) { J.state = 3; J.f = 0; h_log(2, "the scripts of this page made the engine crash and were stopped"); }
static void js_clear(void) { Ev *e; Want *w; while ((e = J.ev)) { J.ev = e->next; free(e->init); free(e); } while ((w = J.want)) { J.want = w->next; free(w->s); free(w); } while (J.nask) { HReq *q = J.ask[J.nask - 1].q; ask_gone(J.nask - 1); http_drop(q); } }
/* the page goes: its scripts end where they are. Everything they had was in places that js_close() gives back */
static void js_end(Page *p) { if (!p || J.p != p) return; J.close = 1; if (J.f) fib_kill(J.f); J.f = 0; js_clear(); js_close(p); J.p = 0; J.state = 0; }
static void js_begin(Page *p) {
    static int once; if (J.p) js_end(J.p); while (J.nlog) free(J.log[--J.nlog]); if (!p->js) return; if (!once) { once = 1; jshost.yield = h_yield; jshost.stop = h_stop; jshost.http = h_http; jshost.load = h_load; jshost.hint = h_hint; jshost.navigate = h_nav; jshost.log = h_log; jshost.view = h_view; jshost.scroll = h_scroll; jshost.cookie = h_cookie; jshost.store = h_store; jshost.focus = h_focus; jshost.submit = h_submit; jshost.press = h_press; jshost.ms = h_ms; jshost.wall = h_wall; jshost.zone = h_zone; jshost.rnd = h_rnd; jshost.source = h_source; }
    { Node *n; for (n = p->doc; n; n = next_node(n, p->doc)) if (n->type == N_ELEM && n->tag == T_script) break; if (!n) for (n = p->doc; n; n = next_node(n, p->doc)) { int i; for (i = 0; n->type == N_ELEM && i < n->nattr; i++) if (!strncmp(atom_name(n->attr[i].name), "on", 2)) break; if (n->type == N_ELEM && i < n->nattr) break; } if (!n) return; }      /* nothing to run */
    J.p = p; J.close = 0; J.state = 1; J.began = ticks_ms(); J.relaid = p->relaid; J.took = 0; J.synced = J.hot = 0; J.told = 0; J.f = fib_go_big(js_main, p, 4 << 20); if (!J.f) { J.state = 0; J.p = 0; return; } fib_dead(J.f, js_broke);
}
int js_switch(int on) {                                              /* on: 1, 0; -1: tells */
    size_t n; char *t; if (J.on < 0) { t = sys.safemode ? 0 : read_file("/system/nojs", &n); J.on = !t; free(t); } if (on >= 0 && on != J.on) { J.on = on; if (!sys.readonly) { if (on) remove_path("/system/nojs"); else write_file("/system/nojs", "JavaScript is off\n", 18); } } return J.on;
}
/* from page_tick(): fetch what the scripts need, do what they want, show what they changed. 1: draw everything */
static int js_turn(u64 t) {
    Script *s; Want *w; Page *p = V.p; int i, show = 0; if (!J.p || J.p != p || V.np || J.close) return 0;
    if (js_busy(p)) { if (!J.hot) J.hot = t; if (js_long() && !J.told) { J.told = 1; say(C_GW, "A script of this page keeps working. Esc stops it"); redraw(); } } else J.hot = 0, J.told = 0;
    while (p->J && J.nask < 280 && (s = js_next(p))) { char *u = s->url, *d; int n = 0; HReq *q; if ((d = local_file(p, u, &n))) { js_script(p, u, d, n); free(d); fib_wake(J.f); } else if ((q = ask_script(p, u))) put_ask(q, 0, u), V.asked++; else js_script(p, u, 0, 0); }
    for (i = 0; i < J.nask; ) { Ask *a = &J.ask[i]; HReq *q = a->q; if (q->state == 2 && a->id >= 0) fib_wake(J.f); if (q->state == 2 && !a->id) { int n = (int)q->r.len; V.came++; V.bytes += n; if (q->ok && q->r.status / 100 == 2) { q->r.data = to_utf8(q->r.data, &n, q->r.type); js_script(p, a->url, q->r.data, n); } else js_script(p, a->url, 0, 0); ask_gone(i); http_drop(q); } else i++; }
    while ((w = J.want)) {
        J.want = w->next;
        if (w->what == W_SAY) say(C_GW, "The page says: %.150s", w->s); else if (w->what == W_SCROLL) show |= 2; else if (w->what == W_PRESS) { if (p->dirty) js_sync(p); V.alone = !by_hand(); press(w->a); if (w->a->tag == T_input || w->a->tag == T_textarea) caret_to(w->a, J.x, J.y); } else if (w->what == W_SUBMIT) V.alone = !by_hand(), submit(w->a, w->b);
        else if (w->how == 0 || w->how == 1) { char *u = strdup(w->s); if (!strnicmp(u, "http", 4) || !strncmp(u, "file://", 7)) { if (!strncmp(u, "file://", 7) && strncmp(p->url, "file://", 7)) say(C_BAD, "The page tried to open a file of this PC"); else if (++V.hops > 20 && t - J.began < 3000) say(C_BAD, "The page keeps sending us on"); else { V.reload = 0; if (w->how == 1 && V.npast) free(V.past[V.ipast].url), V.past[V.ipast].url = strdup(u); V.alone = !by_hand(); navigate(u, 0, w->how == 0, 0); } } else say(C_GW, "The page wants to open %.80s", u); free(u); }
        else if (w->how == 2) { if (++V.hops < 5) page_move(0); } else if (w->how == 3) { int d = atoi(w->s); if (d) { if (strncmp(page_past(d), "about:", 6)) page_move(d); } }
        else { char *h; if (w->how == 4 || w->how == 6) { int doc = V.npast ? V.past[V.ipast].doc : 0; push_past(); enter_new(w->s); V.past[V.ipast].doc = doc; } else if (V.npast) free(V.past[V.ipast].url), V.past[V.ipast].url = strdup(w->s); snprintf(V.url, sizeof V.url, "%s", w->s); if (w->how > 5 && (h = strchr(w->s, '#'))) { if (p->dirty) js_sync(p); find_place(p, h + 1); show |= 2; } redraw(); }
        free(w->s); free(w); if (V.p != p || J.p != p || V.np || V.main) break;
    }
    if (V.p != p || J.p != p) return show;
    if (p->dirty && !js_busy(p) && p->J && !Z.px) { int gap = J.took * 3; if (gap < 14) gap = 14; if (gap > 700) gap = 700; if ((i64)(t - V.scrolled) < 150 && gap < 200) gap = 200; if ((i64)(t - J.synced) >= gap) { js_sync(p); J.synced = ticks_ms(); J.took = (int)(J.synced - t); } }
    if (p->relaid != J.relaid) { J.relaid = p->relaid; if (V.menu) { Node *n; for (n = V.menu; n->parent; n = n->parent); if (n != p->doc) menu_close(); } show |= 1; } return show;
}
static void js_over(int x, int y) {                                  /* the arrow moved over the page */
    static const char *w[] = { "mouseover", "mouseenter", "mouseout", "mouseleave", "mousemove", "pointermove", "pointerover", "pointerenter", "pointerleave", "pointerout" }; int i; Node *n = 0; char b[80]; if (!js_live() || J.state != 2) return; for (i = 0; i < 10 && !js_wants(V.p, w[i]); i++); if (i == 10) return;
    if (x >= 0 && y >= 0 && x < V.w && y < V.h) box_at(V.p, (x + V.sx) / V.zoom, (y + V.sy) / V.zoom, &n); while (n && n->type != N_ELEM) n = n->parent; sprintf(b, "{\"clientX\":%d,\"clientY\":%d}", (int)(x / V.zoom), (int)(y / V.zoom)); js_do("over", n, b, 0, 0, 0);
}
static void js_picture(Image *im) { Node *l[50]; int k; if (!js_live() || J.state != 2 || (!js_wants(V.p, "load") && !js_wants(V.p, "error"))) return; k = js_images(V.p, im, l, 50); while (k--) js_do(im->state == 2 ? "load" : "error", l[k], 0, 0, 0, 0); }
/* js ...: in the terminal, for the page in the WEB tab */
int lang_js(int c, char **v), lang_of(const char *p);
int c_js(int c, char **v) {
    if (c > 1 && lang_of(v[1]) == 1 && exists(v[1]) == 1) return lang_js(c, v);      /* a file: a program, not a page's script */
    int i, l = 0; char b[2000] = "", *o; if (c < 2) { printf("JavaScript is %s. js on, js off, js log, or js <code> for the page in the WEB tab\n", js_switch(-1) ? "on" : "off"); return 0; }
    if (c == 2 && (!strcmp(v[1], "on") || !strcmp(v[1], "off"))) { js_switch(v[1][1] == 'n'); printf("JavaScript is %s, from the next page on\n", v[1]); return 0; }
    if (c == 2 && !strcmp(v[1], "log")) { for (i = 0; i < J.nlog; i++) printf("%s\n", J.log[i]); if (!J.nlog) printf("nothing\n"); return 0; }
    if (!js_live() || J.state != 2 || js_busy(V.p)) { printf("there is no page with scripts in the WEB tab, or they are at work (%d %d %d)\n", J.state, J.p != 0, V.p && V.p->js); return 1; }
    for (i = 1; i < c; i++) l += snprintf(b + l, sizeof b - l, "%s%s", i > 1 ? " " : "", v[i]); J.ask_code = strdup(b); J.answer = 0; { u64 t = ticks_ms(); fib_wake(J.f); while (!J.answer && ticks_ms() - t < 5000 && J.state == 2) { net_tick(); net_poll(); fib_run(); http_go(); check_break(); BS->Stall(200); } } o = J.answer; J.answer = 0; printf("%s\n", o ? o : "no answer"); free(o); return 0;
}
