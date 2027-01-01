/* The control sequences in what a program writes (lx.c, and tests/host/vt_test.c): they are taken out, and term_edit() in vt.h does what they say. Needs seq and nseq, which stay until the next piece comes; con_write(), typed() for an
 * answer, and vt_mode() for what concerns the keys */
static int ink_rgb(int r, int g, int b) { static const char col[] = "ckijfghc"; int hi = r > g ? r : g, lo = r < g ? r : g, m; if (b > hi) hi = b; if (b < lo) lo = b; if (hi - lo < 40) return hi < 140 ? 'd' : 'c'; if (r == hi && g >= b && g * 100 > r * 40) return g * 100 > r * 64 ? 'j' : 'g';      /* yellow, and orange */ m = (hi + lo) / 2; return col[(r > m) | (g > m) << 1 | (b > m) << 2]; }      /* the theme has few colours: the nearest one */
static int ink_256(int n) { static const char col[] = "ckijfghc"; static const u8 st[] = { 0, 95, 135, 175, 215, 255 }; if (n < 0 || n > 255) return 'c'; if (n == 8) return 'd'; if (n < 16) return col[n & 7]; if (n > 231) return n < 244 ? 'd' : 'c'; n -= 16; return ink_rgb(st[n / 36], st[n / 6 % 6], st[n % 6]); }
static void shown(const u8 *s, u32 n) {
    static const char col[] = "ckijfghc"; char o[1200]; int k = 0;
#define OUT_() (k ? (con_write(o, k), k = 0) : 0)
    while (n--) {
        u8 c = *s++;
        if (!nseq) { if (c == 27) seq[nseq++] = c; else if (c >= 32 || c == '\n' || c == '\r' || c == 8 || c == 9) { if (c != 127) o[k++] = (char)c; } if (k > 1100) OUT_(); continue; }
        if (c == 27 && nseq == 1) continue; if (nseq < 63) seq[nseq++] = c; else if (seq[1] == ']' || seq[1] == 'P' || seq[1] == '_' || seq[1] == '^' || seq[1] == 'X') seq[2] = seq[3], seq[3] = c, nseq = 4;
        if (nseq == 2) {
            if (c == '[' || c == ']' || c == 'P' || c == '_' || c == '^' || c == 'X' || (c >= 32 && c < 48)) continue; nseq = 0; OUT_();
            if (c == 'M') term_edit(2, 0, 0); else if (c == 'D') term_edit(1, 0, 0); else if (c == 'E') con_write("\n", 1); else if (c == '7') term_edit('s', 0, 0); else if (c == '8') term_edit('u', 0, 0); else if (c == 'c') term_edit(3, 0, 0), con_write("\1c", 2), term_edit(5, 0, 0), term_edit('J', 2, 0);
            continue; }
        if (seq[1] >= 32 && seq[1] < 48) { nseq = 0; continue; }                                                              /* which letters a terminal has */
        if (seq[1] != '[') { if (c == 7 || (c == '\\' && seq[nseq - 2] == 27)) nseq = 0; continue; }                                  /* a title, and the like */
        if (c < 64 || nseq >= 63) { if (nseq >= 63 && c >= 64) nseq = 0; continue; }
        {   int p[16], np = 0, i, mark = 0, odd = 0; const u8 *q = seq + 2; for (i = 0; i < 16; i++) p[i] = 0;
            if (*q >= '<' && *q <= '?') mark = *q++; for (; q < seq + nseq - 1; q++) if (*q >= '0' && *q <= '9') { if (np < 16 && p[np] < 100000) p[np] = p[np] * 10 + *q - '0'; } else if (*q == ';' || *q == ':') np++; else odd = 1; np++; if (np > 16) np = 16; nseq = 0; if (odd) continue;
            if (c == 'm') { if (mark) continue; for (i = 0; i < np; i++) { int a = p[i], t = 0, r = -1;
                    if (!a) t = 'c', r = 0; else if (a == 39) t = 'c'; else if (a == 1 && np == 1) t = 'l'; else if (a == 2) t = 'd'; else if (a == 7) r = 1; else if (a == 27) r = 0; else if (a >= 30 && a < 38) t = col[a - 30]; else if (a >= 90 && a < 98) t = a == 90 ? 'd' : col[a - 90];
                    else if (a == 38 || a == 48 || a == 58) { if (i + 2 < np && p[i + 1] == 5) { if (a == 38) t = ink_256(p[i + 2]); i += 2; } else if (i + 4 < np && p[i + 1] == 2) { if (a == 38) t = ink_rgb(p[i + 2], p[i + 3], p[i + 4]); i += 4; } else i = np; }
                    if (k > 1100) OUT_(); if (t) o[k++] = 1, o[k++] = (char)t; if (r >= 0) OUT_(), term_edit(5, r, 0); } continue; }
            OUT_(); if (c == 'h' || c == 'l') { if (mark == '?') for (i = 0; i < np; i++) if (p[i] == 1049 || p[i] == 47 || p[i] == 1047) term_edit(3, c == 'h', 0); else if (p[i] == 25) term_edit(4, c == 'l', 0); else vt_mode(p[i], c == 'h'); continue; }
            if (c == 'n' && !mark && p[0] == 6) { char t[30]; int y, x; term_where(&y, &x); typed(t, snprintf(t, sizeof t, "\033[%d;%dR", y, x)); continue; } if (c == 'n' && !mark && p[0] == 5) { typed("\033[0n", 4); continue; } if (c == 'c' && !mark) { typed("\033[?1;2c", 7); continue; }
            if (!mark) term_edit(c, p[0], p[1]); } }
    OUT_();
#undef OUT_
}
