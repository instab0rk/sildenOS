/* How the laptop is folded, so that its picture turns by itself: upside down when it stands like a tent, and back again. Three parts of a laptop may know something about it:
 *   a sensor hub in the keyboard controller (hub.c), as in the Yoga 6: where down is, and the angle of the lid
 *   the sensor of the processor (AMD Sensor Fusion Hub, PCI 1022:15e4): where down is, from a small chip behind the screen. Written after Linux' amd-sfh-hid
 *   the hinge: Lenovo's firmware says 1 laptop, 2 tablet, 3 lying on its keyboard, 4 tent (ACPI "WMI" method 09B0EE6E-..., as Linux' lenovo-ymc asks it)
 * As an ordinary laptop the picture is always the usual way up. Folded further, the sensor decides; it also does when the hinge never says anything but laptop. Without one, the tent is upside down and lying on the keyboard is not.
 * Test: tests/vm/fold.py, with a pretended hinge and a pretended sensor chip */
#include "kernel.h"
#include <lai/core.h>
#include <lai/helpers/pm.h>
#ifndef FOLD_CHIP
#define FOLD_CHIP 0x15E41022
#endif
extern uint64_t lai_deadline; extern int screen_turned, screen_hold; void screen_turn(int on); int acpi_namespace(void); uint64_t laihost_timer(void);
uint32_t laihost_pci_readd(uint16_t seg, uint8_t b, uint8_t s, uint8_t f, uint16_t o);
typedef struct { void *a[9]; EFI_STATUS (*Map)(void *, int op, void *host, u64 *bytes, u64 *dev, void **mapping); EFI_STATUS (*Unmap)(void *, void *mapping); EFI_STATUS (*Allocate)(void *, int type, int memtype, u64 pages, void **host, u64 attr);
    EFI_STATUS (*Free)(void *, u64 pages, void *host); void *Flush; EFI_STATUS (*Where)(void *, u64 *seg, u64 *bus, u64 *dev, u64 *fn); EFI_STATUS (*Attributes)(void *, int op, u64 attr, u64 *result); } PciIo;
int fold_auto = 1; static char hinge_why[100] = "not looked yet", chip_why[100] = "not looked yet";

/* ---- the hinge. Asked on the thread for ACPI (acpi.c), about once a second ---- */
static lai_nsnode_t *hinge; static char method[8]; static volatile int mode; static int hinge_state, asked_bad, hinge_moved; static volatile int hinge_raw = -2;      /* hinge_state: 0 not looked, 1 there, 2 none */
static int hinge_find(void *a) {
    static const u8 guid[16] = { 0x6E,0xEE,0xB0,0x09, 0xFD,0xC3, 0x43,0x42, 0x8D,0xA1, 0x79,0x11,0xFF,0x80,0xBB,0x8C };
    struct lai_ns_iterator it = LAI_NS_ITERATOR_INITIALIZER; lai_nsnode_t *n, *w;
    while (!hinge && (n = lai_ns_iterate(&it))) {
        if (lai_ns_get_node_type(n) != LAI_NODETYPE_DEVICE || !(w = lai_resolve_path(n, "_WDG"))) continue;
        { LAI_CLEANUP_STATE lai_state_t s; lai_variable_t v = LAI_VAR_INITIALIZER; lai_init_state(&s); lai_deadline = laihost_timer() + 500 * 10000;
        if (!lai_eval(&v, w, &s) && v.type == LAI_BUFFER) { u8 *p = lai_exec_buffer_access(&v); int i, k = (int)lai_exec_buffer_size(&v); for (i = 0; i + 20 <= k; i += 20) if (!memcmp(p + i, guid, 16) && (p[i + 19] & 2)) { sprintf(method, "WM%c%c", p[i + 16], p[i + 17]); if (lai_resolve_path(n, method)) hinge = n; } }
        lai_deadline = 0; lai_var_finalize(&v); }
    }
    return hinge != 0;
}
static int hinge_ask(void *a) {
    LAI_CLEANUP_STATE lai_state_t s; lai_variable_t r = LAI_VAR_INITIALIZER, x = LAI_VAR_INITIALIZER, y = LAI_VAR_INITIALIZER, z = LAI_VAR_INITIALIZER; lai_nsnode_t *h = lai_resolve_path(hinge, method); int m = -1; u64 v = 0; lai_init_state(&s); if (!h) return -1;
    x.type = y.type = LAI_INTEGER; x.integer = 0; y.integer = 1; lai_create_buffer(&z, 4); memset(lai_exec_buffer_access(&z), 0, 4); lai_deadline = laihost_timer() + 500 * 10000;
    if (!lai_eval_largs(&r, h, &s, &x, &y, &z, NULL)) { if (r.type == LAI_INTEGER) v = r.integer, m = (int)v; else if (r.type == LAI_BUFFER && lai_exec_buffer_size(&r)) m = *(u8 *)lai_exec_buffer_access(&r); }
    lai_deadline = 0; lai_var_finalize(&r); lai_var_finalize(&z); return m;
}
int fold_wake(void); static int woken = -2, wake_bad; static int wake_(void *a) { return fold_wake(); }      /* thermal.c: without it many answer "laptop" for ever */
int fold_due(void) { static u64 next; u64 t = ticks_ms(); if (hinge_state == 2 || (!fold_auto && hinge_state) || t < 7000 || t < next) return 0; next = t + 900; return 1; }
void fold_read(void) {                                        /* on the thread for ACPI */
    int m; if (!hinge_state) { hinge_state = guarded(hinge_find, 0, "the hinge") == 1 ? 1 : 2; lai_deadline = 0; strcpy(hinge_why, hinge ? "there" : "this PC does not say it"); if (!hinge) return; }
    if (hinge_state != 1) return; if (woken != -1000 && wake_bad < 5) { woken = guarded(wake_, 0, "waking the hinge"); if (!woken) wake_bad++; else wake_bad = 0; } m = guarded(hinge_ask, 0, "the hinge"); lai_deadline = 0; hinge_raw = m; if (m > 1 && m <= 4) hinge_moved = 1;
    if (m < 0) { if (m == -1000 || ++asked_bad >= 5) hinge_state = 2, mode = 0, strcpy(hinge_why, "its ACPI code did not answer"); } else asked_bad = 0, mode = m <= 4 ? m : 0;
}

/* ---- the sensor. It writes three numbers into memory of ours, several times a second ---- */
static PciIo *io; static u8 *mem, *reg; static u64 seen_at; static void *mapping; static int chip, second; static volatile int *xyz; static u64 lit_at;      /* chip: 0 not looked, 1 started, 2 none */
#define R(o) (*(volatile u32 *)(reg + (o)))
static int chip_start(void *a) {
    EFI_GUID g = {0x4cf5b200,0x68b8,0x4ca5,{0x9e,0xec,0xb2,0x3e,0x3f,0x50,0x02,0x9a}}; EFI_HANDLE *h; u64 n = 0, i, w[4], bytes = 4096, ok = 0, base; void *p = 0; u32 can, newer = 0; strcpy(chip_why, "none"); if (EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) return 0;
    for (i = 0; i < n && !io; i++) { PciIo *q = proto(h[i], g); u32 id; if (!q || EFI_ERR(q->Where(q, w, w + 1, w + 2, w + 3)) || w[0]) continue; id = laihost_pci_readd(0, (u8)w[1], (u8)w[2], (u8)w[3], 0); if (id == FOLD_CHIP) io = q; if (id == 0x164A1022) newer = 1; } BS->FreePool(h);
    if (!io) { if (newer) strcpy(chip_why, "a newer kind (1022:164a) that sildenOS does not know yet"); return 0; }
    base = laihost_pci_readd(0, (u8)w[1], (u8)w[2], (u8)w[3], 0x18); if ((base & 6) == 4) base |= (u64)laihost_pci_readd(0, (u8)w[1], (u8)w[2], (u8)w[3], 0x1C) << 32; base &= ~15ull; if (!base || (base & 0xffffffff) == 0xfffffff0) { strcpy(chip_why, "the firmware gave it no place"); return 0; }
    if (!EFI_ERR(io->Attributes(io, 4, 0, &ok))) io->Attributes(io, 2, ok & 0x600, 0);
    reg = (u8 *)base; can = R(0x1068C); if (can == 0xffffffff || !can) { sprintf(chip_why, "it does not answer (%08x)", can); return 0; } second = (can & 15) == 2; if (!(can >> 4 & 1)) { sprintf(chip_why, "it has nothing that feels where down is (%08x)", can); return 0; }
    if (EFI_ERR(io->Allocate(io, 0, 4, 1, &p, 0)) || !p) { strcpy(chip_why, "no memory for it"); return 0; } if (EFI_ERR(io->Map(io, 2, p, &bytes, &seen_at, &mapping)) || bytes < 4096) { io->Free(io, 1, p); strcpy(chip_why, "no memory for it"); return 0; }
    mem = p; memset(mem, 0, 4096); xyz = (volatile int *)mem; __asm__("mfence");
    if (second) { R(0x10504) = (u32)seen_at; R(0x10508) = (u32)(seen_at >> 32); __asm__("mfence"); R(0x10500) = 1 | 1 << 4 | 16 << 8 | 200u << 24; }
    else { R(0x10508) = (u32)seen_at; R(0x1050C) = (u32)(seen_at >> 32); R(0x10504) = 1 | 16 << 2; __asm__("mfence"); R(0x10500) = 1 | 200u << 16; }
    lit_at = ticks_ms(); sprintf(chip_why, "started (%08x)", can); return 1;
}
void fold_bye(void) { if (chip != 1 || thread_id()) return; chip = 2; R(0x10500) = 8 | (second ? 1 << 4 : 0); }      /* before a restart: it writes into memory */

/* ---- what to do about it ---- */
static int usual = -1;                                        /* the sign of y with the picture the usual way up. -1 as others have it; the laptop on a table shows whether that is true here */
static volatile int felt[4] = { 0, 0, 0, -1 }; static int angle_moved, open_far; int hub_start(void), hub_read(int *o); const char *hub_why(void);      /* chip 3: the hub. felt: x, y, z, angle of the lid */
#define FEELS (chip == 1 || chip == 3)
static int down(void) { double x, y, z, m; if (!FEELS) return 0; x = xyz[0]; y = xyz[1]; z = xyz[2]; m = sqrt(x * x + y * y + z * z); if (m < 1) return 0; y /= m; return y > .45 ? 1 : y < -.45 ? -1 : 0; }      /* 0: lies flat, or stands on its side */
static int learned;      /* what the sensor said at the start, taken for the usual way up: for a hinge that says nothing, or never anything else than laptop */
static int wish(void) {
    int d = down(); if (chip == 3) { if (angle_moved && !open_far) return 0; return d ? d != usual : -1; }      /* the angle counts once it has shown that it changes */
    if (!hinge_moved && learned) return d ? d != usual : -1; if (mode == 1) return 0; if (d) return d != usual; if (chip == 1 && (xyz[0] | xyz[1] | xyz[2])) return -1; return mode == 4 ? 1 : mode == 3 ? 0 : -1;
}
void fold_load(void) { char *t = read_file("/system/fold.cfg", 0); if (t) fold_auto = strncmp(t, "off", 3) != 0; free(t); }
static int last = -1;
/* the last changes, for 'monitor turn report': folded, nobody can type. pin: signal 42 of the chip, which goes down in a folded Yoga 6 */
static int fold_pin(void) { volatile u32 *p = (void *)(0xFED81500ULL + 42 * 4); u32 v; if (chip != 3 || !mapped((u64)p)) return -1; v = *p; return v == 0xffffffff ? -1 : (int)(v >> 16 & 1); }
static struct { int at, hinge, x, y, z, up, lid, pin; } was[60]; static int nwas;
static void note_fold(u64 t) {
    static u64 at; int x = 0, y = 0, z = 0, i = (nwas + 59) % 60, far, pin; if (t < at) return; at = t + 400; if (FEELS) x = xyz[0], y = xyz[1], z = xyz[2];
    pin = fold_pin(); far = (abs(x) + abs(y) + abs(z)) / 5; if (nwas && was[i].hinge == hinge_raw && was[i].up == screen_turned && pin == was[i].pin && abs(felt[3] - was[i].lid) < 25 && abs(x - was[i].x) <= far && abs(y - was[i].y) <= far && abs(z - was[i].z) <= far) return;
    i = nwas++ % 60; was[i].pin = pin; was[i].at = (int)(t / 1000); was[i].hinge = hinge_raw; was[i].x = x; was[i].y = y; was[i].z = z; was[i].up = screen_turned; was[i].lid = felt[3];
}
static int wmi_list(void *a) {      /* what Lenovo's firmware offers, by the first number of each name: a method for the hinge may have another one here */
    struct lai_ns_iterator it = LAI_NS_ITERATOR_INITIALIZER; lai_nsnode_t *n, *w; int k = 0;
    while ((n = lai_ns_iterate(&it)) && k < 90) {
        if (lai_ns_get_node_type(n) != LAI_NODETYPE_DEVICE) continue; if (lai_resolve_path(n, "VPCR") || lai_resolve_path(n, "VPCW")) printf("[%.4s has VPCR %d VPCW %d] ", n->name, lai_resolve_path(n, "VPCR") != 0, lai_resolve_path(n, "VPCW") != 0); if (!(w = lai_resolve_path(n, "_WDG"))) continue;
        { LAI_CLEANUP_STATE lai_state_t s; lai_variable_t v = LAI_VAR_INITIALIZER; lai_init_state(&s); lai_deadline = laihost_timer() + 500 * 10000;
        if (!lai_eval(&v, w, &s) && v.type == LAI_BUFFER) { u8 *p = lai_exec_buffer_access(&v); int i, z = (int)lai_exec_buffer_size(&v); for (i = 0; i + 20 <= z && k < 90; i += 20, k++) printf("%08x:%02x%02x/%x ", *(u32 *)(p + i), p[i + 16], p[i + 17], p[i + 19]); }
        lai_deadline = 0; lai_var_finalize(&v); }
    }
    printf("\n"); return 1;
}
void fold_line(char *o, int n);
void fold_report(void) {
    char b[400]; int bus, d, f, i; fold_line(b, sizeof b); printf("%s\n%s, method %s, answers %d, woken %d; moved %d, usual %d, learned %d, picture %s, by itself %s\n", b, hinge ? "hinge found" : "no hinge", method[0] ? method : "-", hinge_raw, woken, hinge_moved, usual, learned, screen_turned ? "turned" : "usual", fold_auto ? "on" : "off");
    for (bus = 0; bus < 32; bus++) for (d = 0; d < 32; d++) for (f = 0; f < 8; f++) {
        u32 id = laihost_pci_readd(0, bus, d, f, 0), cap, w; if (id == 0xffffffff || !id) { if (!f) break; continue; }
        if (id == FOLD_CHIP || id == 0x164A1022 || laihost_pci_readd(0, bus, d, f, 8) >> 16 == 0x1180) {
            printf("%x:%x.%x %04x:%04x command %04x, place %08x %08x", bus, d, f, id & 0xffff, id >> 16, laihost_pci_readd(0, bus, d, f, 4) & 0xffff, laihost_pci_readd(0, bus, d, f, 0x18), laihost_pci_readd(0, bus, d, f, 0x1C));
            for (cap = laihost_pci_readd(0, bus, d, f, 0x34) & 0xFC, i = 0; cap && i < 20; cap = w >> 8 & 0xFC, i++) if (((w = laihost_pci_readd(0, bus, d, f, cap)) & 255) == 1) printf(", power D%u", laihost_pci_readd(0, bus, d, f, cap + 4) & 3); printf("\n"); }
        if (!f && !(laihost_pci_readd(0, bus, d, 0, 0x0C) >> 16 & 0x80)) break; }
    if (reg) { printf("chip"); for (i = 0; i < 6; i++) printf(" %08x", R(0x10500 + i * 4)); printf(" |"); for (i = 0; i < 6; i++) printf(" %08x", R(0x10680 + i * 4)); if (mem) { printf("\nnumbers"); for (i = 0; i < 8; i++) printf(" %08x", ((volatile u32 *)mem)[i]); printf(" at %llx", (unsigned long long)seen_at); } printf("\n"); }
    { int acpi_ready(void); if (acpi_ready()) { printf("firmware "); guarded(wmi_list, 0, "the list of names"); lai_deadline = 0; } }
    printf("second  hinge  angle  pin       x       y       z  picture\n"); for (i = nwas > 60 ? nwas - 60 : 0; i < nwas; i++) printf("%6d %6d %6d %4d %7d %7d %7d  %s\n", was[i % 60].at, was[i % 60].hinge, was[i % 60].lid, was[i % 60].pin, was[i % 60].x, was[i % 60].y, was[i % 60].z, was[i % 60].up ? "turned" : "usual");
}
/* 'monitor turn watch': what changes while the laptop is folded. The hinge, the bytes of the keyboard controller, and the pins of the chip (AMD's GPIO block, FED81500: 4 bytes each, bit 16 what is there). Only reads */
void acpi_wait(void); int acpi_ec(int a); void check_break(void);
typedef struct { int first, now, n, at[6], to[6]; } Seen; static Seen wat[1 + 256 + 184];
static void saw(int i, int v, int t) { Seen *s = &wat[i]; if (s->n < 0) { s->first = s->now = v; s->n = 0; return; } if (v == s->now) return; if (s->n < 6) s->at[s->n] = t, s->to[s->n] = v; s->n++; s->now = v; }
static int watch_ec(void *a) { int i, t = *(int *)a; for (i = 0; i < 256; i++) saw(1 + i, acpi_ec(i), t); return 1; }
void fold_watch(int secs) {
    volatile u32 *pin = (void *)0xFED81500ULL; int i, k, t, pins = mapped((u64)pin) && pin[0] != 0xffffffff, ec, any = 0; u64 from; acpi_wait(); ec = acpi_ec(0) >= 0; for (i = 0; i < 1 + 256 + 184; i++) wat[i].n = -1; klog("turning: watching for %d seconds\n", secs); from = ticks_ms();
    while ((t = (int)(ticks_ms() - from)) < secs * 1000) { check_break(); acpi_wait(); fold_read(); saw(0, hinge_raw, t); if (ec) { ec = guarded(watch_ec, &t, "reading the keyboard controller") == 1; } for (i = 0; i < 184 && pins; i++) saw(257 + i, pin[i] >> 16 & 1, t); BS->Stall(150000); }
    printf("hinge answers %d at first, %d now, woken %d%s%s\n", wat[0].first, wat[0].now, woken, ec ? "" : ", no keyboard controller", pins ? "" : ", no pins"); for (i = 0; i < 1 + 256 + 184; i++) { Seen *s = &wat[i]; if (s->n < 1 || s->n > 6) continue; any = 1; if (!i) printf("hinge  "); else printf(i < 257 ? "byte %02x" : "pin %3d", i < 257 ? i - 1 : i - 257); printf(": %02x", s->first); for (k = 0; k < s->n; k++) printf("  %d.%d s %02x", s->at[k] / 1000, s->at[k] / 100 % 10, s->to[k]); printf("\n"); }
    printf(any ? "What changed all the time is left out:" : "Nothing else changed. All the time:"); for (i = 1; i < 1 + 256 + 184; i++) if (wat[i].n > 6) printf(i < 257 ? " %02x" : " p%d", i < 257 ? i - 1 : i - 257); printf("\n");
}
void fold_tick(void) {
    static int seen = -1, sign, told; static u64 since, sign_at, at; u64 t = ticks_ms(); int w; if (sys.safemode || sys.installer || !fold_auto || t < 7000 || t - at < 100) return; at = t;
    if (!chip) { chip = guarded(chip_start, 0, "the sensor for turning") == 1 ? 1 : 2; if (chip == 2 && mem) chip_why[0] = 0; klog("turning: sensor %s\n", chip_why); return; }
    if (chip == 2) { static u64 look; if (t >= look) { look = t + 1000; if (hub_start()) { chip = 3; xyz = felt; usual = -1; klog("turning: sensor %s\n", hub_why()); } } }      /* touchpad.c finds it a little later */
    if (chip == 3) { static u64 next; int v[4]; if (t >= next) { next = t + 250; v[3] = -1; if (hub_read(v)) { felt[0] = v[0]; felt[1] = v[1]; felt[2] = v[2]; felt[3] = v[3]; if (v[3] > 200 && v[3] <= 360) angle_moved = open_far = 1; else if (v[3] < 185) open_far = 0; } else if (strcmp(hub_why(), "in the keyboard controller")) chip = 4, last = -1; } }
    note_fold(t); if (chip == 3) goto decide;
    if (!hinge_moved && !learned) { int d = down(); if (d != sign) sign = d, sign_at = t; else if (d && t - sign_at > 1500) learned = 1, usual = d, klog("turning: this way up is the usual one, says the sensor (%d)\n", d); }
    else if (hinge_moved && mode == 1) { int d = down(); if (d != sign) sign = d, sign_at = t; else if (d && d != usual && t - sign_at > 2000) usual = d, klog("turning: the sensor counts the other way round here\n"); }
decide:
    w = wish(); if (w != seen) { seen = w; since = t; return; } if (w < 0 || w == last || t - since < 600 || screen_hold) return;      /* only a change counts: Start+T holds until the laptop is folded again */
    last = w; if (w == screen_turned) return; klog("turning: %s (hinge %d, sensor %d)\n", w ? "upside down" : "the usual way up", mode, down()); screen_turn(w); if (!told++) set_status(C_TEXT, "The picture turned with the laptop. In SETTINGS, Screens, this can be switched off");
}
int fold_known(void) { return hinge_state == 1 || FEELS; }
void fold_set(int on) { fold_auto = on; last = -1; if (!sys.readonly) write_file("/system/fold.cfg", on ? "on" : "off", on ? 2 : 3); }
void fold_line(char *o, int n) {
    static const char *const m[] = { "says nothing yet", "laptop", "tablet", "lies on its keyboard", "tent" }; int k = snprintf(o, n, "hinge: %s", hinge_state == 1 ? m[mode] : hinge_why);
    k += snprintf(o + k, n - k, "; sensor: %s", chip == 3 ? hub_why() : chip_why); if (chip == 3 && k < n) snprintf(o + k, n - k, ", %d %d %d, lid at %d degrees%s", felt[0], felt[1], felt[2], felt[3], fold_auto ? "" : "; turning by itself is off"); if (chip == 1 && k < n) snprintf(o + k, n - k, ", %d %d %d, answer %08x%s", xyz[0], xyz[1], xyz[2], R(0x10680), fold_auto ? "" : "; turning by itself is off");
}
