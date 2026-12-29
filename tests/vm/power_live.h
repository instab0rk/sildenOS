/* A pretend Ryzen for tests/vm/power.py: the registers of every thread, and a processor that gets warm. How much it has to do is a byte at 0x60010 (0 to 100); one at 0x60011 tells every change, and one at 0x60012 says that a film runs. */
#define FILM_LIVE (*(volatile u8 *)0x60012)
static u64 live_reg[64][3]; static u32 live_e; static int live_t = 45 * 256; static u64 live_at;      /* 0 enable, 1 request */
static int live_watts(void) { int p = (int)(live_reg[0][1] & 255); if (!(live_reg[0][0] & 1)) p = 166; return 3 + *(volatile u8 *)0x60010 * p * p / 100 * p / 166 / 166 * 45 / 166; }
static void live_run(void) { u64 t = ticks_ms(); if (!live_at) live_at = t; while (live_at + 100 <= t) { int w = live_watts(), want = (30 + w * 3) * 256; live_at += 100; live_t += (want - live_t) / 80; live_e += w * 6554; } }
int live_temp(void) { live_run(); return live_t / 256; }
static u64 live_rdmsr(u32 m) { u64 *r = live_reg[thread_id()]; live_run(); return m == M_CAP ? 166u << 24 | 81 << 16 | 46 << 8 | 16 : m == M_ENABLE ? r[0] : m == M_REQ ? r[1] : m == M_UNIT ? 16 << 8 : m == M_PKG ? live_e : 0; }
static void live_wrmsr(u32 m, u64 v) { static int n[64]; int i = thread_id(); if (m == M_ENABLE) live_reg[i][0] = v; else if (m == M_REQ) { live_reg[i][1] = v; if (n[i]++ < 3 || *(volatile u8 *)0x60011) klog("live: thread %d may do %d, at least %d\n", i, (int)(v & 255), (int)(v >> 8 & 255)); } }
#define rdmsr_ live_rdmsr
#define wrmsr_ live_wrmsr
