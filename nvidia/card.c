/* One real card for NVIDIA's core driver (RM): what kernel-open/nvidia/ (nv.c, nv-pci.c, nv-dma.c, os-pci.c, os-interface.c) does in Linux, as far as an RTX 50 card needs it on the way start, look at the values, end.
 *  - Memory: this PC's addresses are its own, one to one. The card sees the same addresses, but only those that the driver has registered for it (nv_dma_map_alloc): sildenOS writes them into the IOMMU's table.
 *  - The driver has one core for itself. Interrupts are not sent, they are looked for (pause_here), also while the driver waits for something: just as in Linux, where one would come in between.
 *    What the driver puts off until later, and its clocks, come between two calls (work_here).
 *  - Nothing in here is trusted with the end: the guard on another core (src/kernel/nv.c) cuts the card off if this one does not go on. */
#include <stdarg.h>
#include <stdint.h>
#include <stddef.h>
#define _NV_STDARG_H_                                                         /* its own would look for that of a Linux */
#define __aligned(n) __attribute__((aligned(n)))
#include "nv.h"
#include "os-interface.h"
#include "nv-firmware.h"
#include "nv-kernel-rmapi-ops.h"
#include "class/cl00de.h"
#include "ctrl/ctrl00de.h"
#include "ctrl/ctrl2080.h"
#include "glue.h"
static const Card *C; static Seen *S; static nv_state_t nv; static int up; static struct Stack other[3];      /* up: the driver may be asked about interrupts */
#define SP ((nvidia_stack_t *)&stack)
#define OTHER(i) (other[i].size = sizeof other[i].room, other[i].top = other[i].room + sizeof other[i].room, (nvidia_stack_t *)&other[i])
nv_parm_t nv_parms[1];                                                        /* settings of the module: none, all as the driver has them itself */

/* ---- settings of the PCI devices. Which ones it may write to is decided by sildenOS (nv.c): only its own ---- */
void *os_pci_init_handle(NvU32 dom, NvU8 bus, NvU8 slot, NvU8 fn, NvU16 *v, NvU16 *d) { unsigned x, a = bus << 8 | slot << 3 | fn; if (dom || !A->cfg(0, a, 0, 4, &x) || (x & 0xffff) == 0xffff || !(x & 0xffff)) return 0; if (v) *v = (NvU16)x; if (d) *d = x >> 16; return (void *)(NvUPtr)(0x10000 | a); }
static NV_STATUS cfg(void *h, int write, NvU32 o, int n, unsigned *v) { if (!h || o + n > 4096) return NV_ERR_NOT_SUPPORTED; return A->cfg(write, (int)(NvUPtr)h & 0xffff, o, n, v) ? NV_OK : NV_ERR_NOT_SUPPORTED; }
NV_STATUS os_pci_read_byte(void *h, NvU32 o, NvU8 *p) { unsigned v = ~0u; NV_STATUS r = cfg(h, 0, o, 1, &v); *p = (NvU8)v; return r; } NV_STATUS os_pci_read_word(void *h, NvU32 o, NvU16 *p) { unsigned v = ~0u; NV_STATUS r = cfg(h, 0, o, 2, &v); *p = (NvU16)v; return r; } NV_STATUS os_pci_read_dword(void *h, NvU32 o, NvU32 *p) { unsigned v = ~0u; NV_STATUS r = cfg(h, 0, o, 4, &v); *p = v; return r; }
NV_STATUS os_pci_write_byte(void *h, NvU32 o, NvU8 x) { unsigned v = x; return cfg(h, 1, o, 1, &v); } NV_STATUS os_pci_write_word(void *h, NvU32 o, NvU16 x) { unsigned v = x; return cfg(h, 1, o, 2, &v); } NV_STATUS os_pci_write_dword(void *h, NvU32 o, NvU32 x) { unsigned v = x; return cfg(h, 1, o, 4, &v); }
NvBool os_pci_remove_supported(void) { return NV_FALSE; } NvBool os_is_bif_reset_supported(void *h) { return NV_FALSE; } NV_STATUS os_enable_pci_req_atomics(void *h, enum os_pci_req_atomics_type t) { return NV_ERR_NOT_SUPPORTED; } void os_pci_trigger_flr(void *h) { say("the driver wants a reset of the card: not done"); }

/* ---- memory. A piece is always in one: nobody needs it in parts here ---- */
typedef struct At { struct At *next; NvU64 base, n; void *raw; NvU64 rawn; } At; static At *ats; static volatile int atl; typedef struct { NvU64 base, n; int on; void *priv; NvU64 at[]; } Map;
static void lock(void) { while (__atomic_exchange_n(&atl, 1, 5)) asm volatile("pause"); } static void unlock(void) { __atomic_store_n(&atl, 0, 5); }
NV_STATUS nv_alloc_pages(nv_state_t *n, NvU32 count, NvU64 each, NvBool one, NvU32 cache, NvBool zero, NvBool plain, NvS32 node, NvU64 *pte, void **priv) {
    At *a; NvU64 size = (NvU64)count << 12, by = 4096, i; if (!count || (!one && !each)) return NV_ERR_INVALID_ARGUMENT; while (by < (one ? size : each) && by < 1ull << 30) by <<= 1;      /* Linux's pieces lie at a multiple of their own size, and the driver counts on it */
    if (!(a = get(sizeof *a))) return NV_ERR_NO_MEMORY; a->rawn = size + (by > 4096 ? by : 0); if (!(a->raw = A->pages(a->rawn))) { put(a); say("no memory for %u pages", count); return NV_ERR_NO_MEMORY; }
    a->base = ((NvU64)a->raw + by - 1) & ~(by - 1); a->n = count; memset((void *)a->base, 0, size); for (i = 0; i < (one ? 1 : count); i++) pte[i] = a->base + (i << 12); lock(); a->next = ats; ats = a; unlock(); *priv = a; return NV_OK;
}
NV_STATUS nv_free_pages(nv_state_t *n, NvU32 count, NvBool one, NvU32 cache, void *priv) { At *a = priv, **p; lock(); for (p = &ats; *p && *p != a; p = &(*p)->next); if (*p) *p = a->next; unlock(); if (!a) return NV_ERR_INVALID_ARGUMENT; if (!A->dma(a->base, a->n, -1)) say("memory is given back that the card could still reach: %llx", a->base); A->unpages(a->raw, a->rawn); put(a); return NV_OK; }
void *nv_alloc_kernel_mapping(nv_state_t *n, void *priv, NvU64 page, NvU32 off, NvU64 size, void **mine) { At *a = priv; *mine = 0; if (!a || (page << 12) + off + size > a->n << 12) return 0; return (void *)(a->base + (page << 12) + off); }
void nv_free_kernel_mapping(nv_state_t *n, void *priv, void *at, void *mine) {} NV_STATUS nv_get_num_phys_pages(void *priv, NvU32 *n) { *n = (NvU32)((At *)priv)->n; return NV_OK; }
NvU64 nv_get_kern_phys_address(NvU64 a) { return a; }
/* The card may reach these pages, and no others. Only what was given out above is let through, so a mistake here or there cannot open anything else */
static int ours(NvU64 at, NvU64 pages) { At *a; int r = 0; lock(); for (a = ats; a && !r; a = a->next) r = at >= a->base && pages <= a->n && at + (pages << 12) <= a->base + (a->n << 12); unlock(); return r; }
static NvU64 reached; static int let(Map *m, int on) { NvU64 i, k; if (m->base) { if (!A->dma(m->base, m->n, on)) return 0; } else for (i = 0; i < m->n; i += k) { for (k = 1; i + k < m->n && m->at[i + k] == m->at[i] + (k << 12); k++); if (!A->dma(m->at[i], k, on)) { if (on) for (k = 0; k < i; k++) A->dma(m->at[k], 1, 0); return 0; } } if (on) reached += m->n; else reached -= m->n; return 1; }
NV_STATUS nv_dma_map_alloc(nv_dma_device_t *d, NvU64 pages, NvU64 *va, NvBool one, NvBool readonly, void **priv) {
    Map *m; NvU64 i; if (one ? !ours(va[0], pages) || va[0] & 4095 : 0) { say("the driver wants to show the card memory that it does not have: %llx", va[0]); return NV_ERR_INVALID_ADDRESS; } if (!one) for (i = 0; i < pages; i++) if (va[i] & 4095 || !ours(va[i], 1)) { say("the driver wants to show the card memory that it does not have: %llx", va[i]); return NV_ERR_INVALID_ADDRESS; }
    if (!(m = get(sizeof *m + (one ? 0 : pages * 8)))) return NV_ERR_NO_MEMORY; m->n = pages; m->on = readonly ? 1 : 3; m->priv = *priv; if (one) m->base = va[0]; else memcpy(m->at, va, pages * 8);
    if (!let(m, m->on)) { put(m); say("the IOMMU has no room for %llu pages", pages); return NV_ERR_OPERATING_SYSTEM; } *priv = m; return NV_OK;      /* its addresses for the card are the same */
}
NV_STATUS nv_dma_unmap_alloc(nv_dma_device_t *d, NvU64 pages, NvU64 *va, void **priv) { Map *m = *priv; if (!m) return NV_ERR_INVALID_ARGUMENT; let(m, 0); *priv = m->priv; put(m); return NV_OK; }
NvBool nv_requires_dma_remap(nv_state_t *n) { return NV_TRUE; } void nv_set_dma_address_size(nv_state_t *n, NvU32 bits) { n->dma_mask = bits >= 64 ? ~0ull : (1ull << bits) - 1; } void nv_dma_cache_invalidate(nv_dma_device_t *d, void *p) {} NvBool nv_dma_is_map_resource_usable(nv_dma_device_t *d) { return NV_FALSE; }
void *os_map_kernel_space(NvU64 at, NvU64 n, NvU32 mode) { if (!at || !A->reach(at, n)) { say("%llx, %llx bytes: this address is not in sildenOS's map", at, n); return 0; } return (void *)at; } void os_unmap_kernel_space(void *p, NvU64 n) {}
NV_STATUS os_flush_cpu_cache_all(void) { return NV_ERR_NOT_SUPPORTED; } void os_flush_cpu_write_combine_buffer(void) { asm volatile("sfence" ::: "memory"); } void nv_flush_coherent_cpu_cache_range(nv_state_t *n, NvU64 at, NvU64 len) { asm volatile("mfence" ::: "memory"); }
NV_STATUS os_memcpy_from_user(void *d, const void *s, NvU32 n) { memcpy(d, s, n); return NV_OK; } NV_STATUS os_memcpy_to_user(void *d, const void *s, NvU32 n) { memcpy(d, s, n); return NV_OK; }      /* there are no users: only sildenOS asks */

/* ---- ports of 1981: only for cards and chipsets of long ago, so nothing is done there ---- */
static void port(const char *what, NvU32 p) { say("the driver wants to %s port %x: not done", what, p); } NvU8 os_io_read_byte(NvU32 p) { port("read", p); return 0xff; } NvU16 os_io_read_word(NvU32 p) { port("read", p); return 0xffff; } NvU32 os_io_read_dword(NvU32 p) { port("read", p); return ~0u; }
void os_io_write_byte(NvU32 p, NvU8 v) { port("write to", p); } void os_io_write_word(NvU32 p, NvU16 v) { port("write to", p); } void os_io_write_dword(NvU32 p, NvU32 v) { port("write to", p); }

/* ---- the firmware of the card's own processor ---- */
const void *nv_get_firmware(nv_state_t *n, nv_firmware_type_t type, nv_firmware_chip_family_t family, const void **p, NvU32 *size) { *p = type == NV_FIRMWARE_TYPE_GSP || type == NV_FIRMWARE_TYPE_UCODES ? A->file(type == NV_FIRMWARE_TYPE_UCODES, size) : 0; if (!*p) say("firmware %d is not there", type); return *p; }
void nv_put_firmware(const void *p) {}

/* ---- later work and clocks ---- */
typedef struct Work { struct Work *next; void *queue, *data; } Work; static Work *first, **last = &first; static int flushing; struct nv_nano_timer { struct nv_nano_timer *next; NvU64 at; void *event; }; static nv_nano_timer_t *nanos; static NvU64 rc;
static void as(int w, int *was) { *was = who; who = w; }
NV_STATUS os_queue_work_item(struct os_work_queue *q, void *data) { Work *w = get(sizeof *w); if (!w) return NV_ERR_NO_MEMORY; w->queue = q; w->data = data; lock(); *last = w; last = &w->next; unlock(); return NV_OK; }
static int one_work(void) { Work *w; int was; lock(); if ((w = first)) { first = w->next; if (!first) last = &first; } unlock(); if (!w) return 0; as(WORK, &was); rm_execute_work_item(OTHER(2), w->data); who = was; put(w); return 1; }
NV_STATUS os_flush_work_queue(struct os_work_queue *q, NvBool unload) { int n = 0; if (who == WORK) return NV_OK; if (who != MAIN || spins) return NV_ERR_ILLEGAL_ACTION; flushing = unload; while (n++ < 10000 && one_work()); flushing = 0; return NV_OK; } NvBool os_is_queue_flush_ongoing(struct os_work_queue *q) { return flushing; }
void nv_create_nano_timer(nv_state_t *n, void *e, nv_nano_timer_t **t) { if ((*t = get(sizeof **t))) (*t)->event = e, (*t)->next = nanos, nanos = *t; } void nv_start_nano_timer(nv_state_t *n, nv_nano_timer_t *t, NvU64 ns) { t->at = A->ns() + ns; } void nv_cancel_nano_timer(nv_state_t *n, nv_nano_timer_t *t) { t->at = 0; }
void nv_destroy_nano_timer(nv_state_t *n, nv_nano_timer_t *t) { nv_nano_timer_t **p; for (p = &nanos; *p && *p != t; p = &(*p)->next); if (*p) *p = t->next; put(t); }
NvS32 nv_start_rc_timer(nv_state_t *n) { if (n->rc_timer_enabled) return -1; n->rc_timer_enabled = 1; rc = A->ns() + 1000000000; return 0; } NvS32 nv_stop_rc_timer(nv_state_t *n) { if (!n->rc_timer_enabled) return -1; n->rc_timer_enabled = 0; rc = 0; return 0; }
/* Interrupts: none if a lock is held that in Linux keeps them away. The second half follows at once: the driver has taken the card's lock for it already */
static NvU32 asked_, had_; void served(const char *when, NvU64 from) { say("%s: after %u ms, the card was asked %u times whether it wants something, %u times it did", when, (NvU32)((A->ns() - from) / 1000000), asked_, had_); }
void pause_here(void) { static NvU64 next; static int in; NvU32 half = 0; int was; if (!up || in || spins || who != MAIN || A->ns() < next) return; in = 1; as(ISR, &was); asked_++; had_ += rm_isr(OTHER(0), &nv, &half) != 0; if (half) who = HALF, rm_isr_bh(OTHER(1), &nv); who = was; in = 0; next = A->ns() + 50000; }
/* between two calls, when nothing is held */
void work_here(void) {
    nv_nano_timer_t *t; int n = 0; pause_here(); while (n++ < 100 && one_work()); for (n = 0; n < 32; n++) { for (t = nanos; t && !(t->at && t->at <= A->ns()); t = t->next); if (!t) break; t->at = 0; { int was; as(WORK, &was); rm_run_nano_timer_callback(OTHER(2), &nv, t->event); who = was; } }
    if (rc && rc <= A->ns()) { int was; NvU32 v; os_pci_read_dword(nv.handle, 0, &v); rc = 0; if (v == 0xffffffff) return; as(WORK, &was); if (rm_run_rc_callback(OTHER(2), &nv) == NV_OK && nv.rc_timer_enabled) rc = A->ns() + 1000000000; who = was; }
}
struct os_wait_queue { volatile int done; }; NV_STATUS os_alloc_wait_queue(os_wait_queue **q) { return (*q = get(sizeof **q)) ? NV_OK : NV_ERR_NO_MEMORY; } void os_free_wait_queue(os_wait_queue *q) { put(q); } void os_wake_up(os_wait_queue *q) { q->done = 1; }
void os_wait_uninterruptible(os_wait_queue *q) { NvU64 e = A->ns() + 10000000000ull; while (!q->done && A->ns() < e) if (!one_work()) pause_here(), A->delay(20); if (!q->done) say("something that the driver waited for did not come"); } void os_wait_interruptible(os_wait_queue *q) { os_wait_uninterruptible(q); }

/* ---- about this PC ---- */
NV_STATUS os_get_version_info(os_version_info *v) { v->os_major_version = 6; v->os_minor_version = 12; v->os_build_number = 0; v->os_build_version_str = "sildenOS"; v->os_build_date_plus_str = ""; return NV_OK; }
NV_STATUS os_get_smbios_header(NvU64 *a) { return (*a = A->table(1)) ? NV_OK : NV_ERR_NOT_SUPPORTED; } NV_STATUS os_get_acpi_rsdp_from_uefi(NvU32 *a) { NvU64 r = A->table(0); *a = 0; if (!r || r >> 32) return NV_ERR_NOT_SUPPORTED; *a = (NvU32)r; return NV_OK; }
nv_state_t *nv_get_adapter_state(NvU32 dom, NvU8 bus, NvU8 slot) { return up && !dom && bus == C->bdf >> 8 && slot == (C->bdf >> 3 & 31) ? &nv : 0; } static nv_state_t control; nv_state_t *nv_get_ctl_state(void) { control.flags = NV_FLAG_CONTROL; return &control; }
NvBool nv_is_gpu_accessible(nv_state_t *n) { return NV_TRUE; } NvBool nv_match_gpu_os_info(nv_state_t *n, void *p) { return n->os_state == p; } NvU32 nv_get_dev_minor(nv_state_t *n) { return n == &control ? 255 : 0; } NvBool nv_dynamic_power_available(nv_state_t *n) { return NV_FALSE; }
void nv_get_updated_emu_seg(NvU32 *a, NvU32 *b) {} void nv_get_screen_info(nv_state_t *n, NvU64 *a, NvU32 *w, NvU32 *h, NvU32 *d, NvU32 *p, NvU64 *s) { *a = *s = 0; *w = *h = *d = *p = 0; }      /* sildenOS does not draw on this card, that was looked at before */
void nv_get_disp_smmu_stream_ids(nv_state_t *n, NvU32 *a, NvU32 *b) { *a = *b = NV_U32_MAX; } void os_disable_console_access(void) {} void os_enable_console_access(void) {} NvU32 os_get_current_process_flags(void) { return OS_CURRENT_PROCESS_FLAG_KERNEL_THREAD; }
void nv_acpi_methods_init(NvU32 *p) { *p = 0; } void nv_acpi_methods_uninit(void) {} void nv_post_event(nv_event_t *e, NvHandle h, NvU32 i, NvU32 a, NvU16 b, NvBool c) {} void nv_acquire_mmap_lock(nv_state_t *n) {} void nv_release_mmap_lock(nv_state_t *n) {} void nv_set_safe_to_mmap_locked(nv_state_t *n, NvBool s) {} NvBool nv_get_all_mappings_revoked_locked(nv_state_t *n) { return NV_TRUE; } NV_STATUS nv_revoke_gpu_mappings(nv_state_t *n) { return NV_OK; }      /* nobody has any */
void *nv_i2c_add_adapter(nv_state_t *n, NvU32 port) { return 0; } void nv_i2c_del_adapter(nv_state_t *n, void *p) {} void nv_i2c_unregister_clients(nv_state_t *n) {} void os_add_record_for_crashLog(void *p, NvU32 n) {} void os_delete_record_for_crashLog(void *p) {}
/* asked for on the way, and there is none of it here: a firmware's display methods, control groups, NVIDIA's rented cards, a Linux's event list. The same answers as Linux's on a PC like this */
NV_STATUS nv_acpi_dsm_method(nv_state_t *n, NvU8 *id, NvU32 rev, NvBool cp, NvU32 fn, void *in, NvU16 size, NvU32 *st, void *out, NvU16 *outn) { return NV_ERR_NOT_SUPPORTED; } NV_STATUS nv_acpi_dod_method(nv_state_t *n, NvU32 *a, NvU32 *b) { return NV_ERR_NOT_SUPPORTED; } NV_STATUS nv_acpi_ddc_method(nv_state_t *n, void *a, NvU32 *b, NvBool c) { return NV_ERR_NOT_SUPPORTED; }
#undef os_cgroup_implementation
NvU32 os_cgroup_implementation(void) { return OS_CGROUP_IMPL_NONE; } NvBool os_is_grid_supported(void) { return NV_FALSE; } NvU32 os_get_grid_csp_support(void) { return 0; } NV_STATUS nv_emit_tracepoint_gpu_op_event(nv_state_t *n, const nv_gpu_op_event_t *e) { return NV_OK; } NV_STATUS nv_get_device_memory_config(nv_state_t *n, NvU64 *a, NvU64 *b, NvU64 *c, NvU64 *d, NvU32 *w, NvS32 *node) { return NV_ERR_NOT_SUPPORTED; } NV_STATUS nv_pci_read_gpu_pdi_from_dvsec(nv_state_t *n, NvU64 *p) { return NV_ERR_NOT_SUPPORTED; }
NV_STATUS nv_log_error(nv_state_t *n, NvU32 number, const char *f, va_list a) { char t[300]; os_vsnprintf(t, sizeof t, f, a); say("error %u of the card: %s", number, t); return NV_OK; } int nv_dev_vprintf(struct nv_state_t *n, NV_LOG_LEVEL level, const char *f, va_list a) { os_log_error(f, a); return 0; }
void os_dbg_breakpoint(void) { say("the driver has found a mistake"); } void os_dump_stack(void) {} void os_dbg_set_level(NvU32 l) {} void os_bug_check(NvU32 n, const char *s) { say("the driver gives up: %s (%x)", s, n); if (S) S->fatal = 1; }

/* ---- the way there and back ---- */
static int no(const char *f, ...) { va_list a; va_start(a, f); os_vsnprintf(S->why, sizeof S->why, f, a); va_end(a); say("%s", S->why); return 1; }
static NV_STATUS ask(NvU32 cmd, void *p, NvU32 n) { nvidia_kernel_rmapi_ops_t o; memset(&o, 0, sizeof o); o.op = NV04_CONTROL; o.params.control.hClient = nv.rmapi.hClient; o.params.control.hObject = nv.rmapi.hSubDevice; o.params.control.cmd = cmd; o.params.control.params = NV_PTR_TO_NvP64(p); o.params.control.paramsSize = n; rm_kernel_rmapi_op(SP, &o); return o.params.control.status; }
static int probe(void) {
    int i, j; NvU32 x; const NvU8 *id; memset(&nv, 0, sizeof nv); nv.pci_info.vendor_id = (NvU16)C->id; nv.pci_info.device_id = C->id >> 16; nv.pci_info.bus = C->bdf >> 8; nv.pci_info.slot = C->bdf >> 3 & 31; nv.pci_info.function = C->bdf & 7; nv.subsystem_vendor = (NvU16)C->sub; nv.subsystem_id = C->sub >> 16;
    if (!A->cfg(0, C->bdf, 8, 4, &x)) return no("the card's settings cannot be read"); if (!rm_is_supported_pci_device(x >> 24, x >> 16 & 255, nv.pci_info.vendor_id, nv.pci_info.device_id, nv.subsystem_vendor, nv.subsystem_id, NV_TRUE)) return no("NVIDIA's driver does not know the device %04x:%04x", nv.pci_info.vendor_id, nv.pci_info.device_id);
    if (!rm_wait_for_bar_firewall(SP, 0, C->bdf >> 8, C->bdf >> 3 & 31, C->bdf & 7, nv.pci_info.device_id, nv.subsystem_id)) return no("the card does not get ready");
    for (i = j = 0; i < 6 && j < NV_GPU_NUM_BARS; i++) if (C->window[i]) { nv.bars[j].offset = NVRM_PCICFG_BAR_OFFSET(i); nv.bars[j].cpu_address = C->window[i]; nv.bars[j].size = C->size[i]; j++; } if (j < 2 || nv.bars[0].size < 16 << 20) return no("the card's windows are not as they should be");
    nv.regs = &nv.bars[NV_GPU_BAR_INDEX_REGS]; nv.fb = &nv.bars[NV_GPU_BAR_INDEX_FB]; nv.os_state = &nv; nv.dma_dev = nv.niso_dma_dev = (nv_dma_device_t *)&nv; nv.dma_mask = ~0u; nv.handle = os_pci_init_handle(0, C->bdf >> 8, C->bdf >> 3 & 31, C->bdf & 7, 0, 0); nv.cpu_numa_node_id = -1; nv.interrupt_line = 1; nv.queue = (struct os_work_queue *)&nv;
    if (!rm_init_event_locks(SP, &nv)) return no("no memory for the driver's locks"); if (rm_is_supported_device(SP, &nv) != NV_OK) { rm_destroy_event_locks(SP, &nv); return no("NVIDIA's driver does not support this card"); }
    if (!rm_init_private_state(SP, &nv)) { rm_destroy_event_locks(SP, &nv); return no("the driver's own state could not be made"); }
    rm_init_dynamic_power_management(SP, &nv, NV_FALSE); id = rm_get_gpu_uuid_raw(SP, &nv); (void)id; rm_set_rm_firmware_requested(SP, &nv); return 0;
}
static void unprobe(void) { rm_notify_gpu_removal(SP, &nv); rm_cleanup_dynamic_power_management(SP, &nv); rm_destroy_event_locks(SP, &nv); rm_i2c_remove_adapters(SP, &nv); rm_free_private_state(SP, &nv); }
static int begin(void) {
    NV_STATUS r = rm_ref_dynamic_power(SP, &nv, NV_DYNAMIC_PM_COARSE); if (r != NV_OK) return no("the card does not wake up (%x)", r); up = 1; S->touched = 1; S->clean = 0;
    if (!rm_init_adapter(SP, &nv)) { up = 0; rm_unref_dynamic_power(SP, &nv, NV_DYNAMIC_PM_COARSE); return no("NVIDIA's driver could not start the card. log nvidia says why"); }
    rm_get_gpu_uuid_raw(SP, &nv); nv.flags |= NV_FLAG_INITIALIZED; rm_request_dnotifier_state(SP, &nv); rm_unref_dynamic_power(SP, &nv, NV_DYNAMIC_PM_FINE); rm_notify_gpu_addition(SP, &nv); return 0;
}
/* Has the card's own processor come to its end? The driver waits for the same sign, but goes on without a word when it does not come (kflcnWaitForHaltRiscv). Without it nobody knows what the card still does */
static int halted(void) { NvU32 v = *(volatile NvU32 *)(C->window[0] + 0x111388); return v != ~0u && v >> 16 != 0xbadf && v >> 4 & 1; }
static void finish(void) {
    int h; rm_ref_dynamic_power(SP, &nv, NV_DYNAMIC_PM_FINE); rm_disable_adapter(SP, &nv); h = halted(); os_flush_work_queue(0, NV_TRUE); up = 0; rm_shutdown_adapter(SP, &nv); nv.flags &= ~NV_FLAG_INITIALIZED; rm_unref_dynamic_power(SP, &nv, NV_DYNAMIC_PM_COARSE); if (h || halted()) S->clean = 1; else no("the card's own processor did not come to its end"); }
/* The values. The temperature is asked for, once each time; the power stands in a page that the card's processor writes by itself */
static NV_STATUS heat(int *t) {
    static NV2080_CTRL_THERMAL_SYSTEM_EXECUTE_V2_PARAMS p; NV_STATUS r; memset(&p, 0, sizeof p); p.clientAPIVersion = THERMAL_SYSTEM_API_VER; p.clientAPIRevision = THERMAL_SYSTEM_API_REV; p.clientInstructionSizeOf = sizeof(NV2080_CTRL_THERMAL_SYSTEM_INSTRUCTION); p.executeFlags = NV2080_CTRL_THERMAL_SYSTEM_EXECUTE_FLAGS_DEFAULT; p.instructionListSize = 1;
    p.instructionList[0].opcode = NV2080_CTRL_THERMAL_SYSTEM_GET_STATUS_SENSOR_READING_OPCODE; p.instructionList[0].operands.getStatusSensorReading.sensorIndex = 0; if ((r = ask(NV2080_CTRL_CMD_THERMAL_SYSTEM_EXECUTE_V2, &p, sizeof p)) != NV_OK) return r; if (p.instructionList[0].result != NV_OK) return p.instructionList[0].result; *t = p.instructionList[0].operands.getStatusSensorReading.value; return NV_OK;
}
static NvHandle shared; static NV00DE_SHARED_DATA *page;
static void power_on(void) {
    nvidia_kernel_rmapi_ops_t o; NV00DE_ALLOC_PARAMETERS p; memset(&o, 0, sizeof o); memset(&p, 0, sizeof p); p.polledDataMask = NV00DE_RUSD_POLL_POWER | NV00DE_RUSD_POLL_THERMAL; o.op = NV04_ALLOC; o.params.alloc.hRoot = nv.rmapi.hClient; o.params.alloc.hObjectParent = nv.rmapi.hSubDevice; o.params.alloc.hObjectNew = 0xcafe00de; o.params.alloc.hClass = RM_USER_SHARED_DATA; o.params.alloc.pAllocParms = NV_PTR_TO_NvP64(&p); o.params.alloc.paramsSize = sizeof p; rm_kernel_rmapi_op(SP, &o);
    if (o.params.alloc.status != NV_OK) { say("the page with the power is not there (%x)", o.params.alloc.status); return; } shared = 0xcafe00de; memset(&o, 0, sizeof o); o.op = NV04_MAP_MEMORY; o.params.mapMemory.hClient = nv.rmapi.hClient; o.params.mapMemory.hDevice = nv.rmapi.hSubDevice; o.params.mapMemory.hMemory = shared; o.params.mapMemory.length = sizeof *page; o.params.mapMemory.flags = NVOS33_FLAGS_ACCESS_READ_ONLY; rm_kernel_rmapi_op(SP, &o);
    if (o.params.mapMemory.status != NV_OK) say("the page with the power cannot be read (%x)", o.params.mapMemory.status); else page = NvP64_VALUE(o.params.mapMemory.pLinearAddress);
}
static void power_off(void) {
    nvidia_kernel_rmapi_ops_t o; if (page) { memset(&o, 0, sizeof o); o.op = NV04_UNMAP_MEMORY; o.params.unmapMemory.hClient = nv.rmapi.hClient; o.params.unmapMemory.hDevice = nv.rmapi.hSubDevice; o.params.unmapMemory.hMemory = shared; o.params.unmapMemory.pLinearAddress = NV_PTR_TO_NvP64(page); rm_kernel_rmapi_op(SP, &o); page = 0; }
    if (shared) { memset(&o, 0, sizeof o); o.op = NV01_FREE; o.params.free.hRoot = nv.rmapi.hClient; o.params.free.hObjectParent = nv.rmapi.hSubDevice; o.params.free.hObjectOld = shared; rm_kernel_rmapi_op(SP, &o); shared = 0; }
}
static int fresh(volatile NvU64 *t) { return *t && *t != RUSD_TIMESTAMP_WRITE_IN_PROGRESS; }
static void show(int t) { static NvU64 was, since; if (page) { NvU64 now = A->ns(), a = page->instPowerUsage.lastModifiedTimestamp + page->avgPowerUsage.lastModifiedTimestamp; if (a != was) was = a, since = now; if (now - since > 5000000000ull) S->watt = -1; /* an old value is none */ else if (fresh(&page->instPowerUsage.lastModifiedTimestamp)) S->watt = (page->instPowerUsage.info.instGpuPower + 500) / 1000; else if (fresh(&page->avgPowerUsage.lastModifiedTimestamp)) S->watt = (page->avgPowerUsage.info.averageGpuPower + 500) / 1000; if (fresh(&page->powerLimitGpu.lastModifiedTimestamp)) S->most = page->powerLimitGpu.info.enforcedmW / 1000; }
    if (page && fresh(&page->temperatures[RUSD_TEMPERATURE_TYPE_GPU].lastModifiedTimestamp)) { int p = page->temperatures[RUSD_TEMPERATURE_TYPE_GPU].temperature >> 8; if (p > t && p < 150) t = p; }      /* two ways to the same value: the higher one counts */
    S->temp = t; __atomic_store_n(&S->at, A->ns(), 5); __atomic_add_fetch(&S->count, 1, 5); }
/* The same page read once more while the driver is busy for long (show.c). Only what the card has written since the last look counts, and it is as old as that look */
void glance(void) { static NvU64 was, last; NvU64 t = A->ns(), n; int p; if (!page || S->step != N_RUN || t - last < 50000000) return; n = page->temperatures[RUSD_TEMPERATURE_TYPE_GPU].lastModifiedTimestamp; p = page->temperatures[RUSD_TEMPERATURE_TYPE_GPU].temperature >> 8; if (fresh(&n) && n != was && p > 0 && p < 150) { if (was && last > S->at) { S->temp = p; __atomic_store_n(&S->at, last, 5); __atomic_add_fetch(&S->count, 1, 5); } was = n; } last = t; }
void card_place(unsigned char *bus, unsigned char *slot, unsigned char *fn) { *bus = C->bdf >> 8; *slot = C->bdf >> 3 & 31; *fn = C->bdf & 7; }
static void name(void) { static NV2080_CTRL_GPU_GET_NAME_STRING_PARAMS p; memset(&p, 0, sizeof p); p.gpuNameStringFlags = NV2080_CTRL_GPU_GET_NAME_STRING_FLAGS_TYPE_ASCII; if (ask(NV2080_CTRL_CMD_GPU_GET_NAME_STRING, &p, sizeof p) == NV_OK) { p.gpuNameString.ascii[sizeof S->name - 1] = 0; memcpy(S->name, p.gpuNameString.ascii, sizeof S->name); } }

/* ---- only pretended: everything up to here without RM, so that the guard and the IOMMU can be tried (gpu native test). With QEMU's device "edu" the DMA is real ---- */
int playing(const char *s) { return !strcmp(C->play, s); }
static int edu(NvU64 from, NvU64 to, int n) { volatile NvU32 *r = (void *)C->window[0]; NvU64 e = A->ns() + 3000000000ull; *(volatile NvU64 *)(r + 0x20) = from; *(volatile NvU64 *)(r + 0x22) = to; r[0x24] = n; r[0x26] = from == 0x40000 ? 3 : 1; while (r[0x26] & 1) if (A->ns() > e) return 0; else A->delay(200); return 1; }      /* its own memory is at 40000; 1 = into it, 3 = out of it */
static int reach(void) {                                                      /* what is shown to the card it can reach, and nothing else, and not any more later */
    NvU64 one[1], two[4], hid[1]; void *a, *b, *c, *m, *k; NvU32 *x, *y, *z, x0; int i; if (nv_alloc_pages(&nv, 1, 4096, 1, 0, 1, 0, -1, one, &a) || nv_alloc_pages(&nv, 4, 4096, 0, 0, 1, 0, -1, two, &b) || nv_alloc_pages(&nv, 1, 4096, 1, 0, 1, 0, -1, hid, &c)) return no("no memory"); x = (void *)one[0]; y = (void *)two[1]; z = (void *)hid[0];
    x0 = one[0] >> 12; m = a; k = b; if (nv_dma_map_alloc(0, 1, one, 1, 1, &m) || nv_dma_map_alloc(0, 4, two, 0, 0, &k)) return no("the IOMMU's table could not be written"); one[0] ^= 1ull << 40; { void *w = a; if (nv_dma_map_alloc(0, 1, one, 1, 0, &w) == NV_OK) return no("memory that nobody has was shown to the card"); } one[0] ^= 1ull << 40;
    if ((NvU16)C->id == 0x1234) { for (i = 0; i < 64; i++) x[i] = 0x51000000 + i + x0, z[i] = 0x77777777; if (!edu(one[0], 0x40000, 256) || !edu(0x40000, two[1], 256)) return no("the test device does not answer"); if (memcmp(x, y, 256)) return no("the card does not reach memory that was shown to it"); say("test: shown memory can be reached");
        edu(0x40000, hid[0], 256); if (z[0] != 0x77777777 || z[63] != 0x77777777) return no("THE CARD REACHES MEMORY THAT WAS NOT SHOWN TO IT"); memset(y, 0, 256); x[0] = 5; edu(0x40000, one[0], 256); if (x[0] != 5) return no("THE CARD WRITES WHERE IT MAY ONLY READ"); say("test: hidden memory and memory for reading only are safe");
        nv_dma_unmap_alloc(0, 4, two, &k); k = 0; edu(0x40000, two[1], 256); if (y[0]) return no("THE CARD REACHES MEMORY AFTER IT WAS TAKEN BACK"); say("test: and what was taken back too"); }
    if (k) nv_dma_unmap_alloc(0, 4, two, &k); nv_dma_unmap_alloc(0, 1, one, &m); nv_free_pages(&nv, 1, 1, 0, a); nv_free_pages(&nv, 4, 0, 0, b); nv_free_pages(&nv, 1, 1, 0, c); return 0;
}
static int play(void) {
    int i, r = 0, n = C->seconds * 4; NvU64 e; S->step = N_PROBE; if (reach()) return 1; S->step = N_START; S->touched = 1; S->clean = 0; if (playing("stuck")) for (;;) A->delay(1000); if (playing("slow")) A->delay(8000000); A->delay(300000); memcpy(S->name, "a pretended card", 17); S->most = 250; S->step = N_RUN; if (C->show) show_begin(C->show, 0x4242, 1);
    for (i = 0; (i < n || !n) && !A->asked(); i++) { S->watt = playing("power") && i > 12 ? 300 : playing("blind") && i > 12 ? -1 : 20; if (playing("broken") && i > 12) os_bug_check(1, "a test"); if (!playing("silent") || i < 12) show(playing("hot") || playing("fire") ? 40 + i * 2 : 35); if (playing("still") && i > 12) for (;;) asm volatile("pause"); if (playing("crash") && i > 12) *(volatile int *)0xdead00000000ull = 1; e = A->ns() + 250000000; while (A->ns() < e && !A->asked()) show_tick(), A->delay(1000); }
    S->step = N_END; show_end(); if (playing("keep") || playing("fire")) for (;;) A->delay(1000); if (playing("dirty")) r = no("the pretended card was not ended properly"); else S->clean = 1; return r;
}

/* The whole of it, on the driver's own core. 0: right */
int rm_begin(void); void rm_end(void);
int look(const Card *c, Seen *s) {
    int r, t, bad = 0; NvU64 e, next = 0; C = c; S = s; if (c->play[0]) { r = play(); S->step = N_DONE; return r; }
    S->step = N_CORE; if (!rm_begin()) { S->step = N_DONE; return no("the driver's core does not start"); } S->step = N_PROBE; if ((r = probe())) goto out; if (A->asked()) { r = no("the end was asked for before the card was started"); unprobe(); goto out; }
    S->step = N_START; if ((r = begin())) { unprobe(); goto out; } { NV_STATUS q = heat(&t); if (q != NV_OK) r = no("the card says no temperature (%x)", q); else show(t); } if (!r) { name(); power_on(); S->step = N_RUN; say("%s, %d degrees, %llu pages of memory can be reached by it", S->name, t, reached); e = c->seconds ? A->ns() + c->seconds * 1000000000ull : ~0ull; if (c->show) show_begin(c->show, nv.gpu_id, 0); }
    while (!r && A->ns() < e && !A->asked()) { work_here(); show_tick(); if (A->ns() >= next) { NV_STATUS q = heat(&t); next = A->ns() + 250000000; if (q == NV_OK) show(t), bad = 0; else if (++bad == 1) say("no temperature this time (%x)", q); } A->delay(500); }
    S->step = N_END; show_end(); power_off(); work_here(); finish(); if (!S->clean) r = 1; unprobe();
out: rm_end(); memset(&nv, 0, sizeof nv); S->step = N_DONE; return r;
}
