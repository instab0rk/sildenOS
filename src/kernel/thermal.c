/* Temperature and fan.
 *
 * Temperature: the sensor inside AMD Ryzen processors (as Linux k10temp reads it), or the laptop's ACPI thermal zones.
 * Fan speed: Lenovo laptops keep it in the embedded controller, as ACPI fields FANS, FAN0 or FA2S (Linux yogafan);
 * other makes may have an ACPI fan device with _FST. On a desktop the chip on the board knows both (board.c).
 *
 * The laptop's embedded controller runs the fan by itself, also without an operating system, and the processor slows
 * itself down at its limit. sildenOS adds a second pair of eyes: when it is hot, or warm with the fan standing still,
 * it asks for more cooling: Lenovo's fan mode "efficient thermal dissipation" (device VPC2004, as Linux
 * ideapad-laptop does), on ThinkPads the fan register of their controller (as Linux thinkpad_acpi does), and ACPI fan devices. When it has cooled down the mode from before is put back.
 */
#include "kernel.h"
#include <lai/core.h>
#include <lai/host.h>
void cpuid_(u32 leaf, u32 *out); int acpi_ready(void); int acpi_call(lai_nsnode_t *dev, const char *name, lai_variable_t *out); void key_break(void);
extern uint64_t lai_deadline;
static int HOT = 65, COOL = 52, WARM = 56, WARN = 90; enum { LIMIT = 100, GPU_WARN = 92 };      /* a laptop; a desktop has room for more: start() */
void power_show(void); int power_mode(void); int power_watts10(void); void power_tick(void);

static lai_nsnode_t *zone[6], *spd[2], *fandev[4], *vpc; static char zpath[6][48], spath[2][48]; static int nzone, nspd, nfan, ztemp[6];
static int inited, amd = -1, temp = -1, rpm = -1, peak = -1, mode0 = -1, mode = -1, cooling, policy = 1, hot_n, still_n, cool_n, lim_n, warned;   /* policy 0 firmware only, 1 auto, 2 always on */
static u64 next, cool_at, last_tick;

/* ---- the processor's own sensor ---- */
/* THM_TCON_CUR_TMP: eighths of a degree in the top 11 bits, with an offset of 49 when bit 19, or bits 16 and 17, are set */
int ryzen_degrees8(u32 v) { int t = v >> 21; if ((v >> 19 & 1) || (v >> 16 & 3) == 3) t -= 49 * 8; return t; }
int cpu_temp(void) {
#ifdef POWER_LIVE
    { int live_temp(void); return live_temp(); }
#endif
    u32 c[4], v; u64 t;
    if (amd < 0) {                                                 /* family 17h (Zen) and later, with an AMD host bridge at 0:0.0 */
        int fam; cpuid_(0, c); amd = c[1] == 0x68747541; cpuid_(1, c); fam = (c[0] >> 8 & 15) + ((c[0] >> 8 & 15) == 15 ? c[0] >> 20 & 255 : 0);
        if (fam < 0x17 || (laihost_pci_readd(0, 0, 0, 0, 0) & 0xffff) != 0x1022) amd = 0;
    }
    if (!amd) return -1;
    /* The two registers belong together. Without memory access to them, CF8 has to be left as thermal_watch() found it,
     * which may interrupt somebody else's use of these ports. */
    t = BS->RaiseTPL(31); c[0] = laihost_ind(0xCF8);
    laihost_pci_writed(0, 0, 0, 0, 0x60, 0x00059800); v = laihost_pci_readd(0, 0, 0, 0, 0x64); laihost_outd(0xCF8, c[0]); BS->RestoreTPL(t);
    if (!v || v == 0xffffffff) return -1;
    return (ryzen_degrees8(v) + 4) / 8;
}

/* ---- ACPI ---- */
static int num(lai_nsnode_t *n, const char *name, u64 *v) { lai_variable_t r = LAI_VAR_INITIALIZER; int ok = acpi_call(n, name, &r) && r.type == LAI_INTEGER; if (ok) *v = r.integer; lai_var_finalize(&r); return ok; }
void lai_read_opregion(lai_variable_t *out, lai_nsnode_t *field);     /* lai/core/opregion.c: lai_eval() does not read fields */
static int value(lai_nsnode_t *n, u64 *v) { lai_variable_t r = LAI_VAR_INITIALIZER; int ok; lai_read_opregion(&r, n); ok = r.type == LAI_INTEGER; if (ok) *v = r.integer; lai_var_finalize(&r); return ok; }
static int with_args(lai_nsnode_t *dev, const char *name, int n, u64 a, u64 b, u64 *out) {
    LAI_CLEANUP_STATE lai_state_t s; lai_variable_t r = LAI_VAR_INITIALIZER, x = LAI_VAR_INITIALIZER, y = LAI_VAR_INITIALIZER; lai_nsnode_t *h = lai_resolve_path(dev, name); int ok;
    lai_init_state(&s); if (!h) return 0;
    x.type = y.type = LAI_INTEGER; x.integer = a; y.integer = b; lai_deadline = laihost_timer() + 500 * 10000;
    ok = n == 2 ? !lai_eval_largs(&r, h, &s, &x, &y, NULL) : !lai_eval_largs(&r, h, &s, &x, NULL); lai_deadline = 0;
    if (ok && out) { ok = r.type == LAI_INTEGER; *out = r.integer; } lai_var_finalize(&r); return ok;
}
/* Lenovo's commands to the embedded controller, exactly as Linux ideapad-laptop gives them */
static int vpc_wait(void) { u64 end = ticks_ms() + 250, v; do { udelay(5000); if (!with_args(vpc, "VPCR", 1, 1, 0, &v)) return 0; if (!v) return 1; } while (ticks_ms() < end); return 0; }
static int fan_mode_get(void) { u64 v; if (!vpc || !with_args(vpc, "VPCW", 2, 1, 0x2B, 0) || !vpc_wait() || !with_args(vpc, "VPCR", 1, 0, 0, &v)) return -1; return (int)v; }
/* for fold.c: some Yogas say how they are folded only once, and then again after this (command 0x2A, as Linux' lenovo-ymc has it). 1: done, 0: it did not take it, -1: not such a PC */
int fold_wake(void) { if (!vpc) return -1; return with_args(vpc, "VPCW", 2, 0, 1, 0) && with_args(vpc, "VPCW", 2, 1, 0x2A, 0) && vpc_wait(); }
static int fan_mode_set(int m) { return vpc && with_args(vpc, "VPCW", 2, 0, m, 0) && with_args(vpc, "VPCW", 2, 1, 0x22, 0) && vpc_wait(); }
static int known(int m) { return m == 0 || m == 1 || m == 2 || m == 4; }
/* Lenovo's profiles, the same as Fn+Q and as Linux ideapad-laptop gives them ("DYTC"): 3 cool and quiet, 2 performance with the most cooling, 0 the usual one.
 * Only touched when power quiet or fan max is chosen, and put back */
static int dytc = -1, prof;
static int dytc_(u64 cmd, u64 *o) { u64 x; return with_args(vpc, "DYTC", 1, cmd, 0, o ? o : &x); }
static void profile_find(void) { u64 v; dytc = vpc && lai_resolve_path(vpc, "DYTC") && dytc_(0, &v) && (v >> 8 & 1) && (v >> 28 & 15) >= 5; }
static int profile_set(void *a) {
    int m = (int)(u64)a, lap; u64 v; if (dytc <= 0) return 0; if (!m) return dytc_(0x1ff, 0); if (!dytc_(2, &v)) return 0; lap = (v >> 8 & 15) == 1;           /* on the lap: that has to be left for a moment */
    if (lap) dytc_(1 | 1 << 12 | 15 << 16, 0); { int ok = dytc_(1 | 11 << 12 | (u64)m << 16 | 1 << 20, 0); if (lap) dytc_(1 | 1 << 12 | 15 << 16 | 1 << 20, 0); return ok; }
}
static const char *mode_name(int m) { return m == 0 ? "super silent" : m == 1 ? "standard" : m == 2 ? "dust cleaning" : m == 4 ? "efficient cooling" : "unknown"; }

/* ThinkPads: the controller's register 0x2F, HFSP in their tables, says how the fan runs (0x80 by itself, 0x40 as fast as it can, 0 to 7 a fixed
 * level), and 0x84 and 0x85 how fast it turns. Only used when the tables call exactly that place HFSP; 0x84 is read through the same region */
static lai_nsnode_t *tp; static int tp0 = -1, tpnow = -1;
void lai_write_opregion(lai_nsnode_t *field, lai_variable_t *v);
static int tp_byte(int at) { lai_nsnode_t n = *tp; u64 v; n.fld_offset = at * 8; n.fld_size = 8; return value(&n, &v) ? (int)(v & 255) : -1; }
static int tp_set(int x) { lai_variable_t v = LAI_VAR_INITIALIZER; v.type = LAI_INTEGER; v.integer = x; lai_write_opregion(tp, &v); return (tpnow = tp_byte(0x2F)) == x; }
static const char *tp_name(int m) { static char b[20]; if (m & 0x40) return "full speed"; if (m & 0x80) return "by itself"; sprintf(b, "fixed level %d", m & 7); return b; }

static int init_acpi(void *a) {
    struct lai_ns_iterator it = LAI_NS_ITERATOR_INITIALIZER; lai_nsnode_t *n; LAI_CLEANUP_STATE lai_state_t s; lai_variable_t fid = LAI_VAR_INITIALIZER, vid = LAI_VAR_INITIALIZER, vs = LAI_VAR_INITIALIZER;
    lai_init_state(&s); lai_eisaid(&fid, "PNP0C0B"); lai_eisaid(&vid, "VPC2004"); lai_create_string(&vs, 7); strcpy(lai_exec_string_access(&vs), "VPC2004");
    while ((n = lai_ns_iterate(&it))) {
        int ty = lai_ns_get_node_type(n); u64 v;
        if (ty == LAI_NODETYPE_THERMALZONE && nzone < 6 && lai_resolve_path(n, "_TMP")) { char *p = lai_stringify_node_path(n); zone[nzone] = n; snprintf(zpath[nzone++], 48, "%s", p ? p : "?"); }
        else if (n->type == LAI_NAMESPACE_FIELD && nspd < 2 && (!memcmp(n->name, "FANS", 4) || !memcmp(n->name, "FAN0", 4) || !memcmp(n->name, "FA2S", 4))) {
            char *p = lai_stringify_node_path(n); if (p && strstr(p, "EC") && value(n, &v)) { spd[nspd] = n; snprintf(spath[nspd++], 48, "%s", p); } }
        else if (n->type == LAI_NAMESPACE_FIELD && !tp && !memcmp(n->name, "HFSP", 4) && n->fld_offset == 0x2F * 8 && n->fld_size == 8) { char *p = lai_stringify_node_path(n); if (p && strstr(p, "EC")) { tp = n; tp0 = tpnow = tp_byte(0x2F); if (tp0 < 0 || tp0 == 255) tp = 0; } }
        else if (ty == LAI_NODETYPE_DEVICE) {
            lai_deadline = laihost_timer() + 1000 * 10000;
            if (nfan < 4 && !lai_check_device_pnp_id(n, &fid, &s)) fandev[nfan++] = n;
            else if (!vpc && lai_resolve_path(n, "VPCW") && lai_resolve_path(n, "VPCR") && (!lai_check_device_pnp_id(n, &vid, &s) || !lai_check_device_pnp_id(n, &vs, &s))) vpc = n;
            lai_deadline = 0;
        }
    }
    lai_var_finalize(&vs);
    mode0 = mode = fan_mode_get(); profile_find();
    return 1;
}
static int read_acpi(void *a) {
    int i, best = -1, r = -1; u64 v;
    for (i = 0; i < nzone; i++) { ztemp[i] = -1; if (num(zone[i], "_TMP", &v) && v > 2732 && v < 2732 + 1500) { ztemp[i] = (int)(v - 2732 + 5) / 10; if (ztemp[i] > best) best = ztemp[i]; } }
    for (i = 0; i < nspd; i++) if (value(spd[i], &v)) { int x = v < 256 ? (int)v * 100 : (int)v; if (x > r && x < 15000) r = x; }       /* 8 bits: hundreds */
    for (i = 0; r < 0 && i < nfan; i++) { lai_variable_t p = LAI_VAR_INITIALIZER, e = LAI_VAR_INITIALIZER; if (acpi_call(fandev[i], "_FST", &p) && p.type == LAI_PACKAGE && lai_exec_pkg_size(&p) >= 3 && !lai_obj_get_pkg(&p, 2, &e) && !lai_obj_get_integer(&e, &v) && v < 15000) r = (int)v; lai_var_finalize(&e); lai_var_finalize(&p); }
    if (tp) { int l = tp_byte(0x84), h = tp_byte(0x85); tpnow = tp_byte(0x2F); if (l >= 0 && h >= 0 && (l | h << 8) < 15000) r = l | h << 8; }
    if (!board_there()) rpm = r; return best + 1;
}
static int do_cool(void *a) {
    int on = a != 0, i, ok = 0; lai_variable_t v;
    if (known(mode0)) { int m = on ? 4 : mode0; if (fan_mode_set(m)) { mode = fan_mode_get(); ok = mode == m; } klog("fan: mode %s: %s\n", mode_name(m), ok ? "set" : "refused"); }
    if (tp) { int m = on ? 0x40 : 0x80; ok |= tp_set(m); klog("fan: ThinkPad, %s: %s\n", tp_name(m), tpnow == m ? "set" : "refused"); }
    ok |= board_full(on); for (i = 0; i < nfan; i++) { memset(&v, 0, sizeof v); if (acpi_call(fandev[i], on ? "_PS0" : "_PS3", &v)) ok = 1; lai_var_finalize(&v); }
    return ok;
}
static int want;                                                 /* 8 more cooling, 16 back to normal: for the next round of acpi.c */
static void cool(int on) { if (cooling == on) return; cooling = on; cool_at = ticks_ms(); want = on ? 8 : 16; }
int thermal_cool(int on) { int r = guarded(do_cool, on ? (void *)1 : 0, "fan"); lai_deadline = 0; return r; }
/* before a restart or switching off: the mode from before, so that nothing of ours stays behind */
void fan_release(void) { if (cooling && inited) { cooling = 0; guarded(do_cool, 0, "fan"); } if (prof) { prof = 0; guarded(profile_set, 0, "fan"); lai_deadline = 0; } }

static int use_acpi, acpi_found, zmax = -1;
static void start(void) {
    char *t = read_file("/system/fan.cfg", 0); inited = 1;
    if (t) { policy = strstr(t, "firmware") ? 0 : strstr(t, "max") ? 2 : 1; free(t); }
    if (pc_kind() == 2) HOT = 82, COOL = 66, WARM = 72, WARN = 94; use_acpi = acpi_ready(); cpu_temp();
}
/* on another processor thread, if there is one: everything that has to be asked through ACPI */
void thermal_read(void) {
    int z = 0;
    if (use_acpi && !acpi_found) {
        guarded(init_acpi, 0, "temperature"); lai_deadline = 0; acpi_found = 1;
        klog("temperature: %s, %d ACPI zones, %d fan speeds, %d ACPI fans, Lenovo fan mode %d, profiles %s, ThinkPad fan %d\n", amd > 0 ? "Ryzen sensor" : "no Ryzen sensor", nzone, nspd, nfan, mode0, dytc > 0 ? "yes" : "no", tp0);
    }
    { int b = board_read(); if (b >= 0) rpm = b; }
    if (nzone || nspd || nfan || tp) { z = guarded(read_acpi, 0, "temperature"); lai_deadline = 0; if (z == -1000) { nzone = nspd = nfan = 0; tp = 0; rpm = -1; z = 0; } }
    zmax = z - 1;
    if (dytc > 0) { int m = policy == 2 ? 2 : power_mode() == 0 ? 3 : 0; if (m != prof) { int r = guarded(profile_set, (void *)(u64)m, "fan"); lai_deadline = 0; prof = m; klog("fan: Lenovo profile %s: %s\n", m == 2 ? "performance" : m == 3 ? "quiet" : "usual", r == 1 ? "set" : "refused"); } }
}
int thermal_due(void) {
    u64 t = ticks_ms(); int w = want;
    if (t >= 6000 && t >= next) { next = t + 2000; if (!inited) start(); w |= 4; }
    want = 0; return w;
}
/* on the main core, when the answers are there */
void thermal_apply(void) {
    temp = cpu_temp(); if (temp < 0) temp = zmax;
    if (temp > peak) peak = temp;
    if (temp >= 0 && policy) {
        hot_n = temp >= HOT ? hot_n + 1 : 0; still_n = temp >= WARM && rpm == 0 ? still_n + 1 : 0; cool_n = temp <= COOL ? cool_n + 1 : 0;
        if (policy == 2 || hot_n >= 2 || still_n >= 4) cool(1);
        else if (cool_n >= 10) cool(0);
    } else if (!policy) cool(0);
    if (temp >= WARN && !warned) { warned = 1; notify(C_BAD, "", "Too hot", "The processor is at %d\xc2\xb0""C%s", temp, cooling && rpm == 0 ? " and the fan does not turn: switch the PC off and let it cool" : ": the processor slows itself down to stay safe"); }
    { static int gn, gw; int g = gpu_temp(); gn = g >= GPU_WARN ? gn + 1 : 0; if (gn == 3 && !gw) { gw = 1; notify(C_BAD, "", "Too hot", "The graphics card is at %d\xc2\xb0""C. Its own fans should be running: look whether they turn", g); } if (g >= 0 && g < GPU_WARN - 12) gw = 0; }
    if (temp >= 0 && temp < WARN - 10) warned = 0;
    lim_n = temp >= LIMIT ? lim_n + 1 : 0;
    if (lim_n >= 5) { lim_n = 0; go_sleep("the processor is too hot"); }
}
static void sample(void) { int w = want; want = 0; acpi_now(w | 4); if (want) { w = want; want = 0; acpi_now(w | 4); } }
void thermal_tick(void) { last_tick = ticks_ms(); power_tick(); acpi_tick(); }
/* from the timer interrupt (cpu.c): a program that never calls the system also stops the watching above. If it gets very
 * hot then, the program is stopped, as with Ctrl+C. */
void thermal_watch(void) {
    static u64 nx; static int n; u64 t = ticks_ms(); int c;
    if (!inited || amd <= 0 || t < nx || t - last_tick < 5000) return;
    nx = t + 1000; c = cpu_temp(); n = c >= 95 ? n + 1 : 0;
    if (n >= 20) { n = 0; key_break(); set_status(C_BAD, "Stopped the program: the processor was at %d\xc2\xb0""C for 20 seconds", c); }
}
/* degrees C, or -1 when there is no sensor; *fan: turns per minute, -1 when not known */
const char *fan_kind(void) { return board_there() ? "the board's own chip" : tp ? "ThinkPad controller" : vpc ? "Lenovo VPC2004" : nspd ? "speed only" : nfan ? "ACPI fan" : "nothing known"; }
int temperature(int *fan) { if (fan) *fan = rpm; return temp; }

/* ---- commands ---- */
int c_temp(int c, char **v) {
    int i;
    if (sys.installer || sys.safemode) { printf("The temperature is read on the installed system in a normal start.\n"); return 0; }
    if (!inited) start(); sample();
    if (temp < 0) { printf("No temperature sensor found.\n"); return 0; }
    printf(T_SUB "%-12s" T_TEXT "%d\xc2\xb0""C%s, highest since the start %d\xc2\xb0""C\n", "processor", temp, amd > 0 ? "" : " (from ACPI)", peak);
    power_show();
    for (i = 0; i < nzone; i++) if (ztemp[i] >= 0) printf(T_SUB "%-12s" T_TEXT "%d\xc2\xb0""C  %s\n", "zone", ztemp[i], zpath[i]);
    if (rpm >= 0) printf(T_SUB "%-12s" T_TEXT "%d turns a minute%s\n", "fan", rpm, rpm ? "" : " (standing still)"); else printf(T_SUB "%-12s" T_TEXT "this %s does not say how fast it turns\n", "fan", pc_word());
    board_show(); if ((i = gpu_temp()) >= 0) printf(T_SUB "%-12s" T_TEXT "%d\xc2\xb0""C, by its own sensor; it runs its own fans\n", "graphics", i);
    { extern int acpi_cost, acpi_most, acpi_elsewhere; printf(T_SUB "%-12s" T_TEXT "%d ms (at most %d), %s\n", "asking", acpi_cost, acpi_most, acpi_elsewhere ? "on another processor thread: nothing waits for it" : "on the main core"); }
    return 0;
}
static void burn(void *a, int n) { volatile double x = 1.5; int i; for (i = 0; i < 400000; i++) x = x * 1.0000001 + 0.0000001; }
static int fan_test(void) {
    u64 t0 = ticks_ms(), shown = 0, t; int start_t, r0, r1 = -1, first = -1; 
    if (temp < 0) { printf("No temperature sensor, so this test would run blind: not started.\n"); return 1; }
    start_t = temp; r0 = rpm; printf("Working all %d processor threads hard for 90 seconds, or until %d\xc2\xb0""C. Ctrl+C stops.\n", cores(), WARN - 5);
    while ((t = ticks_ms()) - t0 < 90000 && temp < WARN - 5) {
        parallel(burn, 0, cores() * 4);
        check_break(); thermal_tick(); if (rpm > r1) r1 = rpm; if (first < 0 && rpm > 0 && rpm > r0 + 300) first = (int)((t - t0) / 1000);
        if (t - shown >= 5000) { shown = t; printf("%3d s  %3d\xc2\xb0""C", (int)((t - t0) / 1000), temp); { int w = power_watts10(); if (w >= 0) printf("  %3d.%d W", w / 10, w % 10); } if (rpm >= 0) printf("  fan %d", rpm); printf("%s\n", cooling ? "  (extra cooling asked for)" : ""); redraw(); }
    }
    printf(T_HI "From %d to %d\xc2\xb0""C." T_TEXT " ", start_t, temp);
    if (r1 < 0) printf("The fan speed cannot be read here: listen, or feel for air at the back.\n");
    else if (first >= 0) printf(T_OK "The fan sped up after %d s" T_TEXT ", to %d turns a minute.\n", first, r1);
    else if (r1 > 0) printf("The fan was already turning (%d, now %d turns a minute).\n", r0, r1);
    else printf(temp >= HOT ? T_BAD "The fan did not turn although it was hot." T_TEXT "\n" : "The fan stood still, but it did not get hot either: it was not needed.\n");
    return 0;
}
int fan_policy(void) { if (!inited) start(); return policy; }
int c_fan(int c, char **v) {
    if (sys.installer || sys.safemode) { printf("The fan is looked after on the installed system in a normal start. The %s runs it by itself meanwhile.\n", pc_word()); return 0; }
    if (!inited) start(); sample();
    if (c > 1) {
        if (!strcmp(v[1], "test")) return fan_test();
        if (!strcmp(v[1], "auto")) policy = 1; else if (!strcmp(v[1], "max")) policy = 2; else if (!strcmp(v[1], "firmware")) policy = 0;
        else { printf("usage: fan [auto | max | firmware | test]\n"); return 1; }
        hot_n = still_n = cool_n = 0; if (policy == 2 || cooling) { cooling = policy != 2; cool(policy == 2); } sample();
        { char b[24]; int n = snprintf(b, sizeof b, "fan=%s\n", policy == 2 ? "max" : policy ? "auto" : "firmware"); if (!write_file("/system/fan.cfg", b, n)) printf(T_GW "Not saved (read-only disc)." T_TEXT "\n"); }
    }
    if (rpm >= 0) printf(T_SUB "%-12s" T_TEXT "%d turns a minute%s\n", "speed", rpm, rpm ? "" : " (standing still)"); else printf(T_SUB "%-12s" T_TEXT "not known on this %s\n", "speed", pc_word());
    board_show();
    if (temp >= 0) printf(T_SUB "%-12s" T_TEXT "%d\xc2\xb0""C\n", "processor", temp);
    printf(T_SUB "%-12s" T_TEXT "%s%s%s%s\n", "control", policy == 2 ? "max: extra cooling all the time" : policy ? "auto: the " : "firmware: only the ", policy == 2 ? "" : pc_word(), policy == 2 ? "" : policy ? " runs the fan; extra cooling when hot" : " itself", cooling ? T_GW "  (extra cooling is on)" T_TEXT : "");
    if (known(mode0)) printf(T_SUB "%-12s" T_TEXT "%s\n", "Lenovo mode", mode_name(mode)); else if (vpc) printf(T_SUB "%-12s" T_TEXT "%d, not one that is documented: left alone\n", "Lenovo mode", mode0);
    if (tp) printf(T_SUB "%-12s" T_TEXT "%s\n", "ThinkPad", tp_name(tpnow));
    if (!known(mode0) && !nfan && !tp && !board_there()) printf(T_SUB "%-12s" T_TEXT "no way to ask this %s for more cooling: it decides alone\n", "extra", pc_word());
    if (dytc > 0) printf(T_SUB "%-12s" T_TEXT "%s\n", "profile", prof == 2 ? "performance, with the most cooling" : prof == 3 ? "quiet" : "the usual one (also Fn+Q)");
    if (nspd) printf(T_SUB "%-12s" T_TEXT "%s\n", "read from", spath[0]);
    printf(T_SUB "%-12s" T_TEXT "power quiet makes less heat in the first place\n", "see also");
    printf(T_SUB "Auto asks for more cooling from %d\xc2\xb0""C, or from %d\xc2\xb0""C if the fan stands still, until %d\xc2\xb0""C. fan test tries it out." T_TEXT "\n", HOT, WARM, COOL);
    return 0;
}
