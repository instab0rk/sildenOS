#!/usr/bin/env bash
# The firewall's rules, checked on this computer with made-up packets (see firewall_test.c).
set -e
cd "$(dirname "$0")/../.."
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
sed 's/#include "net.h"//' src/kernel/firewall.c > "$T/firewall.c"; sed 's#../../src/kernel/firewall.c#firewall.c#' tests/host/firewall_test.c > "$T/t.c"
gcc -std=gnu11 -O1 -g -w -Werror=implicit-function-declaration -fsanitize=address,undefined -o "$T/t" "$T/t.c"
ASAN_OPTIONS=detect_leaks=0 "$T/t"
