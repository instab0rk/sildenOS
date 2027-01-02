/* Going from a terminal with a program to one with a prompt and back (src/kernel/term.c, read_line), without sildenOS: it must go on in the prompt that is there.  tests/host/term_test.sh */
#include "kernel.h"
#include <stdarg.h>
int vsnprintf(char *, size_t, const char *, va_list); int putchar(int); void exit(int); int puts(const char *);
Sys sys; char user_name[40] = "test"; static u64 clock_; static int step, bad, total;
static char keys[200]; static int nk, pk;
u64 ticks_ms(void) { return clock_ += 50; } u64 ticks_us(void) { return ticks_ms() * 1000; }
static int said_[2];
int t_printf(const char *f, ...) { char b[3000]; va_list a; int n; va_start(a, f); n = vsnprintf(b, sizeof b, f, a); va_end(a); if (strstr(b, "test@")) said_[term_current()]++; con_write(b, n); return n; }
/* the tests' keys: > the other terminal, w a new terminal, e the program of terminal 0 ends, n Enter, all else is typed */
Key getkey(int w) { Key k; memset(&k, 0, sizeof k); if (pk >= nk) k.ch = '\n'; else k.ch = keys[pk++]; if (k.ch == 'n') k.ch = '\n'; if (k.ch == '.') k.ch = 0;      /* .: no key came */
    if (k.ch == '>') k.key = K_TILE, k.ch = 0; if (k.ch == 'w') k.key = K_F12, k.ch = 0; if (k.ch == 'e') k.key = K_DRAG, k.ch = 0; return k; }
int handle_global_key(Key k) { int c = term_current(); if (k.key == K_TILE) { term_focus(!c); return 1; } if (k.key == K_F12) { term_new(); return 1; } if (k.key == K_DRAG) { term_into(0); term_done(); term_back(); return 1; } return 0; }
Rect rect(int x, int y, int w, int h) { Rect r; r.x = x; r.y = y; r.w = w; r.h = h; return r; }
int tiles_pending(void) { return -1; } void *page_alloc(size_t n) { return calloc(1, n); } void page_free(void *p, size_t n) { free(p); }
int utf8_next(const char **s) { return (u8)*(*s)++; }
static void is(const char *what, int got, int want) { char b[300]; total++; if (got != want) bad++; snprintf(b, sizeof b, "  %s  %s: %d, wanted %d", got == want ? "ok  " : "FAIL", what, got, want); puts(b); }
static int due; int claude_due(void) { return due && !--due; } int claude_wait(int w) { return w; }      /* claude boot on: it is time after so many times without a key */
/* one line is read with these keys; terminal 0 has a program */
static char *run(const char *k) { strcpy(keys, k); nk = strlen(k); pk = 0; said_[0] = said_[1] = 0; return read_line(0); }
int main(void) {
    char *o; sys.view = rect(0, 0, 100, 30); sys.lines = 3; term_init(); run("wn"); if (term_count() != 2) { puts("  FAIL no second terminal"); return 1; }      /* terminal 1 has the keys */
    term_into(0); term_keep(5); term_back();
    o = run("abn"); is("a line: one prompt", said_[1], 1); is("  and it is what was typed", !strcmp(o, "ab"), 1);
    o = run("ab>>>>>>cdn"); is("to the program and back three times: one prompt", said_[1], 1); is("  nothing in the program's terminal", said_[0], 0); is("  what was typed half is still there", !strcmp(o, "abcd"), 1);
    o = run(">>n"); is("nothing typed: one prompt", said_[1], 1);
    o = run(">e>>xn"); is("the program ended: its terminal has a prompt", said_[0], 1); is("  and the other one still only one", said_[1], 1);
    o = run(">>>>yn"); is("two prompts: none is new", said_[0] + said_[1], 1);
    due = 2; o = run("....n"); is("Claude Code opens with the PC: its command without Enter", !strcmp(o, "claude boot now"), 1); is("  one prompt", said_[0] + said_[1], 1);
    o = run("..cdn"); is("  and the next line is an ordinary one", !strcmp(o, "cd"), 1);
    due = 1; o = run("ab...n"); is("  something is typed already: not into that", !strcmp(o, "ab"), 1); due = 0;
    { char b[60]; snprintf(b, sizeof b, "%d of %d right", total - bad, total); puts(b); } return bad != 0;
}
