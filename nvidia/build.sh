#!/usr/bin/env bash
# NVIDIA's driver for sildenOS itself: driver.snv out of NVIDIA's open kernel modules (MIT and GPL) and glue.c. Not used by anything yet but "gpu native", which starts it without a card.
# nvidia/build.sh <kernel-open of the built modules, in the version of linux/gpu/sum>     (linux/build.sh ... nvidia ... builds them)
set -euo pipefail
N=$(realpath "$1"); cd "$(dirname "$0")"; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; R=$N/nvidia/nv-kernel.o; M=$N/nvidia-modeset/nv-modeset-kernel.o
gcc -O2 -Wall -Wno-misleading-indentation -Wno-implicit-fallthrough -ffreestanding -fno-pic -mcmodel=kernel -mno-red-zone -mgeneral-regs-only -fno-stack-protector -fno-asynchronous-unwind-tables -fcf-protection=none -fno-strict-aliasing -c glue.c -o "$T/glue.o"
big() { nm --defined-only "$1" | awk '$2 ~ /[A-Z]/ { print $3 }' | sort -u; }
comm -12 <(big "$R") <(big "$M") > "$T/twice"; objcopy --strip-debug --remove-section=.modinfo --remove-section=.eh_frame --localize-symbols="$T/twice" "$M" "$T/ms.o"; objcopy --strip-debug --remove-section=.eh_frame "$R" "$T/rm.o"
{ nm -u "$R"; nm -u "$M"; } | awk '{ print $2 }' | sort -u | grep -vx -f <(nm --defined-only "$T/glue.o" | awk '{ print $3 }') | { echo .text; while read -r s; do case $s in
  __x86_indirect_thunk_*) echo ".globl $s; $s: jmp *%${s#__x86_indirect_thunk_}" ;; __x86_return_thunk) echo ".globl $s; $s: ret" ;; rm_* | nvKms*) ;;
  *) echo ".globl $s; $s: push %rdi; push %rsi; push %rdx; push %rcx; push %r8; mov \$1f,%rdi; call missing; pop %r8; pop %rcx; pop %rdx; pop %rsi; pop %rdi; xor %eax,%eax; ret; 1: .asciz \"$s\"" ;; esac; done; echo '.section .note.GNU-stack,"",@progbits'; } > "$T/stubs.s"; as -o "$T/stubs.o" "$T/stubs.s"
echo "$({ nm -u "$R"; nm -u "$M"; } | awk '{ print $2 }' | sort -u | grep -cv __x86) functions and values are expected, $(grep -c 'call missing' "$T/stubs.s") are not there yet"
ld -static -nostdlib -z noexecstack --no-warn-rwx-segments --emit-relocs -Ttext-segment=0x10000000 -e drv_entry -o "$T/driver.elf" "$T"/{glue,stubs,rm,ms}.o; python3 pack.py "$T/driver.elf" driver.snv ${QUICK:+quick}
