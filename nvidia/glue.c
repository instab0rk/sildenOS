/* The layer between NVIDIA's open kernel modules (nv-kernel.o, nv-modeset-kernel.o: the parts that know nothing of Linux) and sildenOS. In Linux, kernel-open/nvidia/ and kernel-open/nvidia-modeset/ do this.
 * What is not here yet says its name when the driver asks for it (build.sh makes those). Nothing in here touches a device: that is card.c. */
#include <stdarg.h>
#include "glue.h"
typedef unsigned long long u64; typedef unsigned u32; typedef unsigned short u16; typedef unsigned char u8; const Api *A; int who, spins;
enum { OK = 0, NO_MEMORY = 0x51, AGAIN = 0x66 };                            /* nvstatuscodes.h */
void *memcpy(void *d, const void *s, size_t n) { void *r = d; asm volatile("rep movsb" : "+D"(d), "+S"(s), "+c"(n) :: "memory"); return r; } void *memset(void *d, int c, size_t n) { void *r = d; asm volatile("rep stosb" : "+D"(d), "+c"(n) : "a"(c) : "memory"); return r; }
void *memmove(void *d, const void *s, size_t n) { if ((u8 *)d <= (u8 *)s || (u8 *)d >= (u8 *)s + n) return memcpy(d, s, n); while (n--) ((u8 *)d)[n] = ((u8 *)s)[n]; return d; } int memcmp(const void *a, const void *b, size_t n) { const u8 *x = a, *y = b; for (; n; n--, x++, y++) if (*x != *y) return *x - *y; return 0; }
size_t strlen(const char *s) { size_t n = 0; while (s[n]) n++; return n; } int strcmp(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return (u8)*a - (u8)*b; }

/* ---- values that the driver reads ---- */
u64 os_page_size = 4096, os_page_mask = ~4095ull, os_max_page_size = 4096ull << 10; u8 os_page_shift = 12; u32 os_sev_status; u8 os_cc_enabled, os_cc_sev_snp_enabled, os_cc_sme_enabled, os_cc_snp_vtom_enabled, os_cc_tdx_enabled, os_tdisp_enabled, os_dma_buf_enabled, os_imex_channel_is_supported; void *nvidia_caps_root;

/* ---- text ---- */
static void out(char *d, size_t n, size_t *k, char c) { if (*k + 1 < n) d[*k] = c; ++*k; }
static int format(char *d, size_t n, const char *f, va_list a) {
    size_t k = 0; for (; *f; f++) { int left = 0, zero = 0, plus = 0, alt = 0, w = 0, p = -1, l = 0, neg = 0, i = 0, len; char t[72]; const char *s; u64 v; u32 base = 10; char hex = 'a';
        if (*f != '%') { out(d, n, &k, *f); continue; } for (f++; ; f++) { if (*f == '-') left = 1; else if (*f == '0') zero = 1; else if (*f == '+' || *f == ' ') plus = *f; else if (*f == '#') alt = 1; else break; }
        if (*f == '*') w = va_arg(a, int), f++; else while (*f >= '0' && *f <= '9') w = w * 10 + *f++ - '0'; if (w < 0) left = 1, w = -w; if (*f == '.') { p = 0; f++; if (*f == '*') p = va_arg(a, int), f++; else while (*f >= '0' && *f <= '9') p = p * 10 + *f++ - '0'; }
        for (;; f++) { if (*f == 'l' || *f == 'z' || *f == 'j' || *f == 't' || *f == 'L') l = 2; else if (*f == 'h') l--; else break; }
        switch (*f) {
            case '%': out(d, n, &k, '%'); continue; case 0: f--; continue; case 'c': t[0] = (char)va_arg(a, int); s = t; len = 1; goto text; case 's': s = va_arg(a, const char *); if (!s) s = "(null)"; for (len = 0; (p < 0 || len < p) && s[len]; len++); goto text;
            case 'd': case 'i': { long long x = l == 2 ? va_arg(a, long long) : l == -1 ? (short)va_arg(a, int) : l == -2 ? (signed char)va_arg(a, int) : va_arg(a, int); neg = x < 0; v = neg ? 0 - (u64)x : (u64)x; break; }
            case 'p': v = va_arg(a, u64); base = 16; alt = 1; plus = 0; break; case 'X': hex = 'A'; case 'x': base = 16; goto num; case 'o': base = 8; case 'u': num: v = l == 2 ? va_arg(a, u64) : l == -1 ? (u16)va_arg(a, int) : l == -2 ? (u8)va_arg(a, int) : va_arg(a, u32); plus = 0; break;
            default: out(d, n, &k, '%'); out(d, n, &k, *f); continue; }
        do { u32 q = (u32)(v % base); t[i++] = q < 10 ? '0' + q : hex + q - 10; v /= base; } while (v && i < 66);
        { char pre[4]; int np = 0, z; if (neg) pre[np++] = '-'; else if (plus) pre[np++] = plus; if (alt && base == 16) pre[np++] = '0', pre[np++] = hex + 23; z = p > i ? p - i : zero && !left && p < 0 && w > i + np ? w - i - np : 0; len = i + np + z;
          if (!left) for (; w > len; w--) out(d, n, &k, ' '); for (l = 0; l < np; l++) out(d, n, &k, pre[l]); while (z--) out(d, n, &k, '0'); while (i) out(d, n, &k, t[--i]); for (; w > len; w--) out(d, n, &k, ' '); continue; }
        text: if (!left) for (; w > len; w--) out(d, n, &k, ' '); for (i = 0; i < len; i++) out(d, n, &k, s[i]); for (; w > len; w--) out(d, n, &k, ' '); }
    if (n) d[k < n ? k : n - 1] = 0; return (int)k;
}
static void sayv(const char *f, va_list a) { char t[400]; size_t n; format(t, sizeof t, f, a); n = strlen(t); while (n && t[n - 1] == '\n') t[--n] = 0; if (n) A->say(t); } void say(const char *f, ...) { va_list a; va_start(a, f); sayv(f, a); va_end(a); }
int os_vsnprintf(char *d, u32 n, const char *f, va_list a) { return format(d, n, f, a); } int os_snprintf(char *d, u32 n, const char *f, ...) { va_list a; int r; va_start(a, f); r = format(d, n, f, a); va_end(a); return r; }
int nv_printf(u32 level, const char *f, ...) { va_list a; va_start(a, f); sayv(f, a); va_end(a); return 0; } int nv_vprintf(u32 level, const char *f, va_list a) { sayv(f, a); return 0; } void os_log_error(const char *f, va_list a) { sayv(f, a); } void out_string(const char *s) { say("%s", s); }
char *os_string_copy(char *d, const char *s) { memcpy(d, s, strlen(s) + 1); return d; } u32 os_string_length(const char *s) { return (u32)strlen(s); } int os_string_compare(const char *a, const char *b) { return strcmp(a, b); }
u32 os_strtoul(const char *s, char **e, u32 b) { u32 v = 0; if ((!b || b == 16) && *s == '0' && (s[1] | 32) == 'x') s += 2, b = 16; if (!b) b = 10; for (;; s++) { u32 c = *s >= '0' && *s <= '9' ? *s - '0' : (*s | 32) >= 'a' && (*s | 32) <= 'f' ? (*s | 32) - 'a' + 10 : 99; if (c >= b) break; v = v * b + c; } if (e) *e = (char *)s; return v; }
/* how much of the card's memory a group of programs may have: there are no such groups here, so all of it */
u32 os_dmem_cgroup_try_charge(void *region, u64 n, void **pool, void **limit) { if (pool) *pool = 0; if (limit) *limit = 0; return OK; } void os_dmem_cgroup_uncharge(void *pool, u64 n) {} void os_dmem_cgroup_pool_state_put(void *pool) {}
static int lack; void missing(const char *n) { static const char *seen[600]; static int k; int i; for (i = 0; i < k; i++) if (seen[i] == n) return; if (k < 600) seen[k++] = n; lack++; say("not there yet: %s", n); }

/* ---- memory: every piece knows its size, so that it can be seen at the end whether all came back ---- */
static volatile u64 live; void *get(u64 n) { u64 *p = A->mem(n + 16); if (!p) return 0; p[0] = n; p[1] = 0x534e56; memset(p + 2, 0, n); __atomic_add_fetch(&live, n, 5); return p + 2; }
void put(void *q) { u64 *p = (u64 *)q - 2; if (!q) return; if (p[1] != 0x534e56) { say("a piece of memory is given back that is none: %p", q); return; } p[1] = 0; __atomic_sub_fetch(&live, p[0], 5); A->unmem(p); }
u32 os_alloc_mem(void **p, u64 n) { return (*p = get(n)) ? OK : NO_MEMORY; } void os_free_mem(void *p) { put(p); } void *os_mem_copy(void *d, const void *s, u32 n) { return memcpy(d, s, n); } void *os_mem_set(void *d, u8 c, u32 n) { return memset(d, c, n); } int os_mem_cmp(const u8 *a, const u8 *b, u32 n) { return memcmp(a, b, n); }

/* ---- time ---- */
u64 os_get_monotonic_time_ns(void) { return A->ns(); } u64 os_get_monotonic_time_ns_hr(void) { return A->ns(); } u64 os_get_monotonic_tick_resolution_ns(void) { return 1; } 
/* the date is asked for once and then goes on with the clock above: so it never goes back, and has parts of a second */
u32 os_get_system_time(u32 *s, u32 *us) { static u64 since; u64 t = A->ns(), z = __atomic_load_n(&since, 5), no = 0; if (!z) { z = A->date() * 1000000000ull - t; if (!__atomic_compare_exchange_n(&since, &no, z, 0, 5, 5)) z = no; } t += z; *s = t / 1000000000; *us = t % 1000000000 / 1000; return OK; }
u32 os_delay_us(u32 us) { u64 e = A->ns() + us * 1000ull; pause_here(); for (;;) { u64 t = A->ns(); if (t >= e) return OK; t = (e - t + 999) / 1000; A->delay(t > 200 ? 200 : t); pause_here(); } } u32 os_delay(u32 ms) { while (ms--) os_delay_us(1000); return OK; } u64 os_get_cpu_frequency(void) { return 4000000000ull; }

/* ---- who asks: always sildenOS itself ---- */
int asker; u32 os_get_current_process(void) { return asker && who == MAIN ? asker : 1; } void os_get_current_process_name(char *d, u32 n) { os_snprintf(d, n, asker && who == MAIN ? "program" : "sildenOS"); } u32 os_get_current_thread(u64 *t) { *t = A->thread() + 1 + who * 1000; return OK; } u32 os_get_cpu_count(void) { return A->cores(); } u32 os_get_cpu_number(void) { return A->thread(); }
/* a program is nobody special: no settings of the card, no looking into what others do */
u8 os_is_administrator(void) { return !asker || who != MAIN; } u8 os_check_access(int r) { return os_is_administrator(); } u8 os_is_isr(void) { return who == ISR; } u8 os_semaphore_may_sleep(void) { return who != ISR && !spins; } u8 os_is_init_ns(void) { return 1; } u32 os_get_euid(u32 *e) { *e = os_is_administrator() ? 0 : 1000; return OK; } u32 os_schedule(void) { return OK; }
u8 os_is_efi_enabled(void) { return 1; } u32 os_get_is_openrm(u8 *b) { *b = 1; return OK; } u32 os_registry_init(void) { return OK; } void os_dbg_init(void) {} u64 os_get_max_user_va(void) { return 1ull << 47; } u32 os_get_random_bytes(u8 *p, u16 n) { A->random(p, n); return OK; }
u8 os_is_vgx_hyper(void) { return 0; } u8 os_is_nvswitch_present(void) { return 0; } u8 nv_is_chassis_notebook(void) { return 0; } u8 nv_acpi_is_battery_present(void) { return 0; } u8 nv_platform_supports_s0ix(void) { return 0; } void *os_get_pid_info(void) { return 0; } void os_put_pid_info(void *p) {}
void *os_nv_cap_init(const char *p) { return get(16); } void *os_nv_cap_create_dir_entry(void *p, const char *n, int m) { return get(16); } void *os_nv_cap_create_file_entry(void *p, const char *n, int m) { return get(16); } void os_nv_cap_destroy_entry(void *p) { put(p); }

/* ---- locks: one word each. A helper core of sildenOS has nothing else to do, so waiting is waiting ---- */
typedef struct { volatile int n, readers; } Sem; static void *sem(int n) { Sem *s = get(sizeof *s); if (s) s->n = n; return s; } static void relax(void) { asm volatile("pause"); }
static int try_(Sem *s) { int v = s->n; while (v > 0) if (__atomic_compare_exchange_n(&s->n, &v, v - 1, 0, 5, 5)) return 1; return 0; } static void down(Sem *s) { u64 e = 0; while (!try_(s)) { relax(); if (!e) e = A->ns() + 20000000000ull; else if (A->ns() > e) say("waiting for a lock for 20 s"), e = ~0ull; } } static void up(Sem *s) { __atomic_add_fetch(&s->n, 1, 5); }
u32 os_alloc_spinlock(void **p) { return (*p = sem(1)) ? OK : NO_MEMORY; } void os_free_spinlock(void *p) { put(p); } u64 os_acquire_spinlock(void *p) { down(p); __atomic_add_fetch(&spins, 1, 5); return 0; } void os_release_spinlock(void *p, u64 f) { __atomic_sub_fetch(&spins, 1, 5); up(p); }
u32 os_alloc_mutex(void **p) { return (*p = sem(1)) ? OK : NO_MEMORY; } void os_free_mutex(void *p) { put(p); } u32 os_acquire_mutex(void *p) { down(p); return OK; } u32 os_cond_acquire_mutex(void *p) { return try_(p) ? OK : AGAIN; } void os_release_mutex(void *p) { up(p); }
void *os_alloc_semaphore(u32 n) { return sem(n); } void os_free_semaphore(void *p) { put(p); } u32 os_acquire_semaphore(void *p) { down(p); return OK; } u32 os_cond_acquire_semaphore(void *p) { return try_(p) ? OK : AGAIN; } u32 os_release_semaphore(void *p) { up(p); return OK; }
void *os_alloc_rwlock(void) { return sem(1 << 20); } void os_free_rwlock(void *p) { put(p); }                                             /* a reader takes one, a writer all */
static int all(Sem *s) { int v = 1 << 20; return __atomic_compare_exchange_n(&s->n, &v, 0, 0, 5, 5); }
u32 os_acquire_rwlock_read(void *p) { down(p); return OK; } u32 os_acquire_rwlock_write(void *p) { while (!all(p)) relax(); return OK; } u32 os_cond_acquire_rwlock_read(void *p) { return try_(p) ? OK : AGAIN; } u32 os_cond_acquire_rwlock_write(void *p) { return all(p) ? OK : AGAIN; } void os_release_rwlock_read(void *p) { up(p); } void os_release_rwlock_write(void *p) { __atomic_store_n(&((Sem *)p)->n, 1 << 20, 5); }

/* ---- the display part ---- */
void *nvkms_alloc(size_t n, u8 zero) { return get(n); } void nvkms_free(void *p, size_t n) { put(p); } void *nvkms_memset(void *d, u8 c, size_t n) { return memset(d, c, n); } void *nvkms_memcpy(void *d, const void *s, size_t n) { return memcpy(d, s, n); } void *nvkms_memmove(void *d, const void *s, size_t n) { return memmove(d, s, n); }
int nvkms_memcmp(const void *a, const void *b, size_t n) { return memcmp(a, b, n); } size_t nvkms_strlen(const char *s) { return strlen(s); } int nvkms_strcmp(const char *a, const char *b) { return strcmp(a, b); } int nvkms_vsnprintf(char *d, size_t n, const char *f, va_list a) { return format(d, n, f, a); }
int nvkms_snprintf(char *d, size_t n, const char *f, ...) { va_list a; int r; va_start(a, f); r = format(d, n, f, a); va_end(a); return r; } void nvkms_log(int level, const char *gpu, const char *s) { say("display: %s%s", gpu, s); }
void *nvkms_sema_alloc(void) { return sem(1); } void nvkms_sema_free(void *p) { put(p); } void nvkms_sema_down(void *p) { down(p); } void nvkms_sema_up(void *p) { up(p); }
typedef struct { volatile int n; void *p; } Ref; void *nvkms_alloc_ref_ptr(void *p) { Ref *r = get(sizeof *r); if (r) r->n = 1, r->p = p; return r; } void nvkms_inc_ref(Ref *r) { __atomic_add_fetch(&r->n, 1, 5); } void *nvkms_dec_ref(Ref *r) { void *p = r->p; if (!__atomic_sub_fetch(&r->n, 1, 5)) { put(r); } return p; } void nvkms_free_ref_ptr(Ref *r) { if (r) { r->p = 0; nvkms_dec_ref(r); } }
u32 rm_kernel_rmapi_op(void *stack, void *ops); void nvkms_call_rm(void *ops) { struct Stack s; s.size = sizeof s.room; s.top = s.room + sizeof s.room; rm_kernel_rmapi_op(&s, ops); }

/* ---- the start ---- */
struct Stack stack; static int on;
u8 rm_init_rm(void *), nvKmsModuleLoad(void); void rm_shutdown_rm(void *), nvKmsModuleUnload(void);
int rm_begin(void) { stack.size = sizeof stack.room; stack.top = stack.room + sizeof stack.room; return rm_init_rm(&stack); } void rm_end(void) { rm_shutdown_rm(&stack); }
static MS int start(void) { if (on) return 0; if (!rm_begin()) return 1; if (!nvKmsModuleLoad()) { rm_shutdown_rm(&stack); return 2; } on = 1; return 0; }
static MS void stop(void) { if (!on) return; on = 0; nvKmsModuleUnload(); rm_shutdown_rm(&stack); } static MS int lacking(void) { return lack; } static MS u64 memory(void) { return live; } static MS int look_(const Card *c, Seen *s) { int r; if (on) return 1; r = look(c, s); s->left = (int)live; return r; }
MS const Drv *drv_entry(const Api *a) { static const Drv d = { API_VERSION, start, stop, lacking, memory, look_ }; if (a->version != API_VERSION) return 0; A = a; return &d; }
