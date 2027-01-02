/* Screen: resolutions (UEFI graphics output), fonts, themes and the character grid. */
#include "kernel.h"
#include "../font/fontdata.h"
#include "edid.h"
#include "dcn.h"

typedef struct { u16 ch; u8 fg, bg; } Cell;
static GOP *gop; static int mode_known;
/* every screen that the firmware has lit. disp[lead] is the one the picture is made for (gop); the others show the same, larger or smaller where they have no
 * such resolution (w: how wide the picture is there; 0: this one stays dark). in: built into the laptop */
typedef struct { GOP *g; EFI_EDID *e; EFI_HANDLE h; int in, w, ht, x, y; u32 id; int ref, side, X, Y; MonMode want; int fit, up; } Disp;      /* id: which monitor this is; ref, side: it stands on that side of that screen, ref -1: of none; X, Y: where that is, in pixels; want: its size when it is not the main one; fit: how a smaller size is shown on the graphics card's own screens (show.c); up: a monitor that hangs upside down */
 enum { NDISP = 5 }; static Disp disp[NDISP]; static int ndisp, lead; static u32 *stretch;
void copy8(void *d, const void *s, u64 n);              /* n * 8 bytes, 8 at a time */
asm(".text\n.globl copy8\ncopy8:\n push %rdi\n push %rsi\n mov %rcx,%rdi\n mov %rdx,%rsi\n mov %r8,%rcx\n.globl copy8_at\ncopy8_at:\n rep movsq\n.globl copy8_out\ncopy8_out:\n pop %rsi\n pop %rdi\n ret\n");
/* n * 4 pixels, the last one first (SSE2; the assembler has no name for pshufd): from has to be behind the last one */
void turn4(void *d, const void *from, u64 n);
asm(".text\n.globl turn4\nturn4:\n sub $16,%rdx\n .byte 0xF3,0x0F,0x6F,0x02\n .byte 0x66,0x0F,0x70,0xC0,0x1B\n.globl turn4_at\nturn4_at:\n .byte 0xF3,0x0F,0x7F,0x01\n add $16,%rcx\n dec %r8\n jnz turn4\n.globl turn4_out\nturn4_out:\n ret\n");
/* The laptop stands on its edge like a tent, or is folded into a tablet the other way up: its own screen is turned by half a turn: screen_turned. A monitor may hang upside down: that is kept for each of them (up) */
int screen_turned; enum { WIDEST = 8192 }; static u32 tline[WIDEST];
/* the laptop's own screen, or the first that says what it is; and the other one, -1: there is none */
static int own_disp(void) { int i; for (i = 0; i < ndisp; i++) if (disp[i].in) return i; for (i = 0; i < ndisp; i++) if (disp[i].e) return i; return 0; }
static int far_disp(void) { int i, o = own_disp(); for (i = 0; i < ndisp; i++) if (i != o) return i; return -1; }
/* the screens as they are counted for people, from 0: the laptop's own, then the monitors */
static int nth_(int i) { int k, o = own_disp(); if (!i) return o; for (k = 0; k < ndisp && i > 0; k++) if (k != o && !--i) return k; return -1; }
static Disp *nth(int i) { int k = i < 0 ? -1 : nth_(i); return k < 0 ? 0 : &disp[k]; }
int ndisp_many(void) { return ndisp > 2; }
static int turned(GOP *g) { int i; for (i = 0; i < ndisp; i++) if (disp[i].g == g) return disp[i].up || (screen_turned && i == own_disp()); return 0; }
int touch_turned(void) { return turned(disp[own_disp()].g); }                 /* the glass is on the laptop's own screen */
int video_direct = 1;                                            /* 0: let the firmware copy every pixel (slower, for odd hardware) */
u64 fb_row;                                                      /* the row of a screen that is being written now, 0: none. For draw_fault() in cpu.c */
static void to_screen(GOP *g, u32 *buf, int op, int x, int y, int w, int h) {
    GOP_INFO *f = g->Mode->Info; int i, j;
    if (turned(g) && w <= WIDEST) {
        x = f->HRes - x - w; y = f->VRes - y - h; if (op) {
            for (j = 0; j < h; j++) { u32 *s = buf + (h - 1 - j) * w, *d = tline; int k = w >> 2, own = video_direct && f->PixelFormat == 1 && g->Mode->FbBase; if (own) d = (u32 *)g->Mode->FbBase + (u64)(y + j) * f->PixelsPerScanLine + x;
                if (own) fb_row = (u64)d; if (k) turn4(d, s + w, k); fb_row = 0; for (i = k * 4; i < w; i++) d[i] = s[w - 1 - i]; if (own) continue;
                if ((!video_direct || f->PixelFormat > 1 || !g->Mode->FbBase) && !EFI_ERR(g->Blt(g, tline, op, 0, 0, x, y + j, w, 1, w * 4))) continue; if (f->PixelFormat > 1) return;
                d = (u32 *)g->Mode->FbBase + (u64)(y + j) * f->PixelsPerScanLine + x; for (i = 0; i < w; i++) { u32 c = tline[i]; d[i] = f->PixelFormat ? c : (c & 0xff00) | c >> 16 & 255 | (c & 255) << 16; } }
            return; } }
    if ((!video_direct || f->PixelFormat > 1 || !g->Mode->FbBase) && !EFI_ERR(g->Blt(g, buf, op, 0, 0, x, y, w, h, op ? w * 4 : 0))) return;
    if (f->PixelFormat > 1 || !g->Mode->FbBase) return;
    if (!op && f->PixelFormat == 1 && w <= WIDEST) for (i = 0; i < w; i++) tline[i] = *buf;      /* one colour goes the same way as a picture: a place that cannot be written stops nothing */
    for (j = 0; j < h; j++) {                                    /* whole rows in order: fastest for write-combining memory */
        u32 *d = (u32 *)g->Mode->FbBase + (u64)(y + j) * f->PixelsPerScanLine + x, *src = op ? buf + j * w : w <= WIDEST ? tline : 0;
        if (f->PixelFormat == 1 && src) { fb_row = (u64)d; copy8(d, src, w >> 1); fb_row = 0; if (w & 1) d[w - 1] = src[w - 1]; }
        else for (i = 0; i < w; i++) { u32 c = op ? src[i] : *buf; d[i] = f->PixelFormat ? c : (c & 0xff00) | c >> 16 & 255 | (c & 255) << 16; }
    }
}
/* The firmware's screens, while the graphics card's own ones are used instead of them (screens_take): they stay as they were, and are what fb_range() and fb_pci() tell of */
static struct { Disp d[NDISP]; int n, lead, show, side, main, on; } aside; static int blind;      /* blind: the firmware has no screen left (screens_leave) */
void fb_range(int i, u64 *base, u64 *size) { GOP *g = aside.on ? i < aside.n ? aside.d[i].g : 0 : i < ndisp ? disp[i].g : i ? 0 : gop; *base = g && g->Mode->Info->PixelFormat <= 1 ? g->Mode->FbBase : 0; *size = g ? g->Mode->FbSize : 0; }
#ifndef BOOTMGR
/* which PCI device the firmware's driver of that screen belongs to: it is in the screen's name. -1: it does not say */
int fb_pci(int i) {
    EFI_GUID gp = {0x4cf5b200,0x68b8,0x4ca5,{0x9e,0xec,0xb2,0x3e,0x3f,0x50,0x02,0x9a}}; Disp *q = aside.on ? aside.d : disp; EFI_HANDLE h = i < (aside.on ? aside.n : ndisp) ? q[i].h ? q[i].h : q[0].h : 0, c = 0; EFI_DP *p = h ? proto(h, (EFI_GUID)G_DP) : 0; struct { void *a[14]; EFI_STATUS (*Where)(void *, u64 *, u64 *, u64 *, u64 *); } *io; u64 s, b, d, f;
    if (!p || EFI_ERR(BS->LocateDevicePath(&gp, &p, &c)) || !c || !(io = proto(c, gp)) || EFI_ERR(io->Where(io, &s, &b, &d, &f)) || s) return -1; return (int)(b << 8 | d << 3 | f);
}
int fb_lead(void) { return aside.on ? aside.lead : lead; }                                /* which of them has the terminal */
void fb_say(u64 a, char *o, int n) { int i, k = 0; k = snprintf(o, n, "screen %d of %d, %dx%d%s", lead, ndisp, sys.xres, sys.yres, in_other ? ", the other one" : ""); for (i = 0; i < ndisp && k < n; i++) { u64 b = disp[i].g->Mode->FbBase, z = disp[i].g->Mode->FbSize; k += snprintf(o + k, n - k, ", %d at %llx + %llx, row %u", i, b, z, disp[i].g->Mode->Info->PixelsPerScanLine); } }
/* time for drawing the whole screen, in microseconds */
u64 video_bench(void) { u64 t; invalidate(); t = rdtsc_(); flush(); return (rdtsc_() - t) * 1000 / tsc_ms(); }
#endif
/* the same on a screen of another size: every point there shows the one it falls on. Smaller: the two that share a point are mixed, or thin lines would go missing */
static void to_other(Disp *d, u32 *buf, int op, int x, int y, int w, int h) {
    int W = d->w, H = d->ht, X = sys.xres, Y = sys.yres, x0 = (x * W + X - 1) / X, x1 = ((x + w) * W + X - 1) / X, y0 = (y * H + Y - 1) / Y, y1 = ((y + h) * H + Y - 1) / Y, i, j, last = -1;
    if (W == X && H == Y) { to_screen(d->g, buf, op, x + d->x, y + d->y, w, h); return; } if (x1 <= x0 || y1 <= y0) return; if (!op) { to_screen(d->g, buf, 0, d->x + x0, d->y + y0, x1 - x0, y1 - y0); return; }
    for (j = y0; j < y1; j++) {
        int sy = j * Y / H, two = (j + 1) * Y / H - sy > 1 && sy + 1 < y + h; u32 *q = stretch, *a = buf + (sy - y) * w, *b = a + w;
        if (sy != last || two) { int at = x0 * X, s = at / W, r = at % W, step = X / W, rest = X % W; s -= x;
            for (i = x0; i < x1; i++) { u32 c = a[s]; int n = s + step; if (two) c = ((c & 0xfefefe) >> 1) + ((b[s] & 0xfefefe) >> 1); r += rest; if (r >= W) r -= W, n++; if (n - s > 1 && s + 1 < w) c = ((c & 0xfefefe) >> 1) + ((a[s + 1] & 0xfefefe) >> 1); *q++ = c; s = n; } last = sy; }
        to_screen(d->g, stretch, op, d->x + x0, d->y + j, x1 - x0, 1);
    }
}
#ifndef BOOTMGR
/* what is drawn on the screen that Discord may see goes into its copy too (cast.c). op 0: one colour */
extern void *share_g; extern u32 *share_px, *share_seq; extern int share_w, share_h;
/* A game draws more pictures a second than are sent: not every one is copied. What was left out is noted by rows (of letters), and drawn again when it is time (share_begin, share_tick in cast.c) */
static int share_wait, share_left; static u64 share_at; static u8 share_miss[512]; static Cell *shown; static int oy;
static void share_tap(const u32 *buf, int op, int x, int y, int w, int h) { if (share_wait) { int r = (y - oy) / sys.fh, e = (y + h - 1 - oy) / sys.fh; if (r < 0) r = 0; for (; r <= e && r < 512; r++) share_miss[r] = 1; share_left = 1; return; } int i, j, x0 = x < 0 ? -x : 0, x1 = x + w > share_w ? share_w - x : w, y0 = y < 0 ? -y : 0, y1 = y + h > share_h ? share_h - y : h; if (x1 <= x0) return; for (j = y0; j < y1; j++) { u32 *d = share_px + (size_t)(y + j) * share_w + x + x0; if (op) memcpy(d, buf + (size_t)j * w + x0, (size_t)(x1 - x0) * 4); else for (i = x0; i < x1; i++) *d++ = *buf; } __asm__("mfence"); ++*share_seq; }
static void share_begin(void) { int y; if (!share_px || (void *)gop != share_g) return; if (ticks_ms() - share_at < 12) { share_wait = 1; return; } share_at = ticks_ms(); if (!share_left) return; share_left = 0; for (y = 0; y < sys.rows && y < 512; y++) if (share_miss[y]) share_miss[y] = 0, memset(shown + y * sys.cols, 0xff, (size_t)sys.cols * sizeof *shown); }
int share_due(void) { return share_px && share_left && ticks_ms() - share_at >= 12; }
/* screen i, counted as the window for the screens does */
void *share_disp(int i, int *w, int *h) { Disp *d = nth(i); if (!d || !d->g || !d->g->Mode->Info) return 0; *w = d->g->Mode->Info->HRes; *h = d->g->Mode->Info->VRes; return d->g; }
#endif
static void blt(u32 *buf, int op, int x, int y, int w, int h) { int i; to_screen(gop, buf, op, x, y, w, h);
#ifndef BOOTMGR
    if (share_px && (void *)gop == share_g) share_tap(buf, op, x, y, w, h);
#endif
    for (i = 0; i < ndisp; i++) if (i != lead && disp[i].w) to_other(&disp[i], buf, op, x, y, w, h); }
int screen_hold, screen_held;                                                   /* 1: a splash screen or a zoom has the screen, flush() waits */
static Cell *scr, *shown; static u32 *line; static int ox, oy, scan;
static u16 *gmap;                                               /* character -> glyph */
static const u8 *font; static int bpr, mag = 1;                    /* mag 2: every dot of the font is drawn 2 x 2 */
int font_choice;                                                /* 0 = pick by resolution */
typedef struct { char name[16]; u32 c[C_ALL]; int scan; } Theme; static char keep_name[16];
static Theme themes[40] = {{ "amber", { 0x0c0700,0x1a1000,0xffb000,0xc27f00,0x7a4f00,0xffe2a6,0xff6a1a,0xfff0b8,0xffc23d,0x5e3d00,0xff3b30,0xfff4d8,0x3d2700 }, 46 }};
static int nthemes = 1, cur;
static u32 dark[C_ALL]; int scan_wish;                          /* scan_wish: the lines of an old screen are wanted */
#ifdef BOOTMGR
static int lined(int n) { return n; }
#else
u8 *letter(int c); int letters_on(void), letters_line(int h); static int lined(int n) { return !scan_wish ? 0 : n ? n : 46; }
#endif

int theme_count(void) { return nthemes; }
const char *theme_name(int i) { return themes[i].name; }
u32 theme_rgb(int c) { return themes[cur].c[c]; }
#ifndef BOOTMGR
/* four colours of a theme, by its name, for the lights in the case (rgb.c) */
int theme_four(const char *n, u32 *o) { int i; for (i = 0; i < nthemes; i++) if (!stricmp(themes[i].name, n)) { o[0] = themes[i].c[C_TEXT]; o[1] = themes[i].c[C_GW]; o[2] = themes[i].c[C_PC]; o[3] = themes[i].c[C_SUB]; return 1; } return 0; }
#endif
/* colours for code: the same six for every theme, a little towards the colour of its text, and darker on a light background */
static void code_colors(u32 *c) {
    static const u32 on_dark[] = { 0xff7ac6, 0x66d9ef, 0x8ab4ff, 0xa8e070, 0xffb45e }, on_light[] = { 0xa0208c, 0x0a6e82, 0x1c4fc0, 0x2c7414, 0xa84a00 }; int i, k, light = (c[C_BACK] >> 8 & 255) > 128;
    for (i = 0; i < 5; i++) { u32 a = light ? on_light[i] : on_dark[i], r = 0; for (k = 0; k < 24; k += 8) r |= (((a >> k & 255) * 4 + (c[C_TEXT] >> k & 255)) / 5) << k; c[C_KEYW + i] = r; } c[C_NOTE] = c[C_SUB]; c[C_OPS] = c[C_TEXT];
}
static void use_theme(int i) {
    int k, a; cur = i; code_colors(themes[i].c); strcpy(sys.theme, themes[i].name); scan = lined(themes[i].scan); a = 255 - scan;
    for (k = 0; k < C_ALL; k++) { u32 c = themes[i].c[k]; dark[k] = ((c >> 16 & 255) * a / 255) << 16 | ((c >> 8 & 255) * a / 255) << 8 | (c & 255) * a / 255; }
    invalidate();
}
#ifndef BOOTMGR
void scan_use(void) { char w[16]; strncpy(w, sys.theme, 16); use_theme(cur); strncpy(sys.theme, w, 16); }      /* the name stays: at the start it is that of a theme which is still to come */
#endif
/* themes come from /src/config/themes.wren; the boot manager reads the copy in /system/themes.cfg */
static int adding;
void theme_want(const char *n) { strncpy(keep_name, n, 15); strncpy(sys.theme, n, 15); }      /* it may still come: one from /home/config */
void theme_clear(void) { strcpy(keep_name, sys.theme); nthemes = 0; adding = 1; }
void theme_add(const char *name, int scan, const u32 *c) {
    Theme *t; int i; for (i = 0; i < nthemes && stricmp(themes[i].name, name); i++); if (i < nthemes && !adding) { memcpy(themes[i].c, c, C_COUNT * sizeof *c); themes[i].scan = scan; if (cur == i) use_theme(i); return; }      /* new colours for it */
    if (nthemes >= 40) return; t = &themes[nthemes++]; memset(t, 0, sizeof *t); strncpy(t->name, name, 15); memcpy(t->c, c, C_COUNT * sizeof *c); t->scan = scan < 0 ? 0 : scan > 255 ? 255 : scan;
    if (!stricmp(t->name, keep_name) || nthemes == 1) use_theme(nthemes - 1);
}
void themes_keep(void);
void themes_done(void) {                                       /* after themes.wren ran */
    if (!adding) return; adding = 0;
    if (!nthemes) { nthemes = 1; strcpy(themes[0].name, "amber"); }
    { char k[16]; strcpy(k, keep_name); if (!set_theme(k)) { use_theme(0); strcpy(keep_name, k); } } themes_keep();
}
void themes_keep(void) {
    char b[4096]; int n = 0, i, k;
    for (i = 0; i < nthemes && n < 3900; i++) { n += sprintf(b + n, "%s", themes[i].name); for (k = 0; k < C_COUNT; k++) n += sprintf(b + n, " %06x", themes[i].c[k]); n += sprintf(b + n, " %d\n", themes[i].scan); }
    { size_t ol; char *o = read_file("/system/themes.cfg", &ol); if (!o || ol != (size_t)n || memcmp(o, b, n)) write_file("/system/themes.cfg", b, n); free(o); }
}
int theme_get(const char *n, u32 *c) { int i; for (i = 0; i < nthemes; i++) if (!stricmp(themes[i].name, n)) { memcpy(c, themes[i].c, C_COUNT * sizeof *c); return themes[i].scan; } return -1; }
int set_theme(const char *n) { int i; for (i = 0; i < nthemes; i++) if (!stricmp(themes[i].name, n)) { use_theme(i); strcpy(keep_name, themes[i].name); return 1; } for (i = 0; *n && i < nthemes; i++) if (!strnicmp(themes[i].name, n, strlen(n))) { use_theme(i); return 1; } return 0; }

/* config/themes.cfg:  name  13 colours as rrggbb  scanline strength */
void load_themes(void) {
    char *t = read_file("/system/themes.cfg", 0), *p, keep[16]; int n = 0;
    if (!t) return;
    strcpy(keep, sys.theme);
    for (p = t; *p && n < 40; ) {
        char *e = strchr(p, '\n'), *q; Theme th; int k = 0;
        if (!e) e = p + strlen(p);
        memset(&th, 0, sizeof th);
        while (p < e && isspace((u8)*p)) p++;
        if (p < e && *p != '#') {
            for (k = 0; p < e && !isspace((u8)*p); p++) if (k < 15) th.name[k++] = *p;
            for (k = 0; k < C_COUNT; k++, p = q) { th.c[k] = strtoul(p, &q, 16); if (q == p || q > e) break; }
            if (k == C_COUNT) { th.scan = strtoul(p, &q, 10) & 255; themes[n++] = th; }
        }
        p = *e ? e + 1 : e;
    }
    free(t);
    if (n) nthemes = n;
    if (!set_theme(keep)) use_theme(0);
}

static void side_swap(int k); static int nrest;
void invalidate(void) {
#ifndef BOOTMGR
    void pane_forget(void); if (side_on && !in_other) { int i; in_other = 1; for (i = 0; i < nrest; i++) side_swap(i), invalidate(), side_swap(i); in_other = 0; } pane_forget();
#endif
    if (shown) memset(shown, 0xff, sys.cols * sys.rows * sizeof(Cell));
    /* only the edges around the characters: everything else is drawn over at the next flush(), without going dark in between */
    if (gop && !screen_hold) { u32 b = themes[cur].c[C_BACK]; int w = sys.cols * sys.fw, h = sys.rows * sys.fh, r = sys.xres - ox - w, d = sys.yres - oy - h;
        if (oy) blt(&b, 0, 0, 0, sys.xres, oy); if (d > 0) blt(&b, 0, 0, oy + h, sys.xres, d); if (ox) blt(&b, 0, 0, 0, ox, sys.yres); if (r > 0) blt(&b, 0, ox + w, 0, r, sys.yres); }
}

static const struct { int h, w, mag; const u8 *f; } fs[] = {{ 14, 8, 1, font_14 }, { 16, 8, 1, font_16 }, { 18, 10, 1, font_18 }, { 20, 10, 1, font_20 }, { 22, 11, 1, font_22 }, { 24, 12, 1, font_24 },
    { 28, 14, 1, font_28 }, { 32, 16, 1, font_32 }, { 36, 20, 2, font_18 }, { 40, 20, 2, font_20 }, { 48, 24, 2, font_24 }};
#define NFS ((int)(sizeof fs / sizeof *fs))
#ifndef BOOTMGR
/* the next larger (d > 0) or smaller text size, or 0 when there is none that leaves room for the interface */
int font_next(int d) {
    int i; for (i = 0; i < NFS && fs[i].h != sys.fh; i++);
    i += d; if (i < 0 || i >= NFS || sys.xres / fs[i].w < 86 && d > 0) return 0;           /* all tab names need 86 columns */
    return fs[i].h;
}
#endif
void set_font(int h) {
    int i, n;
    font_choice = h;
    if (!h) h = sys.yres < 900 ? 16 : sys.yres < 1200 ? 20 : sys.yres < 1700 ? 24 : 32;
    for (i = 0; i < NFS - 1 && fs[i].h < h; i++);
    font = fs[i].f; mag = fs[i].mag; sys.fh = fs[i].h; sys.fw = fs[i].w; bpr = (sys.fw / mag + 7) / 8;
    sys.cols = sys.xres / sys.fw; sys.rows = sys.yres / sys.fh;
    ox = (sys.xres - sys.cols * sys.fw) / 2; oy = (sys.yres - sys.rows * sys.fh) / 2;
    free(scr); free(shown); free(line);
    n = sys.cols * sys.rows * sizeof(Cell);
    scr = calloc(n, 1); shown = malloc(n); line = malloc(sys.cols * sys.fw * sys.fh * 4);
    invalidate();
}

#ifndef BOOTMGR
/* Turned on at start. A start that crashes in the middle leaves "trying" behind, and the next start stays safe. */
static int wc_on;
void video_init(void) {
    char *t = read_file("/system/video.cfg", 0), v[16] = "fast";
    if (t) { cfg_get(t, "video", v, 16); free(t); }
    if (!strcmp(v, "trying")) { write_note("/system/video.cfg", "video=safe\n"); klog("video: last start failed while switching, staying safe\n"); }
    if (strcmp(v, "fast") || sys.safemode) { video_direct = 0; return; }
    if (!sys.readonly) write_note("/system/video.cfg", "video=trying\n");
    wc_on = video_wc(); invalidate(); flush();
    if (!sys.readonly) write_note("/system/video.cfg", "video=fast\n");
}
void scroll_stats(void); void slide_stats(void);
int c_video(int c, char **v) {
    int i; u64 us[3];
    if (c > 1) {
        if (strcmp(v[1], "fast") && strcmp(v[1], "safe")) { printf("usage: video [fast | safe]\n"); return 1; }
        if (!write_file("/system/video.cfg", v[1][0] == 'f' ? "video=fast\n" : "video=safe\n", 11)) { printf(T_BAD "cannot save (read-only disc)" T_TEXT "\n"); return 1; }
        if (v[1][0] == 's') video_direct = 0; else video_direct = 1;
        printf("Saved. %s\n", v[1][0] == 'f' && !wc_on ? "Restart to make screen memory write-combining." : "");
        return 0;
    }
    for (i = 0; i < 3; i++) us[i] = video_bench();
    redraw();
    printf(T_SUB "%-12s" T_TEXT "%dx%d, %d characters per screen\n", "screen", sys.xres, sys.yres, sys.cols * sys.rows);
    printf(T_SUB "%-12s" T_TEXT "%s\n", "drawing", video_direct ? "direct to screen memory" : "through the firmware (safe)");
    printf(T_SUB "%-12s" T_TEXT "%s\n", "memory", wc_on ? "write-combining (fast)" : "uncached as the firmware left it");
    printf(T_SUB "%-12s" T_TEXT "%d.%d / %d.%d / %d.%d ms for a full screen\n", "speed", (int)(us[0] / 1000), (int)(us[0] / 100 % 10), (int)(us[1] / 1000), (int)(us[1] / 100 % 10), (int)(us[2] / 1000), (int)(us[2] / 100 % 10));
    scroll_stats(); slide_stats(); printf(T_SUB "video fast | video safe" T_TEXT "\n");
    return 0;
}
#endif
int mode_count(void) { return gop->Mode->MaxMode; }
void mode_info(int i, int *w, int *h) { GOP_INFO *f; u64 n; *w = *h = 0; if (!EFI_ERR(gop->QueryMode(gop, i, &n, &f))) { *w = f->HRes; *h = f->VRes; BS->FreePool(f); } }
static int mode_of(GOP *g, int w, int h) { GOP_INFO *f; u64 z; int m, r = -1, a, b; for (m = 0; m < (int)g->Mode->MaxMode && r < 0; m++) if (!EFI_ERR(g->QueryMode(g, m, &z, &f))) { a = f->HRes; b = f->VRes; BS->FreePool(f); if (a == w && b == h) r = m; } return r; }
static int size_of(Disp *d, int m, int *w, int *h) { GOP_INFO *f; u64 z; if (EFI_ERR(d->g->QueryMode(d->g, m, &z, &f))) return 0; *w = f->HRes; *h = f->VRes; BS->FreePool(f); return 1; }
/* the resolution that a screen is made for */
static int native_of(Disp *d) {
    static int s[400]; GOP *g = d->g; int m, w = 0, h = 0, n = (int)g->Mode->MaxMode; EFI_EDID *e = d->e; if (n > 200) n = 200;
    if (e && edid_native(e->Edid, e->Size, &w, &h)) {
        for (m = 0; m < n; m++) { s[m * 2] = s[m * 2 + 1] = 0; size_of(d, m, &s[m * 2], &s[m * 2 + 1]); }
        if (e->Edid[126] && e->Size < 256 && w > h * 3) for (m = 0; m < n; m++) if (s[m * 2] > w && s[m * 2] <= w * 2 && abs(s[m * 2] * h - w * s[m * 2 + 1]) < w * h / 40) w = s[m * 2], h = s[m * 2 + 1];      /* a very wide one whose own mode is in a part that the firmware keeps for itself */
        if ((m = edid_pick(s, n, w, h)) >= 0) return m; }
    /* it did not say: keep what the firmware chose, but go to Full HD if that is available and larger */
    if (g->Mode->Info && g->Mode->Info->HRes * g->Mode->Info->VRes < 1920 * 1080 && (m = mode_of(g, 1920, 1080)) >= 0) return m; return g->Mode->Mode;
}
int native_mode(void) { return native_of(&disp[lead]); }
/* which screens: 0 all, 1 only the laptop's own, 2 only the monitor */
/* 3: beside each other. Each screen has something of its own then: "Screens beside each other" below. 2 is the same for several monitors, with the laptop dark */
int monitor_show; int want_w, want_h; static const char *const shows[] = { "both", "laptop", "only", "beside" };
int monitor_side, monitor_main; static const char *const sides[] = { "right", "left", "above", "below" };      /* where the first monitor stands, seen from the laptop; which one is the main screen, where the login page and the terminals come first: 0 the laptop, 1 the first monitor, 2 ... */
int side_on, in_other; static int side_main;                     /* side_on: beside each other. side_main: the main one then. in_other: just drawing on one that the keys and the pointer are not on */
static void side_make(void); void side_end(void); static int lead_for(int s) { int f = far_disp(), m = nth_(monitor_main); if (m < 0) m = f; return f < 0 || s < 2 ? own_disp() : s == 2 && !monitor_main ? f : m; }
static int apart(void) { return monitor_show == 3 || (monitor_show == 2 && ndisp > 2); }
/* a resolution that all of them have is sharp everywhere, if it is not much smaller than what the first one can do. -1: none */
static int common_mode(void) {
    int m, i, w, h, nw, nh, best = -1, area = 0; if (ndisp < 2 || !size_of(&disp[lead], native_mode(), &nw, &nh)) return -1;
    for (m = 0; m < mode_count(); m++) { if (!size_of(&disp[lead], m, &w, &h) || w * h <= area || w * h < nw * nh / 4 * 3 || w > nw || h > nh) continue; for (i = 0; i < ndisp && (i == lead || mode_of(disp[i].g, w, h) >= 0); i++); if (i == ndisp) best = m, area = w * h; } return best;
}
/* While a monitor is lit that the firmware knows nothing of, the firmware must not change the laptop's resolution: it would set up the chip as if it were alone. The picture is made to fit instead */
static int own_lit; static GOP own_g[DCN_PICS]; static int own_at(GOP *g) { int i; for (i = 0; i < own_lit; i++) if (g == &own_g[i]) return i; return -1; } static int fixed(GOP *g) { return own_lit && own_at(g) < 0; }      /* own_lit: how many of those there are */
static EFI_STATUS set_mode(GOP *g, int m) { return fixed(g) && mode_known ? 1ULL << 63 | 3 : g->SetMode(g, m); }
int mode_fixed(void) { return fixed(gop); }
#ifndef BOOTMGR
int card_at(GOP *g); int card_use(GOP *g, int w, int h, int hz, int fit), card_rates(GOP *g, int w, int h, int *o, int max), card_now(GOP *g, int *hz, int *fit, int *nw, int *nh, int *most); static int card_do(int k, int w, int h, int hz, int fit); static int carded(GOP *g) { return aside.on && card_at(g) >= 0; }      /* a screen on the graphics card's own connectors */
#else
static int carded(GOP *g) { return 0; } static int card_do(int k, int w, int h, int hz, int fit) { return 0; }
#endif
static int use_mode(int i) {
    int w, h, k, m, a, b, wide = 0; u32 black = 0; side_end();
    /* A boot menu such as Ventoy or GRUB may have changed the screen without the firmware noticing,
     * so the first time the mode is always set, even if it claims to be set already. */
    if ((!mode_known || i != (int)gop->Mode->Mode) && EFI_ERR(set_mode(gop, i)) && i != (int)gop->Mode->Mode) return 0;
    mode_info(i, &w, &h);
    if (!w) { w = gop->Mode->Info->HRes; h = gop->Mode->Info->VRes; }
    for (k = 0; k < ndisp; k++) { Disp *d = &disp[k]; int same; if (k == lead) continue; d->w = 0; same = mode_of(d->g, w, h); m = fixed(d->g) || carded(d->g) ? (int)d->g->Mode->Mode : same >= 0 && !monitor_show ? same : native_of(d);
        if ((!mode_known || m != (int)d->g->Mode->Mode) && EFI_ERR(set_mode(d->g, m)) && m != (int)d->g->Mode->Mode) continue;
        a = d->g->Mode->Info->HRes; b = d->g->Mode->Info->VRes; to_screen(d->g, &black, 0, 0, 0, a, b); if (monitor_show) continue;
        if (a * h > b * w) d->ht = b, d->w = (int)((u64)b * w / h); else d->w = a, d->ht = (int)((u64)a * h / w); d->x = (a - d->w) / 2; d->y = (b - d->ht) / 2; if (a > wide) wide = a; }
    free(stretch); stretch = wide ? malloc((u64)wide * 4 + 64) : 0; if (wide && !stretch) for (k = 0; k < ndisp; k++) if (k != lead) disp[k].w = 0;
    mode_known = 1;
    sys.xres = w; sys.yres = h; set_font(font_choice); if (apart()) side_make();
    return 1;
}
static int best_mode(void) { int m; if (fixed(gop) || carded(gop)) return gop->Mode->Mode; m = want_w ? mode_of(gop, want_w, want_h) : -1; if (m < 0 && !monitor_show) m = common_mode(); return m >= 0 ? m : native_mode(); }
static void keep_known(void);
int set_resolution(int w, int h) {
    int i, a, b; if (carded(gop)) { if (!w) mode_info(native_mode(), &w, &h); return card_do(lead, w, h, 0, disp[lead].fit); }
    if (side_on) {                                                /* only the screen that one is on; the other stays as it is */
        int m = w ? mode_of(gop, w, h) : native_mode(), was = gop->Mode->Mode; if (m < 0 || (m != was && EFI_ERR(set_mode(gop, m)) && m != (int)gop->Mode->Mode)) return 0; mode_info(m, &a, &b); if (!a) return 0;
        if (disp[lead].e && m == native_mode()) w = h = 0; if (lead != side_main) disp[lead].want.w = w, disp[lead].want.h = h, keep_known(); else want_w = w, want_h = h; sys.xres = a; sys.yres = b; set_font(font_choice); redraw(); return 1; }
    want_w = want_h = 0; if (!w) { if (!use_mode(best_mode())) return 0; redraw(); return 1; }
    for (i = 0; i < mode_count(); i++) { mode_info(i, &a, &b); if (a == w && b == h) { if (i == native_mode() && ndisp < 2) ; else if (i != best_mode()) want_w = w, want_h = h; if (!use_mode(i)) return 0; redraw(); return 1; } }
    return 0;
}
/* for the settings: a resolution that somebody chose, or auto. Older versions saved every one of them: what the screen is made for counts as auto */
const char *res_word(void) { static char b[24]; if (!want_w) return "auto"; sprintf(b, "%dx%d", want_w, want_h); return b; }
int res_load(int w, int h) { int a, b; mode_info(native_mode(), &a, &b); return a == w && b == h ? set_resolution(0, 0) : set_resolution(w, h); }
void screen_keep(void) { mode_known = 1; }                        /* the boot manager has set the mode already, and its picture stays */
/* The screens there are. Use the real display drivers: the console's own graphics interface is only a front for them,
 * and its idea of the current mode can be out of date. */
static void recall(void);
static void screens_find(void) {
    EFI_GUID gg = G_GOP; u64 n = 0; EFI_HANDLE *h; int i; GOP *g; gop = 0; ndisp = lead = 0;
    if (!EFI_ERR(BS->LocateHandleBuffer(2, &gg, 0, &n, &h))) { for (i = 0; i < (int)n && ndisp < NDISP; i++) {
        u8 *p; Disp *d = &disp[ndisp];
        if (h[i] == ST->ConOutH || !(p = proto(h[i], (EFI_GUID)G_DP)) || !(g = proto(h[i], gg)) || !g->Mode || !g->Mode->MaxMode) continue;
        memset(d, 0, sizeof *d); d->g = g; d->h = h[i]; d->e = proto(h[i], (EFI_GUID)G_EDID); if (d->e && (d->e->Size < 128 || !d->e->Edid)) d->e = 0;
        for (; p[0] != 0x7f && (p[2] | p[3] << 8) >= 4; p += p[2] | p[3] << 8) if (p[0] == 2 && p[1] == 3) d->in = (p[5] & 15) == 4;      /* ACPI's number for a screen (_ADR, ACPI 6.5, B.3.2): kind 4 is built in */
        ndisp++; } BS->FreePool(h); }
    if (!ndisp) { if (!(gop = proto(ST->ConOutH, (EFI_GUID)G_GOP))) gop = locate((EFI_GUID)G_GOP); if (!gop) return; memset(disp, 0, sizeof *disp); disp[0].g = gop; ndisp = 1; }
    if (ndisp < 2) monitor_show = 0; recall(); lead = lead_for(monitor_show); gop = disp[lead].g;
}
int screen_init(void) {
    int i; screens_find(); if (!gop) return 0;
    gmap = calloc(0x2800, 2);
    for (i = 0; i < FONT_GLYPHS; i++) gmap[font_cp[i]] = i;
    use_theme(0);
    if (!use_mode(best_mode())) use_mode(gop->Mode->Mode);
    return 1;
}
int monitor_set(int s) {
    int was, old = monitor_show; if (ndisp < 2) return 0; side_end(); was = lead; monitor_show = s; lead = lead_for(s); gop = disp[lead].g;
    if (!use_mode(best_mode())) { monitor_show = old; lead = was; gop = disp[lead].g; use_mode(best_mode()); redraw(); return 0; } redraw(); return 1;
}
/* what was chosen last time: "beside left monitor 1280x720". The kernel hears it from the boot manager already, so that the screens do not change twice.
 * wanted: what it was, though there may be no monitor yet */
static int wanted = -1;
static MonMode own_want; static int far_w, far_h;      /* from monitor.cfg, for a monitor that screens.cfg does not know: what one that sildenOS lights itself is to show (dcn.c), w 0: what it prefers; and one that the firmware lights */
/* ---- how the screens stand ----
 * Each stands on one side of another one. /system/screens.cfg remembers that for every monitor there was, by its own number, so another desk with other monitors has its own order:
 * number, the number of the one it stands at (0: none), side, 1 for the main screen, size and rate, and how a smaller size is shown where that can be chosen (0 with bars, 1 over the whole screen, 2 as it is), 1 when it hangs upside down. Older files end sooner.
 * The number it stands at is NOPLACE for one that was never beside another one: then only its size and how it hangs are known */
typedef struct { u32 id, ref; int side, main, w, h, hz, fit, up; } Known; enum { KNOWN = 24 }; static const u32 NOPLACE = 0xFFFFFFFF; static Known known[KNOWN]; static int nknown;
static u32 ed_id(const u8 *e) { u32 h = 2166136261u; int i; for (i = 8; i < 16; i++) h = (h ^ e[i]) * 16777619u; return h | 16; }      /* maker, model, serial number */
static Known *kn(u32 id, int make) { int i; Known k; for (i = 0; i < nknown && known[i].id != id; i++); if (i == nknown) { if (!make) return 0; if (nknown < KNOWN) nknown++; else i--; memset(&known[i], 0, sizeof k); known[i].id = id; known[i].ref = NOPLACE; } if (!make) return &known[i]; k = known[i]; for (; i; i--) known[i] = known[i - 1]; known[0] = k; return known; }
static void number(void) { int i, k; Disp *d; for (i = 0; (d = nth(i)); i++) { d->id = d->in ? 1 : d->e ? ed_id(d->e->Edid) : 2; for (k = 0; k < i; k++) if (nth(k)->id == d->id) d->id++, k = -1; } }
static void hang(void) { int i; Known *q; number(); for (i = 0; i < ndisp; i++) q = kn(disp[i].id, 0), disp[i].up = q && q->up && !disp[i].in; }      /* which of them hang upside down */
/* the places, in pixels: beside the one it stands at, middle to middle; further out when something is there */
static void size_now(int k, int *w, int *h) { GOP_INFO *f = disp[k].g->Mode->Info; *w = f ? f->HRes : 800; *h = f ? f->VRes : 600; }
static int hits(int a, int b) { int w, h, v, z; Disp *p = &disp[a], *q = &disp[b]; size_now(a, &w, &h); size_now(b, &v, &z); return p->X < q->X + v && q->X < p->X + w && p->Y < q->Y + z && q->Y < p->Y + h; }
static void arrange(void) {
    int i, k, n, done = 0, w, h, v, z; for (n = 0; n <= ndisp; n++) for (i = 0; (k = nth_(i)) >= 0; i++) { Disp *d = &disp[k], *p; if (done >> k & 1) continue; if (d->ref < 0) { d->X = d->Y = 0; done |= 1 << k; continue; } if (!(done >> d->ref & 1)) continue; p = &disp[d->ref]; size_now(k, &w, &h); size_now(d->ref, &v, &z);
        d->X = d->side == 0 ? p->X + v : d->side == 1 ? p->X - w : p->X + (v - w) / 2; d->Y = d->side == 2 ? p->Y - h : d->side == 3 ? p->Y + z : p->Y + (z - h) / 2;
        for (i = 0; i < ndisp; i++) if (i != k && done >> i & 1 && hits(k, i)) { size_now(i, &v, &z); if (d->side == 0) d->X = disp[i].X + v; else if (d->side == 1) d->X = disp[i].X - w; else if (d->side == 2) d->Y = disp[i].Y - h; else d->Y = disp[i].Y + z; i = -1; } done |= 1 << k; i = -1; }
}
/* the first monitor, seen from the laptop */
static int seen_side(void) { Disp *a = nth(0), *b = nth(1); if (!b) return monitor_side; if (&disp[b->ref < 0 ? 0 : b->ref] == a && b->ref >= 0) return b->side; if (a->ref >= 0 && &disp[a->ref] == b) return a->side ^ 1; arrange(); { int w, h, v, z, x, y; size_now(a - disp, &w, &h); size_now(b - disp, &v, &z); x = b->X * 2 + v - a->X * 2 - w; y = b->Y * 2 + z - a->Y * 2 - h; return (i64)abs(x) * (h + z) >= (i64)abs(y) * (w + v) ? x < 0 : y < 0 ? 2 : 3; } }
/* the screens that there are now, as they stood last time */
static void recall(void) {
    int i, k, n, any = 0, root = own_disp(), m = 0; Known *q; hang(); if (ndisp < 2) return;
    for (i = 0; (k = nth_(i)) >= 0; i++) { Disp *d = &disp[k]; q = kn(d->id, 0); d->ref = !i ? -1 : nth_(i - 1); d->side = i == 1 ? monitor_side : i && d->ref >= 0 && disp[d->ref].side == 1 && i > 1 ? 1 : 0; memset(&d->want, 0, sizeof d->want); d->fit = 0;
        if (q) d->want.w = q->w, d->want.h = q->h, d->want.hz = q->hz, d->fit = q->fit; if (q && q->ref != NOPLACE) { if (i) any = 1; if (q->main) m = i; d->side = q->side; if (!q->ref) d->ref = -1; else for (n = 0; n < ndisp; n++) if (n != k && disp[n].id == q->ref) d->ref = n; } else if (i == 1 && !d->want.w) d->want.w = far_w, d->want.h = far_h; }
    for (n = 0; n < ndisp && disp[root].ref >= 0; n++) root = disp[root].ref; if (disp[root].ref >= 0) root = own_disp(); disp[root].ref = -1;      /* a ring cannot be */
    for (k = 0; k < ndisp; k++) { int a = k; for (n = 0; n < ndisp && a != root && disp[a].ref >= 0; n++) a = disp[a].ref; if (a != root) disp[k].ref = root; } if (any) monitor_main = m; if (monitor_main >= ndisp) monitor_main = 1; monitor_side = seen_side(); arrange();      /* the boot manager may have begun with them beside each other already: then nobody else works the places out */
}
static void remember(void) { int i, k; if (ndisp < 2) { Known *q; if (!ndisp) return; number(); if (disp->up || kn(disp->id, 0)) kn(disp->id, 1)->up = disp->up; if (aside.on) q = kn(disp->id, 1), q->w = disp->want.w, q->h = disp->want.h, q->hz = disp->want.hz, q->fit = disp->fit; return; } for (i = ndisp - 1; i >= 0; i--) { Disp *d; Known *q; k = nth_(i); d = &disp[k]; q = kn(d->id, 1); q->ref = d->ref < 0 ? 0 : disp[d->ref].id; q->side = d->side; q->main = i == monitor_main; q->w = d->want.w; q->h = d->want.h; q->hz = d->want.hz; q->fit = d->fit; q->up = d->up; } monitor_side = seen_side(); }
/* a goes to that side of b. What stood at a stays with the one that a stood at; what was between or behind there makes room */
static void put_at(int a, int side, int b) {
    int i, k, n; Disp *d = &disp[a]; if (a == b || a < 0 || b < 0) return;
    if (d->ref < 0) { for (n = b; disp[n].ref != a && disp[n].ref >= 0; n = disp[n].ref); for (i = 0; i < ndisp; i++) if (i != n && disp[i].ref == a) disp[i].ref = n; disp[n].ref = -1; }
    else for (i = 0; i < ndisp; i++) if (disp[i].ref == a) disp[i].ref = d->ref;
    d->ref = -1; for (k = 0; k < ndisp; k++) if (k != a && disp[k].ref == b && disp[k].side == side) disp[k].ref = a;
    if (disp[b].ref >= 0 && disp[b].side == (side ^ 1)) { d->ref = disp[b].ref; d->side = disp[b].side; disp[b].ref = a; } else d->ref = b, d->side = side;
}
#ifndef BOOTMGR
void monitor_save(void); int pc_kind(void); static void write_known(void);
#endif
void monitor_load(void) {
    char *t = read_file("/system/turned.cfg", 0), *p; int i, k; screen_turned = t && !strncmp(t, "on", 2); free(t); t = read_file("/system/monitor.cfg", 0);
    { char *s = read_file("/system/screens.cfg", 0), *q = s; nknown = 0; while (q && *q && nknown < KNOWN) { Known *k = &known[nknown]; u32 v[9]; int j; for (j = 0; j < 9; j++) { while (*q == ' ') q++; v[j] = *q == '\n' || !*q ? 0 : (u32)strtoul(q, &q, j < 2 ? 16 : 10); } k->id = v[0]; k->ref = v[1]; k->side = v[2] & 3; k->main = v[3] & 1; k->w = v[4]; k->h = v[5]; k->hz = v[6]; k->fit = v[7] < 3 ? v[7] : 0; k->up = v[8] & 1; if (k->id) nknown++; if ((q = strchr(q, '\n'))) q++; } free(s); }
#ifndef BOOTMGR
    if (screen_turned && pc_kind() == 2) { number(); kn(disp[own_disp()].id, 1)->up = 1; screen_turned = 0; if (!sys.readonly) write_file("/system/turned.cfg", "off", 3); write_known(); }      /* up to 2.20 that was for the first screen, whichever it was */
    if (!t && ndisp > 1 && pc_kind() == 2) { int w, h, a, b; Disp *o = &disp[own_disp()], *f = &disp[far_disp()]; if (size_of(o, native_of(o), &w, &h) && size_of(f, native_of(f), &a, &b)) monitor_main = (i64)a * b > (i64)w * h; recall(); wanted = 3; monitor_set(3); monitor_save(); return; }      /* a desktop PC: two monitors stand beside each other, and the larger one comes first */
#endif
    hang(); if (!t) return;
    i = monitor_main; for (p = t; *p; ) { char *e = p; int k; while (*e && *e != ' ' && *e != '\n') e++; if (*e) *e++ = 0; for (k = 0; k < 4; k++) { if (p == t && !strcmp(p, shows[k])) wanted = k; if (!strcmp(p, sides[k])) monitor_side = k; } if (p != t && !strcmp(p, "monitor")) monitor_main = 1; if (*p == '@') { char *q; own_want.w = strtoul(p + 1, &q, 10); own_want.h = *q == 'x' ? strtoul(q + 1, &q, 10) : 0; own_want.hz = *q == '@' ? strtoul(q + 1, 0, 10) : 0; } if (*p >= '0' && *p <= '9') { char *q; far_w = strtoul(p, &q, 10); far_h = *q == 'x' ? strtoul(q + 1, 0, 10) : 0; } p = e; }
    free(t); recall(); for (k = 0; k < ndisp; k++) if (disp[k].want.w) i = -1; if (wanted >= 0 && ndisp > 1 && (wanted != monitor_show || (wanted >= 2 && monitor_main != i))) monitor_set(wanted);
}
/* for the kernel: which ones, and which is the main one */
int monitor_word(void) { return monitor_show + monitor_main * 4; }
void monitor_from(int n) { monitor_show = n & 3; monitor_main = n >> 2 & 7; }
#ifndef BOOTMGR
/* ---- monitor ---- */
static void screen_name(Disp *d, char *o) { int i, k; strcpy(o, d->in ? "the laptop's own" : "no name"); if (d->e) for (i = 54; i < 126; i += 18) { u8 *t = d->e->Edid + i; if (!t[0] && !t[1] && t[3] == 0xFC) { for (k = 0; k < 13 && t[5 + k] >= 32 && t[5 + k] < 127; k++) o[k] = t[5 + k]; o[k] = 0; } } }
const char *monitor_get(void) { return ndisp > 1 ? shows[monitor_show] : 0; }
/* upside down, and back. i: which screen, -1: the laptop's own, or on a desktop PC the one that the keys are on. on -1: the other way round */
static int nr(int k); static int meant(int i) { return i >= 0 ? i : pc_kind() == 2 ? nr(lead) : 0; }
int screen_up(int i) { Disp *d = nth(meant(i)); return d ? turned(d->g) : 0; }
int screen_turn_at(int i, int on) {
    Disp *d; u32 black = 0; i = meant(i); if (!(d = nth(i))) return 0; if (on < 0) on = !turned(d->g); if (on == turned(d->g)) return 1;
    if (d->g->Mode->Info) to_screen(d->g, &black, 0, 0, 0, d->g->Mode->Info->HRes, d->g->Mode->Info->VRes);      /* the edges that no letter covers */
    if (!i && pc_kind() != 2) { screen_turned = on; d->up = 0; if (!sys.readonly) write_file("/system/turned.cfg", on ? "on" : "off", on ? 2 : 3); } else d->up = on;
    keep_known(); invalidate(); redraw(); return 1;
}
void screen_turn(int on) { screen_turn_at(-1, on); }
void screen_up_say(int i, char *o, int n) { Disp *d = nth(i = meant(i)); char m[40]; if (!d) { *o = 0; return; } screen_name(d, m); snprintf(o, n, "%s is %s", !i && pc_kind() != 2 ? "The laptop's screen" : !strcmp(m, "no name") ? "The monitor" : m, turned(d->g) ? "turned upside down" : "the usual way up"); }
/* 0: there is only one. s -1: the next choice */
static void write_known(void) { static char b[KNOWN * 72]; int i, n = 0; for (i = 0; i < nknown; i++) { Known *k = &known[i]; n += sprintf(b + n, "%08x %08x %d %d %d %d %d %d %d\n", k->id, k->ref, k->side, k->main, k->w, k->h, k->hz, k->fit, k->up); } if (!sys.readonly) write_file("/system/screens.cfg", b, n); }
static void keep_known(void) { remember(); write_known(); }
void monitor_save(void) { char b[120]; int n; keep_known(); if (aside.on) return;     /* monitor.cfg is about the firmware's screens */ far_w = far_h = 0; if (nth(1) && monitor_main != 1) far_w = nth(1)->want.w, far_h = nth(1)->want.h; if (ndisp > 1) wanted = monitor_show; else if (wanted < 0) wanted = 0; n = sprintf(b, "%s %s %s", shows[wanted],      /* without a monitor: what is to come when there is one again */
        sides[monitor_side], monitor_main ? "monitor" : "laptop"); if (far_w) n += sprintf(b + n, " %dx%d", far_w, far_h); if (own_want.w) n += sprintf(b + n, " @%dx%d@%d", own_want.w, own_want.h, own_want.hz); if (!sys.readonly) write_file("/system/monitor.cfg", b, n); }
/* screen i goes to that side of screen j; or one step to that side: past what is there */
static void moved(void) { arrange(); remember(); monitor_save(); redraw(); }
void monitor_place(int i, int side, int j) { if (i == j || !nth(i) || !nth(j) || side < 0 || side > 3) return; put_at(nth_(i), side, nth_(j)); moved(); }
void monitor_push(int i, int side) {
    int a = i < 0 ? -1 : nth_(i), k, n; if (a < 0 || ndisp < 2) return; if (disp[a].ref < 0) { for (k = 0; k < ndisp && disp[k].ref != a; k++); if (k == ndisp || disp[k].side == (side ^ 1)) return; put_at(a, side, k); moved(); return; }
    if (disp[a].side == side) { for (n = -1, k = 0; k < ndisp; k++) if (disp[k].ref == a && disp[k].side == side) n = k; if (n < 0) return; put_at(a, side, n); } else put_at(a, side, disp[a].ref); moved();
}
/* this one is the main one from now on */
void monitor_first(int i) { int again = i != monitor_main && nth(i); if (nth(i)) monitor_main = i; if (again) remember(); if (again && apart()) monitor_set(monitor_show); else redraw(); monitor_save(); }
int monitor_use(int s) { static const int next[] = { 3, 0, 1, 2 }; if (ndisp < 2) return 0; if (s < 0) s = next[monitor_show]; if (!monitor_set(s)) return -1; monitor_save(); return 1; }
const char *monitor_side_word(void) { return sides[monitor_side]; }
/* The firmware only looks for screens when its driver starts, so one that was plugged in later is found by starting the driver again.
 * Nobody can see what goes wrong meanwhile: a clock restarts the PC when this does not come back (EFI_BOOT_SERVICES.SetWatchdogTimer) */
static char found_[2000]; static void note(const char *f, ...) { va_list a; int n = (int)strlen(found_); va_start(a, f); vsnprintf(found_ + n, sizeof found_ - n, f, a); va_end(a); }
void monitor_lines(int *in, int *lit); int monitor_wake(int i, char *o);
/* the driver again, for the outputs in a[] (EFI_ACPI_ADR_DEVICE_PATH, UEFI 2.10, 10.3.3.8 and 12.10: a graphics driver lights what the path after its own names), or for those it chooses. dark: the connectors
 * that should come on. Back: which of them did */
static int light(EFI_HANDLE c, u32 *a, int n, int dark) {
    static u8 p[32]; int i, in, lit; char o[60]; EFI_STATUS r; u64 t = ticks_ms(); BS->SetWatchdogTimer(60, 0x10001, 0, 0); BS->DisconnectController(c, 0, 0); for (i = 0; i < 5; i++) if (dark >> i & 1) monitor_wake(i, o);
    p[0] = 2; p[1] = 3; p[2] = 4 + n * 4; p[3] = 0; memcpy(p + 4, a, n * 4); p[4 + n * 4] = 0x7F; p[5 + n * 4] = 0xFF; p[6 + n * 4] = 4; p[7 + n * 4] = 0; r = BS->ConnectController(c, 0, n ? (EFI_DP *)p : 0, 1); screens_find(); monitor_lines(&in, &lit);
    { char now_[300]; int k = snprintf(now_, 300, "answer %llx, %d screens, lines on %02x", r & 0xffff, gop ? ndisp : 0, lit); for (i = 0; i < 5; i++) if (dark >> i & 1) monitor_wake(i, o), k += snprintf(now_ + k, 300 - k, "; %d: %s", i, o);
      note(n ? "asked for" : "asked for nothing special"); for (i = 0; i < n; i++) note(" %08x", a[i]); note(" (%d ms): %s\n", (int)(ticks_ms() - t), now_); }
    return gop ? lit & dark : 0;
}
/* The monitors that sildenOS lights itself: screens like those of the firmware, with one resolution each */
int monitor_light(int i, u64 fb, u64 size, int pitch, DcnPic *o, int max, char *say, int n); void dcn_dark(void); static int own_con;
static GOP_INFO own_i[DCN_PICS]; static EFI_EDID own_e[DCN_PICS]; static DcnPic pics[DCN_PICS]; typedef struct { u32 MaxMode, Mode; GOP_INFO *Info; u64 InfoSize, FbBase, FbSize; } OwnMode; static OwnMode own_m[DCN_PICS];
static EFI_STATUS own_query(void *g, u32 m, u64 *n, GOP_INFO **f) { if (m || EFI_ERR(BS->AllocatePool(4, sizeof **f, (void **)f))) return 1ULL << 63 | 2; **f = *((GOP *)g)->Mode->Info; *n = sizeof **f; return 0; }
static EFI_STATUS own_blt(void *g, u32 *b, int op, u64 sx, u64 sy, u64 dx, u64 dy, u64 w, u64 h, u64 delta) { return 1ULL << 63 | 3; }
static EFI_STATUS own_set(void *g, u32 m) { return m ? 1ULL << 63 | 3 : 0; }
/* the driver has read what monitor k is, and wants to know which mode it is to show */
static void asked(DcnPic *p, int k) { u32 id = ed_id(p->ed); int i; Known *q; for (i = 0; i < k; i++) if (ed_id(pics[i].ed) == ed_id(p->ed)) id++; memset(&p->want, 0, sizeof p->want); if ((q = kn(id, 0))) p->want.w = q->w, p->want.h = q->h, p->want.hz = q->hz; else if (!k) p->want = own_want; }
static int light_self(int dark) {
    GOP_INFO *f; Disp *d; int i, k, n = 0; u64 fb; dcn_ask = asked; if (own_lit || ndisp != 1 || !(f = gop->Mode->Info) || f->PixelFormat > 1 || f->PixelsPerScanLine < 1920) return 0; fb = gop->Mode->FbBase;
    for (i = 0; i < 5 && !n; i++) if (dark >> i & 1) { static char say[2400]; n = monitor_light(i, fb, (u64)f->PixelsPerScanLine * f->VRes * 4, f->PixelsPerScanLine, pics, DCN_PICS, say, sizeof say); own_con = i; note("%s", say); } if (!n) return 0;
    for (k = 0; k < n; k++) { OwnMode *m = &own_m[k]; GOP *g = &own_g[k]; own_i[k] = *f; own_i[k].HRes = pics[k].w; own_i[k].VRes = pics[k].h; own_i[k].PixelsPerScanLine = pics[k].pitch; m->MaxMode = 1; m->Mode = 0; m->Info = &own_i[k]; m->InfoSize = sizeof *f; m->FbBase = fb + pics[k].off; m->FbSize = (u64)pics[k].pitch * pics[k].h * 4;
        *g = *gop; g->QueryMode = own_query; g->SetMode = own_set; *(void **)&g->Mode = m; g->Blt = own_blt; own_e[k].Size = pics[k].size; own_e[k].Edid = pics[k].ed; d = &disp[ndisp++]; memset(d, 0, sizeof *d); d->g = g; d->e = &own_e[k]; }
    own_lit = n; mode_known = 1; disp[0].in = 1; recall(); if (wanted > 0) { side_end(); monitor_show = wanted; lead = lead_for(wanted); gop = disp[lead].g; } if (!use_mode(best_mode())) use_mode(gop->Mode->Mode); if (wc_on && !video_wc()) klog("monitor: not all of its memory is fast\n"); redraw(); return 1;
}
/* ---- the sizes and rates of a screen, for the window and for "monitor size" ----
 * Sizes come from the firmware of the graphics chip, and it runs each of them at a rate of its own: UEFI has no way to ask for another one. The monitor's description says what would be possible.
 * Only a monitor that sildenOS lights itself (dcn.c) has rates to choose from. i: 0 the first screen (the laptop's), 1 the other one */
static void au_mark(void), say_found(void); static MonMode sm_[64];
static int modes_of(Disp *d) { return !d->e ? 0 : own_at(d->g) >= 0 ? dcn_modes(d->e->Edid, d->e->Size, sm_, 64, dcn_many()) : edid_modes(d->e->Edid, d->e->Size, sm_, 64); }
int screen_sizes(int i, int *o, int max) {
    Disp *d = nth(i); int n = 0, k, m, w, h, own; if (!d) return 0; own = own_at(d->g) >= 0; k = own ? modes_of(d) : (int)d->g->Mode->MaxMode;
    for (m = 0; m < k; m++) { int j, at; if (own) w = sm_[m].w, h = sm_[m].h; else if (!size_of(d, m, &w, &h) || w < 800 || h < 600 || (fixed(d->g) && m != (int)d->g->Mode->Mode)) continue; for (j = 0; j < n && (o[j * 2] != w || o[j * 2 + 1] != h); j++); if (j < n || n == max) continue;
        for (at = n; at && (i64)o[at * 2 - 2] * o[at * 2 - 1] < (i64)w * h; at--) o[at * 2] = o[at * 2 - 2], o[at * 2 + 1] = o[at * 2 - 1]; o[at * 2] = w; o[at * 2 + 1] = h; n++; } return n;
}
int screen_rates(int i, int w, int h, int *o, int max) { Disp *d = nth(i); int n = 0, k, m = !d || carded(d->g) ? 0 : modes_of(d); if (d && carded(d->g)) return card_rates(d->g, w, h, o, max); for (k = 0; k < m && n < max; k++) if (sm_[k].w == w && sm_[k].h == h) o[n++] = sm_[k].hz; return n; }
/* what it shows now, what it is made for, and the fastest rate that it lists. hz: a second * 10, 0 not known. Back: 1 its size can be changed, 2 its rate too */
int screen_now(int i, int *w, int *h, int *hz, int *nw, int *nh, int *most) {
    Disp *d = nth(i); int k, m; *w = *h = *hz = *nw = *nh = *most = 0; if (!d || !d->g->Mode->Info) return 0; *w = d->g->Mode->Info->HRes; *h = d->g->Mode->Info->VRes; if (carded(d->g)) { card_now(d->g, hz, &k, nw, nh, most); return 2; } if (!d->e || !edid_native(d->e->Edid, d->e->Size, nw, nh)) size_of(d, native_of(d), nw, nh);
    m = modes_of(d); for (k = 0; k < m; k++) if (sm_[k].hz > *most) *most = sm_[k].hz; if (d->e && (k = edid_fastest(d->e->Edid, d->e->Size) * 10) > *most && k <= 5400) *most = k; *hz = own_at(d->g) >= 0 ? pics[own_at(d->g)].hz : monitor_rate(*w, *h); return own_at(d->g) >= 0 ? 2 : !fixed(d->g) && (side_on || d == &disp[lead]);
}
static int own_again(int j, int w, int h, int hz) {                          /* the monitor that is lit here goes dark, and comes back with another mode; if that does not work with the one from before */
    int show = monitor_show, was = wanted, r; u32 id = 0; Known *q, old; for (r = 0; r < ndisp; r++) if (own_at(disp[r].g) == j) id = disp[r].id; remember(); if (!(q = kn(id, 0))) return 0; old = *q; klog("monitor: %dx%d, %d.%d a second\n", w, h, hz / 10, hz % 10); au_mark(); side_end(); dcn_dark(); own_lit = 0; ndisp = 1; lead = 0; monitor_show = 0; gop = disp[0].g; if (!use_mode(best_mode())) use_mode(gop->Mode->Mode);
    wanted = show; q = kn(id, 1); q->w = w; q->h = h; q->hz = hz; found_[0] = 0; r = light_self(1 << own_con); if (r && (pics[j].w != w || pics[j].h != h)) klog("monitor: the line is too narrow for that, so it is %dx%d\n", pics[j].w, pics[j].h); if (!r) { *kn(id, 1) = old; light_self(1 << own_con); } wanted = was; say_found(); return r;
}
static int slot_of(int k); static void side_swap(int k);
int screen_use(int i, int w, int h, int hz) {
    Disp *d = nth(i); int m, a, b, ok, k; if (!d) return 0; if (carded(d->g)) return card_do(d - disp, w, h, hz, d->fit); if (own_at(d->g) >= 0) return own_again(own_at(d->g), w, h, hz); if (fixed(d->g)) return 0; if (d == &disp[lead]) return set_resolution(w, h); if (!side_on || in_other || (k = slot_of(d - disp)) < 0) return 0;
    if ((m = mode_of(d->g, w, h)) < 0) return 0; ok = m == (int)d->g->Mode->Mode || !EFI_ERR(set_mode(d->g, m)); if (!ok) return 0; if (d->e && m == native_of(d)) w = h = 0; if (d == &disp[side_main]) want_w = w, want_h = h; else d->want.w = w, d->want.h = h, keep_known();
    size_of(d, m, &a, &b); in_other = 1; side_swap(k); sys.xres = a; sys.yres = b; set_font(font_choice); side_swap(k); in_other = 0; redraw(); return 1;
}
int screen_use_as(int i, int w, int h, int hz, int fit) { Disp *d = nth(i); return d && carded(d->g) ? card_do(d - disp, w, h, hz, fit < 0 || fit > 2 ? 0 : fit) : screen_use(i, w, h, hz); }
/* How a smaller size is shown: 0 with black bars, 1 over the whole screen, 2 as it is, in the middle. -1: here that cannot be chosen */
int screen_fit(int i) { Disp *d = nth(i); int f, x; if (!d || !carded(d->g)) return -1; card_now(d->g, &x, &f, &x, &x, &x); return f; }
int screen_fit_use(int i, int f) { Disp *d = nth(i); int x, hz; if (!d || !carded(d->g) || f < 0 || f > 2) return 0; card_now(d->g, &hz, &x, &x, &x, &x); return card_do(d - disp, d->g->Mode->Info->HRes, d->g->Mode->Info->VRes, hz, f) && screen_fit(i) == f; }
/* screen k (of disp) shows something else from now on, and the interface on it is made to fit */
static int card_do(int k, int w, int h, int hz, int fit) {
    Disp *d = &disp[k]; int nw, nh, a, b, x, most, o[32], n, s; if (in_other || !card_use(d->g, w, h, hz, fit)) return 0; card_now(d->g, &hz, &x, &nw, &nh, &most); n = card_rates(d->g, w, h, o, 32); if (n && hz == o[0]) hz = 0;      /* the fastest one: also when it is plugged into something else some day */
    d->fit = fit; d->want.w = w == nw && h == nh && !hz ? 0 : w; d->want.h = d->want.w ? h : 0; d->want.hz = hz; size_now(k, &a, &b); if (!side_on) { use_mode(gop->Mode->Mode); redraw(); return 1; }
    if (k == lead) sys.xres = a, sys.yres = b, set_font(font_choice); else if ((s = slot_of(k)) >= 0) { in_other = 1; side_swap(s); sys.xres = a; sys.yres = b; set_font(font_choice); side_swap(s); in_other = 0; } arrange(); redraw(); return 1;
}
GOP *screen_gop(void) { return gop; } void fb_view(u64 *at, int *w, int *h, int *pitch) { GOP_INFO *f = gop->Mode->Info; *at = f->PixelFormat <= 1 ? gop->Mode->FbBase : 0; *w = f->HRes; *h = f->VRes; *pitch = f->PixelsPerScanLine * 4; }
static int raw_back = 0x500000;
/* These are the screens from now on, and the firmware's are put aside: they show how to come back, and nothing else. Each is lit as it was chosen last time, else as it is made for; one that cannot be lit is left out. How many there are; 0: nothing has changed */
int nv_asks(void); int screens_take(GOP **g, EFI_EDID **e, int n) {
    int i, k = 0, a, b, f, x, first = !aside.on, show = monitor_show; u32 black = 0; Known *q; side_end(); if (first) { memcpy(aside.d, disp, sizeof disp); aside.n = ndisp; aside.lead = lead; aside.show = monitor_show; aside.side = monitor_side; aside.main = monitor_main; aside.on = 1; }
    for (i = 0; i < n; i++) { u32 id = ed_id(e[i]->Edid); card_now(g[i], &x, &f, &a, &b, &x); q = kn(id, 0); if (g[i]->Mode->Mode == ~0u && !(q && q->w && card_use(g[i], q->w, q->h, q->hz, q->fit)) && !card_use(g[i], a, b, q && !q->w ? q->hz : 0, q ? q->fit : 0) && !card_use(g[i], a, b, 0, 0)) continue; g[k] = g[i]; e[k++] = e[i]; }
    if (!k) { if (first) aside.on = 0; if (apart()) use_mode(gop->Mode->Mode); return 0; }
    if (first) { for (i = 0; i < ndisp; i++) if (disp[i].g->Mode->Info->PixelFormat <= 1) to_screen(disp[i].g, &black, 0, 0, 0, disp[i].g->Mode->Info->HRes, disp[i].g->Mode->Info->VRes); raw_back = 0; raw_text(1, "sildenOS is on the screens at the graphics card now."); raw_text(3, nv_asks() ? "Nothing to be seen there? Wait 15 seconds, and it is here again. Later: gpu native screens off, or switch the PC off." : "gpu native screens off brings it back here. If nothing is to be seen there: switch the PC off within 20 seconds, then the next start leaves the card alone."); raw_back = 0x500000; }
    memset(disp, 0, sizeof disp); for (i = 0; i < k; i++) disp[i].g = g[i], disp[i].e = e[i]; ndisp = k; lead = 0; if (first) monitor_main = 0; number(); recall(); if (k == 1 && (q = kn(disp->id, 0))) disp->want.w = q->w, disp->want.h = q->h, disp->want.hz = q->hz, disp->fit = q->fit; for (i = 0; i < k; i++) if (disp[i].want.w && ((int)g[i]->Mode->Info->HRes != disp[i].want.w || (int)g[i]->Mode->Info->VRes != disp[i].want.h)) memset(&disp[i].want, 0, sizeof disp[i].want);
    if (monitor_main >= k) monitor_main = 0; monitor_show = k < 2 ? 0 : first || !show ? 3 : show; lead = lead_for(monitor_show); gop = disp[lead].g; mode_known = 1; use_mode(gop->Mode->Mode); invalidate(); redraw(); klog("cards: sildenOS is on %d of the graphics card's screens\n", k); return k;
}
void screens_back(void) {
    int i; u32 black = 0; if (!aside.on) return; side_end(); aside.on = 0; memcpy(disp, aside.d, sizeof disp); ndisp = aside.n; lead = aside.lead; monitor_show = aside.show; monitor_side = aside.side; monitor_main = aside.main; gop = disp[lead].g; hang(); for (i = 0; i < ndisp; i++) if (disp[i].g->Mode->Info->PixelFormat <= 1) to_screen(disp[i].g, &black, 0, 0, 0, disp[i].g->Mode->Info->HRes, disp[i].g->Mode->Info->VRes);
    mode_known = 1; use_mode(gop->Mode->Mode); invalidate(); redraw(); }
/* Before the firmware's driver has to let go of a card (pass.c): its screens, a bit for each, are screens no more. When others are there (at the board), they go on alone. When not, sildenOS draws into ordinary memory, where
 * nobody sees it, until the card's own screens take over; and if these end, only a new start of the PC brings a picture (nv.c) */
static EFI_STATUS none_query(void *g, u32 m, u64 *n, GOP_INFO **f) { if (m || EFI_ERR(BS->AllocatePool(4, sizeof **f, (void **)f))) return 1ULL << 63 | 2; **f = *((GOP *)g)->Mode->Info; *n = sizeof **f; return 0; }
static EFI_STATUS none_set(void *g, u32 m) { return m ? 1ULL << 63 | 3 : 0; } static EFI_STATUS none_blt(void *g, u32 *b, int op, u64 sx, u64 sy, u64 dx, u64 dy, u64 w, u64 h, u64 delta) { return 1ULL << 63 | 3; }
int screens_blind(void) { return blind; }
int screens_leave(u32 which) {
    static OwnMode m; static GOP g; static GOP_INFO f; int i, k; u64 n; void *p; if (aside.on || !gop) return 0; for (i = k = 0; i < ndisp; i++) k += !(which >> i & 1); if (k == ndisp) return 1;
    if (!k) { f = *gop->Mode->Info; n = (u64)f.HRes * f.VRes * 4; if (!(p = page_alloc(n))) return 0; memset(p, 0, n); side_end(); f.PixelFormat = 1; f.PixelsPerScanLine = f.HRes; memset(&m, 0, sizeof m); m.MaxMode = 1; m.Info = &f; m.InfoSize = sizeof f; m.FbBase = (u64)p; m.FbSize = n; g.QueryMode = none_query; g.SetMode = none_set; g.Blt = none_blt; *(void **)&g.Mode = &m;
        memset(disp, 0, sizeof disp); disp[0].g = &g; ndisp = 1; blind = 1; } else { side_end(); for (i = k = 0; i < ndisp; i++) if (!(which >> i & 1)) disp[k++] = disp[i]; ndisp = k; }
    lead = 0; monitor_show = 0; gop = disp[0].g; hang(); if (!use_mode(blind ? 0 : best_mode())) use_mode(gop->Mode->Mode); invalidate(); redraw(); klog("screens: the card's own are given up, %s\n", blind ? "and there is no other" : "the others go on"); return 1;
}
/* in a panic: the firmware's screen, without asking anybody for memory. Then only raw_text() works */
int screens_panic(void) { u32 black = 0; if (!aside.on) return 0; if (blind) { ndisp = 1; disp[0] = disp[lead]; disp[0].w = 0; lead = 0; aside.on = 0; ox = oy = 0; to_screen(gop, &black, 0, 0, 0, sys.xres, sys.yres); return 1; } gop = aside.d[aside.lead].g; ndisp = 1; disp[0] = aside.d[aside.lead]; disp[0].w = 0; lead = 0; aside.on = 0; ox = oy = 0; sys.xres = gop->Mode->Info->HRes; sys.yres = gop->Mode->Info->VRes; sys.cols = sys.xres / sys.fw; sys.rows = sys.yres / sys.fh; to_screen(gop, &black, 0, 0, 0, sys.xres, sys.yres); return 1; }
/* Something else is on the screens. Who does not say that it is good within that time gets back what was there before */
int cards_lost(void);
int keep_it(int secs) {
    u64 end = ticks_ms() + secs * 1000; extern int *nobreak, brk_flag; int left, was = -1, on = aside.on; ++*nobreak; printf(T_HI "Is it good like this? Y keeps it. Without an answer it goes back." T_TEXT "\n"); while (ticks_ms() < end && on == aside.on) { Key k; if (cards_lost()) { end = ticks_ms() + secs * 1000; k = getkey(100); if (brk_flag || k.key == K_ESC) break; continue; }      /* gone for a moment: the time begins anew when it is there again */
        left = (int)((end - ticks_ms() + 999) / 1000); if (left != was) set_status(C_HI, "Y keeps this picture. It goes back by itself in %d s", was = left), redraw(); k = getkey(200); if (k.ch == 'y' || k.ch == 'Y') { --*nobreak; set_status(C_TEXT, "Ready"); return on == aside.on; } if (brk_flag || k.key == K_ESC || k.ch == 'n' || k.ch == 'N' || k.ch == 3) break; } brk_flag = 0; --*nobreak; set_status(C_TEXT, "Ready"); return 0; }
static int monitor_sizes(void); const char *cards_why(void);
static void say_found(void) { char *q = found_, *e; klog("monitor find:\n"); for (; *q; q = e) { e = strchr(q, '\n'); e = e ? e + 1 : q + strlen(q); klog("%.*s", (int)(e - q), q); } }
static int look_again(void) {
    EFI_GUID gp = {0x4cf5b200,0x68b8,0x4ca5,{0x9e,0xec,0xb2,0x3e,0x3f,0x50,0x02,0x9a}}; EFI_DP *p = proto(disp[lead].h, (EFI_GUID)G_DP); EFI_HANDLE c = 0; int i, w = sys.xres, h = sys.yres;
    if (!disp[lead].h || !p || EFI_ERR(BS->LocateDevicePath(&gp, &p, &c)) || !c) return 0; side_end(); klog("monitor: starting the graphics driver again, %d screens before\n", ndisp);
    int in, lit, dark, got = 0, k; u32 own = 0, a[2]; char o[60]; if (own_lit) dcn_dark(), own_lit = 0; monitor_lines(&in, &lit); dark = in & ~lit;
    { u8 *q = proto(disp[lead].h, (EFI_GUID)G_DP); for (; q[0] != 0x7f && (q[2] | q[3] << 8) >= 4; q += q[2] | q[3] << 8) if (q[0] == 2 && q[1] == 3) { own = *(u32 *)(q + 4); note("this screen is %08x", own); for (i = 8; i < (q[2] | q[3] << 8); i += 4) note(" %08x", *(u32 *)(q + i)); } }
    note("; plugged in %02x, lines on %02x", in, lit); for (i = 0; i < 5; i++) if (dark >> i & 1) { if (monitor_wake(i, o) < 0) dark &= ~(1 << i); note("; %d: %s", i, o); } note("\n");
    BS->SetWatchdogTimer(60, 0x10001, 0, 0); if (EFI_ERR(BS->DisconnectController(c, 0, 0))) { klog("monitor: the driver does not stop\n"); BS->SetWatchdogTimer(0, 0, 0, 0); return 0; }
    k = ndisp; if (dark) got = light(c, a, 0, dark);
    /* by name. The Yoga 6 knows 80010300, but fails beside its own screen, and nothing works after that until its driver has started the usual way: so that comes in between. ACPI 6.5, B.3.2: kind 3 is an outside digital one */
    if (dark && !got && gop && own >> 31 && ndisp <= 1) for (k = 0; k < 4 && !got; k++) { a[0] = k == 3 ? own : (own & 0xFFFF0000) | 0x300 | k << 4; a[1] = (own & 0xFFFF0000) | 0x310; got = light(c, a, k == 3 ? 2 : 1, dark); if (!got) { BS->SetWatchdogTimer(60, 0x10001, 0, 0); BS->DisconnectController(c, 0, 0); BS->ConnectController(c, 0, 0, 1); screens_find(); } }
    if (dark) note("%s\n", got ? "it is on" : "none of the names lights it"); if (dark && !got) { BS->DisconnectController(c, 0, 0); gop = 0; }
    BS->SetWatchdogTimer(60, 0x10001, 0, 0); for (i = 0; i < 3 && !(got && gop); i++) { BS->ConnectController(c, 0, 0, 1); screens_find(); if (gop) break; BS->Stall(500000); } if (!gop) reboot(0); say_found();
    recall(); if (wanted > 0 && ndisp > 1) monitor_show = wanted, lead = lead_for(wanted), gop = disp[lead].g; mode_known = 0; if (!use_mode(best_mode())) use_mode(gop->Mode->Mode); if (wc_on) video_wc(); redraw(); BS->SetWatchdogTimer(0, 0, 0, 0); klog("monitor: %d screens now, %dx%d before, %dx%d now\n", ndisp, w, h, sys.xres, sys.yres); return 1;
}
static int monitor_sizes(void) {
    int i, j, f, s[80], q[32], w, h, hz, nw, nh, most, can, m; char n[40];
    for (i = 0; i < ndisp; i++) if (nth(i)) { can = screen_now(i, &w, &h, &hz, &nw, &nh, &most); if (!hz && can < 2 && monitor_rate(w, h) == 0) { u64 e = ticks_ms() + 1100; while (ticks_ms() < e) { check_break(); BS->Stall(20000); } can = screen_now(i, &w, &h, &hz, &nw, &nh, &most); } screen_name(nth(i), n);
            printf("%d  %s" T_TEXT "  %dx%d", i + 1, n, w, h); if (hz) printf(", %d.%d pictures a second", hz / 10, hz % 10); if ((f = screen_fit(i)) >= 0 && (w != nw || h != nh)) printf(f == 0 ? ", with bars" : f == 1 ? ", over the whole screen" : ", at its real size"); printf(T_SUB "   made for %dx%d", nw, nh); if (most) printf(", up to %d a second", (most + 5) / 10); printf(T_TEXT "\n   "); m = screen_sizes(i, s, 40); for (j = 0; j < m; j++) { printf(" %dx%d", s[j * 2], s[j * 2 + 1]); if (can == 2) { int k, r = screen_rates(i, s[j * 2], s[j * 2 + 1], q, 32); for (k = 0; k < r; k++) printf("%c%d", k ? ',' : '@', (q[k] + 5) / 10); } } printf("\n");
            if (can < 2 && (m = nth(i)->e ? modes_of(nth(i)) : 0)) { printf(T_SUB "    the monitor itself lists:"); for (j = 0; j < m; j++) { if (!j || sm_[j].w != sm_[j - 1].w || sm_[j].h != sm_[j - 1].h) printf(" %dx%d@", sm_[j].w, sm_[j].h); else printf(","); printf("%d", (sm_[j].hz + 5) / 10); } printf(T_TEXT "\n"); } }
        printf(T_SUB "monitor size 1 1920x1080, or 1920x1080@60 where a rate can be chosen. Otherwise the graphics card's firmware sets the rate." T_TEXT "\n"); return 0;
}
int monitor_list(void) { return monitor_sizes(); }
static int nr(int k) { int i; for (i = 0; i < ndisp && nth_(i) != k; i++); return i; }
static const char *monitor_side_say(int s) { return s == 0 ? "to the right of" : s == 1 ? "to the left of" : sides[s]; }
void monitor_report(void), monitor_dock(void); static void au_lost(void);
static int au_light(int dark); extern int monitor_auto; void monitor_auto_set(int on); static int au_was, au_hold, au_fails;
int c_monitor(int c, char **v) {
    int i, r; char n[40];
    if (aside.on && c > 1 && (!strcmp(v[1], "find") || !strcmp(v[1], "dock") || !strcmp(v[1], "report"))) { printf("The screens are on the graphics card now. That is for the processor's graphics: gpu native screens off\n"); return 1; }
    if (c > 1 && !strcmp(v[1], "auto")) { if (c > 2) { if (strcmp(v[2], "on") && strcmp(v[2], "off")) { printf("usage: monitor auto [on | off]\n"); return 1; } monitor_auto_set(v[2][1] == 'n'); } printf("A monitor that is plugged in %s.\n", !monitor_auto ? "waits for: monitor find" : au_hold ? "stays dark, because the PC stopped while one was lit. monitor find, or monitor auto on" : "is switched on by itself"); return 0; }
    if (c > 1 && !strcmp(v[1], "dock")) { if (own_lit) printf("The monitor goes dark for a moment.\n"), redraw(), au_lost(); monitor_dock(); return 0; }
    if (c > 1 && !strcmp(v[1], "report")) monitor_report(), c = 1;
    if (c > 2 && !strcmp(v[1], "turn") && !strcmp(v[2], "auto")) { extern int fold_auto; void fold_set(int); void fold_line(char *, int); char b[400]; if (c > 3) fold_set(strcmp(v[3], "off") != 0); fold_line(b, sizeof b); printf("The picture %s when the laptop is folded.\n" T_SUB "%s" T_TEXT "\n", fold_auto ? "turns by itself" : "does not turn by itself", b); return 0; }
    if (c > 2 && !strcmp(v[1], "turn") && !strcmp(v[2], "hub")) { void hub_report(int, int); hub_report(c > 4 ? atoi(v[3]) : -1, c > 4 ? atoi(v[4]) : 0); return 0; }
    if (c > 2 && !strcmp(v[1], "turn") && !strcmp(v[2], "watch")) { void fold_watch(int); i = c > 3 ? atoi(v[3]) : 40; if (i < 5 || i > 300) i = 40; printf("For %d seconds: fold the laptop into a tent, wait 5 seconds, into a tablet, wait again, and open it again.\n", i); redraw(); fold_watch(i); return 0; }
    if (c > 2 && !strcmp(v[1], "turn") && !strcmp(v[2], "report")) { void fold_report(void); fold_report(); return 0; }
    if (c > 1 && !strcmp(v[1], "turn")) { int at = c > 2 && v[2][0] > '0' && v[2][0] < '6' && !v[2][1] ? v[2][0] - '1' : -1, k = at < 0 ? 2 : 3, on = c <= k ? -1 : !strcmp(v[k], "on") ? 1 : !strcmp(v[k], "off") ? 0 : -2; char s[100]; if (on == -2 || c > k + 1) { printf("usage: monitor turn [1 | 2] [on | off]\n       monitor turn auto [on | off] | report | watch | hub\n"); return 1; } if (!screen_turn_at(at, on)) { printf("There is no screen %d.\n", at + 1); return 1; } screen_up_say(at, s, sizeof s); printf("%s.\n", s); return 0; }
    if (c > 1 && !strcmp(v[1], "find")) {
        int in, lit, k; found_[0] = 0; monitor_lines(&in, &lit); if (own_lit) { printf("The monitor is on already.\n"); return 0; }
        if (in & ~(lit & ~au_was)) { printf("Lighting the monitor ...\n"); redraw(); k = au_light(in & ~(lit & ~au_was)); printf("%s", found_); if (k) { printf(T_OK "The monitor is on." T_TEXT " Should it be dark all the same, a photo of this helps.\n"); au_hold = 0; return 0; } au_fails = 9; printf(T_GW "That did not work. The firmware can try once more." T_TEXT "\n"); }
        printf(T_HI "Every screen goes dark, for up to half a minute. Press Enter when you can read this again; without it the PC restarts after 20 seconds." T_TEXT "\n" "Save your work first. Go on? (y/n) "); redraw(); { Key k = getkey(-1); printf("\n"); if (k.ch != 'y' && k.ch != 'Y') return 0; }
        if (!look_again()) { printf(T_BAD "The firmware does not let its graphics driver start again. Plug the monitor in, then restart the PC." T_TEXT "\n"); return 1; }
        printf("%s" T_HI "Can you read this? Press Enter within 20 seconds." T_TEXT "\n", found_); redraw(); { u64 e = ticks_ms() + 20000; for (;;) { Key k = getkey(1000); if (k.ch == '\n') break; if (ticks_ms() > e) reboot(0); } }
    } else if (c > 1 && !strcmp(v[1], "window")) { win_open("screens", 0); return 0;
    } else if (c > 1 && !strcmp(v[1], "size")) {                      /* monitor size [1 | 2] [2560x1440[@60]] */
        int at = c > 2 && v[2][0] >= '1' && v[2][0] <= '5' && !v[2][1] ? v[2][0] - '1' : -1, j, q[32], w, h, hz, m; char *p = c > 3 && at >= 0 ? v[3] : c > 2 && at < 0 ? v[2] : 0, *z;
        if (p) { if (at < 0) at = &disp[lead] == nth(1); w = strtoul(p, &z, 10); h = *z == 'x' ? strtoul(z + 1, &z, 10) : 0; hz = *z == '@' ? strtoul(z + 1, 0, 10) * 10 : 0; m = screen_rates(at, w, h, q, 32); for (j = 0; j < m && abs(q[j] - hz) > 9; j++); hz = j < m ? q[j] : m && !hz ? q[0] : hz;
            if (nth(at) && carded(nth(at)->g)) { int a[6]; screen_now(at, &a[0], &a[1], &a[2], &a[3], &a[4], &a[5]); if (!screen_use(at, w, h, hz)) { printf(T_BAD "%s." T_TEXT " What it has: monitor size\n", *cards_why() ? cards_why() : "This screen has no such size or rate"); return 1; } if (keep_it(15)) monitor_save(), printf("Kept.\n"); else if (aside.on) screen_use(at, a[0], a[1], a[2]), printf("It is as it was before.\n"); return 0; }
            if (!screen_use(at, w, h, hz)) { printf(T_BAD "This screen does not take %s here." T_TEXT " What it has: monitor size\n", p); return 1; } monitor_save(); settings_save(); }
        return monitor_sizes();
    } else if (c > 1 && !strcmp(v[1], "scale")) {                     /* monitor scale [1 | 2] [bars | fill | real] */
        static const char *const how[] = { "bars", "fill", "real" }; int at = c > 2 && v[2][0] >= '1' && v[2][0] <= '5' && !v[2][1] ? v[2][0] - '1' : -1, f, was; char *p = c > 3 && at >= 0 ? v[3] : c > 2 && at < 0 ? v[2] : 0; if (at < 0) for (at = 0; nth(at) && nth(at) != &disp[lead]; at++); was = screen_fit(at); if (was < 0) { printf("Only for screens on the graphics card's own connectors: gpu native screens\n"); return 1; }
        if (!p) { printf("A smaller size is shown %s.\n" T_SUB "monitor scale bars | fill | real    with black bars, over the whole screen, or at its real size in the middle" T_TEXT "\n", was == 1 ? "over the whole screen, whatever shape it has" : was == 2 ? "as it is, in the middle" : "as large as it goes in its own shape, with black bars"); return 0; }
        for (f = 0; f < 3 && strcmp(p, how[f]); f++); if (f == 3) { printf("usage: monitor scale [1 | 2] [bars | fill | real]\n"); return 1; } if (!screen_fit_use(at, f)) { printf(T_BAD "The card does not enlarge a picture here" T_TEXT ", so it stays at its real size.\n"); return 1; } if (keep_it(15)) monitor_save(), printf("Kept.\n"); else if (aside.on) screen_fit_use(at, was), printf("It is as it was before.\n"); return 0;
    } else if (c > 1 && !strcmp(v[1], "swap")) { if (!side_on) { printf("The screens are not beside each other: monitor beside\n"); return 1; } side_exchange(-1); return 0;
    } else if (c > 2 && !strcmp(v[1], "main") && (!strcmp(v[2], "laptop") || !strcmp(v[2], "monitor") || (v[2][0] > '0' && v[2][0] < '6' && !v[2][1]))) { i = v[2][0] == 'l' ? 0 : v[2][0] == 'm' ? 1 : v[2][0] - '1'; if (ndisp < 2 && i < 2) { int k; monitor_main = i; for (k = 0; k < nknown; k++) known[k].main = known[k].id != 1 ? i : !i; monitor_save(); printf("There is only one screen now. This is how it will be with a monitor.\n"); return 0; } else if (!nth(i)) { printf("There is no screen %d.\n", i + 1); return 1; } else monitor_first(i); }
    else if (c > 2 && v[1][0] > '0' && v[1][0] < '6' && !v[1][1]) {      /* monitor 3 right of 2 */
        int side = -1, j = v[1][0] == '1'; for (i = 0; i < 4; i++) if (!strcmp(v[2], sides[i])) side = i; for (i = 3; i < c; i++) if (v[i][0] > '0' && v[i][0] < '6' && !v[i][1]) j = v[i][0] - '1'; i = v[1][0] - '1'; if (side < 0 || i == j) { printf("usage: monitor 3 right of 2   (left, right, above, below; the numbers are in: monitor)\n"); return 1; } if (!nth(i) || !nth(j)) { printf("There is no screen %d.\n", (nth(i) ? j : i) + 1); return 1; } if (monitor_show != 3 && !apart()) monitor_set(3); monitor_place(i, side, j); }
    else if (c > 1) { int side = -1; for (i = 0; i < 4; i++) if (!strcmp(v[c > 2 && !strcmp(v[1], "beside") ? 2 : 1], sides[i])) side = i; for (i = 0; i < 4 && strcmp(v[1], shows[i]); i++); if (side >= 0) i = 3; if (i == 4 || (c > 2 && side < 0)) { printf("usage: monitor [both | beside [left | right | above | below] | only | laptop | main laptop | main monitor | swap | size | scale | window | turn | find | report]\n"); return 1; }
        if (side >= 0 && side_on) { monitor_place(1, side, 0); r = 1; } else { if (side >= 0 && ndisp > 1) monitor_place(1, side, 0); if (ndisp < 2) { if (side >= 0) { int k; monitor_side = side; for (k = 0; k < nknown; k++) if (known[k].ref == 1) known[k].side = side; } wanted = i; monitor_save(); printf("There is only one screen now. This is how it will be with a monitor.\n"); return 0; } r = monitor_use(i); } if (r <= 0) { printf(r ? T_BAD "That screen does not take a picture." T_TEXT "\n" : T_GW "There is only one screen. After plugging one in: monitor find, or restart the PC." T_TEXT "\n"); return 1; } }
    for (i = 0; i < ndisp; i++) { Disp *d = &disp[i]; int w = 0, h = 0; screen_name(d, n); size_of(d, native_of(d), &w, &h); printf("%s%d %-17s" T_TEXT "%-9s made for %dx%d, ", i == lead ? T_HI "> " : "  ", nr(i) + 1, n, d->in ? "built in" : "monitor", w, h); if (i == lead) printf("shows %dx%d\n", sys.xres, sys.yres); else if (d->w) printf(d->w == sys.xres && d->ht == sys.yres ? "shows the same\n" : "shows the same as %dx%d\n", d->w, d->ht); else if (slot_of(i) >= 0) printf("shows %dx%d, something of its own\n", d->g->Mode->Info->HRes, d->g->Mode->Info->VRes); else printf("dark\n"); if (turned(d->g)) printf(T_SUB "    its picture is turned upside down" T_TEXT "\n"); }
    { extern int fb_faults; if (fb_faults) printf(T_GW "%d times a place in the picture could not be written: log drawing" T_TEXT "\n", fb_faults); }
    if (side_on && ndisp > 2) { char o[40]; int k; for (i = 0; (k = nth_(i)) >= 0; i++) if (disp[k].ref >= 0) { screen_name(&disp[k], n); screen_name(&disp[disp[k].ref], o); printf("%d stands %s %d\n", i + 1, monitor_side_say(disp[k].side), nr(disp[k].ref) + 1); } screen_name(nth(monitor_main), n); printf("The main screen is %d, %s.\n", monitor_main + 1, n); }
    else if (side_on && pc_kind() == 2) { char o[40]; screen_name(nth(1), n); screen_name(nth(0), o); printf("%s stands %s %s; the main screen is %s.\n", n, monitor_side == 0 ? "to the right of" : monitor_side == 1 ? "to the left of" : sides[monitor_side], o, monitor_main ? n : o); }
    else if (side_on) printf("The monitor stands %s the laptop; the main screen is the %s.\n", monitor_side == 0 ? "to the right of" : monitor_side == 1 ? "to the left of" : sides[monitor_side], monitor_main ? "monitor" : "laptop's");
    printf(T_SUB "monitor window  a picture of them, to move them about: Start+Shift+M\nmonitor both | beside | only | laptop    Start+M takes the next one\nmonitor left | right | above | below     where the monitor stands; several: monitor 3 right of 2\nmonitor main laptop | monitor | 3, monitor swap\nmonitor size    the sizes and rates of each screen, and another one\nmonitor scale   how a smaller size is shown, on the graphics card's own screens\nmonitor turn    a screen upside down, and back: Start+T; another one: monitor turn 2\nmonitor find    one that stays dark; monitor auto on | off: by itself\nmonitor report  what the graphics chip says about its connectors" T_TEXT "\n"); return 0;
}
/* ---- by itself ----
 * A monitor is lit when it is plugged in, and at the start before the login page, so that everything comes up where it was last time. When it goes, everything moves to the laptop.
 * Should the PC stop while that happens, or within 20 seconds after it, the next start leaves it dark, the one after tries once more, and then it stays off until somebody asks:
 * monitor-auto.cfg says "on", "off", "trying", "skipped", "trying again" or "failed" */
#define AUTOF "/system/monitor-auto.cfg"
extern int locked; int monitor_auto = 1; static int au_hold, au_again, au_fails, au_gone, au_seen, au_was; static u64 au_ok, au_next;
static void au_note(const char *s) { if (!sys.readonly) write_note(AUTOF, s); }
static void au_mark(void) { au_note(au_again ? "trying again\n" : "trying\n"); au_ok = ticks_ms() + 20000; }
static void au_good(void) { au_ok = 0; au_again = au_hold = 0; au_note(monitor_auto ? "on\n" : "off\n"); }
void monitor_auto_set(int on) { monitor_auto = on; au_fails = au_seen = 0; au_good(); }
static int au_light(int dark) { int r; au_mark(); found_[0] = 0; r = light_self(dark); if (r) au_was |= 1 << own_con, au_gone = au_fails = 0; else au_ok = 1; say_found(); klog(r ? "monitor: lit by itself, %s\n" : "monitor: not lit\n", shows[monitor_show]); return r; }
/* what is plugged in and dark. A line that was lit here may still count as lit after the cable was pulled out */
static int au_dark(void) { int in, lit; monitor_lines(&in, &lit); return in & ~(lit & ~au_was); }
/* of these, where a monitor answers: a dock may have none, or one that is switched on later */
static int au_there(int d) { int i; char o[60]; for (i = 0; i < 5; i++) if (d >> i & 1 && monitor_wake(i, o) != 1) d &= ~(1 << i); return d; }
/* at the start, behind the splash screen */
int monitor_start(void) {
    char *t = read_file(AUTOF, 0), *q; int d; if (t) { if ((q = strpbrk(t, "\r\n"))) *q = 0; monitor_auto = strcmp(t, "off") != 0; if (!strcmp(t, "trying")) au_hold = 1, au_note("skipped\n"); else if (!strcmp(t, "skipped")) au_again = 1; else if (!strcmp(t, "trying again") || !strcmp(t, "failed")) au_hold = 2, au_note("failed\n"); free(t); }
    if (au_hold) klog("monitor: the PC stopped while one was lit; it stays dark in this start\n"); if (!monitor_auto || au_hold || ndisp != 1 || !(d = au_there(au_dark()))) return 0; return au_light(d);
}
/* something was plugged in or pulled out behind the dock: all of them go dark for a moment, and those that are there come back */
int dcn_moved(void); static void au_other(void) { int show = monitor_show, was = wanted; klog("monitor: something else is at the dock now\n"); au_mark(); dcn_dark(); side_end(); own_lit = 0; ndisp = 1; lead = 0; monitor_show = 0; gop = disp[0].g; if (!use_mode(best_mode())) use_mode(gop->Mode->Mode); wanted = show; found_[0] = 0; if (!light_self(1 << own_con)) au_seen = 0, set_status(C_TEXT, "The monitor is gone: everything is on the laptop again"); wanted = was; say_found(); redraw(); }
static void au_lost(void) {
    klog("monitor: unplugged\n"); dcn_dark(); side_end(); own_lit = 0; au_seen = 0; ndisp = 1; lead = 0; monitor_show = 0; gop = disp[0].g; if (!use_mode(best_mode())) use_mode(gop->Mode->Mode); redraw(); set_status(C_TEXT, "The monitor is gone: everything is on the laptop again");
}
/* from getkey() */
void monitor_tick(void) {
    static u64 at; static int told; u64 t = ticks_ms(); int in, lit, d; if (sys.safemode || sys.installer || t - at < 700 || aside.on) return; at = t; if (au_ok && t > au_ok) au_good();
    if (au_hold && !told && !screen_hold && !locked) { told = 1; set_status(C_GW, "The PC stopped while a monitor was switched on, so it stays dark %s: monitor find tries it", au_hold > 1 ? "from now on" : "this time"); }
    if (own_lit) { monitor_lines(&in, &lit); if (in >> own_con & 1) au_gone = 0; else if (++au_gone > 2) { au_lost(); return; }      /* a dock may let go of the line for a moment */
        { static u64 look_at, last; static int times; if (dcn_many() && dcn_moved()) look_at = t + 2000; if (look_at && t > look_at && !screen_hold) { look_at = 0; if (t - last > 60000) times = 0; last = t; if (++times < 4) au_other(); } } return; }
    if (!monitor_auto || au_hold || screen_hold || locked || ndisp != 1) return; if (!(d = au_dark())) { au_seen = au_fails = 0; return; } if (d != au_seen) { au_seen = d; au_fails = 0; au_next = t + 1400; return; }
    if (t < au_next || au_fails > 3) return; if (!(d = au_there(d))) { au_next = t + 5000; return; } if (au_light(d)) set_status(C_TEXT, monitor_show == 3 ? "A monitor: it is beside the laptop as before. Start+Shift+M arranges the screens" : "A monitor. Start+M changes what it shows, Start+Shift+M arranges the screens"), redraw(); else au_next = ticks_ms() + 4000 * ++au_fails;
}
/* before the PC restarts or goes off: the firmware finds the line as it left it */
void nv_leave(void); void monitor_bye(void) { nv_leave(); if (au_ok) au_good(); if (own_lit) dcn_dark(), own_lit = 0; }
#endif

#ifndef BOOTMGR
/* ---- smooth scrolling ----
 * Everything here is made of whole characters, so text can only move by whole lines. For fingers, a tab may say which part
 * of it scrolls: scroll_begin(), draw the lines from one above it to one below it, scroll_end(). While it is being
 * scrolled, that part is shown moved by some pixels, up to half a line up or down (sa.s), with the extra lines at the edges.
 * The tab itself still gets K_WHEELUP and K_WHEELDOWN for whole lines. What is drawn there after scroll_end() stays in place. */
static struct { Rect r; int on, open, top, lo, hi, s, pend, pos, tab, fw, fh, cap; u64 at, moved; Cell *mv; } sa;       /* s and pos: 1/256 pixel */
static struct { u32 *px, *dk; } pr[300]; static Cell *pc; static u32 *pmem; static int pane, pcap; static u32 fr_n, fr_us, fr_max, zo_n, zo_us, zo_max; static Rect clip0;
static int unit_(void) { return sys.fh * 256; }
void scroll_begin(Rect r, int top, int lo, int hi) {
    int i, n = (r.h + 2) * r.w, m = top - sa.top;
    sa.open = 0; clip0 = tile_clip; if (tile_on && (tile_back || r.x < tile_clip.x || r.y <= tile_clip.y || r.x + r.w > tile_clip.x + tile_clip.w || r.y + r.h >= tile_clip.y + tile_clip.h)) { fill(r, ' ', C_TEXT, C_BACK); if (r.y > tile_clip.y) tile_clip.h -= r.y - tile_clip.y, tile_clip.y = r.y; if (r.y + r.h < tile_clip.y + tile_clip.h) tile_clip.h = r.y + r.h - tile_clip.y; return; }      /* only the window with the keys moves smoothly */
    if (r.w < 1 || r.h < 1 || r.h > 290 || r.x < 0 || r.y < 1 || r.x + r.w > sys.cols || r.y + r.h >= sys.rows) return;
    if (!sa.mv || memcmp(&sa.r, &r, sizeof r) || sa.tab != sys.tab || sa.fh != sys.fh || sa.fw != sys.fw) {
        if (n > sa.cap) { free(sa.mv); sa.mv = malloc((sa.cap = n) * sizeof *sa.mv); }
        if (pane) memset(shown, 0xff, sys.cols * sys.rows * sizeof(Cell)); pane = 0; free(pmem); free(pc); pmem = 0; pc = 0; sa.r = r; sa.s = sa.pend = 0; sa.tab = sys.tab; sa.fh = sys.fh; sa.fw = sys.fw;
    } else {
        sa.s = sa.pend && m ? sa.pos - m * unit_() : m || sa.pend ? 0 : sa.s; if (sa.s > unit_() || sa.s < -unit_()) sa.s = 0; sa.pend = 0;
        if (pc && m && m > -r.h && m < r.h) {                                         /* the lines drawn before are still good, one place on */
            static u32 *t[600]; int k = r.h + 2, c = r.w * (int)sizeof(Cell); static Cell *cc; static int ccn; if (ccn < n) { free(cc); cc = malloc((ccn = n) * sizeof *cc); }
            for (i = 0; i < k; i++) t[i * 2] = pr[i].px, t[i * 2 + 1] = pr[i].dk; memcpy(cc, pc, n * sizeof *cc);
            for (i = 0; i < k; i++) { int f = ((i + m) % k + k) % k; pr[i].px = t[f * 2]; pr[i].dk = t[f * 2 + 1]; memcpy(pc + i * r.w, cc + f * r.w, c); }
        }
    }
    for (i = 0; i < n; i++) sa.mv[i].ch = ' ', sa.mv[i].fg = C_TEXT, sa.mv[i].bg = C_BACK;
    fill(r, ' ', C_TEXT, C_BACK); sa.top = top; sa.lo = lo < top ? lo : top; sa.hi = hi > top ? hi : top; sa.on = sa.open = 1;
}
void pane_forget(void) { free(pmem); free(pc); pmem = 0; pc = 0; pane = 0; }                  /* other colours or another font */
void scroll_end(void) { sa.open = 0; if (tile_on) tile_clip = clip0; }
void scroll_off(void) { sa.on = sa.open = 0; }                                       /* before a tab draws itself: perhaps it has no such part */
void scroll_still(void) { sa.s = sa.pend = 0; }
int scroll_in(int x, int y) { return sa.on && sa.tab == sys.tab && x >= sa.r.x && x < sa.r.x + sa.r.w && y >= sa.r.y && y < sa.r.y + sa.r.h; }
/* d: how far to go, in 1/256 pixel. Gives the number of whole lines that the tab has to move on by, if any. -1000000: wait, 1000000: the end is reached */
int scroll_feed(int d) {
    i64 ns = (i64)sa.s + d, a = (i64)(sa.lo - sa.top) * unit_(), b = (i64)(sa.hi - sa.top) * unit_(); int n, u = unit_(), end = 0; u64 t = ticks_ms();
    if (sa.pend) { if (t - sa.at > 300) { sa.s = sa.pend = 0; sa.on = 0; } return -1000000; }
    if (ns < a) ns = a, end = d < 0; if (ns > b) ns = b, end = d > 0; sa.moved = t;
    if (ns > (i64)u * sys.rows) ns = (i64)u * sys.rows; if (ns < -(i64)u * sys.rows) ns = -(i64)u * sys.rows;
    n = (int)((ns + (ns < 0 ? -u / 2 : u / 2)) / u);
    if (!n) { sa.s = (int)ns; return end ? 1000000 : 0; }
    sa.pend = 1; sa.pos = (int)ns; sa.at = t; return n;
}
/* how far it is to a line, in 1/256 pixel, and the middle of the part that scrolls */
int scroll_way(int line, int *x, int *y) {
    i64 d; if (!sa.on || sa.tab != sys.tab) return -2000000000; *x = sa.r.x + sa.r.w / 2; *y = sa.r.y + sa.r.h / 2; if (line < sa.lo) line = sa.lo; if (line > sa.hi) line = sa.hi;
    d = (i64)(line - sa.top) * unit_() - (sa.pend ? sa.pos : sa.s); return d > 1000000000 ? 1000000000 : d < -1000000000 ? -1000000000 : (int)d;
}
/* the fingers are gone: on to the nearest whole line. 1: still on the way */
int scroll_settle(void) { if (!sa.on || sa.pend || !sa.s) return 0; sa.moved = ticks_ms(); sa.s = sa.s * 3 / 4; if (sa.s < 256 && sa.s > -256) sa.s = 0; return 1; }
/* the line that is shown at a place on the screen (in pixels) */
int scroll_row(int x, int y, int py_) { int l; if (!scroll_in(x, y) || !sa.s) return y; l = (py_ + (sa.s >> 8)) / sys.fh; return l < sa.r.y ? sa.r.y : l >= sa.r.y + sa.r.h ? sa.r.y + sa.r.h - 1 : l; }
void scroll_stats(void) { if (fr_n) printf(T_SUB "%-12s" T_TEXT "%d pictures, %d.%d ms each, at most %d.%d ms\n", "scrolling", fr_n, fr_us / fr_n / 1000, fr_us / fr_n / 100 % 10, fr_max / 1000, fr_max / 100 % 10);
    if (zo_n) printf(T_SUB "%-12s" T_TEXT "%d pictures, %d.%d ms each, at most %d.%d ms\n", "zooming", zo_n, zo_us / zo_n / 1000, zo_us / zo_n / 100 % 10, zo_max / 1000, zo_max / 100 % 10); }
#endif

/* ---- character grid ---- */
Rect rect(int x, int y, int w, int h) { Rect r; r.x = x; r.y = y; r.w = w; r.h = h; return r; }
#ifndef BOOTMGR
#include "termpic.h"
#define INK_(k, no) ((k) < C_ALL || IS_PIC(ch) ? (k) : (no))      /* a cell of a picture has its row and column there */
#else
#define INK_(k, no) ((k) < C_ALL ? (k) : (no))
#endif
void put(int x, int y, int ch, int fg, int bg) {
    Cell *c;
#ifndef BOOTMGR
    if (sa.open && x >= sa.r.x && x < sa.r.x + sa.r.w && y >= sa.r.y - 1 && y <= sa.r.y + sa.r.h) {
        c = sa.mv + (y - sa.r.y + 1) * sa.r.w + x - sa.r.x; c->ch = ch; c->fg = INK_(fg, C_TEXT); c->bg = INK_(bg, C_BACK); if (y < sa.r.y || y == sa.r.y + sa.r.h) return;
    }
#endif
#ifndef BOOTMGR
    if (tile_on && (x < tile_clip.x || y < tile_clip.y || x >= tile_clip.x + tile_clip.w || y >= tile_clip.y + tile_clip.h)) return;
#endif
    if (x < 0 || y < 0 || x >= sys.cols || y >= sys.rows) return;
    c = scr + y * sys.cols + x; c->ch = ch; c->fg = INK_(fg, C_TEXT); c->bg = INK_(bg, C_BACK);
}
void fill(Rect r, int ch, int fg, int bg) { int x, y; for (y = r.y; y < r.y + r.h; y++) for (x = r.x; x < r.x + r.w; x++) put(x, y, ch, fg, bg); }
int utf8_next(const char **s) {
    const u8 *p = (const u8 *)*s; int c = *p++;
    if (c >= 0xE0 && (p[0] & 0xC0) == 0x80 && (p[1] & 0xC0) == 0x80) c = (c & 15) << 12 | (p[0] & 63) << 6 | (p[1] & 63), p += 2;
    else if (c >= 0xC0 && (p[0] & 0xC0) == 0x80) c = (c & 31) << 6 | (p[0] & 63), p++;
    *s = (const char *)p; return c;
}
int text(int x, int y, int fg, int bg, const char *f, ...) {
    char b[1024]; const char *s = b; va_list ap; int c;
    va_start(ap, f); vsnprintf(b, sizeof b, f, ap); va_end(ap);
    while (*s) { c = utf8_next(&s); if (c == 1 && *s) { fg = *s++ - 'a'; continue; } put(x++, y, c, fg, bg); }
    return x;
}
void box(Rect r, int fg, int bg, const char *title) {
    int i;
    for (i = 1; i < r.w - 1; i++) put(r.x + i, r.y, 0x2500, fg, bg), put(r.x + i, r.y + r.h - 1, 0x2500, fg, bg);
    for (i = 1; i < r.h - 1; i++) put(r.x, r.y + i, 0x2502, fg, bg), put(r.x + r.w - 1, r.y + i, 0x2502, fg, bg);
    put(r.x, r.y, 0x250c, fg, bg); put(r.x + r.w - 1, r.y, 0x2510, fg, bg);
    put(r.x, r.y + r.h - 1, 0x2514, fg, bg); put(r.x + r.w - 1, r.y + r.h - 1, 0x2518, fg, bg);
    if (title && *title) text(r.x + 2, r.y, C_HI, bg, " %s ", title);
}
#ifndef BOOTMGR
/* The mouse pointer: an arrow in one solid colour, the theme's accent (C_GW), with an outline in the background colour.
 * Every character is one block: # outline, o the colour. The tip is at the top left. */
static const char *arrow[] = {
    "#...........",
    "##..........",
    "#o#.........",
    "#oo#........",
    "#ooo#.......",
    "#oooo#......",
    "#ooooo#.....",
    "#oooooo#....",
    "#ooooooo#...",
    "#oooooooo#..",
    "#ooooooooo#.",
    "#oooooo#####",
    "#ooo#oo#....",
    "#oo##oo#....",
    "#o#..#oo#...",
    "##...#oo#...",
    "#.....##...." };
#define AH ((int)(sizeof arrow / sizeof *arrow))
#define AW 12
static int ax, ay, ak, aon;                                         /* where the arrow is on the screen now, block size */
int pointer_pixel(int *x, int *y), linux_bare(int x, int y);
static void arrow_dirty(void) {                                      /* the cells under it must be drawn again */
    int x, y, x1 = (ax + (AW + 1) * ak) / sys.fw, y1 = (ay + (AH + 1) * ak) / sys.fh;
    if (aon) for (y = ay < 0 ? 0 : ay / sys.fh; y <= y1 && y < sys.rows; y++) for (x = ax < 0 ? 0 : ax / sys.fw; x <= x1 && x < sys.cols; x++) *(u32 *)(shown + y * sys.cols + x) = 0xffffffff;
}
static void arrow_place(void) {
    int x = 0, y = 0, k = sys.fh >= 48 ? 4 : sys.fh >= 32 ? 3 : sys.fh >= 20 ? 2 : 1, on = !sys.safemode && !in_other && pointer_pixel(&x, &y) && !linux_bare(x, y);
    x -= k; y -= k;                                                  /* the tip of the coloured part, inside the outline */
    if (on == aon && (!on || (x == ax && y == ay && k == ak))) return;
    arrow_dirty(); aon = on; ax = x; ay = y; ak = k; arrow_dirty();
}
/* put the part of the arrow that falls on this piece of the screen (x0, y0, w wide, h high) into its pixels */
static void arrow_over(u32 *d, int x0, int y0, int w, int h, const u32 *pal) {
    int r, c, i, j;
    if (!aon || x0 >= ax + (AW + 1) * ak || x0 + w <= ax || y0 >= ay + (AH + 1) * ak || y0 + h <= ay) return;
    for (r = 0; r < AH; r++) for (c = 0; c < AW; c++) {
        char a = arrow[r][c]; u32 col; int px = ax + c * ak - x0, py = ay + r * ak - y0;
        if (a == '.') continue;
        col = pal[a == '#' ? C_BACK : C_GW];
        for (j = 0; j < ak; j++) if (py + j >= 0 && py + j < h) for (i = 0; i < ak; i++) if (px + i >= 0 && px + i < w) d[(py + j) * w + px + i] = col;
    }
}
#endif
/* what is on the screen at a cell, for select.c */
int cell_at(int x, int y) { return x < 0 || y < 0 || x >= sys.cols || y >= sys.rows ? 0 : scr[y * sys.cols + x].ch; }
#ifndef BOOTMGR
int select_row(int y, int *x0, int *x1);
int popup_at(int x, int y);
static Cell *lit; static int litn;
/* the row with the highlighted cells in other colours; the grid itself stays as it was drawn */
static Cell *lit_row(int y) {
    int a, b, x; Cell *r = scr + y * sys.cols;
    if (in_other || !select_row(y, &a, &b)) return r;
    if (litn < sys.cols) { free(lit); lit = malloc((litn = sys.cols) * sizeof *lit); }
    memcpy(lit, r, sys.cols * sizeof *lit); for (x = a < 0 ? 0 : a; x <= b && x < sys.cols; x++) if (!popup_at(x, y)) if (lit[x].ch != 0xFFFE && !IS_PIC(lit[x].ch)) lit[x].fg = C_BACK, lit[x].bg = C_HI;
    return lit;
}
#endif
#ifndef BOOTMGR
/* n pixels (4 or more): what is in s, mixed with the colour ink as cov says, goes to d. That is ((256 - c) * s + c * ink) / 256 with c = cov, and 256 for 255; the last four may be done twice.
 * .byte 0x0f,0x28: movaps from one register to another, which TinyCC does not know */
void soft_row(u32 *d, const u32 *s, const u8 *cov, i64 n, u32 ink);
asm(".text\n.globl soft_row\nsoft_row:\n movd 40(%rsp),%xmm5\n sub $40,%rsp\n movups %xmm6,(%rsp)\n movups %xmm7,16(%rsp)\n pxor %xmm4,%xmm4\n punpckldq %xmm5,%xmm5\n punpcklbw %xmm4,%xmm5\n"
    "1:\n movd (%r8),%xmm0\n punpcklbw %xmm0,%xmm0\n punpcklwd %xmm0,%xmm0\n movups (%rdx),%xmm1\n"
    " .byte 0x0f,0x28,0xd0\n punpcklbw %xmm4,%xmm2\n .byte 0x0f,0x28,0xf2\n psrlw $7,%xmm6\n paddw %xmm6,%xmm2\n .byte 0x0f,0x28,0xd9\n punpcklbw %xmm4,%xmm3\n .byte 0x0f,0x28,0xf5\n psubw %xmm3,%xmm6\n pmullw %xmm2,%xmm6\n psllw $8,%xmm3\n paddw %xmm3,%xmm6\n psrlw $8,%xmm6\n"
    " punpckhbw %xmm4,%xmm0\n .byte 0x0f,0x28,0xf8\n psrlw $7,%xmm7\n paddw %xmm7,%xmm0\n punpckhbw %xmm4,%xmm1\n .byte 0x0f,0x28,0xfd\n psubw %xmm1,%xmm7\n pmullw %xmm0,%xmm7\n psllw $8,%xmm1\n paddw %xmm1,%xmm7\n psrlw $8,%xmm7\n packuswb %xmm7,%xmm6\n movups %xmm6,(%rcx)\n"
    " sub $4,%r9\n jle 2f\n mov $4,%eax\n cmp %rax,%r9\n jge 3f\n mov %r9,%rax\n mov $4,%r9\n3:\n add %rax,%r8\n lea (%rcx,%rax,4),%rcx\n lea (%rdx,%rax,4),%rdx\n jmp 1b\n2:\n movups (%rsp),%xmm6\n movups 16(%rsp),%xmm7\n add $40,%rsp\n ret\n");
/* for letters.c: a letter made of pixels, as a cell */
void pixel_cell(int ch, u8 *o) { int x, y, fw = sys.fw, fh = sys.fh; const u8 *g = font + (ch < 0x2800 ? gmap[ch] : 0) * (fh / mag) * bpr; for (y = 0; y < fh; y++) for (x = 0; x < fw; x++) *o++ = g[y / mag * bpr + (x / mag >> 3)] & (0x80 >> (x / mag & 7)) ? 255 : 0; }
/* before helpers draw: every letter that is on the screen exists */
static void letters_ready(void) { int i, n = sys.cols * sys.rows; if (letters_on()) for (i = 0; i < n; i++) if (scr[i].ch < 0x2800) letter(scr[i].ch); }
#endif
/* one character into pixels, w to a row. y0: its first row on the screen, for the scan lines; -1: without them, -2: only dark rows */
static void glyph(u32 *d, int w, const Cell *a, int y0) {
    int ch = a->ch, r, fw = sys.fw, fh = sys.fh, per = fh >= 36 ? 6 : fh >= 24 ? 4 : 3; const u8 *g0 = font + (ch < 0x2800 ? gmap[ch] : 0) * (fh / mag) * bpr, *g; u32 *pal = themes[cur].c;
#ifndef BOOTMGR
    u8 *cov; if (IS_PIC(ch)) { pic_cell(d, w, ch, a->fg, a->bg); return; } cov = letter(ch); if (cov) {
        u32 lit_[64], dim_[64]; int dims = y0 == -2 || (y0 >= 0 && scan), i; for (i = 0; i < fw; i++) lit_[i] = pal[a->bg], dim_[i] = dark[a->bg];
        for (r = 0; r < fh; r++, d += w, cov += fw) { int dk = dims && (y0 == -2 || (y0 + r) % per == per - 1); soft_row(d, dk ? dim_ : lit_, cov, fw, dk ? dark[a->fg] : pal[a->fg]); } return;
    }
#endif
    for (r = 0; r < fh; r++, d += w) {
        int dk = y0 == -2 || (y0 >= 0 && scan && (y0 + r) % per == per - 1); u32 f = dk ? dark[a->fg] : pal[a->fg], k = dk ? dark[a->bg] : pal[a->bg], *q = d, *qe = d + fw; int bits;
        g = g0 + r / mag * bpr; bits = *g++ << 8; if (bpr == 2) bits |= *g++;
        if (!bits) { while (q < qe) *q++ = k; continue; }
        if (mag == 2) { for (; q < qe; bits <<= 1, q += 2) q[0] = q[1] = bits & 0x8000 ? f : k; continue; }
        for (; q < qe; bits <<= 1) *q++ = bits & 0x8000 ? f : k;
    }
}
#ifndef BOOTMGR
/* ---- a part of the screen that is made of pixels, not letters: web pages (page.c) ----
 * Its cells hold the sign CV; flush() takes their pixels from page_row(). Whatever is drawn on top of it with letters, such as
 * a menu, simply replaces the sign in its cells. */
#define CV 0xFFFE
#define NCV 24      /* four programs, and up to six windows of each (fox.h: VIEWS). Window v of program k is k + 4 * v */
#define SIGN(k) ((k) < SEATS ? CV - (k) : 0xF8D0 + (k))
#define SEATS 4                                                       /* CV is the page or Firefox; the signs below it belong to the other programs with windows of their own: CV - 1 Steam, CV - 2 Discord, CV - 3 programs from terminals (seats, linux.c). All can be on the screen at once */
static Rect cvrs[NCV]; static int cv_ons[NCV], cv_pic; u32 *seat_row(int k, int y, int *w); u32 *page_row(int y); /* it lies on all cells: a game, which also gets the pixels that are left over at the edges of the screen */ static int whole(const Rect *r) { return !r->x && !r->y && r->w == sys.cols && r->h == sys.rows; } u32 *pic_row(int y); int page_wide(void), pic_wide(void); void page_over(u32 *d, int x0, int y, int n);
#define cvr cvrs[0]
#define cv_on cv_ons[0]
static int seat_sign(int ch) { return ch <= CV - 1 && ch > CV - SEATS ? CV - ch : ch >= 0xF8D0 + SEATS && ch < 0xF8D0 + NCV ? ch - 0xF8D0 : 0; }
void canvas_set(Rect r) { cvr = r; cv_on = 1; cv_pic = 0; fill(r, CV, C_TEXT, C_BACK); }
void canvas_pic(Rect r) { canvas_set(r); cv_pic = 1; }              /* a picture in FILES (preview.c), which is not a page: nothing in it can be clicked */
int canvas_at(int x, int y) { return cv_on && !cv_pic && x >= cvr.x && x < cvr.x + cvr.w && y >= cvr.y && y < cvr.y + cvr.h && cell_at(x, y) == CV; }
void canvas_seat(int k, Rect r) { if (!k) { canvas_set(r); return; } cvrs[k] = r; cv_ons[k] = 1; fill(r, SIGN(k), C_TEXT, C_BACK); }
int canvas_seat_at(int k, int x, int y) { Rect r = cvrs[k]; if (!k) return canvas_at(x, y); return cv_ons[k] && x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h && cell_at(x, y) == SIGN(k); }
void canvas_seat_place(int k, int *x, int *y) { *x = cvrs[k].x * sys.fw; *y = cvrs[k].y * sys.fh; if (k && whole(&cvrs[k])) *x = -ox, *y = -oy; }
/* and its edges, beside the cells. Only from a picture that is as large as the screen */
static void edges(int k, int y0, int y1) {
    static u32 b[4096]; int w = sys.cols * sys.fw, h = sys.rows * sys.fh, y, n, i, j, wide, side; u32 *s; if (!gop || screen_hold) return;
    for (y = 0; y < sys.yres; y = y < oy ? y + 1 : y < oy + h ? oy + h : y + 1) if ((y < oy || y >= oy + h) && y >= y0 && y < y1 && (s = seat_row(k, y, &wide)) && wide >= sys.xres) blt(s, 2, 0, y, sys.xres, 1);
    for (side = 0; side < 2; side++) { int x = side ? ox + w : 0, m = side ? sys.xres - ox - w : ox; if (m < 1 || m > 64) continue; for (y = y0 < oy ? oy : y0; y < y1 && y < oy + h; y += n) { n = oy + h - y; if (n > y1 - y) n = y1 - y; if (n > 4096 / m) n = 4096 / m; for (j = 0; j < n; j++) { if (!(s = seat_row(k, y + j, &wide)) || wide < sys.xres) return; for (i = 0; i < m; i++) b[j * m + i] = s[x + i]; } blt(b, 2, x, y, m, n); } }
}
int canvas_over(int x, int y) { int k; for (k = 0; k < NCV; k++) if (canvas_seat_at(k, x, y)) return 1; return 0; }
int canvas_shown(void) { int x, y; if (!cv_on || cv_pic) return 0; for (y = cvr.y; y < cvr.y + cvr.h; y += cvr.h > 1 ? cvr.h - 1 : 1) for (x = cvr.x; x < cvr.x + cvr.w; x += cvr.w > 1 ? cvr.w - 1 : 1) if (cell_at(x, y) == CV) return 1; return 0; }
void canvas_place(int *x, int *y) { *x = cvr.x * sys.fw; *y = cvr.y * sys.fh; }                     /* its left upper corner, in the pixels of the grid */
/* its rows y0 to y1 have new pixels */
static void dirty_(int k, int y0, int y1) {
    int x, y, sign = SIGN(k); Rect r; if (side_on && !in_other) { int i; in_other = 1; for (i = 0; i < nrest; i++) side_swap(i), dirty_(k, y0, y1), side_swap(i); in_other = 0; } if (!cv_ons[k] || !shown) return; r = cvrs[k]; if (k && whole(&r)) { edges(k, y0, y1); y0 -= oy; y1 -= oy; if (y0 < 0) y0 = 0; if (y1 <= y0) return; }
    for (y = r.y + y0 / sys.fh; y <= r.y + (y1 - 1) / sys.fh && y < r.y + r.h && y < sys.rows; y++) if (y >= 0) for (x = r.x; x < r.x + r.w && x < sys.cols; x++) if (scr[y * sys.cols + x].ch == sign) *(u32 *)(shown + y * sys.cols + x) = 0xffffffff; }
void canvas_dirty(int y0, int y1) { dirty_(0, y0, y1); } void canvas_seat_dirty(int k, int y0, int y1) { dirty_(k, y0, y1); }
/* ---- windows on the move (tiles_mark): what stands in the cells of r, and back to another place, cut off where that is smaller (r, from a part that is w wide and h high) ---- */
void cells_take(Rect r, u32 *o) { int x, y; for (y = r.y; y < r.y + r.h; y++) for (x = r.x; x < r.x + r.w; x++) *o++ = x >= 0 && y >= 0 && x < sys.cols && y < sys.rows ? *(u32 *)(scr + y * sys.cols + x) : ' ' | C_TEXT << 16 | C_BACK << 24; }
void cells_give(Rect r, const u32 *o, int w, int h) { int x, y; for (y = 0; y < r.h && y < h; y++) for (x = 0; x < r.w && x < w; x++) if (r.x + x >= 0 && r.y + y >= 0 && r.x + x < sys.cols && r.y + y < sys.rows) *(u32 *)(scr + (r.y + y) * sys.cols + r.x + x) = o[y * w + x]; }
/* and the parts made of pixels: those in a[i] now lie by dx[i], dy[i] further on. Until the next drawing, which puts them back. n 0: the cells stand where they belong now, so these pixels have to be drawn */
void canvas_move(const Rect *a, const int *dx, const int *dy, int n) { static int moved; int k, i, was = in_other; if (!n) { in_other = 1; for (k = 0; k < NCV; k++) if (moved >> k & 1) dirty_(k, 0, cvrs[k].h * sys.fh); in_other = was; return; } moved = 0; for (k = 0; k < NCV; k++) if (cv_ons[k]) for (i = 0; i < n; i++) { Rect q = a[i], *c = &cvrs[k]; if (c->x < q.x || c->y < q.y || c->x >= q.x + q.w || c->y >= q.y + q.h) continue; c->x += dx[i]; c->y += dy[i]; moved |= 1 << k; break; } }
/* ---- the wallpaper (wall.c), as large as the screen: behind the terminals, where a cell has the ordinary background ---- */
u32 *wall_px; int wall_w, wall_h; extern int locked; int wall_n; static int wall_was; static int walled(void) { return wall_px && !locked && wall_w == sys.xres && wall_h == sys.yres; }
/* how: 1 a terminal; otherwise 2, a window: the darker picture lies behind the first one, and only that is seen inside the frame. + 4 the cell is at its left edge, 8 right, 16 top, 32 bottom */
static void glyph_wall(u32 *d, int w, const Cell *a, int x, int y, int y0, int how) {
    if (IS_PIC(a->ch)) { pic_cell(d, w, a->ch, a->fg, a->bg); return; } int ch = a->ch, r, i, fw = sys.fw, fh = sys.fh, per = fh >= 36 ? 6 : fh >= 24 ? 4 : 3; const u8 *g0 = font + (ch < 0x2800 ? gmap[ch] : 0) * (fh / mag) * bpr, *g; const u32 *s = wall_px + (size_t)y * fh * wall_w + x * fw; u32 ink = themes[cur].c[a->fg], mix_[64]; u8 *cov = letter(ch); size_t deep = (size_t)wall_w * wall_h; int t = letters_line(fh), cx = (fw - t) / 2, cy = (fh - t) / 2;
    if (cov || how > 1) {
        for (r = 0; r < fh; r++, d += w, s += wall_w) {
            int dk = y0 >= 0 && scan && (y0 + r) % per == per - 1; const u32 *p = s; if (how > 1 && !((how & 16 && r < cy) || (how & 32 && r >= cy + t))) { p += deep; if (how & 12) { for (i = 0; i < fw; i++) mix_[i] = (how & 4 && i < cx) || (how & 8 && i >= cx + t) ? s[i] : p[i]; p = mix_; } }
            if (dk) { for (i = 0; i < fw; i++) mix_[i] = (p[i] >> 1 & 0x7f7f7f) + (p[i] >> 2 & 0x3f3f3f); p = mix_; }
            if (cov) { soft_row(d, p, cov, fw, dk ? dark[a->fg] : ink); cov += fw; continue; } copy8(d, p, fw >> 1); if (fw & 1) d[fw - 1] = p[fw - 1]; g = g0 + r / mag * bpr; { int bits = g[0] << 8; if (bpr == 2) bits |= g[1]; if (bits) for (i = 0; i < fw; i++) if (bits >> (15 - i / mag) & 1) d[i] = dk ? dark[a->fg] : ink; }
        } return;
    }
    for (r = 0; r < fh; r++, d += w, s += wall_w) {
        int dk = y0 >= 0 && scan && (y0 + r) % per == per - 1, bits; u32 f = dk ? dark[a->fg] : ink; g = g0 + r / mag * bpr; bits = g[0] << 8; if (bpr == 2) bits |= g[1];
        if (!dk) { copy8(d, s, fw >> 1); if (fw & 1) d[fw - 1] = s[fw - 1]; } else for (i = 0; i < fw; i++) d[i] = (s[i] >> 1 & 0x7f7f7f) + (s[i] >> 2 & 0x3f3f3f);
        if (bits) for (i = 0; i < fw; i++) if (bits >> (15 - i / mag) & 1) d[i] = f;
    }
}
/* n (at least 4) pixels of q over those of p. The highest byte of q says how much of p is seen through it, and its colours are already less by that */
void over_row(u32 *d, const u32 *q, const u32 *p, i64 n);
asm(".text\n.globl over_row\nover_row:\n1:\n movups (%rdx),%xmm0\n movups (%r8),%xmm1\n .byte 0x0f,0x28,0xd0\n psrld $24,%xmm2\n .byte 0x0f,0x28,0xda\n psrld $7,%xmm3\n paddw %xmm3,%xmm2\n .byte 0x0f,0x28,0xda\n pslld $16,%xmm3\n por %xmm3,%xmm2\n"
    " .byte 0x0f,0x28,0xe1\n psrlw $8,%xmm4\n psllw $8,%xmm1\n psrlw $8,%xmm1\n pmullw %xmm2,%xmm1\n psrlw $8,%xmm1\n pmullw %xmm2,%xmm4\n psrlw $8,%xmm4\n psllw $8,%xmm4\n por %xmm4,%xmm1\n paddusb %xmm0,%xmm1\n pslld $8,%xmm1\n psrld $8,%xmm1\n movups %xmm1,(%rcx)\n"
    " sub $4,%r9\n jle 2f\n mov $4,%eax\n cmp %rax,%r9\n jge 3f\n mov %r9,%rax\n mov $4,%r9\n3:\n lea (%rcx,%rax,4),%rcx\n lea (%rdx,%rax,4),%rdx\n lea (%r8,%rax,4),%r8\n jmp 1b\n2:\n ret\n");
/* a cell for over_row(): its ordinary background lets everything through. dk: as on a dark row */
static void glyph_clear(u32 *d, int w, const Cell *a, int dk) {
    if (IS_PIC(a->ch)) { pic_cell(d, w, a->ch, a->fg, a->bg); return; } u32 none[64], k = dk ? dark[C_BACK] : themes[cur].c[C_BACK], ink = dk ? dark[a->fg] : themes[cur].c[a->fg]; int r, i, fw = sys.fw; u8 *cov = letter(a->ch); if (a->bg != C_BACK || !cov) { glyph(d, w, a, dk ? -2 : -1); if (a->bg == C_BACK) for (r = 0; r < sys.fh; r++, d += w) for (i = 0; i < fw; i++) if (d[i] == k) d[i] = 0xff000000; return; }
    for (i = 0; i < fw; i++) none[i] = 0xff000000; for (r = 0; r < sys.fh; r++, d += w, cov += fw) soft_row(d, none, cov, fw, ink);
}
/* k empty pixels wide, one letter high, in the colour bg, or over the wallpaper from s on: the same as glyph() and glyph_wall() make of a space */
static void blank(u32 *d, int w, int k, int bg, const u32 *s, int y0) {
    int r, i, fh = sys.fh, per = fh >= 36 ? 6 : fh >= 24 ? 4 : 3; const u32 *lit = 0, *dim = 0;
    for (r = 0; r < fh; r++, d += w) {
        int dk = y0 >= 0 && scan && (y0 + r) % per == per - 1; const u32 *from = s ? dk ? 0 : s : dk ? dim : lit; if (s) s += wall_w;
        if (from) { copy8(d, from, k >> 1); if (k & 1) d[k - 1] = from[k - 1]; continue; } if (s) { const u32 *p = s - wall_w; for (i = 0; i < k; i++) d[i] = (p[i] >> 1 & 0x7f7f7f) + (p[i] >> 2 & 0x3f3f3f); continue; }
        { u32 c = dk ? dark[bg] : themes[cur].c[bg]; for (i = 0; i < k; i++) d[i] = c; } if (dk) dim = d; else lit = d;
    }
}
/* the cells a[0..n) of row y, from column x on, into pixels: d, w numbers to a row. y0 as for glyph() */
static void cells(u32 *d, int w, const Cell *a, int x, int n, int y, int y0) {
    int i, j, r, how, fw = sys.fw, fh = sys.fh, back = walled();
    for (i = 0; i < n; i = j) {
        if (a[i].ch == ' ') {                                         /* most of a screen is empty: whole runs of it, not letter by letter. In a window the darker wallpaper; its edge, where both meet, goes the long way */
            int bg = a[i].bg, wall = back && bg == C_BACK; how = wall ? tiles_wall(x + i, y) : 0; j = i; if (how < 3) for (; j < n && a[j].ch == ' ' && a[j].bg == bg && (!wall || tiles_wall(x + j, y) == how); j++);
            if (j > i) { blank(d + i * fw, w, (j - i) * fw, bg, wall ? wall_px + (size_t)(y * fh + (how == 2 ? wall_h : 0)) * wall_w + (x + i) * fw : 0, y0); continue; }
        }
        if (IS_PIC(a[i].ch)) { glyph(d + i * fw, w, a + i, y0); j = i + 1; continue; }
        if (back && a[i].bg == C_BACK && a[i].ch != CV && !seat_sign(a[i].ch) && (how = tiles_wall(x + i, y))) { glyph_wall(d + i * fw, w, a + i, x + i, y, y0, how); j = i + 1; continue; }
        if (seat_sign(a[i].ch)) {
            int s_ = seat_sign(a[i].ch), all = whole(&cvrs[s_]), mx = all ? ox : 0, my = all ? oy : 0; for (j = i + 1; j < n && a[j].ch == a[i].ch; j++); for (r = 0; r < fh; r++) { int px_ = (x + i - cvrs[s_].x) * fw + mx, k = (j - i) * fw; int wide = 0, m, c; u32 *s = cv_ons[s_] && px_ >= 0 ? seat_row(s_, (y - cvrs[s_].y) * fh + r + my, &wide) : 0, *q = d + r * w + i * fw; m = !s ? 0 : wide - px_ < k ? wide - px_ : k; if (m < 0) m = 0; if (m) { copy8(q, s + px_, m >> 1); if (m & 1) q[m - 1] = s[px_ + m - 1]; } for (c = themes[cur].c[C_BACK]; m < k; m++) q[m] = c; } continue;
        }
        if (a[i].ch != CV) { glyph(d + i * fw, w, a + i, y0); j = i + 1; continue; }
        for (j = i + 1; j < n && a[j].ch == CV; j++);
        for (r = 0; r < fh; r++) { int py_ = (y - cvr.y) * fh + r, px_ = (x + i - cvr.x) * fw, k = (j - i) * fw; u32 *s = cv_on && px_ >= 0 ? cv_pic ? pic_row(py_) : page_row(py_) : 0, *q = d + r * w + i * fw; if (s) { int m = (cv_pic ? pic_wide() : page_wide()) - px_, c = themes[cur].c[C_BACK]; if (m > k) m = k; if (m < 0) m = 0; copy8(q, s + px_, m >> 1); if (m & 1) q[m - 1] = s[px_ + m - 1]; for (; m < k; m++) q[m] = c; if (!cv_pic) page_over(q, px_, py_, k); } else { int c = themes[cur].c[C_BACK]; while (k--) *q++ = c; } }
    }
}
static void fl_over(u32 *d, int x0, int y0, int w, int h);
static int pane_row(int y) { return pane && y >= sa.r.y && y < sa.r.y + sa.r.h; }
/* Should the scrolling part be shown moved? From the first pixel until a moment after the last. */
static void pane_check(void) {
    int want = sa.on && sa.tab == sys.tab && sa.mv && sa.fh == sys.fh && sa.fw == sys.fw && (sa.s >> 8 || (sa.moved && ticks_ms() - sa.moved < 400)), i, n = sa.r.h + 2, w = sa.r.w * sys.fw, x, y; u64 z = (u64)w * sys.fh;
    if (want && !pmem) {
        pmem = malloc(z * n * 8); pc = malloc((u64)n * sa.r.w * sizeof(Cell)); if (!pmem || !pc) { free(pmem); free(pc); pmem = 0; pc = 0; want = 0; }
        else { memset(pc, 0xff, (u64)n * sa.r.w * sizeof(Cell)); for (i = 0; i < n; i++) pr[i].px = pmem + z * 2 * i, pr[i].dk = pmem + z * (2 * i + 1); }
    }
    if (want == pane) return; pane = want;
    for (y = sa.r.y; y < sa.r.y + sa.r.h && y < sys.rows; y++) for (x = sa.r.x; x < sa.r.x + sa.r.w && x < sys.cols; x++) *(u32 *)(shown + y * sys.cols + x) = 0xffffffff;
}
static u32 wline[8192]; static int pane_back;
static void pane_show(void) {
    int back = walled() ? tiles_wall(sa.r.x, sa.r.y) : 0, i, x, y, j, fw = sys.fw, fh = sys.fh, w = sa.r.w * fw, rw = sa.r.w, off = sa.s >> 8, per = fh >= 36 ? 6 : fh >= 24 ? 4 : 3; u64 t0 = rdtsc_(); u32 us;
    if (pane_back != !!back) pane_back = !!back, memset(pc, 0xff, (u64)(sa.r.h + 2) * rw * sizeof(Cell));
    for (i = 0; i < sa.r.h + 2; i++) {                             /* the lines that changed, or came in */
        Cell *a = sa.mv + i * rw, *b = pc + i * rw;
        for (x = 0; x < rw; x++) if (*(u32 *)(a + x) != *(u32 *)(b + x)) { b[x] = a[x]; if (back) { glyph_clear(pr[i].px + x * fw, w, a + x, 0); if (scan) glyph_clear(pr[i].dk + x * fw, w, a + x, 1); continue; } glyph(pr[i].px + x * fw, w, a + x, -1); if (scan) glyph(pr[i].dk + x * fw, w, a + x, -2); }
    }
    for (y = 0; y < sa.r.h; y++) {
        Cell *a = lit_row(sa.r.y + y) + sa.r.x, *b = sa.mv + (y + 1) * rw;
        for (j = 0; j < fh; j++) {
            int t = y * fh + j + off + fh, row = t / fh, r = t % fh, dk = scan && ((sa.r.y + y) * fh + j) % per == per - 1; u32 *q = (dk ? pr[row].dk : pr[row].px) + (u64)r * w, *d = line + j * w;
            if (!back) { copy8(d, q, w >> 1); if (w & 1) d[w - 1] = q[w - 1]; }
            if (back) { const u32 *p = wall_px + (size_t)((sa.r.y + y) * fh + j + (back > 1 ? wall_h : 0)) * wall_w + sa.r.x * fw; if (dk) { for (x = 0; x < w; x++) wline[x] = (p[x] >> 1 & 0x7f7f7f) + (p[x] >> 2 & 0x3f3f3f); p = wline; } over_row(d, q, p, w); }
        }
        for (x = 0; x < rw; x++) if (*(u32 *)(a + x) != *(u32 *)(b + x)) { if (back && a[x].bg == C_BACK) glyph_wall(line + x * fw, w, a + x, sa.r.x + x, sa.r.y + y, (sa.r.y + y) * fh, back > 1 ? 2 : 1); else glyph(line + x * fw, w, a + x, (sa.r.y + y) * fh); }                       /* drawn on top: it stays */
        fl_over(line, sa.r.x * fw, (sa.r.y + y) * fh, w, fh); arrow_over(line, sa.r.x * fw, (sa.r.y + y) * fh, w, fh, themes[cur].c);
        blt(line, 2, ox + sa.r.x * fw, oy + (sa.r.y + y) * fh, w, fh);
    }
    us = (u32)((rdtsc_() - t0) * 1000 / tsc_ms()); fr_n++; fr_us += us; if (us > fr_max) fr_max = us; if (fr_n > 2000) fr_n /= 2, fr_us /= 2;
}
#endif
/* ---------------------------------------------------------------- screens beside each other
 * Each has its own grid of letters, workspace, wallpaper and resolution. Everything in sildenOS draws on one screen, whose measures and grid lie in sys and in the
 * variables below; side_swap(k) exchanges all of them for those of screen k of the others. in_other says that this is only for drawing there; when the pointer goes over the edge
 * (side_cross) the exchange stays, and from then on keys, clicks and windows are there. A workspace is on one screen at a time; another one may show nothing: DESK2, an empty desk. */
#ifdef BOOTMGR
static void side_make(void) {} void side_end(void) {} static void keep_known(void) {}
#else
typedef struct { int lead, xres, yres, cols, rows, fw, fh, tab, fc; Rect view; Cell *scr, *shown; u32 *line; int ox, oy, bpr, mag; const u8 *font; char sa[sizeof sa], pr[sizeof pr]; Cell *pc; u32 *pmem; int pane; Rect cvrs[NCV]; int cv_ons[NCV], cv_pic, ax, ay, ak, aon; u32 *wall_px; int wall_w, wall_h, wall_n, wall_was; } Rest; static Rest rests[NDISP - 1]; static int nrest;
void hotspot_swap(int k), select_clear(void), tiles_swap(int k), tiles_apply(void), tiles_more(void), tiles_one(int keep), tiles_exchange(int k); int tiles_now(void); static int fc_now;
static void sw(void *a, void *b, int n) { u8 *p = a, *q = b, t; if (!((n | (int)(u64)a | (int)(u64)b) & 3)) { u32 *x = a, *y = b, u; for (n >>= 2; n--; x++, y++) u = *x, *x = *y, *y = u; return; } while (n--) t = *p, *p++ = *q, *q++ = t; }
static int slot_of(int k) { int i; for (i = 0; i < nrest; i++) if (rests[i].lead == k) return i; return -1; }
static void swap_(int k) {
    Rest *r = &rests[k]; r->tab = side_tab(k); fc_now = font_choice;
#define S1(a) sw(&a, &r->a, sizeof a);
#define S2(a) sw(&sys.a, &r->a, sizeof sys.a);
    S1(lead) S2(xres) S2(yres) S2(cols) S2(rows) S2(fw) S2(fh) S2(tab) S2(view) S1(scr) S1(shown) S1(line) S1(ox) S1(oy) S1(bpr) S1(mag) S1(font) S1(pc) S1(pmem) S1(pane) S1(cvrs) S1(cv_ons) S1(cv_pic) S1(ax) S1(ay) S1(ak) S1(aon) S1(wall_px) S1(wall_w) S1(wall_h) S1(wall_n) S1(wall_was)
    sw(&sa, r->sa, sizeof sa); sw(pr, r->pr, sizeof pr); hotspot_swap(k); gop = disp[lead].g; tiles_swap(k);
}
/* A key may come at any moment, also while another screen is in front only to be drawn. It is for who had the keys before that: linux.c notes it down first. With in_other the second call leads back */
static int away_; void linux_keep(int on);
static void side_swap(int k) { int first = !away_; if (first) away_ = 1, linux_keep(1); swap_(k); if (!first || !in_other) away_ = 0, linux_keep(0); }
static void side_make(void) {                                        /* the main one has its resolution already; now the others */
    int i, k, m, a, b, tab = sys.tab; char t[120]; if (side_on) return; a = snprintf(t, sizeof t, "%dx%d", sys.xres, sys.yres); side_main = lead;
    for (i = 0; (k = nth_(i)) >= 0 && nrest < NDISP - 1; i++) {
        Disp *d = &disp[k]; Rest *r = &rests[nrest]; if (k == lead || (monitor_show == 2 && k == own_disp())) continue; tiles_more(); m = d->want.w ? mode_of(d->g, d->want.w, d->want.h) : -1; if (m >= 0 && m != (int)d->g->Mode->Mode) set_mode(d->g, m); size_now(k, &m, &b);
        memset(r, 0, sizeof *r); r->lead = k; r->wall_n = -1; in_other = 1; side_swap(nrest); sys.xres = m; sys.yres = b; set_font(font_choice); sys.view = rect(0, 1, sys.cols, sys.rows - 1); r->fc = font_choice; side_swap(nrest); in_other = 0; nrest++; a += snprintf(t + a, sizeof t - a, " and %dx%d", m, b); }
    sys.tab = tab; side_on = nrest > 0; arrange(); if (side_on) klog("monitor: beside each other, %s\n", t);
}
void side_end(void) {                                                /* one screen again: with what was worked on last */
    int keep = -1, i; if (!side_on) return; if (lead != side_main && (i = slot_of(side_main)) >= 0) { keep = tiles_now(); side_swap(i); }
    side_on = 0; for (i = 0; i < nrest; i++) { Rest *r = &rests[i]; free(r->scr); free(r->shown); free(r->line); free(r->pc); free(r->pmem); free(r->wall_px); memset(r, 0, sizeof *r); } nrest = 0; tiles_one(keep);
}
/* the one after this, as they are counted */
static int side_next(void) { int i, n = nr(lead), k; for (i = 1; i <= ndisp; i++) if ((k = nth_((n + i) % ndisp)) >= 0 && slot_of(k) >= 0) return slot_of(k); return 0; }
int side_terms(void) { int i; for (i = 0; i < nrest; i++) if (!side_tab(i)) return 1; return 0; }      /* a terminal is to be seen on another screen */
/* from now on everything happens on another screen */
void side_focus(int k) { char n[40]; if (!side_on || in_other || screen_hold) return; if (k < 0) k = side_next(); select_clear(); side_swap(k); tiles_apply(); screen_name(&disp[lead], n); klog("screen: the %s%s%s\n", lead == own_disp() ? "laptop's" : "monitor", ndisp > 2 && lead != own_disp() ? " " : "", ndisp > 2 && lead != own_disp() ? n : ""); }
/* which screen it is, counted as the window for the screens does: -1 the one with the keys, k: the others */
int side_number(int k) { return nr(k < 0 || k >= nrest ? lead : rests[k].lead); }
/* the glass belongs to the laptop */
void side_glass(void) { int k; if (side_on && lead != own_disp() && (k = slot_of(own_disp())) >= 0) { side_focus(k); redraw(); } }
/* both show what the other one had */
void side_exchange(int k) { if (!side_on || in_other) return; tiles_exchange(k < 0 ? side_next() : k); invalidate(); redraw(); }
/* the screen on that side (0 right, 1 left, 2 above, 3 below) of the one with the keys, the nearest to a place at pixels along the edge; n: how many there are. -1: none */
static int side_best(int way, int at_, int *n) {
    int i, best = -1, sw, sh, dw, dh, at, near_ = 0; Disp *s = &disp[lead], *d; *n = 0; size_now(lead, &sw, &sh); at = way < 2 ? s->Y + at_ : s->X + at_;
    for (i = 0; i < nrest; i++) { int a, b, c, gap; d = &disp[rests[i].lead]; size_now(rests[i].lead, &dw, &dh); if (way < 2 ? d->Y >= s->Y + sh || d->Y + dh <= s->Y : d->X >= s->X + sw || d->X + dw <= s->X) continue; gap = way == 0 ? d->X - s->X - sw : way == 1 ? s->X - d->X - dw : way == 2 ? s->Y - d->Y - dh : d->Y - s->Y - sh; if (gap < 0) continue;
        ++*n; a = way < 2 ? d->Y : d->X; b = a + (way < 2 ? dh : dw) - 1; c = (at < a ? a - at : at > b ? at - b : 0) * 16 + gap; if (best < 0 || c < near_) best = i, near_ = c; }
    return best;
}
/* for a window that the keys push over the edge (tiles.c): which of the others stands there, for side_focus(). -1: none */
int side_toward(int way, int at) { int n; return !side_on || in_other || screen_hold ? -1 : side_best(way, at, &n); }
/* The pointer is at x, y (1/256 pixels), outside of this screen, which is w by h. When another screen is there: the place on that one. When there is only one on that side the whole edge leads over, so nothing depends on sizes */
int side_cross(int *x, int *y) {
    int w = sys.cols * sys.fw * 256, h = sys.rows * sys.fh * 256, way, n = 0, best, W, H, off; Disp *s = &disp[lead], *d; if (!side_on || in_other || screen_hold || locked || tray_on) return 0;
    way = *x >= w ? 0 : *x < 0 ? 1 : *y < 0 ? 2 : *y >= h ? 3 : -1; if (way < 0) return 0; best = side_best(way, (way < 2 ? *y : *x) / 256, &n);
    if (best < 0) return 0; d = &disp[rests[best].lead]; off = way < 2 ? s->Y - d->Y : s->X - d->X; side_focus(best); W = sys.cols * sys.fw * 256; H = sys.rows * sys.fh * 256; if (*x < 0) *x = 0; if (*y < 0) *y = 0; if (*x >= w) *x = w - 1; if (*y >= h) *y = h - 1;
    { i64 X = n > 1 ? *x + (i64)off * 256 : (i64)*x * W / w, Y = n > 1 ? *y + (i64)off * 256 : (i64)*y * H / h; if (X < 0) X = 0; if (Y < 0) Y = 0; if (X >= W) X = W - 1; if (Y >= H) Y = H - 1; *x = way == 0 ? 0 : way == 1 ? W - 1 : (int)X; *y = way == 2 ? H - 1 : way == 3 ? 0 : (int)Y; } return 1;
}
/* f draws the other screens: the interface and what is in it (shell.c) */
void side_paint(void (*f)(void)) { int i; if (!side_on || in_other || screen_hold) return; in_other = 1; for (i = 0; i < nrest; i++) { side_swap(i); if (rests[i].fc != font_choice) { rests[i].fc = font_choice; set_font(font_choice); } f(); side_swap(i); } in_other = 0; }
/* while the PC is locked nothing is to be seen there */
void side_black(void) { u32 b = 0; int i; if (!side_on || in_other) return; in_other = 1; for (i = 0; i < nrest; i++) { side_swap(i); blt(&b, 0, 0, 0, sys.xres, sys.yres); side_swap(i); } in_other = 0; }
/* the screens for a picture of them: what they are called, how large, where they stand, and what they show. 0: there is no such one. what: 1 the laptop's, 2 the main one, 4 the keys are there, 8 lit */
int monitor_at(int i, char *name, int *w, int *h, int *what, int *x, int *y, int *tab) {
    Disp *d = nth(i); int k = d - disp, s; if (!d) return 0; screen_name(d, name); if (!i && !d->in) { if (!strcmp(name, "no name")) strcpy(name, "this screen"); } else if (i && !strcmp(name, "no name")) strcpy(name, "monitor");
    arrange(); *x = d->X; *y = d->Y; s = slot_of(k); size_of(d, native_of(d), w, h); if (d->g->Mode->Info && (k == lead || s >= 0 || side_on)) size_now(k, w, h); *tab = s >= 0 ? side_tab(s) : k == lead ? sys.tab : DESK2; *what = (!i) | (ndisp < 2 || k == (side_on ? side_main : lead_for(monitor_show)) ? 2 : 0) | (k == lead ? 4 : 0) | (k == lead || s >= 0 || d->w ? 8 : 0); return 1;
}
#endif
#ifndef BOOTMGR
/* ---- a window that floats above everything while it is moved (tiles.c): a picture of it, smaller, with a bright edge and a shadow ----
 * src: the window as it is, in pixels; img: as large as it is shown just now. on: 1 at x, y; 2 it hangs on the pointer, which holds it at gx, gy (1/1024 of its size). Only on the screen with the keys */
enum { SHX = 10, SHY = 14, EDGE = 2 };
static struct { int on, x, y, w, h, sw, sh, gx, gy, stale, X, Y, W, H; u64 cap, icap; u32 *src, *img; } fl; static int *fl_x;
static void fl_band(void *a, int b) {                                         /* each pixel is the mean of four; on all cores */
    int y, x, k, w = fl.W, h = fl.H, n = 16; u32 edge = themes[cur].c[C_HI]; (void)a;
    for (y = h * b / n; y < h * (b + 1) / n; y++) { u32 *d = fl.img + (size_t)y * w; const u32 *p = fl.src + (size_t)((i64)y * fl.sh / h) * fl.sw, *q = fl.src + (size_t)((i64)(2 * y + 1) * fl.sh / (2 * h)) * fl.sw; const int *t = fl_x;
        if (y < EDGE || y >= h - EDGE) { for (x = 0; x < w; x++) d[x] = edge; continue; }
        for (x = 0; x < w; x++, t += 2) d[x] = (p[t[0]] >> 2 & 0x3f3f3f) + (p[t[1]] >> 2 & 0x3f3f3f) + (q[t[0]] >> 2 & 0x3f3f3f) + (q[t[1]] >> 2 & 0x3f3f3f); for (k = 0; k < EDGE; k++) d[k] = d[w - 1 - k] = edge; }
}
static void fl_dirty(void) { int x, y, x0 = fl.X / sys.fw, y0 = fl.Y / sys.fh, x1 = (fl.X + fl.W + SHX) / sys.fw, y1 = (fl.Y + fl.H + SHY) / sys.fh; if (!fl.W) return; if (fl.X < 0) x0 = 0; if (fl.Y < 0) y0 = 0; for (y = y0; y <= y1 && y < sys.rows; y++) for (x = x0; x <= x1 && x < sys.cols; x++) *(u32 *)(shown + y * sys.cols + x) = 0xffffffff; }
/* the cells of r, as they look now */
int float_take(Rect r) {
    int y, w = r.w * sys.fw, h = r.h * sys.fh; u64 n = (u64)w * h; if (r.x < 0 || r.y < 0 || r.w < 1 || r.h < 1 || r.x + r.w > sys.cols || r.y + r.h > sys.rows) return 0;
    if (n > fl.cap) { free(fl.src); fl.cap = (fl.src = malloc(n * 4)) ? n : 0; if (!fl.src) { fl.on = 0; return 0; } } for (y = 0; y < r.h; y++) cells(fl.src + (size_t)y * sys.fh * w, w, scr + (r.y + y) * sys.cols + r.x, r.x, r.w, r.y + y, (r.y + y) * sys.fh); fl.sw = w; fl.sh = h; fl.stale = 1; return 1;
}
void float_to(int on, int x, int y, int w, int h) { if (on && (!fl.src || w < 8 || h < 8)) on = 0; fl.on = on; if (on == 2) fl.gx = x, fl.gy = y; else fl.x = x, fl.y = y; fl.w = w; fl.h = h; }
static void fl_place(void) {
    int x = fl.x, y = fl.y, w = fl.on ? fl.w : 0, h = fl.on ? fl.h : 0, px, py, i; if (in_other) return; if (!fl.on && !fl.W) return;
    if (fl.on == 2) { if (pointer_pixel(&px, &py)) x = px - (int)((i64)fl.gx * w / 1024), y = py - (int)((i64)fl.gy * h / 1024); else x = fl.X, y = fl.Y; } if (w == fl.W && h == fl.H && x == fl.X && y == fl.Y && !fl.stale) return;
    fl_dirty(); if (!w) { fl.W = fl.H = 0; return; }
    if (w != fl.W || h != fl.H || fl.stale) { u64 n = (u64)w * h; int *t = realloc(fl_x, w * 2 * sizeof *t); if (t) fl_x = t; if (n > fl.icap) { free(fl.img); fl.icap = (fl.img = malloc(n * 4)) ? n : 0; } if (!t || !fl.img) { fl.on = fl.W = fl.H = 0; return; } for (i = 0; i < w; i++) fl_x[2 * i] = (int)((i64)i * fl.sw / w), fl_x[2 * i + 1] = (int)((i64)(2 * i + 1) * fl.sw / (2 * w)); fl.W = w; fl.H = h; parallel((void *)fl_band, 0, 16); fl.stale = 0; }
    fl.X = x; fl.Y = y; fl_dirty();
}
/* what of it falls on this piece of the screen */
static void fl_over(u32 *d, int x0, int y0, int w, int h) {
    int j, a, b, i; if (!fl.W || in_other || x0 >= fl.X + fl.W + SHX || x0 + w <= fl.X || y0 >= fl.Y + fl.H + SHY || y0 + h <= fl.Y) return;
    for (j = 0; j < h; j++, d += w) { int y = y0 + j - fl.Y; if (y >= SHY && y < fl.H + SHY) { a = fl.X + SHX - x0; b = a + fl.W; if (y < fl.H) a = fl.X + fl.W - x0; if (a < 0) a = 0; if (b > w) b = w; for (i = a; i < b; i++) d[i] = d[i] >> 1 & 0x7f7f7f; }
        if (y < 0 || y >= fl.H) continue; a = fl.X - x0; b = a + fl.W; if (a < 0) a = 0; if (b > w) b = w; if (b <= a) continue; { const u32 *s = fl.img + (size_t)y * fl.W + (x0 + a - fl.X); copy8(d + a, s, (b - a) >> 1); if ((b - a) & 1) d[b - 1] = s[b - a - 1]; } }
}
/* the cells s to e of row y, without those that are hidden under it anyway */
static void cells_seen(u32 *d, int w, const Cell *a, int s, int e, int y) {
    int c0 = e, c1 = e, fw = sys.fw, fh = sys.fh; if (fl.W && !in_other && y * fh >= fl.Y && (y + 1) * fh <= fl.Y + fl.H) { c0 = fl.X <= 0 ? 0 : (fl.X + fw - 1) / fw; c1 = (fl.X + fl.W) / fw; if (c0 < s) c0 = s; if (c1 > e) c1 = e; if (c1 <= c0) c0 = c1 = e; }
    if (c0 > s) cells(d, w, a + s, s, c0 - s, y, y * fh); if (e > c1) cells(d + (c1 - s) * fw, w, a + c1, c1, e - c1, y, y * fh);
}
#endif
static void flush_one(void) {
    int y, x, cols = sys.cols, fw = sys.fw, fh = sys.fh;
    u32 *pal = themes[cur].c;
#ifndef BOOTMGR
    { int is = walled(); if (is != wall_was) wall_was = is, memset(shown, 0xff, (size_t)cols * sys.rows * sizeof *shown); }      /* the same letters look different now. Kept for each screen: one for all meant that everything was drawn anew each time as long as only one of two had its picture */
    share_begin(); fl_place(); arrow_place(); pane_check();
#endif
    for (y = 0; y < sys.rows; y++) {
#ifndef BOOTMGR
        Cell *a = lit_row(y), *b = shown + y * cols;
#else
        Cell *a = scr + y * cols, *b = shown + y * cols;
#endif
        for (x = 0; x < cols; x++) {
            int s, e, i, w, lim = cols;
#ifndef BOOTMGR
            if (!x) { void lxnet_burst(void); lxnet_burst(); }
            if (pane_row(y)) { if (x >= sa.r.x && x < sa.r.x + sa.r.w) { x = sa.r.x + sa.r.w - 1; continue; } if (x < sa.r.x) lim = sa.r.x; }
#endif
            if (*(u32 *)(a + x) == *(u32 *)(b + x)) continue;
            for (s = x, e = i = x + 1; i < lim && i - e < 4; i++) if (*(u32 *)(a + i) != *(u32 *)(b + i)) e = i + 1;
            w = (e - s) * fw;
#ifndef BOOTMGR
            memcpy(b + s, a + s, (e - s) * sizeof *a); cells_seen(line, w, a, s, e, y); fl_over(line, s * fw, y * fh, w, fh);
#else
            for (i = s; i < e; i++) { b[i] = a[i]; glyph(line + (i - s) * fw, w, a + i, y * fh); }
#endif
#ifndef BOOTMGR
            arrow_over(line, s * fw, y * fh, w, fh, pal);
#endif
            blt(line, 2, ox + s * fw, oy + y * fh, w, fh);
            x = e - 1;
        }
    }
#ifndef BOOTMGR
    if (pane) pane_show(); share_wait = 0;
#endif
}
void flush(void) {
    if (screen_hold) { screen_held++; return; } flush_one();
#ifndef BOOTMGR
    if (side_on && !in_other && !locked) { int i; in_other = 1; for (i = 0; i < nrest; i++) side_swap(i), flush_one(), side_swap(i); in_other = 0; }
#endif
}
void blit(int px, int py, int w, int h, u32 *rgb) {
    if (px < 0 || py < 0 || px + w > sys.xres || py + h > sys.yres) return;
    blt(rgb, 2, px, py, w, h); check_break();
}
#ifndef BOOTMGR
/* a line of text straight to the screen, past the character grid: for the black box, which may run in the middle of anything */
void raw_text(int row, const char *s) {
    static u32 px[48 * 48]; int i, x, y, fh = sys.fh, fw = sys.fw; u32 f = themes[cur].c[C_HI], b = raw_back;
    if (!font || row < 0 || row >= sys.rows) return;
    for (i = 0; s[i] && i < sys.cols - 6; i++) {
        const u8 *g = font + gmap[(u8)s[i]] * (fh / mag) * bpr;
        for (y = 0; y < fh; y++) for (x = 0; x < fw; x++) px[y * fw + x] = g[y / mag * bpr + (x / mag >> 3)] & (0x80 >> (x / mag & 7)) ? f : b;
        blt(px, 2, ox + (i + 3) * fw, oy + row * fh, fw, fh);
    }
}
#endif

/* ---------------------------------------------------------------- the splash screen
 * From the boot manager until everything is ready: the name in large letters, cut by stripes like a sunset on an 80's poster, and a
 * line that fills up. The boot manager draws it, the kernel goes on with it, then the whole interface appears at once. */
static int sp_k, sp_x, sp_y, sp_w, sp_h, sp_done;
static u32 mix(u32 a, u32 b, int t) { return ((a >> 16 & 255) + ((int)(b >> 16 & 255) - (int)(a >> 16 & 255)) * t / 256) << 16 | ((a >> 8 & 255) + ((int)(b >> 8 & 255) - (int)(a >> 8 & 255)) * t / 256) << 8 | ((a & 255) + ((int)(b & 255) - (int)(a & 255)) * t / 256); }
static void sp_place(void) { sp_k = sys.yres / 230; if (sp_k < 2) sp_k = 2; sp_w = 8 * 16 * sp_k; sp_h = 32 * sp_k; sp_x = (sys.xres - sp_w) / 2; sp_y = sys.yres * 43 / 100 - sp_h / 2; }
static void sp_text(int x, int y, int cols, int right, int fg, const char *s) {      /* a line of ordinary letters, its place cleared first */
    int n = (int)strlen(s), w = cols * sys.fw, i; u32 *b = malloc((u64)w * sys.fh * 4), k = themes[cur].c[C_BACK]; Cell c; if (!b) return; if (n > cols) n = cols;
    for (i = 0; i < w * sys.fh; i++) b[i] = k; c.fg = fg; c.bg = C_BACK;
    for (i = 0; i < n; i++) { c.ch = (u8)s[i]; glyph(b + (right ? cols - n + i : i) * sys.fw, w, &c, -1); }
    blt(b, 2, x, y, w, sys.fh); free(b);
}
void splash_step(int percent, const char *what) {
    int h = sp_k > 3 ? sp_k : 3, y, x, w, c; u32 b; if (!screen_hold) return; if (!sp_k) sp_place();
    y = sp_y + sp_h + sys.yres / 45; if (percent > 100) percent = 100; x = sp_w * percent / 100; if (x < sp_done) x = sp_done;
    b = themes[cur].c[C_GW]; if (x > sp_done) blt(&b, 0, sp_x + sp_done, y, x - sp_done, h); sp_done = x;
    b = themes[cur].c[C_LINE]; if (x < sp_w) blt(&b, 0, sp_x + x, y + h / 3, sp_w - x, h - h / 3 * 2);
    c = sp_w / sys.fw; w = c / 3; sp_text(sp_x + sp_w - (c - w) * sys.fw, y + h + sys.fh / 2, c - w, 1, C_SUB, what); sp_text(sp_x, y + h + sys.fh / 2, w, 0, C_SUB, OS_VERSION);
}
void splash_hint(const char *s) { int n = (int)strlen(s); sp_text((sys.xres - n * sys.fw) / 2, sys.yres - sys.fh * 3, n, 0, C_LINE, s); }
/* the boot manager drew it: go on from there */
void splash_go_on(int percent) { sp_place(); sp_done = sp_w * percent / 100; }
void splash_draw(void) {
    static const char name[] = "sildenOS"; int x, y, i, gap; u32 *b, *pal = themes[cur].c, k = pal[C_BACK]; if (!screen_hold) return;
    sp_place(); sp_done = 0; blt(&k, 0, 0, 0, sys.xres, sys.yres); if (!(b = malloc((u64)sp_w * sp_k * 4))) return;
    for (y = 0; y < 32; y++) for (gap = 0; gap < sp_k; gap++) {                        /* rows of the letters, sp_k rows of pixels for each */
        int py = y * sp_k + gap, t = py * 256 / sp_h, cutat = sp_h * 44 / 100, per = sp_h / 11, in = (py - cutat) % per, n = (py - cutat) / per; u32 c = t < 128 ? mix(pal[C_HI], pal[C_TEXT], t * 2) : mix(pal[C_TEXT], pal[C_GW], (t - 128) * 2);
        if (py >= cutat && in < (n + 1) * per / 9) c = k;                                  /* the stripes get thicker towards the bottom */
        for (i = 0; i < 8; i++) { const u8 *g = font_32 + gmap[(u8)name[i]] * 64 + y * 2; int bits = g[0] << 8 | g[1]; for (x = 0; x < 16 * sp_k; x++) b[gap * sp_w + i * 16 * sp_k + x] = bits >> (15 - x / sp_k) & 1 ? c : k; }
        if (gap == sp_k - 1) blt(b, 2, sp_x, sp_y + y * sp_k, sp_w, sp_k);
    }
    free(b);
}
#ifndef BOOTMGR
void splash_end(void) { if (!screen_hold) return; screen_hold = 0; invalidate(); }

/* ---------------------------------------------------------------- zooming
 * The letters exist in eleven sizes. While two fingers go apart or together, a picture of the screen is stretched instead,
 * so it follows them; when they let go it slides to the nearest size, and only then the text is laid out anew. */
static u32 *zp, *zo, *zm; static int zw, zh, zs, znear, *zx, *zy, *zy2;                  /* the picture has zs numbers in a row, two of them blank; zx, zy: where a column, a row comes from, in 1/16 pixel */
static void zoom_free(void) { free(zp); free(zo); free(zm); free(zx); free(zy); free(zy2); zp = zo = zm = 0; zx = zy = zy2 = 0; }
static void z_row0(void *a, int y) { int x, r; cells(zp + (u64)y * sys.fh * zs, zs, scr + y * sys.cols, 0, sys.cols, y, -1); for (r = 0; r < sys.fh; r++) for (x = zw; x < zs; x++) zp[((u64)y * sys.fh + r) * zs + x] = themes[cur].c[C_BACK]; }
#define BLEND(a, b, f) ((a) == (b) ? (a) : (((((a) & 0xff00ff) * (16 - (f)) + ((b) & 0xff00ff) * (f)) >> 4) & 0xff00ff) | (((((a) & 0xff00) * (16 - (f)) + ((b) & 0xff00) * (f)) >> 4) & 0xff00))
#define ZDIM(c, a) ((((c) & 0xff00ff) * (a) >> 8 & 0xff00ff) | (((c) & 0xff00) * (a) >> 8 & 0xff00))
static int zside;                                             /* from column zside on (the panel at the right) rows come from zy2: it keeps to its top */
static void z_part(int y0, int y1, int x0, int x1, const int *ym, u32 *r0, u32 *r1) {
    int y, x, q, have = -9; u32 *t, *s, k = themes[cur].c[C_BACK]; if (x0 >= x1) return;
    for (y = y0; y < y1; y++) {
        int row = ym[y] >> 4, fy = ym[y] & 15; u32 *d = zo + (u64)y * zw;
        if (ym[y] < 0) { for (x = x0; x < x1; x++) d[x] = k; continue; }
        if (znear) { s = zp + (u64)row * zs; for (x = x0; x < x1; x++) d[x] = s[zx[x] >> 4]; continue; }
        for (q = 0; q < 2 && have != row; q++) {                   /* two rows of the picture, stretched sideways */
            if (!q && have == row - 1) { t = r0; r0 = r1; r1 = t; continue; }
            t = q ? r1 : r0; s = zp + (u64)(row + q < zh ? row + q : zh - 1) * zs;
            for (x = x0; x < x1; x++) { u32 *p = s + (zx[x] >> 4), a_ = p[0], b_ = p[1]; int f = zx[x] & 15; t[x] = BLEND(a_, b_, f); }
        }
        have = row; for (x = x0; x < x1; x++) { u32 a_ = r0[x], b_ = r1[x]; d[x] = BLEND(a_, b_, fy); }
    }
}
static void z_band(void *a, int band) {
    int y0 = zh * band / 24, y1 = zh * (band + 1) / 24, y, x, per = sys.fh >= 36 ? 6 : sys.fh >= 24 ? 4 : 3, sh = 256 - scan; u32 *r0 = zm + (u64)band * 2 * zw;
    z_part(y0, y1, 0, zside, zy, r0, r0 + zw); z_part(y0, y1, zside, zw, zy2, r0, r0 + zw);
    if (scan) for (y = y0; y < y1; y++) if (y % per == per - 1) { u32 *d = zo + (u64)y * zw, was = d[0], now = ZDIM(was, sh); for (x = 0; x < zw; x++) { if (d[x] != was) was = d[x], now = ZDIM(was, sh); d[x] = now; } }      /* the scan lines stand still */
}
/* Where everything will be when the text has the new size: the frame at the top and on the left keeps to the top left corner, the one
 * below and on the right to its own edges, and what is in the middle keeps to its top, or to its end where that no longer fits. scale: 256 is now */
static void z_map(int *m, int n, int scale, int a, int b, int used, int blank) {
    int i, a2 = a * scale / 256, b2 = n - (n - b) * scale / 256, up = used * scale / 256 - (b2 - a2); if (up < 0) up = 0;
    for (i = 0; i < n; i++) {
        i64 v; if (i < a2) v = (i64)i * 4096 / scale; else if (i >= b2) v = ((i64)n << 4) - (i64)(n - i) * 4096 / scale;
        else { v = ((i64)a << 4) + (i64)(i - a2 + up) * 4096 / scale; if (v >= (i64)b << 4) { m[i] = blank; continue; } }
        m[i] = v < 0 ? 0 : v > (n - 1) << 4 ? (n - 1) << 4 : (int)v;
    }
}
int term_used(void);
/* scale: 256 is the size that the text has now. 0 when there is no memory for it */
int zoom_show(int scale) {
    u64 t0 = rdtsc_(); u32 us; Rect v = sys.view;
    if (!screen_hold || !zp) {
        zw = sys.cols * sys.fw; zh = sys.rows * sys.fh; zs = zw + 2; zoom_free(); zp = malloc((u64)zs * zh * 4); zo = malloc((u64)zw * zh * 4); zm = malloc((u64)zw * 48 * 4); zx = malloc(zw * 4); zy = malloc(zh * 4); zy2 = malloc(zh * 4);
        if (!zp || !zo || !zm || !zx || !zy || !zy2) { zoom_free(); return 0; }
        letters_ready(); parallel(z_row0, 0, sys.rows); screen_hold = 1; znear = 0;
    }
    if (tiles_count() != 1) v = tiles_area();
    if (v.w < 1 || v.h < 1 || v.x < 0 || v.y < 0 || v.x + v.w > sys.cols || v.y + v.h > sys.rows) v = rect(0, 0, sys.cols, sys.rows);
    z_map(zx, zw, scale, v.x * sys.fw, (v.x + v.w) * sys.fw, 0, zw << 4); z_map(zy, zh, scale, v.y * sys.fh, (v.y + v.h) * sys.fh, sys.tab == 0 && tiles_count() == 1 ? term_used() * sys.fh : 0, -1); z_map(zy2, zh, scale, v.y * sys.fh, (v.y + v.h) * sys.fh, 0, -1);
    zside = zw - (zw - (v.x + v.w) * sys.fw) * scale / 256; if (zside < 0) zside = 0; if (zside > zw) zside = zw;
    parallel(z_band, 0, 24); blt(zo, 2, ox, oy, zw, zh);
    us = (u32)((rdtsc_() - t0) * 1000 / tsc_ms()); zo_n++; zo_us += us; if (us > zo_max) zo_max = us; if (us > 45000 && !znear) znear = 1;      /* a slow PC: coarser, but it keeps up */
    return 1;
}
void zoom_done(void) { zoom_free(); if (screen_hold) { screen_hold = 0; invalidate(); flush(); } }
int zoom_on(void) { return zp != 0; }
/* ---- from one workspace to another: the old picture leaves at one side while the new one comes in at the other. The first and the last line stay.
 * It is over after SLIDE ms however slow the PC is: then it only shows fewer pictures in between. The memory is kept, asking for it takes longer than the drawing */
enum { SLIDE = 200 };
static u32 *sl[3]; static int slw, slh, sl_off, sl_dir, sl_n; static u32 sl_us, sl_most; int firefox_tab(void), web_awake(void); void web_pause(int on);
static void sl_row(void *a, int y) { cells((u32 *)a + (u64)y * sys.fh * slw, slw, scr + y * sys.cols, 0, sys.cols, y, y * sys.fh); }
static void sl_copy(u32 *d, const u32 *s, int n) { copy8(d, s, n >> 1); if (n & 1) d[n - 1] = s[n - 1]; }
static void sl_mix(void *a, int row) {
    int y, k = sl_off; for (y = (row + 1) * sys.fh; y < (row + 2) * sys.fh; y++) { u32 *o = sl[0] + (u64)(y - sys.fh) * slw, *p = sl[1] + (u64)y * slw, *q = sl[2] + (u64)y * slw;
        if (sl_dir > 0) sl_copy(o, p + k, slw - k), sl_copy(o + slw - k, q, k); else sl_copy(o, q + slw - k, k), sl_copy(o + k, p, slw - k); }
}
/* the grid as a picture. Firefox's rows come one after the other through a single buffer (vm_row), so they are for one thread only */
static void sl_draw(u32 *to) { int y, k, any = 0; for (k = 1; k < NCV; k++) any |= cv_ons[k]; if ((canvas_shown() && firefox_tab()) || any) for (y = 0; y < sys.rows; y++) sl_row(to, y); else { letters_ready(); parallel(sl_row, to, sys.rows); } }
/* for shot.c: the whole grid as a picture, sys.cols * sys.fw wide; and one line of it */
int screen_picture(u32 *to) { int w = slw; if (screen_hold || zp || !scr) return 0; slw = sys.cols * sys.fw; sl_draw(to); slw = w; return 1; }
void screen_line(u32 *to, int y) { int w = sys.cols * sys.fw; cells(to, w, scr + y * sys.cols, 0, sys.cols, y, y * sys.fh); }
void screen_part(int y, int h, u32 *p) { blt(p, 2, ox, oy + y, sys.cols * sys.fw, h); }
/* what is in the grid now is the old picture */
int slide_from(void) {
    int i, w = sys.cols * sys.fw, h = sys.rows * sys.fh; if (screen_hold || zp || !scr || !shown || sys.rows < 4) return 0;
    if (w != slw || h != slh) { for (i = 0; i < 3; i++) free(sl[i]), sl[i] = 0; slw = w; slh = h; for (i = 0; i < 3; i++) if (!(sl[i] = malloc((u64)w * h * 4))) { while (i--) free(sl[i]), sl[i] = 0; slw = 0; return 0; } }
    sl_draw(sl[1]); return 1;
}
/* and now the new one. dir > 0: it comes from the right. Linux is held for that moment: it would take processor and memory from the pictures */
void slide_to(int dir) {
    u64 t0, t, f; int hold, last = 0, y; if (!slw || slw != sys.cols * sys.fw || slh != sys.rows * sys.fh) return; sl_draw(sl[2]); hold = web_awake(); if (hold) web_pause(1); sl_dir = dir; sl_n = 0; sl_most = 0; t0 = f = rdtsc_();
    while (!last) { int r; u32 us; t = (rdtsc_() - t0) * 1000 / tsc_ms(); last = t >= SLIDE * 1000; r = last ? 0 : 4096 - (int)(t * 4096 / (SLIDE * 1000)); sl_off = slw - (int)((i64)slw * r / 4096 * r / 4096);      /* fast at first, then slower; the last one is exactly the new picture */
        parallel(sl_mix, 0, sys.rows - 1); blt(sl[0], 2, ox, oy + sys.fh, slw, (sys.rows - 1) * sys.fh); sl_n++; us = (u32)((rdtsc_() - f) * 1000 / tsc_ms()); f = rdtsc_(); if (us > sl_most) sl_most = us; }
    sl_us = (u32)((rdtsc_() - t0) * 1000 / tsc_ms()); if (hold) web_pause(0);
    /* it is on the screen already: only the first line is still to be drawn, and the arrow */
    if (pane) { invalidate(); return; } for (y = 1; y < sys.rows; y++) memcpy(shown + y * sys.cols, scr + y * sys.cols, sys.cols * sizeof(Cell)); arrow_dirty();
}
void slide_stats(void) { if (sl_n) printf(T_SUB "%-12s" T_TEXT "%d pictures, %d.%d ms each, at most %d.%d, when the workspace last changed\n", "workspaces", sl_n, sl_us / sl_n / 1000, sl_us / sl_n / 100 % 10, sl_most / 1000, sl_most / 100 % 10); }
/* how many sizes up or down the one lies that is closest to scale; *exact: what that size is in scale's units. *lo, *hi: how far it goes */
int font_steps(int scale, int *exact, int *lo, int *hi) {
    int i, now, best, lowest = 0, last, want = sys.fh * scale; for (now = 0; now < NFS && fs[now].h != sys.fh; now++); if (now == NFS) { *exact = *lo = *hi = 256; return 0; }
    for (last = now; last + 1 < NFS && sys.xres / fs[last + 1].w >= 86; last++);
    for (best = lowest, i = lowest; i <= last; i++) if (abs(fs[i].h * 256 - want) < abs(fs[best].h * 256 - want)) best = i;
    *lo = fs[lowest].h * 256 / sys.fh; *hi = fs[last].h * 256 / sys.fh; *exact = fs[best].h * 256 / sys.fh; return best - now;
}
#endif
