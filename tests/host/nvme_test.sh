#!/usr/bin/env bash
# See tests/host/nvme_test.c
set -euo pipefail
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT; cd "$(dirname "$0")/../.."; gcc -std=gnu11 -O1 -g -w -pthread -o "$O/t" tests/host/nvme_test.c; timeout 100 "$O/t"
