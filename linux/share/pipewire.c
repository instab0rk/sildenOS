/* libpipewire-0.3.so.0, as small as Discord needs it to see a screen: no server, no sound, one source. Chromium and Discord's own voice module open a library of this name and ask it for a "stream"; the frames come out of /dev/share,
 * which silden-portal (portal.c) has given them open, after sildenOS has asked you which screen it may be (src/kernel/cast.c). A frame is a copy, made smaller when the screen is wider than 2560, and it comes only when something has changed.
 * What is asked for and does not exist here says so, as PipeWire does when nothing is there. Built by build.sh, tried by test.sh */
#define _GNU_SOURCE
#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <pipewire/pipewire.h>
#include <spa/param/video/format-utils.h>
#include <spa/param/buffers.h>
#include <spa/pod/iter.h>
#include <spa/utils/result.h>
#pragma GCC visibility push(default)
enum { NBUF = 4, WIDEST = 2560 };
static int64_t now_(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000000ll + t.tv_nsec; }
static int loud(void) { static int k = -1; if (k < 0) k = getenv("SILDEN_SHARE_SAY") != 0; return k; }
#define SAY(...) (loud() ? (void)(fprintf(stderr, "silden share: " __VA_ARGS__), fputc('\n', stderr)) : (void)0)

/* ---- the loop: files, timers, events from other threads, and what is to be done next. A thread loop holds its lock while it does something, a main loop has none ---- */
typedef struct Src { struct spa_source s; struct Src *next; int kind, on, dead, hit, owns; void *fn; int64_t at, every; } Src; enum { IO, IDLE, EVENT, TIMER, SIG };
typedef struct Task { struct Task *next; void (*fn)(void *, int); void *of; int arg; } Task;
typedef struct Loop { struct pw_loop pub; struct spa_loop_utils utils; struct spa_loop_control control; struct spa_loop spa; Src *src; Task *tasks; pthread_mutex_t lk, tl; pthread_cond_t cond; pthread_t th; int wake, run, threaded, started, waiting; char name[64]; struct spa_hook_list hooks; } Loop;
struct pw_main_loop { Loop l; }; struct pw_thread_loop { Loop l; };
static void poke(Loop *l) { uint64_t one = 1; if (write(l->wake, &one, 8) < 0) return; }
static void later(Loop *l, void (*fn)(void *, int), void *of, int arg) { Task *t = calloc(1, sizeof *t), **p; if (!t) return; t->fn = fn; t->of = of; t->arg = arg; pthread_mutex_lock(&l->tl); for (p = &l->tasks; *p; p = &(*p)->next); *p = t; pthread_mutex_unlock(&l->tl); poke(l); }
static void forget(Loop *l, void *of) { Task **p, *t; pthread_mutex_lock(&l->tl); for (p = &l->tasks; (t = *p); ) if (t->of == of) *p = t->next, free(t); else p = &t->next; pthread_mutex_unlock(&l->tl); }
static Src *add_(Loop *l, int kind, int fd, uint32_t mask, void *fn, void *data) { Src *s = calloc(1, sizeof *s); if (!s) return 0; s->kind = kind; s->s.loop = &l->spa; s->s.fd = fd; s->s.mask = mask; s->s.data = data; s->fn = fn; s->on = kind != TIMER; pthread_mutex_lock(&l->tl); s->next = l->src; l->src = s; pthread_mutex_unlock(&l->tl); poke(l); return s; }
static struct spa_source *u_io(void *o, int fd, uint32_t mask, bool close_, spa_source_io_func_t f, void *d) { Src *s = add_(o, IO, fd, mask, (void *)f, d); if (s) s->owns = close_; return (struct spa_source *)s; }
static int u_upio(void *o, struct spa_source *s, uint32_t mask) { s->mask = mask; poke(o); return 0; }
static struct spa_source *u_idle(void *o, bool on, spa_source_idle_func_t f, void *d) { Src *s = add_(o, IDLE, -1, 0, (void *)f, d); if (s) s->on = on; return (struct spa_source *)s; }
static int u_enidle(void *o, struct spa_source *s, bool on) { ((Src *)s)->on = on; poke(o); return 0; }
static struct spa_source *u_event(void *o, spa_source_event_func_t f, void *d) { return (struct spa_source *)add_(o, EVENT, -1, 0, (void *)f, d); }
static int u_signal(void *o, struct spa_source *s) { __atomic_add_fetch(&((Src *)s)->hit, 1, __ATOMIC_SEQ_CST); poke(o); return 0; }
static struct spa_source *u_timer(void *o, spa_source_timer_func_t f, void *d) { return (struct spa_source *)add_(o, TIMER, -1, 0, (void *)f, d); }
static int u_uptimer(void *o, struct spa_source *s_, struct timespec *v, struct timespec *iv, bool abs_) { Src *s = (Src *)s_; int64_t a = v ? v->tv_sec * 1000000000ll + v->tv_nsec : 0; s->every = iv ? iv->tv_sec * 1000000000ll + iv->tv_nsec : 0; s->on = a || s->every; if (!a) a = s->every; s->at = abs_ ? a : now_() + a; poke(o); return 0; }
static struct spa_source *u_sig(void *o, int n, spa_source_signal_func_t f, void *d) { return (struct spa_source *)add_(o, SIG, n, 0, (void *)f, d); }      /* there, but never heard: the program has its own ways to end */
static void u_destroy(void *o, struct spa_source *s) { Src *x = (Src *)s; if (x) x->dead = 1, x->on = 0, poke(o); }
static const struct spa_loop_utils_methods u_m = { SPA_VERSION_LOOP_UTILS_METHODS, u_io, u_upio, u_idle, u_enidle, u_event, u_signal, u_timer, u_uptimer, u_sig, u_destroy };
static void sweep(Loop *l) { Src **p, *s; pthread_mutex_lock(&l->tl); for (p = &l->src; (s = *p); ) if (s->dead) { *p = s->next; if (s->kind == IO && s->owns && s->s.fd >= 0) close(s->s.fd); free(s); } else p = &s->next; pthread_mutex_unlock(&l->tl); }
static int once(Loop *l, int most) {                                           /* most: milliseconds, -1 as long as it takes */
    struct pollfd p[65]; Src *who[65], *s; int n = 1, i, did = 0; int64_t t = now_(), w = most < 0 ? -1 : most * 1000000ll; Task *k; sweep(l); p[0].fd = l->wake; p[0].events = POLLIN; p[0].revents = 0;
    pthread_mutex_lock(&l->tl); for (s = l->src; s; s = s->next) { if (s->dead) continue; if (s->kind == IO && n < 65 && s->s.fd >= 0) { p[n].fd = s->s.fd; p[n].events = (short)s->s.mask; p[n].revents = 0; who[n++] = s; } else if (s->kind == TIMER && s->on) { int64_t d = s->at > t ? s->at - t : 0; if (w < 0 || d < w) w = d; } else if ((s->kind == IDLE && s->on) || (s->kind == EVENT && s->hit)) w = 0; } if (l->tasks) w = 0; pthread_mutex_unlock(&l->tl);
    if (l->threaded) pthread_mutex_unlock(&l->lk); { struct timespec ts = { w / 1000000000, w % 1000000000 }; if (ppoll(p, n, w < 0 ? 0 : &ts, 0) < 0) n = 0; } if (l->threaded) pthread_mutex_lock(&l->lk);
    if (n && p[0].revents) { uint64_t x; if (read(l->wake, &x, 8) < 0) x = 0; }
    for (;;) { pthread_mutex_lock(&l->tl); if ((k = l->tasks)) l->tasks = k->next; pthread_mutex_unlock(&l->tl); if (!k) break; k->fn(k->of, k->arg); free(k); did++; }
    for (i = 1; i < n; i++) if (p[i].revents && !who[i]->dead) { who[i]->s.rmask = (uint32_t)p[i].revents; ((spa_source_io_func_t)who[i]->fn)(who[i]->s.data, p[i].fd, (uint32_t)p[i].revents); did++; }
    t = now_(); for (s = l->src; s; s = s->next) { int c; if (s->dead) continue; if (s->kind == EVENT && (c = __atomic_exchange_n(&s->hit, 0, __ATOMIC_SEQ_CST))) ((spa_source_event_func_t)s->fn)(s->s.data, (uint64_t)c), did++; else if (s->kind == TIMER && s->on && s->at <= t) { if (s->every) { s->at += s->every; if (s->at < t) s->at = t + s->every; } else s->on = 0; ((spa_source_timer_func_t)s->fn)(s->s.data, 1); did++; } else if (s->kind == IDLE && s->on) ((spa_source_idle_func_t)s->fn)(s->s.data), did++; }
    return did;
}
static int c_fd(void *o) { return ((Loop *)o)->wake; } static void c_hook(void *o, struct spa_hook *h, const struct spa_loop_control_hooks *k, void *d) { spa_hook_list_append(&((Loop *)o)->hooks, h, k, d); } static void c_enter(void *o) {} static void c_leave(void *o) {} static int c_iterate(void *o, int ms) { return once(o, ms); } static int c_check(void *o) { return 1; }
static const struct spa_loop_control_methods c_m = { .version = SPA_VERSION_LOOP_CONTROL_METHODS, .get_fd = c_fd, .add_hook = c_hook, .enter = c_enter, .leave = c_leave, .iterate = c_iterate, .check = c_check };
static int l_addsrc(void *o, struct spa_source *s) { return -ENOTSUP; } static int l_rmsrc(void *o, struct spa_source *s) { return 0; } static int l_invoke(void *o, spa_invoke_func_t f, uint32_t seq, const void *d, size_t n, bool block, void *u) { return f ? f(o, false, seq, d, n, u) : 0; }
static const struct spa_loop_methods l_m = { .version = SPA_VERSION_LOOP_METHODS, .add_source = l_addsrc, .update_source = l_addsrc, .remove_source = l_rmsrc, .invoke = l_invoke };
static void loop_init(Loop *l, const char *name) {
    pthread_mutexattr_t a; pthread_condattr_t ca; memset(l, 0, sizeof *l); pthread_mutexattr_init(&a); pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE); pthread_mutex_init(&l->lk, &a); pthread_mutex_init(&l->tl, 0); pthread_condattr_init(&ca); pthread_cond_init(&l->cond, &ca); l->wake = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK); spa_hook_list_init(&l->hooks); snprintf(l->name, sizeof l->name, "%s", name ? name : "loop");
    l->utils.iface = SPA_INTERFACE_INIT(SPA_TYPE_INTERFACE_LoopUtils, SPA_VERSION_LOOP_UTILS, &u_m, l); l->control.iface = SPA_INTERFACE_INIT(SPA_TYPE_INTERFACE_LoopControl, SPA_VERSION_LOOP_CONTROL, &c_m, l); l->spa.iface = SPA_INTERFACE_INIT(SPA_TYPE_INTERFACE_Loop, SPA_VERSION_LOOP, &l_m, l);
    l->pub.loop = &l->spa; l->pub.control = &l->control; l->pub.utils = &l->utils; l->pub.name = l->name;
}
static void loop_end(Loop *l) { Src *s; Task *t; for (s = l->src; s; s = s->next) s->dead = 1; sweep(l); while ((t = l->tasks)) l->tasks = t->next, free(t); close(l->wake); }
struct pw_loop *pw_loop_new(const struct spa_dict *p) { Loop *l = malloc(sizeof *l); if (l) loop_init(l, "loop"); return (struct pw_loop *)l; }
void pw_loop_destroy(struct pw_loop *l) { if (l) loop_end((Loop *)l), free(l); }
int pw_loop_set_name(struct pw_loop *l, const char *n) { return 0; }
struct pw_main_loop *pw_main_loop_new(const struct spa_dict *p) { struct pw_main_loop *m = malloc(sizeof *m); if (m) loop_init(&m->l, "main"); return m; }
struct pw_loop *pw_main_loop_get_loop(struct pw_main_loop *m) { return &m->l.pub; }
int pw_main_loop_run(struct pw_main_loop *m) { __atomic_store_n(&m->l.run, 1, __ATOMIC_SEQ_CST); while (__atomic_load_n(&m->l.run, __ATOMIC_SEQ_CST)) once(&m->l, -1); return 0; }
static void stop_(void *o, int x) { ((Loop *)o)->run = 0; }
int pw_main_loop_quit(struct pw_main_loop *m) { later(&m->l, stop_, &m->l, 0); return 0; }
void pw_main_loop_add_listener(struct pw_main_loop *m, struct spa_hook *h, const struct pw_main_loop_events *e, void *d) { spa_zero(*h); spa_list_init(&h->link); }
void pw_main_loop_destroy(struct pw_main_loop *m) { if (m) loop_end(&m->l), free(m); }
static void *thread_(void *o) { Loop *l = o; pthread_mutex_lock(&l->lk); while (l->run) once(l, -1); pthread_mutex_unlock(&l->lk); return 0; }
struct pw_thread_loop *pw_thread_loop_new(const char *n, const struct spa_dict *p) { struct pw_thread_loop *t = malloc(sizeof *t); if (t) loop_init(&t->l, n), t->l.threaded = 1; return t; }
struct pw_loop *pw_thread_loop_get_loop(struct pw_thread_loop *t) { return &t->l.pub; }
int pw_thread_loop_start(struct pw_thread_loop *t) { if (t->l.started) return 0; t->l.run = 1; if (pthread_create(&t->l.th, 0, thread_, &t->l)) return -errno; pthread_setname_np(t->l.th, "silden-share"); t->l.started = 1; return 0; }
void pw_thread_loop_stop(struct pw_thread_loop *t) { if (!t->l.started) return; later(&t->l, stop_, &t->l, 0); pthread_join(t->l.th, 0); t->l.started = 0; }
void pw_thread_loop_destroy(struct pw_thread_loop *t) { if (!t) return; pw_thread_loop_stop(t); loop_end(&t->l); free(t); }
void pw_thread_loop_add_listener(struct pw_thread_loop *t, struct spa_hook *h, const struct pw_thread_loop_events *e, void *d) { spa_zero(*h); spa_list_init(&h->link); }
void pw_thread_loop_lock(struct pw_thread_loop *t) { pthread_mutex_lock(&t->l.lk); }
void pw_thread_loop_unlock(struct pw_thread_loop *t) { pthread_mutex_unlock(&t->l.lk); }
void pw_thread_loop_wait(struct pw_thread_loop *t) { pthread_cond_wait(&t->l.cond, &t->l.lk); }
int pw_thread_loop_get_time(struct pw_thread_loop *t, struct timespec *a, int64_t more) { clock_gettime(CLOCK_REALTIME, a); a->tv_sec += more / 1000000000; a->tv_nsec += more % 1000000000; if (a->tv_nsec >= 1000000000) a->tv_sec++, a->tv_nsec -= 1000000000; return 0; }
int pw_thread_loop_timed_wait_full(struct pw_thread_loop *t, const struct timespec *a) { return -pthread_cond_timedwait(&t->l.cond, &t->l.lk, a); }
int pw_thread_loop_timed_wait(struct pw_thread_loop *t, int sec) { struct timespec a; pw_thread_loop_get_time(t, &a, sec * 1000000000ll); return pw_thread_loop_timed_wait_full(t, &a); }
void pw_thread_loop_signal(struct pw_thread_loop *t, bool wait) { pthread_cond_broadcast(&t->l.cond); }
void pw_thread_loop_accept(struct pw_thread_loop *t) {}
bool pw_thread_loop_in_thread(struct pw_thread_loop *t) { return t->l.started && pthread_equal(pthread_self(), t->l.th); }

/* ---- words with their values ---- */
typedef struct { struct pw_properties p; struct spa_dict_item *it; uint32_t n, cap; } Props;
static void sync_(Props *q) { q->p.dict = SPA_DICT_INIT(q->it, q->n); }
int pw_properties_set(struct pw_properties *p, const char *k, const char *v) { Props *q = (Props *)p; uint32_t i; if (!k || !*k) return 0; for (i = 0; i < q->n && strcmp(q->it[i].key, k); i++); if (i < q->n) { free((void *)q->it[i].value); if (v) { q->it[i].value = strdup(v); return 1; } free((void *)q->it[i].key); q->it[i] = q->it[--q->n]; sync_(q); return 1; } if (!v) return 0; if (q->n == q->cap) { q->cap = q->cap * 2 + 8; q->it = realloc(q->it, q->cap * sizeof *q->it); } q->it[q->n++] = SPA_DICT_ITEM_INIT(strdup(k), strdup(v)); sync_(q); return 1; }
int pw_properties_setf(struct pw_properties *p, const char *k, const char *f, ...) { char b[1000]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); return pw_properties_set(p, k, b); }
const char *pw_properties_get(const struct pw_properties *p, const char *k) { const Props *q = (const Props *)p; uint32_t i; if (q) for (i = 0; i < q->n; i++) if (!strcmp(q->it[i].key, k)) return q->it[i].value; return 0; }
static struct pw_properties *props_(void) { Props *q = calloc(1, sizeof *q); if (q) sync_(q); return (struct pw_properties *)q; }
struct pw_properties *pw_properties_new(const char *k, ...) { struct pw_properties *p = props_(); va_list a; va_start(a, k); while (p && k) { pw_properties_set(p, k, va_arg(a, const char *)); k = va_arg(a, const char *); } va_end(a); return p; }
int pw_properties_update(struct pw_properties *p, const struct spa_dict *d) { uint32_t i; int n = 0; if (d) for (i = 0; i < d->n_items; i++) n += pw_properties_set(p, d->items[i].key, d->items[i].value); return n; }
struct pw_properties *pw_properties_new_dict(const struct spa_dict *d) { struct pw_properties *p = props_(); if (p) pw_properties_update(p, d); return p; }
struct pw_properties *pw_properties_copy(const struct pw_properties *p) { return pw_properties_new_dict(p ? &p->dict : 0); }
/* "a=b c=d", which is all that is asked of it here */
struct pw_properties *pw_properties_new_string(const char *s) { struct pw_properties *p = props_(); char *t = strdup(s ? s : ""), *w, *e, *at = 0; for (w = strtok_r(t, " \t\n{}", &at); w; w = strtok_r(0, " \t\n{}", &at)) if ((e = strchr(w, '='))) *e = 0, pw_properties_set(p, w, e + 1); free(t); return p; }
void pw_properties_clear(struct pw_properties *p) { Props *q = (Props *)p; uint32_t i; for (i = 0; i < q->n; i++) free((void *)q->it[i].key), free((void *)q->it[i].value); q->n = 0; sync_(q); }
void pw_properties_free(struct pw_properties *p) { if (!p) return; pw_properties_clear(p); free(((Props *)p)->it); free(p); }

/* ---- who is asked: context, core, and the things one could find there, of which there are none ---- */
struct pw_context { Loop *l; struct pw_properties *p; };
typedef struct Proxy { struct spa_interface iface; struct spa_hook_list hooks, obj; Loop *l; int fd, core; } Proxy;
void pw_init(int *c, char ***v) {} void pw_deinit(void) {} const char *pw_get_library_version(void) { return "1.4.2"; } bool pw_check_library_version(int a, int b, int c) { return a < 1 || (a == 1 && (b < 4 || (b == 4 && c <= 2))); }
struct pw_context *pw_context_new(struct pw_loop *l, struct pw_properties *p, size_t user) { struct pw_context *c = calloc(1, sizeof *c + user); if (c) c->l = (Loop *)l, c->p = p ? p : props_(); return c; }
void pw_context_destroy(struct pw_context *c) { if (c) pw_properties_free(c->p), free(c); }
const struct pw_properties *pw_context_get_properties(struct pw_context *c) { return c->p; } int pw_context_update_properties(struct pw_context *c, const struct spa_dict *d) { return pw_properties_update(c->p, d); } void *pw_context_get_user_data(struct pw_context *c) { return c + 1; } struct pw_loop *pw_context_get_main_loop(struct pw_context *c) { return &c->l->pub; }
static void t_done(void *o, int seq) { spa_hook_list_call(&((Proxy *)o)->obj, struct pw_core_events, done, 0, PW_ID_CORE, seq); }
static void t_info(void *o, int x) { static const struct spa_dict none; struct pw_core_info i = { .id = PW_ID_CORE, .cookie = 1, .user_name = "silden", .host_name = "sildenOS", .version = "1.4.2", .name = "sildenOS", .change_mask = PW_CORE_CHANGE_MASK_ALL, .props = (struct spa_dict *)&none }; spa_hook_list_call(&((Proxy *)o)->obj, struct pw_core_events, info, 0, &i); }
static int m_listen(void *o, struct spa_hook *h, const struct pw_core_events *e, void *d) { Proxy *p = o; spa_hook_list_append(&p->obj, h, e, d); if (p->core) later(p->l, t_info, p, 0); return 0; }
static int m_hello(void *o, uint32_t v) { return 0; } static int m_sync(void *o, uint32_t id, int seq) { Proxy *p = o; static int k; int s = SPA_RESULT_RETURN_ASYNC(++k & 0xffff); later(p->l, t_done, p, s); return s; } static int m_pong(void *o, uint32_t id, int seq) { return 0; } static int m_error(void *o, uint32_t id, int seq, int r, const char *m) { return 0; }
static Proxy *proxy_(Loop *l, const char *type, uint32_t v, const void *m, size_t user) { Proxy *p = calloc(1, sizeof *p + user); if (!p) return 0; p->iface = SPA_INTERFACE_INIT(type, v, m, p); spa_hook_list_init(&p->hooks); spa_hook_list_init(&p->obj); p->l = l; p->fd = -1; return p; }
static int r_listen(void *o, struct spa_hook *h, const struct pw_registry_events *e, void *d) { spa_hook_list_append(&((Proxy *)o)->obj, h, e, d); return 0; } static void *r_bind(void *o, uint32_t id, const char *t, uint32_t v, size_t n) { errno = ENOENT; return 0; } static int r_destroy(void *o, uint32_t id) { return -ENOENT; }
static const struct pw_registry_methods r_m = { PW_VERSION_REGISTRY_METHODS, r_listen, r_bind, r_destroy };
static struct pw_registry *m_registry(void *o, uint32_t v, size_t n) { return (struct pw_registry *)proxy_(((Proxy *)o)->l, PW_TYPE_INTERFACE_Registry, PW_VERSION_REGISTRY, &r_m, n); }
static void *m_create(void *o, const char *f, const char *t, uint32_t v, const struct spa_dict *d, size_t n) { errno = ENOENT; return 0; }
void pw_proxy_destroy(struct pw_proxy *x) { Proxy *p = (Proxy *)x; if (!p) return; forget(p->l, p); spa_hook_list_call(&p->hooks, struct pw_proxy_events, destroy, 0); spa_hook_list_clean(&p->hooks); spa_hook_list_clean(&p->obj); if (p->fd >= 0) close(p->fd); free(p); }
static int m_destroy(void *o, void *p) { pw_proxy_destroy(p); return 0; }
static const struct pw_core_methods m_m = { PW_VERSION_CORE_METHODS, m_listen, m_hello, m_sync, m_pong, m_error, m_registry, m_create, m_destroy };
struct pw_core *pw_context_connect_fd(struct pw_context *c, int fd, struct pw_properties *p, size_t user) { Proxy *q = proxy_(c->l, PW_TYPE_INTERFACE_Core, PW_VERSION_CORE, &m_m, user); pw_properties_free(p); if (!q) { close(fd); return 0; } q->fd = fd; q->core = 1; SAY("connected"); return (struct pw_core *)q; }
struct pw_core *pw_context_connect(struct pw_context *c, struct pw_properties *p, size_t user) { pw_properties_free(p); errno = EHOSTDOWN; return 0; }      /* there is no server that one could reach by itself */
struct pw_core *pw_context_connect_self(struct pw_context *c, struct pw_properties *p, size_t user) { return pw_context_connect(c, p, user); }
int pw_core_disconnect(struct pw_core *c) { pw_proxy_destroy((struct pw_proxy *)c); return 0; }
void pw_proxy_add_listener(struct pw_proxy *p, struct spa_hook *h, const struct pw_proxy_events *e, void *d) { spa_hook_list_append(&((Proxy *)p)->hooks, h, e, d); } void pw_proxy_add_object_listener(struct pw_proxy *p, struct spa_hook *h, const void *e, void *d) { spa_hook_list_append(&((Proxy *)p)->obj, h, e, d); }
int pw_proxy_sync(struct pw_proxy *p, int seq) { return m_sync(p, 0, seq); } uint32_t pw_proxy_get_id(struct pw_proxy *p) { return 0; } uint32_t pw_proxy_get_bound_id(struct pw_proxy *p) { return SPA_ID_INVALID; } const char *pw_proxy_get_type(struct pw_proxy *p, uint32_t *v) { if (v) *v = ((Proxy *)p)->iface.version; return ((Proxy *)p)->iface.type; } void *pw_proxy_get_user_data(struct pw_proxy *p) { return (Proxy *)p + 1; }
/* what one is told about things on a server: nobody is told anything here */
struct pw_node_info *pw_node_info_update(struct pw_node_info *i, const struct pw_node_info *u) { return i; } void pw_node_info_free(struct pw_node_info *i) {} void pw_client_info_free(struct pw_client_info *i) {} void pw_device_info_free(struct pw_device_info *i) {} void pw_factory_info_free(struct pw_factory_info *i) {} void pw_link_info_free(struct pw_link_info *i) {} void pw_module_info_free(struct pw_module_info *i) {} void pw_port_info_free(struct pw_port_info *i) {}

/* ---- the picture ---- */
typedef struct { struct pw_buffer pub; struct spa_buffer b; struct spa_data d; struct spa_chunk c; int state; } Buf; enum { FREE, READY, OUT };      /* OUT: the program has it */
struct pw_stream { struct spa_hook_list hooks; Proxy *core; Loop *l; char name[80]; struct pw_properties *p; enum pw_stream_state st; char err[120]; volatile uint32_t *h; size_t len; int w, h_, by, sw, sh, fps, active, kind, have, asked; uint32_t fmt, last; Buf buf[NBUF]; Src *timer; unsigned order, ord[NBUF]; uint64_t n; };
static void state_(struct pw_stream *s, enum pw_stream_state to, const char *why) { enum pw_stream_state was = s->st; if (was == to) return; s->st = to; snprintf(s->err, sizeof s->err, "%s", why ? why : ""); SAY("%s", pw_stream_state_as_string(to)); spa_hook_list_call(&s->hooks, struct pw_stream_events, state_changed, 0, was, to, why ? s->err : 0); }
static void t_state(void *o, int to) { state_(o, to, to == PW_STREAM_STATE_ERROR ? "the screen cannot be shown in any form that is asked for" : 0); }
static void buffers(struct pw_stream *s, int make) {
    int i; size_t n = (size_t)s->w * s->h_ * 4; for (i = 0; i < NBUF; i++) { Buf *b = &s->buf[i]; if (!make) { if (s->have) { spa_hook_list_call(&s->hooks, struct pw_stream_events, remove_buffer, 0, &b->pub); if (b->d.data) munmap(b->d.data, n); if (b->d.fd >= 0) close((int)b->d.fd); } memset(b, 0, sizeof *b); b->d.fd = -1; continue; }
        memset(b, 0, sizeof *b); b->d.fd = s->kind == SPA_DATA_MemFd ? memfd_create("silden-share", MFD_CLOEXEC) : -1; if (b->d.fd >= 0 && ftruncate((int)b->d.fd, (off_t)n)) { close((int)b->d.fd); b->d.fd = -1; } b->d.data = mmap(0, n, PROT_READ | PROT_WRITE, b->d.fd >= 0 ? MAP_SHARED : MAP_PRIVATE | MAP_ANONYMOUS, (int)b->d.fd, 0); if (b->d.data == MAP_FAILED) b->d.data = 0;
        b->d.type = b->d.fd >= 0 ? SPA_DATA_MemFd : SPA_DATA_MemPtr; b->d.flags = SPA_DATA_FLAG_READABLE | SPA_DATA_FLAG_WRITABLE | SPA_DATA_FLAG_MAPPABLE; b->d.maxsize = (uint32_t)n; b->d.chunk = &b->c; b->b.n_datas = 1; b->b.datas = &b->d; b->pub.buffer = &b->b; spa_hook_list_call(&s->hooks, struct pw_stream_events, add_buffer, 0, &b->pub); }
    s->have = make;
}
/* by: so many pixels of the screen, each way, become one: their mean */
static void frame(struct pw_stream *s, Buf *b) {
    const uint32_t *p = (const uint32_t *)s->h + 1024; int x, y, turn = s->fmt == SPA_VIDEO_FORMAT_RGBx || s->fmt == SPA_VIDEO_FORMAT_RGBA;
    for (y = 0; y < s->h_; y++) { uint32_t *d = (uint32_t *)b->d.data + (size_t)y * s->w; const uint32_t *a = p + (size_t)y * s->by * s->sw;
        if (s->by == 1) for (x = 0; x < s->w; x++) d[x] = a[x] | 0xff000000u; else if (s->by == 2) { const uint32_t *c = a + s->sw; for (x = 0; x < s->w; x++) { uint32_t i = a[2 * x], j = a[2 * x + 1], k = c[2 * x], l = c[2 * x + 1], rb = (i & 0xff00ff) + (j & 0xff00ff) + (k & 0xff00ff) + (l & 0xff00ff), g = (i & 0xff00) + (j & 0xff00) + (k & 0xff00) + (l & 0xff00); d[x] = (rb >> 2 & 0xff00ff) | (g >> 2 & 0xff00) | 0xff000000u; } }
        else for (x = 0; x < s->w; x++) d[x] = a[x * s->by] | 0xff000000u;
        if (turn) for (x = 0; x < s->w; x++) d[x] = (d[x] & 0xff00ff00u) | (d[x] >> 16 & 255) | (d[x] & 255) << 16; }
    b->c.offset = 0; b->c.size = b->d.maxsize; b->c.stride = s->w * 4; b->c.flags = 0; b->pub.size = (uint64_t)s->w * s->h_; b->pub.time = (uint64_t)now_();
}
static void tick(void *o, uint64_t x) {
    struct pw_stream *s = o; int i; uint32_t q; if (!s->active || s->st != PW_STREAM_STATE_STREAMING || !s->h || !s->h[4]) return; q = s->h[1]; if (q == s->last && s->n) return; for (i = 0; i < NBUF && s->buf[i].state != FREE; i++); if (i == NBUF || !s->buf[i].d.data) return;
    s->last = q; frame(s, &s->buf[i]); s->buf[i].state = READY; s->ord[i] = ++s->order; if (!s->n++) SAY("the first picture, %dx%d", s->w, s->h_); spa_hook_list_call(&s->hooks, struct pw_stream_events, process, 0);
}
static void t_format(void *o, int again) {
    struct pw_stream *s = o; uint8_t b[1024]; struct spa_pod_builder p = SPA_POD_BUILDER_INIT(b, sizeof b); struct spa_video_info_raw i; struct spa_pod *f; struct timespec t; memset(&i, 0, sizeof i); i.format = s->fmt; i.size = SPA_RECTANGLE((uint32_t)s->w, (uint32_t)s->h_); i.framerate = SPA_FRACTION(0, 1); i.max_framerate = SPA_FRACTION((uint32_t)s->fps, 1);
    f = spa_format_video_raw_build(&p, SPA_PARAM_Format, &i); SAY("%dx%d of %dx%d, %d a second", s->w, s->h_, s->sw, s->sh, s->fps); spa_hook_list_call(&s->hooks, struct pw_stream_events, param_changed, 0, SPA_PARAM_Format, f); if (s->st == PW_STREAM_STATE_ERROR || s->st == PW_STREAM_STATE_UNCONNECTED) return; if (!s->have) buffers(s, 1);
    state_(s, PW_STREAM_STATE_PAUSED, 0); if (!s->timer) s->timer = (Src *)u_timer(s->l, tick, s); t.tv_sec = 0; t.tv_nsec = 1000000000 / s->fps; u_uptimer(s->l, &s->timer->s, &t, &t, false); if (s->active) state_(s, PW_STREAM_STATE_STREAMING, 0);
}
/* the best of what is asked for: bare pixels in the computer's memory. 1: there is something */
static int choose(struct pw_stream *s, const struct spa_pod **par, uint32_t n) {
    static const uint32_t good[] = { SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_BGRA, SPA_VIDEO_FORMAT_RGBx, SPA_VIDEO_FORMAT_RGBA }; uint32_t k, g, i, m, c; int found = 0;
    for (g = 0; g < 4 && !found; g++) for (k = 0; k < n && !found; k++) { const struct spa_pod_prop *q; const struct spa_pod *v; uint32_t *id; if (!par[k] || !spa_pod_is_object_type(par[k], SPA_TYPE_OBJECT_Format) || spa_pod_find_prop(par[k], 0, SPA_FORMAT_VIDEO_modifier) || !(q = spa_pod_find_prop(par[k], 0, SPA_FORMAT_VIDEO_format))) continue;
        v = spa_pod_get_values(&q->value, &m, &c); if (SPA_POD_TYPE(v) != SPA_TYPE_Id) continue; id = SPA_POD_BODY(v); for (i = 0; i < m; i++) if (id[i] == good[g]) found = 1; if (!found) continue; s->fmt = good[g]; s->fps = 0;
        for (i = 0; i < 2; i++) if ((q = spa_pod_find_prop(par[k], 0, i ? SPA_FORMAT_VIDEO_framerate : SPA_FORMAT_VIDEO_maxFramerate)) && !s->fps) { uint32_t j; struct spa_fraction *f; v = spa_pod_get_values(&q->value, &m, &c); if (SPA_POD_TYPE(v) != SPA_TYPE_Fraction) continue; f = SPA_POD_BODY(v); for (j = 0; j < m; j++) if (f[j].denom && (int)(f[j].num / f[j].denom) > s->fps) s->fps = (int)(f[j].num / f[j].denom); }
        if (!s->fps) s->fps = 30; if (s->fps > 60) s->fps = 60; if (s->fps < 5) s->fps = 5; }
    return found;
}
const char *pw_stream_state_as_string(enum pw_stream_state s) { switch (s) { case PW_STREAM_STATE_ERROR: return "error"; case PW_STREAM_STATE_UNCONNECTED: return "unconnected"; case PW_STREAM_STATE_CONNECTING: return "connecting"; case PW_STREAM_STATE_PAUSED: return "paused"; case PW_STREAM_STATE_STREAMING: return "streaming"; } return "invalid-state"; }
struct pw_stream *pw_stream_new(struct pw_core *c, const char *n, struct pw_properties *p) { struct pw_stream *s = calloc(1, sizeof *s); int i; if (!s) return 0; spa_hook_list_init(&s->hooks); s->core = (Proxy *)c; s->l = s->core->l; snprintf(s->name, sizeof s->name, "%s", n ? n : ""); s->p = p ? p : props_(); s->st = PW_STREAM_STATE_UNCONNECTED; s->active = 1; s->kind = SPA_DATA_MemFd; for (i = 0; i < NBUF; i++) s->buf[i].d.fd = -1; return s; }
void pw_stream_add_listener(struct pw_stream *s, struct spa_hook *h, const struct pw_stream_events *e, void *d) { spa_hook_list_append(&s->hooks, h, e, d); }
int pw_stream_connect(struct pw_stream *s, enum pw_direction dir, uint32_t to, enum pw_stream_flags fl, const struct spa_pod **par, uint32_t n) {
    uint32_t *h; if (dir != PW_DIRECTION_INPUT || s->core->fd < 0) return -ENOENT; if (s->h) return -EBUSY; h = mmap(0, 4096, PROT_READ, MAP_SHARED, s->core->fd, 0); if (h == MAP_FAILED) { SAY("the screen cannot be reached"); return -errno; } if (h[0] != 0x31524853 || !h[2] || !h[3] || h[2] > 16384 || h[3] > 16384) { munmap(h, 4096); return -EINVAL; }
    s->sw = (int)h[2]; s->sh = (int)h[3]; munmap(h, 4096); s->len = (4096 + (size_t)s->sw * s->sh * 4 + 4095) & ~(size_t)4095; h = mmap(0, s->len, PROT_READ, MAP_SHARED, s->core->fd, 0); if (h == MAP_FAILED) return -errno; s->h = h; for (s->by = 1; s->sw / s->by > WIDEST; s->by++); s->w = s->sw / s->by & ~1; s->h_ = s->sh / s->by & ~1; s->active = !(fl & PW_STREAM_FLAG_INACTIVE); s->n = 0;
    later(s->l, t_state, s, PW_STREAM_STATE_CONNECTING); if (!choose(s, par, n)) later(s->l, t_state, s, PW_STREAM_STATE_ERROR); else later(s->l, t_format, s, 0); return 0;
}
int pw_stream_update_params(struct pw_stream *s, const struct spa_pod **par, uint32_t n) {
    uint32_t k; int fm = 0; for (k = 0; k < n; k++) { const struct spa_pod_prop *q; if (!par[k]) continue; if (spa_pod_is_object_type(par[k], SPA_TYPE_OBJECT_Format)) fm = 1; if (spa_pod_is_object_type(par[k], SPA_TYPE_OBJECT_ParamBuffers) && !s->have && (q = spa_pod_find_prop(par[k], 0, SPA_PARAM_BUFFERS_dataType))) { uint32_t m, c; const struct spa_pod *v = spa_pod_get_values(&q->value, &m, &c); int32_t all = m && SPA_POD_TYPE(v) == SPA_TYPE_Int ? *(int32_t *)SPA_POD_BODY(v) : 0; if (all && !(all & 1 << SPA_DATA_MemFd) && all & 1 << SPA_DATA_MemPtr) s->kind = SPA_DATA_MemPtr; } }
    if (fm && choose(s, par, n)) later(s->l, t_format, s, 1); return 0;      /* another speed is wished for */
}
struct pw_buffer *pw_stream_dequeue_buffer(struct pw_stream *s) { int i, b = -1; for (i = 0; i < NBUF; i++) if (s->buf[i].state == READY && (b < 0 || s->ord[i] < s->ord[b])) b = i; if (b < 0) { errno = EPIPE; return 0; } s->buf[b].state = OUT; return &s->buf[b].pub; }
int pw_stream_queue_buffer(struct pw_stream *s, struct pw_buffer *b) { ((Buf *)b)->state = FREE; return 0; } int pw_stream_return_buffer(struct pw_stream *s, struct pw_buffer *b) { return pw_stream_queue_buffer(s, b); }
int pw_stream_disconnect(struct pw_stream *s) { forget(s->l, s); if (s->timer) u_destroy(s->l, &s->timer->s), s->timer = 0; if (s->have) buffers(s, 0); if (s->h) munmap((void *)s->h, s->len); s->h = 0; state_(s, PW_STREAM_STATE_UNCONNECTED, 0); return 0; }
void pw_stream_destroy(struct pw_stream *s) { if (!s) return; spa_hook_list_call(&s->hooks, struct pw_stream_events, destroy, 0); pw_stream_disconnect(s); spa_hook_list_clean(&s->hooks); pw_properties_free(s->p); free(s); }
int pw_stream_set_active(struct pw_stream *s, bool on) { s->active = on; if (s->st >= PW_STREAM_STATE_PAUSED) later(s->l, t_state, s, on ? PW_STREAM_STATE_STREAMING : PW_STREAM_STATE_PAUSED); return 0; }
enum pw_stream_state pw_stream_get_state(struct pw_stream *s, const char **e) { if (e) *e = s->err; return s->st; } uint32_t pw_stream_get_node_id(struct pw_stream *s) { return s->h ? 1 : SPA_ID_INVALID; } const char *pw_stream_get_name(struct pw_stream *s) { return s->name; } const struct pw_properties *pw_stream_get_properties(struct pw_stream *s) { return s->p; } int pw_stream_update_properties(struct pw_stream *s, const struct spa_dict *d) { return pw_properties_update(s->p, d); } struct pw_core *pw_stream_get_core(struct pw_stream *s) { return (struct pw_core *)s->core; }
int pw_stream_flush(struct pw_stream *s, bool drain) { return 0; } int pw_stream_set_control(struct pw_stream *s, uint32_t id, uint32_t n, float *v, ...) { return -ENOTSUP; } int pw_stream_set_error(struct pw_stream *s, int r, const char *f, ...) { later(s->l, t_state, s, PW_STREAM_STATE_ERROR); return r; }
int pw_stream_get_time_n(struct pw_stream *s, struct pw_time *t, size_t n) { memset(t, 0, n); t->now = now_(); return 0; } bool pw_stream_is_driving(struct pw_stream *s) { return false; } int pw_stream_trigger_process(struct pw_stream *s) { return -ENOTSUP; }
