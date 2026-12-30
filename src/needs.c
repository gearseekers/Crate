/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
/* needs.c - what a program needs and nobody wrote down. Files from GitHub and Aminet come without a list of the libraries they
 * use, but the names are in the programs themselves: that is how a program opens one. They are picked up while a package is
 * unpacked, and whatever is not on this Amiga is looked up in the lists the sources give of who has which library. */
#include "app.h"
#include "stubs.h"
#define MAXNAME 400
#define MAXPEND 300
typedef struct { char n[40]; } Nm;
typedef struct { char id[64], name[80], what[40], got[64]; u8 file, done, said; } Pend;      /* file: a program that is not one of ours. said: its source looks after a list of what it needs */
static const char *leaf(const char *p) { const char *a = strrchr(p, '/'), *b = strrchr(p, ':'); return a && a > b ? a + 1 : b ? b + 1 : p; }
static Nm *g_nm; static int g_nn; static Pend *g_pd; static int g_np; static char *g_map[MAXREPO]; static int g_mapped;

/* ---- finding the names ---- */
static int part(const char *s) { static const char *const E[] = {".library", ".mcc", ".device", 0}; int i; for (i = 0; E[i]; i++) if (ends_ci(s, E[i]) && strlen(s) > strlen(E[i]) + 1) return 1; return 0; }
static void name_add(char *s)
{
    int i; for (i = (int)strlen(s) - 9; i >= 0; i--) if (s[i] == 'N' && (s[i + 1] == 'u' || s[i + 1] == 'q')) { s += i + 2; break; }      /* "Nu" and "Nq" are how the end of a routine (rts, nop) reads, right before a string */
    if (strlen(s) > 38) return;
    if (!is_alpha((u8)s[0]) && !is_digit(s[0])) return;
    if (!part(s) || g_nn == MAXNAME) return;
    for (i = 0; i < g_nn; i++) if (!cicmp(g_nm[i].n, s)) return;
    if (!g_nm) xkeep(g_nm = xalloc(MAXNAME * sizeof *g_nm));      /* xkeep: these outlive a command that is stopped */
    scpy(g_nm[g_nn++].n, 40, s);
}
static int g_oursok;
void look_clear(void) { g_nn = 0; g_oursok = 0; }
void look_feed(Look *w, const u8 *p, u32 n)
{
    static const u8 H[4] = {0, 0, 3, 0xf3}; static u8 ok[256]; const u8 *e = p + n; int l = w->l;
    if (!ok['a']) { int i; for (i = 'a'; i <= 'z'; i++) ok[i] = ok[i - 32] = 1; for (i = '0'; i <= '9'; i++) ok[i] = 1; ok['.'] = ok['_'] = ok['-'] = 1; }
    while (w->n < 4 && p < e) { if (*p++ != H[w->n]) w->no = 1; w->n++; }      /* only programs, not texts that talk about libraries */
    if (w->no) return;
    for (; p < e; p++) {
        if (ok[*p]) { if (l == 79) { memmove(w->t, w->t + 40, 39); l = 39; } w->t[l++] = (char)*p; continue; }
        if (l > 5) { w->t[l] = 0; if (strchr(w->t, '.')) name_add(w->t); }
        l = 0;
    }
    w->l = l;
}
static void look_file(const char *path)
{
    File *f = f_open(path, 'r'); u8 *b; i32 n; Look w; if (!f) return;
    memset(&w, 0, sizeof w); b = xalloc(16384);
    while (!broke() && (n = f_read(f, b, 16384)) > 0) { look_feed(&w, b, (u32)n); if (w.no) break; }
    xfree(b); f_close(f);
}

/* ---- is it here? ---- */
static Nm *g_ours; static u32 g_nours;      /* every library in a drawer of a package's own, read from the records once and not for each name */
static int ours_cb(void *u, Rcpt *r)
{
    u32 i, l = strlen(r->into); (void)u;
    for (i = 0; i < r->nf; i++) {
        const char *s = leaf(r->f[i].path), *q = r->f[i].path; int deep = 0; if (!part(s) || ends_ci(s, ".mcc")) continue;      /* MUI looks for classes in its own drawer only */
        if (l && !cincmp(q, r->into, l)) q += l; else if ((q = strchr(q, ':')) && strchr(q, '/')) q = strchr(q, '/'); else continue;
        for (q++; (q = strchr(q, '/')); q++) deep++;
        if (deep > 2 || (deep == 2 && (s - r->f[i].path < 6 || cincmp(s - 5, "libs/", 5)))) continue;      /* next to the program, or in a Libs drawer there: anywhere else it is only stored */
        if (!(g_nours & 63)) xkeep(g_ours = xrealloc(g_ours, (g_nours + 64) * sizeof *g_ours));
        scpy(g_ours[g_nours++].n, 40, s);
    }
    return 1;
}
static int ours(const char *w) { u32 i; if (!g_oursok) { g_nours = 0; xfree(g_ours); g_ours = 0; rc_each(ours_cb, 0); g_oursok = 1; } for (i = 0; i < g_nours; i++) if (!cicmp(g_ours[i].n, w)) return 1; return 0; }
static int here(const char *w)
{
    static const char *const D[] = {"LIBS:", "LIBS:mui/", "MUI:Libs/mui/", "SYS:Programs/MUI/Libs/mui/", "SYS:Libs/", 0}; char p[PATHN]; int i, dev = ends_ci(w, ".device"); long l, d; char *x;
    if (dev) { if (fmt(p, PATHN, "DEVS:%s", w) > 0 && fs_assign_ok("DEVS:") && fs_kind(p) == 1) return 1; }
    else for (i = 0; D[i]; i++) if (!(i == 3 && mui_elsewhere("")) && fs_assign_ok(D[i]) && fmt(p, PATHN, "%s%s", D[i], w) > 0 && fs_kind(p) == 1) return 1;
    if (FindResident(w)) return 1;                        /* in the Kickstart */
    Forbid(); l = *(long *)(SysBase + (dev ? 350 : 378)); d = 0;                /* or already in memory: a TCP/IP stack makes its library itself */
    for (; l && *(long *)l; l = *(long *)l) if ((x = *(char **)(l + 10)) && !cicmp(x, w)) { d = 1; break; }
    Permit(); if (d) return 1;
    return ours(w);                                       /* or in a drawer of its own, where its program looks */
}

/* ---- who has it? A source's list says: name, and a package, or aminet:<path>. | = or else. ? = it can do without. - = never mind ---- */
void needs_save(int r, const char *json, u32 len)         /* len 0: this source has no such list */
{
    char p[PATHN], k[48], v[200], b[260]; J j; File *f; home(p, "repos/%s.lib", g_repo[r].id); if (fs_kind(p) == 1) fs_delete(p);
    g_mapped = 0; if (!len || !(f = f_open(p, 'w'))) return;
    j_init(&j, json, len); if (j_obj(&j)) while (j_key(&j, k, sizeof k)) { if (j_type(&j) != '"' || !j_str(&j, v, sizeof v)) { if (j.bad) break; continue; } if (!strchr(k, ' ') && !strchr(v, '\n') && fmt(b, sizeof b, "%s %s\n", k, v) > 0) f_write(f, b, strlen(b)); }
    f_close(f);
}
static int mapped(const char *w, char *v, u32 n)
{
    int r; char p[PATHN]; u32 wl = strlen(w);
    if (!g_mapped) { g_mapped = 1; for (r = 0; r < MAXREPO; r++) { xfree(g_map[r]); g_map[r] = r < g_nrepo ? fs_load(home(p, "repos/%s.lib", g_repo[r].id), 0, 256u << 10) : 0; xkeep(g_map[r]); } }
    for (r = 0; r < g_nrepo; r++) { const char *l = g_map[r], *e; for (; l && *l; l = e + 1) { if (!(e = strchr(l, '\n'))) break; if (l[wl] == ' ' && !cincmp(l, w, wl)) { u32 x = (u32)(e - l) - wl - 1; if (x >= n) break; memcpy(v, l + wl + 1, x); v[x] = 0; return 1; } } }
    return 0;
}
static Pkg *pick(char *v)                                 /* the first of them that is to be had for this Amiga */
{
    char *e; Pkg *p, *bad = 0; for (;; v = e + 1) {
        if ((e = strchr(v, '|'))) *e = 0;
        if (!cincmp(v, "aminet:", 7)) { p = am_open() && am_find(v + 7) ? am_pkg(v + 7) : 0; am_release(); } else p = find_pkg(v);
        if (p && !cannot_run(p)) { pkg_free(bad); return p; }
        if (bad) pkg_free(p); else bad = p;
        if (!e) return bad;
    }
}
Pkg *needs_pkg(const char *w, int *opt)                   /* opt: 1 = it can do without, 2 = never mind, -1 = nobody knows it */
{
    char v[200]; Pkg *p; *opt = 0;
    if (mapped(w, v, sizeof v)) { char *s = v; if (*s == '-') { *opt = 2; return 0; } if (*s == '?') { *opt = 1; s++; } return *s ? pick(s) : 0; }
    if ((p = find_provider(w))) return p;
    *opt = -1; return 0;
}

/* ---- putting it together ---- */
/* A library that came along with one program may serve another as well: then both need it. One pass over what is installed. */
typedef struct { Rcpt *r; int n; } Link;
static int link_cb(void *u, Rcpt *o)
{
    Link *k = u; u32 i, j; int x; if (!o->autoinst || !strcmp(o->id, k->r->id)) return 1;
    for (j = 0; j < k->r->nd; j++) if (!strcmp(k->r->dep[j], o->id)) return 1;
    for (j = 0; j < k->r->nu; j++) if (!strcmp(k->r->use[j], o->id)) return 1;
    for (i = 0; i < o->nf; i++) {
        const char *s = leaf(o->f[i].path); if (!part(s)) continue;
        for (x = 0; x < g_nn; x++) if (!cicmp(g_nm[x].n, s)) { rc_str(&k->r->use, &k->r->nu, o->id); k->n++; return 1; }
    }
    return 1;
}
static void link_up(const char *id) { Link k; k.n = 0; if (!g_nn || !(k.r = rc_load(id))) return; rc_each(link_cb, &k); if (k.n) rc_replace(k.r); rc_free(k.r); }

void needs_note(const char *id, const char *name, int file)      /* what was picked up belongs to this one */
{
    int i, k, said = 0; char v[200]; Rcpt *r; g_oursok = 0;
    for (i = 0; i < g_nn; i++) { char *n = g_nm[i].n; if (part(n + 1) && !here(n) && !mapped(n, v, sizeof v) && mapped(n + 1, v, sizeof v)) memmove(n, n + 1, strlen(n)); }      /* one letter of the program's own got stuck to it */
    if (!file) link_up(id);
    if (!file && (r = rc_load(id))) { u32 f; int x = repo_index(r->repo); said = !r->apath[0] && x >= 0 && g_repo[x].key[0]; for (f = 0; f < r->nf && said; f++) if (part(leaf(r->f[f].path))) said = 0; rc_free(r); }      /* a library is another matter: nobody lists what those need */
    for (i = 0; i < g_nn && g_np < MAXPEND; i++) {
        Pend *p; for (k = 0; k < g_np; k++) if (!strcmp(g_pd[k].id, id) && !cicmp(g_pd[k].what, g_nm[i].n)) break;
        if (k < g_np || (mapped(g_nm[i].n, v, sizeof v) && v[0] == '-') || here(g_nm[i].n)) continue;
        if (!g_pd) xkeep(g_pd = xalloc(MAXPEND * sizeof *g_pd));
        p = &g_pd[g_np++]; memset(p, 0, sizeof *p); scpy(p->id, 64, id); scpy(p->name, 80, name); scpy(p->what, 40, g_nm[i].n); p->file = (u8)file; p->said = (u8)said;
    }
    g_nn = 0;
}
static int look_one(const char *id)
{
    Rcpt *r = rc_load(id); u32 i; char t[100]; if (!r) return 0;
    look_clear();
    for (i = 0; i < r->nf && !broke(); i++) {
        if (g_ui && r->nf > 40 && i % 20 == 0) { fmt(t, sizeof t, T("\1Looking through %s"), r->name[0] ? r->name : r->id); ui_progress(t, i * 100 / r->nf); }
        if (!ends_ci(r->f[i].path, ".info")) look_file(r->f[i].path);
    }
    if (g_ui) ui_progress(0, 0);
    needs_note(r->id, r->name[0] ? r->name : r->id, 0); rc_free(r); return 1;
}
int needs_look(const char *id)                            /* one that is installed already, and what came along with it; or a program of the user's own. 0 = no such thing */
{
    char (*q)[64]; int n = 1, i, k; u32 j; Rcpt *r = rc_load(id);
    if (!r) { if (fs_kind(id) != 1) return 0; look_clear(); look_file(id); needs_note(id, leaf(id), 1); return 1; }
    rc_free(r); q = xalloc(40 * 64); scpy(q[0], 64, id);
    for (i = 0; i < n && !broke(); i++) {
        look_one(q[i]); if (!(r = rc_load(q[i]))) continue;
        for (j = 0; j < r->nd + r->nu; j++) { const char *d = j < r->nd ? r->dep[j] : r->use[j - r->nd]; for (k = 0; k < n && strcmp(q[k], d); k++) ; if (k == n && n < 40 && strcmp(d, "amissl")) scpy(q[n++], 64, d); }
        rc_free(r);
    }
    xfree(q); return 1;
}
#ifdef FAULTS
int needs_here(const char *w) { return here(w); }
int needs_dump(File *f) { int i; for (i = 0; i < g_nn; i++) { f_write(f, " ", 1); f_write(f, g_nm[i].n, strlen(g_nm[i].n)); } g_nn = 0; return 0; }
#endif
int needs_count(void) { return g_np; }
void needs_drop(void) { g_np = 0; }
/* Says what is missing, and has add() put the packages on the list. 0 = there is nothing to install */
int needs_list(int (*add)(void *, Pkg *, const char *), void *u, int all)
{
    g_oursok = 0;
    int i, k, n = 0, x, said; char t[200]; Pkg *p;
    for (i = 0; i < g_np; i++) {
        Pend *a = &g_pd[i]; for (k = 0; k < i; k++) if (!strcmp(g_pd[k].id, a->id)) break;
        if (k < i) continue;                              /* one program after another */
        t[0] = 0; said = 0;
        for (k = i; k < g_np; k++) {
            Pend *b = &g_pd[k]; if (strcmp(b->id, a->id) || b->done || here(b->what)) continue;
            p = needs_pkg(b->what, &x); b->done = 1; if (!x && b->said && (!ends_ci(b->what, ".mcc") || !here("muimaster.library"))) x = 1;      /* its source would have said so */
            if (x == 1 && (!all || i)) { pkg_free(p); continue; }
            if (x == 2) continue;
            if (x < 0) { u32 l = strlen(t); if ((ends_ci(b->what, ".mcc") || (all && !i)) && strlen(b->what) < 28) fmt(t + l, sizeof t - l, "%s%s", l ? ", " : "", b->what); continue; }
            if (!said++) out("\n%s uses these, and they are not on this Amiga:\n", a->name);
            if (x == 1) { out("  %-22s %s, but it can do without\n", b->what, p ? p->name : ""); pkg_free(p); continue; }
            if (!p) { out("  %-22s none of your sources have it\n", b->what); continue; }
            out("  %-22s from %s\n", b->what, p->name); scpy(b->got, 64, p->id); { Rcpt *h = rc_load(p->id); int same = h && !strcmp(h->version, p->version); rc_free(h); if (same) { out("  %-22s (installed, but without that file)\n", ""); b->got[0] = 0; pkg_free(p); continue; } }
            if (add(u, p, a->name)) n++; else b->got[0] = 0;
        }
        if (t[0]) { out("\n%s mentions %s, which no source has. If it does not start, that may be why.\n", a->name, t); if (!g_ui) out("To look on Aminet: " CMD " aminet <name>\n"); }
    }
    return n;
}
void needs_done(void)                                     /* what was installed is now known to be needed, so it is no leftover */
{
    int i; u32 j; g_oursok = 0;
    for (i = 0; i < g_np; i++) {
        Pend *a = &g_pd[i]; Rcpt *r, *g; if (!a->got[0]) continue;
        g = rc_load(a->got); if (!g) continue;
        if (!here(a->what)) out("%s is installed, but %s is still not where programs look for it. Its own documentation may say more.\n", g->name[0] ? g->name : g->id, a->what);
        rc_free(g); if (a->file) { a->got[0] = 0; continue; }
        if (!(r = rc_load(a->id))) continue;
        for (j = 0; j < r->nu && strcmp(r->use[j], a->got); j++) ;
        if (j == r->nu) { rc_str(&r->use, &r->nu, a->got); rc_replace(r); }
        rc_free(r); a->got[0] = 0;
    }
}
