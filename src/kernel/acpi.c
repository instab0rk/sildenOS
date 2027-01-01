/* ACPI: reads the lid switch through the laptop's own ACPI tables. LAI (lai/) runs the AML code in them; this file
 * gives LAI what it needs from the system, plus an embedded-controller driver that gives up instead of hanging. */
#include "kernel.h"
#include <lai/core.h>
#include <lai/host.h>
#include <acpispec/tables.h>
void outb_(int port, int v); int inb_(int port); extern int last_was_break;
static u8 *rsdp; static int state, ns_ready;                              /* 0 not started, 1 ready, 2 failed, 3 switched off */
static lai_nsnode_t *lid; static char lid_path[80], why[120]; static int lid_now = -1, closed_count, action = 1;   /* action 1: sleep */
static u64 next;

/* ---- what LAI needs ---- */
void *laihost_malloc(size_t n) { return malloc(n); }
void *laihost_realloc(void *p, size_t n, size_t old) { return realloc(p, n); }
void laihost_free(void *p, size_t n) { free(p); }
void laihost_log(int level, const char *m) { klog("acpi: %s\n", m); }
void laihost_panic(const char *m) { klog("acpi panic: %s\n", m); snprintf(why, sizeof why, "ACPI code stopped: %.90s", m); __builtin_trap(); for (;;); }
static u8 *table(const char *sig, int index) {
    u8 *x; u32 n, i; int k = 0;
    if (!rsdp) { EFI_GUID g = {0x8868e871,0xe4f1,0x11d3,{0xbc,0x22,0x00,0x80,0xc7,0x3c,0x88,0x81}}; struct { EFI_GUID g; void *p; } *t = ST->Tables; u64 j; for (j = 0; j < ST->nTables; j++) if (!memcmp(&t[j].g, &g, sizeof g)) rsdp = t[j].p; if (!rsdp) return 0; }      /* the monitors ask before the rest of this begins */
    if (!memcmp(sig, "DSDT", 4)) { u8 *f = table("FACP", 0); u64 a = 0; if (!f) return 0; if (*(u32 *)(f + 4) >= 148) a = *(u64 *)(f + 140); if (!a) a = *(u32 *)(f + 40); return (u8 *)a; }
    if (rsdp[15] >= 2 && *(u64 *)(rsdp + 24)) { x = (u8 *)*(u64 *)(rsdp + 24); n = (*(u32 *)(x + 4) - 36) / 8; for (i = 0; i < n; i++) { u8 *t = (u8 *)*(u64 *)(x + 36 + i * 8); if (t && !memcmp(t, sig, 4) && k++ == index) return t; } }
    else { x = (u8 *)(u64)*(u32 *)(rsdp + 16); n = (*(u32 *)(x + 4) - 36) / 4; for (i = 0; i < n; i++) { u8 *t = (u8 *)(u64)*(u32 *)(x + 36 + i * 4); if (t && !memcmp(t, sig, 4) && k++ == index) return t; } }
    return 0;
}
void *laihost_scan(const char *sig, size_t index) { return table(sig, (int)index); }
void *laihost_map(size_t a, size_t n) { return (void *)a; }
void laihost_unmap(void *p, size_t n) {}
void laihost_outb(uint16_t p, uint8_t v) { outb_(p, v); }
uint8_t laihost_inb(uint16_t p) { return (uint8_t)inb_(p); }
void outw_(int p, int v); int inw_(int p); void outd_(int p, u32 v); u32 ind_(int p);
asm(".text\n.globl outw_\noutw_:\n mov %edx,%eax\n mov %ecx,%edx\n outw %ax,%dx\n ret\n.globl inw_\ninw_:\n mov %ecx,%edx\n xor %eax,%eax\n inw %dx,%ax\n ret\n"
    ".globl outd_\noutd_:\n mov %edx,%eax\n mov %ecx,%edx\n outl %eax,%dx\n ret\n.globl ind_\nind_:\n mov %ecx,%edx\n inl %dx,%eax\n ret\n");
void laihost_outw(uint16_t p, uint16_t v) { outw_(p, v); } void laihost_outd(uint16_t p, uint32_t v) { outd_(p, v); }
uint16_t laihost_inw(uint16_t p) { return (uint16_t)inw_(p); } uint32_t laihost_ind(uint16_t p) { return ind_(p); }
static u32 pci_addr(u8 b, u8 s, u8 f, u16 o) { return 0x80000000u | b << 16 | s << 11 | f << 8 | (o & 0xFC); }
/* Configuration space through memory (the MCFG table), so that two processor threads never mix up the ports CF8 and CFC */
static u8 *ecam; static int ecam_n;
int pci_by_memory(void) { int acpi_ready(void); if (!ecam && !thread_id()) acpi_ready(); return ecam != 0; }      /* the tables are read some time after the start; whoever asks earlier has them read now */
static volatile u32 *cfg_at(int b, int s, int f, int o) { return ecam && b < ecam_n ? (volatile u32 *)(ecam + ((u64)b << 20 | s << 15 | f << 12 | (o & 0xFFC))) : 0; }
uint32_t laihost_pci_readd(uint16_t seg, uint8_t b, uint8_t s, uint8_t f, uint16_t o) { volatile u32 *m = seg ? 0 : cfg_at(b, s, f, o); if (m) return *m; if (seg || o > 255) return 0xFFFFFFFF; outd_(0xCF8, pci_addr(b, s, f, o)); return ind_(0xCFC); }
uint16_t laihost_pci_readw(uint16_t seg, uint8_t b, uint8_t s, uint8_t f, uint16_t o) { return (uint16_t)(laihost_pci_readd(seg, b, s, f, o) >> ((o & 2) * 8)); }
uint8_t laihost_pci_readb(uint16_t seg, uint8_t b, uint8_t s, uint8_t f, uint16_t o) { return (uint8_t)(laihost_pci_readd(seg, b, s, f, o) >> ((o & 3) * 8)); }
void laihost_pci_writed(uint16_t seg, uint8_t b, uint8_t s, uint8_t f, uint16_t o, uint32_t v) { volatile u32 *m = seg ? 0 : cfg_at(b, s, f, o); if (m) { *m = v; return; } if (seg || o > 255) return; outd_(0xCF8, pci_addr(b, s, f, o)); outd_(0xCFC, v); }
void laihost_pci_writew(uint16_t seg, uint8_t b, uint8_t s, uint8_t f, uint16_t o, uint16_t v) { u32 d = laihost_pci_readd(seg, b, s, f, o), sh = (o & 2) * 8; laihost_pci_writed(seg, b, s, f, o, (d & ~(0xFFFFu << sh)) | (u32)v << sh); }
void laihost_pci_writeb(uint16_t seg, uint8_t b, uint8_t s, uint8_t f, uint16_t o, uint8_t v) { u32 d = laihost_pci_readd(seg, b, s, f, o), sh = (o & 3) * 8; laihost_pci_writed(seg, b, s, f, o, (d & ~(0xFFu << sh)) | (u32)v << sh); }
void laihost_sleep(uint64_t ms) { udelay(ms * 1000); }
uint64_t laihost_timer(void) { return ticks_ms() * 10000; }
int laihost_sync_wait(struct lai_sync_state *s, unsigned int v, int64_t t) { return 0; }
void laihost_sync_wake(struct lai_sync_state *s) {}
void laihost_handle_amldebug(lai_variable_t *v) {}
void laihost_handle_global_notify(lai_nsnode_t *n, int c) {}

/* ---- embedded controller (where laptops keep the lid, battery and fan state) ---- */
static int ec_cmd = 0x66, ec_data = 0x62;
static int ec_wait(int bit, int want) { int i; for (i = 0; i < 5000; i++) { if (((inb_(ec_cmd) >> bit) & 1) == want) return 1; udelay(10); } return 0; }
static uint8_t ec_rb(uint64_t a, void *u) { if (!ec_wait(1, 0)) return 0xFF; outb_(ec_cmd, 0x80); if (!ec_wait(1, 0)) return 0xFF; outb_(ec_data, (int)a); if (!ec_wait(0, 1)) return 0xFF; return (uint8_t)inb_(ec_data); }
int acpi_ec(int a) { return state == 1 && ns_ready ? ec_rb((u64)a, 0) : -1; }      /* one byte of the keyboard controller, for fold.c; after acpi_wait() */
static void ec_wb(uint64_t a, uint8_t v, void *u) { if (!ec_wait(1, 0)) return; outb_(ec_cmd, 0x81); if (!ec_wait(1, 0)) return; outb_(ec_data, (int)a); if (!ec_wait(1, 0)) return; outb_(ec_data, v); ec_wait(1, 0); }
static uint16_t ec_rw(uint64_t a, void *u) { return ec_rb(a, u) | ec_rb(a + 1, u) << 8; }
static uint32_t ec_rd(uint64_t a, void *u) { return ec_rw(a, u) | (u32)ec_rw(a + 2, u) << 16; }
static uint64_t ec_rq(uint64_t a, void *u) { return ec_rd(a, u) | (u64)ec_rd(a + 4, u) << 32; }
static void ec_ww(uint64_t a, uint16_t v, void *u) { ec_wb(a, (u8)v, u); ec_wb(a + 1, v >> 8, u); }
static void ec_wd(uint64_t a, uint32_t v, void *u) { ec_ww(a, (u16)v, u); ec_ww(a + 2, v >> 16, u); }
static void ec_wq(uint64_t a, uint64_t v, void *u) { ec_wd(a, (u32)v, u); ec_wd(a + 4, v >> 32, u); }
static const struct lai_opregion_override ec_ops = { ec_rb, ec_rw, ec_rd, ec_rq, ec_wb, ec_ww, ec_wd, ec_wq };

/* ---- the lid and the battery ---- */
extern uint64_t lai_deadline;                                    /* lai/core/exec.c */
static void limit(int ms) { lai_deadline = laihost_timer() + (u64)ms * 10000; }
typedef struct { lai_nsnode_t *n; char path[48], model[24]; int present, mah, have_info; u32 design, full, volts, cycles, st, rate, left, now_v; } Bat;
static Bat bat[3]; static int nbat, bat_pct = -1, bat_flags, bat_min = -1, warned; static lai_nsnode_t *acad; static u64 bat_next;
static int do_init(void *a) {
    struct lai_ns_iterator it = LAI_NS_ITERATOR_INITIALIZER; lai_nsnode_t *n; LAI_CLEANUP_STATE lai_state_t s; lai_variable_t id = LAI_VAR_INITIALIZER, bid = LAI_VAR_INITIALIZER, aid = LAI_VAR_INITIALIZER; u8 *ecdt;
    if (!table("DSDT", 0)) { strcpy(why, "this firmware has no ACPI tables"); return 0; }
    if ((ecdt = table("ECDT", 0)) && *(u64 *)(ecdt + 40) && *(u64 *)(ecdt + 52)) ec_cmd = (int)*(u64 *)(ecdt + 40), ec_data = (int)*(u64 *)(ecdt + 52);
    { u8 *m = table("MCFG", 0); u64 base; u32 id = laihost_pci_readd(0, 0, 0, 0, 0);
      if (m && *(u32 *)(m + 4) >= 60 && !*(u16 *)(m + 52) && !m[54] && (base = *(u64 *)(m + 44)) && mapped(base) && mapped(base + 0xffff) && mapped(base + ((u64)m[55] << 20)) && id != 0xffffffff && *(volatile u32 *)base == id) { ecam_n = m[55] + 1; ecam = (u8 *)base; }
      klog("acpi: PCI settings through %s\n", ecam ? "memory" : "ports"); }
    lai_set_acpi_revision(rsdp[15]); lai_create_namespace(); ns_ready = 1;
    while ((n = lai_ns_iterate(&it))) if (lai_ns_get_node_type(n) == LAI_NODETYPE_OPREGION && lai_ns_get_opregion_address_space(n) == ACPI_OPREGION_EC) lai_ns_override_opregion(n, &ec_ops, 0);
    lai_init_state(&s); lai_eisaid(&id, "PNP0C0D"); lai_eisaid(&bid, "PNP0C0A"); lai_create_string(&aid, 8); strcpy(lai_exec_string_access(&aid), "ACPI0003");
    it = (struct lai_ns_iterator)LAI_NS_ITERATOR_INITIALIZER;
    while ((n = lai_ns_iterate(&it))) {
        if (lai_ns_get_node_type(n) != LAI_NODETYPE_DEVICE) continue;
        limit(1000);
        if (!lid && !lai_check_device_pnp_id(n, &id, &s) && (lid = lai_resolve_path(n, "_LID"))) { char *p = lai_stringify_node_path(n); snprintf(lid_path, sizeof lid_path, "%s", p ? p : "?"); }
        else if (nbat < 3 && !lai_check_device_pnp_id(n, &bid, &s) && lai_resolve_path(n, "_BST")) { char *p = lai_stringify_node_path(n); bat[nbat].n = n; snprintf(bat[nbat].path, sizeof bat[nbat].path, "%s", p ? p : "?"); nbat++; }
        else if (!acad && !lai_check_device_pnp_id(n, &aid, &s) && lai_resolve_path(n, "_PSR")) acad = n;
        lai_deadline = 0;
    }
    lai_var_finalize(&aid);
    if (!lid) strcpy(why, "no lid switch in the ACPI tables");
    return 1;
}
static int do_read(void *a) { LAI_CLEANUP_STATE lai_state_t s; lai_variable_t r = LAI_VAR_INITIALIZER; u64 v = 1; lai_init_state(&s); limit(1000); if (lai_eval(&r, lid, &s) || lai_obj_get_integer(&r, &v)) { lai_deadline = 0; return -1; } lai_deadline = 0; lai_var_finalize(&r); return v != 0; }

/* a method of a device, as a number or a package; 0 when it is missing or fails */
int acpi_call(lai_nsnode_t *dev, const char *name, lai_variable_t *out) {
    LAI_CLEANUP_STATE lai_state_t s; lai_nsnode_t *h = lai_resolve_path(dev, name); int r;
    lai_init_state(&s); if (!h) return 0;
    limit(1000); r = !lai_eval(out, h, &s); lai_deadline = 0; return r;
}
static u32 pkg_int(lai_variable_t *pkg, int i) { lai_variable_t e = LAI_VAR_INITIALIZER; u64 v = 0xffffffff; if (lai_obj_get_pkg(pkg, i, &e) == LAI_ERROR_NONE) { if (lai_obj_get_integer(&e, &v)) v = 0xffffffff; lai_var_finalize(&e); } return (u32)v; }
static void pkg_str(lai_variable_t *pkg, int i, char *out, int n) { lai_variable_t e = LAI_VAR_INITIALIZER; out[0] = 0; if (lai_obj_get_pkg(pkg, i, &e) == LAI_ERROR_NONE) { if (e.type == LAI_STRING) snprintf(out, n, "%s", lai_exec_string_access(&e)); lai_var_finalize(&e); } }
static int bat_read(void *a) {
    int i, any = 0, ac = -1; u64 full = 0, left = 0, rate = 0; int charging = 0, discharging = 0, critical = 0;
    lai_variable_t v = LAI_VAR_INITIALIZER;
    if (acad && acpi_call(acad, "_PSR", &v)) { u64 x; if (!lai_obj_get_integer(&v, &x)) ac = x != 0; lai_var_finalize(&v); }
    for (i = 0; i < nbat; i++) {
        Bat *b = &bat[i]; u64 sta = 0x1f;
        if (acpi_call(b->n, "_STA", &v)) { lai_obj_get_integer(&v, &sta); lai_var_finalize(&v); }
        b->present = (sta & 0x10) != 0;
        if (!b->present) { b->have_info = 0; continue; }
        if (!b->have_info || b->full == 0 || b->full == 0xffffffff) {       /* fixed facts: _BIX (ACPI 4) or the older _BIF */
            if (acpi_call(b->n, "_BIX", &v) && v.type == LAI_PACKAGE && lai_exec_pkg_size(&v) >= 17) {
                b->mah = pkg_int(&v, 1) == 1; b->design = pkg_int(&v, 2); b->full = pkg_int(&v, 3); b->volts = pkg_int(&v, 5); b->cycles = pkg_int(&v, 8); pkg_str(&v, 16, b->model, sizeof b->model); b->have_info = 1;
            } else { if (v.type) lai_var_finalize(&v); memset(&v, 0, sizeof v);
                if (acpi_call(b->n, "_BIF", &v) && v.type == LAI_PACKAGE && lai_exec_pkg_size(&v) >= 10) {
                    b->mah = pkg_int(&v, 0) == 1; b->design = pkg_int(&v, 1); b->full = pkg_int(&v, 2); b->volts = pkg_int(&v, 4); b->cycles = 0xffffffff; pkg_str(&v, 9, b->model, sizeof b->model); b->have_info = 1; } }
            if (v.type) lai_var_finalize(&v); memset(&v, 0, sizeof v);
            if (b->full == 0 || b->full == 0xffffffff) b->full = b->design;
        }
        if (!acpi_call(b->n, "_BST", &v) || v.type != LAI_PACKAGE || lai_exec_pkg_size(&v) < 4) { if (v.type) lai_var_finalize(&v); memset(&v, 0, sizeof v); continue; }
        b->st = pkg_int(&v, 0); b->rate = pkg_int(&v, 1); b->left = pkg_int(&v, 2); b->now_v = pkg_int(&v, 3); lai_var_finalize(&v); memset(&v, 0, sizeof v);
        if (b->full == 0 || b->full == 0xffffffff || b->left == 0xffffffff) continue;
        any = 1; full += b->full; left += b->left > b->full ? b->full : b->left;
        if (b->st & 1) discharging = 1; if (b->st & 2) charging = 1; if (b->st & 4) critical = 1;
        if (b->rate != 0xffffffff && b->rate < 0x80000000u) rate += b->rate;
    }
    if (!any) { bat_pct = -1; bat_flags = ac == 1 ? 2 : 0; bat_min = -1; return 0; }
    bat_pct = (int)((left * 100 + full / 2) / full); if (bat_pct > 100) bat_pct = 100;
    bat_flags = (charging ? 1 : 0) | (ac == 1 || (ac < 0 && !discharging) ? 2 : 0) | (discharging ? 4 : 0) | (critical || (discharging && bat_pct <= 10) ? 8 : 0);
    bat_min = rate > 0 && discharging ? (int)(left * 60 / rate) : rate > 0 && charging ? (int)((full - left) * 60 / rate) : -1;
    if (bat_min > 48 * 60) bat_min = -1;
    return 1;
}
static void start(void) {
    char *t = read_file("/system/acpi.cfg", 0), v[16] = "on"; int ok;
    if (t) { cfg_get(t, "acpi", v, 16); free(t); }
    if (!strcmp(v, "trying")) { write_note("/system/acpi.cfg", "acpi=off\n"); strcpy(why, "switched off: the last start stopped while reading ACPI (lid on turns it back on)"); state = 3; return; }
    if (!strcmp(v, "off")) { strcpy(why, "switched off (lid on turns it back on)"); state = 3; return; }
    if (!sys.readonly) write_note("/system/acpi.cfg", "acpi=trying\n");
    ok = guarded(do_init, 0, "ACPI") == 1; lai_deadline = 0;
    if (!sys.readonly) write_note("/system/acpi.cfg", "acpi=on\n");
    state = ok ? 1 : 2; if (ok) klog("acpi: lid %s, %d batter%s, mains %s\n", lid ? lid_path : "not found", nbat, nbat == 1 ? "y" : "ies", acad ? "found" : "not found"); else klog("acpi: %s\n", why);
    t = read_file("/system/lid.cfg", 0); if (t) { action = strstr(t, "nothing") ? 0 : 1; free(t); }
}
/* ---- asking, without anybody having to wait ----
 * Answers from the embedded controller take milliseconds, sometimes many. So lid, battery, temperature and fan are asked
 * on another processor thread, one job at a time: work() runs there, apply() draws the conclusions on the main core.
 * With only the main core in use, the asking waits until the pointer rests. */
enum { W_LID = 1, W_BAT = 2, W_TEMP = 4, W_COOL = 8, W_WARM = 16, W_DONE = 32, W_FOLD = 64 }; int fold_due(void); void fold_read(void);      /* fold.c */
static int w_id = -1, w_done, owed, busy, lid_r, bat_r; static u64 w_at, w_owed; int acpi_cost, acpi_most, acpi_elsewhere;
static int work(void *a) {
    int w = (int)(u64)a; u64 t = ticks_ms();
    if (w & W_LID) { lid_r = guarded(do_read, 0, "lid"); lai_deadline = 0; }
    if (w & W_BAT) { bat_r = guarded(bat_read, 0, "battery"); lai_deadline = 0; }
    if (w & (W_COOL | W_WARM)) thermal_cool(w & W_COOL);
    if (w & W_TEMP) thermal_read();
    if (w & W_FOLD) fold_read();
    acpi_cost = (int)(ticks_ms() - t); if (acpi_cost > acpi_most) acpi_most = acpi_cost;
    return w | W_DONE;
}
static void apply(int w) {
    if (w & W_LID) {
        int r = lid_r;
        if (r == -1000) { lid = 0; strcpy(why, "reading the lid failed"); }
        else if (r >= 0) {
            if (r == 0 && lid_now == 1 && ++closed_count >= 2 && action) { closed_count = 0; lid_now = 0; go_sleep("lid closed"); }
            if (r == 1) closed_count = 0;
            if (r == 1 || closed_count == 0 || !action) lid_now = r;
        }
    }
    if (w & W_BAT) {
        static int fails;
        if (bat_r == -1000 && ++fails >= 3) nbat = 0, acad = 0, bat_pct = -1;
        if (bat_pct >= 0 && (bat_flags & 4) && bat_pct <= 10 && warned != (bat_pct <= 5 ? 2 : 1)) {
            warned = bat_pct <= 5 ? 2 : 1;
            notify(C_BAD, "", "Battery low", "%d%% left. Plug in the charger, or type sleep to save everything and switch off", bat_pct);
        }
        if (!(bat_flags & 4)) warned = 0;
    }
    if (w & W_TEMP) thermal_apply();
}
/* the main core is about to use ACPI itself: only one at a time can */
void acpi_wait(void) { int b = busy; if (thread_id() || w_id < 0) return; busy = 1; { int r = task_join(w_id); if (r & W_DONE && r > 0) w_done |= r; } w_id = -1; busy = b; }
static int due(void) {
    u64 t = ticks_ms(); int w = 0;
    if (state == 1 && t >= next) { next = t + 1000; if (lid) w |= W_LID; }
    if (state == 1 && (nbat || acad) && t >= bat_next) { bat_next = t + (bat_flags & 4 ? 20000 : 30000); w |= W_BAT; }
    if (state == 1 && ns_ready && fold_due()) w |= W_FOLD;
    return w | thermal_due();
}
void acpi_tick(void) {
    u64 t = ticks_ms(); int w;
    if (busy || sys.safemode || sys.installer) return;
    busy = 1;
    if (w_id >= 0) {
        if (!task_done(w_id) && (!waiting(w_id) || t - w_at < 3000)) { busy = 0; return; }      /* every helper occupied for 3 s: done here instead */
        acpi_wait();
    }
    if (w_done) { w = w_done; w_done = 0; busy = 0; apply(w); return; }
    if (t < 4000) { busy = 0; return; }
    if (!state) start();
    if ((w = due())) { if (!owed) w_owed = t; owed |= w; }
    if (owed) {
        acpi_elsewhere = smp_ready() && (ecam || state != 1);
        if (acpi_elsewhere) { w_id = spawn(work, (void *)(u64)owed); w_at = t; owed = 0; if (w_id < 0) w_done = 0; }
        else if (!pointer_busy() || t - w_owed > 5000) { w = owed; owed = 0; w_done = work((void *)(u64)w); }
    }
    busy = 0;
}
/* for commands: ask now, and wait for the answer */
void acpi_now(int w) {
    if (sys.safemode || sys.installer) return;
    if (!state) start();
    acpi_wait(); if (state != 1 || !lid) w &= ~W_LID; if (state != 1 || !(nbat || acad)) w &= ~W_BAT;
    busy = 1; w = work((void *)(u64)w) | w_done; w_done = 0; busy = 0; apply(w);
}
/* for other drivers (touchpad.c): load the ACPI tables if that has not happened; 1 when they can be used */
int acpi_namespace(void) { acpi_wait(); if (!state && !sys.safemode) start(); return ns_ready; }
/* the battery: percent, or -1 without one. flags: 1 charging, 2 on mains, 4 running on battery, 8 low.
 * minutes: until empty (on battery) or full (charging), -1 when not known */
int battery(int *flags, int *minutes) { if (flags) *flags = bat_flags; if (minutes) *minutes = bat_min; return bat_pct; }
int c_battery(int c, char **v) {
    int i;
    if (sys.installer) { printf("The battery is read on the installed system, not when started from a USB stick.\n"); return 0; }
    acpi_now(W_BAT);
    if (state != 1) { printf("No battery information: %s\n", why[0] ? why : "ACPI is not available"); return 0; }
    if (!nbat) { printf("No battery found%s.\n", acad ? " (the mains adapter is there)" : ""); return 0; }
    printf(T_SUB "%-12s" T_TEXT "%d%%  %s%s", "charge", bat_pct, bat_flags & 1 ? "charging" : bat_flags & 4 ? "on battery" : "on mains", bat_flags & 8 ? T_BAD "  low" T_TEXT : "");
    if (bat_min >= 0) printf(", %d:%02d %s", bat_min / 60, bat_min % 60, bat_flags & 1 ? "until full" : "left");
    printf("\n");
    for (i = 0; i < nbat; i++) {
        Bat *b = &bat[i]; const char *u = b->mah ? "mAh" : "mWh";
        printf(T_SUB "%-12s" T_TEXT "%s %s%s\n", "battery", b->path, b->model, b->present ? "" : "  (not inserted)");
        if (!b->present) continue;
        printf(T_SUB "%-12s" T_TEXT "%u of %u %s", "holds", b->left, b->full, u);
        if (b->design && b->design != 0xffffffff && b->full != 0xffffffff) printf("  (new: %u %s, %u%% left of that)", b->design, u, (unsigned)((u64)b->full * 100 / b->design));
        printf("\n");
        if (b->rate != 0xffffffff && b->rate) printf(T_SUB "%-12s" T_TEXT "%u %s\n", "flow", b->rate, b->mah ? "mA" : "mW");
        if (b->now_v != 0xffffffff && b->now_v) printf(T_SUB "%-12s" T_TEXT "%u.%02u V\n", "voltage", b->now_v / 1000, b->now_v % 1000 / 10);
        if (b->cycles != 0xffffffff && b->cycles) printf(T_SUB "%-12s" T_TEXT "%u\n", "cycles", b->cycles);
    }
    return 0;
}
/* the tables are loaded and in use (not in the installer, not switched off) */
int acpi_ready(void) { acpi_wait(); if (!state && !sys.safemode && !sys.installer) start(); return state == 1 && ns_ready; }
int lid_action(void) { return action; }
int c_lid(int c, char **v) {
    if (c > 1) {
        if (!strcmp(v[1], "sleep") || !strcmp(v[1], "nothing")) { action = v[1][0] == 's'; if (!write_file("/system/lid.cfg", v[1], strlen(v[1]))) printf(T_GW "Read-only disc: this lasts until you restart." T_TEXT "\n"); }
        else if (!strcmp(v[1], "on") || !strcmp(v[1], "off")) { write_file("/system/acpi.cfg", v[1][1] == 'n' ? "acpi=on\n" : "acpi=off\n", v[1][1] == 'n' ? 8 : 9); printf("Restart to apply.\n"); return 0; }
        else { printf("usage: lid [sleep | nothing | on | off]\n"); return 1; }
    }
    if (sys.installer) { printf("The lid is watched on the installed system, not when started from a USB stick.\n"); return 0; }
    if (!state || lid_now < 0) acpi_now(W_LID);
    printf(T_SUB "%-10s" T_TEXT "%s\n", "lid", state == 1 && lid ? (lid_now == 1 ? "open" : lid_now == 0 ? "closed" : "unknown") : state == 3 ? "not watched" : "not found");
    if (state == 1 && lid) printf(T_SUB "%-10s" T_TEXT "%s\n", "switch", lid_path); else printf(T_SUB "%-10s" T_TEXT "%s\n", "why", why[0] ? why : "starting");
    printf(T_SUB "%-10s" T_TEXT "%s\n", "closing", action ? "saves everything and switches off (type: lid nothing to stop that)" : "does nothing (type: lid sleep to change)");
    printf(T_SUB "Turn on \"Flip to Start\" in the firmware setup, and opening the lid switches the laptop back on." T_TEXT "\n");
    return 0;
}
