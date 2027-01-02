#!/usr/bin/env bash
# See tests/host/usbmic_test.c
set -euo pipefail
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT; cd "$(dirname "$0")/../.."; gcc -std=gnu11 -O1 -g -w -fno-builtin -Isrc/lib/include -Isrc/kernel -o "$O/t" tests/host/usbmic_test.c; timeout 50 "$O/t"
