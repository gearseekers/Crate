/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
/* found.c - programs the user installed by hand, before Crate or without it.
 *
 * A look through the disks compares file names with the packages in the user's sources and, for programs with an icon,
 * with Aminet's list. A name is only a hint: nothing is touched on the strength of it. When the user lets Crate take one
 * on, its archive has to contain that very file in that very place (plan.c), or Crate says so and leaves it alone.
 * found.txt keeps what was seen: "flag <tab> source <tab> package <tab> version here <tab> version there <tab> name <tab>
 * size <tab> what it is <tab> path". Flag + is a find, - one the user said is something else, ! one whose archive turned out to be something else. */
#include "app.h"
#define TAB "\t"

/* ---- names ---- */
static u32 squeeze(const char *s, char *o, u32 n)          /* "Directory Opus 4 (demo)" -> "directoryopus4" */
{
    u32 k = 0; for (; *s && *s != '('; s++) { int c = lc((u8)*s); if ((is_digit(c) || (c >= 'a' && c <= 'z') || c >= 0xe0) && k + 1 < n) o[k++] = (char)c; }
    o[k] = 0; return k;
}
static u32 bare(char *s, u32 k) { while (k && is_digit(s[k - 1])) k--; s[k] = 0; return k; }      /* without the version on the end */
static u32 hash(const char *s) { u32 h = 5381; for (; *s; s++) h = (h << 5) + h + (u8)lc((u8)*s); return h; }
static const char *leaf(const char *p) { const char *a = strrchr(p, '/'), *b = strrchr(p, ':'); return a && a > b ? a + 1 : b ? b + 1 : p; }
static int program_name(const char *n)                     /* no ending, a library's, or a processor's: Foo, Foo 1.2, foo.library, Foo.020 */
{
    const char *d = strrchr(n, '.'); static const char *const E[] = {"library", "device", "mcc", "exe", 0}; int i;
    if (!d) return 1;
    for (i = 0; E[i]; i++) if (!cicmp(d + 1, E[i])) return 1;
    for (d++; *d; d++) if (!is_digit(*d)) return 0;
    return 1;
}

/* ---- what we look for ---- */
#define HB 1024
typedef struct { u32 h; int next; u16 w; u8 exact; } Key;
typedef struct { char id[64], name[80], ver[48], sort[48], repo[32]; } Want;
typedef struct { u32 h; int next; char *path; } Cand;       /* a program with an icon, for Aminet */
typedef struct { int w; u8 exact; char have[48], *path; } Hit;
typedef struct {
    Key *k; int nk, kh[HB]; Want *w; int nw, repo;
    Hit *hit; int nh; Cand *c; int nc, ch[HB];
    char **q; u8 *qd; int nq; char *b; u32 bn, bcap; u32 dirs, files, own_n; u32 *own; char home[PATHN], sys[PATHN];
    struct { char path[64]; int c; u8 exact, many; } *am; int nam;
} Scan;
static void key(Scan *s, int w, const char *name, int exact)
{
    char t[64]; u32 l = squeeze(name, t, sizeof t); int i; Key *k; if (!exact) l = bare(t, l);
    if (l < (exact ? 3 : 6)) return;
    for (i = s->kh[hash(t) % HB]; i; i = s->k[i].next) if (s->k[i].h == hash(t) && s->k[i].exact >= exact) return;       /* the first package with that name has it */
    if (!(s->nk & 255)) s->k = xrealloc(s->k, (u32)(s->nk + 257) * sizeof *s->k);
    k = &s->k[++s->nk]; k->h = hash(t); k->w = (u16)w; k->exact = (u8)exact; k->next = s->kh[k->h % HB]; s->kh[k->h % HB] = s->nk;
}
static int want_cb(void *u, const Rec *r)
{
    Scan *s = u; Want *w; int i;
    if (!r->ok || (!strcmp(r->id, SELF) && !strcmp(g_repo[s->repo].id, SELFREPO))) return 1;
    for (i = 0; i < s->nw; i++) if (!strcmp(s->w[i].id, r->id)) return 1;       /* an earlier source wins */
    if (!(s->nw & 63)) s->w = xrealloc(s->w, (u32)(s->nw + 64) * sizeof *s->w);
    w = &s->w[s->nw++]; scpy(w->id, 64, r->id); scpy(w->name, 80, r->name); scpy(w->ver, 48, r->version); scpy(w->sort, 48, r->sortver); scpy(w->repo, 32, g_repo[s->repo].id);
    return s->nw < 60000;
}
static int own_cb(void *u, Rcpt *r) { Scan *s = u; u32 i; for (i = 0; i < r->nf; i++) { if (!(s->own_n & 511)) s->own = xrealloc(s->own, (s->own_n + 512) * 4); s->own[s->own_n++] = hash(r->f[i].path); } return 1; }
static int owned(Scan *s, const char *p) { u32 h = hash(p), i; for (i = 0; i < s->own_n; i++) if (s->own[i] == h) return 1; return 0; }

/* ---- the walk ---- */
static int within(const char *dir, const char *part)       /* is one of the drawers on the way called this? */
{
    u32 n = strlen(part); const char *p = strchr(dir, ':'); for (p = p ? p + 1 : dir; p; p = (p = strchr(p, '/')) ? p + 1 : 0) if (!cincmp(p, part, n) && (!p[n] || p[n] == '/')) return 1;
    return 0;
}
static int parts(const char *dir)                          /* what is in here is part of something else: drivers, plug-ins, texts */
{
    static const char *const D[] = {"Libs", "Devs", "Storage", "Printers", "Monitors", "Keymaps", "Locale", "Catalogs", "Fonts", "Eagleplayers", "DeliPlayers", "Players", "Plugins", "Modules", "Video Drivers", "Classes", "Datatypes", 0}; int i;
    for (i = 0; D[i]; i++) if (within(dir, D[i])) return 1;
    return 0;
}
static void later(Scan *s, const char *dir, int depth)
{
    if (!(s->nq & 63)) { s->q = xrealloc(s->q, (u32)(s->nq + 64) * sizeof *s->q); s->qd = xrealloc(s->qd, (u32)(s->nq + 64)); }
    s->q[s->nq] = xstrdup(dir); s->qd[s->nq++] = (u8)depth;
}
static int name_cb(void *u, const char *n, int kind)
{
    Scan *s = u; u32 l = strlen(n) + 2;
    if (s->bn + l > s->bcap) { s->bcap = s->bcap * 2 + 8192; s->b = xrealloc(s->b, s->bcap); }
    s->b[s->bn] = (char)('0' + kind); memcpy(s->b + s->bn + 1, n, l - 1); s->bn += l;
    return !broke();
}
static int os_file(const char *n)                          /* came with the system; Aminet has things of the same name */
{
    static const char *const N[] = {"calculator","clock","multiview","more","blanker","cmd","installer","installerlg","keyshow","instantprinter","initprinter","graphicdump","printfiles","hdtoolbox","hdinsttool","iconedit","preptool",
        "fixfonts","format","diskcopy","nofastmem","cli","shell","intellifont","rexxmast","setclock","fkey","crossdos","autopoint","clicktofront","exchange","noblitcursor","asyncwb","palette","font","input","locale","overscan","pointer","printer","printergfx",
        "printerps","screenmode","serial","sound","time","wbpattern","icontrol","workbench","reaction","mode-names","commandities","mousblanker","mouseblanker","notepad","memacs","dpat","mountdos","show","display","say","colors","presetpointer","meter","lacer","showconfig","addressbook","crate","setup","readme","install","uninstall","prefs","editor","view","viewer","play","player","copy","dir","find","start","game","demo","intro","main","menu","config","server","client",0};
    char t[40]; int i; squeeze(n, t, sizeof t); for (i = 0; N[i]; i++) if (!strcmp(N[i], t)) return 1; return 0;
}
static void drawer(Scan *s, const char *dir, int depth)
{
    char p[PATHN], t[64]; u32 i, l, nh = 0, hcap; u32 *info; const char *sep = dir[strlen(dir) - 1] == ':' ? "" : "/"; int k, part = parts(dir), sys = !cincmp(dir, s->sys, strlen(s->sys));
    s->bn = 0; if (!fs_list(dir, name_cb, s) || broke()) return;
    s->dirs++;
    for (i = 0; i < s->bn; i += strlen(s->b + i) + 1) { nh++; if (ends_ci(s->b + i, ".slave")) return; }      /* a WHDLoad game: nothing in here is a program of its own */
    for (hcap = 16; hcap < nh * 2; hcap *= 2) ;
    info = xalloc(hcap * 4);
    for (i = 0; i < s->bn; i += strlen(s->b + i) + 1) {
        char *n = s->b + i + 1; l = strlen(n); if (l < 6 || l > 63 || s->b[i] != '1' || !ends_ci(n, ".info")) continue;
        memcpy(t, n, l - 5); t[l - 5] = 0; { u32 h = hash(t) | 1, a = h & (hcap - 1); while (info[a]) a = (a + 1) & (hcap - 1); info[a] = h; }
    }
    for (i = 0; i < s->bn; i += strlen(s->b + i) + 1) {
        const char *n = s->b + i + 1; char kind = s->b[i]; int best = 0; u32 a, h;
        if (fmt(p, sizeof p, "%s%s%s", dir, sep, n) < 0 || strlen(p) > 230) continue;
        if (kind == '2') { if (depth < 9 && cicmp(n, "Trashcan") && cicmp(p, s->home)) later(s, p, depth + 1); continue; }
        if (kind != '1') continue;
        s->files++;
        if (!program_name(n)) continue;
        { const char *d = strrchr(n, '.'); if (d && !is_digit(d[1]) && cicmp(d, ".exe")) { if (!sys || (!is_alpha(*n) && !is_digit(*n))) continue; }      /* libraries count only where the system finds them */
          else if (part) continue; }
        l = squeeze(n, t, sizeof t); if (l < 3) continue;
        h = hash(t); for (k = s->kh[h % HB]; k; k = s->k[k].next) if (s->k[k].h == h && s->k[k].exact) best = k;
        if (!best && !strrchr(n, '.') && !os_file(n) && bare(t, l) >= 6) { u32 g = hash(t); for (k = s->kh[g % HB]; k; k = s->k[k].next) if (s->k[k].h == g && !best) best = k; }
        if (best) {
            Hit *z; if (!(s->nh & 31)) s->hit = xrealloc(s->hit, (u32)(s->nh + 32) * sizeof *s->hit);
            z = &s->hit[s->nh++]; memset(z, 0, sizeof *z); z->w = s->k[best].w; z->exact = s->k[best].exact; z->path = xstrdup(p);
        } else if (s->nc < 4000 && !os_file(n) && (!strrchr(n, '.') || is_digit(n[strlen(n) - 1]))) {
            h = hash(n) | 1; for (a = h & (hcap - 1); info[a] && info[a] != h; a = (a + 1) & (hcap - 1)) ;
            if (info[a]) { Cand *c; if (!(s->nc & 63)) s->c = xrealloc(s->c, (u32)(s->nc + 65) * sizeof *s->c);
                squeeze(n, t, sizeof t); c = &s->c[++s->nc]; c->h = hash(t); c->path = xstrdup(p); c->next = s->ch[c->h % HB]; s->ch[c->h % HB] = s->nc; }
        }
    }
    xfree(info);
}
static int is_program(const char *p) { u8 b[4]; File *f = f_open(p, 'r'); int ok; if (!f) return 0; ok = f_read(f, b, 4) == 4 && !b[0] && !b[1] && b[2] == 3 && b[3] == 0xf3; f_close(f); return ok; }

/* ---- Aminet: one pass over its list, looking every name up among the programs we saw ---- */
static int am_cb(void *u, u32 off, int d, const u8 *e)
{
    static const char *const NOT[] = {"mods/", "pix/", "docs/", "demo/", "driver/", "game/demo", "game/data", "game/patch", "dev/amos", "dev/basic", "misc/os4", 0};
    Scan *s = u; char t[64], n[44]; char *dot; int i, x; u32 l; const char *dir = g_ad[d].dir; (void)off;
    scpy(n, sizeof n, (const char *)e + 2); if (!(dot = strrchr(n, '.')) || (cicmp(dot, ".lha") && cicmp(dot, ".lzh"))) return !broke();
    *dot = 0;
    for (x = 1; x >= 0; x--) {
        l = squeeze(n, t, sizeof t); if (!x && bare(t, l) == l) break;
        if (strlen(t) < 4) break;
        for (i = s->ch[hash(t) % HB]; i; i = s->c[i].next) if (s->c[i].h == hash(t)) break;
        if (i) break;
    }
    if (x < 0 || strlen(t) < 4 || !i) return !broke();
    for (l = 0; NOT[l]; l++) if (!cincmp(dir, NOT[l], strlen(NOT[l]))) return 1;
    for (; i; i = s->c[i].next) if (s->c[i].h == hash(t)) {
        int a; for (a = 0; a < s->nam && s->am[a].c != i; a++) ;
        if (a == s->nam) { if (!(s->nam & 31)) s->am = xrealloc(s->am, (u32)(s->nam + 32) * sizeof *s->am); s->nam++; }
        else if (s->am[a].exact > x) continue;
        else if (s->am[a].exact == x) { s->am[a].many = 1; continue; }
        s->am[a].c = i; s->am[a].exact = (u8)x; s->am[a].many = 0; fmt(s->am[a].path, 64, "%s/%s", dir, (const char *)e + 2);
    }
    return !broke();
}

/* What a program says of itself and what its package says are not always the same kind of number: "1.04" against "1.04b",
 * 5.1 against a date, 39.3 against 2.9. An update is only offered when there is no doubt. */
static int versions(const char *pack, const char *have)    /* 1 the package is newer, 0 the same, -1 older, 2 no telling */
{
    char a[48]; u32 x, y, i = 0; const char *p = pack; int c;
    if (!*pack || !*have || ver_unknown(pack)) return 2;
    if (lc(*p) == 'v') p++;
    if (!is_digit(*p)) return 2;
    while ((is_digit(p[i]) || (p[i] == '.' && is_digit(p[i + 1]))) && i < 47) { a[i] = p[i]; i++; } a[i] = 0;
    x = to_u32(p); y = to_u32(have); if (x > y + 10 || y > x + 10) return 2;
    if (!ver_cmp(a, have)) return 0;                       /* the same number, and only the package adds "b", "beta" or a date */
    c = ver_cmp(p, have); return c > 0 ? 1 : c < 0 ? -1 : 0;
}

/* ---- found.txt ---- */
static int parse(char *l, Found *f)
{
    char *v[9]; int i; for (i = 0; i < 9; i++) { v[i] = l; if (i < 8) { if (!(l = strchr(l, '\t'))) return 0; *l++ = 0; } }
    memset(f, 0, sizeof *f); f->flag = v[0][0]; scpy(f->repo, 32, v[1]); scpy(f->id, 64, v[2]); scpy(f->have, 48, v[3]); scpy(f->ver, 48, v[4]); scpy(f->name, 80, v[5]); f->kb = to_u32(v[6]); scpy(f->desc, 100, v[7]); scpy(f->path, PATHN, v[8]);
    return f->id[0] && f->path[0];
}
static void here(const Found *f, char *o) { if (!strcmp(f->repo, "aminet")) am_id(f->id, o, 64); else scpy(o, 64, f->id); }     /* the name it would be installed under */
static int each(int (*cb)(void *, const Found *), void *u, int all)
{
    char p[PATHN], *t = fs_load(home(p, "found.txt"), 0, 1u << 20), *l, *e; int go = 1; Found *f; if (!t) return 1;
    f = xalloc(sizeof *f);
    for (l = t; go && (e = strchr(l, '\n')); l = e + 1) {
        char id[64]; Rcpt *r; *e = 0; if (!parse(l, f)) continue;
        if (!all) {
            if (f->flag != '+' || !fs_assign_ok(f->path) || fs_kind(f->path) != 1) continue;
            here(f, id); if ((r = rc_load(id))) { rc_free(r); continue; }
        }
        go = cb(u, f);
    }
    xfree(f); xfree(t); return go;
}
int found_each(int (*cb)(void *, const Found *), void *u) { return each(cb, u, 0); }
static int put(File *f, const Found *x) { char *b = xalloc(800); int n = fmt(b, 800, "%c" TAB "%s" TAB "%s" TAB "%s" TAB "%s" TAB "%s" TAB "%u" TAB "%s" TAB "%s\n", x->flag, x->repo, x->id, x->have, x->ver, x->name, x->kb, x->desc, x->path), ok = n > 0 && f_write(f, b, (u32)n); xfree(b); return ok; }
static void flat(char *s) { for (; *s; s++) if (*s == '\t' || *s == '\n') *s = ' '; }
typedef struct { File *f; const char *id, *path; char flag; int ok, hits, keep; } Re;
static int re_cb(void *u, const Found *f) { Re *r = u; Found *c; char n[64]; if (r->keep && f->flag == '+') return 1; c = xalloc(sizeof *c); *c = *f; here(f, n); if (r->id && (!cicmp(r->id, f->id) || !cicmp(r->id, n)) && (!r->path || !cicmp(r->path, f->path))) { c->flag = r->flag; r->hits++; } r->ok &= put(r->f, c); xfree(c); return 1; }
static int swap_in(void) { char p[PATHN], q[PATHN]; home(p, "found.new"); home(q, "found.txt"); if (fs_kind(q) && !fs_delete(q)) return 0; return fs_rename(p, q); }
int found_mark(const char *id, const char *path, char flag)    /* how many it applied to */
{
    char p[PATHN]; Re r; memset(&r, 0, sizeof r); if (!(r.f = f_open(home(p, "found.new"), 'w'))) return 0;
    r.id = id; r.path = path; r.flag = flag; r.ok = 1; each(re_cb, &r, 1); r.ok &= f_close(r.f);
    return r.ok && r.hits && swap_in() ? r.hits : (fs_kind(p) ? fs_delete(p) : 0, 0);
}
typedef struct { const char *id; Found *f; int n; } Get;
static int get_cb(void *u, const Found *f) { Get *g = u; char n[64]; here(f, n); if (!cicmp(g->id, f->id) || !cicmp(g->id, n)) { if (!g->n++) *g->f = *f; } return 1; }
int found_get(const char *id, Found *f) { Get g; if (!cincmp(id, "aminet:", 7)) id += 7; g.id = id; g.f = f; g.n = 0; found_each(get_cb, &g); return g.n; }
typedef struct { const char *path; int no; } Not;
static int not_cb(void *u, const Found *f) { Not *n = u; if (f->flag != '+' && !cicmp(f->path, n->path)) n->no = 1; return 1; }
static int refused(const char *path) { Not n; n.path = path; n.no = 0; if (!o_all) each(not_cb, &n, 1); return n.no; }

/* ---- saying it ---- */
int found_state(const Found *f, char *ver, u32 n)          /* 1 a newer one is available, 0 the same, -1 yours is newer, 2 cannot be compared */
{
    const char *sort = 0; Pkg *p = 0; int r = 2;
    if (strcmp(f->repo, "aminet")) { int x = repo_index(f->repo); p = x >= 0 ? cat_find(x, f->id) : 0; scpy(ver, n, p ? p->version : ""); if (p) sort = p->sortver[0] ? p->sortver : p->version; }
    else { scpy(ver, n, f->ver); sort = f->ver; }
    if (sort) r = versions(sort, f->have);
    pkg_free(p); return r;
}
typedef struct { int want, n, tot[4]; } Say;
static int say_cb(void *u, const Found *f)
{
    static const char *const H[4] = {"A newer version is available:", "Up to date:", "Newer than the package:", "Cannot tell which version:"}; Say *s = u; char v[48]; int st = found_state(f, v, sizeof v), k = st == 1 ? 0 : !st ? 1 : st < 0 ? 2 : 3; char id[72];
    if (k != s->want) return 1;
    if (!s->n++) out("\n%s\n", tr(H[k]));
    s->tot[k]++; here(f, id);
    out("  %-22s %s%s%s%s\n      %s\n", id, f->have, T(!k ? " -> " : k == 3 ? f->have[0] ? ", the package is " : "the package is " : ""), T(!k || k == 3 ? (v[0] && !ver_unknown(v) ? v : "without one too") : ""), T(!strcmp(f->repo, "aminet") ? "  (Aminet)" : ""), f->path);
    return !broke();
}
static int say(void)
{
    Say s; int i; memset(&s, 0, sizeof s); for (i = 0; i < 4; i++) { s.want = i; s.n = 0; found_each(say_cb, &s); }
    i = s.tot[0] + s.tot[1] + s.tot[2] + s.tot[3];
    if (!i) { out("\nNothing was found that your sources or Aminet have too.\n"); return 0; }
    out("\nPrograms you installed yourself: %u. With a newer version: %u.\n", i, s.tot[0]);
    if (!g_ui) out("  " CMD " adopt <name>     let " APP " look after it, and bring it up to date\n  " CMD " ignore <name>    it is something else: do not list it\n");
    else out("They are under Installed. Pick one there to let " APP " look after it or bring it up to date. Nothing has been changed.\n");
    return i;
}

/* ---- the command ---- */
static int vol_cb(void *u, const char *v) { Scan *s = u; if (cincmp(v, "RAM", 3)) later(s, v, 0); return 1; }
static void tell(Scan *s, const char *dir) { char t[60]; if (!g_ui) return; fmt(t, sizeof t, T("\1Looking through your disks: %u files so far"), s->files); (void)dir; ui_progress(t, s->nq ? 100 - (u32)(s->nq > 95 ? 95 : s->nq) : 100); }
int c_find(char **w, int n)
{
    Scan *s = xalloc(sizeof *s); int i, k, rc = 0, asked = 0, left = 0, amerr = 0; char p[PATHN], v[48]; File *f; Re keep;
    for (s->repo = 0; s->repo < g_nrepo; s->repo++) cat_each(s->repo, want_cb, s);
    for (k = 1; k >= 0; k--) for (i = 0; i < s->nw; i++) { key(s, i, s->w[i].id, k); key(s, i, s->w[i].name, k); }
    if (!s->nw && !am_open()) { out("There is no package list yet, so there is nothing to compare your programs with.%s\n", T(g_ui ? " Click Refresh list first." : " Run: " CMD " update")); xfree(s); return 5; }
    fs_canon("SYS:", s->sys, PATHN); rc_each(own_cb, s); fs_canon(home(p, "%s", ""), s->home, PATHN); { u32 l = strlen(s->home); if (l && s->home[l - 1] == '/') s->home[l - 1] = 0; }
    for (i = 0; i < n; i++) { if (!fs_assign_ok(w[i]) || fs_kind(w[i]) != 2 || !fs_canon(w[i], p, PATHN)) { out("%s is not a drawer or disk on this Amiga.\n", w[i]); return 5; } later(s, p, 0); }
#ifdef FAULTS
    if (!n && fs_kind(home(p, "onlysys")) == 1) { fs_canon("SYS:", p, PATHN); later(s, p, 0); } else
#endif
    if (!n) { fs_volumes(vol_cb, s); if (!s->nq) { fs_canon("SYS:", p, PATHN); later(s, p, 0); } }
    out("Looking for programs you installed yourself on "); for (i = 0; i < s->nq; i++) out("%s%s", i ? ", " : "", s->q[i]); out("\n");
    while (s->nq && !broke()) {
        char *d = s->q[--s->nq]; int dp = s->qd[s->nq]; drawer(s, d, dp); if (!(s->dirs & 15)) tell(s, d); xfree(d);
    }
    if (broke()) { out("Stopped. What was found before stays as it was.\n"); return 5; }
    out("%u files in %u drawers looked at.\n", s->files, s->dirs);
    for (i = 0; i < s->nw; i++) {                          /* the well-known ones, by the file that gives them away */
        const char *at = on_system(s->w[i].id, v, sizeof v); Hit *z; if (!at || !fs_canon(at, p, PATHN)) continue;
        for (k = 0; k < n; k++) { char q[PATHN]; fs_canon(w[k], q, PATHN); if (!cincmp(p, q, strlen(q))) break; }
        if (n && k == n) continue;
        for (k = 0; k < s->nh && cicmp(s->hit[k].path, p); k++) ;
        if (k < s->nh) continue;
        if (!(s->nh & 31)) s->hit = xrealloc(s->hit, (u32)(s->nh + 32) * sizeof *s->hit);
        z = &s->hit[s->nh++]; memset(z, 0, sizeof *z); z->w = i; z->exact = 1; z->path = xstrdup(p);
    }
    if (!(f = f_open(home(p, "found.new"), 'w'))) { out("The disk " APP " is on cannot be written to.\n"); return 10; }
    memset(&keep, 0, sizeof keep); keep.f = f; keep.ok = keep.keep = 1; if (!o_all) each(re_cb, &keep, 1);      /* ALL: also what was ruled out before */
    for (i = 0; i < s->nh; i++) {
        Hit *z = &s->hit[i]; if (!is_program(z->path) || owned(s, z->path) || refused(z->path)) { z->w = -1; continue; }
        file_ver(z->path, leaf(z->path), z->have, sizeof z->have);
    }
    for (i = 0; i < s->nw && keep.ok; i++) {               /* several copies: the newest one, then the best name, then the shortest way there */
        int b = -1, more = 0; Found *x;
        for (k = 0; k < s->nh; k++) {
            Hit *z = &s->hit[k], *y = b >= 0 ? &s->hit[b] : 0; int d; if (z->w != i) continue;
            if (!y) { b = k; continue; }
            more++; d = !z->have[0] || !y->have[0] ? (z->have[0] != 0) - (y->have[0] != 0) : ver_cmp(z->have, y->have); if (!d) d = z->exact - y->exact; if (!d) d = strlen(z->path) < strlen(y->path);
            if (d > 0) b = k;
        }
        if (b < 0) continue;
        x = xalloc(sizeof *x); x->flag = '+'; scpy(x->repo, 32, s->w[i].repo); scpy(x->id, 64, s->w[i].id); scpy(x->have, 48, s->hit[b].have); scpy(x->ver, 48, s->w[i].ver); scpy(x->name, 80, s->w[i].name); scpy(x->path, PATHN, s->hit[b].path);
        keep.ok &= put(f, x); xfree(x);
    }
    if (s->nc && am_open()) {
        out("Comparing %u other programs with Aminet's list...\n", s->nc); if (g_ui) ui_progress(T("\1Comparing with Aminet's list"), 50);
        am_scan(32, g_ad[g_nad - 1].end, ""); while (am_step(65536, am_cb, s)) ; am_release();
        for (i = 0; i < s->nam && keep.ok && !broke(); i++) {
            const char *at = s->c[s->am[i].c].path; Pkg *q; Found *x; char h[48]; int c;
            if (s->am[i].many || !is_program(at) || owned(s, at) || refused(at)) continue;
            for (k = 0; k < i; k++) if (!s->am[k].many && !strcmp(s->am[k].path, s->am[i].path)) break;
            if (k < i) continue;                           /* a second copy of the same thing */
            file_ver(at, leaf(at), h, sizeof h); if (!h[0]) continue;      /* no version, so nothing could be said about it */
            if (amerr || asked >= 200 || !net_there()) { left++; continue; }
            if (g_ui) { char t[60]; fmt(t, sizeof t, T("\1Asking Aminet about %s"), leaf(at)); ui_progress(t, (u32)i * 100 / (u32)s->nam); }
            asked++; if (!(q = am_pkg(s->am[i].path))) { amerr = 1; left++; continue; }
            c = q->block[0] || q->data ? 2 : versions(q->version, h);
            if (!c || c == 1) { x = xalloc(sizeof *x); x->flag = '+'; scpy(x->repo, 32, "aminet"); scpy(x->id, 64, s->am[i].path); scpy(x->have, 48, h); scpy(x->ver, 48, ver_unknown(q->version) ? "" : q->version); scpy(x->name, 80, q->name); scpy(x->path, PATHN, at); x->kb = text_kb(q->asize); scpy(x->desc, 100, q->desc); flat(x->ver); flat(x->desc); keep.ok &= put(f, x); xfree(x); }
            pkg_free(q);
        }
        if (left && !broke()) out("%u more look like files on Aminet, but %s.\n", left, T(asked >= 200 ? "that is enough for one go" : "it could not be asked about them. Try again when the Amiga is online"));
    } else if (s->nc) out("With Aminet's list " APP " could recognise more%s.\n", T(g_ui ? ": fetch it on the Aminet tab, then look again" : ". Run: " CMD " aminet get"));
    keep.ok &= f_close(f); if (g_ui) ui_progress(0, 0);
    if (broke()) { fs_delete(home(p, "found.new")); out("Stopped. What was found before stays as it was.\n"); return 5; }
    if (!keep.ok || !swap_in()) { out("What was found could not be saved.\n"); return 10; }
    for (i = 0; i < s->nh; i++) xfree(s->hit[i].path);
    for (i = 1; i <= s->nc; i++) xfree(s->c[i].path);
    xfree(s->hit); xfree(s->c); xfree(s->k); xfree(s->w); xfree(s->own); xfree(s->q); xfree(s->qd); xfree(s->b); xfree(s->am); xfree(s);
    say();
    return rc;
}
int c_ignore(char **w, int n)
{
    int i, rc = 0;
    for (i = 0; i < n; i++) { const char *id = !cincmp(w[i], "aminet:", 7) ? w[i] + 7 : w[i]; if (found_mark(id, 0, '-')) out("%s is left out from now on.\n", w[i]); else { out(APP " has not found anything called %s.\n", w[i]); rc = 5; } }
    return rc;
}
