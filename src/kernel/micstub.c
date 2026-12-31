/* The other end of the headset's microphone, for tests/vm/bluetooth.py talks (a build with -DMIC_TEST): "micstub on" listens, "micstub off" stops, "micstub save" writes what came to /home/mic.raw */
#include "kernel.h"
#ifdef MIC_TEST
int bt_mic(int on), bt_mic_there(char *name, int n); static i16 *got; static int ngot, rate_, calls; enum { MOST_ = 16000 * 60 };
void mic_test(const i16 *p, int n, int rate) { if (!got) return; if (rate != rate_) ngot = 0, rate_ = rate; calls++; if (ngot + n <= MOST_) memcpy(got + ngot, p, n * 2), ngot += n; }
static int c_micstub(int c, char **v) { char s[60]; const char *a = c > 1 ? v[1] : ""; if (!got) got = malloc(MOST_ * 2); s[0] = 0; if (!strcmp(a, "on")) { ngot = calls = 0; printf("bt_mic says %d\n", bt_mic(1)); } else if (!strcmp(a, "off")) bt_mic(0); else if (!strcmp(a, "save")) write_file("/home/mic.raw", got, ngot * 2); printf("there %d %s, %d samples at %d, %d times\n", bt_mic_there(s, 60), s, ngot, rate_, calls); return 0; }
void micstub_init(void) { add_command("micstub", "a stand-in for tests", c_micstub); }
#else
void micstub_init(void) { }
#endif
