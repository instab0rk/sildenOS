/* The fingerprint reader EgisTec EH576 (USB 1c7a:0576), as in the Lenovo Yoga 6. The firmware leaves it out, so our own USB driver talks to it (xhci.c). It knows nothing about fingers: it gives
 * pictures of 70 x 57 points, about 5 x 4 mm of skin, and everything else is done here. What it understands was found out by others: libfprint-egis0576 (P. Oster) and EgisTec-EH576 (Pengu601).
 * An order is "EGIS", a letter and two or more bytes; the answer "SIGE", the register, its value and 1. The pictures never leave this file's memory. Test, with a reader made of Python: tests/vm/fingerprint.py */
#include "kernel.h"
#include "fiber.h"
#include "fpmatch.h"
int xhci_find(int who, int (*is)(int speed, const u8 *dev), char *say, int n, int *busy), xhci_ctl(int who, int type, int req, int val, int idx, void *d, int len, int ms), xhci_out(int who, const u8 *d, int n, int ms), xhci_pipes(int who, const int *addr, const int *max, int every), xhci_hear(int who, int i, void (*fn)(const u8 *, int n, int bad)), xhci_there(int who); void xhci_close(int who), xhci_poll(void);
enum { WHO = 1, N = FP_W * FP_H, LEVEL = 0x58, TRY_AT = 0x0f };      /* LEVEL: how bright a picture without a finger is to be; the register that moves it */
static u8 in_[N + 512], pic[N], flat[N]; static volatile int got, bad_; static int up, level, gain0; static char why[160], seen_[700];

static void heard(const u8 *p, int n, int bad) { if (bad) { bad_++; return; } if (n > (int)sizeof in_ - got) n = (int)sizeof in_ - got; if (n > 0) { memcpy(in_ + got, p, n); got += n; } }
static void nap(void) { if (fib_on()) fib_sleep(ticks_ms() + 1); else BS->Stall(100); xhci_poll(); }
static int wait_for(int n, int ms) { u64 t = ticks_ms(); while (got < n) { if (bad_ > 3 || !xhci_there(WHO) || ticks_ms() - t > (u64)ms) return 0; nap(); } return 1; }
/* An order that is under way is never called off: the reader does not get over that until the PC is without power */
static int tell(const u8 *b, int n) { u8 o[24]; memcpy(o, "EGIS", 4); memcpy(o + 4, b, n); got = 0; if (xhci_out(WHO, o, 4 + n, 1000)) return 1; strcpy(why, "the reader takes no orders"); return 0; }
static int ask(int c, int a, int b) { u8 o[3]; o[0] = (u8)c; o[1] = (u8)a; o[2] = (u8)b; if (!tell(o, 3)) return -1; if (!wait_for(7, 800) || memcmp(in_, "SIGE", 4)) return -1; return in_[5]; }
#define READ(r) ask(0x60, r, 0)
#define SET(r, v) (ask(0x61, r, v) >= 0)
static int block(int at, const u8 *d, int n) { u8 o[20]; o[0] = 0x63; o[1] = (u8)at; o[2] = (u8)n; memcpy(o + 3, d, n); return tell(o, n + 3) && wait_for(7, 800); }
static int picture(u8 *to) {
    static const u8 get[3] = { 0x64, N >> 8, N & 255 }; if (!block(0x2c, (const u8 *)"\x00\x57", 2)) goto no; READ(0x2d); ask(0x62, 0x67, 3); READ(TRY_AT); if (!block(0x2c, (const u8 *)"\x00\x13", 2)) goto no; READ(0);
    if (!tell(get, 3)) return 0; if (!wait_for(N, 800)) goto no; memcpy(to, in_, N); return 1;
no: snprintf(why, sizeof why, "no picture comes (%d of %d bytes)", got, N); return 0;
}
static void sum_(const u8 *p, int *mean, int *var) { i64 a = 0, b = 0; int i; for (i = 0; i < N; i++) a += p[i], b += p[i] * p[i]; *mean = (int)(a / N); *var = (int)((b - a * a / N) / N); }
static int start_(void) {
    static const u8 ready[][3] = { {0x61,0x0a,0xfd}, {0x61,0x35,0x02}, {0x61,0x80,0}, {0x60,0x80,0}, {0x61,0x0a,0xfc} }, second[][3] = { {0x61,0x0a,0xf4}, {0x61,0x0c,0x44}, {0x61,0x50,3}, {0x60,0x50,3} }, last[][3] = { {0x61,0x23,0}, {0x61,0x24,0x38}, {0x61,0x20,0}, {0x61,0x21,0x45} };
    static const u8 power[] = { 0x0e, 0x36, 0x04, 0x0a, 0x2e, 0x04 }, sense[] = { 0x83, 0x24, 0x00, 0x44, 0x0f, 0x08, 0x20, 0x20, 0x01, 0x05, 0x12 }, send[3] = { 0x73, N >> 8, N & 255 }; int i, v = -1, lo, hi, best = 0x20, off = 999, m, s; static u8 grey[N];
    for (i = 0; i < 10; i++) { v = READ(0); if (v >= 0 && (v & 0xfe) == 0xaa) break; if (why[0]) return 0; if (fib_on()) fib_sleep(ticks_ms() + 50); else sleep_ms(50); } if (i == 10) { snprintf(why, sizeof why, v < 0 ? "the reader does not answer" : "the reader is not ready (%x)", v); return 0; }
    READ(1); for (i = 0; i < 5; i++) ask(ready[i][0], ready[i][1], ready[i][2]); block(1, (const u8 *)"\x0f\x07", 2); SET(0x0c, 0x22); SET(0x09, 0x83); block(0x26, power, 6); for (i = 0; i < 4; i++) ask(second[i][0], second[i][1], second[i][2]);
    memset(grey, 0x20, N); if (!tell(send, 3) || !xhci_out(WHO, grey, N, 1000)) { strcpy(why, "the reader takes no data"); return 0; } if (!wait_for(7, 1500)) { strcpy(why, "the reader does not answer after its data"); return 0; }      /* it says nothing before it has all of it */
    ask(0x60, 0x40, 0x96); block(0x09, sense, 11); block(0x26, power, 6); for (i = 0; i < 4; i++) ask(last[i][0], last[i][1], last[i][2]); READ(0); READ(1);
    if (gain0) { level = gain0; return SET(TRY_AT, level); }          /* known from last time */
    for (lo = 0, hi = 0x3f, i = 0; i < 6; i++) { int mid = (lo + hi) >> 1; if (!SET(TRY_AT, mid) || !picture(pic)) return 0; sum_(pic, &m, &s); if (abs(m - LEVEL) < off) off = abs(m - LEVEL), best = mid; if (m > LEVEL) hi = mid; else lo = mid; } level = best; return SET(TRY_AT, best);
}
static int is_fp(int speed, const u8 *d) {
    static u8 b[256]; int n, i, a[3] = { 0, 0, 0 }, m[3] = { 0, 0, 0 }; if (d[8] != 0x7a || d[9] != 0x1c || d[10] != 0x76 || d[11] != 5) return 0; if ((n = xhci_ctl(WHO, 0x80, 6, 0x200, 0, b, 255, 500)) < 9) return 0;
    for (i = 0; i + 1 < n && b[i] >= 2 && i + b[i] <= n; i += b[i]) if (b[i + 1] == 5 && b[i] >= 7 && (b[i + 3] & 3) == 2) { int k = b[i + 2] & 0x80 ? 1 : 2; if (!a[k]) a[k] = b[i + 2], m[k] = b[i + 4] | (b[i + 5] & 7) << 8; }
    return a[1] && a[2] && xhci_pipes(WHO, a, m, 4) && xhci_ctl(WHO, 0, 9, b[5], 0, 0, 0, 500) >= 0;
}
void fp_close(void) { up = 0; xhci_close(WHO); }
static int open_(void) {
    int busy; if (up && xhci_there(WHO)) return 1; up = 0; why[0] = 0; bad_ = 0; got = 0; if (!xhci_find(WHO, is_fp, seen_, sizeof seen_, &busy)) { strcpy(why, busy ? "no reader found; a USB controller with something plugged in was left alone" : "no fingerprint reader that sildenOS knows"); return 0; }
    if (!xhci_hear(WHO, 1, heard)) { strcpy(why, "the USB controller does not listen to the reader"); fp_close(); return 0; } if (!start_()) { klog("fingerprint: %s\n", why); fp_close(); return 0; } up = 1; klog("fingerprint: the reader is ready, level %x\n", level); return 1;
}

/* ---- the fingers: a few pictures of each, sealed with this PC's own key (vault.c), so the file is worth nothing elsewhere ---- */
#define CFG "/system/fingers"
extern volatile int brk_flag; extern int *nobreak;
enum { FINGERS = 5, VIEWS = 12, TAKE = 680, NEAR = 600, ON = 250, OFF = 215 };               /* TAKE: the mark that opens the lock. On a Yoga 6 wrong fingers reached 544, the right one mostly 655 to 849; see also tests/host/fpmatch_test.py */
typedef struct { char name[24]; int n; signed char v[VIEWS][N]; } Finger; typedef struct { char magic[8]; int level, flat_ok, n; u8 flat[N]; Finger f[FINGERS]; } Book; static Book *bk;
int vault_write(const char *path, const void *d, size_t n); i64 vault_open(char *b, size_t n); int user_have(int *minutes), user_confirm(void);
static signed char now_[N]; static FpHit hit; static int who_, view_, mark_, all_; static int busy_, enough;
/* Waiting goes through getkey(), so the pointer, the clock, the network and everything else go on meanwhile. enough: Esc or Ctrl+C */
static void rest_(int ms) { static u64 drawn; Key k; if (fib_on()) { fib_sleep(ticks_ms() + ms); return; } if (ticks_ms() - drawn > 500) redraw(), drawn = ticks_ms(); k = getkey(ms); if (brk_flag || k.key == K_ESC || (k.ctrl && k.ch == 'c')) enough = 1, brk_flag = 0; }
int fp_seen;                                        /* xhci.c met one */
static int book(void) {
    size_t n; char *t; if (bk) return 1; if (!(bk = calloc(1, sizeof *bk))) return 0; memcpy(bk->magic, "FINGER1", 8);
    if ((t = read_file(CFG, &n))) { if (vault_open(t, n) == sizeof *bk && !memcmp(t, bk->magic, 8)) memcpy(bk, t, sizeof *bk); free(t); if (bk->n < 0 || bk->n > FINGERS) bk->n = 0; } gain0 = bk->level; if (bk->flat_ok) memcpy(flat, bk->flat, N); return 1;
}
static int keep(void) { if (sys.readonly) return 0; bk->level = level; return vault_write(CFG, bk, sizeof *bk); }
int fp_fingers(void) { return book() ? bk->n : 0; }
void fp_forget(void) { if (bk) memset(bk, 0, sizeof *bk), memcpy(bk->magic, "FINGER1", 8), gain0 = level; if (exists(CFG)) { write_file(CFG, "", 0); remove_path(CFG); } }
static int look(int *var) { int m; if (!open_()) return 0; if (picture(pic)) { sum_(pic, &m, var); return 1; } klog("fingerprint: %s\n", why); fp_close(); return 0; }
/* the picture without a finger, of eight; 0: something lies on it all the time */
static int clean(int ms) {
    static int a[N]; int i, k = 0, v; u64 t = ticks_ms(); memset(a, 0, sizeof a);
    while (k < 8) { if (!look(&v)) return 0; if (v >= OFF) { k = 0; memset(a, 0, sizeof a); if (ticks_ms() - t > (u64)ms) { strcpy(why, "something lies on the reader"); return 0; } rest_(50); if (enough && !fib_on()) return 0; continue; } for (i = 0; i < N; i++) a[i] += pic[i]; k++; }
    for (i = 0; i < N; i++) flat[i] = (u8)((a[i] + 4) / 8); bk->flat_ok = 1; memcpy(bk->flat, flat, N); return 1;
}
static int mark(const FpHit *h) { return h->rank + h->edge / 5; }
static int score_(void *a) {                                                   /* on another core: now_ against all that is kept. all_: do not stop at the first that is good enough */
    int f, i; FpHit h; mark_ = 0; who_ = view_ = -1; memset(&hit, 0, sizeof hit); fp_probe(now_);
    for (f = 0; f < bk->n + (a != 0); f++) for (i = 0; i < bk->f[f].n; i++) { fp_compare(bk->f[f].v[i], &h); if (mark(&h) > mark_) mark_ = mark(&h), hit = h, who_ = f, view_ = i; if (mark_ >= TAKE && !all_) return 0; } return 0;
}
static void score(void *a) { int id = spawn(score_, a); if (id < 0) { score_(a); return; } while (!task_done(id)) rest_(3); task_join(id); }
/* A finger lies there: waits until it lies still and takes the picture with the most in it. How much skin is on it, in percent; 0: gone again */
static int touch(void) {
    static signed char o[N]; int i, v, last = 0, top = 0, c, best = 0; for (i = 0; i < 8; i++) { if (!look(&v)) return 0; if (v < OFF) break; if (i && abs(v - last) < last / 8 && v > top) { c = fp_prepare(pic, flat, o); if (c >= best) best = c, top = v, memcpy(now_, o, N); if (i >= 4) break; } last = v; rest_(25); } return best;
}
/* for the lock (login.c). A finger opens it only after the password was right once since the start, and five strangers in a row end that */
static volatile int watch, going, opened; static int allowed, strangers; static const char *tells = ""; int fp_lock_can(void) { return allowed && strangers < 5 && fp_fingers() > 0; }
void fp_password(void) { allowed = 1; strangers = 0; }
static void watch_(void *a) {
    int v, c, down = 0, bad = 0; u64 t = ticks_ms();
    while (watch && strangers < 5) {
        if (!look(&v)) { if (++bad > 4) { tells = ""; break; } fib_sleep(ticks_ms() + 1500); continue; } if (!bk->flat_ok) { if (!clean(3000)) { fib_sleep(ticks_ms() + 500); continue; } }
        if (v < OFF) down = 0; if (v < ON || down) { fib_sleep(ticks_ms() + (ticks_ms() - t > 120000 ? 150 : 50)); continue; }
        down = 1; t = ticks_ms(); c = touch(); if (!c || !watch) { down = 0; continue; } if (c < 60) { tells = "More of the finger, please"; continue; }
        all_ = 0; score(0); if (mark_ < TAKE && mark_ >= NEAR && watch && touch() >= 60) score(0);                  /* nearly: once more, it may lie better now */
        memset(now_, 0, N); if (!watch) break; if (mark_ >= TAKE) { strangers = 0; opened = 1; klog("fingerprint: %s\n", bk->f[who_].name); break; }
        klog("fingerprint: not known (%d)\n", mark_); tells = ++strangers < 5 ? "This finger is not known" : "Too many tries: the password, please"; 
    }
    going = 0;
}
int fp_unlock(const char **say) { int o = opened; opened = 0; *say = tells; tells = ""; return o; }
void fp_lock(int on) { Fib *f; watch = on && fp_lock_can() && !busy_; opened = 0; tells = ""; if (watch && !going) { going = 1; f = fib_go(watch_, 0); if (!f) going = 0, watch = 0; } }

static int wait_off(void) { int v; while (!enough) { if (!look(&v)) return 0; if (v < OFF) return 1; rest_(40); } return 0; }
static int next_touch(void) { int v, c; while (!enough) { if (!look(&v)) return 0; if (v >= ON && (c = touch())) return c; rest_(40); } return 0; }
static int add_(const char *name) {
    Finger *f; int c, same = 0; char nm[24]; if (bk->n == FINGERS) { printf("There are %d fingers already; fingerprint remove <number> makes room.\n", FINGERS); return 1; } if (!user_have(&c)) { printf("There is no password yet, so there is nothing to unlock. " T_HI "user new" T_TEXT " makes one.\n"); return 1; }
    if (*name) snprintf(nm, sizeof nm, "%s", name); else snprintf(nm, sizeof nm, "Finger %d", bk->n + 1); if (!user_confirm()) return 1;
    printf("Nothing on the reader, please ...\n"); redraw(); if (!clean(10000)) { if (!enough) printf(T_BAD "%s" T_TEXT "\n", why); return 1; }
    f = &bk->f[bk->n]; memset(f, 0, sizeof *f); snprintf(f->name, sizeof f->name, "%s", nm); printf("Lay your finger on the reader and lift it again, %d times. Each time a little differently: the middle, the tip, the left and\nthe right side, slightly turned. The reader sees only a small piece at a time. Esc ends it.\n", VIEWS); redraw();
    while (f->n < VIEWS) {
        if (!(c = next_touch())) break; if (c < 70) { printf(T_SUB "  more of the finger, please" T_TEXT "\n"); redraw(); wait_off(); continue; }
        all_ = 1; if (f->n) score((void *)1); if (f->n && who_ >= 0 && who_ < bk->n && mark_ >= TAKE) { printf(T_BAD "This finger is there already: %s." T_TEXT "\n", bk->f[who_].name); memset(f, 0, sizeof *f); return 1; }
        if (f->n && mark_ >= TAKE && hit.over > 88 && same < 3) { same++; printf(T_SUB "  the same place again, move it a little" T_TEXT "\n"); redraw(); wait_off(); continue; }
        same = 0; memcpy(f->v[f->n++], now_, N); printf("  %d of %d\n", f->n, VIEWS); redraw(); wait_off(); }
    memset(now_, 0, N); if (f->n < VIEWS) { memset(f, 0, sizeof *f); if (!enough) printf(T_BAD "%s" T_TEXT "\n", why); printf("Nothing was kept.\n"); return 1; } bk->n++; allowed = 1; strangers = 0;
    printf(keep() ? T_OK "%s is kept." T_TEXT " It opens the lock screen; after a start the password comes first.\nfingerprint test shows how well it is known.\n" : T_GW "%s counts until the next start: this disk can not be written." T_TEXT "\n", f->name); return 0;
}
static int test_(void) {
    int c, n = 0, ok = 0; u64 t; if (!bk->n) { printf("No finger is kept yet: fingerprint add\n"); return 1; } if (!bk->flat_ok && !clean(10000)) { printf(T_BAD "%s" T_TEXT "\n", why); return 1; }
    printf("Lay fingers on the reader, right ones and wrong ones; Esc ends it. From %d on it opens the lock.\n", TAKE); redraw();
    while ((c = next_touch())) { t = ticks_ms(); all_ = 1; score(0); n++; ok += mark_ >= TAKE; printf("%s  %4d" T_TEXT "  %s  (skin %d%%, %d ms, alike %d on %d%%, edge %d)\n", mark_ >= TAKE ? T_OK "known  " : T_BAD "unknown", mark_, who_ < 0 ? "nothing like it" : bk->f[who_].name, c, (int)(ticks_ms() - t), hit.same, hit.over, hit.edge); redraw(); wait_off(); }
    memset(now_, 0, N); if (!enough) { printf(T_BAD "%s" T_TEXT "\n", why); return 1; } printf("%d of %d known\n", ok, n); return 0;
}
int c_fingerprint(int n, char **v) {
    const char *x = n > 1 ? v[1] : ""; int i, m, s, k; u64 t = ticks_ms(); if (!book()) return 1; why[0] = 0;
    if (!strcmp(x, "remove")) { if (n < 3) { printf("fingerprint remove <number> | all\n"); return 1; } i = atoi(v[2]) - 1; if (!strcmp(v[2], "all")) { fp_forget(); printf("No finger is kept any more.\n"); return 0; } if (i < 0 || i >= bk->n) { printf("There is no finger %s.\n", v[2]); return 1; } printf("%s is gone.\n", bk->f[i].name); memmove(&bk->f[i], &bk->f[i + 1], (FINGERS - 1 - i) * sizeof(Finger)); memset(&bk->f[--bk->n], 0, sizeof(Finger)); if (!bk->n) fp_forget(); else keep(); return 0; }
    if (*x && strcmp(x, "add") && strcmp(x, "test") && strcmp(x, "report")) { printf("fingerprint add <name> | test | remove <number> | report\n"); return 1; }
    if (*x && !open_()) { printf(T_BAD "%s" T_TEXT "\n%s\n", why, seen_); return 1; } if (*x == 'a' || *x == 't') { busy_ = 1; enough = 0; (*nobreak)++; i = *x == 'a' ? add_(n > 2 ? v[2] : "") : test_(); (*nobreak)--; busy_ = 0; brk_flag = 0; return i; }
    if (*x) { printf("reader    EgisTec EH576, ready after %d ms\nlevel     %02x, registers 0: %02x 1: %02x\n", (int)(ticks_ms() - t), level, READ(0), READ(1));
        for (i = 0; i < 5; i++) { t = ticks_ms(); if (!picture(pic)) { printf(T_BAD "%s" T_TEXT "\n", why); return 1; } sum_(pic, &m, &s); k = (int)(ticks_ms() - t); { static u8 old[N]; i64 q = 0; int j; for (j = 0; j < N; j++) q += (pic[j] - old[j]) * (pic[j] - old[j]); memcpy(old, pic, N); printf("picture   %d ms, brightness %d, differences %d, noise %d%s\n", k, m, s, i ? (int)(q / 2 / N) : 0, s > ON ? ", a finger" : ""); } } return 0; }
    for (i = 0; i < bk->n; i++) printf("%d  %s\n", i + 1, bk->f[i].name); if (!bk->n) printf("No finger is kept.\n"); printf(T_SUB "fingerprint add <name> | test | remove <number> | report" T_TEXT "\n"); return 0;
}
