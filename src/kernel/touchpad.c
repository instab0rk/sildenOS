/* Touchpad over I2C (HID over I2C, Microsoft's standard; "PNP0C50" in ACPI), as in most laptops since 2015.
 *
 * The laptop's ACPI tables say where the touchpad is: which I2C controller (on AMD machines a Synopsys DesignWare
 * block, "AMDI0010"), its address, the GPIO line it pulls when it has something to say, and where its HID
 * descriptor is (_DSM). This file drives the I2C controller and reads the HID descriptors. A precision touchpad starts
 * as a mouse (movement, buttons, sometimes a wheel); it is then asked to report every finger instead, and gesture.c
 * makes movement, taps, scrolling and zooming of that. If it refuses, or with "mouse gestures off", it stays a mouse.
 *
 * Everything is written to /system/touchpad.log.
 */
#include "kernel.h"
#include <lai/core.h>
#include <lai/host.h>
#include "gesture.h"
const char *syn_status(void); int syn_reports(void); void syn_set(int on);      /* synaptics.c: a touchpad on the PS/2 port */
int gestures_wanted(void); extern volatile int kill_req, kill_force;
int acpi_namespace(void);
void touchpad_input(int dx, int dy, int wheel, int buttons);
extern uint64_t lai_deadline;                                      /* lai/core/exec.c: firmware code past this is stopped */
static void limit(int ms) { lai_deadline = laihost_timer() + (u64)ms * 10000; }

/* ---------------------------------------------------------------- log */
static char tl[16 * 1024]; static int tln;
static void tlog(const char *f, ...) {
    char b[3300]; va_list ap; int n;
    va_start(ap, f); n = vsnprintf(b, sizeof b, f, ap); va_end(ap);
    if (n < 0) return; if (n > (int)sizeof b - 1) n = sizeof b - 1;
    klog("touchpad: %s", b);
    if (tln + n + 10 < (int)sizeof tl) { tln += snprintf(tl + tln, sizeof tl - tln, "%6d ", (int)ticks_ms()); memcpy(tl + tln, b, n); tln += n; }
}
static void tlog_save(void) { if (!sys.readonly) write_file("/system/touchpad.log", tl, tln); }

#ifdef TP_LIVE
#include "../../tests/vm/touchpad_live.h"                               /* tests/vm/live.py: pretend hardware in a running system */
#endif
/* ---------------------------------------------------------------- what ACPI says */
enum { MAXDEV = 24 };
typedef struct {
    lai_nsnode_t *node, *ctl;
    char path[80], hid[16], i2c_path[80], gpio_path[80];
    int addr, speed, pin, active_low, have_gpio, desc_reg;
    u64 i2c_base, gpio_base;
 int off; } Dev;                                              /* off: ACPI says it is not there; it is asked all the same */
static Dev devs[MAXDEV]; static int ndev;

static int str_is_hid(const char *s) { return !strcmp(s, "PNP0C50") || !strcmp(s, "ACPI0C50"); }
static int var_is_hid(lai_variable_t *v, u64 eisa) {
    if (v->type == LAI_INTEGER) return v->integer == eisa;
    if (v->type == LAI_STRING) return str_is_hid(lai_exec_string_access(v));
    if (v->type == LAI_PACKAGE) {
        size_t i, n = lai_exec_pkg_size(v); int r = 0;
        for (i = 0; i < n && !r; i++) { lai_variable_t e = LAI_VAR_INITIALIZER; lai_obj_get_pkg(v, i, &e); r = var_is_hid(&e, eisa); lai_var_finalize(&e); }
        return r;
    }
    return 0;
}
static int eval_node(lai_nsnode_t *n, const char *name, lai_variable_t *out) {
    LAI_CLEANUP_STATE lai_state_t s; lai_nsnode_t *h = lai_resolve_path(n, name);
    acpi_wait();
    lai_init_state(&s);                                          /* before any return: the cleanup runs on every way out */
    { int r; limit(1500); r = h && !lai_eval(out, h, &s); lai_deadline = 0; return r; }
}
static int present(lai_nsnode_t *n) {
    lai_variable_t v = LAI_VAR_INITIALIZER; u64 sta = 0xf;
    if (eval_node(n, "_STA", &v)) { lai_obj_get_integer(&v, &sta); lai_var_finalize(&v); }
    return (sta & 3) == 3 || (sta & 9) == 9;
}
static void id_string(lai_nsnode_t *n, char *out, int max) {
    lai_variable_t v = LAI_VAR_INITIALIZER; out[0] = 0;
    if (!eval_node(n, "_HID", &v)) return;
    if (v.type == LAI_STRING) snprintf(out, max, "%s", lai_exec_string_access(&v));
    else if (v.type == LAI_INTEGER) { u32 e = (u32)v.integer; u32 b = (e >> 24) | (e >> 8 & 0xff00) | (e << 8 & 0xff0000) | (e << 24);
        snprintf(out, max, "%c%c%c%04X", '@' + (b >> 26 & 31), '@' + (b >> 21 & 31), '@' + (b >> 16 & 31), b & 0xffff); }
    lai_var_finalize(&v);
}
/* firmware writes paths like "\\_SB.I2CB"; LAI wants every name four characters long: "\\_SB_.I2CB" */
static lai_nsnode_t *resolve(lai_nsnode_t *from, const char *p) {
    char b[128]; int o = 0, k;
    while (*p == '\\' || *p == '^') b[o++] = *p++;
    while (*p && o < 120) {
        for (k = 0; *p && *p != '.' && k < 4; k++) b[o++] = *p++;
        for (; k < 4; k++) b[o++] = '_';
        while (*p && *p != '.') p++;
        if (*p == '.') b[o++] = *p++;
    }
    b[o] = 0;
    return lai_resolve_path(from, b);
}
static void power_on(lai_nsnode_t *n) { lai_variable_t v = LAI_VAR_INITIALIZER; if (eval_node(n, "_PS0", &v)) lai_var_finalize(&v); }
/* walk a _CRS buffer: I2C connection, GPIO interrupt, 32-bit memory */
static void parse_crs(lai_nsnode_t *n, Dev *d, u64 *mem) {
    lai_variable_t v = LAI_VAR_INITIALIZER; u8 *p, *e;
    if (!eval_node(n, "_CRS", &v)) return;
    if (v.type != LAI_BUFFER) { lai_var_finalize(&v); return; }
    p = lai_exec_buffer_access(&v); e = p + lai_exec_buffer_size(&v);
    while (p < e) {
        if (!(p[0] & 0x80)) { int t = p[0] >> 3 & 15, l = p[0] & 7; if (t == 15) break; p += 1 + l; continue; }
        { int t = p[0] & 0x7f, l = p[1] | p[2] << 8;
          if (p + 3 + l > e) break;
          if (t == 0x0e && d && p[5] == 1 && !d->addr) {                 /* I2cSerialBus */
              int tdl = p[10] | p[11] << 8;
              d->speed = p[12] | p[13] << 8 | p[14] << 16 | p[15] << 24; d->addr = p[16] | p[17] << 8;
              snprintf(d->i2c_path, sizeof d->i2c_path, "%s", (char *)p + 12 + tdl);
          } else if (t == 0x0c && d && p[4] == 0 && !d->have_gpio) {       /* GpioInt */
              int pins = p[14] | p[15] << 8, name = p[17] | p[18] << 8, flags = p[7] | p[8] << 8;
              d->pin = p[pins] | p[pins + 1] << 8; d->active_low = (flags >> 1 & 3) != 0; d->have_gpio = 1;
              snprintf(d->gpio_path, sizeof d->gpio_path, "%s", (char *)p + name);
          } else if (t == 0x06 && mem && !*mem) *mem = p[4] | p[5] << 8 | p[6] << 16 | (u64)p[7] << 24;   /* Memory32Fixed */
          p += 3 + l; }
    }
    lai_var_finalize(&v);
}
static int dsm_desc_addr(lai_nsnode_t *n) {                         /* _DSM(3CDFF6F7-4267-4555-AD05-B30A3D8938DE, 1, 1) */
    static const u8 uuid[16] = { 0xf7, 0xf6, 0xdf, 0x3c, 0x67, 0x42, 0x55, 0x45, 0xad, 0x05, 0xb3, 0x0a, 0x3d, 0x89, 0x38, 0xde };
    LAI_CLEANUP_STATE lai_state_t s; lai_variable_t a0 = LAI_VAR_INITIALIZER, a1 = LAI_VAR_INITIALIZER, a2 = LAI_VAR_INITIALIZER, a3 = LAI_VAR_INITIALIZER, r = LAI_VAR_INITIALIZER;
    lai_nsnode_t *h = lai_resolve_path(n, "_DSM"); u64 v = 0;
    lai_init_state(&s);
    if (!h) return -1;
    lai_create_buffer(&a0, 16); memcpy(lai_exec_buffer_access(&a0), uuid, 16);
    a1.type = LAI_INTEGER; a1.integer = 1; a2.type = LAI_INTEGER; a2.integer = 1; lai_create_pkg(&a3, 0);
    limit(1500);
    if (lai_eval_largs(&r, h, &s, &a0, &a1, &a2, &a3, NULL) || lai_obj_get_integer(&r, &v)) v = (u64)-1;
    lai_deadline = 0;
    lai_var_finalize(&a0); lai_var_finalize(&a3); lai_var_finalize(&r);
    return (int)v;
}
static int timing_pkg(lai_nsnode_t *n, const char *name, int *hc, int *lc, int *hold) {
    lai_variable_t v = LAI_VAR_INITIALIZER, e = LAI_VAR_INITIALIZER; u64 x; int ok = 0;
    if (!eval_node(n, name, &v)) return 0;
    if (v.type == LAI_PACKAGE && lai_exec_pkg_size(&v) >= 3) {
        lai_obj_get_pkg(&v, 0, &e); lai_obj_get_integer(&e, &x); *hc = (int)x; lai_var_finalize(&e);
        lai_obj_get_pkg(&v, 1, &e); lai_obj_get_integer(&e, &x); *lc = (int)x; lai_var_finalize(&e);
        lai_obj_get_pkg(&v, 2, &e); lai_obj_get_integer(&e, &x); *hold = (int)x; lai_var_finalize(&e); ok = 1;
    }
    lai_var_finalize(&v); return ok;
}
static int fs_hc = 0, fs_lc, ss_hc = 0, ss_lc, sda_hold;              /* from the controller's FMCN / SSCN, if it has them */
#ifdef TP_TEST
static u32 mrd(u64 a); static void mwr(u64 a, u32 v);
#endif
static int seen_n, seen_bad; extern int guard_quiet;
/* Many laptops switch their touchpad on in ACPI only when they know a Windows that can use it is running. AMD's reference
 * code, which Lenovo and others use, finds that out in \\OSTP and keeps it in TPOS; _STA of the touchpad looks there. It
 * is normally called from the PCI bus's _INI, which also sets up power modes, so only this part of it is called. */
static int tell_os(void *arg) {
    lai_nsnode_t *h = lai_resolve_path(NULL, "\\OSTP"); lai_variable_t v = LAI_VAR_INITIALIZER; u64 x = 0; int r; LAI_CLEANUP_STATE lai_state_t s;
    lai_init_state(&s); if (!h) return 0;
    acpi_wait(); limit(1500); r = !lai_eval(&v, h, &s); lai_deadline = 0; if (r) lai_obj_get_integer(&v, &x); lai_var_finalize(&v);
    tlog("told ACPI that a modern system is running (OSTP: %s, %x)\n", r ? "done" : "failed", (unsigned)x); return r;
}
static Dev hub_dev; int touch_hub(u64 *base, int *addr, int *reg, int *pin) { *base = hub_dev.i2c_base; *addr = hub_dev.addr; *reg = hub_dev.desc_reg; *pin = hub_dev.have_gpio ? hub_dev.pin : -1; return hub_dev.i2c_base != 0; }
static char seen_[400]; const char *touch_seen(void) { return seen_; }      /* which ones ACPI has, for "hardware" */
static int find_one(void *arg) {
    lai_nsnode_t *n = arg; lai_variable_t eisa = LAI_VAR_INITIALIZER;
    lai_eisaid(&eisa, "PNP0C50");
    do {
        lai_variable_t v = LAI_VAR_INITIALIZER; int is = 0; Dev *d = &devs[ndev];
                if (eval_node(n, "_HID", &v)) { is = var_is_hid(&v, eisa.integer); lai_var_finalize(&v); }
        if (!is && eval_node(n, "_CID", &v)) { is = var_is_hid(&v, eisa.integer); lai_var_finalize(&v); }
        if (!is) continue;
        memset(d, 0, sizeof *d);
        { char *p = lai_stringify_node_path(n); snprintf(d->path, sizeof d->path, "%s", p ? p : "?"); }
        id_string(n, d->hid, sizeof d->hid);
        seen_n++; if (!present(n)) d->off = 1;
        parse_crs(n, d, 0);
        d->desc_reg = dsm_desc_addr(n);
        { int k = (int)strlen(seen_); if (!strstr(seen_, d->path)) snprintf(seen_ + k, sizeof seen_ - k, "%s%s %s%s, address %02x", k ? "; " : "in ACPI: ", d->path, d->hid, d->off ? " switched off" : "", d->addr); }
        if (d->off) tlog("%s (%s): switched off in ACPI (address %02x on %s, register %d)\n", d->path, d->hid, d->addr, d->i2c_path, d->desc_reg);
        else tlog("%s %s (%s): I2C address %02x at %d kHz on %s, %s %d%s, HID descriptor at register %d\n", "HID-over-I2C device", d->path, d->hid, d->addr, d->speed / 1000,
             d->i2c_path, d->have_gpio ? "GPIO" : "no GPIO", d->pin, d->active_low ? " (low = report waiting)" : "", d->desc_reg);
        if (!d->addr || d->desc_reg < 0 || !d->i2c_path[0]) { tlog("  not enough information to use it\n"); continue; }
        d->node = n;
        { lai_nsnode_t *c = resolve(n, d->i2c_path); char hid[16] = "";
          if (!c) { tlog("  I2C controller %s not found\n", d->i2c_path); continue; }
          d->ctl = c; id_string(c, hid, sizeof hid); parse_crs(c, 0, &d->i2c_base);
          if (!fs_hc) timing_pkg(c, "FMCN", &fs_hc, &fs_lc, &sda_hold);
          if (!ss_hc) timing_pkg(c, "SSCN", &ss_hc, &ss_lc, &sda_hold);
          tlog("  I2C controller %s, at %x%s\n", hid, (unsigned)d->i2c_base, fs_hc ? ", with timing values" : ""); }
        if (d->have_gpio) { lai_nsnode_t *g = resolve(n, d->gpio_path); char hid[16] = "";
          if (g) { id_string(g, hid, sizeof hid); parse_crs(g, 0, &d->gpio_base); }
          if (strncmp(hid, "AMDI0030", 8) && strncmp(hid, "AMD0030", 7)) { tlog("  GPIO controller %s (%s) is not an AMD one: polling instead\n", d->gpio_path, hid); d->have_gpio = 0; }
          else tlog("  GPIO controller %s at %x\n", hid, (unsigned)d->gpio_base); }
        if (!strncmp(d->hid, "ENES6243", 8) || !strcmp(d->path + (strlen(d->path) > 4 ? strlen(d->path) - 4 : 0), "ECSH")) { hub_dev = *d; tlog("  a sensor hub, for hub.c\n"); continue; }      /* nothing to touch: it feels where down is */
        if (d->i2c_base) ndev++;
    } while (0);
    return 0;
}
static int find(void *arg) {
    struct lai_ns_iterator it = LAI_NS_ITERATOR_INITIALIZER; lai_nsnode_t *n;
    guard_quiet++;
    while ((n = lai_ns_iterate(&it)) && ndev < MAXDEV)
        if (lai_ns_get_node_type(n) == LAI_NODETYPE_DEVICE && guarded(find_one, n, "a device's ACPI code") == -1000) { lai_deadline = 0; seen_bad++; }      /* one that stops does not stop the search */
    guard_quiet--;
    if (seen_bad) tlog("%d device(s) could not be asked: their ACPI code stopped\n", seen_bad);
    return ndev;
}

/* ---------------------------------------------------------------- the devices in use */
/* Two at most: the touchpad and the touch screen. D is the one that is being worked with; the names below are its. */
typedef struct { int id, off, size, sign, lo, hi; } Fld;
typedef struct { Fld tip, conf, id, x, y, w, h; int wmm, hmm; } Slot;      /* w, h: how large the touch is, where the pad tells; wmm, hmm: that field at its most, in 1/100 mm */
typedef struct {
    u64 icb_; int txd_, rxd_; Dev *tp_;
    int in_reg_, max_in_, cmd_reg_, data_reg_, report_id_used_, failed_, rep_len_, odd_len_, odd_n_, odd_seen_;
    Fld fx_, fy_, fwheel_, fbtn_[3], fcount_, fpress_, fscan_, ft_mode_, ft_surface_, ft_button_, ft_blob_; int ft_bits_[256];        /* ft_: features, where they are, and how long each report is */
    int seen_ptp_, seen_screen_, xy_abs_, nslot_, ptp_id_, ptp_len_, multi_, pad_w_, pad_h_, glass_; Slot slot_[10];           /* glass: a touch screen */
    u64 clock_, clock_at_; int scan_, over_, own_, real_; Touch hand_[10], was_[10]; int nhand_, nwas_, small_, todo_, wrong_mode_, proven_, late_, blank_; u64 next_, lost_; int tries_; u32 set_[3];          /* lost: it went silent and is started again then. set: the bus as we want it. proven: its signal line announced a report */
} Drv;
static Drv drv[2], *D = &drv[0];                                     /* 0 the touchpad, 1 the touch screen */
#define icb (D->icb_)
#define txd (D->txd_)
#define rxd (D->rxd_)
#define tp (D->tp_)
#define in_reg (D->in_reg_)
#define max_in (D->max_in_)
#define cmd_reg (D->cmd_reg_)
#define data_reg (D->data_reg_)
#define report_id_used (D->report_id_used_)
#define failed (D->failed_)
#define rep_len (D->rep_len_)
#define odd_len (D->odd_len_)
#define odd_n (D->odd_n_)
#define odd_seen (D->odd_seen_)
#define fx (D->fx_)
#define fy (D->fy_)
#define fwheel (D->fwheel_)
#define fbtn (D->fbtn_)
#define fcount (D->fcount_)
#define fpress (D->fpress_)
#define ft_mode (D->ft_mode_)
#define ft_surface (D->ft_surface_)
#define ft_button (D->ft_button_)
#define ft_blob (D->ft_blob_)
#define ft_bits (D->ft_bits_)
#define seen_ptp (D->seen_ptp_)
#define seen_screen (D->seen_screen_)
#define xy_abs (D->xy_abs_)
#define nslot (D->nslot_)
#define ptp_id (D->ptp_id_)
#define ptp_len (D->ptp_len_)
#define multi (D->multi_)
#define pad_w (D->pad_w_)
#define pad_h (D->pad_h_)
#define glass (D->glass_)
#define slot (D->slot_)
#define hand (D->hand_)
#define nhand (D->nhand_)
#define todo (D->todo_)
#define wrong_mode (D->wrong_mode_)

/* ---------------------------------------------------------------- DesignWare I2C */
#if !defined TP_TEST && !defined TP_LIVE                                             /* tests/host/touchpad_test.c puts a pretend controller here */
static u32 mrd(u64 a) { return *(volatile u32 *)(uintptr_t)a; }
static void mwr(u64 a, u32 v) { *(volatile u32 *)(uintptr_t)a = v; }
#endif
static u32 rd(int o) { return mrd(icb + o); }
static void wr(int o, u32 v) { mwr(icb + o, v); }
enum { CON = 0x00, TAR = 0x04, DATA = 0x10, SS_HC = 0x14, SS_LC = 0x18, FS_HC = 0x1c, FS_LC = 0x20, INTR_MASK = 0x30, RAW = 0x34, RX_TL = 0x38, TX_TL = 0x3c,
       CLR_INTR = 0x40, CLR_TX_ABRT = 0x54, ENABLE = 0x6c, STATUS = 0x70, TXFLR = 0x74, RXFLR = 0x78, SDA_HOLD = 0x7c, ABRT_SRC = 0x80, EN_STATUS = 0x9c,
       PARAM1 = 0xf4, VERSION = 0xf8, TYPE = 0xfc };
static int i2c_enable(int on) { int i; wr(ENABLE, on); for (i = 0; i < 500; i++) { if ((int)(rd(EN_STATUS) & 1) == on) return 1; BS->Stall(25); } return 0; }
/* What the firmware had set up is remembered, to put it back when it gets the bus again */
static const u8 keep_regs[] = { CON, SS_HC, SS_LC, FS_HC, FS_LC, INTR_MASK, RX_TL, TX_TL, SDA_HOLD, TAR };
static struct { u64 base; u32 v[sizeof keep_regs], on; } kept[4]; static int nkept;
static u64 claimed[4]; static int nclaimed, nms;                                   /* the buses that are ours now; the firmware keeps the others */
static int is_claimed(u64 base) { int i; for (i = 0; i < nclaimed; i++) if (claimed[i] == base) return 1; return 0; }
static void claim(u64 base) { if (nms && !is_claimed(base) && nclaimed < 4) { claimed[nclaimed] = base; nclaimed++; sleep_ms(30); } }      /* what the firmware is reading right now may finish */
/* The signal lines: the firmware may have them raise an interrupt, whose handler expects the firmware's own driver to read
 * the device. Nobody would, so the interrupt is switched off for the lines that are used here (AMD: bits 11 and 12) */
static struct { u64 a; u32 v; Dev *d; } line_[6]; static int nline;
static void line_quiet(Dev *d) {
    u64 a = d->gpio_base + d->pin * 4; u32 v; int i; if (!d->have_gpio || nline == 6) return; for (i = 0; i < nline; i++) if (line_[i].a == a) { line_[i].d = d; return; }
    v = mrd(a); line_[nline].a = a; line_[nline].v = v; line_[nline++].d = d; tlog("GPIO %d: %08x%s\n", d->pin, v, v & 0x1800 ? ", its interrupt is switched off" : ""); if (v & 0x1800) mwr(a, v & ~0x1800u);
}
static Dev *volatile trying; static volatile int taken;                                                       /* the firmware got the bus back of the device that is being started: hands off */
static Dev *volatile raising;                                                     /* the device that is being started */
static int idle(void) { int i; for (i = 0; i < 400 && (rd(STATUS) & 0x20); i++) BS->Stall(25); return i < 400; }      /* a transfer that is under way may finish */
static void regs_keep(void) {
    int i, k; for (k = 0; k < nkept; k++) if (kept[k].base == icb) return; if (nkept == 4) return;
    idle(); kept[k].base = icb; kept[k].on = rd(ENABLE) & 1; for (i = 0; i < (int)sizeof keep_regs; i++) kept[k].v[i] = rd(keep_regs[i]); nkept++;
}
static void regs_back(u64 base) {
    int i, k; for (i = 0; i < nclaimed; i++) if (claimed[i] == base) claimed[i--] = claimed[--nclaimed];
    Drv *o = D; static Drv t; for (k = 0; k < nkept && kept[k].base != base; k++); if (k == nkept) return;
    D = &t; icb = base; idle(); i2c_enable(0); for (i = 0; i < (int)sizeof keep_regs; i++) wr(keep_regs[i], kept[k].v[i]); if (kept[k].on) i2c_enable(1); D = o; kept[k] = kept[--nkept];
}
/* AMD's chips can switch each I2C controller's power (AOAC, as coreboot does it): 5 is the first controller's number */
static int amd_power(u64 base) {
    int n = (int)((base - 0xFEDC2000) >> 12), i; volatile u8 *c = (volatile u8 *)(uintptr_t)(0xFED81E40 + (5 + n) * 2);
#ifdef TP_TEST
    return 0;
#else
    if (base < 0xFEDC2000 || base > 0xFEDC5000 || base & 0xfff) return 0;
    if (!mapped((u64)c)) return 0;
    tlog("I2C controller %d: power register %02x, state %02x: switching it on\n", n, c[0], c[1]);
    c[0] = (c[0] | 8) & ~3 | 1; for (i = 0; i < 200 && (c[1] & 3) != 3; i++) BS->Stall(100); BS->Stall(500); return (c[1] & 3) == 3;
#endif
}
int touch_hub_power(void) { if (hub_dev.ctl) power_on(hub_dev.ctl); return amd_power(hub_dev.i2c_base) || 1; }
static int i2c_init(Dev *d) {
    u32 t, p; int fast = d->speed >= 400000;
    icb = d->i2c_base; txd = rxd = 8;
    t = rd(TYPE);
    if (t != 0x44570140 && d->ctl) { tlog("I2C controller does not answer (%08x): switching it on (_PS0)\n", t); power_on(d->ctl); t = rd(TYPE); if (t != 0x44570140 && amd_power(d->i2c_base)) t = rd(TYPE); }
    if (t != 0x44570140) { tlog("I2C controller at %x does not look like a DesignWare one (type %08x)\n", (unsigned)d->i2c_base, t); return 0; }
    p = rd(PARAM1); if (p && p != 0xffffffff) { txd = (p >> 16 & 0xff) + 1; rxd = (p >> 8 & 0xff) + 1; }
    claim(icb); if (taken) return 0;                              /* the firmware insisted while we waited: its settings stay as they are */
    regs_keep(); raising = d; line_quiet(d);
    if (!i2c_enable(0)) { tlog("I2C controller does not switch off\n"); return 0; }
    { int k, h, l; for (k = 0; k < nkept && kept[k].base != icb; k++);                  /* the firmware talked to this very device: its timing is known to work */
      if (!fs_hc && k < nkept && (kept[k].v[0] >> 1 & 3) == 2 && (h = kept[k].v[3]) >= 20 && h <= 500 && (l = kept[k].v[4]) >= 40 && l <= 700) { tlog("timing as the firmware had it: %d/%d\n", h, l); wr(FS_HC, h); wr(FS_LC, l); fast |= 2; } }
    if (!fs_hc && !(fast & 2)) { fs_hc = 132; fs_lc = 239; }                     /* 150 MHz clock (as Linux uses for AMDI0010), 400 kHz or a bit under */
    if (!ss_hc) { ss_hc = 642; ss_lc = 749; }                     /* 100 kHz */
    wr(SS_HC, ss_hc); wr(SS_LC, ss_lc); if (!(fast & 2)) { wr(FS_HC, fs_hc); wr(FS_LC, fs_lc); } fast &= 1;
    if (sda_hold) wr(SDA_HOLD, sda_hold); else if (!(rd(SDA_HOLD) & 0xffff)) wr(SDA_HOLD, 45);
    wr(CON, 1 | (fast ? 2 : 1) << 1 | 1 << 5 | 1 << 6);          /* master, speed, repeated start allowed, slave off */
    wr(INTR_MASK, 0); wr(RX_TL, 0); wr(TX_TL, 0); D->set_[0] = rd(CON); D->set_[1] = rd(FS_HC); D->set_[2] = rd(FS_LC);
    tlog("I2C controller version %08x, FIFOs %d/%d, %s mode\n", rd(VERSION), txd, rxd, fast ? "fast" : "standard");
    return 1;
}
static int aborted(void) { u32 src = rd(ABRT_SRC); (void)rd(CLR_TX_ABRT); i2c_enable(0); return src & 1 ? 0 : -(int)(src | 0x10000); }   /* 0: nobody at that address */
/* write wl bytes, then read rl bytes (repeated start); 1 when done, 0 when the device did not answer */
static int xfer_(int addr, const u8 *w, int wl, u8 *r, int rl) {
    int sent = 0, asked = 0, got = 0, total = wl + rl, i; u64 end = ticks_ms() + 60 + total / 7;      /* 100 kHz: about 11 bytes in a millisecond. A touch screen describes itself in a thousand and more */
    if (!i2c_enable(0)) return 0;
    if (D->set_[0] && (rd(CON) != D->set_[0] || rd(FS_HC) != D->set_[1] || rd(FS_LC) != D->set_[2] || rd(INTR_MASK))) { static int told; wr(CON, D->set_[0]); wr(FS_HC, D->set_[1]); wr(FS_LC, D->set_[2]); wr(INTR_MASK, 0); wr(RX_TL, 0); wr(TX_TL, 0); if (!in_irq && told++ < 3) tlog("somebody changed the settings of the bus at %x: put right\n", (unsigned)icb); }
    wr(TAR, addr); (void)rd(CLR_INTR); (void)rd(CLR_TX_ABRT);
    if (!i2c_enable(1)) return 0;
    while (got < rl || sent + asked < total) {
        if (rd(RAW) & 0x40) return aborted();
        while (sent + asked < total && (int)rd(TXFLR) < txd && (asked - got) < rxd - 1) {
            int i = sent + asked; u32 c;
            if (i < wl) { c = w[i]; if (i == wl - 1 && !rl) c |= 1 << 9; sent++; }
            else { c = 1 << 8; if (i == wl && wl) c |= 1 << 10; if (i == total - 1) c |= 1 << 9; asked++; }
            wr(DATA, c);
        }
        while (got < rl && rd(RXFLR)) r[got++] = rd(DATA) & 0xff;
        if (ticks_ms() > end) { tlog("I2C transfer timed out (%d/%d written, %d/%d read)\n", sent, wl, got, rl); i2c_enable(0); return 0; }
    }
    for (i = 0; i < 2000; i++) {                                  /* until sent: a write can still be refused at the end */
        if (rd(RAW) & 0x40) return aborted();
        if ((rd(STATUS) & 5) == 4) break;
        BS->Stall(5);
    }
    return 1;
}
/* firmware timer callbacks (some firmware drives the touchpad in its setup screens) must not use the controller meanwhile */
static u64 tpl_min(u64 want) { u64 t; if (in_irq) return 0; t = BS->RaiseTPL(31); BS->RestoreTPL(t > want ? t : want); return t; }          /* like RaiseTPL, but may be called from anywhere */
static void tpl_back(u64 t) { if (t) BS->RestoreTPL(t); }
static volatile int bus_busy;
static int xfer(int addr, const u8 *w, int wl, u8 *r, int rl) { u64 t; int x; if (taken) return 0; t = tpl_min(16); bus_busy++; x = xfer_(addr, w, wl, r, rl); bus_busy--; tpl_back(t); return x; }

/* ---------------------------------------------------------------- HID */
static int have, bad; static u8 rep[4096]; static int nrep; static u8 raw[16][26]; static int rawn;
static char what[80];

static int hid_cmd(int opcode, int arg) { u8 b[4] = { cmd_reg, cmd_reg >> 8, arg, opcode }; return xfer(tp->addr, b, 4, 0, 0); }
static int gpio_waiting(void) {
    u32 v;
    if (!tp->have_gpio) return 1;
    v = mrd(tp->gpio_base + tp->pin * 4);
    return ((v >> 16) & 1) == (tp->active_low ? 0 : 1);
}
/* The report descriptor. Two things in it matter: the mouse collection's buttons, X, Y and wheel, and the precision
 * touchpad collection: for every finger whether it touches, its number and its place. The features at the end switch
 * between the two (Microsoft's "Windows Precision Touchpad" description; Linux hid-multitouch does the same). */
typedef struct { int page, lmin, lmax, pmin, pmax, exp, unit, size, count, id; } Glob;
/* how large the pad is, in 1/100 mm; 0 when it does not say */
static int span(Glob *g) {
    double v; int e = g->exp & 15, lo = g->pmin, hi = g->pmax; if (e > 7) e -= 16;
    if (hi <= lo) return 0;
    v = (double)(hi - lo) * ((g->unit & 15) == 1 ? 1000 : (g->unit & 15) == 3 ? 2540 : 0);
    for (; e > 0; e--) v *= 10; for (; e < 0; e++) v /= 10;
    return v >= 2000 && v <= 60000 ? (int)v : 0;
}
static void parse_report_desc(const u8 *p, int n) {
    Glob g, st[4]; int ns = 0, usages[32], nu = 0, umin = -1, umax = -1, depth = 0, mouse_at = -1, pad_at = -1, finger_at = -1, i; static int offs[256];
    seen_ptp = seen_screen = xy_abs = report_id_used = nslot = pad_w = pad_h = glass = 0; memset(&g, 0, sizeof g);
    memset(offs, 0, sizeof offs); memset(ft_bits, 0, sizeof ft_bits); memset(&fx, 0, sizeof fx); memset(&fy, 0, sizeof fy); memset(&fwheel, 0, sizeof fwheel); memset(fbtn, 0, sizeof fbtn);
    memset(slot, 0, sizeof slot); memset(&fcount, 0, sizeof fcount); memset(&fpress, 0, sizeof fpress); memset(&D->fscan_, 0, sizeof D->fscan_); memset(&ft_mode, 0, sizeof fx); memset(&ft_surface, 0, sizeof fx); memset(&ft_button, 0, sizeof fx); memset(&ft_blob, 0, sizeof fx);
    for (i = 0; i < n; ) {
        int b = p[i], sz = b & 3, type = b >> 2 & 3, tag = b >> 4, k; u32 v = 0; int sv;
        if (b == 0xfe) { i += 3 + (i + 1 < n ? p[i + 1] : 0); continue; }
        if (sz == 3) sz = 4;
        for (k = 0; k < sz && i + 1 + k < n; k++) v |= (u32)p[i + 1 + k] << (8 * k);
        sv = sz == 1 ? (signed char)v : sz == 2 ? (short)v : (int)v;
        i += 1 + sz;
        if (type == 1) {
            if (tag == 0) g.page = v; else if (tag == 1) g.lmin = sv; else if (tag == 2) g.lmax = g.lmin < 0 ? sv : (int)v; else if (tag == 3) g.pmin = sv; else if (tag == 4) g.pmax = g.pmin < 0 ? sv : (int)v;
            else if (tag == 5) g.exp = v; else if (tag == 6) g.unit = v; else if (tag == 7) g.size = v; else if (tag == 8) { g.id = v & 0xff; report_id_used = 1; } else if (tag == 9) g.count = v;
            else if (tag == 10) { if (ns < 4) st[ns++] = g; } else if (tag == 11) { if (ns) g = st[--ns]; }
        } else if (type == 2) {
            u32 full = sz == 4 ? v : (u32)g.page << 16 | v;
            if (tag == 0) { if (nu < 32) usages[nu++] = (int)full; } else if (tag == 1) umin = (int)full; else if (tag == 2) umax = (int)full;
        } else if (type == 0) {
            if (tag == 10) {                                          /* collection */
                int u = nu ? usages[0] : 0;
                if (v == 1 && (u == 0x10002 || u == 0x10001) && mouse_at < 0 && !fx.size) mouse_at = depth;
                if (v == 1 && u == 0xd0005) { seen_ptp = 1; if (glass) nslot = glass = 0, memset(slot, 0, sizeof slot); if (!nslot) pad_at = depth; }
                if (v == 1 && u == 0xd0004) { seen_screen = 1; if (!nslot) pad_at = depth, glass = 1; }
                if (pad_at >= 0 && u == 0xd0022 && nslot < 10 && (!nslot || g.id == ptp_id)) { finger_at = depth; nslot++; ptp_id = g.id; }
                depth++;
            } else if (tag == 12) { depth--; if (depth == mouse_at) mouse_at = -2; if (depth == finger_at) finger_at = -1; if (depth == pad_at) pad_at = -1; }
            else if (tag == 8 || tag == 11) {                         /* input, feature */
                int j, *o = tag == 8 ? offs : ft_bits;
                if (g.count > 4096 || g.size > 4096) g.count = 0;
                for (j = 0; j < g.count; j++) {
                    int u = j < nu ? usages[j] : umin >= 0 && umin + j <= umax ? umin + j : nu ? usages[nu - 1] : 0;
                    Fld f; f.id = g.id; f.off = o[g.id] + j * g.size; f.size = g.size; f.sign = g.lmin < 0; f.lo = g.lmin; f.hi = g.lmax;
                    if (tag == 11) {
                        if (u == 0xd0052 && !ft_mode.size) ft_mode = f; else if (u == 0xd0057 && !ft_surface.size) ft_surface = f; else if (u == 0xd0058 && !ft_button.size) ft_button = f;
                        else if ((u32)u == 0xff0000c5 && !ft_blob.size) ft_blob = f;
                        continue;
                    }
                    if (v & 1) continue;                              /* padding */
                    if (mouse_at >= 0 && (v & 2)) {
                        if (u == 0x10030) { fx = f; xy_abs = !(v & 4); } else if (u == 0x10031) fy = f; else if (u == 0x10038) fwheel = f;
                        else if ((u >> 16) == 9 && (u & 0xffff) >= 1 && (u & 0xffff) <= 3) fbtn[(u & 0xffff) - 1] = f;
                    }
                    if (finger_at >= 0 && nslot) {
                        Slot *s = &slot[nslot - 1];
                        if (u == 0xd0042) s->tip = f; else if (u == 0xd0047) s->conf = f; else if (u == 0xd0051) s->id = f; else if (u == 0xd0048 && !s->w.size) s->w = f, s->wmm = span(&g); else if (u == 0xd0049 && !s->h.size) s->h = f, s->hmm = span(&g);
                        else if (u == 0x10030 && !s->x.size) { s->x = f; if (!pad_w) pad_w = span(&g); } else if (u == 0x10031 && !s->y.size) { s->y = f; if (!pad_h) pad_h = span(&g); }
                    } else if (pad_at >= 0 && nslot && g.id == ptp_id) { if (u == 0xd0054) fcount = f; else if (u == 0xd0056) D->fscan_ = f; else if (u == 0x90001) fpress = f; }
                }
                o[g.id] += g.size * g.count;
            }
            if (tag == 8 || tag == 9 || tag == 11 || tag == 10) { nu = 0; umin = umax = -1; }
        }
    }
    rep_len = (offs[fx.id] + 7) / 8 + (report_id_used ? 3 : 2);     /* how long its reports are, with the length (and number) in front */
    if (nslot && slot[0].x.size && slot[0].y.size && slot[0].tip.size && slot[0].x.hi > 0 && slot[0].y.hi > 0 && (ft_mode.size || glass)) {
        ptp_len = (offs[ptp_id] + 7) / 8 + (report_id_used ? 3 : 2);
        if (glass) { if (pad_w < 15000 || pad_w > 60000 || pad_h < 9000 || pad_h > 40000) pad_w = 28700, pad_h = sys.xres > 0 ? 28700 * sys.yres / sys.xres : 17900; }
        else if (pad_w < 5500 || pad_w > 22000) pad_w = 10500, pad_h = 0;         /* not said, or no size a laptop's touchpad has */
        if (!pad_h) { pad_h = (int)((i64)pad_w * slot[0].y.hi / slot[0].x.hi); if (!glass && (pad_h < 3000 || pad_h > 15000)) pad_h = 6500; }
    } else nslot = glass = 0;
    snprintf(what, sizeof what, "%s%s", fx.size ? "mouse mode" : "no mouse collection", seen_ptp ? ", precision touchpad" : seen_screen ? ", touch screen" : "");
    if (fx.size) tlog("report %d: X %d bits at %d, Y %d bits at %d, buttons at %d %d %d%s\n", fx.id, fx.size, fx.off, fy.size, fy.off, fbtn[0].off, fbtn[1].off, fbtn[2].off, fwheel.size ? ", wheel" : "");
    if (nslot) tlog("report %d: %d finger(s) each, X to %d, Y to %d, %s %d x %d mm, %d bytes; mode switch in report %d\n", ptp_id, nslot, slot[0].x.hi, slot[0].y.hi, glass ? "screen" : "pad", pad_w / 100, pad_h / 100, ptp_len, ft_mode.id);
}
static int field(const u8 *r, int len, Fld *f) {
    int v = 0, i;
    if (!f->size || f->off + f->size > len * 8) return 0;
    for (i = 0; i < f->size; i++) if (r[(f->off + i) >> 3] >> ((f->off + i) & 7) & 1) v |= 1 << i;
    if (f->sign && f->size < 32 && (v >> (f->size - 1) & 1)) v -= 1 << f->size;
    return v;
}
/* ---- features ---- */
static int feature_get(int id, u8 *out, int n) {                    /* n bytes with length and number in front */
    u8 w[8]; int k = 0;
    w[k++] = cmd_reg; w[k++] = cmd_reg >> 8; w[k++] = 3 << 4 | (id < 15 ? id : 15); w[k++] = 2; if (id >= 15) w[k++] = id;
    w[k++] = data_reg; w[k++] = data_reg >> 8;
    return xfer(tp->addr, w, k, out, n);
}
static int feature_set(int id, const u8 *data, int n) {
    u8 w[48]; int k = 0, len = 2 + (id != 0) + n; if (n > 32) return 0;
    w[k++] = cmd_reg; w[k++] = cmd_reg >> 8; w[k++] = 3 << 4 | (id < 15 ? id : 15); w[k++] = 3; if (id >= 15) w[k++] = id;
    w[k++] = data_reg; w[k++] = data_reg >> 8; w[k++] = len; w[k++] = len >> 8; if (id) w[k++] = id;
    memcpy(w + k, data, n); return xfer(tp->addr, w, k + n, 0, 0);
}
static void bits_set(u8 *d, Fld *f, int v) { int i; for (i = 0; i < f->size; i++) if (v >> i & 1) d[(f->off + i) >> 3] |= 1 << ((f->off + i) & 7); }
/* 1: tell us about every finger, 0: pretend to be a mouse */
static int set_multi(int on) {
    Fld *fs[3]; int v[3], i, j, ok = 1; u8 d[32];
    if (!nslot) return 0;
    fs[0] = &ft_surface; v[0] = 1; fs[1] = &ft_button; v[1] = 1; fs[2] = &ft_mode; v[2] = on ? glass ? 2 : 3 : 0;
    for (i = 0; i < 3; i++) {
        int n = (ft_bits[fs[i]->id] + 7) / 8, seen = 0;
        if (!fs[i]->size || n > (int)sizeof d) { if (i == 2) ok = 0; continue; }
        for (j = 0; j < i; j++) if (fs[j]->size && fs[j]->id == fs[i]->id) seen = 1;
        if (seen) continue;                                         /* went along with the one before */
        memset(d, 0, sizeof d); for (j = 0; j < 3; j++) if (fs[j]->size && fs[j]->id == fs[i]->id) bits_set(d, fs[j], v[j]);
        if (feature_set(fs[i]->id, d, n) != 1) { tlog("feature report %d was refused\n", fs[i]->id); if (fs[i]->id == ft_mode.id) ok = 0; }
    }
    return ok;
}
static void start_multi(void) {
    static u8 big[300];
    multi = 0; if (!nslot || !gestures_wanted()) return;
    if (ft_blob.size && ft_bits[ft_blob.id] / 8 + 3 <= (int)sizeof big) feature_get(ft_blob.id, big, ft_bits[ft_blob.id] / 8 + 3);      /* some touchpads wait for this to be read once, as Windows does */
    if (set_multi(1)) { multi = 1; gesture_size(pad_w, pad_h); gesture_reset(); snprintf(what, sizeof what, "every finger (precision touchpad, %d x %d mm)", pad_w / 100, pad_h / 100); }
    tlog("finger mode: %s\n", multi ? "on" : "refused, staying in mouse mode");
}
/* a touch screen tells about every finger by itself; Linux asks all the same */
static int start_glass(void) {
    static u8 big[300]; multi = 1;
    if (ft_blob.size && ft_bits[ft_blob.id] / 8 + 3 <= (int)sizeof big) feature_get(ft_blob.id, big, ft_bits[ft_blob.id] / 8 + 3);
    if (ft_mode.size) { Fld a = ft_surface, b = ft_button; memset(&ft_surface, 0, sizeof a); memset(&ft_button, 0, sizeof b); set_multi(1); ft_surface = a; ft_button = b; }
    snprintf(what, sizeof what, "every finger (touch screen, %d x %d mm)", pad_w / 100, pad_h / 100);
    return 3;
}
/* 1 working, 0 not usable, 3 a touch screen that is working, 2 a touch screen with a mouse report: only used when no touchpad works */
static int bring_up(Dev *d, int screens_too) {
    u8 reg[2], desc[30], buf[8]; int len, rlen, i;
    tp = d;
    if (!i2c_init(d)) return 0;
    reg[0] = d->desc_reg; reg[1] = d->desc_reg >> 8;
    if (xfer(d->addr, reg, 2, desc, 30) != 1) {
        if (!d->node || d->off) { tlog("no answer from the device at I2C address %02x\n", d->addr); return 0; }
        tlog("no answer at I2C address %02x: switching it on (_PS0)\n", d->addr); power_on(d->node); sleep_ms(50);
        if (xfer(d->addr, reg, 2, desc, 30) != 1) { tlog("no answer from the device at I2C address %02x\n", d->addr); return 0; }
    }
    len = desc[0] | desc[1] << 8;
    if (len != 30 || desc[2] != 0 || desc[3] != 1) { tlog("odd HID descriptor (length %d, version %02x%02x)\n", len, desc[3], desc[2]); return 0; }
    rlen = desc[4] | desc[5] << 8; in_reg = desc[8] | desc[9] << 8; max_in = desc[10] | desc[11] << 8; cmd_reg = desc[16] | desc[17] << 8; data_reg = desc[18] | desc[19] << 8;
    tlog("HID device %04x:%04x, report descriptor %d bytes, input up to %d bytes\n", desc[20] | desc[21] << 8, desc[22] | desc[23] << 8, rlen, max_in);
    if (max_in < 4 || max_in > 256) max_in = 64;
    hid_cmd(8, 0);                                                  /* SET_POWER on */
    sleep_ms(2);
    /* RESET; the device answers with an empty report. The firmware must not see the signal line meanwhile: it would read until something comes, and nothing does. So the first moment belongs to us alone */
    { u64 t = tpl_min(16); hid_cmd(1, 0); for (i = 0; i < 30 && d->have_gpio && !gpio_waiting(); i++) BS->Stall(5000); if (d->have_gpio && i < 30) xfer(d->addr, 0, 0, buf, 2), i = -i; tpl_back(t); }
    if (!d->have_gpio) sleep_ms(100);
    if (i > 0) { for (; i < 100 && d->have_gpio && !gpio_waiting(); i++) sleep_ms(5); xfer(d->addr, 0, 0, buf, 2); } else i = -i;
    tlog("reset done after about %d ms (answer %02x %02x)\n", i * 5, buf[0], buf[1]);
    if (rlen > (int)sizeof rep) rlen = sizeof rep;
    reg[0] = desc[6]; reg[1] = desc[7];
    if (xfer(d->addr, reg, 2, rep, rlen) != 1) { tlog("could not read the report descriptor\n"); return 0; }
    nrep = rlen;
    { char h[200]; int o = 0; for (i = 0; i < rlen && i < 60; i++) o += snprintf(h + o, sizeof h - o, "%02x", rep[i]); tlog("report descriptor starts %s...\n", h); }
    parse_report_desc(rep, rlen);
    if (glass) { if (max_in < ptp_len && ptp_len <= 256) max_in = ptp_len; return start_glass(); }
    if (nslot && max_in < ptp_len && ptp_len <= 256) max_in = ptp_len;   /* some devices give a wrong maximum */
    if (!fx.size || !fy.size) {
        if (nslot && gestures_wanted()) { start_multi(); return multi; }
        tlog("no mouse-mode report found (%s); %s\n", what, seen_screen && !seen_ptp ? "a touch screen, not used" : nslot ? "it only works with mouse gestures on" : "and nothing else sildenOS can use"); return 0;
    }
    if (nslot && gestures_wanted()) { start_multi(); if (multi) return 1; }
    if (xy_abs) { tlog("its mouse report gives positions, not movement (%s): not used\n", what); return 0; }
    if (seen_screen && !seen_ptp && !screens_too) { tlog("a touch screen: looking for a touchpad first\n"); return 2; }
    return 1;
}

/* ---------------------------------------------------------------- public */
static int state, gstate;                                       /* 0 not tried, 1 working, 2 none or failed, 3 off; gstate: the touch screen */
static char why[120], gwhy[220];

/* "on", "off" or "trying": in /system/touchpad.cfg, or on a read-only start (a live USB stick) in the firmware's
 * settings memory, so that a start that hangs while starting the touchpad is noticed there too */
#ifndef TP_TEST
static EFI_GUID var_g = {0x5f1d3e2a,0x7b4c,0x4e91,{0x9a,0x3d,0x52,0x1c,0x8e,0x6f,0x40,0xb7}};
static u16 var_n[] = { 'S','i','l','d','e','n','T','o','u','c','h','p','a','d',0 };
static void mark_get(char *out, int n) {
    char *t = read_file("/system/touchpad.cfg", 0); u64 k = n - 1; out[0] = 0;
    if (t) { snprintf(out, n, "%s", t); free(t); return; }
    if (sys.readonly && !EFI_ERR(ST->RT->GetVariable(var_n, &var_g, 0, &k, out))) out[k] = 0;
}
static void mark_set(const char *v) {
    char b[64]; int n = snprintf(b, sizeof b, "touchpad=%s\n", v);
    if (!sys.readonly) { write_file("/system/touchpad.cfg", b, n); return; }
    ST->RT->SetVariable(var_n, &var_g, 7, strncmp(v, "on", 2) ? n : 0, b);     /* "on" removes it */
}
#endif
/* ---- the firmware's own driver, muted ----
 * Firmware with a mouse pointer in its setup drives the touchpad and the touch screen itself, and may refuse to stop. It
 * reaches the I2C controllers through a table with three functions (I2C master protocol, PI specification). These are
 * replaced while sildenOS has the bus: whatever the firmware reads is zeros, which means "nothing to report" in HID over
 * I2C (an error could make it reset the device again and again). The address it asks for tells which bus is which. The real functions go back when sildenOS does not get the device going, or lets go of it. */
static void tp_step(const char *s);
typedef struct Master { EFI_STATUS (*SetFreq)(struct Master *, u64 *); EFI_STATUS (*Reset)(struct Master *); EFI_STATUS (*Start)(struct Master *, u64 addr, void *req, EFI_EVENT ev, EFI_STATUS *st); void *caps; } Master;
static struct { Master *m, was; volatile int muted, addr, calls, copy; u64 base; EFI_HANDLE h; int stopped; } ms[8];
/* The firmware may read for as long as a device's signal line says "I have something", and it does so in a timer
 * callback, while sildenOS stands still. (1.6.4 only answered "nothing": it read forever, and the PC froze at the first
 * touch.) So when the firmware asks, the device is read there and then, into a queue; that makes the line quiet. */
static struct { u8 r[16][260]; volatile int h, t, got, bad; u64 again; } early[2];
static int in_use(int which, int k);
static u64 real_base(int k) { int i; if (ms[k].addr) for (i = 0; i < ndev; i++) if (devs[i].addr == ms[k].addr) return devs[i].i2c_base; return ms[k].base; }      /* 0: not known. The device that the firmware talks to tells; base is only known when the bus is named in the firmware's own path */
static int ours(int k) { u64 b = real_base(k); return b ? is_claimed(b) : nclaimed > 0; }      /* is this the firmware's table for a bus that is ours? In doubt it is */
static u8 hushed[260]; static int hushed_n;
static void hush(int k) {                                                           /* the device that is just being started: what it says is not needed */
    u64 t; int n; u8 *b = hushed; Dev *d = raising; if (!d || bus_busy || d->addr != ms[k].addr || D->tp_ != d) return;
    t = tpl_min(17); bus_busy++; for (n = 0; n < (d->have_gpio ? 8 : 1) && gpio_waiting(); n++) if (xfer_(d->addr, 0, 0, b, hushed_n = max_in > 2 && max_in < 260 ? max_in : 64) != 1) { hushed_n = 0; break; } bus_busy--; BS->RestoreTPL(t);
}
static int blank(const u8 *r);
static void pump(int i, int asked) {                                                 /* asked: by the firmware, which may know a signal line that we do not */
    Drv *o; u64 t; int n; u8 *b;
    if ((i ? gstate : state) != 1 || !drv[i].tp_ || (!drv[i].tp_->have_gpio && !asked) || bus_busy || drv[i].lost_ || (early[i].bad && (early[i].bad > 20 || ticks_ms() < early[i].again))) return;
    t = tpl_min(17); o = D; D = &drv[i]; bus_busy++;
    for (n = 0; n < (tp->have_gpio ? 8 : 1) && gpio_waiting(); n++) {
        if (((early[i].h + 1) & 15) == early[i].t) early[i].t = (early[i].t + 1) & 15;               /* full: the oldest goes */
        b = early[i].r[early[i].h]; if (xfer_(tp->addr, 0, 0, b, max_in) != 1) { early[i].bad++; early[i].again = ticks_ms() + 100; break; } early[i].bad = 0;
        if (!tp->have_gpio && blank(b)) break;                                       /* there was nothing */
        early[i].h = (early[i].h + 1) & 15; early[i].got++;
    }
    bus_busy--; D = o; tpl_back(t);
}
static int popped(int i, u8 *r) { u64 t; int ok = 0; if (early[i].h == early[i].t) return 0; t = BS->RaiseTPL(31); if (early[i].h != early[i].t) { memcpy(r, early[i].r[early[i].t], 260); early[i].t = (early[i].t + 1) & 15; ok = 1; } BS->RestoreTPL(t); return ok; }
static void lines_back(void) {                                                    /* interrupts of lines that are not used here (any more) */
    int i; for (i = 0; i < nline; i++) if (!(state == 1 && drv[0].tp_->i2c_base == line_[i].d->i2c_base) && !(gstate == 1 && drv[1].tp_->i2c_base == line_[i].d->i2c_base)) { if (line_[i].v & 0x1800) mwr(line_[i].a, line_[i].v); line_[i--] = line_[--nline]; }
}
/* Does the firmware go round in circles all the same? Then none of our own timers run that have the same priority as its
 * callback, and the pointer is never looked at. First it gets to see what the device said, then its bus back: a simple mouse, but no freeze. */
static volatile int beats[2], polls, evicted; static u64 polled_at;
static void beat(EFI_EVENT e, void *c) { ++*(volatile int *)c; }
static struct { int n, seen; u64 t; } storm[8][3];
static struct { u32 t; u8 k, addr, tpl, n, w[5]; u16 len; } asks_[12]; static volatile int nask;
static void ask_note(int k, u64 addr, u64 tpl, void *req) {
    struct { u64 n; struct { u32 flags, len; u8 *buf; } op[8]; } *q = req; int i = nask % 12, j; asks_[i].t = (u32)ticks_ms(); asks_[i].k = k; asks_[i].addr = addr; asks_[i].tpl = tpl; asks_[i].n = 0; asks_[i].len = 0;
    if (q && q->n && q->n < 9 && q->op[0].buf) { if (q->op[0].flags & 1) asks_[i].len = q->op[0].len; else { asks_[i].n = q->op[0].len > 5 ? 5 : q->op[0].len; for (j = 0; j < asks_[i].n; j++) asks_[i].w[j] = q->op[0].buf[j]; if (q->n > 1) asks_[i].len = q->op[1].len; } }
    nask++;
}
static volatile int stormy;                                                        /* a callback has asked without end for a while */
static int storming(int k, u64 tpl) {                                                                /* for how many ms */
    int w = tpl < 8 ? 0 : tpl < 16 ? 1 : 2, now = w ? beats[0] : polls;                              /* a callback at level 8 may go up to 16 for every question: then the beats of 16 go on, but not those of 8 (1.16 looked at the wrong ones) */
    if (now != storm[k][w].seen || !storm[k][w].n) { storm[k][w].seen = now; storm[k][w].n = 0; storm[k][w].t = ticks_ms(); }
    return ++storm[k][w].n > (w ? 2 : 20) ? (int)(ticks_ms() - storm[k][w].t) : 0;
}
static void unmute(int k);
static void evict(int k) {
    int i; Drv *o = D;
    for (i = 0; i < 2; i++) if ((i ? gstate : state) == 1 && in_use(i, k)) {
        D = &drv[i]; if (nslot && !glass) set_multi(0); if (i) gstate = 2; else state = 2; evicted |= 1 << i;
        strcpy(i ? gwhy : why, "works as a simple mouse: the firmware does not let go of it (see mouse log)"); early[i].h = early[i].t = 0; }
    D = o; if (trying && trying->addr == ms[k].addr) taken = 1; lines_back(); unmute(k);
}
static int served(int i, int k) { return (i ? gstate : state) == 1 && in_use(i, k) && !drv[i].lost_; }
static EFI_STATUS mute_freq(Master *m, u64 *hz) { int k; for (k = 0; k < nms; k++) if (ms[k].m == m && !ours(k)) return ms[k].was.SetFreq(m, hz); return 0; }
static EFI_STATUS mute_reset(Master *m) { int k; for (k = 0; k < nms; k++) if (ms[k].m == m && !ours(k)) return ms[k].was.Reset(m); return 0; }
static EFI_STATUS mute_start(Master *m, u64 addr, void *req, EFI_EVENT ev, EFI_STATUS *st) {
    int i, k, late, show = -1, given = 0; u64 t = BS->RaiseTPL(31); BS->RestoreTPL(t);
    for (k = 0; k < nms && ms[k].m != m; k++);
    if (k < nms) {
        tp_step("the firmware asks for something"); ms[k].addr = (int)(addr & 0x3ff); ms[k].calls++; ask_note(k, addr, t, req); if (!ours(k)) return ms[k].was.Start(m, addr, req, ev, st);
        hush(k); for (i = 0; i < 2; i++) if ((i ? gstate : state) == 1 && in_use(i, k)) { int g = early[i].got; pump(i, 1); if (early[i].got != g || (g && storm[k][t < 8 ? 0 : t < 16 ? 1 : 2].n > 20)) show = i; }
        late = storming(k, t);
        if (late > 100 && !served(0, k) && !served(1, k) && late < 600 || late > 200 && late < 400) { stormy = 1; if (st) *st = 1ull << 63 | 7; if (ev) ((EFI_STATUS (*)(EFI_EVENT))BS->SignalEvent)(ev); return 1ull << 63 | 7; }      /* not one of our devices, or one that is being started again: an error ends most loops */
        if (late > 200) { stormy = 1; evict(k); return m->Start(m, addr, req, ev, st); }
        if (late > 50) ms[k].copy = 1;                                                    /* this one reads until something comes */
        if (!ms[k].copy) show = -1; else if (trying && trying->addr == ms[k].addr && hushed_n) given = hushed_n;      /* what the device said while it was being started */
    }
    { struct { u64 n; struct { u32 flags, len; u8 *buf; } op[8]; } *q = req; u64 k; if (q) for (k = 0; k < q->n && k < 8; k++) if ((q->op[k].flags & 1) && q->op[k].buf && q->op[k].len <= 65536) { u8 *e; int l = q->op[k].len; memset(q->op[k].buf, 0, l); if (show >= 0) { e = early[show].r[(early[show].h - 1) & 15]; memcpy(q->op[k].buf, e, l > 260 ? 260 : l); } else if (given) memcpy(q->op[k].buf, hushed, l > given ? given : l); } }
    if (st) *st = 0; if (!ev) return 0;
    ((EFI_STATUS (*)(EFI_EVENT))BS->SignalEvent)(ev); return 0;                   /* started, and already over */
}
/* 100 times a second or more, at the hardware interrupts themselves, above everything the firmware does: when the pointer was not looked at for a while (a long job, or
 * the firmware waiting for the signal line without asking for anything), the reports are read here */
static int armed, firsttime; static u64 first_at;                                   /* firsttime: no version worked on this PC yet, so say what is being done */
static void box_asks(void) {
    int i, j; bb("step   %s; state %d %d, %d reports, lines %d %d, busy %d, firmware asked %d times:\n", where, state, gstate, have, state == 1 && drv[0].tp_->have_gpio ? (int)(mrd(drv[0].tp_->gpio_base + drv[0].tp_->pin * 4) >> 16 & 1) : -1, gstate == 1 && drv[1].tp_->have_gpio ? (int)(mrd(drv[1].tp_->gpio_base + drv[1].tp_->pin * 4) >> 16 & 1) : -1, bus_busy, nask);
    for (i = nask > 12 ? nask - 12 : 0; i < nask; i++) { bb("  %u bus %d device %02x level %d:", asks_[i % 12].t, asks_[i % 12].k, asks_[i % 12].addr, asks_[i % 12].tpl); for (j = 0; j < asks_[i % 12].n; j++) bb(" %02x", asks_[i % 12].w[j]); bb(" read %d%s", asks_[i % 12].len, i & 1 ? "\n" : "    "); }
    bb("\n");
}
/* While the touchpad is being started: every step says what it is and how long it may take. The step is on the screen and in
 * the log file before it begins, so that after a freeze it is known where it was. One that takes too long is ended: from an
 * interrupt, as a program with an endless loop is (cpu.c). When a callback of the firmware goes round in circles, it first gets its bus back. */
static volatile int starting, ended, hogged, torn;                                 /* torn: a callback had to be ended by force. The firmware's timers may be out of order after that */ static volatile u64 step_at; static volatile int step_ms; static char step_[100];
static void phase(int ms, const char *f, ...) {
    va_list ap; char t[100]; va_start(ap, f); vsnprintf(t, sizeof t, f, ap); va_end(ap); if (!starting) return;
    step_ms = 60000; step_at = ticks_ms(); memcpy(step_, t, sizeof t); where = step_; tlog("step: %s\n", t); tlog_save();
    set_status(C_GW, "Starting the touchpad: %s", t); redraw(); step_at = ticks_ms(); step_ms = ms;
}
static void watch(u64 now, u64 rip, u64 rsp) {
    static int beat0, st, part; static u64 beat_at, for_, st_at; int k, hog;
    if (for_ != step_at) { for_ = step_at; st = 0; beat_at = now; } if (beats[0] != beat0) { beat0 = beats[0]; beat_at = now; }
    hog = now - beat_at > 1500; if (!hog && now - step_at < (u64)step_ms) { st = 0; return; }
    if (!st) { st = 1; st_at = now; part = 0; blackbox_begin(); bb("BLACK BOX  sildenOS %s: starting the touchpad stopped at \"%s\", %s\n", OS_VERSION, step_, hog ? "in a callback of the firmware" : "in the main program"); blackbox_where(rip, rsp); box_asks(); blackbox_seen = 1;
        if (hog && nask && now - asks_[(nask - 1) % 12].t < 500 && ms[k = asks_[(nask - 1) % 12].k].muted) { evict(k); part = 1; return; } }      /* first only the bus that it asks for: the other device may be fine */
    if (hog && part < 2) { if (part && now - st_at < 800) return; for (k = 0; k < nms; k++) if (ms[k].muted) evict(k); part = 2; hogged = 1; return; }
    if (hog && now - st_at < 2500) return;
    if (hog) { bb("later:\n"); blackbox_where(rip, rsp); torn = 1; }
    ended++; step_at = now; for_ = now; st = 0; beat_at = now + 1000; kill_force = 1; kill_req = 1;
}
static void lookout(void) {
    static int seen, beat0, stage, ask0, high0; static u32 irq0; static u64 beat_at; u64 now = ticks_ms(), rip = irq_rip, rsp = irq_rsp; int k, hog, dead;
    if (starting) { watch(now, rip, rsp); return; }
    if (state != 1 && gstate != 1 && !stage) return;
    if (polls != seen) { seen = polls; polled_at = now; } if (beats[0] != beat0 || !beat_at) { beat0 = beats[0]; beat_at = now; ask0 = nask; irq0 = irq_n; high0 = beats[1]; }
    if (now - polled_at > 15) { pump(0, 0); pump(1, 0); }
    hog = now - beat_at > 1500 && (armed || nask != ask0); dead = armed && first_at && now - first_at < 10000 && now - polled_at > 1500;       /* a callback that never ends; or the main program stands still just after the first touch */
    if (!hog && !dead) { stage = 0; return; }
    if (!stage) { stage = 1; blackbox_begin(); bb("BLACK BOX  sildenOS %s: %s at %u ms\n", OS_VERSION, hog ? beats[1] != high0 ? "a callback at level 8 does not end" : "a callback at level 16 does not end" : "the main program does not go on", (u32)now); { char t[60]; code_name(irq_handler, t, sizeof t); bb("       %u interrupts in %u ms, the last one for %s\n", irq_n - irq0, (u32)(now - beat_at), t); } blackbox_where(rip, rsp); box_asks(); blackbox_seen = 1; if (hog) for (k = 0; k < nms; k++) if (ms[k].muted) evict(k); }
    else if (now - (hog ? beat_at : polled_at) > 1500 + stage * 1500 && stage < 4) { stage++; bb("later:\n"); blackbox_where(rip, rsp); if (stage == 3) bb("Please take a photo of this, then hold the power button.\n"); if (stage >= 3) blackbox_show(); }
}
static void tp_step(const char *s) { static const char *was; char t[160]; if (starting) return; where = s; if (!armed || !firsttime || have > 40 || s == was) return; was = s; snprintf(t, sizeof t, " first touch: %-60s (this line goes away)", s); raw_text(0, t); }
static EFI_EVENT watch_[2];
static void timers(void) {
    EFI_EVENT *e = watch_; if (e[0]) return;
    BS->CreateEvent(0x80000200, 8, beat, (void *)&beats[0], &e[0]); BS->SetTimer(e[0], 1, 50000); BS->CreateEvent(0x80000200, 16, beat, (void *)&beats[1], &e[1]); BS->SetTimer(e[1], 1, 50000);
    irq_lookout = lookout;
}
static void timers_off(void) { int i; if (!watch_[0]) return; irq_lookout = 0; for (i = 0; i < 2; i++) BS->SetTimer(watch_[i], 0, 0), BS->CloseEvent(watch_[i]), watch_[i] = 0; }      /* nothing to watch over */
static int mute(int k) { Master *m = ms[k].m; u64 t = BS->RaiseTPL(31); m->SetFreq = mute_freq; m->Reset = mute_reset; m->Start = mute_start; ms[k].muted = m->Start == mute_start; BS->RestoreTPL(t); return ms[k].muted; }
static int mute_all(void *arg) {
    EFI_GUID g = {0xcd72881f,0x45b5,0x4feb,{0x98,0xc8,0x31,0x3d,0xa8,0x11,0x74,0x62}}; u64 n = 0, i, t; int k; EFI_HANDLE *h; Master *m;
    for (k = 0; k < nms; k++) if (ms[k].muted) return nms; nms = 0; blackbox_init(); timers();
    if (EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) return 0;
    for (i = 0; i < n && nms < 8; i++) {
        if (EFI_ERR(BS->HandleProtocol(h[i], &g, (void **)&m)) || !m || !m->Start) continue;
        for (k = 0; k < nms && ms[k].m != m; k++); if (k < nms) continue;
        ms[k].m = m; ms[k].was = *m; ms[k].addr = ms[k].calls = ms[k].copy = 0; ms[k].base = 0; ms[k].h = h[i]; ms[k].stopped = 0; nms = k + 1;
        if (!mute(k)) nms--;
    }
    BS->FreePool(h); return nms;
}
static int busy_base(u64 b) { return (state == 1 && drv[0].tp_->i2c_base == b) || (gstate == 1 && drv[1].tp_->i2c_base == b); }
static void unmute(int k) {
    u64 t; if (!ms[k].muted) return;
    { u64 b = real_base(k); int i; if (b) { if (!busy_base(b)) regs_back(b); } else for (i = nkept - 1; i >= 0; i--) if (!busy_base(kept[i].base)) regs_back(kept[i].base); }                  /* not known which one: all that are free */
    t = tpl_min(31); ms[k].m->SetFreq = ms[k].was.SetFreq; ms[k].m->Reset = ms[k].was.Reset; ms[k].m->Start = ms[k].was.Start; ms[k].muted = 0; tpl_back(t);
    tlog("firmware I2C bus %d (%x, device %02x): given back\n", k, (unsigned)real_base(k), ms[k].addr);
}
static int in_use(int which, int k) { Dev *d = drv[which].tp_; return d && (ms[k].addr ? ms[k].addr == d->addr : ms[k].base == d->i2c_base); }
/* The firmware gets back what this driver does not use, but only when it is certain which bus that is: the firmware has asked it for a
 * device that is on another bus than ours. (Up to 1.9 a guess was enough; when it was wrong, both used the touchpad's bus at once and the pad went silent.) */
static void mute_review(void) {
    int k; for (k = 0; k < nms; k++) { if (!ms[k].muted) continue; if (state != 1 && gstate != 1) { unmute(k); continue; }
        if (real_base(k) && !busy_base(real_base(k)) && !(state == 1 && in_use(0, k)) && !(gstate == 1 && in_use(1, k))) unmute(k); }
}
void pointer_rescan(int usb_only); static void reconnect(void);
#ifndef TP_TEST
/* Without that table: firmware with a mouse pointer in its setup drives the touchpad and the touch screen itself. Its drivers must let go
 * first, or both sides would read the same reports. What is stopped is remembered, to start it again if this driver
 * does not get the device going: then the pointer works as before. */
static struct { EFI_HANDLE h, parent; int kind; } held_[12]; static int nheld;            /* kind: 1 a touchpad (it is a mouse to the firmware), 2 a touch screen, 3 a bus */
static int fw_left;                                                              /* firmware pointers that could not be stopped */
static u8 *dev_path(EFI_HANDLE h) { EFI_GUID g = {0x09576e91,0x6d3f,0x11d2,{0x8e,0x39,0x00,0xa0,0xc9,0x69,0x72,0x3b}}; void *p; return EFI_ERR(BS->HandleProtocol(h, &g, &p)) ? 0 : p; }
int is_usb(EFI_HANDLE h) { u8 *p = dev_path(h); int i = 0; for (; p && p[0] != 0x7f && i < 40; i++, p += p[2] | p[3] << 8) { if (p[0] == 3 && (p[1] == 5 || p[1] == 15 || p[1] == 16)) return 1; if ((p[2] | p[3] << 8) < 4) break; } return 0; }
static EFI_HANDLE parent_of(EFI_HANDLE h) {                                        /* the device it hangs on: its path without the last part */
    EFI_GUID g = {0x09576e91,0x6d3f,0x11d2,{0x8e,0x39,0x00,0xa0,0xc9,0x69,0x72,0x3b}}; static u8 c[512]; u8 *p = dev_path(h); int n = 0, last = 0, l; void *q = c; EFI_HANDLE r = 0;
    if (!p) return 0; while (p[n] != 0x7f) { l = p[n + 2] | p[n + 3] << 8; if (l < 4 || n + l > 500) return 0; last = n; n += l; }
    if (!last) return 0; memcpy(c, p, last); c[last] = 0x7f; c[last + 1] = 0xff; c[last + 2] = 4; c[last + 3] = 0;
    return EFI_ERR(BS->LocateDevicePath(&g, (void *)&q, &r)) || *(u8 *)q != 0x7f ? 0 : r;                            /* only if the whole of it was found */
}
static void path_text(EFI_HANDLE h, char *o, int n) {
    u8 *p = dev_path(h); int k = 0, i = 0, l; o[0] = 0; if (!p) { snprintf(o, n, "no path"); return; }
    for (; p[0] != 0x7f && i < 12 && k < n - 30; i++, p += l) { l = p[2] | p[3] << 8; if (l < 4) break;
        if (p[0] == 2 && p[1] == 1) k += snprintf(o + k, n - k, "/acpi %x.%x", *(u32 *)(p + 4), *(u32 *)(p + 8)); else if (p[0] == 1 && p[1] == 1) k += snprintf(o + k, n - k, "/pci %x.%x", p[5], p[4]);
        else if (p[0] == 1 && p[1] == 4) k += snprintf(o + k, n - k, "/vendor %08x", *(u32 *)(p + 4)); else k += snprintf(o + k, n - k, "/%d:%d", p[0], p[1]); }
}
#define G_SPTR {0x31878c87,0x0b75,0x11d5,{0x9a,0x4f,0x00,0x90,0x27,0x3f,0xc1,0x4d}}
#define G_APTR {0x8d59d32b,0xc655,0x4ae9,{0x9b,0x15,0xf2,0x59,0x04,0x99,0x2a,0x43}}
static void free_pointers(void) {
    static EFI_GUID gs[2] = { G_SPTR, G_APTR }, text_in = {0x387477c1,0x69c7,0x11d2,{0x8e,0x39,0x00,0xa0,0xc9,0x69,0x72,0x3b}}; int k; u64 n, i; EFI_HANDLE *h; void *x; char t[160];
    fw_left = 0;
    for (k = 0; k < 2; k++) {
        if (EFI_ERR(BS->LocateHandleBuffer(2, &gs[k], 0, &n, &h))) continue;
        for (i = 0; i < n; i++) {
            EFI_STATUS r; EFI_HANDLE par; int gone; void *y; if (h[i] == ST->ConInH || !dev_path(h[i]) || is_usb(h[i])) continue;
            path_text(h[i], t, sizeof t);
            if (!EFI_ERR(BS->HandleProtocol(h[i], &text_in, &x))) { tlog("firmware %s at %s is a keyboard too: left alone\n", k ? "touch" : "mouse", t); fw_left++; continue; }
            par = parent_of(h[i]);
            r = BS->DisconnectController(h[i], 0, 0); gone = EFI_ERR(BS->HandleProtocol(h[i], &gs[k], &y));
            if (!gone && par) { r = BS->DisconnectController(par, 0, h[i]); gone = EFI_ERR(BS->HandleProtocol(h[i], &gs[k], &y)); }      /* made by a driver of its parent: only this child */
            {
              tlog("firmware %s at %s: %s (%x)\n", k ? "touch" : "mouse", t, gone ? "stopped" : "still there", (unsigned)r & 0xff);
              if (!gone) fw_left++; if (gone && nheld < 12) { held_[nheld].h = h[i]; held_[nheld].parent = par; held_[nheld++].kind = k + 1; } }
        }
        BS->FreePool(h);
    }
}
static void give_back(int pad, int screen) {                                     /* 1: this one works, the firmware does not get it */
    int i; for (i = 0; i < nheld; i++) { if ((held_[i].kind == 1 && pad) || (held_[i].kind == 2 && screen) || (held_[i].kind == 3 && (pad || screen))) continue;
        { EFI_STATUS r = BS->ConnectController(held_[i].h, 0, 0, 1); if (EFI_ERR(r) && held_[i].parent) r = BS->ConnectController(held_[i].parent, 0, 0, 1); tlog("firmware %s started again (%x)\n", held_[i].kind == 1 ? "mouse" : held_[i].kind == 2 ? "touch" : "I2C driver", (unsigned)r & 0xff); } }
}
#else
static int nheld, fw_left, gave_pad, gave_screen, gave; static void give_back(int pad, int screen) { gave++; gave_pad = pad; gave_screen = screen; } static void free_pointers(void) {} void pointer_rescan(int usb_only) {}
static char test_mark[32];
static void mark_get(char *out, int n) { char *t = read_file("/system/touchpad.cfg", 0); if (t) { snprintf(out, n, "%s", t); free(t); } else snprintf(out, n, "%s", test_mark); }
static void mark_set(const char *v) { char b[64]; snprintf(b, sizeof b, "touchpad=%s\n", v); if (!sys.readonly) write_note("/system/touchpad.cfg", b); else snprintf(test_mark, sizeof test_mark, "%s", strncmp(v, "on", 2) ? b : ""); }
#endif
static void mute_names(void) {                                                    /* the bus is often named in the device's path */
#ifndef TP_TEST
    int k, i, j, n; u8 *p; char t[160];
    for (k = 0; k < nms; k++) { path_text(ms[k].h, t, sizeof t); tlog("firmware I2C bus %d is %s\n", k, t); if (ms[k].base || !(p = dev_path(ms[k].h))) continue;
        for (n = 0; p[n] != 0x7f && n < 400; ) { i = p[n + 2] | p[n + 3] << 8; if (i < 4) break; for (j = 4; j + 4 <= i; j++) { int d; for (d = 0; d < ndev; d++) if (*(u32 *)(p + n + j) == (u32)devs[d].i2c_base) ms[k].base = devs[d].i2c_base; } n += i; } }
#endif
}
/* The firmware's touch drivers sit on top of these buses. Taking the bus away from a driver ends it, timers and all, so
 * that nobody but sildenOS reacts to a finger. Buses known to belong to something else are left alone. */
static int stop_fw(void *a) {
    int k, i; for (k = 0; k < nms; k++) { EFI_STATUS r; if (real_base(k)) { for (i = 0; i < ndev; i++) if (devs[i].i2c_base == real_base(k) && devs[i].addr != 5) break; if (i == ndev) continue; }
        r = BS->DisconnectController(ms[k].h, 0, 0); ms[k].stopped = !EFI_ERR(r); tlog("firmware I2C bus %d: its drivers %s (%x)\n", k, EFI_ERR(r) ? "stay" : "are stopped", (unsigned)r & 0xff); }
    pointer_rescan(0); return 1;
}
static int reconnect_(void *a) {
    int k, n = 0; for (k = 0; k < nms; k++) { EFI_STATUS r; if (!ms[k].stopped || ms[k].muted) continue; ms[k].stopped = 0; r = BS->ConnectController(ms[k].h, 0, 0, 1); n++; tlog("firmware I2C bus %d: its drivers started again (%x)\n", k, (unsigned)r & 0xff); }
    if (n) pointer_rescan(0); return 1;
}
static void reconnect(void) { int k; for (k = 0; k < nms; k++) if (ms[k].stopped && !ms[k].muted) { guarded(reconnect_, 0, "starting the firmware's touch drivers"); return; } }
/* One report with fingers. Pads that can hold fewer fingers in a report than there are on them send several: the first
 * one says how many there are, the others say 0. */
static int dropped;
/* The last half minute of fingers, for "mouse save": the file can be played back with "mouse play", here or on another PC. */
#ifndef TP_TEST
static struct { u32 t; u8 n, press, onscr, id[5]; const char *is; short x[5], y[5]; } *note; static u32 nnote;
static void tp_note(u64 t, int press) {
    int i, k; if (!note && !(note = calloc(4096, sizeof *note))) return; k = nnote++ & 4095; note[k].t = (u32)t; note[k].press = press; note[k].onscr = glass; note[k].is = glass ? "" : gesture_name(); note[k].n = nhand > 5 ? 5 : nhand;
    for (i = 0; i < note[k].n; i++) note[k].id[i] = hand[i].id, note[k].x[i] = hand[i].x, note[k].y[i] = hand[i].y;
}
int touchpad_save(const char *path) {
    u32 i, a = nnote > 4096 ? nnote - 4096 : 0, t0; int n = 0, k, ok; char *b; if (!nnote) return 0; b = malloc((nnote - a) * 110 + 100); t0 = note[a & 4095].t;
    for (i = a; i < nnote; i++) { n += sprintf(b + n, "%u %c", note[i & 4095].t - t0 + 500, note[i & 4095].onscr ? 's' : 'p'); for (k = 0; k < note[i & 4095].n; k++) n += sprintf(b + n, " %d,%d:%d", note[i & 4095].x[k], note[i & 4095].y[k], note[i & 4095].id[k]); n += sprintf(b + n, " %s%s\n", note[i & 4095].press ? "# pressed " : "# ", note[i & 4095].is); }
    ok = write_file(path, b, n); free(b); return ok ? (int)(nnote - a) : -1;
}
#else
static void tp_note(u64 t, int press) {}
#endif
/* When the fingers were there. Reports wait while the screen is being drawn and then come several at once; the pad's own
 * clock (in 1/10 ms, going round) says how far apart they really were. Without that the speed would be wrong. */
static u64 when(const u8 *d, int len) {
    u64 t = ticks_ms(); int s, k; if (D->fscan_.size < 8 || D->fscan_.size > 16) return t;
    s = field(d, len, &D->fscan_); k = (s - D->scan_) & ((1 << D->fscan_.size) - 1); D->scan_ = s;
    if (!D->clock_ || t - D->clock_at_ > 300 || !k) D->clock_ = t * 10 - 250; else D->clock_ += k;                 /* a little behind: the first ones may have waited too */
    /* does its clock run like ours? Compared over a second of touching; if not, ours is used from then on */
    if (t - D->clock_at_ > 300) D->own_ = D->real_ = 0; else { D->own_ += k; D->real_ += (int)(t - D->clock_at_) * 10; if (D->real_ > 10000) { int bad_ = D->own_ < D->real_ * 7 / 10 || D->own_ > D->real_ * 14 / 10; if (bad_ && ++D->over_ >= 2) { tlog("the clock of the %s runs differently (%d instead of %d): not used\n", glass ? "touch screen" : "touchpad", D->own_, D->real_); D->fscan_.size = 0; } if (!bad_) D->over_ = 0; D->own_ = D->real_ = 0; } }
    D->clock_at_ = t; if (D->clock_ > t * 10 || D->clock_ + 1500 < t * 10) D->clock_ = t * 10;      /* never ahead, and not far behind */
    return D->clock_ / 10;
}
static void ptp_report(const u8 *d, int len) {
    int n = field(d, len, &fcount), i, press = fpress.size ? field(d, len, &fpress) : 0;
    if (!fcount.size) n = nslot;
    if (n > 10) { bad++; return; }
    if (n || !todo) { memcpy(D->was_, hand, sizeof hand); D->nwas_ = nhand; nhand = 0; todo = n; }
    for (i = 0; i < nslot && todo > 0; i++) {
        Slot *s = &slot[i]; int x, y; if (!s->x.size || !s->tip.size) break;
        todo--;
        if (!field(d, len, &s->tip)) continue;
        int soft = s->conf.size && !field(d, len, &s->conf); if (soft && !glass) dropped++;
        if (soft && glass) {                                         /* the pad thinks this is a palm: not when it was a finger just now, such as a thumb that lies flat */
            int k, id = s->id.size ? field(d, len, &s->id) : i; for (k = 0; k < D->nwas_ && D->was_[k].id != id; k++); dropped++; if (k == D->nwas_ || D->nwas_ > 3) continue; }
        x = field(d, len, &s->x); y = field(d, len, &s->y); if (x < 0 || y < 0 || x > s->x.hi || y > s->y.hi) { bad++; continue; }
        hand[nhand].id = s->id.size ? field(d, len, &s->id) : i; hand[nhand].x = (int)((i64)x * pad_w / s->x.hi); hand[nhand].y = (int)((i64)y * pad_h / s->y.hi);
        /* larger than any finger: only believed from a pad that has shown that it measures */
        { int a = s->wmm && s->w.hi > 0 ? (int)((i64)field(d, len, &s->w) * s->wmm / s->w.hi) : 0, b = s->hmm && s->h.hi > 0 ? (int)((i64)field(d, len, &s->h) * s->hmm / s->h.hi) : 0; if (b > a) a = b; if (a > 200 && a < 1500) D->small_++; if (!glass && a >= 2200 && D->small_ > 100) soft = 1; }
        hand[nhand].palm = soft; nhand++;
    }
    if (todo > 0) return;
    todo = 0; have++; wrong_mode = 0; D->tries_ = 0; { u64 t = when(d, len); if (glass) screen_touch(t, hand, nhand, pad_w, pad_h); else gesture_frame(t, hand, nhand, press); tp_note(t, press); }
}
static Dev *later_; static u64 later_at; static int later_n;             /* a touch screen that the firmware insisted on: asked for again after a while, see once_more() */
static void touched(void), once_more(void);
/* nothing to say: no length, or a report without a number (the Wacom screen answers 04 00 ff ff ... then) */
static int blank(const u8 *r) { int n = r[0] | r[1] << 8; return n < 3 || n > max_in || (report_id_used && (r[2] == 0xff || !r[2])); }
static int spoke[2]; static u64 up_at;                                                 /* for the log that is kept: who has said something since the start */
static void poll_dev(void) {
    u8 r[260]; int n, i, guard, me = D == &drv[1], more = 0;                                    /* more: without a signal line, ask on until there is nothing left */
    if (!tp->have_gpio && early[me].h == early[me].t) { u64 t = ticks_ms(); if (glass && t < D->next_) return; D->next_ = t + (nhand ? 10 : 25); }     /* no line that says "something to read": ask now and then */
    else if (!D->proven_ && early[me].h == early[me].t && !gpio_waiting() && ticks_ms() >= D->next_) {                                                 /* is it the right line? Until it has announced something, look without it too */
        D->next_ = ticks_ms() + 30;
        if (xfer(tp->addr, 0, 0, r, max_in) == 1 && !blank(r) && ++D->late_ >= 5) { tp->have_gpio = 0; tlog("%s: reports come without a signal on GPIO %d: asking instead\n", glass ? "touch screen" : "touchpad", tp->pin); }
        return;
    }
    for (guard = 0; guard < 16 && (early[me].h != early[me].t || (guard < 8 && gpio_waiting()) || (more && guard < 5)); guard++) {
        int extra = more; more = 0;
        tp_step(me ? "reading the screen" : "reading the touchpad");
        if (!popped(me, r) && xfer(tp->addr, 0, 0, r, max_in) != 1) { if (extra) return; if (++failed > 25) { D->lost_ = ticks_ms() + (D->tries_ ? 3000 : 100); tlog("%s stopped answering\n", glass ? "touch screen" : "touchpad"); tlog_save(); } return; }
        failed = 0; n = r[0] | r[1] << 8;
        if (blank(r)) { if (!tp->have_gpio) return; if (++D->blank_ > 200) { tp->have_gpio = 0; tlog("%s: GPIO %d signals all the time: asking instead\n", glass ? "touch screen" : "touchpad", tp->pin); return; } continue; }
        if (!spoke[me]) { spoke[me] = 1; klog("touch: the first report from the %s, %d s after it was started\n", glass ? "touch screen" : "touchpad", (int)((ticks_ms() - up_at) / 1000)); }
        D->proven_ = 1; D->blank_ = 0; tp_step(me ? "using what the screen said" : "using what the touchpad said");
        if (armed && !first_at) first_at = ticks_ms();
        i = report_id_used ? 3 : 2;
        if (!glass) memcpy(raw[rawn++ & 15], r, 26);
        if (multi && (!report_id_used || r[2] == ptp_id)) { if (n < ptp_len) { bad++; if (!tp->have_gpio) return; continue; } ptp_report(r + i, n - i); more = !tp->have_gpio; continue; }
        if (glass) { if (!tp->have_gpio) return; continue; }        /* a pen, or the mouse a touch screen can pretend to be */
        if (multi && fx.size && r[2] == fx.id && (++wrong_mode == 3 || wrong_mode % 40 == 0) && wrong_mode <= 400) { tlog("still in mouse mode: asking for the fingers again\n"); set_multi(1); }
        if (report_id_used && r[2] != fx.id) continue;
        if (n != rep_len && n != odd_len) {                          /* damaged on the way? unless this length keeps coming */
            if (n == odd_seen && n > rep_len) { if (++odd_n >= 8) odd_len = n; } else odd_seen = n, odd_n = 1;
            bad++; if (!tp->have_gpio) return; continue;
        }
        { const u8 *d = r + i; int len = n - i, b = 0, k;
          for (k = 0; k < 3; k++) if (fbtn[k].size && field(d, len, &fbtn[k])) b |= 1 << k;
          { int x = field(d, len, &fx), y = field(d, len, &fy);        /* outside what the touchpad says it can report: "no value" (HID 1.11, 6.2.2.5) */
            if (fx.hi > fx.lo && (x < fx.lo || x > fx.hi)) x = 0, bad++; if (fy.hi > fy.lo && (y < fy.lo || y > fy.hi)) y = 0, bad++;
            touchpad_input(x, y, fwheel.size ? field(d, len, &fwheel) : 0, b); } have++; }
        if (!tp->have_gpio) return;
    }
}
/* It went silent: from the beginning again, as after switching on. Ten times without a report in between, then it is given up */
static int revive_(void *a) { int i = (int)(u64)a, t, k; Dev *d; D = &drv[i]; d = tp; t = D->tries_; memset(D, 0, sizeof *D); tp = d; D->tries_ = t; early[i].h = early[i].t = early[i].bad = 0; k = bring_up(d, 0); raising = 0; return k; }
static void revive(int i) {
    int k, t = ++drv[i].tries_; Dev *d = drv[i].tp_; k = t > 10 ? 0 : guarded(revive_, (void *)(u64)i, "starting the touchpad again"); D = &drv[i]; tp = d; D->tries_ = t; raising = 0; lai_deadline = 0;
    if (k == (i ? 3 : 1)) { tlog("%s works again\n", i ? "touch screen" : "touchpad"); D->lost_ = 0; } else if (t > 10) { if (i) gstate = 2, strcpy(gwhy, "stopped answering"); else state = 2, strcpy(why, "stopped answering (mouse touchpad on tries again)"); } else D->lost_ = ticks_ms() + 3000;
    tlog_save(); D = &drv[0];
}
void touchpad_poll(void) {
    polls++; { int i; for (i = 0; i < 2; i++) if ((i ? gstate : state) == 1 && drv[i].lost_ && ticks_ms() >= drv[i].lost_) revive(i); }
    if (blackbox_seen && blackbox_text()[0]) { blackbox_seen = 0; tlog("%s", blackbox_text()); tlog("and then it went on\n"); tlog_save(); invalidate(); redraw(); }
    if (evicted) { tlog("the firmware kept asking without end: %s goes back to it\n", evicted == 1 ? "the touchpad" : evicted == 2 ? "the touch screen" : "everything"); evicted = 0; reconnect(); tlog_save(); }
    { static u64 told; if (up_at && told != up_at && ticks_ms() - up_at > 60000) { int i; told = up_at; for (i = 0; i < 2; i++) if ((i ? gstate : state) == 1 && !spoke[i]) klog("touch: nothing from the %s for a minute: signal line %d, bus busy %d, lost %d, tries %d, nothing to say %d times\n", i ? "touch screen" : "touchpad", drv[i].tp_->have_gpio ? (int)(mrd(drv[i].tp_->gpio_base + drv[i].tp_->pin * 4) >> 16 & 1) : -1, bus_busy, drv[i].lost_ != 0, drv[i].tries_, drv[i].blank_); } }
    if (later_ && state != 3 && up_at) once_more();
    touched();
    if (state == 1 && !drv[0].lost_) { D = &drv[0]; if (multi) gesture_tick(ticks_ms()); poll_dev(); }
    if (gstate == 1 && !drv[1].lost_) { D = &drv[1]; poll_dev(); }
    D = &drv[0];
    { static u64 next; if (nms && ticks_ms() >= next) { next = ticks_ms() + 1000; mute_review(); reconnect(); } }
}
int touchpad_polled(void) { return state == 1 || gstate == 1; }
/* A start that went well proves nothing until fingers were on the pad with the firmware looking on. Until then, once for
 * every version, the note on disk says "untouched"; if the PC is switched off hard, the next start leaves the touchpad to the firmware. */
static void touched(void) {
    if (!armed || (!have && !(gstate == 1 && drv[1].proven_))) return;
    if (!first_at) first_at = ticks_ms(); if (where[0]) tp_step("back in the main program"); if (ticks_ms() - first_at > 3000) { armed = 0; mark_set("on " OS_VERSION); invalidate(); redraw(); }
}
void touchpad_bye(void) { if (armed) { armed = 0; mark_set("on"); } }                         /* switched off properly without a touch */
static int try_up(Dev *d, int pass) {                              /* the firmware may insist on having this device: then it keeps it, and the others go on. A second try when there was only a hiccup */
    int r, n; Drv *o = D; for (n = 0; ; n++) { taken = 0; trying = d; r = bring_up(d, pass); trying = 0; if (!taken && (r || !stormy || n)) break; if (taken) { taken = 0; 
            for (r = nask > 12 ? nask - 12 : 0; r < nask; r++) { int j; tlog("  %u bus %d device %02x level %d:", asks_[r % 12].t, asks_[r % 12].k, asks_[r % 12].addr, asks_[r % 12].tpl); for (j = 0; j < asks_[r % 12].n; j++) tlog(" %02x", asks_[r % 12].w[j]); tlog(" read %d\n", asks_[r % 12].len); }
            tlog("the firmware kept asking for device %02x while it was started, and keeps it for now\n", d->addr); later_ = d; return 0; }
        tlog("the firmware came in between: once more\n"); stormy = 0; raising = 0; memset(o, 0, sizeof *o); D = o; sleep_ms(50); } stormy = 0; return r;
}
static int start_devs(void *a) {                                  /* one touchpad and one touch screen; a touch screen that only acts as a mouse counts as a touchpad if there is no other */
    int later[MAXDEV] = { 0 }, pass, r, i, k;
    for (pass = 0; pass < 2; pass++)
        for (i = 0; i < ndev; i++) {
            if ((state == 1 && gstate == 1) || devs[i].off || (pass && (!later[i] || state == 1))) continue;
            D = state == 1 ? &drv[1] : &drv[0]; memset(D, 0, sizeof *D); phase(6000, "device %02x (%s)", devs[i].addr, devs[i].hid);
            r = try_up(&devs[i], pass);
            if (r <= 0 && gstate != 1 && !gwhy[0]) { int e = tln, b; while (e > 0 && tl[e - 1] == '\n') e--; for (b = e; b > 0 && tl[b - 1] != '\n'; b--); snprintf(gwhy, sizeof gwhy, "%s (%s) did not start: %.*s", devs[i].hid, devs[i].path, e - b > 70 ? 70 : e - b, tl + b); }      /* for "hardware" */
            if (r == 2) later[i] = 1;
            else if (r == 1 && state != 1) { state = 1; snprintf(why, sizeof why, "%s (%s), %s", devs[i].hid, devs[i].path, what); tlog("working: %s\n", why); }
            else if (r == 3 && gstate != 1) { if (D != &drv[1]) { drv[1] = *D; memset(D, 0, sizeof *D); } gstate = 1; snprintf(gwhy, sizeof gwhy, "%s (%s), %s", devs[i].hid, devs[i].path, what); tlog("working: %s\n", gwhy); }
        }
    raising = 0;
    /* those that ACPI calls switched off: whether a device is there is for the device to say */
    for (i = 0; i < ndev && (state != 1 || gstate != 1); i++) {
        if (!devs[i].off) continue;
        for (k = 0; k < i; k++) if (devs[k].i2c_base == devs[i].i2c_base && devs[k].addr == devs[i].addr && devs[k].desc_reg == devs[i].desc_reg) break;
        if (k < i) continue;                                         /* the same place was asked before */
        if ((state == 1 && drv[0].tp_->i2c_base == devs[i].i2c_base && drv[0].tp_->addr == devs[i].addr) || (gstate == 1 && drv[1].tp_->i2c_base == devs[i].i2c_base && drv[1].tp_->addr == devs[i].addr)) continue;
        tlog("asking %s (%s) all the same\n", devs[i].path, devs[i].hid);
        D = state == 1 ? &drv[1] : &drv[0]; memset(D, 0, sizeof *D); phase(6000, "device %02x (%s, off)", devs[i].addr, devs[i].hid); r = try_up(&devs[i], 0);
        if (r == 1 && state != 1) { state = 1; snprintf(why, sizeof why, "%s (%s), %s", devs[i].hid, devs[i].path, what); tlog("working: %s\n", why); }
        else if (r == 3 && gstate != 1) { if (D != &drv[1]) { drv[1] = *D; memset(D, 0, sizeof *D); } gstate = 1; snprintf(gwhy, sizeof gwhy, "%s (%s), %s", devs[i].hid, devs[i].path, what); tlog("working: %s\n", gwhy); }
    }
    /* still no touchpad: the places where most of them are, on the buses that were mentioned */
    if (state != 1 && ndev < MAXDEV) {
        static const int at[3][2] = { { 0x2c, 0x20 }, { 0x2c, 1 }, { 0x15, 1 } }; int n = ndev;
        for (i = 0; i < n && state != 1; i++) {
            for (k = 0; k < i; k++) if (devs[k].i2c_base == devs[i].i2c_base) break; if (k < i) continue;
            for (pass = 0; pass < 3 && state != 1; pass++) {
                Dev *d = &devs[n]; int j; for (j = 0; j < n; j++) if (devs[j].i2c_base == devs[i].i2c_base && devs[j].addr == at[pass][0] && devs[j].desc_reg == at[pass][1]) break; if (j < n) continue;
                if (gstate == 1 && drv[1].tp_->i2c_base == devs[i].i2c_base && drv[1].tp_->addr == at[pass][0]) continue;
                *d = devs[i]; d->addr = at[pass][0]; d->desc_reg = at[pass][1]; d->have_gpio = 0; d->off = 1; strcpy(d->hid, "guessed"); tlog("trying address %02x, register %d on %s\n", d->addr, d->desc_reg, d->i2c_path);
                D = &drv[0]; memset(D, 0, sizeof *D); phase(6000, "address %02x", d->addr);
                if (try_up(d, 0) == 1) { ndev = n + 1; state = 1; snprintf(why, sizeof why, "at address %02x on %s, %s", d->addr, d->i2c_path, what); tlog("working: %s\n", why); }
            }
        }
    }
    raising = 0; D = &drv[0]; return 0;
}
/* The firmware was busy with the touch screen when it was to be started. That passes: it is asked for again, less and less often */
static int once_more_(void *a) {
    int k, r; Dev *d = a; for (k = 0; k < nms; k++) if (!ms[k].muted && ms[k].addr == d->addr) { ms[k].calls = ms[k].copy = 0; mute(k); }
    D = &drv[1]; memset(D, 0, sizeof *D); early[1].h = early[1].t = early[1].bad = 0; phase(3000, "the touch screen, once more"); r = try_up(d, 0);
    if (r == 3) { gstate = 1; spoke[1] = 0; snprintf(gwhy, sizeof gwhy, "%s (%s), %s", d->hid, d->path, what); tlog("working: %s\n", gwhy); }
    else if (r == 1 && state != 1) { drv[0] = drv[1]; memset(&drv[1], 0, sizeof drv[1]); early[0].h = early[0].t = early[0].bad = 0; state = 1; spoke[0] = 0; snprintf(why, sizeof why, "%s (%s), %s", d->hid, d->path, what); tlog("working: %s\n", why); } else r = 0; return r;
}
static int stopped_(const char *what);
static void once_more(void) {
    static const u8 wait_[] = { 4, 8, 15, 30, 60, 120 }; char old[160]; int oc = sys.status_col, r, d_; if (later_n >= (int)sizeof wait_) { later_ = 0; return; } if (!later_at) { later_at = ticks_ms() + wait_[later_n] * 1000; return; } if (ticks_ms() < later_at) return;
    { Dev *d = later_; d_ = d->addr; later_ = 0; later_at = 0; later_n++; snprintf(old, sizeof old, "%s", sys.status); ended = hogged = 0; starting = 1; r = guarded(once_more_, d, "starting the touch screen"); starting = 0; stopped_("the touch screen"); raising = trying = 0; ended = hogged = 0; lai_deadline = 0; D = &drv[0];
      if (r <= 0) { lines_back(); mute_review(); reconnect(); if (r < 0) later_ = 0; } else pointer_rescan(fw_left); }
    set_status(oc, "%s", old); klog("touch: device %02x, try %d: %s\n", d_, later_n + 1, r > 0 ? "started" : "the firmware still has it"); tlog_save(); redraw();
}
static int free_pointers_(void *a) { free_pointers(); return 1; }
static int give_back_(void *a) { int w = (int)(u64)a; give_back(w & 1, w >> 1); return 1; }
static int stopped_(const char *what) { trying = 0; if (!ended && !hogged) return 0; if (hogged) ended = 1; lai_deadline = 0; bus_busy = 0; raising = 0; tlog("%s did not end: stopped\n", what); return 1; }
static int start_all(void *a) {
    int i, k, n;
    phase(20000, "reading the ACPI tables");
    if (!acpi_namespace()) { strcpy(why, "the ACPI tables are not available"); tlog("%s\n", why); return 0; }
    seen_n = seen_bad = nheld = 0; phase(6000, "telling ACPI that a modern system runs"); guarded(tell_os, 0, "OSTP"); lai_deadline = 0; if (stopped_("telling ACPI")) return 0;
    phase(30000, "looking for touch devices"); i = guarded(find, 0, "touchpad ACPI"); guard_quiet = 0; if (stopped_("the search")) return 0;
    if (i < 0 || !ndev) { lai_deadline = 0; if (!why[0]) strcpy(why, seen_bad ? "its ACPI code could not be run (see mouse log)" : seen_n ? "in the ACPI tables, but without a usable address (see mouse log)" : "no HID-over-I2C device in the ACPI tables"); tlog("%s\n", why); }
    if (!ndev) return 0;
    phase(5000, "watching the firmware's bus"); n = guarded(mute_all, 0, "taking over the touchpad"); if (stopped_("taking over the bus")) return 0;
    if (n > 0) { sleep_ms(100); mute_names(); for (k = 0; k < nms; k++) tlog("firmware I2C bus %d (%x): watched; it asked for device %02x, %d times in 0.1 s\n", k, (unsigned)ms[k].base, ms[k].addr, ms[k].calls);
        phase(4000, "stopping the firmware's touch drivers"); guarded(stop_fw, 0, "stopping the firmware's touch drivers"); if (stopped_("stopping the firmware's drivers")) { if (hogged) return 0; ended = 0; } }      /* it goes without that too: they only get zeros to read */
    else { phase(6000, "asking the firmware's mouse drivers to stop"); tlog("the firmware has no I2C table: asking its drivers to stop\n"); guarded(free_pointers_, 0, "taking over the touchpad"); if (stopped_("stopping the firmware's drivers")) { if (hogged) return 0; ended = 0; } pointer_rescan(0); }       /* what was stopped is no longer to be asked */
    phase(6000, "starting the devices"); if (guarded(start_devs, 0, "touchpad") < 0) { lai_deadline = 0; if (state != 1) state = 2; if (gstate != 1) gstate = 2; D = &drv[0]; if (state != 1) strcpy(why, "starting it crashed (see mouse log)"); }
    stopped_("starting the devices"); raising = 0;
    if (state != 1 && !why[0]) strcpy(why, gstate == 1 ? "only a touch screen found" : "found, but it did not start (see mouse log)");
    phase(6000, "giving back what is not used"); lines_back();
    if (nms) { mute_review(); reconnect(); }
    else { guarded(give_back_, (void *)(u64)((state == 1) | (gstate == 1) << 1), "giving back the touchpad"); pointer_rescan(fw_left && (state == 1 || gstate == 1)); }
    return 0;
}
void touchpad_start(void) {
    char t[64], old[160]; int k, again, oc = sys.status_col;
    if (state) return;
    state = gstate = 2; gwhy[0] = 0;
    mark_get(t, sizeof t);
    /* On unless the user switched it off. A start that did not end, or two in a row that ended at the power button before a touch, switch it off
     * for this version only. (Up to 1.9.1 one was enough and it stayed off; what is left of that, a plain "off", does not count any more.) */
    if (strstr(t, "off by you")) { strcpy(why, "switched off (mouse touchpad on)"); state = gstate = 3; return; }
    { int hung = strstr(t, "trying") != 0, twice = strstr(t, "untouched again") != 0; again = strstr(t, "untouched") != 0;
      if (hung || twice || (strstr(t, "off after") && strstr(t, " " OS_VERSION "."))) {
          if (hung || twice) mark_set("off after a hang, " OS_VERSION "."); strcpy(why, hung ? "switched off: the last start stopped while starting it (mouse touchpad on tries again)" : twice ? "switched off: twice the PC froze or was switched off before the first touch (mouse touchpad on tries again)" : "switched off by itself after a hang (mouse touchpad on tries again)");
          { char *l = read_file("/system/touchpad.log", 0); if (l && !tln) tln = snprintf(tl, sizeof tl, "%s", l); if (tln >= (int)sizeof tl) tln = sizeof tl - 1; free(l); }      /* how far it came, for "mouse log" */
          state = gstate = 3; klog("touchpad: %s\n", why); set_status(C_GW, "Touchpad and touch screen are left to the firmware, because the PC did not start properly with them. To try again: mouse touchpad on"); return; } }
    snprintf(old, sizeof old, "%s", sys.status);
    mark_set("trying"); tln = 0; tlog("sildenOS %s touchpad driver\n", OS_VERSION);
    blackbox_init(); timers(); ended = hogged = 0; starting = 1; step_ms = 60000; step_at = ticks_ms();
    if (guarded(start_all, 0, "starting the touchpad") == -1000) { lai_deadline = 0; bus_busy = 0; raising = 0; guard_quiet = 0; D = &drv[0]; if (state != 1) strcpy(why, "starting it did not work (see mouse log)"); }
    starting = 0; if (state != 1 && gstate != 1 && !nms) timers_off(); if (blackbox_seen) tlog("%s", blackbox_text());
    if (hogged) { state = gstate = 2; ended = 1; }
    if (ended && state != 1 && gstate != 1) { for (k = 0; k < nms; k++) unmute(k); lines_back(); strcpy(why, "switched off: starting it did not end, at \""); snprintf(why + strlen(why), sizeof why - strlen(why), "%s\"", step_); }
    armed = (state == 1 || gstate == 1) && !strstr(t, OS_VERSION) && !sys.readonly; first_at = 0; have = 0; firsttime = !strstr(t, "on 1.") && !strstr(t, "on 2.");
    mark_set(armed ? again ? "untouched again" : "untouched" : state == 1 || gstate == 1 ? "on " OS_VERSION : ended ? "off after a hang, " OS_VERSION "." : "on");
    tlog_save(); up_at = ticks_ms(); spoke[0] = spoke[1] = 0; klog("touch: touchpad %s, touch screen %s\n", state == 1 ? "started" : why[0] ? why : "not there", gstate == 1 ? "started" : gwhy[0] ? gwhy : "not there");
    if (torn) { set_status(C_GW, "The firmware hung while the touchpad was started. Restarting without the touchpad ..."); redraw(); sleep_ms(2500); reboot(0); }
    if (ended && state != 1) set_status(C_GW, "The touchpad did not start (mouse log says more); everything else works"); else set_status(oc, "%s", old); redraw();
}
const char *touchpad_status(void) { if (state != 1 && syn_status()) return syn_status(); return why[0] ? why : state ? "not found" : "not started yet"; }
/* mouse gestures on | off */
void touchpad_mode(int on) {
    if (state != 1 || !nslot || multi == on) return;
    if (on) start_multi(); else if (fx.size && !xy_abs && set_multi(0)) { multi = 0; gesture_reset(); snprintf(what, sizeof what, "mouse mode, precision touchpad"); }
    snprintf(why, sizeof why, "%s (%s), %s", tp->hid, tp->path, what);
}
int touchscreen_there(void) { return gstate == 1 || gwhy[0]; }
const char *touchscreen_status(void) { return gstate == 1 ? gwhy : gwhy[0] ? gwhy : 0; }
int touchpad_reports(void) { return have + syn_reports(); }
static int let_go(void *a) {                                          /* back to a mouse, as the firmware knows it, and the bus back to the firmware */
    int i; for (i = 0; i < 2; i++) if ((i ? gstate : state) == 1) { D = &drv[i]; if (nslot && !glass) set_multi(0); hid_cmd(1, 0); sleep_ms(100); xfer(tp->addr, 0, 0, raw[0], 26 < max_in ? 26 : max_in); }
    D = &drv[0]; state = gstate = 3; lines_back(); for (i = 0; i < nms; i++) unmute(i); reconnect(); return 1;
}
void touchpad_set(int on) { armed = 0; syn_set(on); mark_set(on ? "on" : "off by you"); if (!on) { guarded(let_go, 0, "giving back the touchpad"); state = gstate = 3; strcpy(why, "switched off (mouse touchpad on)"); } else if (state == 1) { drv[0].tries_ = 0; drv[0].lost_ = 1; } else { state = 0; why[0] = 0; ndev = 0; touchpad_start(); } }
int touchpad_wanted(void); int touchpad_there(void) { return state == 1 || syn_status() || !touchpad_wanted(); }
int touchpad_wanted(void) { char m[64]; mark_get(m, sizeof m); return !strstr(m, "off"); }
void touchpad_log(void) {
    int i, j, len = multi ? ptp_len : rep_len;
    if (tln) con_write(tl, tln); else printf("no touchpad log yet\n");
    for (i = 0; i < nms; i++) if (ms[i].muted) printf("firmware I2C bus %d: muted, asked for device %02x %d times\n", i, ms[i].addr, ms[i].calls);
    if (have || rawn) { printf("%d reports used, %d damaged or out of range; expected length %d. The last ones from the touchpad:\n", have, bad, len);
        for (i = rawn > 16 ? rawn - 16 : 0; i < rawn; i++) { for (j = 0; j < 26 && j < len + 2; j++) printf("%02x ", raw[i & 15][j]); printf("\n"); } }
}
