#!/usr/bin/env bash
# The layer that brings a graphics card's pictures to the screen (linux/steam/pictures.c), without a card: with lavapipe and an X server without a screen, in its three ways. "32": the 32-bit one.
# Needs gcc, libvulkan-dev, libxcb-shm0-dev, mesa-vulkan-drivers, xvfb (and vulkan-validationlayers: then our own calls are checked too)
set -eu; cd "$(dirname "$0")/../.."; T=$(mktemp -d); X=; trap '[ -z "$X" ] || kill $X 2>/dev/null; rm -rf "$T"' EXIT; b=${1:-64}; l=; [ "$b" = 32 ] && l=/usr/lib/i386-linux-gnu/
mkdir -p "$T/vulkan/implicit_layer.d"; cp linux/steam/pictures.json "$T/vulkan/implicit_layer.d/"; gcc -m$b -O2 -Wall -Wno-misleading-indentation -shared -fPIC -fvisibility=hidden -o "$T/libsilden_pictures.so" linux/steam/pictures.c
if [ "$b" = 32 ]; then gcc -m32 -O2 -o "$T/t" tests/host/pictures_test.c ${l}libvulkan.so.1 ${l}libxcb.so.1; else gcc -O2 -o "$T/t" tests/host/pictures_test.c -lvulkan -lxcb; fi
Xvfb -displayfd 3 -screen 0 1920x1080x24 3>"$T/n" >/dev/null 2>&1 & X=$!; until [ -s "$T/n" ]; do sleep .1; done
export VK_DRIVER_FILES=$(ls /usr/share/vulkan/icd.d/lvp_icd*.json | paste -sd:) DISPLAY=:$(cat "$T/n") XDG_DATA_HOME=$T LD_LIBRARY_PATH=$T SILDEN_PICTURES=1 SILDEN_PICTURES_SAY=1; unset WAYLAND_DISPLAY
for how in best copy plain; do echo "== $how"; SILDEN_PICTURES_HOW=$how timeout 60 "$T/t" 2>&1 | tee "$T/o"; grep -q "ALL PASSED" "$T/o"; case $how in best) w=straight ;; copy) w="; copied" ;; plain) w="; sent" ;; esac; grep -q "$w" "$T/o"
  SILDEN_PICTURES_HOW=$how timeout 60 "$T/t" 1920 1080 240 2>&1; done
if ls /usr/share/vulkan/explicit_layer.d/*validation* >/dev/null 2>&1 && [ "$b" = 64 ]; then echo "== checked"; VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation timeout 100 "$T/t" > "$T/o" 2>&1 || :; grep -i "validation error\|VUID" "$T/o" | cut -c1-500 | sort | uniq -c | head; ! grep -q "VUID" "$T/o"; grep "ALL PASSED" "$T/o"; fi
echo "ALL PASSED ($b bits)"
