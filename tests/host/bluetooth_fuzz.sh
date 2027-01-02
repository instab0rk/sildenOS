#!/bin/sh
# builds and runs bluetooth_fuzz.c. usage: tests/host/bluetooth_fuzz.sh [first seed] [how many]
set -e; cd "$(dirname "$0")/../.."; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; B=src/vendor/bearssl
{ cat src/kernel/usb.h; sed -n '/^typedef struct { int id, off, size, sign; } Bits/,/^static int air_any/p' src/kernel/usbhid.c | sed "s/\bfirst\b/first_/g; s/\bgap_\b/ugap_/g"; } > "$T/usbhid_part.h"      # without the part that speaks to the USB driver
sed -n '/^typedef struct { char chip/,/^void bt_view/p' src/kernel/kernel.h > "$T/btview_part.h"
gcc -w -O1 -g -fsanitize=address,undefined -fno-sanitize=shift,signed-integer-overflow,alignment -I"$T" -I$B -Isrc/kernel -o "$T/bf" tests/host/bluetooth_fuzz.c \
    $(for f in aes_ct64 aes_ct64_ctr aes_ct64_enc ec_p256_m31 ec_secp256r1 ccopy dec32be dec32le enc32be enc32le dec64be enc64be; do echo $B/$f.c; done)
"$T/bf" "${1:-1}" "${2:-1000}"
