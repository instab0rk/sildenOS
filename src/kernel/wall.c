/* The wallpaper: a picture behind the terminals. Start+Shift+W takes the next one: four that are drawn here in the colours of the theme, then the
 * pictures in /home/pictures/wallpapers. Another thread draws or unpacks it and makes it calm enough to read text on; screen.c puts it where a cell of
 * the terminals has the ordinary background. */
#include "kernel.h"
#define DIR "/home/pictures/wallpapers"
extern u32 *wall_px; extern int wall_w, wall_h; int image_cover(const u8 *d, int n, int w, int h, u32 *o); extern int locked, screen_hold;      /* screen.c */
static const char *const own[] = { "sunset", "dunes", "contours", "stars" }; enum { OWN = 4 };
static char want[300] = "off", *drawn; static int ready, job = -1, again; static u64 at;
static struct { char name[300]; u8 *d; size_t n; int w, h; u32 *px, c[C_COUNT]; } J;                          /* what the other thread works on */

static u32 blend(u32 a, u32 b, int t) { int i; u32 r = 0; if (t < 0) t = 0; if (t > 256) t = 256; for (i = 0; i < 24; i += 8) r |= (((a >> i & 255) * (256 - t) + (b >> i & 255) * t) >> 8 & 255) << i; return r; }
static int lum(u32 c) { return ((c >> 16 & 255) * 77 + (c >> 8 & 255) * 150 + (c & 255) * 29) >> 8; }
/* ---- the four of its own ---- */
static float wave[1024]; static float wv(float x) { int i = (int)(x * 1024); return wave[i & 1023]; }           /* a sine that goes round once in 1 */
static u32 rnd(u32 *s) { *s ^= *s << 13; *s ^= *s >> 17; *s ^= *s << 5; return *s; }
static void paint(int which) {
    int x, y, i, w = J.w, h = J.h; u32 back = J.c[C_BACK], ink = J.c[C_TEXT], warm = J.c[C_GW], line = J.c[C_LINE], *o = J.px; for (i = 0; i < 1024; i++) wave[i] = (float)sin(i * 6.283185307 / 1024);
    if (which == 0) {                                               /* a striped sun over a floor of lines */
        int hor = h * 62 / 100, r = h * 26 / 100, cx = w / 2, cy = hor - r * 55 / 100;
        for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
            u32 c; i64 dx = x - cx, dy = y - cy; if (y < hor) { c = blend(back, warm, y * 34 / hor); if (dx * dx + dy * dy < (i64)r * r) { int t = (int)(dy + r) * 256 / (2 * r), per = r / 6 + 1, k = (int)(dy > 0 ? dy % per : per); if (k >= (dy > 0 ? (int)(dy / per + 1) * per / 8 : 0)) c = blend(back, blend(ink, warm, t), 92); } }
            else { int d = y - hor + 1, z = h * 1000 / d, px = (int)((i64)dx * 1000 / d), g = 1500; int fx = ((px % g) + g) % g, near = 2600 / d + 12; c = blend(back, line, 20); if (fx < near || (z % 900) < 14 + z / 60 / (d / 40 + 1)) c = blend(back, line, 40 + 150 * d / (h - hor)); }
            *o++ = c;
        }
    } else if (which == 1) {                                         /* hills, one behind the other */
        int *top = malloc(w * 6 * sizeof(int)); if (!top) return; for (i = 0; i < 6; i++) for (x = 0; x < w; x++) { float u = (float)x / h; top[i * w + x] = (int)(h * (.40f + i * .10f + .045f * wv(u * (.31f + i * .07f) + i * .37f) + .018f * wv(u * (.9f + i * .13f) + i * .61f))); }
        for (y = 0; y < h; y++) for (x = 0; x < w; x++) { u32 c = blend(back, warm, 52 - y * 44 / h); for (i = 5; i >= 0; i--) if (y >= top[i * w + x]) { int d = y - top[i * w + x]; c = blend(back, blend(warm, ink, i * 30), 78 - i * 12 - d * 120 / h); break; } *o++ = c; } free(top);
    } else if (which == 2) {                                        /* a map with lines of the same height */
        for (y = 0; y < h; y++) for (x = 0; x < w; x++) { float u = (float)x / h, v = (float)y / h, z = wv(u * .45f + .2f * v) + wv(v * .7f - u * .22f + .3f) + .55f * wv(u * .9f + v * .8f + .15f * wv(v * 1.1f)), k = z * 5 + 50, f = k - (int)k, a = f < .5f ? f : 1 - f; int n = (int)(k + .5f); *o++ = a < .045f ? blend(back, n % 5 ? line : warm, n % 5 ? 120 : 110) : blend(back, warm, (int)(z * 6) + 12); }
    } else {                                                        /* stars, and the milky way */
        u32 s = 2463534242u; for (y = 0; y < h; y++) for (x = 0; x < w; x++) { float u = (float)x / h, v = (float)y / h, d = v - .75f + u * .32f + .05f * wv(u * .8f); int m = d < 0 ? (int)(-d * 400) : (int)(d * 400); m = m < 90 ? (int)((90 - m) * (3.5f + wv(u * 1.7f + v)) / 9) : 0; *o++ = blend(back, warm, m + (int)(rnd(&s) & 3)); }
        for (i = 0; i < w * h / 2600; i++) { int b = rnd(&s) % 100, k = b > 97 ? 2 : b > 85 ? 1 : 0, dx, dy; x = 3 + rnd(&s) % (w - 6); y = 3 + rnd(&s) % (h - 6); for (dy = -k; dy <= k; dy++) for (dx = -k; dx <= k; dx++) { u32 *q = J.px + (size_t)(y + dy) * w + x + dx; *q = blend(*q, b & 1 ? J.c[C_HI] : ink, (40 + b) >> (abs(dx) + abs(dy))); } }
    }
}
/* ---- a picture: as large as the screen, cut at the sides or at the top and bottom, and dark (or, with a light theme, pale) enough ---- */
static int picture(void) {
    int i, n = J.w * J.h, light = lum(J.c[C_BACK]) > 128, k; u64 sum = 0; u32 *o = J.px; if (!image_cover(J.d, (int)J.n, J.w, J.h, o)) return 0;
    for (i = 0; i < n; i += 8) sum += light ? 255 - lum(o[i]) : lum(o[i]); k = (int)(sum / ((n + 7) / 8)); k = k < 1 ? 256 : 44 * 256 / k; if (k > 210) k = 210; if (k < 40) k = 40;          /* on average as bright as 44 of 255 */
    for (i = 0; i < n; i++) o[i] = blend(light ? 0xffffff : 0, o[i], k); return 1;
}
static int work(void *a) { int i; for (i = 0; i < OWN; i++) if (!strcmp(J.name, own[i])) { paint(i); return 1; } return picture(); }

/* ---- which one ---- */
static int is_own(const char *n) { int i; for (i = 0; i < OWN; i++) if (!strcmp(n, own[i])) return 1; return 0; }
static int is_pic(const char *n) { const char *d = strrchr(n, '.'); return d && (!stricmp(d, ".png") || !stricmp(d, ".jpg") || !stricmp(d, ".jpeg") || !stricmp(d, ".webp") || !stricmp(d, ".bmp") || !stricmp(d, ".gif")); }
static void drop(void) { free(wall_px); wall_px = 0; invalidate(); }
static void begin(void) {
    int i; again = 0; if (job >= 0) { again = 1; return; } if (!strcmp(want, "off") || sys.safemode || sys.installer) { if (wall_px) drop(); return; }
    strcpy(J.name, want); J.w = sys.xres; J.h = sys.yres; J.d = 0; for (i = 0; i < C_COUNT; i++) J.c[i] = theme_rgb(i); if (!is_own(want) && !(J.d = (u8 *)read_file(want, &J.n))) { klog("wallpaper: %s is not there\n", want); return; }
    if (!(J.px = malloc((size_t)J.w * J.h * 4))) { free(J.d); return; } at = ticks_ms(); job = spawn(work, 0); if (job < 0) { free(J.d); free(J.px); }
}
static void keep(void) { if (!sys.readonly) write_file("/silden/wallpaper.cfg", want, strlen(want)); }
const char *wall_name(void) { const char *s = strrchr(want, '/'); return s ? s + 1 : want; }
void wall_tick(void) {                                               /* from getkey() */
    static char theme[16]; static int w, h; if (sys.safemode || sys.installer || screen_hold || locked) return;
    if (!ready) { char *t = read_file("/silden/wallpaper.cfg", 0); ready = 1; if (t) { snprintf(want, sizeof want, "%s", t); { char *z = strpbrk(want, "\r\n"); if (z) *z = 0; } free(t); } strcpy(theme, sys.theme); w = sys.xres; h = sys.yres; begin(); }
    if (strcmp(theme, sys.theme) || w != sys.xres || h != sys.yres) { strcpy(theme, sys.theme); w = sys.xres; h = sys.yres; if (wall_px && (wall_w != w || wall_h != h)) drop(); begin(); }
    if (job < 0 || !task_done(job)) return; { int ok = task_join(job); job = -1; free(J.d); J.d = 0;
        if (ok == 1 && !again) { free(wall_px); wall_px = J.px; wall_w = J.w; wall_h = J.h; klog("wallpaper: %s, %d ms\n", J.name, (int)(ticks_ms() - at)); invalidate(); redraw(); } else { free(J.px); if (ok != 1) { klog("wallpaper: %s cannot be shown\n", J.name); set_status(C_BAD, "%s is not a picture that SildenOS can show", wall_name()); if (wall_px) drop(); } } if (again) begin(); }
}
int wall_set(const char *n) { char a[300]; if (!strcmp(n, "off") || is_own(n)) snprintf(want, sizeof want, "%s", n); else { char p[512]; abs_path(p, n); if (exists(p) != 1) { snprintf(p, sizeof p, DIR "/%s", n); if (exists(p) != 1) return 0; } if (strlen(p) > 290) return 0; strcpy(a, p); strcpy(want, a); } ready = 1; keep(); begin(); return 1; }
/* the one after or before: off, the own ones, the pictures in the folder */
void wall_next(int d) {
    Entry *e = 0; int n = list_dir(DIR, &e), i, k = 0, now_ = -1, m; char (*l)[300] = malloc((OWN + 1 + (n > 0 ? n : 0)) * 300); if (!l) { if (n >= 0) free(e); return; }
    strcpy(l[k++], "off"); for (i = 0; i < OWN; i++) strcpy(l[k++], own[i]); for (i = 0; i < n; i++) if (!e[i].dir && is_pic(e[i].name)) snprintf(l[k++], 300, DIR "/%s", e[i].name);
    for (i = 0; i < k; i++) if (!stricmp(l[i], want)) now_ = i; m = now_ < 0 ? (d > 0 ? 1 : k - 1) : (now_ + d + k) % k; wall_set(l[m]); if (n >= 0) free(e); free(l); set_status(C_TEXT, "Wallpaper: %s", wall_name());
}
int c_wallpaper(int c, char **v) {
    int i; if (c > 1 && (!strcmp(v[1], "next") || !strcmp(v[1], "back"))) { wall_next(v[1][0] == 'n' ? 1 : -1); return 0; }
    if (c > 1) { if (wall_set(v[1])) return 0; printf("%s: there is no such picture\n", v[1]); return 1; }
    printf("The wallpaper is " T_HI "%s" T_TEXT ".\nwallpaper", wall_name()); for (i = 0; i < OWN; i++) printf(" %s%s", i ? "| " : "", own[i]); printf(" | <picture> | off | next\n" T_SUB "Start+Shift+W takes the next one. Pictures in " DIR " take part." T_TEXT "\n"); return 0;
}
