/* The microphones one by one, as programs for Linux see them (src/kernel/mic.c): names, numbers that stay, and which one listens when a program wants a certain one. Without sildenOS.  tests/host/micname_test.sh */
#include "mic_part.h"
static struct { const char *id, *name; int what; } W_[8]; static int nw, air_, bad, total, off_; static u64 clock_ = 10000; static char opened[40]; Sys sys;
int audio_way(int i, char *id, char *name, int *what) { if (i >= nw) return 0; strcpy(id, W_[i].id); strcpy(name, W_[i].name); *what = W_[i].what; return 1; }
int device_off(const char *id) { return off_ && !strcmp(id, W_[off_].id); } void audio_look(void) {} int rec_open(int w, char *s) { strcpy(opened, W_[w].id); return 1; } int rec_on(void) { return 1; } int rec_read(i16 *o, int n) { return 0; } void rec_close(void) { opened[0] = 0; }
int bt_mic(int on) { strcpy(opened, on ? "air" : ""); return 1; } int bt_mic_there(char *n, int c) { if (air_) snprintf(n, c, "Ann\xE2\x80\x99s \"Max\""); return air_; }
int usbmic_open(const char *id, char *s) { strcpy(opened, id); return 1; } int usbmic_read(i16 *o, int n) { return 0; } int usbmic_on(void) { return 1; } void usbmic_close(void) { opened[0] = 0; }
int xchg_(volatile int *p, int v) { int o = *p; *p = v; return o; } void pause_(void) {} u64 rdtsc_(void) { return clock_; } u64 tsc_ms(void) { return 1; } u64 ticks_ms(void) { return clock_; } int thread_id(void) { return 0; }
static void is(const char *w, const char *got, const char *want) { int k = !strcmp(got, want); total++; bad += !k; printf("  %s  %s%s%s%s%s\n", k ? "ok  " : "FAIL", w, k ? "" : ": ", k ? "" : got, k ? "" : " instead of ", k ? "" : want); }
static void names(const char *w, const char *want) { char *t; clock_ += 3000; mic_names(); t = mic_named(); is(w, t, want); free(t); }
static void listen(int n) { mic_pick(n); mic_want(1, 1); clock_ += 10; mic_tick(); }
int main(void) {
    nw = 3; W_[0].id = "sound:a"; W_[0].name = "speakers"; W_[0].what = 5; W_[1].id = "sound:m"; W_[1].name = "microphone"; W_[1].what = 2 | 64; W_[2].id = "usb:r"; W_[2].name = "R\xC3\x98" "DE NT1"; W_[2].what = 10;
    names("the speakers and one microphone; a socket with nothing in it is left out", "out speakers, chosen in sildenOS\nin RODE NT1, chosen in sildenOS\n1 RODE NT1\n");
    air_ = 1; names("headphones come: the other one keeps its number", "out speakers, chosen in sildenOS\nin Anns Max, chosen in sildenOS\n1 RODE NT1\n2 Anns Max\n");
    listen(0); is("nobody wants a certain one: what suits", opened, "air"); listen(1); is("a program wants number 1: that one", opened, "usb:r"); listen(2); is("then number 2", opened, "air"); listen(0); is("and sildenOS' own choice again", opened, "air");
    names("a choice of a program does not change the choice in sildenOS", "out speakers, chosen in sildenOS\nin Anns Max, chosen in sildenOS\n1 RODE NT1\n2 Anns Max\n"); is("  nor what is kept", chosen, "auto");
    nw = 2; names("the microphone is pulled out", "out speakers, chosen in sildenOS\nin Anns Max, chosen in sildenOS\n2 Anns Max\n"); listen(1); is("who still wants it gets what suits", opened, "air");
    nw = 3; names("and it comes back", "out speakers, chosen in sildenOS\nin Anns Max, chosen in sildenOS\n1 RODE NT1\n2 Anns Max\n"); air_ = 0; off_ = 2; names("switched off in DEVICES: not there", "out speakers, chosen in sildenOS\nin no microphone, chosen in sildenOS\n");
    printf("%d of %d right\n", total - bad, total); return bad != 0;
}
