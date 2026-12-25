#!/usr/bin/env bash
# NETWORK_TOOL on this PC: what it reads from the network, how it knows devices, and every page drawn as text (network_tool.wren).
#   tests/host/network_tool.sh        the pages end up in build/network_tool.txt
set -euo pipefail
cd "$(dirname "$0")/../.."; mkdir -p build; D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
gcc -w -O1 -DWREN_OPT_META=0 -DWREN_OPT_RANDOM=0 -Isrc/vendor/wren -o "$D/run" tests/host/network_tool.c src/vendor/wren/wren_*.c -lm
"$D/run" programs/NETWORK_TOOL tests/host/network_tool.wren "$D/home" > build/network_tool.txt || { grep -vE '^[ |]' build/network_tool.txt | head -40; echo "FAILED"; exit 1; }
grep -E '^(ok|ALL)' build/network_tool.txt
