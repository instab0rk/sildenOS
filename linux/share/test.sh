#!/bin/bash
# The portal and the library on a message bus of their own, without sildenOS and without Discord: linux/share/test.sh     (PW= and DB= as for build.sh)
cd "$(dirname "$0")/../.."; B=$(mktemp -d); trap 'kill $(jobs -p) 2>/dev/null; rm -rf "$B"' EXIT; bash linux/share/build.sh "$B" > "$B/log" 2>&1 || { cat "$B/log"; exit 1; }; grep -i warning "$B/log"
gcc -O1 -g -w -I${PW:-}/usr/include/spa-0.2 -I${PW:-}/usr/include/pipewire-0.3 -I${DB:-}/usr/include/dbus-1.0 -I${DB:-}/usr/lib/x86_64-linux-gnu/dbus-1.0/include -o "$B/t" linux/share/test.c -l:libdbus-1.so.3 -ldl -lpthread || exit 1
export DBUS_SESSION_BUS_ADDRESS=unix:path=$B/bus; dbus-daemon --session --address=$DBUS_SESSION_BUS_ADDRESS --nofork --nosyslog --nopidfile > /dev/null 2>&1 & for i in {1..30}; do [ -S "$B/bus" ] && break; sleep .1; done
echo off > "$B/share"; "$B/silden-portal" "$B/share" > "$B/plog" 2>&1 & sleep .5; timeout 40 "$B/t" "$B/libpipewire-0.3.so.0" "$B/share"; r=$?; [ $r -gt 1 ] && { echo "ended with $r"; cat "$B/plog"; }; exit $r
