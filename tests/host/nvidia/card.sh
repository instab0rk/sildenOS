#!/usr/bin/env bash
# The way of "gpu native look" (nvidia/card.c) with NVIDIA's real core driver, as an ordinary program and with a card that is only pretended (card.c, card_model.c): it starts, says its values and ends, nothing is left over, and no function is lacking.
# Then the same with a card whose processor falls silent, and with one that vanishes: the driver comes back, and does not call that a proper end.
# tests/host/nvidia/card.sh <kernel-open of the built modules, 620.73.04> <folder with gsp_ga10x.bin and ucodes_ga10x.bin>
set -euo pipefail
N=$(realpath "$1"); FW=$(realpath "$2"); cd "$(dirname "$0")"; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
QUICK=1 KEEP="$T/driver.elf" ../../../nvidia/build.sh "$N"; gcc -O1 -w -o "$T/card" card.c
run() { MODE=$1 timeout 200 "$T/card" "$T/driver.elf" "$FW/gsp_ga10x.bin" "$FW/ucodes_ga10x.bin" 0 "" 180 | head -c 5000000 > "$T/out" || true; grep '^result' "$T/out" || { tail -30 "$T/out"; exit 1; }; }
run "" | tee "$T/r"; grep -q '^result 0 .* clean 1, .* 0 bytes left, 0 pieces of pages left, 0 pages in the map, 0 lacking' "$T/r"; ! grep -q "IS NOT IN THE MAP" "$T/out"; ! grep -q "ts_start\|secTimerNs" "$T/out"
SHOW=1 run "" | tee "$T/r"; grep -q '^result 0 .* clean 1, .* 0 bytes left, 0 pieces of pages left, 0 pages in the map, 0 lacking' "$T/r"; grep -q '^screens: ready 0, 0 connectors, why: the card has no connectors' "$T/out"; echo "with NVIDIA's display driver (nvidia/show.c): it opens the card, which has no connectors here, and lets go of it"
for m in mute gone; do run $m | tee "$T/r"; grep -q '^result 1 .* clean 0, .* 0 pages in the map' "$T/r"; done; echo "ALL PASSED"
