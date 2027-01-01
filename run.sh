#!/usr/bin/env bash
# Runs sildenOS in QEMU.
#   ./run.sh              start from a virtual USB stick, with an empty virtual NVMe disk to install on
#   ./run.sh disk         start from the virtual disk (after "install")
#   ./run.sh cd           start from the ISO as a CD (read-only)
#   ./run.sh reset        forget the virtual disk, USB stick and firmware settings
# Options:  --res 2560x1440   --sata   --mem 1024   --size 8G   --build   --serial   --net card|usb|off   --lid (pretend lid, see tests/vm/sleep.py)
#           --kbd usb|ps2   --mouse ps2|usb|usb-only|tablet   --acpi file.aml   --full (the USB stick starts everything,
#           not just the installer)   --smp 8,cores=4,threads=2 (processor; default 2 cores with 2 threads each)   --cpu max,-svm   -- <extra qemu arguments>
set -euo pipefail
cd "$(dirname "$0")"
B=build; smp=4,cores=2,threads=2; mode=usb; res=1920x1080; bus=nvme; mem=1024; size=8G; net=card; lid=0; kbd=usb; mouse=ps2; acpi=(); cpu=max; full=0; serial=(); extra=()
while (($#)); do case $1 in
  usb|disk|cd|reset) mode=$1;; --res) res=$2; shift;; --sata) bus=sata;; --mem) mem=$2; shift;; --smp) smp=$2; shift;; --size) size=$2; shift;; --net) net=$2; shift;; --lid) lid=1;; --kbd) kbd=$2; shift;; --mouse) mouse=$2; shift;; --acpi) acpi+=(-acpitable file=$2); shift;; --full) full=1;; --cpu) cpu=$2; shift;;
  --build) ./build.sh;; --serial) serial=(-serial stdio);; --) shift; extra=("$@"); break;; *) sed -n '2,9p' "$0"; exit 1;; esac; shift; done
[[ $mode == reset ]] && { rm -f $B/disk.img $B/usb.img $B/vars.fd; echo "virtual machine reset"; exit; }
command -v qemu-system-x86_64 >/dev/null || { echo "Missing QEMU. Run tools/deps.sh"; exit 1; }
[[ -s $B/sildenOS.iso ]] || ./build.sh

CODE= VARS=
for p in "/usr/share/edk2/x64/OVMF_CODE.4m.fd /usr/share/edk2/x64/OVMF_VARS.4m.fd" \
         "/usr/share/edk2-ovmf/x64/OVMF_CODE.4m.fd /usr/share/edk2-ovmf/x64/OVMF_VARS.4m.fd" \
         "/usr/share/edk2-ovmf/x64/OVMF_CODE.fd /usr/share/edk2-ovmf/x64/OVMF_VARS.fd" \
         "/usr/share/OVMF/OVMF_CODE_4M.fd /usr/share/OVMF/OVMF_VARS_4M.fd" \
         "/usr/share/OVMF/OVMF_CODE.fd /usr/share/OVMF/OVMF_VARS.fd"; do
  read -r c v <<<"$p"; [[ -f $c && -f $v ]] && { CODE=$c VARS=$v; break; }
done
[[ $CODE ]] || { echo "UEFI firmware for QEMU not found. Run: sudo pacman -S edk2-ovmf"; exit 1; }
[[ -f $B/vars.fd ]] || cp "$VARS" $B/vars.fd; chmod u+w $B/vars.fd
[[ -f $B/disk.img ]] || truncate -s "$size" $B/disk.img
[[ -f $B/usb.img ]] || cp $B/sildenOS.iso $B/usb.img
if ((full)); then   # --full: this stick starts everything, not just the installer (for tests of the touchpad, lid ...)
  off=$(sgdisk -i 2 $B/usb.img 2>/dev/null | awk '/First sector/{print $3*512}'); printf 'installer=off\n' > $B/installer.cfg
  mcopy -o -i "$B/usb.img@@$off" $B/installer.cfg ::/system/installer.cfg
  printf 'web=silden\n' > $B/browser.cfg; mcopy -o -i "$B/usb.img@@$off" $B/browser.cfg ::/system/browser.cfg    # the tests of sildenWEB
  printf 'lock=0\n' > $B/user.cfg; mcopy -o -i "$B/usb.img@@$off" $B/user.cfg ::/system/user.cfg    # nobody to log in
fi

accel=(-accel tcg -cpu "$cpu"); [[ -w /dev/kvm ]] && accel=(-accel kvm -cpu "host${cpu#max}")
machine=q35; [[ $mouse == usb-only ]] && { machine=q35,i8042=off; kbd=usb; mouse=usb; }   # a PC with no PS/2 at all
q=(-name sildenOS -machine $machine "${accel[@]}" -m "$mem" -smp "$smp" -rtc base=localtime
   -drive if=pflash,format=raw,unit=0,readonly=on,file="$CODE" -drive if=pflash,format=raw,unit=1,file=$B/vars.fd
   -vga none -device VGA,edid=on,xres="${res%x*}",yres="${res#*x}",vgamem_mb=128${VGA_AT:+,addr=$VGA_AT}
   -device qemu-xhci "${serial[@]}")
[[ $kbd == usb ]] && q+=(-device usb-kbd)   # --kbd ps2: only the built-in PS/2 keyboard, like a laptop
[[ $mouse == usb ]] && q+=(-device usb-mouse,id=mouse1); [[ $mouse == tablet ]] && q+=(-device usb-tablet,id=mouse1)   # default: the PS/2 mouse every PC emulator has
case $net in
  card) q+=(-nic user,model=virtio-net-pci);;              # like a built-in Ethernet port
  usb)  q+=(-netdev user,id=n0 -device usb-net,netdev=n0);; # like a phone with USB tethering
  *)    q+=(-nic none);;
esac
((lid)) && q+=(-acpitable file=tests/data/acpi/lid.aml)
q+=("${acpi[@]}")                                 # --acpi file.aml: extra firmware tables, for tests
di=1; [[ $mode == disk ]] && di=0
q+=(-drive if=none,id=hd,format=raw,file=$B/disk.img)
[[ $bus == nvme ]] && q+=(-device nvme,drive=hd,serial=SILDEN01,bootindex=$di) || q+=(-device ide-hd,bus=ide.0,drive=hd,bootindex=$di)
case $mode in
  usb) q+=(-drive if=none,id=usb,format=raw,file=$B/usb.img -device usb-storage,drive=usb,removable=on,bootindex=0);;
  cd)  q+=(-drive if=none,id=cd,media=cdrom,readonly=on,file=$B/sildenOS.iso -device ide-cd,bus=ide.1,drive=cd,bootindex=0);;
esac
exec qemu-system-x86_64 "${q[@]}" "${extra[@]}"
