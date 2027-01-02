/* CPU: memory pages, time, serial log, crash recovery and Ctrl+C. */
#include "kernel.h"
#include "fiber.h"

EFI_HANDLE IH; EFI_ST *ST; EFI_BS *BS;
static u64 tsc_per_ms = 1, tsc0, pages_used;
extern u64 heap_used;

void *proto(EFI_HANDLE h, EFI_GUID g) { void *p = 0; if (!h || EFI_ERR(BS->HandleProtocol(h, &g, &p))) return 0; return p; }
void *locate(EFI_GUID g) { void *p = 0; if (EFI_ERR(BS->LocateProtocol(&g, 0, &p))) return 0; return p; }

/* ---- assembly: port I/O, cpuid, tsc, interrupt table ---- */
void outb_(int port, int v); int inb_(int port);
void cpuid_(u32 leaf, u32 *out); u64 rdtsc_(void); u64 tsc_here(void); u64 rdmsr_(u32 m); int thread_id(void);
void sidt_(void *p); void lidt_(void *p);
void on_stack(void *top, void (*fn)(void));
asm(".text\n"
".globl outb_\noutb_:\n mov %edx,%eax\n mov %ecx,%edx\n outb %al,%dx\n ret\n"
".globl inb_\ninb_:\n mov %ecx,%edx\n xor %eax,%eax\n inb %dx,%al\n ret\n"
".globl cpuid_\ncpuid_:\n push %rbx\n mov %rdx,%r8\n mov %ecx,%eax\n xor %ecx,%ecx\n cpuid\n mov %eax,(%r8)\n mov %ebx,4(%r8)\n mov %ecx,8(%r8)\n mov %edx,12(%r8)\n pop %rbx\n ret\n"
".globl tsc_here\ntsc_here:\n .byte 0x0f,0xae,0xe8\n rdtsc\n shl $32,%rdx\n or %rdx,%rax\n ret\n"
".globl sidt_\nsidt_:\n sidt (%rcx)\n ret\n"
".globl lidt_\nlidt_:\n lidt (%rcx)\n ret\n"
".globl on_stack\non_stack:\n push %rbp\n mov %rsp,%rbp\n mov %rcx,%rsp\n sub $32,%rsp\n call *%rdx\n mov %rbp,%rsp\n pop %rbp\n ret\n"
);

/* ---- CPU exceptions: a crash in live code returns to the terminal instead of freezing ---- */
#define ISR(n) asm(".text\nisr" #n ":\n pushq $0\n pushq $" #n "\n jmp isr_all\n");
#define ISRE(n) asm(".text\nisr" #n ":\n pushq $" #n "\n jmp isr_all\n");
ISR(0) ISR(4) ISR(5) ISR(6) ISR(7) ISRE(8) ISRE(10) ISRE(11) ISRE(12) ISRE(13) ISRE(14) ISR(16) ISRE(17) ISR(19)
asm(".text\n.globl isr_all\nisr_all:\n"
" push %rax\n push %rcx\n push %rdx\n push %rbx\n push %rbp\n push %rsi\n push %rdi\n push %r8\n push %r9\n push %r10\n push %r11\n push %r12\n push %r13\n push %r14\n push %r15\n"
" cld\n mov %rsp,%rcx\n mov %rsp,%rbx\n and $-16,%rsp\n sub $32,%rsp\n call on_exception\n mov %rbx,%rsp\n"
" pop %r15\n pop %r14\n pop %r13\n pop %r12\n pop %r11\n pop %r10\n pop %r9\n pop %r8\n pop %rdi\n pop %rsi\n pop %rbp\n pop %rbx\n pop %rdx\n pop %rcx\n pop %rax\n"
" add $16,%rsp\n iretq\n"
".globl isr_table\nisr_table:\n lea isr0(%rip),%rax\n mov %rax,(%rcx)\n lea isr4(%rip),%rax\n mov %rax,32(%rcx)\n lea isr5(%rip),%rax\n mov %rax,40(%rcx)\n"
" lea isr6(%rip),%rax\n mov %rax,48(%rcx)\n lea isr7(%rip),%rax\n mov %rax,56(%rcx)\n lea isr8(%rip),%rax\n mov %rax,64(%rcx)\n lea isr10(%rip),%rax\n mov %rax,80(%rcx)\n"
" lea isr11(%rip),%rax\n mov %rax,88(%rcx)\n lea isr12(%rip),%rax\n mov %rax,96(%rcx)\n lea isr13(%rip),%rax\n mov %rax,104(%rcx)\n lea isr14(%rip),%rax\n mov %rax,112(%rcx)\n"
" lea isr16(%rip),%rax\n mov %rax,128(%rcx)\n lea isr17(%rip),%rax\n mov %rax,136(%rcx)\n lea isr19(%rip),%rax\n mov %rax,152(%rcx)\n ret\n"
);
void isr_table(u64 *t);
typedef struct { u64 r15, r14, r13, r12, r11, r10, r9, r8, rdi, rsi, rbp, rbx, rdx, rcx, rax, vec, err, rip, cs, rflags, rsp, ss; } Frame;

static jmp_buf guard_jb; int guard_depth, guard_quiet;          /* guard_quiet: crashes are expected, and only logged */
static int guard_on, nobreak_;
int last_was_break;
int *nobreak = &nobreak_;
static u64 land_rsp, last_vec, last_rip, last_addr;
volatile int brk_flag; static volatile u64 brk_time;
u64 cr2_(void);
asm(".text\n.globl cr2_\ncr2_:\n mov %cr2,%rax\n ret\n");

static int land_code = 1;
static void crash_land(void) { int c = land_code; land_code = 1; BS->RaiseTPL(31); BS->RestoreTPL(4); longjmp(guard_jb, c); }

/* Stopping a program that never calls the system. Every hardware interrupt passes through wrap_all, which
 * lets the firmware handle it completely and then, on the way back, may send live code to crash_land.
 * (Jumping out of the firmware's own timer handler would leave its event system stuck.) */
volatile int kill_req, kill_force; static u64 region[64][2];
void wrap_all(void);
void irq_watch(u64 handler, u64 rip, u64 rsp);                  /* blackbox.c */
asm(".text\n.globl wrap_all\nwrap_all:\n"                      /* rax = firmware handler, saved rax on top of the stack */
" push %rax\n push %rcx\n push %rdx\n push %r8\n push %r9\n push %r10\n push %r11\n push %rbx\n mov %rax,%rcx\n mov 72(%rsp),%rdx\n mov 96(%rsp),%r8\n"
" mov %rsp,%rbx\n and $-16,%rsp\n sub $544,%rsp\n fxsave 32(%rsp)\n cld\n call irq_watch\n fxrstor 32(%rsp)\n mov %rbx,%rsp\n"
" pop %rbx\n pop %r11\n pop %r10\n pop %r9\n pop %r8\n pop %rdx\n pop %rcx\n pop %rax\n"
" lea -40(%rsp),%rsp\n push %rbx\n lea wrap_ret(%rip),%rbx\n mov %rbx,8(%rsp)\n mov %cs,%ebx\n mov %rbx,16(%rsp)\n"
" pushfq\n pop %rbx\n mov %rbx,24(%rsp)\n lea 48(%rsp),%rbx\n mov %rbx,32(%rsp)\n mov %ss,%ebx\n mov %rbx,40(%rsp)\n pop %rbx\n jmp *%rax\n"
"wrap_ret:\n mov kill_req(%rip),%eax\n test %eax,%eax\n je 1f\n"
" push %rcx\n push %rdx\n push %r8\n push %r9\n push %r10\n push %r11\n lea 56(%rsp),%rcx\n push %rbx\n mov %rsp,%rbx\n and $-16,%rsp\n sub $32,%rsp\n cld\n call kill_check\n mov %rbx,%rsp\n pop %rbx\n"
" pop %r11\n pop %r10\n pop %r9\n pop %r8\n pop %rdx\n pop %rcx\n"
"1:\n pop %rax\n iretq\n");
void kill_check(u64 *f) {                                       /* f: rip, cs, rflags, rsp, ss */
    int i;
    if (kill_force) { kill_force = kill_req = 0; brk_flag = 0; land_code = 4; f[0] = (u64)crash_land; f[3] = land_rsp; return; }      /* firmware code that does not end (touchpad.c) */
    for (i = 0; i < 64; i++) if (f[0] >= region[i][0] && f[0] < region[i][1]) { kill_req = 0; brk_flag = 0; land_code = 2; f[0] = (u64)crash_land; f[3] = land_rsp; return; }
}

const char *exc_name(int v) {
    switch (v) { case 0: return "division by zero"; case 6: return "invalid instruction"; case 8: return "double fault"; case 12: return "stack fault";
                 case 13: return "general protection fault (bad pointer?)"; case 14: return "page fault (bad pointer?)"; }
    return "CPU exception";
}
static int in_panic; static void log_save(int end); static char crash_at[60], crash_from[800]; static int crash_wild;
/* Where it was and who called, by name. Wild: the processor ran where no program is. Low memory is mostly zeros, which are instructions that change memory: something may be damaged */
static void crash_who(Frame *f) {
    const char *p; int i, known = code_name(f->rip, crash_at, sizeof crash_at); blackbox_begin(); blackbox_where(f->rip, f->rsp); p = strstr(blackbox_text(), "from"); snprintf(crash_from, sizeof crash_from, "%s", p ? p : "");
    for (i = 0; i < 64; i++) if (f->rip >= region[i][0] && f->rip < region[i][1]) known = 1; crash_wild = !known; klog("crash at %s\n", crash_at); klog("%s", crash_from);
}
/* A place in the picture that cannot be written to is no reason to stop the PC. If it is there when one looks again, the processor tries once more; else the rest of that row is left out.
 * What the log keeps is meant to show why (it happened once, on a monitor that sildenOS had just lit) */
void copy8_at(void); void copy8_out(void); void turn4_at(void); void turn4_out(void); extern u64 fb_row; int page_walk(u64 a, u64 *e); void fb_say(u64 a, char *o, int n); int fb_faults;
static int draw_fault(Frame *f) {
    static u64 last; u64 a, e[5]; int there, t = f->rip == (u64)turn4_at; char b[200]; if (f->vec != 14 || !(f->err & 2) || !fb_row || (f->rip != (u64)copy8_at && !t)) return 0;
    a = cr2_(); memset(e, 0, sizeof e); there = page_walk(a, e) && !(f->err & 1) && a != last;
    if (fb_faults++ < 12) { fb_say(a, b, sizeof b); klog("drawing: nothing at %llx, error %llx, row %llx, %llx left; %s; pages %llx %llx %llx %llx: %s\n", a, f->err, fb_row, t ? f->r8 : f->rcx, b, e[3], e[2], e[1], e[0], there ? "once more" : "left out"); }
    last = a; if (!there) f->rip = t ? (u64)turn4_out : (u64)copy8_out; return 1;
}
int gpu_on(void), gpu_dirty(void); void gpu_tick(void), gpu_alive(void);      /* gpu.c */
void on_exception(Frame *f) {
    if (smp_exception(f->vec, &f->rip, &f->rsp)) return;          /* on a helper thread */
    if (draw_fault(f)) return;
    last_vec = f->vec; last_rip = f->rip; last_addr = f->vec == 14 ? cr2_() : 0;
    klog("EXCEPTION %d err=%llx rip=%llx rsp=%llx addr=%llx guard=%d fib_run=%llx\n", (int)f->vec, f->err, f->rip, f->rsp, last_addr, guard_on, (u64)fib_run);
    if (in_panic) { if (in_panic++ == 1) reboot(0); ST->RT->ResetSystem(gpu_dirty() ? 2 : 0, 0, 0, 0); }      /* while the panic was shown or saved */
    crash_who(f);
    if (guard_on) { f->rip = (u64)crash_land; f->rsp = land_rsp; return; }
    screen_hold = 0; in_panic = 1; { void pass_cut(void); pass_cut(); }
    /* nothing to return to: show it, then reset so the boot manager can count the failure */
    { Rect r = rect(0, 0, sys.cols, sys.rows); int screens_panic(void); void raw_text(int row, const char *s);
      BS->RaiseTPL(31); BS->RestoreTPL(4);
      if (screens_panic()) { char t[100]; snprintf(t, sizeof t, "KERNEL PANIC: %s, address %llx, rip %llx", exc_name((int)f->vec), last_addr, f->rip); raw_text(1, t); raw_text(2, crash_at); raw_text(4, "The graphics card was cut off. The PC is switched off in 20 seconds: leave it off for 30. log crash shows this again."); goto shown; }
      fill(r, ' ', C_TEXT, C_BACK); box(r, C_BAD, C_BACK, "KERNEL PANIC");
      text(4, 3, C_BAD, C_BACK, "%s", exc_name((int)f->vec));
      text(4, 5, C_TEXT, C_BACK, "vector %d   error %llx   address %llx   rip %llx   kernel base %llx", (int)f->vec, f->err, last_addr, f->rip, (u64)((EFI_LOADED *)proto(IH, (EFI_GUID)G_LOADED))->Base);
      text(4, 7, C_SUB, C_BACK, gpu_dirty() ? "The graphics card is cut off. The PC is switched off in 20 seconds: leave it off for 30. If this" : "Restarting in 20 seconds. If this snapshot was never confirmed as working,");
      text(4, 8, C_SUB, C_BACK, "the boot manager goes back to the previous one by itself. After that \"log crash\" shows this again.");
      text(4, 10, C_TEXT, C_BACK, "at    %s", crash_at); { char *p = crash_from, *e; int y = 11; while (*p && y < sys.rows - 2) { for (e = p; *e && *e != '\n'; e++); { char x = *e; *e = 0; text(4, y++, C_TEXT, C_BACK, "%s", p); *e = x; } p = *e ? e + 1 : e; } }
      flush(); shown:; }
    klog("KERNEL PANIC: %s\n", exc_name((int)f->vec)); log_save(0); BS->Stall(20000000); reboot(0);
}

int guarded(int (*fn)(void *), void *arg, const char *what) {
    if (thread_id()) return smp_guarded(fn, arg, what);
    { jmp_buf save; u64 srsp = land_rsp; int son = guard_on, snb = nobreak_, r, r2;
    memcpy(save, guard_jb, sizeof save);
    guard_depth++; r = r2 = setjmp(guard_jb); kill_req = 0;
    if (!r) {
        land_rsp = (guard_jb->r[8] - 8192 & ~(u64)15) - 8;
        if (!son) brk_flag = 0;
        guard_on = 1;
        r = fn(arg);
    } else {
        smp_unwind(guard_depth);
        if (r == 2) printf("\n" T_GW "^C  %s stopped" T_TEXT "\n", what);
        else if (r == 4) klog("%s stopped: it did not end\n", what);
        else if (r == 3) printf(T_GW "%s stopped, because a part of it on another processor thread did" T_TEXT "\n", what);
        else if (guard_quiet) klog("%s stopped: %s\n", what, exc_name((int)last_vec));
        else {
            printf("\n" T_BAD "CRASH in %s: %s" T_TEXT "\n", what, exc_name((int)last_vec));
            printf(T_SUB "  at %p%s", (void *)last_rip, last_vec == 14 ? "" : "\n" T_TEXT);
            if (last_vec == 14) printf(", tried to use address %p\n" T_TEXT, (void *)last_addr);
            if (crash_from[0]) printf(T_SUB "  %s" T_TEXT, crash_from);
            if (crash_wild) printf(T_GW "  It ran where no program is, so something in memory may be damaged now. Save your work and restart the PC." T_TEXT "\n");
        }
        r = -1000; brk_flag = 0; last_was_break = r2 == 2; if (r2 == 2) flush_keys();
    }
    kill_req = 0; memcpy(guard_jb, save, sizeof save); land_rsp = srsp; guard_on = son; nobreak_ = snb; guard_depth--;
    return r; }
}
void stop_program(void) { if (guard_on) longjmp(guard_jb, 3); }

/* ---- Ctrl+C ---- */
static EFI_STATUS on_ctrl_c(EFI_KEYEX *k) { if (!brk_flag) brk_time = rdtsc_(); brk_flag = 1; return 0; }
int interrupted(void) { return brk_flag; }
void key_break(void) { on_ctrl_c(0); }                     /* Ctrl+C from the built-in keyboard (kbd.c) */
int fib_on(void);
void audio_wait(void), bt_feed(void); void check_break(void) { gpu_alive(); audio_wait(); bt_feed(); if (brk_flag && guard_on && !nobreak_ && !fib_on()) { brk_flag = 0; longjmp(guard_jb, 2); } }
/* A program stuck in a loop never looks at the flag. After a second it is pulled out by force. */
static void on_timer(EFI_EVENT e, void *c) {
    if (brk_flag && guard_on && !nobreak_ && rdtsc_() - brk_time > tsc_per_ms * 1000) kill_req = 1;
    thermal_watch(); smp_pages();
}

/* ---- time ---- */
/* CPU load: time spent waiting (for keys, timers or sleep) counts as idle, everything else as busy */
static u64 idle_sum, win_t, win_idle; static u8 hist[120]; static int load;
void cpu_idle(u64 t) { idle_sum += t; }
static void cpu_sample(void) {
    u64 t = rdtsc_(), d = t - win_t;
    if (d < tsc_per_ms * 500) return;
    load = 100 - (int)((idle_sum - win_idle) * 100 / d); if (load < 0) load = 0; if (load > 100) load = 100;
    memmove(hist, hist + 1, sizeof hist - 1); hist[sizeof hist - 1] = (u8)load; win_t = t; win_idle = idle_sum; smp_sample(d, load); wren_sample(d);
}
u64 idle_cycles(void) { return idle_sum; } u64 main_busy_ms(void) { u64 t = rdtsc_() - tsc0; return t > idle_sum ? (t - idle_sum) / tsc_per_ms : 0; }
int cpu_usage(void) { cpu_sample(); return load; }
int cpu_history(u8 *o, int n) { cpu_sample(); if (n > (int)sizeof hist) n = sizeof hist; memcpy(o, hist + sizeof hist - n, n); return n; }
u64 ticks_us(void) { u64 d = rdtsc_() - tsc0; return d / tsc_per_ms * 1000 + d % tsc_per_ms * 1000 / tsc_per_ms; }
u64 ticks_ms(void) { return (rdtsc_() - tsc0) / tsc_per_ms; }
u64 tsc_ms(void) { return tsc_per_ms; }

#define PTE_ADDR 0x000FFFFFFFFFF000ULL
u64 cr3_(void); u64 cr4_(void);                              /* wc.c */
void udelay(u64 us); int tick_fine(int on);
/* The main core has nothing to do for so long. From a millisecond on it really sleeps, as when it waits for a key; Stall() counts at full speed, so that is for less */
void drowse(int us) {
    static EFI_EVENT e; u64 a = rdtsc_(), tpl, i; if (thread_id()) { udelay(us); return; }
    if (us >= 1000 && !sys.safemode && !sys.installer && tick_fine(1) && (e || !EFI_ERR(BS->CreateEvent(0x80000000, 0, 0, 0, &e)))) { tpl = BS->RaiseTPL(31); BS->RestoreTPL(tpl); if (tpl == 4 && !EFI_ERR(BS->SetTimer(e, 2, (u64)us * 10)) && !EFI_ERR(BS->WaitForEvent(1, &e, &i))) { cpu_idle(rdtsc_() - a); return; } }
    BS->Stall(us); cpu_idle(rdtsc_() - a);
}
void sleep_ms(int ms) {
    u64 end = ticks_ms() + ms;
    if (thread_id()) { udelay((u64)ms * 1000); return; }
    for (;;) { u64 t = ticks_ms(); check_break(); smp_serve(); if (t >= end) return; drowse((int)(end - t > (smp_active() ? 1 : 10) ? (smp_active() ? 1 : 10) : end - t) * 1000); }
}
void pause_(void);
void cpuid_(u32 leaf, u32 *out);
/* on any thread; BS->Stall is only for the main core. In an emulator each pause goes through a lock that the clock of the main core needs too: two cores that wait like this for long, as nv.c's do, would hold it up for seconds */
void udelay(u64 us) { static volatile int guest; u64 e = rdtsc_() + us * tsc_per_ms / 1000; int i; if (!guest) { u32 c[4]; cpuid_(1, c); guest = c[2] >> 31 ? 2 : 1; } while (rdtsc_() < e) { pause_(); if (guest == 2) for (i = 0; i < 2000 && rdtsc_() < e; i++); } }
Clock now(void) { EFI_TIME t; Clock c; memset(&t, 0, sizeof t); ST->RT->GetTime(&t, 0); c.year = t.Year; c.month = t.Month; c.day = t.Day; c.hour = t.Hour; c.min = t.Minute; c.sec = t.Second; return c; }

/* ---- the firmware's clock tick ----
 * Waiting for an event lasts until the next tick, and that can be 10 ms or more away: too coarse for a pointer that
 * should follow the finger. While it moves (or helpers work) the tick is set to 1 ms. If the firmware does not go
 * along with that, tick_fine() says so and getkey() waits by itself. */
static struct { void *Reg; EFI_STATUS (*Set)(void *, u64); EFI_STATUS (*Get)(void *, u64 *); } *tk; static u64 tk_old; static int tk_state, tk_on;   /* tk_state 1 works, 2 not */
static int tk_alive(void) {                                     /* does a 4 ms timer go off in time? */
    EFI_EVENT e; u64 a = rdtsc_(); int ok = 0; if (EFI_ERR(BS->CreateEvent(0x80000000, 0, 0, 0, &e))) return 0;
    BS->SetTimer(e, 2, 40000); while (!ok && rdtsc_() - a < tsc_per_ms * 9) { ok = !EFI_ERR(BS->CheckEvent(e)); pause_(); }
    BS->CloseEvent(e); return ok;
}
int tick_fine(int on) {                                         /* 1: a wait is as short as asked for */
    if (!tk_state) {
        EFI_GUID g = {0x26baccb3,0x6f42,0x11d4,{0xbc,0xe7,0x00,0x80,0xc7,0x3c,0x88,0x81}}; if (!on) return 0;
        tk_state = 2; if (!(tk = locate(g)) || EFI_ERR(tk->Get(tk, &tk_old)) || !tk_old) { klog("tick: cannot be changed\n"); return 0; }
        if (tk_old > 10000 && EFI_ERR(tk->Set(tk, 10000))) { klog("tick: %d us, refused to change\n", (int)(tk_old / 10)); return 0; }
        tk_on = 1; { int i, n = 0; for (i = 0; i < 5; i++) n += tk_alive(); tk_state = n >= 3 ? 1 : 2; }
        if (tk_state == 2) { tk->Set(tk, tk_old); tk_on = 0; }
        klog("tick: was %d us, 1 ms %s\n", (int)(tk_old / 10), tk_state == 1 ? "works" : "does not work");
    }
    if (tk_state == 1 && on != tk_on && tk_old > 10000) { tk->Set(tk, on ? 10000 : tk_old); tk_on = on; }
    return tk_state == 1;
}
/* is this address in the page tables? */
int mapped(u64 a) { u64 *t = (u64 *)(cr3_() & PTE_ADDR); int l = cr4_() >> 12 & 1 ? 5 : 4; i64 top = (i64)a >> (11 + 9 * l); if (top && top != -1) return 0; for (; l >= 1; l--) { u64 e = t[a >> (12 + 9 * (l - 1)) & 511]; if (!(e & 1)) return 0; if (l == 1 || e & 0x80) return 1; t = (u64 *)(e & PTE_ADDR); } return 1; }

/* ---- pages ---- */
int vm_spare_free(void); u64 vm_spare(void);                    /* vm.c: memory of a Linux that has ended */
void *page_alloc(size_t n) { if (thread_id()) return smp_page(0, n); { u64 a = 0, p = (n + 4095) / 4096; while (EFI_ERR(BS->AllocatePages(0, 2, p, &a))) { a = 0; if (!vm_spare_free()) return 0; } pages_used += p; return (void *)a; } }
void *page_try(size_t n) { u64 a = 0, p = (n + 4095) / 4096; if (thread_id() || EFI_ERR(BS->AllocatePages(0, 2, p, &a))) return 0; pages_used += p; return (void *)a; }      /* the same, but nothing else is given up for it */
void page_free(void *p, size_t n) { int i; if (thread_id()) { smp_page(p, n); return; } for (i = 0; i < 64; i++) if (region[i][0] == (u64)p) smp_forget(region[i][0], region[i][1] - region[i][0]), region[i][0] = region[i][1] = 0; n = (n + 4095) / 4096; pages_used -= n; BS->FreePages((u64)p, n); }
static void *code_at(size_t n, int how, u64 a) {
    u64 p = n ? (n + 4095) / 4096 : 1; struct { void *Get, *Set; EFI_STATUS (*Clear)(void *, u64, u64, u64); } *ma;
    if (EFI_ERR(BS->AllocatePages(how, 1, p, &a))) return 0;
    pages_used += p;
    { int i; for (i = 0; i < 64; i++) if (!region[i][0]) { region[i][0] = a; region[i][1] = a + p * 4096; break; } }
    /* newer firmware marks fresh memory non-executable; ask for permission where that exists */
    if ((ma = locate((EFI_GUID)G_MEMATTR))) ma->Clear(ma, a, p * 4096, 0x4000 | 0x20000);
    return (void *)a;
}
void *code_alloc(size_t n) { return code_at(n, 0, 0); } void *code_low(size_t n) { return code_at(n, 1, 0x7fffffff); }      /* low: below 2 GB */
u64 mem_used(void) { u64 pg_spare(void); return pages_used * 4096 - vm_spare() - pg_spare(); }
/* what the firmware could still give. It uses some itself, which nobody counts; so main looks at its list now and then, and in between only what we took ourselves is subtracted */
static volatile u64 fw_own;
u64 mem_left(void) { u64 u = pages_used * 4096 - vm_spare() + fw_own; return u < sys.mem_total ? sys.mem_total - u : 0; }
void mem_look(void) { static u8 *m; static u64 cap; u64 n = cap, key, ds, i, t = 0; u32 v; if (EFI_ERR(BS->GetMemoryMap(&n, m, &key, &ds, &v))) { u64 k = n + 16384; u8 *q = malloc(k); if (!q) return; free(m); m = q; n = cap = k; if (EFI_ERR(BS->GetMemoryMap(&n, m, &key, &ds, &v))) return; } for (i = 0; i < n; i += ds) if (*(u32 *)(m + i) == 7) t += *(u64 *)(m + i + 24) * 4096; t += pages_used * 4096; fw_own = t < sys.mem_total ? sys.mem_total - t : 0; }
static u64 total_memory(void) {
    u64 n = 0, key, ds, t = 0, i; u32 v; u8 *m;
    BS->GetMemoryMap(&n, 0, &key, &ds, &v); n += 4096; m = malloc(n);
    if (EFI_ERR(BS->GetMemoryMap(&n, m, &key, &ds, &v))) return 0;
    for (i = 0; i < n; i += ds) { u32 ty = *(u32 *)(m + i); if ((ty >= 1 && ty <= 7) || ty == 9) t += *(u64 *)(m + i + 24) * 4096; }
    free(m); return t;
}

/* What happened since the start, also what Linux says: the last 256 KB are kept, and 32 KB of them on the disk: while the PC starts they are saved again and again, so that after a
 * freeze the next start still has them ("log last"). That goes straight to the place of /system/start.log on the disk (fatmap.c): through the firmware's file
 * system it is a dozen waits for the disk each time, and the whole PC waits too. The file has two halves; every start takes the one that is older. */
int xchg_(volatile int *p, int v); void pause_(void); enum { LOGN = 32768, LOGM = 1 << 18 }; static char logs[LOGM]; static u32 logn; static volatile int log_l; static u64 log_at; static u32 log_was;
static void log_add(const char *s) { static int bol = 1; char t[24]; const char *q; int tries = 0; while (xchg_(&log_l, 1)) { if (++tries > 20000) return; pause_(); } for (; *s; s++) { if (bol) { u64 m = ticks_ms(); sprintf(t, "%4d.%d ", (int)(m / 1000), (int)(m / 100 % 10)); for (q = t; *q; q++) logs[logn++ % LOGM] = *q; } bol = *s == '\n'; logs[logn++ % LOGM] = *s; } log_l = 0; }
static char *log_text(size_t *n) { u32 e = logn, b = e > LOGM - 1024 ? e - (LOGM - 1024) : 0, i; char *o = malloc(e - b + 1); if (!o) return 0; for (i = b; i < e; i++) o[i - b] = logs[i % LOGM]; o[e - b] = 0; *n = e - b; return o; }
/* for testlink.c: what came after the place from, up to the place that is returned; start: where it really begins, when a part is gone already */
u32 log_from(u32 from, char **o, u32 *start) { u32 e = logn, b = e > LOGN - 1024 ? e - (LOGN - 1024) : 0, i; if (from > b && from <= e) b = from; *start = b; if ((*o = malloc(e - b + 1))) for (i = b; i < e; i++) (*o)[i - b] = logs[i % LOGM]; return e; }
int fat_map(int m, const char *path); int fat_write(int m, u64 p, void *from, u64 n); static const char LOGF[] = "/system/start.log"; extern char file_locked[2][64]; static u8 *logb; static int half; static u32 log_no; u32 fat_sum(int m); static u32 log_sum; static const char CRASHF[] = "/system/crash.log"; static int crashed;
static u32 log_mark(const char *b) { return !strncmp(b, "start ", 6) ? (u32)strtoul(b + 6, 0, 10) : 0; }
static char *old_[2];                                          /* the start before this one, and the last that did not end properly: for programs for Linux, which run on other cores and cannot ask the firmware's disk */
/* /proc/sildenos/log, last and crash (lx.c) */
char *log_copy(const char *w) { size_t n; char *t; if (!strcmp(w, "log")) t = log_text(&n); else { char *o = old_[*w == 'c']; t = strdup(o ? o : ""); } return t; }
void log_begin(void) {
    size_t n = 0; char *t; u32 a, b; if (sys.readonly || sys.installer) return; t = read_file(LOGF, &n);
    if (!t || n != 2 * LOGN) { free(t); if (!(t = calloc(2, LOGN))) return; write_file(LOGF, t, 2 * LOGN); }
    a = log_mark(t); b = log_mark(t + LOGN); half = a > b; log_no = (half ? a : b) + 1; blackbox_init(); { char *p = t + !half * LOGN; if (log_mark(p) && !p[LOGN - 1] && strchr(p, '\n')) old_[0] = strdup(strchr(p, '\n') + 1); }
    { char *p = t + !half * LOGN, *e; u32 no = half ? a : b; char m[24]; snprintf(m, sizeof m, "start %u saved\n", no); if (no && !strncmp(p, m, strlen(m)) && !p[LOGN - 1] && !strstr(p, "goodbye\n")) { e = strchr(p, '\n') + 1; write_file(CRASHF, e, strlen(e)); crashed = 1; } }
    free(t); old_[1] = read_file(CRASHF, 0); if (fat_map(3, LOGF) && (logb = page_alloc(LOGN))) log_sum = fat_sum(3), log_at = 1, strcpy(file_locked[1], LOGF); else klog("log: not saved\n");
}
/* fat_sum: when memory is damaged, the place on the disk may be too; then nothing is written. No malloc: this also runs in a panic. end: the PC goes off or starts again as it should */
static void log_save(int end) {
    static char s[LOGN]; u32 e, i; size_t n = 0; int h; if (!log_at || !logb || fat_sum(3) != log_sum) return; if (end) klog("goodbye\n"); log_was = logn; e = logn; for (i = e > LOGN - 1024 ? e - (LOGN - 1024) : 0; i < e; i++) s[n++] = logs[i % LOGM];
    memset(logb, 0, LOGN); h = sprintf((char *)logb, "start %u saved\n", log_no); if (n > (size_t)(LOGN - h - 1)) n = LOGN - h - 1; memcpy(logb + h, s, n); if (!fat_write(3, half * LOGN, logb, LOGN)) log_at = 0, file_locked[1][0] = 0;
}
/* from the main loop: every two seconds in the first three minutes, then every fifteen, and only when there is something new */
int gpu_on(void); void log_tick(void) { u64 t = ticks_ms(); if (!log_at || t < log_at || logn == log_was) return; log_at = t + (gpu_on() ? 1000 : t > 180000 ? 15000 : 2000); log_save(0); }
int log_crashed(void) { return crashed; }                       /* the start before this one did not end with reboot() */
static char *log_last(size_t *n) { char *t = read_file(LOGF, n), *p; if (!t || *n != 2 * LOGN || !log_mark(p = t + (log_no ? !half : log_mark(t + LOGN) > log_mark(t)) * LOGN)) { free(t); return 0; } p = strchr(p, '\n') + 1; *n = strlen(p); memmove(t, p, *n + 1); return t; }
/* a line that an earlier "log" wrote: a time, and another time after it */
static int echo_(const char *p) { int i; for (i = 0; i < 2; i++) { while (*p == ' ') p++; if (!isdigit((u8)*p)) return 0; while (isdigit((u8)*p)) p++; if (*p++ != '.' || !isdigit((u8)*p++) || *p != ' ') return 0; } return 1; }
int c_log(int c, char **v) {
    int crash = c > 1 && !strcmp(v[1], "crash"), last = crash || (c > 1 && !strcmp(v[1], "last")), want = c > (last ? 2 : 1) ? atoi(v[last ? 2 : 1]) : sys.rows - 8, k = 0; size_t n; char *t = crash ? read_file(CRASHF, &n) : last ? log_last(&n) : log_text(&n), *p; const char *find = want ? 0 : c > 1 ? v[c - 1] : 0;
    if (c > 1 && !strcmp(v[1], "help")) { printf("usage: log [lines]        what happened since the start, with seconds\n       log last [lines]   the start before this one (after a freeze: how far it came)\n       log crash [lines]  the last start that did not end properly\n       log [last] <word>  only lines with this word\n"); return 0; }
    if (!t || !n) { printf("There is nothing.\n"); free(t); return 1; } if (find) { char *e; for (p = t; *p; p = e) { char *q, x; for (e = p; *e && *e != '\n'; e++); if (*e) e++; x = *e; *e = 0; q = strstr(p, find); if (q && !echo_(p)) printf("%s", p); *e = x; } free(t); return 0; }
    for (p = t + n; p > t && k <= want; p--) if (p[-1] == '\n' && ++k > want) break; printf("%s\n", p); free(t); return 0;
}
void klog(const char *f, ...) {
    char b[600], *p; va_list ap; int i;
    va_start(ap, f); vsnprintf(b, sizeof b, f, ap); va_end(ap); log_add(b);
    static int com;                                             /* 0 unknown, 1 there is a serial port, 2 none */
    if (!com) { outb_(0x3FF, 0x5A); com = inb_(0x3FF) == 0x5A ? 1 : 2; outb_(0x3FF, 0xA5); if (inb_(0x3FF) != 0xA5) com = 2; }
    if (com == 2) return;
    static volatile int busy; int had = 1; u64 t = tsc_here();      /* one core after the other, or their letters are mixed. But not for ever: whoever has it may have crashed, and a crash is told here too */
    while (xchg_(&busy, 1)) { if (tsc_here() - t > tsc_per_ms * 100) { had = 0; break; } pause_(); }
    for (p = b; *p; p++) { for (i = 0; i < 20000 && !(inb_(0x3FD) & 0x20); i++); if (i == 20000) { com = 2; break; } outb_(0x3F8, (u8)*p); }
    if (had) xchg_(&busy, 0);
}

void touchpad_bye(void); void fold_bye(void);
void web_goodbye(void); void monitor_bye(void);
/* A restart that takes the power away for some seconds, where the PC can do that (0x0E; the guard in nv.c does the same). The disks write down what they still have in their memory first. When nothing happens, the usual way follows */
void disks_flush(void); int nv_used(void); static void power_cycle(void) { klog("restart: with the power off in between, for the graphics card\n"); disks_flush(); BS->Stall(500000); outb_(0xCF9, 0x0A); BS->Stall(1000); outb_(0xCF9, 0x0E); BS->Stall(3000000); }
void wifi_note(void), drives_end(void), home_sync(void); void reboot(int type) {
    extern int locked; int cold = 0; if (!in_panic && !locked) { set_status(C_TEXT, type ? "The PC is switched off: programs end, and the graphics card is given back ..." : "The PC restarts: programs end, and the graphics card is given back ..."); redraw(); }
    if (!in_panic) { void ask_settle(void); ask_settle(); drives_end(); monitor_bye(); web_goodbye(); if (gpu_on()) gpu_tick(); } if (!type && gpu_dirty()) { type = 2; klog("gpu: the card was not given back, so the PC is switched off instead of restarted\n"); if (!in_panic) set_status(C_BAD, "The graphics card was not given back properly: the PC is switched off. Leave it off for 30 seconds"), redraw(), BS->Stall(5000000); }
    cold = !type && !in_panic && nv_used(); if (!in_panic) wifi_note(), rtl_halt(), touchpad_bye(), fold_bye(), audio_off(), klog("restart: %s\n", type ? "switched off" : cold ? "the card was used, so its power is taken away for a moment" : "the usual way"), log_save(1), home_sync(); acpi_wait(); fan_release(); bt_halt(); fp_close(); wifi_halt(); smp_stop(); tick_fine(0); if (cold) power_cycle(); ST->RT->ResetSystem(type, 0, 0, 0); for (;;) BS->Stall(1000000); }

/* Every core has a clock of its own, and they need not agree: smp.c measures how far each is from the main core's when it starts them. Only then may a time that one core
 * wrote down be compared with another core's. (The lfence: not read before what stands in front of it, such as taking a lock) */
i64 tsc_off[65]; u64 rdtsc_(void) { return tsc_here() + tsc_off[thread_id()]; }
static u32 clock_seen; u32 clock_first(void) { return clock_seen; }             /* kHz, as it was measured */
/* how fast it runs: the shortest of five waits, for the firmware may do something else meanwhile, which only ever makes one longer. AMD's processors since Zen tell it as well */
static void clock_speed(void) {
    u64 best = 0, a, d, v; int i; u32 c[4], fam, p; for (i = 0; i < 5; i++) { a = tsc_here(); BS->Stall(10000); d = tsc_here() - a; if (!best || d < best) best = d; } tsc_per_ms = best / 10; clock_seen = (u32)tsc_per_ms;
    cpuid_(0, c); if (c[1] == 0x68747541) { cpuid_(1, c); fam = (c[0] >> 8 & 15) + (c[0] >> 20 & 255); if (!(c[2] >> 31) && (fam == 0x17 || fam == 0x19)) { v = rdmsr_(0xC0010064); p = v >> 8 & 63 ? (u32)((v & 255) * 200000 / (v >> 8 & 63)) : 0; if (v >> 63 && tsc_per_ms > (u64)p * 101 / 100 && tsc_per_ms < (u64)p * 3 / 2) tsc_per_ms = p; } }
    if (!tsc_per_ms) tsc_per_ms = 1;
}

void cpu_init(void) {
    u64 isr[32]; struct { u16 lim; u16 b[4]; } r; u8 *idt; int i; u32 c[4]; EFI_EVENT e; EFI_CONINEX *ex;
    tsc0 = rdtsc_(); clock_speed();
    memset(isr, 0, sizeof isr); isr_table(isr);
    sidt_(&r); idt = page_alloc(4096); memset(idt, 0, 4096);
    memcpy(idt, *(void **)r.b, r.lim + 1);
    for (i = 0; i < 32; i++) if (isr[i]) {                        /* keep the firmware's selector and gate type */
        u8 *g = idt + i * 16; *(u16 *)g = (u16)isr[i]; *(u16 *)(g + 6) = (u16)(isr[i] >> 16); *(u32 *)(g + 8) = (u32)(isr[i] >> 32);
    }
    { u8 *st = code_alloc(8192);                                /* one small stub per hardware interrupt */
      for (i = 32; i < 256; i++, st += 24) {
        u8 *g = idt + i * 16; u64 o = *(u16 *)g | (u64)*(u16 *)(g + 6) << 16 | (u64)*(u32 *)(g + 8) << 32;
        if (!(g[5] & 0x80)) continue;
        st[0] = 0x50; st[1] = 0x48; st[2] = 0xB8; *(u64 *)(st + 3) = o; st[11] = 0xE9;
        { i64 d = (i64)((u64)wrap_all - (u64)(st + 16)); if (d != (int)d) continue; *(int *)(st + 12) = (int)d; }
        *(u16 *)g = (u16)(u64)st; *(u16 *)(g + 6) = (u16)((u64)st >> 16); *(u32 *)(g + 8) = (u32)((u64)st >> 32);
      } }
    memset(region, 0, sizeof region);
    *(void **)r.b = idt; r.lim = 4095; lidt_(&r);
    cpuid_(0x80000000, c);
    if (c[0] >= 0x80000004) { char *s = sys.cpu; for (i = 0; i < 3; i++) cpuid_(0x80000002 + i, (u32 *)sys.cpu + i * 4); while (*s == ' ') s++; memmove(sys.cpu, s, strlen(s) + 1); }
    else strcpy(sys.cpu, "x86_64");
    sys.mem_total = total_memory(); mem_look();
    { EFI_GUID g = {0x3fdda605,0xa76e,0x4f46,{0xad,0x29,0x12,0xf4,0x53,0x1b,0x3d,0x08}}; struct { EFI_STATUS (*Count)(void *, u64 *, u64 *); } *mp = locate(g); u64 all = 1, on = 1;
      if (mp && !EFI_ERR(mp->Count(mp, &all, &on))) sys.cpus = (int)all; if (sys.cpus < 1) sys.cpus = 1; }
    win_t = rdtsc_();
    if (!EFI_ERR(BS->CreateEvent(0x80000200, 8, on_timer, 0, &e))) BS->SetTimer(e, 1, 2000000);
    if ((ex = proto(ST->ConInH, (EFI_GUID)G_CONINEX))) {
        static const u32 sh[] = { 0x80000008, 0x80000004 }; void *h; EFI_KEYEX k;
        for (i = 0; i < 4; i++) { memset(&k, 0, sizeof k); k.Key.UnicodeChar = i & 1 ? 'c' : 3; k.Shift = sh[i / 2]; ex->RegisterKeyNotify(ex, &k, on_ctrl_c, &h); }
        memset(&k, 0, sizeof k); k.Key.UnicodeChar = 3; ex->RegisterKeyNotify(ex, &k, on_ctrl_c, &h);
    }
}
void exit(int code) { if (guard_on) { brk_flag = 0; longjmp(guard_jb, 2); } reboot(0); }
