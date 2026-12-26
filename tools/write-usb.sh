#!/usr/bin/env bash
# Writes the ISO to a USB stick:  sudo tools/write-usb.sh /dev/sdX
set -euo pipefail
cd "$(dirname "$0")"; iso=$(ls -v sildenOS-*.iso 2>/dev/null | tail -1) || true; [[ $iso ]] || iso=../build/sildenOS.iso; dev=${1:-}      # downloaded: the ISO is beside it
list() { lsblk -d -o NAME,SIZE,TRAN,RM,MODEL | sed 's/^/  /'; }
[[ $dev ]] || { echo "Usage: sudo tools/write-usb.sh /dev/sdX"; list; exit 1; }
[[ -s $iso ]] || { echo "No ISO here: put sildenOS-....iso beside this script, or build one with ./build.sh"; exit 1; }
[[ -b $dev && $(lsblk -dno TYPE "$dev") == disk ]] || { echo "$dev is not a whole disk"; list; exit 1; }
[[ $(lsblk -dno TRAN "$dev") == usb ]] || { echo "$dev is not a USB device, so this script will not write to it."; list; exit 1; }
[[ $EUID == 0 ]] || { echo "Run with sudo"; exit 1; }
lsblk -o NAME,SIZE,LABEL,MOUNTPOINTS,MODEL "$dev"
read -rp "Everything on $dev will be erased. Type YES to go on: " a; [[ $a == YES ]] || exit 1
for p in $(lsblk -lno PATH "$dev" | tail -n +2); do umount "$p" 2>/dev/null || true; done
dd if=$iso of="$dev" bs=4M status=progress conv=fsync oflag=direct
sync; echo "Done. Start the PC from the stick (UEFI mode, Secure Boot off)."
