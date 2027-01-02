#!/usr/bin/env bash
# FILES on this PC: the drives, the list and the folders as text in many sizes, and the keys and the mouse (src/live/files.wren). The pages end up in build/files.txt
set -euo pipefail
cd "$(dirname "$0")/../.."; mkdir -p build; D=$(mktemp -d); trap 'rm -rf "$D"' EXIT; mkdir "$D/home"
gcc -w -O1 -DWREN_OPT_META=0 -DWREN_OPT_RANDOM=0 -Isrc/vendor/wren -o "$D/run" tests/host/network_tool.c src/vendor/wren/wren_*.c -lm
grep -v '^import "silden"' src/live/files.wren > "$D/p"; sed -e "/^\/\/PROGRAM/{r $D/p" -e 'd}' tests/host/files.wren > "$D/t.wren"
"$D/run" "$D" "$D/t.wren" "$D/home" > build/files.txt || { grep -vE '^[ |]' build/files.txt | head -30; echo FAILED; exit 1; }
grep -E '^(ok|ALL)' build/files.txt
