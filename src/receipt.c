/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
/* receipt.c - the record of what is installed: one small text file per package in db/ */
#include "app.h"
static char h[PATHN];
void home_to(const char *d) { u32 n = strlen(d); scpy(h, sizeof h - 40, d); if (n && h[n - 1] != ':' && h[n - 1] != '/') { h[n] = '/'; h[n + 1] = 0; } }
const char *home(char *o, const char *f, ...)
{
    va_list a; u32 n;
    if (!h[0] && !program_home(h, sizeof h - 40, 0)) { err("Cannot tell where " APP " is installed.\n"); quit(20); }
    n = strlen(h); memcpy(o, h, n);
    va_start(a, f); if (vfmt(o + n, PATHN - n, f, a) < 0) { err("A file name is too long.\n"); quit(20); } va_end(a);
    return o;
}
void db_name(const char *id, char o[32])                  /* old Amiga disks cut names at 30 characters */
{
    u32 h = 5381; const char *c;
    if (strlen(id) <= 20) { scpy(o, 32, id); return; }
    for (c = id; *c; c++) h = (h << 5) + h + (u8)*c;
    memcpy(o, id, 11); fmt(o + 11, 21, "+%08x", h);
}
Rcpt *rc_new(void) { return xalloc(sizeof(Rcpt)); }
#define GROW(p, n) do { if (!((n) & 31)) (p) = xrealloc((p), ((n) + 32) * sizeof *(p)); } while (0)
void rc_str(char ***a, u32 *n, const char *s) { GROW(*a, *n); (*a)[(*n)++] = xstrdup(s); }
void rc_file(Rcpt *r, const char *path, const char *sha) { GROW(r->f, r->nf); r->f[r->nf].path = xstrdup(path); scpy(r->f[r->nf++].sha, 65, sha); }
void rc_back(Rcpt *r, char k, const char *name, const char *path) { GROW(r->b, r->nb); r->b[r->nb].kind = k; r->b[r->nb].name = xstrdup(name); r->b[r->nb++].path = xstrdup(path); }
static void fr(char **a, u32 n) { u32 i; for (i = 0; i < n; i++) xfree(a[i]); xfree(a); }
void rc_free(Rcpt *r)
{
    u32 i; if (!r) return;
    for (i = 0; i < r->nf; i++) xfree(r->f[i].path);
    for (i = 0; i < r->nb; i++) { xfree(r->b[i].name); xfree(r->b[i].path); }
    xfree(r->f); xfree(r->b); fr(r->m, r->nm); fr(r->dep, r->nd); fr(r->prov, r->np); fr(r->s, r->ns); fr(r->x, r->nx); fr(r->use, r->nu); fr(r->y, r->ny); xfree(r);
}
static Rcpt *load(const char *path)
{
    char *t = fs_load(path, 0, 8u << 20), *l, *e; Rcpt *r;
    if (!t) return 0;
    if (strncmp(t, "CRATE 1\n", 8)) { xfree(t); return 0; }
    r = rc_new();
    for (l = t + 8; *l; l = e + 1) {
        char *v = l + 2, *q;
        if (!(e = strchr(l, '\n'))) break;
        *e = 0;
        if (e - l < 2) continue;
        switch (*l) {
        case 'I': scpy(r->id, 64, v); break; case 'V': scpy(r->version, 48, v); break; case 'Q': scpy(r->sortver, 48, v); break;
        case 'R': scpy(r->repo, 32, v); break; case 'A': r->autoinst = *v == '1'; break; case 'L': r->held = *v == '1'; break;
        case 'N': scpy(r->name, 80, v); break; case 'C': scpy(r->desc, 120, v); break; case 'U': scpy(r->apath, 64, v); break; case 'H': scpy(r->into, PATHN, v); break; case 'K': scpy(r->asize, 10, v); break; case 'J': r->adopted = 1; if ((q = strchr(v, '|'))) { *q = 0; scpy(r->root, PATHN, v); scpy(r->loose, PATHN, q + 1); if ((q = strchr(r->loose, '|'))) { *q = 0; scpy(r->as, 128, q + 1); } } break; case 'T': r->aday = to_u32(v); break;
        case 'F': if (e - v > 65 && v[64] == ' ') { v[64] = 0; rc_file(r, v + 65, v); } break;
        case 'B': if ((q = strchr(v + 2, '|'))) { *q = 0; rc_back(r, *v, v + 2, q + 1); } break;
        case 'M': rc_str(&r->m, &r->nm, v); break; case 'D': rc_str(&r->dep, &r->nd, v); break; case 'P': rc_str(&r->prov, &r->np, v); break;
        case 'S': rc_str(&r->s, &r->ns, v); break; case 'X': rc_str(&r->x, &r->nx, v); break; case 'W': rc_str(&r->use, &r->nu, v); break; case 'E': r->inst = *v == '1'; break; case 'Y': rc_str(&r->y, &r->ny, v); break;
        }
    }
    xfree(t);
    if (!r->id[0]) { rc_free(r); return 0; }
    return r;
}
Rcpt *rc_load(const char *id)
{
    char p[PATHN], n[32]; Rcpt *r;
    db_name(id, n); r = load(home(p, "db/%s.pkg", n));
    if (r && strcmp(r->id, id)) { rc_free(r); r = 0; }
    return r;
}
int rc_save(const Rcpt *r, const char *path)
{
    File *f = f_open(path, 'w'); char *b = xalloc(1200); int ok = 1; u32 i;
#define L(...) do { int n_ = fmt(b, 1200, __VA_ARGS__); ok &= n_ > 0 && f_write(f, b, (u32)n_); } while (0)
    if (!f) { xfree(b); return 0; }
    L("CRATE 1\nI %s\nV %s\nQ %s\nR %s\nA %d\n", r->id, r->version, r->sortver, r->repo, r->autoinst);
    if (r->held) L("L 1\n");
    if (r->name[0]) L("N %s\n", r->name);
    if (r->desc[0]) L("C %s\n", r->desc);
    if (r->into[0]) L("H %s\n", r->into);
    if (r->adopted) L("J %s|%s|%s\n", r->root, r->loose, r->as);
    if (r->apath[0]) L("U %s\nK %s\nT %u\n", r->apath, r->asize, r->aday);
    if (r->inst) L("E 1\n");
    for (i = 0; i < r->ny; i++) L("Y %s\n", r->y[i]);
    for (i = 0; i < r->nd; i++) L("D %s\n", r->dep[i]);
    for (i = 0; i < r->nu; i++) L("W %s\n", r->use[i]);
    for (i = 0; i < r->np; i++) L("P %s\n", r->prov[i]);
    for (i = 0; i < r->nm; i++) L("M %s\n", r->m[i]);
    for (i = 0; i < r->ns; i++) L("S %s\n", r->s[i]);
    for (i = 0; i < r->nx; i++) L("X %s\n", r->x[i]);
    for (i = 0; i < r->nb; i++) L("B %c %s|%s\n", r->b[i].kind, r->b[i].name, r->b[i].path);
    for (i = 0; i < r->nf; i++) L("F %s %s\n", r->f[i].sha, r->f[i].path);
#undef L
    ok &= f_close(f); xfree(b);
    return ok;
}
typedef struct { char (*n)[32]; u32 c; } Names;
static int nm_cb(void *u, const char *n, int k) { Names *v = u; if (k == 1 && ends_ci(n, ".pkg") && strlen(n) < 32) { GROW(v->n, v->c); scpy(v->n[v->c++], 32, n); } return 1; }
int rc_each(int (*cb)(void *, Rcpt *), void *u)            /* in name order */
{
    char p[PATHN]; Names v = {0, 0}; u32 i, j; int go = 1;
    fs_list(home(p, "db"), nm_cb, &v);
    for (i = 1; i < v.c; i++) for (j = i; j && cicmp(v.n[j - 1], v.n[j]) > 0; j--) { char t[32]; memcpy(t, v.n[j], 32); memcpy(v.n[j], v.n[j - 1], 32); memcpy(v.n[j - 1], t, 32); }
    for (i = 0; i < v.c && go; i++) { Rcpt *r = load(home(p, "db/%s", v.n[i])); if (r) { go = cb(u, r); rc_free(r); } }
    xfree(v.n);
    return go;
}
RFile *rc_find(Rcpt *r, const char *path) { u32 i; for (i = 0; i < r->nf; i++) if (!cicmp(r->f[i].path, path)) return &r->f[i]; return 0; }
