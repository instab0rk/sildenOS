/* The module "silden" for Python, JavaScript and Lua: one table, and every language has all of it. One more function is one more line in lang_api[].
 * Colors are the names of the theme ("text", "accent" ...); in a picture (canvas) they are numbers such as 0xffb000. */
#include "lang.h"
#include "../vendor/js/dtoa.h"
char lang_error[200];
#define min(a, b) ((a) < (b) ? (a) : (b))
#define max(a, b) ((a) > (b) ? (a) : (b))
#define N(i, d) ((i) < n && (a[i].t == V_NUM || a[i].t == V_BOOL) ? a[i].n : (double)(d))
#define I(i, d) ((int)N(i, d))
#define S(i, d) ((i) < n && a[i].t == V_STR ? a[i].s : (d))
static void num(Val *r, double x) { r->t = V_NUM; r->n = x; }
static void yes(Val *r, int b) { r->t = V_BOOL; r->n = b != 0; }
static void own(Val *r, char *s, size_t len) { r->t = V_STR; r->s = r->own = s; r->len = len; }      /* s from malloc */
static void str(Val *r, const char *s) { own(r, strdup(s), strlen(s)); }
static Val *list(Val *r, int n) { r->t = V_LIST; r->len = n; r->l = calloc(n + 1, sizeof *r->l); return r->l; }
static void nums(Val *r, int n, const int *v) { Val *l = list(r, n); int i; for (i = 0; i < n; i++) num(&l[i], v[i]); }
void val_free(Val *v) { size_t i; if (v->t == V_LIST && v->l) { for (i = 0; i < v->len; i++) val_free(&v->l[i]); free(v->l); } free(v->own); memset(v, 0, sizeof *v); }
static void fail(const char *f, ...) { va_list ap; va_start(ap, f); vsnprintf(lang_error, sizeof lang_error, f, ap); va_end(ap); }

/* ---- the screen ---- */
static const char *const cname[] = { "background", "window", "text", "dim", "lines", "light", "accent", "second", "good", "faint", "bad", "bright", "chosen" };
static int color(Val *a, int n, int i, int d) {
    int k; if (i >= n || a[i].t == V_NIL) return d; if (a[i].t == V_NUM) return a[i].n >= 0 && a[i].n < C_COUNT ? (int)a[i].n : d;
    for (k = 0; k < C_COUNT && a[i].t == V_STR; k++) if (!strcmp(cname[k], a[i].s)) return k; fail("there is no color \"%.30s\": background, window, text, dim, lines, light, accent, second, good, faint, bad, bright, chosen", a[i].t == V_STR ? a[i].s : "?"); return d;
}
static int first_char(const char *s, int d) { int utf8_next(const char **); return s && *s ? utf8_next(&s) : d; }
static void f_size(Val *a, int n, Val *r) { int v[2]; v[0] = sys.cols; v[1] = sys.rows; nums(r, 2, v); }
static void f_clear(Val *a, int n, Val *r) { fill(rect(0, 0, sys.cols, sys.rows), ' ', C_TEXT, color(a, n, 0, C_BACK)); }
static void f_text(Val *a, int n, Val *r) { num(r, text(I(0, 0), I(1, 0), color(a, n, 3, C_TEXT), color(a, n, 4, C_BACK), "%s", S(2, ""))); }
static void f_fill(Val *a, int n, Val *r) { fill(rect(I(0, 0), I(1, 0), I(2, 1), I(3, 1)), first_char(S(4, " "), ' '), color(a, n, 5, C_TEXT), color(a, n, 6, C_BACK)); }
static void f_box(Val *a, int n, Val *r) { const char *t = S(4, ""); box(rect(I(0, 0), I(1, 0), I(2, 2), I(3, 2)), color(a, n, 5, C_LINE), C_BACK, *t ? t : 0); }
static void f_show(Val *a, int n, Val *r) { flush(); }

/* a picture of w x h dots, made as large as it fits in the middle of the screen */
static u32 *pic, *big; static int pw, ph, ps;
static void f_canvas(Val *a, int n, Val *r) { int w = I(0, 320), h = I(1, 200); if (w < 1 || h < 1 || w > sys.xres || h > sys.yres) { fail("a canvas can be 1 x 1 to %d x %d", sys.xres, sys.yres); return; } pw = w; ph = h; ps = min(sys.xres / w, sys.yres / h); pic = lang_alloc(0, (size_t)w * h * 4); big = lang_alloc(0, (size_t)w * ps * 4 * h * ps); if (!pic || !big) { pic = 0; fail("not enough memory"); return; } memset(pic, 0, (size_t)w * h * 4); num(r, ps); }
static int have(void) { if (!pic) fail("canvas(width, height) comes first"); return pic != 0; }
static void f_dot(Val *a, int n, Val *r) { int x = I(0, 0), y = I(1, 0); if (have() && x >= 0 && y >= 0 && x < pw && y < ph) pic[y * pw + x] = (u32)N(2, 0xffffff); }
static void area(int x, int y, int w, int h, u32 c) { int i; if (x < 0) w += x, x = 0; if (y < 0) h += y, y = 0; if (x + w > pw) w = pw - x; if (y + h > ph) h = ph - y; for (; h > 0; h--, y++) for (i = 0; i < w; i++) pic[y * pw + x + i] = c; }
static void f_area(Val *a, int n, Val *r) { if (have()) area(I(0, 0), I(1, 0), I(2, 1), I(3, 1), (u32)N(4, 0xffffff)); }
static void f_line(Val *a, int n, Val *r) {
    int x = I(0, 0), y = I(1, 0), x1 = I(2, 0), y1 = I(3, 0), dx = abs(x1 - x), dy = -abs(y1 - y), sx = x < x1 ? 1 : -1, sy = y < y1 ? 1 : -1, e = dx + dy, k = 0; u32 c = (u32)N(4, 0xffffff); if (!have()) return;
    for (; k < 100000; k++) { int e2 = 2 * e; if (x >= 0 && y >= 0 && x < pw && y < ph) pic[y * pw + x] = c; if (x == x1 && y == y1) break; if (e2 >= dy) e += dy, x += sx; if (e2 <= dx) e += dx, y += sy; }
}
static void f_paint(Val *a, int n, Val *r) {
    int x, y, k, w = pw * ps; if (!have()) return;
    for (y = 0; y < ph; y++) { u32 *o = big + (size_t)y * ps * w, *p = o; for (x = 0; x < pw; x++) { u32 c = pic[y * pw + x]; for (k = 0; k < ps; k++) *p++ = c; } for (k = 1; k < ps; k++) memcpy(o + (size_t)k * w, o, w * 4); }
    blit((sys.xres - w) / 2, (sys.yres - ph * ps) / 2, w, ph * ps, big);
}

/* ---- keys, the mouse, time ---- */
static void f_key(Val *a, int n, Val *r) {
    static const char *const nm[] = { "", "up", "down", "right", "left", "home", "end", "insert", "delete", "pageup", "pagedown" }; char o[40]; int l = 0; Key k = getkey(n ? I(0, 0) : -1); o[0] = 0;
    if (lang_stop() || (!k.ch && !k.key)) { str(r, ""); return; }
    if (k.logo) l += sprintf(o + l, "start+"); if (k.ctrl) l += sprintf(o + l, "ctrl+"); if (k.alt) l += sprintf(o + l, "alt+"); if (k.shift && (k.key || k.ch < 33)) l += sprintf(o + l, "shift+");
    if (k.key > 0 && k.key <= K_PGDN) strcpy(o + l, nm[k.key]); else if (k.key >= K_F1 && k.key <= K_F12) sprintf(o + l, "f%d", k.key - K_F1 + 1);
    else if (k.key) strcpy(o + l, k.key == K_ESC ? "escape" : k.key == K_CLICK ? "click" : k.key == K_DCLICK ? "doubleclick" : k.key == K_RCLICK ? "rightclick" : k.key == K_WHEELUP ? "wheelup" : k.key == K_WHEELDOWN ? "wheeldown" : k.key == K_DRAG ? "drag" : k.key == K_DROP ? "drop" : k.key == K_PASTE ? "paste" : "other");
    else if (k.ch == '\n') strcpy(o + l, "enter"); else if (k.ch == 8) strcpy(o + l, "backspace"); else if (k.ch == 9) strcpy(o + l, "tab"); else if (k.ch == ' ') strcpy(o + l, "space");
    else if (k.ch < 0x80) sprintf(o + l, "%c", k.ch); else if (k.ch < 0x800) sprintf(o + l, "%c%c", 0xC0 | k.ch >> 6, 0x80 | k.ch & 63); else sprintf(o + l, "%c%c%c", 0xE0 | k.ch >> 12, 0x80 | k.ch >> 6 & 63, 0x80 | k.ch & 63);
    str(r, o);
}
static void f_mouse(Val *a, int n, Val *r) { int v[2]; v[0] = sys.mx; v[1] = sys.my; nums(r, 2, v); }
static void f_ticks(Val *a, int n, Val *r) { num(r, (double)ticks_ms()); }
static void f_sleep(Val *a, int n, Val *r) { double ms = N(0, 0); u64 t = ticks_ms() + (ms > 0 ? (u64)ms : 0); while (ticks_ms() < t && !lang_stop()) { u64 left = t - ticks_ms(); sleep_ms(left > 20 ? 20 : (int)left); } }
static void f_now(Val *a, int n, Val *r) { Clock c = now(); int v[6]; v[0] = c.year; v[1] = c.month; v[2] = c.day; v[3] = c.hour; v[4] = c.min; v[5] = c.sec; nums(r, 6, v); }

static void f_ask(Val *a, int n, Val *r) { char *l = read_line(S(0, "")); str(r, l ? l : ""); }
static void f_print(Val *a, int n, Val *r) { if (n && a[0].t == V_STR) con_write(a[0].s, (int)a[0].len); }

/* ---- the system ---- */
static void f_run(Val *a, int n, Val *r) { num(r, run_command(S(0, ""))); }
static void f_output(Val *a, int n, Val *r) { char *b = 0, *p, *q; size_t len = 0; capture(0, 0); run_command(S(0, "")); capture(&b, &len); if (!b) { str(r, ""); return; } for (p = q = b; *p; p++) if (*p == 1 && p[1]) p++; else *q++ = *p; *q = 0; own(r, b, q - b); }      /* without the colours */
static void f_status(Val *a, int n, Val *r) { set_status(color(a, n, 1, C_TEXT), "%s", S(0, "")); }
static void f_notify(Val *a, int n, Val *r) { notify(C_TEXT, "", S(0, "sildenOS"), "%s", S(1, "")); }
void audio_beep(int hz, int ms); static void f_beep(Val *a, int n, Val *r) { audio_beep(I(0, 880), I(1, 100)); }
static void f_clipboard(Val *a, int n, Val *r) { if (n && a[0].t == V_STR) set_clipboard(a[0].s); str(r, clipboard()); }
static void f_battery(Val *a, int n, Val *r) { int f, m, p = battery(&f, &m); if (p >= 0) num(r, p); }
static void f_temperature(Val *a, int n, Val *r) { int f, t = temperature(&f); if (t >= 0) num(r, t); }
static void f_load(Val *a, int n, Val *r) { num(r, cpu_usage()); }
static void f_memory(Val *a, int n, Val *r) { int v[2]; v[0] = (int)(mem_used() >> 20); v[1] = (int)(sys.mem_total >> 20); nums(r, 2, v); }
static void f_theme(Val *a, int n, Val *r) { if (n && a[0].t == V_STR) { int c = color(a, n, 0, -1); if (c >= 0) num(r, theme_rgb(c)); } else str(r, sys.theme); }
static void f_open(Val *a, int n, Val *r) { open_path(S(0, "")); }
static void f_version(Val *a, int n, Val *r) { str(r, OS_VERSION); }

/* ---- files and the web ---- */
static void f_read(Val *a, int n, Val *r) { size_t len; char *b = exists(S(0, "")) == 1 ? read_file(S(0, ""), &len) : 0; if (b) own(r, b, len); }
static void f_write(Val *a, int n, Val *r) { yes(r, n > 1 && a[1].t == V_STR && write_file(S(0, ""), a[1].s, a[1].len)); }
static void f_files(Val *a, int n, Val *r) { Entry *e; int i, k = list_dir(S(0, "."), &e); Val *l; if (k < 0) return; l = list(r, k); for (i = 0; i < k; i++) { char b[140]; snprintf(b, sizeof b, "%s%s", e[i].name, e[i].dir ? "/" : ""); str(&l[i], b); } free(e); }
static void f_exists(Val *a, int n, Val *r) { num(r, exists(S(0, ""))); }
static void f_remove(Val *a, int n, Val *r) { char p[512]; int i, depth = 0; abs_path(p, S(0, "")); for (i = 0; p[i]; i++) depth += p[i] == '/'; if (depth < 2 || !strnicmp(p, "/system", 7) || !strnicmp(p, "/efi", 4)) { fail("%.80s is needed by the system", p); return; } yes(r, remove_path(p)); }
static void f_folder(Val *a, int n, Val *r) { yes(r, exists(S(0, "")) == 2 || make_dir(S(0, ""))); }
static void f_copy(Val *a, int n, Val *r) { yes(r, copy_path(S(0, ""), S(1, ""))); }
static void f_here(Val *a, int n, Val *r) { if (n && a[0].t == V_STR) { char c[540]; snprintf(c, sizeof c, "cd \"%s\"", a[0].s); run_command(c); } str(r, sys.cwd); }
static void f_get(Val *a, int n, Val *r) { static Http h; memset(&h, 0, sizeof h); if (!http_fetch(S(0, ""), S(1, 0), &h)) { fail("%.100s: %.80s", S(0, ""), h.error[0] ? h.error : net_error()); http_free(&h); return; } if (h.status >= 400) fail("%.100s answers %d", S(0, ""), h.status); else { own(r, h.data, h.len); if (!h.data) str(r, ""); h.data = 0; } http_free(&h); }

const Api lang_api[] = {
    { "size", "", "columns and rows of the screen", f_size, 1 }, { "clear", "[color]", "an empty screen", f_clear }, { "text", "x, y, text, [color], [behind]", "writes there; gives the column after it", f_text },
    { "fill", "x, y, w, h, [character], [color], [behind]", "fills a part of the screen", f_fill }, { "box", "x, y, w, h, [title], [color]", "a frame", f_box }, { "show", "", "shows what was drawn since the last time", f_show },
    { "canvas", "w, h", "starts a picture of dots, as large as it fits; gives how many pixels a dot is wide", f_canvas }, { "dot", "x, y, color", "one dot of it, such as 0xffb000", f_dot }, { "area", "x, y, w, h, color", "a filled part of it", f_area }, { "line", "x, y, x2, y2, color", "a line in it", f_line }, { "paint", "", "shows the picture", f_paint },
    { "key", "[ms]", "waits for a key, or so long at most: \"a\", \"up\", \"enter\", \"ctrl+s\", \"click\" ... or \"\"", f_key }, { "mouse", "", "the column and row of the pointer", f_mouse, 1 },
    { "ask", "[question]", "lets a line be typed and gives it", f_ask }, { "print", "text", "writes in the terminal, without a new line", f_print },
    { "ticks", "", "milliseconds since the start", f_ticks }, { "sleep", "ms", "waits", f_sleep }, { "now", "", "year, month, day, hour, minute, second", f_now, 1 },
    { "run", "command", "does a command of the terminal; 0 when it went well", f_run }, { "output", "command", "the same, and gives what it wrote", f_output },
    { "status", "text, [color]", "the line at the bottom", f_status }, { "notify", "title, text", "a message in the corner", f_notify }, { "beep", "[hertz], [ms]", "a tone", f_beep }, { "clipboard", "[text]", "what is on it; with a text: puts that there", f_clipboard },
    { "battery", "", "percent, or nothing without a battery", f_battery }, { "temperature", "", "of the processor", f_temperature }, { "load", "", "of the processor, in percent", f_load }, { "memory", "", "used and all, in MB", f_memory, 1 },
    { "theme", "[color]", "its name; with the name of a color: its number", f_theme }, { "open", "path", "opens a file with what fits it", f_open }, { "version", "", "of sildenOS", f_version },
    { "read", "path", "a file as text, or nothing", f_read }, { "write", "path, text", "true when it worked", f_write }, { "files", "[folder]", "the names in it; folders end with /", f_files }, { "exists", "path", "0 no, 1 a file, 2 a folder", f_exists },
    { "remove", "path", "a file or folder, for good", f_remove }, { "folder", "path", "makes one", f_folder }, { "copy", "from, to", "a file or folder", f_copy }, { "here", "[folder]", "the folder that names without / belong to; with a folder: goes there", f_here },
    { "get", "address, [form]", "a page or file from the web", f_get }, { 0, 0, 0, 0 } };
int lang_find(const char *name, size_t len) { int i; for (i = 0; lang_api[i].name; i++) if (strlen(lang_api[i].name) == len && !memcmp(lang_api[i].name, name, len)) return i; return -1; }

int lang_need(int k) { const char *p = lang_api[k].args; int n = 0; if (!*p || *p == '[') return 0; for (n = 1; *p && *p != '['; p++) if (*p == ',' && p[2] != '[') n++; return n; }

/* ---- memory ---- */
typedef struct Mem { struct Mem *next, *prev; size_t n; size_t pad; } Mem; static Mem all_ = { &all_, &all_, 0, 0 };
size_t lang_size(void *p) { return p ? ((Mem *)p)[-1].n : 0; }
void *lang_alloc(void *p, size_t n) {
    Mem *m = p ? (Mem *)p - 1 : 0, *a, *b; if (m) { a = m->prev; b = m->next; a->next = b; b->prev = a; if (!n) { free(m); return 0; } } else if (!n) return 0; else a = all_.prev, b = &all_;
    { Mem *w = realloc(m, n + sizeof *m); if (!w) { if (m) a->next = b->prev = m; return 0; } w->n = n; w->prev = a; w->next = b; a->next = b->prev = w; return w + 1; }
}
void *lang_level(void) { return lang_alloc(0, 1); }
void lang_end(void *level) { while (all_.prev != &all_) { void *p = all_.prev + 1; lang_alloc(p, 0); if (p == level) break; } }

char *lang_lib(const char *name) { char p[200], *b, *t; size_t n; snprintf(p, sizeof p, "/system/snap/%s/src/lang/%s", sys.snapshot, name); if (!(b = read_file(p, &n))) { snprintf(p, sizeof p, "/src/lang/%s", name); if (!(b = read_file(p, &n))) return 0; } t = lang_alloc(0, n + 1); memcpy(t, b, n); t[n] = 0; free(b); return t; }

/* ---- errors ---- */
void lang_failed(const char *path, const char *t) {
    const char *p, *q; int n; if (!cc_errline && path && (p = strstr(t, path)) && p[n = (int)strlen(path)] == ':' && isdigit((u8)p[n + 1])) { cc_errline = atoi(p + n + 1); snprintf(cc_errfile, sizeof cc_errfile, "%s", path); for (q = p + n + 1; isdigit((u8)*q) || *q == ':' || *q == ' '; q++); if (!cc_errmsg[0]) snprintf(cc_errmsg, sizeof cc_errmsg, "%.*s", (int)(strchr(q, '\n') ? strchr(q, '\n') - q : strlen(q)), q); }
    n = (int)strlen(t); while (n && t[n - 1] == '\n') n--; printf(T_BAD "%.*s" T_TEXT "\n", n, t);
}
int lang_whole(const char *s) {
    int d = 0; for (; *s; s++) { if (*s == '"' || *s == '\'' || *s == '`') { char q = *s++; while (*s && *s != q) { if (*s == '\\' && s[1]) s++; if (*s == '\n' && q != '`') break; s++; } if (!*s) return q != '`'; } else if (*s == '/' && s[1] == '/') { while (s[1] && s[1] != '\n') s++; } else if (*s == '/' && s[1] == '*') { const char *e = strstr(s + 2, "*/"); if (!e) return 0; s = e + 1; } else if (strchr("([{", *s)) d++; else if (strchr(")]}", *s)) d--; } return d <= 0;
}

/* ---- numbers as text ---- */
static const char *digits_(double d, int n, int flags, char *t) { static JSDTOATempMem m; js_dtoa(t, d, 10, n, flags | JS_DTOA_MINUS_ZERO, &m); return t; }
static void expo(char *t, int keep, int alt) {      /* 1.5e+7 -> 1.500000e+07 */
    char *e = strchr(t, 'e'), m[140]; int x = 0, k, p; if (e) x = atoi(e[1] == '+' ? e + 2 : e + 1), *e = 0; strcpy(m, t); p = strchr(m, '.') ? (int)strlen(strchr(m, '.') + 1) : 0; if (keep > 0 && !strchr(m, '.')) strcat(m, "."); for (k = p; k < keep; k++) strcat(m, "0"); if (alt && !strchr(m, '.')) strcat(m, "."); sprintf(t, "%se%c%02d", m, x < 0 ? '-' : '+', x < 0 ? -x : x);
}
int lang_num(char *b, size_t n, const char *f, double d) {      /* one %..e, f or g */
    char t[520], o[600], c; int left = 0, zero = 0, plus = 0, blank = 0, alt = 0, w = 0, p = -1, l, sign, k; union { double d; u64 u; } v; char *s = t;
    for (f++;; f++) { if (*f == '-') left = 1; else if (*f == '0') zero = 1; else if (*f == '+') plus = 1; else if (*f == ' ') blank = 1; else if (*f == '#') alt = 1; else break; } while (isdigit((u8)*f)) w = w * 10 + *f++ - '0'; if (*f == '.') for (p = 0, f++; isdigit((u8)*f); f++) p = p * 10 + *f - '0'; while (*f == 'l' || *f == 'L') f++; c = *f; if (p < 0) p = 6; if (p > 100) p = 100; if (w > 500) w = 500;
    v.d = d; sign = (int)(v.u >> 63); v.u &= ~0ULL >> 1; d = v.d;
    if (d != d) strcpy(t, "nan"), zero = 0; else if (d > 1.7976931348623157e308) strcpy(t, "inf"), zero = 0;
    else if ((c | 32) == 'f') { digits_(d, p, JS_DTOA_FORMAT_FRAC | JS_DTOA_EXP_DISABLED, t); if (alt && !p) strcat(t, "."); }
    else if ((c | 32) == 'e') digits_(d, p + 1, JS_DTOA_FORMAT_FIXED | JS_DTOA_EXP_ENABLED, t), expo(t, p, alt);
    else { int x = 0; char *e; if (!p) p = 1; if (d != 0) { digits_(d, p, JS_DTOA_FORMAT_FIXED | JS_DTOA_EXP_ENABLED, t); if ((e = strchr(t, 'e'))) x = atoi(e[1] == '+' ? e + 2 : e + 1); } if (x < -4 || x >= p) { digits_(d, p, JS_DTOA_FORMAT_FIXED | JS_DTOA_EXP_ENABLED, t); e = strchr(t, 'e'); if (e && !alt && strchr(t, '.')) { char *z = e, x2[12]; strcpy(x2, e); while (z[-1] == '0') z--; if (z[-1] == '.') z--; strcpy(z, x2); } expo(t, 0, alt); } else { digits_(d, max(0, p - 1 - x), JS_DTOA_FORMAT_FRAC | JS_DTOA_EXP_DISABLED, t); if (!alt && strchr(t, '.')) { e = t + strlen(t); while (e[-1] == '0') e--; if (e[-1] == '.') e--; *e = 0; } } }
    if (c < 'a') for (s = t; *s; s++) *s = toupper(*s); l = (int)strlen(t) + (sign || plus || blank); k = 0; if (!left && !zero) while (k < w - l) o[k++] = ' '; if (sign || plus || blank) o[k++] = sign ? '-' : plus ? '+' : ' '; if (!left && zero) while (l < w) o[k++] = '0', l++; strcpy(o + k, t); k = (int)strlen(o); while (k < w) o[k++] = ' '; o[k] = 0;
    if (n) { int q = min(k, (int)n - 1); memcpy(b, o, q); b[q] = 0; } return k;
}
int lang_snprintf(char *b, size_t n, const char *f, ...) { va_list ap; int r; const char *p = f; va_start(ap, f); if (*p == '%') { for (p++; *p && strchr("-+ #0123456789.lL", *p); p++); if (*p && strchr("eEfFgG", *p) && !p[1]) { r = lang_num(b, n, f, va_arg(ap, double)); va_end(ap); return r; } } r = vsnprintf(b, n, f, ap); va_end(ap); return r; }

/* ---- which language ---- */
static int depth_[3];
const char *const lang_ends[] = { ".py", ".js", ".lua", 0 }, *const lang_names[] = { "Python", "JavaScript", "Lua", 0 }; static int (*const runs[])(const char *, const char *, int, char **) = { py_run, jscript_run, lua_run };
int lang_of(const char *p) { int i, n = (int)strlen(p); for (i = 0; lang_ends[i]; i++) { int k = (int)strlen(lang_ends[i]); if (n > k && !stricmp(p + n - k, lang_ends[i])) return i; } return -1; }
int lang_stop(void) { return interrupted(); }
struct go { int which; const char *path, *src; int argc; char **argv; }; static int go(void *p) { struct go *g = p; return runs[g->which](g->path, g->src, g->argc, g->argv); }
static int start(struct go *g, const char *name) {
    void *level; int r, was[3]; u32 *p = pic, *b = big; int w = pw, h = ph, s = ps; if (depth_[g->which]) { printf(T_BAD "A %s program is running already: it cannot start another one." T_TEXT "\n", lang_names[g->which]); return 1; }
    cc_errline = 0; cc_errfile[0] = cc_errmsg[0] = lang_error[0] = 0; memcpy(was, depth_, sizeof was); depth_[g->which] = 1; level = lang_level(); r = guarded(go, g, name); lang_end(level); memcpy(depth_, was, sizeof was); lang_error[0] = 0; pic = p; big = b; pw = w; ph = h; ps = s; return r;
}
int lang_run(const char *path, const char *src, int argc, char **argv) {      /* src 0: the file */
    struct go g; char *b = 0; int r; const char *n = strrchr(path, '/'); g.which = lang_of(path); if (g.which < 0) return -1; if (!src && !(b = read_file(path, 0))) { printf(T_BAD "cannot read %s" T_TEXT "\n", path); return -1; }
    g.path = path; g.src = src ? src : b; g.argc = argc; g.argv = argv; r = start(&g, n ? n + 1 : path); free(b); return r;
}

/* ---- commands ---- */
static int one(int which, int c, char **v) { struct go g; char a[512]; if (c > 1) { abs_path(a, v[1]); if (exists(a) != 1) { printf(T_BAD "%s is not there" T_TEXT "\n", a); return 1; } if (lang_of(a) != which) { char *b = read_file(a, 0); int r; g.which = which; g.path = a; g.src = b; g.argc = c - 1; g.argv = v + 1; r = b ? start(&g, v[1]) : 1; free(b); return r; } return lang_run(a, 0, c - 1, v + 1); } g.which = which; g.path = g.src = 0; g.argc = 0; g.argv = 0; return start(&g, lang_names[which]); }
static int c_python(int c, char **v) { return one(0, c, v); } static int c_lua(int c, char **v) { return one(2, c, v); }
int lang_js(int c, char **v) { return one(1, c, v); }                /* "javascript", and "js file.js" (pagejs.c) */
static void row(int i) { char h[90]; snprintf(h, sizeof h, "%s(%s)", lang_api[i].name, lang_api[i].args); printf("  " T_HI "%-*s" T_TEXT " %s\n", strlen(h) > 34 ? 0 : 34, h, lang_api[i].help); }
static int c_languages(int c, char **v) {
    int i, k = 0; if (c > 1 && !strcmp(v[1], "functions")) { for (i = 0; lang_api[i].name; i++) row(i); printf(T_SUB "  Colors: background window text dim lines light accent second good faint bad bright chosen. What is in [ ] can be left out." T_TEXT "\n"); return 0; }
    if (c > 1) { for (i = 0; lang_api[i].name; i++) if (strstr(lang_api[i].name, v[1])) row(i), k++; if (!k) printf("silden has no function called %s: " T_HI "languages functions" T_TEXT " shows all\n", v[1]); return !k; }
    printf(T_SUB "  LANGUAGE     FILES   IN THE TERMINAL   A NEW PROGRAM" T_TEXT "\n");
    printf(T_HI "  Python" T_TEXT "       .py     python            programs new <name> python\n" T_HI "  JavaScript" T_TEXT "   .js     javascript        programs new <name> javascript\n" T_HI "  Lua" T_TEXT "          .lua    lua               programs new <name> lua\n" T_HI "  C" T_TEXT "            .c                        programs new <name> c\n" T_HI "  Wren" T_TEXT "         .wren                     programs new <name>\n");
    printf(T_SUB "  run <file>" T_TEXT " starts any of them, Ctrl+R in the editor too. " T_SUB "languages functions" T_TEXT " shows what they can do in sildenOS.\n"); return 0;
}
void lang_init(void) { add_command("languages", "the programming languages, and what they can do here", c_languages); add_command("python", "Python: a file, or line by line", c_python); add_command("javascript", "JavaScript: a file, or line by line", lang_js); add_command("lua", "Lua: a file, or line by line", c_lua); }
