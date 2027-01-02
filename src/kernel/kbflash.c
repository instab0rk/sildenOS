/* Puts a firmware into a keyboard whose chip is an STM32F303 (Glorious' GMMK Pro, first version): kbflash <file.bin>. Such a chip has a loader in memory that cannot be written, which speaks DFU as ST has it (AN3156, UM0424): so whatever happens here, the
 * keyboard can be started in its loader again and written anew. In order: the file is looked at, the loader is waited for, all of the chip's memory is saved under /home/documents, then it is written, read back and compared, and the keyboard is started.
 * There is no keyboard meanwhile, so nothing is asked once it has begun. Test: tests/host/kbflash_test.sh */
#include "kernel.h"
#include "usb.h"
int usb_ctl(Io *u, int type, int req, int val, int idx, void *d, int len);
enum { BASE = 0x08000000, ALL = 256 * 1024, PAGE = 2048, WAIT = 180 }; enum { IDLE = 2, BUSY = 4, DLIDLE = 5, BAD_ = 10 };
static struct { Io *u; EFI_HANDLE h; int ifn; } D;
/* not when its cable was pulled out meanwhile: then what D.u points to is no more */
static int ctl_(int type, int req, int val, int idx, void *d, int len) { EFI_GUID g = { 0x2B2F68D6, 0x0CD2, 0x44cf, { 0x8E, 0x8B, 0xBB, 0xA2, 0x0B, 0x1B, 0x5B, 0x75 } }; if (!D.u || proto(D.h, g) != D.u) { D.u = 0; return 0; } return usb_ctl(D.u, type, req, val, idx, d, len); }
/* 0: this can be a firmware for that keyboard. Where the program begins, and the keyboard's name in it, as USB has it */
static const char *wrong_(const u8 *f, u64 n) {
    u32 sp, go; u64 i; static const char name[] = "GMMK Pro"; int k; if (!f) return "it cannot be read"; if (n < 8192 || n > ALL) return "its size is wrong: 8 to 256 KB"; memcpy(&sp, f, 4); memcpy(&go, f + 4, 4);
    if (sp < 0x20000000 || sp > 0x2000A000 || sp & 3 || go < BASE || go >= BASE + n || !(go & 1)) return "it is no program for this chip"; for (i = 0; i + 16 <= n; i++) { for (k = 0; k < 8 && f[i + 2 * k] == (u8)name[k] && !f[i + 2 * k + 1]; k++); if (k == 8) return 0; } return "it is not for a GMMK Pro";
}
static int state(int *bad) { u8 b[6]; u32 ms; if (!ctl_(0xA1, 3, 0, D.ifn, b, 6)) return -1; ms = b[1] | b[2] << 8 | b[3] << 16; if (ms > 5000) ms = 5000; if (ms) sleep_ms((int)ms); if (bad) *bad = b[0]; return b[4]; }
static int ready(void) { int i, s, bad; for (i = 0; i < 6; i++) { s = state(&bad); if (s == IDLE) return 1; if (s < 0) { sleep_ms(50); continue; } ctl_(0x21, s == BAD_ ? 4 : 6, 0, D.ifn, 0, 0); } return 0; }
/* something given to it, and done */
static int give(int block, void *d, int n) { int i, s, bad = 0; if (!ctl_(0x21, 1, block, D.ifn, d, n)) { ready(); return 0; } for (i = 0; i < 100; i++) { s = state(&bad); if (s == DLIDLE && !bad) return 1; if (s != BUSY && s != 3) break; } ready(); return 0; }
static int order_(int what, u32 at) { u8 b[5] = { (u8)what, (u8)at, (u8)(at >> 8), (u8)(at >> 16), (u8)(at >> 24) }; return give(0, b, 5); }      /* 0x21: the address from now on, 0x41: this page is emptied */
static int fetch(u32 from, u8 *o, int n) { int i; if (!ready() || !order_(0x21, BASE + from) || !ready()) return 0; for (i = 0; i * PAGE < n; i++) { int k = n - i * PAGE < PAGE ? n - i * PAGE : PAGE; if (!ctl_(0xA1, 2, 2 + i, D.ifn, o + i * PAGE, k)) { ready(); return 0; } } return ready(); }
static int burn(const u8 *f, int n) {
    static u8 b[PAGE]; int i, k, pages = (n + PAGE - 1) / PAGE; if (!ready()) return 0; for (i = 0; i < pages; i++) { if (!order_(0x41, BASE + i * PAGE)) return 0; if (i % 16 == 15) printf("."), redraw(); } if (!order_(0x21, BASE)) return 0;
    for (i = 0; i < pages; i++) { k = n - i * PAGE < PAGE ? n - i * PAGE : PAGE; memset(b, 0xFF, PAGE); memcpy(b, f + i * PAGE, k); if (!give(2 + i, b, PAGE)) return 0; if (i % 16 == 15) printf("."), redraw(); } return ready();
}
/* the loader of an STM32 whose memory is as large as that keyboard's. 1 it is there, -1 another chip */
static int find_(char *say, int cap) {
    EFI_GUID g = { 0x2B2F68D6, 0x0CD2, 0x44cf, { 0x8E, 0x8B, 0xBB, 0xA2, 0x0B, 0x1B, 0x5B, 0x75 } }; EFI_HANDLE *h; u64 n = 0, i; u8 t[18]; int k, r = 0; if (EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) return 0;
    for (i = 0; i < n && !r; i++) { Io *u = proto(h[i], g); Iface f; u16 *w = 0; if (!u || EFI_ERR(u->GetIf(u, &f)) || f.Class != 0xFE || f.Sub != 1 || !usb_ctl(u, 0x80, 6, 0x0100, 0, t, 18) || t[8] != 0x83 || t[9] != 0x04 || t[10] != 0x11 || t[11] != 0xDF) continue;
        say[0] = 0; if (f.iName && !EFI_ERR(u->GetStr(u, 0x409, f.iName, &w)) && w) { for (k = 0; k < cap - 1 && w[k]; k++) say[k] = w[k] < 127 ? (char)w[k] : '?'; say[k] = 0; BS->FreePool(w); } r = strstr(say, "/0x08000000/128*0002K") ? 1 : -1; D.u = u; D.h = h[i]; D.ifn = f.Num; }
    BS->FreePool(h); return r;
}
int c_kbflash(int c, char **v) {
    u64 n = 0, t; u8 *f = 0, *old = 0, *back = 0; const char *why; char s[120], p[200]; int i, k, only, ok = 0, last = -1; Clock w; if (c != 2) { printf("usage: kbflash <file.bin>      a new firmware for a GMMK Pro (first version); the old one is saved first\n       kbflash save            only saves the one that it has\n"); return 1; } only = !strcmp(v[1], "save");
    if (!only) { size_t z = 0; abs_path(p, v[1]); f = (u8 *)read_file(p, &z); n = z; if ((why = wrong_(f, n))) { printf(T_BAD "%s: %s." T_TEXT " Nothing was done.\n", v[1], why); free(f); return 1; } printf("%s is for this keyboard, %d KB.\n", v[1], (int)((n + 1023) / 1024)); }
    if (sys.readonly) { printf("This disk cannot be written to, so the old firmware could not be saved. Nothing was done.\n"); free(f); return 1; }
    printf("Now: 1. pull the keyboard's cable out  2. hold " T_HI "Esc" T_TEXT " down  3. put the cable in again  4. let go after two seconds.\n(Fn+Backspace does the same where the keys are QMK's own.) The rest goes by itself. Without it, all stays as it is: this waits for %d seconds.\n", WAIT); redraw();
    for (t = ticks_ms(); !(k = find_(s, sizeof s)) && ticks_ms() - t < WAIT * 1000; ) { int left = WAIT - (int)((ticks_ms() - t) / 1000); if (left / 10 != last) last = left / 10, printf("%d ", left), redraw(); if (interrupted()) break; sleep_ms(500); } printf("\n");
    if (k <= 0) { printf(k ? T_BAD "That is another chip (%s)." T_TEXT " Nothing was done. Plug the keyboard in again.\n" : "The keyboard's loader did not come. Nothing was done.%s\n", k ? s : ""); free(f); return 1; }
    printf("There it is. " T_HI "Leave the cable in until this says so." T_TEXT "\nSaving what is in it ..."); redraw(); klog("kbflash: the loader is there, %s\n", s); old = malloc(ALL); back = malloc(ALL); w = now();
    if (!old || !back || !fetch(0, old, ALL)) { printf(T_BAD " cannot be read, so nothing was written." T_TEXT " Plug the keyboard in again: it is as it was.\n"); goto out; }
    make_dir("/home/documents"); snprintf(p, sizeof p, "/home/documents/keyboard-%04d-%02d-%02d-%02d%02d%02d.bin", w.year, w.month, w.day, w.hour, w.min, w.sec); if (!write_file(p, old, ALL)) { printf(T_BAD " could not be saved, so nothing was written." T_TEXT "\n"); goto out; } { size_t z = 0; u8 *q = (u8 *)read_file(p, &z); int same = q && z == ALL && !memcmp(q, old, ALL); free(q); if (!same) { printf(T_BAD " was not saved rightly, so nothing was written." T_TEXT "\n"); goto out; } } printf(" %s\n", p);
    if (!only) { for (i = 0; i < 3 && !ok; i++) { printf(i ? "Once more " : "Writing "); redraw(); if (!burn(f, (int)n)) { printf(" it did not take all of it.\n"); continue; } printf(" comparing ..."); redraw(); ok = fetch(0, back, (int)n) && !memcmp(back, f, n); printf(ok ? " all of it is right.\n" : " not the same.\n"); } klog("kbflash: %s\n", ok ? "written and compared" : "FAILED");
        if (!ok) { printf(T_BAD "The new firmware is not in it rightly." T_TEXT " The keyboard is not broken: start kbflash again, pull the cable, hold Esc and put it in. If the loader does not come that way, there is a small button on the board inside the case, near the USB socket, to be held instead. Your old firmware is in %s.\n", p); goto out; } }
    else ok = 1; if (ready() && order_(0x21, BASE)) ctl_(0x21, 1, 2, D.ifn, 0, 0), state(0); printf(T_OK "Done." T_TEXT " If the keyboard does not type in a few seconds, pull its cable out and put it in again.\n");
    out: free(f); free(old); free(back); return !ok;
}
