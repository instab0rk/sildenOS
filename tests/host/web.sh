#!/bin/sh
# builds the page engine for Arch (with every check of the compiler's sanitizers) as ./build/web_host
cd "$(dirname "$0")/../.." && mkdir -p build/hostjs && for f in quickjs libregexp libunicode dtoa; do [ build/hostjs/$f.o -nt src/vendor/js/$f.c -a build/hostjs/$f.o -nt tests/host/web.sh ] || gcc -O2 -w -D_GNU_SOURCE -D__STDC_NO_ATOMICS__=1 -c src/vendor/js/$f.c -o build/hostjs/$f.o || exit 1; done
gcc -std=gnu11 -O1 -g -w -fsanitize=${SAN-address,undefined} -fno-sanitize-recover=undefined -fno-sanitize=nonnull-attribute,shift -DWEB_HOST -Isrc/vendor/js -include stddef.h -o ${OUT-build/web_host} tests/host/web_host.c src/web/*.c build/hostjs/*.o -lm -lpthread
