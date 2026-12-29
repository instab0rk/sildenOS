#!/bin/bash
# makes src/kernel/vdso.h from src/kernel/vdso.c (gcc and python3). Only needed when vdso.c changes.    tests/host/vdso.sh
cd "$(dirname "$0")/../../src/kernel" || exit 1; t=$(mktemp -d); trap 'rm -rf $t' EXIT
printf 'LINUX_2.6 { global: __vdso_clock_gettime; __vdso_gettimeofday; __vdso_time; local: *; };\n' > $t/v
cat > $t/l <<'L'
PHDRS { text PT_LOAD FLAGS(5) FILEHDR PHDRS; dynamic PT_DYNAMIC FLAGS(4); }
SECTIONS { PROVIDE_HIDDEN(__ehdr_start = 0); . = SIZEOF_HEADERS; .hash : { *(.hash) } :text .gnu.hash : { *(.gnu.hash) } .dynsym : { *(.dynsym) } .dynstr : { *(.dynstr) } .gnu.version : { *(.gnu.version) } .gnu.version_d : { *(.gnu.version_d) } .rodata : { *(.rodata*) } .dynamic : { *(.dynamic) } :text :dynamic .text : { *(.text*) } :text /DISCARD/ : { *(.data*) *(.bss*) *(.note*) *(.comment) *(.eh_frame*) *(.got*) *(.plt*) } }
L
gcc -O2 -fPIC -shared -nostdlib -fno-stack-protector -fcf-protection=none -fno-asynchronous-unwind-tables -Wl,-soname=linux-vdso.so.1,--version-script=$t/v,--hash-style=both,--build-id=none,-T,$t/l,-z,max-page-size=4096,-z,norelro -o $t/vdso.so vdso.c && strip $t/vdso.so || exit 1
python3 - $t/vdso.so > vdso.h <<'P'
import sys, struct
b = open(sys.argv[1], 'rb').read(); n = struct.unpack_from('<H', b, 56)[0]; end = max(v + m for t, f, o, v, p, s, m, a in [struct.unpack_from('<IIQQQQQQ', b, 64 + i*56) for i in range(n)] if t == 1)
for t, f, o, v, p, s, m, a in [struct.unpack_from('<IIQQQQQQ', b, 64 + i*56) for i in range(n)]: assert t != 1 or o == v and m == s, 'the file has to look the same in memory'
b = b[:end]; b = b.rstrip(b'\0'); assert len(b) <= 0x2000, len(b)
print('/* made by tests/host/vdso.sh from vdso.c */\nstatic const unsigned char vdso_[] = {'); [print(','.join(str(x) for x in b[i:i+40]) + ',') for i in range(0, len(b), 40)]; print('};')
P
