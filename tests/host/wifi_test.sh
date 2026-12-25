#!/usr/bin/env bash
# Finding and joining Wi-Fi networks, hidden ones too, without the card (see wifi_test.c). V=1 shows the screen output.
set -e
cd "$(dirname "$0")/../.."
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; B=src/vendor/bearssl
gcc -O1 -w -DWPA_HOST_TEST -I$B -c -o "$T/wpa.o" src/kernel/wpa.c
gcc -std=gnu11 -O1 -g -w -Werror=implicit-function-declaration -fno-builtin -fsanitize=address,undefined -Isrc/kernel -Isrc/lib/include -c -o "$T/t.o" tests/host/wifi_test.c
gcc -w -fsanitize=address,undefined -o "$T/t" "$T/t.o" "$T/wpa.o" $B/sha1.c $B/sha2small.c $B/hmac.c $B/dec32be.c $B/enc32be.c
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=0 "$T/t" 2>&1 | grep -v "misaligned\|note: pointer\|^ *\^\|^ [0-9a-f][0-9a-f] "
exit ${PIPESTATUS[0]}
