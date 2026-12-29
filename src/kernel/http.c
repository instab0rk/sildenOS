/* Web client: http and https, redirects, chunked and compressed answers, cookies, forms.
 * Requests run in fibers (fiber.c), many at a time; connections are kept open for a while and used again. */
#include "net.h"
#include "fiber.h"
#include "http.h"
typedef struct Tls Tls;
i64 parse_date(const char *s); void clock_hint(i64 utc); void cookie_set(const char *url, const char *line); void cookie_header(const char *url, char *out, int n); void cookies_save(void);
int inflate_any(const u8 *in, size_t n, u8 **out, size_t *outn, size_t limit, char *why, int wn);
Tls *tls_open(Tcp **t, const char *host, int port, char *why, int n); int tls_write(Tls *s, const void *d, int n, char *why, int wn); int tls_read(Tls *s, void *d, int cap, char *why, int wn); void tls_free(Tls *s);

/* absolute address of a link found on page base */
void url_join(const char *base, const char *link, char *o, int n) {
    const char *h = strstr(base, "://"), *p, *q; char t[2048]; int k; char *hash;
    while (*link == ' ' || *link == '\n' || *link == '\t') link++;
    p = link; while (isalnum((u8)*p) || *p == '+' || *p == '-' || *p == '.') p++;
    if (*p == ':' && p > link) { snprintf(o, n, "%s", link); goto done; }
    if (!h) { snprintf(o, n, "%s", link); goto done; }
    if (link[0] == '/' && link[1] == '/') { snprintf(o, n, "%.*s%s", (int)(h - base + 1), base, link); goto done; }
    q = h + 3; while (*q && *q != '/' && *q != '?' && *q != '#') q++;       /* end of host */
    if (*link == '/') { snprintf(t, sizeof t, "%.*s%s", (int)(q - base), base, link); }
    else if (*link == '?' || !*link || *link == '#') { p = base; while (*p && *p != '#' && (*link != '?' || *p != '?')) p++; if (*link == '?') snprintf(t, sizeof t, "%.*s%s%s", (int)(p - base), base, *q == '/' ? "" : "/", link); else snprintf(t, sizeof t, "%.*s%s", (int)(p - base), base, link); }
    else { const char *e = q, *s = q; while (*e && *e != '?' && *e != '#') { if (*e == '/') s = e + 1; e++; } snprintf(t, sizeof t, "%.*s%s%s", (int)(s - base), base, s == q ? "/" : "", link); }
    /* remove ./ and ../ */
    k = (int)(q - base); { char *w = t + k, *r = t + k, *root = t + k; while (*r) { if (*r == '?' || *r == '#') { memmove(w, r, strlen(r) + 1); goto copy; } if (r[0] == '/' && r[1] == '.' && (r[2] == '/' || !r[2])) { r += 2; if (!*r) *w++ = '/'; continue; } if (r[0] == '/' && r[1] == '.' && r[2] == '.' && (r[3] == '/' || !r[3])) { r += 3; while (w > root && *--w != '/'); if (!*r) *w++ = '/'; continue; } *w++ = *r++; } *w = 0; }
copy:
    snprintf(o, n, "%s", t);
done:
    if ((hash = strchr(o, '#'))) *hash = 0;
}
/* ---- connections ---- */
typedef struct Conn { Tcp *t; Tls *s; char host[128]; int port, https, busy, uses, home; u64 idle; } Conn;
static Conn *pool[40];
static void conn_drop(Conn *c) { int i; for (i = 0; i < 40; i++) if (pool[i] == c) pool[i] = 0; if (c->s) tls_free(c->s); if (c->t) tcp_close(c->t); free(c); }
void http_tick(void) { int i; u64 t = ticks_ms(); for (i = 0; i < 40; i++) if (pool[i] && !pool[i]->busy && (t - pool[i]->idle > 25000 || !tcp_alive(pool[i]->t))) conn_drop(pool[i]); }
static Conn *conn_get(const char *host, int port, int https, int fresh, int home, char *why) {
    Conn *c; int i, slot = -1; http_tick();
    if (!fresh) for (i = 0; i < 40; i++) if ((c = pool[i]) && !c->busy && c->port == port && c->https == https && c->home == home && !stricmp(c->host, host)) { c->busy = 1; c->uses++; return c; }
    for (i = 0; i < 40; i++) if (!pool[i]) slot = i; if (slot < 0) for (i = 0; i < 40; i++) if (!pool[i]->busy) { conn_drop(pool[i]); slot = i; break; }
    if (slot < 0) { strcpy(why, "too many connections"); return 0; }
    c = calloc(1, sizeof *c); snprintf(c->host, sizeof c->host, "%s", host); c->port = port; c->https = https; c->busy = 1; c->home = home; pool[slot] = c;            /* home: never used again for a web page */
    if (!(c->t = home ? tcp_open_home(host, port) : tcp_open(host, port))) { snprintf(why, 160, "%s", net_error()); conn_drop(c); return 0; }
    if (https && !(c->s = tls_open(&c->t, host, port, why, 160))) { conn_drop(c); return 0; }
    return c;
}
static int rd(Conn *c, void *b, int n, char *why) { return c->s ? tls_read(c->s, b, n, why, 160) : tcp_recv(c->t, b, n, 15000); }
static char *hdr(const char *h, const char *name, char *o, int n) {
    int k = strlen(name); const char *p = h; o[0] = 0;
    while ((p = strchr(p, '\n'))) { p++; if (!strnicmp(p, name, k) && p[k] == ':') { int i = 0; for (p += k + 1; *p == ' '; p++); while (*p && *p != '\r' && *p != '\n' && i < n - 1) o[i++] = *p++; o[i] = 0; return o; } }
    return 0;
}
static void set_cookies(const char *h, const char *url) {          /* every Set-Cookie line of an answer */
    const char *p = h; char v[4200];
    while ((p = strchr(p, '\n'))) { int i = 0; p++; if (strnicmp(p, "Set-Cookie:", 11)) continue; for (p += 11; *p == ' '; p++); while (*p && *p != '\r' && *p != '\n' && i < (int)sizeof v - 1) v[i++] = *p++; v[i] = 0; cookie_set(url, v); }
}
void http_free(Http *r) { free(r->data); r->data = 0; r->len = 0; }

/* ---- unpacking: on another core when it is much ---- */
typedef struct { const u8 *in; size_t n, on; u8 *out; int how; char why[80]; } Unz;
static int unz_(void *a) { Unz *u = a; if (u->how == 2) { int k; u->out = brotli(u->in, (int)u->n, &k, 64 << 20); u->on = k; if (!u->out) strcpy(u->why, "the compressed page is damaged"); return u->out != 0; } return inflate_any(u->in, u->n, &u->out, &u->on, 64 << 20, u->why, sizeof u->why); }

/* ---- one question, one answer. 0: failed, 1: fine, 2: the connection had gone, try a new one ---- */
static int one(HReq *q, const char *url, const char *post, Http *r, char *loc, int fresh) {
    int https = !strnicmp(url, "https://", 8), port = https ? 443 : 80, n, got = 0, cap = 32768, chunked = 0, i, packed = 0, keep = 1, hl = 0; const char *h, *p; char host[256], *b, *e, v[300], *rq, ck[4096]; i64 clen = -1; u64 shown = 0; Conn *c;
    loc[0] = 0; r->error[0] = 0;
    if (!https && strnicmp(url, "http://", 7)) { snprintf(r->error, 160, "not a web address: %.80s", url); return 0; }
    h = url + (https ? 8 : 7); for (p = h; *p && *p != '/' && *p != '?'; p++);
    if (p - h > 120 || p == h) { strcpy(r->error, "bad address"); return 0; }
    memcpy(host, h, p - h); host[p - h] = 0; if ((e = strchr(host, '@'))) { strcpy(r->error, "addresses with a user name are not supported"); return 0; }
    if ((e = strrchr(host, ':'))) *e = 0, port = atoi(e + 1);
    if (!(q->flags & H_QUIET)) { set_status(C_TEXT, "Connecting to %s ...", host); redraw(); }
    if (!(c = conn_get(host, port, https, fresh, (q->flags & H_HOME) != 0, r->error))) return 0;
    ck[0] = 0; if (!(q->flags & H_NOCOOKIE)) cookie_header(url, ck, sizeof ck);
    n = strlen(url) + strlen(host) + 900 + strlen(ck) + (post ? strlen(post) : 0) + (q->extra ? strlen(q->extra) : 0) + q->nbody; rq = malloc(n);
    if (q->method[0]) { n = snprintf(rq, n, "%s %s%s HTTP/1.1\r\nHost: %.*s\r\nUser-Agent: Mozilla/5.0 (sildenOS; x86_64) sildenWEB/" OS_VERSION "\r\nAccept-Encoding: gzip, deflate%s\r\nAccept-Language: en,nb;q=0.8,no;q=0.7\r\nConnection: keep-alive\r\n%s%s%s%s", q->method, *p == '/' ? "" : "/", p, (int)(p - h), h, brotli_ready() ? ", br" : "", ck[0] ? "Cookie: " : "", ck, ck[0] ? "\r\n" : "", q->extra ? q->extra : ""); if (q->body || (strcmp(q->method, "GET") && strcmp(q->method, "HEAD") && strcmp(q->method, "OPTIONS"))) n += sprintf(rq + n, "Content-Length: %d\r\n", q->nbody); n += sprintf(rq + n, "\r\n"); if (q->body) memcpy(rq + n, q->body, q->nbody), n += q->nbody; }
    else { n = snprintf(rq, n, "%s %s%s HTTP/1.1\r\nHost: %.*s\r\nUser-Agent: Mozilla/5.0 (sildenOS; x86_64) sildenWEB/" OS_VERSION "\r\nAccept: %s\r\n"
        "Accept-Encoding: gzip, deflate%s\r\nAccept-Language: en,nb;q=0.8,no;q=0.7\r\nConnection: keep-alive\r\n%s%s%s%s", post ? "POST" : "GET", *p == '/' ? "" : "/", p, (int)(p - h), h,
        q->accept ? q->accept : "text/html,application/xhtml+xml,text/plain;q=0.9,*/*;q=0.5", brotli_ready() ? ", br" : "", ck[0] ? "Cookie: " : "", ck, ck[0] ? "\r\n" : "", q->extra ? q->extra : "");
    if (post) n += sprintf(rq + n, "%sContent-Length: %d\r\n\r\n%s", q->extra && strstr(q->extra, "Content-Type:") ? "" : "Content-Type: application/x-www-form-urlencoded\r\n", (int)strlen(post), post); else n += sprintf(rq + n, "\r\n"); }
    i = c->s ? tls_write(c->s, rq, n, r->error, 160) : tcp_send(c->t, rq, n); free(rq);
    if (i < 0) { int old = c->uses; conn_drop(c); if (old) return 2; if (!r->error[0]) snprintf(r->error, 160, "%s closed the connection", host); return 0; }
    b = malloc(cap + 1);
    while (!hl) {                                                   /* the head */
        n = rd(c, b + got, cap - got, r->error);
        if (n <= 0) { int old = c->uses; conn_drop(c); free(b); if (old && !got && !fib_cancelled()) return 2; if (!r->error[0]) snprintf(r->error, 160, "%s sent no answer", host); return 0; }
        got += n; b[got] = 0; while ((e = strstr(b, "\r\n\r\n"))) { int st = (e = strchr(b, ' ')) ? atoi(e + 1) : 0; e = strstr(b, "\r\n\r\n"); if (st / 100 != 1) { hl = (int)(e + 4 - b); break; } got -= (int)(e + 4 - b); memmove(b, e + 4, got + 1); }      /* 103 Early Hints and the like are passed over */
        if (got == cap && !hl) { if (cap >= 1 << 20) { strcpy(r->error, "the site's answer makes no sense"); conn_drop(c); free(b); return 0; } b = realloc(b, (cap *= 2) + 1); } }
    b[hl - 4] = 0; if (q->flags & H_HEAD) free(q->head), q->head = strdup(b); r->status = (e = strchr(b, ' ')) ? atoi(e + 1) : 0; if (!strncmp(b, "HTTP/1.0", 8)) keep = 0;
    if (hdr(b, "Connection", v, 300)) { strlwr(v); if (strstr(v, "close")) keep = 0; }
    if (hdr(b, "Content-Length", v, 300)) clen = strtoll(v, 0, 10); if (hdr(b, "Transfer-Encoding", v, 300) && strstr(v, "hunked")) chunked = 1, clen = -1;
    hdr(b, "Content-Type", r->type, 64); q->fresh = 0; if (c->s && hdr(b, "Date", v, 300)) { i64 t = parse_date(v); if (t) clock_hint(t); }      /* only from a server that proved who it is */
    if (hdr(b, "Cache-Control", v, 300)) { strlwr(v); if (strstr(v, "no-store")) q->fresh = -1; else if ((e = strstr(v, "max-age="))) q->fresh = atoi(e + 8) + 1; }
    if (hdr(b, "Content-Encoding", v, 300) && stricmp(v, "identity")) {
        if (!stricmp(v, "gzip") || !stricmp(v, "x-gzip") || !stricmp(v, "deflate")) packed = 1; else if (!stricmp(v, "br") && brotli_ready()) packed = 2;
        else { snprintf(r->error, 160, "the site sent the page packed in a way sildenWEB cannot unpack (%s)", v); conn_drop(c); free(b); return 0; } }
    if (!(q->flags & H_NOCOOKIE)) set_cookies(b, url); if (r->status / 100 == 3) hdr(b, "Location", loc, 2000);
    { char *o; int on = 0, ocap = clen > 0 && clen < 64 << 20 ? (int)clen + 1 : 65536, end = 0, cut = 0, st = 0; i64 left = 0; int at = hl, have = got - hl;      /* the body: o. st: 0 a chunk's length comes, 1 its contents, 2 the line end behind it, 3 the lines after the last one */
      o = malloc(ocap + 1); if (r->status == 204 || r->status == 304 || clen == 0 || !strcmp(q->method, "HEAD")) end = 1; memmove(b, b + at, have); if (cap < 65536) b = realloc(b, (cap = 65536) + 1); q->size = (int)clen;
      for (;;) {
          at = 0;
          while (at < have && !end) {
              int k;
              if (chunked && st != 1) { char *z; if (st == 2) { if (have - at < 2) break; at += 2; st = 0; continue; } z = memchr(b + at, '\n', have - at); if (!z) break; k = (int)(z - (b + at)); if (st == 3) { if (k <= 1) end = 1; at += k + 1; continue; } left = strtoll(b + at, 0, 16); at += k + 1; if (left <= 0) st = 3; else st = 1; continue; }
              k = have - at; if (chunked && k > left) k = (int)left; if (clen >= 0 && k > clen - on) k = (int)(clen - on);
              if (on + k > ocap) { if (on + k > 64 << 20) { strcpy(r->error, "larger than 64 MB"); conn_drop(c); free(b); free(o); return 0; } while (ocap < on + k) ocap = ocap * 2; o = realloc(o, ocap + 1); }
              memcpy(o + on, b + at, k); on += k; at += k; if (chunked) { left -= k; if (!left) st = 2; } if (clen >= 0 && on >= clen) end = 1; }
          have -= at; if (have) memmove(b, b + at, have); q->got = on; if (end) break;
          n = rd(c, b + have, cap - have, r->error); if (n <= 0) { cut = n < 0 || chunked || clen >= 0; keep = 0; break; } have += n;
          if (!(q->flags & H_QUIET) && ticks_ms() - shown > 200) { if (clen > 0) set_status(C_TEXT, "%s  %d of %d KB", host, on >> 10, (int)(clen >> 10)); else set_status(C_TEXT, "%s  %d KB", host, on >> 10); redraw(); shown = ticks_ms(); } }
      free(b); r->error[0] = 0; if (cut) { if (clen > 0) snprintf(r->error, 160, "the connection was cut off after %d of %d KB", on >> 10, (int)(clen >> 10)); else if (chunked) strcpy(r->error, "the connection was cut off"); }
      if (keep && !have && end) c->busy = 0, c->idle = ticks_ms(); else conn_drop(c);
      o[on] = 0; r->data = o; r->len = on; }
    if (packed && r->len) {
        Unz u; static int once; u.in = (u8 *)r->data; u.n = r->len; u.how = packed; u.out = 0; u.why[0] = 0; i = r->len > 20000 && once ? fib_offload(unz_, &u) : unz_(&u); once = 1;
        free(r->data); r->data = 0; r->len = 0; if (i != 1) { snprintf(r->error, 160, "%s", u.why[0] ? u.why : "the page could not be unpacked"); return 0; }
        r->data = (char *)u.out; r->len = u.on;
    }
    return 1;
}
static void host_of(const char *u, char *o) { const char *h = strstr(u, "://"); int i = 0; h = h ? h + 3 : u; while (*h && *h != '/' && *h != '?' && i < 99) o[i++] = *h++; o[i] = 0; }
/* a name or number of the network at home, where a page from the internet has no business */
int at_home(const char *h) { int a = atoi(h), b = 0; const char *d = strchr(h, '.'), *e; if (d) b = atoi(d + 1); if (*h == '[' || !d || a == 127 && isdigit((u8)*h) || (isdigit((u8)*h) && (a == 10 || a == 0 || (a == 192 && b == 168) || (a == 169 && b == 254) || (a == 172 && b > 15 && b < 32)) && !strpbrk(h, "abcdefghijklmnopqrstuvwxyz"))) return 1; for (e = h; *e && *e != ':'; e++); for (d = e; d > h && d[-1] != '.'; d--); return !strnicmp(d, "local", 5) || !strnicmp(d, "lan", 3) || !strnicmp(d, "home", 4) || !strnicmp(d, "internal", 8) || !strnicmp(d, "localhost", 9); }
static int follow(HReq *q) {                                        /* with redirects */
    int i, k, ok, up = !strnicmp(q->url, "https://", 8); char *loc = malloc(2048), *cur = malloc(4100), *nx = malloc(4100); const char *post = q->post; Http *r = &q->r; char *h; snprintf(cur, 4100, "%s", q->url); if ((h = strchr(cur, '#'))) *h = 0;
    for (i = 0, ok = 0; i < 10; i++) {
        snprintf(r->url, sizeof r->url, "%s", cur); for (k = 0; k < 3 && (ok = one(q, cur, post, r, loc, k > 0)) == 2; k++); if (ok == 2) ok = 0, snprintf(r->error, 160, "the site keeps closing the connection");
        if (!ok || !loc[0] || (q->flags & H_STAY)) break;
        url_join(cur, loc, nx, 4100); ok = 0;
        if (q->flags & H_HOME) { char a[100], b[100]; host_of(cur, a); host_of(nx, b); if (strcmp(a, b)) q->flags &= ~H_HOME; }          /* sent on to another: no longer the device that was asked */
        if (q->method[0]) { char a[100], b[100]; host_of(cur, a); host_of(nx, b); if (((q->flags & H_NEAR) && strcmp(a, b)) || ((q->flags & H_PUBLIC) && at_home(b))) { http_free(r); strcpy(r->error, "sent on to a place where a script may not go"); break; } if (r->status == 303 || ((r->status == 301 || r->status == 302) && !strcmp(q->method, "POST"))) { if (strcmp(q->method, "HEAD")) strcpy(q->method, "GET"); free(q->body); q->body = 0; q->nbody = 0; } }
        if (up && strnicmp(nx, "https://", 8)) { if (!strnicmp(nx, "http://", 7)) { memmove(nx + 5, nx + 4, strlen(nx + 4) + 1); nx[4] = 's'; } else { http_free(r); strcpy(r->error, "the site tried to move you to an unencrypted page"); break; } }      /* back to http? Try the same address with https */
        if (!strnicmp(nx, "https://", 8)) up = 1; http_free(r); if (r->status != 307 && r->status != 308) post = 0; r->type[0] = 0; strcpy(cur, nx);
    }
    if (i == 10) strcpy(r->error, "too many redirects"), ok = 0; free(loc); free(cur); free(nx); return ok;
}

/* ---- things that pages share are kept for a while ---- */
typedef struct Kept { struct Kept *next; char *url, *data, type[64]; size_t n; u64 until, used; } Kept; static Kept *kept; static size_t kept_n;
#define KEEP_MAX (64u << 20)
static Kept *kept_find(const char *url) { Kept *k; for (k = kept; k; k = k->next) if (!strcmp(k->url, url)) return ticks_ms() < k->until ? k : 0; return 0; }
static void kept_add(HReq *q) {
    Kept *k, **p, **o; if (q->r.len > KEEP_MAX / 4 || q->fresh < 0) return; for (p = &kept; (k = *p); p = &k->next) if (!strcmp(k->url, q->url)) { *p = k->next; kept_n -= k->n; free(k->url); free(k->data); free(k); break; }
    while (kept && kept_n + q->r.len > KEEP_MAX) { for (o = p = &kept; *p; p = &(*p)->next) if ((*p)->used < (*o)->used) o = p; k = *o; *o = k->next; kept_n -= k->n; free(k->url); free(k->data); free(k); }
    k = calloc(1, sizeof *k); k->url = strdup(q->url); k->data = malloc(q->r.len + 1); memcpy(k->data, q->r.data, q->r.len + 1); k->n = q->r.len; strcpy(k->type, q->r.type); k->used = ticks_ms(); k->until = k->used + (u64)(q->fresh > 1 ? q->fresh > 86400 ? 86400 : q->fresh : 300) * 1000; k->next = kept; kept = k; kept_n += k->n;
}

/* ---- the queue ---- */
void http_drop(HReq *q); static HReq *rqs; static int nrun; static u64 cookies_at;
static void work(void *a) { HReq *q = a; q->ok = follow(q); if (q->ok && (q->flags & H_KEEP) && q->r.status == 200 && !q->r.error[0]) kept_add(q); nrun--; q->fib = 0; q->state = 2; }
static void broke(void *a) { HReq *q = a; if (q->state == 1) { nrun--; q->fib = 0; q->ok = 0; q->state = 2; strcpy(q->r.error, "stopped half-way"); } }
HReq *http_start(const char *url, const char *post, const char *extra, const char *accept, int flags) {
    HReq *q = calloc(1, sizeof *q), **p; Kept *k; q->url = strdup(url); if (post) q->post = strdup(post); if (extra) q->extra = strdup(extra); q->accept = accept; q->flags = flags;
    if ((flags & H_KEEP) && !(flags & H_RELOAD) && (k = kept_find(url))) { q->r.data = malloc(k->n + 1); memcpy(q->r.data, k->data, k->n + 1); q->r.len = k->n; strcpy(q->r.type, k->type); q->r.status = 200; snprintf(q->r.url, sizeof q->r.url, "%s", url); k->used = ticks_ms(); q->ok = 1; q->state = 2; return q; }
    for (p = &rqs; *p; p = &(*p)->next); *p = q; http_go(); return q;
}
HReq *http_ask(const char *method, const char *url, const char *head, const char *body, int n, int flags) {
    HReq *q = calloc(1, sizeof *q), **p; q->url = strdup(url); q->extra = strdup(head); snprintf(q->method, sizeof q->method, "%s", method); q->flags = flags | H_QUIET | H_HEAD; if (body) { q->body = malloc(n + 1); memcpy(q->body, body, n); q->nbody = n; } for (p = &rqs; *p; p = &(*p)->next); *p = q; http_go(); return q;
}
/* starts what is waiting: 16 at a time, 6 with the same site; the page itself and its style sheets before its pictures */
void http_go(void) {
    HReq *q, *b, **p; int turn;
    for (p = &rqs; (q = *p); ) if (q->state == 2) { *p = q->next; q->next = 0; if (q->flags & H_ORPHAN) http_drop(q); } else p = &q->next;
    for (turn = 0; turn < 32 && nrun < 16; turn++) {
        for (b = 0, q = rqs; q; q = q->next) if (!q->state && (!b || (q->flags & H_LATER) < (b->flags & H_LATER))) { char h[100], g[100]; HReq *o; int n = 0; host_of(q->url, h); for (o = rqs; o; o = o->next) if (o->state == 1) { host_of(o->url, g); n += !strcmp(g, h); } if (n < 6) b = q; }
        if (!b) break; b->state = 1; nrun++; b->fib = fib_go(work, b); if (b->fib) fib_dead(b->fib, broke); else { nrun--; b->state = 2; b->ok = 0; strcpy(b->r.error, "not enough memory"); } }
    { static u64 at; if (ticks_ms() - at > 1000) { at = ticks_ms(); http_tick(); if (!nrun && at - cookies_at > 3000) { cookies_at = at; cookies_save(); } } }
}
int http_active(void) { return nrun; }
void http_drop(HReq *q) {                                           /* finished, or not wanted any more */
    HReq **p; if (!q) return; if (q->state == 1) { fib_cancel(q->fib); q->flags |= H_ORPHAN; return; }
    for (p = &rqs; *p; p = &(*p)->next) if (*p == q) { *p = q->next; break; } http_free(&q->r); free(q->url); free(q->post); free(q->extra); free(q->body); free(q->head); free(q);
}
/* the simple way: wait for it. extra: more request lines, each ending in \r\n (or 0) */
int http_fetch_h(const char *url, const char *post, const char *extra, Http *r) {
    static HReq *mine; HReq *q; int ok; if (mine) { http_drop(mine); mine = 0; }                    /* the last one was interrupted */
    q = mine = http_start(url, post, extra, 0, 0);
    while (q->state != 2) { int k; net_tick(); net_poll(); k = fib_run(); http_go(); smp_serve(); check_break(); if (!k || smp_active()) drowse(k ? 150 : 1000); }
    ok = q->ok; *r = q->r; q->r.data = 0; q->r.len = 0; mine = 0; http_drop(q); cookies_save();
    if (!ok) set_status(C_BAD, "%s", r->error); else set_status(r->error[0] ? C_GW : C_OK, r->error[0] ? r->error : "Done: %d KB", (int)(r->len >> 10)); return ok;
}
int http_fetch(const char *url, const char *post, Http *r) { return http_fetch_h(url, post, 0, r); }
int c_get(int c, char **v) {
    Http r; char u[1100], f[600]; const char *n; char *q;
    if (c < 2) { printf("usage: get <address> [file]\n"); return 1; }
    snprintf(u, sizeof u, "%s%s", strstr(v[1], "://") ? "" : "https://", v[1]);
    if (!http_fetch(u, 0, &r)) { printf(T_BAD "%s" T_TEXT "\n", r.error); return 1; }
    if (c > 2) strcpy(f, v[2]); else { n = strrchr(u + 8, '/'); snprintf(f, sizeof f, "/home/downloads/%.200s", n && n[1] ? n + 1 : "index.html"); for (q = f + 16; *q; q++) if (strchr("?*:|<>\"\\&=%", *q)) *q = '_'; make_dir("/home/downloads"); }
    if (r.status != 200) printf(T_GW "the site answered with status %d" T_TEXT "\n", r.status);
    if (r.error[0]) printf(T_GW "%s" T_TEXT "\n", r.error);
    if (!write_file(f, r.data, r.len)) { printf(T_BAD "cannot write %s" T_TEXT "\n", f); http_free(&r); return 1; }
    printf("%s  %d bytes\n", f, (int)r.len); http_free(&r); return 0;
}
