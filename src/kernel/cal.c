/* The calendar (Start+C, or the clock in the top bar), and reminders. They are lines in /home/reminders.txt, which can be edited by hand:
 * 2026-12-27 09:00 text, or 2026-12-27 09:00 every week text (also day, month, year). When the time comes, notify.c shows them; what was due while the PC
 * was off comes up after the start. */
#include "kernel.h"
#define FILE_ "/home/reminders.txt"
int utf8_next(const char **s);
typedef struct { i64 day; int min, every; char text[160]; } Rem; enum { ONCE, DAY, WEEK, MONTH, YEAR, MAXR = 200 };
static Rem rem[MAXR]; static int nr; static u64 read_at; static i64 last;                  /* last: up to which minute everything was shown */
static const char *const unit[] = { "", "day", "week", "month", "year" }, *const dn[] = { "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday" }, *const mn[] = { "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" };

/* ---- days, counted from 1970-01-01, a Thursday ---- */
i64 day_no(int y, int m, int d) { i64 era; int yoe, doy; y -= m <= 2; era = y / 400; yoe = (int)(y - era * 400); doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1; return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468; }
static void day_of(i64 z, int *y, int *m, int *d) { i64 era; int doe, yoe, doy, mp; z += 719468; era = z / 146097; doe = (int)(z - era * 146097); yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365; doy = doe - (365 * yoe + yoe / 4 - yoe / 100); mp = (5 * doy + 2) / 153; *d = doy - (153 * mp + 2) / 5 + 1; *m = mp < 10 ? mp + 3 : mp - 9; *y = (int)(yoe + era * 400) + (*m <= 2); }
static int weekday(i64 z) { return (int)((z + 3) % 7); }                     /* 0 Monday */
static int mdays(int y, int m) { return (int)(day_no(m == 12 ? y + 1 : y, m == 12 ? 1 : m + 1, 1) - day_no(y, m, 1)); }
static int week_no(i64 z) { int y, m, d; i64 th = z - weekday(z) + 3; day_of(th, &y, &m, &d); return (int)(th - day_no(y, 1, 1)) / 7 + 1; }
static i64 today(int *min) { Clock c = now(); if (min) *min = c.hour * 60 + c.min; return day_no(c.year, c.month, c.day); }
static int is_on(const Rem *r, i64 z) { int y, m, d, a, b, c; if (z < r->day) return 0; if (z == r->day) return 1; if (r->every == DAY) return 1; if (r->every == WEEK) return (z - r->day) % 7 == 0; if (r->every < MONTH) return 0; day_of(z, &y, &m, &d); day_of(r->day, &a, &b, &c); if (r->every == YEAR && m != b) return 0; if (c > mdays(y, m)) c = mdays(y, m); return d == c; }

/* ---- the file ---- */
static int number(const char **s, int most) { int n = 0, k = 0; while (isdigit((u8)**s) && k++ < most) n = n * 10 + *(*s)++ - '0'; return k ? n : -1; }
static int clock_time(const char **s) { const char *p = *s; int h = number(&p, 2), m; if (h < 0 || h > 23 || *p++ != ':') return -1; if (!isdigit((u8)p[0]) || !isdigit((u8)p[1])) return -1; m = number(&p, 2); if (m > 59 || (*p && *p != ' ')) return -1; *s = p; return h * 60 + m; }
static void blanks(const char **s) { while (**s == ' ') (*s)++; }
static int word(const char **s, const char *w) { int n = (int)strlen(w); if (strnicmp(*s, w, n) || ((*s)[n] && (*s)[n] != ' ')) return 0; *s += n; blanks(s); return 1; }
static int every(const char **s) { const char *p = *s; int i; if (!word(&p, "every")) return 0; for (i = 1; i < 5; i++) if (word(&p, unit[i])) { *s = p; return i; } return 0; }
static int valid(int y, int m, int d) { return y > 1970 && y < 3000 && m > 0 && m < 13 && d > 0 && d <= mdays(y, m); }
static void sort_(void) { int i, j; for (i = 1; i < nr; i++) { Rem r = rem[i]; for (j = i; j && (rem[j - 1].day > r.day || (rem[j - 1].day == r.day && rem[j - 1].min > r.min)); j--) rem[j] = rem[j - 1]; rem[j] = r; } }
static void load(void) {
    char *t = read_file(FILE_, 0), *p, *z; read_at = ticks_ms(); nr = 0;
    for (p = t; p && *p && nr < MAXR; p = z) { const char *s = p; int y, m, d; Rem *r = rem + nr; if ((z = strchr(p, '\n'))) *z++ = 0; else z = p + strlen(p); { char *cr = strchr(p, '\r'); if (cr) *cr = 0; } blanks(&s); y = number(&s, 4); if (*s++ != '-') continue; m = number(&s, 2); if (*s++ != '-') continue; d = number(&s, 2); if (!valid(y, m, d)) continue; r->day = day_no(y, m, d); blanks(&s); if ((r->min = clock_time(&s)) < 0) r->min = 9 * 60; blanks(&s); r->every = every(&s); snprintf(r->text, sizeof r->text, "%s", s); nr++; }
    free(t); sort_();
}
static void line(const Rem *r, i64 z, char *o, int n) { int y, m, d; day_of(z, &y, &m, &d); snprintf(o, n, "%04d-%02d-%02d %02d:%02d %s%s%s%s", y, m, d, r->min / 60, r->min % 60, r->every ? "every " : "", unit[r->every], r->every ? " " : "", r->text); }
static int save(void) { char *t = malloc(nr * 260 + 1), l[260]; int i, n = 0, ok; i64 z = today(0); if (!t) return 0; sort_(); for (i = 0; i < nr; i++) { if (!rem[i].every && rem[i].day < z - 60) continue; line(rem + i, rem[i].day, l, sizeof l); n += sprintf(t + n, "%s\n", l); } ok = write_file(FILE_, t, n); free(t); return ok; }

/* ---- "tomorrow 9:00 every week text", "27.12 text", "in 10 minutes text": 0 when there is no text ---- */
static int understand(const char *s, i64 z, int fixed, Rem *r) {
    int min, i, got = fixed, t = -1; i64 d0 = today(&min); const char *p; memset(r, 0, sizeof *r); r->day = z; blanks(&s);
    if (word(&s, "in")) { int n = number(&s, 4); i64 at; blanks(&s); p = s; while (isalpha((u8)*p)) p++; if (n < 0 || p == s) return 0; at = *s == 'm' ? n : *s == 'h' ? n * 60 : *s == 'd' ? n * 1440 : *s == 'w' ? n * 10080 : -1; if (at < 0) return 0; at += d0 * 1440 + min; r->day = at / 1440; t = (int)(at % 1440); s = p; got = 1; }
    else for (i = 0; i < 3; i++) {                                 /* day, time and "every", in any order */
        int y = 0, m, d, k; blanks(&s); if (t < 0 && (k = clock_time(&s)) >= 0) { t = k; continue; } if (!r->every && (k = every(&s))) { r->every = k; continue; } if (got) break; word(&s, "on");
        if (word(&s, "today")) { r->day = d0; got = 1; continue; } if (word(&s, "tomorrow")) { r->day = d0 + 1; got = 1; continue; } for (k = 0; k < 7; k++) if (word(&s, dn[k])) break; if (k < 7) { r->day = d0 + (k - weekday(d0) + 6) % 7 + 1; got = 1; continue; }
        p = s; d = number(&p, 4); if (*p == '-' && d > 1970) { y = d; p++; m = number(&p, 2); if (*p++ != '-') break; d = number(&p, 2); } else if (*p == '.' && d > 0) { p++; m = number(&p, 2); if (m < 0) break; if (*p == '.') { p++; y = number(&p, 4); if (y < 0) y = 0; } } else break;
        if (*p && *p != ' ') break; if (!y) { int a, b, c; day_of(d0, &a, &b, &c); y = a; if (valid(y, m, d) && day_no(y, m, d) < d0) y++; } if (!valid(y, m, d)) return 0; r->day = day_no(y, m, d); s = p; got = 1;
    }
    blanks(&s); if (!*s) return 0; r->min = t < 0 ? 9 * 60 : t; if (!got && t >= 0 && t <= min) r->day = d0 + 1; if (!got && t < 0 && r->min <= min) r->day = d0 + 1; snprintf(r->text, sizeof r->text, "%s", s); for (i = 0; r->text[i]; i++) if ((u8)r->text[i] < 32) r->text[i] = ' '; return 1;
}
static int put_in(const Rem *r) { load(); if (nr == MAXR) return 0; rem[nr++] = *r; if (!save()) { nr--; return 0; } klog("reminder: %d:%02d %s\n", r->min / 60, r->min % 60, r->text); return 1; }

/* ---- from getkey(): is it time? ---- */
void cal_tick(void) {
    static u64 at; static int ready; int min, i; i64 z, t, from; u64 k = ticks_ms(); if (k < at || k < 5000 || sys.safemode || sys.installer) return; at = k + 3000; z = today(&min); t = z * 1440 + min;
    if (!ready) { char *f = read_file("/silden/reminders.last", 0); ready = 1; last = f ? strtoul(f, 0, 10) : 0; free(f); if (!last || last > t) last = t - 1; } if (t <= last) { if (last - t > 2) last = t; return; }          /* the clock was put back */
    from = last; last = t; load(); if (!nr) return; if (t - from > 40 * 1440) from = t - 40 * 1440;
    for (i = 0; i < nr; i++) { i64 d, hit = -1; for (d = z; d >= from / 1440; d--) if (is_on(rem + i, d) && d * 1440 + rem[i].min > from && d * 1440 + rem[i].min <= t) { hit = d; break; }      /* only the newest one of those that repeat */
        if (hit >= 0) { char w[60] = ""; int y, m, dd; if (t - hit * 1440 - rem[i].min > 2) { day_of(hit, &y, &m, &dd); if (hit == z) sprintf(w, "At %d:%02d: ", rem[i].min / 60, rem[i].min % 60); else sprintf(w, "%d %s, %d:%02d: ", dd, mn[m - 1], rem[i].min / 60, rem[i].min % 60); } notify(C_BAD, "calendar", "Reminder", "%s%s", w, rem[i].text); } }
    if (!sys.readonly) { char b[30]; sprintf(b, "%llu\n", (unsigned long long)t); write_file("/silden/reminders.last", b, strlen(b)); }
}

/* ---- the window ---- */
static i64 day; static int sel, asking; static char in[170], note[90]; static Rect win; enum { WIDE = 76, HIGH = 16 };
static int on_day(i64 z, int *l, int max) { int i, k = 0; for (i = 0; i < nr && k < max; i++) if (is_on(rem + i, z)) l[k++] = i; return k; }
static void begin_ask(void) { asking = 1; in[0] = note[0] = 0; }
void cal_open(void) { load(); day = today(0); sel = asking = 0; in[0] = note[0] = 0; tray_on = 5; spot_on = 0; klog("menu: calendar\n"); }
void cal_draw(void) {
    int y, m, d, i, x, w = sys.cols < WIDE + 2 ? sys.cols - 2 : WIDE, l[60], n, rx, rw; i64 z, first, t = today(0); win = rect((sys.cols - w) / 2, (sys.rows - HIGH) / 2, w, HIGH); if (win.y < 1) win.y = 1; fill(win, ' ', C_TEXT, C_NODE); box(win, C_TEXT, C_NODE, "CALENDAR");
    day_of(day, &y, &m, &d); x = win.x + 2; text(x, win.y + 2, C_HI, C_NODE, "\xe2\x97\x84"); text(x + 28, win.y + 2, C_HI, C_NODE, "\xe2\x96\xba"); { char h[40]; snprintf(h, sizeof h, "%s %d", mn[m - 1], y); text(x + 4 + (23 - (int)strlen(h)) / 2, win.y + 2, C_HI, C_NODE, "%s", h); } text(x, win.y + 4, C_SUB, C_NODE, "wk   Mo  Tu  We  Th  Fr  Sa  Su");
    first = day_no(y, m, 1); z = first - weekday(first); for (i = 0; i < 42; i++, z++) { int a, b, c, yy = win.y + 5 + i / 7, xx = x + 4 + i % 7 * 4, on = z == day, bg = on ? C_TEXT : C_NODE; if (i % 7 == 0) text(x, yy, C_LINE, C_NODE, "%2d", week_no(z)); day_of(z, &a, &b, &c); text(xx, yy, on ? C_BACK : z == t ? C_HI : b != m ? C_LINE : i % 7 == 6 ? C_GW : C_TEXT, bg, "%3d", c); put(xx + 3, yy, on_day(z, l, 1) ? 0x2022 : ' ', C_OK, C_NODE); }
    rx = win.x + 36; rw = w - 38; for (i = 1; i < HIGH - 1; i++) put(rx - 2, win.y + i, 0x2502, C_LINE, C_NODE); text(rx, win.y + 2, C_HI, C_NODE, "%.*s", rw, dn[weekday(day)]); text(rx + (int)strlen(dn[weekday(day)]), win.y + 2, C_HI, C_NODE, " %d %s%s", d, mn[m - 1], day == t ? T_SUB "  today" : "");
    n = on_day(day, l, 60); if (sel >= n) sel = n ? n - 1 : 0; if (!n) text(rx, win.y + 4, C_SUB, C_NODE, "Nothing yet. N makes a reminder"); for (i = 0; i < n && i < 7; i++) { int k = l[sel > 6 ? i + sel - 6 : i], on = (sel > 6 ? i + sel - 6 : i) == sel; char t[200]; const char *e = t; int q = 0; snprintf(t, sizeof t, "%2d:%02d  %s%s", rem[k].min / 60, rem[k].min % 60, rem[k].text, rem[k].every ? " (repeats)" : ""); while (*e && q < rw) utf8_next(&e), q++; fill(rect(rx, win.y + 4 + i, rw, 1), ' ', C_TEXT, on ? C_INPUT : C_NODE); text(rx, win.y + 4 + i, on ? C_HI : C_TEXT, on ? C_INPUT : C_NODE, "%.*s", (int)(e - t), t); }
    if (asking) { const char *s = in; int k = 0; const char *q = in; while (*q) utf8_next(&q), k++; while (k > rw - 3) utf8_next(&s), k--; text(rx, win.y + HIGH - 5, C_SUB, C_NODE, "Time and text, such as 18:30 dinner"); fill(rect(rx, win.y + HIGH - 4, rw, 1), ' ', C_HI, C_INPUT); text(rx, win.y + HIGH - 4, C_HI, C_INPUT, "%s_", s); }
    if (note[0]) text(rx, win.y + HIGH - 3, C_GW, C_NODE, "%.*s", rw, note); text(win.x + 2, win.y + HIGH - 2, C_SUB, C_NODE, "%.*s", 31, asking ? "Enter keeps it  Esc stops" : "Arrows, PgUp PgDn, Home: today"); if (!asking) text(rx, win.y + HIGH - 2, C_SUB, C_NODE, "%.*s", rw, "N new  D delete  Tab next  Esc closes");
}
static void months(int k) { int y, m, d; day_of(day, &y, &m, &d); m += k; if (m < 1) m = 12, y--; if (m > 12) m = 1, y++; if (d > mdays(y, m)) d = mdays(y, m); if (y > 1970 && y < 2999) day = day_no(y, m, d); sel = 0; }
int cal_key(Key k) {                                                 /* 1: done with it */
    int n = (int)strlen(in), l[60], c, touch = k.key == K_CLICK || k.key == K_DCLICK; if (k.logo || (k.key >= K_F1 && k.key <= K_F12)) return 0;
    if (touch) { int x = sys.mx - win.x - 2, y = sys.my - win.y; if (sys.mx < win.x || sys.my < win.y || sys.mx >= win.x + win.w || sys.my >= win.y + win.h) return 0; if (y == 2 && x >= -1 && x < 3) months(-1); else if (y == 2 && x > 25 && x < 31) months(1); else if (y >= 5 && y < 11 && x >= 4 && x < 32) { int a, b, d; i64 f; day_of(day, &a, &b, &d); f = day_no(a, b, 1); day = f - weekday(f) + (y - 5) * 7 + (x - 4) / 4; sel = asking = 0; if (k.key == K_DCLICK) begin_ask(); } else if (x > 33 && y >= 4 && y < 11) { if (y - 4 < on_day(day, l, 60)) sel = y - 4; else begin_ask(); } note[0] = 0; return 1; }
    if (asking) {
        if (k.key == K_ESC) { asking = 0; note[0] = 0; return 1; } if (k.key || k.ctrl) return k.key == K_PASTE || !k.key; note[0] = 0;
        if (k.ch == '\n') { Rem r; if (!understand(in, day, 1, &r)) { strcpy(note, "Please also write what it is about"); return 1; } if (!put_in(&r)) { strcpy(note, "It could not be saved"); return 1; } day = r.day; asking = 0; strcpy(note, "Kept"); return 1; }
        if (k.ch == 8) { while (n && (in[n - 1] & 0xC0) == 0x80) n--; if (n) n--; in[n] = 0; } else if ((c = k.ch) >= 32 && n < 150) { if (c < 0x80) in[n++] = c; else if (c < 0x800) in[n++] = 0xC0 | c >> 6, in[n++] = 0x80 | (c & 63); else in[n++] = 0xE0 | c >> 12, in[n++] = 0x80 | (c >> 6 & 63), in[n++] = 0x80 | (c & 63); in[n] = 0; } return 1;
    }
    if (k.ctrl) return 0; if (k.key || k.ch) note[0] = 0; c = k.ch < 128 ? tolower(k.ch) : 0;
    if (k.key == K_LEFT) day--, sel = 0; else if (k.key == K_RIGHT) day++, sel = 0; else if (k.key == K_UP) day -= 7, sel = 0; else if (k.key == K_DOWN) day += 7, sel = 0; else if (k.key == K_PGUP || k.key == K_WHEELUP) months(-1); else if (k.key == K_PGDN || k.key == K_WHEELDOWN) months(1); else if (k.key == K_HOME) day = today(0), sel = 0;
    else if (k.ch == 9) { n = on_day(day, l, 60); if (n) sel = (sel + 1) % n; } else if (c == 'n' || k.ch == '\n') begin_ask(); else if (c == 'd' || k.key == K_DEL) { n = on_day(day, l, 60); if (sel < n) { for (c = l[sel]; c < nr - 1; c++) rem[c] = rem[c + 1]; nr--; strcpy(note, save() ? "Deleted" : "It could not be saved"); } } else return 0; return 1;
}
int c_calendar(int c, char **v) { cal_open(); return 0; }
int c_remind(int c, char **v) {
    char b[300] = "", l[260]; int i, k, min; i64 z = today(&min); Rem r;
    if (c < 2) { load(); for (i = k = 0; i < nr; i++) { i64 d = rem[i].day; if (rem[i].every) { for (d = z > d ? z : d; d < z + 800 && !(is_on(rem + i, d) && (d > z || rem[i].min > min)); d++); } else if (d < z || (d == z && rem[i].min <= min)) continue; line(rem + i, d, l, sizeof l); printf(T_HI "%3d" T_TEXT "  %s\n", i + 1, l); k++; } if (!k) printf("No reminders. " T_SUB "remind 18:30 dinner   remind tomorrow 9:00 call home   remind in 10 minutes tea   remind 24.12 every year presents" T_TEXT "\n"); return 0; }
    if (c == 3 && !strcmp(v[1], "delete")) { load(); k = atoi(v[2]) - 1; if (k < 0 || k >= nr) { printf("There is no reminder %s.\n", v[2]); return 1; } printf("Deleted: %s\n", rem[k].text); for (; k < nr - 1; k++) rem[k] = rem[k + 1]; nr--; return !save(); }
    for (i = 1; i < c; i++) if (strlen(b) + strlen(v[i]) < 280) { if (i > 1) strcat(b, " "); strcat(b, v[i]); } if (!understand(b, z, 0, &r)) { printf("When, and what? For example: remind 18:30 dinner, remind friday 9:00 every week meeting, remind in 2 hours call home\n"); return 1; }
    if (!put_in(&r)) { printf(T_BAD "It could not be saved." T_TEXT "\n"); return 1; } line(&r, r.day, l, sizeof l); printf("I will remind you: " T_HI "%s" T_TEXT ", %s\n", l, dn[weekday(r.day)]); return 0;
}
