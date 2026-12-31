#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <signal.h>
#include <execinfo.h>
typedef struct { uint32_t size; void *top; uint8_t stack[16384 * 4 - 16] __attribute__((aligned(16))); } St;
uint8_t rm_init_rm(St *); void rm_shutdown_rm(St *); uint8_t nvKmsModuleLoad(void); void nvKmsModuleUnload(void); extern int said;
static void bad(int s) { void *b[20]; int n = backtrace(b, 20); printf("CRASHED, signal %d\n", s); fflush(stdout); backtrace_symbols_fd(b, n, 1); _exit(1); }
int main(void) { St *s; int r; setvbuf(stdout, 0, _IOLBF, 0); signal(SIGSEGV, bad); signal(SIGILL, bad); signal(SIGABRT, bad); alarm(40); posix_memalign((void **)&s, 4096, sizeof *s); s->size = sizeof s->stack; s->top = s->stack + sizeof s->stack;
    printf("starting the driver's core\n"); r = rm_init_rm(s); printf("rm_init_rm: %s\n", r ? "RIGHT" : "refused"); if (!r) return 1;
    printf("starting the display part\n"); r = nvKmsModuleLoad(); printf("nvKmsModuleLoad: %s\n", r ? "RIGHT" : "refused"); if (r) nvKmsModuleUnload(); rm_shutdown_rm(s); printf("both ended, %d functions were asked for that are not there yet\n", said); return 0; }
