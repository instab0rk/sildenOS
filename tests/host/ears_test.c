/* Keys and movements that our own driver fetches beside the firmware's (src/kernel/xhci.c, "keys and movements"), with a USB controller that is only pretended: it works on its rings as xHCI 1.2 says, and the firmware's driver, which
 * is pretended too, looks at its events late, as on a real PC while a game runs. Nothing may get lost, and every pipe has to go back.   tests/host/ears_test.sh */
#include "kernel.h"
#undef printf
int printf(const char *, ...); int vprintf(const char *, va_list); void *aligned_alloc(size_t, size_t);
static int bad, loud; static u64 us_ = 5000000; static EFI_BS bs_; EFI_BS *BS = &bs_; EFI_ST *ST; Sys sys; static u64 tpl_ = 4;
#define MUST(x) do { if (!(x)) { if (bad++ < 15) printf("WRONG in line %d: %s\n", __LINE__, #x); } } while (0)
static u32 bar[0x4000] __attribute__((aligned(65536)));
u64 ticks_ms(void) { return us_ / 1000; } int mapped(u64 a) { return a > 4096; } void klog(const char *f, ...) { va_list a; if (!loud) return; va_start(a, f); printf("   "); vprintf(f, a); va_end(a); }
int fib_on(void) { return 0; } void fib_sleep(u64 t) {} void fib_doing(const char *s) {} void sleep_ms(int n) { us_ += n * 1000; } void *laihost_scan(const char *s, size_t i) { return 0; } int fp_seen;
uint32_t laihost_pci_readd(uint16_t s, uint8_t b, uint8_t d, uint8_t f, uint16_t o) { return o == 0x10 ? (u32)(u64)bar | 4 : o == 0x14 ? (u32)((u64)bar >> 32) : o == 4 ? 6 : o == 8 ? 0x0C033000 : 0; } void laihost_pci_writed(uint16_t s, uint8_t b, uint8_t d, uint8_t f, uint16_t o, uint32_t v) {}
#include "../../src/kernel/xhci.c"
/* ---- the controller ---- */
typedef struct { u64 deq; int cyc, rung, loaded; } MEp; typedef struct { u8 q[64][8]; int h, t; u32 lost; int stall; } MDev; enum { SLOTS = 12, MINE = 16 };
static MEp ep_[SLOTS][32]; static MDev md[SLOTS]; static u32 ctx_[SLOTS][1024] __attribute__((aligned(4096))); static u64 dcbaa[256] __attribute__((aligned(4096))); static u64 cptr, shadow; static int ccyc, crr, mute, refuse; static struct { u64 base; int i, c; } mi[8];
#define OPR(i) bar[8 + (i)]
#define RUN(i) bar[0x800 + (i)]
#define BELL(i) bar[0xC00 + (i)]
static void event(int n, u64 p, u32 w2, u32 w3) { u32 *r = &RUN(8 + n * 8); u64 b = r[4] | (u64)r[5] << 32, s; u32 *e; if (!(r[2] & 0xffff) || !b) return; if (mi[n].base != b) mi[n].base = b, mi[n].i = 0, mi[n].c = 1; s = *(u64 *)b; e = (u32 *)(s + mi[n].i * 16); e[0] = (u32)p; e[1] = p >> 32; e[2] = w2; e[3] = (w3 & ~1u) | mi[n].c; if (++mi[n].i == ((u64 *)b)[1] % 65536) mi[n].i = 0, mi[n].c ^= 1; }
static u32 *ec(int s, int d) { return ctx_[s] + d * 16; }
static void load(int s, int d) { u64 q = ec(s, d)[2] | (u64)ec(s, d)[3] << 32; ep_[s][d].deq = q & ~15ull; ep_[s][d].cyc = q & 1; ep_[s][d].loaded = 1; }
static void save(int s, int d) { u64 q = ep_[s][d].deq | ep_[s][d].cyc; ec(s, d)[2] = (u32)q; ec(s, d)[3] = q >> 32; }
static u32 *next_(u64 *p, int *c) { u32 *t; for (;;) { t = (u32 *)*p; if ((int)(t[3] & 1) != *c) return 0; if ((t[3] >> 10 & 63) != 6) return t; if (t[3] & 2) *c ^= 1; *p = (t[0] | (u64)t[1] << 32) & ~15ull; } }
static void step(void) {
    int s, d, k; u32 *t; for (k = 0; k < 8; k++) if (!(RUN(10 + k * 8) & 0xffff)) mi[k].base = 0;      /* a ring of events that is set up again begins at its start */
    u64 v = OPR(6) | (u64)OPR(7) << 32; if (v != shadow) { if (v & 6) { if (crr && mute < 2) { crr = 0; event(0, cptr, 24u << 24, 33 << 10); } } else if (!crr) cptr = v & ~63ull, ccyc = v & 1; shadow = crr << 3; OPR(6) = (u32)shadow; OPR(7) = 0; }
    if (BELL(0) != ~0u) { MUST(!BELL(0)); BELL(0) = ~0u; crr = 1; } if (crr && !mute) while ((t = next_(&cptr, &ccyc))) { int ty = t[3] >> 10 & 63, c = 1; s = t[3] >> 24; d = t[3] >> 16 & 31; if (ty == 15 || ty == 16 || ty == 14) { u32 st; MUST(s && s < SLOTS && dcbaa[s] && d); st = ec(s, d)[0] & 7;
            if (ty == 15) { if (st != 1) c = 19; else save(s, d), ec(s, d)[0] = (ec(s, d)[0] & ~7u) | 3, ep_[s][d].rung = 0; } else if (ty == 14) { if (st != 2) c = 19; else ec(s, d)[0] = (ec(s, d)[0] & ~7u) | 3; } else if (st != 3) c = 19; else if (refuse && !--refuse) c = 17; else ec(s, d)[2] = t[0], ec(s, d)[3] = t[1], load(s, d); } else if (ty != 23) c = 5;
        event(0, cptr, (u32)c << 24, (u32)s << 24 | 33 << 10); cptr += 16; }
    shadow = crr << 3; OPR(6) = (u32)shadow; OPR(7) = 0;
    for (s = 1; s < SLOTS; s++) { if (BELL(s) != ~0u) { d = BELL(s) & 31; BELL(s) = ~0u; if (dcbaa[s] && (ec(s, d)[0] & 7)) { if ((ec(s, d)[0] & 7) == 3) ec(s, d)[0] = (ec(s, d)[0] & ~7u) | 1; if (!ep_[s][d].loaded) load(s, d); ep_[s][d].rung = 1; } } if (!dcbaa[s]) continue;
        for (d = 3; d < 32; d++) if (ep_[s][d].rung && (ec(s, d)[0] & 7) == 1) while (md[s].h != md[s].t || md[s].stall) { int n = 8; if (!(t = next_(&ep_[s][d].deq, &ep_[s][d].cyc))) break; if (md[s].stall) { md[s].stall = 0; ec(s, d)[0] = (ec(s, d)[0] & ~7u) | 2; save(s, d); event(t[2] >> 22, ep_[s][d].deq, 4u << 24, (u32)s << 24 | d << 16 | 32 << 10); break; }
            MUST((t[3] >> 10 & 63) == 1 && (t[2] & 0xffff) == ec(s, d)[1] >> 16); memcpy((void *)(t[0] | (u64)t[1] << 32), md[s].q[md[s].t % 64], n); md[s].t++; n = (t[2] & 0xffff) - n; event(t[2] >> 22, ep_[s][d].deq, (n ? 13u : 1u) << 24 | n, (u32)s << 24 | d << 16 | 32 << 10); ep_[s][d].deq += 16; } }
}
/* a device keeps MINE reports at most, until somebody fetches them */
static u32 seq[SLOTS], heard_[SLOTS], odd_, gone_[SLOTS], sick[SLOTS]; static void report(int s) { u8 b[8] = { 0 }; if (md[s].h - md[s].t >= MINE) { md[s].lost++; seq[s]++; return; } *(u32 *)b = ++seq[s]; b[7] = s; memcpy(md[s].q[md[s].h++ % 64], b, 8); }
static u32 was_[SLOTS]; static void got(int s, const u8 *b) { u32 n = *(u32 *)b; MUST(b[7] == s); if (n != was_[s] + 1) odd_ += s != 5, gone_[s] += n - was_[s] - 1; was_[s] = n; heard_[s]++; }
/* ---- the firmware's driver: one report ordered at a time ---- */
static u32 fc[256 * 4] __attribute__((aligned(4096))), fe[256 * 4] __attribute__((aligned(4096))); static u64 fseg[2] __attribute__((aligned(64))); static struct { u32 r[16 * 4]; u8 b[64]; int i, c, on, pad[13]; } fp[SLOTS] __attribute__((aligned(4096))); static int fci, fcc = 1, fei, fec = 1, answers, orders, restarts; static u64 late = 10;
static void fw_order(int s) { u32 *t = fp[s].r + fp[s].i * 4; t[0] = (u32)(u64)fp[s].b; t[1] = (u64)fp[s].b >> 32; t[2] = ec(s, 3)[1] >> 16; t[3] = 1 << 10 | 1 << 5 | 4 | fp[s].c; if (++fp[s].i == 15) { t += 4; t[0] = (u32)(u64)fp[s].r; t[1] = (u64)fp[s].r >> 32; t[3] = 6 << 10 | 2 | fp[s].c; fp[s].i = 0; fp[s].c ^= 1; } BELL(s) = 3; }
static void fw_cmd(void) { u32 *t = fc + fci * 4; t[0] = t[1] = t[2] = 0; t[3] = 23 << 10 | fcc; orders++; if (++fci == 255) { t += 4; t[0] = (u32)(u64)fc; t[1] = (u64)fc >> 32; t[3] = 6 << 10 | 2 | fcc; fci = 0; fcc ^= 1; } BELL(0) = 0; step(); }
static void fw_look(void) { int n; if (tpl_ > 8) return; for (n = 0; n < 500; n++) { u32 *e = fe + fei * 4; int ty = e[3] >> 10 & 63, s = e[3] >> 24; if ((int)(e[3] & 1) != fec) break; if (ty == 33) { u64 p = e[0] | (u64)e[1] << 32; MUST(p >= (u64)fc && p < (u64)(fc + 1024)); if (e[2] >> 24 != 24) answers++; } if (ty == 32 && fp[s].on) { if (e[2] >> 24 == 13 || e[2] >> 24 == 1) { got(s, fp[s].b); fw_order(s); } } if (++fei == 256) fei = 0, fec ^= 1; } { u64 d = (u64)(fe + fei * 4); RUN(14) = (u32)d | 8; RUN(15) = d >> 32; } }
static void fw_on(int s, int on) { if (on == fp[s].on) return; fp[s].on = on; if (on) { fw_order(s); return; } /* as EDK2 does it: the pipe is stopped and put behind what was ordered */ step(); fw_look(); if ((ec(s, 3)[0] & 7) == 1) save(s, 3), ec(s, 3)[0] = (ec(s, 3)[0] & ~7u) | 3, ep_[s][3].rung = 0; { u64 q = (u64)(fp[s].r + fp[s].i * 4) | fp[s].c; ec(s, 3)[2] = (u32)q; ec(s, 3)[3] = q >> 32; load(s, 3); } }
static void device(int s, int port, int max) { memset(ctx_[s], 0, sizeof ctx_[s]); memset(ep_[s], 0, sizeof ep_[s]); memset(&md[s], 0, sizeof md[s]); memset(&fp[s], 0, sizeof fp[s]); fp[s].c = 1; ctx_[s][0] = 3 << 20; ctx_[s][1] = (port + 1) << 16; ec(s, 1)[0] = 1; ec(s, 3)[0] = 3; ec(s, 3)[1] = 7 << 3 | max << 16; ec(s, 3)[2] = (u32)(u64)fp[s].r | 1; ec(s, 3)[3] = (u64)fp[s].r >> 32; dcbaa[s] = (u64)ctx_[s]; was_[s] = seq[s]; fw_on(s, 1); }
/* ---- the firmware's services ---- */
static void (*tick_)(EFI_EVENT, void *); static u64 raise(u64 t) { u64 o = tpl_; MUST(t >= o); tpl_ = t; return o; } static void restore(u64 t) { tpl_ = t; } static EFI_STATUS stall(u64 n) { us_ += n; step(); return 0; } static EFI_STATUS cev(u32 t, u64 l, void *f, void *c, EFI_EVENT *e) { tick_ = f; *e = (void *)1; return 0; } static EFI_STATUS sett(EFI_EVENT e, int t, u64 n) { if (!t) tick_ = 0; return 0; } static EFI_STATUS cle(EFI_EVENT e) { tick_ = 0; return 0; }
static EFI_STATUS conn(EFI_HANDLE a, EFI_HANDLE *b, void *c, u8 r) { restarts++; return 0; } static EFI_STATUS disc(EFI_HANDLE a, EFI_HANDLE b, EFI_HANDLE c) { return 0; }
static EFI_STATUS where_(void *p, u64 *s, u64 *b, u64 *d, u64 *f) { *s = 0; *b = 13; *d = *f = 0; return 0; } static EFI_STATUS alloc(void *p, int t, int m, u64 n, void **h, u64 a) { *h = aligned_alloc(4096, n * 4096); return 0; } static EFI_STATUS map_(void *p, int op, void *h, u64 *n, u64 *d, void **m) { *d = (u64)h; return 0; }
static PciIo io_; void *proto(EFI_HANDLE h, EFI_GUID g) { return &io_; }
static void run(int ms) { static u64 look_; while (ms--) { us_ += 1000; step(); if (tick_) tick_(0, 0); if (ticks_ms() - look_ >= late) look_ = ticks_ms(), fw_look(); } }
static void fn(void *ctx, const u8 *b, int n, int bad_) { int s = (int)(u64)ctx; if (bad_) sick[s]++; else { MUST(n == 8); got(s, b); } }
static void fresh(void) { int i; memset(bar, 0, sizeof bar); bar[0] = 0x01200020; bar[1] = 24u << 24 | 8 << 8 | 32; bar[4] = 4; bar[5] = 0x3000; bar[6] = 0x2000; for (i = 0; i < 256; i++) BELL(i) = ~0u; memset(fe, 0, sizeof fe); memset(fc, 0, sizeof fc); fci = fei = 0; fcc = fec = 1; memset(mi, 0, sizeof mi); memset(dcbaa, 0, sizeof dcbaa); fseg[0] = (u64)fe; fseg[1] = 256;
    OPR(0) = 1; OPR(2) = 1; OPR(12) = (u32)(u64)dcbaa; OPR(13) = (u64)dcbaa >> 32; OPR(14) = 32; RUN(10) = 1; RUN(12) = (u32)(u64)fseg; RUN(13) = (u64)fseg >> 32; RUN(14) = (u32)(u64)fe; RUN(15) = (u64)fe >> 32; cptr = (u64)fc; ccyc = 1; crr = 0; shadow = 0; mute = refuse = 0; device(3, 6, 8); device(4, 16, 64); device(5, 10, 8); fw_cmd(); fw_cmd(); run(50); MUST(answers == orders); }
static int lend(int s, int port, int max) { const char *w; int i; fw_on(s, 0); i = xhci_ear((void *)7, port, 0x81, max, fn, (void *)(u64)s, &w); if (i < 0) { if (loud) printf("   no: %s\n", w ? w : "later"); fw_on(s, 1); } return i; }
static void back(int i, int s) { xhci_unear(i, (void *)(u64)s, 0); step(); fw_on(s, 1); }
int main(void) {
    int i, j, k, m; u32 n, l; bs_.RaiseTPL = (void *)raise; bs_.RestoreTPL = (void *)restore; bs_.Stall = (void *)stall; bs_.CreateEvent = (void *)cev; bs_.SetTimer = (void *)sett; bs_.CloseEvent = (void *)cle; bs_.ConnectController = (void *)conn; bs_.DisconnectController = (void *)disc; io_.Where = where_; io_.Allocate = alloc; io_.Map = map_;
    fresh(); for (i = 0; i < 200; i++) report(3), run(5), report(3), run(20); run(100); MUST(heard_[3] == 400); late = 120; n = md[3].lost; for (i = 0; i < 4000; i++) report(4), run(1); printf("the firmware alone, late: %u of 4000 movements never came\n", md[4].lost); MUST(md[4].lost > 1000); late = 10; run(300); memset(gone_, 0, sizeof gone_); odd_ = 0; was_[4] = seq[4]; md[4].lost = 0;
    /* both are fetched by us, with a firmware that is as late, and with orders of its own in between: nothing is lost */
    k = lend(3, 6, 8); m = lend(4, 16, 64); MUST(k >= 0 && m >= 0 && k != m); late = 120; n = heard_[4]; l = heard_[3]; for (i = 0; i < 20000; i++) { for (j = 0; j < 8; j++) report(4), step(); if (i % 7 == 0) report(3); if (i % 31 == 0) fw_cmd(); if (i % 11 == 0) report(5); run(1); if (i % 1000 == 999) xhci_ears(); } late = 10; run(50); printf("ours: %u movements, %u keys, %u lost\n", heard_[4] - n, heard_[3] - l, md[4].lost + md[3].lost); MUST(heard_[4] - n == 160000 && heard_[3] - l == 2858 && !md[4].lost && !md[3].lost && !odd_ && answers == orders && !sick[3] && !sick[4]); MUST(xhci_uses((void *)7, 6) == 1 && !xhci_uses((void *)7, 10) && xhci_uses((void *)7, -1) == 1);
    /* there and back, again and again */
    back(k, 3); back(m, 4); MUST(!hand && !restarts); run(30); for (i = 0; i < 300; i++) { k = lend(3, 6, 8); MUST(k >= 0); for (j = 0; j < 5; j++) report(3), run(3); if (i % 3 == 0) fw_cmd(); back(k, 3); for (j = 0; j < 5; j++) report(3), run(12); } run(50); MUST(!odd_ && was_[3] == seq[3] && answers == orders && !restarts);
    /* the chip for Bluetooth beside them: it comes and goes, and the pipe for keys stays */
    k = lend(3, 6, 8); { int p[4][3] = { { 3, 7, 16 }, { 5, 6, 64 }, { 4, 2, 64 } }, a[3] = { 0x81, 0x82, 2 }, mx[3] = { 16, 64, 64 }; device(6, 13, 16); ec(6, 5)[0] = ec(6, 4)[0] = 3; ec(6, 5)[1] = 6 << 3 | 64 << 16; ec(6, 4)[1] = 2 << 3 | 64 << 16; for (i = 4; i < 6; i++) ec(6, i)[2] = (u32)(u64)fp[9].r | 1, ec(6, i)[3] = (u64)fp[9].r >> 32; fw_on(6, 0); ec(6, 1)[0] = 3; ec(6, 1)[2] = ec(6, 4)[2]; ec(6, 1)[3] = ec(6, 4)[3];
      for (i = 0; i < 20; i++) { const char *w = xhci_guest(0, (void *)7, p); MUST(!w); MUST(xhci_lend(0, a, mx)); report(3); run(3); MUST(xhci_there(0)); xhci_close(0); MUST(!xhci_there(0) && ear[k].slot == 3); report(3); run(3); } dcbaa[6] = 0; } MUST(!odd_ && was_[3] == seq[3] && !restarts);
    /* an error on the pipe: who listens hears of it once, and the firmware can go on */
    md[3].stall = 1; run(5); MUST(sick[3] == 1); xhci_ears(); MUST(sick[3] == 1); back(k, 3); report(3); run(30); MUST(was_[3] == seq[3] && !restarts && !hand);
    /* pulled out */
    k = lend(3, 6, 8); dcbaa[3] = 0; xhci_unear(k, (void *)3, 1); xhci_ears(); step(); MUST(!hand && !restarts); device(3, 6, 8); report(3); run(30); MUST(was_[3] == seq[3]); k = lend(3, 6, 8); dcbaa[3] = 0; xhci_ears(); MUST(sick[3] == 2); xhci_unear(k, (void *)3, 0); step(); MUST(!hand && !restarts); device(3, 6, 8);
    /* refused, or not to be told apart: nothing has changed */
    refuse = 1; MUST(lend(3, 6, 8) < 0); report(3); run(30); MUST(was_[3] == seq[3] && !hand && !restarts); MUST(lend(3, 20, 8) < 0 && !hand); MUST(lend(3, 6, 32) < 0 && !hand); k = lend(4, 20, 64); MUST(k >= 0); run(1); back(k, 4); report(3); report(4); run(40); MUST(was_[3] == seq[3] && was_[4] == seq[4] && !restarts);
    /* a pipe that does not go back: the firmware starts everything anew, and both who listen hear of it */
    k = lend(3, 6, 8); m = lend(4, 16, 64); run(1); refuse = 1; i = sick[4]; xhci_unear(k, (void *)3, 0); MUST(restarts == 1 && sick[4] == i + 1 && !hand); xhci_unear(m, (void *)4, 0); memset(kept, 0, sizeof kept); fresh();
    /* the controller does not answer orders any more; the firmware has started it anew by itself */
    mute = 2; MUST(lend(3, 6, 8) < 0); MUST(!hand); mute = 0; memset(kept, 0, sizeof kept); fresh(); restarts = 0; k = lend(3, 6, 8); MUST(k >= 0); i = sick[3]; OPR(1) = 1; xhci_ears(); MUST(sick[3] == i + 1 && !hand && !restarts); xhci_unear(k, (void *)3, 0);
    printf(bad ? "%d WRONG\n" : "ALL PASSED\n", bad); return bad != 0;
}
