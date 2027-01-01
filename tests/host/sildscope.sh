#!/usr/bin/env bash
# SILDSCOPE on this PC: its page as text in many sizes, and its keys (sildscope.wren). The pages end up in build/sildscope.txt
set -euo pipefail
cd "$(dirname "$0")/../.."; mkdir -p build; D=$(mktemp -d); trap 'rm -rf "$D"' EXIT; mkdir "$D/home"
gcc -w -O1 -DWREN_OPT_META=0 -DWREN_OPT_RANDOM=0 -Isrc/vendor/wren -o "$D/run" tests/host/network_tool.c src/vendor/wren/wren_*.c -lm
grep -v '^import "silden"' programs/SILDSCOPE/main.wren > "$D/p"; sed -e "/^\/\/PROGRAM/{r $D/p" -e 'd}' tests/host/sildscope.wren > "$D/t.wren"
"$D/run" "$D" "$D/t.wren" "$D/home" > build/sildscope.txt || { grep -vE '^[ |]' build/sildscope.txt | head -30; echo FAILED; exit 1; }
grep -E '^(ok|ALL)' build/sildscope.txt
