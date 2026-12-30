/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
/* text.c - JSON, version numbers, wildcards, path checks */
#include "core.h"
void j_init(J *j, const char *p, u32 n) { j->p = p; j->e = p + n; j->bad = 0; }
static int ws(J *j) { while (j->p < j->e && (*j->p == ' ' || *j->p == '\n' || *j->p == '\r' || *j->p == '\t')) j->p++; return j->p < j->e && !j->bad ? *j->p : 0; }
int j_type(J *j) { return ws(j); }
int j_obj(J *j) { if (ws(j) != '{') { j_skip(j); return 0; } j->p++; return 1; }
int j_arr(J *j) { if (ws(j) != '[') { j_skip(j); return 0; } j->p++; return 1; }
int j_next(J *j)
{
    int c = ws(j);
    if (c == ',') { j->p++; c = ws(j); }
    if (c == ']') { j->p++; return 0; }
    if (!c || c == '}') { j->bad = 1; return 0; }
    return 1;
}
int j_key(J *j, char *k, u32 n)
{
    int c = ws(j);
    if (c == ',') { j->p++; c = ws(j); }
    if (c == '}') { j->p++; return 0; }
    if (c != '"') { j->bad = 1; return 0; }
    j_str(j, k, n);
    if (ws(j) != ':') { j->bad = 1; return 0; }
    j->p++;
    return 1;
}
static int hex4(J *j)
{
    int v = 0, i;
    for (i = 0; i < 4; i++) {
        int c = j->p < j->e ? lc(*j->p++) : 0;
        if (is_digit(c)) v = v * 16 + c - '0'; else if (c >= 'a' && c <= 'f') v = v * 16 + c - 'a' + 10; else { j->bad = 1; return 0; }
    }
    return v;
}
static u32 plain(u32 c)                                   /* what comes closest among the Amiga's own characters; 0 = leave it out */
{
    static const char LAT[] = "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiJjJjKkkLlLlLlLlLlNnNnNnnNnOoOoOoOoRrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";
    if (c < 0x180) return (u8)LAT[c - 0x100];
    if (c >= 0x2010 && c <= 0x2015) return '-';
    if (c == 0x2018 || c == 0x2019 || c == 0x2032) return '\'';
    if (c >= 0x201C && c <= 0x201E) return '"';
    if (c == 0x2022 || c == 0x22C5 || c == 0x25CF || c == 0x2027) return 0xB7;
    if (c == 0x2026) return '.';
    if (c == 0x2192 || c == 0x21D2 || c == 0x25B6) return '>';
    if (c == 0x2190) return '<';
    if (c == 0x2212) return '-';
    if (c == 0x00D7 || c == 0x2715) return 'x';
    if (c == 0x20AC) return 'E';
    if ((c >= 0x2000 && c <= 0x200A) || c == 0x202F || c == 0x3000) return ' ';
    if (c > 0xFFFF || (c >= 0x2000 && c < 0x2C00) || (c >= 0xFE00 && c < 0xFE10) || c == 0xFEFF) return 0;      /* pictures, and what cannot be seen */
    return '?';
}
int j_str(J *j, char *o, u32 n)
{
    u32 k = 0; int ok = 1;
    if (n) o[0] = 0;
    if (ws(j) != '"') { j_skip(j); return 0; }
    j->p++;
    while (j->p < j->e && *j->p != '"') {
        u32 c = (u8)*j->p++;
        if (c == '\\' && j->p < j->e) {
            c = (u8)*j->p++;
            if (c == 'n') c = '\n'; else if (c == 't') c = ' '; else if (c == 'r' || c == 'b' || c == 'f') continue;
            else if (c == 'u') { c = (u32)hex4(j); if (c >= 0xD800 && c < 0xDC00 && j->p + 1 < j->e && j->p[0] == '\\' && j->p[1] == 'u') { j->p += 2; hex4(j); c = 0x10000; } }
        } else if (c >= 0xC0) {                     /* UTF-8 to code point */
            int m = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1; c &= (u32)(0x3f >> m);
            while (m-- && j->p < j->e && ((u8)*j->p & 0xC0) == 0x80) c = c << 6 | ((u8)*j->p++ & 0x3f);
        }
        if (c > 255 && !(c = plain(c))) continue;
        if ((c < 32 && c != '\n') || (c >= 127 && c < 160)) c = ' ';   /* no control codes on the user's console */
        if (k + 1 < n) o[k++] = (char)c; else ok = 0;
    }
    if (n) o[k] = 0;
    if (j->p >= j->e) { j->bad = 1; return 0; }
    j->p++;
    return ok;
}
void j_skip(J *j)
{
    u32 depth = 0;
    do {
        int c = ws(j);
        if (!c) { j->bad = 1; return; }
        if (c == '"') {
            for (j->p++; j->p < j->e && *j->p != '"'; j->p++) if (*j->p == '\\' && j->p + 1 < j->e) j->p++;
            if (j->p >= j->e) { j->bad = 1; return; }
            j->p++;
        } else if (c == '{' || c == '[') { depth++; j->p++; }
        else if (c == '}' || c == ']') { if (!depth) { j->bad = 1; return; } depth--; j->p++; }
        else if (c == ',' || c == ':') { if (!depth) { j->bad = 1; return; } j->p++; }
        else while (j->p < j->e && !strchr(",]}: \n\r\t\"[{", *j->p)) j->p++;
    } while (depth);
}
int j_num(J *j, u32 *v)
{
    int c = ws(j); const char *s = j->p;
    j_skip(j); *v = 0;
    if (!is_digit(c)) return 0;
    for (; s < j->p && is_digit(*s); s++) { if (*v > 429496728u) return 0; *v = *v * 10 + (u32)(*s - '0'); }
    return s == j->p;
}
int j_bool(J *j) { int c = ws(j); j_skip(j); return c == 't' || (c >= '1' && c <= '9'); }

/* ---- versions: same ordering as amipkg, so shared repositories behave the same ---- */
int ver_unknown(const char *v) { while (*v == ' ') v++; return !*v || (*v == '-' && !v[1]); }
static int seg(const char **p, const char **s, u32 *n)
{
    const char *q = *p;
    while (*q && !is_digit(*q) && !is_alpha(*q)) q++;
    *s = q;
    if (is_digit(*q)) { while (is_digit(*q)) q++; *n = (u32)(q - *s); *p = q; return 1; }
    while (is_alpha(*q)) q++;
    *n = (u32)(q - *s); *p = q;
    return *n ? 2 : 0;
}
static int cmpn(const char *a, u32 n, const char *b, u32 m)
{
    u32 k = n < m ? n : m; int d = cincmp(a, b, k);
    return d ? d : n < m ? -1 : n > m;
}
static const char *marker(const char *s, u32 n, const char *rest)
{
    static const char *const w[6][2] = {{"a","alpha"},{"alpha","alpha"},{"b","beta"},{"beta","beta"},{"pre","pre"},{"rc","rc"}};
    const char *t; u32 m, i;
    if (seg(&rest, &t, &m) != 1) return 0;
    for (i = 0; i < 6; i++) if (strlen(w[i][0]) == n && !cincmp(s, w[i][0], n)) return w[i][1];
    return 0;
}
int ver_cmp(const char *a, const char *b)
{
    for (;;) {
        const char *s, *t; u32 n, m; int x = seg(&a, &s, &n), y = seg(&b, &t, &m), d;
        if (!x && !y) return 0;
        if (!x) return y == 2 && marker(t, m, b) ? 1 : -1;
        if (!y) return x == 2 && marker(s, n, a) ? -1 : 1;
        if (x != y) return x == 1 ? 1 : -1;
        if (x == 1) {
            while (n > 1 && *s == '0') s++, n--;
            while (m > 1 && *t == '0') t++, m--;
            d = n != m ? (n < m ? -1 : 1) : cmpn(s, n, t, m);
        } else {
            const char *p = marker(s, n, a), *q = marker(t, m, b);
            d = p && q ? cicmp(p, q) : cmpn(s, n, t, m);
        }
        if (d) return d;
    }
}
int ver_scan(const u8 *b, u32 n, const char *name, char *o, u32 on)
{
    u32 i, l = strlen(name); int pass;
    while (l && name[l - 1] != '.') l--;                   /* foo.library calls itself foo.library or foo */
    { u32 whole = strlen(name), stem = l > 1 ? l - 1 : whole; l = whole;
    for (pass = -1; pass < 2; pass++) for (i = 0; i + 8 < n; i++) {      /* first a $VER with the file's own name: programs carry those of what they are made with too */
        u32 k = i, w = 0;
        if (pass < 1) {
            if (b[i] != '$' || memcmp(b + i, "$VER:", 5)) continue;
            for (k += 5; k < n && b[k] == ' '; k++) ;
            if (pass < 0 && (k + stem >= n || cincmp((const char *)b + k, name, stem) || is_digit(b[k + stem]) || is_alpha(b[k + stem]))) continue;
            while (k < n && b[k] > ' ') k++;
            for (w = 0; w < 5 && k + 1 < n && b[k] == ' ' && !is_digit(b[k + 1]) && !(lc(b[k + 1]) == 'v' && k + 2 < n && is_digit(b[k + 2])); w++) {      /* "$VER: Directory Opus 4.16" */
                u32 z = k + 1; while (z < n && b[z] > ' ' && b[z] != '(') z++;
                if (z >= n || b[z] != ' ') break;
                k = z;
            }
            if (k + 2 < n && b[k] == ' ' && lc(b[k + 1]) == 'v' && is_digit(b[k + 2])) { w = 0; k += 2; goto num; }
            w = 0;
        } else {                                    /* "foo.library 47.1 (1.2.94)" with no $VER */
            if (i + l + 3 >= n || lc(b[i]) != lc(name[0]) || cincmp((const char *)b + i, name, l)) continue;
            k += l;
        }
        if (k >= n || b[k] != ' ') continue;
        while (k < n && b[k] == ' ') k++;
num:
        while (k < n && w + 1 < on && (is_digit(b[k]) || (b[k] == '.' && w) || (w && is_digit(b[k - 1]) && b[k] >= 'a' && b[k] <= 'z' && (k + 1 >= n || !is_alpha(b[k + 1]))))) o[w++] = (char)b[k++];      /* 2.9a and 1.33b1 too */
        while (w && o[w - 1] == '.') w--;
        o[w] = 0;
        if (w) return 1;
    } }
    o[0] = 0;
    return 0;
}
int glob(const char *p, const char *s)
{
    const char *st = 0, *ss = 0;
    while (*s) {
        if (*p == '*') { st = p++; ss = s; }
        else if (*p == '?' || (*p && lc(*p) == lc(*s))) p++, s++;
        else if (st) { p = st + 1; s = ++ss; }
        else return 0;
    }
    while (*p == '*') p++;
    return !*p;
}
/* Relative path that stays where it is put: on AmigaDOS ':' jumps to a volume and an empty
 * component ("a//b", "/a") climbs to the parent drawer. */
int path_safe(const char *p)
{
    u32 c = 0, n = 0;
    if (!*p) return 0;
    if (!strncmp(p, "../", 3) || !strcmp(p, "..") || strstr(p, "/../") || (strlen(p) > 2 && !strcmp(p + strlen(p) - 3, "/.."))) return 0;   /* just a name to AmigaDOS, but not to an emulator's host */
    for (; ; p++, n++) {
        if (*p == '/' || !*p) { if (!c || c > 107) return 0; c = 0; if (!*p) break; if (!p[1]) return 0; continue; }
        if (*p == ':' || (u8)*p < 32 || ((u8)*p >= 127 && (u8)*p < 160)) return 0;
        c++;
    }
    return n < 230;
}
