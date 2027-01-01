/* "hardware": what this PC is made of and what sildenOS does with it, short enough for one photo. For PCs that it does not know yet.
 * Nothing in here is a secret: no serial numbers, no network addresses. */
#include "kernel.h"
#include "mst.h"
#include "edid.h"
#include "dcn.h"
#include <lai/core.h>
#include <lai/host.h>
int acpi_ready(void); int acpi_call(lai_nsnode_t *dev, const char *name, lai_variable_t *out); extern uint64_t lai_deadline;
int vm_able(char *why, int n); const char *touchpad_status(void); const char *touchscreen_status(void); const char *kbd_mouse_status(void); const char *kbd_aux_name(void); const char *fan_kind(void);

/* the maker's name for the PC: SMBIOS, table 1 (strings 1 maker, 2 product, 3 version, 6 family; string numbers are in the table) */
static const char *smb_str(const u8 *s, int n) { s += s[1]; if (!n) return ""; while (--n && *s) s += strlen((char *)s) + 1; return (char *)s; }
static void model(char *o, int max) {
    static const EFI_GUID g3 = {0xF2FD1544,0x9794,0x4A2C,{0x99,0x2E,0xE5,0xBB,0xCF,0x20,0xE3,0x94}}, g2 = {0xEB9D2D31,0x2D88,0x11D3,{0x9A,0x16,0x00,0x90,0x27,0x3F,0xC1,0x4D}};
    struct { EFI_GUID g; u8 *p; } *t = (void *)ST->Tables; u64 i; u8 *s = 0, *e; u32 len = 0; strcpy(o, "not known");
    for (i = 0; i < ST->nTables; i++) if (!memcmp(&t[i].g, &g3, 16)) s = (u8 *)*(u64 *)(t[i].p + 16), len = *(u32 *)(t[i].p + 12); else if (!s && !memcmp(&t[i].g, &g2, 16)) s = (u8 *)(u64)*(u32 *)(t[i].p + 24), len = *(u16 *)(t[i].p + 22);
    if (!s) return;
    for (e = s + len; s + 4 < e && s[0] != 127; ) { if (s[0] == 1 && s[1] >= 8) { snprintf(o, max, "%.40s %.40s, %.60s", smb_str(s, s[4]), smb_str(s, s[5]), smb_str(s, s[6])); return; } s += s[1]; while (s + 1 < e && (s[0] || s[1])) s++; s += 2; }
}
static const struct { u32 id; const char *name; int ok; } cards[] = {                         /* device << 16 | maker */
    { 0x796114C3, "MediaTek MT7921", 1 }, { 0x060814C3, "MediaTek MT7921", 1 }, { 0x790214C3, "MediaTek MT7902", 1 }, { 0x061614C3, "MediaTek MT7922", 0 }, { 0x27238086, "Intel AX200", 0 }, { 0x25268086, "Intel 9260", 0 }, { 0x24FD8086, "Intel 8265", 0 }, { 0x02F08086, "Intel AX201", 0 }, { 0x06F08086, "Intel AX201", 0 },
    { 0x27258086, "Intel AX210", 0 }, { 0xC82210EC, "Realtek RTL8822CE", 0 }, { 0xC85210EC, "Realtek RTL8852AE", 0 }, { 0xB85210EC, "Realtek RTL8852BE", 0 }, { 0x816810EC, "Realtek RTL8111/8168", 0 }, { 0x812510EC, "Realtek RTL8125, 2.5 Gbit/s", 0 }, { 0x10001AF4, "virtio (an emulator)", 0 }, { 0x100E8086, "Intel 82540", 0 }, { 0x10D38086, "Intel 82574", 0 } };
static int listed(void *a) {                                          /* the devices in the ACPI tables that are not one of the standard ones */
    struct lai_ns_iterator it = LAI_NS_ITERATOR_INITIALIZER; lai_nsnode_t *n; static char seen[60][12]; int k = 0, i, x = 12;
    printf(T_SUB "%-12s" T_TEXT, "ACPI");
    while ((n = lai_ns_iterate(&it)) && k < 60) {
        lai_variable_t v = LAI_VAR_INITIALIZER; char id[12] = ""; if (lai_ns_get_node_type(n) != LAI_NODETYPE_DEVICE || !acpi_call(n, "_HID", &v)) continue;
        if (v.type == LAI_STRING) snprintf(id, 12, "%.11s", lai_exec_string_access(&v)); else if (v.type == LAI_INTEGER) { u32 e = (u32)v.integer, b = e >> 24 | (e >> 8 & 0xff00) | (e << 8 & 0xff0000) | e << 24; snprintf(id, 12, "%c%c%c%04X", '@' + (b >> 26 & 31), '@' + (b >> 21 & 31), '@' + (b >> 16 & 31), b & 0xffff); }
        lai_var_finalize(&v); if (!id[0] || (!memcmp(id, "PNP", 3) && strcmp(id, "PNP0C50") && memcmp(id, "PNP0F", 5)) || !memcmp(id, "ACPI", 4)) continue;
        for (i = 0; i < k && strcmp(seen[i], id); i++); if (i < k) continue; strcpy(seen[k++], id);
        if (x + (int)strlen(id) + 1 > 78) printf("\n%12s", ""), x = 12; printf("%s ", id); x += (int)strlen(id) + 1;
    }
    printf(k ? "\n" : "nothing special\n");
    { static const char *const amp[] = { "TIAS", "TXNW", "CSC", "CLSA", "MX98", "MAX98", "AWDZ", "RTK", "NXP" }; int j, any = 0; for (i = 0; i < k; i++) for (j = 0; j < 9; j++) if (!strncmp(seen[i], amp[j], strlen(amp[j]))) { printf(any++ ? " %s" : T_SUB "amplifier   " T_TEXT "perhaps %s", seen[i]); break; } if (any) printf("\n"); }      /* a chip of its own for the speakers, which has to be started too */
    return 1;
}
#define L(name) printf(T_SUB "%-12s" T_TEXT, name)
void sound_line(int b, int d, int f, int ask_it);
/* "monitor report": what AMD's display engine (DCN 2.1: Ryzen 4000 to 7030 with Vega graphics) says about its connectors. The chip is only read; a monitor or dock that stays dark is asked too (dock.c). Numbers of the
 * registers: Linux, dcn_2_1_0_offset.h and dcn_2_1_0_sh_mask.h, all in the part that starts at 0x34C0 */
static volatile u32 *dcn; static u32 dc(u32 r) { return dcn[0x34C0 + r]; }
void dock_say(volatile u32 *regs, int i);
static void graphics_firmware(void) {                                 /* the firmware of the graphics chip lies in the ACPI table VFCT. Its little programs switch a line on: which versions are there? */
    static const struct { u8 n; const char *name; } f[] = { { 4, "encoder" }, { 12, "clock" }, { 42, "source" }, { 46, "main clock" }, { 49, "timing" }, { 76, "transmitter" } }; u8 *t = laihost_scan("VFCT", 0), *v; u32 at, n, h, m, i, o;
    printf("firmware of the graphics chip: "); if (!t || (n = *(u32 *)(t + 4)) < 84 || (at = *(u32 *)(t + 52)) + 28 > n) { printf("not found\n"); return; }
    v = t + at + 28; m = *(u32 *)(t + at + 24); if (m > n - at - 28 || m < 0x4A || v[0] != 0x55 || (h = *(u16 *)(v + 0x48)) + 40 > m || (at = *(u16 *)(v + h + 30)) + 4 + 160 > m) { printf("%u bytes, not to be read\n", m); return; }
    printf("%u KB", m / 1024); for (i = 0; i < 6; i++) { o = *(u16 *)(v + at + 4 + f[i].n * 2); if (o && o + 4 <= m) printf(", %s %d.%d", f[i].name, v[o + 2], v[o + 3]); else printf(", %s -", f[i].name); } printf("; helper %08x %08x\n", dc(0x32A0), dc(0x328D));
}
static int dcn_open(int say) {
    int b, d, any = 0; u32 id = 0, bar = 0; dcn = 0;
    for (b = 0; b < 256 && !dcn; b++) for (d = 0; d < 32 && !dcn; d++) { id = laihost_pci_readd(0, b, d, 0, 0); if ((id & 0xffff) != 0x1002 || laihost_pci_readd(0, b, d, 0, 8) >> 24 != 3) continue;
        id >>= 16; bar = laihost_pci_readd(0, b, d, 0, 0x24) & ~15u; if (say) printf("graphics 1002:%04x, registers at %08x\n", id, bar); any = 1; if ((id == 0x15E7 || id == 0x1636 || id == 0x1638 || id == 0x164C) && bar && laihost_pci_readd(0, b, d, 0, 4) & 2 && mapped(bar) && mapped(bar + 0x19000) && mapped(bar + 0x1A000)) dcn = (void *)(u64)bar; }
    return any;
}
/* for "monitor find" (screen.c): bit i: connector i has something plugged in, and a line to it is on. Both 0 on other graphics */
void monitor_lines(int *in, int *lit) { int i; static int none; *in = *lit = 0; if (!dcn && !none) dcn_open(0), none = !dcn; if (!dcn || dc(0x1F14) == 0xffffffff) return; for (i = 0; i < 5; i++) { if (dc(0x1F14 + i * 8) & 2) *in |= 1 << i; if (dc(0x20B0 + i * 0x100) & 1) *lit |= 1 << (dc(0x20AF + i * 0x100) >> 28 & 7); } }
/* for monitor_rate() in board.c: the engine that draws a picture of this size, and how many it has drawn so far */
int amd_pictures(int w, int h, u32 *n) { int i; static int none; if (!dcn && !none) dcn_open(0), none = !dcn; if (!dcn) return 0; for (i = 0; i < 4; i++) { u32 a = dc(0x1B2B + i * 0x80), b = dc(0x1B36 + i * 0x80); if (dc(0x1B41 + i * 0x80) & 0x10000 && (int)((a & 0x7FFF) - (a >> 16 & 0x7FFF)) == w && (int)((b & 0x7FFF) - (b >> 16 & 0x7FFF)) == h) { *n = dc(0x1B4C + i * 0x80); return 1; } } return 0; }
int dock_wake(volatile u32 *regs, int i, char *o);
int dock_hold(volatile u32 *r, int i); void dock_let(void);
/* "monitor dock": what hangs behind a dock that can feed several. Nothing may be lit there: it takes the dock out of the mode for one */
void monitor_dock(void) {
    static MstPort p[8]; int c, i, k, n, w, h, any = 0; if (!dcn_open(0) || !dcn) { printf("That works on laptops with AMD Ryzen 4000 to 7030.\n"); return; }
    for (c = 0; c < 5; c++) { if (!(dc(0x1F14 + c * 8) & 2)) continue; for (k = n = 0; k < 5; k++) n |= dc(0x20B0 + k * 0x100) & 1 && dc(0x210C + k * 0x100) & 1 && (int)(dc(0x20AF + k * 0x100) >> 28 & 7) == c; if (n) continue; any = 1;
        if (!dock_hold(dcn, c)) { printf("connector %d: its side channel is in use\n", c); dock_let(); continue; } n = mst_find(p, 8); mst_end(); dock_let(); if (n < 0) { printf("connector %d: %s\n", c, mst_error()); continue; } printf("connector %d: %d monitors\n", c, n);
        for (i = 0; i < n; i++) { char name[14] = "no name"; u8 *e = p[i].ed; int j; w = h = 0; if (p[i].size) { edid_native(e, p[i].size, &w, &h); for (k = 54; k < 126; k += 18) if (!e[k] && !e[k + 1] && e[k + 3] == 0xFC) { for (j = 0; j < 13 && e[k + 5 + j] > 31; j++) name[j] = e[k + 5 + j] < 127 ? (char)e[k + 5 + j] : '?'; name[j] = 0; } }
            printf("  " T_HI "%-14s" T_TEXT "%d x %d   behind %d hubs, port", name, w, h, p[i].lct); for (k = 0; k < p[i].lct - 1; k++) printf(" %d", p[i].rad[k]); printf(" %d, %s, line %d of %d free%s\n", p[i].port, p[i].kind == 4 ? "HDMI, DVI or VGA" : "DisplayPort", p[i].free, p[i].full, p[i].size ? "" : ", it does not say what it is"); } }
    if (!any) printf("Nothing is plugged in that is dark.\n");
}
int monitor_wake(int i, char *o) { return dcn ? dock_wake(dcn, i, o) : -1; }
/* Lights what hangs on connector i without the firmware (dcn.c), with pictures of their own behind the laptop's in the chip's memory. fb, size: the laptop's picture. How many are on, o[] says which; o[0].off counts from fb then. 0: it did not work, and why is in say */
int dcn_light(volatile u32 *r, u32 nregs, u8 *bios, u32 nb, int c, u64 at, u64 room, DcnPic *o, int max, char *say, int n); void dcn_dark(void);
static struct { int i, n, max, ok; u64 at, room; DcnPic *o; u8 *v; u32 m; char *say; } li_;
static int light_(void *a) { li_.ok = dcn_light(dcn, 0x20000, li_.v, li_.m, li_.i, li_.at, li_.room, li_.o, li_.max, li_.say, li_.n); return li_.ok; }
int monitor_light(int i, u64 fb, u64 size, int pitch, DcnPic *o, int max, char *say, int n) {
    u8 *t = laihost_scan("VFCT", 0); u32 at, len, m; int k; u64 off = (size + 0x1FFFFF) & ~0xFFFFFULL, room = 0; volatile u32 *a = (void *)fb, *b = (void *)(fb + off); say[0] = 0;
    if (!dcn || !fb || !mapped((u64)dcn + 0x7FFFC)) { snprintf(say, n, "not a graphics chip that sildenOS can drive itself\n"); return 0; } if (!t || (len = *(u32 *)(t + 4)) < 84 || (at = *(u32 *)(t + 52)) + 28 > len || (m = *(u32 *)(t + at + 24)) > len - at - 28 || m < 0x4A) { snprintf(say, n, "the graphics firmware is not to be found\n"); return 0; }
    while (room < 48 << 20 && mapped(fb + off + room)) room += 4096; if (room < 1920 * 1200 * 4) { snprintf(say, n, "no room for a second picture\n"); return 0; } { u32 x = a[0]; b[0] = 0x123456; b[1] = 0x654321; if (b[0] != 0x123456 || b[1] != 0x654321 || a[0] != x) { snprintf(say, n, "the memory for a second picture does not hold it\n"); return 0; } } for (at = 0; at < 1920 * 1200; at++) b[at] = 0;
    at = *(u32 *)(t + 52); li_.v = t + at + 28; li_.m = m; li_.i = i; li_.at = ((u64)dc(0x60B) << 32 | dc(0x60A)) + off; li_.room = room; li_.o = o; li_.max = max; li_.say = say; li_.n = n; li_.ok = 0; if (guarded(light_, 0, "lighting the monitor") == -1000) { li_.ok = 0; snprintf(say + strlen(say), n - strlen(say), "it stopped on the way\n"); }
    for (k = 0; k < li_.ok; k++) { o[k].off += off; if (!o[k].pitch) o[k].pitch = pitch; else { u64 q = (u64)o[k].pitch * o[k].h; for (b = (void *)(fb + o[k].off); q--; ) *b++ = 0; } } return li_.ok;
}
/* what is needed to light a line without the firmware: which connector hangs on which transmitter (the display table of the graphics firmware), and how the chip is set up now */
static void graphics_plan(void) {
    static const u16 seg1[] = { 0x64, 0x80, 0x81, 0x82, 0x84, 0x88, 0x99, 0x9A, 0xB6 }, seg2[] = { 0x80, 0x81, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x493, 0x495, 0x509, 0x50B, 0x5E5, 0x607, 0x60A, 0x60B, 0x2BCE, 0x2CA6 };
    u8 *t = laihost_scan("VFCT", 0), *v, *p; u32 at, n, h, m, i, o; if (!t || (n = *(u32 *)(t + 4)) < 84 || (at = *(u32 *)(t + 52)) + 28 > n) return; v = t + at + 28; m = *(u32 *)(t + at + 24); if (m > n - at - 28 || m < 0x4A || (h = *(u16 *)(v + 0x48)) + 40 > m || (at = *(u16 *)(v + h + 32)) + 60 > m) return;
    o = *(u16 *)(v + at + 4 + 22 * 2); if (o && o + 8 <= m) { p = v + o; printf("connectors %d.%d:", p[2], p[3]); for (i = 0; i < p[6] && i < 8 && o + 8 + i * 16 + 16 <= m; i++) { u16 *q = (u16 *)(p + 8 + i * 16); u32 r = o + q[1]; int k; printf(" %04x-%04x-%04x", q[0], q[2], q[6]); for (k = 0; k < 8 && q[1] && r + 4 <= m && v[r] != 255 && v[r + 1]; k++, r += v[r + 1]) if (v[r] == 1 || v[r] == 2) printf(" %s%02x", v[r] == 1 ? "aux" : "hpd", v[r + 2]); printf(i + 1 < p[6] ? "," : ""); } printf("\n"); }
    printf("set up"); for (i = 0; i < sizeof seg1 / 2; i++) printf(" %x", dcn[0xC0 + seg1[i]]); printf(" |"); for (i = 0; i < sizeof seg2 / 2; i++) printf(" %x", dc(seg2[i])); printf("\n");
}
void monitor_report(void) {
    int i, any = dcn_open(1); u32 v;
    gpu_report(); if (!dcn) { printf(any ? "Its connectors cannot be read by this version.\n" : "No AMD graphics in this PC.\n"); return; }
    for (i = 0; i < 5; i++) { static const char *const mode[] = { "DisplayPort", "LVDS", "DVI", "HDMI", "SDVO", "DisplayPort MST", "6", "7" }; u32 h = dc(0x1F14 + i * 8), be = dc(0x20AF + i * 0x100), en = dc(0x20B0 + i * 0x100), ln = dc(0x2108 + i * 0x100), vs = dc(0x210C + i * 0x100);
        printf("connector %d: %s" T_TEXT "  %08x aux %08x\n", i, h & 2 ? T_OK "something is plugged in" : T_SUB "nothing plugged in", h, dc(0x1F50 + i * 0x1C));
        printf("     link %d: %s, %s, at connector %d, from picture %02x, %s, %s  %08x %08x %08x %08x\n", i, en & 1 ? "on" : "off", mode[be >> 16 & 7], be >> 28 & 7, be >> 8 & 0x7F, ln & 16 ? "trained" : "not trained", vs & 1 ? "sending" : "not sending", be, en, ln, vs);
        if (h & 2) { int k, lit = 0; for (k = 0; k < 5; k++) lit |= dc(0x20B0 + k * 0x100) & 1 && (int)(dc(0x20AF + k * 0x100) >> 28 & 7) == i; if (!lit) dock_say(dcn, i); } }
    for (i = 0; i < 4; i++) { v = dc(0x1B41 + i * 0x80); printf("picture %d: %s, %u x %u with borders  %08x\n", i, v & 0x10000 ? "runs" : "off", (dc(0x1B2A + i * 0x80) & 0x7FFF) + 1, (dc(0x1B2F + i * 0x80) & 0x7FFF) + 1, v); }
    graphics_firmware(); graphics_plan();
}
/* Bluetooth sits on the USB inside the laptop. The firmware's USB driver says what is there (UEFI 2.10, 17.2.4: EFI_USB_IO_PROTOCOL); nothing is sent to it but the question who it is */
typedef struct { void *control, *bulk, *async, *sync, *iso, *asyncIso; EFI_STATUS (*Device)(void *, u8 *); void *config; EFI_STATUS (*Interface)(void *, u8 *); EFI_STATUS (*Endpoint)(void *, u8, u8 *); EFI_STATUS (*String)(void *, u16 lang, u8 id, u16 **s); } UsbIo;
static u8 usb_d[512]; int btusb_holds(int vid, int pid);
static void usb_name(UsbIo *u, int id, char *o, int n) { u16 *w = 0; int i = 0; o[0] = 0; if (!id || btusb_holds(usb_d[8] | usb_d[9] << 8, usb_d[10] | usb_d[11] << 8) || EFI_ERR(u->String(u, 0x409, (u8)id, &w)) || !w) return; for (; w[i] && i < n - 1; i++) o[i] = w[i] > 31 && w[i] < 127 ? (char)w[i] : '?'; o[i] = 0; BS->FreePool(w); }
/* Some firmware writes more than a description is long, and leaves entries behind that lead nowhere: so there is plenty of room, away from everything else, and each step is looked at first */
static int leads(void *f) { u64 a = (u64)f; return a > 0x100000 && a < 1ULL << 46 && mapped(a); }
static u8 usb_d[512], usb_f[512], usb_e[512];
static UsbIo *usb_at(EFI_HANDLE h, EFI_GUID g) {
    UsbIo *u = proto(h, g); memset(usb_d, 0, 512); memset(usb_f, 0, 512); if (!u || !leads(u) || !leads((void *)u->Device) || !leads((void *)u->Interface)) return 0;
    if (EFI_ERR(u->Interface(u, usb_f)) || !leads((void *)u->Device) || EFI_ERR(u->Device(u, usb_d)) || usb_d[1] != 1) return 0; return u;
}
/* The ports of the USB controllers, asked from the controllers themselves (xHCI 1.2, 5.3 and 5.4.8): the firmware leaves out some that are inside the laptop. Only read */
void usb_ports(void) {
    int b, d, f, i, n; static const char *const fast[] = { "?", "full", "low", "high", "super", "super+" };
    for (b = 0; b < 32; b++) for (d = 0; d < 32; d++) for (f = 0; f < 8; f++) { u32 id = laihost_pci_readd(0, b, d, f, 0), cmd, s; u64 bar; volatile u32 *c, *p; if (id == 0xffffffff || !id) { if (!f) break; continue; }
        if (laihost_pci_readd(0, b, d, f, 8) >> 8 == 0x0C0330) { bar = laihost_pci_readd(0, b, d, f, 0x10); if (bar & 4) bar |= (u64)laihost_pci_readd(0, b, d, f, 0x14) << 32; bar &= ~15ULL; cmd = laihost_pci_readd(0, b, d, f, 4);
            printf(T_SUB "%-12s" T_TEXT "%02x:%02x.%d %04x:%04x", "USB ports", b, d, f, id & 0xffff, id >> 16); if (!(cmd & 2) || !bar || !mapped(bar) || !mapped(bar + 0x1000)) { printf(", asleep\n"); } else {
                c = (void *)bar; p = (void *)(bar + (c[0] & 255)); n = c[1] >> 24; printf(", %d ports, %s:", n, p[1] & 1 ? "stopped" : "runs"); for (i = 0; i < n && i < 32; i++) { s = p[0x100 + i * 4]; if (s & 1) printf(" %d %s%s", i + 1, fast[(s >> 10 & 15) < 6 ? s >> 10 & 15 : 0], s & 2 ? "" : " (not in use)"); } printf(" | power"); for (i = 0; i < n && i < 32; i++) printf(" %x", p[0x100 + i * 4]); printf("\n"); } }
        if (!f && !(laihost_pci_readd(0, b, d, 0, 0x0C) >> 16 & 0x80)) break; }
}
/* for devices.c: device number i, asked from the devices themselves only when something was plugged in or out. what: a bit for each class of its parts; 14 a camera, 30 Bluetooth */
static struct { int vid, pid; u32 what; char name[48]; EFI_HANDLE h[8]; int nh; } on_usb[32]; static int nusb;
extern int usb_born; static int usb_look(void *a_) {
    EFI_GUID g = { 0x2B2F68D6, 0x0CD2, 0x44CF, { 0x8E, 0x8B, 0xBB, 0xA2, 0x0B, 0x1B, 0x5B, 0x75 } }; static u8 was[18]; u64 n = 0, i, sum; static u64 last; EFI_HANDLE *h = 0; u8 *d = usb_d, *f = usb_f; int lastif = 99; memset(was, 0, 18);
    if (EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h)) || !h) n = 0, h = 0; for (i = 0, sum = n + 1 + (u64)usb_born * 7919; i < n; i++) sum = sum * 1000003 + (u64)h[i]; if (sum != last) { last = sum; nusb = 0; for (i = 0; i < n && nusb < 32; i++) { UsbIo *u = usb_at(h[i], g); if (!u) continue; if (memcmp(was, d, 18) || f[2] <= lastif || !nusb) { memcpy(was, d, 18); on_usb[nusb].vid = d[8] | d[9] << 8; on_usb[nusb].pid = d[10] | d[11] << 8; on_usb[nusb].what = 0; on_usb[nusb].nh = 0; on_usb[nusb].name[0] = 0; if (leads((void *)u->String)) usb_name(u, was[15], on_usb[nusb].name, 40); nusb++; } lastif = f[2]; if (on_usb[nusb - 1].nh < 8) on_usb[nusb - 1].h[on_usb[nusb - 1].nh++] = h[i]; on_usb[nusb - 1].what |= f[5] == 0xE0 ? f[6] == 1 && f[7] == 1 ? 1u << 30 : 1 << 10 : f[5] < 16 ? 1u << f[5] : 0; } }
    if (h) BS->FreePool(h); return 1;
}
int usb_each(int i, int *vid, int *pid, u32 *what, char *name) { if (!i) guarded(usb_look, 0, "the list of USB devices"); if (i >= nusb) return 0; *vid = on_usb[i].vid; *pid = on_usb[i].pid; *what = on_usb[i].what; strcpy(name, on_usb[i].name); return 1; }
int usb_group(EFI_HANDLE h) { int i, k; for (i = 0; i < nusb; i++) for (k = 0; k < on_usb[i].nh; k++) if (on_usb[i].h[k] == h) return i; return -1; }      /* the device that this part belongs to */
static int bluetooth(void *a_) {
    static const EFI_GUID g = { 0x2B2F68D6, 0x0CD2, 0x44CF, { 0x8E, 0x8B, 0xBB, 0xA2, 0x0B, 0x1B, 0x5B, 0x75 } }; static u8 was[18]; static char s[60]; u64 n = 0, i; EFI_HANDLE *h = 0; int found = 0, k, x, first = 1, dumb = 0; EFI_GUID a = g; u8 *d = usb_d, *f = usb_f, *e = usb_e;
    if (EFI_ERR(BS->LocateHandleBuffer(2, &a, 0, &n, &h)) || !h) n = 0, h = 0;
    for (i = 0; i < n; i++) { UsbIo *u = usb_at(h[i], g); if (!u || f[5] != 0xE0 || f[6] != 1 || f[7] != 1 || f[2]) continue; found++;
        printf(T_SUB "%-12s" T_TEXT "%04x:%04x, revision %x, ends", "Bluetooth", d[8] | d[9] << 8, d[10] | d[11] << 8, d[12] | d[13] << 8); for (k = 0; k < f[4] && k < 8; k++) if (leads((void *)u->Endpoint) && !EFI_ERR(u->Endpoint(u, (u8)k, e))) { x = e[3] & 3; printf(" %02x %s", e[2], x == 2 ? "bulk" : x == 3 ? "interrupt" : "other"); } printf("\n"); }
    { if (!found) printf(T_SUB "%-12s" T_TEXT "the firmware shows none\n", "Bluetooth"); printf(T_SUB "%-12s" T_TEXT "all that the firmware knows (number, class of each part):", "USB"); memset(was, 0, 18);
        for (i = 0; i < n; i++) { UsbIo *u = usb_at(h[i], g); if (!u) { dumb++; continue; }
            if (first || memcmp(was, d, 18)) { printf("\n%-12s%04x:%04x", "", d[8] | d[9] << 8, d[10] | d[11] << 8); memcpy(was, d, 18); s[0] = 0; if (leads((void *)u->String)) usb_name(u, was[15], s, sizeof s); if (*s) printf(" %s", s); { static const u16 makers[] = { 0x27C6, 0x04F3, 0x06CB, 0x10A5, 0x1C7A, 0x138A, 0x2808 }; for (k = 0; k < 7; k++) if (f[5] == 0xFF && makers[k] == (d[8] | d[9] << 8)) printf(T_HI " (perhaps a fingerprint reader)" T_TEXT); } } printf(" %02x/%02x/%02x", f[5], f[6], f[7]); first = 0; }
        if (dumb) printf("\n%-12s%d more that give no answer", "", dumb); printf("\n"); }
    if (h) BS->FreePool(h); return 1;
}
void pc_model(char *o, int n) { model(o, n); }
int c_hardware(int c, char **v) {
    char b[200]; int bus, d, f, i; u32 r[4]; void cpuid_(u32 leaf, u32 *out);
    model(b, sizeof b); L("PC"); printf("%s\n", b); cpuid_(1, r); L("processor"); printf("%s (%x), %d MB\n", sys.cpu, r[0], (int)(sys.mem_total >> 20)); L("firmware"); printf("%s, sildenOS %s\n", sys.firmware, OS_VERSION);
    L("Firefox"); if (vm_able(b, sizeof b)) printf(T_OK "can run" T_TEXT "\n"); else printf(T_GW "%s" T_TEXT "\n", b);
    for (bus = 0; bus < 32; bus++) for (d = 0; d < 32; d++) for (f = 0; f < 8; f++) {
        u32 id = laihost_pci_readd(0, bus, d, f, 0), cl; if (id == 0xffffffff || !id) { if (!f) break; continue; }
        cl = laihost_pci_readd(0, bus, d, f, 8) >> 16;
        sound_line(bus, d, f, !sys.installer && !sys.safemode);
        if (cl >> 8 == 2 || cl >> 8 == 0x0D) { u32 s = laihost_pci_readd(0, bus, d, f, 0x2C); const char *n = "unknown card"; int ok = 0; for (i = 0; i < (int)(sizeof cards / sizeof *cards); i++) if (cards[i].id == id) n = cards[i].name, ok = cards[i].ok;
            L(cl == 0x0280 || cl >> 8 == 0x0D ? "Wi-Fi" : "network"); printf("%s  %04x:%04x, %04x:%04x, revision %02x%s\n", n, id & 0xffff, id >> 16, s & 0xffff, s >> 16, laihost_pci_readd(0, bus, d, f, 8) & 255, cl != 0x0280 && cl >> 8 != 0x0D ? "" : ok ? T_OK "  works" T_TEXT : T_GW "  no driver yet" T_TEXT); }
        if (!f && !(laihost_pci_readd(0, bus, d, 0, 0x0C) >> 16 & 0x80)) break;
    }
    if (sys.installer || sys.safemode) { printf(T_GW "This start only runs the basics; the installed system shows the rest." T_TEXT "\n"); return 0; }
    { void usbhid_show(void); usbhid_show(); } guarded(bluetooth, 0, "the list of USB devices"); usb_ports(); L("touchpad"); printf("%s\n", touchpad_status()); { void fold_line(char *, int); char b[400]; fold_line(b, sizeof b); L("folding"); printf("%s\n", b); } L("screen"); printf("%s\n", touchscreen_status() ? touchscreen_status() : "no touch screen on I2C"); { const char *touch_seen(void); if (touch_seen()[0]) printf("%-12s%s\n", "", touch_seen()); }
    { char b[300]; void linux_keys(char *, int); const char *kbd_why(void); L("keyboard"); printf("%s\n", kbd_why()); linux_keys(b, sizeof b); L("  Firefox"); printf("%s; ", b); { void vm_late(char *, int); vm_late(b, sizeof b); } printf("%s\n", b); }
    L("PS/2"); printf("%s\n", kbd_mouse_status()); if (kbd_aux_name()[0]) { L(""); printf("%s\n", kbd_aux_name()); }
    { int fan, t = temperature(&fan); L("heat"); if (t >= 0) printf("%d\xc2\xb0""C, ", t); else printf("no sensor, "); if (fan >= 0) printf("fan %d, ", fan); printf("%s\n", fan_kind()); if ((t = gpu_temp()) >= 0) { L("graphics"); printf("%d\xc2\xb0""C\n", t); } board_show(); }
    if (acpi_ready()) { guarded(listed, 0, "hardware"); lai_deadline = 0; } return 0;
}
