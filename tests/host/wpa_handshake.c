/* Station side of the WPA2 handshake (src/kernel/wpa.c) driven line by line by tests/host/wpa_handshake.py */
#include <stdio.h>
#include <stdlib.h>
#include "../../src/kernel/wpa.h"
static int unhex(const char *h, u8 *o) { int n = 0; unsigned v; while (h[0] && h[1] && sscanf(h, "%2x", &v) == 1) { o[n++] = v; h += 2; } return n; }
static void hex(const u8 *p, int n) { int i; for (i = 0; i < n; i++) printf("%02x", p[i]); }
int main(void) {
    static char line[8192], a[8192], b[200], c[200], d[200]; Wpa k; u8 f[4096], out[600], rnd[32]; char msg[200]; int akm, n, olen, r, i;
    memset(&k, 0, sizeof k);
    while (fgets(line, sizeof line, stdin)) {
        if (sscanf(line, "init %s %s %s %s %d", a, b, c, d, &akm) == 5) { memset(&k, 0, sizeof k); unhex(a, k.pmk); unhex(b, k.aa); unhex(c, k.spa); k.ie_len = unhex(d, k.ie); k.akm = akm; printf("ok\n"); }
        else if (sscanf(line, "rx %s %s", a, b) == 2) {
            n = unhex(a, f); unhex(b, rnd); r = wpa_rx(&k, f, n, rnd, out, &olen, msg, sizeof msg);
            printf("ret %d out ", r); if (olen) hex(out, olen); else printf("-");
            printf(" tk "); hex(k.ptk + 32, 16); printf(" gtk "); if (k.gtk_len) hex(k.gtk, k.gtk_len); else printf("-");
            printf(" id %d bad %d msg %s\n", k.gtk_id, k.bad_mic, msg[0] ? msg : "-");
        }
        fflush(stdout);
    }
    return 0;
}
