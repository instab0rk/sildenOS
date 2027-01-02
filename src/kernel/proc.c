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
    for (k_ = 0; k_ < 3; k_++) if ((mb = web_memory(k_))) { Proc *q = &p[n++]; memset(q, 0, sizeof *q); q->id = 2; strcpy(q->name, k_ == 2 ? "Discord" : k_ ? "Steam" : web_stands(0) ? "Firefox (rests)" : "Firefox"); strcpy(q->kind, "program"); q->cpu = web_load(k_, &vms); q->ms = vms; lent += q->cpu; lms += vms; q->mem = (u64)mb << 20; mem += q->mem; }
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
/* ---- how busy the PC is, for programs made for Linux: /proc/stat, /proc/loadavg, and /proc/sildenos/load in plain words. Counted here on the main core, read by the helpers (lx.c): so there are two texts, and the finished one is shown ---- */
enum { CORES = 64 }; u64 busy_all, busy_core[CORES + 1]; u32 load_avg[3]; static char load_[2][300]; static volatile int load_at; int gpu_facts(char *o, int n, int *v);      /* busy: hundredths of a second since the start; load_avg: hundredths of a thread */
void load_tick(void) {
    static u64 last; static u32 rest[CORES + 1], rest_all; u64 t = ticks_ms(), d = t - last; int i, n = smp_count() + 1, sum = 0, v[4] = { -1, -1, -1, -1 }, c, k; char g[80] = "", *o; if (d < 1000) return; if (!last || d > 20000) { last = t; return; } last = t; if (n > CORES) n = CORES;
    for (i = 0; i < n; i++) { int l = smp_load(i); u32 x; if (l < 0) l = 0; if (l > 100) l = 100; sum += l; x = rest[i] + (u32)(l * d); busy_core[i] += x / 1000; rest[i] = x % 1000; } { u64 x = rest_all + (u64)sum * d; busy_all += x / 1000; rest_all = (u32)(x % 1000); }
    for (i = 0; i < 3; i++) { static const int over[3] = { 60, 300, 900 }; static i64 fine[3]; fine[i] += ((i64)sum * 100000 - fine[i]) * (i64)d / (over[i] * 1000); if (fine[i] < 0) fine[i] = 0; load_avg[i] = (u32)((fine[i] + 50000) / 100000); }      /* fine: small steps must not get lost */
    o = load_[!load_at]; k = snprintf(o, 300, "cpu %d %% of %d threads\nmemory %d of %d MB\n", cpu_usage(), n, (int)(mem_used() >> 20), (int)(sys.mem_total >> 20)); if ((c = temperature(0)) > 0 && c < 130) k += snprintf(o + k, 300 - k, "cpu-temperature %d C\n", c);
    if (gpu_facts(g, sizeof g, v)) { if (v[2] >= 0) k += snprintf(o + k, 300 - k, "gpu %d %%\n", v[2]); if (v[0] >= 0) k += snprintf(o + k, 300 - k, "gpu-temperature %d C\n", v[0]); if (v[1] >= 0) k += snprintf(o + k, 300 - k, "gpu-power %d W\n", v[1]); } __asm__("mfence"); load_at = !load_at;
}
char *load_text(void) { return strdup(load_[load_at]); }
static int by_cpu(const void *a, const void *b) { const Proc *x = a, *y = b; return x->cpu != y->cpu ? y->cpu - x->cpu : x->id - y->id; }
int c_plist(int c, char **v) {
    Proc *p = calloc(200, sizeof *p); int i, n, shown = 0; const char *want = c > 1 ? v[1] : ""; if (!p) return 1; n = proc_list(p, 200); qsort(p, n, sizeof *p, by_cpu);
    printf(T_SUB "%4s  %-20s %-11s %6s %9s %9s" T_TEXT "\n", "ID", "NAME", "KIND", "CPU", "MEMORY", "TIME");
    for (i = 0; i < n; i++) {
        Proc *q = &p[i]; char m[20], t[20]; u64 s = q->ms / 1000; int k; for (k = 0; want[k] && q->name[k]; k++); if (*want && strnicmp(q->name, want, strlen(want)) && stricmp(q->kind, want)) continue;
        if (q->mem >> 20) snprintf(m, 20, "%d MB", (int)(q->mem >> 20)); else snprintf(m, 20, "%d KB", (int)(q->mem >> 10)); snprintf(t, 20, "%d:%02d.%d", (int)(s / 60), (int)(s % 60), (int)(q->ms / 100 % 10));
        printf(T_SUB "%4d  %s%-20.40s " T_TEXT "%-11s %s%3d.%d%%" T_TEXT " %9s %9s\n", q->id, !strcmp(q->kind, "program") ? T_HI : T_TEXT, q->name, q->kind, q->cpu > 500 ? T_BAD : T_TEXT, q->cpu / 10, q->cpu % 10, q->mem ? m : "", t); shown++;
    }
    free(p); if (!shown) printf("Nothing called %s is running.\n", want);
    printf(T_SUB "CPU: 100%% is one thread; there are %d. " T_HI "pkill" T_SUB " <name or ID> stops a program, " T_HI "sildscope" T_SUB " shows all this live." T_TEXT "\n", sys.cpus); return !shown;
}
