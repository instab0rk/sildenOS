#!/bin/bash
# The sound job can read the names of the microphones, step by step as a path is looked up, and Firefox and Discord see nothing of /proc/sildenos (procfs_type in src/kernel/lx.c): tests/host/soundsee_test.sh
cd "$(dirname "$0")/../.."; B=$(mktemp -d); trap 'rm -rf "$B"' EXIT
{ cat <<'C'
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
typedef struct { int n; void *f[4]; } Fds; typedef struct { int job, pid, state; Fds *fd; } Th; static struct { int view; } job[9]; static Th me, *cur = &me; enum { J_SOUND = 5 };
static int nvf_proc(const char *p) { return 0; } static Th *th_of(int i) { return 0; } static Th *proc_th(const char *p, const char **r) { return 0; }
C
grep -h '^static const char \*const pfiles' src/kernel/lx.c; grep -h '^static const char \*const sfiles' src/kernel/lx.c; grep -h '^ static const char \*const tfiles' src/kernel/lx.c; grep -h '^static int is_in(' src/kernel/lx.c; awk '/^int procfs_type\(/{f=1} /^int procfs_link\(/{exit} f' src/kernel/lx.c
cat <<'C'
static int goes(const char *p) { char b[99]; int i; for (i = 1; i <= (int)strlen(p); i++) if (!p[i] || p[i] == '/') { memcpy(b, p, i); b[i] = 0; if (procfs_type(b) != (p[i] ? 1 : 2)) return 0; } return 1; }
int main(void) { int bad = 0;
#define T(w, x) (bad += !(x), printf("  %s  %s\n", x ? "ok  " : "FAIL", w))
    me.job = J_SOUND; job[J_SOUND].view = 2; T("the sound job reads the names", goes("/proc/sildenos/sounds")); T("  but not the log", !goes("/proc/sildenos/log"));
    me.job = 1; job[1].view = 2; T("Firefox does not", !goes("/proc/sildenos/sounds")); me.job = 3; job[3].view = 5; T("Discord does not", !goes("/proc/sildenos/sounds"));
    me.job = 8; job[8].view = 0; T("a program in a terminal does", goes("/proc/sildenos/sounds") && goes("/proc/sildenos/log")); printf(bad ? "FAILED\n" : "ALL PASSED\n"); return bad; }
C
} > $B/t.c; gcc -w -O1 $B/t.c -o $B/t 2>&1 | head -5; $B/t
