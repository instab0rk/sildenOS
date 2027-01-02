#!/usr/bin/env bash
# See again_test.c.   tests/host/nvidia/again_test.sh <kernel-open of NVIDIA's modules>
set -euo pipefail
S=$(realpath "$1")/../src; cd "$(dirname "$0")"; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; gcc -O1 -g -w -I"$S/common/sdk/nvidia/inc" -I"$S/nvidia/arch/nvalloc/unix/include" -o "$T/t" again_test.c; timeout 60 "$T/t"
