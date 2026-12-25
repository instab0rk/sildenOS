#!/bin/bash
# Builds and runs the WPA crypto test on the host.
cd "$(dirname "$0")/../.." && B=src/vendor/bearssl && gcc -O1 -DWPA_HOST_TEST -I$B -o /tmp/wpa_test tests/host/wpa_test.c src/kernel/wpa.c $B/sha1.c $B/sha2small.c $B/hmac.c $B/dec32be.c $B/enc32be.c && /tmp/wpa_test
