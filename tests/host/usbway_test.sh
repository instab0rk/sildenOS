#!/usr/bin/env bash
# See tests/host/usbway_test.c
set -euo pipefail
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT; cd "$(dirname "$0")/../.."; sed -n '/^static int up_to/p;/^static int below/p;/^void usbport_place/,/^}/p' src/kernel/usbport.c > "$O/way.h"; gcc -std=gnu11 -O1 -g -w -I"$O" -o "$O/t" tests/host/usbway_test.c; timeout 20 "$O/t"
