#!/usr/bin/env bash
# The first step towards NVIDIA's driver in sildenOS itself, without a Linux: do the two parts of NVIDIA's open kernel modules that know nothing of Linux (nv-kernel.o, nv-modeset-kernel.o) start
# on a layer of our own (base.c)? They run here as an ordinary program, without a card. What is not there yet says its name when it is asked for.
# tests/host/nvidia/try.sh <kernel-open of the built modules, 620.73.04>     (linux/build.sh ... nvidia ... builds them)
set -euo pipefail
N=$(realpath "$1"); cd "$(dirname "$0")"; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; R=$N/nvidia/nv-kernel.o; M=$N/nvidia-modeset/nv-modeset-kernel.o
gcc -O1 -w -fno-pie -c base.c -o "$T/base.o"; gcc -O1 -w -fno-pie -c main.c -o "$T/main.o"
big() { nm --defined-only "$1" | awk '$2 ~ /[A-Z]/ { print $3 }' | sort -u; }
comm -12 <(big "$R") <(big "$M") > "$T/twice"; objcopy --localize-symbols="$T/twice" "$M" "$T/ms.o"           # two modules in Linux, one program here
objcopy --weaken-symbol=osNv_rdcr4 --weaken-symbol=osNv_rdxcr0 "$R" "$T/rm.o"                                 # only the kernel of a system may read these registers
{ nm -u "$R"; nm -u "$M"; } | awk '{ print $2 }' | sort -u | grep -vx -f <(nm --defined-only "$T/base.o" | awk '{ print $3 }') | { echo .text; while read -r s; do case $s in
  __x86_indirect_thunk_*) echo ".globl $s; $s: jmp *%${s#__x86_indirect_thunk_}" ;; __x86_return_thunk) echo ".globl $s; $s: ret" ;; memcpy | rm_* | nvKms*) ;;
  *) echo ".globl $s; $s: push %rdi; push %rsi; push %rdx; push %rcx; push %r8; lea 1f(%rip),%rdi; call missing; pop %r8; pop %rcx; pop %rdx; pop %rsi; pop %rdi; xor %eax,%eax; ret; 1: .asciz \"$s\"" ;; esac; done; echo '.section .note.GNU-stack,"",@progbits'; } > "$T/stubs.s"
echo "$({ nm -u "$R"; nm -u "$M"; } | awk '{ print $2 }' | sort -u | grep -cv __x86) functions and values are expected, $(grep -c 'call missing' "$T/stubs.s") are not there yet"
gcc -no-pie -rdynamic -Wl,-z,noexecstack -o "$T/try" "$T/main.o" "$T/base.o" "$T/stubs.s" "$T/rm.o" "$T/ms.o"; timeout 60 "$T/try"
