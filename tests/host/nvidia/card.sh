#!/usr/bin/env bash
# The way of "gpu native look" (nvidia/card.c) with NVIDIA's real core driver, as an ordinary program and with a card that is only pretended (card.c, card_model.c): it starts, says its values and ends, nothing is left over, and no function is lacking.
# Then the same with a card whose processor falls silent, and with one that vanishes: the driver comes back, and does not call that a proper end.
# tests/host/nvidia/card.sh <kernel-open of the built modules, 620.73.04> <folder with gsp_ga10x.bin and ucodes_ga10x.bin>
set -euo pipefail
N=$(realpath "$1"); FW=$(realpath "$2"); cd "$(dirname "$0")"; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
QUICK=1 KEEP="$T/driver.elf" ../../../nvidia/build.sh "$N"; gcc -O1 -w -o "$T/card" card.c
at() { nm "$T/driver.elf" | awk -v n="$1" '$3 == n { print $1 }'; }; export FASTR=$(at osDevReadReg032) FASTW=$(at osDevWriteReg032)
run() { MODE=$1 timeout 200 "$T/card" "$T/driver.elf" "$FW/gsp_ga10x.bin" "$FW/ucodes_ga10x.bin" 0 "" 180 | head -c 5000000 > "$T/$2" || true; grep '^result' "$T/$2" || { tail -30 "$T/$2"; return 1; }; }
# four cards at the same time, each in a process of its own
run "" ok & a=$!; SHOW=1 run "" show & b=$!; run mute mute & c=$!; run gone gone & d=$!; for p in $a $b $c $d; do wait $p; done
for m in ok show; do grep -q '^result 0 .* clean 1, .* 0 bytes left, 0 pieces of pages left, 0 pages in the map, 0 lacking' "$T/$m"; done; ! grep -q "IS NOT IN THE MAP" "$T/ok"; ! grep -q "ts_start\|secTimerNs" "$T/ok"
grep -q '^screens: ready 0, 0 connectors, why: the card has no connectors' "$T/show"; echo "with NVIDIA's display driver (nvidia/show.c): it opens the card, which has no connectors here, and lets go of it"; grep '^screens: the display part is there' "$T/show" || true
for m in mute gone; do grep -q '^result 1 .* clean 0, .* 0 pages in the map' "$T/$m"; done; echo "ALL PASSED"
