/* Swap space: when memory gets short, what has not been used for a while goes to the disk. "swap 8" makes 8 GB of it, "swap auto" as much as is needed at the
 * moment: nothing at first, 256 MB more whenever it gets full, and back to the files what was not needed for a minute (pager_move) or when the disk gets full.
 *
 * Where it is: in the partition with /home (STDfs), but not as a file. A file there is never written over in one place; every change goes to a new one, and the index and the map with it, which takes
 * memory just when there is none. So STDfs lends pieces of 1 MB that are free (stdfs_lend): swap.c writes to them directly, the file system never hears of it, and nothing on the disk says that they are
 * in use. That makes three things simple: a power cut leaves nothing behind, no snapshot, update or copy can contain it, and an older sildenOS just sees free room. No partition is made or changed.
 *
 * What is in it: pages of programs, so passwords too. All of it is encrypted (AES-128, counter mode) with a key that is made when the swap space is opened, and which is never written anywhere. The
 * counter begins with the place and how often that place was written, so no two pages ever get the same stream. A sum (CRC-32C) says whether what comes back is what went out.
 *
 * Who uses it: programs for Linux that run on sildenOS, Firefox above all (pager.c); and the Linux that Steam runs in, which sees it as a disk (vmdev.c) and does the rest itself. While that is open,
 * half of the space is its. sildenOS itself stays in memory. */
#include "swap.h"
#include "../vendor/bearssl/bearssl.h"
u32 stdfs_lend(EFI_FILE *root, u32 want, u64 leave); void stdfs_lend_less(EFI_FILE *root, u32 n); void stdfs_lend_end(EFI_FILE *root); int stdfs_lent_io(EFI_FILE *root, u32 piece, u32 at, u32 n, void *p, int wr); const char *stdfs_facts(EFI_FILE *root, u64 *o); u32 stdfs_sum(const void *page);
void random_bytes(void *p, int n); void aes_key(void *a, const u8 k[16]); void cpuid_(u32 leaf, u32 *out); void notify(int col, const char *cmd, const char *title, const char *f, ...); extern EFI_FILE *home_root;
#define CFG "/system/swap.cfg"
enum { MB = 1 << 20, MOST = 64, AUTO = 1000, STEP = 256 };      /* STEP: pieces, by which it grows */
Swap sw; static EFI_FILE *on_; static int want_gb;                           /* want_gb: what the setting says, 0: off, AUTO: as it is needed */

/* ---- the key ---- */
/* For processors with instructions for it, a page at once: rcx: the round keys (aligned), and behind them 256 blocks that are 0 but for a counter in the last byte; rdx: from; r8: to; r9: the first
 * block of the counter. Four blocks at a time: movdqa, pxor, nine times aesenc, aesenclast, pxor with the text (TinyCC's assembler does not know them) */
void aes_page(const void *k, const void *from, void *to, const void *iv);
asm(".text\n.globl aes_page\naes_page:\n"
" .byte 0xf3,0x41,0x0f,0x6f,0x29,0x66,0x0f,0xef,0x29,0x4c,0x8d,0x91,0xb0,0x00,0x00,0x00,0xb8,0x40,0x00,0x00,0x00,0x66,0x41,0x0f,0x6f,0x02,0x66,0x41,0x0f,0x6f,0x4a,0x10,0x66,0x41,0x0f,0x6f,0x52,0x20,0x66,0x41,0x0f,0x6f,0x5a,0x30,0x66,0x0f,0xef,0xc5\n"
" .byte 0x66,0x0f,0xef,0xcd,0x66,0x0f,0xef,0xd5,0x66,0x0f,0xef,0xdd,0x66,0x0f,0x6f,0x61,0x10,0x66,0x0f,0x38,0xdc,0xc4,0x66,0x0f,0x38,0xdc,0xcc,0x66,0x0f,0x38,0xdc,0xd4,0x66,0x0f,0x38,0xdc,0xdc,0x66,0x0f,0x6f,0x61,0x20,0x66,0x0f,0x38,0xdc,0xc4,0x66\n"
" .byte 0x0f,0x38,0xdc,0xcc,0x66,0x0f,0x38,0xdc,0xd4,0x66,0x0f,0x38,0xdc,0xdc,0x66,0x0f,0x6f,0x61,0x30,0x66,0x0f,0x38,0xdc,0xc4,0x66,0x0f,0x38,0xdc,0xcc,0x66,0x0f,0x38,0xdc,0xd4,0x66,0x0f,0x38,0xdc,0xdc,0x66,0x0f,0x6f,0x61,0x40,0x66,0x0f,0x38,0xdc\n"
" .byte 0xc4,0x66,0x0f,0x38,0xdc,0xcc,0x66,0x0f,0x38,0xdc,0xd4,0x66,0x0f,0x38,0xdc,0xdc,0x66,0x0f,0x6f,0x61,0x50,0x66,0x0f,0x38,0xdc,0xc4,0x66,0x0f,0x38,0xdc,0xcc,0x66,0x0f,0x38,0xdc,0xd4,0x66,0x0f,0x38,0xdc,0xdc,0x66,0x0f,0x6f,0x61,0x60,0x66,0x0f\n"
" .byte 0x38,0xdc,0xc4,0x66,0x0f,0x38,0xdc,0xcc,0x66,0x0f,0x38,0xdc,0xd4,0x66,0x0f,0x38,0xdc,0xdc,0x66,0x0f,0x6f,0x61,0x70,0x66,0x0f,0x38,0xdc,0xc4,0x66,0x0f,0x38,0xdc,0xcc,0x66,0x0f,0x38,0xdc,0xd4,0x66,0x0f,0x38,0xdc,0xdc,0x66,0x0f,0x6f,0xa1,0x80\n"
" .byte 0x00,0x00,0x00,0x66,0x0f,0x38,0xdc,0xc4,0x66,0x0f,0x38,0xdc,0xcc,0x66,0x0f,0x38,0xdc,0xd4,0x66,0x0f,0x38,0xdc,0xdc,0x66,0x0f,0x6f,0xa1,0x90,0x00,0x00,0x00,0x66,0x0f,0x38,0xdc,0xc4,0x66,0x0f,0x38,0xdc,0xcc,0x66,0x0f,0x38,0xdc,0xd4,0x66,0x0f\n"
" .byte 0x38,0xdc,0xdc,0x66,0x0f,0x6f,0xa1,0xa0,0x00,0x00,0x00,0x66,0x0f,0x38,0xdd,0xc4,0x66,0x0f,0x38,0xdd,0xcc,0x66,0x0f,0x38,0xdd,0xd4,0x66,0x0f,0x38,0xdd,0xdc,0xf3,0x0f,0x6f,0x22,0x66,0x0f,0xef,0xc4,0xf3,0x41,0x0f,0x7f,0x00,0xf3,0x0f,0x6f,0x62\n"
" .byte 0x10,0x66,0x0f,0xef,0xcc,0xf3,0x41,0x0f,0x7f,0x48,0x10,0xf3,0x0f,0x6f,0x62,0x20,0x66,0x0f,0xef,0xd4,0xf3,0x41,0x0f,0x7f,0x50,0x20,0xf3,0x0f,0x6f,0x62,0x30,0x66,0x0f,0xef,0xdc,0xf3,0x41,0x0f,0x7f,0x58,0x30,0x48,0x83,0xc2,0x40,0x49,0x83,0xc0\n"
" .byte 0x40,0x49,0x83,0xc2,0x40,0xff,0xc8,0x0f,0x85,0x88,0xfe,0xff,0xff,0xc3\n");
static u8 *keys_; static int fast_; static u32 salt; static br_aes_ct64_ctr_keys slow_;      /* keys_: 176 bytes of round keys and 4 KB of counters */
static void crypt_(const u32 *iv, const void *from, void *to) { if (fast_) { aes_page(keys_, from, to, iv); return; } if (to != from) memcpy(to, from, 4096); br_aes_ct64_ctr_run(&slow_, iv, 0, to, 4096); }
static int key_new(void) {
    u8 k[16]; u32 c[4], iv[4]; int i; if (!keys_ && !(keys_ = page_alloc(8192))) return 0; random_bytes(k, 16); random_bytes(&salt, 4); memset(keys_, 0, 8192); aes_key(keys_, k); for (i = 0; i < 256; i++) keys_[176 + i * 16 + 15] = (u8)i; br_aes_ct64_ctr_init(&slow_, k, 16); memset(k, 0, 16);
    cpuid_(1, c); fast_ = c[2] >> 25 & 1; if (fast_) { u8 *t = page_alloc(8192); if (!t) return 0; random_bytes(iv, 12); iv[3] = 0; for (i = 0; i < 4096; i++) t[i] = t[4096 + i] = (u8)(i * 7); crypt_(iv, t, t); fast_ = 0; crypt_(iv, t + 4096, t + 4096); fast_ = !memcmp(t, t + 4096, 4096); page_free(t, 8192); if (!fast_) klog("swap: the processor's AES is not used\n"); } return 1;
}
void swap_seal(u32 s, const void *page, void *to) { u32 iv[4]; sw.sum[s] = stdfs_sum(page); iv[0] = s; iv[1] = ++sw.gen[s]; iv[2] = salt; iv[3] = 0; crypt_(iv, page, to); }
int swap_unseal(u32 s, const void *from, void *page) { u32 iv[4]; if (!sw.gen[s]) return 0; iv[0] = s; iv[1] = sw.gen[s]; iv[2] = salt; iv[3] = 0; crypt_(iv, from, page); return stdfs_sum(page) == sw.sum[s]; }
int swap_busy(void) { return on_ != 0; }      /* room is lent to it (nvme.c wants some for a moment) */
int swap_io(u32 s, u32 n, void *p, int wr) { return on_ && stdfs_lent_io(on_, s / PIECE_SLOTS, s % PIECE_SLOTS, n, p, wr); }

/* ---- opening and closing it (main) ---- */
static void gb_(char *o, u64 n) { if (n < 1000 * (u64)MB) sprintf(o, "%d MB", (int)((n + MB - 1) / MB)); else if (n % (1024 * (u64)MB) == 0) sprintf(o, "%d GB", (int)(n >> 30)); else sprintf(o, "%d.%d GB", (int)(n >> 30), (int)((n & 0x3FFFFFFF) * 10 >> 30)); }
static void tables_free(void) { u64 z = (u64)sw.n * PIECE_SLOTS; if (sw.refs) page_free(sw.refs, z * 2); if (sw.gen) page_free(sw.gen, z * 4); if (sw.sum) page_free(sw.sum, z * 4); sw.refs = 0; sw.gen = sw.sum = 0; if (keys_) memset(keys_, 0, 4096); memset(&slow_, 0, sizeof slow_); }
static u64 leave_(void) { u64 o[8], l; stdfs_facts(home_root, o); l = o[0] / 20; return l < 2048ULL * MB ? 2048ULL * MB : l > 20480ULL * MB ? 20480ULL * MB : l; }      /* so much stays free for files */
/* less: take what there is when it is not enough (at the start of the PC). 0: no, and why */
static int open_(int gb, int less, char *why, int nw) {
    u64 o[8], l, z; u32 want = (u32)gb * 1024, got; char a[24], b[24]; *why = 0;
    if (sys.installer || sys.safemode) { snprintf(why, nw, "There is no swap space from the USB stick or in safe mode"); return 0; } if (!home_root) { snprintf(why, nw, "The swap space needs /home on STDfs: stdfs setup makes that"); return 0; }
    stdfs_facts(home_root, o); l = leave_(); if (gb == AUTO) { u64 g = (sys.mem_total + (1ULL << 30) - 1) >> 30; want = (u32)(g < 4 ? 4 : g > MOST ? MOST : g) * 1024; if (want > o[0] / MB) want = (u32)(o[0] / MB); } if (o[7]) { snprintf(why, nw, "/home can only be read"); return 0; }
    if (gb != AUTO && o[1] < l + (u64)want * MB && !less) { gb_(a, l); if (o[1] < l + 1024ULL * MB) snprintf(why, nw, "The disk is too full: %s have to stay free for your files", a); else gb_(b, (o[1] - l) >> 30 << 30), snprintf(why, nw, "There is room for %s at most, so that %s stay free for your files", b, a); return 0; }
    memset(&sw, 0, sizeof sw); got = gb == AUTO ? want : stdfs_lend(home_root, want, l); if (!got || (got < want && !less)) { stdfs_lend_end(home_root); snprintf(why, nw, "There is not enough free room in one piece on the disk"); return 0; } on_ = home_root; sw.n = sw.lim = sw.have = sw.most = got; if (gb == AUTO) sw.lim = sw.have = 0; z = (u64)got * PIECE_SLOTS;
    sw.refs = page_alloc(z * 2); sw.gen = page_alloc(z * 4); sw.sum = page_alloc(z * 4); if (!sw.refs || !sw.gen || !sw.sum || !key_new() || !pager_start()) { tables_free(); pager_free(); stdfs_lend_end(on_); on_ = 0; sw.n = 0; snprintf(why, nw, "There is not enough memory to begin with"); return 0; }
    memset(sw.refs, 0, z * 2); memset(sw.gen, 0, z * 4); memset(sw.sum, 0, z * 4); mem_look(); sw.grows = gb == AUTO; sw.on = 1; gb_(a, (u64)got * MB); klog("swap: %s%s, encrypted%s\n", gb == AUTO ? "as much as is needed, at most " : "", a, fast_ ? " with the processor's AES" : ""); if (got < want) snprintf(why, nw, "The disk has only room for %s", a); return 1;
}
/* more of the disk. Called while a program waits for a page, so it is quick: a few bits in a map that is in memory */
int swap_grow(void *x) {
    u32 had = sw.have, want; (void)x; if (!sw.on || !sw.grows || sw.bad || !on_) return 0; pager_still(); if (sw.used + STEP * PIECE_SLOTS / 2 < sw.have * PIECE_SLOTS) return 1; want = had + STEP > sw.n ? sw.n : had + STEP; if (want > had) sw.lim = sw.have = stdfs_lend(on_, want, leave_()); if (sw.have == had) sw.stuck = 1; return sw.have > had;
}
static void shut_(void) { if (!sw.n) return; sw.on = 0; pager_free(); tables_free(); if (on_) stdfs_lend_end(on_); on_ = 0; memset(&sw, 0, sizeof sw); }
static int close_(char *why, int nw) {
    if (!sw.on) return 1; if (sw.vmbusy) { snprintf(why, nw, "Steam uses it. Close Steam first (steam close)"); return 0; } if (!pager_back(why, nw)) return 0; shut_(); klog("swap: off\n"); return 1;
}
/* STDfs goes away, and the room with it. Only the installer and "stdfs" do that, when no program runs */
void swap_lost(void) { if (sw.n) { if (sw.used || sw.vmbusy) klog("swap: it is lost, with %d pages in it\n", (int)sw.used); on_ = 0; sw.bad = 1; sw.on = 0; } }
static void save(void) { char b[40]; int n = want_gb == AUTO ? sprintf(b, "gb=auto\n") : sprintf(b, "gb=%d\n", want_gb); if (!sys.readonly && !write_file(CFG, b, n)) printf(T_GW "It could not be saved for the next start." T_TEXT "\n"); }
void swap_begin(void) {
    char *t = read_file(CFG, 0), v[20], why[160]; if (t && cfg_get(t, "gb", v, 20)) want_gb = !strcmp(v, "auto") ? AUTO : atoi(v); free(t); if (want_gb < 1 || (want_gb > MOST && want_gb != AUTO)) want_gb = 0; if (!want_gb || sys.installer || sys.safemode) return;
    if (!open_(want_gb, 1, why, sizeof why)) klog("swap: %s\n", why); else if (why[0]) klog("swap: %s\n", why);
}
const char *swap_get(void) { static char b[24]; if (!want_gb) return "off"; if (want_gb == AUTO) return "auto"; sprintf(b, "%d", want_gb); return b; }      /* for SETTINGS */
/* "swap auto": gives room back. Not while memory is short: a minute after the last page went out. At once when files have less room than they should */
static void fit_(u64 t) {
    static u64 quiet, tried, next, n; static int done; static u32 had; u64 o[8], l, k; int r; u64 b = ticks_ms(); while ((r = pager_move()) == 1 && ticks_ms() - b < 4); if (r == 1) return;
    if (r) { char a[24], c[24]; done = 1; gb_(a, (u64)had * MB); gb_(c, (u64)sw.have * MB); if (r == 3) ; else if (r == 2) klog("swap: %s on the disk now, it was %s\n", c, a); else klog("swap: it could not be made smaller now\n"); n = pager_n[0]; }
    if (t < next) return; next = t + 1000; sw.stuck = 0; if (!sw.on || !sw.grows || sw.bad || !on_) return; stdfs_facts(on_, o); l = leave_(); k = sw.have + (o[1] > l ? (o[1] - l) / MB : 0); sw.most = k > sw.n ? sw.n : (u32)k;
    if (n != pager_n[0]) n = pager_n[0], quiet = t, done = 0; if (!sw.have) return; k = sw.have - (sw.used + PIECE_SLOTS - 1) / PIECE_SLOTS; had = sw.have;
    if (o[1] < l ? t - tried >= 5000 && (!done || k) : t - quiet >= 60000 && t - tried >= 10000 && (!done || k >= 32)) tried = t, pager_fit(o[1] < l);
}
/* main, now and then */
void swap_tick(void) {
    static u64 at; static int told; u64 t = ticks_ms(); const char *w; if (sw.on && sw.grows) fit_(t); if (t - at < 1000) return; at = t; mem_look(); if ((w = mem_short(1))) notify(C_BAD, "", "The memory is full", sw.on ? "%s was ended: the memory and the swap space are full" : "%s was ended. Swap space would help: type swap auto", w);
    if (sw.bad && !told) told = 1, notify(C_BAD, "", "Swap space", "The disk does not take what is written there. No more memory goes to it");
}

/* ---- the disk for Steam's Linux (main) ---- */
static u32 vm0; static u8 *bounce;
u64 swap_vm_open(void) {                                                      /* half of it, from the end, if programs have nothing there */
    u32 k, p; if (!sw.on || sw.bad || sw.vmbusy || sw.grows) return 0; if (!bounce && !(bounce = page_alloc(MB))) return 0; for (k = 0; k < sw.n / 2; k++) { u16 *r = sw.refs + (u64)(sw.n - 1 - k) * PIECE_SLOTS; for (p = 0; p < PIECE_SLOTS && !r[p]; p++); if (p < PIECE_SLOTS) break; }
    if (k < 64) return 0; vm0 = sw.lim = sw.n - k; sw.vm = k; sw.vmbusy = 1; return (u64)k * MB;
}
static u32 vm_nr, vm_nw; static u64 vm_t; void swap_vm_took(u64 t) { vm_t += t; }
void swap_vm_close(void) { u64 i; if (!sw.vmbusy) return; if (vm_nr | vm_nw) klog("swap: Steam's Linux read %u times and wrote %u times, which took %d ms\n", vm_nr, vm_nw, (int)(vm_t / tsc_ms())); vm_nr = vm_nw = 0; vm_t = 0; for (i = (u64)vm0 * PIECE_SLOTS; i < (u64)sw.n * PIECE_SLOTS; i++) sw.refs[i] = 0; sw.vmbusy = sw.vm = 0; sw.lim = sw.n; }
/* whole pages. refs says which were written since it was opened; the others are zeros */
int swap_vm_rw(u64 p, u8 *b, u64 n, int write) {
    if (!sw.vmbusy || (p | n) & 4095 || p + n > (u64)sw.vm * MB) return 0; if (write) vm_nw++; else vm_nr++;
    while (n) { u32 s = vm0 * PIECE_SLOTS + (u32)(p >> 12), k = PIECE_SLOTS - s % PIECE_SLOTS, i; if (k > n >> 12) k = (u32)(n >> 12);
        if (write) { for (i = 0; i < k; i++) swap_seal(s + i, b + i * 4096, bounce + i * 4096), sw.refs[s + i] = 1; if (!swap_io(s, k, bounce, 1)) return 0; sw.vmout += k; }
        else { int t, any = 0; for (i = 0; i < k; i++) any |= sw.refs[s + i]; if (!any) memset(b, 0, (u64)k * 4096); else for (t = 0; ; t++) { u32 bad = 0; if (!swap_io(s, k, bounce, 0)) return 0; for (i = 0; i < k; i++) if (!sw.refs[s + i]) memset(b + i * 4096, 0, 4096); else if (!swap_unseal(s + i, bounce + i * 4096, b + i * 4096)) bad++; if (!bad) break; if (t) { klog("swap: %d pages of Steam's Linux have changed on the disk\n", (int)bad); return 0; } } sw.vmin += k; }
        p += (u64)k << 12; b += (u64)k << 12; n -= (u64)k << 12; } return 1;
}

/* ---- the command ---- */
static int c_swap(int c, char **v) {
    char why[200], a[64], b[24], d[24]; int gb; u64 o[8]; why[0] = 0;
    if (c > 1 && !strcmp(v[1], "off")) { if (sys.installer) { printf("Not from the USB stick.\n"); return 1; } want_gb = 0; save(); if (!close_(why, sizeof why)) { printf(T_GW "It stays on until the next start. " T_TEXT "%s\n", why); return 0; } printf("The swap space is off, and its room on the disk is free again.\n"); return 0; }
    if (c > 1) { char *e; gb = !strcmp(v[1], "auto") && c == 2 ? AUTO : (int)strtoul(v[1], &e, 10); if (gb != AUTO) if (gb < 1 || gb > MOST || (*e && stricmp(e, "gb")) || c > 3 || (c == 3 && stricmp(v[2], "gb"))) { printf("usage: swap [auto | <GB> | off]\n  swap auto  as much of the disk as is needed, and none when nothing is\n  swap 8    8 GB of the disk for what does not fit into the memory\n  swap off  none\n"); return 1; }
        if (sw.on && sw.grows && gb == AUTO) { want_gb = gb; save(); printf("The swap space grows and shrinks by itself already.\n"); return 0; } if (sw.on && !sw.grows && sw.n == (u32)gb * 1024) { want_gb = gb; save(); printf("The swap space has %d GB already.\n", gb); return 0; }
        if (sw.on && !close_(why, sizeof why)) { want_gb = gb; save(); printf(T_GW "It gets its new size at the next start. " T_TEXT "%s\n", why); return 0; } if (!open_(gb, 0, why, sizeof why)) { int was = want_gb; char w2[160]; if (was && was != gb) open_(was, 1, w2, sizeof w2); printf(T_BAD "%s" T_TEXT "\n", why); return 1; }
        want_gb = gb; save(); if (gb == AUTO) { gb_(a, (u64)sw.n * MB); printf(T_OK "The swap space grows and shrinks by itself." T_TEXT " It takes nothing of the disk until the memory gets short, then up to %s, and gives that back later. What is written there is encrypted.\n", a); return 0; } printf(T_OK "%d GB of swap space." T_TEXT " It is used only when the memory gets short, by Firefox and other programs for Linux, and by Steam. What is written there is encrypted.\n", gb); return 0; }
    mem_look(); gb_(a, sys.mem_total); gb_(b, mem_left()); printf(T_SUB "memory    " T_TEXT "%s, %s free\n", a, b); if (!sw.on) { if (want_gb) printf(T_SUB "swap      " T_BAD "%s is wanted, but it is not on" T_TEXT ": see log\n", swap_get()); else printf(T_SUB "swap      " T_TEXT "off. " T_HI "swap auto" T_TEXT " uses the disk for what does not fit into the memory, as much as is needed\n"); return 0; }
    gb_(a, (u64)sw.have * MB); gb_(b, (u64)sw.used * 4096); if (sw.grows) { gb_(d, (u64)sw.most * MB); strcat(a, " on the disk now, up to "); strcat(a, d); } else strcat(a, " on the disk"); printf(T_SUB "swap      " T_TEXT "%s, encrypted%s\n" T_SUB "used by   " T_TEXT "Firefox and other programs: %s", a, sw.bad ? T_BAD ", but the disk does not take it" T_TEXT : "", b); if (sw.vmbusy) { u64 i, n = 0; for (i = (u64)sw.lim * PIECE_SLOTS; i < (u64)sw.n * PIECE_SLOTS; i++) n += sw.refs[i]; gb_(a, (u64)sw.vm * MB); gb_(b, n * 4096); printf(", Steam: up to %s of its %s", b, a); }
    gb_(a, (sw.out + sw.vmout) * 4096); gb_(b, (sw.in + sw.vmin) * 4096); printf("\n" T_SUB "since on  " T_TEXT "%s written, %s read\n", a, b); if (want_gb != AUTO && (u32)want_gb * 1024 > sw.n) printf(T_GW "%d GB are wanted, but the disk has no room for more." T_TEXT "\n", want_gb); if (home_root) { stdfs_facts(home_root, o); gb_(d, o[1]); printf(T_SUB "/home     " T_TEXT "%s free\n", d); } return 0;
}
void swap_cmds(void) { add_command("swap", "room on the disk for what does not fit into the memory: swap [auto | <GB> | off]", c_swap); }
