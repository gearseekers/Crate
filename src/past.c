/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
/* past.c - what was here before: undo, going back a version, repair. And opening what is installed.
 *
 * past/<package>.now describes the version that is installed, past/<package>.old the one before it, each with the name of
 * the archive it came from if there was room to keep that. past/last lists what the last command did. Nothing here is
 * needed to keep the system whole: every change goes through do_install and do_remove, and a description that does not
 * match the record of what is installed is simply not used. */
#include "app.h"
u32 now_stamp(void);
int o_yes, o_dry, o_all;
static void key_r(const Rcpt *r, char *o) { fmt(o, 100, "%s|%s|%u", r->version, r->asize, r->aday); }
static void key_p(const Pkg *p, char *o) { fmt(o, 100, "%s|%s|%u", p->version, p->asize, p->aday); }
static char *file(char *o, const char *id, const char *which) { char n[32]; db_name(id, n); home(o, "past/%s.%s", n, which); return o; }

/* ---- one description ---- */
static int line_to(char **t, char k, char *o, u32 n)      /* "k text": 1 = it was this line */
{
    char *e = strchr(*t, '\n'); if ((*t)[0] != k || (*t)[1] != ' ' || !e) return 0;
    *e = 0; scpy(o, n, *t + 2); *t = e + 1; return 1;
}
static Pkg *load(const char *id, const char *which, char *arc, int *autoinst)
{
    char q[PATHN], *t = fs_load(file(q, id, which), 0, 1u << 20), *l, had[64], repo[32], into[PATHN], a[12], raw[4]; Pkg *p = 0; int r;
    arc[0] = 0; if (!t) return 0;
    l = t; if (strncmp(l, "CRATEP1\n", 8)) { xfree(t); return 0; }
    l += 8;
    if (line_to(&l, 'I', had, 64) && !strcmp(had, id) && line_to(&l, 'R', repo, 32) && line_to(&l, 'H', into, PATHN) && line_to(&l, 'A', a, 12) && line_to(&l, 'Z', arc, 32)) {
        char ad[2 * PATHN]; ad[0] = 1; ad[1] = 0; if (!line_to(&l, 'J', ad, sizeof ad)) ad[0] = 1;
        if (*l == '{' && (r = repo_index(repo)) >= 0) { p = pkg_parse(l, strlen(l)); if (strcmp(p->id, id) || p->bad[0]) { pkg_free(p); p = 0; } else p->repo = r; }
        else if (*l == 'U') {
            p = xalloc(sizeof *p); p->aminet = 1; p->repo = -1; scpy(p->id, 64, id);
            if (!line_to(&l, 'U', p->apath, 64) || !line_to(&l, 'K', p->asize, 10) || !line_to(&l, 'T', a + 4, 8) || !line_to(&l, 'V', p->version, 48) || !line_to(&l, 'N', p->name, 80) || !line_to(&l, 'C', p->desc, 120) || !line_to(&l, 'W', raw, 4)) { pkg_free(p); p = 0; }
            else { p->aday = to_u32(a + 4); p->raw = raw[0] == '1'; p->data = raw[1] == '1'; }
        }
        if (p) { scpy(p->into, PATHN, into); *autoinst = a[0] == '1'; p->inst = a[1] == '1' ? 1 : 2; if (ad[0] != 1) { char *b = strchr(ad, '|'); p->adopted = 1; if (b) { *b = 0; scpy(p->root, PATHN, ad); scpy(p->loose, PATHN, b + 1); if ((b = strchr(p->loose, '|'))) { *b = 0; scpy(p->as, 128, b + 1); } } } }
    }
    xfree(t);
    return p;
}
static void save(const Pkg *p, int autoinst, const char *arc)            /* the record of it has been written already */
{
    char q[PATHN], *b; File *f = f_open(file(q, p->id, "now"), 'w'); int n, ok = 1;
    if (!f) return;
    b = xalloc(1200);
    n = fmt(b, 1200, "CRATEP1\nI %s\nR %s\nH %s\nA %d%d\nZ %s\n", p->id, src_name(p), p->into, autoinst, p->inst == 1, arc); ok &= n > 0 && f_write(f, b, (u32)n);
    { Rcpt *r = rc_load(p->id); if (r && r->adopted) { n = fmt(b, 1200, "J %s|%s|%s\n", r->root, r->loose, r->as); ok &= n > 0 && f_write(f, b, (u32)n); } rc_free(r); }
    if (p->aminet) { char d[120]; scpy(d, sizeof d, p->desc); n = fmt(b, 1200, "U %s\nK %s\nT %u\nV %s\nN %s\nC %s\nW %d%d\n", p->apath, p->asize, p->aday, p->version, p->name, d, p->raw, p->data); ok &= n > 0 && f_write(f, b, (u32)n); }
    else ok &= f_write(f, p->json, strlen(p->json));
    ok &= f_close(f); xfree(b);
    if (!ok) fs_delete(q);                                 /* half a description is worse than none */
}
static void arc_of(const char *id, const char *which, char *arc)
{
    char q[PATHN], *t = fs_load(file(q, id, which), 0, 1u << 20), *s; arc[0] = 0;
    if (t && (s = strstr(t, "\nZ "))) { char *e = strchr(s + 3, '\n'); if (e) { *e = 0; scpy(arc, 32, s + 3); } }
    xfree(t);
}
static void drop(const char *id, const char *which)
{
    char q[PATHN], arc[32]; arc_of(id, which, arc);
    if (arc[0] && fs_kind(home(q, "past/%s", arc)) == 1) fs_delete(q);
    if (fs_kind(file(q, id, which)) == 1) fs_delete(q);
}
static void swap(const char *id)                          /* the version before is back in, so the two change places */
{
    char n[PATHN], o[PATHN], t[PATHN]; file(n, id, "now"); file(o, id, "old"); home(t, "past/swap");
    if (fs_kind(t)) fs_delete(t);
    if (fs_rename(n, t)) { fs_rename(o, n); fs_rename(t, o); }
}
int past_has(const Rcpt *r)                               /* is there a version to go back to? */
{
    char q[PATHN]; return fs_kind(file(q, r->id, "old")) == 1;
}

/* ---- called as things happen ---- */
void past_start(void) { char p[PATHN]; if (fs_kind(home(p, "past/doing"))) fs_delete(p); }
void past_more(void) { char p[PATHN], q[PATHN]; if (fs_kind(home(p, "past/last")) == 1 && !fs_kind(home(q, "past/doing"))) fs_rename(p, q); }      /* what comes next is part of the same change */
static void note(char op, const char *id, const char *key, const char *was)
{
    char p[PATHN], b[400]; File *f = f_open(home(p, "past/doing"), 'a'); int n; if (!f) return;
    n = fmt(b, sizeof b, "%c\t%s\t%s\t%s\n", op, id, key, was); if (n > 0) f_write(f, b, (u32)n);
    f_close(f);
}
typedef struct { char (*n)[32]; u32 c; } Ls;
static int ls_cb(void *u, const char *n, int k) { Ls *l = u; if (k == 1 && strlen(n) < 32) { if (!(l->c & 31)) l->n = xrealloc(l->n, (l->c + 32) * 32); scpy(l->n[l->c++], 32, n); } return 1; }
void past_end(void)                                       /* the command is over: what it did is now the last change, and what nobody can want back goes */
{
    char p[PATHN], q[PATHN], *last; Ls l = {0, 0}; u32 i;
    if (fs_kind(home(p, "past/doing")) != 1) return;
    home(q, "past/last"); if (fs_kind(q)) fs_delete(q);
    if (!fs_rename(p, q)) return;
    last = fs_load(q, 0, 65536); fs_list(home(p, "past"), ls_cb, &l);
    for (i = 0; i < l.c; i++) {
        char *t, *s, *e, id[64], tab[70]; Rcpt *r; if (!ends_ci(l.n[i], ".now") && !ends_ci(l.n[i], ".old")) continue;
        t = fs_load(home(p, "past/%s", l.n[i]), 0, 1u << 20); if (!t || !(s = strstr(t, "\nI ")) || !(e = strchr(s + 3, '\n'))) { xfree(t); continue; }
        *e = 0; scpy(id, 64, s + 3); xfree(t); fmt(tab, sizeof tab, "\t%s\t", id);
        if ((r = rc_load(id))) rc_free(r); else if (!last || !strstr(last, tab)) drop(id, strrchr(l.n[i], '.') + 1);
    }
    xfree(last); xfree(l.n);
}
static int g_adopting;
/* p is in. was = the record from before it, ar = its archive, which is kept if that takes no more than a twentieth of the free space */
void past_did(const Pkg *p, const Rcpt *was, const char *ar, int autoinst)
{
    char k0[100], k1[100], a[32], q[PATHN], arc[32]; Pkg *o; int x; File *f; u32 kb = 0xffffffffu, s = now_stamp(), fr;
    key_p(p, k1); k0[0] = arc[0] = 0;
    if (was) {
        key_r(was, k0);
        if (!strcmp(k0, k1)) drop(p->id, "now");           /* the same one again: the version before it stays what it was */
        else {
            char h[100]; h[0] = 0; if ((o = load(p->id, "now", a, &x))) { key_p(o, h); pkg_free(o); }
            drop(p->id, "old");
            if (!strcmp(h, k0)) { char n[PATHN]; fs_rename(file(n, p->id, "now"), file(q, p->id, "old")); } else drop(p->id, "now");
        }
    } else { drop(p->id, "old"); drop(p->id, "now"); }
    if ((f = f_open(ar, 'r'))) { kb = (f_size(f) + 1023) >> 10; f_close(f); }
    fr = fs_free_kb(home(q, "past"));
    if (kb != 0xffffffffu && fr != 0xffffffffu && kb <= fr / 20) { do fmt(arc, sizeof arc, "%u.arc", s++); while (fs_kind(home(q, "past/%s", arc))); if (!fs_rename(ar, q)) arc[0] = 0; }
    save(p, autoinst, arc);
    note(g_adopting ? 'A' : was ? 'U' : 'I', p->id, k1, k0);
}
void past_adopted(const Pkg *p, const char *ar) { g_adopting = 1; past_did(p, 0, ar, 0); g_adopting = 0; }
void past_removed(const Rcpt *r) { char k[100]; key_r(r, k); note('R', r->id, k, r->repo); }

/* ---- putting a version back ---- */
typedef struct { Pkg *p; char arc[32]; int autoinst, from; } Back;      /* from: 0 the current description, 1 the one before, 2 the catalogue */
static int get(const char *id, const char *key, const char *repo, Back *b)
{
    char k[100]; int i; memset(b, 0, sizeof *b);
    for (i = 0; i < 2; i++) if ((b->p = load(id, i ? "old" : "now", b->arc, &b->autoinst))) {
        key_p(b->p, k); if (!strcmp(k, key)) { char q[PATHN]; b->from = i; if (b->arc[0] && fs_kind(home(q, "past/%s", b->arc)) != 1) b->arc[0] = 0; return 1; }
        pkg_free(b->p); b->p = 0;
    }
    if ((i = repo_index(repo)) >= 0 && (b->p = cat_find(i, id))) { key_p(b->p, k); if (!strcmp(k, key)) { b->from = 2; b->arc[0] = 0; return 1; } pkg_free(b->p); b->p = 0; }
    return 0;
}
static int can(const Back *b, const char *name)           /* says why not */
{
    char v[70]; const char *w = cannot_run(b->p);
    if (w) { out("%s cannot be put back: %s.\n", name, w); return 0; }
    if (b->p->aminet && !b->arc[0]) { out("%s cannot be put back: its file was not kept, and Aminet only has the newest one.\n", name); return 0; }
    if (b->p->into[0] && !fs_assign_ok(b->p->into)) { scpy(v, sizeof v, b->p->into); out("%s cannot be put back: it was in %s, and that disk is not there.\n", name, v); return 0; }
    return 1;
}
static int put(Back *b)
{
    char ar[PATHN], h[65]; int own = 0, ok; Rcpt *was = rc_load(b->p->id);
    if (b->p->into[0] == 0 && was) scpy(b->p->into, PATHN, was->into);
    if (b->arc[0]) { home(ar, "past/%s", b->arc); own = b->p->aminet || b->p->tls || (sha256_file(ar, h) && !strcmp(h, b->p->sha)); }
    if (!own && (b->p->aminet || !download(b->p, ar))) { rc_free(was); return 0; }
    if (b->from == 2 && !place(b->p, was, "")) { rc_free(was); return 0; }
    ok = do_install(b->p, ar, b->autoinst);
    if (ok) {
        char k0[100], k1[100]; k0[0] = 0; key_p(b->p, k1); if (was) key_r(was, k0);
        if (b->from == 2) past_did(b->p, was, ar, b->autoinst);
        else { if (b->from == 1) swap(b->p->id); note(was ? 'U' : 'I', b->p->id, k1, k0); }
    }
    if (!own && fs_kind(ar) == 1) fs_delete(ar);
    rc_free(was);
    return ok;
}
static int hold(const char *id, int on) { Rcpt *r = rc_load(id); int ok; if (!r) return 0; r->held = on; ok = rc_replace(r); rc_free(r); return ok; }
static const char *ver(const char *key, char *o) { char *b; scpy(o, 48, key); if ((b = strchr(o, '|'))) *b = 0; return ver_unknown(o) ? "" : o; }
static void say_put(const char *with, const char *name, const char *v) { if (!v[0] || ends_ci(name, v)) out("  Put back %s\n", name); else out(with, name, v); }
static int older(const char *a, const char *b) { char x[48], y[48]; ver(a, x); ver(b, y); return ver_unknown(x) || ver_unknown(y) || ver_cmp(x, y) < 0; }
static int agreed(void)
{
    if (o_dry) { out("Only showing; nothing was changed.\n"); return -1; }
    if (!o_yes && !ask("Go ahead?")) { out("Nothing was changed.\n"); return 0; }
    return 1;
}

int c_undo(void)
{
    char p[PATHN], *t = fs_load(home(p, "past/last"), 0, 65536), *l, *e; struct { char op, *id, *k, *w; Back b; } *a; int n = 0, i, rc = 0, kept = 0;
    if (!t || !*t) { xfree(t); out("There is nothing to undo.\n"); return 5; }
    a = xalloc(100 * sizeof *a);
    for (l = t; n < 100 && (e = strchr(l, '\n')); l = e + 1) {
        char *x, *y, *z; *e = 0; if (!(x = strchr(l, '\t')) || !(y = strchr(x + 1, '\t')) || !(z = strchr(y + 1, '\t'))) continue;
        *y = *z = 0; a[n].op = *l; a[n].id = x + 1; a[n].k = y + 1; a[n++].w = z + 1;
    }
    for (i = n; i-- && !rc;) {                              /* all of it must still be possible before any of it is done */
        char k[100], v[48]; Rcpt *r = rc_load(a[i].id); const char *id = a[i].id; k[0] = 0; if (r) key_r(r, k);
        if (a[i].op == 'R' ? r != 0 : !r || strcmp(k, a[i].k)) { out("%s has changed since, so this can no longer be undone.\n", id); rc = 5; }
        else if (a[i].op == 'A') out("  Stop looking after %s. It stays where it is, as it is\n", r->name[0] ? r->name : id);
        else if (a[i].op == 'I') { if (!strcmp(id, SELF)) { out(APP " cannot remove itself.\n"); rc = 5; } else out(r->adopted ? "  Put back the %s you had before " APP "\n" : "  Remove %s, which was not here before\n", r->name[0] ? r->name : id); }
        else if (a[i].op == 'U' && inst_can_back(id)) say_put(older(a[i].w, a[i].k) ? "  Go back to %s %s\n" : "  Return to %s %s\n", r->name[0] ? r->name : id, ver(a[i].w, v));
        else if (!get(id, a[i].op == 'R' ? a[i].k : a[i].w, a[i].op == 'R' ? a[i].w : r->repo, &a[i].b)) { out("%s cannot be put back: that version is not kept here, and its source no longer has it.\n", id); rc = 5; }
        else if (!can(&a[i].b, id)) rc = 5;
        else if (a[i].op == 'R') say_put("  Put back %s %s\n", a[i].b.p->name, ver(a[i].k, v));
        else say_put(older(a[i].w, a[i].k) ? "  Go back to %s %s\n" : "  Return to %s %s\n", a[i].b.p->name, ver(a[i].w, v));
        rc_free(r);
    }
    if (!n) { out("There is nothing to undo.\n"); rc = 5; }
    if (!rc && (i = agreed()) < 1) { if (!i) rc = 5; n = 0; }
    if (!rc && n) {
        past_start();
        for (i = n; i-- && !rc;) {
            if (a[i].op == 'A') { if (rc_forget(a[i].id)) { drop(a[i].id, "now"); kept = 1; } else rc = 10; }
            else if (a[i].op == 'I') { Rcpt *r = rc_load(a[i].id); if (do_remove(a[i].id)) past_removed(r); else rc = 10; rc_free(r); }
            else if (a[i].op == 'U' && !a[i].b.p) { if (inst_back(a[i].id)) { swap(a[i].id); kept = 1; } else rc = 10; }
            else if (!put(&a[i].b)) rc = 10;
            else if (a[i].op == 'U') { int o = older(a[i].w, a[i].k); hold(a[i].id, o); if (o) out("  It will stay at this version until you release it.\n"); }
        }
        past_end(); if (kept && !rc) { if (fs_kind(home(p, "past/last"))) fs_delete(p); out("Undone.\n"); } else out(rc ? "Not everything could be undone.\n" : "Undone. Undo again to change your mind.\n");
    }
    for (i = 0; i < 100; i++) pkg_free(a[i].b.p);
    xfree(a); xfree(t);
    return rc;
}
int c_forget(const char *id)
{
    Rcpt *r = rc_load(id); int x; u32 i, o = 0; if (!r) { out("%s is not installed.\n", id); return 5; }
    if (!strcmp(id, SELF)) { out(APP " cannot forget itself.\n"); rc_free(r); return 5; }
    for (i = 0; i < r->nb; i++) o += r->b[i].kind == 'O';
    out("  Stop looking after %s. Its files stay where they are.\n", r->name[0] ? r->name : id);
    if (o) out("  %u of its files replaced others. Copies of those stay in the backup drawer of " APP ", but " APP " will no longer put them back.\n", o);
    rc_free(r); if ((x = agreed()) < 1) return x ? 0 : 5;
    if (!rc_forget(id)) { out("That could not be saved.\n"); return 10; }
    drop(id, "now"); drop(id, "old"); out("%s is on its own now.\n", id); return 0;
}
int c_back(const char *id)
{
    Rcpt *r = rc_load(id); Back b; int x, rc = 10; char v[48]; memset(&b, 0, sizeof b);
    if (!r) { out("%s is not installed.\n", id); return 5; }
    if (inst_can_back(id)) {                               /* its installer did the upgrade: what it changed is undone */
        out("  Go back to the %s you had before its installer ran\n", r->name[0] ? r->name : id); rc_free(r); if ((x = agreed()) < 1) return x ? 0 : 5;
        past_start(); x = inst_back(id); if (x) { swap(id); hold(id, 1); out("  It will stay at this version until you release it.\n"); } return x ? 0 : 10;
    }
    b.p = load(id, "old", b.arc, &b.autoinst); b.from = 1;
    if (!b.p) { out("There is no earlier version of %s to go back to. " APP " keeps one when it upgrades something.\n", id); rc_free(r); return 5; }
    { char q[PATHN]; if (b.arc[0] && fs_kind(home(q, "past/%s", b.arc)) != 1) b.arc[0] = 0; }
    if (!can(&b, id)) { pkg_free(b.p); rc_free(r); return 5; }
    scpy(v, sizeof v, r->version); if (ver_unknown(v) || ver_unknown(b.p->version)) out("  Go back to the %s you had before\n", b.p->name); else out("  Change %s from %s to %s\n", b.p->name, v, b.p->version);
    if ((x = agreed()) < 1) rc = x ? 0 : 5;
    else { char k0[100], k1[100]; int o; key_r(r, k0); key_p(b.p, k1); o = older(k1, k0); past_start(); if (put(&b)) { rc = 0; hold(id, o); if (o) out("  It will stay at this version until you release it.\n"); } past_end(); }
    pkg_free(b.p); rc_free(r);
    return rc;
}
int c_hold(char **w, int n, int on)
{
    int i, rc = 0;
    for (i = 0; i < n; i++) {
        Rcpt *r = rc_load(w[i]); if (!r) { out("%s is not installed.\n", w[i]); return 5; }
        if (r->held == on) out(on ? "%s is held already.\n" : "%s is not held.\n", w[i]);
        else if (o_dry) out("Only showing; nothing was changed.\n");
        else if (!hold(w[i], on)) { out("That could not be saved.\n"); rc = 10; }
        else out(on ? "%s stays at the version you have, and is left out of upgrades.\n" : "%s is upgraded with everything else again.\n", w[i]);
        rc_free(r);
    }
    return rc;
}

/* ---- repair ---- */
typedef struct { char **w; int nw; char (*id)[64]; int n, bad; } Rep;
static int rep_cb(void *u, Rcpt *r)
{
    Rep *v = u; u32 i; char h[65]; int bad = 0; for (i = 0; i < (u32)v->nw; i++) if (!cicmp(v->w[i], r->id)) break;
    if (v->nw && i == (u32)v->nw) return 1;
    for (i = 0; i < r->nf && !broke(); i++) {
        const char *p = r->f[i].path; int k = fs_kind(p);
        if (k != 1) { out("  %s: missing %s\n", r->id, p); bad++; }
        else if (!ends_ci(p, ".info") && (!sha256_file(p, h) || strcmp(h, r->f[i].sha))) { out("  %s: changed %s\n", r->id, p); bad++; }
    }
    if (bad && v->n < 64) scpy(v->id[v->n++], 64, r->id);
    v->bad += bad;
    return !broke();
}
int c_repair(char **w, int n)
{
    Rep v; int i, x, rc = 0; memset(&v, 0, sizeof v); v.w = w; v.nw = n;
    for (i = 0; i < n; i++) { Rcpt *r = rc_load(w[i]); if (!r) { out("%s is not installed.\n", w[i]); return 5; } rc_free(r); }
    v.id = xalloc(64 * 64); rc_each(rep_cb, &v);
    if (broke()) { out("Stopped.\n"); xfree(v.id); return 5; }
    if (!v.bad) { out("All files are as they were installed. There is nothing to repair.\n"); xfree(v.id); return 0; }
    out("\nFiles to put back: %u. If you changed any of them yourself, your copy is saved first.\n", v.bad);
    if ((x = agreed()) < 1) { xfree(v.id); return x ? 0 : 5; }
    for (i = 0; i < v.n; i++) {
        Rcpt *r = rc_load(v.id[i]); Back b; char k[100]; if (!r) continue;
        key_r(r, k);
        if (!get(v.id[i], k, r->repo, &b)) { out("%s cannot be repaired: version %s is not kept here, and its source no longer has it. Upgrading it, or installing it again with FORCE, does the same job.\n", v.id[i], r->version); rc = 10; }
        else { b.autoinst = r->autoinst; scpy(b.p->into, PATHN, r->into); if (!can(&b, v.id[i]) || !put(&b)) rc = 10; pkg_free(b.p); }
        rc_free(r);
    }
    past_start(); xfree(v.id);                             /* a repair is not a change worth undoing */
    return rc;
}

/* ---- opening what is installed ---- */
static const char *leaf(const char *p) { const char *a = strrchr(p, '/'), *b = strrchr(p, ':'); return a && a > b ? a + 1 : b ? b + 1 : p; }
static int is_tool(const char *info, char *o)              /* the icon of a program? Then o is the program */
{
    File *f; u8 b[0x32]; u32 n = strlen(info); int t = 0;
    if (!ends_ci(info, ".info") || n - 5 >= PATHN) return 0;
    memcpy(o, info, n - 5); o[n - 5] = 0; if (fs_kind(o) != 1 || !(f = f_open(info, 'r'))) return 0;
    if (f_read(f, b, 0x32) == 0x32 && b[0] == 0xE3 && b[1] == 0x10) t = b[0x30] == 3;
    f_close(f);
    return t;
}
static int in_c(const char *p) { const char *l = leaf(p); return l - p >= 3 && lc(l[-2]) == 'c' && l[-1] == '/' && (l[-3] == ':' || l[-3] == '/'); }
int c_open(const char *id)
{
    Rcpt *r = rc_load(id); u32 i; int n = 0, best = -1; char o[PATHN], t[PATHN]; const char *cmd = 0;
    if (!r) { out("%s is not installed.\n", id); return 5; }
    t[0] = 0;
    for (i = 0; i < r->nf; i++) {
        int s; if (!cmd && in_c(r->f[i].path) && fs_kind(r->f[i].path) == 1) cmd = r->f[i].path;
        if (!is_tool(r->f[i].path, o)) continue;
        s = !cicmp(leaf(o), r->name) || !cicmp(leaf(o), r->id) ? 2 : !cincmp(leaf(o), r->name, 4) ? 1 : 0; n++;
        if (s > best) { best = s; scpy(t, PATHN, o); }
    }
    if (n > 1 && best < 1) t[0] = 0;                         /* several, and no telling which is the main one: show the drawer */
    if (!t[0]) for (i = 0; i < r->nm && !t[0]; i++) if (fs_kind(r->m[i]) == 2 && cicmp(r->m[i], r->into) && cicmp(leaf(r->m[i]), "Programs")) scpy(t, PATHN, r->m[i]);
    if (!t[0] && r->into[0]) for (i = 0; i < r->nf && !t[0]; i++) if (!cincmp(r->f[i].path, r->into, strlen(r->into)) && leaf(r->f[i].path) > r->f[i].path + strlen(r->into) + 1) { u32 k = (u32)(leaf(r->f[i].path) - r->f[i].path) - 1; memcpy(t, r->f[i].path, k); t[k] = 0; }
    if (!t[0]) { if (cmd) out("%s is a command for the Shell. Type: %s\n", r->name[0] ? r->name : id, leaf(cmd)); else out("%s has nothing to open by itself; other programs use it.\n", r->name[0] ? r->name : id); rc_free(r); return 5; }
    rc_free(r);
    if (o_dry) { out("It would open %s\n", t); return 0; }
    if (wb_open(t)) return 0;
    if (fs_kind(t) == 1) { char c[PATHN + 24]; fmt(c, sizeof c, "Run <NIL: >NIL: \"%s\"", t); if (run_command(c) < 10) return 0; }
    out("Workbench could not open it. You will find it here: %s\n", t);
    return 5;
}
