/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
/* extra.c - what is new in a package, telling about updates when the Amiga starts, and taking a setup to another Amiga
 * (the other half of that, putting it back, is c_restore() in main.c, next to installing). */
#include "app.h"
#include "stubs.h"

/* ---- what is new ---- */
void show_notes(const Pkg *p, int max, const char *in)     /* at most max lines; 0 = all of it */
{
    const char *s = p->notes; int n = 0; if (!s) return;
    while (*s && !broke()) {
        u32 l = 0, k; char w[90]; while (s[l] && s[l] != '\n') l++;
        k = l > 72 ? 72 : l; if (l > 72) { while (k && s[k] != ' ') k--; if (!k) k = 72; }
        if (max && n == max - 1 && s[k] && (s[k + 1] || l > 72)) { out(g_ui ? "%s... (What's new shows the rest)\n" : "%s... (" CMD " news %s shows the rest)\n", in, p->id); return; }
        memcpy(w, s, k); w[k] = 0; out("%s%s\n", in, w[0] || !g_ui ? w : " "); n++;
        s += k; while (l > 72 && *s == ' ') s++;
        if (l <= 72 && *s) s++;
    }
}
int c_news(const char *id)
{
    Rcpt *r = rc_load(id); int x = r ? repo_index(r->repo) : -1; Pkg *p = r && x >= 0 ? cat_find(x, id) : r && r->apath[0] ? 0 : find_pkg(id);
    if (r && r->apath[0]) { out("This one is from Aminet. What is new is in its readme, if its author wrote it down%s%s.\n", T(g_ui ? "" : ": " CMD " info aminet:"), g_ui ? "" : r->apath); rc_free(r); return 5; }
    if (!p) { out("There is no package called %s.\n", id); rc_free(r); return 5; }
    out(r && strcmp(r->version, p->version) ? "%s %s (you have %s)\n\n" : "%s %s\n\n", p->name, ver_unknown(p->version) ? "" : p->version, r ? r->version : "");
    if (p->notes && p->notes[0]) show_notes(p, 0, ""); else out("Its source does not say what is new in this version.\n");
    pkg_free(p); rc_free(r); return 0;
}

/* ---- what has a newer version ---- */
typedef struct { int (*cb)(void *, Rcpt *, const Pkg *); void *u; } Ue;
static int ue_cb(void *u, Rcpt *r)
{
    Ue *e = u; int x, go = 1; Pkg *p; if (r->held) return 1;
    if (r->apath[0]) return am_newer(r) ? e->cb(e->u, r, 0) : 1;
    x = repo_index(r->repo); if (!(p = x >= 0 ? cat_find(x, r->id) : 0)) return 1;
    if (!ver_unknown(p->version) && !ver_unknown(r->version) && ver_cmp(p->sortver[0] ? p->sortver : p->version, r->sortver[0] ? r->sortver : r->version) > 0 && !cannot_run(p)) go = e->cb(e->u, r, p);
    pkg_free(p); return go;
}
int upd_each(int (*cb)(void *, Rcpt *, const Pkg *), void *u) { Ue e; e.cb = cb; e.u = u; return rc_each(ue_cb, &e); }

/* ---- a message when the Amiga starts ---- */
#define BLOCK ";BEGIN " APP " notify\n"
int notify_on(void) { char *t = fs_kind("S:User-Startup") == 1 ? fs_load("S:User-Startup", 0, 1u << 20) : 0; int on = t && strstr(t, BLOCK); xfree(t); return on; }
int c_notify(const char *w)
{
    char s[PATHN + 60], p[PATHN], c[PATHN]; int on = notify_on(), want = w ? !cicmp(w, "ON") : on;
    if (w && !want && cicmp(w, "OFF")) { out("Say ON or OFF.\n"); return 5; }
    if (w && (want || on)) {
        home(p, "crate"); if (!fs_canon(p, c, PATHN)) scpy(c, PATHN, p);
        fmt(s, sizeof s, "Run >NIL: <NIL: \"%s\" check STARTUP\n", c);
        if (!startup_set("notify", want ? s : 0)) { out("S:User-Startup could not be changed.\n"); return 10; }
        home(p, "checked"); if (fs_kind(p)) fs_delete(p);
    }
    out(want ? "When the Amiga starts, at most once a day, " APP " looks for newer versions of what you installed. It only shows a message when there are any.\n" : APP " does not look for newer versions by itself.\n");
    return 0;
}
typedef struct { char *t; u32 l, hash; int n; } Tell;
static int tell_cb(void *u, Rcpt *r, const Pkg *p)
{
    Tell *t = u; const char *n = p ? p->name : r->name[0] ? r->name : r->id, *v = p ? p->version : "", *c; char b[140]; int k;
    for (c = r->id; *c; c++) t->hash = t->hash * 33 + (u8)*c;
    if (p) for (c = v; *c; c++) t->hash = t->hash * 33 + (u8)*c; else t->hash = t->hash * 33 + g_amday;
    if (t->n++ < 8) { k = fmt(b, sizeof b, "  %s %s\n", n, v); if (k > 0) { memcpy(t->t + t->l, b, (u32)k + 1); t->l += (u32)k; } }
    return 1;
}
static void tell(Tell *t) { memset(t, 0, sizeof *t); t->t = xalloc(1300); t->hash = 5381; upd_each(tell_cb, t); if (t->n > 8) fmt(t->t + t->l, 40, T("  and %d more\n"), t->n - 8); }
int c_check(int startup)                                  /* from a Shell: look, and say */
{
    Tell t; int rc; (void)startup; rc = c_update(); if (broke()) return 5;
    tell(&t); if (!t.n) out(rc ? "" : "\nEverything is up to date.\n"); else out("\nNewer versions: %d\n%s", t.n, t.t);
    xfree(t.t); return rc;
}
static int cmd1(const char *a, const char *b) { char x[12], y[12], *v[3]; scpy(x, 12, a); v[0] = x; v[1] = 0; if (b) { scpy(y, 12, b); v[1] = y; v[2] = 0; } return command(b ? 2 : 1, v); }
static int am_cb(void *u, Rcpt *r) { if (r->apath[0]) *(int *)u = 1; return 1; }
int startup_check(void)                                   /* 1 = the user wants to see them */
{
    char p[PATHN], b[60], *s; u32 day = now_day(), was = 0, hash = 0, told = 0; int i, rc = 10, am = 0, yes = 0; Tell t; struct { u32 size, flags; const char *title, *text, *gad; } es; char *m, *q; const char *c;
    if ((s = fs_load(home(p, "checked"), 0, 59))) { char *x = s; was = to_u32(x); if ((x = strchr(x, ' '))) { hash = to_u32(++x); if ((x = strchr(x, ' '))) told = to_u32(x + 1); } xfree(s); }
    if (was == day) return 0;
    SetTaskPri(FindTask(0), -1);                          /* whatever else is starting goes first */
    for (i = 0; i < 60 && !net_there() && !broke(); i++) Delay(250);
    if (!net_there()) return 0;
    for (i = 0; i < 3 && rc && !broke(); i++) { if (i) Delay(1500); rc = cmd1("update", 0); }      /* the stack may be there before the line is */
    if (broke()) return 0;
    rc_each(am_cb, &am); if (am && am_open()) { u32 d = g_amday; am_release(); if (day > d + 6) cmd1("aminet", "get"); }
    tell(&t);
    if (t.n && (t.hash != hash || day > told + 6)) {      /* the same news is not told every day */
        IntuitionBase = OpenLibrary("intuition.library", 37);
        if (IntuitionBase) {
            m = xalloc(2 * strlen(t.t) + 80); q = m + fmt(m, 80, T(t.n == 1 ? "There is a newer version for you:\n\n" : "There are %d newer versions for you:\n\n"), t.n);
            for (c = t.t; *c; c++) { if (*c == '%') *q++ = '%'; *q++ = *c; }
            while (q > m && q[-1] == '\n') q--;
            *q = 0; es.size = 20; es.flags = 0; es.title = APP; es.text = m; es.gad = T("Show me|Not now");
            SetTaskPri(FindTask(0), 0); yes = EasyRequestArgs(0, &es, 0, 0) == 1; told = day; hash = t.hash; xfree(m);
            CloseLibrary(IntuitionBase); IntuitionBase = 0;
        }
    }
    xfree(t.t); if (!rc) { i = fmt(b, sizeof b, "%u %u %u\n", day, hash, told); fs_save(home(p, "checked"), b, (u32)i); }
    return yes;
}

/* ---- taking a setup along ---- */
typedef struct { File *f; int ok, n, by; char sys[PATHN], prog[PATHN], down[PATHN]; } Sv;
static void sv_line(Sv *s, const char *l) { s->ok &= f_write(s->f, l, strlen(l)); }
static void place_of(Sv *s, const char *d, char *o)       /* the usual drawer: nothing. On the system disk: SYS:, as that has another name elsewhere */
{
    u32 l = strlen(s->sys); o[0] = 0; if (!d[0] || !cicmp(d, s->prog) || !cicmp(d, s->down)) return;
    if (l && !cincmp(d, s->sys, l)) fmt(o, PATHN, "SYS:%s", d + l); else scpy(o, PATHN, d);
}
static int sv_cb(void *u, Rcpt *r)
{
    Sv *s = u; char b[900], d[PATHN]; if (!strcmp(r->id, SELF) || r->autoinst) return 1;
    place_of(s, r->adopted ? "" : r->into, d);
    if (r->apath[0]) fmt(b, sizeof b, "A %s|%d|%s\n", r->apath, r->held, d); else fmt(b, sizeof b, "P %s|%s|%d|%s|%s %s\n", r->repo, r->id, r->held, d, r->name[0] ? r->name : r->id, ver_unknown(r->version) ? "" : r->version);
    sv_line(s, b); s->n++; return 1;
}
static int byhand_cb(void *u, const Found *f) { (void)f; ++*(int *)u; return 1; }
int c_save(const char *to)
{
    Sv s; char b[500], p[PATHN]; int i, hand = 0; memset(&s, 0, sizeof s);
    if (fs_kind(to) == 2 || !fs_assign_ok(to)) { out("Give the name of a file to save it in.\n"); return 5; }
    if (fs_kind(to) == 1 && !o_yes) { out("There is a file called %s already.\n", to); if (!ask("Replace it?")) { out("Nothing was saved.\n"); return 5; } }
    if (!fs_canon("SYS:", s.sys, PATHN)) s.sys[0] = 0;
    if (!fs_canon(g_programs, s.prog, PATHN)) scpy(s.prog, PATHN, g_programs);
    if (!fs_canon(g_downloads, s.down, PATHN)) scpy(s.down, PATHN, g_downloads);
    if (!(s.f = f_open(to, 'w'))) { out("%s cannot be written.\n", to); return 10; }
    s.ok = 1; sv_line(&s, "CRATE SETUP 1\n; To bring this back, on this Amiga or another: Restore a setup, in the Crate menu, or: crate restore <this file>\n; S = a package source, P = a package, A = a file from Aminet\n");
    if (fs_kind(home(p, "drawer.txt")) == 1) { char h[PATHN], keep[PATHN]; scpy(keep, PATHN, s.prog); s.prog[0] = 0; place_of(&s, keep, h); scpy(s.prog, PATHN, keep); if (h[0]) { fmt(b, sizeof b, "D %s\n", h); sv_line(&s, b); } }
    for (i = 0; i < g_nrepo; i++) { fmt(b, sizeof b, "S %s|%s|%s\n", g_repo[i].id, g_repo[i].url, g_repo[i].key); sv_line(&s, b); }
    rc_each(sv_cb, &s);
    if (!f_close(s.f) || !s.ok) { out("It could not be saved. Is the disk full?\n"); fs_delete(to); return 10; }
    found_each(byhand_cb, &hand);
    out("Your setup is saved in %s. Packages: %d, sources: %d.\n", to, s.n, g_nrepo);
    if (hand) out("Programs you installed yourself are not in it: %d. Look after one first, and it goes along too.\n", hand);
    out("It holds the list, not the programs or their settings. Those are fetched again when you restore it.\n");
    return 0;
}
