#!/usr/bin/env bash
# Steam's games on another drive (src/kernel/gamelib.c, "other drives" in lxfs.c), with the layer as a program of its own (lx_host).     tests/host/gamelib_test.sh <where lx_host.sh put it> [first seed] [how many]
# The same changes by chance are made in the folder on top of a drive and in an ordinary copy: both have to look the same afterwards, also for a new start of the layer, and the drive has to be as it was.
set -euo pipefail
L=$(realpath "$1") A=${2:-1} N=${3:-6}; R=$(realpath "$(dirname "$0")/../.."); T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; W=$T/drives/WIN; G=/home/.games/steam/drives/WIN-Games-SteamLibrary/steamapps
mkdir -p "$T"/home/.games/steam/.local/share/Steam/steamapps "$T"/{programs,system/linux} "$W"/{Windows/steamapps,Users/me,Games/SteamLibrary/steamapps/common,"Program Files (x86)/Steam/steamapps"}; echo secret > "$W/Users/me/secret"; echo token > "$W/Program Files (x86)/Steam/login"
S=$W/Games/SteamLibrary/steamapps; echo '"AppState" { "appid" "7" }' > "$S/appmanifest_7.acf"; for d in Try Try/data Try/data/deep Two Empty; do mkdir -p "$S/common/$d"; done
for f in Try/a Try/b.TXT Try/data/c Try/data/deep/d Two/e "Two/a b"; do head -c $((RANDOM % 9000)) /dev/urandom > "$S/common/$f"; done; head -c 5000000 /dev/urandom > "$S/common/Two/big.pak"
printf '"libraryfolders"\n{\n\t"0"\n\t{\n\t\t"path"\t\t"/home/.games/steam/.local/share/Steam"\n\t\t"apps"\n\t\t{\n\t\t\t"228980"\t\t"1"\n\t\t}\n\t}\n\t"4"\n\t{\n\t\t"path"\t\t"/home/.games/steam/drives/GONE-SteamLibrary"\n\t}\n}\n' > "$T/home/.games/steam/.local/share/Steam/steamapps/libraryfolders.vdf"
sum() { (cd "$W" && { find . -printf '%p %y %s %T@\n'; find . -type f -print0 | xargs -0 sha256sum; } | sort | sha256sum); }; was=$(sum)
lx() { LX_system=$R/linux/system.img LX_games=$R/linux/games.img "$L/lx_host" -r "$T" -d 2 -s 100 -e PATH=/usr/bin:/bin -e HOME=/home/.games/steam -e LC_ALL=C -e SAY=${SAY:-} /bin/bash -c "$1" > "$T/out" 2>&1 </dev/null || true; }
fail() { echo "FAILED: $*"; tail -30 "$T/out"; exit 1; }
lx "ls /home/.games/steam/drives; ls -R /home/.games/steam/drives/; cat $G/appmanifest_7.acf; sha256sum $G/common/Two/big.pak; ls /drives /home/drives; df -k /home; cat $G/COMMON/try/B.txt | wc -c; echo END"
grep -q "has 1 games" "$T/out" && grep -q "WIN-Program-Files-x86-Steam" "$T/out" && grep -q "$(sha256sum "$S/common/Two/big.pak" | cut -d' ' -f1)" "$T/out" && grep -q END "$T/out" || fail "the library is not there"; grep -q "login\|secret" "$T/out" && fail "more is seen than the games"; [ "$(ls "$T/home/.games/steam/drives" | wc -l)" = 2 ] || fail "two libraries"
V=$T/home/.games/steam/.local/share/Steam; for f in config steamapps; do grep -q 'drives/WIN-Games-SteamLibrary"' "$V/$f/libraryfolders.vdf" && ! grep -q GONE "$V/$f/libraryfolders.vdf" || fail "Steam's list in $f"; done; grep -q 228980 "$V/steamapps/libraryfolders.vdf" || fail "something was lost in Steam's list"; cp "$V/steamapps/libraryfolders.vdf" "$T/l1"; lx "echo again"; cmp "$T/l1" "$V/steamapps/libraryfolders.vdf" || fail "the list changes again"
echo "  ok   the libraries are there, and nothing else of the drive"
cat > "$T/home/.games/steam/do.sh" <<'X'
cd "$1" || exit 1; RANDOM=$2
p=(Try Two Empty Try/data Try/data/deep New New/x Try/a Try/b.TXT Try/data/c Try/data/deep/d Two/e "Two/a b" Two/big.pak Empty/f New/g New/x/h Two/data)
for ((i = 0; i < 60; i++)); do a=${p[RANDOM % ${#p[@]}]} b=${p[RANDOM % ${#p[@]}]}; k=$((RANDOM % 14)); case $k in
0|1) echo "line $i" >> "$a";; 2) echo "new $i" > "$a";; 3|4) rm -f "$a";; 5) rm -r "$a";; 6) mkdir "$a";; 7|8) [ -d "$b" ] && b=$b/${a##*/}; [ -d "$a" ] && { [ -e "$b" ] || [[ $b == "$a"/* ]]; } || mv -T "$a" "$b";; 9) x=$(realpath -m "$a") y=$(realpath -m "$b"); [[ $y/ == "$x"/* ]] || cp -r -T "$a" "$b";; 10) printf XY | dd of="$a" bs=1 seek=3 conv=notrunc status=none;; 11) truncate -s 100 "$a";; 12) ln -s "../$b" "$a";; 13) rmdir "$a";; esac 2>/home/.games/steam/err </dev/null; r[i]=$?; o+=("${r[i]} $i: $k $a | $b"); [ -z "${SAY:-}" ] || while read -r l; do o+=("    $l"); done < /home/.games/steam/err; done; printf "%s\n" "${o[@]}"
X
cat > "$T/home/.games/steam/see.sh" <<'X'
cd "$1" || exit 1; shopt -s dotglob nullglob; see() { local f; for f in "$1"/*; do if [ -L "$f" ]; then echo "$f l $(readlink "$f")"; elif [ -d "$f" ]; then echo "$f d"; see "$f"; else echo "$f $(sha256sum < "$f")"; fi; done; }; see .
X
# (a folder is not copied into itself, nor moved to a place that is reached through it: what comes of that depends on the order of the names, as between any two drives)
for ((s = A; s < A + N; s++)); do
  rm -rf "$T/home/.games/steam/drives" "$T/home/.games/steam/plain"; mkdir -p "$T/home/.games/steam/plain"; cp -r "$S/common/." "$T/home/.games/steam/plain/"
  lx "cd /home/.games/steam; bash do.sh $G/common $s > r1; bash do.sh \$PWD/plain $s > r2; bash see.sh $G/common > s1; bash see.sh \$PWD/plain > s2; echo END"; grep -q ^END "$T/out" || grep -q END "$T/out" || fail "seed $s did not end"
  cd "$T/home/.games/steam"; cmp r1 r2 || { diff r1 r2 | head -40 || true; cat r1; fail "seed $s: other answers"; }; diff s1 s2 || { cat r1; fail "seed $s: other contents"; }; lx "cd /home/.games/steam; bash see.sh $G/common > s3; echo END"; diff s1 s3 || fail "seed $s: after a new start"; cd "$R"; [ "$(sum)" = "$was" ] || fail "seed $s: the drive was changed"
done; echo "  ok   $N times 60 changes: as in an ordinary folder, also after a new start, and the drive is as it was"
