/* Checks src/kernel/wpa.c against published test vectors. Build: see tests/host/wpa_test.sh */
#include <stdio.h>
#include "../../src/kernel/wpa.h"
static int bad;
static void hex(const char *h, u8 *o) { int i; for (i = 0; h[2*i]; i++) { unsigned v; sscanf(h + 2*i, "%2x", &v); o[i] = v; } }
static void check(const char *name, const u8 *got, const char *want) {
    u8 w[128]; int n = 0; while (want[n]) n++; n /= 2; hex(want, w);
    if (memcmp(got, w, n)) { int i; printf("FAIL %s\n  got  ", name); for (i = 0; i < n; i++) printf("%02x", got[i]); printf("\n  want %s\n", want); bad++; }
    else printf("  ok   %s\n", name);
}
int main(void) {
    u8 k[32], b[64], o[64]; Aes a;
    hex("000102030405060708090a0b0c0d0e0f", k); hex("00112233445566778899aabbccddeeff", b);
    aes_key(&a, k); aes_enc(&a, b); check("AES-128 FIPS-197 encrypt", b, "69c4e0d86a7b0430d8cdb78070b4c55a");
    aes_dec(&a, b); check("AES-128 FIPS-197 decrypt", b, "00112233445566778899aabbccddeeff");
    hex("1fa68b0a8112b447aef34bd8fb5a7b829d3e862371d2cfe5", b);
    if (aes_unwrap(k, b, 24, o)) { printf("FAIL unwrap check value\n"); bad++; } else check("AES key unwrap RFC 3394 4.1", o, "00112233445566778899aabbccddeeff");
    b[3] ^= 1; if (!aes_unwrap(k, b, 24, o)) { printf("FAIL unwrap accepted a damaged key\n"); bad++; } else printf("  ok   AES key unwrap rejects a damaged key\n");
    wpa_pmk("password", (const u8 *)"IEEE", 4, o); check("PMK 802.11i J.4 #1", o, "f42c6fc52df0ebef9ebb4b90b38a5f902e83fe1b135a70e23aed762e9710a12e");
    wpa_pmk("ThisIsAPassword", (const u8 *)"ThisIsASSID", 11, o); check("PMK 802.11i J.4 #2", o, "0dc0d6eb90555ed6419756b9a15ec3e3209b63df707dd508d14581f8982721af");
    memset(k, 0x0b, 20); wpa_prf(k, 20, "prefix", (const u8 *)"Hi There", 8, o, 64);
    check("PRF-512 802.11i J.3 #1", o, "bcd4c650b30b9684951829e0d75f9d54b862175ed9f00606e17d8da35402ffee75df78c3d31e0f889f012120c0862beb67753e7439ae242edb8373698356cf5a");
    hex("2b7e151628aed2a6abf7158809cf4f3c", k); aes_cmac(k, b, 0, o); check("AES-CMAC RFC 4493 empty", o, "bb1d6929e95937287fa37d129b756746");
    hex("6bc1bee22e409f96e93d7e117393172a", b); aes_cmac(k, b, 16, o); check("AES-CMAC RFC 4493 16 bytes", o, "070a16b46b4d4144f79bdd9dd04a287c");
    hex("6bc1bee22e409f96e93d7e117393172aae2d8a571e03ac9c9eb76fac45af8e5130c81c46a35ce411", b); aes_cmac(k, b, 40, o); check("AES-CMAC RFC 4493 40 bytes", o, "dfa66747de9ae63030ca32611497c827");
    puts(bad ? "FAILED" : "ALL PASSED"); return bad != 0;
}
