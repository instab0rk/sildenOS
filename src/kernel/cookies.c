/* Cookies (RFC 6265): what sites set with Set-Cookie and get back with every request, so logins, consent choices
 * and "you were here before" work. Cookies with an end date are kept in /silden/cookies.txt; the rest last until
 * the PC is switched off. A site can only set cookies for itself and its own subdomains. */
#ifndef COOKIE_TEST
#include "kernel.h"
#endif

typedef struct { char *name, *value, *domain, *path; i64 expires; u8 hostonly, secure, httponly; } Cookie;   /* expires 0: until switched off */
static Cookie *jar; static int njar, capjar, loaded, dirty;
#define MAXC 600

static i64 days_from(int y, int m, int d) { y -= m <= 2; { i64 era = (y >= 0 ? y : y - 399) / 400; int yoe = (int)(y - era * 400), doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy; return era * 146097 + doe - 719468; } }
static i64 now_s(void) { Clock c = now(); return days_from(c.year, c.month ? c.month : 1, c.day ? c.day : 1) * 86400 + c.hour * 3600 + c.min * 60 + c.sec; }
/* "Wed, 21 Oct 2026 07:28:00 GMT", also with dashes and two-digit years; 0 when it cannot be read */
static i64 parse_date(const char *s) {
    static const char *mon = "janfebmaraprmayjunjulaugsepoctnovdec"; int d = -1, m = -1, y = -1, hh = -1, mm = 0, ss = 0;
    while (*s) {
        if (isdigit((u8)*s)) {
            int v = 0, n = 0; const char *b = s; while (isdigit((u8)*s)) v = v * 10 + *s++ - '0', n++;
            if (*s == ':' && hh < 0) { hh = v; mm = atoi(s + 1); if ((s = strchr(s + 1, ':'))) ss = atoi(s + 1); else s = b + n; while (*s && *s != ' ') s++; }
            else if (n <= 2 && d < 0) d = v; else if (y < 0) y = n <= 2 ? (v < 70 ? 2000 + v : 1900 + v) : v;
        } else if (isalpha((u8)*s)) {
            char w[4] = { 0 }; int i; for (i = 0; i < 3 && isalpha((u8)s[i]); i++) w[i] = tolower(s[i]);
            if (i == 3 && m < 0) { const char *p = strstr(mon, w); if (p && (p - mon) % 3 == 0) m = (int)(p - mon) / 3 + 1; }
            while (isalpha((u8)*s)) s++;
        } else s++;
    }
    if (d < 1 || m < 1 || y < 1601 || hh < 0) return 0;
    return days_from(y, m, d) * 86400 + hh * 3600 + mm * 60 + ss;
}
/* public suffixes that have dots in them, the common ones: a site may not set cookies for all of e.g. "co.uk" */
static int public_suffix(const char *d) {
    static const char *ps[] = { "co.uk", "org.uk", "ac.uk", "gov.uk", "me.uk", "com.au", "net.au", "org.au", "co.nz", "co.jp", "ne.jp", "or.jp", "com.br", "com.cn", "co.in",
        "com.tr", "co.za", "com.mx", "com.ar", "co.kr", "com.sg", "com.hk", "github.io", "blogspot.com", "herokuapp.com", "co.no", "priv.no", "kommune.no", 0 };
    int i; if (!strchr(d, '.')) return 1;
    for (i = 0; ps[i]; i++) if (!stricmp(d, ps[i])) return 1;
    return 0;
}
static int numeric(const char *h) { for (; *h; h++) if (!isdigit((u8)*h) && *h != '.') return 0; return 1; }
static int domain_match(const char *host, const char *dom) {
    size_t h = strlen(host), d = strlen(dom);
    if (!stricmp(host, dom)) return 1;
    return h > d && host[h - d - 1] == '.' && !stricmp(host + h - d, dom) && !numeric(host);
}
static void split_url(const char *url, char *host, int hn, char *path, int pn, int *https) {
    const char *h = strstr(url, "://"), *p, *e; int k;
    *https = !strnicmp(url, "https:", 6); h = h ? h + 3 : url;
    for (p = h; *p && *p != '/' && *p != '?' && *p != '#'; p++);
    for (e = h; e < p && *e != ':'; e++);
    k = (int)(e - h); if (k >= hn) k = hn - 1; memcpy(host, h, k); host[k] = 0; strlwr(host);
    for (e = p; *e && *e != '?' && *e != '#'; e++);
    k = (int)(e - p); if (k >= pn) k = pn - 1; if (k <= 0) { strcpy(path, "/"); return; } memcpy(path, p, k); path[k] = 0;
}
static void drop(int i) { Cookie *c = &jar[i]; free(c->name); free(c->value); free(c->domain); free(c->path); jar[i] = jar[--njar]; dirty = 1; }
static char *dupn(const char *s, int n) { char *p = malloc(n + 1); memcpy(p, s, n); p[n] = 0; return p; }

static void load(void) {
    char *t, *l, *z; loaded = 1;
    if (sys.safemode || !(t = read_file("/silden/cookies.txt", 0))) return;
    for (l = t; l && *l; l = z) {
        char *f[7]; int i;
        if ((z = strchr(l, '\n'))) *z++ = 0;
        for (i = 0; i < 7 && l; i++) { f[i] = l; if ((l = strchr(l, '\t'))) *l++ = 0; }
        if (i < 7 || njar >= MAXC) continue;
        if (njar == capjar) jar = realloc(jar, (capjar = capjar * 2 + 32) * sizeof *jar);
        jar[njar].domain = strdup(f[0]); jar[njar].hostonly = f[1][0] == '1'; jar[njar].path = strdup(f[2]); jar[njar].secure = f[3][0] & 1; jar[njar].httponly = f[3][0] >> 1 & 1;
        jar[njar].expires = strtoll(f[4], 0, 10); jar[njar].name = strdup(f[5]); jar[njar].value = strdup(f[6]); njar++;
    }
    free(t);
}
void cookies_save(void) {
    char *b; int i, n = 0, cap = 4096;
    if (!dirty || !loaded || sys.readonly) return;
    b = malloc(cap);
    for (i = 0; i < njar; i++) {
        Cookie *c = &jar[i]; int need = (int)(strlen(c->domain) + strlen(c->path) + strlen(c->name) + strlen(c->value)) + 40;
        if (!c->expires) continue;
        if (n + need > cap) b = realloc(b, cap = (n + need) * 2);
        n += snprintf(b + n, cap - n, "%s\t%d\t%s\t%d\t%lld\t%s\t%s\n", c->domain, c->hostonly, c->path, c->secure | c->httponly << 1, (long long)c->expires, c->name, c->value);
    }
    write_file("/silden/cookies.txt", b, n); free(b); dirty = 0;
}
/* one Set-Cookie header, for a page at url. script: it comes from document.cookie, which can neither make nor change the ones that are kept from scripts */
void cookie_put(const char *url, const char *line, int script);
void cookie_set(const char *url, const char *line) { cookie_put(url, line, 0); }
void cookie_put(const char *url, const char *line, int script) {
    int httponly = 0; char host[256], path[1024], *dom = 0, *pth = 0; int https, i, secure = 0, del = 0; i64 exp = 0, maxage = -1; const char *p = line, *eq, *end; Cookie c;
    if (!loaded) load();
    split_url(url, host, sizeof host, path, sizeof path, &https);
    while (*p == ' ') p++;
    end = p; while (*end && *end != ';') end++;
    eq = memchr(p, '=', end - p);
    if (!eq || eq == p || end - p > 4096) return;
    { const char *ne = eq; while (ne > p && ne[-1] == ' ') ne--; c.name = dupn(p, (int)(ne - p)); }
    { const char *v = eq + 1, *ve = end; while (*v == ' ') v++; while (ve > v && ve[-1] == ' ') ve--; if (ve - v >= 2 && *v == '"' && ve[-1] == '"') v++, ve--; c.value = dupn(v, (int)(ve - v)); }
    for (p = end; *p == ';'; ) {
        const char *a = ++p, *ae, *v = 0; char k[16]; int kn;
        while (*a == ' ') a++;
        for (ae = a; *ae && *ae != ';'; ae++);
        for (p = a; p < ae && *p != '='; p++);
        kn = (int)(p - a); while (kn && a[kn - 1] == ' ') kn--; if (kn > 15) kn = 15; memcpy(k, a, kn); k[kn] = 0;
        if (p < ae) { v = p + 1; while (*v == ' ') v++; }
        if (!stricmp(k, "domain") && v) { while (*v == '.') v++; free(dom); dom = dupn(v, (int)(ae - v)); while (*dom && dom[strlen(dom) - 1] == ' ') dom[strlen(dom) - 1] = 0; strlwr(dom); }
        else if (!stricmp(k, "path") && v && *v == '/') { free(pth); pth = dupn(v, (int)(ae - v)); }
        else if (!stricmp(k, "expires") && v) { char d[64]; int n = (int)(ae - v); if (n > 63) n = 63; memcpy(d, v, n); d[n] = 0; exp = parse_date(d); if (!exp) exp = 0; else if (exp <= now_s()) del = 1; }
        else if (!stricmp(k, "max-age") && v) { maxage = strtoll(v, 0, 10); }
        else if (!stricmp(k, "secure")) secure = 1; else if (!stricmp(k, "httponly")) httponly = 1;
        p = ae;
    }
    if (maxage >= 0) { del = maxage <= 0; exp = now_s() + maxage; }
    if ((secure && !https) || (httponly && script)) goto no;                                     /* only secure pages may set secure cookies */
    if (dom && *dom) { if (!domain_match(host, dom) || (public_suffix(dom) && stricmp(dom, host))) goto no; c.domain = dom; c.hostonly = 0; dom = 0; }
    else { c.domain = strdup(host); c.hostonly = 1; }
    if (pth) { c.path = pth; pth = 0; } else { char *s = strrchr(path, '/'); c.path = s && s != path ? dupn(path, (int)(s - path)) : strdup("/"); }
    c.secure = secure; c.expires = exp; c.httponly = httponly; if (script) for (i = 0; i < njar; i++) if (jar[i].httponly && !strcmp(jar[i].name, c.name) && !stricmp(jar[i].domain, c.domain) && !strcmp(jar[i].path, c.path)) { free(c.domain); free(c.path); goto no; }
    for (i = 0; i < njar; i++) if (!strcmp(jar[i].name, c.name) && !stricmp(jar[i].domain, c.domain) && !strcmp(jar[i].path, c.path)) { drop(i); break; }
    if (del) { free(c.name); free(c.value); free(c.domain); free(c.path); dirty = 1; free(dom); free(pth); return; }
    if (njar >= MAXC) { int o = 0; for (i = 1; i < njar; i++) if (jar[i].expires && (!jar[o].expires || jar[i].expires < jar[o].expires)) o = i; drop(o); }
    if (njar == capjar) jar = realloc(jar, (capjar = capjar * 2 + 32) * sizeof *jar);
    jar[njar++] = c; dirty = 1;
    free(dom); free(pth); return;
no:
    free(c.name); free(c.value); free(dom); free(pth);
}
/* the Cookie: header value for a request to url ("" if none) */
void cookie_list(const char *url, char *out, int n, int script);
void cookie_header(const char *url, char *out, int n) { cookie_list(url, out, n, 0); }
void cookie_list(const char *url, char *out, int n, int script) {
    char host[256], path[1024]; int https, i, j, o = 0, m = 0, *pick; i64 t = now_s();
    if (!loaded) load();
    split_url(url, host, sizeof host, path, sizeof path, &https); out[0] = 0;
    for (i = 0; i < njar; ) if (jar[i].expires && jar[i].expires <= t) drop(i); else i++;
    pick = malloc((njar + 1) * sizeof *pick);
    for (i = 0; i < njar; i++) {
        Cookie *c = &jar[i]; int pl = (int)strlen(c->path);
        if ((c->secure && !https) || (c->httponly && script)) continue;
        if (c->hostonly ? stricmp(host, c->domain) : !domain_match(host, c->domain)) continue;
        if (strncmp(path, c->path, pl) || (path[pl] && path[pl] != '/' && c->path[pl - 1] != '/')) continue;
        for (j = m++; j > 0 && strlen(jar[pick[j - 1]].path) < (size_t)pl; j--) pick[j] = pick[j - 1];   /* longer paths first */
        pick[j] = i;
    }
    for (i = 0; i < m; i++) {
        Cookie *c = &jar[pick[i]];
        if (o + (int)(strlen(c->name) + strlen(c->value)) + 3 >= n) break;
        o += snprintf(out + o, n - o, "%s%s=%s", o ? "; " : "", c->name, c->value);
    }
    free(pick);
}
#ifndef COOKIE_TEST
int c_cookies(int c, char **v) {
    int i, j, sites = 0;
    if (!loaded) load();
    if (c > 1 && !strcmp(v[1], "clear")) {
        int n0 = njar; for (i = 0; i < njar; ) if (c < 3 || domain_match(jar[i].domain, v[2]) || domain_match(v[2], jar[i].domain)) drop(i); else i++;
        dirty = 1; cookies_save(); { Entry *e; int k, m = list_dir("/silden/storage", &e), gone = 0; for (k = 0; k < m; k++) if (!e[k].dir && (c < 3 || strstr(e[k].name, v[2]))) { char f[300]; snprintf(f, sizeof f, "/silden/storage/%s", e[k].name); gone += remove_path(f); } if (m > 0) free(e); printf("%d cookies removed%s\n", n0 - njar, gone ? ", and what scripts had stored" : ""); } return 0;
    }
    if (c > 1) { printf("usage: cookies [clear [site]]\n"); return 1; }
    for (i = 0; i < njar; i++) {
        for (j = 0; j < i && stricmp(jar[j].domain, jar[i].domain); j++);
        if (j < i) continue;
        { int k, n = 0, keep = 0; for (k = i; k < njar; k++) if (!stricmp(jar[k].domain, jar[i].domain)) { n++; keep += jar[k].expires != 0; }
          printf("  %-40s %3d cookie%s%s\n", jar[i].domain, n, n == 1 ? "" : "s", keep ? "" : T_SUB "  (until switched off)" T_TEXT); sites++; }
    }
    printf("%d cookies from %d sites. " T_SUB "cookies clear [site] removes them." T_TEXT "\n", njar, sites);
    return 0;
}
#endif

/* do two addresses belong to the same site? (www.nrk.no and static.nrk.no do) */
static void site_of(const char *u, char *o) { char h[256], p[8], *e, *d; int s; split_url(u, h, sizeof h, p, sizeof p, &s); if (numeric(h)) { strcpy(o, h); return; } for (d = e = h + strlen(h); e > h; e--) if (e == h || e[-1] == '.') { if (*e && !public_suffix(e)) { d = e; break; } } if (d == h + strlen(h)) d = h; strcpy(o, d); }
int same_site(const char *a, const char *b) { char x[256], y[256]; site_of(a, x); site_of(b, y); return !strcmp(x, y); }
