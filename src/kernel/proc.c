/* What is running, for plist, pkill and the program SILDSCOPE. There are no processes as in Linux: sildenOS itself, the live files and the programs
 * take turns on the main core, background work goes to the other threads, and Linux (for Firefox) has some of those for itself. */
#include "wren_vm.h"
#include "silden.h"
#include "kernel.h"
int web_stands(int k); void *task_work(int id); int lx_serves(void *fn); extern int steam_on;

size_t wren_bytes(WrenVM *vm) { return vm->bytesAllocated; }                  /* in use, as far as known since it last cleaned up */

/* 1 sildenOS, 2 Linux, 3 and on: programs and live files (script.c), 100 and on: background work, by thread */
int proc_list(Proc *p, int max) {
    int i, k_, n = 0, mods, used = 0, mb, job, lent = 0, serve = -1; u64 mem = 0, ms = 0, vms = 0, lms = 0; char who[24];
    cpu_usage(); if (max < 3) return 0; n = 1;
    for (k_ = 0; k_ < 3; k_++) if ((mb = web_memory(k_))) { Proc *q = &p[n++]; memset(q, 0, sizeof *q); q->id = 2; strcpy(q->name, k_ == 2 ? "Discord" : k_ ? "Steam" : web_stands(0) ? "Firefox (rests)" : "Firefox"); strcpy(q->kind, "linux"); q->cpu = web_load(k_, &vms); q->ms = vms; lent += q->cpu; lms += vms; q->mem = (u64)mb << 20; mem += q->mem; }
    mods = wren_procs(p + n, max - n); for (i = n; i < n + mods; i++) used += p[i].cpu, ms += p[i].ms, mem += p[i].mem; n += mods;
    for (i = 0; i < smp_count() && n < max; i++) if ((job = smp_job(i)) >= 0 && !vm_task(job)) {
        Proc *q; u64 t; if (lx_serves(task_work(job))) {      /* one line for all of them, with what they need themselves: the programs' own time stands at the programs */
            if (serve < 0) { q = &p[serve = n++]; memset(q, 0, sizeof *q); q->id = 100 + i; strcpy(q->name, "sildenOS (Linux)"); strcpy(q->kind, "background"); q->busy = 1; } p[serve].cpu += task_load(job, &t) * 10; p[serve].ms += t; continue; }
        q = &p[n++]; memset(q, 0, sizeof *q); q->id = 100 + i; if (!wren_task(job, who)) strcpy(who, "sildenOS"); snprintf(q->name, sizeof q->name, "%s", who); strcpy(q->kind, "background"); q->cpu = task_load(job, &q->ms) * 10; q->busy = 1;
    }
    if (serve >= 0) { Proc *q = &p[serve]; q->cpu = q->cpu > lent ? q->cpu - lent : 0; q->ms = q->ms > lms ? q->ms - lms : 0; }
    { u64 all = main_busy_ms(), m = mem_used(); memset(p, 0, sizeof *p); p->id = 1; strcpy(p->name, "sildenOS"); strcpy(p->kind, "system"); i = smp_load(0) * 10 - used; p->cpu = i < 0 ? 0 : i; p->ms = all > ms ? all - ms : 0; p->mem = m > mem ? m - mem : 0; p->busy = 1; }
    return n;
}
static int by_cpu(const void *a, const void *b) { const Proc *x = a, *y = b; return x->cpu != y->cpu ? y->cpu - x->cpu : x->id - y->id; }
int c_plist(int c, char **v) {
    Proc *p = calloc(200, sizeof *p); int i, n, shown = 0; const char *want = c > 1 ? v[1] : ""; if (!p) return 1; n = proc_list(p, 200); qsort(p, n, sizeof *p, by_cpu);
    printf(T_SUB "%4s  %-20s %-11s %6s %9s %9s" T_TEXT "\n", "ID", "NAME", "KIND", "CPU", "MEMORY", "TIME");
    for (i = 0; i < n; i++) {
        Proc *q = &p[i]; char m[20], t[20]; u64 s = q->ms / 1000; int k; for (k = 0; want[k] && q->name[k]; k++); if (*want && strnicmp(q->name, want, strlen(want)) && stricmp(q->kind, want)) continue;
        if (q->mem >> 20) snprintf(m, 20, "%d MB", (int)(q->mem >> 20)); else snprintf(m, 20, "%d KB", (int)(q->mem >> 10)); snprintf(t, 20, "%d:%02d.%d", (int)(s / 60), (int)(s % 60), (int)(q->ms / 100 % 10));
        printf(T_SUB "%4d  %s%-20.40s " T_TEXT "%-11s %s%3d.%d%%" T_TEXT " %9s %9s\n", q->id, !strcmp(q->kind, "program") || q->id == 2 ? T_HI : T_TEXT, q->name, q->kind, q->cpu > 500 ? T_BAD : T_TEXT, q->cpu / 10, q->cpu % 10, q->mem ? m : "", t); shown++;
    }
    free(p); if (!shown) printf("Nothing called %s is running.\n", want);
    printf(T_SUB "CPU: 100%% is one thread; there are %d. " T_HI "pkill" T_SUB " <name or ID> stops a program, " T_HI "sildscope" T_SUB " shows all this live." T_TEXT "\n", sys.cpus); return !shown;
}
