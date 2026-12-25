#!/usr/bin/env bash
# linux/system.img is too large for the repository. This gets it: from the last release when it is made of the same things, otherwise it is built
# (linux/base.sh; needs root, mmdebstrap and squashfs-tools).
set -euo pipefail
cd "$(dirname "$0")/.."; U=${1:-https://github.com/instab0rk/sildenOS/releases}; I=linux/system.img
[[ -s $I ]] && { echo "linux/system.img is there"; exit; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; id=$(python3 tools/release.py linux-id)
if curl -fsSL --retry 3 -o "$T/u" "$U/latest/download/update.txt" && [[ $(sed -n 's/^linuxsource=//p' "$T/u") == "$id" ]]; then
  v=$(sed -n 's/^version=//p' "$T/u"); echo "the same as in $v: fetching it"
  while read -r name size sum; do curl -fsSL --retry 3 -o "$T/p" "$U/download/v$v/$name" && [[ $(sha256sum < "$T/p") == "$sum "* ]] || { echo "$name is damaged"; exit 1; }; cat "$T/p" >> "$T/img"; done < <(sed -n 's/^part=//p' "$T/u")
  [[ $(sha256sum < "$T/img") == "$(sed -n 's/^linux=//p' "$T/u") "* ]] || { echo "the image is damaged"; exit 1; }; mv "$T/img" $I
else echo "making it"; if [[ $EUID == 0 ]]; then linux/base.sh; else sudo linux/base.sh; sudo chown "$(id -u):$(id -g)" $I linux/packages.txt; fi; fi
ls -l $I
