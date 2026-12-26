/* Sound: the driver for HD Audio (Intel's specification 1.0a; the numbers in brackets are its sections), what is played at the moment, and the volume.
 * The controller plays a ring of memory by itself, 1.3 seconds long. tick() keeps the next part of it filled; everything that is on is added up there. What
 * lies ahead can be written again at any time, because a sound knows at which moment of the ring's time it began: so the volume works at once.
 * sound.c is the look at the hardware, without playing. */
#include "kernel.h"
#define MINIMP3_IMPLEMENTATION
#define MINIMP3_NO_SIMD
#define MINIMP3_ONLY_MP3
#include "../web/lib/minimp3.h"
uint32_t laihost_pci_readd(uint16_t seg, uint8_t b, uint8_t s, uint8_t f, uint16_t o); void laihost_pci_writed(uint16_t seg, uint8_t b, uint8_t s, uint8_t f, uint16_t o, uint32_t v); void settings_open(int c); int utf8_next(const char **s);
enum { RATE = 48000, RING = 65536, PAGES = RING * 4 / 4096, SOON = 1200, AHEAD = RATE * 6 / 5 };      /* in frames of two times 16 bits */
enum { GCAP = 0, GCTL = 8, STATESTS = 0x0E, INTCTL = 0x20, ICOI = 0x60, ICII = 0x64, ICIS = 0x68, CORBBASE = 0x40, CORBWP = 0x48, CORBRP = 0x4A, CORBCTL = 0x4C, CORBSIZE = 0x4E, RIRBBASE = 0x50, RIRBWP = 0x58, RINTCNT = 0x5A, RIRBCTL = 0x5C, RIRBSIZE = 0x5E };
static volatile u8 *io; static int sd, state; static char why[120] = "not started yet"; static u32 *corb; static volatile u64 *rirb; static int ring, wp, rp, csize, rsize, misses;      /* state: 1 works, 2 cannot */
#define R8(o) (*(volatile u8 *)(io + (o)))
#define R16(o) (*(volatile u16 *)(io + (o)))
#define R32(o) (*(volatile u32 *)(io + (o)))
void line_flush(void *p); asm(".text\n.globl line_flush\nline_flush:\n clflush (%rcx)\n ret\n");
static void flushed(void *p, int n) { u8 *q = (u8 *)((u64)p & ~63ull), *e = (u8 *)p + n; for (; q < e; q += 64) line_flush(q); __asm__("mfence"); }      /* some controllers do not look into the processor's caches */
static int until(int o, u32 mask, u32 want, int ms) { u64 t = ticks_ms(); do { if ((R32(o) & mask) == want) return 1; BS->Stall(20); } while (ticks_ms() - t <= (u64)ms); return 0; }
static u8 *low(int pages) { u64 a = 0xFFFFFFFF; if (EFI_ERR(BS->AllocatePages(1, 2, pages, &a))) return 0; memset((void *)a, 0, (size_t)pages * 4096); return (u8 *)a; }

/* ---- asking the codec (4.4): two rings in memory, or one by one ---- */
static int entries(int o) { int c = R8(o) >> 4; R8(o) = (R8(o) & 0xFC) | (c & 4 ? 2 : c & 2 ? 1 : 0); return c & 4 ? 256 : c & 2 ? 16 : 2; }
static int rings(void) {
    u64 t; if (!corb && !(corb = (u32 *)low(1))) return 0; memset(corb, 0, 4096); rirb = (u64 *)((u8 *)corb + 2048); flushed(corb, 4096);
    R8(CORBCTL) = 0; R8(RIRBCTL) = 0; for (t = ticks_ms(); (R8(CORBCTL) & 2 || R8(RIRBCTL) & 2) && ticks_ms() - t < 20; ) BS->Stall(20);
    csize = entries(CORBSIZE); rsize = entries(RIRBSIZE); R32(CORBBASE) = (u32)(u64)corb; R32(CORBBASE + 4) = 0; R32(RIRBBASE) = (u32)(u64)corb + 2048; R32(RIRBBASE + 4) = 0;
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
static int way(int node, int depth) {                               /* the converter that it found, and everything on the way there is opened */
    int l[32], n, i, k, t; u32 cap = param(node, 9); t = cap >> 20 & 15; if (cap >> 9 & 1) return 0; if (t == 0) { amp(node, cap, 0, 0); return node; } if (depth > 6 || (depth && t != 2 && t != 3)) return 0;
    n = conns(node, l, 32); for (i = 0; i < n; i++) if ((k = way(l[i], depth + 1))) { if (cap >> 10 & 1) ask(node, 0x70500); if (t != 2 && n > 1) ask(node, 0x70100 | i); if (depth) amp(node, cap, 1, i); amp(node, cap, 0, 0); return k; } return 0;
}
static int open_codec(void) {
    u32 r = param(0, 4); int f = r >> 16 & 255, fe = f + (r & 255), n, ne, i; codec_id = param(0, 0); nout = 0; afg = 0;
    for (; f < fe && !afg; f++) if ((param(f, 5) & 127) == 1) afg = f; if (!afg) return 0; ask(afg, 0x70500); sleep_ms(10); r = param(afg, 4);
    for (n = r >> 16 & 255, ne = n + (r & 255); n < ne && nout < 8; n++) {
        u32 cap = param(n, 9), pin, d; int kind, dac; if ((cap >> 20 & 15) != 4 || cap >> 9 & 1) continue; pin = param(n, 0x0C); d = ask(n, 0xF1C00); if (!(pin >> 4 & 1) || d >> 30 == 1) continue; kind = d >> 20 & 15; if (kind > PHONES) continue;
        if (cap >> 10 & 1) ask(n, 0x70500); if (!(dac = way(n, 0))) continue; if (pin >> 16 & 1) ask(n, 0x70C02); out[nout].node = n; out[nout].kind = kind; out[nout].dac = dac; out[nout++].caps = pin;
    }
    for (i = 0; i < nout; i++) { ask(out[i].dac, 0x70500); ask(out[i].dac, 0x20011); ask(out[i].dac, 0x70610); }      /* 48 kHz, 16 bits, two channels; stream 1 */
    return nout;
}
static void jacks(int first) {                                      /* headphones in: the speakers are quiet */
    int i, on = 0; for (i = 0; i < nout; i++) if (out[i].kind == PHONES && out[i].caps >> 2 & 1) { out[i].plugged = ask(out[i].node, 0xF0900) >> 31; on |= out[i].plugged; }
    if (!first && on == plugged) return; plugged = on; for (i = 0; i < nout; i++) ask(out[i].node, 0x70700 | (out[i].kind == PHONES ? 0xC0 : on && out[i].kind == SPEAKER ? 0 : 0x40)); klog("sound: %s\n", on ? "headphones" : "speakers");
}

/* ---- the controller ---- */
static i16 *buf; static u32 *bdl;
static void stream_stop(void) { R32(sd) = R32(sd) & ~2u; until(sd, 2, 0, 20); }
static int stream_set(void) {                                       /* 3.3.35 and on */
    int i; stream_stop(); R8(sd) = 1; if (!until(sd, 1, 1, 20)) return 0; R8(sd) = 0; if (!until(sd, 1, 0, 20)) return 0;
    for (i = 0; i < 16; i++) { bdl[i * 4] = (u32)(u64)buf + i * (RING * 4 / 16); bdl[i * 4 + 1] = 0; bdl[i * 4 + 2] = RING * 4 / 16; bdl[i * 4 + 3] = 0; } flushed(bdl, 256);
    R32(sd + 0x18) = (u32)(u64)bdl; R32(sd + 0x1C) = 0; R32(sd + 8) = RING * 4; R16(sd + 0x0C) = 15; R16(sd + 0x12) = 0x0011; R8(sd + 2) = 0x10; R8(sd + 3) = 0x1C; return 1;
}
static int start_one(int b, int d, int f) {
    u32 cmd = laihost_pci_readd(0, b, d, f, 4), lo = laihost_pci_readd(0, b, d, f, 0x10), hi = lo & 4 ? laihost_pci_readd(0, b, d, f, 0x14) : 0, id = laihost_pci_readd(0, b, d, f, 0), v, there; int i, n = 0; u64 at = (u64)hi << 32 | (lo & ~15u); if (lo & 1 || !at) return 0;
    if (cmd >> 20 & 1) for (i = laihost_pci_readd(0, b, d, f, 0x34) & 0xFC; i && n++ < 48; i = v >> 8 & 0xFC) { v = laihost_pci_readd(0, b, d, f, i); if ((v & 255) != 1) continue; v = laihost_pci_readd(0, b, d, f, i + 4); if (v & 3) { laihost_pci_writed(0, b, d, f, i + 4, v & 0x7FFC); sleep_ms(12); laihost_pci_writed(0, b, d, f, 0x10, lo); if (lo & 4) laihost_pci_writed(0, b, d, f, 0x14, hi); } break; }
    laihost_pci_writed(0, b, d, f, 4, (cmd & 0xffff) | 6); if ((id & 0xffff) == 0x1022 || (id & 0xffff) == 0x1002) { v = laihost_pci_readd(0, b, d, f, 0x40); laihost_pci_writed(0, b, d, f, 0x40, (v & ~0x70000u) | 0x20000); }      /* AMD: register 42 says whether it looks into the caches */
    io = (volatile u8 *)at; misses = 0; if (R32(GCTL) == 0xffffffff) return 0; R32(INTCTL) = 0; R32(GCTL) = R32(GCTL) & ~1u; if (!until(GCTL, 1, 0, 100)) return 0; BS->Stall(200); R32(GCTL) = R32(GCTL) | 1; if (!until(GCTL, 1, 1, 100)) return 0;
    sleep_ms(5); there = R16(STATESTS) & 0x7fff; if (!there) { sprintf(why, "the controller %04x:%04x has no codec that answers", id & 0xffff, id >> 16); return 0; }
    ring = rings(); for (cad = 0; !(there >> cad & 1); cad++); if (!param(0, 0)) ring = 0, misses = 0;
    for (cad = 0; cad < 15; cad++) if (there >> cad & 1 && open_codec()) { if (!(R16(GCAP) >> 12)) continue; sd = 0x80 + 0x20 * (R16(GCAP) >> 8 & 15); jacks(1); if (stream_set()) return 1; }
    sprintf(why, "no speakers or headphones on the codec %08x", codec_id); return 0;
}
/* a controller without speakers, such as the one for HDMI, must not go on reading the memory that the next one gets */
static void let_go(void) { u64 t; if (!io || R32(GCTL) == 0xffffffff) return; R8(CORBCTL) = 0; R8(RIRBCTL) = 0; for (t = ticks_ms(); (R8(CORBCTL) & 2 || R8(RIRBCTL) & 2) && ticks_ms() - t < 20; ) BS->Stall(20); R32(GCTL) = R32(GCTL) & ~1u; until(GCTL, 1, 0, 50); }
static int start(void *a) {
    int b, d, f; strcpy(why, "this PC has no HD Audio controller"); if (!buf) { buf = (i16 *)low(PAGES); bdl = (u32 *)low(1); if (!buf || !bdl) { strcpy(why, "no memory"); return 0; } }
    for (b = 0; b < 32; b++) for (d = 0; d < 32; d++) for (f = 0; f < 8; f++) { u32 id = laihost_pci_readd(0, b, d, f, 0); if (id == 0xffffffff || !id) { if (!f) break; continue; } if (laihost_pci_readd(0, b, d, f, 8) >> 16 == 0x0403) { io = 0; if (start_one(b, d, f)) return 1; let_go(); } if (!f && !(laihost_pci_readd(0, b, d, 0, 0x0C) >> 16 & 0x80)) break; } return 0;
}
static int ready(void) {
    if (!state) { u64 t = ticks_ms(); if (sys.safemode || sys.installer) { strcpy(why, "not in this start"); return 0; } state = guarded(start, 0, "sound") == 1 ? 1 : 2; if (state == 1) klog("sound: codec %08x, %d ways out, %d ms\n", codec_id, nout, (int)(ticks_ms() - t)); else klog("sound: %s\n", why); } return state == 1;
}
int audio_on(void) { return state == 1; }

/* ---- what is played ---- */
typedef struct { i16 *pcm; volatile int n, done; int rate, ch, own, job, quit; i64 from; char name[80]; } Src; enum { MOST = 8 };      /* n: frames that are there; done: no more will come; from: when it began */
static Src *src[MOST]; static i64 now_, till; static int last_pos, running, volume = 60, muted; static u64 quiet, jack_at; static Src *song; static i64 paused;      /* now_: what is heard, till: written up to here; in frames */
static int gain(void) { return muted ? 0 : volume * volume * 65536 / 10000; }
static void drop(Src *s) { int i; if (s->job >= 0) { s->quit = 1; task_join(s->job); } for (i = 0; i < MOST; i++) if (src[i] == s) src[i] = 0; if (s == song) song = 0, paused = 0; if (s->own) free(s->pcm); free(s); }
/* what comes in little by little: Firefox, through vmdev.c. 48 kHz, two channels. w: frames that came, h: frames that were heard, from: when the first one is heard */
enum { LIVE = 65536 }; static struct { i16 *r; i64 w, h, from; int on; u64 t; } L;
static void mix(i64 a, i64 e) {
    int k, g = gain(); static int sum[2048];
    while (a < e) {
        int at = (int)(a % RING), n = (int)(e - a), i; if (n > 1024) n = 1024; if (n > RING - at) n = RING - at; memset(sum, 0, n * 8);
        for (k = 0; k < MOST; k++) {
            Src *s = src[k]; u64 step, p; int have, c; if (!s || (s == song && paused)) continue; have = s->n; c = s->ch; step = ((u64)s->rate << 32) / RATE;
            for (i = a < s->from ? (int)(s->from - a) : 0; i < n; i++) { p = (u64)(a + i - s->from) * step; { i64 j = p >> 32; int w = (int)(p >> 17 & 32767), x, y; i16 *q; if (j + 1 >= have) break; q = s->pcm + j * c; x = q[0]; y = q[c - 1]; if (w) x += ((q[c] - x) * w) >> 15, y += ((q[c + c - 1] - y) * w) >> 15; sum[i * 2] += x; sum[i * 2 + 1] += y; } }
        }
        if (L.on) { i64 j = a - L.from; for (i = 0; i < n; i++, j++) if (j >= 0 && j < L.w && j >= L.w - LIVE) { i16 *q = L.r + (j & (LIVE - 1)) * 2; sum[i * 2] += q[0]; sum[i * 2 + 1] += q[1]; } }
        for (i = 0; i < n * 2; i++) { int x = (int)(((i64)sum[i] * g) >> 16); buf[at * 2 + i] = (i16)(x > 32767 ? 32767 : x < -32768 ? -32768 : x); } flushed(buf + at * 2, n * 4); a += n;
    }
}
static void again(void) { if (running) { i64 a = now_ + SOON; if (a < till) till = a; } }      /* what lies ahead is no longer right */
static i64 length(const Src *s) { return (i64)s->n * RATE / s->rate; }
static void silent(int at, int n) { while (n > 0) { int k = n > RING - at ? RING - at : n; memset(buf + at * 2, 0, k * 4); flushed(buf + at * 2, k * 4); at = 0; n -= k; } }
static i64 until_(void) { i64 e = now_ + AHEAD, h; if (song && !song->done && !paused && (h = song->from + length(song) - 2) < e) e = h; if (L.on && L.from + L.w < e) e = L.from + L.w; return e < now_ + SOON ? now_ + SOON : e; }      /* not further than the song is decoded */
static void tick(void) {
    int i, any = L.on; if (state != 1) return; if (song && !song->done && song->job >= 0 && task_done(song->job)) song->done = 1;
    if (running) { int p = (int)(R32(sd + 4) / 4) % RING, d = (p - last_pos + RING) % RING; silent(last_pos, d); now_ += d; last_pos = p;      /* what was heard is wiped: if nobody comes here for too long it is quiet, not the same second again and again */ if (till < now_) till = now_ + SOON / 2; }
    for (i = 0; i < MOST; i++) if (src[i]) { Src *s = src[i]; if (running && !(s == song && paused) && s->done && now_ > s->from + length(s)) { klog("sound: %s has ended\n", s->name); drop(s); } else if (!(s == song && paused)) any = 1; }
    if (any && !running) { memset(buf, 0, RING * 4); flushed(buf, RING * 4); if (!stream_set()) { state = 2; strcpy(why, "the controller does not start the stream"); return; } jacks(0); now_ = now_ / RING * RING + RING; for (i = 0; i < MOST; i++) if (src[i] && src[i] != song) src[i]->from = now_ + SOON; else if (src[i]) src[i]->from = now_ + SOON - (src[i]->from < 0 ? -src[i]->from : 0); if (L.on) L.from = now_ + SOON - L.h; last_pos = 0; till = until_(); mix(now_, till); R8(sd) = 2; running = 1; quiet = 0; }
    if (!running) return;
    if (!any) { if (!quiet) quiet = ticks_ms(); if (till < until_()) { i64 e = until_(); mix(till, e); till = e; } if (ticks_ms() - quiet > 1500) { stream_stop(); running = 0; } return; } quiet = 0;
    { i64 e = until_(); if (till < e) mix(till, e), till = e; } if (ticks_ms() - jack_at > 700) { jack_at = ticks_ms(); jacks(0); }
}
static void live_now(void) { i64 h; if (L.on && running) { h = now_ - L.from; if (h > L.w) h = L.w; if (h > L.h) L.h = h; } }
static int in_tick; static u64 ticked;
void audio_tick(void) { if (in_tick || state != 1 || thread_id()) return; in_tick = 1; ticked = ticks_ms(); tick(); live_now(); in_tick = 0; }
void audio_wait(void) { if (running && !in_tick && ticks_ms() - ticked > 150) audio_tick(); }      /* from check_break(): something else takes long */
int audio_busy(void) { return running; }
void audio_off(void) { int i; if (state != 1 || thread_id()) return; stream_stop(); running = 0; for (i = 0; i < MOST; i++) if (src[i]) drop(src[i]); let_go(); state = 0; }      /* before a restart, and when sound.c wants to look */
void live_reset(void) { L.w = L.h = 0; L.from = now_ + SOON; }
void live_play(int on) { if (on && !L.r && !(L.r = malloc(LIVE * 4))) return; if (on == L.on) return; if (on) { ready(); L.from = now_ + SOON - L.h; } L.on = on; L.t = ticks_ms(); klog("sound: Firefox %s\n", on ? "plays" : "is quiet"); again(); audio_tick(); }
int live_room(void) { return (int)(LIVE - (L.w - L.h)); }
i64 live_written(void) { return L.w; }
void live_put(const i16 *p, int n) {
    int i; if (!L.r && !(L.r = malloc(LIVE * 4))) return; if (!state) ready(); if (L.on && running && L.from + L.w < till) L.from = till - L.w;      /* too late: it goes on where the silence ends */
    for (i = 0; i < n; i++) { i16 *q = L.r + ((L.w + i) & (LIVE - 1)) * 2; q[0] = p[i * 2]; q[1] = p[i * 2 + 1]; } L.w += n;
}
i64 live_heard(void) { if (L.on && state != 1) { u64 t = ticks_ms(); L.h += (i64)(t - L.t) * 48; if (L.h > L.w) L.h = L.w; L.t = t; } else L.t = ticks_ms(), audio_tick(); return L.h; }      /* no sound any more: the clock goes on, or the video would stop */
static Src *add(i16 *pcm, int n, int rate, int ch, int own, const char *name) {
    int i; Src *s; if (!ready()) return 0; for (i = 0; i < MOST && src[i]; i++); if (i == MOST || !(s = calloc(1, sizeof *s))) return 0;
    s->pcm = pcm; s->n = n; s->done = 1; s->rate = rate; s->ch = ch; s->own = own; s->job = -1; snprintf(s->name, sizeof s->name, "%s", name); audio_tick(); s->from = now_ + SOON; src[i] = s; again(); return s;
}
/* a short tone; made here, so there is always one. Two of them, one after the other: a notification */
static void tone(int hz, int hz2, int ms, int side, int loud) {
    int n = RATE * ms / 1000, i; i16 *p = malloc(n * 4); if (!p) return; for (i = 0; i < n; i++) { double t = (double)i / RATE, e = i < 400 ? i / 400. : n - i < 2400 ? (n - i) / 2400. : 1, f = hz2 && i > n / 2 ? hz2 : hz; int v = (int)(sin(t * f * 6.283185307) * e * loud); p[i * 2] = side > 0 ? 0 : v; p[i * 2 + 1] = side < 0 ? 0 : v; } if (!add(p, n, RATE, 2, 1, "a tone")) free(p);
}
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
        if (!(song = add(p, 0, fi.hz, fi.channels, 1, name))) { free(p); free(d); mj.d = 0; return 0; } song->done = 0; mj.s = song; song->job = spawn(mp3_job, 0); if (song->job < 0) mp3_job(0); { u64 t = ticks_ms(); while (!song->done && song->n < fi.hz * 2 && ticks_ms() - t < 1500 && !task_done(song->job)) sleep_ms(3); } tick(); song->from = now_ + SOON; again(); return 1;
    }
    free(d); return 0;
}
const char *audio_song(int *at, int *all, int *stopped) { if (!song) return 0; *at = (int)((paused ? paused : now_ - song->from) / RATE); if (*at < 0) *at = 0; *all = song->done ? (int)(length(song) / RATE) : 0; *stopped = paused != 0; return song->name; }
void audio_pause(void) { if (!song) return; audio_tick(); if (paused) { song->from = running ? now_ + SOON - paused : -paused; paused = 0; } else { paused = now_ - song->from; if (paused < 1) paused = 1; } again(); audio_tick(); }
void audio_stop(void) { if (song) drop(song); again(); }

/* ---- the volume ---- */
static u64 shown; static void keep(void) { char b[60]; sprintf(b, "volume=%d\nmuted=%d\nblips=%d\n", volume, muted, blips); if (!sys.readonly) write_file("/silden/sound.cfg", b, strlen(b)); }
static void look_up(void) { static int done; char *t, v[16]; if (done || sys.safemode) return; done = 1; if (!(t = read_file("/silden/sound.cfg", 0))) return; if (cfg_get(t, "volume", v, 16)) volume = atoi(v); if (volume < 0 || volume > 100) volume = 60; if (cfg_get(t, "muted", v, 16)) muted = v[0] == '1'; if (cfg_get(t, "blips", v, 16)) blips = v[0] != '0'; free(t); }
int audio_volume(int *mute) { look_up(); if (state == 2 || (!state && !ready())) return -1; if (mute) *mute = muted; return volume; }
const char *audio_why(void) { return why; }
int audio_blips(void) { look_up(); return blips; }
static void set(int v, int m) { volume = v < 0 ? 0 : v > 100 ? 100 : v; muted = m; keep(); again(); audio_tick(); }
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
static const char *kind(int i) { return out[i].kind == PHONES ? "headphones" : out[i].kind == SPEAKER ? "speakers" : "line out"; }
int c_sound(int c, char **v) {
    int i; if (c > 1 && !strcmp(v[1], "blips")) { look_up(); if (c > 2) blips = strcmp(v[2], "off") != 0, keep(); printf("Notifications %s a sound.\n", blips ? "make" : "do not make"); return 0; }
    if (!ready()) { printf("There is no sound: %s.\n", why); return 1; }
    if (c > 1 && !strcmp(v[1], "test")) { Key k; int o = c > 2 ? (int)strtoul(v[2], 0, 16) : 0; for (i = 0; i < nout; i++) if (!o || out[i].node == o) { int j; u64 t; printf("%s, connector %02x: left, then right\n", kind(i), out[i].node); for (j = 0; j < nout; j++) ask(out[j].node, 0x70700 | (j == i ? out[j].kind == PHONES ? 0xC0 : 0x40 : 0)); tone(440, 0, 600, -1, 14000); for (t = ticks_ms(); ticks_ms() - t < 800; ) k = getkey(50); tone(660, 0, 600, 1, 14000); for (t = ticks_ms(); ticks_ms() - t < 1000; ) k = getkey(50); (void)k; } jacks(1); return 0; }
    printf(T_SUB "%-12s" T_TEXT "%08x, stream at %x, %s\n", "codec", codec_id, sd, running ? "plays" : "quiet"); for (i = 0; i < nout; i++) printf(T_SUB "%-12s" T_TEXT "connector %02x, converter %02x%s\n", kind(i), out[i].node, out[i].dac, out[i].kind == PHONES ? out[i].plugged ? ", plugged in" : ", nothing plugged in" : "");
    printf(T_SUB "%-12s" T_TEXT "%d%s\n" T_SUB "sound test plays a tone on each of them, left and then right." T_TEXT "\n", "volume", volume, muted ? ", muted" : ""); return 0;
}
