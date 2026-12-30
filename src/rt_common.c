/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
/* rt_common.c - strings and formatting, shared by both runtimes. */
#include "rt.h"
int lc(int c) { c &= 255; return (c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7) ? c + 32 : c; }
int is_digit(int c) { return c >= '0' && c <= '9'; }
int is_alpha(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
int cincmp(const char *a, const char *b, u32 n)
{
    for (; n; n--, a++, b++) { int d = lc(*a) - lc(*b); if (d) return d; if (!*a) return 0; }
    return 0;
}
int cicmp(const char *a, const char *b) { return cincmp(a, b, 0xffffffffu); }
int ends_ci(const char *s, const char *x) { u32 a = strlen(s), b = strlen(x); return a >= b && !cicmp(s + a - b, x); }
int has_ci(const char *h, const char *n)
{
    u32 l = strlen(n);
    if (!l) return 1;
    for (; *h; h++) if (lc(*h) == lc(*n) && !cincmp(h, n, l)) return 1;
    return 0;
}
u32 to_u32(const char *s) { u32 v = 0; while (is_digit(*s)) v = v * 10 + (u32)(*s++ - '0'); return v; }
int scpy(char *d, u32 n, const char *s)
{
    u32 i = 0;
    if (!n) return 0;
    for (; s[i] && i < n - 1; i++) d[i] = s[i];
    d[i] = 0;
    return !s[i];
}
int vfmt(char *d, u32 n, const char *f, va_list ap)
{
    u32 o = 0; int over = 0;
#define PUT(c) do { if (o + 1 < n) d[o++] = (char)(c); else over = 1; } while (0)
    for (; *f; f++) {
        char t[12]; const char *s = t; int left = 0, zero = 0, w = 0, l;
        if (*f != '%') { PUT(*f); continue; }
        f++;
        for (;; f++) { if (*f == '-') left = 1; else if (*f == '0') zero = 1; else break; }
        while (is_digit(*f)) w = w * 10 + (*f++ - '0');
        if (*f == 'c') { t[0] = (char)va_arg(ap, int); t[1] = 0; }
        else if (*f == 's') { s = va_arg(ap, const char *); if (!s) s = "(none)"; }
        else if (*f == 'd' || *f == 'u' || *f == 'x') {
            u32 v = va_arg(ap, u32), b = *f == 'x' ? 16 : 10; char *q = t + 11; int neg = 0;
            if (*f == 'd' && (i32)v < 0) { neg = 1; v = 0u - v; }
            *q = 0;
            do { u32 k = v / b; *--q = "0123456789abcdef"[v - k * b]; v = k; } while (v);
            if (neg) *--q = '-';
            s = q;
        } else { PUT(*f); continue; }
        l = (int)strlen(s);
        if (!left) for (; w > l; w--) PUT(zero ? '0' : ' ');
        for (; *s; s++) PUT(*s);
        if (left) for (; w > l; w--) PUT(' ');
    }
    if (n) d[o] = 0;
    return over ? -1 : (int)o;
}
int fmt(char *d, u32 n, const char *f, ...) { int r; va_list a; va_start(a, f); r = vfmt(d, n, f, a); va_end(a); return r; }
char *xstrdup(const char *s) { u32 n = strlen(s) + 1; char *p = xalloc(n); memcpy(p, s, n); return p; }
char *fs_load(const char *path, u32 *len, u32 max)
{
    File *f = f_open(path, 'r'); u32 n; char *p;
    if (!f) return 0;
    n = f_size(f);
    if (n > max) { f_close(f); return 0; }
    p = xalloc(n + 1);
    if (f_read(f, p, n) != (i32)n) { f_close(f); xfree(p); return 0; }
    f_close(f);
    if (len) *len = n;
    return p;
}
int fs_save(const char *path, const void *p, u32 n)
{
    File *f = f_open(path, 'w'); int ok;
    if (!f) return 0;
    ok = f_write(f, p, n);
    return f_close(f) && ok;
}
