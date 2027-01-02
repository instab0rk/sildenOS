#!/bin/bash
# random changes to a page by scripts, and scripts that are damaged, in the engine built with every check: tests/host/js_fuzz.sh [first] [last]
cd "$(dirname "$0")/../.." && { [ -n "${BUILT:-}" ] || sh tests/host/web.sh; } && export ASAN_OPTIONS=detect_leaks=0 SRC=$PWD NOPNG=1 JS=100000; bad=0
for i in $(seq ${1:-1} ${2:-40}); do
    TXT=1 LOG=1 URL="file:///random.html?n=4000#$i" timeout 120 build/web_host tests/data/js/random.html /dev/null 900 700 1 0 > ${TMPDIR:-/tmp}/js_fuzz.txt 2>&1; r=$?; if [ $r != 0 ] || ! grep -q "fine 4000" ${TMPDIR:-/tmp}/js_fuzz.txt || grep -q "Error: the tree\|Error: endless\|runtime error" ${TMPDIR:-/tmp}/js_fuzz.txt; then echo "random $i: ended with $r"; grep -m3 -A12 "ERROR\|Error: the tree\|Error: endless\|runtime error\|uninit" ${TMPDIR:-/tmp}/js_fuzz.txt | cut -c1-200; bad=1; fi
done; [ $bad = 0 ] && echo "all fine"
