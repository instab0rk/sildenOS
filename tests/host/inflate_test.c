/* inflate.c against zlib's output (made by tests/host/inflate_test.py) */
#define INFLATE_TEST
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
#include "../../src/kernel/inflate.c"
int main(int argc, char **argv) {
    FILE *f = fopen(argv[1], "rb"), *g = fopen(argv[2], "rb"); u8 *a = malloc(64 << 20), *b = malloc(64 << 20), *o; size_t an = fread(a, 1, 64 << 20, f), bn = fread(b, 1, 64 << 20, g), on; char why[80];
    if (!inflate_any(a, an, &o, &on, 64 << 20, why, 80)) { printf("%s\n", why); return argc > 3 ? 0 : 1; }
    if (argc > 3) { printf("damaged input was accepted\n"); return 1; }
    if (on != bn || memcmp(o, b, bn)) { printf("differs: %zu vs %zu\n", on, bn); return 1; }
    return 0;
}
