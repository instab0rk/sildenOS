#!/bin/bash
# See tests/host/rgb_test.c
cd "$(dirname "$0")/../.."; B=$(mktemp -d); trap 'rm -rf "$B"' EXIT; cp src/kernel/rgb.c $B/rgb_part.h; cp src/kernel/usb.h $B/
cat > $B/kernel.h <<'X'
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned u32; typedef unsigned long long u64; typedef u64 EFI_STATUS; typedef void *EFI_HANDLE, *EFI_EVENT; typedef struct { u32 a; u16 b, c; u8 d[8]; } EFI_GUID; typedef struct { EFI_STATUS (*LocateHandleBuffer)(int, void *, void *, u64 *, EFI_HANDLE **), (*FreePool)(void *); } Bs; extern Bs *BS; typedef struct { int safemode, installer, readonly; } Sys; extern Sys sys; enum { C_TEXT, C_GW, C_PC, C_SUB };
#define EFI_ERR(x) ((x) != 0)
#define T_SUB ""
#define T_TEXT ""
#define T_HI ""
#define T_BAD ""
#define printf t_printf
int t_printf(const char *f, ...), stricmp(const char *a, const char *b), write_file(const char *p, const void *d, size_t n), cfg_get(const char *t, const char *k, char *o, int cap); char *read_file(const char *p, size_t *n); void *proto(EFI_HANDLE h, EFI_GUID g); u64 ticks_ms(void); void klog(const char *f, ...), redraw(void);
X
sed 's/^#include "rgb_part.h"/&\n#undef printf/' tests/host/rgb_test.c > $B/t.c; gcc -w -g -O1 -I$B $B/t.c -o $B/t 2>&1 | grep error | head -6; timeout 20 $B/t
