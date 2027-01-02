/* The lights in the case. Gigabyte's boards have a chip by ITE for them on USB (048d:5711, 5702, 8297; "RGB Fusion 2"), with three headers for strips and fans whose LEDs have a colour each (ARGB), and one or two for strips of one colour.
 * How many LEDs hang on a header: newer parts ("ARGB Gen2") answer when the chip asks them (look_), one after the other, each with its number. Older ones cannot answer, their wire leads only one way; for those the window
 * LIGHTS walks a white LED along until you say that it stands on the last one. The chip does the effects by itself, so they cost no time.
 * What goes to the chip is a report of 64 bytes, 0xCC and a command. Only those that it forgets without power are used: never 0x33 (order of the colours), 0x47 and 0x5E (its own memory).
 * Nothing is sent to it before somebody has used "lights", and after that what was chosen is set again at each start (/system/lights.cfg). Test: tests/host/rgb_test.sh */
#include "kernel.h"
#include "usb.h"
int usb_ctl(Io *u, int type, int req, int val, int idx, void *d, int len); int usb_each(int i, int *vid, int *pid, u32 *what, char *name); u32 theme_rgb(int c);
#define CFG "/system/lights.cfg"
enum { Z = 4, NPART = 15 }; enum { OFF_, STATIC, PULSE, BLINK, CYCLE, WAVE = 6, RANDOM = 8, FADE = 20 };      /* FADE is ours: each LED is told its colour */
#define WHOLE(e) ((e) == WAVE || (e) == FADE)      /* goes over all headers, or none */
static const struct { const char *name; u8 led, head, mask, scan; } zones[Z] = { { "ARGB 1", 5, 0x58, 1, 0x3C }, { "ARGB 2", 6, 0x59, 2, 0x3D }, { "ARGB 3", 7, 0x62, 8, 0x38 }, { "LED strip", 4, 0, 0, 0 } };      /* led: its bit for effects; head: where colours one by one go; mask: switches the chip's own effects off there; scan: the question, and two more is the answer */
static struct { int effect, speed, bright, count, by; u32 color; int n, part[NPART]; } z[Z];      /* by: who knows the count: 0 nobody, 1 the parts themselves, 2 you */
static struct { Io *u; EFI_HANDLE h; int ifn, pid, gen2, lamps, clean, wave, rest; char name[30]; u32 order[3]; } C; static int tried, used, theme_, step_, walk = -1, at_; static u64 when; static char why[100]; static u32 last_theme; static int nfade = 4;      /* so many of the zones' colours are faded into each other */
static const struct { const char *n; int e; } effects[] = { { "off", OFF_ }, { "static", STATIC }, { "pulse", PULSE }, { "blink", BLINK }, { "cycle", CYCLE }, { "wave", WAVE }, { "random", RANDOM }, { "fade", FADE } }; enum { NE = sizeof effects / sizeof *effects };

/* ---- the chip ---- */
static int put_(u8 *b) { b[0] = 0xCC; if (b[1] == 0x33 || b[1] == 0x47 || b[1] == 0x5E) return 0; return C.u && usb_ctl(C.u, 0x21, 9, 0x03CC, C.ifn, b, 64); }      /* what would be written down for good never leaves */
static int cmd(int a, int x, int y) { u8 b[64]; memset(b, 0, 64); b[1] = a; b[2] = x; b[3] = y; return put_(b); }
static int get_(u8 *b) { memset(b, 0, 64); b[0] = 0xCC; return C.u && usb_ctl(C.u, 0xA1, 1, 0x03CC, C.ifn, b, 64); }
static u32 le(const u8 *p) { return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24; }
static int is_chip(int v, int p) { return v == 0x048D && (p == 0x5711 || p == 0x5702 || p == 0x8297); }
/* the part of it that takes these reports says so in its description: page FF89, report CC */
static int open_(void) {
    EFI_GUID g = { 0x2B2F68D6, 0x0CD2, 0x44cf, { 0x8E, 0x8B, 0xBB, 0xA2, 0x0B, 0x1B, 0x5B, 0x75 } }; EFI_HANDLE *h; u64 n = 0, i; u8 b[64], d[256], t[18]; int k; if (C.u) { if (proto(C.h, g) == C.u) return 1; C.u = 0; } if (tried && ticks_ms() - when < 3000) return 0; tried = 1; when = ticks_ms(); strcpy(why, "there is no chip for lights that sildenOS knows");
    if (EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) return 0;
    for (i = 0; i < n && !C.u; i++) { Io *u = proto(h[i], g); Iface f; if (!u || EFI_ERR(u->GetIf(u, &f)) || f.Class != 3 || !usb_ctl(u, 0x80, 6, 0x0100, 0, t, 18) || !is_chip(t[8] | t[9] << 8, t[10] | t[11] << 8)) continue; memset(d, 0, sizeof d); usb_ctl(u, 0x81, 6, 0x2200, f.Num, d, 255); for (k = 0; k < 250 && !(d[k] == 6 && d[k + 1] == 0x89 && d[k + 2] == 0xFF); k++); if (k == 250) continue; C.u = u; C.h = h[i]; C.ifn = f.Num; C.pid = t[10] | t[11] << 8; }
    BS->FreePool(h); if (!C.u) return 0; if (!cmd(0x60, 0, 0) || !get_(b)) { strcpy(why, "the chip for the lights does not answer"); C.u = 0; return 0; }
    C.gen2 = b[3] == 1 && b[11] & 1 && C.pid != 0x8297; C.lamps = b[11] >> 1 & 1; memcpy(C.name, b + 12, 28); C.name[28] = 0; for (k = 0; C.name[k]; k++) if ((u8)C.name[k] < 32 || (u8)C.name[k] > 126) C.name[k] = ' '; C.order[0] = le(b + 44); C.order[1] = le(b + 48); C.order[2] = 0; if (C.pid == 0x5711 && cmd(0x61, 0, 0) && get_(b)) C.order[2] = le(b + 4);
    klog("lights: %s, %04x, %s\n", C.name, C.pid, C.gen2 ? "can ask how many LEDs there are" : "cannot ask how many LEDs there are"); C.clean = C.wave = 0; C.rest = -1; return 1;
}
static int bucket(int n) { return !n || n > 64 ? 2 : n > 32; }      /* not known: as if it was long, or the end of it stays as it is */
static void counts(int all) { u8 b[64]; memset(b, 0, 64); b[1] = 0x34; b[2] = all ? 0x22 : bucket(z[1].count) << 4 | bucket(z[0].count); b[3] = all ? 2 : bucket(z[2].count); put_(b); }
static int apply(int mask) { return cmd(0x28, mask, mask >> 8); }
/* The board starts with a rainbow in slot 2, which lies over everything, whatever the others say. So all slots are emptied before the first change, and after a wave, which is the same thing */
static void clean_(void) { int i; if (C.clean) return; C.clean = 1; C.wave = 0; if (C.lamps) cmd(0x48, 0, 0); for (i = 0; i < 8; i++) cmd(0x20 + i, 0, 0); if (C.pid == 0x5711) for (i = 0; i < 3; i++) cmd(0x90 + i, 0, 0); apply(C.pid == 0x5711 ? 0x7FF : 0xFF); cmd(0x31, 0, 0); }
/* mask: on which headers the chip's own effects rest, so that each LED can be told its colour */
static void rest_(int mask) { if (C.rest == mask) return; C.rest = mask; cmd(0x32, mask, 0); sleep_ms(50); }
static void slot_(int led, int mask, int e, int speed, int bright, u32 c) {
    u8 b[64]; u16 p[4] = { 0, 0, 0, 0 }; int s = 10 - speed, par = 0, two = 0; memset(b, 0, 64); b[1] = 0x20 + led; b[2] = mask; b[3] = mask >> 8; if (e == PULSE) p[0] = p[1] = s <= 6 ? 400 + s * 100 : 1000 + (s - 6) * 200, p[2] = 200; if (e == BLINK) p[0] = p[1] = 100, p[2] = s * 200 + 700;
    if (e == CYCLE) p[0] = s * 100 + 300 + (s > 8 ? 1300 * (s - 8) : 0), p[1] = p[0] - 200, par = 7; if (e == WAVE) p[0] = ((s + 1) * (s + 1) + s + 11) * 5 / 2, par = 7, two = 1; if (e == RANDOM) p[0] = 100, par = 1, two = 5;
    b[11] = e ? e : STATIC; b[12] = e ? bright * 255 / 100 : 0; c = e ? c : 0; b[14] = c; b[15] = c >> 8; b[16] = c >> 16; memcpy(b + 22, p, 8); b[30] = par; b[31] = two; put_(b);
}
/* while they follow the theme: another of its colours on each header */
static u32 strong(u32 c); static u32 themed(int i) { static const u8 which[Z] = { C_TEXT, C_GW, C_PC, C_SUB }; return strong(theme_rgb(which[i])); }
static u32 theme_now(void) { return theme_rgb(C_TEXT) ^ theme_rgb(C_GW) << 1 ^ theme_rgb(C_PC) << 2 ^ theme_rgb(C_SUB) << 3; }
/* n LEDs of a header one by one, 19 in a report */
static void each_(int zone, int n, u32 (*what)(int i, int zone)) {
    int i, k, o = 0; u32 ord = C.order[zone]; u8 b[64]; int r = ord >> 16 & 255, g = ord >> 8 & 255, l = ord & 255; if (r > 2 || g > 2 || l > 2 || r == g || g == l || r == l) r = 1, g = 0, l = 2;
    for (i = 0; i < n; i += k) { int j; k = n - i < 19 ? n - i : 19; memset(b, 0, 64); b[1] = zones[zone].head; b[2] = o; b[3] = o >> 8; b[4] = k * 3; for (j = 0; j < k; j++) { u32 c = what(i + j, zone); b[5 + j * 3 + r] = c >> 16; b[5 + j * 3 + g] = c >> 8; b[5 + j * 3 + l] = c; } o += k * 3; put_(b); }
}
/* LED i of a fade: round through the colours and back to the first, once over the strip, or every 32 LEDs when nobody knows how long it is. Halfway between two strong colours lies a grayish one, so some of what is the same in all three is taken out */
static u32 faded(int i, int zone) {
    int len = z[zone].count > 1 ? z[zone].count : 32, n = theme_ ? 4 : nfade, at = (i % len) * n * 256 / len, k = at >> 8, f = at & 255, j, v[3], lo = 255, hi = 0; u32 a = theme_ ? themed(k) : z[k].color, b = theme_ ? themed((k + 1) % n) : z[(k + 1) % n].color, c = 0;
    for (j = 0; j < 3; j++) { v[j] = ((int)(a >> (16 - 8 * j) & 255) * (256 - f) + (int)(b >> (16 - 8 * j) & 255) * f) >> 8; if (v[j] < lo) lo = v[j]; if (v[j] > hi) hi = v[j]; } j = hi - lo < 80 ? hi - lo : 80; lo = lo * j / 100; for (j = 0; j < 3; j++) c = c << 8 | (u32)((hi > lo ? (v[j] - lo) * hi / (hi - lo) : v[j]) * z[zone].bright / 100); return c;
}
static u32 walked(int i, int zone) { (void)zone; return i < at_ - 1 ? 0x0000A0 : i == at_ - 1 ? 0xFFFFFF : 0; }
void kb_light(u32 c, int bright);      /* kblight.c: a keyboard has the main colour */
static int kb_bright = 100, dark_; extern int locked;      /* the keyboard has a brightness of its own. dark_: the PC is locked, and all lights are off until somebody is back */
static int set_all(void) {
    int i, m = 0; kb_light(theme_ ? themed(0) : z[0].color, z[0].effect && !locked ? kb_bright : 0); if (!open_()) return 0; dark_ = locked != 0;
    if (locked) { if (C.wave) C.clean = 0; clean_(); rest_(0); for (i = 0; i < Z; i++) m |= 1 << zones[i].led, slot_(zones[i].led, 1 << zones[i].led, OFF_, 5, 0, 0); klog("lights: off while the PC is locked\n"); return apply(m); } last_theme = theme_now(); if (C.wave && z[0].effect != WAVE) C.clean = 0; clean_(); counts(0); if (z[0].effect != FADE) rest_(0);
    if (z[0].effect == WAVE) { slot_(0, C.pid == 0x5711 ? 0x7FF : 0xFF, STATIC, 5, 100, 0); apply(C.pid == 0x5711 ? 0x7FF : 0xFF); slot_(2, 4, WAVE, z[0].speed, z[0].bright, 0); C.wave = 1; return apply(4); }      /* one wave over all of it */
    klog("lights: effects %d %d %d %d, colours %06x %06x %06x %06x, brightness %d %d %d %d\n", z[0].effect, z[1].effect, z[2].effect, z[3].effect, theme_ ? themed(0) : z[0].color, theme_ ? themed(1) : z[1].color, theme_ ? themed(2) : z[2].color, theme_ ? themed(3) : z[3].color, z[0].bright, z[1].bright, z[2].bright, z[3].bright);
    if (z[0].effect == FADE) { rest_(zones[0].mask | zones[1].mask | zones[2].mask); for (i = 0; i < 3; i++) each_(i, z[i].count > 1 ? z[i].count : 256, faded); slot_(zones[3].led, 1 << zones[3].led, STATIC, 5, z[3].bright, theme_ ? themed(0) : z[0].color); return apply(1 << zones[3].led); }
    for (i = 0; i < Z; i++) { int e = z[i].effect; if (i == 3 && e == RANDOM) e = CYCLE; m |= 1 << zones[i].led; slot_(zones[i].led, 1 << zones[i].led, e, z[i].speed, z[i].bright, theme_ ? themed(i) : z[i].color); } return apply(m);
}
/* LEDs one by one, 19 in a report: all up to the last one blue, that one white. Everything else is dark meanwhile, so that one sees which strip it is */
static void walk_(void) {
    static int dark = -1; int i, m = 0;
    if (dark != walk || C.rest != zones[walk].mask) { dark = walk; if (C.wave) C.clean = 0; clean_(); counts(1); rest_(0); for (i = 0; i < Z; i++) m |= 1 << zones[i].led, slot_(zones[i].led, 1 << zones[i].led, OFF_, 5, 0, 0); apply(m); rest_(zones[walk].mask); }
    each_(walk, 256, walked);
}

/* ---- what was chosen ---- */
static void keep(void) { char b[900]; int i, n = snprintf(b, sizeof b, "theme=%s\nset=%s\nfade=%d\nkeyboard=%d\n", theme_ ? "on" : "off", used ? "on" : "off", nfade, kb_bright); for (i = 0; i < Z; i++) n += snprintf(b + n, sizeof b - n, "%d=%d %06x %d %d %d %d\n", i, z[i].effect, z[i].color, z[i].speed, z[i].bright, z[i].count, z[i].by); if (!sys.readonly) write_file(CFG, b, n); }
static void look_up(void) {
    static int done; char *t, v[60], k[4]; int i; if (done) return; done = 1; for (i = 0; i < Z; i++) z[i].effect = STATIC, z[i].speed = 5, z[i].bright = 100, z[i].color = 0xFF8800; if (sys.safemode || !(t = read_file(CFG, 0))) return; used = !cfg_get(t, "set", v, 60) || !strcmp(v, "on"); if (cfg_get(t, "keyboard", v, 60)) kb_bright = atoi(v); if (kb_bright < 0 || kb_bright > 100) kb_bright = 100; if (cfg_get(t, "fade", v, 60)) nfade = atoi(v); if (nfade < 2 || nfade > 4) nfade = 4; if (cfg_get(t, "theme", v, 60)) theme_ = !strcmp(v, "on");
    for (i = 0; i < Z; i++) { char *e; sprintf(k, "%d", i); if (!cfg_get(t, k, v, 60)) continue; z[i].effect = (int)strtoul(v, &e, 10); z[i].color = (u32)strtoul(e, &e, 16) & 0xFFFFFF; z[i].speed = (int)strtoul(e, &e, 10); z[i].bright = (int)strtoul(e, &e, 10); z[i].count = (int)strtoul(e, &e, 10); z[i].by = (int)strtoul(e, &e, 10); if ((z[i].effect > RANDOM && z[i].effect != FADE) || z[i].effect == 5 || z[i].effect == 7) z[i].effect = STATIC; if (z[i].speed > 10) z[i].speed = 5; if (z[i].bright > 100) z[i].bright = 100; if (z[i].count > 256) z[i].count = 0; if (z[i].by > 2) z[i].by = 0; } free(t);
}
/* main core: the questions to the headers, each of which takes the chip most of a second, and what was chosen once the PC has started */
static void answer(int i) { u8 b[64]; int k, sum = 0; if (!cmd(zones[i].scan + 2, 0, 0) || !get_(b)) return; z[i].n = b[1] > NPART ? 0 : b[1]; for (k = 0; k < z[i].n; k++) { z[i].part[k] = b[2 + k * 2] | b[3 + k * 2] << 8; sum += z[i].part[k]; } if (z[i].n && sum > 0 && sum <= 1024) z[i].count = sum > 256 ? 256 : sum, z[i].by = 1; else { z[i].n = 0; if (z[i].by == 1) z[i].by = z[i].count = 0; } klog("lights: %s: %d parts, %d LEDs\n", zones[i].name, z[i].n, z[i].n ? sum : 0); }
void kb_tick(void);
void rgb_tick(void) {
    kb_tick();
    static int set; u64 t = ticks_ms(); if (sys.safemode || sys.installer) return; if (!set && t > 9000) { set = 1; look_up(); if (used) set_all(); } if (set && used && (locked != 0) != dark_ && !step_) { if (locked) walk = -1; set_all(); dark_ = locked != 0; } if (used && theme_ && walk < 0 && !step_ && last_theme != theme_now()) set_all();
    if (!step_ || t < when) return; { int i = step_ - 1; if (i >= 3) { step_ = 0; C.rest = -1; if (used) set_all(); keep(); redraw(); return; } if (when) answer(i); step_++; if (step_ <= 3) cmd(zones[step_ - 1].scan, 0, 0); when = t + 800; redraw(); }
}
static int ask_(void) { if (!open_()) return 0; if (!C.gen2) { strcpy(why, "this chip cannot ask the strips how long they are"); return 0; } walk = -1; step_ = 1; when = ticks_ms() + 800; cmd(zones[0].scan, 0, 0); return 1; }

/* ---- for the window (lights.wren) ---- */
int rgb_state(char *o, int n) { look_up(); if (!open_()) { snprintf(o, n, "%s", why); return -1; } snprintf(o, n, "%s", C.name); return step_ ? 1 : walk >= 0 ? 2 : 0; }
int rgb_zone(int i, const char **name, const char **effect, u32 *color, int *speed, int *bright, int *count, int *by, int *parts) { int k; if (i < 0 || i >= Z) return 0; for (k = 0; k < NE && effects[k].e != z[i].effect; k++); *name = zones[i].name; *effect = effects[k < NE ? k : 1].n; *color = z[i].color; *speed = z[i].speed; *bright = z[i].bright; *count = i == 3 ? -1 : z[i].count; *by = z[i].by; for (k = 0; k < NPART; k++) parts[k] = k < z[i].n ? z[i].part[k] : 0; return 1; }
int kb_lights(void); int rgb_keyboard(void) { return kb_lights() ? kb_bright : -1; } int rgb_theme(void) { return theme_; } int rgb_walk(int *at) { *at = at_; return walk; } int rgb_gen2(void) { return C.u && C.gen2; }
static int zone_of(const char *s) { if (!stricmp(s, "all")) return Z; if (s[0] >= '1' && s[0] <= '4' && !s[1]) return s[0] - '1'; return -1; }
/* lights | lights scan | lights <1 to 4, all> <effect> [colour] | speed n | bright n | count n | lights walk 1 24 | lights walk ok, off | lights theme on, off */
int c_lights(int c, char **v) {
    int i, k, a, b, n; u32 col; char *e; look_up(); if (!open_()) { printf("No lights: %s.\n", why); return 1; }
    if (c == 1) { printf(T_SUB "%-11s" T_TEXT "%s\n", "chip", C.name); for (i = 0; i < Z; i++) { const char *nm, *ef; u32 cl; int sp, br, ct, by, pt[NPART]; rgb_zone(i, &nm, &ef, &cl, &sp, &br, &ct, &by, pt); printf(T_HI "%d  " T_SUB "%-11s" T_TEXT "%-7s %06x  speed %d, %d%%", i + 1, nm, ef, cl, sp, br); if (ct >= 0) { if (ct) printf(", %d LEDs%s", ct, by == 1 ? ", as the parts say" : by == 2 ? ", as you have said" : ""); else printf(", LEDs not known"); for (k = 0; k < NPART && pt[k]; k++) printf("%s%d", k ? " + " : ": ", pt[k]); } printf("\n"); } printf(T_SUB "lights scan, lights 1 wave, lights all static ff8800, lights all off, lights theme on; the window: lights window" T_TEXT "\n"); return 0; }
    if (!strcmp(v[1], "window")) { int win_open(const char *, const char *); win_open("lights", ""); return 0; } if (!strcmp(v[1], "scan")) { if (!ask_()) { printf("%s.\n", why); return 1; } printf("The headers are asked, which takes three seconds.\n"); return 0; }
    if (!strcmp(v[1], "theme") && c > 2) { theme_ = strcmp(v[2], "off") != 0; used = 1; if (theme_) for (i = 0; i < Z; i++) { if (z[i].effect == OFF_ || z[i].effect == WAVE || z[i].effect == CYCLE || z[i].effect == RANDOM) z[i].effect = STATIC; /* these have colours of their own, or none */ if (!z[i].bright) z[i].bright = 100; } keep(); return !set_all(); }
    if (!strcmp(v[1], "walk") && c > 2) { if (!strcmp(v[2], "off") || !strcmp(v[2], "ok")) { used = 1; if (walk >= 0 && v[2][0] == 'o' && v[2][1] == 'k') z[walk].count = at_, z[walk].by = 2, z[walk].n = 0, klog("lights: %s has %d LEDs, as you say\n", zones[walk].name, at_), keep(); walk = -1; return !set_all(); } a = atoi(v[2]) - 1; if (a < 0 || a > 2) { printf("There are three headers whose LEDs can be counted: led measure 1, 2 or 3\n"); return 1; } walk = a; at_ = c > 3 ? atoi(v[3]) : z[a].count ? z[a].count : 1; if (at_ < 1) at_ = 1; if (at_ > 256) at_ = 256; walk_(); return 0; }
    if ((a = zone_of(v[1])) < 0 || c < 3) { usage: printf("usage: lights                          what there is\n       lights scan                     asks the strips and fans how many LEDs they have\n       lights <1 to 4 | all> off | static | pulse | blink | cycle | wave | random [colour, as ff8800]\n       lights <1 to 4 | all> speed <1 to 10> | bright <0 to 100> | count <LEDs>\n       lights theme on | off           the colour of sildenOS' theme, also when it changes\n"); return 1; }
    b = a == Z ? Z : a + 1; if (a == Z) a = 0; n = c > 3 ? atoi(v[3]) : -1; for (k = 0; k < NE && strcmp(v[2], effects[k].n); k++);
    if (k < NE) { col = 0; if (c > 3) { col = (u32)strtoul(v[3] + (v[3][0] == '#'), &e, 16); if (*e || col > 0xFFFFFF) goto usage; theme_ = 0; } if (WHOLE(effects[k].e)) a = 0, b = Z; else for (i = 0; i < Z; i++) if (WHOLE(z[i].effect)) z[i].effect = STATIC; /* a wave goes over everything, or nothing */ for (i = a; i < b; i++) { z[i].effect = effects[k].e; if (c > 3) z[i].color = col; } }
    else if (!strcmp(v[2], "speed") && n >= 1 && n <= 10) for (i = a; i < b; i++) z[i].speed = n; else if (!strcmp(v[2], "bright") && n >= 0 && n <= 100) for (i = a; i < b; i++) z[i].bright = n; else if (!strcmp(v[2], "count") && n >= 0 && n <= 256) { for (i = a; i < b && i < 3; i++) z[i].count = n, z[i].by = n ? 2 : 0, z[i].n = 0; } else goto usage;
    walk = -1; used = 1; if (WHOLE(z[0].effect)) for (i = 1; i < Z; i++) z[i].speed = z[0].speed = z[a].speed, z[i].bright = z[0].bright = z[a].bright; keep(); if (set_all()) return 0; printf("The chip did not take it.\n"); return 1;
}

/* ---- led: the same in few words, in any order:  led white   led pulse blue   led 1 static vaporwave   led brightness 40   led off ---- */
int theme_four(const char *n, u32 *o);
static const struct { const char *n; u32 c; } names[] = { { "white", 0xFFFFFF }, { "warm", 0xFFA050 }, { "red", 0xFF0000 }, { "orange", 0xFF5000 }, { "yellow", 0xFFB000 }, { "lime", 0x90FF00 }, { "green", 0x00FF20 }, { "mint", 0x00FF80 }, { "cyan", 0x00FFD0 }, { "blue", 0x0040FF }, { "purple", 0x8000FF }, { "violet", 0x8000FF }, { "magenta", 0xFF00C0 }, { "pink", 0xFF0090 } }; enum { NN = sizeof names / sizeof *names };
/* the colours of a theme are made for a screen: as light they would all be nearly white. What is the same in red, green and blue is taken out, except from a gray */
static u32 strong(u32 c) { int v[3] = { c >> 16 & 255, c >> 8 & 255, c & 255 }, lo = 255, hi = 0, i; u32 r = 0; for (i = 0; i < 3; i++) { if (v[i] < lo) lo = v[i]; if (v[i] > hi) hi = v[i]; } if (hi - lo < 30) return c; lo = lo * 9 / 10; for (i = 0; i < 3; i++) r = r << 8 | (u32)((v[i] - lo) * 255 / (hi - lo)); return r; }
static int number(const char *s, int lo, int hi) { char *e; long n = strtol(s, &e, 10); if (e == s || (*e && strcmp(e, "%")) || n < lo || n > hi) return -1; return (int)n; }
static int led_help(void) {
    int i; printf("led                           what is set\nled white                     a colour: steady light; also led blue, led ff8800\nled pulse blue                an effect and a colour. Effects: static pulse blink cycle wave random fade off\nled static vaporwave          the colours of a theme, another one on each header\nled 1 static red              only header 1, 2, 3 (ARGB) or 4 (plain strip)\nled brightness 40             0 to 100, in the case\nled keyboard 100              the same for the keyboard, which has the main colour; on, off\nled speed 8                   1 to 10\nled on | off\nled theme                     follows the theme of sildenOS; led theme fade\nled fade                      the colours run into each other along the strips; led fade vaporwave, led fade red blue\nled scan, led measure 1       how many LEDs there are; led window shows all of it\n" T_SUB "colours" T_TEXT);
    for (i = 0; i < NN; i++) printf(" %s", names[i].n); printf("\n"); return 0;
}
int c_led(int c, char **v) {
    int i, k, a = 0, b = Z, e = -1, br = -1, sp = -1, four = 0, ncl = 0; u32 col[Z], cl[Z]; int has = 0; char w[40]; look_up(); if (c > 1 && (!stricmp(v[1], "help") || !stricmp(v[1], "colors") || !stricmp(v[1], "colours"))) return led_help();
    if (c == 1) return c_lights(1, v);
    if (!stricmp(v[1], "keyboard") || !stricmp(v[1], "kb")) { k = c > 2 && !stricmp(v[2], "off") ? 0 : c > 2 && !stricmp(v[2], "on") ? 100 : number(v[c - 1], 0, 100); if (c < 3 || c > 4 || k < 0) { printf("led keyboard <0 to 100>, on or off. Now: %d\n", kb_bright); return c > 2; } kb_bright = k; used = 1; keep(); set_all(); return 0; }
    if (!stricmp(v[1], "scan") || !stricmp(v[1], "window")) return c_lights(2, v); if (!stricmp(v[1], "measure") && c > 2) { char *x[] = { "lights", "walk", v[2], c > 3 ? v[3] : 0, 0 }; int r = c_lights(c > 3 ? 4 : 3, x); if (!r && c == 3) { int win_open(const char *, const char *); win_open("lights", ""); } return r; }      /* and the window in which the white LED is moved */ if (!stricmp(v[1], "theme") && c < 4) { char *x[] = { "lights", "theme", c > 2 && !stricmp(v[2], "off") ? "off" : "on", 0 }; if (c > 2 && (!stricmp(v[2], "fade") || !stricmp(v[2], "static"))) for (i = 0; i < Z; i++) z[i].effect = tolower(v[2][0]) == 'f' ? FADE : STATIC; else if (c > 2 && stricmp(v[2], "on") && stricmp(v[2], "off")) { printf("led theme [fade | static | off]\n"); return 1; } return c_lights(3, x); }
    for (i = 1; i < c; i++) {
        snprintf(w, sizeof w, "%s", v[i]); if (!stricmp(w, "brightness") || !stricmp(w, "bright")) { if (i + 1 >= c || (br = number(v[++i], 0, 100)) < 0) { printf("led brightness <0 to 100>\n"); return 1; } continue; } if (!stricmp(w, "speed")) { if (i + 1 >= c || (sp = number(v[++i], 1, 10)) < 0) { printf("led speed <1 to 10>\n"); return 1; } continue; }
        if ((k = zone_of(w)) >= 0) { a = k == Z ? 0 : k; b = k == Z ? Z : k + 1; continue; } if (!stricmp(w, "on")) { e = -2; continue; }
        for (k = 0; k < NE && stricmp(w, effects[k].n); k++); if (k < NE) { e = effects[k].e; continue; } if (!stricmp(w, "rainbow")) { e = WAVE; continue; }
        for (k = 0; k < NN && stricmp(w, names[k].n); k++); if (k < NN) { col[0] = names[k].c; if (ncl < Z) cl[ncl++] = col[0]; has = 1; four = 0; continue; }
        if (!strnicmp(w, "wapor", 5)) w[0] = 'v'; if (theme_four(w, col)) { for (k = 0; k < Z; k++) col[k] = strong(col[k]); has = four = 1; continue; }
        { char *end; const char *h = w + (*w == '#'); u32 x = (u32)strtoul(h, &end, 16); if (strlen(h) == 6 && !*end) { col[0] = x; if (ncl < Z) cl[ncl++] = x; has = 1; four = 0; continue; } }
        printf(T_BAD "led does not know \"%s\"." T_TEXT " Nothing was changed. " T_HI "led help" T_TEXT " shows colours and effects, " T_HI "theme" T_TEXT " the themes.\n", v[i]); return 1;
    }
    if (!open_()) { printf("No lights: %s.\n", why); return 1; } used = 1; walk = -1;
    if (e == -2) { for (e = -1, i = a; i < b; i++) if (z[i].effect == OFF_) z[i].effect = STATIC; for (i = a; i < b; i++) if (!z[i].bright) z[i].bright = 100; }
    if (e < 0 && has && z[0].effect == FADE && a == 0 && b == Z && (four || ncl > 1)) e = FADE; if (WHOLE(e)) a = 0, b = Z; else if (e >= 0 || has) for (i = 0; i < Z; i++) if (WHOLE(z[i].effect)) z[i].effect = STATIC;      /* a wave goes over everything, or nothing */
    if (has) { if (theme_) for (i = 0; i < Z; i++) z[i].color = themed(i); theme_ = 0; } for (i = a; i < b; i++) { if (e >= 0) z[i].effect = e; if (has) { z[i].color = four ? col[i] : col[0]; if (e < 0 && (z[i].effect == OFF_ || z[i].effect == CYCLE || z[i].effect == RANDOM)) z[i].effect = STATIC; if (!z[i].bright && br < 0) z[i].bright = 100; } }
    if (WHOLE(z[0].effect)) a = 0, b = Z; for (i = a; i < b; i++) { if (br >= 0) z[i].bright = br; if (sp > 0) z[i].speed = sp; }
    if (e == FADE && has) { nfade = four ? 4 : ncl > 1 ? ncl : 2; if (!four) { if (ncl == 1) cl[1] = (cl[0] >> 2) & 0x3F3F3F; for (i = 0; i < Z; i++) z[i].color = cl[i % nfade]; } }      /* one colour alone: into a dark one of its own */
    keep(); if (set_all()) return 0; printf(T_BAD "The chip did not take it." T_TEXT "\n"); return 1;
}
