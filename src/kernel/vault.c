/* Files that only this PC can read: what NETWORK_TOOL knows about your networks. ChaCha20 and Poly1305 from BearSSL, a key of its own for every time a file is written.
 * The PC's key is 32 random bytes in the firmware's memory (a variable that no system can see once it runs without the firmware), never on the disk: a disk, a stick or a
 * copy that goes elsewhere is worth nothing. What it is not: a password. Whoever uses this PC while it is open sees what you see; lock it (Start+L).
 * If the firmware's memory is erased (a new mainboard, some firmware updates), the files cannot be read any more, and the program begins anew. Without a key nothing is written. */
#include "kernel.h"
#include "efi.h"
#include "../vendor/bearssl/inner.h"
extern EFI_ST *ST; void random_bytes(void *p, int n);
static const char magic[16] = "SILDENSEALED 1\n"; enum { HEAD = 48 };            /* magic, salt, tag, then the text */
static EFI_GUID vault_g = {0x3c0b7d51,0x92e6,0x4d0f,{0xa4,0x18,0x6b,0x77,0xe2,0x05,0xc9,0x3e}}; static u16 vault_n[] = { 's','i','l','d','e','n','V','a','u','l','t',0 };
static int pc_key(u8 *k, int make) {
    static u8 key[32], again[32]; static int have; u64 n = 32; u32 a = 0;
    if (!have) {
        EFI_STATUS r = ST->RT->GetVariable(vault_n, &vault_g, &a, &n, key); have = !EFI_ERR(r) && n == 32;
        if (!have && make && !sys.readonly && (r & 0xff) == 14) {               /* not found, and not just a firmware that has trouble: a new one, and it has to be there afterwards */
            random_bytes(key, 32); if (EFI_ERR(ST->RT->SetVariable(vault_n, &vault_g, 3, 32, key))) return 0; n = 32; have = !EFI_ERR(ST->RT->GetVariable(vault_n, &vault_g, &a, &n, again)) && n == 32 && !memcmp(key, again, 32); }
    }
    if (have) memcpy(k, key, 32); return have;
}
static void mac_of(const u8 *key, const char *what, const void *d, int n, u8 *out) { br_hmac_key_context kc; br_hmac_context h; br_hmac_key_init(&kc, &br_sha256_vtable, key, 32); br_hmac_init(&h, &kc, 0); br_hmac_update(&h, what, strlen(what)); br_hmac_update(&h, d, n); br_hmac_out(&h, out); }
int vault_sealed(const void *d, size_t n) { return n >= HEAD && !memcmp(d, magic, 16); }
int vault_write(const char *path, const void *d, size_t n) {
    static const u8 none[12]; u8 k[32], f[32], *b; int ok; if (!pc_key(k, 1) || !(b = malloc(n + HEAD))) return 0;
    memcpy(b, magic, 16); random_bytes(b + 16, 16); mac_of(k, "file", b + 16, 16, f); memcpy(b + HEAD, d, n); br_poly1305_ctmul_run(f, none, b + HEAD, n, magic, 16, b + 32, br_chacha20_ct_run, 1);
    ok = write_file(path, b, n + HEAD); memset(k, 0, 32); memset(f, 0, 32); free(b); return ok;
}
/* the text in place of what was read: its length, or -1 when it was sealed elsewhere or was changed. A file that is not sealed stays as it is */
i64 vault_open(char *b, size_t n) {
    static const u8 none[12]; u8 k[32], f[32], t[16]; int i, bad = 0; if (!vault_sealed(b, n)) return (i64)n; if (!pc_key(k, 0)) return -1;
    mac_of(k, "file", b + 16, 16, f); br_poly1305_ctmul_run(f, none, b + HEAD, n - HEAD, magic, 16, t, br_chacha20_ct_run, 0); memset(k, 0, 32); memset(f, 0, 32);
    for (i = 0; i < 16; i++) bad |= t[i] ^ (u8)b[32 + i]; if (bad) return -1; memmove(b, b + HEAD, n - HEAD); b[n - HEAD] = 0; return (i64)n - HEAD;
}
/* a name for a folder that does not tell what is in it: always the same on this PC. 17 bytes; 0 without a key */
int vault_name(const char *name, char *o) { u8 k[32], h[32]; int i; if (!pc_key(k, 1)) return 0; mac_of(k, "name", name, (int)strlen(name), h); memset(k, 0, 32); for (i = 0; i < 8; i++) sprintf(o + i * 2, "%02x", h[i]); return 1; }
