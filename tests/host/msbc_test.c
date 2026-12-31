/* The sound of calls (mSBC in src/kernel/sbc.c), compared with other programs. tests/host/msbc_test.sh builds and runs it.
 * pack: samples from stdin to frames of 57 bytes; open: the other way; both 16 bits, one channel */
#include <stdio.h>
#include <stdlib.h>
#include "../../src/kernel/sbc.c"
int main(int c, char **v) {
    i16 p[120]; u8 f[57]; if (c < 2) return 2; sbc_reset(); msbc_reset();
    if (v[1][0] == 'p') while (fread(p, 2, 120, stdin) == 120) { msbc_pack(p, f); fwrite(f, 1, 57, stdout); }
    else if (v[1][0] == 'o') while (fread(f, 1, 57, stdin) == 57) { if (!msbc_open(f, p)) { fprintf(stderr, "a good frame is called damaged\n"); return 1; } fwrite(p, 2, 120, stdout); }
    else { int i, k, no = 0; unsigned r = 1; for (i = 0; i < 200000; i++) { for (k = 0; k < 57; k++) f[k] = (u8)((r = r * 1103515245 + 12345) >> 16); f[0] = 0xAD; f[1] = f[2] = 0; for (k = 0; k < 256 && !msbc_good(f); k++) f[3]++; if (msbc_open(f, p)) no++; f[4] ^= 1 << (i & 7); if (msbc_open(f, p)) { fprintf(stderr, "a damaged frame is taken\n"); return 1; } } if (no != 200000) return 1; fprintf(stderr, "  ok   %d frames of anything at all, and damaged ones\n", no); } return 0;
}
