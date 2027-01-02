#!/bin/bash
# See tests/host/apps_test.c
cd "$(dirname "$0")/../.."; B=$(mktemp -d); trap 'rm -rf "$B"' EXIT; R=$B/r; S=$R/home/.games/steam/.local/share/Steam; W=$R/drives/GAMES/steamapps; mkdir -p $S/steamrt64 $S/steamapps $W $R/system $R/home/{.discord,downloads,apps/x,.local/bin}; echo x > $S/steamrt64/steam; echo 1.0 > $R/home/.discord/version
g() { printf '"AppState"\n{\n\t"appid"\t\t"%s"\n\t"name"\t\t"%s"\n\t"StateFlags"\t\t"%s"\n}\n' "$2" "$3" "$4" > "$1/appmanifest_$2.acf"; }
g $S/steamapps 11 'Small \"Game\"' 4; g $S/steamapps 12 Both 4; g $W 12 Both 4; g $W 526870 Satisfactory 6; g $W 1493710 'Proton Experimental' 4; g $W 13 Gone 2; g $W 14 'Steam Linux Runtime 3.0 (sniper)' 4
cp /bin/true $R/home/apps/x/run; cp /bin/true $R/home/apps/x/lib.so.1; head -c 9000 /dev/zero > $R/home/downloads/Tool.AppImage; head -c 9000 /dev/zero > $R/home/downloads/setup.exe
cat > $B/kernel.h <<'X'
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
typedef unsigned char u8; typedef unsigned u32; typedef unsigned long long u64; typedef struct { char name[400]; u64 size; int dir; } Entry; typedef struct { int readonly; } Sys; extern Sys sys;
typedef struct F { u64 (*Read)(struct F *, u64 *, void *), (*Close)(struct F *); } EFI_FILE;
#define EFI_ERR(x) ((x) != 0)
#define T_BAD ""
#define T_TEXT ""
#define T_HI ""
int exists(const char *p), list_dir(const char *p, Entry **e), write_file(const char *p, const void *d, size_t n), run_command(const char *c), trash_put(const char *p, char *id, int n), stricmp(const char *a, const char *b), strnicmp(const char *a, const char *b, size_t n), t_printf(const char *f, ...);
char *read_file(const char *p, size_t *n), *read_line(const char *q); EFI_FILE *file_open(const char *p, int w); u64 ticks_ms(void); void klog(const char *f, ...), capture(char **t, size_t *n);
X
cp src/kernel/apps.c $B/apps_part.h; gcc -w -std=gnu11 -O1 -g -Dprintf=t_printf -I$B tests/host/apps_test.c -o $B/t 2> $B/e || { head -12 $B/e; exit 1; }; timeout 20 $B/t $R
