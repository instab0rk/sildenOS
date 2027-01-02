/* Microphones on USB, and boxes with a socket for one. Nearly all of them say what they can do in the words of one standard (USB Device Class Definition for Audio Devices 1.0, with its Terminal Types and Data Formats): then no driver of
 * the maker is needed. The device is the firmware's, which has no use for it; its questions go through the firmware, the sound itself comes over a pipe of ours (xhci_iso). It is opened while something listens, and closed again.
 * Version 2.0 of the standard, which boxes for studios speak, is not there yet. Test: tests/host/usbmic_test.c */
#include "kernel.h"
#include "usb.h"
/* one way to listen: which setting of which part, its pipe, what comes; fu: the switch on the way that can keep it quiet, in part ac. turn: its pipe can be told how often to measure */
typedef struct { int ifn, alt, ep, max, every, ch, bytes, bits, rate, turn, fu, ac; } Way;
static const int fine[] = { 48000, 96000, 44100, 32000, 24000, 16000, 8000 }; enum { RATES = 7 };
/* the whole description of a device: the best way to listen, 0 when there is none. 48000 times a second is what we have, and the smaller the packets the better */
static int usbmic_ways(const u8 *b, int n, Way *best) {
    struct { int id, from, kind; } u[32]; Way w; int i, k, nu = 0, in = -1, sub = 0, ac = -1, link = 0, pcm = 0, top = -1, step, rates = 0; u8 link_ = 0; memset(best, 0, sizeof *best); memset(&w, 0, sizeof w);
    for (i = 0; i + 1 < n && b[i] >= 2 && i + b[i] <= n; i += b[i]) { const u8 *p = b + i; if (p[1] == 4 && p[0] >= 9) { in = p[5] == 1 && p[7] != 0x20 ? p[2] : -1; sub = p[6]; if (in >= 0 && sub == 1) ac = in; }
        if (in >= 0 && sub == 1 && p[1] == 0x24 && nu < 32) { if (p[2] == 2 && p[0] >= 6) u[nu].id = p[3], u[nu].from = 0, u[nu++].kind = 2; else if (p[2] == 3 && p[0] >= 8) u[nu].id = p[3], u[nu].from = p[7], u[nu++].kind = 3; else if ((p[2] == 4 || p[2] == 5) && p[0] >= 6) u[nu].id = p[3], u[nu].from = p[4] ? p[5] : 0, u[nu++].kind = 5; else if (p[2] == 6 && p[0] >= 7) u[nu].id = p[3], u[nu].from = p[4], u[nu++].kind = p[5] >= 1 && p[6] & 1 ? 6 : 5; } }
    in = -1; for (i = 0; i + 1 < n && b[i] >= 2 && i + b[i] <= n; i += b[i]) {
        const u8 *p = b + i; if (p[1] == 4 && p[0] >= 9) { in = p[5] == 1 && p[6] == 2 && p[7] != 0x20 ? p[2] : -1; memset(&w, 0, sizeof w); w.ifn = in; w.alt = p[3]; w.ac = ac; pcm = rates = link = 0; continue; } if (in < 0) continue;
        if (p[1] == 0x24 && p[2] == 1 && p[0] >= 7) link = p[3], pcm = (p[5] | p[6] << 8) == 1; if (p[1] == 0x24 && p[2] == 2 && p[0] >= 8 && p[3] == 1) { int m = p[7], lo, hi; w.ch = p[4]; w.bytes = p[5]; w.bits = p[6];
            for (k = 0; k < RATES; k++) { int f = 0, j; if (!m && p[0] >= 14) { lo = p[8] | p[9] << 8 | p[10] << 16; hi = p[11] | p[12] << 8 | p[13] << 16; f = fine[k] >= lo && fine[k] <= hi; } for (j = 0; j < m && 8 + j * 3 + 2 < p[0]; j++) f |= (p[8 + j * 3] | p[9 + j * 3] << 8 | p[10 + j * 3] << 16) == fine[k]; if (f) rates |= 1 << k; } }
        if (p[1] == 5 && p[0] >= 7 && p[2] & 0x80 && (p[3] & 3) == 1 && (p[3] >> 4 & 3) != 1) { w.ep = p[2]; w.max = p[4] | p[5] << 8; w.every = p[6]; }      /* the one for feedback belongs to a loudspeaker */
        if (p[1] == 0x25 && p[2] == 1 && p[0] >= 4 && w.ep) w.turn = p[3] & 1;
        if (i + b[i] < n && b[i + b[i] + 1] != 4) continue;       /* more about the same setting follows */
        if (!w.ep || !pcm || !rates || w.ch < 1 || w.ch > 8 || w.bytes < 2 || w.bytes > 4 || w.max > 1024) continue;
        for (k = 0; k < RATES; k++) { int need = (fine[k] + 999) / 1000 * w.ch * w.bytes, v; if (!(rates >> k & 1) || w.max * 8 < need) continue; v = (RATES - k) * 10000 - w.max; if (v > top) { int id = link, turns; top = v; *best = w; best->rate = fine[k]; best->fu = 0; for (turns = 0; turns < 16 && id; turns++) { int j; for (j = 0; j < nu && u[j].id != id; j++); if (j == nu) break; if (u[j].kind == 6) { best->fu = id; break; } id = u[j].from; } } }
    } return top >= 0;
}
/* what comes, as one channel of 16 bits. Several are added up, halved for two: a voice stands in one of them, or in both */
static int usbmic_mono(const Way *w, const u8 *p, int n, i16 *o, int most) { int f = w->ch * w->bytes, i, c, k = n / f; if (k > most) k = most; for (i = 0; i < k; i++) { int x = 0; for (c = 0; c < w->ch; c++) { const u8 *q = p + i * f + c * w->bytes + w->bytes - 2; x += (i16)(q[0] | q[1] << 8); } o[i] = (i16)(x / w->ch); } return k; }
const char *xhci_iso(EFI_HANDLE h, int port, int route, int addr, int max, int every, void (*fn)(const u8 *, int n)); void xhci_iso_off(int gone); u32 xhci_iso_got(void); EFI_HANDLE usbport_ctl(Part *p); extern int usb_born;
enum { MICS = 4, HELD = 32768 }; static struct { u64 dev; EFI_HANDLE h; char id[20], name[44], no[60]; Way w; } mic_[MICS]; static int nmic, seen = -1, on_ = -1; static i16 *held; static volatile u32 put_, take_; static volatile int gone_; static i32 pos, last; static u64 since; static int said;
/* every device with a part for streams of sound. Asked once, when something was plugged in or out */
static void find(void) {
    int i, k, n; static u8 b[2048]; static Desc dd[16]; if (seen == usb_born * 1000 + nparts) return; if (on_ >= 0) return; seen = usb_born * 1000 + nparts; nmic = 0;
    for (i = 0; i < nparts && nmic < MICS; i++) { Part *p = &part[i]; u16 *s = 0; if (!p->known || p->cls != 1 || p->sub != 2) continue; for (k = 0; k < nmic && mic_[k].dev != p->dev; k++); if (k < nmic) continue; if (!usb_ctl(p->u, 0x80, 6, 0x200, 0, b, 9)) continue; n = b[2] | b[3] << 8; if (n > (int)sizeof b) n = sizeof b; if (n < 9 || !usb_ctl(p->u, 0x80, 6, 0x200, 0, b, n)) continue;
        memset(&mic_[nmic], 0, sizeof mic_[0]); if (!usbmic_ways(b, n, &mic_[nmic].w)) { if (p->proto != 0x20) continue; strcpy(mic_[nmic].no, "it speaks version 2 of the standard for sound"); } mic_[nmic].dev = p->dev; mic_[nmic].h = p->h; snprintf(mic_[nmic].id, 20, "usb:%04x:%04x", p->vid, p->pid); strcpy(mic_[nmic].name, "microphone on USB");
        if (!EFI_ERR(p->u->GetDev(p->u, dd)) && dd->iProd && !EFI_ERR(p->u->GetStr(p->u, 0x409, dd->iProd, &s)) && s) { for (k = 0; s[k] && k < 40; k++) mic_[nmic].name[k] = s[k] == 0xD8 ? 'O' : s[k] == 0xF8 ? 'o' : s[k] < 127 && s[k] > 31 ? (char)s[k] : '?'; mic_[nmic].name[k] = 0; BS->FreePool(s); }
        { Way *w = &mic_[nmic].w; if (w->ep) klog("usb: %s (%s) can listen: part %d, setting %d, pipe %02x, %d channels of %d bits in %d bytes, %d times a second, %d bytes at most, every %d, switch %d\n", mic_[nmic].name, mic_[nmic].id, w->ifn, w->alt, w->ep, w->ch, w->bits, w->bytes, w->rate, w->max, w->every, w->fu); } nmic++; }
}
static Part *at(int k) { EFI_GUID g = {0x2B2F68D6,0x0CD2,0x44cf,{0x8E,0x8B,0xBB,0xA2,0x0B,0x1B,0x5B,0x75}}; int i; for (i = 0; i < nparts; i++) if (part[i].h == mic_[k].h) return proto(part[i].h, g) == part[i].u ? &part[i] : 0; return 0; }      /* only while the firmware still has it */
int usbmic_way(int i, char *id, char *name, int *what) { if (!thread_id()) find(); if (i < 0 || i >= nmic) return 0; strcpy(id, mic_[i].id); strcpy(name, mic_[i].name); *what = 2 | 8 | (mic_[i].no[0] ? 16 : 0); return 1; }
/* out of turn: only put away */
static void came(const u8 *p, int n) { i16 b[512]; int i, k; if (n < 0) { gone_ = 1; return; } if (on_ < 0 || !held) return; k = usbmic_mono(&mic_[on_].w, p, n, b, 512); for (i = 0; i < k && put_ - take_ < HELD; i++) held[put_ % HELD] = b[i], put_++; }
/* 48000 times a second, whatever it measures: between two of its numbers a straight line. mic.c asks, one at a time */
int usbmic_read(i16 *o, int most) { int n = 0, r; static i32 next_; if (on_ < 0) return 0; r = mic_[on_].w.rate; while (n < most) { while (pos >= 48000) { if (put_ == take_) return n; last = next_; next_ = held[take_ % HELD]; take_++; pos -= 48000; } o[n++] = (i16)(last + (i64)(next_ - last) * pos / 48000); pos += r; } return n; }
int usbmic_open(const char *id, char *say) {
    int k, r; Way *w; Part *p; const char *why; u8 f[3], z = 0; find(); for (k = 0; k < nmic && strcmp(mic_[k].id, id); k++); if (k == nmic || !(p = at(k))) { strcpy(say, "it is not plugged in any more"); return 0; } w = &mic_[k].w; if (!held && !(held = calloc(HELD, 2))) { strcpy(say, "there is not enough memory"); return 0; }
    if (!usb_ctl(p->u, 1, 11, w->alt, w->ifn, 0, 0)) { strcpy(say, "the microphone on USB does not take its setting"); return 0; } f[0] = (u8)w->rate; f[1] = (u8)(w->rate >> 8); f[2] = (u8)(w->rate >> 16); if (w->turn && !usb_ctl(p->u, 0x22, 1, 0x100, w->ep, f, 3)) klog("usb: microphone: it does not say yes to %d times a second\n", w->rate);
    if (w->turn) { memset(f, 0, 3); if (usb_ctl(p->u, 0xA2, 0x81, 0x100, w->ep, f, 3) && (r = f[0] | f[1] << 8 | f[2] << 16) && r != w->rate) klog("usb: microphone: it says %d times a second\n", r); } if (w->fu && w->ac >= 0) usb_ctl(p->u, 0x21, 1, 0x100, w->fu << 8 | w->ac, &z, 1);      /* not muted */
    put_ = take_ = 0; pos = 48000; last = 0; gone_ = said = 0; since = ticks_ms(); on_ = k; if ((why = xhci_iso(usbport_ctl(p), p->port, p->route, w->ep, w->max & 0x7ff, w->every, came))) { on_ = -1; usb_ctl(p->u, 1, 11, 0, w->ifn, 0, 0); snprintf(say, 110, "the microphone on USB does not work: %s", why); return 0; } return 1;
}
void usbmic_close(void) { Part *p; Way *w; if (on_ < 0) return; w = &mic_[on_].w; p = at(on_); xhci_iso_off(!p); if (p) usb_ctl(p->u, 1, 11, 0, w->ifn, 0, 0); on_ = -1; }
/* is it still there? */
int usbmic_on(void) { if (on_ < 0) return 0; if (gone_ || !at(on_)) return 0; if (!said && ticks_ms() - since > 1500) { said = 1; if (!xhci_iso_got()) klog("usb: microphone: nothing has come in the first second and a half\n"); } return 1; }
