/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
/* inst.c - programs that come with an installer of their own.
 *
 * Commodore's Installer (or an AmigaDOS script) does what it wants, and nobody can tell beforehand what that is. So it is
 * watched: watch.S sits in front of dos.library, and just before the installer writes, deletes, renames or makes something,
 * on_event() keeps a copy of what was there and writes the change down in ijournal. When it is done, that becomes an
 * ordinary record, so listing, checking, Remove and Undo work as for anything else. If it is stopped half way, or the power
 * goes, the same list read backwards puts everything back. */
#include "app.h"
#include "stubs.h"
u32 now_stamp(void);
typedef struct { char k; char *a, *b; char bak[32]; } Ev;  /* N new file, S saved copy of a file, M new drawer, R drawer removed, V drawer renamed from a to b */
typedef struct { Ev *e; u32 n; char back[64], work[PATHN], own[PATHN], ram[64]; u32 seq, start; int done, bad; } Log;
static Log *g_log;
static const char *leaf(const char *p) { const char *a = strrchr(p, '/'), *b = strrchr(p, ':'); return a && a > b ? a + 1 : b ? b + 1 : p; }
static int within(const char *p, const char *d) { u32 l = strlen(d); return l && !cincmp(p, d, l) && (!p[l] || p[l] == '/' || d[l - 1] == ':' || d[l - 1] == '/'); }
int copy_keep(const char *a, const char *b) { u32 p = fs_prot(a); if (!copy_file(a, b)) return 0; fs_protect(b, p & ~5u); return 1; }      /* with its protection bits, though always readable and deletable */

/* ---- the list, on disk and in memory ---- */
static int jot(const char *f, ...)
{
    char p[PATHN], *b = xalloc(900); va_list a; File *j; int n, ok; va_start(a, f); n = vfmt(b, 900, f, a); va_end(a);
    j = f_open(home(p, "ijournal"), 'a'); ok = n > 0 && j && f_write(j, b, (u32)n); if (j) ok &= f_close(j);
    xfree(b); return ok;
}
static Ev *ev(Log *g, char k, const char *a, const char *b, const char *bak)
{
    Ev *e; if (!(g->n & 63)) g->e = xrealloc(g->e, (g->n + 64) * sizeof *g->e);
    e = &g->e[g->n++]; memset(e, 0, sizeof *e); e->k = k; e->a = xstrdup(a); if (b) e->b = xstrdup(b); if (bak) scpy(e->bak, 32, bak);
    return e;
}
static void log_done(Log *g) { u32 i; if (!g) return; for (i = 0; i < g->n; i++) { xfree(g->e[i].a); xfree(g->e[i].b); } xfree(g->e); xfree(g); }
static int known(Log *g, const char *p) { u32 i; for (i = g->n; i--;) if ((g->e[i].k == 'N' || g->e[i].k == 'S') && !cicmp(g->e[i].a, p)) return 1; return 0; }
static Log *read_log(const char *file, int *end)
{
    char p[PATHN], *t = fs_load(home(p, "%s", file), 0, 8u << 20), *l, *e, *q; Log *g; if (!t) return 0;
    g = xalloc(sizeof *g); *end = 0;
    for (l = t; (e = strchr(l, '\n')); l = e + 1) {
        *e = 0; if (*l == 'E') *end = 1; if (*l == 'B' && l[1] == ' ') scpy(g->back, 64, l + 2); if (!*l || l[1] != ' ') continue;
        if (*l == 'S') { if ((q = strchr(l + 2, ' '))) { *q = 0; ev(g, 'S', q + 1, 0, l + 2); } }
        else if (*l == 'V') { if ((q = strchr(l + 2, '|'))) { *q = 0; ev(g, 'V', l + 2, q + 1, 0); } }
        else if (*l == 'N' || *l == 'M' || *l == 'R') ev(g, *l, l + 2, 0, 0);
    }
    xfree(t); return g;
}
static int put_over(const char *from, const char *to)       /* never a moment without a whole file */
{
    char t[PATHN]; const char *s = leaf(to); u32 l = (u32)(s - to); if (l + 14 > PATHN) return 0;
    memcpy(t, to, l); scpy(t + l, PATHN - l, "cr-back.new"); if (fs_kind(t)) fs_delete(t);
    if (!copy_keep(from, t)) { fs_delete(t); return 0; }
    if (fs_kind(to) && !fs_delete(to)) { fs_delete(t); return 0; }
    return fs_rename(t, to);
}
static int roll(Log *g)                                     /* backwards through the list. Safe to do again */
{
    u32 i; int ok = 1; char b[PATHN];
    for (i = g->n; i--;) {
        Ev *e = &g->e[i]; int k = fs_kind(e->a);
        if (e->k == 'N') { if (k == 1 && !fs_delete(e->a)) { ok = 0; out("  %s could not be deleted (is it in use?).\n", e->a); } }
        else if (e->k == 'S') { if (fs_kind(home(b, "backup/%s", e->bak)) != 1) continue; if (!put_over(b, e->a)) { ok = 0; out("  %s could not be put back. A copy of it is %s\n", e->a, b); } }
        else if (e->k == 'M') { if (k == 2) fs_delete(e->a); }  /* only goes if empty */
        else if (e->k == 'R') { if (!k) fs_mkdir(e->a); }
        else if (e->k == 'V') { if (!k && fs_kind(e->b) == 2) ok &= fs_rename(e->b, e->a); }
    }
    if (ok) for (i = 0; i < g->n; i++) if (g->e[i].k == 'S' && fs_kind(home(b, "backup/%s", g->e[i].bak)) == 1) fs_delete(b);
    return ok;
}

/* Installer makes some drawers by a way of its own, past the door we stand at. One that is as new as this run, with nothing
 * in it that is not on the list, must be one of those. (They only ever go when they are empty.) */
static int standard(const char *n)                          /* AmigaOS brings these, empty or not */
{
    static const char *const S[] = {"C", "Libs", "Devs", "L", "S", "T", "Fonts", "Prefs", "Tools", "Classes", "Locale", "Utilities", "System", "WBStartup", "Commodities", "Storage", "Programs", "Expansion", "Rexxc", "Rexx", "Help", "Catalogs", "Countries",
        "Languages", "Monitors", "DOSDrivers", "Keymaps", "Printers", "DataTypes", "Gadgets", "Images", "Env-Archive", "Sys", "Presets", "Backdrops", "MUI", "Trashcan", "Downloads", "AHI", "Networks", 0}; int i;
    for (i = 0; S[i]; i++) if (!cicmp(S[i], n)) return 1;
    return 0;
}
typedef struct { Log *g; const char *d, *but; int other; } Dn;
static int listed(Log *g, const char *p) { u32 i; for (i = g->n; i--;) if (g->e[i].k != 'R' && !cicmp(g->e[i].a, p)) return 1; return 0; }
static int dn_cb(void *u, const char *n, int k) { Dn *x = u; char q[PATHN]; u32 l = strlen(x->d); (void)k; if (fmt(q, PATHN, "%s%s%s", x->d, x->d[l - 1] == ':' ? "" : "/", n) < 0 || (cicmp(q, x->but) && !listed(x->g, q))) x->other = 1; return !x->other; }
static int new_drawers(Log *g, const char *p)
{
    char d[PATHN], *s; int cut[20], n = 0, ok = 1; Dn x; char but[PATHN]; scpy(d, PATHN, p); scpy(but, PATHN, p); x.g = g; x.d = d; x.but = but;
    while (n < 20 && (s = strrchr(d, '/'))) {
        *s = 0; if (listed(g, d) || standard(leaf(d)) || fs_kind(d) != 2 || fs_when(d) + 2 < g->start) break;
        x.other = 0; fs_list(d, dn_cb, &x); if (x.other) break;
        cut[n++] = (int)(s - d); scpy(but, PATHN, d);
    }
    while (n--) { scpy(d, PATHN, p); d[cut[n]] = 0; ev(g, 'M', d, 0, 0); ok &= jot("M %s\n", d); }      /* the outer one first */
    return ok;
}

/* ---- what the installer is about to do ---- */
static int on_file(Log *g, const char *p)                   /* p, a full path, is about to change or go. 0 = no room to keep a copy */
{
    char b[PATHN], bak[32]; int k;
    if (known(g, p)) return 1;
    k = fs_kind(p); if (k == 2) return 1;
    if (!k) { if (!new_drawers(g, p)) return 0; ev(g, 'N', p, 0, 0); return jot("N %s\n", p); }
    do fmt(bak, sizeof bak, "%u-i%u.O", now_stamp(), ++g->seq); while (fs_kind(home(b, "backup/%s", bak)));
    if (!copy_keep(p, b)) { fs_delete(b); return 0; }
    ev(g, 'S', p, 0, bak); return jot("S %s %s\n", bak, p);
}
static int full(Log *g, const char *name, char *o)          /* 0 = nothing of ours: a console, memory, the drawer it was unpacked in */
{
    if (!name || !name[0] || !strcmp(name, "*") || !fs_assign_ok(name) || !fs_canon(name, o, PATHN) || !strchr(o, ':')) return 0;
    if (within(o, g->ram)) return 0;
    if (within(o, g->own)) { if (ends_ci(o, "/cache/ended")) g->done = 1; return 0; }      /* the line after the installer: it has finished */
    return 1;
}
/* what: 1 open to write, 2 delete, 3 rename a to b, 4 make a drawer. 0 = fine, or the error the installer gets */
static u32 on_event(int what, const char *a, const char *b)
{
    char p[PATHN], q[PATHN]; Log *g = g_log; int k; if (!g || !full(g, a, p)) return 0;
    k = fs_kind(p);
    if (what == 1 || (what == 2 && k == 1)) { if (on_file(g, p)) return 0; }
    else if (what == 2) { if (k == 2) { ev(g, 'R', p, 0, 0); jot("R %s\n", p); } return 0; }
    else if (what == 4) { if (!k) { ev(g, 'M', p, 0, 0); return jot("M %s\n", p) ? 0 : 221; } return 0; }
    else if (what == 3) {
        if (!full(g, b, q)) return 0;
        if (k == 2) { if (!fs_kind(q)) { ev(g, 'V', p, q, 0); return jot("V %s|%s\n", p, q) ? 0 : 221; } return 0; }
        if (on_file(g, p) && on_file(g, q)) return 0;
    }
    g->bad = 1; return 221;                                 /* the disk is full */
}

#ifndef FAULTS
#define SIM(x) 0
#else
/* tests: vamos has no jump table to sit in front of, so a file of instructions plays the installer's part */
static int sim(void)
{
    char h[PATHN], *t = fs_load(home(h, "instsim"), 0, 65536), *l, *e, *x; int rc = 0; if (!t) return -1;
    for (l = t; (e = strchr(l, '\n')); l = e + 1) {
        *e = 0; if (!*l) continue;
        if (*l == 'X') { rc = (int)to_u32(l + 2); break; }
        if (*l == 'P') { extern int g_fault; g_fault = 0; continue; }
        if (!(x = strchr(l + 2, '|'))) x = l + strlen(l); else *x++ = 0;
        if (*l == 'W') { u32 r = on_event(1, l + 2, 0); if (!r) fs_save(l + 2, x, strlen(x)); }
        else if (*l == 'A') { u32 n; char *o = fs_load(l + 2, &n, 65536), *s, *w; if (!on_event(1, l + 2, 0)) { for (s = x; *s; s++) if (*s == '~') *s = '\n'; w = xalloc(n + strlen(x) + 2); if (o) memcpy(w, o, n); else n = 0; memcpy(w + n, x, strlen(x)); fs_save(l + 2, w, n + strlen(x)); xfree(w); } xfree(o); }
        else if (*l == 'D') { if (!on_event(2, l + 2, 0)) fs_delete(l + 2); }
        else if (*l == 'R') { if (!on_event(3, l + 2, x)) fs_rename(l + 2, x); }
        else if (*l == 'm') fs_mkdir(l + 2);                 /* past our door */
        else if (*l == 'M') { if (!on_event(4, l + 2, 0)) fs_mkdir(l + 2); }
        else if (*l == 'Q') { fs_save(home(h, "simread"), fs_kind(l + 2) ? "y" : "n", 1); }
    }
    xfree(t); return rc;
}
#endif

/* ---- the installer inside the archive ---- */
static u32 b4(const u8 *p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static u32 b2(const u8 *p) { return (u32)p[0] << 8 | p[1]; }
typedef struct { u8 *b; u32 n, max; } Mem1;
static int mem_wr(void *u, const u8 *p, u32 n) { Mem1 *m = u; if (m->n + n > m->max) return 0; memcpy(m->b + m->n, p, n); m->n += n; return 1; }
static u8 *peek(File *f, const LhaEnt *e, u32 max, u32 *n) { Mem1 m; if (e->size > max) return 0; m.b = xalloc(e->size + 1); m.n = 0; m.max = e->size; if (!lha_unpack(f, e, mem_wr, &m)) { xfree(m.b); return 0; } *n = m.n; return m.b; }
static int one_type(const char *t, const char *k, char *o, u32 n) { u32 l = strlen(k); if (cincmp(t, k, l) || t[l] != '=') return 0; scpy(o, n, t + l + 1); return 1; }
static int icon_says(const u8 *b, u32 n, Inst *o)          /* 1 Installer, 2 IconX, 0 something else */
{
    u32 at = 78, i, k, l; int kind; char t[200]; if (n < 80 || b[0] != 0xE3 || b[1] != 0x10 || b[48] != 4) return 0;
    if (b4(b + 66)) at += 56;
    for (i = 0; i < 2; i++) if (b4(b + 22 + 4 * i)) { if (at + 20 > n) return 0; l = b4(b + at + 10) ? ((b2(b + at + 4) + 15) >> 4) * 2 * b2(b + at + 6) * b2(b + at + 8) : 0; at += 20; if (l > n - at) return 0; at += l; }
    if (!b4(b + 50) || at + 4 > n || (l = b4(b + at)) > n - at - 4 || !l) return 0;
    for (k = 0; k < l && k < sizeof t - 1; k++) t[k] = (char)b[at + 4 + k];
    t[k] = 0; at += 4 + l;
    kind = has_ci(leaf(t), "installer") ? 1 : has_ci(leaf(t), "iconx") ? 2 : 0; if (!kind || !b4(b + 54) || at + 4 > n) return kind;
    l = b4(b + at) / 4; at += 4;
    for (i = 1; i < l && at + 4 <= n; i++) {
        k = b4(b + at); at += 4; if (k > n - at || !k) break;
        if (k < sizeof t) { memcpy(t, b + at, k); t[k] = 0; if (!one_type(t, "SCRIPT", o->file, sizeof o->file) && !one_type(t, "APPNAME", o->app, sizeof o->app) && !one_type(t, "MINUSER", o->min, sizeof o->min)) one_type(t, "DEFUSER", o->def, sizeof o->def); }
        at += k;
    }
    return kind;
}
int inst_find(File *f, const Lha *a, Inst *best)
{
    u32 i, j; int top = -1, looked = 0; memset(best, 0, sizeof *best);
    for (i = 0; i < a->n && looked < 60; i++) {
        const LhaEnt *e = &a->e[i]; const char *l = leaf(e->name), *c; char nm[400]; Inst o; u8 *b; u32 n, deep = 0; int s;
        if (e->dir || !ends_ci(l, ".info") || e->size > 65536) continue;
        for (c = e->name; *c; c++) deep += *c == '/';
        if (deep > 2 || !scpy(nm, sizeof nm, e->name)) continue;
        nm[strlen(nm) - 5] = 0; if (has_ci(l, "remove") || has_ci(l, "deinst") || has_ci(l, "uninst")) continue;
        for (j = 0; j < a->n; j++) if (!a->e[j].dir && !cicmp(a->e[j].name, nm)) break;
        if (j == a->n && !has_ci(l, "inst")) continue;
        looked++; memset(&o, 0, sizeof o); if (!(b = peek(f, e, 65536, &n))) continue;
        o.kind = icon_says(b, n, &o); xfree(b);
        if (o.kind == 1 && o.file[0]) {                    /* SCRIPT=drawer/script, seen from where the icon is */
            u32 z = (u32)(l - e->name); const char *t = o.file; while (!strncmp(t, "./", 2)) t += 2;
            if (z + strlen(t) >= sizeof nm || strchr(t, ':')) continue;
            memcpy(nm, e->name, z); scpy(nm + z, sizeof nm - z, t); for (j = 0; j < a->n; j++) if (!a->e[j].dir && !cicmp(a->e[j].name, nm)) break;
        }
        if (j == a->n) continue;
        o.from = (u16)(l - e->name); if (!o.kind || (o.kind == 2 && !has_ci(l, "inst"))) continue;
        s = 40 - (int)deep * 10 + (!cicmp(l, "Install.info") ? 9 : has_ci(l, "english") ? 7 : has_ci(l, "install") ? 5 : 0) + (o.kind == 1 ? 3 : 0);
        if (s <= top) continue;
        top = s; *best = o; scpy(best->file, sizeof best->file, a->e[j].name);
    }
    if (top < 0) for (i = 0; i < a->n; i++) {               /* no icon: a file called Install that reads like a script for it */
        const LhaEnt *e = &a->e[i]; u8 *b; u32 n; int yes;
        if (e->dir || (cincmp(leaf(e->name), "Install", 7) && !ends_ci(e->name, ".installer")) || ends_ci(e->name, ".html") || ends_ci(e->name, ".txt") || !(b = peek(f, e, 200000, &n))) continue;
        b[n] = 0; yes = strlen((char *)b) == n && strchr((char *)b, '(') && (has_ci((char *)b, "(copyfiles") || has_ci((char *)b, "(complete") || has_ci((char *)b, "(welcome") || has_ci((char *)b, "(copylib")); xfree(b);
        if (yes) { best->kind = 1; scpy(best->file, sizeof best->file, e->name); best->from = (u16)(leaf(e->name) - e->name); top = 1; break; }
    }
    return top >= 0;
}

/* ---- sitting in front of dos.library ---- */
#define NW 6
extern const char watch_code[], watch_end[], w_open[], w_delete[], w_rename[], w_mkdir[], w_write[], w_close[];
static const char *const W_FN[NW] = {w_open, w_delete, w_rename, w_mkdir, w_write, w_close}; static const short W_OFF[NW] = {-30, -72, -78, -120, -48, -36};
static long *g_w1; static long g_port;
typedef struct { u8 h[20]; long op; const char *a, *b; long dir; u32 res; } WMsg;
static void serve(WMsg *m)
{
    long was = CurrentDir(m->dir); char p[PATHN]; u32 r;
    if (m->op == 5) r = m->a && NameFromFH(m->a, p, PATHN) ? on_event(1, p, 0) : 0; else r = on_event((int)m->op, m->a, m->b);
    CurrentDir(was); m->res = r;
}
static int answer(void) { long m; int n = 0; while (g_port && (m = GetMsg(g_port))) { serve((WMsg *)m); ReplyMsg(m); n++; } return n; }
static int alive(long t)
{
    int k; long n; if (t == *(long *)(SysBase + 276)) return 1;
    for (k = 0; k < 2; k++) for (n = *(long *)(SysBase + (k ? 420 : 406)); *(long *)n; n = *(long *)n) if (n == t) return 1;
    return 0;
}
static void retired(void) { long i; if (!g_w1) return; Forbid(); for (i = 0; i < g_w1[25]; i++) if (g_w1[26 + i] && !alive(g_w1[26 + i])) g_w1[26 + i] = 0; Permit(); }      /* its place may be given to a new task */
static int watch_on(void)
{
    u32 sz = (u32)(watch_end - watch_code) + 4; long n; int i, k; if (g_w1) return 0;
    if (!(g_port = CreateMsgPort())) return 0;
    if (!(g_w1 = (long *)AllocMem(sz, 0x10001))) { DeleteMsgPort(g_port); g_port = 0; return 0; }
    memcpy(g_w1, watch_code, sz); g_w1[1] = g_port;
    Forbid();
    g_w1[26] = *(long *)(SysBase + 276); i = 1;
    for (k = 0; k < 2; k++) for (n = *(long *)(SysBase + (k ? 420 : 406)); *(long *)n && i < 250; n = *(long *)n) g_w1[26 + i++] = n;
    g_w1[25] = i; CacheClearU();
    for (i = 0; i < NW; i++) g_w1[2 + i] = SetFunction(DOSBase, W_OFF[i], (char *)g_w1 + (W_FN[i] - watch_code));
    g_w1[0] = 1; Permit(); CacheClearU();
    return 1;
}
void watch_off(void)                                        /* also when something went badly wrong */
{
    int i, stay = 0; if (!g_w1) return;
    g_w1[0] = 0; answer(); Delay(10); answer();
    Forbid();
    for (i = 0; i < NW; i++) { long mine = (long)g_w1 + (W_FN[i] - watch_code), now = SetFunction(DOSBase, W_OFF[i], g_w1[2 + i]); if (now != mine) { SetFunction(DOSBase, W_OFF[i], now); stay = 1; } }
    Permit(); CacheClearU(); Delay(10); answer();
    if (!stay) FreeMem(g_w1, (u32)(watch_end - watch_code) + 4);      /* else someone else jumps to it: it stays, switched off */
    g_w1 = 0; DeleteMsgPort(g_port); g_port = 0;
}
static int has_file(const char *p) { return fs_kind(p) == 1; }
static const char *installer(void) { static const char *const P[] = {"C:Installer", "SYS:Utilities/Installer", "SYS:Tools/Installer", "SYS:System/Installer", 0}; int i; for (i = 0; P[i]; i++) if (fs_assign_ok(P[i]) && has_file(P[i])) return P[i]; return 0; }
static void arg(char *o, u32 n, const char *key, const char *v) { u32 l = strlen(o); if (v[0] && !strchr(v, '"') && !strchr(v, '*')) fmt(o + l, n - l, " %s \"%s\"", key, v); }
static int run_it(const Inst *in, const char *name, const char *tool)      /* what it returned, or -1 when it could not be started */
{
    char s[PATHN], d[PATHN], q[PATHN], c[PATHN + 40], *b; long t[7]; int n, rc = -1; u32 i = 0; const char *l = in->file + in->from;
#ifdef FAULTS
    if (fs_kind(home(s, "instsim")) == 1) return sim();
#endif
    b = xalloc(1600); if (fmt(d, PATHN, "%s/%s", g_log->work, in->file) < 0) { xfree(b); return -1; }
    d[strlen(d) - strlen(l) - 1] = 0;
    n = fmt(b, 1400, "FailAt 1000000\nStack 40000\nCD \"%s\"\n", d);
    if (in->kind == 1) { fmt(b + n, 1400 - n, "%s \"%s\"", tool, l); arg(b, 1400, "APPNAME", in->app[0] ? in->app : name); arg(b, 1400, "MINUSER", in->min); arg(b, 1400, "DEFUSER", in->def); n = (int)strlen(b); n += fmt(b + n, 1600 - n, " NOLOG >NIL:\n"); }
    else n += fmt(b + n, 1400 - n, "Execute \"%s\"\n", l);
    home(s, "cache/ended"); if (fs_kind(s)) fs_delete(s);
    n += fmt(b + n, 1600 - n, "Echo >\"%s\" $RC\n", s);
    if (n <= 0 || !fs_save(home(q, "cache/script"), b, (u32)n)) { xfree(b); return -1; }
    xfree(b); fmt(c, sizeof c, "Execute \"%s\"", q);
    if (!watch_on()) return -1;
    t[0] = 0x80000021; t[1] = Open(in->kind == 1 ? "NIL:" : "CON:20/40/600/160/Installing/CLOSE", in->kind == 1 ? 1005 : 1006); t[2] = 0x80000022; t[3] = in->kind == 1 ? Open("NIL:", 1006) : 0; t[4] = 0x80000023; t[5] = 1; t[6] = 0;
    if (t[1] && SystemTagList(c, t) != -1) {
        while (!g_log->done) {
            Wait(1u << *(u8 *)(g_port + 15) | ui_sig()); if (answer() && !(++i & 15)) retired();
            ui_pump();
        }
        for (i = 0; i < 100; i++) { char *r; answer(); Delay(3); if ((r = fs_load(s, 0, 40))) { if (is_digit(r[0])) { rc = (int)to_u32(r); xfree(r); break; } xfree(r); } }
    } else { if (t[1]) Close(t[1]); if (t[3]) Close(t[3]); }
    watch_off(); fs_delete(s); fs_delete(q);
    return rc;
}

#ifdef FAULTS
/* "watchtest <script>": what is seen when Installer runs that. Nothing is kept or put back */
int watchtest(const char *f)
{
    Inst in; char q[PATHN]; u32 i; int rc; memset(&in, 0, sizeof in); in.kind = ends_ci(f, ".script") ? 2 : 1; in.from = 0; scpy(in.file, sizeof in.file, leaf(f));
    g_log = xalloc(sizeof *g_log); memcpy(g_log->work, f, (u32)(leaf(f) - f)); i = strlen(g_log->work); if (i && g_log->work[i - 1] == '/') g_log->work[i - 1] = 0;
    home(q, "%s", ""); fs_canon(q, g_log->own, PATHN); if (fs_canon("RAM:", q, PATHN)) scpy(g_log->ram, 64, q);
    g_log->start = now_secs(); rc = run_it(&in, "Test", installer()); out("returned %d\n", rc); for (i = 0; i < g_log->n; i++) out("%c %s %s\n", g_log->e[i].k, g_log->e[i].a, g_log->e[i].b ? g_log->e[i].b : ""); fs_delete(home(q, "ijournal")); return 0;
}
#endif
/* ---- before and after ---- */
typedef struct { char d[PATHN]; char (*f)[108]; char (*s)[108]; int nf, ns; } Dl;
static int dl_cb(void *u, const char *n, int k) { Dl *d = u; if (strlen(n) > 107) return 1; if (k == 2) { if (!(d->ns & 15)) d->s = xrealloc(d->s, (u32)(d->ns + 16) * 108); scpy(d->s[d->ns++], 108, n); } else { if (!(d->nf & 31)) d->f = xrealloc(d->f, (u32)(d->nf + 32) * 108); scpy(d->f[d->nf++], 108, n); } return 1; }
static void empty(const char *dir, int deep)                /* our own work drawer, and nothing else */
{
    Dl *d = xalloc(sizeof *d); char p[PATHN]; int i; scpy(d->d, PATHN, dir); fs_list(dir, dl_cb, d);
    for (i = 0; i < d->nf; i++) if (fmt(p, PATHN, "%s/%s", dir, d->f[i]) > 0) fs_delete(p);
    for (i = 0; i < d->ns && deep < 20; i++) if (fmt(p, PATHN, "%s/%s", dir, d->s[i]) > 0) empty(p, deep + 1);
    xfree(d->f); xfree(d->s); xfree(d); fs_delete(dir);
}
static void clear_work(void) { char p[PATHN]; if (fs_kind(home(p, "work")) == 2) empty(p, 0); }
static int parents(const char *p) { char d[PATHN], *s; if (!scpy(d, PATHN, p)) return 0; for (s = strchr(d, ':'), s = s ? s + 1 : d; (s = strchr(s, '/')); *s++ = '/') { *s = 0; if (!fs_kind(d) && !fs_mkdir(d)) return 0; } return 1; }
static const char *aside(char *o, const char *id, const char *x) { char n[32]; db_name(id, n); return home(o, "past/%s.%s", n, x); }
static int record_back(const char *id) { char p[PATHN], q[PATHN], n[32]; if (fs_kind(aside(p, id, "rcp")) != 1) return 1; db_name(id, n); if (!put_over(p, home(q, "db/%s.pkg", n))) return 0; return fs_delete(p); }
int inst_recover(void)                                      /* the Amiga stopped while an installer ran */
{
    char p[PATHN]; int end, ok = 1; Log *g; if (fs_kind(home(p, "ijournal")) != 1) return 1;
    g = read_log("ijournal", &end); if (!g) return 0;
    if (!end) { out(g->back[0] ? "Going back was interrupted. Finishing it...\n" : "An installer was interrupted. Putting everything back as it was...\n"); ok = roll(g); if (ok && g->back[0]) ok = record_back(g->back); }
    log_done(g); if (!ok) return err("Not everything could be put back. Fix the problem above and run " CMD " again.\n");
    clear_work(); fs_delete(home(p, "ijournal")); if (!end) out("Done.\n");
    return 1;
}

/* S:User-Startup belongs to everybody. Installer puts its lines between ;BEGIN and ;END, so those can be taken out again
 * whatever happens to the rest of the file. 1 = such blocks are all that was added */
static char *cut_block(char *t, const char *label)
{
    char a[120], z[120], *s, *e; u32 l; fmt(a, sizeof a, ";BEGIN %s", label); fmt(z, sizeof z, ";END %s", label); l = strlen(a);
    for (s = t; (s = strstr(s, a)); s++) if ((s == t || s[-1] == '\n') && (s[l] == '\n' || s[l] == '\r' || s[l] == ' ') && (e = strstr(s, z))) { e = strchr(e, '\n'); if (e) memmove(s, e + 1, strlen(e + 1) + 1); else *s = 0; break; }
    return t;
}
static u32 plain_sum(const char *t) { u32 h = 5381; for (; *t; t++) if (*t > ' ') h = (h << 5) + h + (u8)*t; return h; }
static int only_blocks(const char *was, const char *now, Rcpt *r)
{
    char *o = was ? fs_load(was, 0, 1u << 20) : xstrdup(""), *n = fs_load(now, 0, 1u << 20), *s, lb[100]; u32 k, had = r->ny; int ok = 0; if (!o || !n) goto end;
    for (s = n; (s = strstr(s, ";BEGIN ")); s++) {
        char t[120]; if (s != n && s[-1] != '\n') continue;
        for (k = 0; s[7 + k] && s[7 + k] != '\n' && s[7 + k] != '\r' && k < 99; k++) lb[k] = s[7 + k];
        while (k && lb[k - 1] == ' ') k--;
        lb[k] = 0; fmt(t, sizeof t, ";BEGIN %s", lb); if (k && !strstr(o, t)) rc_str(&r->y, &r->ny, lb);
    }
    for (k = had; k < r->ny; k++) cut_block(n, r->y[k]);
    ok = r->ny > had && plain_sum(o) == plain_sum(n);
    if (!ok) while (r->ny > had) xfree(r->y[--r->ny]);
end:
    xfree(o); xfree(n); return ok;
}
char *inst_unblock(Rcpt *r, char *text) { u32 i; for (i = 0; i < r->ny; i++) cut_block(text, r->y[i]); return text; }

/* Going back after an upgrade that an installer did: past/<package>.ins is its list, .rcp the record from before it */
static const char *named(const char *p) { static char n[48]; fmt(n, sizeof n, "past/%s", leaf(p)); return n; }
typedef struct { const char *bak; int hit; } Ref;
static int ref_cb(void *u, Rcpt *r) { Ref *f = u; u32 i; for (i = 0; i < r->nb && !f->hit; i++) f->hit = !strcmp(r->b[i].name, f->bak); return !f->hit; }
void inst_drop(const char *id)                              /* no way back is wanted any more */
{
    char p[PATHN], b[PATHN]; int end; u32 i; Log *g; if (fs_kind(aside(p, id, "ins")) == 1 && (g = read_log(named(p), &end))) {
        for (i = 0; i < g->n; i++) if (g->e[i].k == 'S') { Ref f; f.bak = g->e[i].bak; f.hit = 0; rc_each(ref_cb, &f); if (!f.hit && fs_kind(home(b, "backup/%s", g->e[i].bak)) == 1) fs_delete(b); }
        log_done(g); fs_delete(aside(p, id, "ins"));
    }
    if (fs_kind(aside(p, id, "rcp")) == 1) fs_delete(p);
}
int inst_can_back(const char *id) { char p[PATHN]; return fs_kind(aside(p, id, "ins")) == 1 && fs_kind(aside(p, id, "rcp")) == 1; }
int inst_back(const char *id)
{
    char p[PATHN], q[PATHN], had[65], *t, *s; int end, ok; u32 i; Log *g; Rcpt *r = rc_load(id);
    for (i = 0; r && i < r->nf; i++) if (!ends_ci(r->f[i].path, ".info") && fs_kind(r->f[i].path) == 1 && sha256_file(r->f[i].path, had) && strcmp(had, r->f[i].sha)) out("  %s has changed since. It goes back all the same.\n", r->f[i].path);
    rc_free(r); if (!inst_can_back(id)) return 0;
    if (!(t = fs_load(aside(p, id, "ins"), 0, 8u << 20))) return 0;
    if ((s = strstr(t, "\nE\n"))) s[1] = 0;
    s = xalloc(strlen(t) + 80); fmt(s, strlen(t) + 80, "%sB %s\n", t, id); ok = fs_save(home(q, "ijournal"), s, strlen(s)); xfree(t); xfree(s); if (!ok) { fs_delete(q); return 0; }      /* from here a power cut only means doing it again */
    fs_delete(p);
    if (!(g = read_log("ijournal", &end))) return 0;
    ok = roll(g); log_done(g); if (!ok) { out("  Not everything could be put back.\n"); return 0; }
    ok = record_back(id); fs_delete(home(q, "ijournal"));
    return ok;
}

/* ---- the whole of it ---- */
static int in_list(Rcpt *r, const char *p) { return r && rc_find(r, p) != 0; }
static RBack *kept(Rcpt *r, const char *p) { u32 i; for (i = 0; r && i < r->nb; i++) if (r->b[i].kind == 'O' && !cicmp(r->b[i].path, p)) return &r->b[i]; return 0; }
int do_installer(const Pkg *k, File *f, const Lha *a, const Inst *in, int autoinst, const char *owner_of(void *, const char *), void *ow)
{
    Log *g; char p[PATHN], q[PATHN], vol[40]; u32 i, kb = 64, fr; int rc = 0, r1, nnew = 0, nchg = 0, startup = 0; Rcpt *old = 0, *r = 0; const char *tool = 0; (void)vol;
    if (in->kind == 1 && !(tool = installer())) {
#ifdef FAULTS
        tool = "Installer";
#else
        out("  Installer is not on this Amiga, and this takes it. It belongs in C: or SYS:Utilities, and is on Aminet: util/misc/Installer-43_3\n"); return 0;
#endif
    }
    clear_work(); home(p, "work"); for (i = 0; i < a->n; i++) kb += a->e[i].size / 1024 + 1;
    fr = fs_free_kb(home(q, "%s", "")); if (fr < kb) { out("  Not enough room to unpack it (%u KB needed, %u KB free).\n", kb, fr); return 0; }
    out("  Unpacking it...\n"); fs_mkdir(p); look_clear();
    for (i = 0; i < a->n; i++) {
        const LhaEnt *e = &a->e[i]; if (broke()) { out("  Stopped.\n"); clear_work(); return 0; }
        step(T("\1Unpacking"), i, a->n);
        if (fmt(q, PATHN, "%s/%s", p, e->name) < 0) continue;
        if (e->dir) { if (parents(q) && !fs_kind(q)) fs_mkdir(q); continue; }
        if (!parents(q) || !unpack_to(f, e, q)) { out("  %s could not be unpacked (damaged archive or full disk).\n", e->name); clear_work(); return 0; }
    }
    step(0, 0, a->n);
    g = g_log = xalloc(sizeof *g); fs_canon(p, g->work, PATHN); home(q, "%s", ""); fs_canon(q, g->own, PATHN); if (fs_canon("RAM:", q, PATHN)) scpy(g->ram, sizeof g->ram, q);
    if (!fs_save(home(q, "ijournal"), "CRATEI1\n", 8)) { out("  " APP " cannot write to its own drawer.\n"); clear_work(); log_done(g); g_log = 0; return 0; }
    g->start = now_secs(); out("  Its installer has a window of its own. " APP " writes down what it changes.\n"); ui_hold(1);
    r1 = run_it(in, k->name, tool); ui_hold(0);
    if (r1 < 0) out("  Its installer could not be started.\n");
    else if (g->bad) out("  The disk is full, so a copy of what it wanted to change could not be kept.\n");
    else if (r1 >= 5) out("  Its installer stopped before it was finished (%d).\n", r1);
    else if (g->n && !o_yes) {                              /* Installer says "fine" even when it was told to stop */
        int nf = 0, nc = 0; for (i = 0; i < g->n; i++) { nf += g->e[i].k == 'N'; nc += g->e[i].k == 'S'; }
        out("\n  Its installer has ended. It put %u new files on your disk and changed or replaced %u.\n  If you stopped it half way, " APP " can put everything back as it was.\n", nf, nc);
        g_go = T("Keep it"); g_nogo = T("Put it all back"); if (ask("Keep what it did?") != 1) r1 = 10; g_go = g_nogo = 0;
    }
    if (r1 < 0 || r1 >= 5 || g->bad) {
        if (g->n) { out("  Putting everything back as it was...\n"); }
        if (roll(g)) { clear_work(); fs_delete(home(q, "ijournal")); } else out("  Not everything could be put back. " APP " tries again the next time it starts.\n");
        goto end;
    }
    old = rc_load(k->id); r = rc_new(); r->inst = 1;
    scpy(r->id, 64, k->id); scpy(r->version, 48, k->version); scpy(r->sortver, 48, k->sortver); scpy(r->repo, 32, src_name(k)); scpy(r->name, 80, k->name); scpy(r->desc, 120, k->desc);
    if (k->aminet) { scpy(r->apath, 64, k->apath); scpy(r->asize, 10, k->asize); r->aday = k->aday; }
    r->autoinst = old ? old->autoinst && autoinst : autoinst; r->held = old ? old->held : 0;
    for (i = 0; i < (u32)k->ndep; i++) rc_str(&r->dep, &r->nd, k->dep[i].id);
    for (i = 0; i < (u32)k->nprov; i++) rc_str(&r->prov, &r->np, k->prov[i]);
    for (i = 0; old && i < old->nu; i++) rc_str(&r->use, &r->nu, old->use[i]);
    for (i = 0; old && i < old->ny; i++) rc_str(&r->y, &r->ny, old->y[i]);
    out("  Writing down what it did...\n");
    for (i = 0; i < g->n; i++) {
        Ev *e = &g->e[i]; char sha[65], had[65]; int now; RBack *b; const char *who;
        if (e->k == 'M') { if (fs_kind(e->a) == 2) rc_str(&r->m, &r->nm, e->a); continue; }
        if (e->k != 'N' && e->k != 'S') continue;
        now = fs_kind(e->a) == 1; b = kept(old, e->a); home(q, "backup/%s", e->bak);
        if (now && !sha256_file(e->a, sha)) continue;
        if (e->k == 'S' && now && sha256_file(q, had) && !strcmp(sha, had) && !in_list(old, e->a)) continue;      /* as it was */
        if (now && !cicmp(leaf(e->a), "User-Startup") && only_blocks(e->k == 'S' ? q : 0, e->a, r)) { startup = 1; continue; }
        if (!cicmp(leaf(e->a), "User-Startup") || !cicmp(leaf(e->a), "Startup-Sequence")) startup = 1;
        if (now) {
            rc_file(r, e->a, sha); if (e->k == 'N') nnew++; else nchg++;
            if (e->k == 'S' && (who = owner_of(ow, e->a))) out("  It replaced %s, which belongs to %s. Removing this puts that one back.\n", e->a, who);
            if (b) rc_back(r, 'O', b->name, e->a); else if (e->k == 'S' && !in_list(old, e->a)) rc_back(r, 'O', e->bak, e->a);
        } else if (e->k == 'S') { nchg++; if (b) rc_back(r, 'G', b->name, e->a); else if (!in_list(old, e->a)) rc_back(r, 'G', e->bak, e->a); }
    }
    if (old) {                                              /* what it left alone is still part of it */
        for (i = 0; i < old->nf; i++) if (!rc_find(r, old->f[i].path) && fs_kind(old->f[i].path) == 1) { RBack *b = kept(old, old->f[i].path); rc_file(r, old->f[i].path, old->f[i].sha); if (b) rc_back(r, 'O', b->name, b->path); }
        for (i = 0; i < old->nb; i++) if (old->b[i].kind == 'G') rc_back(r, 'G', old->b[i].name, old->b[i].path);
        for (i = 0; i < old->nm; i++) rc_str(&r->m, &r->nm, old->m[i]);
        for (i = 0; i < old->ns; i++) rc_str(&r->s, &r->ns, old->s[i]);
    }
    if (!nnew && !nchg && !startup) { out("  It changed nothing, so there is nothing to write down.\n"); roll(g); clear_work(); fs_delete(home(q, "ijournal")); goto end; }
    inst_drop(k->id);
    if (old) { char n[32]; db_name(k->id, n); home(p, "db/%s.pkg", n); copy_file(p, aside(q, k->id, "rcp")); }
    if (!rc_save(r, home(p, "db/inst"))) { fs_delete(p); out("  The disk is full. Putting everything back as it was...\n"); if (roll(g)) { clear_work(); fs_delete(home(q, "ijournal")); } goto end; }
    { char n[32]; db_name(k->id, n); home(q, "db/%s.pkg", n); if (fs_kind(q)) fs_delete(q); fs_rename(p, q); }
    jot("E\n");
    if (old) { home(p, "ijournal"); fs_rename(p, aside(q, k->id, "ins")); }
    else { for (i = 0; i < g->n; i++) if (g->e[i].k == 'S') { Ref f; f.bak = g->e[i].bak; f.hit = 0; ref_cb(&f, r); if (!f.hit) fs_delete(home(q, "backup/%s", g->e[i].bak)); } fs_delete(home(p, "ijournal")); }
    clear_work(); rc = 1;
    out("  %s is installed. New files: %u, changed: %u.\n", k->name, nnew, nchg);
    if (startup) out("  It added lines to S:User-Startup. Restart the Amiga to use them.\n");
end:
    log_done(g); g_log = 0; rc_free(old); rc_free(r);
    return rc;
}
