/* What sildenOS hears. A microphone runs only while something listens: a program through /dev/mic (lx.c; PulseAudio reads it only while somebody records) or the command record. Then MIC stands in the top bar.
 * The microphone is one on the sound chip (rec_ in audio.c), one on USB (usbmic.c) or the one of headphones over Bluetooth (bluetooth.c, mic_put). Which one, and how loud: /system/mic.cfg. One that is switched off (devices.c) is never opened,
 * and programs get silence then, never an error: they would give up for good. */
#include "kernel.h"
int audio_way(int i, char *id, char *name, int *what), device_off(const char *id); void audio_look(void); int rec_open(int way, char *say), rec_on(void), rec_read(i16 *o, int most); void rec_close(void); int bt_mic(int on), bt_mic_there(char *name, int n); 
int xchg_(volatile int *p, int v); void pause_(void); u64 rdtsc_(void);
enum { RATE = 48000, RING = 65536, CHIP = 1, AIR = 2, WIRE = 3 }; int usbmic_open(const char *id, char *say), usbmic_read(i16 *o, int most), usbmic_on(void); void usbmic_close(void);
static i16 *ring; static volatile i64 w_; static volatile int from_, wants; static volatile int lk; static int gain = 256, level = 50, done; static char chosen[40] = "auto", now_name[60], trouble[120]; static volatile int peak; static u64 blank_at, retry; static i64 heard;
static void hold(void) { while (xchg_(&lk, 1)) pause_(); } static void let(void) { xchg_(&lk, 0); }
static void look_up(void) { char *t, v[40]; if (done || sys.safemode) return; done = 1; if (!(t = read_file("/system/mic.cfg", 0))) return; if (cfg_get(t, "input", v, 40)) strcpy(chosen, v); if (cfg_get(t, "level", v, 16)) level = atoi(v); if (level < 0 || level > 100) level = 50; gain = level * level * 256 / 2500; free(t); }
static void keep(void) { char b[80]; sprintf(b, "input=%s\nlevel=%d\n", chosen, level); if (!sys.readonly) write_file("/system/mic.cfg", b, strlen(b)); }

/* ---- what comes in ---- */
static void in(const i16 *p, int n) { int i; for (i = 0; i < n; i++) { int x = p[i] * gain >> 8, a; x = x > 32767 ? 32767 : x < -32768 ? -32768 : x; a = x < 0 ? -x : x; if (a > peak) peak = a; ring[(w_ + i) & (RING - 1)] = (i16)x; } __asm__("mfence"); w_ += n; }
/* one channel, as it comes; any thread. Between two samples a straight line: the rates are whole parts of ours */
void mic_put(int from, const i16 *p, int n, int rate) {
    static int last; i16 b[480]; int i, j, k = 0, m = rate > 0 ? RATE / rate : 0; if (from != from_ || !ring || m < 1 || m > 12) return; hold();
    for (i = 0; i < n; i++) { for (j = 1; j <= m; j++) { b[k++] = (i16)(last + (p[i] - last) * j / m); if (k == 480) in(b, k), k = 0; } last = p[i]; } if (k) in(b, k); let();
}
/* from the chip's memory into ours, or silence at the right speed while there is no microphone. Any thread */
void mic_pump(void) {
    i16 b[960]; int n; if (!wants || !ring || xchg_(&lk, 1)) return; if (from_ == CHIP) while ((n = rec_read(b, 960)) > 0) in(b, n); else if (from_ == WIRE) while ((n = usbmic_read(b, 960)) > 0) in(b, n);
    else if (!from_) { u64 t = rdtsc_() / tsc_ms(); if (!blank_at || (i64)(t - blank_at) > 500) blank_at = t; n = (i64)(t - blank_at) > 0 ? (int)(t - blank_at) * 48 : 0; if (n) blank_at = t; memset(b, 0, sizeof b); for (; n > 0; n -= 960) in(b, n > 960 ? 960 : n); } let();
}

/* ---- who listens ---- */
enum { SLOTS = 6 }; static struct { char id[40], name[60]; } slot_[SLOTS + 1]; static volatile int pick_, repick; static char now_id[40];      /* what programs see as /dev/mic1 to 6, and the one of them that a program listens to, 0: the one chosen in sildenOS */
static const char *wanted(void) { return pick_ && slot_[pick_].id[0] ? slot_[pick_].id : chosen; }
static const char *best_(int *way, const char *chosen, int look) {                                 /* the chosen one, or what suits: headphones, something plugged in, the one in the PC. 0: none; way -1: over Bluetooth */
    static char n[60]; char id[40], m[60]; int i, w, k, top = 0; *way = -2; if (strcmp(chosen, "auto") && strcmp(chosen, "air") ? 0 : bt_mic_there(n, 60)) { *way = -1; return n; } if (look) audio_look();
    for (i = 0; audio_way(i, id, m, &w); i++) { if (!(w & 2) || w & 16 || device_off(id)) continue; k = !strcmp(chosen, id) ? 5 : !strncmp(id, "usb:", 4) ? 4 : !strncmp(m, "line in", 7) ? w & 8 ? 1 : 0 : w & 8 ? 3 : !(w & 64) ? 2 : 0; if (k > top) top = k, *way = i, strcpy(n, m); } return top ? n : 0;
}
static const char *best(int *way) { return best_(way, wanted(), 1); }
static void shut(void) { int f = from_; hold(); from_ = 0; blank_at = 0; let(); if (f == CHIP) rec_close(); else if (f == WIRE) usbmic_close(); else if (f == AIR) bt_mic(0); }
static void open_(void) {
    char id[40], m[60]; int wire, w; int way; const char *n = best(&way); trouble[0] = 0; if (!ring && !(ring = calloc(RING, 2))) return; if (!n) { strcpy(trouble, "there is no microphone that is switched on"); return; }
    id[0] = 0; wire = way >= 0 && audio_way(way, id, m, &w) && !strncmp(id, "usb:", 4); if (way == -1 ? bt_mic(1) : wire ? usbmic_open(id, trouble) : rec_open(way, trouble)) { snprintf(now_name, sizeof now_name, "%s", n); strcpy(now_id, way == -1 ? "air" : id); hold(); from_ = way == -1 ? AIR : wire ? WIRE : CHIP; let(); klog("mic: %s listens\n", now_name); } else if (way == -1) strcpy(trouble, "the headphones do not give their microphone");
}
/* bit: 1 programs of lx.c, 2 record. Any thread; the main core opens and closes */
void mic_want(int bit, int on) { hold(); if (on) wants |= bit; else wants &= ~bit; let(); }
void mic_pick(int n) { if (n < 0 || n > SLOTS || n == pick_) return; pick_ = n; repick = 1; }      /* a program listens to number n of its list, 0: to what sildenOS has chosen. Any thread */
void mic_again(void);
void mic_tick(void) {
    static int was; if (thread_id()) return; if (!wants && was) { i64 n = w_ - heard; shut(); was = 0; klog("mic: off, %d samples came\n", (int)n); redraw(); return; } if (!wants) return; look_up();
    if (!was) { was = 1; retry = 0; heard = w_; redraw(); } if (repick) { int w, i; char id[40] = "", m[60]; repick = 0; if (from_ && best(&w) && (w == -1 ? strcpy(id, "air"), 1 : audio_way(w, id, m, &i)) && strcmp(id, now_id)) mic_again(); } if ((from_ == CHIP && !rec_on()) || (from_ == WIRE && !usbmic_on())) shut(); if (!from_ && (!retry || ticks_ms() - retry > 2000)) { char old[120]; strcpy(old, trouble); open_(); retry = ticks_ms(); if (trouble[0] && strcmp(trouble, old)) { klog("mic: %s\n", trouble); set_status(C_GW, "Something wants to listen, but %s", trouble); } } mic_pump();
}
void mic_again(void) { if (from_) shut(); retry = 0; trouble[0] = 0; }      /* another one was chosen, or one was switched off */
int mic_state(void) { return !wants ? 0 : from_ ? 1 : 2; }                                     /* for the top bar: 1 something listens, 2 it hears only silence */
i64 mic_at(void) { return w_; }
int mic_get(i64 *at, i16 *o, int n) { i64 w = w_; int i; if (*at > w || *at < w - RING / 2) *at = w - RATE / 50 > 0 ? w - RATE / 50 : 0; if (n > w - *at) n = (int)(w - *at); for (i = 0; i < n; i++) o[i] = ring[(*at + i) & (RING - 1)]; *at += n; return n; }

/* ---- what programs for Linux call them ---- */
/* The names, for PulseAudio (SOUND in fox.c), which reads /proc/sildenos/sounds: "out" and where the sound goes, "in" and what listens unless a program wants another, and a line for each microphone with its number.
 * A microphone keeps its number as long as it is there. Main core, every two seconds while PulseAudio runs */
static char names_[2][900]; static volatile int names_at;
static void plain(char *o, int cap, const char *s) { const u8 *p = (const u8 *)s; int n = 0; for (; *p && n < cap - 1; p++) { int c = *p; if (c == 0xC3 && p[1]) { c = *++p; c = c == 0x98 ? 'O' : c == 0xB8 ? 'o' : c == 0x85 || c == 0x84 ? 'A' : c == 0xA5 || c == 0xA4 ? 'a' : c == 0x96 ? 'O' : c == 0xB6 ? 'o' : c == 0xA9 ? 'e' : 0; } if (c >= 32 && c < 127 && !strchr("\"'\\$`=;{}", c)) o[n++] = (char)c; } while (n && o[n - 1] == ' ') n--; o[n] = 0; if (!n) snprintf(o, cap, "no name"); }
static int there_(int *at, char *id, char *name) { int w; if (!*at) { ++*at; strcpy(id, "air"); if (bt_mic_there(name, 60) && !device_off(id)) return 1; } for (; audio_way(*at - 1, id, name, &w); ) { ++*at; if (w & 2 && !(w & (16 | 64)) && !device_off(id) && (w & 8 || strncmp(name, "line in", 7))) return 1; } return 0; }
void mic_names(void) {
    static u64 next; char id[40], name[60], t[64], b[900]; int i, n, at, w, seen = 0; const char *d; if (thread_id() || ticks_ms() < next) return; next = ticks_ms() + 2000; look_up();
    for (at = 0; there_(&at, id, name); ) { for (n = 1; n <= SLOTS && strcmp(slot_[n].id, id); n++); if (n <= SLOTS) seen |= 1 << n, snprintf(slot_[n].name, 60, "%s", name); }
    for (n = 1; n <= SLOTS; n++) if (!(seen >> n & 1)) slot_[n].id[0] = 0;
    for (at = 0; there_(&at, id, name); ) { for (n = 1; n <= SLOTS && strcmp(slot_[n].id, id); n++); if (n <= SLOTS) continue; for (n = 1; n <= SLOTS && slot_[n].id[0]; n++); if (n <= SLOTS) snprintf(slot_[n].id, 40, "%s", id), snprintf(slot_[n].name, 60, "%s", name); }
    strcpy(t, "sildenOS"); for (i = 0; audio_way(i, id, name, &w); i++) if (w & 1 && w & 4) { plain(t, 64, name); break; } n = snprintf(b, sizeof b, "out %s, chosen in sildenOS\n", t);
    d = best_(&w, chosen, 0); if (d) plain(t, 64, d); else strcpy(t, "no microphone"); n += snprintf(b + n, sizeof b - n, "in %s, chosen in sildenOS\n", t);
    for (i = 1; i <= SLOTS; i++) if (slot_[i].id[0]) plain(t, 64, slot_[i].name), n += snprintf(b + n, sizeof b - n, "%d %s\n", i, t);
    if (strcmp(b, names_[names_at])) { strcpy(names_[!names_at], b); __asm__("mfence"); names_at = !names_at; }
}
char *mic_named(void) { return strdup(names_[names_at]); }

/* ---- choosing ---- */
int mic_use(int way) { int k; look_up(); return best(&k) && k == way; }                      /* is it the one that listens when something wants to? number as in audio_way, -1 over Bluetooth */
int mic_choose(const char *id, char *say) {
    char x[40], n[60]; int i, w; look_up(); say[0] = 0; if (strcmp(id, "auto") && strcmp(id, "air")) { for (i = 0; (w = 0, audio_way(i, x, n, &w)) && strcmp(x, id); i++); if (!(w & 2)) { strcpy(say, "that is not a microphone"); return 0; } if (w & 16) { strcpy(say, "sildenOS cannot listen there"); return 0; } if (device_off(id)) { strcpy(say, "it is switched off: see devices"); return 0; } }
    snprintf(chosen, sizeof chosen, "%s", id); keep(); mic_again(); return 1;
}
int c_input(int c, char **v) {                                      /* sound input [number | auto | level n] */
    char id[40], n[60], say[120]; int i, w, k = 0, way; const char *b; look_up();
    if (c > 3 && !strcmp(v[2], "level")) { level = atoi(v[3]); if (level < 0 || level > 100) level = 50; gain = level * level * 256 / 2500; keep(); }
    else if (c > 2 && strcmp(v[2], "level")) { strcpy(id, ""); if (!strcmp(v[2], "auto") || !strcmp(v[2], "air") || !strncmp(v[2], "sound:", 6) || !strncmp(v[2], "usb:", 4)) snprintf(id, 40, "%s", v[2]); else for (i = 0; audio_way(i, say, n, &w); i++) if (w & 2 && ++k == atoi(v[2])) strcpy(id, say); if (!id[0]) { printf("There is no such microphone. " T_HI "sound input" T_TEXT " lists them.\n"); return 1; } if (!mic_choose(id, say)) { printf(T_BAD "That does not work: %s." T_TEXT "\n", say); return 1; } }
    b = best(&way); for (i = k = 0; audio_way(i, id, n, &w); i++) if (w & 2) printf(T_HI "%d" T_TEXT "  %-32s %s\n", ++k, n, device_off(id) ? "switched off (devices)" : w & 16 ? T_SUB "sildenOS cannot listen there" T_TEXT : way == i ? T_OK "this one is used when something listens" T_TEXT : w & 8 ? "something is plugged in" : w & 64 ? "nothing is plugged in" : "");
    if (way == -1) printf(T_OK "%s" T_TEXT ", over Bluetooth, is used when something listens\n", b); else if (!b) printf("There is no microphone that could be used.\n"); printf(T_SUB "level" T_TEXT "  %d   " T_SUB "sound input <number>, sound input auto, sound input level <0 to 100>" T_TEXT "\n", level); return 0;
}
/* record <file.wav> [seconds]: one channel, 48 kHz, 16 bits */
int c_record(int c, char **v) {
    int secs = c > 2 ? atoi(v[2]) : 10, n = 0, most, k, loud = 0; i64 at; i16 *p; u32 *h; char f[256]; u64 t0; if (c < 2) { printf("usage: record <file.wav> [seconds]     Ctrl+C or Escape ends it earlier\n"); return 1; } if (secs < 1 || secs > 600) { printf("1 to 600 seconds.\n"); return 1; }
    snprintf(f, sizeof f, "%s", v[1]); most = secs * RATE; if (!(p = malloc((size_t)most * 2 + 44))) { printf("There is not enough memory.\n"); return 1; } mic_want(2, 1); mic_tick(); if (!from_) { printf("Nothing can be recorded: %s.\n", trouble); mic_want(2, 0); mic_tick(); free(p); return 1; }
    printf("%s listens for %d s. Escape ends it.\n", now_name, secs); redraw(); at = w_; peak = 0; t0 = ticks_ms();
    while (n < most && ticks_ms() - t0 < (u64)secs * 1000 + 3000 && from_) { Key q = getkey(20); mic_tick(); if (peak > loud) loud = peak; if (q.key == K_ESC || interrupted()) break; k = mic_get(&at, p + 22 + n, most - n); n += k; }
    mic_want(2, 0); mic_tick();
#ifdef MIC_RAW
    { i16 *t = malloc(24000); int i; for (i = 0; i < 12000; i++) t[i] = ring[(w_ - 12000 + i) & (RING - 1)]; write_file("/home/ring.pcm", t, 24000); free(t); }      /* the last quarter of a second as we have it */
#endif
    h = (u32 *)p; memcpy(p, "RIFF", 4); h[1] = 36 + n * 2; memcpy(h + 2, "WAVEfmt ", 8); h[4] = 16; h[5] = 1 << 16 | 1; h[6] = RATE; h[7] = RATE * 2; h[8] = 16 << 16 | 2; memcpy(h + 9, "data", 4); h[10] = n * 2;
    k = n ? write_file(f, p, (size_t)n * 2 + 44) : 0; free(p); if (!k) { printf(n ? "It could not be saved.\n" : "Nothing came.\n"); return 1; } printf("%d.%d s in %s, as loud as %d of 100%s\n", n / RATE, n % RATE * 10 / RATE, f, loud * 100 / 32768, loud < 200 ? ". That is silence: is the right one chosen? " T_HI "sound input" T_TEXT : loud > 32000 ? ". That is too loud: " T_HI "sound input level" T_TEXT : ""); return 0;
}
