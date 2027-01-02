#!/usr/bin/env bash
# Builds sildenOS: compiler -> kernel + boot manager -> bootable ISO (also a USB image).
#   ./build.sh          build everything
#   ./build.sh clean    remove build output (also the virtual test disk)
set -euo pipefail
cd "$(dirname "$0")"
B=build; ISO=$B/sildenOS.iso; ESP_MB=${ESP_MB:-128}
say() { printf '\e[33m==>\e[0m %s\n' "$*"; }
[[ ${1:-} == clean ]] && { rm -rf $B; say "cleaned"; exit; }

need=(gcc:gcc mformat:mtools mcopy:mtools xorriso:libisoburn)
miss=(); for t in "${need[@]}"; do command -v "${t%%:*}" >/dev/null || miss+=("${t##*:}"); done
((${#miss[@]})) && { echo "Missing. Run: sudo pacman -S --needed ${miss[*]}   (or tools/deps.sh)"; exit 1; }
mkdir -p $B

if [[ ! -x $B/tcc-host || -n $(find src/vendor/tcc -newer $B/tcc-host -print -quit) ]]; then
  say "building the cross compiler (TinyCC -> UEFI)"
  gcc -std=gnu11 -O2 -w -DONE_SOURCE=1 -Isrc/vendor/tcc src/vendor/tcc/tcc.c -o $B/tcc-host -lm -ldl
fi

INC=(-Isrc/kernel -Isrc/lib/include -Isrc/vendor/tcc/include -Isrc/vendor/tcc)
while read -r d; do INC+=("-Isrc/$d"); done < <(sed -n 's/^+I //p' src/build.lst | tr -d '\r')
mapfile -t FLAGS < <(grep '^-' src/build.lst | tr ' ' '\n')
mapfile -t KSRC < <(grep -Ev '^[-#+]|^\s*$' src/build.lst | sed 's,^,src/,')
say "compiling the kernel (${#KSRC[@]} files)"
$B/tcc-host -w "${FLAGS[@]}" "${INC[@]}" -o $B/kernel.efi "${KSRC[@]}"
say "compiling the boot manager"
$B/tcc-host -w -DBOOTMGR "${FLAGS[@]}" "${INC[@]}" -o $B/bootx64.efi src/boot/loader.c src/kernel/{screen,edid,wc,input,fs,snapmeta}.c \
  src/lib/lib.c src/vendor/tcc/lib/{libtcc1.c,chkstk.S,alloca.S}

say "assembling the system tree"
S=$B/stage; rm -rf $S; mkdir -p $S/efi/boot $S/system/snap/fresh $S/home/documents $S/home/downloads
cp $B/bootx64.efi $S/efi/boot/bootx64.efi
cp $B/kernel.efi $S/system/snap/fresh/kernel.efi
mkdir -p $S/system/firmware && cp assets/firmware/mediatek/* $S/system/firmware/    # firmware for the Wi-Fi card and its Bluetooth part (MediaTek, redistributable)
if [[ -s nvidia/driver.snv ]]; then mkdir -p $S/system/firmware/nvidia; cp nvidia/driver.snv $S/system/firmware/nvidia/; cp linux/gpu/COPYING $S/system/firmware/nvidia/COPYING; else say "without NVIDIA's driver (tools/nvidia-driver.sh makes it)"; fi    # NVIDIA's open kernel modules, MIT and GPL
mkdir -p $S/system/fonts && cp assets/fonts/* $S/system/fonts/    # letters for web pages (Liberation, DejaVu) and Brotli's word list
mkdir -p $S/system/linux && cp linux/{kernel,kernel-steam,kernel-nvidia,gpu.img,test.img,README,silden.config,steam.config,pass.config,nvidia.config,silden.patch,packages.txt,tools-packages.txt,steam-packages.txt,cage.patch,cage.LICENSE} $S/system/linux/    # a small Linux that runs beside sildenOS (GPL 2, see linux/README)
if [[ -s linux/system.img ]]; then cp linux/system.img $S/system/linux/; sha256sum linux/system.img | cut -c1-64 | tr -d "\n" > $S/system/linux/id; ESP_MB=$((ESP_MB + $(stat -Lc %s linux/system.img) / 1000000 + 64)); fi    # the programs for Firefox, made by linux/base.sh
printf 'Starting from this image is the installer: only the screen, disks and keyboard run.\ninstall does not copy this file.\n' > $S/system/installer
mkdir -p $S/home/programs && cp -r programs/* $S/home/programs/
cp -r src $S/src; cp -r src $S/system/snap/fresh/src
printf 'default=fresh\ntimeout=3\n' > $S/system/boot.cfg
size=$(stat -c %s $B/kernel.efi)
crc=$(gzip -1 -c $B/kernel.efi | tail -c8 | od -An -tx4 -N4 | tr -d ' ')
printf 'parent=\ndate=%s\nnote=%s\nsize=%s\ncrc=%s\nstate=good\ntries=0\n' "$(date '+%F %H:%M')" "built on $(uname -n)" "$size" "$crc" > $S/system/snap/fresh/meta.txt

say "making the bootable image (${ESP_MB} MB)"
E=$B/esp.img; rm -f $E $ISO; truncate -s ${ESP_MB}M $E
mformat -i $E -F -c 2 -v SILDENOS ::
mcopy -i $E -s -Q $S/efi $S/system $S/src $S/home ::/
# USB sticks and disks use the large, writable partition; CDs can only point at an image below 32 MB, so Linux is not on it, and the sources only once, in the snapshot: the installer runs nothing from them
I=$B/iso; rm -rf $I; mkdir -p $I/efi; cp README.md CHANGES.md docs/MANUAL.md $I/ 2>/dev/null || true
truncate -s $((65528 * 512)) $I/efi/cd.img; mformat -i $I/efi/cd.img -c 1 -v SILDENOS ::
rm -rf $S/system/linux $S/system/firmware/nvidia
mcopy -i $I/efi/cd.img -s -Q $S/efi $S/system $S/home ::/
xorriso -as mkisofs -quiet -V SILDENOS -J -R -o $ISO \
  -append_partition 2 0xef $E -appended_part_as_gpt \
  -e efi/cd.img -no-emul-boot $I 2>&1 | grep -v '^$' || true
[[ -s $ISO ]] || { echo "xorriso failed"; exit 1; }
rm -f $B/usb.img
say "done: $ISO ($(du -h $ISO | cut -f1))"
echo "    try it:        ./run.sh"
echo "    to USB stick:  sudo tools/write-usb.sh /dev/sdX"
