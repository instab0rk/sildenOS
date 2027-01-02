#!/usr/bin/env bash
# See tests/host/net_test.c. Another net.c to compare with: net_test.sh /path/to/net.c
set -euo pipefail
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT; cd "$(dirname "$0")/../.."; gcc -std=gnu11 -O1 -g -w -fno-builtin -Isrc/lib/include -Isrc/kernel ${1:+-DNETC="\"$1\""} -o "$O/t" tests/host/net_test.c; timeout 90 "$O/t"
