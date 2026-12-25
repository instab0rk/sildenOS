#!/usr/bin/env bash
# Installs everything needed to build, emulate and develop SildenOS on Arch Linux.
set -e
build=(gcc mtools libisoburn)                 # compile, make the FAT image, make the ISO
emulate=(qemu-desktop edk2-ovmf)              # virtual machine and its UEFI firmware
develop=(git gdb python python-pillow python-cryptography dosfstools gptfdisk openssl gnutls acpica)   # sources, debugging, test scripts, disk inspection, TLS test servers, iasl for the ACPI tests
sudo pacman -S --needed "${build[@]}" "${emulate[@]}" "${develop[@]}"
[[ -w /dev/kvm ]] && echo "KVM is available: the emulator will be fast." || echo "No access to /dev/kvm. Turn on virtualisation (VT-x/AMD-V) in the firmware setup; run.sh works without it, but slowly."
