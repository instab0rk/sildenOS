/* Just enough "Windows" for TinyCC's in-memory linker; backed by UEFI pages (lib/shim.c). */
#ifndef SILDEN_WINDOWS_H
#define SILDEN_WINDOWS_H
#include "libc.h"
typedef unsigned int DWORD; typedef unsigned short WORD; typedef unsigned char BYTE; typedef void *HMODULE;
typedef struct { DWORD a, b, c; } RUNTIME_FUNCTION;
#define MAX_PATH 260
#define MEM_RESERVE 0
#define MEM_COMMIT 0
#define MEM_RELEASE 0
#define PAGE_EXECUTE_READ 1
#define PAGE_READONLY 2
#define PAGE_READWRITE 3
#define PAGE_EXECUTE_READWRITE 4
void *VirtualAlloc(void *a, size_t n, int t, int p);
int VirtualFree(void *p, size_t n, int t);
int VirtualProtect(void *p, size_t n, int m, DWORD *old);
#define FreeLibrary(h) ((void)0)
#define LoadLibraryA(n) ((void *)0)
#define GetProcAddress(h, n) ((void *)0)
#define RtlAddFunctionTable(a, b, c) ((void)0)
#define RtlDeleteFunctionTable(a) ((void)0)
#define GetSystemDirectoryA(b, n) ((b)[0] = 0)
#define chmod(a, b) 0
#define system(a) (-1)
#define environ ((char **)0)
#define freopen(a, b, c) (c)
char *getcwd(char *b, int n);
char *_fullpath(char *o, const char *p, size_t n);
#define _snprintf snprintf_
#define _vsnprintf vsnprintf_
int snprintf_(char *b, size_t n, const char *f, ...);
int vsnprintf_(char *b, size_t n, const char *f, va_list ap);
#define _strtoi64 strtoll
#define _strtoui64 strtoull
#endif
