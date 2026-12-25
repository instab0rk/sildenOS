/* The pretend I2C hardware inside a running system: tests/vm/live.py builds a kernel with -DTP_LIVE, whose touchpad driver
 * uses this instead of registers. The touchpad starts to report fingers 8 seconds after it was switched to finger mode:
 * 2 seconds one finger, then two fingers, and again. The pretend firmware (fakefw.c) sees the same devices, through a page of memory. */
static int fails, live_bad; 
#define printf(...) do { live_bad++; klog(__VA_ARGS__); } while (0)
#define ctl_dead() 0
#define hid_waiting live_hid_waiting
#include "../../tests/host/i2c_model.h"
#undef printf
#define SHARE_AT 0x0E000000
typedef struct { u64 magic; int (*waiting)(int k); int (*read)(int k, u8 *b, int n); int version; } Share;
static u8 live_five[600]; static int live_len, live_scan; static u64 live_t0, live_next;
static void live_gen(void) {                                       /* at TPL 31: what the fingers did since the last look */
    u64 now = ticks_ms(), t; int k, two; Hid *o = H; u8 r[1 + 30 + 4];
    if (hids[0].mode != 3) { if (hids[0].mode == 0) live_t0 = 0; return; } if (!live_t0) { live_t0 = now; return; }
    if (now < live_t0 + 8000 || now < live_next) return; live_next = now + 8;
    t = (now - live_t0 - 8000) % 4000; two = (now - live_t0 - 8000) / 4000 & 1; if (t > 2100) return;
    if (((hids[0].qh - hids[0].qt) & 15) > 12) return;
    memset(r, 0, sizeof r); r[0] = 1; live_scan += 80;
    for (k = 0; k <= two; k++) { u8 *q = r + 1 + k * 6; int x = two ? 1000 + k * 900 : 500 + (int)t, y = two ? 3000 - (int)t : 1500; if (t > 2000) x = two ? 1000 + k * 900 : 2500, y = two ? 1000 : 1500; q[0] = 1 | (t <= 2000) << 1; q[1] = k; q[2] = x; q[3] = x >> 8; q[4] = y; q[5] = y >> 8; }
    r[31] = live_scan; r[32] = live_scan >> 8; r[33] = 1 + two; H = &hids[0]; hid_queue(r, sizeof r); H = o;
}
static int live_waiting(int k) { u64 t = BS->RaiseTPL(31); int w; live_gen(); w = line_low(&hids[k]); BS->RestoreTPL(t); return w; }
static int live_read(int k, u8 *b, int n) { u64 t = BS->RaiseTPL(31); Hid *h = &hids[k]; int i, l = 0; memset(b, 0, n); if (line_low(h)) { l = h->ql[h->qt]; for (i = 0; i < l && i < n; i++) b[i] = h->q[h->qt][i]; h->qt = (h->qt + 1) & 15; } BS->RestoreTPL(t); return l; }
static void live_init(void) {
    static int done; int i, a = 0, e = 0, k; Share *s = (Share *)(uintptr_t)SHARE_AT; if (done) return; done = 1;
    for (i = 8; i < 100 && !a; i++) if (!memcmp(ptp_and_mouse + i, "\x09\x22\xa1\x02", 4)) a = i; for (i = a; i < 200 && !e; i++) if (!memcmp(ptp_and_mouse + i, "\xc0\x05\x0d\x55\x0c", 5)) e = i + 1;
    memcpy(live_five, ptp_and_mouse, a); live_len = a; for (k = 0; k < 5; k++) { live_five[live_len++] = 0x05; live_five[live_len++] = 0x0d; memcpy(live_five + live_len, ptp_and_mouse + a, e - a); live_len += e - a; }
    memcpy(live_five + live_len, ptp_and_mouse + e, sizeof ptp_and_mouse - e); live_len += sizeof ptp_and_mouse - e;
    hid_setup(0, 0xFEDC2000, 9, 0x2c, 0x20, live_five, live_len); hids[0].desc[10] = 64; hid_setup(1, 0xFEDC3000, 0x82, 0x0a, 1, screen_and_mouse, sizeof screen_and_mouse);
    for (i = 0; i < 2; i++) memcpy(regs[i], fw_regs[i], sizeof regs[i]);
    if (s->magic == 0x5746454b4146ull) { s->waiting = live_waiting; s->read = live_read; }
}
#define MODEL_CALL(x) u64 t = BS->RaiseTPL(31); live_init(); live_gen(); { x; } BS->RestoreTPL(t)
static u32 live_rd(u64 a) { u32 v; MODEL_CALL(v = mrd(a)); return v; }
static void live_wr(u64 a, u32 v) { MODEL_CALL(mwr(a, v)); }
#define mrd live_rd
#define mwr live_wr
