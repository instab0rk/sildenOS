#!/bin/bash
# Does an X server give the letters of sildenOS' own keyboards? It gets them as from a desk: bash tests/linux/keys.sh (on sildenOS, or on any desktop with Wayland and xwayland-satellite)
set -u; H=$(cd "$(dirname "$0")/../.." && pwd); T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
cat > "$T/km.c" <<'C'
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define KEYMAP_HOST
#include "src/kernel/keymap.c"
int main(int c, char **v) { char *k = kbd_keymap_all(atoi(v[1])); if (strlen(k) > 23000) return 1; fputs(k, stdout); return 0; }
C
# the layout of the desk itself is exchanged for the one that is tried, on its way to xkbcomp
cat > "$T/ex.c" <<'C'
#include <unistd.h>
#include <string.h>
#include <stdlib.h>
int execl(const char *p, const char *a, ...) { extern char **environ; __builtin_va_list v; char *x[8] = { (char *)a }; int n = 1; __builtin_va_start(v, a); while (n < 7 && (x[n] = __builtin_va_arg(v, char *))) n++;
    if (n == 3 && strstr(x[2], "xkbcomp")) { static char c[1000]; strcpy(c, "I=$(cat); case \"$I\" in *include*) ;; *) I=$(cat \"$SWAP\");; esac; printf '%s\\n' \"$I\" | "); strncat(c, x[2], 800); x[2] = c; } unsetenv("LD_PRELOAD"); return execve(p, x, environ); }
C
cat > "$T/ask.py" <<'P'
import socket, struct, sys
s = socket.socket(socket.AF_UNIX); s.settimeout(14); s.connect('/tmp/.X11-unix/X' + sys.argv[1]); s.send(struct.pack('<BxHHHHxx', 0x6c, 11, 0, 0, 0))
def get(n):
    b = b''
    while len(b) < n: b += s.recv(n - len(b))
    return b
get(struct.unpack('<H', get(8)[6:8])[0] * 4); s.send(struct.pack('<BxHBBxx', 101, 2, 8, 248)); h = get(32); n = struct.unpack('<I', h[4:8])[0]; v = struct.unpack('<%dI' % n, get(n * 4)); per = h[1]
bad = [k for k, a, b in ((1, 0xff1b, None), (2, ord('1'), ord('!')), (17, ord('w'), ord('W')), (30, ord('a'), ord('A')), (18, ord('e'), ord('E')), (57, 32, 32), (28, 0xff0d, None), (59, 0xffbe, None), (71, 0xff95, 0xffb7), (103, 0xff52, None)) if v[k * per] != a or (b and v[k * per + 1] != b)]
print(sys.argv[2], 'keys wrong:', bad, 'PASSED' if not bad else 'FAILED'); sys.exit(bool(bad))
P
cd "$H"; gcc -w -I. -o "$T/km" "$T/km.c" && gcc -w -shared -fPIC -o "$T/ex.so" "$T/ex.c" || exit 1
one() { "$T/km" $1 > "$T/$1.xkb" || return 1; SWAP="$T/$1.xkb" LD_PRELOAD="$T/ex.so" timeout 20 xwayland-satellite :$((40 + $1)) > "$T/$1.log" 2>&1 & for i in $(seq 40); do [ -S /tmp/.X11-unix/X$((40 + $1)) ] && break; sleep .2; done; sleep 2; python3 -I "$T/ask.py" $((40 + $1)) "$2"; }
one 0 "US" & a=$!; sleep 3; one 1 "Norwegian" & b=$!; sleep 3; one 2 "Apple's" & c=$!; r=0; for p in $a $b $c; do wait $p || r=1; done; [ $r = 0 ] && echo "ALL PASSED" || echo "FAILED"; exit $r
