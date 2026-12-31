#!/bin/sh
# builds and runs voice_test.c
set -e; cd "$(dirname "$0")/../.."; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; gcc -w -O1 -g -fsanitize=address,undefined -fno-sanitize=shift,signed-integer-overflow -DSBC_TEST -o "$T/v" tests/host/voice_test.c -lm; "$T/v"
