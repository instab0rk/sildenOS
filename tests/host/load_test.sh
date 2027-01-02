#!/bin/bash
# How busy the PC is, as programs for Linux are told (load_tick in src/kernel/proc.c): tests/host/load_test.sh
cd "$(dirname "$0")/../.."; B=$(mktemp -d); trap 'rm -rf "$B"' EXIT
{ cat <<'C'
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned u32; typedef unsigned long long u64; typedef long long i64; static u64 now_ = 5000; static int l_[16], gpu = 1; static struct { u64 mem_total; } sys = { 32ull << 30 };
static u64 ticks_ms(void) { return now_; } static int smp_count(void) { return 15; } static int smp_load(int i) { return l_[i]; } static int cpu_usage(void) { int i, s = 0; for (i = 0; i < 16; i++) s += l_[i]; return s / 16; } static u64 mem_used(void) { return 2ull << 30; } static int temperature(int *f) { return 43; } int gpu_facts(char *o, int n, int *v) { v[0] = 26; v[1] = 30; v[2] = 5; return gpu; }
C
sed -n '/^enum { CORES = 64 }/,/^char \*load_text/p' src/kernel/proc.c
cat <<'C'
static int bad; static void is(const char *w, int ok) { bad += !ok; printf("  %s  %s\n", ok ? "ok  " : "FAIL", w); } static void go(int s) { int i; for (i = 0; i < s * 20; i++) now_ += 50, load_tick(); }
int main(void) { char *t; u64 a, b; go(5); is("nothing to do: nothing counted", !busy_all && !load_avg[0]); l_[0] = 100; l_[3] = 50; a = busy_all; b = busy_core[3]; go(100); is("one thread and a half: 150 seconds in 100", busy_all - a >= 14800 && busy_all - a <= 15200); is("  half of them on its own core", busy_core[3] - b >= 4900 && busy_core[3] - b <= 5100 && !busy_core[5]); go(300); is("the average comes to one and a half", load_avg[0] > 145 && load_avg[0] < 151 && load_avg[2] > 30 && load_avg[2] < load_avg[1]);
    t = load_text(); is("in plain words", strstr(t, "cpu 9 % of 16 threads\nmemory 2048 of 32768 MB\ncpu-temperature 43 C\ngpu 5 %\ngpu-temperature 26 C\ngpu-power 30 W\n") == t); gpu = 0; go(3); is("without a card nothing is said of one", !strstr(load_text(), "gpu")); a = busy_all; now_ += 600000; load_tick(); is("the PC slept: that does not count", busy_all == a); puts(bad ? "FAILED" : "ALL PASSED"); return bad; }
C
} > $B/t.c; gcc -w -O1 $B/t.c -o $B/t 2>&1 | grep error | head; $B/t
