/* The user of this PC: a name and a password, asked for at the start, after sleep, by "lock", with Start+L and after a while without
 * use. /system/user.cfg has the name and what PBKDF2 (HMAC-SHA256) makes of the password; the password itself is nowhere.
 * The form is a loop of its own that everything else waits behind: redraw() draws only the form while it is there, and Firefox gets
 * neither keys nor the screen. What it is not: the disk is not encrypted, so whoever starts the PC from a stick can read it. */
#include "kernel.h"
#include "../vendor/bearssl/inner.h"
#define CFG "/system/user.cfg"
void random_bytes(void *p, int n); void hotspot_clear(void); void scroll_off(void); int linux_on(void); int wren_tick(void); extern int *nobreak, brk_flag, screen_hold, kbd_caps; extern u64 last_key_at;
char user_name[40] = "root"; int locked;                                       /* locked: the form is on the screen */
void fp_password(void), fp_forget(void); int fp_lock_can(void);               /* fingerprint.c */
static struct { u8 salt[16], hash[32]; int iter, have; } U; static int after = 10, asked;   /* minutes until it locks by itself, 0: never */

static void derive(const char *pw, const u8 *salt, int iter, u8 *out) {
    br_hmac_key_context kc; br_hmac_context h; u8 u[32], one[4] = { 0, 0, 0, 1 }; int i, k; br_hmac_key_init(&kc, &br_sha256_vtable, pw, strlen(pw));
    br_hmac_init(&h, &kc, 0); br_hmac_update(&h, salt, 16); br_hmac_update(&h, one, 4); br_hmac_out(&h, u); memcpy(out, u, 32);
    for (i = 1; i < iter; i++) { br_hmac_init(&h, &kc, 0); br_hmac_update(&h, u, 32); br_hmac_out(&h, u); for (k = 0; k < 32; k++) out[k] ^= u[k]; }
}
static int right(const char *pw) { u8 h[32]; int i, d = 0; derive(pw, U.salt, U.iter, h); for (i = 0; i < 32; i++) d |= h[i] ^ U.hash[i]; return !d; }
static void hex(char *o, const u8 *b, int n) { int i; for (i = 0; i < n; i++) sprintf(o + 2 * i, "%02x", b[i]); }
static int unhex(const char *s, u8 *b, int n) { int i, k, v; for (i = 0; i < 2 * n; i++) { k = tolower((u8)s[i]); if (!isxdigit(k)) return 0; v = k <= '9' ? k - '0' : k - 'a' + 10; b[i / 2] = (u8)(i & 1 ? b[i / 2] << 4 | v : v); } return 1; }
static int save(void) { char b[300], s[40], h[70]; int n; if (!U.have) { n = snprintf(b, sizeof b, "lock=%d\n", after); } else { hex(s, U.salt, 16); hex(h, U.hash, 32); n = snprintf(b, sizeof b, "name=%s\nsalt=%s\niter=%d\nhash=%s\nlock=%d\n", user_name, s, U.iter, h, after); } return write_file(CFG, b, n); }
/* as many rounds as take a quarter of a second here, at least 20000 */
static void set_password(const char *pw) { u8 t[32]; u64 a = ticks_ms(); int ms; random_bytes(U.salt, 16); derive(pw, U.salt, 2000, t); ms = (int)(ticks_ms() - a) + 1; U.iter = 2000 * 250 / ms; if (U.iter < 20000) U.iter = 20000; if (U.iter > 2000000) U.iter = 2000000; derive(pw, U.salt, U.iter, U.hash); U.have = 1; }
void user_load(void) {
    char *t = read_file(CFG, 0), v[80]; if (!t) return; if (cfg_get(t, "lock", v, 80)) after = atoi(v);
    if (cfg_get(t, "name", v, 40) && *v) { snprintf(user_name, sizeof user_name, "%s", v); U.have = cfg_get(t, "salt", v, 80) && unhex(v, U.salt, 16) && cfg_get(t, "hash", v, 80) && unhex(v, U.hash, 32) && cfg_get(t, "iter", v, 80) && (U.iter = atoi(v)) > 0; } free(t);
}

/* ---- the form ---- */
enum { ENTER_, CREATE, CHANGE, REMOVE, NAME, CONFIRM };
static struct { const char *label; char s[130]; int secret; } F[3]; static int nf, cur, kind; static char msg[120]; static u64 wait_until; static int wrong;
static void field(const char *l, int secret) { F[nf].label = l; F[nf].secret = secret; memset(F[nf].s, 0, sizeof F[nf].s); nf++; }
static int mid(int y, int c, const char *s) { int n = 0; const char *p = s; while (*p) if ((*p++ & 0xC0) != 0x80) n++; text((sys.cols - n) / 2, y, c, C_BACK, "%s", s); return n; }
static const char *const day[] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" }, *const mon[] = { "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" };
static const char *const big[] = { "███ ", " █  ", "███ ", "███ ", "█ █ ", "███ ", "███ ", "███ ", "███ ", "███ ", "  ",   "█ █ ", "██  ", "  █ ", "  █ ", "█ █ ", "█   ", "█   ", "  █ ", "█ █ ", "█ █ ", "█ ",
    "█ █ ", " █  ", "███ ", "███ ", "███ ", "███ ", "███ ", "  █ ", "███ ", "███ ", "  ",   "█ █ ", " █  ", "█   ", "  █ ", "  █ ", "  █ ", "█ █ ", "  █ ", "█ █ ", "  █ ", "█ ",   "███ ", "███ ", "███ ", "███ ", "  █ ", "███ ", "███ ", "  █ ", "███ ", "███ ", "  " };
void clock_big(int y) { Clock c = now(); int i, k, d[5]; d[0] = c.hour / 10; d[1] = c.hour % 10; d[2] = 10; d[3] = c.min / 10; d[4] = c.min % 10; for (i = 0; i < 5; i++) { int px = (sys.cols - 17) / 2; for (k = 0; k < 5; k++) text(px, y + i, C_HI, C_BACK, "%s", big[i * 11 + d[k]]), px += d[k] == 10 ? 2 : 4; } }
int hid_keys(void); void usbhid_again(void); void lock_draw(void) {
    int w = 46, x = (sys.cols - w) / 2, y = sys.rows / 2 - 3, i, k; Clock c = now(); char t[120]; static const char *const head[] = { "", "WELCOME TO sildenOS", "NEW PASSWORD", "REMOVE THE PASSWORD", "NEW NAME", "IS IT YOU?" };
    void side_lock(void); side_lock(); hotspot_clear(); scroll_off(); fill(rect(0, 0, sys.cols, sys.rows), ' ', C_TEXT, C_BACK);
    if (kind == ENTER_) {
        if (y > 9) { clock_big(y - 9);
            { static const int mm[] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 }; int yy = c.year - (c.month < 3), wd = (yy + yy / 4 - yy / 100 + yy / 400 + mm[(c.month + 11) % 12] + c.day) % 7; snprintf(t, sizeof t, "%s %d %s", day[wd], c.day, mon[(c.month + 11) % 12]); mid(y - 3, C_SUB, t); } }
        mid(y, C_HI, user_name);
    } else { mid(y - 3, C_HI, head[kind]); if (kind == CREATE) mid(y - 1, C_TEXT, "Choose a user name and a password. They are asked for when the PC starts and when it is locked."); }
    y += 2; for (i = 0; i < nf; i++) {
        int n = 0, yy = y + i * 4; const char *p = F[i].s; while (*p) if ((*p++ & 0xC0) != 0x80) n++; box(rect(x, yy, w, 3), i == cur ? C_HI : C_LINE, C_BACK, F[i].label);
        if (F[i].secret) for (k = 0; k < n && k < w - 5; k++) put(x + 2 + k, yy + 1, 0x25CF, C_TEXT, C_BACK); else text(x + 2, yy + 1, C_TEXT, C_BACK, "%s", F[i].s); if (n > w - 5) n = w - 5;
        if (i == cur && cursor_shown()) put(x + 2 + n, yy + 1, 0x2588, C_HI, C_BACK); { Rect r = rect(x, yy, w, 3); hotspot(r, i == 0 ? K_F1 : i == 1 ? K_F2 : K_F3); }
    }
    y += nf * 4; if (ticks_ms() < wait_until) { snprintf(t, sizeof t, "Wrong password. Next try in %d s", (int)((wait_until - ticks_ms()) / 1000) + 1); mid(y, C_BAD, t); } else if (msg[0]) mid(y, C_BAD, msg);
    if (kbd_caps) mid(y + 1, C_GW, "Caps Lock is on");
    if (kind == ENTER_ && !hid_keys() && !sys.safemode) { const char *c = "No keyboard answers. A click here looks for one again"; int n = mid(sys.rows - 4, C_GW, c); hotspot(rect((sys.cols - n) / 2, sys.rows - 4, n, 1), K_F9); }      /* a new one that stays dead, and nothing else to click on */
    snprintf(t, sizeof t, "Keyboard: %s    %s", sys.keymap, kind == ENTER_ ? fp_lock_can() ? "Enter: go on, or lay a finger on the reader" : "Enter: go on" : nf > 1 ? "Tab: next field    Enter: go on    Esc: not now" : "Enter: go on    Esc: back"); mid(sys.rows - 2, C_SUB, t);
    { int f, m, p = battery(&f, &m); if (p >= 0) { snprintf(t, sizeof t, "BAT %d%%%s", p, f & 1 ? " charging" : ""); text(sys.cols - (int)strlen(t) - 2, 0, p <= 15 && !(f & 1) ? C_BAD : C_SUB, C_BACK, "%s", t); } }
    flush();
}
static void say(const char *s) { snprintf(msg, sizeof msg, "%s", s); }
static int name_ok(char *s) { const u8 *p = (u8 *)s; int n = 0; if (!*s) { say("The name is empty"); return 0; } for (; *p; p++, n++) if (*p <= 32 || strchr("/\\:@\"'=%[]", *p)) { say("The name can have letters, digits, - . and _"); return 0; } if (n > 24) { say("The name is too long"); return 0; } return 1; }
static int pw_ok(int a) { if (strlen(F[a].s) < 4) { say("The password needs at least 4 characters"); cur = a; return 0; } if (strcmp(F[a].s, F[a + 1].s)) { say("The two passwords are not the same"); cur = a + 1; F[a + 1].s[0] = 0; return 0; } return 1; }
static int check(int i) {                                                      /* the password in field i, with longer and longer waits */
    if (ticks_ms() < wait_until) return 0; say("One moment ..."); lock_draw(); msg[0] = 0; if (right(F[i].s)) { wrong = 0; return 1; }
    klog("LOGIN wrong password\n"); F[i].s[0] = 0; cur = i; if (++wrong >= 3) wait_until = ticks_ms() + (wrong > 8 ? 60000 : 2000 << (wrong - 3)); else say("Wrong password"); return 0;
}
static int done_(void) {                                                       /* Enter: 1 when the form is finished */
    msg[0] = 0;
    if (kind == ENTER_ || kind == CONFIRM) { if (!check(0)) return 0; fp_password(); return 1; }
    if (cur < nf - 1) { if (kind == CREATE && !cur && !name_ok(F[0].s)) return 0; cur++; return 0; }
    if (kind == NAME) { if (!name_ok(F[0].s)) return 0; strcpy(user_name, F[0].s); return 1; }
    if (kind == REMOVE) { if (!check(0)) return 0; U.have = 0; memset(U.hash, 0, 32); strcpy(user_name, "root"); fp_forget(); return 1; }
    if (kind == CREATE) { if (!name_ok(F[0].s)) { cur = 0; return 0; } if (!pw_ok(1)) return 0; strcpy(user_name, F[0].s); set_password(F[1].s); fp_password(); return 1; }
    if (!pw_ok(1)) return 0; if (!check(0)) return 0; set_password(F[1].s); return 1;
}
int testlink_unlock(void); int fp_unlock(const char **say), fp_lock_can(void); void fp_lock(int on);                                                     /* testlink.c */
static int form(int k) {
    int r = 0, l; if (locked) return 0; kind = k; nf = cur = 0; msg[0] = 0; if (k != ENTER_) wrong = 0;
    if (k == CREATE || k == NAME) field("User name", 0); if (k == CHANGE) field("Password now", 1); if (k == ENTER_ || k == REMOVE || k == CONFIRM) field("Password", 1); if (k == CREATE || k == CHANGE) field(k == CREATE ? "Password" : "New password", 1), field("The password once more", 1);
    locked = 1; (*nobreak)++; klog(k == ENTER_ ? "LOGIN locked\n" : "LOGIN form %d\n", k); popup_close(); set_status(C_TEXT, "Ready"); if (k == ENTER_) fp_lock(1);
    for (;;) {
        Key e; char *s = F[cur].s; lock_draw(); e = getkey(wren_tick()); brk_flag = 0; if (k == ENTER_ && testlink_unlock()) { r = 1; break; } if (k == ENTER_) { const char *t; if (fp_unlock(&t)) { r = 1; break; } if (*t) say(t); } if (!e.ch && !e.key) { void ask_tick(void); int term_waits(void); if (k == ENTER_ && term_waits()) ask_tick(); continue; }      /* who works for you goes on behind the lock: what Claude Code asks to be built is built */
        if (e.key == K_F9 && k == ENTER_ && !hid_keys()) { usbhid_again(); say("Looking for keyboards again. Try to type in a few seconds"); continue; } if (e.key >= K_F1 && e.key < K_F1 + nf) { cur = e.key - K_F1; continue; } if (e.key == K_ESC) { if (k != ENTER_) break; s[0] = 0; msg[0] = 0; continue; }
        if (e.key == K_DOWN || (e.ch == 9 && !e.shift)) { cur = (cur + 1) % nf; continue; } if (e.key == K_UP || e.ch == 9) { cur = (cur + nf - 1) % nf; continue; }
        if (e.key || e.alt || e.logo) continue; l = (int)strlen(s);
        if (e.ch == '\n') { if (done_()) { r = 1; break; } continue; } if (e.ctrl) { if (e.ch == 'u' || e.ch == 8) s[0] = 0; continue; }
        if (e.ch == 8) { while (l && (s[--l] & 0xC0) == 0x80); s[l] = 0; continue; }
        if (e.ch >= 32 && l < 120) { int c = e.ch; msg[0] = 0; if (c < 0x80) s[l++] = c; else if (c < 0x800) s[l++] = 0xC0 | c >> 6, s[l++] = 0x80 | (c & 63); else s[l++] = 0xE0 | c >> 12, s[l++] = 0x80 | (c >> 6 & 63), s[l++] = 0x80 | (c & 63); s[l] = 0; }
    }
    if (k == ENTER_) fp_lock(0); memset(F, 0, sizeof F); (*nobreak)--; locked = 0; last_key_at = ticks_ms(); klog("LOGIN %s\n", r ? "ok" : "left"); if (r && k != ENTER_ && k != CONFIRM && !save()) set_status(C_BAD, "This disk is read-only: the user is gone after a restart"); invalidate(); if (!screen_hold) redraw(); return r;
}
/* once at the start, while Linux gets ready behind it */
void user_boot(void) {
    int hold = screen_hold; void splash_draw(void); if (asked || sys.safemode && !U.have) return; asked = 1; if (sys.installer || (!U.have && sys.readonly)) return;
    if (!U.have) { char *t = read_file(CFG, 0); int no = t != 0; free(t); if (no) return; }                 /* there was one and it was removed, or "user none" */
    screen_hold = 0; invalidate(); form(U.have ? ENTER_ : CREATE); screen_hold = hold; if (hold) splash_draw();
}
static int want; void lock_soon(void) { want = 1; }
/* from getkey(): time to lock? */
int login_past(void) { return asked && !locked; }      /* somebody has signed in, or nobody has to */
void lock_tick(void) { if (locked || !asked || !U.have || screen_hold) { want = 0; return; } if (want || (after > 0 && ticks_ms() - last_key_at > (u64)after * 60000)) { want = 0; form(ENTER_); } }
int user_confirm(void) { return form(CONFIRM); }                              /* the password once more, before something that opens the PC is added */
int user_have(int *minutes) { *minutes = after; return U.have; }
int c_lock(int c, char **v) {
    if (c > 2 && !strcmp(v[1], "after")) { after = atoi(v[2]); if (after < 0) after = 0; save(); }
    else if (c > 1) { printf("usage: lock                  now (or Start+L)\n       lock after <minutes>  by itself when nobody uses the PC; lock after off: never\n"); return 1; }
    else { if (!U.have) { printf("There is no password yet. " T_HI "user new" T_TEXT " makes one.\n"); return 1; } want = 1; return 0; }
    if (after) printf("Locks after %d minute%s without use.\n", after, after == 1 ? "" : "s"); else printf("Does not lock by itself.\n"); return 0;
}
int c_user(int c, char **v) {
    const char *x = c > 1 ? v[1] : ""; if (!asked && !sys.installer) asked = 1;
    if (!strcmp(x, "new") && !U.have) { if (form(CREATE)) printf("Welcome, " T_HI "%s" T_TEXT ".\n", user_name); return 0; }
    if (U.have && !strcmp(x, "password")) { if (form(CHANGE)) printf(T_OK "The password was changed." T_TEXT "\n"); return 0; } if (U.have && !strcmp(x, "name")) { if (form(NAME)) printf("The name is " T_HI "%s" T_TEXT " now.\n", user_name); return 0; }
    if (U.have && !strcmp(x, "remove")) { if (form(REMOVE)) printf(T_GW "The PC starts without a password now." T_TEXT "\n"); return 0; }
    if (U.have) printf("User " T_HI "%s" T_TEXT ", with a password. %s\n", user_name, after ? "" : "The PC does not lock by itself."); else printf("There is no user yet.\n");
    if (U.have && after) printf("Locks after %d minutes without use.\n", after); printf(U.have ? "  user password    change the password\n  user name        change the name\n  user remove      no password any more\n  lock             lock the PC now (or Start+L); lock after 5: by itself\n" : "  user new         make one, with a password\n"); return *x != 0;
}
