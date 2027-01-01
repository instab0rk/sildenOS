/* The look at the sound chip (audio.c plays). "hardware" shows the sound controller, the chip behind it (the codec) and what is connected to its pins, because
 * every laptop is wired differently. The controller is HD Audio: Intel's specification 1.0a, chapters 3, 4 and 7. */
#include "kernel.h"
uint32_t laihost_pci_readd(uint16_t seg, uint8_t b, uint8_t s, uint8_t f, uint16_t o); void laihost_pci_writed(uint16_t seg, uint8_t b, uint8_t s, uint8_t f, uint16_t o, uint32_t v);
enum { GCTL = 0x08, STATESTS = 0x0E, CORBBASE = 0x40, CORBWP = 0x48, CORBRP = 0x4A, CORBCTL = 0x4C, CORBSIZE = 0x4E, RIRBBASE = 0x50, RIRBWP = 0x58, RINTCNT = 0x5A, RIRBCTL = 0x5C, RIRBSIZE = 0x5E, ICOI = 0x60, ICII = 0x64, ICIS = 0x68 };
static volatile u8 *io; static u32 *corb; static volatile u64 *rirb; static int ring, wp, rp, csize, rsize, misses; static u64 page;
#define R8(o) (*(volatile u8 *)(io + (o)))
#define R16(o) (*(volatile u16 *)(io + (o)))
#define R32(o) (*(volatile u32 *)(io + (o)))
static int until(int o, u32 mask, u32 want, int ms) { u64 t = ticks_ms(); do { if ((R32(o) & mask) == want) return 1; BS->Stall(20); } while (ticks_ms() - t <= (u64)ms); return 0; }
/* the two rings in memory: commands to the codecs, and their answers. The controller fetches and writes them by itself */
static int entries(int o) { int c = R8(o) >> 4; R8(o) = (R8(o) & 0xFC) | (c & 4 ? 2 : c & 2 ? 1 : 0); return c & 4 ? 256 : c & 2 ? 16 : 2; }
static int rings(void) {
    u64 t, a = 0xFFFFFFFF; if (EFI_ERR(BS->AllocatePages(1, 2, 1, &a))) return 0; page = a; memset((void *)a, 0, 4096); corb = (u32 *)a; rirb = (u64 *)(a + 2048);
    R8(CORBCTL) = 0; R8(RIRBCTL) = 0; for (t = ticks_ms(); (R8(CORBCTL) & 2 || R8(RIRBCTL) & 2) && ticks_ms() - t < 20; ) BS->Stall(20);
    csize = entries(CORBSIZE); rsize = entries(RIRBSIZE); R32(CORBBASE) = (u32)a; R32(CORBBASE + 4) = 0; R32(RIRBBASE) = (u32)a + 2048; R32(RIRBBASE + 4) = 0;
    R16(CORBWP) = 0; R16(CORBRP) = 0x8000; for (t = ticks_ms(); !(R16(CORBRP) & 0x8000) && ticks_ms() - t < 5; ) BS->Stall(20); R16(CORBRP) = 0; for (t = ticks_ms(); R16(CORBRP) & 0x8000 && ticks_ms() - t < 5; ) BS->Stall(20);
    R16(RIRBWP) = 0x8000; R16(RINTCNT) = 1; wp = rp = 0; R8(CORBCTL) = 2; R8(RIRBCTL) = 3; return 1;                /* 3: also mark every answer, or some controllers wait after the first one. No interrupt comes of it, those are off (INTCTL) */
}
static int ask(int codec, int node, u32 verb, u32 *o) {              /* verb: 20 bits, with what belongs to it */
    u32 c = (u32)codec << 28 | (u32)node << 20 | verb; u64 t = ticks_ms(); if (misses > 3) return 0;
    if (ring) {
        wp = (wp + 1) % csize; corb[wp] = c; R16(CORBWP) = wp;
        do { if ((R16(RIRBWP) & 0xff) != rp) { u64 a; rp = (rp + 1) % rsize; a = rirb[rp]; R8(RIRBCTL + 1) = 5; if (a >> 36 & 1) continue; *o = (u32)a; return 1; } BS->Stall(10); } while (ticks_ms() - t < 20); misses++; return 0;      /* bit 4 of the second half: nobody asked for that */
    }
    if (!until(ICIS, 1, 0, 5)) { misses++; return 0; } R32(ICIS) = 2; R32(ICOI) = c; R32(ICIS) = 1; if (!until(ICIS, 3, 2, 10)) { misses++; return 0; } *o = R32(ICII); return 1;
}
static const struct { u32 id; const char *name; } codecs[] = { { 0x10EC0287, "Realtek ALC287" }, { 0x10EC0257, "Realtek ALC257" }, { 0x10EC0256, "Realtek ALC256" }, { 0x10EC0236, "Realtek ALC236" }, { 0x10EC0245, "Realtek ALC245" }, { 0x10EC0285, "Realtek ALC285" }, { 0x10EC0295, "Realtek ALC295" }, { 0x10EC0269, "Realtek ALC269" }, { 0x10EC0274, "Realtek ALC274" }, { 0x10EC0294, "Realtek ALC294" } };
static const char *codec_name(u32 id) { int i; for (i = 0; i < (int)(sizeof codecs / sizeof *codecs); i++) if (codecs[i].id == id) return codecs[i].name; i = id >> 16; return i == 0x10EC ? "Realtek" : i == 0x14F1 ? "Conexant" : i == 0x1013 ? "Cirrus Logic" : i == 0x1002 ? "AMD, for HDMI" : i == 0x8086 ? "Intel, for HDMI" : i == 0x10DE ? "NVIDIA, for HDMI" : i == 0x1AF4 ? "QEMU (an emulator)" : "unknown"; }
/* the pins: what the maker of the PC says is connected (configuration default, 7.3.3.31), and node numbers for the driver */
static void codec(int c) {
    static const char *const dev[] = { "line out", "speaker", "headphones", "CD", "SPDIF", "digital out", "modem", "modem", "line in", "aux", "microphone", "telephone", "SPDIF in", "digital in", "?", "other" };
    u32 id, sub, r, w, d; int f, f1, n, n1, x = 12; char b[60]; if (!ask(c, 0, 0xF0000, &id) || !ask(c, 0, 0xF0004, &r)) { printf(T_SUB "%-12s" T_GW "number %d does not answer" T_TEXT "\n", "", c); return; }
    for (f = r >> 16 & 255, f1 = f + (r & 255); f < f1; f++) {
        if (!ask(c, f, 0xF0005, &r) || (r & 255) != 1) continue; ask(c, f, 0x70500, &w); sub = 0; ask(c, f, 0xF2000, &sub); printf(T_SUB "%-12s" T_TEXT "%s  %04x:%04x, %04x:%04x\n%12s", "", codec_name(id), id >> 16, id & 0xffff, sub >> 16, sub & 0xffff, ""); if (!ask(c, f, 0xF0004, &r)) break;
        for (n = r >> 16 & 255, n1 = n + (r & 255); n < n1; n++) {
            if (!ask(c, n, 0xF0009, &w)) break; if ((w >> 20 & 15) != 4 || !ask(c, n, 0xF1C00, &d) || d >> 30 == 1) continue;             /* 4: a pin; 1: nothing is connected */
            snprintf(b, sizeof b, "%s %02x%s  ", dev[d >> 20 & 15], n, d >> 30 == 2 ? " (built in)" : ""); if (x + (int)strlen(b) > 78) printf("\n%12s", ""), x = 12; printf("%s", b); x += (int)strlen(b);
        }
        printf(x == 12 ? "no pins\n" : "\n");
    }
}
/* one controller: switched on, asked, and left as it was */
static void controller(int b, int d, int f) {
    u32 cmd = laihost_pci_readd(0, b, d, f, 4), lo = laihost_pci_readd(0, b, d, f, 0x10), hi = lo & 4 ? laihost_pci_readd(0, b, d, f, 0x14) : 0, was, pm = 0, pmv = 0; int i, n = 0, there; u64 at = (u64)hi << 32 | (lo & ~15u); if (lo & 1 || !at) { printf(T_SUB "%-12s" T_GW "the firmware gave it no address" T_TEXT "\n", ""); return; }
    if (cmd >> 20 & 1) for (i = laihost_pci_readd(0, b, d, f, 0x34) & 0xFC; i && n++ < 48; i = laihost_pci_readd(0, b, d, f, i) >> 8 & 0xFC) if ((laihost_pci_readd(0, b, d, f, i) & 255) == 1) { pm = i + 4; break; }
    if (pm && (pmv = laihost_pci_readd(0, b, d, f, pm)) & 3) { laihost_pci_writed(0, b, d, f, pm, pmv & 0x7FFC); sleep_ms(12); laihost_pci_writed(0, b, d, f, 0x10, lo); if (lo & 4) laihost_pci_writed(0, b, d, f, 0x14, hi); }        /* asleep: some forget their address then */
    laihost_pci_writed(0, b, d, f, 4, (cmd & 0xffff) | 6); io = (volatile u8 *)at; misses = 0; was = R32(GCTL); if (was == 0xffffffff) { printf(T_SUB "%-12s" T_GW "it does not answer" T_TEXT "\n", ""); goto out; }
    if (!(was & 1)) { R32(GCTL) = 1; if (!until(GCTL, 1, 1, 50)) { printf(T_SUB "%-12s" T_GW "it does not start" T_TEXT "\n", ""); goto out; } }
    else if (!R16(STATESTS)) { R32(GCTL) = was & ~1u; until(GCTL, 1, 0, 50); BS->Stall(200); R32(GCTL) = 1; until(GCTL, 1, 1, 50); }                 /* started by the firmware: which codecs there are is only said after a reset */
    sleep_ms(5); there = R16(STATESTS) & 0x7fff; ring = 0; for (i = 0; i < 15 && !(there >> i & 1); i++); if (i < 15) { u32 id; if (!ask(i, 0, 0xF0000, &id)) misses = 0, ring = rings(); }      /* one by one; the rings only for a controller that cannot do that: they need memory that the firmware has given to it (audio.c) */
    if (!there) printf(T_SUB "%-12s" T_GW "no codec answers" T_TEXT "\n", ""); for (i = 0; i < 15; i++) if (there >> i & 1) codec(i); klog("sound: codecs %x, %s\n", there, ring ? "rings" : "one by one");
    if (page) { u64 t = ticks_ms(); R8(CORBCTL) = 0; R8(RIRBCTL) = 0; while ((R8(CORBCTL) & 2 || R8(RIRBCTL) & 2) && ticks_ms() - t < 20) BS->Stall(20); }
    if (!(was & 1)) { R32(GCTL) = 0; until(GCTL, 1, 0, 50); }
out: laihost_pci_writed(0, b, d, f, 4, cmd & 0xffff); if (page) BS->FreePages(page, 1); page = 0; if (pm && pmv & 3) laihost_pci_writed(0, b, d, f, pm, pmv & 0x7FFF);
}
void sound_line(int b, int d, int f, int ask_it) {                    /* from hardware.c, for every device of the class "multimedia" */
    u32 id = laihost_pci_readd(0, b, d, f, 0), s = laihost_pci_readd(0, b, d, f, 0x2C), c = laihost_pci_readd(0, b, d, f, 8); int hda = c >> 16 == 0x0403; if (c >> 24 != 4) return;
    printf(T_SUB "%-12s" T_TEXT "%s  %04x:%04x, %04x:%04x, revision %02x%s\n", "sound", hda ? "HD Audio" : id == 0x15E21022 ? "AMD audio processor" : "another kind", id & 0xffff, id >> 16, s & 0xffff, s >> 16, c & 255, ""); int pass_has(int bdf); if (hda && ask_it && !pass_has(b << 8 | d << 3 | f)) { int audio_aside(void), was = audio_aside(); void audio_again(int was); controller(b, d, f); audio_again(was); }
}
