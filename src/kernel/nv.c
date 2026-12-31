/* NVIDIA's own driver inside sildenOS, without a Linux (nvidia/). First step: the file /system/nvidia/driver.snv is put into memory and its two parts are started and ended on a helper core. No device is touched.
 * It has to be below 2 GB: it was compiled for a kernel, whose addresses fit into 32 bits. */
#include "kernel.h"
#include "nvapi.h"
u64 rdtsc_(void); void random_bytes(void *p, int n); i64 zstd_unpack(const u8 *p, i64 n, u8 *out, i64 cap); void *code_low(size_t n);
#define DRIVER "/system/nvidia/driver.snv"
static struct { u8 *at; u64 size; const Drv *d; volatile int step, result; u64 t0, t1, t2; } N;
static void *a_mem(u64 n) { return malloc(n); } static void a_unmem(void *p) { free(p); } static void *a_pages(u64 n) { return page_alloc(n); } static void a_unpages(void *p, u64 n) { page_free(p, n); }
static u64 a_ns(void) { u64 t = rdtsc_(), k = tsc_ms(); return t / k * 1000000 + t % k * 1000000 / k; } static void a_delay(u64 us) { udelay(us); } static void a_say(const char *s) { klog("nvidia: %s\n", s); } static u32 a_date(void) { return 0; }
static const Api api = { API_VERSION, a_mem, a_unmem, a_pages, a_unpages, a_ns, a_delay, a_say, random_bytes, a_date, thread_id, cores };
/* The file into memory, at N.at */
static int load(char *why, int wn) {
    size_t n; u8 *f, *raw; u32 *h, *r, base, len, size, places, i, w = 0; u64 at; if (N.at) return 1; if (!(f = (u8 *)read_file(DRIVER, &n))) { snprintf(why, wn, DRIVER " is not there"); return 0; }
    h = (u32 *)f; if (n < 28 || memcmp(f, "SNV1", 4)) { free(f); snprintf(why, wn, DRIVER " is not a driver"); return 0; } base = h[1]; len = h[2]; size = h[3]; places = h[4];
    if (len > size || size > 64 << 20 || places > 1 << 22 || h[5] >= len || h[6] != len + places * 4 || !(raw = malloc(h[6]))) { free(f); snprintf(why, wn, DRIVER " is damaged, or there is not enough memory"); return 0; }
    if (zstd_unpack(f + 28, n - 28, raw, h[6]) != h[6]) { free(raw); free(f); snprintf(why, wn, DRIVER " is damaged"); return 0; }
    if (!(N.at = code_low(size))) { free(raw); free(f); snprintf(why, wn, "there are no %d MB of memory below 2 GB", (int)(size >> 20)); return 0; }
    N.size = size; at = (u64)N.at; memcpy(N.at, raw, len); memset(N.at + len, 0, size - len); r = (u32 *)(raw + len);
    for (i = 0; i < places; i++) { w += r[i] >> 1; if (w > len - (r[i] & 1 ? 8 : 4)) break; if (r[i] & 1) *(u64 *)(N.at + w) += at - base; else *(u32 *)(N.at + w) += (u32)(at - base); }
    { const Drv *(*entry)(const Api *) = (const Drv *(*)(const Api *))(N.at + h[5]); free(raw); free(f); if (i < places || !(N.d = entry(&api)) || N.d->version != API_VERSION) { page_free(N.at, N.size); memset(&N, 0, sizeof N); snprintf(why, wn, DRIVER " is of another version than this sildenOS"); return 0; } }
    klog("nvidia: %d KB at %llx, %d places corrected\n", (int)(N.size >> 10), at, (int)places); return 1;
}
static int work(void *a) { N.step = 1; N.t0 = a_ns(); N.result = N.d->start(); N.t1 = a_ns(); N.step = 2; if (!N.result) N.d->stop(); N.t2 = a_ns(); N.step = 3; return 0; }
int nv_try(void) {
    char why[200]; int id, k; u64 t = ticks_ms(); static int stuck; if (stuck) { printf("The driver stands still since an earlier try. Restart the PC first.\n"); return 1; } if (cores() < 2) { printf("This needs more than one core.\n"); return 1; }
    if (!load(why, sizeof why)) { printf("%s.\n", why); return 1; } printf(T_SUB "The driver is in memory (%d MB). It is started without a card ..." T_TEXT "\n", (int)(N.size >> 20)); redraw(); N.step = 0; N.result = -1; id = spawn(work, 0);
    while (!task_done(id) && ticks_ms() - t < 20000) getkey(20); k = N.step;
    if (k != 3) { stuck = 1; klog("nvidia: it stopped in step %d\n", k); printf(T_BAD "It %s while it was being %s." T_TEXT " log nvidia\n", task_done(id) ? "crashed" : "stands still", k < 2 ? "started" : "ended"); return 1; } task_join(id);
    if (N.result) { printf(T_BAD "The driver's %s part does not start." T_TEXT " log nvidia\n", N.result == 1 ? "first" : "display"); return 1; }
    k = N.d->lacking(); klog("nvidia: started in %d us, ended in %d us, %d functions are lacking, %d bytes did not come back\n", (int)((N.t1 - N.t0) / 1000), (int)((N.t2 - N.t1) / 1000), k, (int)N.d->memory());
    printf(T_OK "NVIDIA's driver starts and ends in sildenOS." T_TEXT " %d us, %d functions were asked for that are not there yet, %d bytes did not come back.\n", (int)((N.t1 - N.t0) / 1000), k, (int)N.d->memory()); return 0;
}
