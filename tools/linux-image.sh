#!/usr/bin/env bash
# linux/system.img, linux/tools.img, linux/steam.img and linux/games.img are too large for the repository. This gets them: from the last release when they are made of the same things, otherwise they are built
# (linux/base.sh, linux/tools.sh, linux/steam.sh, linux/games.sh; needs root, mmdebstrap and squashfs-tools; the last one also cargo, clang, libxcb1-dev and libxcb-cursor-dev).
set -euo pipefail
cd "$(dirname "$0")/.."; U=${1:-https://github.com/instab0rk/sildenOS/releases}
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; curl -fsSL --retry 3 -o "$T/u" "$U/latest/download/update.txt" || : > "$T/u"; v=$(sed -n 's/^version=//p' "$T/u")
# the image, the script that makes it, and its names in update.txt
get() {
  local I=linux/$1.img id; [[ -s $I ]] && { echo "$I is there"; return; }; id=$(python3 tools/release.py "$3-id")
  if [[ $(sed -n "s/^$3source=//p" "$T/u") == "$id" ]]; then
    echo "$I: the same as in $v, fetching it"; rm -f "$T/img"
    while read -r name size sum; do curl -fsSL --retry 3 -o "$T/p" "$U/download/v$v/$name" && [[ $(sha256sum < "$T/p") == "$sum "* ]] || { echo "$name is damaged"; exit 1; }; cat "$T/p" >> "$T/img"; done < <(sed -n "s/^$4=//p" "$T/u")
    [[ $(sha256sum < "$T/img") == "$(sed -n "s/^$3=//p" "$T/u") "* ]] || { echo "the image is damaged"; exit 1; }; mv "$T/img" $I
  else echo "$I: making it"; if [[ $EUID == 0 ]]; then linux/$2; else sudo linux/$2; sudo chown "$(id -u):$(id -g)" $I linux/*packages.txt; fi; fi
  ls -l $I
}
get system base.sh linux part
get tools tools.sh tools toolpart
get steam steam.sh steam steampart
get games games.sh games gamepart
