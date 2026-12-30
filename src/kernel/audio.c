/* Sound: the driver for HD Audio (Intel's specification 1.0a; the numbers in brackets are its sections), what is played at the moment, and the volume.
 * The controller plays a ring of memory by itself, 1.3 seconds long. tick() keeps the next part of it filled; everything that is on is added up there. What
 * lies ahead can be written again at any time, because a sound knows at which moment of the ring's time it began: so the volume works at once.
 * While Linux runs, its cores do that too (audio_pump): then sound goes on also when the main core has to wait for a disk.
 * sound.c is the look at the hardware, without playing. */
#include "kernel.h"
#define MINIMP3_IMPLEMENTATION
#define MINIMP3_NO_SIMD
#define MINIMP3_ONLY_MP3
#include "../web/lib/minimp3.h"
uint32_t laihost_pci_readd(uint16_t seg, uint8_t b, uint8_t s, uint8_t f, uint16_t o); void laihost_pci_writed(uint16_t seg, uint8_t b, uint8_t s, uint8_t f, uint16_t o, uint32_t v); int utf8_next(const char **s);
enum { RATE = 48000, RING = 65536, PAGES = RING * 4 / 4096, SOON = 1200, AHEAD = RATE * 6 / 5 };      /* in frames of two times 16 bits */
enum { GCAP = 0, GCTL = 8, STATESTS = 0x0E, INTCTL = 0x20, ICOI = 0x60, ICII = 0x64, ICIS = 0x68, CORBBASE = 0x40, CORBWP = 0x48, CORBRP = 0x4A, CORBCTL = 0x4C, CORBSIZE = 0x4E, RIRBBASE = 0x50, RIRBWP = 0x58, RINTCNT = 0x5A, RIRBCTL = 0x5C, RIRBSIZE = 0x5E };
static volatile u8 *io; static int sd, state; static char why[120] = "not started yet"; static u32 *corb; static volatile u64 *rirb; static int ring, wp, rp, csize, rsize, misses;      /* state: 1 works, 2 cannot */
#define R8(o) (*(volatile u8 *)(io + (o)))
#define R16(o) (*(volatile u16 *)(io + (o)))
#define R32(o) (*(volatile u32 *)(io + (o)))
void line_flush(void *p); asm(".text\n.globl line_flush\nline_flush:\n clflush (%rcx)\n ret\n");
static void flushed(void *p, int n) { u8 *q = (u8 *)((u64)p & ~63ull), *e = (u8 *)p + n; for (; q < e; q += 64) line_flush(q); __asm__("mfence"); }      /* some controllers do not look into the processor's caches */
static int until(int o, u32 mask, u32 want, int ms) { u64 t = ticks_ms(); do { if ((R32(o) & mask) == want) return 1; BS->Stall(20); } while (ticks_ms() - t <= (u64)ms); return 0; }
/* The memory that the controller reads and writes. The firmware has to give it: on newer laptops a guard (the IOMMU) lets a device only at what was given to that device, and
 * whatever else it asks for comes back as rubbish. Up to 1.46 it was any memory at all: so a Yoga 6 played rubbish, very loud, in place of the sound and even of silence.
 * dev() is an address as the controller sees it */
typedef struct { void *a[9]; EFI_STATUS (*Map)(void *, int op, void *host, u64 *bytes, u64 *dev, void **mapping); EFI_STATUS (*Unmap)(void *, void *mapping); EFI_STATUS (*Allocate)(void *, int type, int memtype, u64 pages, void **host, u64 attr);
    EFI_STATUS (*Free)(void *, u64 pages, void *host); void *Flush; EFI_STATUS (*Where)(void *, u64 *seg, u64 *bus, u64 *dev, u64 *fn); EFI_STATUS (*Attributes)(void *, int op, u64 attr, u64 *result); } PciIo;
static PciIo *gave; static u8 *mem; static u64 seen_at; static void *mapping; static i16 *buf; static u32 *bdl;
static u64 dev(const void *p) { return seen_at + ((const u8 *)p - mem); }
static void mem_back(void) { if (!mem) return; gave->Unmap(gave, mapping); gave->Free(gave, PAGES + 2, mem); mem = 0; buf = 0; bdl = corb = 0; }
static int mem_get(int b, int d, int f) {
    EFI_GUID g = {0x4cf5b200,0x68b8,0x4ca5,{0x9e,0xec,0xb2,0x3e,0x3f,0x50,0x02,0x9a}}; EFI_HANDLE *h; u64 n = 0, i, w[4], bytes = (u64)(PAGES + 2) * 4096, ok = 0; void *p = 0; mem_back(); gave = 0; if (EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) return 0;
    for (i = 0; i < n && !gave; i++) { PciIo *q = proto(h[i], g); if (q && !EFI_ERR(q->Where(q, w, w + 1, w + 2, w + 3)) && !w[0] && w[1] == (u64)b && w[2] == (u64)d && w[3] == (u64)f) gave = q; } BS->FreePool(h); if (!gave) return 0;
    if (!EFI_ERR(gave->Attributes(gave, 4, 0, &ok))) gave->Attributes(gave, 2, ok & 0x600, 0);      /* memory and bus master */
    if (EFI_ERR(gave->Allocate(gave, 0, 4, PAGES + 2, &p, 0)) || !p) return 0; if (EFI_ERR(gave->Map(gave, 2, p, &bytes, &seen_at, &mapping))) { gave->Free(gave, PAGES + 2, p); return 0; }
    mem = p; if (bytes < (u64)(PAGES + 2) * 4096) { mem_back(); return 0; } memset(mem, 0, bytes); buf = (i16 *)mem; bdl = (u32 *)(mem + PAGES * 4096); corb = bdl + 1024;
#ifdef AUDIO_BADMEM                                                  /* tests/vm/soundoff.py: a guard that lets it at nothing */
    seen_at += 1ull << 31;
#endif
    return 1;
}

/* ---- asking the codec (4.4): two rings in memory, or one by one ---- */
static int entries(int o) { int c = R8(o) >> 4; R8(o) = (R8(o) & 0xFC) | (c & 4 ? 2 : c & 2 ? 1 : 0); return c & 4 ? 256 : c & 2 ? 16 : 2; }
static int rings(void) {
    u64 t; if (!corb) return 0; memset(corb, 0, 4096); rirb = (u64 *)((u8 *)corb + 2048); flushed(corb, 4096);
    R8(CORBCTL) = 0; R8(RIRBCTL) = 0; for (t = ticks_ms(); (R8(CORBCTL) & 2 || R8(RIRBCTL) & 2) && ticks_ms() - t < 20; ) BS->Stall(20);
    csize = entries(CORBSIZE); rsize = entries(RIRBSIZE); R32(CORBBASE) = (u32)dev(corb); R32(CORBBASE + 4) = (u32)(dev(corb) >> 32); R32(RIRBBASE) = (u32)dev(corb) + 2048; R32(RIRBBASE + 4) = (u32)(dev(corb) >> 32);
    R16(CORBWP) = 0; R16(CORBRP) = 0x8000; for (t = ticks_ms(); !(R16(CORBRP) & 0x8000) && ticks_ms() - t < 5; ) BS->Stall(20); R16(CORBRP) = 0; for (t = ticks_ms(); R16(CORBRP) & 0x8000 && ticks_ms() - t < 5; ) BS->Stall(20);
    R16(RIRBWP) = 0x8000; R16(RINTCNT) = 1; wp = rp = 0; R8(CORBCTL) = 2; R8(RIRBCTL) = 3; return 1;
}
static int cad;                                                     /* the codec's number */
static u32 ask(int node, u32 verb) {                                /* 20 bits: the verb and what belongs to it. 0 when nobody answers */
    u32 c = (u32)cad << 28 | (u32)node << 20 | verb; u64 t = ticks_ms(); if (misses > 5) return 0;
    if (ring) {
        wp = (wp + 1) % csize; corb[wp] = c; flushed(corb + wp, 4); R16(CORBWP) = wp;
        do { if ((R16(RIRBWP) & 0xff) != rp) { u64 a; rp = (rp + 1) % rsize; line_flush((void *)(rirb + rp)); __asm__("mfence"); a = rirb[rp]; R8(RIRBCTL + 1) = 5; if (a >> 36 & 1) continue; misses = 0; return (u32)a; } BS->Stall(5); } while (ticks_ms() - t < 20); misses++; return 0;
    }
    if (!until(ICIS, 1, 0, 5)) { misses++; return 0; } R32(ICIS) = 2; R32(ICOI) = c; R32(ICIS) = 1; if (!until(ICIS, 3, 2, 10)) { misses++; return 0; } misses = 0; return R32(ICII);
}
static u32 param(int node, int p) { return ask(node, 0xF0000 | p); }

/* ---- the way through the codec (7.3): from every connector backwards to a converter (DAC) ---- */
enum { LINE, SPEAKER, PHONES }; static struct { int node, kind, dac, caps, plugged; } out[8]; static int nout, afg, plugged; static u32 codec_id;
static int conns(int node, int *l, int max) {
    u32 k = param(node, 0x0E), a = 0; int n = k & 127, wide = k >> 7 & 1, per = wide ? 2 : 4, bits = wide ? 16 : 8, top = 1 << (bits - 1), i, m = 0, before = 0;
    for (i = 0; i < n && m < max; i++) { int e; if (i % per == 0) a = ask(node, 0xF0200 | i); e = a >> (i % per * bits) & ((1 << bits) - 1); if (e & top && i) { for (e &= top - 1; before < e && m < max; ) l[m++] = ++before; } else l[m++] = before = e & (top - 1); } return m;
}
static void amp(int node, u32 cap, int in, int index) {             /* at 0 dB: the volume is done here, in the numbers */
    u32 c; if (!(cap >> (in ? 1 : 2) & 1)) return; c = param(cap >> 3 & 1 ? node : afg, in ? 0x0D : 0x12); ask(node, 0x30000 | (in ? 0x4000 : 0x8000) | 0x3000 | index << 8 | (c & 0x7f));
}
enum { NORMAL, RESET, PLAIN, OTHER, NOAMP, HOWS }; static int how;           /* as Linux does it; for looking into trouble (way= in /system/sound.cfg): after a reset of the codec, without touching the maker's registers, the speakers on the other converter, the switch for outer amplifiers off */
static int way(int node, int depth) {                               /* the converter that it found, and everything on the way there is opened */
    int l[32], n, i, k, t; u32 cap = param(node, 9); t = cap >> 20 & 15; if (cap >> 9 & 1) return 0; if (t == 0) { amp(node, cap, 0, 0); return node; } if (depth > 6 || (depth && t != 2 && t != 3)) return 0;
    n = conns(node, l, 32); for (int q = 0; q < n; q++) if (i = how == OTHER && !depth && n > 1 ? (q + 1) % n : q, (k = way(l[i], depth + 1))) { if (cap >> 10 & 1) ask(node, 0x70500); if (t != 2 && n > 1) ask(node, 0x70100 | i); if (t == 2) for (int j = 0; j < n; j++) if (j != i) ask(node, 0x37080 | j << 8); if (depth) amp(node, cap, 1, i); amp(node, cap, 0, 0); return k; } return 0;
}
/* What Linux sets in Realtek's codecs before it uses them (alc_fill_eapd_coef and alc256_init in patch_realtek.c): registers behind node 20 that no node tells of. The
 * important one is 36: a hidden way from the input for the PC's beeps straight to the speakers, amplified and past every mute, so noise on that input is heard */
static int coefx(int node, int i) { ask(node, 0x50000 | i); return (int)(ask(node, 0xC0000) & 0xffff); }
static void coefx_set(int node, int i, int off, int on) { int v = coefx(node, i); if (misses) return; ask(node, 0x50000 | i); ask(node, 0x40000 | (((v & ~off) | on) & 0xffff)); }
static int coef(int i) { return coefx(0x20, i); } static void coef_set(int i, int off, int on) { coefx_set(0x20, i, off, on); }
/* ALC256, 257 and their like: register 36 as Linux writes it. After a reset it is 3717, which amplifies what the input for beeps picks up and gives it to the speakers, past volume and mute
 * (Documentation/sound/hd-audio/realtek-pc-beep.rst). So it is looked at again whenever something begins to play */
enum { QUIET36 = 0x5757 }; static u32 relost; static int like256(void) { int id = codec_id & 0xffff; return codec_id >> 16 == 0x10EC && (id == 0x230 || id == 0x236 || id == 0x256 || id == 0x257); }
static void hidden(int first) { int i; if (how == PLAIN || !like256()) return; for (i = 0; i < 3 && coef(0x36) != QUIET36 && !misses; i++) { if (!first) relost++; coef_set(0x36, 0xffff, QUIET36); } }
static void realtek(void) {
    int id = codec_id & 0xffff; if (codec_id >> 16 != 0x10EC) return; ask(afg, 0x70A00);                        /* no beeps of its own */
    switch (id) {
    case 0x225: case 0x295: case 0x299: coef_set(0x67, 0xf000, 0x3000);
    case 0x215: case 0x236: case 0x245: case 0x256: case 0x257: case 0x285: case 0x289: coef_set(0x36, 1 << 13, id == 0x236 || id == 0x256 || id == 0x257 ? 1 << 5 : 0);
    case 0x230: case 0x233: case 0x235: case 0x255: case 0x282: case 0x283: case 0x286: case 0x288: case 0x298: case 0x300: coef_set(0x10, 1 << 9, 0); break;
    case 0x287: coef_set(0x10, 1 << 9, 0); coef_set(8, 0xffff, 0x4ab7); break;
    case 0x280: case 0x284: case 0x290: case 0x292: coef_set(4, 1 << 15, 0); break; case 0x293: coef_set(0xa, 1 << 13, 0); break;
    case 0x234: case 0x274: coef_set(0x6e, 0xffff, 0x0c25); case 0x294: case 0x700: case 0x701: case 0x703: case 0x711: coef_set(0x10, 1 << 15, 0); break; }
    if (like256()) { coef_set(0x46, 3 << 12, 0); coefx_set(0x53, 2, 0, 0x8000); coefx_set(0x53, 2, 0x8000, 0); coefx_set(0x57, 4, 7, 4); hidden(1); }
}
static void wake(int node) { u64 t = ticks_ms(); ask(node, 0x70500); while (!misses && (ask(node, 0xF0500) >> 4 & 15) && ticks_ms() - t < 300) sleep_ms(2); }      /* what is written while it still wakes up may be lost */
static void converters(void) { int i; for (i = 0; i < nout; i++) { ask(out[i].dac, 0x20011); ask(out[i].dac, 0x70610); } }      /* 48 kHz, 16 bits, two channels; stream 1 */
/* Realtek's chips made loud noise on a Yoga 6 up to 1.45, because the chip read the wrong memory. That is right since, and start_one() still tries the memory out before anything is played.
 * From 1.46 to 1.77 they stayed off until "sound on"; now they are on like all others, quiet to begin with. "sound off" keeps them off, untouched, and "sound on" then tries them out in two short steps. */
static int allowed = 1, look; static const char OFFNOTE[] = "it was switched off (sound on tries it out, a quarter of a second at a time)";
static int open_codec(void) {
    u32 r = param(0, 4); int f = r >> 16 & 255, fe = f + (r & 255), n, ne, i; codec_id = param(0, 0); nout = 0; afg = 0; if (codec_id >> 16 == 0x10EC && !allowed && !look) return 0;
    for (; f < fe && !afg; f++) if ((param(f, 5) & 127) == 1) afg = f; if (!afg) return 0; if (look) { wake(afg); return 1; } if (how == RESET) { ask(afg, 0x7FF00); sleep_ms(100); ask(afg, 0x7FF00); sleep_ms(200); } wake(afg); sleep_ms(30); if (how != PLAIN) realtek(); r = param(afg, 4);
    for (n = r >> 16 & 255, ne = n + (r & 255); n < ne && nout < 8; n++) {
        u32 cap = param(n, 9), pin, d; int kind, dac; if ((cap >> 20 & 15) != 4 || cap >> 9 & 1) continue; ask(n, 0x70700); pin = param(n, 0x0C); d = ask(n, 0xF1C00); if (!(pin >> 4 & 1) || d >> 30 == 1) continue; kind = d >> 20 & 15; if (kind > PHONES) continue;
        if (cap >> 10 & 1) ask(n, 0x70500); if (!(dac = way(n, 0))) continue; if (pin >> 16 & 1) ask(n, how == NOAMP ? 0x70C00 : 0x70C02); out[nout].node = n; out[nout].kind = kind; out[nout].dac = dac; out[nout++].caps = pin;
    }
    for (i = 0; i < nout; i++) wake(out[i].dac); converters();
    return nout;
}
static void jacks(int first) {                                      /* headphones in: the speakers are quiet */
    int i, on = 0; for (i = 0; i < nout; i++) if (out[i].kind == PHONES && out[i].caps >> 2 & 1) { out[i].plugged = ask(out[i].node, 0xF0900) >> 31; on |= out[i].plugged; }
    { static int said; int twice = on == said; said = on; if (!first && !twice) return; }      /* asked twice: one wrong answer must not switch the speakers off and on */
    if (!first && on == plugged) return; plugged = on; for (i = 0; i < nout; i++) ask(out[i].node, 0x70700 | (out[i].kind == PHONES ? 0xC0 : on && out[i].kind == SPEAKER ? 0 : 0x40)); klog("sound: %s\n", on ? "headphones" : "speakers");
}

/* ---- the controller ---- */
static int air; static i16 *wired, *airbuf; static int was_state, other = 30;      /* air: it goes to headphones over Bluetooth, and no chip is touched. The ring is only memory then, and the clock says what is heard. other: the volume of whichever of the two is not in use: what suits the room is too much for the ears */
static void stream_stop(void) { if (air) return; R32(sd) = R32(sd) & ~2u; until(sd, 2, 0, 20); }
static int stream_set(void) {                                       /* 3.3.35 and on */
    int i; stream_stop(); R8(sd) = 1; if (!until(sd, 1, 1, 20)) return 0; R8(sd) = 0; if (!until(sd, 1, 0, 20)) return 0;
    for (i = 0; i < 16; i++) { u64 a = dev(buf) + i * (RING * 4 / 16); bdl[i * 4] = (u32)a; bdl[i * 4 + 1] = (u32)(a >> 32); bdl[i * 4 + 2] = RING * 4 / 16; bdl[i * 4 + 3] = 0; } flushed(bdl, 256);
    R32(sd + 0x18) = (u32)dev(bdl); R32(sd + 0x1C) = (u32)(dev(bdl) >> 32); R32(sd + 8) = RING * 4; R16(sd + 0x0C) = 15; R16(sd + 0x12) = 0x0011; R8(sd + 2) = 0x10; R8(sd + 3) = 0x1C; return 1;
}
static u32 ctl_, sub_; static int at_b, at_d, at_f;
static int looked; static void facts(void);
static int start_one(int b, int d, int f) {
    u32 cmd = laihost_pci_readd(0, b, d, f, 4), lo = laihost_pci_readd(0, b, d, f, 0x10), hi = lo & 4 ? laihost_pci_readd(0, b, d, f, 0x14) : 0, id = laihost_pci_readd(0, b, d, f, 0), v, there; int i, n = 0; u64 at = (u64)hi << 32 | (lo & ~15u); if (lo & 1 || !at) return 0;
    if (cmd >> 20 & 1) for (i = laihost_pci_readd(0, b, d, f, 0x34) & 0xFC; i && n++ < 48; i = v >> 8 & 0xFC) { v = laihost_pci_readd(0, b, d, f, i); if ((v & 255) != 1) continue; v = laihost_pci_readd(0, b, d, f, i + 4); if (v & 3) { laihost_pci_writed(0, b, d, f, i + 4, v & 0x7FFC); sleep_ms(12); laihost_pci_writed(0, b, d, f, 0x10, lo); if (lo & 4) laihost_pci_writed(0, b, d, f, 0x14, hi); } break; }
    laihost_pci_writed(0, b, d, f, 4, (cmd & 0xffff) | 6); if ((id & 0xffff) == 0x1022 || (id & 0xffff) == 0x1002) { v = laihost_pci_readd(0, b, d, f, 0x40); laihost_pci_writed(0, b, d, f, 0x40, (v & ~0x70000u) | 0x20000); }      /* AMD: register 42 says whether it looks into the caches */
    at_b = b; at_d = d; at_f = f; ctl_ = id; sub_ = laihost_pci_readd(0, b, d, f, 0x2C); io = (volatile u8 *)at; misses = 0; if (R32(GCTL) == 0xffffffff) return 0; R32(INTCTL) = 0; R32(GCTL) = R32(GCTL) & ~1u; if (!until(GCTL, 1, 0, 100)) return 0; BS->Stall(200); R32(GCTL) = R32(GCTL) | 1; if (!until(GCTL, 1, 1, 100)) return 0;
    if (!mem_get(b, d, f) && !look) { strcpy(why, "the firmware gives the sound chip no memory"); return 0; } sleep_ms(5); there = R16(STATESTS) & 0x7fff; if (!there) { sprintf(why, "the controller %04x:%04x has no codec that answers", id & 0xffff, id >> 16); return 0; }
    ring = rings(); for (cad = 0; !(there >> cad & 1); cad++); if (!param(0, 0)) ring = 0, misses = 0;
    if (!ring && !look) { strcpy(why, "the sound chip cannot read what is meant for it, so it would only make noise"); return 0; }      /* the commands went through the same memory as the sound does. When that does not work, nothing may be played */
    for (cad = 0; cad < 15; cad++) if (there >> cad & 1 && open_codec()) { if (look) { facts(); looked++; continue; } if (!(R16(GCAP) >> 12)) continue; sd = 0x80 + 0x20 * (R16(GCAP) >> 8 & 15); jacks(1); if (stream_set()) return 1; }
    if (codec_id >> 16 == 0x10EC && !allowed) strcpy(why, OFFNOTE); else sprintf(why, "no speakers or headphones on the codec %08x", codec_id); return 0;
}
/* a controller without speakers, such as the one for HDMI, must not go on reading the memory that the next one gets */
static void let_go(void) { u64 t; if (!io || R32(GCTL) == 0xffffffff) return; R8(CORBCTL) = 0; R8(RIRBCTL) = 0; for (t = ticks_ms(); (R8(CORBCTL) & 2 || R8(RIRBCTL) & 2) && ticks_ms() - t < 20; ) BS->Stall(20); R32(GCTL) = R32(GCTL) & ~1u; until(GCTL, 1, 0, 50); if (!until(GCTL, 1, 0, 1)) return; mem_back(); }      /* it stands still: the memory may go */
static void look_up(void);
static int start(void *a) {
    int b, d, f; strcpy(why, "this PC has no HD Audio controller"); look_up();
    for (b = 0; b < 32; b++) for (d = 0; d < 32; d++) for (f = 0; f < 8; f++) { u32 id = laihost_pci_readd(0, b, d, f, 0); if (id == 0xffffffff || !id) { if (!f) break; continue; } if (laihost_pci_readd(0, b, d, f, 8) >> 16 == 0x0403) { io = 0; if (start_one(b, d, f)) return 1; let_go(); if (!look && !strcmp(why, OFFNOTE)) return 0; } if (!f && !(laihost_pci_readd(0, b, d, 0, 0x0C) >> 16 & 0x80)) break; } return 0;
}
static int ready(void) {
    if (!state) { u64 t = ticks_ms(); if (sys.safemode || sys.installer) { strcpy(why, "not in this start"); return 0; } state = guarded(start, 0, "sound") == 1 ? 1 : 2; if (state == 1) klog("sound: codec %08x, %d ways out, %d ms\n", codec_id, nout, (int)(ticks_ms() - t)); else klog("sound: %s\n", why); } return state == 1;
}
int audio_on(void) { return state == 1; }

/* ---- what is played ---- */
typedef struct { i16 *pcm; volatile int n, done; int rate, ch, own, job, quit; i64 from; char name[80]; } Src; enum { MOST = 8 };      /* n: frames that are there; done: no more will come; from: when it began */
static Src *src[MOST]; static i64 now_, till; static int running, volume = 25, muted; static u64 quiet, jack_at; static Src *song; static i64 paused;      /* now_: what is heard, till: written up to here; in frames */
/* one thread at a time; the one that has it may take it again */
int xchg_(volatile int *p, int v); void pause_(void); static volatile int lk, lk_by = -1; static int lk_n;
static int hold(int wait) { int me = thread_id(); if (lk_by == me) { lk_n++; return 1; } while (xchg_(&lk, 1)) { if (!wait) return 0; pause_(); } lk_by = me; lk_n = 1; return 1; }
static void let(void) { if (!--lk_n) lk_by = -1, xchg_(&lk, 0); }
static int gain(void) { return muted ? 0 : volume * volume * 65536 / 10000; }
static void drop(Src *s) { int i; if (s->job >= 0) { s->quit = 1; task_join(s->job); } hold(1); for (i = 0; i < MOST; i++) if (src[i] == s) src[i] = 0; if (s == song) song = 0, paused = 0; let(); if (s->own) free(s->pcm); free(s); }
/* what comes in little by little: Firefox, through vmdev.c. 48 kHz, two channels. w: frames that came, h: frames that were heard, from: when the first one is heard */
enum { LIVE = 65536 }; typedef struct { i16 *r; i64 w, h, from, cut, join, end; int on; u64 t; } Live; static Live live_[2];
#define L (*l_)                                                      /* 0: programs of lx.c, so Firefox; 1: the Linux of vm.c, so Steam. Both can play at once */
#define EACH(l) Live *l; for (l = live_; l < live_ + 2; l++)
#define LIVES (live_[0].on || live_[1].on)
/* a hole: it fades out before frame cut and in from frame join on. end: after a stop, until when the last bit fades out */
enum { SOFT = 240 }; static u32 holes, odd, slowest; static u64 last_at;
static void mix(i64 a, i64 e) {
    int k, g = gain(); static int sum[2048];
    while (a < e) {
        int at = (int)(a % RING), n = (int)(e - a), i; if (n > 1024) n = 1024; if (n > RING - at) n = RING - at; memset(sum, 0, n * 8);
        for (k = 0; k < MOST; k++) {
            Src *s = src[k]; u64 step, p; int have, c; if (!s || (s == song && paused)) continue; have = s->n; c = s->ch; step = ((u64)s->rate << 32) / RATE;
            for (i = a < s->from ? (int)(s->from - a) : 0; i < n; i++) { p = (u64)(a + i - s->from) * step; { i64 j = p >> 32; int w = (int)(p >> 17 & 32767), x, y; i16 *q; if (j + 1 >= have) break; q = s->pcm + j * c; x = q[0]; y = q[c - 1]; if (w) x += ((q[c] - x) * w) >> 15, y += ((q[c + c - 1] - y) * w) >> 15; sum[i * 2] += x; sum[i * 2 + 1] += y; } }
        }
        EACH(l_) if (L.on || a < L.end) { i64 j = a - L.from, w = L.on ? L.w : L.cut; for (i = 0; i < n; i++, j++) if (j >= 0 && j < w && j >= L.w - LIVE) { i16 *q = L.r + (j & (LIVE - 1)) * 2; int f = SOFT; if (j >= L.join && j < L.join + SOFT) f = (int)(j - L.join); if (j < L.cut && L.cut - j < f) f = (int)(L.cut - j); sum[i * 2] += q[0] * f / SOFT; sum[i * 2 + 1] += q[1] * f / SOFT; } }
        for (i = 0; i < n * 2; i++) { int x = (int)(((i64)sum[i] * g) >> 16); buf[at * 2 + i] = (i16)(x > 32767 ? 32767 : x < -32768 ? -32768 : x); } flushed(buf + at * 2, n * 4); a += n;
    }
}
static void again(void) { if (running) { i64 a = now_ + SOON; if (a < till) till = a; } }      /* what lies ahead is no longer right */
static i64 length(const Src *s) { return (i64)s->n * RATE / s->rate; }
static void silent(int at, int n) { while (n > 0) { int k = n > RING - at ? RING - at : n; memset(buf + at * 2, 0, k * 4); flushed(buf + at * 2, k * 4); at = 0; n -= k; } }
static i64 until_(void) { i64 e = now_ + AHEAD, h; if (song && !song->done && !paused && (h = song->from + length(song) - 2) < e) e = h; { EACH(l_) if (L.on && L.from + L.w < e) e = L.from + L.w; if (!LIVES) { EACH(l_) if (L.end > e) e = L.end; } } return e < now_ + SOON ? now_ + SOON : e; }      /* not further than the song is decoded */
/* Where the chip is now. Our own clock says it; what the chip says only corrects that, a little at a time. Chips fetch in bursts, some are ahead of what they
 * really have, some give a wrong number now and then: up to 1.40 all of that was believed, and what had been heard was wiped right up to there. So on some
 * laptops the chip fetched zeros in between, thousands of times a second, which is a loud buzz. Now nothing nearer than BEHIND is touched. Only while it runs */
enum { BEHIND = 4000, NEAR = 480 }; static i64 base, wiped; static u64 base_at, off_at; static u32 fifo; static u64 backs; static int off_by, early, late; static u32 jumps;      /* base: the frame at the time base_at. off_by, off_at: how far the chip is away from that, and since when */
#ifdef AUDIO_ODD                                                     /* tests/vm/tone.py: a chip that is ahead, and wrong now and then */
static u32 chip_at(void) { static u32 n; u32 p = R32(sd + 4) + 96 * 4; if (++n % 3000 == 0) p += 2000 * 4; if (n % 1777 == 0) p = 0; return p / 4 % RING; }
#else
static u32 chip_at(void) { return R32(sd + 4) / 4 % RING; }
#endif
static void begins(void) { base = wiped = now_; base_at = last_at = rdtsc_(); off_by = 0; off_at = 0; }      /* the chip starts at frame now_, a multiple of the ring */
static void follow(void) {
    u64 t = rdtsc_(), ms; i64 n, w; int e; if (t < last_at) { if (last_at - t > backs) backs = last_at - t; t = last_at; } ms = (t - last_at) / tsc_ms(); if (ms > slowest) slowest = (u32)ms; last_at = t;
    n = base + (i64)((t - base_at) * 48 / tsc_ms()); if (!air && R8(sd + 3) & 8) fifo++, R8(sd + 3) = 8; e = air ? 0 : (int)(((i64)chip_at() - n) % RING); if (e < 0) e += RING; if (e >= RING / 2) e -= RING;
    if (e > early) early = e; if (e < late) late = e;
    if (e < NEAR && e > -NEAR) { off_at = 0; if (t - base_at > tsc_ms() * 20) n += e / 8, base = n, base_at = t; }
    else { odd++; if (!off_at || e - off_by > NEAR || off_by - e > NEAR) off_at = t, off_by = e; else if (t - off_at > tsc_ms() * 300) { n += e; base = n; base_at = t; off_at = 0; jumps++; } }      /* only what it says for .3 s without a break is true */
    now_ = n; w = n - BEHIND; if (w - wiped >= RING) silent(0, RING), wiped = w, till = 0; else if (w > wiped) silent((int)(wiped % RING), (int)(w - wiped)), wiped = w;      /* what was heard is wiped: if nobody comes here for too long it is quiet, not the same second again and again */
    if (till < now_) till = now_ + SOON / 2;
}
/* what comes next is written. Only while it runs */
static void ahead(void) {
    i64 e; EACH(l_) if (L.on && L.w && L.cut != L.w && L.from + L.w < now_ + SOON) { i64 a = L.from + L.w - SOFT; L.cut = L.w; holes++; if (a < now_ + 200) a = now_ + 200; if (a < till) till = a; }      /* Linux is late: softly down to silence, no crack */
    e = until_(); if (till < e) mix(till, e), till = e;
}
static void tick(void) {
    int i, any = LIVES; if (state != 1) return; if (song && !song->done && song->job >= 0 && task_done(song->job)) song->done = 1; if (running) follow();
    for (i = 0; i < MOST; i++) if (src[i]) { Src *s = src[i]; if (running && !(s == song && paused) && s->done && now_ > s->from + length(s)) { klog("sound: %s has ended\n", s->name); drop(s); } else if (!(s == song && paused)) any = 1; }
    if (any && !running) { memset(buf, 0, RING * 4); flushed(buf, RING * 4); if (!air) { if (!stream_set()) { state = 2; strcpy(why, "the controller does not start the stream"); return; } converters(); hidden(0); jacks(0); } now_ = now_ / RING * RING + RING; for (i = 0; i < MOST; i++) if (src[i] && src[i] != song) src[i]->from = now_ + SOON; else if (src[i]) src[i]->from = now_ + SOON - (src[i]->from < 0 ? -src[i]->from : 0); { EACH(l_) if (L.on) L.from = now_ + SOON - L.h; } till = until_(); mix(now_, till); if (!air) R8(sd) = 2; begins(); running = 1; quiet = 0; }
    if (!running) return;
    ahead(); if (!any) { if (!quiet) quiet = ticks_ms(); if (ticks_ms() - quiet > 1500) { stream_stop(); running = 0; } return; } quiet = 0;
    if (!air && ticks_ms() - jack_at > 700) { jack_at = ticks_ms(); jacks(0); }
}
static void live_now(void) { i64 h; EACH(l_) if (L.on && running) { h = now_ - L.from - (air ? 9600 : 0); if (h > L.w) h = L.w; if (h > L.h) L.h = h; } }
static int in_tick; static u64 ticked; static void jingle_tick(void);
void audio_tick(void) { if (in_tick || state != 1 || thread_id()) return; jingle_tick(); in_tick = 1; ticked = ticks_ms(); hold(1); tick(); live_now(); let(); in_tick = 0; }
void audio_pump(void) { if (!running || state != 1 || !hold(0)) return; if (running) follow(), ahead(), live_now(); let(); }      /* on any thread: nothing in it needs the firmware */
void audio_wait(void) { if (running && !in_tick && ticks_ms() - ticked > 150) audio_tick(); }      /* from check_break(): something else takes long */
int audio_busy(void) { return running; }
void audio_air(int on); void audio_off(void) { int i; if (air && !thread_id()) audio_air(0); if (state != 1 || thread_id()) return; hold(1); stream_stop(); running = 0; let(); for (i = 0; i < MOST; i++) if (src[i]) drop(src[i]); let_go(); state = 0; }      /* before a restart, and when sound.c wants to look */
/* headphones have come, or gone. What plays goes on there; when they go, it stops rather than being loud in the room */
void audio_air(int on) {
    int i; if (on == air || thread_id()) return; if (on && !airbuf && !(airbuf = page_alloc(RING * 4))) return; look_up(); hold(1); if (running) { stream_stop(); running = 0; if (song && !paused) song->from = song->from < now_ ? song->from - now_ : -1; }
    if (on) { wired = buf; buf = airbuf; was_state = state; state = 1; air = 1; i = volume; volume = other; other = i; let(); audio_tick(); return; }
    air = 0; buf = wired; state = was_state; i = volume; volume = other; other = i; let(); if (state != 1) { for (i = 0; i < MOST; i++) if (src[i]) drop(src[i]); } else if (song && !paused) { paused = -song->from; if (paused < 1) paused = 1; }
    if (state == 1 && LIVES && !muted) { muted = 1; set_status(C_GW, "The headphones are gone, so the sound is off. The mute key turns it on"); }
}
/* for them: n frames from *at on, as soon as it is their time. 0: not yet, -1: it goes on at another place, which *at says now */
int audio_take(i64 *at, i16 *o, int n) {
    int i, r = 1; if (!air || !running) return 0; audio_pump(); if (!running) return 0; hold(1); if (*at < wiped + 64 || *at > now_ + AHEAD) *at = now_, r = -1; else if (*at + n > now_ + NEAR || *at + n > till) r = 0;
    else { for (i = 0; i < n; i++) { i16 *q = buf + ((*at + i) % RING) * 2; o[i * 2] = q[0]; o[i * 2 + 1] = q[1]; } } let(); return r;
}
void live_reset(int k) { Live *l_ = live_ + k; hold(1); L.w = L.h = L.cut = L.join = 0; L.from = now_ + SOON; let(); }
extern int steam_on; void live_play(int k, int on) { Live *l_ = live_ + k; if (on && !L.r && !(L.r = malloc(LIVE * 4))) return; if (on == L.on) return; if (on) ready(); hold(1); if (on) { L.from = now_ + SOON - L.h; L.join = L.h; L.cut = L.end = 0; } else if (running) { L.cut = now_ + SOON + SOFT - L.from; if (L.cut > L.w) L.cut = L.w; L.end = L.from + L.cut; } L.on = on; L.t = ticks_ms(); let(); klog("sound: %s %s\n", k && steam_on ? "Steam" : "Firefox", on ? "plays" : "is quiet"); again(); audio_tick(); }
int live_on(void) { return LIVES; }                                              /* Firefox plays something */
int live_room(int k) { Live *l_ = live_ + k; return (int)(LIVE - (L.w - L.h)); }
i64 live_written(int k) { Live *l_ = live_ + k; return L.w; }
void live_put(int k, const i16 *p, int n) {
    Live *l_ = live_ + k; int i; if (!L.r && !(L.r = malloc(LIVE * 4))) return; if (!state && !thread_id()) ready(); hold(1); if (L.on && running && L.from + L.w < till) L.from = till - L.w, L.join = L.w;      /* too late: it goes on where the silence ends */
    for (i = 0; i < n; i++) { i16 *q = L.r + ((L.w + i) & (LIVE - 1)) * 2; q[0] = p[i * 2]; q[1] = p[i * 2 + 1]; } L.w += n; let();
}
i64 live_heard(int k) { Live *l_ = live_ + k; if (L.on && state != 1) { u64 t = ticks_ms(); L.h += (i64)(t - L.t) * 48; if (L.h > L.w) L.h = L.w; L.t = t; } else { L.t = ticks_ms(); if (thread_id()) audio_pump(); else audio_tick(); } return L.h; }      /* no sound any more: the clock goes on, or the video would stop */
static Src *add(i16 *pcm, int n, int rate, int ch, int own, const char *name) {
    int i; Src *s; if (!ready()) return 0; for (i = 0; i < MOST && src[i]; i++); if (i == MOST || !(s = calloc(1, sizeof *s))) return 0;
    s->pcm = pcm; s->n = n; s->done = 1; s->rate = rate; s->ch = ch; s->own = own; s->job = -1; snprintf(s->name, sizeof s->name, "%s", name); audio_tick(); hold(1); s->from = now_ + SOON; src[i] = s; again(); let(); return s;
}
/* a short tone; made here, so there is always one. Two of them, one after the other: a notification */
static void tone(int hz, int hz2, int ms, int side, int loud) {
    int n = RATE * ms / 1000, i; i16 *p = malloc(n * 4); if (!p) return; for (i = 0; i < n; i++) { double t = (double)i / RATE, e = i < 400 ? i / 400. : n - i < 2400 ? (n - i) / 2400. : 1, f = hz2 && i > n / 2 ? hz2 : hz; int v = (int)(sin(t * f * 6.283185307) * e * loud); p[i * 2] = side > 0 ? 0 : v; p[i * 2 + 1] = side < 0 ? 0 : v; } if (!add(p, n, RATE, 2, 1, "a tone")) free(p);
}
/* the jingle (jingle.c): worked out on another thread, then played like any other sound. At a start only when somebody has asked for it: sound jingle on */
int jingle_length(void); int jingle_make(i16 *out); static int jingle; static i16 *jpcm; static int jjob = -1; static int jmake(void *a) { return jingle_make((i16 *)a); }
void audio_jingle(int start) { static int off; if (start) { if (off++ || audio_volume(0) < 0 || !jingle || muted || !volume) return; } if (jpcm || !ready() || !(jpcm = malloc((size_t)jingle_length() * 4))) return; if ((jjob = spawn(jmake, jpcm)) < 0) jmake(jpcm); }
static void jingle_tick(void) { if (!jpcm || (jjob >= 0 && !task_done(jjob))) return; { i16 *p = jpcm; if (jjob >= 0) task_join(jjob); jjob = -1; jpcm = 0; if (!add(p, jingle_length(), RATE, 2, 1, "the jingle")) free(p); } }
int audio_jingles(void) { return jingle; }
void audio_beep(int hz, int ms) { if (volume && !muted) tone(hz < 40 ? 40 : hz > 12000 ? 12000 : hz, hz < 40 ? 40 : hz > 12000 ? 12000 : hz, ms < 5 ? 5 : ms > 3000 ? 3000 : ms, 0, 6000); }      /* for programs */
static int blips = 1; void audio_blip(int bad) { static u64 at; if (blips && !muted && volume && ticks_ms() - at > 1000) { at = ticks_ms(); tone(bad ? 660 : 880, bad ? 440 : 1174, 260, 0, 9000); } }      /* notify.c */

/* ---- files ---- */
typedef struct { Src *s; u8 *d; size_t n; int room; } Mp3; static Mp3 mj;
static int mp3_next(mp3dec_t *m, const u8 *d, size_t *at, size_t n, i16 *pcm, mp3dec_frame_info_t *fi) { while (*at < n) { size_t left = n - *at; int k = mp3dec_decode_frame(m, d + *at, left > 65536 ? 65536 : (int)left, pcm, fi); if (!fi->frame_bytes) return 0; *at += fi->frame_bytes; if (k) return k; } return 0; }
static int mp3_job(void *a) {                                       /* on another thread: playing begins while it goes on */
    static mp3dec_t m; static i16 pcm[MINIMP3_MAX_SAMPLES_PER_FRAME]; mp3dec_frame_info_t fi; size_t at = 0; int k; Src *s = mj.s; mp3dec_init(&m);
    while (!s->quit && (k = mp3_next(&m, mj.d, &at, mj.n, pcm, &fi))) { int i, c = s->ch; if (fi.hz != s->rate || s->n + k > mj.room) continue; for (i = 0; i < k; i++) { s->pcm[(s->n + i) * c] = pcm[i * fi.channels]; if (c == 2) s->pcm[(s->n + i) * 2 + 1] = pcm[i * fi.channels + fi.channels - 1]; } s->n += k; }
    s->done = 1; free(mj.d); mj.d = 0; return 1;
}
static u32 le(const u8 *p, int n) { u32 v = 0; while (n--) v = v << 8 | p[n]; return v; }
static int wav(const u8 *d, size_t n, const char *name) {
    size_t at = 12, k; int fmt = 0, ch = 0, rate = 0, bits = 0, i, m; const u8 *q = 0; size_t len = 0; i16 *p; if (n < 44 || memcmp(d, "RIFF", 4) || memcmp(d + 8, "WAVE", 4)) return 0;
    for (; at + 8 <= n; at += 8 + k + (k & 1)) { k = le(d + at + 4, 4); if (!memcmp(d + at, "fmt ", 4) && at + 24 <= n) { fmt = le(d + at + 8, 2); ch = le(d + at + 10, 2); rate = le(d + at + 12, 4); bits = le(d + at + 22, 2); if (fmt == 0xFFFE && k >= 26 && at + 34 <= n) fmt = le(d + at + 32, 2); } else if (!memcmp(d + at, "data", 4)) { q = d + at + 8; len = k > n - at - 8 ? n - at - 8 : k; break; } }
    if (!q || ch < 1 || ch > 8 || rate < 4000 || rate > 192000 || !((fmt == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32)) || (fmt == 3 && bits == 32))) return 0; m = (int)(len / (ch * bits / 8)); if (m < 2 || !(p = malloc((size_t)m * 4))) return 0;
    for (i = 0; i < m * 2; i++) { const u8 *x = q + ((size_t)(i / 2) * ch + (ch > 1 ? i & 1 : 0)) * (bits / 8); p[i] = bits == 8 ? (i16)((*x - 128) << 8) : fmt == 3 ? (i16)(*(float *)x > 1 ? 32767 : *(float *)x < -1 ? -32767 : *(float *)x * 32767) : (i16)le(x + bits / 8 - 2, 2); }
    if (!(song = add(p, m, rate, 2, 1, name))) { free(p); return 0; } return 1;
}
/* 1: it plays. Otherwise why says what is wrong */
static char bad[120]; const char *audio_wrong(void) { return bad; }
int audio_file(const char *f) {
    size_t n, at = 0; u8 *d; const char *name = strrchr(f, '/'); name = name ? name + 1 : f; strcpy(bad, "it could not be read"); if (!ready()) { snprintf(bad, sizeof bad, "%s", why); return 0; } if (song) drop(song); again(); if (mj.d) free(mj.d), mj.d = 0; if (!(d = (u8 *)read_file(f, &n))) return 0; strcpy(bad, "only WAV and MP3 files can be played for now");
    if (wav(d, n, name)) { free(d); return 1; }
    if (n > 10 && !memcmp(d, "ID3", 3)) at = 10 + ((d[6] & 127) << 21 | (d[7] & 127) << 14 | (d[8] & 127) << 7 | (d[9] & 127));
    if (at < n && (at || (d[0] == 0xFF && (d[1] & 0xE0) == 0xE0))) {
        mp3dec_t *m = malloc(sizeof *m); i16 *t = malloc(MINIMP3_MAX_SAMPLES_PER_FRAME * 2), *p; mp3dec_frame_info_t fi; size_t x = at; int k; mp3dec_init(m); k = mp3_next(m, d, &x, n, t, &fi); free(t); if (!k || !fi.bitrate_kbps) { free(m); free(d); return 0; }
        { mp3dec_frame_info_t g; size_t y = at; int j; mp3dec_init(m); mj.room = 0; while ((j = mp3_next(m, d, &y, n, 0, &g))) if (g.hz == fi.hz) mj.room += j; mj.room += 4096; free(m); }      /* only the heads of the pieces: how long it is */
        memmove(d, d + at, n - at); n -= at; mj.d = d; mj.n = n; if (!(p = malloc((size_t)mj.room * 2 * fi.channels))) { free(d); mj.d = 0; strcpy(bad, "there is not enough memory for it"); return 0; }
        if (!(song = add(p, 0, fi.hz, fi.channels, 1, name))) { free(p); free(d); mj.d = 0; return 0; } song->done = 0; mj.s = song; song->job = spawn(mp3_job, 0); if (song->job < 0) mp3_job(0); { u64 t = ticks_ms(); while (!song->done && song->n < fi.hz * 2 && ticks_ms() - t < 1500 && !task_done(song->job)) sleep_ms(3); } hold(1); tick(); song->from = now_ + SOON; again(); let(); return 1;
    }
    free(d); return 0;
}
const char *audio_song(int *at, int *all, int *stopped) { if (!song) return 0; *at = (int)((paused ? paused : now_ - song->from) / RATE); if (*at < 0) *at = 0; *all = song->done ? (int)(length(song) / RATE) : 0; *stopped = paused != 0; return song->name; }
void audio_pause(void) { if (!song) return; audio_tick(); hold(1); if (paused) { song->from = running ? now_ + SOON - paused : -paused; paused = 0; } else { paused = now_ - song->from; if (paused < 1) paused = 1; } again(); let(); audio_tick(); }
void audio_stop(void) { if (song) drop(song); again(); }

/* ---- the volume ---- */
static u64 shown; static void keep(void) { char b[120]; sprintf(b, "volume=%d\nheadphones=%d\nmuted=%d\nblips=%d\njingle=%d\nway=%d\nrealtek=%d\ncare=1\n", air ? other : volume, air ? volume : other, muted, blips, jingle, how, allowed); if (!sys.readonly) write_file("/system/sound.cfg", b, strlen(b)); }
static void look_up(void) { static int done; char *t, v[16]; if (done || sys.safemode) return; done = 1; if (!(t = read_file("/system/sound.cfg", 0))) return; if (cfg_get(t, "volume", v, 16)) volume = atoi(v); if (volume < 0 || volume > 100) volume = 25; if (cfg_get(t, "headphones", v, 16)) other = atoi(v); if (other < 0 || other > 100) other = 30; if (cfg_get(t, "muted", v, 16)) muted = v[0] == '1'; if (cfg_get(t, "blips", v, 16)) blips = v[0] != '0'; if (cfg_get(t, "jingle", v, 16)) jingle = v[0] == '1'; if (cfg_get(t, "realtek", v, 16)) allowed = v[0] == '1'; if (cfg_get(t, "way", v, 16) && atoi(v) >= 0 && atoi(v) < HOWS) how = atoi(v); if (!cfg_get(t, "care", v, 16) && volume > 25) volume = 25, keep(); free(t); }      /* 1.36 and 1.37 made noise on some laptops: quiet to begin with */
int audio_volume(int *mute) { look_up(); if (state == 2 || (!state && !ready())) return -1; if (mute) *mute = muted; return volume; }
const char *audio_why(void) { return why; }
int audio_blips(void) { look_up(); return blips; }
static void set(int v, int m) { volume = v < 0 ? 0 : v > 100 ? 100 : v; muted = m; keep(); hold(1); again(); let(); audio_tick(); }
int audio_key(Key k) {                                               /* the keys for the volume work everywhere */
    if (k.key != K_VOLUP && k.key != K_VOLDOWN && k.key != K_MUTE) return 0; if (audio_volume(0) < 0) { set_status(C_GW, "No sound: %s", why); return 1; } if (k.key == K_MUTE) set(volume, !muted); else set((volume + (k.key == K_VOLUP ? 5 : -5)) / 5 * 5, 0); shown = ticks_ms(); if (!song && k.key != K_MUTE) tone(880, 0, 70, 0, 6000); return 1;
}
void audio_draw(void) {                                              /* for a moment, at the bottom of the screen */
    int i, w = 34; Rect r; if (!shown) return; if (ticks_ms() - shown > 1600) { shown = 0; return; } r = rect((sys.cols - w) / 2, sys.rows - 6, w, 3); fill(r, ' ', C_TEXT, C_NODE); box(r, C_TEXT, C_NODE, muted ? "MUTED" : "VOLUME"); for (i = 0; i < 25; i++) put(r.x + 2 + i, r.y + 1, i < volume / 4 ? 0x2588 : 0x2591, muted ? C_LINE : C_GW, C_NODE); text(r.x + 28, r.y + 1, C_HI, C_NODE, "%3d", volume);
}

/* ---- commands ---- */
int c_volume(int c, char **v) {
    int m, now = audio_volume(&m); if (now < 0) { printf("There is no sound: %s.\n", why); return 1; }
    if (c > 1) { if (!strcmp(v[1], "mute") || !strcmp(v[1], "off")) set(now, 1); else if (!strcmp(v[1], "on")) set(now, 0); else if (isdigit((u8)v[1][0])) set(atoi(v[1]), 0); else if ((v[1][0] == '+' || v[1][0] == '-') && isdigit((u8)v[1][1])) set(now + atoi(v[1][0] == '+' ? v[1] + 1 : v[1]), 0); else { printf("usage: volume [0 to 100 | +10 | -10 | mute | on]\n"); return 1; } }
    printf("Volume %d%s\n", volume, muted ? ", muted" : ""); return 0;
}
int c_play(int c, char **v) {
    int at, all, stop; const char *s = audio_song(&at, &all, &stop); if (c < 2) { if (s) printf("%s  %d:%02d%s\n" T_SUB "play pause | stop" T_TEXT "\n", s, at / 60, at % 60, stop ? "  paused" : ""); else printf("usage: play <file.mp3 or .wav> | pause | stop\n"); return 0; }
    if (!strcmp(v[1], "stop")) { audio_stop(); return 0; } if (!strcmp(v[1], "pause")) { audio_pause(); return 0; } if (exists(v[1]) != 1) { printf("%s: there is no such file\n", v[1]); return 1; } if (!audio_file(v[1])) { printf(T_BAD "%s: %s" T_TEXT "\n", v[1], bad); return 1; } printf("Playing " T_HI "%s" T_TEXT ". " T_SUB "play pause, play stop" T_TEXT "\n", song->name); return 0;
}
static void odd_line(char *o, int n) { snprintf(o, n, "%u holes, %u odd positions, %u jumps, chip %d to %d us from the clock, longest wait %u ms, %u ns back, %u times starved, %u settings lost", holes, odd, jumps, (int)((i64)late * 1000 / 48), (int)((i64)early * 1000 / 48), slowest, (u32)(backs * 1000000 / tsc_ms()), fifo, relost); }
void audio_line(char *o, int n) { snprintf(o, n, "%s, ", state == 1 ? running ? "plays" : "quiet" : why); odd_line(o + strlen(o), n - (int)strlen(o)); }
/* the chip all by itself: a ring full of one tone, which nobody touches while it plays. When this is not clean either, the reason is behind the ring: the codec, the amplifier. Says how the chip counts */
static void alone(void) {
    int i, back = 0, most = 0, zero = 0, n = 0; u32 was, p; u64 t0, t; i64 a; audio_tick(); hold(1); stream_stop(); if (!buf) { let(); return; } a = 5000;      /* loud enough to be heard, whatever the volume is */
    for (i = 0; i < RING; i++) buf[i * 2] = buf[i * 2 + 1] = (i16)(sin(i * 600 * 6.283185307 / RING) * (double)a); flushed(buf, RING * 4); if (!stream_set()) { let(); return; } R8(sd) = 2; t0 = rdtsc_(); was = 0; { int k = 0; while (!k && (rdtsc_() - t0) / tsc_ms() < 50) k = chip_at() != 0; } t0 = rdtsc_(); was = chip_at();
    while ((t = rdtsc_() - t0) / tsc_ms() < 3000) { int d; p = chip_at(); d = (int)((p - was) & (RING - 1)); n++; if (d >= RING / 2) { if (RING - d > back) back = RING - d; if (!p) zero++; } else if (d > most) most = d; was = p; }
    memset(buf, 0, RING * 4); flushed(buf, RING * 4); stream_stop(); running = 0; let();
    printf(T_SUB "%-12s" T_TEXT "asked %d times: steps of up to %d frames, back by up to %d, %d zeros; frame %u after 3 s (%d)\n", "chip", n, most, back, zero, was, RATE * 3 % RING);
}
/* ---- sound on: tried out first, and the person who hears it says whether it is right ---- */
static void ring_play(int loud) {                                    /* the same tone again and again, or silence; nobody writes meanwhile */
    int i; stream_stop(); for (i = 0; i < RING; i++) buf[i * 2] = buf[i * 2 + 1] = (i16)(sin(i * 600 * 6.283185307 / RING) * loud); flushed(buf, RING * 4); if (!stream_set()) return; converters(); hidden(0); jacks(1); R8(sd) = 2;
}
static void ring_stop(void) { stream_stop(); memset(buf, 0, RING * 4); flushed(buf, RING * 4); running = 0; }
static int answer(const char *ask_, const char *keys) {              /* 0: Esc, or nobody there */
    u64 t = ticks_ms(); printf("%s ", ask_); while (ticks_ms() - t < 120000) { Key k = getkey(20); if (k.key == K_ESC || (k.ctrl && k.ch == 'c')) break; if (k.ch && !k.ctrl && !k.alt && !k.logo && strchr(keys, tolower(k.ch))) { if (k.ch == '\n') printf("\n"); else printf("%c\n", tolower(k.ch)); return tolower(k.ch); } } printf("-\n"); return 0;
}
static void facts(void) {                                            /* everything about the way out, for one photo */
    int i, n, ne; u32 r; misses = 0; r = param(afg, 4); printf(T_SUB "%-10s" T_TEXT "%08x, revision %08x, for %08x, answers through %s, power %x\n", "codec", codec_id, param(0, 2), ask(afg, 0xF2000), ring ? "rings" : "registers", ask(afg, 0xF0500));
    for (n = r >> 16 & 255, ne = n + (r & 255); n < ne; n++) { u32 cap = param(n, 9), d; int l[8], c, k; if ((cap >> 20 & 15) != 4 || cap >> 9 & 1) continue; d = ask(n, 0xF1C00); if (d >> 30 == 1) continue; printf(T_SUB "pin %02x    " T_TEXT "%08x can %x, on %02x, amplifier %x, level %02x %02x, power %x, from", n, d, param(n, 0x0C), ask(n, 0xF0700), ask(n, 0xF0C00), ask(n, 0xBA000) & 255, ask(n, 0xB8000) & 255, ask(n, 0xF0500)); c = conns(n, l, 8); for (k = 0; k < c; k++) printf(" %02x", l[k]); if (c > 1) printf(" (%d)", (int)ask(n, 0xF0100)); printf("\n"); }
    for (n = r >> 16 & 255; n < ne; n++) { u32 cap = param(n, 9); if (cap >> 20 & 15 || cap >> 9 & 1) continue; printf(T_SUB "from %02x   " T_TEXT "format %04x, stream %02x, level %02x %02x of %08x, power %x\n", n, ask(n, 0xA0000), ask(n, 0xF0600), ask(n, 0xBA000) & 255, ask(n, 0xB8000) & 255, param(n, 0x12), ask(n, 0xF0500)); }
    if (codec_id >> 16 == 0x10EC) { printf(T_SUB "registers" T_TEXT); for (i = 0; i < 128; i++) { if (i % 16 == 0) printf("%s%02x:", i ? "\n          " : " ", i); printf(" %04x", coef(i)); } printf("\n          53/2: %04x  57/4: %04x\n", coefx(0x53, 2), coefx(0x57, 4)); }
    printf(T_SUB "%-10s" T_TEXT "%x, on %x, out %x, value %x; converters 16 bits %x; controller %04x:%04x, can %04x, version %x, at %x\n", "switches", param(afg, 0x11), ask(afg, 0xF1600), ask(afg, 0xF1700), ask(afg, 0xF1500), param(afg, 0x0A), ctl_ & 0xffff, ctl_ >> 16, R16(GCAP), R16(2), laihost_pci_readd(0, at_b, at_d, at_f, 0x40));
    printf(T_SUB "%-10s" T_TEXT "%p, for the chip %llx; %s" T_TEXT "\n", "memory", (void *)mem, (unsigned long long)seen_at, ring ? T_OK "the chip can read and write it" : T_BAD "the chip cannot read it");
    { char w[260]; odd_line(w, sizeof w); printf(T_SUB "%-10s" T_TEXT "%s\n", "so far", w); }
}
static int facts_only(void) { if (air) { printf("The sound goes to headphones over Bluetooth now.\n"); return 0; }                                        /* nothing is played and nothing is switched on: safe with any chip */
    if (state == 1) { hold(1); facts(); let(); return 0; } look = 1; looked = 0; guarded(start, 0, "sound"); look = 0; if (looked) printf("Nothing was played or changed.\n"); else printf("%s\n", why); return !looked;
}
/* a quarter of a second, then the chip is off again: too short to do harm */
static int burst(int loud) { int r; if (state != 1) state = 0; allowed = 1; r = ready(); allowed = 0; if (!r) { state = 0; return 0; } hold(1); in_tick = 1; ring_play(loud); { u64 t = ticks_us(); while (ticks_us() - t < 250000) BS->Stall(200); } R8(sd) = 0; audio_off(); in_tick = 0; let(); return 1; }
static int try_it(void) {
    int k, i, was = how; if (state == 1 && codec_id >> 16 != 0x10EC) { printf("Sound is on.\n"); return 0; } audio_off(); allowed = 0; how = NORMAL; state = 0;
    printf("Two tests, each a quarter of a second long, then the speakers are off again by themselves. " T_HI "Esc" T_TEXT " stops.\n");
    for (i = 0; i < 2; i++) {
        do { if (!answer(i ? "Press Enter for a short, quiet tone." : "Press Enter for a quarter of a second of silence.", "\n")) goto no; if (!burst(i ? 2500 : 0)) { printf(T_BAD "Sound stays off: %s." T_TEXT "\n", why); goto no; }
            k = answer(i ? "Was it a clean tone? y yes, n no, r once more" : "Was there noise? y yes, n no, r once more", "ynr"); } while (k == 'r'); if (k != (i ? 'y' : 'n')) { if (k) printf("Then it stays off. A photo of " T_HI "sound facts" T_TEXT " helps to find the reason.\n"); goto no; }
    }
    allowed = 1; keep(); state = 0; printf(ready() ? T_OK "Sound is on, also after a restart." T_TEXT " Volume %d. If there ever is noise: " T_HI "sound off" T_TEXT ".\n" : "There is no sound.\n", volume); return 0;
no: allowed = 0; how = was; keep(); if (state == 1) audio_off(); state = 0; ready(); return 1;
}
static const char *kind(int i) { return out[i].kind == PHONES ? "headphones" : out[i].kind == SPEAKER ? "speakers" : "line out"; }
int c_sound(int c, char **v) {
    int i; if (c > 1 && !strcmp(v[1], "blips")) { look_up(); if (c > 2) blips = strcmp(v[2], "off") != 0, keep(); printf("Notifications %s a sound.\n", blips ? "make" : "do not make"); return 0; }
    if (c > 2 && !strcmp(v[1], "jingle")) { look_up(); jingle = strcmp(v[2], "off") != 0; keep(); printf(jingle ? "sildenOS plays its jingle when it starts.\n" : "sildenOS starts without a jingle.\n"); if (jingle && ready()) audio_jingle(0); return 0; }
    look_up(); if (c > 1 && !strcmp(v[1], "facts")) return facts_only(); if (c > 1 && !strcmp(v[1], "on") && !air && ready()) { printf("Sound is on. Volume %d%s\n", volume, muted ? ", muted" : ""); return 0; } if (c > 1 && !strcmp(v[1], "off")) { allowed = 0; keep(); if (state == 1 && codec_id >> 16 == 0x10EC) audio_off(); printf("Sound chips by Realtek stay off.\n"); return 0; }
    if (air) { if (c > 1 && !strcmp(v[1], "test")) { tone(440, 0, 600, -1, 14000); sleep_ms(0); { Key k; u64 t; for (t = ticks_ms(); ticks_ms() - t < 800; ) k = getkey(50); (void)k; } tone(660, 0, 600, 1, 14000); } if (c > 1 && !strcmp(v[1], "jingle")) audio_jingle(0); printf("The sound goes to the headphones, over Bluetooth. Volume %d%s\n", volume, muted ? ", muted" : ""); return 0; }
    if (c > 1 && (!strcmp(v[1], "on") || !strcmp(v[1], "fix"))) return try_it();
    if (!ready()) { printf("There is no sound: %s.\n" T_SUB "sound facts shows how the chip is set up, without playing anything." T_TEXT "\n", why); return 1; } if (c > 1 && !strcmp(v[1], "jingle")) { audio_jingle(0); return 0; }
    if (c > 2 && !strcmp(v[1], "test") && !strcmp(v[2], "chip")) { printf("One tone for three seconds, from the chip alone.\n"); getkey(1); alone(); return 0; }
        if (c > 1 && !strcmp(v[1], "test")) { Key k; int o = c > 2 ? (int)strtoul(v[2], 0, 16) : 0; for (i = 0; i < nout; i++) if (!o || out[i].node == o) { int j; u64 t; printf("%s, connector %02x: left, then right\n", kind(i), out[i].node); for (j = 0; j < nout; j++) ask(out[j].node, 0x70700 | (j == i ? out[j].kind == PHONES ? 0xC0 : 0x40 : 0)); tone(440, 0, 600, -1, 14000); for (t = ticks_ms(); ticks_ms() - t < 800; ) k = getkey(50); tone(660, 0, 600, 1, 14000); for (t = ticks_ms(); ticks_ms() - t < 1000; ) k = getkey(50); (void)k; } jacks(1); printf("Were these clean tones? Then " T_HI "sound jingle on" T_TEXT " gives sildenOS a jingle for every start. If not, a photo of what " T_HI "sound" T_TEXT " shows helps.\n"); return 0; }
    printf(T_SUB "%-12s" T_TEXT "%08x, stream at %x, %s\n", "codec", codec_id, sd, running ? "plays" : "quiet"); for (i = 0; i < nout; i++) printf(T_SUB "%-12s" T_TEXT "connector %02x, converter %02x%s\n", kind(i), out[i].node, out[i].dac, out[i].kind == PHONES ? out[i].plugged ? ", plugged in" : ", nothing plugged in" : "");
    printf(T_SUB "%-12s" T_TEXT "%04x:%04x in %04x:%04x", "controller", ctl_ & 0xffff, ctl_ >> 16, sub_ & 0xffff, sub_ >> 16); if (codec_id >> 16 == 0x10EC) printf(", registers 8 %04x, 10 %04x, 36 %04x", coef(8), coef(0x10), coef(0x36)); { char w[260]; odd_line(w, sizeof w); printf("\n" T_SUB "%-12s" T_TEXT "%s\n", "so far", w); }
    printf(T_SUB "%-12s" T_TEXT "%d%s\n" T_SUB "sound test plays a tone on each of them. If there is noise: sound off." T_TEXT "\n", "volume", volume, muted ? ", muted" : ""); return 0;
}
