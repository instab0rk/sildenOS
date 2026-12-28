/* The sound for headphones (src/kernel/sbc.c), listened to by another program:
 * gcc -DSBC_TEST -O1 -o /tmp/sbc_test tests/host/sbc_test.c -lm && /tmp/sbc_test /tmp/x && sbcdec -f /tmp/x.au /tmp/x.sbc    (Debian: sbc-tools), then compare x.au with x.raw */
#include <stdio.h>
#include <stdlib.h>
#include "../../src/kernel/sbc.c"
int main(int c, char **v) {
    char n[300]; FILE *a, *b; int f, i, k; static short p[256]; static u8 o[600]; unsigned r = 1; snprintf(n, 300, "%s.sbc", v[1]); a = fopen(n, "wb"); snprintf(n, 300, "%s.raw", v[1]); b = fopen(n, "wb"); sbc_reset();
    for (f = 0; f < 1500; f++) { for (i = 0; i < 128; i++) { double t = (f * 128 + i) / 48000.; r = r * 1103515245 + 12345; p[i * 2] = (short)(9000 * sin(2 * M_PI * 440 * t) + 5000 * sin(2 * M_PI * (200 + 1500 * t) * t) + (f > 700 ? (int)(r >> 16 & 1023) - 512 : 0)); p[i * 2 + 1] = (short)(f > 1200 ? 32767 * (sin(2 * M_PI * 100 * t) > 0 ? 1 : -1) : 9000 * sin(2 * M_PI * 440 * t) + 3000 * sin(2 * M_PI * 3000 * t)); }
        k = sbc_frame(p, 48000, 51, o); if (k != sbc_length(51)) { printf("length %d, not %d\n", k, sbc_length(51)); return 1; } fwrite(o, 1, k, a); fwrite(p, 4, 128, b); } return 0;
}
