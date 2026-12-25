/* CSS: style sheets -> rules, rules + page -> what every element looks like. */
#include "web.h"

/* ---------------------------------------------------------------- properties */
#define PROPS P(color) P(font_size) P(font) P(font_family) P(font_weight) P(font_style) P(line_height) P(letter_spacing) P(word_spacing) P(text_indent) P(text_align) P(white_space) P(text_wrap) P(white_space_collapse) P(text_transform) P(list_style) P(list_style_type) \
    P(list_style_position) P(list_style_image) P(visibility) P(overflow_wrap) P(word_wrap) P(word_break) P(direction) P(border_collapse) P(border_spacing) P(cursor) P(color_scheme) P(fill) P(display) P(position) P(float) P(clear) P(box_sizing) P(overflow) P(overflow_x) P(overflow_y) \
    P(vertical_align) P(text_decoration) P(text_decoration_line) P(text_decoration_color) P(object_fit) P(table_layout) P(opacity) P(z_index) P(width) P(height) P(min_width) P(max_width) P(min_height) P(max_height) P(margin) P(margin_top) P(margin_right) P(margin_bottom) P(margin_left) \
    P(padding) P(padding_top) P(padding_right) P(padding_bottom) P(padding_left) P(top) P(right) P(bottom) P(left) P(inset) P(border) P(border_top) P(border_right) P(border_bottom) P(border_left) P(border_width) P(border_style) P(border_color) \
    P(border_top_width) P(border_right_width) P(border_bottom_width) P(border_left_width) P(border_top_style) P(border_right_style) P(border_bottom_style) P(border_left_style) P(border_top_color) P(border_right_color) P(border_bottom_color) P(border_left_color) \
    P(border_radius) P(border_top_left_radius) P(border_top_right_radius) P(border_bottom_right_radius) P(border_bottom_left_radius) P(outline) P(outline_width) P(outline_style) P(outline_color) P(outline_offset) P(background) P(background_color) P(background_image) P(background_position) P(background_size) P(background_repeat) P(background_clip) P(appearance) \
    P(box_shadow) P(transform) P(translate) P(scale) P(flex) P(flex_direction) P(flex_wrap) P(flex_flow) P(flex_grow) P(flex_shrink) P(flex_basis) P(order) P(justify_content) P(align_items) P(align_self) P(align_content) P(justify_items) P(justify_self) P(place_items) P(place_content) P(place_self) \
    P(gap) P(grid_gap) P(row_gap) P(column_gap) P(grid_row_gap) P(grid_column_gap) P(grid_template_columns) P(grid_template_rows) P(grid_template_areas) P(grid_template) P(grid) P(grid_auto_columns) P(grid_auto_rows) P(grid_auto_flow) P(grid_column) P(grid_row) P(grid_area) P(grid_column_start) P(grid_column_end) P(grid_row_start) P(grid_row_end) \
    P(aspect_ratio) P(content) P(all) P(clip) P(clip_path) P(margin_inline) P(margin_block) P(margin_inline_start) P(margin_inline_end) P(margin_block_start) P(margin_block_end) P(padding_inline) P(padding_block) P(padding_inline_start) P(padding_inline_end) P(padding_block_start) P(padding_block_end) \
    P(inline_size) P(block_size) P(max_inline_size) P(min_inline_size) P(max_block_size) P(min_block_size) P(inset_inline) P(inset_block) P(inset_inline_start) P(inset_inline_end) P(inset_block_start) P(inset_block_end) P(border_inline) P(border_block) P(border_inline_start) P(border_inline_end) P(border_block_start) P(border_block_end) P(user_select) P(line_clamp) P(contain)
enum { P_none,
#define P(n) P_##n,
PROPS
#undef P
P_custom };
static int pmap[P_custom + 2]; static short *pof; static int npof;                /* atom -> property */
static void props_init(void) {
    static const char *t[] = {
#define P(n) #n,
PROPS
#undef P
    0 }; int i, k; char b[60]; if (pof) return;
    for (i = 0; t[i]; i++) { for (k = 0; t[i][k]; k++) b[k] = t[i][k] == '_' ? '-' : t[i][k]; pmap[i + 1] = atom(b, k); if (pmap[i + 1] >= npof) npof = pmap[i + 1] + 1; }
    pof = calloc(npof, sizeof *pof); for (i = 0; t[i]; i++) pof[pmap[i + 1]] = i + 1;
}
static int prop_find(const char *s, int n) { char b[60]; int i; if (n > 58) return 0; for (i = 0; i < n; i++) b[i] = tolower((u8)s[i]); if (n > 8 && !memcmp(b, "-webkit-", 8)) { memmove(b, b + 8, n - 8); n -= 8; if (memcmp(b, "line-clamp", 10) && memcmp(b, "box-siz", 7) && memcmp(b, "flex", 4) && memcmp(b, "align", 5) && memcmp(b, "justify", 7) && memcmp(b, "border-rad", 10) && memcmp(b, "user-sel", 8)) return 0; } i = atom_find(b, n); return i && i < npof ? pof[i] : 0; }

static int ws(int c) { return c == ' ' || c == '\n' || c == '\t' || c == '\r' || c == '\f'; }
static int namec(int c) { return isalnum(c) || c == '-' || c == '_' || c >= 0x80 || c == '\\'; }
static int pre(const char *s, const char *w) { while (*w) if (tolower((u8)*s++) != *w++) return 0; return 1; }
static int isw(const char *s, const char *w) { while (*w) if (tolower((u8)*s++) != *w++) return 0; return !*s; }           /* the whole of it is this word */
/* the parts of a value: "1px solid rgb(1, 2, 3)" has three. sep ' ' or ',' or '/' */
static int split(char *s, char sep, char **o, int max) {
    int n = 0, d = 0; char q = 0;
    while (*s && n < max) {
        while (ws(*s)) s++; if (!*s) break; o[n++] = s;
        for (; *s; s++) { if (q) { if (*s == '\\' && s[1]) s++; else if (*s == q) q = 0; continue; } if (*s == '"' || *s == '\'') q = *s; else if (*s == '(' || *s == '[') d++; else if (*s == ')' || *s == ']') d--; else if (d <= 0 && (sep == ' ' ? ws(*s) || *s == '/' : *s == sep)) break; }
        if (sep == ' ' && *s == '/') { if (s == o[n - 1]) { static char slash[] = "/"; o[n - 1] = slash; s++; continue; } if (n < max) { static char slash2[] = "/"; *s++ = 0; o[n++] = slash2; continue; } }
        if (*s) *s++ = 0; if (sep != ' ') { char *z = o[n - 1] + strlen(o[n - 1]); while (z > o[n - 1] && ws(z[-1])) *--z = 0; }
    }
    return n;
}

/* ---------------------------------------------------------------- colours */
static const char cnames[] = "aliceblue f0f8ff antiquewhite faebd7 aqua 00ffff aquamarine 7fffd4 azure f0ffff beige f5f5dc bisque ffe4c4 black 000000 blanchedalmond ffebcd blue 0000ff blueviolet 8a2be2 brown a52a2a burlywood deb887 cadetblue 5f9ea0 chartreuse 7fff00 chocolate d2691e coral ff7f50 cornflowerblue 6495ed cornsilk fff8dc crimson dc143c cyan 00ffff darkblue 00008b darkcyan 008b8b darkgoldenrod b8860b darkgray a9a9a9 darkgreen 006400 darkgrey a9a9a9 darkkhaki bdb76b darkmagenta 8b008b darkolivegreen 556b2f darkorange ff8c00 darkorchid 9932cc darkred 8b0000 darksalmon e9967a darkseagreen 8fbc8f darkslateblue 483d8b darkslategray 2f4f4f darkslategrey 2f4f4f darkturquoise 00ced1 darkviolet 9400d3 deeppink ff1493 deepskyblue 00bfff dimgray 696969 dimgrey 696969 dodgerblue 1e90ff firebrick b22222 floralwhite fffaf0 forestgreen 228b22 fuchsia ff00ff gainsboro dcdcdc ghostwhite f8f8ff gold ffd700 goldenrod daa520 gray 808080 green 008000 greenyellow adff2f grey 808080 honeydew f0fff0 hotpink ff69b4 indianred cd5c5c indigo 4b0082 ivory fffff0 khaki f0e68c lavender e6e6fa lavenderblush fff0f5 lawngreen 7cfc00 lemonchiffon fffacd lightblue add8e6 lightcoral f08080 lightcyan e0ffff lightgoldenrodyellow fafad2 lightgray d3d3d3 lightgreen 90ee90 lightgrey d3d3d3 lightpink ffb6c1 lightsalmon ffa07a lightseagreen 20b2aa lightskyblue 87cefa lightslategray 778899 lightslategrey 778899 lightsteelblue b0c4de lightyellow ffffe0 lime 00ff00 limegreen 32cd32 linen faf0e6 magenta ff00ff maroon 800000 mediumaquamarine 66cdaa mediumblue 0000cd mediumorchid ba55d3 mediumpurple 9370db mediumseagreen 3cb371 mediumslateblue 7b68ee mediumspringgreen 00fa9a mediumturquoise 48d1cc mediumvioletred c71585 midnightblue 191970 mintcream f5fffa mistyrose ffe4e1 moccasin ffe4b5 navajowhite ffdead navy 000080 oldlace fdf5e6 olive 808000 olivedrab 6b8e23 orange ffa500 orangered ff4500 orchid da70d6 palegoldenrod eee8aa palegreen 98fb98 paleturquoise afeeee palevioletred db7093 papayawhip ffefd5 peachpuff ffdab9 peru cd853f pink ffc0cb plum dda0dd powderblue b0e0e6 purple 800080 rebeccapurple 663399 red ff0000 rosybrown bc8f8f royalblue 4169e1 saddlebrown 8b4513 salmon fa8072 sandybrown f4a460 seagreen 2e8b57 seashell fff5ee sienna a0522d silver c0c0c0 skyblue 87ceeb slateblue 6a5acd slategray 708090 slategrey 708090 snow fffafa springgreen 00ff7f steelblue 4682b4 tan d2b48c teal 008080 thistle d8bfd8 tomato ff6347 turquoise 40e0d0 violet ee82ee wheat f5deb3 white ffffff whitesmoke f5f5f5 yellow ffff00 yellowgreen 9acd32 canvas ffffff canvastext 000000 linktext 0000ee buttonface efefef buttontext 000000 field ffffff fieldtext 000000 graytext 808080 highlight b5d5ff highlighttext 000000 mark ffff00 marktext 000000 ";
static int g_dark;                                               /* what light-dark() picks */
static double clamp01(double v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static u32 rgba(double r, double g, double b, double a) { return (u32)(clamp01(a) * 255 + .5) << 24 | (u32)(clamp01(r) * 255 + .5) << 16 | (u32)(clamp01(g) * 255 + .5) << 8 | (u32)(clamp01(b) * 255 + .5); }
static double hue1(double p, double q, double t) { if (t < 0) t += 1; if (t > 1) t -= 1; if (t < 1 / 6.) return p + (q - p) * 6 * t; if (t < .5) return q; if (t < 2 / 3.) return p + (q - p) * (2 / 3. - t) * 6; return p; }
static double gam(double v) { return v <= .0031308 ? 12.92 * v : 1.055 * pow(v, 1 / 2.4) - .055; }
static double ungam(double v) { return v <= .04045 ? v / 12.92 : pow((v + .055) / 1.055, 2.4); }
static u32 oklab(double L, double a, double b, double al) {
    double l = L + .3963377774 * a + .2158037573 * b, m = L - .1055613458 * a - .0638541728 * b, s = L - .0894841775 * a - 1.291485548 * b; l = l * l * l; m = m * m * m; s = s * s * s;
    { double r = 4.0767416621 * l - 3.3077115913 * m + .2309699292 * s, g = -1.2684380046 * l + 2.6097574011 * m - .3413193965 * s, bb = -.0041960863 * l - .7034186147 * m + 1.707614701 * s; return rgba(gam(clamp01(r)), gam(clamp01(g)), gam(clamp01(bb)), al); }
}
static void to_oklab(u32 c, double *o) {
    double r = ungam((c >> 16 & 255) / 255.), g = ungam((c >> 8 & 255) / 255.), b = ungam((c & 255) / 255.), l = cbrt(.4122214708 * r + .5363325363 * g + .0514459929 * b), m = cbrt(.2119034982 * r + .6806995451 * g + .1073969566 * b), s = cbrt(.0883024619 * r + .2817188376 * g + .6299787005 * b);
    o[0] = .2104542553 * l + .793617785 * m - .0040720468 * s; o[1] = 1.9779984951 * l - 2.428592205 * m + .4505937099 * s; o[2] = .0259040371 * l + .7827717662 * m - .808675766 * s;
}
static u32 lab(double L, double a, double b, double al) {       /* CIE Lab, D50 */
    double fy = (L + 16) / 116, fx = fy + a / 500, fz = fy - b / 200, X = fx > 6 / 29. ? fx * fx * fx : (116 * fx - 16) / 903.3, Y = L > 8 ? fy * fy * fy : L / 903.3, Z = fz > 6 / 29. ? fz * fz * fz : (116 * fz - 16) / 903.3; X *= .9642956764; Z *= .8251046025;
    return rgba(gam(clamp01(3.1341358529 * X - 1.6173863321 * Y - .4906619460 * Z)), gam(clamp01(-.9787955507 * X + 1.9162543774 * Y + .0334428734 * Z)), gam(clamp01(.0719553799 * X - .2289768264 * Y + 1.4053860351 * Z)), al);
}
static double calc_(const char *s, double full);
static double cnum(const char *s, double full, int *pct) { char *e; if (!isdigit((u8)*s) && strchr(s, '(')) return calc_(s, full); double v = strtod(s, &e); if (*e == '%') { v = v / 100 * full; if (pct) *pct = 1; } else if (pre(e, "turn")) v *= 360; else if (pre(e, "rad")) v *= 57.29577951; else if (pre(e, "grad")) v *= .9; return v; }
static void to_lab(u32 c, double *o) {
    double r = ungam((c >> 16 & 255) / 255.), g = ungam((c >> 8 & 255) / 255.), b = ungam((c & 255) / 255.), v[3]; int i; v[0] = (.4360747 * r + .3850649 * g + .1430804 * b) / .9642956764; v[1] = .2225045 * r + .7168786 * g + .0606169 * b; v[2] = (.0139322 * r + .0971045 * g + .7141733 * b) / .8251046025; for (i = 0; i < 3; i++) v[i] = v[i] > .008856452 ? cbrt(v[i]) : (903.3 * v[i] + 16) / 116; o[0] = 116 * v[1] - 16; o[1] = 500 * (v[0] - v[1]); o[2] = 200 * (v[1] - v[2]); }
/* "oklch(from red l c h / 50%)": the parts of another colour, by their letters */
static u32 relative(const char *fn, char *b, u32 cur, int *ok) {
    char *a[12], o[900]; double v[4], t; int n = split(b, ' ', a, 12), k = 0, i, good; u32 c; const char *L; if (n < 5) goto bad; c = css_color(a[1], cur, &good); if (!good) goto bad; v[3] = (c >> 24) / 255.;
    { double R = (c >> 16 & 255) / 255., G = (c >> 8 & 255) / 255., B = (c & 255) / 255., mx = R > G ? (R > B ? R : B) : G > B ? G : B, mn = R < G ? (R < B ? R : B) : G < B ? G : B, d = mx - mn, h = d <= 0 ? 0 : mx == R ? fmod((G - B) / d + 6, 6) * 60 : mx == G ? ((B - R) / d + 2) * 60 : ((R - G) / d + 4) * 60;
      if (pre(fn, "rgb")) L = "rgb", v[0] = R * 255, v[1] = G * 255, v[2] = B * 255; else if (pre(fn, "hsl")) L = "hsl", v[0] = h, v[2] = (mx + mn) * 50, v[1] = d <= 0 ? 0 : d / (1 - fabs(mx + mn - 1)) * 100; else if (pre(fn, "hwb")) L = "hwb", v[0] = h, v[1] = mn * 100, v[2] = (1 - mx) * 100;
      else if (pre(fn, "ok")) to_oklab(c, v), L = pre(fn, "oklch") ? "lch" : "lab"; else if (pre(fn, "l")) to_lab(c, v), L = pre(fn, "lch") ? "lch" : "lab"; else goto bad; if (!strcmp(L, "lch")) { t = sqrt(v[1] * v[1] + v[2] * v[2]); v[2] = t < 1e-5 ? 0 : atan2(v[2], v[1]) * 57.29577951; v[1] = t; if (v[2] < 0) v[2] += 360; } }
    for (i = 0; fn[i] && fn[i] != '(' && k < 20; i++) o[k++] = fn[i]; o[k++] = '(';
    for (i = 2; i < n; i++) { const char *q = a[i]; while (*q && k < 860) { int l = 0, j; while (isalpha((u8)q[l]) || (l && isdigit((u8)q[l]))) l++; if (l == 1 && (j = (int)(strchr(L, tolower((u8)*q)) ? strchr(L, tolower((u8)*q)) - L : -1)) >= 0) k += snprintf(o + k, 30, "%.6f", v[j]), q++; else if (l == 5 && !strnicmp(q, "alpha", 5)) k += snprintf(o + k, 30, "%.6f", v[3]), q += 5; else if (l) while (l--) o[k++] = *q++; else o[k++] = *q++; } o[k++] = ' '; }
    if (n < 7) k += snprintf(o + k, 30, "/ %.4f", v[3]); o[k++] = ')'; o[k] = 0; return css_color(o, cur, ok);
bad: if (ok) *ok = 0; return cur;
}
u32 css_color(const char *s, u32 cur, int *ok) {
    char b[1200], *a[12]; int n, i; u32 v = 0; const char *p; if (ok) *ok = 1; while (ws(*s)) s++;
    if (*s == '#') { for (n = 0; isxdigit((u8)s[n + 1]); n++); v = (u32)strtoul(s + 1, 0, 16); if (n == 6) return 0xff000000 | v; if (n == 8) return v << 24 | v >> 8; if (n == 3) return 0xff000000 | (v >> 8 & 15) * 0x110000 | (v >> 4 & 15) * 0x1100 | (v & 15) * 0x11; if (n == 4) return (v & 15) * 0x11000000u | (v >> 12 & 15) * 0x110000 | (v >> 8 & 15) * 0x1100 | (v >> 4 & 15) * 0x11; goto bad; }
    if (!(p = strchr(s, '('))) {
        int l; for (l = 0; isalpha((u8)s[l]) && l < 30; l++) b[l] = tolower((u8)s[l]); b[l] = 0; if (!l) goto bad; if (!strcmp(b, "transparent")) return 0; if (!strcmp(b, "currentcolor")) return cur;
        b[l] = ' '; b[l + 1] = 0; for (p = cnames; (p = strstr(p, b)); p++) if (p == cnames || p[-1] == ' ') return 0xff000000 | (u32)strtoul(p + l + 1, 0, 16); goto bad; }
    snprintf(b, sizeof b, "%s", p + 1); { int d = 1; char *q = b; for (; *q && d; q++) if (*q == '(') d++; else if (*q == ')' && !--d) { *q = 0; break; } }
    if (pre(s, "color-mix")) { double A[4], B[4], w1 = -1, w2 = -1, w, fa, fb; u32 c1, c2; int o1, o2; char *x[4], *y[4]; if (split(b, ',', a, 4) != 3) goto bad;
        for (i = 1; i < 3; i++) { char **z = i == 1 ? x : y; int k = split(a[i], ' ', z, 4); double *ww = i == 1 ? &w1 : &w2; if (k > 1 && strchr(z[1], '%') && !strchr(z[1], '(')) *ww = atof(z[1]) / 100; else if (k > 1 && strchr(z[0], '%') && !strchr(z[0], '(')) { *ww = atof(z[0]) / 100; z[0] = z[1]; } }
        c1 = css_color(x[0], cur, &o1); c2 = css_color(y[0], cur, &o2); if (!o1 || !o2) goto bad; if (w1 < 0 && w2 < 0) w1 = w2 = .5; else if (w1 < 0) w1 = 1 - w2; else if (w2 < 0) w2 = 1 - w1; w = w1 + w2; if (w <= 0) goto bad;
        { double aa = 1; if (w < 1) aa = w; w1 /= w; w2 /= w; fa = (c1 >> 24) / 255. * w1; fb = (c2 >> 24) / 255. * w2; w = fa + fb; if (w <= 0) return 0; if (strstr(a[0], "srgb") || strstr(a[0], "hsl") || strstr(a[0], "hwb")) { for (i = 0; i < 3; i++) A[i] = ((c1 >> (16 - 8 * i) & 255) * fa + (c2 >> (16 - 8 * i) & 255) * fb) / w / 255; return rgba(A[0], A[1], A[2], w * aa); }
          to_oklab(c1, A); to_oklab(c2, B); return oklab((A[0] * fa + B[0] * fb) / w, (A[1] * fa + B[1] * fb) / w, (A[2] * fa + B[2] * fb) / w, w * aa); } }
    if (pre(s, "light-dark")) { if (split(b, ',', a, 3) != 2) goto bad; return css_color(a[g_dark ? 1 : 0], cur, ok); }
    if (pre(s, "color(")) { double c[3]; n = split(b, ' ', a, 8); if (n < 4) goto bad; for (i = 0; i < 3; i++) c[i] = cnum(a[i + 1], 1, 0); return rgba(c[0], c[1], c[2], n > 5 ? cnum(a[5], 1, 0) : 1); }
    if (pre(b, "from ")) return relative(s, b, cur, ok);
    for (i = 0; b[i]; i++) if (b[i] == ',') b[i] = ' '; n = split(b, ' ', a, 8); if (n < 3) goto bad; for (i = 0; i < n; i++) if (!strcmp(a[i], "none")) a[i] = "0";
    { double al = 1, c[3]; if (n == 4) al = cnum(a[3], 1, 0); else if (n >= 5) al = cnum(a[4], 1, 0);
      if (pre(s, "rgb")) { for (i = 0; i < 3; i++) c[i] = cnum(a[i], 255, 0) / 255; return rgba(c[0], c[1], c[2], al); }
      if (pre(s, "hsl")) { double h = fmod(cnum(a[0], 360, 0), 360) / 360, S = clamp01(atof(a[1]) / 100), L = clamp01(atof(a[2]) / 100), q = L < .5 ? L * (1 + S) : L + S - L * S, p2 = 2 * L - q; if (h < 0) h += 1; return rgba(hue1(p2, q, h + 1 / 3.), hue1(p2, q, h), hue1(p2, q, h - 1 / 3.), al); }
      if (pre(s, "hwb")) { double h = fmod(cnum(a[0], 360, 0), 360) / 360, W = clamp01(atof(a[1]) / 100), B = clamp01(atof(a[2]) / 100); if (h < 0) h += 1; if (W + B >= 1) return rgba(W / (W + B), W / (W + B), W / (W + B), al); for (i = 0; i < 3; i++) c[i] = hue1(0, 1, h + (1 - i) / 3.) * (1 - W - B) + W; return rgba(c[0], c[1], c[2], al); }
      if (pre(s, "oklch")) { double h = cnum(a[2], 360, 0) / 57.29577951, C = cnum(a[1], .4, 0); return oklab(cnum(a[0], 1, 0), C * cos(h), C * sin(h), al); }
      if (pre(s, "oklab")) return oklab(cnum(a[0], 1, 0), cnum(a[1], .4, 0), cnum(a[2], .4, 0), al);
      if (pre(s, "lch")) { double h = cnum(a[2], 360, 0) / 57.29577951, C = cnum(a[1], 150, 0); return lab(cnum(a[0], 100, 0), C * cos(h), C * sin(h), al); }
      if (pre(s, "lab")) return lab(cnum(a[0], 100, 0), cnum(a[1], 125, 0), cnum(a[2], 125, 0), al); }
bad: if (ok) *ok = 0; return cur;
}

/* ---------------------------------------------------------------- lengths */
typedef struct { Page *p; float em, rem; } Cx;
typedef struct { double px, pct; int num; } Ex;                  /* num: a plain number */
static const char *ex_sum(Cx *c, const char *s, Ex *o, int *ok);
static double unit(Cx *c, const char *u, int n, int *ok) {
#define U(x) (n == (int)sizeof x - 1 && !strnicmp(u, x, n))
    double vmin = c->p->vw < c->p->vh ? c->p->vw : c->p->vh, vmax = c->p->vw < c->p->vh ? c->p->vh : c->p->vw;
    if (U("px")) return 1; if (U("em")) return c->em; if (U("rem")) return c->rem; if (U("vw") || U("dvw") || U("svw") || U("lvw") || U("vi") || U("cqw") || U("cqi")) return c->p->vw / 100; if (U("vh") || U("dvh") || U("svh") || U("lvh") || U("vb") || U("cqh")) return c->p->vh / 100; if (U("vmin")) return vmin / 100; if (U("vmax")) return vmax / 100;
    if (U("pt")) return 4 / 3.; if (U("ex")) return c->em * .52; if (U("ch")) return c->em * .556; if (U("lh")) return c->em * 1.4; if (U("rlh")) return c->rem * 1.4; if (U("cm")) return 37.7952755906; if (U("mm")) return 3.77952755906; if (U("in")) return 96; if (U("pc")) return 16; if (U("q")) return .9448818898; if (U("deg")) return 1; if (U("fr") || U("dppx") || U("x") || U("s")) return 1; if (U("ms")) return .001; if (U("dpi")) return 1 / 96.;
    *ok = 0; return 1;
}
static const char *ex_atom(Cx *c, const char *s, Ex *o, int *ok) {
    while (ws(*s)) s++; o->px = o->pct = 0; o->num = 0;
    if (*s == '(') { s = ex_sum(c, s + 1, o, ok); while (ws(*s)) s++; if (*s == ')') s++; return s; }
    if (isdigit((u8)*s) || *s == '.' || ((*s == '-' || *s == '+') && (isdigit((u8)s[1]) || s[1] == '.'))) {
        char *e; double v; const char *u; { char nb[40]; int i = 0; const char *q = s; if (*q == '-' || *q == '+') nb[i++] = *q++; while (i < 38 && (isdigit((u8)*q) || *q == '.')) nb[i++] = *q++; if ((*q == 'e' || *q == 'E') && (isdigit((u8)q[1]) || ((q[1] == '-' || q[1] == '+') && isdigit((u8)q[2])))) { nb[i++] = *q++; while (i < 38 && (isdigit((u8)*q) || *q == '-' || *q == '+')) nb[i++] = *q++; } nb[i] = 0; v = strtod(nb, &e); s = q; }
        if (*s == '%') { o->pct = v; return s + 1; } u = s; while (isalpha((u8)*s)) s++; if (s == u) { o->px = v; o->num = 1; return s; } o->px = v * unit(c, u, (int)(s - u), ok); return s; }
    if (isalpha((u8)*s) || *s == '-') { const char *f = s; int n, sign = 1; if (*s == '-') { if (s[1] == '-') { *ok = 0; return s + strlen(s); } sign = -1, s++, f = s; } while (isalnum((u8)*s) || *s == '-') s++; n = (int)(s - f);
        if (*s != '(') { if (n == 2 && !strnicmp(f, "pi", 2)) { o->px = 3.14159265 * sign; o->num = 1; return s; } *ok = 0; return s; }
        s++; if (n == 4 && !strnicmp(f, "calc", 4)) { s = ex_sum(c, s, o, ok); }
        else if ((n == 3 && (!strnicmp(f, "min", 3) || !strnicmp(f, "max", 3))) || (n == 5 && !strnicmp(f, "clamp", 5))) {
            Ex a[8]; int k = 0, i, best = 0; double w = c->p->vw, v[8]; for (;;) { if (k == 8) { *ok = 0; break; } s = ex_sum(c, s, &a[k], ok); v[k] = a[k].px + a[k].pct * w / 100; k++; while (ws(*s)) s++; if (*s != ',') break; s++; }
            if (n == 5) { if (k < 3) *ok = 0; else best = v[1] > v[2] ? 2 : 1, best = v[best] < v[0] ? 0 : best; } else for (i = 1; i < k; i++) if ((f[1] | 32) == 'i' ? v[i] < v[best] : v[i] > v[best]) best = i;       /* percentages: as if the window were around it */
            if (k) *o = a[best]; }
        else if (n == 3 && !strnicmp(f, "env", 3)) { const char *q = strchr(s, ','), *z = strchr(s, ')'); if (q && z && q < z) s = ex_sum(c, q + 1, o, ok); else if (z) s = z; }
        else if (n == 3 && !strnicmp(f, "abs", 3)) { s = ex_sum(c, s, o, ok); if (o->px < 0) o->px = -o->px; } else if (n == 5 && !strnicmp(f, "round", 5)) { const char *q = s; if (isalpha((u8)*q)) { while (*q && *q != ',') q++; if (*q) s = q + 1; } s = ex_sum(c, s, o, ok); while (*s && *s != ')') s++; } else { *ok = 0; return s + strlen(s); }
        while (ws(*s)) s++; if (*s == ')') s++; o->px *= sign; o->pct *= sign; return s; }
    *ok = 0; return *s ? s + 1 : s;
}
static const char *ex_mul(Cx *c, const char *s, Ex *o, int *ok) { s = ex_atom(c, s, o, ok); for (;;) { Ex b; char op; while (ws(*s)) s++; if (*s != '*' && *s != '/') return s; op = *s++; s = ex_atom(c, s, &b, ok); if (op == '*') { if (b.num) o->px *= b.px, o->pct *= b.px; else { double k = o->px; int nn = o->num; o->px = b.px * k; o->pct = b.pct * k; o->num = 0; if (!nn) *ok = 0; } } else { if (!b.px) { *ok = 0; return s; } o->px /= b.px; o->pct /= b.px; if (!b.num) o->num = 1; } } }
static const char *ex_sum(Cx *c, const char *s, Ex *o, int *ok) { s = ex_mul(c, s, o, ok); for (;;) { Ex b; char op; while (ws(*s)) s++; if (*s != '+' && *s != '-') return s; op = *s++; s = ex_mul(c, s, &b, ok); if (op == '+') o->px += b.px, o->pct += b.pct; else o->px -= b.px, o->pct -= b.pct; o->num &= b.num; } }
static int num(Cx *c, const char *s, float *o) { Ex e; int ok = 1; s = ex_atom(c, s, &e, &ok); while (ws(*s)) s++; if (!ok || *s) return 0; *o = (float)(e.pct ? e.pct / 100 : e.px); return 1; }
static int length(Cx *c, const char *s, Len *o) {
    Ex e; int ok = 1; const char *z; if (isw(s, "auto")) { o->t = L_AUTO; o->px = o->pct = 0; return 1; } if (isw(s, "none")) { o->t = L_NONE; return 1; }
    if (isw(s, "min-content")) { o->t = L_MIN; return 1; } if (isw(s, "max-content")) { o->t = L_MAX; return 1; } if (isw(s, "fit-content") || pre(s, "fit-content(") || isw(s, "-moz-fit-content")) { o->t = L_FIT; return 1; } if (isw(s, "stretch") || isw(s, "-webkit-fill-available")) { o->t = L_LEN; o->px = 0; o->pct = 100; return 1; }
    z = ex_atom(c, s, &e, &ok); while (ws(*z)) z++; if (!ok || *z) return 0; if (e.num && e.px != 0 && !c->p->quirks) return 0; o->t = L_LEN; o->px = (float)e.px; o->pct = (float)e.pct; return 1;
}
static int px(Cx *c, const char *s, float *o) { Len l; if (!length(c, s, &l) || l.t != L_LEN) return 0; *o = l.px; return 1; }

/* ---------------------------------------------------------------- selectors */
enum { S_TAG, S_ID, S_CLASS, S_ATTR, S_NTH, S_NLAST, S_NTYPE, S_NLTYPE, S_NOT, S_IS, S_HAS, S_ROOT, S_EMPTY, S_LINK, S_CHECKED, S_DISABLED, S_ENABLED, S_ONLY, S_ONLYT, S_FOCUS, S_NEVER, S_PLACE, S_SCOPE, S_LANG };
typedef struct Sim { struct Sim *next; u8 k, op, ci; int a, na, nb; const char *v; Sel **sub; int nsub; } Sim;
typedef struct { Sim *s; char comb; } Comp;                      /* comb: how the one to the left of it is related */
struct Sel { Comp *c; int nc, spec, pseudo; };
static Sel **sel_list(Page *p, const char *s, int *n, int relative);
static const char *ident(const char *s, char *o, int n) { int k = 0; while (namec((u8)*s)) { if (*s == '\\') { s++; if (isxdigit((u8)*s)) { int v = 0, i; for (i = 0; i < 6 && isxdigit((u8)*s); i++, s++) v = v * 16 + (isdigit((u8)*s) ? *s - '0' : (*s | 32) - 'a' + 10); if (ws(*s)) s++; if (v < 0x80) { if (k < n - 1) o[k++] = v; } else if (v < 0x800) { if (k < n - 2) o[k++] = 0xC0 | v >> 6, o[k++] = 0x80 | (v & 63); } else if (k < n - 3) o[k++] = 0xE0 | v >> 12, o[k++] = 0x80 | (v >> 6 & 63), o[k++] = 0x80 | (v & 63); continue; } if (!*s) break; } if (k < n - 1) o[k++] = *s; s++; } o[k] = 0; return s; }
static const char *group(Page *p, const char *s, char **o) { const char *a = s; int d = 1; char q = 0; for (; *s; s++) { if (q) { if (*s == '\\' && s[1]) s++; else if (*s == q) q = 0; } else if (*s == '"' || *s == '\'') q = *s; else if (*s == '(') d++; else if (*s == ')' && !--d) break; } *o = pstr(p, a, (int)(s - a)); return *s ? s + 1 : s; }      /* what is in ( ), s is behind the ( */
static void nth(const char *s, int *a, int *b) { char t[40]; int k = 0; char *q; for (; *s && k < 38; s++) if (!ws(*s)) t[k++] = tolower((u8)*s); t[k] = 0; *a = *b = 0; if (!strcmp(t, "odd")) { *a = 2; *b = 1; return; } if (!strcmp(t, "even")) { *a = 2; return; } if ((q = strchr(t, 'n'))) { *q = 0; *a = !*t || !strcmp(t, "+") ? 1 : !strcmp(t, "-") ? -1 : atoi(t); *b = atoi(q + 1); } else *b = atoi(t); }
static int sel_bad;                                               /* something in the last one is unknown: a script gets an error, as in other browsers */
static Sel *sel_one(Page *p, const char *s) {
    Comp c[24]; int nc = 0, spec = 0, pseudo = 0, bad = 0; char nm[200]; Sim *cur = 0; char comb = 0; Sel *r; int i, any = 0;
    if (nc < 24) memset(c, 0, sizeof c);
#define ADD(kind) (tmp = pa(p, sizeof *tmp), tmp->k = kind, tmp->next = cur, cur = tmp, any = 1, tmp)
    Sim *tmp;
    for (;;) {
        int gap = 0; while (ws(*s)) s++, gap = 1; if (!*s && !any && comb && comb != ' ') sel_bad = 1;
        if (!*s || *s == '>' || *s == '+' || *s == '~' || (gap && any)) {
            if (any) { if (nc == 24) return 0; c[nc].s = cur; c[nc].comb = comb; nc++; cur = 0; any = 0; comb = ' '; }
            if (!*s) break; if (*s == '>' || *s == '+' || *s == '~') { if (!nc) sel_bad = 1; comb = *s++; continue; } }
        if (*s == '*') { s++; ADD(S_TAG)->a = 0; if (*s == '|') s++; continue; } if (*s == '|') { s++; continue; }
        if (*s == '#') { s = ident(s + 1, nm, sizeof nm); ADD(S_ID)->a = atom(nm, -1); spec += 0x10000; continue; }
        if (*s == '.') { s = ident(s + 1, nm, sizeof nm); if (!nm[0]) return 0; ADD(S_CLASS)->a = atom(nm, -1); spec += 0x100; continue; }
        if (*s == '[') { Sim *m; s++; while (ws(*s)) s++; s = ident(s, nm, sizeof nm); if (*s == '|' && s[1] != '=') { s = ident(s + 1, nm, sizeof nm); } { char *z; for (z = nm; *z; z++) *z = tolower((u8)*z); } m = ADD(S_ATTR); m->a = atom(nm, -1); spec += 0x100; while (ws(*s)) s++;
            if (*s != ']') { if (*s != '=') { if (!strchr("^$*|~", *s)) sel_bad = 1; m->op = *s++; } else m->op = '='; if (*s == '=') s++; while (ws(*s)) s++; if (*s == '"' || *s == '\'') { char q = *s++; const char *a = s; char *w, *o; while (*s && *s != q) { if (*s == '\\' && s[1]) s++; s++; } o = pstr(p, a, (int)(s - a)); m->v = o; for (w = o; *o; ) { if (*o == '\\' && o[1]) o++; *w++ = *o++; } *w = 0; if (*s) s++; } else { s = ident(s, nm, sizeof nm); m->v = pstr(p, nm, -1); } while (ws(*s)) s++; if (*s == 'i' || *s == 'I') m->ci = 1, s++; else if (*s == 's') s++; while (ws(*s)) s++; } if (*s != ']') return 0; s++; if (m->a == A_type) m->ci = 1; continue; }
        if (*s == ':') {
            int two = s[1] == ':'; char *arg = 0; Sim *m; s = ident(s + 1 + two, nm, sizeof nm); { char *z; for (z = nm; *z; z++) *z = tolower((u8)*z); } if (*s == '(') s = group(p, s + 1, &arg);
            if (two || !strcmp(nm, "before") || !strcmp(nm, "after") || !strcmp(nm, "first-line") || !strcmp(nm, "first-letter")) { pseudo = !strcmp(nm, "before") ? 1 : !strcmp(nm, "after") ? 2 : 9; spec += 1; any = 1; continue; }
            spec += 0x100;
#define IS(x) !strcmp(nm, x)
            if (IS("first-child")) m = ADD(S_NTH), m->nb = 1; else if (IS("last-child")) m = ADD(S_NLAST), m->nb = 1; else if (IS("only-child")) ADD(S_ONLY); else if (IS("only-of-type")) ADD(S_ONLYT); else if (IS("first-of-type")) m = ADD(S_NTYPE), m->nb = 1; else if (IS("last-of-type")) m = ADD(S_NLTYPE), m->nb = 1;
            else if (IS("nth-child") && arg) { char *of = strstr(arg, " of "); m = ADD(S_NTH); nth(arg, &m->na, &m->nb); if (of) { *of = 0; nth(arg, &m->na, &m->nb); m->sub = sel_list(p, of + 4, &m->nsub, 0); } } else if (IS("nth-last-child") && arg) m = ADD(S_NLAST), nth(arg, &m->na, &m->nb); else if (IS("nth-of-type") && arg) m = ADD(S_NTYPE), nth(arg, &m->na, &m->nb); else if (IS("nth-last-of-type") && arg) m = ADD(S_NLTYPE), nth(arg, &m->na, &m->nb);
            else if ((IS("not") || IS("is") || IS("where") || IS("matches") || IS("-webkit-any") || IS("-moz-any") || IS("has")) && arg) { int k, most = 0; m = ADD(IS("not") ? S_NOT : IS("has") ? S_HAS : S_IS); spec -= 0x100; m->sub = sel_list(p, arg, &m->nsub, IS("has")); for (k = 0; k < m->nsub; k++) if (m->sub[k]->spec > most) most = m->sub[k]->spec; if (!IS("where")) spec += most; }
            else if (IS("root") || IS("host")) ADD(S_ROOT); else if (IS("scope")) ADD(S_SCOPE); else if (IS("empty")) ADD(S_EMPTY); else if (IS("link") || IS("any-link")) ADD(S_LINK); else if (IS("checked")) ADD(S_CHECKED); else if (IS("disabled")) ADD(S_DISABLED); else if (IS("enabled")) ADD(S_ENABLED); else if (IS("focus") || IS("focus-visible") || IS("focus-within")) ADD(S_FOCUS); else if (IS("placeholder-shown")) ADD(S_PLACE); else if (IS("lang") && arg) { m = ADD(S_LANG); m->v = arg; } else if (IS("defined") || IS("read-write") || IS("valid")) any = 1; else { static const char *known[] = { "hover", "active", "visited", "target", "required", "optional", "invalid", "in-range", "out-of-range", "read-only", "indeterminate", "default", "fullscreen", "modal", "open", "popover-open", "autofill", "dir", "host-context", "user-invalid", "user-valid", "target-within", "playing", "paused", "state", "current", "past", "future", 0 }; int k; for (k = 0; known[k] && strcmp(known[k], nm); k++); if (!known[k] && nm[0] != '-') sel_bad = 1; ADD(S_NEVER); }
            continue; }
        if (namec((u8)*s)) { char *z; s = ident(s, nm, sizeof nm); for (z = nm; *z; z++) *z = tolower((u8)*z); ADD(S_TAG)->a = atom(nm, -1); spec += 1; continue; }
        bad = 1; break;
    }
    if (bad || !nc) return 0;
    r = pa(p, sizeof *r); r->c = pa(p, nc * sizeof *c); r->nc = nc; r->spec = spec; r->pseudo = pseudo; for (i = 0; i < nc; i++) r->c[i] = c[nc - 1 - i];      /* from the right to the left */
    return r;
}
static Sel **sel_list(Page *p, const char *s, int *n, int relative) {
    char *t = pstr(p, s, -1), *a[200]; int k = split(t, ',', a, 200), i; Sel **r = pa(p, (k + 1) * sizeof *r); *n = 0;
    for (i = 0; i < k; i++) { Sel *q; if (relative && *a[i] != '>' && *a[i] != '+' && *a[i] != '~') { char *b = pa(p, strlen(a[i]) + 10); sprintf(b, ":scope %s", a[i]); q = sel_one(p, b); } else if (relative) { char *b = pa(p, strlen(a[i]) + 10); sprintf(b, ":scope%s", a[i]); q = sel_one(p, b); } else q = sel_one(p, a[i]); if (q) r[(*n)++] = q; else sel_bad = 1; }
    return r;
}
static Node *g_scope;
/* scripts ask for the same things over and over: what has been read once is kept */
typedef struct { const char *s; Sel **l; int n, bad; } SelC;
static Sel **sel_kept(Page *p, const char *s, int *n) {
    u32 h = 2166136261u; const char *q; SelC *c; if (!p->selc) p->selc = calloc(1024, sizeof(SelC)); for (q = s; *q; q++) h = (h ^ (u8)*q) * 16777619u; c = (SelC *)p->selc + (h & 1023);
    if (!c->s || strcmp(c->s, s)) { int k; Sel **l; sel_bad = 0; l = sel_list(p, s, &k, 0); c->bad = sel_bad; c->s = pstr(p, s, -1); c->l = l; c->n = k; } *n = c->n; sel_bad = c->bad; return c->l;
}
int css_selector(Page *p, const char *s) { int n; sel_kept(p, s, &n); return n && !sel_bad; }
static int sel_match(Page *p, Node *n, Sel *s, int i);
static Node *eprev(Node *n) { do n = n->prev; while (n && n->type != N_ELEM); return n; }
static Node *enext(Node *n) { do n = n->next; while (n && n->type != N_ELEM); return n; }
static int nth_ok(int a, int b, int k) { if (!a) return k == b; k -= b; return k % a == 0 && k / a >= 0; }
static int sim_ok(Page *p, Node *n, Sim *m) {
    int i, k; Node *q; const char *v;
    switch (m->k) {
    case S_TAG: return !m->a || n->tag == m->a;
    case S_ID: return n->id == m->a;
    case S_CLASS: for (i = 0; i < n->ncls; i++) if (n->cls[i] == m->a) return 1; return 0;
    case S_ATTR: v = attr(n, m->a); if (!v) return 0; if (!m->op) return 1; { int lv = (int)strlen(v), lm = (int)strlen(m->v); int (*cmp)(const char *, const char *, size_t) = m->ci ? strnicmp : strncmp;
        switch (m->op) { case '=': return lv == lm && !cmp(v, m->v, lv); case '^': return lm && lv >= lm && !cmp(v, m->v, lm); case '$': return lm && lv >= lm && !cmp(v + lv - lm, m->v, lm); case '*': if (!lm) return 0; for (i = 0; i + lm <= lv; i++) if (!cmp(v + i, m->v, lm)) return 1; return 0; case '|': return lv >= lm && !cmp(v, m->v, lm) && (lv == lm || v[lm] == '-'); case '~': if (!lm) return 0; for (i = 0; i + lm <= lv; i++) if ((!i || ws(v[i - 1])) && (i + lm == lv || ws(v[i + lm])) && !cmp(v + i, m->v, lm)) return 1; return 0; } return 0; }
    case S_NTH: if (m->sub) { int hit = 0; for (i = 0; i < m->nsub; i++) hit |= sel_match(p, n, m->sub[i], 0); if (!hit) return 0; for (k = 1, q = n; (q = eprev(q)); ) for (i = 0; i < m->nsub; i++) if (sel_match(p, q, m->sub[i], 0)) { k++; break; } return nth_ok(m->na, m->nb, k); } if (!m->na && m->nb == 1) return !eprev(n); for (k = 1, q = n; (q = eprev(q)); k++); return nth_ok(m->na, m->nb, k);
    case S_NLAST: if (!m->na && m->nb == 1) return !enext(n); for (k = 1, q = n; (q = enext(q)); k++); return nth_ok(m->na, m->nb, k);
    case S_NTYPE: for (k = 1, q = n; (q = eprev(q)); ) k += q->tag == n->tag; return nth_ok(m->na, m->nb, k);
    case S_NLTYPE: for (k = 1, q = n; (q = enext(q)); ) k += q->tag == n->tag; return nth_ok(m->na, m->nb, k);
    case S_NOT: for (i = 0; i < m->nsub; i++) if (sel_match(p, n, m->sub[i], 0)) return 0; return 1;
    case S_IS: for (i = 0; i < m->nsub; i++) if (sel_match(p, n, m->sub[i], 0)) return 1; return 0;
    case S_HAS: { Node *o = g_scope; int r = 0, deep = 0; g_scope = n; for (i = 0; i < m->nsub && !r; i++) { char cb = m->sub[i]->nc > 1 ? m->sub[i]->c[m->sub[i]->nc - 2].comb : ' '; Node *top = cb == '+' || cb == '~' ? n->parent : n; for (q = top->first; q && !r && deep < 3000; q = next_node(q, top), deep++) if (q->type == N_ELEM && sel_match(p, q, m->sub[i], 0)) r = 1; } g_scope = o; return r; }
    case S_ROOT: return n == p->html; case S_SCOPE: return g_scope ? n == g_scope : n == p->html;
    case S_EMPTY: for (q = n->first; q; q = q->next) if (q->type == N_ELEM || (q->type == N_TEXT && q->len)) return 0; return 1;
    case S_LINK: return (n->tag == T_a || n->tag == T_area) && attr(n, A_href);
    case S_CHECKED: return n->checked || (n->tag == T_option && attr(n, A_selected)); case S_DISABLED: return attr(n, A_disabled) != 0; case S_ENABLED: return (n->tag == T_input || n->tag == T_button || n->tag == T_select || n->tag == T_textarea) && !attr(n, A_disabled);
    case S_ONLY: return !eprev(n) && !enext(n); case S_ONLYT: for (q = n; (q = eprev(q)); ) if (q->tag == n->tag) return 0; for (q = n; (q = enext(q)); ) if (q->tag == n->tag) return 0; return 1;
    case S_FOCUS: return n->focus; case S_PLACE: return (n->tag == T_input || n->tag == T_textarea) && !(n->value ? *n->value : attr(n, A_value) ? *attr(n, A_value) : 0);
    case S_LANG: for (q = n; q; q = q->parent) if (q->type == N_ELEM && (v = attr(q, A_lang))) return !strnicmp(v, m->v, strlen(m->v)); return 0;
    }
    return 0;
}
static int comp_ok(Page *p, Node *n, Comp *c) { Sim *m; for (m = c->s; m; m = m->next) if (!sim_ok(p, n, m)) return 0; return 1; }
static int sel_match(Page *p, Node *n, Sel *s, int i) {
    if (!comp_ok(p, n, &s->c[i])) return 0; if (i == s->nc - 1) return 1;
    switch (s->c[i].comb) {
    case '>': n = n->parent; return n && n->type == N_ELEM && sel_match(p, n, s, i + 1);
    case '+': n = eprev(n); return n && sel_match(p, n, s, i + 1);
    case '~': while ((n = eprev(n))) if (sel_match(p, n, s, i + 1)) return 1; return 0;
    default: while ((n = n->parent) && n->type == N_ELEM) if (sel_match(p, n, s, i + 1)) return 1; return 0;
    }
}
int css_matches(Page *p, Node *n, const char *sel) { int k, i; Sel **l = sel_kept(p, sel, &k); for (i = 0; i < k; i++) if (!l[i]->pseudo && sel_match(p, n, l[i], 0)) return 1; return 0; }
Node *css_find(Page *p, Node *top, const char *sel, int all, Node ***list, int *cnt) {
    int k, i, cap = 0; Sel **l = sel_kept(p, sel, &k); Node *n, *o = g_scope; if (cnt) *cnt = 0; if (!k) return 0; if (top->type == N_ELEM) g_scope = top;
    for (n = top->first; n; n = next_node(n, top)) if (n->type == N_ELEM) for (i = 0; i < k; i++) if (!l[i]->pseudo && sel_match(p, n, l[i], 0)) { if (!all) { g_scope = o; return n; } if (*cnt == cap) *list = realloc(*list, (cap = cap * 2 + 16) * sizeof **list); (*list)[(*cnt)++] = n; break; }
    g_scope = o; return 0;
}

/* ---------------------------------------------------------------- @media */
static int media_num(Page *p, const char *s, double *v) { Cx c; Ex e; int ok = 1; const char *z; c.p = p; c.em = c.rem = 16; z = ex_atom(&c, s, &e, &ok); if (!ok) return 0; while (ws(*z)) z++; if (*z == '/') { Ex f; ex_atom(&c, z + 1, &f, &ok); if (f.px) e.px /= f.px; } *v = e.px; return 1; }
static int media_feature(Page *p, char *f) {                      /* what is in one ( ) */
    char *c, *op; double v, have, w = p->vw, h = p->vh; int lo = 0, hi = 0; char *z; while (ws(*f)) f++; for (z = f; *z && *z != ':'; z++) *z = tolower((u8)*z); z = f + strlen(f); while (z > f && ws(z[-1])) *--z = 0;
    if ((op = strpbrk(f, "<>="))) {                                /* (400px <= width < 700px) */
        char *n = strstr(f, "width"), *hh = strstr(f, "height"); int ok = 1; have = n ? w : hh ? h : strstr(f, "resolution") ? 1 : -1; if (have < 0) return 0; if (!n) n = hh ? hh : strstr(f, "resolution");
        if (op < n) { int lt = *op == '<', eq = op[1] == '='; char s = *op; *op = 0; if (!media_num(p, f, &v)) return 0; *op = s; ok = lt ? (eq ? v <= have : v < have) : s == '>' ? (eq ? v >= have : v > have) : v == have; op = strpbrk(n, "<>="); }
        if (ok && op) { int lt = *op == '<', eq = op[1] == '='; if (!media_num(p, op + 1 + eq, &v)) return 0; ok = lt ? (eq ? have <= v : have < v) : *op == '>' ? (eq ? have >= v : have > v) : have == v; } return ok; }
    c = strchr(f, ':'); if (c) { *c++ = 0; while (ws(*c)) c++; z = f + strlen(f); while (z > f && ws(z[-1])) *--z = 0; }
    if (!strncmp(f, "min-", 4)) lo = 1, f += 4; else if (!strncmp(f, "max-", 4)) hi = 1, f += 4;
    if (!strcmp(f, "width") || !strcmp(f, "device-width") || !strcmp(f, "inline-size")) have = w; else if (!strcmp(f, "height") || !strcmp(f, "device-height")) have = h; else if (!strcmp(f, "aspect-ratio")) have = w / h; else if (!strcmp(f, "resolution")) have = p->zoom; else if (!strcmp(f, "-webkit-min-device-pixel-ratio")) have = p->zoom, lo = 1; else if (!strcmp(f, "-webkit-device-pixel-ratio")) have = p->zoom;
    else if (!strcmp(f, "orientation")) return c && isw(c, w >= h ? "landscape" : "portrait"); else if (!strcmp(f, "prefers-color-scheme")) return c && isw(c, p->dark ? "dark" : "light"); else if (!strcmp(f, "prefers-reduced-motion")) return !c || isw(c, "reduce"); else if (!strcmp(f, "hover") || !strcmp(f, "any-hover")) return !c || isw(c, "hover"); else if (!strcmp(f, "pointer") || !strcmp(f, "any-pointer")) return !c || isw(c, "fine"); else if (!strcmp(f, "color") || !strcmp(f, "grid")) return *f == 'c'; else if (!strcmp(f, "scripting")) return c && isw(c, p->js ? "enabled" : "none"); else if (!strcmp(f, "display-mode")) return c && isw(c, "browser"); else if (!strcmp(f, "prefers-contrast") || !strcmp(f, "forced-colors") || !strcmp(f, "inverted-colors")) return c && (isw(c, "no-preference") || isw(c, "none")); else return 0;
    if (!c) return have != 0; if (!media_num(p, c, &v)) return 0; return lo ? have >= v - .01 : hi ? have <= v + .01 : fabs(have - v) < .02;
}
static int media_cond(Page *p, char **s) {                        /* a and b, a or b, not a, ( ... ) */
    int r = 1, first = 1, neg = 0, mode = 0; char *q = *s;
    for (;;) {
        int v; char w[24]; int k = 0; while (ws(*q)) q++; if (!*q || *q == ')' || *q == ',') break;
        if (*q == '(') { char *a = q + 1, *z = a; int d = 1; for (; *z; z++) if (*z == '(') d++; else if (*z == ')' && !--d) break; { char sv = *z; char *t; *z = 0; t = a; while (ws(*t)) t++; if (*t == '(' || pre(t, "not ") || pre(t, "not(")) v = media_cond(p, &t); else { char f[300]; snprintf(f, sizeof f, "%s", a); v = media_feature(p, f); } *z = sv; q = *z ? z + 1 : z; } }
        else { while (isalpha((u8)*q) || *q == '-') { if (k < 23) w[k++] = tolower((u8)*q); q++; } w[k] = 0; if (!k) { q++; continue; } if (!strcmp(w, "and")) { mode = 0; continue; } if (!strcmp(w, "or")) { mode = 1; continue; } if (!strcmp(w, "not")) { neg = !neg; continue; } if (!strcmp(w, "only")) continue; if (*q == '(') { char *z = q; int d = 0; for (; *z; z++) if (*z == '(') d++; else if (*z == ')' && !--d) { z++; break; } q = z; v = 1; } else v = !strcmp(w, "all") || !strcmp(w, "screen"); }
        if (neg) v = !v, neg = 0; if (first) r = v; else if (mode) r |= v; else r &= v; first = 0;
    }
    *s = q; return r;
}
int css_media(Page *p, const char *q, int n) { char *b, *a[40]; int k, i, r = 0; if (n < 0) n = (int)strlen(q); b = pstr(p, q, n); k = split(b, ',', a, 40); if (!k) return 1; for (i = 0; i < k; i++) { char *s = a[i]; if (pre(s, "not ") && !strchr(s, '(')) { s += 4; r |= !media_cond(p, &s); } else if (pre(s, "not ") && isalpha((u8)s[4])) { s += 4; r |= !media_cond(p, &s); } else r |= media_cond(p, &s); } return r; }

/* ---------------------------------------------------------------- style sheets */
const char *css_url(Page *p, const char *base, const char *s, int n) { char l[4096], u[4096]; int k = 0, i; while (n && ws(*s)) s++, n--; while (n && ws(s[n - 1])) n--; if (n > 1 && (*s == '"' || *s == '\'')) s++, n -= 2; if (n >= 5 && !strncmp(s, "data:", 5)) { char *r = pstr(p, s, n), *w = r, *o = r; while (*o) { if (*o == '\\' && o[1]) o++; *w++ = *o++; } *w = 0; return r; } for (i = 0; i < n && k < 4090; i++) { if (s[i] == '\\' && i + 1 < n) i++; l[k++] = s[i]; } l[k] = 0; url_join(base, l, u, sizeof u); return pstr(p, u, -1); }
static char *strip(Page *p, const char *s, int n, const char *base) {      /* without comments; addresses made whole */
    char *r = pa(p, n + 1), *o = r; const char *e = s + n; char q = 0; int cap = n; (void)cap;
    while (s < e) { if (q) { if (*s == '\\' && s + 1 < e) { *o++ = *s++; *o++ = *s++; continue; } if (*s == q || *s == '\n') q = 0; *o++ = *s++; } else if (*s == '"' || *s == '\'') q = *s, *o++ = *s++; else if (*s == '/' && s + 1 < e && s[1] == '*') { const char *z = s + 2; while (z + 1 < e && !(z[0] == '*' && z[1] == '/')) z++; s = z + 2; *o++ = ' '; } else if (*s == '\0') s++; else *o++ = *s++; }
    *o = 0; (void)base; return r;
}
static int layer_no(Page *p, const char *s, int n) { int a, i; while (n && ws(*s)) s++, n--; while (n && ws(s[n - 1])) n--; a = n ? atom(s, n) : -1 - p->nlayers; for (i = 0; i < p->nlayers; i++) if (p->layers[i] == a) return i; if (p->nlayers == 64) return 63; p->layers[p->nlayers] = a; return p->nlayers++; }
typedef struct { Page *p; const char *base; int ua, layer; const char *up; } Rx;      /* up: the selector around it (nesting) */
static void rules(Rx *x, char *s, char *e);
static Decl *decls(Page *p, char *s, char *e, int *n, const char *base) {
    Decl tmp[400]; int k = 0; Decl *r;
    while (s < e) {
        char *a, *b, *v, *z, q = 0; int d = 0, pr, imp = 0; while (s < e && (ws(*s) || *s == ';')) s++; if (s >= e) break;
        for (a = s; s < e && *s != ':' && *s != ';'; s++); if (s >= e || *s == ';') continue; b = s++; while (b > a && ws(b[-1])) b--; while (s < e && ws(*s)) s++;
        for (v = s; s < e; s++) { if (q) { if (*s == '\\') s++; else if (*s == q) q = 0; } else if (*s == '"' || *s == '\'') q = *s; else if (*s == '(' || *s == '{' || *s == '[') d++; else if (*s == ')' || *s == '}' || *s == ']') d--; else if (*s == ';' && d <= 0) break; }
        z = s; while (z > v && ws(z[-1])) z--; if (z - v > 10) { char *w = z - 9; if (!strnicmp(w, "important", 9)) { while (w > v && ws(w[-1])) w--; if (w > v && w[-1] == '!') { imp = 1; z = w - 1; while (z > v && ws(z[-1])) z--; } } }
        if (k == 400 || z < v) continue;
        if (b - a > 2 && a[0] == '-' && a[1] == '-') { tmp[k].prop = P_custom; tmp[k].imp = imp; tmp[k].val = pa(p, 8 + (z - v) + 1); *(int *)tmp[k].val = atom(a, (int)(b - a)); memcpy((char *)tmp[k].val + 8, v, z - v); k++; continue; }
        if (!(pr = prop_find(a, (int)(b - a))) || z == v) continue; tmp[k].prop = pr; tmp[k].imp = imp;
        { char *u = 0, *w; for (w = v; w + 4 <= z; w++) if ((*w == 'u' || *w == 'U') && !strnicmp(w, "url(", 4) && (w == v || !namec((u8)w[-1]))) { u = w; break; }
          if (u && base) { char *o = pa(p, (z - v) + 4200 * 2), *t = o; for (w = v; w < z; ) { if ((*w == 'u' || *w == 'U') && w + 4 <= z && !strnicmp(w, "url(", 4)) { char *f = w + 4, *g = f, qq = 0; const char *full; while (g < z) { if (qq) { if (*g == '\\') g++; else if (*g == qq) qq = 0; } else if (*g == '"' || *g == '\'') qq = *g; else if (*g == ')') break; g++; } full = css_url(p, base, f, (int)(g - f)); if ((size_t)(t - o) + strlen(full) + 20 > (size_t)(z - v) + 8300) { break; } t += sprintf(t, "url(\"%s\")", full); w = g + 1; } else *t++ = *w++; } *t = 0; tmp[k].val = o; } else tmp[k].val = pstr(p, v, (int)(z - v)); }
        k++;
    }
    r = pa(p, (k + 1) * sizeof *r); memcpy(r, tmp, k * sizeof *r); *n = k; return r;
}
static void rule_add(Rx *x, Sel *s, Decl *d, int nd) { Page *p = x->p; Rule *r; if (p->nrules == p->caprules) p->rules = realloc(p->rules, (p->caprules = p->caprules * 2 + 1024) * sizeof *p->rules); r = &p->rules[p->nrules++]; r->sel = s; r->d = d; r->nd = nd; r->key = (u64)(x->ua ? 0 : 1) << 60 | (u64)(x->ua ? 0 : x->layer) << 52 | (u64)(s->spec & 0xffffff) << 28 | (p->norder & 0xfffffff); }
/* from s (inside a block or a sheet) to the end of the next statement: *b is its { or 0, the result where it ends */
static char *statement(char *s, char *e, char **b) {
    int d = 0; char q = 0; *b = 0; for (; s < e; s++) { if (q) { if (*s == '\\') s++; else if (*s == q || *s == '\n') q = 0; } else if (*s == '"' || *s == '\'') q = *s; else if (*s == '(' || *s == '[') d++; else if (*s == ')' || *s == ']') { if (d) d--; } else if (*s == ';' && !d) return s; else if (*s == '}' && !d) return s; else if (*s == '{') { *b = s; break; } }
    if (!*b) return e; for (d = 0, q = 0; s < e; s++) { if (q) { if (*s == '\\') s++; else if (*s == q || *s == '\n') q = 0; } else if (*s == '"' || *s == '\'') q = *s; else if (*s == '{') d++; else if (*s == '}' && !--d) return s; } return e;
}
static int supports(Page *p, char *s) {
    int r = 1, first = 1, neg = 0, mode = 0;
    for (;;) { int v; while (ws(*s)) s++; if (!*s) break; if (pre(s, "and") && !namec((u8)s[3])) { mode = 0; s += 3; continue; } if (pre(s, "or") && !namec((u8)s[2])) { mode = 1; s += 2; continue; } if (pre(s, "not") && !namec((u8)s[3])) { neg = !neg; s += 3; continue; }
        if (pre(s, "selector(")) { char *in; s = (char *)group(p, s + 9, &in); v = sel_one(p, in) != 0 && !strstr(in, ":has(:"); } else if (*s == '(') { char *in, *t, *c; s = (char *)group(p, s + 1, &in); t = in; while (ws(*t)) t++; if (*t == '(' || pre(t, "not ") || pre(t, "selector(")) v = supports(p, t); else { c = strchr(t, ':'); if (c) { int n = (int)(c - t); while (n && ws(t[n - 1])) n--; v = (n > 2 && t[0] == '-' && t[1] == '-') || prop_find(t, n) != 0; if (v && strstr(c, "subgrid")) v = 0; } else v = 0; } }
        else { while (*s && !ws(*s) && *s != '(') s++; if (*s == '(') { char *in; s = (char *)group(p, s + 1, &in); } v = 0; }
        if (neg) v = !v, neg = 0; if (first) r = v; else if (mode) r |= v; else r &= v; first = 0; }
    return r;
}
static int depth_;
static void block(Rx *x, char *a, char *b, char *s, char *e);
static void style_body(Rx *x, const char *sel, char *s, char *e) {       /* declarations, and perhaps rules inside */
    Page *p = x->p; char *own = pa(p, e - s + 2), *o = own, *t, *b, *z; int nested = 0, n, k, i; Sel **l; Decl *d;
    for (t = s; t < e; ) { char *a; while (t < e && (ws(*t) || *t == ';' || *t == '}')) t++; if (t >= e) break; a = t; z = statement(t, e, &b); if (b && !(a[0] == '-' && a[1] == '-')) { nested = 1; t = z + 1; continue; } if (b) while (z < e && *z != ';') z++; memcpy(o, a, z - a); o += z - a; *o++ = ';'; t = z; }
    d = decls(p, own, o, &n, x->base);
    if (n) { l = sel_list(p, sel, &k, 0); for (i = 0; i < k; i++) if (l[i]->pseudo < 3) rule_add(x, l[i], d, n); p->norder++; }
    if (nested && depth_ < 8) { Rx y = *x; y.up = sel; depth_++; for (t = s; t < e; ) { char *a; while (t < e && (ws(*t) || *t == ';' || *t == '}')) t++; if (t >= e) break; a = t; z = statement(t, e, &b); if (b && !(a[0] == '-' && a[1] == '-')) block(&y, a, b, b + 1, z); else if (b) while (z < e && *z != ';') z++; t = z + 1; } depth_--; }
}
static void rules(Rx *x, char *s, char *e) {
    while (s < e) {
        char *a, *b, *z; while (s < e && (ws(*s) || *s == ';' || *s == '}')) s++; if (s >= e) break; if (!strncmp(s, "<!--", 4)) { s += 4; continue; } if (!strncmp(s, "-->", 3)) { s += 3; continue; }
        a = s; z = statement(s, e, &b); if (b) block(x, a, b, b + 1, z);
        else if (pre(a, "@layer")) { char *q = a + 6, *c; while (q < z) { for (c = q; c < z && *c != ','; c++); layer_no(x->p, q, (int)(c - q)); q = c + 1; } }
        s = z + 1;
    }
}
/* a font that the page brings along. Of the files that it offers the one that can be read here is taken */
static void font_face(Page *p, char *s, char *e, const char *base) {
    char *c = pstr(p, s, (int)(e - s)), *a[40]; int n = split(c, ';', a, 40), i, k; FontFace *f = pa(p, sizeof *f), **l; int best = 0; f->w0 = f->w1 = 400;
    for (i = 0; i < n; i++) {
        char *v = strchr(a[i], ':'); if (!v) continue; *v++ = 0; while (ws(*v)) v++; { char *z = a[i] + strlen(a[i]); while (z > a[i] && ws(z[-1])) *--z = 0; }
        if (!stricmp(a[i], "font-family")) { char *z; if (*v == '"' || *v == '\'') { z = strchr(v + 1, *v); v++; if (z) *z = 0; } strlwr(v); for (z = v + strlen(v); z > v && ws(z[-1]); ) *--z = 0; f->name = atom(v, -1); }
        else if (!stricmp(a[i], "font-weight")) { char *z; f->w0 = f->w1 = isdigit((u8)*v) ? atoi(v) : !strnicmp(v, "bold", 4) ? 700 : 400; for (z = v; isdigit((u8)*z); z++); while (ws(*z)) z++; if (isdigit((u8)*z)) f->w1 = atoi(z); }
        else if (!stricmp(a[i], "font-style")) f->italic = !strnicmp(v, "italic", 6) || !strnicmp(v, "oblique", 7);
        else if (!stricmp(a[i], "src")) { char *b[30]; int m = split(v, ',', b, 30); for (k = 0; k < m; k++) { char *u = strstr(b[k], "url("), *z, *fm, low[400]; int good; if (!u) continue; u += 4; if (*u == '"' || *u == '\'') { z = strchr(u + 1, *u); u++; } else z = strchr(u, ')'); if (!z) continue; fm = strstr(z, "format("); snprintf(low, sizeof low, "%.*s", (int)(z - u > 390 ? 390 : z - u), u); strlwr(low); if (strstr(low, ".eot") || (fm && (strstr(fm, "embedded") || strstr(fm, "svg"))) || strstr(low, ".svg")) continue;
                good = strstr(low, ".woff2") || (fm && strstr(fm, "woff2")) ? (brotli_ready() ? 3 : 0) : strstr(low, ".woff") || (fm && strstr(fm, "woff")) ? 2 : 1; if (good > best) best = good, f->url = css_url(p, base, u, (int)(z - u)); } }
        else if (!stricmp(a[i], "unicode-range")) { char *b[300]; int m = split(v, ',', b, 300); f->r = pa(p, m * sizeof *f->r); for (k = 0; k < m; k++) { char *q = b[k]; int lo = 0, hi = 0; if (*q != 'U' && *q != 'u') continue; q += 2; while (isxdigit((u8)*q) || *q == '?') { int d = *q == '?' ? 0 : isdigit((u8)*q) ? *q - '0' : (*q | 32) - 'a' + 10; lo = lo * 16 + d; hi = hi * 16 + (*q == '?' ? 15 : d); q++; } if (*q == '-') hi = (int)strtol(q + 1, 0, 16); f->r[f->nr].a = lo; f->r[f->nr++].b = hi; } }
    }
    if (!f->name || !f->url) return; for (l = &p->faces; *l; l = &(*l)->next) if ((*l)->name == f->name && (*l)->w0 == f->w0 && (*l)->w1 == f->w1 && (*l)->italic == f->italic && !strcmp((*l)->url, f->url)) return;
    { FontFace *g = malloc(sizeof *g); *g = *f; g->url = strdup(f->url); if (f->nr) { g->r = malloc(f->nr * sizeof *g->r); memcpy(g->r, f->r, f->nr * sizeof *g->r); } else g->r = 0; g->next = 0; *l = g; }      /* stays when the sheets are read again */
}
/* one block: a..b is what stands in front of it, s..e what is inside */
static void block(Rx *x, char *a, char *b, char *s, char *e) {
    Page *p = x->p; char *h; while (b > a && ws(b[-1])) b--; h = pstr(p, a, (int)(b - a));
    if (*h == '@') {
        Rx y = *x; int go = 0;
        if (pre(h, "@media")) go = css_media(p, h + 6, -1); else if (pre(h, "@supports")) go = supports(p, h + 9); else if (pre(h, "@layer")) { y.layer = layer_no(p, h + 6, (int)strlen(h + 6)); go = 1; }
        else if (pre(h, "@container")) { char *q = strchr(h, '('); go = q && !strstr(h, "style(") && css_media(p, q, -1); }
        else if (pre(h, "@font-face")) { if (!x->ua) font_face(p, s, e, x->base); return; }
        if (!go) return; if (x->up) style_body(&y, x->up, s, e); else rules(&y, s, e); return;
    }
    if (x->up) {                                                     /* & stands for the selector around it */
        char *c[100]; int k = split(h, ',', c, 100), i, lu = (int)strlen(x->up); size_t cap = 0; char *o, *w; for (i = 0; i < k; i++) { char *q; cap += strlen(c[i]) + lu + 20; for (q = c[i]; *q; q++) if (*q == '&') cap += lu + 8; } if (cap > 100000) return; o = w = pa(p, cap + 1);
        for (i = 0; i < k; i++) { char *q; if (i) *w++ = ','; if (!strchr(c[i], '&')) w += sprintf(w, ":is(%s) %s", x->up, c[i]); else for (q = c[i]; *q; q++) if (*q == '&') w += sprintf(w, ":is(%s)", x->up); else *w++ = *q; } *w = 0; h = o; }
    style_body(x, h, s, e);
}
void css_sheet(Page *p, const char *s, int n, const char *base, int ua) {
    Rx x; char *t; props_init(); memset(&x, 0, sizeof x); x.p = p; x.base = base; x.ua = ua; x.layer = 255; t = strip(p, s, n, base); rules(&x, t, t + strlen(t)); free(p->index); p->index = 0;
}

/* ---------------------------------------------------------------- values -> Style */
static const char *var_find(Vars *v, int name) { for (; v; v = v->up) { u32 i = (u32)name * 2654435761u % v->cap, k; for (k = 0; k < (u32)v->cap && v->h[i].name; k++, i = (i + 1) % v->cap) if (v->h[i].name == name) return v->h[i].val; } return 0; }
/* var(--a, fallback) replaced; 0 when a name has no value */
static char *var_sub(Page *p, const char *s, Vars *v, int deep) {
    const char *q = strstr(s, "var("); char *in, *r, *c, *val; const char *rest, *got; int n;
    if (!q) return (char *)s; if (deep > 24) return 0; while (q > s && namec((u8)q[-1])) { q = strstr(q + 1, "var("); if (!q) return (char *)s; }
    rest = group(p, q + 4, &in); while (ws(*in)) in++; for (c = in; *c && *c != ',' && !ws(*c); c++); n = (int)(c - in); while (ws(*c)) c++;
    n = atom_find(in, n); got = n ? var_find(v, n) : 0; if (got && *got == 1) got = 0;
    if (!got) { if (*c != ',') return 0; val = var_sub(p, c + 1, v, deep + 1); if (!val) return 0; } else val = var_sub(p, got, v, deep + 1); if (!val) return 0;
    if (strlen(val) > 60000) return 0; r = pa(p, (q - s) + strlen(val) + strlen(rest) + 3); memcpy(r, s, q - s); sprintf(r + (q - s), "%s%s", val, rest); return var_sub(p, r, v, deep + 1);
}
static Style init_;                                              /* what everything starts from */
static void style_init(void) {
    Style *s = &init_; int i; if (s->fsize) return; s->color = s->fill = 0xff000000; s->fsize = 16; s->lheight = 0; s->weight = 400; s->lstype = LS_DISC; s->display = D_INLINE; s->opacity = 1; s->zauto = 1; s->scale = 1; s->shrink = 1; s->maxw.t = s->maxh.t = L_NONE;
    s->decoc = s->outc = 0; for (i = 0; i < 4; i++) s->m[i].t = s->p[i].t = s->rad[i].t = L_LEN, s->bw[i] = 3; s->outw = 3; s->minw.t = s->minh.t = L_AUTO; s->acol.a.t = s->acol.b.t = s->arow.a.t = s->arow.b.t = L_AUTO; s->basis.t = L_AUTO;
}
typedef struct { const char *w; int v; } Kw;
static int kw(const char *s, const Kw *k, int *o) { for (; k->w; k++) if (isw(s, k->w)) { *o = k->v; return 1; } return 0; }
static const Kw k_disp[] = { {"none",D_NONE},{"inline",D_INLINE},{"block",D_BLOCK},{"inline-block",D_INLINE_BLOCK},{"flex",D_FLEX},{"-webkit-box",D_BLOCK},{"-webkit-flex",D_FLEX},{"inline-flex",D_INLINE_FLEX},{"grid",D_GRID},{"inline-grid",D_INLINE_GRID},{"table",D_TABLE},{"inline-table",D_INLINE_TABLE},{"table-row-group",D_ROWGROUP},{"table-header-group",D_ROWGROUP},{"table-footer-group",D_ROWGROUP},{"table-row",D_ROW},{"table-cell",D_CELL},{"table-caption",D_CAPTION},{"table-column",D_COL},{"table-column-group",D_COL},{"list-item",D_LIST_ITEM},{"contents",D_CONTENTS},{"flow-root",D_FLOW_ROOT},{"ruby",D_INLINE},{0,0} };
static const Kw k_pos[] = { {"static",POS_STATIC},{"relative",POS_REL},{"absolute",POS_ABS},{"fixed",POS_FIXED},{"sticky",POS_STICKY},{"-webkit-sticky",POS_STICKY},{0,0} };
static const Kw k_ta[] = { {"left",TA_LEFT},{"start",TA_LEFT},{"right",TA_RIGHT},{"end",TA_RIGHT},{"center",TA_CENTER},{"-webkit-center",TA_CENTER},{"-moz-center",TA_CENTER},{"justify",TA_JUSTIFY},{0,0} };
static const Kw k_ws[] = { {"normal",WS_NORMAL},{"nowrap",WS_NOWRAP},{"pre",WS_PRE},{"pre-wrap",WS_PREWRAP},{"break-spaces",WS_PREWRAP},{"pre-line",WS_PRELINE},{0,0} };
static const Kw k_va[] = { {"baseline",VA_BASE},{"sub",VA_SUB},{"super",VA_SUPER},{"top",VA_TOP},{"middle",VA_MIDDLE},{"bottom",VA_BOTTOM},{"text-top",VA_TTOP},{"text-bottom",VA_TBOTTOM},{0,0} };
static const Kw k_bs[] = { {"none",BS_NONE},{"hidden",BS_NONE},{"solid",BS_SOLID},{"dashed",BS_DASHED},{"dotted",BS_DOTTED},{"double",BS_DOUBLE},{"inset",BS_INSET},{"outset",BS_OUTSET},{"groove",BS_SOLID},{"ridge",BS_SOLID},{0,0} };
static const Kw k_ls[] = { {"none",LS_NONE},{"disc",LS_DISC},{"circle",LS_CIRCLE},{"square",LS_SQUARE},{"decimal",LS_DECIMAL},{"decimal-leading-zero",LS_DECIMAL},{"lower-alpha",LS_ALPHA},{"lower-latin",LS_ALPHA},{"upper-alpha",LS_UALPHA},{"upper-latin",LS_UALPHA},{"lower-roman",LS_ROMAN},{"upper-roman",LS_UROMAN},{0,0} };
static const Kw k_al[] = { {"normal",AL_AUTO},{"auto",AL_AUTO},{"start",AL_START},{"flex-start",AL_START},{"self-start",AL_START},{"left",AL_START},{"end",AL_END},{"flex-end",AL_END},{"self-end",AL_END},{"right",AL_END},{"center",AL_CENTER},{"stretch",AL_STRETCH},{"baseline",AL_BASELINE},{"space-between",AL_BETWEEN},{"space-around",AL_AROUND},{"space-evenly",AL_EVENLY},{0,0} };
static const Kw k_fdir[] = { {"row",0},{"column",1},{"row-reverse",2},{"column-reverse",3},{0,0} };
static const Kw k_fw[] = { {"xx-small",9},{"x-small",10},{"small",13},{"medium",16},{"large",18},{"x-large",24},{"xx-large",32},{"xxx-large",48},{0,0} };

static int family(Page *pg, FontFace **ff, const char *s) { char b[300], *a[20]; int i, n; snprintf(b, sizeof b, "%s", s); n = split(b, ',', a, 20); for (i = 0; i < n; i++) { char *t = a[i], *z; if (*t == '"' || *t == '\'') { t++; if ((z = strrchr(t, a[i][0]))) *z = 0; } strlwr(t); if (pg && pg->faces && !*ff) { int nm = atom_find(t, -1); FontFace *q; for (q = pg->faces; nm && q; q = q->next) if (q->name == nm) { *ff = q; break; } } if (strstr(t, "mono") || strstr(t, "courier") || strstr(t, "consolas") || strstr(t, "menlo")) return F_MONO; if (!strcmp(t, "serif") || strstr(t, "georgia") || strstr(t, "times") || strstr(t, "garamond") || strstr(t, "palatino") || strstr(t, "cambria") || strstr(t, "liberation serif") || strstr(t, "merriweather") || strstr(t, "playfair")) return F_SERIF; if (!strcmp(t, "sans-serif") || !strcmp(t, "arial") || strstr(t, "helvetica") || !strcmp(t, "system-ui") || strstr(t, "segoe") || !strcmp(t, "roboto") || strstr(t, "verdana") || strstr(t, "liberation sans") || strstr(t, "inter")) return F_SANS; } return F_SANS; }
static void edges(Style *s, Cx *c, char **a, int n, Len *o) { static const u8 from[5][4] = { {0,0,0,0},{0,0,0,0},{0,1,0,1},{0,1,2,1},{0,1,2,3} }; Len t[4]; int i; if (n > 4) return; for (i = 0; i < n; i++) if (!length(c, a[i], &t[i])) return; for (i = 0; i < 4; i++) o[i] = t[from[n][i]]; (void)s; }
static int bwidth(Cx *c, const char *s, float *o) { if (isw(s, "thin")) { *o = 1; return 1; } if (isw(s, "medium")) { *o = 3; return 1; } if (isw(s, "thick")) { *o = 5; return 1; } return px(c, s, o); }
static void border1(Style *s, Cx *c, char *v, float *w, u8 *st, u32 *col) { char *a[6]; int n = split(v, ' ', a, 6), i, k, ok; float f; u32 q; *w = 3; *st = 0; *col = 1; for (i = 0; i < n; i++) if (kw(a[i], k_bs, &k)) *st = k; else if (bwidth(c, a[i], &f)) *w = f; else { q = css_color(a[i], 1, &ok); if (ok) *col = q; } (void)s; }      /* colour 1: the letters' own */
static int posval(Cx *c, const char *s, Len *o, int *axis);
static Gradient *gradient(Page *p, const char *v, u32 cur) {
    char *in, *a[40], *f; int n, i, k = 0, first = 0, m, lin; Gradient *g; const char *par = strchr(v, '('); if (!par) return 0; lin = strstr(v, "linear") && strstr(v, "linear") < par; group(p, par + 1, &in); n = split(in, ',', a, 40); if (n < 2) return 0; g = pa(p, sizeof *g); g->angle = 180; g->radial = lin ? 0 : strstr(v, "conic") && strstr(v, "conic") < par ? 2 : 1; g->cxp = g->cyp = 50; if (g->radial == 2) g->angle = 0; g->repeat = pre(v, "repeating"); f = a[0];
    if (lin && (isdigit((u8)*f) || *f == '-' || *f == '.') && strpbrk(f, "dtg")) { g->angle = (float)cnum(f, 360, 0); first = 1; } else if (lin && pre(f, "to ")) { int t = strstr(f, "top") != 0, b = strstr(f, "bottom") != 0, l = strstr(f, "left") != 0, r = strstr(f, "right") != 0; g->angle = t ? (r ? 45 : l ? 315 : 0) : b ? (r ? 135 : l ? 225 : 180) : r ? 90 : 270; g->corner = (t || b) && (l || r); first = 1; } else if (!lin) {
        int ok, m2, j, ax, np = 0; char tmp[200], *x[10]; Cx cx; Len q; float ex[2] = { 0, 0 }; int ne = 0; cx.p = p; cx.em = cx.rem = 16; snprintf(tmp, sizeof tmp, "%s", f); m2 = split(tmp, ' ', x, 10); css_color(m2 ? x[0] : "", 0, &ok);
        if (!ok) { first = 1; for (j = 0; j < m2; j++) { if (isw(x[j], "circle")) g->circle = 1; else if (isw(x[j], "closest-side")) g->ext = 1; else if (isw(x[j], "farthest-side")) g->ext = 2; else if (isw(x[j], "closest-corner")) g->ext = 3; else if (isw(x[j], "from") && j + 1 < m2) g->angle = (float)cnum(x[++j], 360, 0); else if (isw(x[j], "at")) { for (j++; j < m2; j++) if (posval(&cx, x[j], &q, &ax)) { if (ax == 2 || (np == 1 && ax != 1)) g->cy = q.px, g->cyp = q.pct; else g->cx = q.px, g->cxp = q.pct; np++; } } else if (ne < 2 && length(&cx, x[j], &q) && q.t == L_LEN) ex[ne++] = q.pct ? -q.pct : q.px; }
            if (ne) g->ext = 4, g->rx = ex[0], g->ry = ne > 1 ? ex[1] : ex[0]; } } else if (pre(f, "in ")) first = 1;
    for (i = first; i < n && k < 12; i++) { char *x[4]; int ok, j; u32 c; m = split(a[i], ' ', x, 4); if (!m) continue; c = css_color(x[0], cur, &ok); if (!ok) { if (m == 1 && strchr(x[0], '%')) continue; return 0; } g->c[k] = c; g->at[k] = -1; for (j = 1; j < m && j < 3 && k < 12; j++) { if (j > 1) { k++; if (k >= 12) break; g->c[k] = c; } g->at[k] = strchr(x[j], '%') ? (float)atof(x[j]) / 100 : strstr(x[j], "deg") ? (float)atof(x[j]) / 360 : -1 - (float)atof(x[j]); if (g->at[k] == -1) g->at[k] = 0; } k++; }
    if (!k) return 0; if (k > 12) k = 12; g->n = k; return g;                          /* at below -1: pixels */
}
static void bg_image(Page *p, Style *s, char *v) {
    char *a[8]; int n = split(v, ',', a, 8), i; Bg *old = s->bgs, **t; s->bgs = 0; t = &s->bgs;
    for (i = 0; i < n; i++) { Bg *b = pa(p, sizeof *b); if (old) { *b = *old; old = old->next; } b->next = 0; b->g = 0; b->url = 0; b->img = 0; if (pre(a[i], "url(")) { char *in, *q; group(p, a[i] + 4, &in); while (ws(*in)) in++; if (*in == '"' || *in == '\'') { in++; if ((q = strrchr(in, in[-1]))) *q = 0; } if (*in) b->url = in; } else if (strstr(a[i], "gradient(")) b->g = gradient(p, a[i], s->color); else if (strstr(a[i], "image-set(")) { char *q = strstr(a[i], "url("), *in, *z; if (q) { group(p, q + 4, &in); if (*in == '"' || *in == '\'') { in++; if ((z = strrchr(in, in[-1]))) *z = 0; } b->url = in; } } *t = b; t = &b->next; }
}
static int posval(Cx *c, const char *s, Len *o, int *axis) { *axis = 0; o->t = L_LEN; o->px = 0; if (isw(s, "left")) { o->pct = 0; *axis = 1; return 1; } if (isw(s, "right")) { o->pct = 100; *axis = 1; return 1; } if (isw(s, "top")) { o->pct = 0; *axis = 2; return 1; } if (isw(s, "bottom")) { o->pct = 100; *axis = 2; return 1; } if (isw(s, "center")) { o->pct = 50; return 1; } return length(c, s, o) && o->t == L_LEN; }
static void bg_pos(Cx *c, Bg *b, char **a, int n) {
    Len x = { 0, 50, L_LEN }, y = { 0, 50, L_LEN }, t[4]; int ax[4], i, k = 0; for (i = 0; i < n && i < 4; i++) { if (!posval(c, a[i], &t[k], &ax[k])) return; k++; } if (!k) return;
    if (k >= 3) { for (i = 0; i < k; i++) if (ax[i]) { Len *d = ax[i] == 1 ? &x : &y; int end = t[i].pct == 100; *d = t[i]; if (i + 1 < k && !ax[i + 1]) { d->px += end ? -t[i + 1].px : t[i + 1].px; d->pct += end ? -t[i + 1].pct : t[i + 1].pct; i++; } } }
    else if (k == 1) { if (ax[0] == 2) y = t[0]; else x = t[0]; } else if (ax[0] == 2 || ax[1] == 1) x = t[1], y = t[0]; else x = t[0], y = t[1];
    b->x = x; b->y = y;
}
static int rep1(const char *s, int *r) { static const Kw k[] = { {"repeat",0},{"no-repeat",1},{"space",0},{"round",0},{0,0} }; return kw(s, k, r); }
static void bg_repeat(Bg *b, char **a, int n) { int x, y; if (isw(a[0], "repeat-x")) { b->rx = 0; b->ry = 1; } else if (isw(a[0], "repeat-y")) { b->rx = 1; b->ry = 0; } else if (rep1(a[0], &x)) { y = x; if (n > 1) rep1(a[1], &y); b->rx = x; b->ry = y; } }
static void bg_size(Cx *c, Bg *b, char **a, int n) { if (isw(a[0], "cover")) b->size = 1; else if (isw(a[0], "contain")) b->size = 2; else { b->size = 0; if (!length(c, a[0], &b->w)) return; b->h.t = L_AUTO; if (n > 1) length(c, a[1], &b->h); } }
static Bg *bgs(Page *p, Style *s) { if (!s->bgs) s->bgs = pa(p, sizeof *s->bgs); return s->bgs; }
static void own_bgs(Page *p, Style *s) { Bg *b = s->bgs, **t = &s->bgs; for (; b; b = b->next) { Bg *n = pa(p, sizeof *n); *n = *b; *t = n; t = &n->next; } }
static void background(Page *p, Style *s, Cx *c, char *v) {
    char *l[8]; int n = split(v, ',', l, 8), i, j, ok; Bg **t = &s->bgs; s->bgs = 0; s->bg = 0;
    for (i = 0; i < n; i++) {
        char *a[16], *pos[4]; int k = split(l[i], ' ', a, 16), np = 0, sl = 0, clip = 0; Bg *b = pa(p, sizeof *b); Style tmp; char *img = 0; b->x.t = b->y.t = L_LEN;
        for (j = 0; j < k; j++) { int r, ax; Len q; if (!strcmp(a[j], "/")) { char *sz[2]; int m = 0; while (m < 2 && j + 1 < k && (isw(a[j + 1], "cover") || isw(a[j + 1], "contain") || length(c, a[j + 1], &q))) sz[m++] = a[++j]; if (m) bg_size(c, b, sz, m); sl = 1; continue; }
            if (isw(a[j], "none") || isw(a[j], "scroll") || isw(a[j], "fixed") || isw(a[j], "local")) continue; if (isw(a[j], "border-box") || isw(a[j], "padding-box") || isw(a[j], "content-box") || isw(a[j], "text")) { clip = isw(a[j], "text") ? 3 : 0; continue; }
            if (pre(a[j], "url(") || strstr(a[j], "gradient(") || strstr(a[j], "image-set(")) { img = a[j]; continue; } if (rep1(a[j], &r) || pre(a[j], "repeat-")) { char *z[2]; int m = 1; z[0] = a[j]; if (j + 1 < k && rep1(a[j + 1], &r)) z[m++] = a[++j]; bg_repeat(b, z, m); continue; }
            if (!sl && np < 4 && posval(c, a[j], &q, &ax)) { pos[np++] = a[j]; continue; } { u32 q2 = css_color(a[j], s->color, &ok); if (ok) s->bg = q2; } }
        if (np) bg_pos(c, b, pos, np); b->clip = clip;
        if (img) { memset(&tmp, 0, sizeof tmp); tmp.color = s->color; bg_image(p, &tmp, img); if (tmp.bgs) { b->g = tmp.bgs->g; b->url = tmp.bgs->url; } if (b->g || b->url) { *t = b; t = &b->next; } }
    }
}
static Tracks *tracks(Page *p, Cx *c, char *v) {
    char *a[200]; int n = split(v, ' ', a, 200), i, k = 0, cap = 64; Tracks *r = pa(p, sizeof *r); r->t = pa(p, cap * sizeof(Track)); r->names = pa(p, 100 * sizeof *r->names); r->fill_at = -1;
#define ADDT(tr) do { if (k == cap) { Track *z = pa(p, (cap *= 2) * sizeof(Track)); memcpy(z, r->t, k * sizeof(Track)); r->t = z; } r->t[k++] = tr; } while (0)
    for (i = 0; i < n; i++) {
        Track t; char *s = a[i]; memset(&t, 0, sizeof t);
        if (*s == '[') { char *w[12]; int m, j; char *z = strrchr(s, ']'); if (z) *z = 0; m = split(s + 1, ' ', w, 12); for (j = 0; j < m; j++) if (r->nnames < 100) { r->names[r->nnames].name = atom(w[j], -1); r->names[r->nnames++].line = k; } continue; }
        if (pre(s, "repeat(")) { char *in, *q; int cnt, j, m; Tracks *sub; group(p, s + 7, &in); if (!(q = strchr(in, ','))) continue; *q = 0; sub = tracks(p, c, q + 1); m = sub->n; while (ws(*in)) in++; if (pre(in, "auto-f")) { r->fill_at = k; r->fill_n = m; r->fit = pre(in, "auto-fit"); cnt = 1; } else cnt = atoi(in); if (cnt < 1) cnt = 1; if (cnt > 1000) cnt = 1000; while (cnt--) { for (j = 0; j < sub->nnames; j++) if (r->nnames < 100) { r->names[r->nnames].name = sub->names[j].name; r->names[r->nnames++].line = k + sub->names[j].line; } for (j = 0; j < m && k < 2000; j++) ADDT(sub->t[j]); } continue; }
        if (pre(s, "minmax(")) { char *in, *w[2]; group(p, s + 7, &in); if (split(in, ',', w, 2) != 2) continue; { char *e; double f = strtod(w[1], &e); if (isw(e, "fr")) t.b.t = L_FR, t.b.px = (float)f; else if (!length(c, w[1], &t.b)) continue; } if (!length(c, w[0], &t.a)) t.a.t = L_AUTO; }
        else { char *e; double f = strtod(s, &e); if (e != s && isw(e, "fr")) t.b.t = L_FR, t.b.px = (float)f, t.a.t = L_AUTO; else if (length(c, s, &t.a)) { if (t.a.t == L_FIT) { char *in; t.b.t = L_FIT; if (strchr(s, '(')) { group(p, strchr(s, '(') + 1, &in); length(c, in, &t.b); } t.a.t = L_AUTO; } else t.b = t.a; } else continue; }
        ADDT(t);
    }
    r->n = k; return r;
}
static void grid_line(char *v, short *ln, int *name) { int span = 0; char *a[4]; int n = split(v, ' ', a, 4), i; *ln = 0; *name = 0; for (i = 0; i < n; i++) { if (isw(a[i], "auto")) return; if (isw(a[i], "span")) { span = 1; continue; } if (isdigit((u8)a[i][0]) || a[i][0] == '-') *ln = atoi(a[i]); else *name = atom(a[i], -1); } if (span) *ln = 1000 + (*ln > 0 ? *ln : 1); }
static Areas *areas(Page *p, char *v) { Areas *r = pa(p, sizeof *r); char *q = v; int m; r->cell = pa(p, 400 * sizeof(int)); while (r->n < 20 && (q = strpbrk(q, "\"'"))) { char *z = strchr(q + 1, *q), *a[20]; if (!z) break; *z = 0; m = split(q + 1, ' ', a, 20); if (!r->n) r->m = m; { int j; for (j = 0; j < m && j < r->m; j++) r->cell[r->n * r->m + j] = a[j][0] == '.' ? 0 : atom(a[j], -1); } r->n++; q = z + 1; } return r->n ? r : 0; }
static Shadow *shadows(Page *p, Cx *c, char *v, u32 cur) { char *l[8]; int n = split(v, ',', l, 8), i, j, ok; Shadow *r = 0, **t = &r; if (n && isw(l[0], "none")) return 0; for (i = 0; i < n; i++) { char *a[8]; int k = split(l[i], ' ', a, 8), m = 0; float f[4] = { 0, 0, 0, 0 }; Shadow *s = pa(p, sizeof *s); s->c = cur; for (j = 0; j < k; j++) { if (isw(a[j], "inset")) s->inset = 1; else if (m < 4 && px(c, a[j], &f[m])) m++; else { u32 q = css_color(a[j], cur, &ok); if (ok) s->c = q; } } if (m < 2) continue; s->x = f[0]; s->y = f[1]; s->blur = f[2]; s->spread = f[3]; *t = s; t = &s->next; } return r; }
static void transform(Style *s, Cx *c, char *v) {
    char *q = v; s->tx = s->ty = s->txp = s->typ = 0; s->scale = 1; s->stack = 1; if (isw(v, "none")) { s->stack = 0; return; }
    while ((q = strstr(q, "translate"))) { char *in = strchr(q, '('), *a[3], *z; int n; Len l; char b[200]; if (!in) return; snprintf(b, sizeof b, "%s", in + 1); { int d = 1; for (z = b; *z && d; z++) if (*z == '(') d++; else if (*z == ')' && !--d) { *z = 0; break; } } n = split(b, ',', a, 3); if (n && length(c, a[0], &l)) { if (q[9] == 'Y' || q[9] == 'y') s->ty += l.px, s->typ += l.pct; else { s->tx += l.px; s->txp += l.pct; if (n > 1 && q[9] != 'X' && length(c, a[1], &l)) s->ty += l.px, s->typ += l.pct; } } q = in + 1; }
    if ((q = strstr(v, "scale("))) { s->scale = (float)atof(q + 6); if (s->scale == 0) s->hidden = 1; }
}
static void font_size(Style *s, const Style *up, Cx *c, const char *v) { int k; Len l; Cx d = *c; d.em = up->fsize; if (kw(v, k_fw, &k)) s->fsize = (float)k; else if (isw(v, "smaller")) s->fsize = up->fsize / 1.2f; else if (isw(v, "larger")) s->fsize = up->fsize * 1.2f; else if (length(&d, v, &l) && l.t == L_LEN) { float f = l.px + l.pct * up->fsize / 100; if (f >= 0) s->fsize = f; } }
static void line_height(Style *s, Cx *c, const char *v) { float f; Len l; char *e; double d = strtod(v, &e); if (isw(v, "normal")) { s->lheight = 0; return; } while (ws(*e)) e++; if (e != v && !*e) { s->lheight = d ? -(float)d : -.0001f; return; } if (length(c, v, &l) && l.t == L_LEN) { s->lheight = l.px + l.pct * s->fsize / 100; if (l.px == 0 && l.pct == 0 && num(c, v, &f)) s->lheight = -f; if (s->lheight <= 0) s->lheight = .01f; } else if (num(c, v, &f)) s->lheight = -f; }
static void weight(Style *s, const Style *up, const char *v) { if (isw(v, "normal")) s->weight = 400; else if (isw(v, "bold")) s->weight = 700; else if (isw(v, "bolder")) s->weight = up->weight < 350 ? 400 : up->weight < 550 ? 700 : 900; else if (isw(v, "lighter")) s->weight = up->weight < 550 ? 100 : up->weight < 750 ? 400 : 700; else if (isdigit((u8)*v)) s->weight = atoi(v); }
static void deco(Style *s, char *v) { char *a[6]; int n = split(v, ' ', a, 6), i, ok; s->deco = 0; for (i = 0; i < n; i++) if (isw(a[i], "underline")) s->deco |= 1; else if (isw(a[i], "line-through")) s->deco |= 2; else if (isw(a[i], "overline")) s->deco |= 4; else if (!isw(a[i], "none") && !isw(a[i], "solid") && !isw(a[i], "auto") && isalpha((u8)a[i][0] | (a[i][0] == '#') << 6)) { u32 q = css_color(a[i], 0, &ok); if (ok) s->decoc = q; } }

/* copies one property (inherit, initial, unset) */
static void copy_prop(Style *s, const Style *f, int pr) {
    int i;
#define CP(p_, m_) case P_##p_: s->m_ = f->m_; break;
    switch (pr) {
    CP(color, color) CP(font_size, fsize) case P_font_family: s->family = f->family; s->face = f->face; break; CP(font_weight, weight) CP(font_style, italic) CP(line_height, lheight) CP(letter_spacing, lspace) CP(word_spacing, wspace) CP(text_indent, indent) CP(text_align, align) CP(white_space, ws) CP(text_transform, upper) CP(list_style, lstype) CP(list_style_type, lstype) CP(list_style_position, lsinside) CP(visibility, hidden) CP(overflow_wrap, wbreak) CP(word_break, wbreak) CP(border_collapse, collapse) CP(border_spacing, bspace) CP(cursor, cursor)
    CP(display, display) CP(position, pos) CP(float, flt) CP(clear, clear) CP(box_sizing, border_box) CP(overflow, clip) CP(overflow_x, clip) CP(overflow_y, clip) CP(object_fit, fit) CP(opacity, opacity) CP(width, w) CP(height, h) CP(min_width, minw) CP(max_width, maxw) CP(min_height, minh) CP(max_height, maxh) CP(background_color, bg) CP(background_image, bgs) CP(box_shadow, shadow) CP(flex_direction, fdir) CP(flex_wrap, fwrap) CP(flex_grow, grow) CP(flex_shrink, shrink) CP(flex_basis, basis) CP(order, order) CP(justify_content, justify) CP(align_items, items) CP(align_self, self) CP(align_content, content) CP(grid_template_columns, cols) CP(grid_template_rows, rows) CP(content, text) CP(row_gap, gapy) CP(column_gap, gapx)
    case P_text_decoration: case P_text_decoration_line: s->deco = f->deco; s->decoc = f->decoc; break; case P_vertical_align: s->valign = f->valign; s->valen = f->valen; break; case P_z_index: s->z = f->z; s->zauto = f->zauto; break; case P_background: s->bg = f->bg; s->bgs = f->bgs; break;
    case P_font: s->fsize = f->fsize; s->family = f->family; s->face = f->face; s->weight = f->weight; s->italic = f->italic; s->lheight = f->lheight; break; case P_transform: s->tx = f->tx; s->ty = f->ty; s->txp = f->txp; s->typ = f->typ; s->scale = f->scale; s->stack = f->stack; break;
    case P_margin: for (i = 0; i < 4; i++) s->m[i] = f->m[i]; break; case P_padding: for (i = 0; i < 4; i++) s->p[i] = f->p[i]; break; case P_inset: for (i = 0; i < 4; i++) s->pin[i] = f->pin[i]; break; case P_border: for (i = 0; i < 4; i++) s->bw[i] = f->bw[i], s->bs[i] = f->bs[i], s->bc[i] = f->bc[i]; break; case P_border_radius: for (i = 0; i < 4; i++) s->rad[i] = f->rad[i]; break;
    case P_border_width: for (i = 0; i < 4; i++) s->bw[i] = f->bw[i]; break; case P_border_style: for (i = 0; i < 4; i++) s->bs[i] = f->bs[i]; break; case P_border_color: for (i = 0; i < 4; i++) s->bc[i] = f->bc[i]; break;
    case P_all: { Vars *v = s->vars; if (f == &init_) { *s = init_; s->vars = v; } break; }
    default: if (pr >= P_margin_top && pr <= P_margin_left) s->m[pr - P_margin_top] = f->m[pr - P_margin_top]; else if (pr >= P_padding_top && pr <= P_padding_left) s->p[pr - P_padding_top] = f->p[pr - P_padding_top]; else if (pr >= P_top && pr <= P_left) s->pin[pr - P_top] = f->pin[pr - P_top]; else if (pr >= P_border_top_width && pr <= P_border_left_width) s->bw[pr - P_border_top_width] = f->bw[pr - P_border_top_width]; else if (pr >= P_border_top_style && pr <= P_border_left_style) s->bs[pr - P_border_top_style] = f->bs[pr - P_border_top_style]; else if (pr >= P_border_top_color && pr <= P_border_left_color) s->bc[pr - P_border_top_color] = f->bc[pr - P_border_top_color];
        else if (pr >= P_border_top && pr <= P_border_left) { i = pr - P_border_top; s->bw[i] = f->bw[i]; s->bs[i] = f->bs[i]; s->bc[i] = f->bc[i]; } }
}
static int inherited(int pr) { return (pr >= P_color && pr <= P_fill); }

static void apply(Page *p, Style *s, const Style *up, int pr, const char *val, int early) {
    Cx c; char *v, *a[24]; int n, k, i, ok; float f; Len l; u32 q; c.p = p; c.em = s->fsize; c.rem = p->html && p->html->st ? p->html->st->fsize : 16;
    if (strstr(val, "var(")) { val = var_sub(p, val, s->vars, 0); if (!val) { copy_prop(s, inherited(pr) ? up : &init_, pr); return; } }
    while (ws(*val)) val++;
    if (isw(val, "inherit")) { copy_prop(s, up, pr); return; } if (isw(val, "initial")) { copy_prop(s, &init_, pr); return; } if (isw(val, "unset") || isw(val, "revert") || isw(val, "revert-layer")) { if (pre(val, "revert") && !inherited(pr)) return; copy_prop(s, inherited(pr) ? up : &init_, pr); return; }
    { int len = (int)strlen(val); v = pa(p, len + 1); memcpy(v, val, len); while (len && ws(v[len - 1])) v[--len] = 0; }
#define KW(t, m_) if (kw(v, t, &k)) s->m_ = k; break
    switch (pr) {
    case P_color: q = css_color(v, up->color, &ok); if (ok) s->color = q; break;
    case P_font_size: font_size(s, up, &c, v); break;
    case P_font: { n = split(v, ' ', a, 24); if (n == 1) break; s->italic = 0; s->weight = 400; s->lheight = 0; for (i = 0; i < n; i++) { float o = s->fsize; if (isw(a[i], "italic") || isw(a[i], "oblique")) { s->italic = 1; continue; } if (isw(a[i], "normal") || isw(a[i], "small-caps") || pre(a[i], "condensed")) continue; if (isw(a[i], "bold") || isw(a[i], "bolder") || isw(a[i], "lighter") || (isdigit((u8)a[i][0]) && strlen(a[i]) == 3 && isdigit((u8)a[i][2]))) { weight(s, up, a[i]); continue; } font_size(s, up, &c, a[i]); (void)o; i++; c.em = s->fsize; if (i + 1 < n && !strcmp(a[i], "/")) { line_height(s, &c, a[i + 1]); i += 2; } if (i < n) { const char *z = strstr(val, a[i]); s->face = 0; s->family = family(p, &s->face, z ? z : a[i]); } break; } break; }
    case P_font_family: s->face = 0; s->family = family(p, &s->face, v); break; case P_font_weight: weight(s, up, v); break; case P_font_style: s->italic = isw(v, "italic") || pre(v, "oblique"); break;
    case P_line_height: line_height(s, &c, v); break; case P_letter_spacing: s->lspace = 0; if (length(&c, v, &l) && l.t == L_LEN) s->lspace = l.px + l.pct * s->fsize / 100; break; case P_word_spacing: s->wspace = 0; px(&c, v, &s->wspace); break; case P_text_indent: px(&c, v, &s->indent); break;
    case P_text_align: KW(k_ta, align); case P_white_space: KW(k_ws, ws); case P_text_wrap: if (isw(v, "nowrap")) s->ws = WS_NOWRAP; else if (s->ws == WS_NOWRAP) s->ws = WS_NORMAL; break; case P_white_space_collapse: if (isw(v, "preserve")) s->ws = WS_PREWRAP; break;
    case P_text_transform: s->upper = isw(v, "uppercase") ? 1 : isw(v, "lowercase") ? 2 : isw(v, "capitalize") ? 3 : 0; break;
    case P_list_style: n = split(v, ' ', a, 4); for (i = 0; i < n; i++) if (kw(a[i], k_ls, &k)) s->lstype = k; else if (isw(a[i], "inside")) s->lsinside = 1; else if (isw(a[i], "outside")) s->lsinside = 0; break;
    case P_list_style_type: if (kw(v, k_ls, &k)) s->lstype = k; else if (*v == '"' || *v == '\'') s->lstype = v[1] == *v ? LS_NONE : LS_DISC; break; case P_list_style_position: s->lsinside = isw(v, "inside"); break;
    case P_visibility: s->hidden = !isw(v, "visible"); break; case P_overflow_wrap: case P_word_wrap: s->wbreak = isw(v, "normal") ? 0 : 1; break; case P_word_break: s->wbreak = isw(v, "break-all") ? 2 : isw(v, "break-word") ? 1 : isw(v, "normal") ? 0 : s->wbreak; break; case P_direction: s->rtl = isw(v, "rtl"); break;
    case P_border_collapse: s->collapse = isw(v, "collapse"); break; case P_border_spacing: n = split(v, ' ', a, 2); if (n) px(&c, a[0], &s->bspace); break; case P_cursor: s->cursor = isw(v, "pointer") ? 1 : isw(v, "text") ? 2 : 0; break;
    case P_color_scheme: s->dark = p->dark && strstr(v, "dark") != 0; if (s->dark && s->color == 0xff000000) s->color = 0xffffffff; break;
    case P_fill: if (isw(v, "none")) s->fillset = 2; else { q = css_color(v, s->color, &ok); if (ok) s->fill = q, s->fillset = 1; } break;
    case P_display: if (kw(v, k_disp, &k)) s->display = k; else { n = split(v, ' ', a, 3); if (n == 2 && kw(a[1], k_disp, &k)) { s->display = k; if (isw(a[0], "inline")) s->display = k == D_FLEX ? D_INLINE_FLEX : k == D_GRID ? D_INLINE_GRID : k == D_FLOW_ROOT ? D_INLINE_BLOCK : k; } } break;
    case P_position: KW(k_pos, pos); case P_float: s->flt = isw(v, "left") || isw(v, "inline-start") ? 1 : isw(v, "right") || isw(v, "inline-end") ? 2 : 0; break; case P_clear: s->clear = isw(v, "left") ? 1 : isw(v, "right") ? 2 : isw(v, "both") ? 3 : 0; break; case P_box_sizing: s->border_box = isw(v, "border-box"); break;
    case P_overflow: case P_overflow_x: case P_overflow_y: n = split(v, ' ', a, 2); if (n) { k = isw(a[0], "visible") ? 0 : isw(a[0], "clip") ? 1 : 2; if (pr == P_overflow || k) s->clip = k; if (n > 1 && !isw(a[1], "visible") && !s->clip) s->clip = 2; } break;
    case P_vertical_align: if (kw(v, k_va, &k)) s->valign = k; else if (length(&c, v, &l) && l.t == L_LEN) { s->valign = VA_LEN; s->valen = l.px + l.pct * s->fsize * 1.2f / 100; } break;
    case P_text_decoration: s->decoc = 0; deco(s, v); break; case P_text_decoration_line: { u32 o = s->decoc; deco(s, v); s->decoc = o; break; } case P_text_decoration_color: q = css_color(v, s->color, &ok); if (ok) s->decoc = q; break;
    case P_object_fit: s->fit = isw(v, "contain") ? 1 : isw(v, "cover") ? 2 : isw(v, "none") ? 3 : isw(v, "scale-down") ? 1 : 0; break; case P_table_layout: s->tfixed = isw(v, "fixed"); break; case P_opacity: if (num(&c, v, &f)) { s->opacity = f < 0 ? 0 : f > 1 ? 1 : f; } break;
    case P_z_index: if (isw(v, "auto")) s->zauto = 1; else if (num(&c, v, &f)) { s->z = (int)f; s->zauto = 0; } break;
#define LN(m_) if (length(&c, v, &l)) s->m_ = l; break
    case P_width: case P_inline_size: LN(w); case P_height: case P_block_size: LN(h); case P_min_width: case P_min_inline_size: LN(minw); case P_max_width: case P_max_inline_size: LN(maxw); case P_min_height: case P_min_block_size: LN(minh); case P_max_height: case P_max_block_size: LN(maxh);
    case P_margin: n = split(v, ' ', a, 5); edges(s, &c, a, n, s->m); break; case P_padding: n = split(v, ' ', a, 5); edges(s, &c, a, n, s->p); break; case P_inset: n = split(v, ' ', a, 5); edges(s, &c, a, n, s->pin); break;
    case P_margin_top: case P_margin_right: case P_margin_bottom: case P_margin_left: LN(m[pr - P_margin_top]); case P_padding_top: case P_padding_right: case P_padding_bottom: case P_padding_left: LN(p[pr - P_padding_top]); case P_top: case P_right: case P_bottom: case P_left: LN(pin[pr - P_top]);
    case P_margin_inline: case P_padding_inline: case P_inset_inline: case P_margin_block: case P_padding_block: case P_inset_block: { Len *o = pr == P_margin_inline || pr == P_margin_block ? s->m : pr == P_padding_inline || pr == P_padding_block ? s->p : s->pin; int hor = pr == P_margin_inline || pr == P_padding_inline || pr == P_inset_inline; n = split(v, ' ', a, 2); if (n && length(&c, a[0], &l)) { o[hor ? 3 : 0] = o[hor ? 1 : 2] = l; if (n > 1 && length(&c, a[1], &l)) o[hor ? 1 : 2] = l; } break; }
    case P_margin_inline_start: LN(m[3]); case P_margin_inline_end: LN(m[1]); case P_margin_block_start: LN(m[0]); case P_margin_block_end: LN(m[2]); case P_padding_inline_start: LN(p[3]); case P_padding_inline_end: LN(p[1]); case P_padding_block_start: LN(p[0]); case P_padding_block_end: LN(p[2]); case P_inset_inline_start: LN(pin[3]); case P_inset_inline_end: LN(pin[1]); case P_inset_block_start: LN(pin[0]); case P_inset_block_end: LN(pin[2]);
    case P_border: border1(s, &c, v, &s->bw[0], &s->bs[0], &s->bc[0]); for (i = 1; i < 4; i++) s->bw[i] = s->bw[0], s->bs[i] = s->bs[0], s->bc[i] = s->bc[0]; break;
    case P_border_top: case P_border_right: case P_border_bottom: case P_border_left: i = pr - P_border_top; border1(s, &c, v, &s->bw[i], &s->bs[i], &s->bc[i]); break;
    case P_border_block: case P_border_inline: i = pr == P_border_block ? 0 : 1; border1(s, &c, v, &s->bw[i], &s->bs[i], &s->bc[i]); s->bw[i + 2] = s->bw[i]; s->bs[i + 2] = s->bs[i]; s->bc[i + 2] = s->bc[i]; break; case P_border_block_start: border1(s, &c, v, &s->bw[0], &s->bs[0], &s->bc[0]); break; case P_border_block_end: border1(s, &c, v, &s->bw[2], &s->bs[2], &s->bc[2]); break; case P_border_inline_start: border1(s, &c, v, &s->bw[3], &s->bs[3], &s->bc[3]); break; case P_border_inline_end: border1(s, &c, v, &s->bw[1], &s->bs[1], &s->bc[1]); break;
#define FOUR(expr) { static const u8 fr[5][4] = { {0,0,0,0},{0,0,0,0},{0,1,0,1},{0,1,2,1},{0,1,2,3} }; n = split(v, ' ', a, 5); if (n < 1 || n > 4) break; for (i = 0; i < 4; i++) { const char *w = a[fr[n][i]]; expr; } break; }
    case P_border_width: FOUR(if (bwidth(&c, w, &f)) s->bw[i] = f) case P_border_style: FOUR(if (kw(w, k_bs, &k)) s->bs[i] = k) case P_border_color: FOUR(q = css_color(w, 1, &ok); if (ok) s->bc[i] = q)
    case P_border_top_width: case P_border_right_width: case P_border_bottom_width: case P_border_left_width: if (bwidth(&c, v, &f)) s->bw[pr - P_border_top_width] = f; break; case P_border_top_style: case P_border_right_style: case P_border_bottom_style: case P_border_left_style: KW(k_bs, bs[pr - P_border_top_style]); case P_border_top_color: case P_border_right_color: case P_border_bottom_color: case P_border_left_color: q = css_color(v, 1, &ok); if (ok) s->bc[pr - P_border_top_color] = q; break;
    case P_border_radius: { char *z = strchr(v, '/'); if (z && !strchr(z, ')')) *z = 0; n = split(v, ' ', a, 5); edges(s, &c, a, n, s->rad); break; } case P_border_top_left_radius: case P_border_top_right_radius: case P_border_bottom_right_radius: case P_border_bottom_left_radius: n = split(v, ' ', a, 2); if (n && length(&c, a[0], &l)) s->rad[pr - P_border_top_left_radius] = l; break;
    case P_outline: { u8 st; border1(s, &c, v, &s->outw, &st, &s->outc); if (!st) s->outc = 0, s->outw = 0; else if (s->outc == 1) s->outc = s->color; break; } case P_outline_width: bwidth(&c, v, &s->outw); break; case P_outline_style: if (isw(v, "none")) s->outc = 0; break; case P_outline_color: q = css_color(v, s->color, &ok); if (ok) s->outc = q; break; case P_outline_offset: px(&c, v, &s->outo); break;
    case P_background: s->bgclip = 0; background(p, s, &c, v); break; case P_background_color: q = css_color(v, s->color, &ok); if (ok) s->bg = q; break; case P_background_image: bg_image(p, s, v); break;
    case P_appearance: s->plain = isw(v, "none"); break;
    case P_background_position: case P_background_size: case P_background_repeat: case P_background_clip: { char *ly[8]; Bg *b; if (pr == P_background_clip) s->bgclip = strstr(v, "padding") || strstr(v, "content"); own_bgs(p, s); b = bgs(p, s); n = split(v, ',', ly, 8); for (i = 0; b && n; b = b->next, i++) { char t[200]; snprintf(t, sizeof t, "%s", ly[i % n]); k = split(t, ' ', a, 6); if (!k) break; if (pr == P_background_position) bg_pos(&c, b, a, k); else if (pr == P_background_size) bg_size(&c, b, a, k); else if (pr == P_background_repeat) bg_repeat(b, a, k); else b->clip = isw(a[0], "text") ? 3 : 0; } break; }
    case P_box_shadow: s->shadow = shadows(p, &c, v, s->color); break; case P_transform: transform(s, &c, v); break; case P_translate: n = split(v, ' ', a, 2); if (n && length(&c, a[0], &l) && l.t == L_LEN) { s->tx = l.px; s->txp = l.pct; s->stack = 1; if (n > 1 && length(&c, a[1], &l)) s->ty = l.px, s->typ = l.pct; } break; case P_scale: if (num(&c, v, &f)) s->scale = f; break;
    case P_flex: n = split(v, ' ', a, 3); if (n == 1 && isw(a[0], "none")) { s->grow = s->shrink = 0; s->basis.t = L_AUTO; break; } if (n == 1 && isw(a[0], "auto")) { s->grow = s->shrink = 1; s->basis.t = L_AUTO; break; } s->grow = 1; s->shrink = 1; s->basis.t = L_LEN; s->basis.px = 0; s->basis.pct = 0; for (i = k = 0; i < n; i++) { char *e; double d = strtod(a[i], &e); if (e != a[i] && !*e && k < 2) { if (!k) s->grow = (float)d; else s->shrink = (float)d; k++; } else if (length(&c, a[i], &l) || (isw(a[i], "content") && (l.t = L_MAX))) { s->basis = l; if (!k) k = 2; } } break;
    case P_flex_direction: if (kw(v, k_fdir, &k)) s->fdir = k & 1, s->frev = k >> 1; break; case P_flex_wrap: s->fwrap = !isw(v, "nowrap"); s->fwrev = isw(v, "wrap-reverse"); break; case P_flex_flow: n = split(v, ' ', a, 2); for (i = 0; i < n; i++) if (kw(a[i], k_fdir, &k)) s->fdir = k & 1, s->frev = k >> 1; else s->fwrap = !isw(a[i], "nowrap"), s->fwrev = isw(a[i], "wrap-reverse"); break;
    case P_flex_grow: num(&c, v, &s->grow); break; case P_flex_shrink: num(&c, v, &s->shrink); break; case P_flex_basis: if (isw(v, "content")) s->basis.t = L_MAX; else LN(basis); break; case P_order: if (num(&c, v, &f)) s->order = (int)f; break;
#define ALN(m_) n = split(v, ' ', a, 3); if (n && (isw(a[0], "safe") || isw(a[0], "unsafe") || isw(a[0], "first") || isw(a[0], "last"))) a[0] = a[1]; if (n && kw(a[0], k_al, &k)) s->m_ = k; break
    case P_justify_content: ALN(justify); case P_align_items: ALN(items); case P_align_self: ALN(self); case P_align_content: ALN(content); case P_justify_items: ALN(jitems); case P_justify_self: ALN(jself);
    case P_place_items: n = split(v, ' ', a, 2); if (n && kw(a[0], k_al, &k)) s->items = s->jitems = k; if (n > 1 && kw(a[1], k_al, &k)) s->jitems = k; break; case P_place_content: n = split(v, ' ', a, 2); if (n && kw(a[0], k_al, &k)) s->content = s->justify = k; if (n > 1 && kw(a[1], k_al, &k)) s->justify = k; break; case P_place_self: n = split(v, ' ', a, 2); if (n && kw(a[0], k_al, &k)) s->self = s->jself = k; if (n > 1 && kw(a[1], k_al, &k)) s->jself = k; break;
    case P_gap: case P_grid_gap: n = split(v, ' ', a, 2); if (n && px(&c, a[0], &f)) { s->gapx = s->gapy = f; if (n > 1 && px(&c, a[1], &f)) s->gapx = f; } break; case P_row_gap: case P_grid_row_gap: px(&c, v, &s->gapy); break; case P_column_gap: case P_grid_column_gap: px(&c, v, &s->gapx); break;
    case P_grid_template_columns: s->cols = isw(v, "none") ? 0 : tracks(p, &c, v); break; case P_grid_template_rows: s->rows = isw(v, "none") ? 0 : tracks(p, &c, v); break; case P_grid_template_areas: s->areas = areas(p, v); break;
    case P_grid_template: case P_grid: { char *z = 0, *w; int d = 0; char qt = 0; for (w = v; *w; w++) if (qt) { if (*w == qt) qt = 0; } else if (*w == '"' || *w == '\'') qt = *w; else if (*w == '(' || *w == '[') d++; else if (*w == ')' || *w == ']') d--; else if (*w == '/' && !d) { z = w; break; } if (z) *z = 0; if (strpbrk(v, "\"'")) { char *r = pstr(p, v, -1), *o; s->areas = areas(p, pstr(p, v, -1)); for (o = r; *o; o++) if (*o == '"' || *o == '\'') { char t = *o; *o = ' '; while (*o && *o != t) *o++ = ' '; if (*o) *o = ' '; else break; } s->rows = tracks(p, &c, r); if (!s->rows->n) s->rows = 0; } else if (!strstr(v, "auto-flow")) s->rows = tracks(p, &c, v); if (z) s->cols = tracks(p, &c, z + 1); break; }
    case P_grid_auto_columns: case P_grid_auto_rows: { Tracks *t = tracks(p, &c, v); if (t->n) { if (pr == P_grid_auto_columns) s->acol = t->t[0]; else s->arow = t->t[0]; } break; } case P_grid_auto_flow: s->aflow = strstr(v, "column") != 0; s->dense = strstr(v, "dense") != 0; break;
    case P_grid_column: case P_grid_row: i = pr == P_grid_column; n = split(v, '/', a, 2); if (n) { s->ge[i] = 0; s->gname[2 + i] = 0; grid_line(a[0], &s->gs[i], &s->gname[i]); if (n > 1) grid_line(a[1], &s->ge[i], &s->gname[2 + i]); else if (s->gname[i]) s->gname[2 + i] = s->gname[i]; } break;
    case P_grid_area: n = split(v, '/', a, 4); s->garea = 0; if (n == 1 && !isdigit((u8)*a[0]) && !isw(a[0], "auto")) { s->garea = atom(a[0], -1); break; } if (n > 0) grid_line(a[0], &s->gs[0], &s->gname[0]); if (n > 1) grid_line(a[1], &s->gs[1], &s->gname[1]); if (n > 2) grid_line(a[2], &s->ge[0], &s->gname[2]); if (n > 3) grid_line(a[3], &s->ge[1], &s->gname[3]); break;
    case P_grid_column_start: grid_line(v, &s->gs[1], &s->gname[1]); break; case P_grid_column_end: grid_line(v, &s->ge[1], &s->gname[3]); break; case P_grid_row_start: grid_line(v, &s->gs[0], &s->gname[0]); break; case P_grid_row_end: grid_line(v, &s->ge[0], &s->gname[2]); break;
    case P_aspect_ratio: { char *z = strchr(v, '/'); char *w = v; if (pre(w, "auto")) { w += 4; s->ratio2 = 1; } s->ratio = 0; if (z && atof(z + 1) > 0) s->ratio = (float)(atof(w) / atof(z + 1)); else if (atof(w) > 0) s->ratio = (float)atof(w); break; }
    case P_content: s->text = isw(v, "none") || isw(v, "normal") ? 0 : v; break; case P_clip: if (pre(v, "rect(")) { char *in; int zero; group(p, v + 5, &in); for (zero = 1; *in; in++) if (*in >= '2' && *in <= '9') zero = 0; if (zero) s->nosel = 2; } break; case P_clip_path: if (pre(v, "inset(50%") || pre(v, "inset(100%")) s->nosel = 2; break;
    case P_user_select: if (isw(v, "none") && !s->nosel) s->nosel = 1; break; case P_line_clamp: s->clamp = isw(v, "none") ? 0 : atoi(v); break;
    }
    (void)early;
}

/* ---------------------------------------------------------------- the browser's own style sheet */
static const char ua_css[] =
"html,body,div,p,ul,ol,dl,dt,dd,form,fieldset,legend,article,section,nav,aside,header,footer,main,figure,figcaption,address,blockquote,pre,center,h1,h2,h3,h4,h5,h6,hr,details,summary,hgroup,menu,search,optgroup,option,frameset,dialog{display:block}"
"head,script,style,title,meta,link,base,template,noframes,area,param,datalist,source,track,[hidden],dialog:not([open]),audio:not([controls]),input[type=hidden]{display:none}"
"body{margin:8px}p,dl{margin:1em 0}ul,ol,menu{margin:1em 0;padding-left:40px}ul,menu{list-style-type:disc}ol{list-style-type:decimal}ul ul,ol ul{list-style-type:circle}ul ul ul,ol ul ul,ol ol ul{list-style-type:square}ul ul,ul ol,ol ul,ol ol{margin:0}li{display:list-item}dd{margin-left:40px}"
"h1{font-size:2em;margin:.67em 0}h2{font-size:1.5em;margin:.83em 0}h3{font-size:1.17em;margin:1em 0}h4{margin:1.33em 0}h5{font-size:.83em;margin:1.67em 0}h6{font-size:.67em;margin:2.33em 0}h1,h2,h3,h4,h5,h6,b,strong,th{font-weight:bold}"
"i,em,cite,var,dfn,address{font-style:italic}code,kbd,samp,tt,pre{font-family:monospace;font-size:.8125em}pre code,pre kbd,pre samp,pre tt,code code{font-size:1em}pre{white-space:pre;margin:1em 0}blockquote,figure{margin:1em 40px}small{font-size:.8333em}big{font-size:1.2em}sub{vertical-align:sub;font-size:.8333em}sup{vertical-align:super;font-size:.8333em}"
"u,ins{text-decoration:underline}s,del,strike{text-decoration:line-through}abbr[title]{text-decoration:underline}mark{background:#ff0;color:#000}center{text-align:center}nobr{white-space:nowrap}hr{border:1px inset #888;margin:.5em auto;color:#888}"
"a[href]{color:#0000ee;text-decoration:underline;cursor:pointer}q::before{content:'\\201c'}q::after{content:'\\201d'}img,svg,video,canvas,iframe,embed,object,audio{display:inline-block}"
"table{display:table;border-spacing:2px;border-collapse:separate;box-sizing:border-box;text-indent:0}caption{display:table-caption;text-align:center}tr{display:table-row}thead,tbody,tfoot{display:table-row-group}td,th{display:table-cell;padding:1px;vertical-align:middle}th{text-align:center}col,colgroup{display:table-column}"
"input,textarea,select,button{display:inline-block;font:400 13.333px sans-serif;color:#000;letter-spacing:0;text-transform:none;text-indent:0;line-height:normal;text-align:left;white-space:nowrap}input,textarea,select{background:#fff;border:1px solid #767676;padding:1px 2px;border-radius:2px}textarea{white-space:pre-wrap;font-family:monospace;padding:2px}select{padding:1px 4px}"
"button,input[type=submit],input[type=button],input[type=reset]{background:#efefef;border:1px solid #767676;border-radius:3px;padding:1px 6px;text-align:center;box-sizing:border-box;cursor:pointer}input[type=checkbox],input[type=radio]{width:13px;height:13px;margin:3px 3px 3px 4px;padding:0;box-sizing:border-box;border-radius:2px}input[type=radio]{border-radius:50%;margin:3px 3px 0 5px}input[type=image]{border:0;padding:0;background:none}input[type=range],input[type=color],input[type=file]{border:0;background:none}"
"input:disabled,button:disabled,select:disabled,textarea:disabled{color:#777}fieldset{border:2px solid #bbb;margin:0 2px;padding:.35em .75em .625em}legend{padding:0 2px}summary{cursor:pointer;display:list-item;list-style-type:none}progress,meter{display:inline-block;width:10em;height:1em;background:#ddd;vertical-align:-.2em}iframe{width:300px;height:150px;border:2px inset #ccc}option{padding:0 2px}label{cursor:default}"
":focus-visible{outline:2px solid #1a73e8;outline-offset:1px}";
static const char ua_dark[] = "a[href]{color:#9e9eff}input,textarea,select{background:#3b3b3b;color:#fff;border-color:#858585}button,input[type=submit],input[type=button],input[type=reset]{background:#6b6b6b;color:#fff;border-color:#6b6b6b}";
static const char ua_quirks[] = "table{font-size:16px;font-weight:400;font-style:normal;color:#000;text-align:left}";

/* ---------------------------------------------------------------- which rules fit which element */
typedef struct { int nb; int *head, *next; int uni; int *rule; int n; } Index;         /* every rule is filed under the id, class or tag of its rightmost part */
static void index_make(Page *p) {
    Index *x; int i, cap = p->nrules + 1; Sim *m; x = calloc(1, sizeof *x + 0); x->nb = 4096; x->head = pa(p, x->nb * sizeof(int)); x->next = pa(p, cap * sizeof(int)); x->uni = 0; x->n = p->nrules;
    for (i = p->nrules - 1; i >= 0; i--) { int key = 0, best = 0; for (m = p->rules[i].sel->c[0].s; m; m = m->next) if (m->k == S_ID && best < 3) key = m->a, best = 3; else if (m->k == S_CLASS && best < 2) key = m->a, best = 2; else if (m->k == S_TAG && m->a && best < 1) key = m->a, best = 1; if (!best) { x->next[i] = x->uni; x->uni = i + 1; } else { int h = (key * 4 + best) % x->nb; x->next[i] = x->head[h]; x->head[h] = i + 1; } }
    p->index = x;
}
typedef struct { Rule *r[3][600]; int n[3]; } Hits;
static void try_(Page *p, Node *n, int i, Hits *h) { Index *x = p->index; for (; i; i = x->next[i - 1]) { Rule *r = &p->rules[i - 1]; int ps = r->sel->pseudo; if (h->n[ps] < 600 && sel_match(p, n, r->sel, 0)) { int k; for (k = h->n[ps]; k > 0 && h->r[ps][k - 1]->key > r->key; k--) h->r[ps][k] = h->r[ps][k - 1]; h->r[ps][k] = r; h->n[ps]++; } } }
static void collect(Page *p, Node *n, Hits *h) { Index *x = p->index; int i; h->n[0] = h->n[1] = h->n[2] = 0; try_(p, n, x->uni, h); try_(p, n, x->head[(n->tag * 4 + 1) % x->nb], h); for (i = 0; i < n->ncls; i++) { int j; for (j = 0; j < i && n->cls[j] != n->cls[i]; j++); if (j == i) try_(p, n, x->head[(n->cls[i] * 4 + 2) % x->nb], h); } if (n->id) try_(p, n, x->head[(n->id * 4 + 3) % x->nb], h); }
/* two buckets may be the same one: a rule can come twice, which does no harm */

/* attributes that are really styling: <table width=100% bgcolor=...> */
static int hint_len(const char *v, char *o) { while (ws(*v)) v++; if (!isdigit((u8)*v) && *v != '.') return 0; { char *e; double d = strtod(v, &e); if (*e == '%') sprintf(o, "%.6g%%", d); else if (!strnicmp(e, "em", 2) || !strnicmp(e, "rem", 3)) sprintf(o, "%.6g%.3s", d, e); else sprintf(o, "%.6gpx", d); } return 1; }
static int hints(Page *p, Node *n, Style *s, const Style *up) {
    char b[100]; int i, used = 0; const char *v; Node *q;
#define H(pr, val) (apply(p, s, up, P_##pr, val, 0), used = 1)
    for (i = 0; i < n->nattr; i++) { v = n->attr[i].val; switch (n->attr[i].name) {
        case A_width: if (n->tag == T_img || n->tag == T_table || n->tag == T_td || n->tag == T_th || n->tag == T_col || n->tag == T_video || n->tag == T_iframe || n->tag == T_canvas || n->tag == T_hr || n->tag == T_svg || n->tag == T_embed || n->tag == T_object || n->tag == T_pre) if (hint_len(v, b) && (v[0] != '0' || n->tag == T_img)) H(width, b); break;
        case A_height: if (n->tag == T_img || n->tag == T_table || n->tag == T_tr || n->tag == T_td || n->tag == T_th || n->tag == T_video || n->tag == T_iframe || n->tag == T_canvas || n->tag == T_svg || n->tag == T_embed || n->tag == T_object) if (hint_len(v, b)) H(height, b); break;
        case A_bgcolor: if (*v) { if (*v != '#' && isxdigit((u8)*v) && strlen(v) == 6) snprintf(b, 100, "#%s", v); else snprintf(b, 100, "%s", v); H(background_color, b); } break; case A_background: if (*v) { char u[1100]; snprintf(u, sizeof u, "url(\"%s\")", css_url(p, p->base ? p->base : p->url, v, (int)strlen(v))); H(background_image, u); } break;
        case A_align: if (n->tag == T_img || n->tag == T_table || n->tag == T_iframe) { if (!stricmp(v, "left")) H(float, "left"); else if (!stricmp(v, "right")) H(float, "right"); else if (!stricmp(v, "center") && n->tag == T_table) H(margin_left, "auto"), H(margin_right, "auto"); else if (!stricmp(v, "middle")) H(vertical_align, "middle"); } else if (n->tag != T_hr) { if (!stricmp(v, "center") || !stricmp(v, "middle")) H(text_align, "center"); else if (!stricmp(v, "right")) H(text_align, "right"); else if (!stricmp(v, "left")) H(text_align, "left"); } break;
        case A_valign: if (!stricmp(v, "top") || !stricmp(v, "middle") || !stricmp(v, "bottom") || !stricmp(v, "baseline")) H(vertical_align, v); break; case A_nowrap: H(white_space, "nowrap"); break; case A_dir: if (!stricmp(v, "rtl")) H(direction, "rtl"), H(text_align, "right"); break;
        case A_color: if (n->tag == T_font) { if (*v != '#' && isxdigit((u8)*v) && strlen(v) == 6 && strspn(v, "0123456789abcdefABCDEF") == 6) { snprintf(b, 100, "#%s", v); H(color, b); } else H(color, v); } break; case A_face: if (n->tag == T_font) H(font_family, v); break;
        case A_size: if (n->tag == T_font && *v) { static const char *z[] = { "10px", "10px", "13px", "16px", "18px", "24px", "32px", "48px" }; int k = atoi(v); if (*v == '+' || *v == '-') k += 3; H(font_size, z[k < 1 ? 1 : k > 7 ? 7 : k]); } break;
        case A_border: if (n->tag == T_table && atoi(v) > 0) { snprintf(b, 100, "%dpx outset #888", atoi(v)); H(border, b); } else if (n->tag == T_img && hint_len(v, b) && atoi(v) > 0) { strcat(b, " solid"); H(border, b); } else if (n->tag == T_iframe && !atoi(v)) H(border, "0"); break; case A_cellspacing: if (n->tag == T_table && hint_len(v, b)) H(border_spacing, b); break;
        case A_start: case A_type: if (n->tag == T_ol && n->attr[i].name == A_type) H(list_style_type, *v == 'a' ? "lower-alpha" : *v == 'A' ? "upper-alpha" : *v == 'i' ? "lower-roman" : *v == 'I' ? "upper-roman" : "decimal"); break; } }
    if (n->tag == T_td || n->tag == T_th) { for (q = n->parent; q && q->tag != T_table; q = q->parent); if (q) { if ((v = attr(q, A_cellpadding)) && hint_len(v, b)) H(padding, b); if ((v = attr(q, A_border)) && (atoi(v) > 0)) H(border, "1px inset #888"); } }
    if (n->tag == T_body && (v = attr(n, atom("text", 4)))) H(color, v);
    return used;
}
/* ---------------------------------------------------------------- the style of one element */
static void vars_add(Page *p, Style *s, Rule **r, int n, Decl *in, int nin) {
    int i, j, k = 0, imp, cap; Vars *v; for (i = 0; i < n; i++) for (j = 0; j < r[i]->nd; j++) k += r[i]->d[j].prop == P_custom; for (j = 0; j < nin; j++) k += in[j].prop == P_custom; if (!k) return;
    v = pa(p, sizeof *v); v->up = s->vars; for (cap = 8; cap < k * 2; cap *= 2); v->cap = cap; v->h = pa(p, cap * sizeof *v->h);
#define PUT(d) do { int nm = *(int *)(d)->val; u32 h = (u32)nm * 2654435761u % cap; while (v->h[h].name && v->h[h].name != nm) h = (h + 1) % cap; v->h[h].name = nm; v->h[h].val = (d)->val + 8; } while (0)
    for (imp = 0; imp < 2; imp++) { for (i = 0; i < n; i++) for (j = 0; j < r[i]->nd; j++) if (r[i]->d[j].prop == P_custom && r[i]->d[j].imp == imp) PUT(&r[i]->d[j]); for (j = 0; j < nin; j++) if (in[j].prop == P_custom && in[j].imp == imp) PUT(&in[j]); }
    s->vars = v; for (i = 0; i < cap; i++) if (v->h[i].name && strstr(v->h[i].val, "var(")) { char *x; const char *own = v->h[i].val; const char *up_ = v->up ? var_find(v->up, v->h[i].name) : 0; v->h[i].val = up_ ? up_ : "\1"; x = var_sub(p, own, v, 0); v->h[i].val = x ? x : "\1"; } else if (v->h[i].name && isw(v->h[i].val, "initial")) v->h[i].val = "\1"; else if (v->h[i].name && isw(v->h[i].val, "inherit")) { const char *u = v->up ? var_find(v->up, v->h[i].name) : 0; v->h[i].val = u ? u : "\1"; }
}
static Style *compute(Page *p, Node *n, const Style *up, Rule **r, int nr, Decl *in, int nin, int own) {
    Style *s = pa(p, sizeof *s); int i, j, imp, pass; *s = init_; memcpy(s, up, offsetof(Style, display)); g_dark = up->dark;
    vars_add(p, s, r, nr, in, nin);
    for (pass = 0; pass < 2; pass++) {                             /* first the letter size and the colour, which the others refer to */
        float fs = s->fsize; u32 col = s->color;
        for (imp = 0; imp < 2; imp++) {
            int hinted = !own; for (i = 0; i <= nr; i++) { if (!imp && !hinted && (i == nr || r[i]->key >> 60)) { float f0 = s->fsize; u32 c0 = s->color; hints(p, n, s, up); if (pass) s->fsize = f0, s->color = c0; hinted = 1; } if (i == nr) break;
                for (j = 0; j < r[i]->nd; j++) { Decl *d = &r[i]->d[j]; if (d->imp != imp || d->prop == P_custom) continue; if ((d->prop == P_font_size || d->prop == P_color || d->prop == P_font || d->prop == P_color_scheme) == !pass || (d->prop == P_font && pass) || (d->prop == P_all && !pass)) { apply(p, s, up, d->prop, d->val, !pass); if (pass) s->fsize = fs; } } }
            for (j = 0; j < nin; j++) { Decl *d = &in[j]; if (d->imp != imp || d->prop == P_custom) continue; if ((d->prop == P_font_size || d->prop == P_color || d->prop == P_font || d->prop == P_color_scheme) == !pass || (d->prop == P_font && pass)) { apply(p, s, up, d->prop, d->val, !pass); if (pass) s->fsize = fs; } }
        }
        if (pass) s->fsize = fs, s->color = col; if (!pass) g_dark = s->dark;
    }
    for (i = 0; i < 4; i++) { if (!s->bs[i]) s->bw[i] = 0; else if (s->bw[i] > 0 && s->bw[i] < 1) s->bw[i] = 1; if (s->bc[i] == 1 || !s->bs[i]) s->bc[i] = s->bc[i] == 1 ? s->color : s->bc[i]; else if (!s->bc[i] && 0) s->bc[i] = s->color; }
    if (s->pos == POS_FIXED || s->pos == POS_STICKY || s->opacity < 1) s->stack = 1; if ((s->pos && !s->zauto)) s->stack = 1;
    if (s->pos == POS_ABS || s->pos == POS_FIXED) s->flt = 0;
    return s;
}
/* elements that get the same rules under the same parent style share one */
typedef struct { u64 key; Style *s; } Share;
static Style *shared(Page *p, Node *n, const Style *up, Rule **r, int nr) {
    Share *c = p->stcache; u64 k = 1469598103934665603ULL; int i, h; if (!c) c = p->stcache = calloc(16384, sizeof *c);
    k = (k ^ (uintptr_t)up) * 1099511628211ULL; for (i = 0; i < nr; i++) k = (k ^ (uintptr_t)r[i]->d) * 1099511628211ULL ^ r[i]->key; k ^= k >> 31; h = (int)(k % 16384);
    if (c[h].key == k && c[h].s) return c[h].s; c[h].key = k; return c[h].s = compute(p, n, up, r, nr, 0, 0, 0);
}
static int has_hints(Node *n) { int i; if (n->tag == T_td || n->tag == T_th) return 1; for (i = 0; i < n->nattr; i++) switch (n->attr[i].name) { case A_width: case A_height: case A_bgcolor: case A_background: case A_align: case A_valign: case A_nowrap: case A_color: case A_face: case A_size: case A_border: case A_cellspacing: case A_type: case A_dir: return 1; } return n->tag == T_body; }
static void style_node(Page *p, Node *n, const Style *up) {
    static Hits h[1]; Hits *x = h; Decl *in = 0; int nin = 0, k; char *v = attr(n, A_style); Node *c; Rule *ps[2][64]; int nps[2];
    if (v && *v) { char *t = strip(p, v, (int)strlen(v), 0); in = decls(p, t, t + strlen(t), &nin, p->base ? p->base : p->url); }
    collect(p, n, x); for (k = 0; k < 2; k++) { int i; nps[k] = 0; for (i = x->n[k + 1] > 64 ? x->n[k + 1] - 64 : 0; i < x->n[k + 1]; i++) ps[k][nps[k]++] = x->r[k + 1][i]; }
    n->st = nin || has_hints(n) ? compute(p, n, up, x->r[0], x->n[0], in, nin, 1) : shared(p, n, up, x->r[0], x->n[0]);
    n->before = nps[0] ? shared(p, n, n->st, ps[0], nps[0]) : 0; n->after = nps[1] ? shared(p, n, n->st, ps[1], nps[1]) : 0; if (n->before && !n->before->text) n->before = 0; if (n->after && !n->after->text) n->after = 0;
    if (n->st->display == D_NONE) return; for (c = n->first; c; c = c->next) if (c->type == N_ELEM) style_node(p, c, n->st);
}
void style_all(Page *p) {
    Style *root; int i; style_init(); props_init(); if (p->stcache) memset(p->stcache, 0, 16384 * sizeof(Share));
    void *keep = p->mem, *old = p->smem; Node *nd;
    if (!p->nrules) {
        p->mem = p->rmem; css_sheet(p, ua_css, sizeof ua_css - 1, 0, 1); if (p->quirks) css_sheet(p, ua_quirks, sizeof ua_quirks - 1, 0, 1); if (p->dark) css_sheet(p, ":root:is([data-dark]){}", 23, 0, 1);
        for (i = 0; i < p->nsheet; i++) if (p->sheet[i].text) css_sheet(p, p->sheet[i].text, p->sheet[i].n, p->sheet[i].url, 0);
        p->rmem = p->mem; p->mem = keep;
    }
    if (!p->index) { p->mem = p->rmem; index_make(p); p->rmem = p->mem; p->mem = keep; }
    for (nd = p->doc; nd; nd = next_node(nd, p->doc)) nd->st = nd->before = nd->after = 0; p->mem = 0;
    root = pa(p, sizeof *root); *root = init_; if (p->html) { p->html->st = 0; style_node(p, p->html, root);
        if (p->html->st->dark || (p->body && p->body->st && p->body->st->dark)) { static int once; (void)once; if (!p->fetched) { void *m = p->mem; p->fetched = 1; p->mem = p->rmem; css_sheet(p, ua_dark, sizeof ua_dark - 1, 0, 1); free(p->index); index_make(p); p->rmem = p->mem; p->mem = m; memset(p->stcache, 0, 16384 * sizeof(Share)); style_node(p, p->html, root); } } }
    p->smem = p->mem; p->mem = keep; arena_free(old);
}
void css_reset(Page *p) { p->nrules = 0; p->norder = 0; p->nlayers = 0; p->fetched = 0; free(p->index); p->index = 0; arena_free(p->rmem); p->rmem = 0; }
static double calc_(const char *s, double full) { Cx c; Ex e; int ok = 1; static Page none; c.p = &none; c.em = c.rem = 16; ex_atom(&c, s, &e, &ok); return ok ? e.px + e.pct / 100 * full : 0; }
char *css_vars(Page *p, const char *v, Style *s) { return s->vars ? var_sub(p, v, s->vars, 0) : 0; }      /* v with every var() filled in, or 0 */
int css_knows(const char *s) { props_init(); return s[0] == '-' && s[1] == '-' ? 1 : (!strncmp(s, "-webkit-", 8) && prop_find(s + 8, (int)strlen(s) - 8)) || prop_find(s, (int)strlen(s)) != 0; }       /* for CSS.supports() */
