/* The preview of a picture, for FILES: it is read as soon as the selection has rested on it for a moment, another thread unpacks it and makes it
 * small enough, and screen.c takes its pixels from pic_row() where canvas_pic() has put the sign for pixels. */
#include "kernel.h"
#define BIGGEST (64 << 20)
int image_fit(const u8 *d, int n, int w, int h, u32 back, u32 *o, int *iw, int *ih); void canvas_pic(Rect r); int tab_find(const char *n);
static struct { char key[700], path[600], says[40]; int w, h, state; u32 *px, back; u64 since; } P;            /* what is asked for. state: 0 not there yet, 1 there, -1 cannot be shown */
static struct { char key[700]; u8 *d; size_t n; int w, h, iw, ih; u32 *px, back; } J; static int job = -1;     /* what the other thread works on */

int is_picture(const char *n) { static const char *const k[] = { ".png", ".jpg", ".jpeg", ".webp", ".bmp", ".gif", ".svg", 0 }; const char *d = strrchr(n, '.'); int i; for (i = 0; d && k[i]; i++) if (!stricmp(d, k[i])) return 1; return 0; }
static int work(void *a) { return image_fit(J.d, (int)J.n, J.w, J.h, J.back, J.px, &J.iw, &J.ih); }
int pic_wide(void) { return P.w; } u32 *pic_row(int y) { return P.px && y >= 0 && y < P.h ? P.px + (size_t)y * P.w : 0; }
/* puts the picture into the cells r, and says how large it really is; "" while it is on its way, 0 when it is none that can be shown.
 * stamp: changes when the file does */
const char *pic_show(Rect r, const char *path, const char *stamp) {
    char key[700]; if (r.w < 4 || r.h < 2 || strlen(path) > 580 || !is_picture(path)) return 0; snprintf(key, sizeof key, "%d %d %d %d %d %d %06x %.60s %s", r.x, r.y, r.w, r.h, sys.fw, sys.fh, theme_rgb(C_BACK), stamp, path);
    if (strcmp(key, P.key)) { free(P.px); P.px = 0; strcpy(P.key, key); strcpy(P.path, path); P.w = r.w * sys.fw; P.h = r.h * sys.fh; P.back = theme_rgb(C_BACK); P.state = 0; P.since = ticks_ms(); }
    if (P.state < 0 || tile_shown(tab_find("WEB"), 1)) return 0; if (!P.state) return ""; canvas_pic(r); return P.says;
}
void pic_tick(void) {                                                /* from getkey() */
    if (job >= 0) { int ok; if (!task_done(job)) return; ok = task_join(job) == 1; job = -1; free(J.d); J.d = 0; if (strcmp(J.key, P.key)) { free(J.px); return; }
        if (ok) P.px = J.px, P.state = 1, snprintf(P.says, sizeof P.says, "%d x %d", J.iw, J.ih); else free(J.px), P.state = -1; J.px = 0; invalidate(); redraw(); return; }
    if (!P.key[0] || P.state || ticks_ms() - P.since < 120) return;
    J.d = 0; J.px = 0; if (exists(P.path) == 1) J.d = (u8 *)read_file(P.path, &J.n); if (!J.d || J.n > BIGGEST || !(J.px = malloc((size_t)P.w * P.h * 4))) { free(J.d); J.d = 0; P.state = -1; redraw(); return; }
    strcpy(J.key, P.key); J.w = P.w; J.h = P.h; J.back = P.back; if ((job = spawn(work, 0)) < 0) { free(J.d); free(J.px); J.d = 0; J.px = 0; P.state = -1; }
}
