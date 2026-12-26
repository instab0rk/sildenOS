/* The start-up jingle as a file to listen to, and what a machine can say about it.   gcc -O1 -o t tests/host/jingle_test.c -lm && ./t jingle.wav */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#define JINGLE_TEST
typedef unsigned char u8; typedef unsigned u32; typedef short i16;
#include "../../src/kernel/jingle.c"
int main(int c, char **v) {
    int n = jingle_length(), i, most = 0, jump = 0, bad = 0; i16 *p = malloc(n * 4); clock_t t = clock(); double sum = 0; u32 h[11] = { 0x46464952, 0, 0x45564157, 0x20746d66, 16, 0x20001, 48000, 192000, 0x100004, 0x61746164, 0 }; FILE *f;
    if (!jingle_make(p)) return 1; printf("made in %d ms\n", (int)((clock() - t) * 1000 / CLOCKS_PER_SEC));
    for (i = 0; i < n * 2; i++) { int a = abs(p[i]); if (a > most) most = a; sum += p[i]; if (i > 1 && abs(p[i] - p[i - 2]) > jump) jump = abs(p[i] - p[i - 2]); }
    #define T(x, s) if (x) printf("  ok    %s\n", s); else printf("  WRONG %s\n", s), bad = 1;
    T(n > 3 * 48000 && n < 5 * 48000, "between 3 and 5 seconds"); T(most <= 21000 && most > 20000, "as loud as meant, nothing cut off"); T(abs(p[0]) < 300 && abs(p[n * 2 - 1]) < 100, "begins and ends in silence"); T(fabs(sum / n / 2) < 200, "in the middle, no offset"); T(jump < 14000, "no crack in it"); printf("        largest step %d\n", jump);
    if (c > 1 && (f = fopen(v[1], "wb"))) { h[1] = 36 + n * 4; h[10] = n * 4; fwrite(h, 1, 44, f); fwrite(p, 4, n, f); fclose(f); } puts(bad ? "WRONG" : "ALL PASSED"); return bad;
}
