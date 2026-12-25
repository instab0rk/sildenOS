/* the cookie jar (src/kernel/cookies.c): which cookies are kept, and which go back to which pages */
#define COOKIE_TEST
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <stdint.h>
#include <time.h>
typedef uint8_t u8; typedef int64_t i64;
typedef struct { int year, month, day, hour, min, sec; } Clock;
static struct { int safemode, readonly; } sys;
static Clock now(void) { time_t t = time(0); struct tm *g = gmtime(&t); Clock c = { g->tm_year + 1900, g->tm_mon + 1, g->tm_mday, g->tm_hour, g->tm_min, g->tm_sec }; return c; }
static char saved[65536]; static int has_saved;
static char *read_file(const char *p, size_t *n) { return has_saved ? strdup(saved) : 0; }
static int write_file(const char *p, const void *d, size_t n) { memcpy(saved, d, n); saved[n] = 0; has_saved = 1; return 1; }
#define stricmp strcasecmp
#define strnicmp strncasecmp
static char *strlwr(char *s) { char *p = s; for (; *p; p++) *p = tolower((u8)*p); return s; }
#include "../../src/kernel/cookies.c"
static int fails;
static void want(const char *url, const char *expect) {
    char h[2048]; cookie_header(url, h, sizeof h);
    if (strcmp(h, expect)) { printf("  FAIL  %s\n        sent:   \"%s\"\n        wanted: \"%s\"\n", url, h, expect); fails++; }
}
#define OK(what) do { int f0 = fails; what; } while (0)
int main(void) {
    int f;
    f = fails; cookie_set("https://www.example.com/a/b", "sid=123; Path=/; HttpOnly"); want("https://www.example.com/", "sid=123"); want("https://example.com/", ""); want("https://other.example.com/", "");
    if (f == fails) printf("  ok    a plain cookie goes back to its own site only\n");
    f = fails; cookie_set("https://www.example.com/", "pref=dark; Domain=.example.com"); want("https://shop.example.com/x", "pref=dark"); want("https://example.com/", "pref=dark"); want("https://badexample.com/", "");
    if (f == fails) printf("  ok    Domain= shares a cookie with subdomains, but not with look-alike names\n");
    f = fails; cookie_set("https://www.example.com/", "evil=1; Domain=com"); cookie_set("https://www.example.co.uk/", "evil=2; Domain=co.uk"); cookie_set("https://www.example.com/", "evil=3; Domain=other.org");
    want("https://www.other.org/", ""); want("https://www.foo.co.uk/", ""); want("https://foo.com/", "");
    if (f == fails) printf("  ok    cookies for a whole top-level domain, co.uk, or another site are refused\n");
    f = fails; cookie_set("https://docs.site.org/guide/page", "a=1"); cookie_set("https://docs.site.org/guide/page", "b=2; Path=/guide/deep"); cookie_set("https://docs.site.org/", "c=3; Path=/");
    want("https://docs.site.org/guide/deep/x", "b=2; a=1; c=3"); want("https://docs.site.org/guidebook", "c=3"); want("https://docs.site.org/guide", "a=1; c=3");
    if (f == fails) printf("  ok    paths: default from the page, longer paths first, /guide does not match /guidebook\n");
    f = fails; cookie_set("http://plain.net/", "s=1; Secure"); cookie_set("https://plain.net/", "t=2; Secure"); want("http://plain.net/", ""); want("https://plain.net/", "t=2");
    if (f == fails) printf("  ok    Secure cookies: only set by and sent to encrypted pages\n");
    f = fails; cookie_set("https://www.example.com/", "sid=456; Path=/"); want("https://www.example.com/", "pref=dark; sid=456");
    cookie_set("https://www.example.com/", "sid=gone; Path=/; Max-Age=0"); want("https://www.example.com/", "pref=dark");
    cookie_set("https://x.io/", "old=1; Expires=Thu, 01 Jan 1998 00:00:00 GMT"); want("https://x.io/", "");
    if (f == fails) printf("  ok    a cookie is replaced, and removed by Max-Age=0 or a date in the past\n");
    f = fails; cookie_set("https://keep.no/", "login=abc; Expires=Fri, 31 Dec 2066 23:59:59 GMT"); cookie_set("https://keep.no/", "tmp=1"); cookie_set("https://keep.no/", "q=\"quoted\"; max-age=3600");
    want("https://keep.no/", "login=abc; tmp=1; q=quoted"); cookies_save();
    if (!strstr(saved, "login\tabc") || !strstr(saved, "q\tquoted") || strstr(saved, "tmp")) { printf("  FAIL  saved: %s\n", saved); fails++; }
    njar = 0; loaded = 0; want("https://keep.no/", "login=abc; q=quoted");
    if (f == fails) printf("  ok    cookies with an end date are saved and read back; the others are not saved\n");
    f = fails; cookie_set("https://d.org/", "x=1; expires=Wednesday, 09-Jun-66 10:18:14 GMT"); want("https://d.org/", "x=1");
    cookie_set("https://d.org/", "y=2; expires=garbage"); want("https://d.org/", "x=1; y=2");
    if (f == fails) printf("  ok    old date formats are read; an unreadable date makes a cookie that lasts until switch-off\n");
    f = fails; cookie_set("https://127.0.0.1/", "ip=1"); want("https://127.0.0.1/", "ip=1"); want("https://1.127.0.0.1/", "");
    cookie_set("https://Host.Example.COM:8443/", "case=1"); want("https://host.example.com/", "case=1");
    if (f == fails) printf("  ok    numeric addresses, ports and capital letters\n");
    printf(fails ? "SOME FAILED\n" : "ALL PASSED\n"); return fails != 0;
}
