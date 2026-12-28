/* The touchpad driver (src/kernel/touchpad.c), run on this computer against pretend hardware:
 *   - a laptop's ACPI tables (tests/data/acpi/touchpad_*.asl, compiled by iasl), read by the same LAI code as on the laptop
 *   - a Synopsys DesignWare I2C controller, modelled register by register, which complains about misuse
 *     (FIFO overruns, settings changed while it is running, reading data that is not there)
 *   - an I2C-HID touchpad behind it (HID descriptor, report descriptor, SET_POWER, RESET, input reports)
 *   - the AMD GPIO line the touchpad pulls low when it has a report
 * Usage: touchpad_test <table.aml> <scenario>     (run by tests/host/touchpad_test.sh) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#define TP_TEST
#define KERNEL_H                                    /* the kernel's own headers are not used here */
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64; typedef int64_t i64;
#define OS_VERSION "test"
typedef struct { int readonly, safemode, xres, yres; char status[160]; int status_col; } Sys;
enum { C_TEXT = 2, C_GW = 6 };
static Sys sys;
static int fails; const char *syn_status(void) { return 0; } int syn_reports(void) { return 0; } void syn_set(int on) {}
#define CHECK(c, ...) do { if (!(c)) { printf("  FAIL  "); printf(__VA_ARGS__); printf("\n"); fails++; } else { printf("  ok    "); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* ---- time ---- */
static u64 now_us;
static void stall(u64 us) { now_us += us; }
static int tpl = 4, tpl_max;
static u64 raise(u64 t) { u64 o = tpl; if ((int)t < tpl) { printf("  FAIL  TPL lowered by RaiseTPL\n"); fails++; } tpl = (int)t; if (tpl > tpl_max) tpl_max = tpl; return o; }
static void restore(u64 t) { tpl = (int)t; }
/* the firmware's I2C driver: a table with three functions for each bus, and a timer that asks its device for reports */
typedef u64 EFI_STATUS; typedef void *EFI_HANDLE, *EFI_EVENT; typedef struct { u32 a; u16 b, c; u8 d[8]; } EFI_GUID;
#define EFI_ERR(s) ((i64)(s) < 0)
typedef struct FwM { EFI_STATUS (*SetFreq)(struct FwM *, u64 *), (*Reset)(struct FwM *), (*Start)(struct FwM *, u64, void *, EFI_EVENT, EFI_STATUS *); void *caps; } FwM;
static struct { u8 before[300]; FwM m; u64 base, gap[40]; int addr, asks, served, events, on; } fw[2]; static int nfw, fw_quiet;
static EFI_STATUS fw_freq(FwM *m, u64 *hz) { return 0; } static EFI_STATUS fw_reset(FwM *m) { return 0; }
static void fw_use(int k);
static EFI_STATUS fw_start(FwM *m, u64 addr, void *req, EFI_EVENT ev, EFI_STATUS *st) { int k = m == &fw[1].m; fw_use(k); *st = 0; (*(int *)ev)++; return 0; }
static EFI_STATUS signal_event(EFI_EVENT e) { (*(int *)e)++; return 0; }
volatile int kill_req, kill_force; volatile u64 irq_rip, irq_rsp, irq_handler; volatile u32 irq_n; volatile int in_irq; void (*irq_lookout)(void);
static struct { void (*fn)(EFI_EVENT, void *); void *c; int tpl; } tm[4]; static int ntm;
static EFI_STATUS create(u32 t, u64 tpl_, void (*fn)(EFI_EVENT, void *), void *c, EFI_EVENT *e) { tm[ntm].fn = fn; tm[ntm].c = c; tm[ntm].tpl = (int)tpl_; *e = &tm[ntm++]; return 0; } static EFI_STATUS settimer(EFI_EVENT e, int t, u64 n) { return 0; }
static int insist, froze; static int fw_starting(void); static int fw_line(int k); static void timers_run(int above) { int i, o = tpl; if (irq_lookout) { in_irq = 1; irq_lookout(); in_irq = 0; } for (i = 0; i < ntm; i++) if (tm[i].tpl > above) { tpl = tm[i].tpl; tm[i].fn(0, tm[i].c); tpl = o; } }
static void fw_ask(int k, u8 *in) { EFI_STATUS st; { int e = fw[k].events; fw[k].asks++; st = 77; { static struct { u64 n; struct { u32 f, l; u8 *b; } o[1]; } q;  q.n = 1; q.o[0].f = 1; q.o[0].l = 6; q.o[0].b = in; memset(in, 9, 8); { static int row[2]; static u64 last[2]; EFI_STATUS r = fw[k].m.Start(&fw[k].m, fw[k].addr, &q, &fw[k].events, &st); row[k] = now_us - last[k] < 5000 ? row[k] + 1 : 0; last[k] = now_us;      /* an error only for somebody who asks and asks */
        if (r != st || (st && row[k] < 20) || st == 77 || fw[k].events != e + 1) { printf("  FAIL  the firmware's request was not ended properly\n"); fails++; } } if (in[6] != 9 || in[7] != 9) { printf("  FAIL  bytes the firmware got\n"); fails++; } } } }
static void fw_tick(void) { int k, n; u64 t0 = now_us; u8 in[8]; timers_run(4); if (fw_quiet) return; tpl = 8;
    for (k = 0; k < nfw; k++) { if (fw[k].on < 0) continue; int low = fw_line(k), sv = fw[k].served; fw_ask(k, in); for (n = 0; fw_line(k) || (low && (insist == 1 && !in[0] || insist == 2 && fw[k].served == sv)) || (insist == 3 && k == 1 && fw_starting() && fw[k].served == sv); n++) { fw_ask(k, in); if (n % 10 == 9) timers_run(8); now_us += 200; if (now_us - t0 > 3000000) { if (!froze++) { printf("  FAIL  the firmware reads forever: the PC would freeze\n"); fails++; } break; } } }
    tpl = 4; }
static EFI_STATUS locate(int t, EFI_GUID *g, void *key, u64 *n, EFI_HANDLE **h) { int k; if (!nfw || g->a != 0xcd72881f) return 1ull << 63 | 14; *h = malloc(sizeof **h * 4); for (k = 0; k < nfw; k++) (*h)[k] = &fw[k]; (*h)[k] = &fw[0]; *n = nfw + 1; return 0; }      /* one of them twice */
static EFI_STATUS handle(EFI_HANDLE h, EFI_GUID *g, void **p) { *p = h == &fw[0] ? &fw[0].m : &fw[1].m; return 0; }
static EFI_STATUS free_pool(void *p) { free(p); return 0; }
static int obeys, restarts;                                                         /* the firmware's drivers do stop when asked */
static EFI_STATUS disconnect(EFI_HANDLE h, EFI_HANDLE a, EFI_HANDLE b) { int k = h == &fw[1]; if (!obeys) return 1ull << 63 | 14; fw[k].on = -1; return 0; }
static EFI_STATUS connect(EFI_HANDLE h, EFI_HANDLE *a, void *b, u8 c) { int k = h == &fw[1]; fw[k].on = 0; restarts++; return 0; }
 static int code_name(u64 a, char *o, int n) { *o = 0; return 0; } const char *volatile where = ""; int blackbox_seen; void blackbox_init(void) {} void blackbox_begin(void) {} void blackbox_where(u64 a, u64 b) {} void blackbox_show(void) { printf("  FAIL  the black box had to be shown\n"); fails++; } const char *blackbox_text(void) { return ""; } void bb(const char *f, ...) {} void raw_text(int r, const char *s) {} static void invalidate(void) {}
static int mapped(u64 a) { return a + 8 > (u64)fw && a < (u64)fw + sizeof fw; }
static EFI_STATUS close_event(EFI_EVENT e) { return 0; }
static struct { void (*Stall)(u64); u64 (*RaiseTPL)(u64); void (*RestoreTPL)(u64); void *SignalEvent; EFI_STATUS (*LocateHandleBuffer)(int, EFI_GUID *, void *, u64 *, EFI_HANDLE **), (*HandleProtocol)(EFI_HANDLE, EFI_GUID *, void **), (*FreePool)(void *), (*CreateEvent)(u32, u64, void (*)(EFI_EVENT, void *), void *, EFI_EVENT *), (*SetTimer)(EFI_EVENT, int, u64), (*DisconnectController)(EFI_HANDLE, EFI_HANDLE, EFI_HANDLE), (*ConnectController)(EFI_HANDLE, EFI_HANDLE *, void *, u8), (*CloseEvent)(EFI_EVENT); } bs_ = { stall, raise, restore, signal_event, locate, handle, free_pool, create, settimer, disconnect, connect, close_event }, *BS = &bs_;
static u64 ticks_ms(void) { now_us += 2; return now_us / 1000; }
static void sleep_ms(int ms) { if (tpl != 4) { printf("  FAIL  slept at TPL %d\n", tpl); fails++; } for (; ms >= 10; ms -= 10) { now_us += 10000; fw_tick(); } now_us += (u64)ms * 1000; }

/* ---- what the kernel gives the driver ---- */
static char cfg[64]; static int has_cfg;
static char *read_file(const char *p, size_t *n) { char *c; if (!has_cfg || strcmp(p, "/system/touchpad.cfg")) return 0; c = strdup(cfg); if (n) *n = strlen(c); return c; }
static int write_file(const char *p, const void *d, size_t n) { if (strcmp(p, "/system/touchpad.cfg")) return 1; memcpy(cfg, d, n); cfg[n] = 0; has_cfg = 1; return 1; } static int write_note(const char *p, const char *t) { return write_file(p, t, strlen(t)); }
static char klogbuf[32768]; static int nklog;
static void klog(const char *f, ...) { va_list ap; int at = nklog; va_start(ap, f); nklog += vsnprintf(klogbuf + nklog, sizeof klogbuf - nklog, f, ap); va_end(ap); if (getenv("V")) fputs(klogbuf + at, stdout); }
#include <setjmp.h>
int guard_quiet; static jmp_buf gj; static int gon, ncrash;
static int guarded(int (*fn)(void *), void *a, const char *what) { jmp_buf sv; int son = gon, r; memcpy(sv, gj, sizeof sv); gon = 1; if (setjmp(gj)) { r = -1000; ncrash++; } else r = fn(a); memcpy(gj, sv, sizeof sv); gon = son; return r; }
static void con_write(const char *s, size_t n) { fwrite(s, 1, n, stdout); }
static char status_seen[400];
static void set_status(int c, const char *f, ...) { va_list ap; va_start(ap, f); vsnprintf(sys.status, sizeof sys.status, f, ap); va_end(ap); sys.status_col = c; if (strstr(sys.status, "touchpad")) snprintf(status_seen, sizeof status_seen, "%s", sys.status); }
static void redraw(void) {}
static struct { int dx, dy, w, b; } ev[64]; static int nev;
void touchpad_input(int dx, int dy, int w, int b) { if (nev < 64) { ev[nev].dx = dx; ev[nev].dy = dy; ev[nev].w = w; ev[nev].b = b; nev++; } }

/* ---- LAI on this computer ---- */
#include <lai/core.h>
#include <lai/host.h>
static u8 *aml;
void *laihost_malloc(size_t n) { return malloc(n); }
void *laihost_realloc(void *p, size_t n, size_t o) { return realloc(p, n); }
void laihost_free(void *p, size_t n) { free(p); }
void laihost_log(int l, const char *m) { if (getenv("V")) printf("lai: %s\n", m); }
void laihost_panic(const char *m) { if (gon) longjmp(gj, 1); printf("  FAIL  LAI panic: %s\n", m); exit(2); }
static u8 fadt[276] __attribute__((aligned(8))) = "FACP";
void *laihost_scan(const char *sig, size_t i) {
    if (i) return 0;
    if (!memcmp(sig, "DSDT", 4)) return aml;
    if (!memcmp(sig, "FACP", 4)) { *(u32 *)(fadt + 4) = sizeof fadt; fadt[8] = 6; *(u32 *)(fadt + 40) = (u32)(uintptr_t)aml; { u64 a = (u64)(uintptr_t)aml; memcpy(fadt + 140, &a, 8); } return fadt; }
    return 0;
}
static u32 pwr_reg, pwr_acks = 1;                                  /* touchpad_d.asl: the controller's power switch at 0xFEDC9000 */
#include <sys/mman.h>
void *laihost_map(size_t a, size_t n) {                             /* 4 GB of pretend memory, for whatever the tables look at */
    static u8 *m; if (!m) { m = mmap(0, 1ull << 32, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0); if (getenv("YOGA")) m[0xCCF3BE98] = 0xC2, m[0xCCF3BE99] = 4; }
    return a == 0xFEDC9000 ? (void *)&pwr_reg : (void *)(m + (a & 0xffffffff));
}
void laihost_unmap(void *p, size_t n) {}
void laihost_outb(uint16_t p, uint8_t v) {} void laihost_outw(uint16_t p, uint16_t v) {} void laihost_outd(uint16_t p, uint32_t v) {}
uint8_t laihost_inb(uint16_t p) { return 0xff; } uint16_t laihost_inw(uint16_t p) { return 0xffff; } uint32_t laihost_ind(uint16_t p) { return ~0u; }
uint8_t laihost_pci_readb(uint16_t s, uint8_t b, uint8_t d, uint8_t f, uint16_t o) { return 0xff; }
uint16_t laihost_pci_readw(uint16_t s, uint8_t b, uint8_t d, uint8_t f, uint16_t o) { return 0xffff; }
uint32_t laihost_pci_readd(uint16_t s, uint8_t b, uint8_t d, uint8_t f, uint16_t o) { return ~0u; }
void laihost_pci_writeb(uint16_t s, uint8_t b, uint8_t d, uint8_t f, uint16_t o, uint8_t v) {}
void laihost_pci_writew(uint16_t s, uint8_t b, uint8_t d, uint8_t f, uint16_t o, uint16_t v) {}
void laihost_pci_writed(uint16_t s, uint8_t b, uint8_t d, uint8_t f, uint16_t o, uint32_t v) {}
void laihost_sleep(uint64_t ms) { now_us += ms * 1000; if (pwr_reg == 1 && pwr_acks) pwr_reg = 3; }
uint64_t laihost_timer(void) { now_us += 20; return now_us * 10; }   /* every look at the clock takes a little time */
int laihost_sync_wait(struct lai_sync_state *s, unsigned int v, int64_t t) { return 0; }
void laihost_sync_wake(struct lai_sync_state *s) {}
void laihost_handle_amldebug(lai_variable_t *v) {}
void laihost_handle_global_notify(lai_nsnode_t *n, int c) {}
static void acpi_wait(void) {}
int acpi_namespace(void) { static int done; if (!done) { lai_set_acpi_revision(2); lai_create_namespace(); done = 1; } return 1; }

#define ctl_dead() (ctl_needs_power && pwr_reg != 3)
static int ctl_needs_power;
#include "i2c_model.h"
static int fw_line(int k) { return line_low(&hids[k]); }
#define waiting_ fw_line
static void fw_use(int k) { fw[k].served++; if (line_low(&hids[k])) hids[k].qt = (hids[k].qt + 1) & 15; if (!regs_as_fw(k)) { printf("  FAIL  the firmware got bus %d back with other settings\n", k); fails++; } }
#define KERNEL_H
#include "../../src/kernel/gesture.c"
static struct { int mx, my, b, clicks, right, sc, zoom; } out;
void pad_move(int dx, int dy) { out.mx += dx; out.my += dy; } void pad_buttons(int b) { if (b == 1 && !out.b) out.clicks++; if (b == 2 && !out.b) out.right++; out.b = b; }
void pad_swipe(int w) {} void pad_scroll(int dy, int v) { out.sc += dy; } static int steps(int r) { int n = 0; double x = r / 1000.0; for (; x >= 1.22; x /= 1.22) n++; for (; x <= 1 / 1.22; x *= 1.22) n--; return n; } void pad_pinch(int r) { if (r) out.zoom = steps(r); }
static struct { int tap, x, y, sc, zoom, frames, w, h, n; } scr; void screen_touch(u64 t, const Touch *c, int n, int w, int h) { scr.frames++; scr.w = w; scr.h = h; scr.n = n; touch_frame(t, c, n); }
void scr_contact(void) {} void scr_tap(int x, int y) { scr.tap++; scr.x = x; scr.y = y; } void scr_hold(int x, int y) {} void scr_drag(int x, int y) {} void scr_drop(void) {} void scr_scroll(int dy, int x, int y) { scr.sc += dy; } void scr_pinch(int r, int x, int y) { if (r) scr.zoom = steps(r); }
static int want_gestures; int gestures_wanted(void) { return want_gestures; }
#include "../../src/kernel/touchpad.c"
static int fw_starting(void) { return trying && trying->addr == 0x0a; }

/* what the pad's five-finger relative says (report 1 of ptp_five: 5 slots) or one finger at a time (ptp_and_mouse) */
static int slots = 1, scan; typedef struct { int id, x, y, tip, conf; } Fg;
static void fingers(Fg *f, int n, int button) {
    int i = 0, k; u8 r[64]; scan += 80; H = &hids[TP];
    do { memset(r, 0, sizeof r); r[0] = 1; for (k = 0; k < slots && i < n; k++, i++) { u8 *q = r + 1 + k * 6; q[0] = f[i].conf | f[i].tip << 1; q[1] = f[i].id; q[2] = f[i].x; q[3] = f[i].x >> 8; q[4] = f[i].y; q[5] = f[i].y >> 8; }
         { u8 *q = r + 1 + slots * 6; q[0] = scan; q[1] = scan >> 8; q[2] = i <= slots ? n : 0; q[3] = button; hid_queue(r, 1 + slots * 6 + 4); } } while (i < n);
}
/* the same descriptor with five finger collections instead of one */
static u8 five[600]; static int five_len;
static void make_five(void) {
    int i, a = 0, e = 0, k; for (i = 8; i < 100 && !a; i++) if (!memcmp(ptp_and_mouse + i, "\x09\x22\xa1\x02", 4)) a = i; for (i = a; i < 200 && !e; i++) if (!memcmp(ptp_and_mouse + i, "\xc0\x05\x0d\x55\x0c", 5)) e = i + 1;
    memcpy(five, ptp_and_mouse, a); five_len = a; for (k = 0; k < 5; k++) { five[five_len++] = 0x05; five[five_len++] = 0x0d; memcpy(five + five_len, ptp_and_mouse + a, e - a); five_len += e - a; }
    memcpy(five + five_len, ptp_and_mouse + e, sizeof ptp_and_mouse - e); five_len += sizeof ptp_and_mouse - e;
}
static void send(int b, int dx, int dy, int w) { u8 r[5] = { 4, (u8)b, (u8)dx, (u8)dy, (u8)w }; H = &hids[TP]; hid_queue(r, 5); }
static int has(const char *s) { return strstr(tl, s) != 0; }
int main(int argc, char **argv) {
    FILE *f; long n; const char *sc = argc > 2 ? argv[2] : "a";
    if (argc < 2 || !(f = fopen(argv[1], "rb"))) { printf("usage: touchpad_test table.aml scenario\n"); return 2; }
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET); aml = malloc(n); if (fread(aml, 1, n, f) != (size_t)n) return 2; fclose(f);

    if (!strcmp(sc, "a") || !strcmp(sc, "absent") || !strcmp(sc, "ptp-only") || !strcmp(sc, "crash")) {
        hid_setup(0, 0xFEDC3000, 9, 0x15, 1, ptp_and_mouse, sizeof ptp_and_mouse);
        if (!strcmp(sc, "absent")) hids[TP].present = 0;
        if (!strcmp(sc, "ptp-only")) {                     /* the same touchpad without its mouse collection */
            static u8 only[sizeof ptp_and_mouse]; int i, cut = 0;
            for (i = 0; i + 4 < (int)sizeof ptp_and_mouse && !cut; i++) if (!memcmp(ptp_and_mouse + i, "\x05\x01\x09\x02", 4)) cut = i;
            memcpy(only, ptp_and_mouse, cut); hid_setup(0, 0xFEDC3000, 9, 0x15, 1, only, cut);
        }
        if (!strcmp(sc, "crash")) write_file("/system/touchpad.cfg", "touchpad=trying\n", 16);
    } else if (!strncmp(sc, "fingers", 7)) {
        want_gestures = 1; make_five();
        if (!strcmp(sc, "fingers-only")) { static u8 only[sizeof ptp_and_mouse]; int i, c = 0, m = 0; for (i = 0; i + 4 < (int)sizeof ptp_and_mouse; i++) { if (!c && !memcmp(ptp_and_mouse + i, "\x05\x01\x09\x02", 4)) c = i; if (c && !m && !memcmp(ptp_and_mouse + i, "\x05\x0d\x09\x0e", 4)) m = i; }
            memcpy(only, ptp_and_mouse, c); memcpy(only + c, ptp_and_mouse + m, sizeof ptp_and_mouse - m); hid_setup(0, 0xFEDC3000, 9, 0x15, 1, only, c + sizeof ptp_and_mouse - m); }
        else if (!strcmp(sc, "fingers-one")) hid_setup(0, 0xFEDC3000, 9, 0x15, 1, ptp_and_mouse, sizeof ptp_and_mouse);
        else { slots = 5; hid_setup(0, 0xFEDC3000, 9, 0x15, 1, five, five_len); }
        if (!strcmp(sc, "fingers-stubborn")) hids[0].stubborn = 1;
        hids[0].desc[10] = 64;
    } else if (!strcmp(sc, "power") || !strcmp(sc, "power-hang")) {
        hid_setup(0, 0xFEDC3000, 9, 0x15, 1, ptp_and_mouse, sizeof ptp_and_mouse); ctl_needs_power = 1; pwr_acks = !strcmp(sc, "power");
    } else if (!strcmp(sc, "live") || !strcmp(sc, "live-after-hang")) {
        hid_setup(0, 0xFEDC3000, 9, 0x15, 1, ptp_and_mouse, sizeof ptp_and_mouse); sys.readonly = 1;
        if (!strcmp(sc, "live-after-hang")) strcpy(test_mark, "touchpad=trying\n");
    } else if (!strncmp(sc, "yoga", 4)) {
        int i; u8 *id = laihost_map(0xCCF3BE98, 2); want_gestures = 1; make_five(); slots = 5; id[0] = 0xC2; id[1] = 4; if (!strcmp(sc, "yoga-off")) id[0] = id[1] = 0x77;       /* ACPI never calls them present */
        hid_setup(0, 0xFEDC2000, 9, 0x2c, 0x20, five, five_len); hids[0].desc[10] = 64; hid_setup(1, 0xFEDC3000, 0x82, 0x0a, 1, screen_and_mouse, sizeof screen_and_mouse);
        if (!strcmp(sc, "yoga-elsewhere")) { id[0] = id[1] = 0x77; hid_setup(0, 0xFEDC2000, 9, 0x2c, 1, five, five_len); hids[0].desc[10] = 64; }
        if (!strcmp(sc, "yoga-line")) hids[0].pin = 33;                 /* the touchpad pulls another line than ACPI says */
        for (i = 0; i < 2; i++) { fw[i].base = i ? 0xFEDC3000 : 0xFEDC2000; fw[i].addr = hids[i].addr; fw[i].m = (FwM){ fw_freq, fw_reset, fw_start, 0 }; memcpy(regs[i], fw_regs[i], sizeof regs[i]); }
        nfw = !strcmp(sc, "yoga-old") ? 0 : 2; if (!strcmp(sc, "yoga-hidden") || !strcmp(sc, "yoga-quiet")) fw[0].base = fw[1].base = 0; if (!strcmp(sc, "yoga-quiet")) fw_quiet = 1; if (!strcmp(sc, "yoga-insist")) insist = 1; if (!strcmp(sc, "yoga-mad")) insist = 2; if (!strcmp(sc, "yoga-race")) insist = 3; if (!strcmp(sc, "yoga-obeys")) obeys = 1; if (!strcmp(sc, "yoga-untouched")) write_file("/system/touchpad.cfg", "touchpad=untouched\n", 19);
        if (!strcmp(sc, "yoga-rough")) idle_ff = 1;
        if (!strcmp(sc, "yoga-wrong")) { fw[0].base = 0xFEDC3000; fw[1].base = 0xFEDC2000; }      /* what stands in memory beside the firmware's tables names the wrong bus, as on the real Yoga */
        if (!strcmp(sc, "yoga-none")) hids[0].present = hids[1].present = 0; if (!strcmp(sc, "yoga-pad")) hids[1].present = 0;
    } else if (!strcmp(sc, "b")) hid_setup(0, 0xFEDC3000, 0, 0x2c, 0x20, ptp_and_mouse, sizeof ptp_and_mouse);
    else {                                                  /* a touch screen on the first controller, the touchpad on the second */
        static u8 absolute[sizeof screen_and_mouse]; int i, last = 0;
        memcpy(absolute, screen_and_mouse, sizeof absolute);
        for (i = 0; i + 1 < (int)sizeof absolute; i++) if (absolute[i] == 0x81 && absolute[i + 1] == 0x06) last = i;
        absolute[last + 1] = 0x02;                          /* its X and Y become positions */
        if (!strcmp(sc, "screen-abs")) hid_setup(0, 0xFEDC2000, 5, 0x10, 1, absolute, sizeof absolute);
        else hid_setup(0, 0xFEDC2000, 5, 0x10, 1, screen_and_mouse, sizeof screen_and_mouse);
        hid_setup(1, 0xFEDC3000, 9, 0x15, 1, ptp_and_mouse, sizeof ptp_and_mouse); TP = 1;
        if (strcmp(sc, "screen")) hids[1].present = 0;
    }

    touchpad_start();
    if (getenv("V")) fwrite(tl, 1, tln, stdout);
    if (!strcmp(sc, "crash")) {
        CHECK(state == 3 && !dw.xfers, "after a start that stopped half-way, the touchpad stays off (%s)", touchpad_status());
        CHECK(strstr(cfg, "off") != 0, "and that is remembered (touchpad.cfg: %s)", cfg);
        return fails ? 1 : 0;
    }
    if (!strcmp(sc, "absent")) {
        CHECK(state != 1, "no touchpad answering at its address: not used (%s)", touchpad_status());
        CHECK(has("no answer from the device"), "the log says the device did not answer");
        CHECK(strstr(cfg, "on") != 0, "the start finished, so the next start tries again (touchpad.cfg: %s)", cfg);
        touchpad_poll(); CHECK(nev == 0, "polling does nothing");
        return fails ? 1 : 0;
    }
    if (!strcmp(sc, "ptp-only")) {
        CHECK(state != 1, "a touchpad without a mouse collection is not used with gestures off (%s)", touchpad_status());
        CHECK(has("precision touchpad"), "and that it is a precision touchpad");
        return fails ? 1 : 0;
    }
    if (!strncmp(sc, "yoga", 4)) {
        Fg f[1] = { { 7, 1000, 1000, 1, 1 } }; int i, none = !strcmp(sc, "yoga-none"), pad = !strcmp(sc, "yoga-pad");
        if (!strcmp(sc, "yoga-untouched")) {
            CHECK(state == 1 && strstr(cfg, "untouched again"), "switched off by the button once before a touch: on all the same (%s)", cfg); state = 0; touchpad_start(); CHECK(state == 3 && strstr(cfg, "off after") && strstr(sys.status, "mouse touchpad on"), "twice in a row: left to the firmware, and said so (%s)", cfg);
            state = 0; touchpad_start(); CHECK(state == 3, "also the next time"); write_file("/system/touchpad.cfg", "touchpad=off after a hang, 1.0.\n", 32); state = 0; ndev = 0; touchpad_start(); CHECK(state == 1, "but the next version tries again"); touchpad_bye(); CHECK(!strstr(cfg, "untouched") && strstr(cfg, "on"), "switched off properly without a touch: no harm");
            touchpad_set(0); state = 0; touchpad_start(); CHECK(state == 3 && strstr(cfg, "off by you"), "switched off by the user: stays off"); touchpad_set(1); CHECK(state == 1, "mouse touchpad on: on"); touchpad_bye(); write_file("/system/touchpad.cfg", "touchpad=off\n", 13); state = 0; ndev = 0; touchpad_start(); CHECK(state == 1, "what 1.9.1 switched off by itself comes on again"); return fails ? 1 : 0; }
        if (!strcmp(sc, "yoga-race")) { u8 r[8] = { 1, 1, 0, 0x00, 0x08, 0x00, 0x04, 1 }; CHECK(state == 1 && gstate != 1 && has("keeps it for now"), "the firmware insists on the touch screen while it is started: %s", touchscreen_status()); for (i = 0; i < 700; i++) { now_us += 8000; touchpad_poll(); } CHECK(gstate != 1 && later_n == 1 && later_, "asked again after some seconds, and it still insists"); insist = 0;
            for (i = 0; i < 1500; i++) { now_us += 8000; touchpad_poll(); } CHECK(state == 1 && gstate == 1 && !later_, "it calmed down: the touch screen is ours, without a restart (%s)", touchscreen_status()); H = &hids[1]; hid_queue(r, 8); now_us += 8000; touchpad_poll(); r[1] = 0; hid_queue(r, 8); now_us += 8000; touchpad_poll(); CHECK(scr.tap == 1, "a tap on the glass"); for (i = 0; i < 50; i++) { now_us += 30000; f[0].x += 20; fingers(f, 1, 0); touchpad_poll(); } CHECK(out.mx > 1500, "and the touchpad goes on"); return fails ? 1 : 0; }
        if (!strcmp(sc, "yoga-mad")) { CHECK(state == 1 && gstate == 1, "both work at first"); touchpad_poll(); fingers(f, 1, 0); fw_tick(); touchpad_poll(); i = fw[0].served; fingers(f, 1, 0); sleep_ms(20); touchpad_poll();
            CHECK(state == 2 && gstate == 1 && fw[0].served > i && hids[0].mode == 0 && !froze, "firmware that does not stop asking gets the touchpad back as a mouse, and nothing freezes (%s)", touchpad_status()); CHECK(has("goes back to it"), "the log says so"); return fails ? 1 : 0; }
        if (!none) CHECK(strstr(cfg, "untouched") != 0, "not proven before the first touch (%s)", cfg);
        CHECK(has("told ACPI that a modern system is running (OSTP: done, 70)"), "OSTP was called");
        CHECK(ncrash == 0 || has("could not be asked"), "%d device(s) with impossible ACPI code did not stop the search", ncrash);
        if (none) { int a = fw[0].served, b = fw[1].served; fw_tick(); CHECK(state != 1 && gstate != 1 && fw[0].served > a && fw[1].served > b && !gave, "nothing answers: both go back to the firmware (%s)", touchpad_status()); return fails ? 1 : 0; }
        CHECK(state == 1 && multi, "touchpad: %s", touchpad_status());
        CHECK(pad ? gstate != 1 : gstate == 1, "touch screen: %s", touchscreen_status() ? touchscreen_status() : "none");
        if (nfw) { int a = fw[0].served, b = fw[1].served, x = fw[0].asks; sleep_ms(1500); touchpad_poll(); sleep_ms(1500); touchpad_poll(); sleep_ms(50); CHECK(gpio_cfg(9)[0] == 0x1800, "the interrupt of its signal line is off"); CHECK((fw_quiet || obeys || fw[0].asks > x + 100) && fw[0].served == a && !gave, "the firmware asks for the touchpad and gets nothing"); CHECK(pad ? fw[1].served > b : fw[1].served == b, "the touch screen's bus: %s", pad ? "back with the firmware" : "ours as well"); }
        else CHECK(gave && gave_pad == 1 && gave_screen == !pad, "no table: the firmware's drivers are stopped the other way");
        for (i = 0; i < 50; i++) { now_us += 30000; f[0].x += 20; fingers(f, 1, 0); touchpad_poll(); } CHECK(out.mx > (strcmp(sc, "yoga-line") ? 2200 : 2000) && out.mx < 2600 && (strcmp(sc, "yoga-line") || has("asking instead")), "a finger on the touchpad moves the pointer (%d.%02d mm)", out.mx / 100, out.mx % 100);
        if (!pad) { u8 r[8] = { 1, 1, 0, 0x00, 0x08, 0x00, 0x04, 1 }; H = &hids[1]; hid_queue(r, 8); now_us += 8000; touchpad_poll(); r[1] = 0; hid_queue(r, 8); now_us += 8000; touchpad_poll(); CHECK(scr.tap == 1, "a tap on the glass"); }
        now_us += 4000000; touchpad_poll(); CHECK(strstr(cfg, "on test") != 0, "proven after it (%s)", cfg);
        if (!strcmp(sc, "yoga-rough")) { int l0 = tln;
            int n0; touchpad_poll(); for (i = 0; i < 60; i++) { now_us += 30000; touchpad_poll(); } CHECK(!has("touch screen: reports come without"), "the screen's 'nothing' is not taken for a report");
            regs[0][0] = 0x63; regs[0][7] = 400; memset(&out, 0, sizeof out); for (i = 0; i < 10; i++) { now_us += 12000; f[0].x -= 20; fingers(f, 1, 0); touchpad_poll(); } CHECK(out.mx < -100 && has("somebody changed the settings"), "somebody changes the bus settings: put right, the finger goes on (%d)", out.mx);
            hids[0].present = 0; fingers(f, 1, 0); for (i = 0; i < 30; i++) { now_us += 8000; touchpad_poll(); } hids[0].qt = hids[0].qh; for (i = 0; i < 300; i++) { now_us += 8000; touchpad_poll(); } CHECK(state == 1 && has("touchpad stopped answering"), "the pad goes silent: it is started again now and then"); hids[0].present = 1; hids[0].mode = 0; n0 = have; for (i = 0; i < 500; i++) { now_us += 8000; touchpad_poll(); }
            memset(&out, 0, sizeof out); for (i = 0; i < 10; i++) { now_us += 12000; f[0].x += 20; fingers(f, 1, 0); touchpad_poll(); } CHECK(has("touchpad works again") && hids[0].mode == 3 && out.mx > 100 && have > n0, "and works when it is back (%d)", out.mx); if (getenv("V")) printf("LOG %d\n%s", l0, tl + l0); return fails ? 1 : 0; }
        CHECK(dw.errors == 0, "the I2C controllers were used correctly");
        if (nfw) { memset(&out, 0, sizeof out); for (i = 0; i < 10; i++) { f[0].x += 20; fingers(f, 1, 0); sleep_ms(10); } CHECK(early[0].h != early[0].t, "while the PC is busy, reports are read in between"); for (i = 0; i < 20; i++) { now_us += 3000; touchpad_poll(); } CHECK(out.mx > 200 && !waiting_(0), "and used afterwards: %d", out.mx); }
        if (nfw) { int a, b; touchpad_set(0); if (obeys) CHECK(restarts == 2, "the firmware's drivers are started again"); CHECK(!gpio_cfg(9)[0], "and its interrupt is back"); a = fw[0].served; b = fw[1].served; fw_quiet = 0; fw_tick(); CHECK(fw[0].served == a + 1 && fw[1].served == b + 1 && hids[0].mode == 0, "mouse touchpad off: the firmware has both again, the pad is a mouse"); 
            touchpad_set(1); a = fw[0].served; sleep_ms(100); touchpad_poll(); CHECK(state == 1 && multi && hids[0].mode == 3 && fw[0].served == a, "mouse touchpad on: ours again"); }
        return fails ? 1 : 0;
    }
    if (!strncmp(sc, "fingers", 7)) {
        Fg f[3] = { { 7, 1000, 1000, 1, 1 }, { 9, 2000, 1000, 1, 1 }, { 4, 3500, 3500, 1, 0 } }; int i, first = !strcmp(sc, "fingers-stubborn");
#define STEP now_us += 8000; touchpad_poll()
        CHECK(state == 1 && multi && nslot == slots && has("pad 101 x 69 mm"), "%d finger(s) in a report, size of the pad read from the descriptor: %s", nslot, touchpad_status());
        CHECK(hids[0].blob == 1 && hids[0].sw == 3 && (first || hids[0].mode == 3), "read Microsoft's certificate once, switched on touch and buttons, asked for finger mode");
        CHECK(dw.errors == 0, "the I2C controller was used correctly");
        if (first) { for (i = 0; i < 45; i++) { send(0, 1, 0, 0); STEP; } CHECK(nev >= 39 && hids[0].mode == 3, "a pad that first ignores the request goes on as a mouse and is asked again"); }
        for (i = 0; i < 50; i++) { f[0].x += 20; fingers(f, 1, 0); STEP; } fingers(f, 0, 0); STEP;
        CHECK(out.mx > 2200 && out.mx < 2600 && !out.my && !out.clicks, "one finger, 25 mm: the pointer moves %d.%02d mm", out.mx / 100, out.mx % 100);
        now_us += 900000; memset(&out, 0, sizeof out); fingers(f, 1, 0); STEP; fingers(f, 1, 0); STEP; f[0].tip = 0; fingers(f, 1, 0); f[0].tip = 1; STEP; CHECK(out.clicks == 1 && !out.mx, "a tap, ended by a report that says the finger is lifted: one click");
        now_us += 900000; memset(&out, 0, sizeof out); f[0].x = 1500; f[1].x = 2300; f[0].y = f[1].y = 1000; for (i = 0; i < 40; i++) { f[0].y += 30; f[1].y += 30; fingers(f, 2, 0); STEP; } for (i = 0; i < 10; i++) { fingers(f, 2, 0); STEP; } fingers(f, 0, 0); STEP;
        CHECK(out.sc > 1700 && out.sc < 2100 && !out.zoom && !out.mx && !out.clicks && !out.right, "two fingers down 20 mm: scrolls %d.%02d mm%s", out.sc / 100, out.sc % 100, slots == 1 ? " (each finger in its own report)" : "");
        now_us += 900000; memset(&out, 0, sizeof out); f[0].x = 1500; f[1].x = 2100; f[0].y = f[1].y = 2000; for (i = 0; i < 40; i++) { f[0].x -= 18; f[1].x += 18; fingers(f, 2, 0); STEP; } fingers(f, 0, 0); STEP; CHECK(out.zoom >= 3 && !out.sc, "two fingers apart: %d zoom steps", out.zoom);
        now_us += 900000; memset(&out, 0, sizeof out); for (i = 0; i < 40; i++) { f[2].x -= 20; fingers(f + 2, 1, 0); STEP; } fingers(f, 0, 0); STEP; CHECK(!out.mx && !out.clicks, "a palm (the pad says it is not sure): ignored");
        now_us += 900000; memset(&out, 0, sizeof out); f[0].x = 1000; for (i = 0; i < 20; i++) { fingers(f, 1, i > 5 && i < 15); STEP; } fingers(f, 0, 0); STEP; CHECK(out.clicks == 1 && !out.b, "the pad pressed down: one click");
        { u8 bad_[9] = { 1, 3, 7, 1, 1 }; int b0 = bad; hid_queue(bad_, 5); STEP; CHECK(bad == b0 + 1, "a report that is too short: ignored"); }
        touchpad_mode(0); if (!strcmp(sc, "fingers-only")) CHECK(multi, "no mouse mode to go back to: stays"); else { nev = 0; send(1, 3, 4, 0); STEP; CHECK(!multi && hids[0].mode == 0 && nev == 1 && ev[0].dx == 3, "mouse gestures off: back to mouse mode"); touchpad_mode(1); CHECK(multi && hids[0].mode == 3, "and on again"); }
        CHECK(!fails && dw.errors == 0, "no complaints from the hardware");
        return fails ? 1 : 0;
    }
    if (!strcmp(sc, "a")) {
        CHECK(has("ELAN0643"), "found the touchpad by its _CID PNP0C50 although _HID is a method giving ELAN0643");
        CHECK(has("I2C address 15 at 400 kHz") && has("\\_SB.I2CB") && has("GPIO 9") && has("register 1"), "read its address, speed, controller, GPIO line and HID descriptor register (_DSM)");
        CHECK(has("switched off in ACPI (address") && !has("all the same"), "the device that _STA says is absent is not asked when another one works");
        { lai_nsnode_t *p = lai_resolve_path(0, "\\_SB_.I2CB.PSTA"); lai_variable_t v = LAI_VAR_INITIALIZER; u64 x = 9; LAI_CLEANUP_STATE lai_state_t s; lai_init_state(&s); if (p) { lai_eval(&v, p, &s); lai_obj_get_integer(&v, &x); }
          CHECK(x == 3, "left the firmware's power-up code alone, as the controller already answered"); }
        CHECK(strstr(status_seen, "Starting the touchpad") && !strstr(sys.status, "touchpad"), "showed \"Starting the touchpad\" while starting, and put the status line back");
        CHECK(hids[TP].powered && hids[TP].resets == 1, "told the touchpad to power on, then reset it");
        CHECK(state == 1 && has("working"), "working: %s", touchpad_status());
        CHECK(fx.id == 4 && fx.off == 8 && fy.off == 16 && fbtn[0].off == 0 && fbtn[1].off == 1 && fwheel.off == 24 && fx.sign, "found buttons, X, Y and wheel of the mouse report among the precision-touchpad reports");
        { int x0 = dw.xfers; touchpad_poll(); CHECK(dw.xfers <= x0 + 1 && nev == 0, "GPIO line high and not proven yet: one look without it, nothing there"); }
        send(1, 5, -3, 0); touchpad_poll();
        CHECK(nev == 1 && ev[0].dx == 5 && ev[0].dy == -3 && ev[0].b == 1 && ev[0].w == 0, "a report: moved 5, -3 with the left button down (got %d %d %d %d)", ev[0].dx, ev[0].dy, ev[0].w, ev[0].b);
        send(2, -100, 127, 1); send(0, 0, 0, -1); send(0, 1, 1, 0); touchpad_poll();
        CHECK(nev == 4 && ev[1].dx == -100 && ev[1].dy == 127 && ev[1].b == 2 && ev[1].w == 1 && ev[2].w == -1 && ev[2].b == 0 && ev[3].dx == 1, "three waiting reports read in one go: right button, wheel up and down");
        CHECK(!line_low(&hids[TP]), "nothing left waiting");
        { int x0 = dw.xfers, i; for (i = 0; i < 100; i++) touchpad_poll(); CHECK(dw.xfers == x0, "100 polls with nothing to say: no I2C traffic"); }
        CHECK(dw.errors == 0 && dw.nacks == 0, "the I2C controller was used correctly (no overruns, nothing changed while running)");
        CHECK(tpl == 4 && tpl_max >= 16, "transfers ran with firmware timers held off, and the TPL was put back");
        touchpad_set(0); CHECK(state == 3 && strstr(cfg, "off"), "touchpad off: stopped and remembered");
        send(1, 9, 9, 0); touchpad_poll(); CHECK(nev == 4, "and no longer read");
        return fails ? 1 : 0;
    }
    if (!strcmp(sc, "b")) {
        CHECK(has("SYNA2BA6") && has("I2C address 2c at 1000 kHz") && has("register 32"), "_CID as an EisaId number, the older I2cSerialBus form, _DSM written as a Switch");
        CHECK(has("no GPIO"), "no GPIO line: it will ask the touchpad");
        CHECK(state == 1, "working: %s", touchpad_status());
        { int i, x0 = hids[TP].plain_reads; for (i = 0; i < 10; i++) touchpad_poll(); CHECK(nev == 0 && hids[TP].plain_reads == x0 + 10, "asked 10 times with nothing to say: no movement"); }
        send(1, 7, 8, 0); touchpad_poll(); touchpad_poll();
        CHECK(nev == 1 && ev[0].dx == 7 && ev[0].dy == 8 && ev[0].b == 1, "a report is picked up when asked (got %d %d)", ev[0].dx, ev[0].dy);
        CHECK(dw.errors == 0, "the I2C controller was used correctly");
        return fails ? 1 : 0;
    }
    if (!strcmp(sc, "screen")) {
        CHECK(has("ELAN2514"), "the touch screen comes first in ACPI");
        CHECK(state == 1 && strstr(why, "ELAN0643"), "the touchpad is used: %s", touchpad_status());
        send(1, 3, 4, 0); touchpad_poll(); CHECK(nev == 1 && ev[0].dx == 3 && ev[0].dy == 4, "and moves the pointer");
        CHECK(gstate == 1 && strstr(gwhy, "ELAN2514") && drv[1].glass_ && !drv[0].glass_, "and the touch screen beside it: %s", touchscreen_status());
        { u8 r[8] = { 1, 1, 0, 0x00, 0x08, 0x00, 0x04, 1 }; H = &hids[0]; hid_queue(r, 8); now_us += 8000; touchpad_poll(); r[1] = 0; hid_queue(r, 8); now_us += 8000; touchpad_poll();
          CHECK(nev == 1 && scr.tap == 1 && scr.x > 14300 && scr.x < 14400 && scr.y > 4400 && scr.y < 4550, "a tap in the middle of the glass: a tap at %d,%d (1/100 mm), and the pointer is left alone", scr.x, scr.y); }
        send(0, 5, 6, 0); touchpad_poll(); CHECK(nev == 2 && ev[1].dx == 5, "the touchpad still works after that");
        { u8 r[4] = { 2, 1, 9, 9 }; H = &hids[0]; hid_queue(r, 4); now_us += 8000; touchpad_poll(); CHECK(nev == 2, "the mouse report some screens send as well is not used"); }
        CHECK(dw.errors == 0, "both I2C controllers were used correctly");
        return fails ? 1 : 0;
    }
    if (!strcmp(sc, "screen-only") || !strcmp(sc, "screen-abs")) {
        CHECK(state != 1 && gstate == 1 && strstr(gwhy, "touch screen"), "no touchpad answers, but the touch screen works: %s; touchpad: %s", touchscreen_status(), touchpad_status());
        { u8 r[8] = { 1, 1, 0, 0x00, 0x04, 0x00, 0x0c, 1 }; int i; H = &hids[0]; for (i = 0; i < 40; i++) { int y = 0xc00 - i * 40; r[5] = y; r[6] = y >> 8; hid_queue(r, 8); now_us += 8000; touchpad_poll(); } r[1] = 0; hid_queue(r, 8); now_us += 8000; touchpad_poll();
          CHECK(scr.sc < -5000 && !scr.tap && nev == 0, "a finger moving up the glass: scrolls %d mm", -scr.sc / 100); }
        CHECK(dw.errors == 0, "the I2C controller was used correctly");
        return fails ? 1 : 0;
    }
    if (!strcmp(sc, "power")) {
        CHECK(has("\\_SB_.SPIN (XXXX0001)"), "a device whose _STA never finishes was given up after a while, and the start went on");
        CHECK(has("switching it on (_PS0)") && pwr_reg == 3, "the controller did not answer, so its _PS0 ran and switched it on");
        CHECK(state == 1, "working: %s", touchpad_status());
        CHECK(now_us < 10000000, "the whole start took %.1f s of (simulated) time", now_us / 1e6);
        return fails ? 1 : 0;
    }
    if (!strcmp(sc, "power-hang")) {
        CHECK(state != 1 && has("switching it on (_PS0)"), "the controller never says it is on: _PS0 is given up, the start goes on (%s)", touchpad_status());
        CHECK(now_us < 15000000, "and ends after %.1f s of (simulated) time instead of hanging", now_us / 1e6);
        CHECK(strstr(cfg, "on") != 0, "the start finished (touchpad.cfg: %s)", cfg);
        return fails ? 1 : 0;
    }
    if (!strcmp(sc, "live-after-hang")) {
        CHECK(state == 3 && !dw.xfers, "on a read-only stick, after a start that stopped half-way, the touchpad is left off (%s)", touchpad_status());
        CHECK(strstr(test_mark, "off") != 0, "remembered in the firmware's settings memory, not on the stick");
        return fails ? 1 : 0;
    }
    if (!strcmp(sc, "live")) {
        CHECK(state == 1 && !has_cfg && !test_mark[0], "on a read-only stick it starts normally and leaves nothing behind (%s)", touchpad_status());
        return fails ? 1 : 0;
    }
    if (!strcmp(sc, "clock")) {                                     /* the pad's own clock: bursts, going round, other units */
        u8 r[4] = { 0 }; int i, dev = 65000, worst = 0; u64 real = 5000000, was = 0, x; fails = 0; D = &drv[0]; memset(D, 0, sizeof *D);
#define SCAN() (D->fscan_.size = 16, D->fscan_.off = 0)
        SCAN(); for (i = 0; i < 2000; i++) { real += 7300; dev += 73; if (i % 4 == 3) { int k; for (k = 3; k >= 0; k--) { int v = dev - k * 73; r[0] = v; r[1] = v >> 8; now_us = real; x = when(r, 4); if (was && abs((int)(x - was) - 7) > worst) worst = abs((int)(x - was) - 7); was = x; if (x > now_us / 1000) worst = 99; } } }
        CHECK(worst <= 1 && D->fscan_.size, "four reports at once: 7 ms apart all the same, also when the clock goes round (off by %d ms at most)", worst);
        memset(D, 0, sizeof *D); SCAN(); was = 0; for (i = 0; i < 600; i++) { real += 7300; dev += 7; r[0] = dev; r[1] = dev >> 8; now_us = real; when(r, 4); } CHECK(!D->fscan_.size, "a clock in other units is noticed and not used");
        memset(D, 0, sizeof *D); SCAN(); for (i = 0; i < 600; i++) { real += 7300; now_us = real; when(r, 4); } CHECK(!D->fscan_.size, "a clock that stands still: the same");
        return fails ? 1 : 0;
    }
    printf("unknown scenario %s\n", sc); return 2;
}
