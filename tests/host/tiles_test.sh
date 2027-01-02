#!/usr/bin/env bash
# See tests/host/tiles_test.c
set -euo pipefail
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT; cd "$(dirname "$0")/../.."
grep -v '^#include "kernel.h"' src/kernel/tiles.c > "$O/tiles_part.h"; gcc -std=gnu11 -O1 -g -w -I"$O" -o "$O/t" tests/host/tiles_test.c; for s in $(seq ${SEED:-1} $((${SEED:-1} + 3))); do "$O/t" $s ${1:-30000} & p="${p:-} $!"; done; for q in $p; do wait $q; done
