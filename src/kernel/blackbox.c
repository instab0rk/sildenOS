/* The black box: when the system stands still while the touchpad is in use, a timer that ranks above everything else
 * writes on the screen where the processor was, in which driver, and what the firmware asked for last. A photo of it
 * says more than a description. What is seen is kept as text too, for "mouse log", if the system gets going again. */
#include "kernel.h"
typedef struct { u64 base, size; u32 id; } Img;
static Img img[400]; static int nimg; volatile u64 irq_rip, irq_rsp, irq_handler; volatile u32 irq_n; const char *volatile where = "";
static char box_[3000]; static int nbox; int blackbox_seen;
void raw_text(int row, const char *s);
void blackbox_init(void) {                                                              /* all programs in memory: the firmware's drivers and this kernel */
    EFI_GUID g = G_LOADED; u64 n, i; EFI_HANDLE *h; EFI_LOADED *l; if (nimg || EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) return;
    for (i = 0; i < n && nimg < 400; i++) if (!EFI_ERR(BS->HandleProtocol(h[i], &g, (void **)&l)) && l && l->Base && l->Size) { img[nimg].base = (u64)l->Base; img[nimg].size = l->Size; img[nimg].id = 0;
        if (l->Path && mapped((u64)l->Path)) { u8 *p = (u8 *)l->Path; int k; for (k = 0; k < 8 && p[0] != 0x7f; k++) { if (p[0] == 4 && p[1] == 6) img[nimg].id = *(u32 *)(p + 4); if ((p[2] | p[3] << 8) < 4) break; p += p[2] | p[3] << 8; } }
        nimg++; }
    BS->FreePool(h);
}
/* "Name+offset": drivers carry the name of their debug file, or else the start of the number they have in the firmware */
static int image_name(Img *m, char *o, int n) {
    u8 *b = (u8 *)m->base, *p, *d; u32 rva, len, k; const char *s, *e, *q; o[0] = 0;
    if (!mapped((u64)b) || b[0] != 'M' || b[1] != 'Z') return 0; k = *(u32 *)(b + 0x3c); if (k > 0x1000) return 0; p = b + k; if (p[0] != 'P' || p[1] != 'E') return 0;
    p += 24; if (*(u16 *)p != 0x20b) return 0; rva = *(u32 *)(p + 112 + 6 * 8); len = *(u32 *)(p + 116 + 6 * 8);
    for (; len >= 28 && rva && rva + 28 < m->size; rva += 28, len -= 28) {
        d = b + rva; if (*(u32 *)(d + 12) != 2) continue; k = *(u32 *)(d + 20); if (!k || k + 40 > m->size) return 0; d = b + k;
        s = *(u32 *)d == 0x53445352 ? (char *)d + 24 : *(u32 *)d == 0x3031424e ? (char *)d + 16 : 0; if (!s) return 0;
        for (e = q = s; *e && e - s < 250; e++) if (*e == '/' || *e == '\\') q = e + 1;
        for (k = 0; q[k] && q[k] != '.' && (int)k < n - 1; k++) o[k] = q[k] > 32 && q[k] < 127 ? q[k] : '?'; o[k] = 0; return k > 0;
    }
    return 0;
}
int code_name(u64 a, char *o, int n) {
    int i; char t[40]; for (i = 0; i < nimg; i++) if (a >= img[i].base && a < img[i].base + img[i].size) {
        if (a >= (u64)blackbox_init - (1 << 24) && (u64)blackbox_init >= img[i].base && (u64)blackbox_init < img[i].base + img[i].size) strcpy(t, "sildenOS"); else if (!image_name(&img[i], t, sizeof t)) snprintf(t, sizeof t, img[i].id ? "file-%08X" : "driver%d", img[i].id ? img[i].id : i);
        snprintf(o, n, "%s+%x", t, (u32)(a - img[i].base)); return 1; }
    snprintf(o, n, "%llx", a); return 0;
}
void bb(const char *f, ...) {
    va_list ap; int k; va_start(ap, f); k = vsnprintf(box_ + nbox, sizeof box_ - nbox, f, ap); va_end(ap);
    if (k > 0 && nbox + k < (int)sizeof box_) nbox += k; else box_[nbox] = 0;
}
/* a place in a program with a call just before it: on a stack that is most likely who called */
int code_call(u64 v) { char t[60]; u8 *c = (u8 *)v; return code_name(v, t, sizeof t) && mapped(v - 7) && mapped(v - 1) && (c[-5] == 0xe8 || c[-2] == 0xff || c[-3] == 0xff || c[-4] == 0xff || c[-6] == 0xff || c[-7] == 0xff); }
void blackbox_begin(void) { nbox = 0; box_[0] = 0; }
void blackbox_where(u64 rip, u64 rsp) {                                                  /* where it was, and who called: what looks like a return address on the stack */
    char t[60]; int i, k = 0; code_name(rip, t, sizeof t); bb("at     %s\n", t); bb("from  ");
    for (i = 0; i < 160 && k < 12; i++) { u64 a = rsp + i * 8, v; if ((!i || !(a & 4095)) && !mapped(a)) break; v = *(u64 *)a;
        if (!code_call(v)) continue; code_name(v, t, sizeof t);
        bb(" %s", t); if (++k % 4 == 0) bb("\n      "); }
    bb("\n");
}
void blackbox_show(void) {
    char l[200]; const char *p = box_; int row = 2, k, w = sys.cols - 6; if (w > 190) w = 190; blackbox_seen = 1;
    for (k = 0; k < w; k++) l[k] = ' '; l[k] = 0; raw_text(1, l);
    while (*p && row < sys.rows - 2) { for (k = 0; k < w; k++) { l[k] = ' '; if (k >= 2 && *p && *p != '\n') l[k] = *p++; } l[w] = 0; if (*p == '\n') p++; raw_text(row++, l); }
    for (k = 0; k < w; k++) l[k] = ' '; raw_text(row, l);
}
const char *blackbox_text(void) { return box_; }
/* Every hardware interrupt comes past here first (wrap_all in cpu.c), with interrupts off: the only place that still
 * runs when a timer callback of the firmware never ends. (Timers of our own cannot rank above it: firmware takes two
 * priorities only.) No firmware services here. */
volatile int in_irq; void (*irq_lookout)(void);
void irq_watch(u64 handler, u64 rip, u64 rsp) {
    static u64 last; u64 now; if (!irq_lookout) return; irq_n++; irq_handler = handler; irq_rip = rip; irq_rsp = rsp;
    now = ticks_ms(); if (now - last < 4) return; last = now; in_irq = 1; irq_lookout(); in_irq = 0;
}
