/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
/* aminet.c - all of Aminet: its index, its readmes, and turning one of its files into a package.
 *
 * Aminet's INDEX.gz becomes aminet.idx: a header, every entry in drawer order (age, name, size, description), the
 * list of drawers with where each begins and ends, and the newest entries by age. Opening a drawer reads only that
 * stretch; a search runs through the whole file in slices, so whoever asked can keep answering the user. */
#include "app.h"
ADir *g_ad; int g_nad; u32 g_amcount, g_amday, g_nrecent, g_amsize; static u32 *g_recent;
static File *g_f; static u8 *g_ram;
char g_downloads[PATHN] = "SYS:Downloads";
u32 now_day(void); u32 mem_largest(void);

static void p4(u8 *b, u32 v) { b[0] = (u8)(v >> 24); b[1] = (u8)(v >> 16); b[2] = (u8)(v >> 8); b[3] = (u8)v; }
static u32 r4(const u8 *b) { return (u32)b[0] << 24 | (u32)b[1] << 16 | (u32)b[2] << 8 | b[3]; }
static const char *amhost(void)
{
#ifdef FAULTS
    static char h[80]; char p[PATHN], *t;
    if (!h[0] && (t = fs_load(home(p, "amhost"), 0, 79))) { scpy(h, 80, t); xfree(t); }
    if (h[0]) return h;
#endif
    return "aminet.net";
}
/* ---- reading ---- */
void am_release(void) { if (g_f) { f_close(g_f); g_f = 0; } }
void am_close(void) { am_release(); xfree(g_ad); xfree(g_recent); xfree(g_ram); g_ad = 0; g_recent = 0; g_ram = 0; g_nad = 0; g_amcount = g_nrecent = 0; }
static int hold(void) { char p[PATHN]; return g_f || (g_f = f_open(home(p, "aminet.idx"), 'r')); }
int am_open(void)                                         /* 0 = we have no list */
{
    u8 h[32]; u32 at, n, i; char *t, *q; int k;
    if (g_ad) return 1;
    if (!hold()) return 0;
    if (f_read(g_f, h, 32) != 32 || memcmp(h, "AMX1", 4)) { am_release(); return 0; }
    g_amcount = r4(h + 4); g_amday = r4(h + 8); k = (int)r4(h + 12); at = r4(h + 16); g_nrecent = r4(h + 20); n = r4(h + 24); g_amsize = r4(h + 28);
    if (k < 1 || k > 2000 || g_nrecent > 20000 || n > 1u << 20) { am_release(); return 0; }
    g_ad = xalloc((u32)k * sizeof *g_ad); t = xalloc(n + 1);
    if (!f_seek(g_f, at) || f_read(g_f, t, n) != (i32)n) { xfree(t); am_close(); return 0; }
    for (q = t; g_nad < k; g_nad++) {
        ADir *d = &g_ad[g_nad];
        scpy(d->dir, sizeof d->dir, q); q += strlen(q) + 1; scpy(d->desc, sizeof d->desc, q); q += strlen(q) + 1;
        d->start = r4((u8 *)q); d->end = r4((u8 *)q + 4); d->n = r4((u8 *)q + 8); q += 12;
    }
    g_recent = xalloc((g_nrecent + 1) * 4);
    for (i = 0; i < g_nrecent; i++) g_recent[i] = r4((u8 *)q + 4 * i);
    xfree(t);
    am_release();
    return 1;
}
void am_ram(void)                                         /* the window is about to browse: keep the list in memory if there is plenty */
{
    if (!am_open()) return;
    if (!g_ram && mem_largest() > g_amsize + (12u << 20)) {              /* plenty of memory: keep it all at hand */
        g_ram = xalloc(g_amsize);
        if (!hold() || !f_seek(g_f, 0) || f_read(g_f, g_ram, g_amsize) != (i32)g_amsize) { xfree(g_ram); g_ram = 0; }
    }
    am_release();
}
static u32 parse(const u8 *b, u32 n, ARec *r)             /* bytes used, 0 = not all there */
{
    char *o[3]; u32 z[3], i = 2, k, w;
    if (n < 5) return 0;
    r->age = (u16)(b[0] << 8 | b[1]); o[0] = r->name; z[0] = sizeof r->name; o[1] = r->size; z[1] = sizeof r->size; o[2] = r->desc; z[2] = sizeof r->desc;
    for (k = 0; k < 3; k++) { for (w = 0;; i++) { if (i >= n) return 0; if (!b[i]) break; if (w + 1 < z[k]) o[k][w++] = (char)b[i]; } o[k][w] = 0; i++; }
    return i;
}
static int dir_at(u32 off) { int lo = 0, hi = g_nad; while (lo < hi) { int m = (lo + hi) / 2; if (g_ad[m].end <= off) lo = m + 1; else hi = m; } return lo; }
int am_rec(u32 off, ARec *r)
{
    u8 b[128]; i32 n;
    r->off = off; r->dir = dir_at(off);
    if (r->dir >= g_nad) return 0;
    if (g_ram) return parse(g_ram + off, g_amsize - off, r) != 0;
    if (!hold() || !f_seek(g_f, off)) return 0;
    n = f_read(g_f, b, sizeof b);
    return n > 0 && parse(b, (u32)n, r) != 0;
}
u32 am_recent(u32 i) { return i < g_nrecent ? g_recent[i] : 0; }
/* A scan: am_scan(start, end) then am_step() until it returns 0. cb gets every entry that contains all the words. */
static struct { u32 at, end; } g_sc; static char g_words[80]; static u8 g_low[256];
void am_scan(u32 a, u32 b, const char *words)
{
    int i; if (!g_low['a']) for (i = 0; i < 256; i++) g_low[i] = (u8)lc(i);
    g_sc.at = a; g_sc.end = b;
    for (i = 0; words[i] && i < 78; i++) g_words[i] = (char)lc(words[i]);
    g_words[i] = 0;
}
static int inside(const u8 *h, const char *w, u32 l)       /* w is lower case already */
{
    u8 c = (u8)*w;
    for (; *h; h++) if (g_low[*h] == c) { u32 k; for (k = 1; k < l && g_low[h[k]] == (u8)w[k]; k++) ; if (k == l) return 1; }
    return 0;
}
int am_step(u32 slice, int (*cb)(void *, u32 off, int dir, const u8 *rec), void *u)
{
    static u8 *buf; u8 *b; u32 n, i = 0; int d;
    if (g_sc.at >= g_sc.end) return 0;
    n = g_sc.end - g_sc.at; if (n > slice) n = slice;
    if (g_ram) { b = g_ram + g_sc.at; if (g_sc.end - g_sc.at > n) n += 200; if (n > g_sc.end - g_sc.at) n = g_sc.end - g_sc.at; }
    else {
        b = buf = xalloc(n);
        if (!hold() || !f_seek(g_f, g_sc.at) || f_read(g_f, b, n) != (i32)n) { xfree(buf); g_sc.at = g_sc.end; return 0; }
    }
    d = dir_at(g_sc.at);
    while (i + 5 <= n) {
        const u8 *e = b + i; u32 j = i + 2, k; int hit = 1; const char *w = g_words;
        for (k = 0; k < 3 && j < n; j++) if (!b[j]) k++;
        if (k < 3) break;
        while (d < g_nad && g_sc.at + i >= g_ad[d].end) d++;
        while (*w && hit) {
            const char *z = w; u32 l; while (*z && *z != ' ') z++;
            l = (u32)(z - w);
            if (l && !inside(e + 2, w, l)) { const u8 *ds = e + 2; while (*ds) ds++; ds++; while (*ds) ds++; hit = inside(ds + 1, w, l) || inside((const u8 *)g_ad[d].dir, w, l); }
            w = *z ? z + 1 : z;
        }
        if (hit && !cb(u, g_sc.at + i, d, e)) { g_sc.at = g_sc.end; i = 0; break; }
        i = j;
    }
    if (!g_ram) xfree(b);
    if (g_sc.at < g_sc.end) { if (!i) { g_sc.at = g_sc.end; return 0; } g_sc.at += i; }
    return g_sc.at < g_sc.end;
}
u32 am_done(void) { return g_sc.end ? (g_sc.at / 100) * 100 / (g_sc.end / 100 + 1) : 100; }
typedef struct { const char *n; u32 off, l; int exact; } Fnd;
static int fnd_cb(void *u, u32 off, int d, const u8 *e)
{
    Fnd *f = u; const char *n = (const char *)e + 2; (void)d;
    if (!cicmp(n, f->n)) { f->off = off; f->exact = 1; return 0; }
    if (!f->off && !cincmp(n, f->n, f->l) && n[f->l] == '.') f->off = off;       /* the ending may be left out */
    return 1;
}
u32 am_find(const char *path)                             /* "util/app/IconAction[.lha]" -> entry, 0 = none */
{
    char d[32]; const char *s = strrchr(path, '/'); int i; Fnd f;
    if (!am_open() || !s || (u32)(s - path) >= sizeof d) return 0;
    memcpy(d, path, (u32)(s - path)); d[s - path] = 0; memset(&f, 0, sizeof f); f.n = s + 1; f.l = strlen(f.n);
    for (i = 0; i < g_nad; i++) if (!cicmp(g_ad[i].dir, d)) break;
    if (i == g_nad || !f.l) return 0;
    am_scan(g_ad[i].start, g_ad[i].end, ""); while (am_step(16384, fnd_cb, &f)) ;
    am_release();
    return f.off;
}

/* ---- making the index ---- */
typedef struct { File *o; char ln[256]; u32 n, pos, cnt, day, tot, est; int nd, ok, shown; ADir *d; u32 *ro; u8 *ra; u32 nr; char *tree; } Mk;
static u32 daynum(int d, int m, int y) { static const u16 C[12] = {0,31,59,90,120,151,181,212,243,273,304,334}; int k = y - 1978; return (u32)(k * 365 + (k + 1) / 4 + C[m] + d - 1 + (m > 1 && !(y & 3))); }   /* since 1 Jan 1978 */
static void describe(Mk *m, ADir *d)
{
    char *l = m->tree, *e; u32 k = strlen(d->dir);
    for (; l && *l; l = e + 1) {
        if (!(e = strchr(l, '\n'))) break;
        if (!strncmp(l, d->dir, k) && l[k] == ' ') { u32 n; char *q = l + k; while (*q == ' ') q++; n = (u32)(e - q); if (n >= sizeof d->desc) n = sizeof d->desc - 1; memcpy(d->desc, q, n); d->desc[n] = 0; while (n && d->desc[n - 1] == ' ') d->desc[--n] = 0; return; }
    }
    d->desc[0] = 0;
}
static u8 g_cl[256];                                      /* 1 = not in a file's name on Aminet, 2 = a control code */
static void classes(void) { int i; for (i = 0; i < 256; i++) g_cl[i] = (u8)((i <= 32 || i > 126 || strchr("?#%|\"*<>/:", i) ? 1 : 0) | (i < 32 || (i >= 127 && i < 160) ? 2 : 0)); }
static void entry(Mk *m)                                  /* 86,000 times: what is the same as the line before is not looked at again */
{
    char *f[4], *q = m->ln, *z[4]; int k, old; u32 age, a, b, c; u8 h[2]; ADir *d; const u8 *x;
    if (*q == '|') {
        static const char M[] = "JanFebMarAprMayJunJulAugSepOctNovDec"; char *s = strstr(q, "created on "); int i;
        if (s) { char *mm = strchr(s + 11, '-'); if (mm && strlen(mm) >= 9) for (i = 0; i < 12; i++) if (!strncmp(mm + 1, M + i * 3, 3)) m->day = daynum((int)to_u32(s + 11), i, (int)to_u32(mm + 5)); }
        return;
    }
    for (k = 0; k < 4; k++) { while (*q == ' ') q++; f[k] = q; while (*q && *q != ' ') q++; if (!*q) return; z[k] = q; *q++ = 0; }
    a = (u32)(z[0] - f[0]); b = (u32)(z[1] - f[1]); c = (u32)(z[2] - f[2]); age = to_u32(f[3]); old = m->nd && !strcmp(m->d[m->nd - 1].dir, f[1]);
    if (!a || a > 39 || b > 15 || !c || c > 9 || !is_digit(f[2][0]) || !is_digit(f[3][0]) || age > 65535 || !strcmp(f[0], "..") || (!old && (!strchr(f[1], '/') || !path_safe(f[1])))) return;
    for (x = (const u8 *)f[0]; *x; x++) if (g_cl[*x] & 1) return;
    if (!old) {
        for (k = 0; k < m->nd; k++) if (!strcmp(m->d[k].dir, f[1])) { m->ok = 0; return; }       /* a drawer in two pieces: not an index we know */
        if (!(m->nd & 63)) m->d = xrealloc(m->d, (u32)(m->nd + 64) * sizeof *m->d);
        d = &m->d[m->nd++]; memset(d, 0, sizeof *d); scpy(d->dir, sizeof d->dir, f[1]); d->start = m->pos; describe(m, d);
    }
    if (age <= 4 && m->nr < 20000) { if (!(m->nr & 255)) { m->ro = xrealloc(m->ro, (m->nr + 256) * 4); m->ra = xrealloc(m->ra, m->nr + 256); } m->ro[m->nr] = m->pos; m->ra[m->nr++] = (u8)age; }
    h[0] = (u8)(age >> 8); h[1] = (u8)age;
    for (x = (const u8 *)q; *x; x++) if (g_cl[*x] & 2) *(char *)x = ' ';
    k = (int)(x - (const u8 *)q);
    m->ok &= f_write(m->o, h, 2) && f_write(m->o, f[0], a + 1) && f_write(m->o, f[2], c + 1) && f_write(m->o, q, (u32)k + 1);
    m->pos += 2 + a + 1 + c + 1 + (u32)k + 1; m->d[m->nd - 1].end = m->pos; m->d[m->nd - 1].n++; m->cnt++;
}
static int mk_sink(void *u, const u8 *p, u32 n)
{
    Mk *m = u; const u8 *e = p + n; char *o = m->ln + m->n, *z = m->ln + sizeof m->ln - 1;
    while (p < e) { u8 c = *p++; if (c == '\n') { *o = 0; if (o > m->ln) entry(m); o = m->ln; } else if (c != '\r' && o < z) *o++ = (char)c; }
    m->n = (u32)(o - m->ln);
    m->tot += n;
    { u32 pc = m->tot / (m->est / 100 + 1); if (pc > 100) pc = 100; if ((int)(pc / 5) >= m->shown) { m->shown = (int)(pc / 5) + 1; if (g_ui) ui_progress(T("\1Sorting Aminet's list"), pc); else out("\r  sorting %u%%  ", pc); } }
    return m->ok && !broke();
}
int am_update(int always)                                 /* fetch Aminet's list if it has changed since ours */
{
    char gz[PATHN], p[PATHN], q[PATHN], u[200], why[200]; Mk *m; File *f; int ok = 0, i; u32 a, tn; u8 h[32]; const char *host = amhost();
    if (!am_open() && !always) return 1;
    if (g_ad && !always && now_day() <= g_amday) { out("aminet: today's list is already here.\n"); am_release(); return 1; }
    out("aminet: ");
    home(gz, "cache/amindex"); home(q, "cache/amtree"); home(p, "aminet.new");
    if (fs_free_kb(gz) < 9000) { out("not enough room on the disk Crate is on (9 MB needed while it works, 5 MB kept).\n"); return 0; }
    fmt(u, sizeof u, "http://%s/INDEX.gz", host);
    if (!http_get(u, gz, 0, 32u << 20, 0, why, sizeof why)) { out("could not get the list: %s.\n", why); return 0; }
    m = xalloc(sizeof *m); m->ok = 1; m->pos = 32; classes();
    fmt(u, sizeof u, "http://%s/TREE", host);
    if (http_get(u, q, 0, 1u << 20, 0, why, sizeof why)) m->tree = fs_load(q, 0, 1u << 20);      /* nice names for the drawers; not essential */
    if ((f = f_open(gz, 'r')) && (m->o = f_open(p, 'w'))) {
        m->est = f_size(f) * 4; memset(h, 0, 32); m->ok &= f_write(m->o, h, 32);
        ok = gunzip(f, mk_sink, m) && m->ok && m->cnt > 0 && m->day > 0;
        if (g_ui) ui_progress(0, 0); else if (m->shown) out("\r%40s\raminet: ", "");
        if (ok) {
            u32 body = m->pos;
            for (tn = 0, i = 0; i < m->nd; i++) { ADir *d = &m->d[i]; u8 t[12]; a = strlen(d->dir) + 1; ok &= f_write(m->o, d->dir, a); tn += a; a = strlen(d->desc) + 1; ok &= f_write(m->o, d->desc, a); tn += a; p4(t, d->start); p4(t + 4, d->end); p4(t + 8, d->n); ok &= f_write(m->o, t, 12); tn += 12; }
            for (i = 0; i <= 4; i++) for (a = 0; a < m->nr; a++) if (m->ra[a] == i) { u8 t[4]; p4(t, m->ro[a]); ok &= f_write(m->o, t, 4); tn += 4; }
            memcpy(h, "AMX1", 4); p4(h + 4, m->cnt); p4(h + 8, m->day); p4(h + 12, (u32)m->nd); p4(h + 16, body); p4(h + 20, m->nr); p4(h + 24, tn); p4(h + 28, body);
            ok &= f_seek(m->o, 0) && f_write(m->o, h, 32);
        }
        ok &= f_close(m->o);
    }
    if (f) f_close(f);
    if (fs_kind(gz)) fs_delete(gz);
    if (fs_kind(q)) fs_delete(q);
    if (ok) { am_close(); home(q, "aminet.idx"); if (fs_kind(q) && !fs_delete(q)) { out("the old list is in use by another program.\n"); ok = 0; } else ok = fs_rename(p, q); }
    else out(broke() ? "stopped.\n" : "the list was damaged on the way, or the disk is full. Keeping the old one.\n");
    if (!ok && fs_kind(p)) fs_delete(p);
    if (ok) out("%u files in %u drawers.\n", m->cnt, (u32)m->nd);
    xfree(m->d); xfree(m->ro); xfree(m->ra); xfree(m->tree); xfree(m);
    return ok;
}

/* ---- one file ---- */
int has_tls(void) { return fs_kind("LIBS:amisslmaster.library") == 1; }
/* Aminet signs nothing, but its own site answers over https with a good certificate: with AmiSSL we can at least be
 * sure the file is the one Aminet has. Returns 2 = proven, 1 = plain, 0 = failed. */
int am_fetch(const char *path, const char *to, u32 max, char *why, u32 wn)
{
    char u[200], w[200]; const char *h = amhost(); int i; static const char *const M[] = {"us.", "se.", 0};
    if (has_tls() && !strchr(h, ':')) {
        fmt(u, sizeof u, "https://%s/%s", h, path);
        if (http_get(u, to, 0, max, 1, why, wn)) return 2;
        if (strstr(why, "(404)")) return 0;
        if (!ends_ci(path, ".readme")) out("  (Fetching without the certificate check: %s.)\n", why);
    }
    fmt(u, sizeof u, "http://%s/%s", h, path);
    if (http_get(u, to, 0, max, 0, why, wn)) return 1;
    for (i = 0; M[i] && !strstr(why, "(404)") && !strchr(h, ':'); i++) { fmt(u, sizeof u, "http://%s%s/%s", M[i], h, path); if (http_get(u, to, 0, max, 0, w, sizeof w)) return 1; }
    return 0;
}
static void field(const char *t, const char *name, char *o, u32 n)     /* "Version:   1.2" from the top of a readme */
{
    const char *l = t, *e; u32 k = strlen(name), j; int lines = 0;
    o[0] = 0;
    for (; *l && lines < 40; l = e + 1, lines++) {
        if (!(e = strchr(l, '\n'))) e = l + strlen(l);
        if (!cincmp(l, name, k) && l[k] == ':') {
            for (l += k + 1; l < e && (*l == ' ' || *l == '\t'); l++) ;
            j = (u32)(e - l); while (j && (l[j - 1] == ' ' || l[j - 1] == '\r' || l[j - 1] == '\t')) j--;
            if (j >= n) j = n - 1;
            memcpy(o, l, j); o[j] = 0;
            for (j = 0; o[j]; j++) if ((u8)o[j] < 32 || ((u8)o[j] > 126 && (u8)o[j] < 160)) o[j] = ' ';
            return;
        }
        if (!*e) break;
    }
}
int am_arch(const char *a, char *why, u32 wn)             /* may this Amiga run it, going by "m68k-amigaos >= 3.0; ppc-morphos"? */
{
    static const struct { u16 v; u8 ks; } K[] = {{203, 36}, {204, 37}, {210, 38}, {300, 39}, {310, 40}, {314, 46}, {320, 47}, {350, 44}, {390, 45}, {0, 0}};
    const char *p = a; int any = 0;
    if (!*a) return 1;                                    /* old uploads do not say, and are nearly all for us */
    while (*p) {
        while (*p == ' ' || *p == ';' || *p == ',') p++;
        if (!*p) break;
        any = 1;
        if (!cincmp(p, "generic", 7) || !cincmp(p, "other", 5)) return 1;
        if (!cincmp(p, "m68k-amigaos", 12)) {
            for (p += 12; *p == ' '; p++) ;
            if (*p == '>') {
                u32 x[3] = {0, 0, 0}, v; int i, need = 0;
                while (*p == '>' || *p == '=' || *p == ' ') p++;
                for (i = 0; i < 3 && is_digit(*p); i++) { x[i] = to_u32(p); while (is_digit(*p)) p++; if (*p != '.') break; p++; }
                v = x[0] * 100 + x[1] * 10 + x[2];
                for (i = 0; K[i].v; i++) if (v >= K[i].v) need = K[i].ks;
                if (x[0] >= 4) { fmt(why, wn, T("it needs AmigaOS %u.%u"), x[0], x[1]); return 0; }
                if (need > sys_ks()) { fmt(why, wn, T(x[2] ? "it needs AmigaOS %u.%u.%u or newer" : "it needs AmigaOS %u.%u or newer"), x[0], x[1], x[2]); return 0; }
            }
            return 1;
        }
        while (*p && *p != ';' && *p != ',') p++;
    }
    if (!any) return 1;
    fmt(why, wn, T("it is for another system (%s)"), a);
    return 0;
}
static int is_data(const char *dir) { static const char *const D[] = {"mods/", "pix/", "docs/", 0}; int i; for (i = 0; D[i]; i++) if (!cincmp(dir, D[i], strlen(D[i]))) return 1; return 0; }
void am_id(const char *path, char *o, u32 n)              /* util/app/IconAction.lha -> util.app.iconaction */
{
    char t[80]; char *d, *s; u32 i;
    scpy(t, sizeof t, path); s = strrchr(t, '/'); if (s && (d = strrchr(s, '.')) && d > s + 1) *d = 0;
    scpy(o, n, t);
    for (i = 0; o[i]; i++) { int c = lc(o[i]); o[i] = (char)(is_digit(c) || (c >= 'a' && c <= 'z') || c == '-' || c == '_' || c == '.' ? c : c == '/' ? '.' : '-'); }
}
char *am_readme(const ARec *r, char *why, u32 wn)
{
    char path[80], to[PATHN], *d, *t; int ok;
    fmt(path, sizeof path - 8, "%s/%s", g_ad[r->dir].dir, r->name); d = strrchr(path, '.'); if (!d || d < strrchr(path, '/')) d = path + strlen(path);
    scpy(d, 9, ".readme");
    ok = am_fetch(path, home(to, "cache/readme"), 1u << 20, why, wn);
    t = ok ? fs_load(to, 0, 1u << 20) : 0;
    if (fs_kind(to)) fs_delete(to);
    return t;
}
Pkg *am_pkg(const char *path)                             /* says what is wrong and returns 0 if it cannot */
{
    ARec r; Pkg *p; char why[200], a[200], *t; u32 off;
    if (!am_open()) { out("Aminet's list has not been fetched yet%s\n", T(g_ui ? "." : ". Run: " CMD " aminet get")); return 0; }
    off = am_find(path);
    if (!off || !am_rec(off, &r)) { am_release(); out("Aminet has no file called %s.\n", path); return 0; }
    am_release();
    p = xalloc(sizeof *p); p->aminet = 1; p->repo = -1;
    fmt(p->apath, sizeof p->apath, "%s/%s", g_ad[r.dir].dir, r.name); scpy(p->asize, sizeof p->asize, r.size); p->aday = now_day();
    am_id(p->apath, p->id, sizeof p->id);
    scpy(p->name, sizeof p->name, r.name); { char *d = strrchr(p->name, '.'); if (d && d > p->name) *d = 0; }
    scpy(p->desc, sizeof p->desc, r.desc); scpy(p->category, sizeof p->category, "Aminet"); scpy(p->version, sizeof p->version, "-");
    p->raw = !ends_ci(r.name, ".lha") && !ends_ci(r.name, ".lzh") && !ends_ci(r.name, ".zip"); p->data = (p->raw && !is_image(r.name)) || is_data(p->apath);
    if (!(t = am_readme(&r, why, sizeof why))) { if (!strstr(why, "(404)")) { out("Aminet could not be reached: %s.\n", why); pkg_free(p); return 0; } return p; }
    field(t, "Version", a, sizeof p->version); if (a[0]) scpy(p->version, sizeof p->version, a);
    field(t, "Short", a, 100); if (a[0]) scpy(p->desc, sizeof p->desc, a);
    field(t, "Requires", p->requires, sizeof p->requires);
    field(t, "Architecture", a, sizeof a);
    if (!p->data && !am_arch(a, why, sizeof why)) scpy(p->block, sizeof p->block, why);
    xfree(t);
    return p;
}
int am_newer(const Rcpt *r)                               /* has a newer upload replaced what is installed? */
{
    ARec a; u32 off = r->apath[0] ? am_find(r->apath) : 0; int n = 0;
    if (off && am_rec(off, &a)) n = strcmp(a.size, r->asize) != 0 || (a.age < 999 && g_amday > a.age * 7u + 7 && g_amday - a.age * 7u - 7 > r->aday);
    am_release();
    return n;
}

/* ---- the command line ---- */
typedef struct { u32 n; } Ls;
static void show(u32 off, const u8 *e, int d, ARec *r) { (void)e; if (e ? parse(e, 128, r) : (u32)am_rec(off, r)) { char p[80]; fmt(p, sizeof p, "%s/%s", g_ad[e ? d : r->dir].dir, r->name); out("%-34s %5s  %s\n", p, r->size, r->desc); } }
static int ls_cb(void *u, u32 off, int d, const u8 *e) { ARec r; Ls *l = u; l->n++; show(off, e, d, &r); return !broke(); }
int c_aminet(char **w, int n)
{
    char q[80]; int i; u32 l = 0; Ls s; ARec r;
    if (n == 1 && !cicmp(w[0], "get")) return am_update(1) ? 0 : 10;
    if (!am_open()) { out("Aminet's list has not been fetched yet (2 MB to download, 5 MB on disk). Run: " CMD " aminet get\n"); return 5; }
    if (!n) { out("Aminet: %u files in %u drawers.\n\n  " CMD " aminet <words>           search\n  " CMD " aminet new               what arrived in the last month\n  " CMD " info aminet:<path>       read its readme\n  " CMD " install aminet:<path>    install it\n  " CMD " aminet get               fetch the list again\n", g_amcount, (u32)g_nad); am_release(); return 0; }
    s.n = 0;
    if (n == 1 && !cicmp(w[0], "new")) for (i = 0; i < (int)g_nrecent && !broke(); i++) { show(g_recent[i], 0, 0, &r); s.n++; }
    else {
        for (q[0] = 0, i = 0; i < n; i++) { int k = fmt(q + l, sizeof q - l, "%s%s", l ? " " : "", w[i]); if (k < 0) break; l += (u32)k; }
        am_scan(32, g_ad[g_nad - 1].end, q); while (am_step(65536, ls_cb, &s)) ;
    }
    am_release();
    if (broke()) { out("Stopped.\n"); return 5; }
    out("%s%u found. To install one: " CMD " install aminet:<path>\n", s.n ? "\n" : "", s.n);
    return s.n ? 0 : 5;
}
