#!/usr/bin/env bash
# See tests/host/keyscreen_test.c. The lines that are tried come out of linux.c and screen.c
set -euo pipefail
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT; cd "$(dirname "$0")/../.."
sed -n '/^extern int locked; static int front(void)/p;/^extern int tray_on; int linux_focus(void)/p;/^static void vname/!{/static int fview(void)/p}' src/kernel/linux.c > "$O/who.h"; sed -n '/^\/\* who has the keys, for a key/,/^\/\* ---- keys ---- \*\//p' src/kernel/linux.c >> "$O/who.h"
sed -n '/^static void key_to(int k, int code, int on)/p;/^static void all_up_to/p;/^static int no_quit/p;/^static u8 plays/,/^}/p' src/kernel/linux.c > "$O/scan.h"; sed -n '/^static int away_;/p;/^static void side_swap(int k) {/p' src/kernel/screen.c > "$O/swap.h"
gcc -std=gnu11 -O1 -g -w -I"$O" -o "$O/t" tests/host/keyscreen_test.c; timeout 30 "$O/t"
