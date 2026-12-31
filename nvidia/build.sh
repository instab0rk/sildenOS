#!/usr/bin/env bash
# NVIDIA's driver for sildenOS itself: driver.snv out of NVIDIA's open kernel modules (MIT and GPL), glue.c, card.c and show.c. Only "gpu native" and "gpu native look" use it.
# nvidia/build.sh <kernel-open of the built modules, in the version of linux/gpu/sum>     (linux/build.sh ... nvidia ... builds them; src beside it is needed too, for its headers)
set -euo pipefail
N=$(realpath "$1"); cd "$(dirname "$0")"; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; R=$N/nvidia/nv-kernel.o; M=$N/nvidia-modeset/nv-modeset-kernel.o
S=$N/../src
F="-O2 -Wall -Wno-misleading-indentation -Wno-implicit-fallthrough -ffreestanding -fno-pic -mcmodel=kernel -mno-red-zone -mgeneral-regs-only -fno-stack-protector -fno-asynchronous-unwind-tables -fcf-protection=none -fno-strict-aliasing"
gcc $F -c glue.c -o "$T/glue.o"; gcc $F -D__KERNEL__ -DNVRM -DNV_KERNEL_INTERFACE_LAYER -I"$S"/common/sdk/nvidia/inc -I"$S"/nvidia/arch/nvalloc/unix/include -I"$S"/nvidia/arch/nvalloc/common/inc -I"$S"/common/inc -I"$S"/nvidia/inc/kernel -c card.c -o "$T/card.o"
gcc $F -D__KERNEL__ -I"$N"/nvidia-modeset -I"$N"/common/inc -I"$S"/common/inc -c show.c -o "$T/show.o"
big() { nm --defined-only "$1" | awk '$2 ~ /[A-Z]/ { print $3 }' | sort -u; }
comm -12 <(big "$R") <(big "$M") > "$T/twice"; objcopy --strip-debug --remove-section=.modinfo --remove-section=.eh_frame --localize-symbols="$T/twice" "$M" "$T/ms.o"; objcopy --strip-debug --remove-section=.eh_frame "$R" "$T/rm.o"
# What is not there says its name. 0 would mean "that worked" in many of them, so these say: not supported (NV_ERR_NOT_SUPPORTED), or -1
grep -rhoE 'NV_STATUS +NV_API_CALL +[a-z_0-9A-Z]+' "$S"/nvidia/arch/nvalloc/unix/include | awk '{ print $NF }' | sort -u > "$T/status"
{ nm -u "$R"; nm -u "$M"; } | awk '{ print $2 }' | sort -u | grep -vx -f <(nm --defined-only "$T/glue.o" "$T/card.o" "$T/show.o" | awk 'NF == 3 { print $3 }') | { echo .text; while read -r s; do case $s in
  __x86_indirect_thunk_*) echo ".globl $s; $s: jmp *%${s#__x86_indirect_thunk_}" ;; __x86_return_thunk) echo ".globl $s; $s: ret" ;; rm_* | nvKms*) ;;
  *) r=0; if grep -qx "$s" "$T/status"; then r=0x56; fi; case $s in os_nv_cap_validate_and_dup_fd | os_imex_channel_get | nv_get_event | nvlink_acquire_fabric_mgmt_cap) r=-1 ;; esac; echo ".globl $s; $s: push %rdi; push %rsi; push %rdx; push %rcx; push %r8; mov \$1f,%rdi; call missing; pop %r8; pop %rcx; pop %rdx; pop %rsi; pop %rdi; mov \$$r,%eax; cltq; ret; 1: .asciz \"$s\"" ;; esac; done; echo '.section .note.GNU-stack,"",@progbits'; } > "$T/stubs.s"; as -o "$T/stubs.o" "$T/stubs.s"
echo "$({ nm -u "$R"; nm -u "$M"; } | awk '{ print $2 }' | sort -u | grep -cv __x86) functions and values are expected, $(grep -c 'call missing' "$T/stubs.s") are not there yet"
ld -static -nostdlib -z noexecstack --no-warn-rwx-segments --emit-relocs -Ttext-segment=0x10000000 -e drv_entry -o "$T/driver.elf" "$T"/{glue,card,show,stubs,rm,ms}.o; [ -z "${KEEP:-}" ] || cp "$T/driver.elf" "$KEEP"; python3 pack.py "$T/driver.elf" driver.snv ${QUICK:+quick}
