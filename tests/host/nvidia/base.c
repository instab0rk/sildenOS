#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include <time.h>
#include <unistd.h>
#include <pthread.h>
typedef uint64_t u64; typedef uint32_t u32; typedef uint16_t u16; typedef uint8_t u8; typedef int64_t i64;
/* data */
u64 os_page_size = 4096, os_page_mask = ~4095ull, os_max_page_size = 4096ull << 10; u8 os_page_shift = 12; u32 os_sev_status; u8 os_cc_enabled, os_cc_sev_snp_enabled, os_cc_sme_enabled, os_cc_snp_vtom_enabled, os_cc_tdx_enabled, os_dma_buf_enabled, os_imex_channel_is_supported;
static u64 nalloc, live, most; int said;
void missing(const char *n) { static const char *seen[600]; static int k; int i; for (i = 0; i < k; i++) if (seen[i] == n) return; if (k < 600) seen[k++] = n; printf("  not there yet: %s\n", n); said++; }
/* memory */
static void *get(size_t n) { size_t *p = calloc(1, n + 16); if (!p) return 0; p[0] = n; nalloc++; live += n; if (live > most) most = live; return p + 2; }
static void put(void *q) { if (q) { size_t *p = (size_t *)q - 2; live -= p[0]; free(p); } }
u32 os_alloc_mem(void **p, u64 n) { return (*p = get(n)) ? 0 : 0x51; } void os_free_mem(void *p) { put(p); }
void *os_mem_copy(void *d, const void *s, u32 n) { return memcpy(d, s, n); } void *os_mem_set(void *d, u8 c, u32 n) { return memset(d, c, n); } int os_mem_cmp(const u8 *a, const u8 *b, u32 n) { return memcmp(a, b, n); }
/* text */
char *os_string_copy(char *d, const char *s) { return strcpy(d, s); } u32 os_string_length(const char *s) { return strlen(s); } u32 os_strtoul(const char *s, char **e, u32 b) { return strtoul(s, e, b); } int os_string_compare(const char *a, const char *b) { return strcmp(a, b); }
int os_vsnprintf(char *d, u32 n, const char *f, va_list a) { return vsnprintf(d, n, f, a); } int os_snprintf(char *d, u32 n, const char *f, ...) { va_list a; int r; va_start(a, f); r = vsnprintf(d, n, f, a); va_end(a); return r; }
int nv_printf(u32 l, const char *f, ...) { va_list a; va_start(a, f); printf("  driver: "); vprintf(f, a); va_end(a); return 0; } int nv_vprintf(u32 l, const char *f, va_list a) { printf("  driver: "); return vprintf(f, a); } void os_log_error(const char *f, va_list a) { printf("  driver: "); vprintf(f, a); } void out_string(const char *s) { printf("  driver: %s", s); }
/* time */
static u64 ns(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000000ull + t.tv_nsec; }
u64 os_get_monotonic_time_ns(void) { return ns(); } u64 os_get_monotonic_time_ns_hr(void) { return ns(); } u64 os_get_monotonic_tick_resolution_ns(void) { return 1; } u32 os_get_system_time(u32 *s, u32 *us) { struct timespec t; clock_gettime(CLOCK_REALTIME, &t); *s = t.tv_sec; *us = t.tv_nsec / 1000; return 0; }
u32 os_delay(u32 ms) { usleep(ms * 1000); return 0; } u32 os_delay_us(u32 us) { usleep(us); return 0; } u64 os_get_cpu_frequency(void) { return 4700000000ull; }
/* who */
u32 os_get_current_process(void) { return 1; } void os_get_current_process_name(char *d, u32 n) { snprintf(d, n, "sildenOS"); } u32 os_get_current_thread(u64 *t) { *t = (u64)pthread_self(); return 0; } u8 os_is_administrator(void) { return 1; } u8 os_check_access(int r) { return 1; } u32 os_get_cpu_count(void) { return 4; } u32 os_get_cpu_number(void) { return 0; } u8 os_is_isr(void) { return 0; } u8 os_semaphore_may_sleep(void) { return 1; } u8 os_is_init_ns(void) { return 1; } u32 os_get_euid(u32 *e) { *e = 0; return 0; } u32 os_schedule(void) { return 0; } u8 os_is_efi_enabled(void) { return 1; } u32 os_get_is_openrm(u8 *b) { *b = 1; return 0; } u32 os_registry_init(void) { return 0; } void os_dbg_init(void) {} u64 os_get_max_user_va(void) { return 1ull << 47; }
u32 os_get_random_bytes(u8 *p, u16 n) { FILE *f = fopen("/dev/urandom", "rb"); fread(p, 1, n, f); fclose(f); return 0; }
/* locks */
typedef struct { pthread_mutex_t m; pthread_cond_t c; int n; } Sem; static Sem *sem(int n) { Sem *s = get(sizeof *s); pthread_mutex_init(&s->m, 0); pthread_cond_init(&s->c, 0); s->n = n; return s; }
static void down(Sem *s) { pthread_mutex_lock(&s->m); while (s->n <= 0) pthread_cond_wait(&s->c, &s->m); s->n--; pthread_mutex_unlock(&s->m); } static int trydown(Sem *s) { int r; pthread_mutex_lock(&s->m); if ((r = s->n > 0)) s->n--; pthread_mutex_unlock(&s->m); return r; } static void up(Sem *s) { pthread_mutex_lock(&s->m); s->n++; pthread_cond_signal(&s->c); pthread_mutex_unlock(&s->m); }
u32 os_alloc_spinlock(void **p) { *p = sem(1); return 0; } void os_free_spinlock(void *p) { put(p); } u64 os_acquire_spinlock(void *p) { down(p); return 0; } void os_release_spinlock(void *p, u64 f) { up(p); }
u32 os_alloc_mutex(void **p) { *p = sem(1); return 0; } void os_free_mutex(void *p) { put(p); } u32 os_acquire_mutex(void *p) { down(p); return 0; } u32 os_cond_acquire_mutex(void *p) { return trydown(p) ? 0 : 0x66; } void os_release_mutex(void *p) { up(p); }
void *os_alloc_semaphore(u32 n) { return sem(n); } void os_free_semaphore(void *p) { put(p); } u32 os_acquire_semaphore(void *p) { down(p); return 0; } u32 os_cond_acquire_semaphore(void *p) { return trydown(p) ? 0 : 0x66; } u32 os_release_semaphore(void *p) { up(p); return 0; }
void *os_alloc_rwlock(void) { pthread_rwlock_t *l = get(sizeof *l); pthread_rwlock_init(l, 0); return l; } void os_free_rwlock(void *p) { put(p); } u32 os_acquire_rwlock_read(void *p) { pthread_rwlock_rdlock(p); return 0; } u32 os_acquire_rwlock_write(void *p) { pthread_rwlock_wrlock(p); return 0; } u32 os_cond_acquire_rwlock_read(void *p) { return pthread_rwlock_tryrdlock(p) ? 0x66 : 0; } u32 os_cond_acquire_rwlock_write(void *p) { return pthread_rwlock_trywrlock(p) ? 0x66 : 0; } void os_release_rwlock_read(void *p) { pthread_rwlock_unlock(p); } void os_release_rwlock_write(void *p) { pthread_rwlock_unlock(p); }
/* the display part */
void *nvkms_alloc(size_t n, u8 z) { return get(n); } void nvkms_free(void *p, size_t n) { put(p); } void *nvkms_memset(void *d, u8 c, size_t n) { return memset(d, c, n); } void *nvkms_memcpy(void *d, const void *s, size_t n) { return memcpy(d, s, n); } void *nvkms_memmove(void *d, const void *s, size_t n) { return memmove(d, s, n); } int nvkms_memcmp(const void *a, const void *b, size_t n) { return memcmp(a, b, n); } size_t nvkms_strlen(const char *s) { return strlen(s); } int nvkms_strcmp(const char *a, const char *b) { return strcmp(a, b); }
int nvkms_vsnprintf(char *d, size_t n, const char *f, va_list a) { return vsnprintf(d, n, f, a); } int nvkms_snprintf(char *d, size_t n, const char *f, ...) { va_list a; int r; va_start(a, f); r = vsnprintf(d, n, f, a); va_end(a); return r; } void nvkms_log(int l, const char *g, const char *m) { printf("  display: %s%s\n", g, m); } void nvkms_usleep(u64 u) { usleep(u); } u64 nvkms_get_usec(void) { return ns() / 1000; } void nvkms_yield(void) {}
void *nvkms_sema_alloc(void) { return sem(1); } void nvkms_sema_free(void *p) { put(p); } void nvkms_sema_down(void *p) { down(p); } void nvkms_sema_up(void *p) { up(p); }
u32 osNv_rdcr4(void) { return 0x350ef0; } u32 osNv_rdxcr0(void) { return 0xe7; } int osNv_rdmsr(u32 m, u32 *a, u32 *d) { *a = *d = 0; return 0; } int osNv_wrmsr(u32 m, u32 a, u32 d) { return 0; }
void *os_nv_cap_init(const char *p) { return calloc(1, 16); } void *os_nv_cap_create_dir_entry(void *p, const char *n, int m) { return calloc(1, 16); } void *os_nv_cap_create_file_entry(void *p, const char *n, int m) { return calloc(1, 16); } void os_nv_cap_destroy_entry(void *p) { free(p); }
uint8_t os_is_vgx_hyper(void) { return 0; } uint8_t os_is_nvswitch_present(void) { return 0; } uint8_t nv_is_chassis_notebook(void) { return 0; } uint8_t nv_acpi_is_battery_present(void) { return 0; } uint8_t nv_platform_supports_s0ix(void) { return 0; }
