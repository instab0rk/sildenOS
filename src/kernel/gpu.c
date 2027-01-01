/* The NVIDIA card for Steam's Linux: is this PC ready for it (gpu check, only looks), may it be used (gpu allow), its values alone (gpu look), and a guard. NVIDIA's driver is only in that Linux, so the temperature
 * comes from there: linux/gpu/guard reads it every second and ends the load by itself at the limit. This is the second guard, for the case that the first one is wrong or gone:
 *     the limit is reached, or no value for 3 seconds         that Linux is told to end the load. It has to say within 3 seconds that it has
 *     it does not, or 6 seconds without a value, or 10 degrees more than the limit       that Linux is switched off, with it the card's way to the memory
 *     that Linux ends and has not said that the driver let go of the card (@gpu released)       nobody knows how the card is: the PC is switched off after 30 seconds. "gpu stay" stops that
 *     sildenOS's main core is busy, or hangs                  a core of that Linux looks instead (gpu_aside), and does the first two of these. After a minute it also ends the load
 *     it hangs for good                                       the firmware's clock restarts the PC after 3 minutes (SetWatchdogTimer), if its timer still works. After a panic the card is cut off at once (cpu.c)
 * Programs in that Linux can write to the same line, so only what begins with the key of this start counts. That Linux asks for the key once, before any other program is there.
 * A card that was not given back properly is not used again until the PC was switched off: NVIDIA's driver cannot start it then, and nobody knows what it still does.
 * Nothing of it runs without /system/linux/pass.cfg (pass.c). "gpu test" tries it all with a card that is only pretended. */
#include "pass.h"
#define VERSION "620.73.04"                                       /* as in linux/gpu/sum: the modules in gpu.img and the files that come from NVIDIA */
#define CFG "/system/linux/pass.cfg"
#define HAVE "/system/linux/nvidia.ok"
#define USED "/system/linux/gpu.used"                             /* there while a real card is in use. Still there at the next start: it was not given back */
#define LOOKS "/system/linux/gpu.looks"                           /* how many times gpu look has ended properly since gpu allow */
enum { OFF, WAIT, GOOD, ENDING, ENDED, REFUSED, ALONE };          /* ENDING: told to end the load; ENDED: it has; REFUSED: that Linux does not use the card and is closing; ALONE: no Linux looks after the card any more */
const char *steam_img(void); void notify(int col, const char *cmd, const char *title, const char *f, ...); void reboot(int type); int vm_running(void), vm_able(char *why, int n), steam_there(void); void vm_halt(void), vm_say(const char *s), vm_cut(const char *why); const char *linux_ended(void);
int vm_card(const char *mode, int pass, char *why, int n); extern int steam_on, *nobreak; int gpu_temp(void), thread_id(void); void random_bytes(void *p, int n), pause_(void); int xchg_(volatile int *p, int v); int pass_check(const char *want, char *cfg, int cn);
static struct { int state, real, own, odd, shown, wish, look, limit, t, f, p, l, mhz, use, max; u64 last, at, bye; u32 n, looked; char name[64], why[140]; } G; char gpu_pretend[12]; static int really, spoiled; int copy_tree(const char *a, const char *b, int quiet);
static struct { volatile u64 at, tick, alive, told; volatile int t, say, cut, loaded, released; int n; char l[80], why[140]; } S;      /* what the cores of that Linux see */
static char how_[12], key[20]; static int asked; static u64 dog; void share_folder(const char *path); static char got[80], refused[200]; static int fetched, all_, done_;
int gpu_on(void) { return G.state != OFF; }
int gpu_fault(const char *n) { return gpu_on() && !strcmp(how_, n); }          /* made on purpose, for gpu test */
int gpu_left(void) { return gpu_on() && S.loaded && !S.released; }             /* the driver was on the card, and nobody has said that it let go */
int gpu_dirty(void) { return spoiled || nv_card() || ((G.real || really) && gpu_on() && gpu_left()); }      /* for the end of the PC (cpu.c): only without electricity does the card begin anew */
int gpu_bar(char *o, int n) {                                     /* for the top bar; what colour, or 0: nothing to show */
    if (G.state == OFF) { int t = gpu_temp(); if (t < 0) return 0; snprintf(o, n, "GPU %2d\xc2\xb0""C", t); return t >= 88 ? C_BAD : t >= 80 ? C_GW : C_TEXT; } if (G.state == ALONE) snprintf(o, n, "GPU  no values"); else if (G.state == REFUSED || !G.n) snprintf(o, n, "GPU  ..."); else snprintf(o, n, "GPU %d\xc2\xb0""C %d%% %dW", G.t, G.f, G.p);
    return G.state >= ENDING || G.t >= G.limit ? C_BAD : G.t >= G.limit - 8 ? C_GW : C_TEXT; }
int nv_kind(void), nv_facts(char *o, int n);
/* for SILDSCOPE: the name, and degrees, watts, percent at work, percent of the fan, -1: not known. 0: there is no NVIDIA card */
int gpu_facts(char *o, int n, int *v) {
    int i; for (i = 0; i < 4; i++) v[i] = -1; if (sys.safemode || sys.installer) return 0; snprintf(o, n, "NVIDIA"); if (G.state != OFF) { if (G.name[0]) snprintf(o, n, "%s", G.name); if (G.n && G.state != ALONE && G.state != REFUSED) v[0] = G.t, v[1] = G.p, v[2] = G.use, v[3] = G.f; return 1; }
    if (!nv_kind()) return 0; v[0] = gpu_temp(); v[1] = nv_facts(o, n); return 1; }
int nv_held(void); void nv_beat(void); int gpu_busy(void) {
    if (nv_held()) { printf("The graphics card is in use just now. First: " T_HI "gpu native screens off" T_TEXT "\n"); return 1; } if (!gpu_on()) return 0; if (G.state == ALONE) { int left = 30 - (int)((ticks_ms() - G.at) / 1000); if (left < 1) left = 1; if (G.real || really) printf(T_BAD "The PC is switched off in %d seconds." T_TEXT " " T_HI "gpu stay" T_TEXT " stops that.\n", left); else printf("The last test still counts down: %d seconds. Try again then.\n", left); return 1; }
    printf("The graphics card is in use just now. Close Steam first: " T_HI "steam close" T_TEXT "\n"); return 1; }      /* before something that keeps the main core busy for minutes */
/* the same for what only takes long (update, tools): screens that sildenOS has on the card stay on. The guard knows of it, and goes on looking at the temperature */
int nv_shows(void); void nv_long(void); int gpu_hinders(void) { if (!nv_shows()) return gpu_busy(); nv_long(); return 0; }
static int limit(void) { char *t = read_file(CFG, 0), v[12] = ""; int n = 75; if (t) { if (cfg_get(t, "temp", v, sizeof v)) n = atoi(v); free(t); } return n < 40 ? 40 : n > 80 ? 80 : n; }
static int looks(void) { char *t = read_file(LOOKS, 0); int n = t ? atoi(t) : 0; free(t); return n; }
int gpu_there(void) { return exists("/system/linux/kernel-nvidia") == 1 && exists("/system/linux/gpu.img") == 1; }
int gpu_ready(char *why, int n) {
    int nv_held(void); char *t; int ok; if (nv_held()) { snprintf(why, n, "the graphics card shows sildenOS itself just now (gpu native screens off)"); return 0; } if (!gpu_there()) { snprintf(why, n, "/system/linux/kernel-nvidia or gpu.img is missing"); return 0; } if (gpu_pretend[0]) return 1;
    if (spoiled) { snprintf(why, n, "the graphics card was not given back properly. Switch the PC off, wait 30 seconds, and switch it on again"); return 0; } if (exists(USED) == 1) { snprintf(why, n, "the graphics card was not given back properly the last time: type gpu look first"); return 0; }
    t = read_file(HAVE, 0); ok = t && !strncmp(t, VERSION, strlen(VERSION)); free(t); if (!ok) snprintf(why, n, "NVIDIA's files are not there: type steam install nvidia"); return ok; }
/* what that Linux gets to know at its start; the guard begins */
void gpu_begin(const char *mode, char *cmd, int n) {
    int l = limit(); u32 r[2]; random_bytes(r, sizeof r); snprintf(key, sizeof key, "%08x%08x", r[0], r[1]); asked = 0; snprintf(cmd, n, "gpu=%s gputemp=%d%s%s", mode, l, gpu_pretend[0] ? " pretend=" : "", gpu_pretend); strcpy(how_, gpu_pretend); if (!gpu_pretend[0]) really = 0; if (!strcmp(mode, "install")) return;
    memset(&G, 0, sizeof G); memset(&S, 0, sizeof S); G.real = !gpu_pretend[0]; G.look = !strcmp(mode, "look"); G.limit = l; G.last = G.at = S.tick = S.alive = ticks_ms(); refused[0] = 0; if (G.real) write_file(USED, "1\n", 2); G.state = WAIT; klog("gpu: the guard begins, %d degrees at most%s\n", l, G.real ? "" : ", the card is only pretended"); }
/* the card is as it was: that Linux has let go of it, or never had it */
static void proper(void) { if (G.real) { remove_path(USED); if (G.look && G.n > 9 && G.max < G.limit) { char t[12]; snprintf(t, sizeof t, "%d\n", looks() + 1); write_file(LOOKS, t, strlen(t)); } } G.state = OFF; }
void gpu_never(void) { if (G.state != OFF) proper(); }             /* that Linux did not start */
static void tell(const char *s) { snprintf(G.why, sizeof G.why, "%s", s); klog("gpu: %s\n", s); }
static void end_load(const char *s) { if (G.state >= ENDING) return; tell(s); G.state = ENDING; G.at = ticks_ms(); vm_say("gpustop\n"); notify(C_BAD, "", "Graphics card", "The load is being ended: %s", G.why); set_status(C_BAD, "The graphics card's load is being ended: %s", G.why); }
static void alone(const char *s) { tell(s); if (G.real || really) spoiled = 1; G.state = ALONE; G.at = ticks_ms(); G.shown = 0; notify(C_BAD, "", "Graphics card", "%s. Nobody looks after the card, so the PC is switched off in 30 seconds. gpu stay stops that", G.why); }
static void ended(const char *s) { if (gpu_left()) alone(s); else { klog("gpu: the guard ends, %d degrees at most were seen\n", G.max); proper(); } }      /* that Linux is gone */
static void cut(const char *s) { vm_halt(); steam_on = 0; if (gpu_left()) alone(s); else { tell(s); ended(s); } }
/* a line of that Linux, "@gpu <key> ...": the key is taken out. 0: somebody else wrote it */
int gpu_line(char *l) { int k = (int)strlen(key); if (!k || strncmp(l + 5, key, k) || l[5 + k] != ' ') return 0; memmove(l + 5, l + 6 + k, strlen(l + 6 + k) + 1); return 1; }
void gpu_key(void) { char t[40]; if (asked++ || !key[0]) return; snprintf(t, sizeof t, "key %s\n", key); vm_say(t); }      /* it asks, @gpukey */

/* ---- on the cores of that Linux: they go on when the main core is busy with a large file, hangs in the firmware, or for good ---- */
static int away(u64 t) { return (i64)(t - S.tick) > 2500; }         /* the main core has not looked (signed: the cores' clocks differ a little) */
void gpu_char(int c) {                                              /* each letter that Linux writes: when did the last value come, how hot is it, and does its driver have the card? */
    int k, t; char *p; if (c != '\n') { if (c != '\r' && S.n < (int)sizeof S.l - 1) S.l[S.n++] = c; return; } S.l[S.n] = 0; S.n = 0; k = (int)strlen(key); if (!k || strncmp(S.l, "@gpu ", 5) || strncmp(S.l + 5, key, k) || S.l[5 + k] != ' ') return; p = S.l + 6 + k;
    if (isdigit((u8)*p)) { t = atoi(p); if (t >= 5 && t <= 150) S.t = t, S.at = ticks_ms(); } else if (!strcmp(p, "loading")) S.loaded = 1; else if (!strcmp(p, "released")) S.released = 1; else if (!strcmp(p, "bye")) S.at = 0; else if (!strncmp(p, "stopped ", 8) && away(ticks_ms())) klog("gpu: that Linux has ended the load, while sildenOS was busy\n");
}
void gpu_aside(void) {
    u64 t = ticks_ms(); char w[140]; if (G.state == OFF || G.state >= REFUSED || S.cut || !away(t)) return; w[0] = 0;
    if ((i64)(t - S.alive) > (gpu_fault("freeze") ? 8000 : 60000) && !xchg_(&S.say, 1)) S.told = t, klog("gpu: sildenOS does not go on, so the load is ended\n"), vm_say("gpustop\n");
    if (!S.at) return; if (S.t >= G.limit && !xchg_(&S.say, 1)) S.told = t, klog("gpu: %d degrees while sildenOS is busy, so the load is ended\n", S.t), vm_say("gpustop\n");
    if ((i64)(t - S.at) > 6000) snprintf(w, sizeof w, "No values from the graphics card for %d seconds, while sildenOS was busy", (int)((t - S.at) / 1000)); else if (S.t >= G.limit + 10 || (S.told && S.t >= G.limit && (i64)(t - S.told) > 15000)) snprintf(w, sizeof w, "The graphics card has %d degrees, while sildenOS was busy", S.t);
    if (w[0] && !xchg_(&S.cut, 1)) strcpy(S.why, w), klog("gpu: %s: that Linux is switched off\n", w), vm_cut(w);
}
/* ---- the main core ---- */
/* It goes on, even if it does not come round: from everything that takes long (check_break, copying). The firmware's clock begins anew */
void gpu_alive(void) { u64 t; int soon; if (thread_id()) return; nv_beat(); if (!gpu_on()) return; t = ticks_ms(); S.alive = t; soon = gpu_fault("freeze") || gpu_fault("copy"); if ((G.real || really || soon) && t - dog > 5000) dog = t, BS->SetWatchdogTimer(soon ? 20 : 180, 0x10002, 0, 0); }
static int own_heat(void) { return G.real ? gpu_temp() : gpu_fault("sensor") && G.n ? 45 + (int)G.n * 2 : -1; }
void gpu_said(const char *s) {
    u64 t = ticks_ms(); int v[6], i; char *e;
    if (isdigit((u8)*s) || *s == '-') { for (i = 0; i < 6; i++) { v[i] = (int)strtol(s, &e, 10); if (e == s) return; s = e; } if (*s || v[0] < 5 || v[0] > 150 || v[1] < 0 || v[1] > 200 || v[2] < 0 || v[2] > 2000) return; if (G.state == OFF || G.state >= REFUSED) return; G.t = v[0]; G.f = v[1]; G.p = v[2]; G.l = v[3]; G.mhz = v[4]; G.use = v[5]; if (G.t > G.max) G.max = G.t; G.last = S.at ? S.at : t; G.n++;      /* the time when Linux wrote it: this core may have been busy since */
        if (G.state == WAIT) { int h = own_heat(); G.state = GOOD; G.own = h >= 0 && h - G.t < 9 && G.t - h < 9; if (h >= 0) klog("gpu: sildenOS reads %d degrees from the card itself, %s\n", h, G.own ? "and looks at that too" : "which does not fit, so it is not used"); else klog("gpu: sildenOS cannot read the card itself, so all values come from NVIDIA's driver\n"); if (G.wish) end_load("you said so"); } return; }
    if (!strncmp(s, "fetched ", 8)) { fetched = (int)strtol(s + 8, &e, 10); all_ = atoi(e); return; } if (!strncmp(s, "doing ", 6)) { snprintf(got, sizeof got, "%s", s + 6); return; } if (!strncmp(s, "installed ", 10)) { done_ = !strcmp(s + 10, VERSION); return; }
    if (!strcmp(s, "released")) klog("gpu: the driver has let go of the card\n");
    else if (!strncmp(s, "name ", 5)) snprintf(G.name, sizeof G.name, "%s", s + 5); else if (!strncmp(s, "power ", 6)) { G.l = atoi(s + 6); G.last = t; klog("gpu: %s, %d W at most, the fans are left to the card\n", G.name, G.l); }
    else if (!strncmp(s, "refused ", 8)) { if (G.state > WAIT) return; if (!refused[0]) snprintf(refused, sizeof refused, "%s", s + 8);      /* the first is the reason, the rest follows from it */ if (strstr(refused, "steam install nvidia")) remove_path(HAVE); klog("gpu: refused: %s\n", refused); if (G.state != OFF) G.state = REFUSED, G.at = t, set_status(C_BAD, "The graphics card is not used: %s", refused), notify(C_BAD, "", "Graphics card", "It is not used: %s", refused); }
    else if (!strcmp(s, "bye")) G.bye = t;                        /* the proper end: the driver is about to let go of the card */
    else if (!strncmp(s, "stopped ", 8) && G.state != OFF && G.state < REFUSED) { int n = (int)strtol(s + 8, &e, 10); while (*e == ' ') e++; if (G.state != ENDING) { tell(e); notify(C_BAD, "", "Graphics card", "The load was ended: %s", e); } G.state = ENDED; G.at = t; klog("gpu: that Linux has ended %d programs: %s\n", n, e); set_status(C_BAD, "The graphics card's load was ended: %s", G.why); }
}
/* main loop, all the time, after the lines of that Linux were read (vm_poll) */
int nv_tick(void), nv_held(void); void gpu_tick(void) {
    static int went; if (nv_held()) nv_tick(); u64 t = ticks_ms(); char w[140]; int hot = G.t, h; if (G.state == OFF) { if (dog) dog = 0, BS->SetWatchdogTimer(0, 0, 0, 0); return; } S.tick = t; gpu_alive(); if (!G.n) went = 0;
    if (G.n > 3 && !went) { went = 1; if (gpu_fault("freeze")) { klog("gpu: a test: sildenOS hangs now\n"); for (;;) pause_(); } if (gpu_fault("stall") || gpu_fault("blind")) { klog("gpu: a test: the main core is busy for 20 s\n"); while (ticks_ms() - t < 20000) pause_(); klog("gpu: a test: it goes on\n"); return; } }
    if (G.state == ALONE) { int left = 30 - (int)((t - G.at) / 1000); if (left > 0) { if (left != G.shown) G.shown = left, set_status(C_BAD, "%s. The PC is switched off in %d s (gpu stay stops that)", G.why, left), redraw(); return; } G.state = OFF; if (G.real || really) { klog("gpu: the PC is switched off\n"); reboot(2); } klog("gpu: the PC would be switched off now, but the card is only pretended\n"); set_status(C_TEXT, "Ready"); return; }
    if (!vm_running()) { ended(S.why[0] ? S.why : !strstr(linux_ended(), "itself") ? linux_ended()[0] ? "The Linux with the graphics card has crashed" : "The Linux with the graphics card was switched off without a proper end" : "NVIDIA's driver did not let go of the graphics card"); return; }
    if (G.bye) { if (t - G.bye > 60000) cut("The Linux with the graphics card does not end"); return; }
    if (G.state == REFUSED) { if (t - G.at > 45000) cut("The Linux that does not use the graphics card does not end"); return; }
    if (G.state == WAIT) { if (t - G.at > 120000) cut("The graphics card gave no values within 2 minutes"); return; }
    if (t - G.last > 6000 && G.last < t) { snprintf(w, sizeof w, "No values from the graphics card for %d seconds", (int)((t - G.last) / 1000)); cut(w); return; }
    if (G.own && (h = own_heat()) >= 0) { if (h > hot) hot = h; if (G.looked != G.n) G.looked = G.n, G.odd = h > G.t + 9 ? G.odd + 1 : 0; }      /* the card's own sensor, read past that Linux (board.c), when it was right at the beginning */
    if (hot >= G.limit + 10) { snprintf(w, sizeof w, "The graphics card has %d degrees", hot); cut(w); return; }
    if (G.state == ENDING && t - G.at > 3000) { cut("The load of the graphics card could not be ended"); return; }
    if (G.state == ENDED && t - G.at > 15000 && hot >= G.limit) { snprintf(w, sizeof w, "The graphics card stays at %d degrees without load", hot); cut(w); return; }
    if (G.state == GOOD) { if (t - G.last > 3000 && G.last < t) end_load("no values from it for 3 seconds"); else if (hot >= G.limit) { snprintf(w, sizeof w, "%d degrees", hot); end_load(w); } else if (G.odd > 5) { snprintf(w, sizeof w, "the driver says %d degrees, but the card's own sensor %d", G.t, hot); end_load(w); } }
}
/* one of the ways without a picture: look, test, install. Until it ends or somebody stops it */
static int run(const char *mode, int pass, int secs, char *why, int n) {
    u64 t0, off = 0, bar = 0; u32 seen = 0; int st = 0, copied; if (vm_running()) { snprintf(why, n, "Steam or Firefox has the virtual machine just now. Close it first"); return 0; } if (!vm_able(why, n)) return 0; if (!steam_there()) { snprintf(why, n, "this needs the virtual PC's Linux: type steam old install"); return 0; }
    if (sys.installer || sys.readonly) { snprintf(why, n, "this needs an installed sildenOS"); return 0; } if (strcmp(mode, "install") && !gpu_ready(why, n)) return 0; if (!gpu_there()) return gpu_ready(why, n);
    refused[0] = got[0] = 0; fetched = all_ = done_ = 0; copied = 0; ++*nobreak; if (!vm_card(mode, pass, why, n)) { gpu_never(); --*nobreak; return 0; } t0 = ticks_ms();
    while (vm_running()) {
        Key k = getkey(100); u64 t = ticks_ms(); if (!off && (k.key == K_ESC || k.ch == 'q' || k.ch == 3 || (k.ctrl && k.ch == 'c') || (secs && seen && t - t0 > (u64)secs * 1000))) { off = t; vm_say("off\n"); set_status(C_TEXT, "It is being closed ..."); } if (off && vm_running() && t - off > (G.state == OFF ? 20000 : 90000)) { if (G.state == OFF) vm_halt(); else cut("The Linux with the graphics card does not end"); }
        if (gpu_fault("copy") && G.n > 3 && !copied) { int i; copied = 1; klog("gpu: a test: copying for 45 s\n"); for (i = 0; ticks_ms() - t < 45000; i++) copy_tree(steam_img(), "/home/gpu-test.tmp", 1); remove_path("/home/gpu-test.tmp"); klog("gpu: a test: copied %d times\n", i); continue; }
        if (G.n != seen) { if (!seen) { t0 = t; printf(T_SUB "%s, %d W at most. %s Esc ends it.\n   time   temperature   fan     power    clock     load" T_TEXT "\n", G.name, G.l, G.own ? "sildenOS looks at the card's own sensor too." : "All values come from NVIDIA's driver: sildenOS cannot read the card itself."); } seen = G.n; printf("%5d s   %s%6d\xc2\xb0""C" T_TEXT "   %4d%%   %4d W  %5d MHz   %4d%%\n", (int)((t - t0) / 1000), G.t >= G.limit ? T_BAD : G.t >= G.limit - 8 ? T_GW : T_OK, G.t, G.f, G.p, G.mhz, G.use); redraw(); }
        if (G.state != st) { if (G.state == ENDING) printf(T_BAD "sildenOS: the load has to end: %s" T_TEXT "\n", G.why); if (G.state == ENDED) printf(T_BAD "The load was ended: %s" T_TEXT "\n", G.why); st = G.state; redraw(); }
        if (all_ && t - bar > 500) { bar = t; set_status(C_TEXT, got[0] ? "%s ..." : "From NVIDIA: %d of %d MB   (Esc stops, and it goes on from there next time)", got[0] ? (u64)got : (u64)fetched, all_); redraw(); }
    }
    steam_on = 0; --*nobreak; gpu_tick(); if (G.state >= ALONE) printf(T_BAD "%s." T_TEXT "\n", G.why); if (G.state != ALONE) set_status(C_TEXT, "Ready"); return 1;
}
int gpu_install(void) {                                           /* steam install nvidia */
    char why[300]; int ok, had; char *a, *h = read_file(HAVE, 0); had = h && !strncmp(h, VERSION, strlen(VERSION)); free(h); if (had && nv_there()) { printf(T_OK "NVIDIA's files are there, version " VERSION "." T_TEXT "\n"); return 0; }
    if (had) printf("NVIDIA's files are on Steam's disk. The card's own programs are taken from there for sildenOS's own driver too (gpu native look), 71 MB.\n"); else {
    { int home_space(u64 *, u64 *); u64 t = sys.disk_total, f = sys.disk_free; home_space(&t, &f); if (f < 4ULL << 30) { printf("4 GB of room are needed for it, and there are %d.%d GB.\n", (int)(f >> 30), (int)((f >> 20 & 1023) * 10 >> 10)); return 1; } }
    printf("For games on an NVIDIA card (RTX 20 and newer) Steam's Linux needs NVIDIA's own files: version " VERSION ", 525 MB from download.nvidia.com, about 1.5 GB on the disk.\nThey belong to NVIDIA and are not part of sildenOS. NVIDIA's licence allows you to use them with NVIDIA's cards that you own, not to change or take them apart, and has more\nconditions: " T_HI "https://www.nvidia.com/en-us/drivers/nvidia-license/linux/" T_TEXT "\nInstalling them changes nothing yet: the card is only used after " T_HI "gpu allow" T_TEXT ".\n");
    a = read_line(T_HI "Do you accept NVIDIA's licence, and shall they be fetched? (y/n) "); if (*a != 'y' && *a != 'Y') { printf("Nothing was changed.\n"); return 0; }
    }
    { extern int vm_disk_bad, vm_files; int bad = vm_disk_bad; make_dir("/home/.steam"); make_dir("/home/.steam/nvidia"); share_folder("/home/.steam/nvidia"); vm_files = 1; ok = run("install", 0, 0, why, sizeof why); vm_files = 0; share_folder("/home"); if (ok && !done_ && vm_disk_bad != bad) { printf(T_BAD "NVIDIA's files were not installed: Steam's Linux could not be read from the disk, or not written to it." T_TEXT " " T_HI "log disk" T_TEXT " and " T_HI "log stdfs" T_TEXT " say more\n"); return 1; } }
    if (!ok) { printf(T_BAD "That did not work: %s." T_TEXT "\n", why); return 1; } if (!done_) { printf(T_BAD "NVIDIA's files were not installed: %s." T_TEXT "\n", refused[0] ? refused : linux_ended()); return 1; }
    write_file(HAVE, VERSION "\n", strlen(VERSION) + 1); if (!nv_keep()) klog("nvidia: the card's own programs did not come over\n"), printf(T_GW "The card's own programs did not come over, so gpu native look will not work." T_TEXT " Steam is not affected.\n"); if (had) return !nv_there(); printf(T_OK "NVIDIA's files are installed." T_TEXT " Next: " T_HI "gpu check" T_TEXT "\n"); return 0;
}
/* may the real card be used now? For gpu look and gpu native look */
int gpu_may(void) {
    if (nv_held()) { printf("The graphics card shows sildenOS itself just now. First: " T_HI "gpu native screens off" T_TEXT "\n"); return 0; }
    if (!pass_wanted(0)) { printf("The card is not allowed. First " T_HI "gpu check" T_TEXT ", then " T_HI "gpu allow" T_TEXT ".\n"); return 0; } if (spoiled) { printf(T_BAD "The card was not given back properly." T_TEXT " Switch the PC off, wait 30 seconds, and switch it on again. A restart is not enough.\n"); return 0; }
    if (exists(USED) == 1) { char *a = read_line(T_GW "The last time the card was not given back properly." T_TEXT " Was the PC switched off since then, for 30 seconds or more? A restart is not enough. (y/n) "); if (*a != 'y' && *a != 'Y') { printf("Do that first: " T_HI "poweroff" T_TEXT "\n"); return 0; } remove_path(USED); } return 1; }
/* sildenOS's own driver (nv.c) has the card, or has given it back, or it was not given back: then the same as with that Linux, the PC is switched off */
int gpu_limit(void) { return limit(); } void gpu_used(int on) { if (on) write_file(USED, "1\n", 2); else remove_path(USED); }
int gpu_lost_before(void) { return spoiled || exists(USED) == 1; } void gpu_lost(const char *s) { memset(&G, 0, sizeof G); G.real = 1; G.limit = limit(); alone(s); }
int c_gpu(int c, char **v) {
    static const char *const how[] = { "ok", "hot", "missing", "hang", "silent", "nolimit", "stuck", "ice", "nofan", "frozen", "forge", "crash", "garbage", "keep", "slow", "sensor", "core", "stall", "blind", "copy", "freeze" }; const char *x = c > 1 ? v[1] : ""; char why[300], cfg[400]; int i, r; enum { NHOW = sizeof how / sizeof *how };
    if (!strcmp(x, "native")) return nv_try(c, v);
    if (!strcmp(x, "stay")) { if (G.state == ALONE) { G.state = OFF; klog("gpu: the PC stays on, somebody said so\n"); set_status(C_TEXT, "Ready"); printf(T_GW "The PC stays on. Nobody looks after the card: switch the PC off soon." T_TEXT "\n"); } else printf("Nothing is about to happen.\n"); return 0; }
    if (!strcmp(x, "check")) { r = pass_check(c > 2 ? v[2] : 0, 0, 0); printf("%s kernel-nvidia and gpu.img\n%s Steam's Linux\n%s NVIDIA's files %s%s\n", gpu_there() ? T_OK "  yes " T_TEXT : T_BAD "  no  " T_TEXT, steam_there() ? T_OK "  yes " T_TEXT : T_BAD "  no  " T_TEXT, exists(HAVE) == 1 ? T_OK "  yes " T_TEXT : T_BAD "  no  " T_TEXT, VERSION, exists(HAVE) == 1 ? "" : " (steam install nvidia)");
        r += !gpu_there() + !steam_there() + (exists(HAVE) != 1); printf(T_SUB "        the card is %s" T_TEXT "\n", pass_wanted(1) ? "allowed, for gpu look and for Steam" : pass_wanted(0) ? "allowed, for gpu look only" : "not allowed: sildenOS only reads its temperature"); printf(r ? T_BAD "Not ready: %d of these are missing." T_TEXT "\n" : T_OK "This PC is ready." T_TEXT "\n", r); return r != 0; }
    if (!strcmp(x, "allow")) { int st = 0; const char *want = 0; char *a; for (i = 2; i < c; i++) if (!strcmp(v[i], "steam")) st = 1; else want = v[i]; if (pass_check(want, cfg, sizeof cfg - 40)) { printf(T_BAD "It stays forbidden." T_TEXT "\n"); return 1; } snprintf(cfg + strlen(cfg), 40, "reset=off\ntemp=75\n%s", st ? "steam=on\n" : "");
        if (st && looks() < 2) { printf(T_BAD "Not for Steam yet." T_TEXT " First " T_HI "gpu look 60" T_TEXT " has to end properly twice, and it has %d times. See the manual: the first trial.\n", looks()); return 1; }
        printf("\n%s\nWith this in " CFG " the card goes to %s. sildenOS never draws on it.\n", cfg, st ? "Steam's Linux each time Steam starts" : "that Linux for gpu look: NVIDIA's driver starts, sets the least power and reads its values"); a = read_line(T_HI "Allow it? (y/n) "); if (*a != 'y' && *a != 'Y') { printf("Nothing was changed.\n"); return 0; } if (!st) remove_path(LOOKS); printf(write_file(CFG, cfg, strlen(cfg)) ? T_OK "It is allowed." T_TEXT " gpu forbid takes it back.\n" : T_BAD "It could not be written." T_TEXT "\n"); return 0; }
    if (!strcmp(x, "forbid")) { if (exists(CFG) == 1) remove_path(CFG); printf(exists(CFG) == 1 ? T_BAD "That did not work." T_TEXT "\n" : "The card is not used any more, from the next start of Steam on.\n"); return 0; }
    if (!strcmp(x, "stop")) { if (G.state == GOOD) end_load("you said so"); else if (G.state == WAIT) G.wish = 1, printf("The card is just starting. The load ends as soon as it answers.\n"); else printf(G.state == OFF ? "No card is in use.\n" : "The load is over already, or is just being ended.\n"); return 0; }
    if (!strcmp(x, "look")) { if (!gpu_may()) return 1;
        gpu_pretend[0] = 0; printf("NVIDIA's driver starts on the card and sets its power limit to the least. Then only its values are read: nothing is drawn, nothing is calculated.\n"); r = run("look", 1, c > 2 ? atoi(v[2]) : 0, why, sizeof why); goto end; }
    if (!strcmp(x, "test") || !strcmp(x, "pretend")) { for (i = 0; i < NHOW && (c < 3 || strcmp(v[2], how[i])); i++); if (i == NHOW) { printf("usage: gpu test"); for (i = 0; i < NHOW; i++) printf("%s %s", i ? " |" : "", how[i]); printf("      no card is used, it is only pretended\n       gpu test silent really    and the PC is really switched off\n"); return 1; } if (gpu_on()) return gpu_busy(); really = c > 3 && !strcmp(v[3], "really"); strcpy(gpu_pretend, how[i]); if (*x == 'p') { printf("The next start of Steam gets a pretended card.\n"); return 0; }
        r = run("test", 0, strstr(" ok core keep slow ", x = gpu_pretend) ? 12 : strstr(" copy stall ", x) ? 30 : 0, why, sizeof why); gpu_pretend[0] = 0; goto end; }
    printf("usage: gpu check           is this PC ready to give its NVIDIA card to Steam's Linux? Only looks\n       gpu allow [steam]   the card may be used: for gpu look only, or for Steam too\n       gpu look [seconds]  temperature, fan and power, without any load\n       gpu forbid          not any more\n       gpu stop            ends every program that uses the card\n       gpu test <what>     tries the guard with a pretended card\n       gpu native          NVIDIA's driver inside sildenOS itself, still being made: gpu native look | test\n"); if (G.state >= GOOD) printf("%s: %d\xc2\xb0""C, fan %d%%, %d W of %d W\n", G.name, G.t, G.f, G.p, G.l); return 0;
end: if (!r) printf(T_BAD "That does not work: %s." T_TEXT "\n", why); else if (refused[0]) printf(T_BAD "The card was not used: %s." T_TEXT "\n", refused); else if (G.state == OFF) printf("It has ended. The highest temperature was %d\xc2\xb0""C.\n", G.max); return !r || refused[0];
}
