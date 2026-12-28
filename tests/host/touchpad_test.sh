#!/usr/bin/env bash
# The touchpad driver against pretend hardware (see touchpad_test.c). Needs gcc and iasl (pacman -S acpica).
set -e
cd "$(dirname "$0")/../.."
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
for a in touchpad_a touchpad_b touchpad_c touchpad_d touchpad_e; do iasl -p "$T/$a" tests/data/acpi/$a.asl >/dev/null 2>&1 || { iasl -p "$T/$a" tests/data/acpi/$a.asl; exit 1; }; done
gcc -std=gnu11 -O1 -g -w -Isrc/vendor/lai/include -Isrc/vendor/lai/core -o "$T/tp" tests/host/touchpad_test.c src/vendor/lai/core/*.c src/vendor/lai/helpers/pm.c
fail=0
for s in "touchpad_a clock" "touchpad_a a" "touchpad_a absent" "touchpad_a ptp-only" "touchpad_a crash" "touchpad_a fingers" "touchpad_a fingers-one" "touchpad_a fingers-only" "touchpad_a fingers-stubborn" "touchpad_b b" "touchpad_c screen" "touchpad_c screen-only" "touchpad_c screen-abs" "touchpad_d power" "touchpad_d power-hang" "touchpad_a live" "touchpad_a live-after-hang" "touchpad_e yoga" "touchpad_e yoga-off" "touchpad_e yoga-pad" "touchpad_e yoga-elsewhere" "touchpad_e yoga-none" "touchpad_e yoga-line" "touchpad_e yoga-hidden" "touchpad_e yoga-quiet" "touchpad_e yoga-old" "touchpad_e yoga-insist" "touchpad_e yoga-obeys" "touchpad_e yoga-mad" "touchpad_e yoga-untouched" "touchpad_e yoga-wrong" "touchpad_e yoga-rough" "touchpad_e yoga-race"; do
  set -- $s; echo "--- $1: $2"; "$T/tp" "$T/$1.aml" "$2" || fail=1
done
[[ $fail == 0 ]] && echo "ALL PASSED" || { echo "SOME FAILED"; exit 1; }
