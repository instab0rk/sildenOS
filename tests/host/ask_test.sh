#!/usr/bin/env bash
# See tests/host/ask_test.c
set -euo pipefail
cd "$(dirname "$0")/../.."; O=$(mktemp -d); trap 'rm -rf "$O"' EXIT; I=$(gcc -print-file-name=include)
gcc -std=gnu11 -g -O1 -w -fno-builtin -Isrc/kernel -Isrc/lib/include -nostdinc -isystem "$I" -c tests/host/ask_test.c -o "$O/t.o"; gcc -g -O1 -w -o "$O/t" "$O/t.o" tests/host/fib_host.c; "$O/t"
