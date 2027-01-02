/* NVIDIA's own driver inside sildenOS, without a Linux (nvidia/). The file driver.snv, which comes with sildenOS (tools/nvidia-driver.sh), is put into memory, below 2 GB: it was compiled for a kernel, whose addresses fit into 32 bits.
 *     gpu native              both parts are started and ended on a helper core. No device is touched
 *     gpu native look [s]     the core of it takes the real card, the one in pass.cfg, reads its name, temperature and power, and gives it back. No picture
 *     gpu native test <what>  the same way without NVIDIA's driver, with a card that is only pretended, and something goes wrong on purpose. "really" behind it: as if the card were real, up to switching off the PC
 *     gpu native screens      the same as look, but without an end: the screens on the card's own connectors show sildenOS (show.c), until "gpu native screens off", or until something is not right. The firmware's screens are the way back
 *     gpu native auto on      the screens come by themselves when the PC starts. Only when there is such a card, and only after somebody has seen and kept them once (nv_auto)
 * Three cores take part:
 *  - the driver has one for itself (work). It asks here for memory, for what the card may reach (pass.c: the IOMMU's table starts empty), and for the card's settings.
 *  - the guard has another one. It is there before the driver, never asks the driver for anything, and only reads what that writes down (Seen). At the limit, or when no value came for 3 seconds, or when something takes too long,
 *    it asks for the end; when that does not come, or the driver has crashed, it cuts the card off by itself: no bus mastering, an empty table (pass_quiet). Then only without electricity does the card begin anew.
 *  - the main core shows the values, gives out memory, and watches the guard.
 * Before the card's own processor runs, nobody can read its temperature: these cards have no open register for it. So that time is short (START), and there is no load in it. */
#include "../vendor/bearssl/inner.h"
#include "kernel.h"
#include "pass.h"
#include "nvapi.h"
int pass_card(int vendor, int chip), gpu_lost_before(void), write_note(const char *path, const char *t); void notify(int col, const char *cmd, const char *title, const char *f, ...), reboot(int type), splash_step(int pct, const char *what);
u64 rdtsc_(void); void random_bytes(void *p, int n), pause_(void); i64 zstd_unpack(const u8 *p, i64 n, u8 *out, i64 cap); void *code_low(size_t n); EFI_FILE *file_open(const char *path, int write); int vm_running(void);
#define DRIVER "/system/firmware/nvidia/driver.snv"      /* beside the other files that come with sildenOS, so that every older update and upgrade brings it too */
#define FROM "NVIDIA's version 620.73.04"
enum { START = 10, PATIENCE = 5, FINISH = 8, SILENT = 3, WATTS = 150 };       /* seconds: how long the start may take before the end is asked for; then how long until the card is cut off; the end; without a value. Without load it needs 10 to 50 W */
static struct { u8 *at; u64 size; const Drv *d; volatile int step, result; u64 t0, t1, t2; } N;
/* one card: what is asked of it (c), what is seen of it (s) */
static struct { Card c; Seen s; int real, how, live, stands, result, guard, card, limit, id, core; volatile int run, done, want, cut, over; volatile u64 beat, main; u64 t0, cut_at, dog; const char *volatile why; char text[120], late[120]; u8 *file[2]; u32 size[2]; } J; static int broken, leak, orphan, ending; static u64 stepped; extern int *nobreak, brk_flag; void outb_(int port, int v);      /* stepped: when step_() was last there; orphan: whoever should call it has crashed */
static const struct { const char *name, *sum; u32 size; } F[2] = { { "gsp_ga10x.bin", "db14c665049472a75bc2f1f1ba8f96345da76188aa9debc287c694445a3f19f2", 18278552 }, { "ucodes_ga10x.bin", "bbd68cb1b51f074e2d91107ed3dd10e813bbeadc6947859690f92331625cf58c", 56128512 } };      /* the program of the card's own processor, and its helpers. They are NVIDIA's and not part of sildenOS */

/* What the card may take and how warm it may get before the guard ends the driver. When it shows sildenOS there may be games: then it is what the card is made for, 360 W (its own limit holds it there, so only what stays above counts) and 85
 * degrees. For a look at it, without any load, much less */
static int most_watt(void) { return J.c.show ? 360 : WATTS; } static int most_temp(void) { return J.c.show && J.limit == 75 ? 85 : J.limit; }
/* ---- waiting without work: the driver's core and the guard's are there as long as the card's screens are, and mostly they wait. AMD's processors can sleep until a time of their own clock, or until somebody writes to a place
 * in memory (MWAITX with a timer, AMD64 Manual 3). Where that is not there, or takes longer than it should, they go round in circles as before ---- */
asm(".text\n.globl nap_\nnap_:\n push %rbx\n mov %rdx,%rbx\n mov %rcx,%rax\n xor %ecx,%ecx\n xor %edx,%edx\n .byte 0x0f,0x01,0xfa\n xor %eax,%eax\n mov $2,%ecx\n .byte 0x0f,0x01,0xfb\n pop %rbx\n ret\n");
void nap_(volatile void *line, u64 ticks), cpuid_(u32 l, u32 *r); static u8 bed_[192]; static volatile int naps; static u32 long_naps;
#define BED ((volatile u32 *)(((u64)bed_ + 63) & ~63ull))
static void naps_look(void) { u32 c[4]; naps = 0; long_naps = 0; cpuid_(1, c); if (c[2] >> 31) return; cpuid_(0x80000000u, c); if (c[0] < 0x80000001u) return; cpuid_(0x80000001u, c); naps = c[2] >> 29 & 1; }      /* not in a virtual PC: there it costs more than it saves */
static void rest_(u64 us) {
    u64 k = tsc_ms(), t = rdtsc_(), e = t + us * k / 1000, n, a; if (!naps || us < 30) { udelay(us); return; }
    smp_asleep(1);                                                               /* the time asleep does not count as work */
    while (naps && (t = rdtsc_()) + k / 50 < e) { n = e - t; if (n > k) n = k; nap_(BED, n); a = rdtsc_(); if (a > t + n + k * 2 && ++long_naps > 20) naps = 0, klog("nvidia: the processor sleeps longer than it was told, so nobody sleeps any more\n"); }      /* at most 1 ms at once */
    smp_asleep(0);
    while (rdtsc_() < e) pause_(); }

/* ---- what the driver may ask for ---- */
/* The order for the card's start (NVDM_PAYLOAD_COT, 0x35c bytes) has the sum, the key and the signature of the program it is to start. What was in it is noted when the driver gives it back */
static void *cot[16]; static volatile int ncot; static void *a_mem(u64 n) { void *p = malloc(n); if (p && n >= 0x35c && n < 0x35c + 128) cot[ncot++ & 15] = p; return p; }
static void a_unmem(void *p) { int i, o; if (p) for (i = 0; i < 16; i++) if (cot[i] == p) { cot[i] = 0; for (o = 0; o + 4 <= 128; o += 4) { u8 *b = (u8 *)p + o; if (*(u32 *)b != 0x035c0002) continue; char k[20], s[20], h[20]; pass_sum(b + 0x24, 48, h); pass_sum(b + 0x54, 97, k); pass_sum(b + 0x1d4, 96, s); klog("nvidia: the order for the start had sum %s, key %s, signature %s\n", h, k, s); break; } } free(p); } static void *a_pages(u64 n) { return page_alloc(n); }
static void a_unpages(void *p, u64 n) { if (J.run && (J.cut || pass_own_shy())) { leak += (int)(n >> 12); return; } page_free(p, n); }      /* after it was cut off nothing is given to others: better 100 MB too few than one page too many */
static u64 a_ns(void) { u64 t = rdtsc_(), k = tsc_ms(); return t / k * 1000000 + t % k * 1000000 / k; } static void a_delay(u64 us) { rest_(us); } static void a_say(const char *s) { klog("nvidia: %s\n", s); } static u64 since; i64 day_no(int y, int m, int d);      /* since: the date when a_ns() was 0, in seconds since 1970 */
static u32 a_date(void) { return (u32)(since + a_ns() / 1000000000); }
/* on the main core: only that one may ask the firmware. NVIDIA's driver sets the card's own clock by this and takes 0 for "never", so a PC whose clock was never set gets the start of 2026 */
static void set_date(void) { Clock c = now(); i64 s = day_no(c.year, c.month, c.day) * 86400 + c.hour * 3600 + c.min * 60 + c.sec; if (c.year < 2026 || c.year > 2100) s = day_no(2026, 1, 1) * 86400; since = (u64)s - a_ns() / 1000000000; }
static int a_cfg(int w, int b, int o, int n, u32 *v) { return J.card ? pass_own_cfg(w, b, o, n, v) : 0; } static int a_dma(u64 at, u64 n, int on) { return J.card ? pass_own_dma(at, n, on) : 1; } static const void *a_file(int i, u32 *n) { if (i < 0 || i > 1 || !J.file[i]) return 0; *n = J.size[i]; return J.file[i]; }
static int a_reach(u64 at, u64 n) { u64 a; if (!n || at + n < at) return 0; for (a = at & ~4095ULL; a < at + n; a += 0x200000) if (!mapped(a)) return 0; return mapped(at + n - 1); } static u64 a_table(int i) { return 0; } static int a_asked(void) { return J.want; }      /* the firmware's tables: not needed so far, so the driver does not get them */
static const Api api = { API_VERSION, a_mem, a_unmem, a_pages, a_unpages, a_ns, a_delay, a_say, random_bytes, a_date, thread_id, cores, a_cfg, a_dma, a_reach, a_file, a_table, a_asked };

int screens_leave(u32 which), screens_blind(void);
/* ---- files ---- */
/* The place for it is taken before anything else starts, when such a card is in the PC: an hour later Firefox and others have all that lies so low (seen on the first PC with an RTX 5080). Asked of the firmware, for ACPI is not there yet */
static struct { void *at; u64 size; } low_;
static int card_early(void) {
    EFI_GUID g = {0x4cf5b200,0x68b8,0x4ca5,{0x9e,0xec,0xb2,0x3e,0x3f,0x50,0x02,0x9a}}; EFI_HANDLE *h; u64 n = 0, i; int r = 0; if (EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) return 0;
    for (i = 0; i < n && !r; i++) { struct { void *a[6]; EFI_STATUS (*Read)(void *, int, u32, u64, void *); } *p = proto(h[i], g); u32 id = 0; if (p && !EFI_ERR(p->Read(p, 2, 0, 1, &id))) r = (id & 0xffff) == 0x10de && id >> 24 == 0x2C; } BS->FreePool(h); return r; }
void nv_early(void) {
    u32 h[7]; u64 n = sizeof h; EFI_FILE *f; int ok; if (sys.safemode || sys.installer || exists(DRIVER) != 1 || (!card_early() && exists("/system/nvidia/auto.cfg") != 1) || !(f = file_open(DRIVER, 0))) return; ok = !EFI_ERR(f->Read(f, &n, h)) && n == sizeof h && !memcmp(h, "SNV1", 4) && h[3] <= 64 << 20; f->Close(f); if (!ok) return;
    low_.size = h[3]; low_.at = code_low(low_.size); klog("nvidia: %d KB for the driver are kept at %llx\n", (int)(low_.size >> 10), (u64)low_.at); }
/* The driver into memory, at N.at */
static int load(char *why, int wn) {
    size_t n; u8 *f, *raw; u32 *h, *r, base, len, size, places, i, w = 0; u64 at; char sum[68]; const char *file = DRIVER; set_date(); if (N.at) return 1; if (!(f = (u8 *)read_file(file, &n))) { snprintf(why, wn, "%s is not there", file); return 0; }
    { br_sha256_context c; u8 k[32]; int j; br_sha256_init(&c); br_sha256_update(&c, f, n); br_sha256_out(&c, k); for (j = 0; j < 32; j++) sprintf(sum + j * 2, "%02x", k[j]); klog("nvidia: %s, sum %s\n", file, sum); }
    h = (u32 *)f; if (n < 28 || memcmp(f, "SNV1", 4)) { free(f); snprintf(why, wn, DRIVER " is not a driver"); return 0; } base = h[1]; len = h[2]; size = h[3]; places = h[4];
    if (len > size || size > 64 << 20 || places > 1 << 22 || h[5] >= len || h[6] != len + places * 4 || !(raw = malloc(h[6]))) { free(f); snprintf(why, wn, DRIVER " is damaged, or there is not enough memory"); return 0; }
    if (zstd_unpack(f + 28, n - 28, raw, h[6]) != h[6]) { free(raw); free(f); snprintf(why, wn, DRIVER " is damaged"); return 0; }
    if (low_.at && low_.size >= size) N.at = low_.at; else if (!(N.at = code_low(size))) { free(raw); free(f); snprintf(why, wn, "there are no %d MB of memory below 2 GB", (int)(size >> 20)); return 0; }
    N.size = size; at = (u64)N.at; memcpy(N.at, raw, len); memset(N.at + len, 0, size - len); r = (u32 *)(raw + len);
    for (i = 0; i < places; i++) { w += r[i] >> 1; if (w > len - (r[i] & 1 ? 8 : 4)) break; if (r[i] & 1) *(u64 *)(N.at + w) += at - base; else *(u32 *)(N.at + w) += (u32)(at - base); }
    { const Drv *(*entry)(const Api *) = (const Drv *(*)(const Api *))(N.at + h[5]); free(raw); free(f); if (i < places || !(N.d = entry(&api)) || N.d->version != API_VERSION) { if (N.at != low_.at) page_free(N.at, N.size); memset(&N, 0, sizeof N); snprintf(why, wn, DRIVER " is of another version than this sildenOS"); return 0; } }
    klog("nvidia: %d KB at %llx, %d places corrected, its clock is at %u\n", (int)(N.size >> 10), at, (int)places, a_date()); return 1;
}
/* NVIDIA's file into memory, only when it is exactly the one that belongs to the driver. They come from Steam's disk: steam install nvidia (gpu.c), linux/gpu/install */
static u8 *proper(const char *p, int i) {
    EFI_FILE *f; br_sha256_context c; u64 n, at = 0, room = F[i].size + 4096; u8 *m, h[32]; char sum[65]; int j; if (exists(p) != 1 || !(f = file_open(p, 0))) return 0; if (!(m = page_alloc(room))) { f->Close(f); klog("nvidia: no memory for %s\n", p); return 0; }
    br_sha256_init(&c); set_status(C_TEXT, "Checking %s ...", F[i].name); do { n = room - at; if (n > 1 << 20) n = 1 << 20; if (EFI_ERR(f->Read(f, &n, m + at))) break; br_sha256_update(&c, m + at, n); at += n; getkey(0); } while (n); f->Close(f); set_status(C_TEXT, "Ready");
    br_sha256_out(&c, h); for (j = 0; j < 32; j++) sprintf(sum + j * 2, "%02x", h[j]); if (at == F[i].size && !strcmp(sum, F[i].sum)) return m; page_free(m, room); klog("nvidia: %s: %d bytes, sum %s\n", p, (int)at, sum); return 0; }
static const char *place(int i, int k) { static char p[2][80]; snprintf(p[k], sizeof p[k], "%s%s", k ? "/home/.steam/nvidia/" : "/system/nvidia/", F[i].name); return p[k]; }
static int fetch(int i, char *why, int wn) { int k; for (k = 0; k < 2; k++) if ((J.file[i] = proper(place(i, k), i))) { J.size[i] = F[i].size; return 1; } snprintf(why, wn, "%s %s", place(i, 0), exists(place(i, 0)) == 1 || exists(place(i, 1)) == 1 ? "is not the one of " FROM " (its checksum is different)" : "is not there: type steam install nvidia"); return 0; }
int nv_there(void) { int i; for (i = 0; i < 2; i++) if (exists(place(i, 0)) != 1 && exists(place(i, 1)) != 1) return 0; return 1; }
/* what Steam's Linux has laid down in /home/.steam/nvidia goes to /system/nvidia. When there is no room for it (sildenOS itself needs some there, for its next version), it stays where it is. What is not whole is
 * thrown away, so that the next steam install nvidia brings it again. 1: both are right */
int nv_keep(void) {
    int i, ok = 1, copy_tree(const char *a, const char *b, int quiet); u8 *m; make_dir("/system/nvidia"); for (i = 0; i < 2; i++) { const char *to = place(i, 0), *from = place(i, 1); if (exists(from) == 1) { remove_path(to); fs_stat(); if (sys.disk_free > F[i].size + (600ULL << 20) && copy_tree(from, to, 1) && (m = proper(to, i))) { page_free(m, F[i].size + 4096); remove_path(from); continue; } remove_path(to); klog("nvidia: %s stays in /home/.steam/nvidia\n", F[i].name); to = from; } if (!(m = proper(to, i))) ok = 0, remove_path(to); else page_free(m, F[i].size + 4096); }
    return ok; }

/* ---- the driver's core ---- */
static int work(void *a) { N.step = 1; N.t0 = a_ns(); N.result = N.d->start(); N.t1 = a_ns(); N.step = 2; if (!N.result) N.d->stop(); N.t2 = a_ns(); N.step = 3; return 0; }
u64 cr3_(void); void cr3_set(u64);      /* show.c changes how the card's window is reached, and only the main core hears of that at once: whoever drives the card begins with a clean slate */
static int card_work(void *a) { int r; cr3_set(cr3_()); r = N.d->look(&J.c, &J.s); J.done = 1; return r; }

/* ---- the guard's core ---- */
static void ask_end(const char *why) { if (!J.want) { J.why = why; J.want = 1; klog("nvidia: the end is asked for: %s\n", why); } }
int xchg_(volatile int *p, int v);      /* the main core may see it in the same moment as the guard */
static void cut_off(const char *why) { u64 t = ticks_ms(); if (xchg_(&J.cut, 1)) return; J.why = why; J.want = 1; klog("nvidia: THE CARD IS CUT OFF: %s\n", why); pass_quiet(); klog("nvidia: it reaches nothing any more, after %d ms\n", (int)(ticks_ms() - t)); }
static volatile u64 longer; void nv_long(void) { longer = ticks_ms() + 20 * 60000; }      /* until then the main core may be silent for longer: an update writes large files. What the card says is looked at as always */
static int froze(void) { return !strcmp(J.c.play, "freeze"); }
static int guard(void *a) {
    u64 t0 = ticks_ms(), much = t0, since = t0, asked = 0, good = 0, power = 0, t, w, x; int was = N_IDLE, s; u32 n = 0; J.main = t0; J.core = thread_id();
    for (;; rest_(10000)) { J.beat = t = ticks_ms(); if (J.over) return 0;
        if ((J.real || froze()) && t > J.main && t - J.main > (froze() ? 20000 : t < longer ? 200000 : 90000)) { klog("nvidia: sildenOS has hung for good: the guard starts the PC anew\n"); pass_quiet(); udelay(200000); outb_(0xCF9, 0x0A); udelay(1000); outb_(0xCF9, 0x0E); for (;;) pause_(); }      /* the firmware's clock should have done it 30 s ago. 0x0E: with the power off in between, where the PC can do that */
        if (!J.run || J.cut) continue; s = J.s.step; if (s != was) was = s, since = t; if (J.want && !asked) asked = t;
        if (!J.done && task_done(J.id)) { if (!J.done) cut_off("NVIDIA's driver has crashed"); continue; } if (J.done) continue; if (J.s.fatal) { cut_off("NVIDIA's driver says that it cannot go on"); continue; }
        if (J.s.count != n) { n = J.s.count; if (n > 8 && !strcmp(J.c.play, "guard")) for (;;) pause_(); w = J.s.at; x = a_ns(); w = x > w ? (x - w) / 1000000 : 0; if (J.s.temp >= 5 && J.s.temp <= 150) good = t > w ? t - w : 1; }      /* when the driver wrote it, not when it is seen here */
        if (n && J.s.temp >= most_temp() + (J.c.show ? 5 : 10)) { snprintf(J.late, sizeof J.late, "it has %d degrees", J.s.temp); cut_off(J.late); continue; }
        if (n && J.s.temp >= most_temp() && !J.want) { snprintf(J.text, sizeof J.text, "%d degrees", J.s.temp); ask_end(J.text); } if (J.s.watt < most_watt() + !!J.c.show) much = t; else if (!J.want && t - much > (J.c.show ? 5000 : 0)) { snprintf(J.text, sizeof J.text, "it takes %d W", J.s.watt); ask_end(J.text); }
        if (s < N_START) { if (t - since > 20000) cut_off("NVIDIA's driver stands still before the start of the card"); }
        else if (s == N_START) { if (t - since > START * 1000) ask_end("the start takes too long, and nobody knows the temperature yet"); if (t - since > (START + PATIENCE) * 1000) cut_off("the start of the card does not come to an end"); }
        else if (s == N_RUN) { if (!good) good = since; if (J.s.watt >= 0 || power < since) power = t; else if (J.c.show && t - power > 10000) ask_end("no values for the power for 10 seconds"); if (t > good && t - good > SILENT * 1000) ask_end("no temperature for 3 seconds"); if (J.c.seconds && t - since > (u64)(J.c.seconds + 5) * 1000) ask_end("it takes longer than it should"); if (asked && t - asked > FINISH * 1000) cut_off("NVIDIA's driver does not end"); }
        else if (s == N_END && t - since > FINISH * 1000) cut_off("NVIDIA's driver does not let go of the card");
        if (t > J.main && t - J.main > (t < longer ? 150000 : J.c.show ? 45000 : 10000)) ask_end("sildenOS itself does not go on"); }
}

/* ---- the main core ---- */
static int used_; int nv_used(void) { return used_; }      /* since this start the driver was on the real card. That can leave something in it which a restart does not clear (WPR2: memory that the card has locked for itself), also when it was given back: see reboot() */
Calls nv_calls; int nv_serves(void) { return J.run && !J.cut && !J.done && nv_calls.on; }      /* for programs: lxnv.c */
int nv_card(void) { return J.run && J.real && J.s.touched && !J.s.clean; }    /* for the end of the PC (gpu_dirty) */
static void unload(void) { int i; for (i = 0; i < 2; i++) if (J.file[i]) { if (!J.cut && !pass_own_shy()) page_free(J.file[i], J.size[i] + 4096); J.file[i] = 0; } }
/* One card. how 0: the real one; 1: the way that the real one goes, with another device; 2: pretended; really: as if it were real. show: where the screens are to be. First it is started (0: that did not work, and why says it), then step_ is called again and again until it says 0, then finish_ */
int nv_locked(void), nv_fsp(u32 *o);
static void fsp_note(const char *when) { u32 o[5]; if (nv_fsp(o)) klog("nvidia: the card's security processor, %s: up %x, notes %x %x %x %x\n", when, o[0], o[1], o[2], o[3], o[4]); }
static int start(int how, const char *play, int secs, int really, Show *show, char *why, int wn) {
    if (!how && nv_locked() == 1) { klog("nvidia: not begun: the card still has memory locked (WPR2)\n"); snprintf(why, wn, "the card still holds on to what an earlier driver left in it, so nothing was begun. Only without any power does it forget that: poweroff, then off at the back of the PC or the plug out, for a minute"); return 0; }
    int g; u64 t0; if (!how) fsp_note("before the driver"); if (cores() < 3) { snprintf(why, wn, "this needs three cores: one for the driver, one for the guard, one for sildenOS"); return 0; } if (J.live) { snprintf(why, wn, "the driver runs already: gpu native screens"); return 0; } if (N.step == 1 || N.step == 2 || (broken && how < 2)) { snprintf(why, wn, "the driver stands still since an earlier try. Restart the PC first"); return 0; }
    memset(&J, 0, sizeof J); J.how = how; J.real = !how || really; naps_look(); J.limit = gpu_limit(); J.card = how < 2 || (pass_wanted(0) && !pass_vendor(0x10de)); if (!load(why, wn) || (how < 2 && !(fetch(0, why, wn) && fetch(1, why, wn)))) { unload(); return 0; }
    if ((g = spawn(guard, 0)) < 0) { unload(); snprintf(why, wn, "no core is free for the guard"); return 0; } for (t0 = ticks_ms(); !J.beat && ticks_ms() - t0 < 2000;) getkey(1); if (!J.beat) { J.over = 1; task_stop(g); unload(); snprintf(why, wn, "the guard does not start"); return 0; }
    if (J.card) { if (!pass_own(why, wn)) { J.over = 1; task_join(g); unload(); return 0; } pass_own_card(&J.c.bdf, &J.c.id, &J.c.sub, J.c.window, J.c.size); } if (how == 2 && !strcmp(play, "lit") && !screens_leave(~0u)) { J.over = 1; task_join(g); unload(); strcpy(why, "the firmware's screen cannot be given up"); return 0; } J.guard = g; J.c.seconds = secs; J.c.show = show; nv_calls.on = nv_calls.lock = 0; nv_calls.first = 0; nv_calls.time++; J.c.calls = show && !how ? &nv_calls : 0; snprintf(J.c.play, sizeof J.c.play, "%s", play); J.s.watt = -1; if (J.real) gpu_used(1);
    klog("nvidia: the guard is on core %d%s, %d degrees and %d W at most, %d s for the start\n", J.core, naps ? ", it sleeps in between" : "", most_temp(), most_watt(), START); J.main = J.t0 = ticks_ms(); J.live = 1; if ((J.id = spawn(card_work, 0)) < 0) J.done = 1, snprintf(why, wn, "no core is free for the driver"); J.run = 1; return 1;
}
/* Ctrl+C must not pull anybody out of this: the card would be left alone */
static int start_(int how, const char *play, int secs, int really, Show *show, char *why, int wn) { int r; ++*nobreak; orphan = ending = 0; stepped = ticks_ms(); r = start(how, play, secs, really, show, why, wn); --*nobreak; return r; }
static int enough(Key q) { if (!brk_flag && q.key != K_ESC && q.ch != 'q' && q.ch != 3 && !(q.ctrl && q.ch == 'c')) return 0; brk_flag = 0; return 1; }
/* the main core lives. If sildenOS hangs for good, the guard ends the card, and then the firmware restarts the PC */
void nv_beat(void) { u64 t; if (!J.live) return; ++*BED; J.main = t = ticks_ms(); if (J.real && t - J.dog > 5000) J.dog = t, BS->SetWatchdogTimer(t < longer ? 170 : 60, 0x10002, 0, 0); }
static int step_(void) {
    u64 t = stepped = ticks_ms(); nv_beat(); pass_poll(); if (t > J.beat && t - J.beat > 3000 && !J.cut) cut_off("the guard itself stands still"); if (J.id < 0) return 0; if (task_done(J.id)) { if (!J.done) cut_off("NVIDIA's driver has crashed"); return 0; } if (J.cut) { if (!J.cut_at) J.cut_at = t; if (t - J.cut_at > 3000) { J.stands = 1; return 0; } } return 1; }
/* say: how it went, for people. 1: the card was given back. A core that does not even hear the last call (task_stop) is not waited for: then the PC goes off */
static int finish_(char *say, int n) {
    int k, clean, fine; u64 t; ending = 1; if (J.id >= 0) { if (J.stands) task_stop(J.id); k = task_done(J.id) ? task_join(J.id) : -1000; if (k == -1000) broken = 1; } else k = 1; J.result = k; if (J.dog) BS->SetWatchdogTimer(0, 0, 0, 0); if (J.stands || !J.done) broken = 1; J.over = 1; for (t = ticks_ms(); !task_done(J.guard) && ticks_ms() - t < 2000;) BS->Stall(1000); if (task_done(J.guard)) task_join(J.guard); else task_stop(J.guard);
    if (!J.how && J.s.touched) used_ = 1; clean = !J.cut && J.done && (!J.s.touched || J.s.clean); snprintf(say, n, "%s", J.why ? J.why : ""); fine = clean || (J.how == 2 && !J.real && strcmp(J.c.play, "dirty")); pass_own_end(fine); if (J.cut || pass_own_shy()) leak += 1; J.run = J.live = 0; ending = 0; unload(); set_status(C_TEXT, "Ready");
    klog("nvidia: %s, result %d, %u values, its own limit is %d W, %d bytes of the driver did not come back, %d functions are lacking%s%s\n", clean ? "the card was given back" : "the card was NOT given back", k, J.s.count, J.s.most, J.s.left, N.d->lacking(), leak ? ", memory was given up" : "", J.s.touched ? "" : ", the card was never started");
    if (J.real) { if (clean) gpu_used(0); else gpu_lost(say[0] ? say : "NVIDIA's driver did not end the card properly"); } return clean;
}
static void ended_(int clean, const char *say) {
    if (say[0]) printf(J.cut ? T_BAD "The card was cut off: %s." T_TEXT "\n" : T_GW "It was ended: %s." T_TEXT "\n", say); if (J.result && J.s.why[0]) printf(T_BAD "%s." T_TEXT "\n", J.s.why);
    if (clean) printf(T_OK "The card was given back%s." T_TEXT "%s\n", J.s.touched ? "" : ", it was never started", J.how == 2 ? " It was only pretended." : ""); else printf(T_BAD "The card was not given back properly.%s" T_TEXT "\n", J.real ? " Switch the PC off, wait 30 seconds, and switch it on again." : ""); }
static void steps_said(int *last) { if (J.s.step != *last) { *last = J.s.step; if (*last == N_START) set_status(C_TEXT, "The card is started ..."); if (*last == N_END) set_status(C_TEXT, "The card is given back ..."); redraw(); } }
/* from the start to the end, without pictures. 1: it was given back, and nothing was wrong */
static int go(int how, const char *play, int secs, int really, char *why, int wn) {
    int last = -1, clean; u32 n = 0; char say[160]; ++*nobreak; if (!start_(how, play, secs, really, 0, why, wn)) { --*nobreak; return -1; }
    for (;;) { u64 t; Key q = getkey(J.s.step == N_RUN ? 20 : 1); if (enough(q)) ask_end("you said so"); if (!step_()) break; steps_said(&last); t = ticks_ms();
        if (J.s.count != n) { if (!n) printf(T_SUB "%s. Esc ends it." T_TEXT "\n", J.s.name[0] ? J.s.name : "The card answers"); if (n / 4 != J.s.count / 4 || !n) printf("%5d s  %4d\xc2\xb0""C  ", (int)((t - J.t0) / 1000), J.s.temp), printf(J.s.watt < 0 ? "no value for the power, so only the temperature is watched\n" : "%4d W\n", J.s.watt), redraw(); n = J.s.count; if (n > 8 && !strcmp(play, "busy") && !J.want) { klog("nvidia: a test: the main core is busy for 14 s\n"); while (ticks_ms() - t < 14000) pause_(); } if (n > 8 && froze()) { klog("nvidia: a test: the main core hangs\n"); BS->RaiseTPL(31); for (;;) pause_(); } if (n > 8 && !strcmp(play, "alone")) { volatile int *nowhere = (void *)0xdead00000000ull; *nowhere = 1; } } }
    clean = finish_(say, sizeof say); brk_flag = 0; --*nobreak; ended_(clean, say); why[0] = 0; return clean && !J.result && !J.want;
}

/* ---- the screens on the card's own connectors. All of the above, but behind sildenOS's back: nv_tick() comes from getkey() ---- */
Show *cards_show(void); int cards_begin(char *why, int wn), cards_on(void), cards_plugged(void), cards_rate(void), cards_play(int which, int on); void cards_end(void), cards_tick(void), monitor_save(void); int monitor_list(void); int keep_it(int secs); static int busy_; static char last_say[160]; static int last_clean;
int nv_facts(char *o, int n) { if (!J.live) return -1; if (J.s.name[0]) snprintf(o, n, "%s", J.s.name); return J.s.watt; }
int nv_shows(void) { return J.live && J.c.show && cards_on(); } int nv_degrees(void) { u64 n = a_ns(), w = J.s.at; return !J.live ? -1 : J.s.count && J.s.temp >= 5 && J.s.temp <= 150 && (n < w || n - w < 10000000000ull) ? J.s.temp : -2; }      /* what the driver said in the last 10 seconds; -1: it does not run, -2: it does, and has said nothing. The card is not asked for this */ int go_again(const char *why); static int asks, leaving, by_hand; int nv_asks(void) { return asks == 1; }
/* By itself when the PC starts. auto.cfg: "on"; "off"; "trying": it was just being started, or had been on for less than 20 seconds, when the PC stopped, so the next start leaves the card alone and says so; "failed"; "once": only the next start
 * leaves it alone. Without the file nobody has kept such a picture yet, and it is not started. A second line "pretend=..." is for tests/vm/native_auto.py */
#define AUTO "/system/nvidia/auto.cfg"
static char pretend[40]; static u64 good_at;
static int auto_is(const char *s) { char *t = read_file(AUTO, 0); int n = (int)strlen(s), r = t && !strncmp(t, s, n) && (t[n] == '\n' || t[n] == '\r' || !t[n]); free(t); return r; }
static void auto_note(const char *s) { char b[80]; snprintf(b, sizeof b, pretend[0] ? "%s\npretend=%s\n" : "%s\n", s, pretend); if (sys.readonly) return; make_dir("/system/nvidia"); write_note(AUTO, b); klog("nvidia: at the start of the PC: %s\n", s); }
static void auto_try(void) { if (auto_is("on")) auto_note("trying"), good_at = ~0ull; } static void auto_good(void) { if (good_at) good_at = 0, auto_note("on"); }
/* The card's screens are over. good: it was given back, and there was nothing wrong. When the firmware has no other screen, only a new start brings a picture; what is open is saved for it */
static void auto_over(int good) {
    int user = by_hand; by_hand = 0; int mine = J.how != 2 || pretend[0]; if (leaving) { if (good) auto_good(); return; } if (good) auto_good(); else if (mine && (good_at || auto_is("on"))) good_at = 0, auto_note("failed"); if (!screens_blind()) return;
    if (mine && auto_is("on")) auto_note(user ? "once" : "failed"); klog("nvidia: the firmware has no screen without the card, so the PC starts anew\n"); go_again("the screens on the graphics card are off"); reboot(0); }
int nv_goes(void) { return J.live && !J.want && !J.cut && !J.done && J.s.step == N_RUN; } int nv_real(void) { return J.how < 2; } int nv_held(void) { return J.live; } void nv_stop(const char *why) { ask_end(why); }
/* 1: it has ended now */
int nv_tick(void) {
    if (!J.live || busy_ || ending) return 0; if (!J.c.show) {      /* go() looks after it, unless it has crashed */
        if (!orphan) { if (ticks_ms() - stepped < 3000) return 0; orphan = 1; ask_end("the command that looked after it has crashed"); } busy_ = 1; if (!step_()) { last_clean = finish_(last_say, sizeof last_say); set_status(last_clean ? C_GW : C_BAD, last_clean ? "The graphics card was given back" : "The graphics card was not given back: %s", last_say); redraw(); } busy_ = 0; return 0; }
    busy_ = 1; if (cards_on() && !nv_goes()) { cards_end(); last_clean = 0; } if (!nv_goes()) J.c.show->gone = 1;
    if (!step_()) { last_clean = finish_(last_say, sizeof last_say); busy_ = 0; klog("cards: ended: %s\n", last_say); if (!last_clean) set_status(C_BAD, "The graphics card was not given back: %s", last_say[0] ? last_say : J.s.why), notify(C_BAD, "", "Graphics card", "Its screens are off: %s. Switch the PC off for 30 seconds", last_say[0] ? last_say : J.s.why);
        else if (last_say[0] && strcmp(last_say, "you said so")) set_status(C_GW, "The graphics card's screens are off: %s", last_say), notify(C_GW, "", "Graphics card", "Its screens are off: %s", last_say); redraw(); if (!asks) auto_over(last_clean && (!last_say[0] || !strcmp(last_say, "you said so") || !strncmp(last_say, "no screen is left", 17))); return 1; }
    busy_ = 0; if (good_at && ticks_ms() > good_at) auto_good(); cards_tick(); return 0;
}
/* before the PC goes off, and when somebody wants it: everything back, however long it takes (the guard sees to it that it is not long) */
void nv_bye(void) { u64 t = ticks_ms(); if (!J.live) return; if (!J.c.show) orphan = 1; ask_end("you said so"); while (J.live && ticks_ms() - t < 25000) { nv_tick(); BS->Stall(1000); } }
void nv_leave(void) { leaving = 1; nv_bye(); }      /* the PC goes off */
/* is everything there that a real card needs? Says what is not */
static int native_ready(void) { if (!gpu_may()) return 0; if (!pass_vendor(0x10de)) { printf(T_BAD "The device in /system/linux/pass.cfg is no NVIDIA card." T_TEXT "\n"); return 0; } if (pass_own_check()) { printf(T_BAD "This PC is not ready for it." T_TEXT " " T_HI "gpu check" T_TEXT " says more.\n"); return 0; } if (pass_chip() >> 24 != 0x2C) { printf(T_BAD "So far this is only for cards with the chip GB203 (RTX 5080 and 5070 Ti)." T_TEXT "\n"); return 0; } return 1; }
/* the driver on the card, and sildenOS on its screens. 0: not, and everything is given back; last_clean says how that went, -1: nothing was begun */
static int light(int how, const char *play, char *why, int wn) {
    int last = -1; Show *S = cards_show(); last_say[0] = why[0] = 0; last_clean = -1; busy_ = 1; if (how == 2 && strcmp(play, "lit")) { void fb_view(u64 *at, int *w, int *h, int *pitch); fb_view(&S->view, &S->vw, &S->vh, &S->vpitch); } if (!start_(how, play, 0, 0, S, why, wn)) { busy_ = 0; return 0; } busy_ = 0;
    while (J.live && !S->ready && !(J.s.step == N_RUN && S->why[0])) { Key q; ++*nobreak; q = getkey(5); if (enough(q)) ask_end("you said so"); --*nobreak; steps_said(&last); } if (!J.live) return 0;
    if (!S->ready) snprintf(why, wn, "%s", S->why); else if (cards_begin(why, wn)) return 1; nv_bye(); if (last_clean && !strcmp(last_say, "you said so")) last_say[0] = 0; return 0; }
static int screens(int c, char **v) {                                         /* gpu native screens [off | rate | test [how] | plug n | unplug n] */
    static const char *const how[] = { "ok", "hot", "fire", "power", "silent", "still", "crash", "slow", "keep", "dirty", "narrow", "rigid", "refuse", "late", "nap", "gone", "blind", "broken", "lit" }; const char *x = c > 3 ? v[3] : "", *p = "ok"; int test = !strcmp(x, "test"), i; char why[300], *a;
    if (J.live && !J.c.show) { printf("The driver is busy.\n"); return 1; }
    if (J.live) { if (!strcmp(x, "off")) { if (screens_blind()) { a = read_line("The PC has no other screen, so it starts anew for that. What is open is saved, and the card is left alone once. " T_HI "Do it? (y/n) "); if (*a != 'y' && *a != 'Y') { printf("Nothing was changed.\n"); return 0; } } by_hand = 1; nv_bye(); ended_(last_clean, !strcmp(last_say, "you said so") ? "" : last_say); return !last_clean; } if (!strcmp(x, "rate")) return !cards_rate();
        if (J.how == 2 && c > 4) { if (!strcmp(x, "plug") || !strcmp(x, "unplug")) return !cards_play(atoi(v[4]) - 1, x[0] == 'p'); if (!strcmp(x, "play")) { snprintf(J.c.play, sizeof J.c.play, "%s", v[4]); return 0; } }
        printf("%s, %d\xc2\xb0""C, %d W. ", J.s.name, J.s.temp, J.s.watt); printf(cards_on() ? "Its screens show sildenOS.\n" : "It shows nothing yet.\n"); printf(T_SUB "gpu native screens off    the firmware's screens again\ngpu native screens rate   counts how many pictures a second they really show\nmonitor size, monitor scale, monitor window   sizes, rates, and how a smaller size is shown" T_TEXT "\n"); return 0; }
    if (!strcmp(x, "off")) { printf("They are off.\n"); return 0; } if (test && c > 4) { for (i = 0; i < (int)(sizeof how / sizeof *how) && strcmp(v[4], how[i]); i++); if (i == (int)(sizeof how / sizeof *how)) { printf("usage: gpu native screens test"); for (i = 0; i < (int)(sizeof how / sizeof *how); i++) printf("%s %s", i ? " |" : "", how[i]); printf("\n"); return 1; } p = how[i]; } else if (*x && !test) { printf("usage: gpu native screens [off | rate | test]\n"); return 1; }
    if (!test) { if (!native_ready()) return 1; printf("NVIDIA's driver takes the card inside sildenOS itself and lights the screens on the card's own connectors. This is new: stay beside the PC, and save your work first.\nWhen the new picture is good, press Y within 15 seconds; without an answer the screen at the motherboard goes on, and when there is none, the PC starts anew. The card ends at %d W or %d degrees.\n", 360, gpu_limit() == 75 ? 85 : gpu_limit()); a = read_line(T_HI "Start it? (y/n) "); if (*a != 'y' && *a != 'Y') { printf("Nothing was done.\n"); return 0; } }
    asks = 1; if (!test) auto_try(); if (!light(test ? 2 : 0, test ? p : "", why, sizeof why)) { asks = 0; if (why[0]) printf(T_BAD "%s." T_TEXT "\n", why); if (last_clean >= 0) ended_(last_clean, !strcmp(last_say, "you said so") ? "" : last_say); auto_over(last_clean < 0 || (last_clean == 1 && !last_say[0])); return 1; }
    printf("%s, %d\xc2\xb0""C, %d W, %d of its %d ways out have a screen.\n", J.s.name, J.s.temp, J.s.watt, cards_plugged(), J.c.show->n); redraw(); monitor_list(); i = keep_it(15); if (!i || !J.live || !cards_on()) { if (J.live) printf(T_GW "Nobody said that it is good." T_TEXT "\n"); by_hand = J.live; nv_bye(); asks = 0; ended_(last_clean, !strcmp(last_say, "you said so") ? "" : last_say); auto_over(last_clean && (!last_say[0] || !strcmp(last_say, "you said so"))); return 1; }
    asks = 0; monitor_save(); if (!test && !auto_is("off")) auto_note("trying"), good_at = ticks_ms() + 20000; printf(T_OK "The graphics card shows sildenOS now." T_TEXT " " T_HI "gpu native screens off" T_TEXT " goes back. Sizes and rates: " T_HI "monitor size" T_TEXT ", or Start+Shift+M\n"); if (!test) printf(auto_is("off") ? "At the start of the PC it stays off: gpu native auto on changes that.\n" : "From now on it comes by itself when the PC starts, as long as this card is in it. " T_HI "gpu native auto off" T_TEXT " stops that.\n"); return 0;
}
/* gpu native auto [on | off] */
static int automatic(const char *x) {
    if (!strcmp(x, "on") || !strcmp(x, "off")) { char *t = read_file(AUTO, 0); int seen = t != 0; free(t); if (x[1] == 'n' && !seen) { printf("First somebody has to see it and keep it: " T_HI "gpu native screens" T_TEXT ", then Y. After that it is on.\n"); return 1; } good_at = 0; auto_note(x); } else if (*x) { printf("usage: gpu native auto [on | off]\n"); return 1; }
    printf(auto_is("off") ? "The screens on the graphics card stay off when the PC starts.\n" : auto_is("failed") ? T_GW "The screens on the graphics card stay off, because the last time something went wrong." T_TEXT " log last, and then gpu native auto on\n" : exists(AUTO) == 1 ? "The screens on the graphics card come by themselves when the PC starts.\n" : "Nobody has kept a picture of the graphics card yet: gpu native screens\n"); return 0;
}
/* when the PC starts, before the login page. 1: they are on */
int nv_auto(void) {
    { int l = nv_locked(); if (l >= 0 && !sys.safemode && !sys.installer) klog("nvidia: memory that the card has locked (WPR2): %s\n", l ? "yes, so it had no time without power since a driver ran" : "none, it is ready for a driver"); if (l >= 0 && !sys.safemode && !sys.installer) fsp_note("at the start of the PC"); }
    char why[300] = "", *t; int lit; extern int vm_running(void); if (sys.safemode || sys.installer || sys.readonly) return 0; if ((t = read_file(AUTO, 0))) { char *p = strstr(t, "pretend="); if (p) { snprintf(pretend, sizeof pretend, "%s", p + 8); if ((p = strpbrk(pretend, "\r\n"))) *p = 0; } free(t); } if (auto_is("off")) return 0; if (!(pretend[0] ? pass_card(0x1234, 0x11) : pass_card(0x10de, 0x2C))) { if (exists(AUTO) == 1) klog("nvidia: not started: there is no such card in this PC\n"); return 0; }      /* pretended: the card of the virtual PC has to be found in the same way */
    if (exists(AUTO) != 1) { if (exists(DRIVER) == 1 && nv_there() && pass_wanted(0)) printf("This PC's NVIDIA card can show sildenOS on its own connectors: " T_HI "gpu native screens" T_TEXT " tries it. " T_HI "gpu native auto off" T_TEXT " stops this line.\n"); return 0; }
    if (auto_is("once")) { auto_note("on"); return 0; } if (auto_is("trying")) auto_note("failed"), notify(C_GW, "", "Graphics card", "The PC stopped while its screens were being started, so they stay off. gpu native auto on tries again"); if (auto_is("failed")) { klog("nvidia: the screens on the card stay off, the last time something went wrong\n"); printf(T_GW "The screens on the graphics card stay off, because the last time something went wrong." T_TEXT " " T_HI "log last" T_TEXT " shows it, " T_HI "gpu native auto on" T_TEXT " tries it again at the next start.\n"); return 0; }
    if (!pretend[0]) { if (gpu_lost_before()) snprintf(why, sizeof why, "the last time the card was not given back properly: gpu native screens asks about it"); else if (!pass_wanted(0) || pass_vendor(0x10de) != 1 || pass_chip() >> 24 != 0x2C) snprintf(why, sizeof why, "the card is not allowed: gpu allow"); else if (!nv_there()) snprintf(why, sizeof why, "NVIDIA's two files are not there: steam install nvidia"); else if (pass_own_check()) snprintf(why, sizeof why, "this PC is not ready for it: gpu check"); }
    if (!why[0] && vm_running()) snprintf(why, sizeof why, "the virtual machine runs"); if (why[0]) { klog("nvidia: not started: %s\n", why); notify(C_GW, "", "Graphics card", "Its screens stay off: %s", why); return 0; }
    /* One after the other: an MT7902 (Wi-Fi) does not answer when this card is started just then. In seven starts it failed all three times that they came together, and never else. It takes a second and a half; more than five nobody waits */
    { int wifi_starting(void), bt_coming(void); u64 t = ticks_ms(); while ((wifi_starting() || bt_coming()) && ticks_ms() - t < 5000) getkey(20); klog("nvidia: waited %d ms for Wi-Fi and Bluetooth\n", (int)(ticks_ms() - t)); }
    splash_step(97, "graphics card"); auto_try(); if (!good_at) return 0; asks = 2; lit = light(pretend[0] ? 2 : 0, pretend, why, sizeof why); asks = 0;
    if (!lit) { int none = last_clean == 1 && !last_say[0]; klog("nvidia: not lit: %s %s\n", why, last_say); notify(C_GW, "", "Graphics card", "Its screens stay off: %s", why[0] ? why : last_say); auto_over(none || last_clean < 0); return 0; }
    good_at = ticks_ms() + 20000; klog("nvidia: the card's screens came by themselves, %d degrees, %d W\n", J.s.temp, J.s.watt); return 1;
}
static int without(void) {
    char why[200]; int id, k; u64 t = ticks_ms(); static int stuck; if (stuck || broken) { printf("The driver stands still since an earlier try. Restart the PC first.\n"); return 1; } if (cores() < 2) { printf("This needs more than one core.\n"); return 1; }
    if (!load(why, sizeof why)) { printf("%s.\n", why); return 1; } printf(T_SUB "The driver is in memory (%d MB). It is started without a card ..." T_TEXT "\n", (int)(N.size >> 20)); redraw(); N.step = 0; N.result = -1; id = spawn(work, 0);
    while (!task_done(id) && ticks_ms() - t < 20000) getkey(20); k = N.step;
    if (k != 3) { stuck = 1; klog("nvidia: it stopped in step %d\n", k); printf(T_BAD "It %s while it was being %s." T_TEXT " log nvidia\n", task_done(id) ? "crashed" : "stands still", k < 2 ? "started" : "ended"); return 1; } task_join(id); N.step = 0;
    if (N.result) { printf(T_BAD "The driver's %s part does not start." T_TEXT " log nvidia\n", N.result == 1 ? "first" : "display"); return 1; }
    k = N.d->lacking(); klog("nvidia: started in %d us, ended in %d us, %d functions are lacking, %d bytes did not come back\n", (int)((N.t1 - N.t0) / 1000), (int)((N.t2 - N.t1) / 1000), k, (int)N.d->memory());
    printf(T_OK "NVIDIA's driver starts and ends in sildenOS." T_TEXT " %d us, %d functions were asked for that are not there yet, %d bytes did not come back.\n", (int)((N.t1 - N.t0) / 1000), k, (int)N.d->memory()); return 0;
}
int nv_try(int c, char **v) {                                                 /* gpu native ... */
    static const char *const how[] = { "ok", "hot", "fire", "power", "silent", "still", "crash", "stuck", "slow", "keep", "dirty", "guard", "busy", "attach", "broken", "alone", "freeze" }; enum { NHOW = sizeof how / sizeof *how }; char why[300]; int i, r; const char *x = c > 2 ? v[2] : ""; if (!*x) return without();
    if (!J.live && (vm_running() || gpu_on())) { if (!gpu_busy()) printf("Steam or Firefox has the virtual machine just now. Close it first.\n"); return 1; } if (sys.installer || sys.readonly) { printf("This needs an installed sildenOS.\n"); return 1; }
    if (!strcmp(x, "screens")) return screens(c, v); if (!strcmp(x, "auto")) return automatic(c > 3 ? v[3] : ""); if (J.live) { printf("The driver runs already: gpu native screens\n"); return 1; }
    if (!strcmp(x, "look")) { char *a; if (!native_ready()) return 1;
        printf("NVIDIA's driver takes the card inside sildenOS itself, without a Linux, reads its name, temperature and power, and gives it back. No picture, no load. This is new: stay beside the PC, and save your work first.\nThe power limit cannot be lowered this way yet; the card ends at %d W or %d degrees.\n", WATTS, gpu_limit()); a = read_line(T_HI "Start it? (y/n) "); if (*a != 'y' && *a != 'Y') { printf("Nothing was done.\n"); return 0; }
        i = c > 3 ? atoi(v[3]) : 10; r = go(0, "", i < 2 ? 2 : i > 60 ? 60 : i, 0, why, sizeof why); goto end; }
    if (!strcmp(x, "test")) { for (i = 0; i < NHOW && (c < 4 || strcmp(v[3], how[i])); i++); if (i < NHOW) { if (!strcmp(how[i], "attach")) { if (!pass_wanted(0) || pass_vendor(0x10de)) { printf("attach is for a device in pass.cfg that is no NVIDIA card.\n"); return 1; } if (pass_own_check()) return 1; r = go(1, "", 3, 0, why, sizeof why); } else r = go(2, how[i], strcmp(how[i], "busy") ? 8 : 16, c > 4 && !strcmp(v[4], "really"), why, sizeof why); goto end; } }
    printf("usage: gpu native                  NVIDIA's driver starts and ends inside sildenOS, without a card\n       gpu native look [seconds]   it takes the card, reads its values and gives it back\n       gpu native screens [off]    the screens on its own connectors show sildenOS\n       gpu native auto [on | off]  they do so by themselves when the PC starts\n       gpu native test"); for (i = 0; i < NHOW; i++) printf("%s %s", i ? " |" : "", how[i]); printf("      with a card that is only pretended\n       gpu native test still really     and the PC is really switched off\n"); return 1;
end: if (r < 0) printf(T_BAD "That does not work: %s." T_TEXT "\n", why); return r != 1;
}
