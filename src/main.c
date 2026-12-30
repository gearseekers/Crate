/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
/* main.c - the commands */
#include "app.h"
static const char verstag[] __attribute__((used)) = "$VER: " APP " " VERSION " (" VERDATE ") " AUTHOR;
static int o_force, o_keep;

static const char HELP[] =
APP " " VERSION " - a package manager for AmigaOS 3.x\nBy " AUTHOR "\n\n"
"  " CMD " setup [TO <drawer>]       install " APP " itself\n"
"  " CMD " window                    open the window\n"
"  " CMD " update                    get the latest package lists\n"
"  " CMD " search [words] [ALL]      find packages\n"
"  " CMD " info <package>            details\n"
"  " CMD " install <package>...      install, with whatever it needs\n"
"  " CMD " install <package> TO <drawer>   put it in a drawer you choose\n"
"  " CMD " upgrade [package]...      bring installed packages up to date\n"
"  " CMD " remove <package>...       remove, putting back what it replaced\n"
"  " CMD " news <package>            what is new in it\n"
"  " CMD " needs <package or file>   which libraries it uses that are not here, and get them\n"
"  " CMD " tidy                      remove what came along with something that is gone\n"
"  " CMD " undo                      take back the last change\n"
"  " CMD " back <package>            go back to the version before\n"
"  " CMD " hold|release <package>    leave it out of upgrades, or not\n"
"  " CMD " repair [package]          put back missing or damaged files\n"
"  " CMD " open <package>            start it, or open its drawer\n"
"  " CMD " find [drawer]...          find programs you installed yourself\n"
"                                  (ALL: also those you ignored)\n"
"  " CMD " adopt <name>              look after one of those, and update it\n"
"  " CMD " ignore <name>             that one is something else\n"
"  " CMD " forget <package>          stop looking after it; its files stay\n"
"  " CMD " aminet [words]            search all of Aminet\n"
"  " CMD " list                      what is installed\n"
"  " CMD " files <package>           which files it put where\n"
"  " CMD " owner <file>              which package a file came from\n"
"  " CMD " verify [package]          check installed files for damage\n"
"  " CMD " clean                     delete kept downloads (ALL: earlier versions too)\n"
"  " CMD " drawer [<drawer>]         where programs are installed\n"
"  " CMD " downloads [<drawer>]      where music, pictures and documents go\n"
"  " CMD " pictures [ON|OFF]         show pictures of packages, or not\n"
"  " CMD " github <address> [word]   follow a project on GitHub\n"
"  " CMD " github search [words]     look for Amiga projects there\n"
"  " CMD " check                     are there newer versions?\n"
"  " CMD " notify [ON|OFF]           look for them when the Amiga starts, or not\n"
"  " CMD " save <file>               write down what you installed, and from where\n"
"  " CMD " restore <file>            bring that back, on this Amiga or another\n"
"  " CMD " language [name]           which language " APP " speaks (AUTO: the Amiga's own)\n"
"  " CMD " report [what happened]    send us a problem report; it shows what it sends and asks first\n"
"  " CMD " suggest <package> [why]   tell us about one our own source should have\n"
"                                   (both: end with FROM <e-mail> if you would like an answer)\n"
"  " CMD " repo                      your package sources, first one wins\n"
"  " CMD " repo add <name> <address> <key>\n"
"  " CMD " repo remove|up|down <name>    " CMD " repo official (brings back the preset ones)\n\n"
"  Use repo:package to choose a source. Options: YES (do not ask), DRYRUN (only show),\n"
"  FORCE (install over a hand-installed copy, or remove what others need),\n"
"  INSTALLER (run a program's own installer without asking).\n";

static const char *vs(const char *v) { return ver_unknown(v) ? "" : v; }
static const char *pv(const Pkg *p) { return ends_ci(p->name, p->version) ? "" : vs(p->version); }   /* not "MUI 3.8 3.8" */
static const char *sv(const char *sort, const char *v) { return sort[0] ? sort : v; }
static void kb(u32 n, char *o) { if (n >= 1024u * 1024u) fmt(o, 16, "%u.%u MB", n >> 20, ((n & 0xfffff) * 10) >> 20); else fmt(o, 16, "%u KB", (n + 1023) >> 10); }

/* ---- finding installed things ---- */
typedef struct { const char *what, *min, *skip; char hit[64], ver[48]; int held; } Sat;
static int sat_cb(void *u, Rcpt *r)
{
    Sat *s = u; u32 i; int m = !strcmp(r->id, s->what);
    for (i = 0; i < r->np && !m; i++) m = !cicmp(r->prov[i], s->what);
    if (!m) return 1;
    scpy(s->hit, 64, r->id); scpy(s->ver, 48, sv(r->sortver, r->version)); s->held = r->held;
    return 0;
}
static int installed(const char *what, Sat *s) { memset(s, 0, sizeof *s); s->what = what; rc_each(sat_cb, s); return s->hit[0] != 0; }
typedef struct { Rcpt *r; char by[200]; int n; } Need;
static int need_cb(void *u, Rcpt *x)
{
    Need *n = u; u32 i, j;
    if (!strcmp(x->id, n->r->id)) return 1;
    for (i = 0; i < x->nd + x->nu; i++) {
        const char *w = i < x->nd ? x->dep[i] : x->use[i - x->nd]; int m = !strcmp(w, n->r->id);
        for (j = 0; j < n->r->np && !m; j++) m = !cicmp(w, n->r->prov[j]);
        if (m) { u32 l = strlen(n->by); fmt(n->by + l, sizeof n->by - l, "%s%s", l ? ", " : "", x->id); n->n++; break; }
    }
    return 1;
}

/* ---- update, search, info ---- */
int c_update(void)
{
    int r, bad = 0;
    gh_full = 0;
    for (r = 0; r < g_nrepo; r++) if (!repo_update(r)) bad++;
    if (!am_update(0)) bad++;
    if (!g_nrepo) out("There are no repositories. Add one with: " CMD " repo add\n");
    return bad ? 10 : 0;
}
static int have_cat(void)
{
    int r; for (r = 0; r < g_nrepo; r++) { u32 n; cat_serial(r, &n); if (n) return 1; }
    out("No package list yet. Run: " CMD " update\n");
    return 0;
}
typedef struct { char **w; int nw, r, hits, hidden; } Srch;
static int srch_cb(void *u, const Rec *c)
{
    Srch *s = u; int i, k; char d[52], z[16]; Sat in;
    for (i = 0; i < s->nw; i++) if (!has_ci(c->id, s->w[i]) && !has_ci(c->name, s->w[i]) && !has_ci(c->desc, s->w[i]) && !has_ci(c->category, s->w[i])) return 1;
    if (!c->ok && !o_all) { s->hidden++; return 1; }
    for (k = 0; k < s->r; k++) { Pkg *p = cat_find(k, c->id); if (p) { pkg_free(p); break; } }
    i = installed(c->id, &in) && !strcmp(in.hit, c->id);
    if (!scpy(d, sizeof d - 9, c->desc)) memcpy(d + 39, "...", 4);
    z[0] = 0; if (c->size) kb(c->size, z);
    if (k < s->r) { char q[100]; fmt(q, sizeof q, "%s:%s", g_repo[s->r].id, c->id); out("%c %-16s %-10s %7s  %s\n", i ? '*' : ' ', q, vs(c->version), z, d); }
    else out("%c %-16s %-10s %7s  %s%s\n", i ? '*' : ' ', c->id, vs(c->version), z, d, T(c->ok ? "" : " (not for this Amiga)"));
    s->hits++;
    return 1;
}
static int c_search(char **w, int n)
{
    Srch s; int r; memset(&s, 0, sizeof s); s.w = w; s.nw = n;
    if (!have_cat()) return 5;
    for (r = 0; r < g_nrepo; r++) { s.r = r; cat_each(r, srch_cb, &s); }
    if (broke()) { out("Stopped.\n"); return 5; }
    out("%s%u found%s.", s.hits ? "\n" : "", s.hits, T(s.hits ? " (* = installed)" : ""));
    if (s.hidden) out(" %u more cannot run on this Amiga; add ALL to see them.", s.hidden);
    out("\n");
    return s.hits ? 0 : 5;
}
static int notfound(const char *id)
{
    if (have_cat()) out("There is no package called %s. Try: " CMD " search %s\n", id, strchr(id, ':') ? strchr(id, ':') + 1 : id);
    return 0;
}
static int aminet_info(const char *path)
{
    ARec r; char why[200], *t; u32 off;
    if (!am_open()) { out("Aminet's list has not been fetched yet. Run: " CMD " aminet get\n"); return 5; }
    off = am_find(path); if (!off || !am_rec(off, &r)) { am_release(); out("Aminet has no file called %s.\n", path); return 5; }
    am_release();
    t = am_readme(&r, why, sizeof why);
    if (!t) { out("Its readme could not be fetched: %s.\n", why); return 5; }
    { char *l = t, *e; for (; *l && !broke(); l = e + 1) { char *c; if (!(e = strchr(l, '\n'))) e = l + strlen(l); { char k = *e; *e = 0; for (c = l; *c; c++) if ((u8)*c < 32 || ((u8)*c > 126 && (u8)*c < 160)) *c = ' '; out("%s\n", *l || !g_ui ? l : " "); if (!k) break; } } }
    xfree(t);
    return 0;
}
static int c_info(const char *id)
{
    Pkg *p; Rcpt *r; const char *why, *s; char b[16], v[40]; int i; u32 col = 0;
    if (!cincmp(id, "aminet:", 7)) return aminet_info(id + 7);
    p = find_pkg(id);
    if (!p) { notfound(id); return 5; }
    kb(p->size, b);
    out("%s %s  (%s, from %s)\n\n  ", p->name, pv(p), p->id, g_repo[p->repo].id);
    for (s = p->desc; *s;) { u32 n = 0; while (s[n] && s[n] != ' ') n++; if (col && col + n + 1 > 72) { out("\n  "); col = 0; } if (n) { char w[80]; u32 m = n > 79 ? 79 : n; memcpy(w, s, m); w[m] = 0; out("%s%s", col ? " " : "", w); col += m + 1; s += m; } while (*s == ' ') s++; }
    out("\n\n  Category   %s\n  Download   %s, %s\n", p->category, b, T(p->nurl ? p->url[0] : "none"));
    if (p->ndep) { out("  Needs      "); for (i = 0; i < p->ndep; i++) out("%s%s%s%s", i ? ", " : "", p->dep[i].id, p->dep[i].min[0] ? " " : "", p->dep[i].min); out("\n"); }
    if (p->nconf) { out("  Clashes    "); for (i = 0; i < p->nconf; i++) out("%s%s", i ? ", " : "", p->conf[i]); out("\n"); }
    if ((r = rc_load(p->id))) { out(r->nf == 1 ? "  Installed  %s, %u file%s%s\n" : "  Installed  %s, %u files%s%s\n", T(ver_unknown(r->version) ? "yes" : r->version), r->nf, T(r->into[0] ? ", in " : ""), r->into); rc_free(r); }
    else if (on_system(p->id, v, sizeof v)) out("  Installed  by hand%s%s\n", T(v[0] ? ", version " : ""), v);
    if ((why = cannot_run(p))) out("\n  It cannot be installed: %s.\n", why);
    pkg_free(p);
    return 0;
}

/* ---- install ---- */
typedef struct { Pkg *p; int autoinst; char *to; } Job;     /* to: the drawer it was in, when a setup is brought back */
#define MAXJOB 300
typedef struct { Job j[MAXJOB]; int n; char seen[MAXJOB][64]; int ns, go; } Jobs;      /* go: one that fails does not stop the others */
static int planned(Jobs *q, const char *what, const char *min)
{
    int i, k;
    for (i = 0; i < q->n; i++) {
        Pkg *p = q->j[i].p; int m = !strcmp(p->id, what);
        for (k = 0; k < p->nprov && !m; k++) m = !cicmp(p->prov[k], what);
        if (m && (!min[0] || ver_cmp(sv(p->sortver, p->version), min) >= 0)) return 1;
    }
    return 0;
}
static int add_job(Jobs *q, Pkg *p, int autoinst, int depth)      /* takes p; what it needs goes first */
{
    int i; const char *why = cannot_run(p); char v[40]; Sat s;
    for (i = 0; i < q->ns; i++) if (!strcmp(q->seen[i], p->id)) { pkg_free(p); return 1; }
    if (why) { out("%s cannot be installed: %s.\n", p->name, why); pkg_free(p); return 0; }
    if (q->ns == MAXJOB || depth > 20) { out("%s needs too many other packages.\n", p->name); pkg_free(p); return 0; }
    scpy(q->seen[q->ns++], 64, p->id);
    for (i = 0; i < p->nconf; i++) if (installed(p->conf[i], &s) && strcmp(s.hit, p->id)) { out("%s cannot be installed next to %s. Remove that first.\n", p->name, s.hit); pkg_free(p); return 0; }
    for (i = 0; i < p->ndep; i++) {
        const Dep *d = &p->dep[i]; const char *at; Pkg *x;
        if (planned(q, d->id, d->min)) continue;
        if (installed(d->id, &s) && (!d->min[0] || ver_unknown(s.ver) || ver_cmp(s.ver, d->min) >= 0)) continue;
        if (s.hit[0] && s.held) { out("%s needs %s %s or newer, and you hold it at %s. To let it be upgraded: " CMD " release %s\n", p->name, s.hit, d->min, s.ver, s.hit); pkg_free(p); return 0; }
        if (!s.hit[0] && (at = on_system(d->id, v, sizeof v))) {
            if (!d->min[0] || !v[0] || ver_cmp(v, d->min) >= 0) { out("%s needs %s: you already have %s%s%s, so that is left alone.\n", p->name, d->id, at, v[0] ? " " : "", v); continue; }
            out("%s needs %s %s or newer, and yours (%s) is %s.\nUpdate it yourself, or let " APP " replace it with: " CMD " install %s FORCE\n", p->name, d->id, d->min, at, v, d->id);
            pkg_free(p); return 0;
        }
        x = find_pkg(d->id);
        if (x && cannot_run(x)) { Pkg *y = find_provider(d->id); if (y) { pkg_free(x); x = y; } }
        if (!x) x = find_provider(d->id);
        if (!x) { out("%s needs %s, which none of your repositories have.\n", p->name, d->id); pkg_free(p); return 0; }
        if (d->min[0] && ver_cmp(sv(x->sortver, x->version), d->min) < 0) { out("%s needs %s %s or newer, but only %s is available.\n", p->name, d->id, d->min, x->version); pkg_free(x); pkg_free(p); return 0; }
        if (!add_job(q, x, 1, depth + 1)) { out("(needed by %s)\n", p->name); pkg_free(p); return 0; }
    }
    if (need_tls(p) && !has_tls() && strcmp(p->id, "amissl") && !planned(q, "amissl", "")) {      /* its site is a secure one, so AmiSSL goes first. Not as "needed by": it is worth keeping */
        Pkg *x = find_pkg("amissl"); int ok = x && !need_tls(x) && !cannot_run(x);
        if (!ok) { pkg_free(x); out("%s is on a secure (https) site, and that takes AmiSSL%s.\n", p->name, T(sys_cpu() < 20 ? ", which needs a 68020 or better" : ". It is on Aminet, in util/libs")); pkg_free(p); return 0; }
        if (!add_job(q, x, 0, depth + 1)) { pkg_free(p); return 0; }
        out("%s is on a secure (https) site. That takes AmiSSL, so it comes first.\n", p->name);
    }
    if (q->n == MAXJOB) { pkg_free(p); return 0; }
    q->j[q->n].p = p; q->j[q->n++].autoinst = autoinst;
    return 1;
}
static void show_script(const char *what, char *t)
{
    char *e; if (!t) return;
    out("    %s, it runs:\n", what);
    for (; (e = strchr(t, '\n')); *e = '\n', t = e + 1) { *e = 0; out("      %s\n", t); }
}
int download(Pkg *p, char *to)
{
    char part[PATHN], hx[65], why[200], s[25]; int i;
    if (p->aminet) {
        i = am_fetch(p->apath, home(to, "cache/fromaminet"), 512u << 20, why, sizeof why);
        if (!i) { out("  %s could not be downloaded: %s.\n", p->name, why); return 0; }
        if (i == 2) out("  Fetched from Aminet's own site (certificate checked).\n");
        return 1;
    }
    if (p->tls) {                                         /* no checksum anywhere: the site itself has to prove who it is, and what came is what is written down */
        home(to, "cache/nosum"); if (fs_kind(to) == 1) fs_delete(to);
        if (!http_get(p->url[0], to, p->size, p->size, GH_STRICT(p->url[0]), why, sizeof why)) { out("  %s could not be downloaded: %s.\n", p->name, why); return 0; }
        return sha256_file(to, p->sha);
    }
    memcpy(s, p->sha, 24); s[24] = 0;
    home(to, "cache/%s", s); home(part, "cache/part");
    if (fs_kind(to) == 1 && sha256_file(to, hx) && !strcmp(hx, p->sha)) return 1;
    for (i = 0; i < p->nurl; i++) {
        if (!http_get(p->url[i], part, p->size, p->size ? p->size : 512u << 20, 0, why, sizeof why)) { out("  %s: %s.\n", p->url[i], why); continue; }
        if (!sha256_file(part, hx) || strcmp(hx, p->sha)) { out("  REFUSED: the file from %s is not the one in the catalogue (wrong checksum).\n", p->url[i]); fs_delete(part); continue; }
        if (fs_kind(to)) fs_delete(to);
        if (fs_rename(part, to)) return 1;
    }
    out("  %s could not be downloaded.\n", p->name);
    return 0;
}
/* Where does it go? In this order: where it is already, where the user says, next to what it adds to, the usual drawer. */
int place(Pkg *p, const Rcpt *r, const char *choice)      /* 0 = cannot be done, and said why */
{
    int w = plan_where(p), i; char c[PATHN]; const char *usual = p->data ? g_downloads : p->hasrec && r ? "SYS:Programs" : g_programs;
    p->into[0] = 0;
    if (w != W_FREE) return 1;
    if (p->over[0] && !r) usual = g_programs;              /* only somewhere to reckon from: plan.c works out where it really is */
    else if (r && r->into[0]) usual = r->into; else if (!r && choice[0]) usual = choice;
    else if (!r && p->hasrec) for (i = 0; i < p->ndep; i++) { Rcpt *d = rc_load(p->dep[i].id); if (d && d->into[0] && strcmp(d->into, g_programs)) { scpy(p->into, PATHN, d->into); usual = p->into; } rc_free(d); }
    if (!fs_assign_ok(usual)) { out("%s is in %s, and that disk is not there. Nothing was changed.\n", p->name, usual); return 0; }
    if (!fs_canon(usual, c, PATHN) || fs_kind(c) == 1) { out("%s is not a drawer that can be used.\n", usual); return 0; }
    scpy(p->into, PATHN, c);
    return 1;
}
u32 text_kb(const char *s)                         /* Aminet's "31K", "1.3M" */
{
    u32 n = to_u32(s), f = 0; const char *q = s; while (is_digit(*q)) q++;
    if (*q == '.') { f = is_digit(q[1]) ? (u32)(q[1] - '0') : 0; for (q++; is_digit(*q); q++) ; }
    return lc(*q) == 'm' ? n * 1024 + f * 102 : lc(*q) == 'g' ? n << 20 : lc(*q) == 'k' ? n + (f > 4) : 1;
}
static void room(const char *drawer, char *o)             /* "CaffeineOS: has 1.2 GB free" */
{
    char v[64]; const char *c = strchr(drawer, ':'); u32 f, l = c ? (u32)(c - drawer) + 1 : 0;
    o[0] = 0; if (!l || l >= sizeof v) return;
    memcpy(v, drawer, l); v[l] = 0; if ((f = fs_free_kb(v)) == 0xffffffffu) return;      /* the drawer itself may not be there yet */
    if (f >= 1u << 20) fmt(o, 100, T("%s has %u.%u GB free"), v, f >> 20, ((f & 0xfffff) * 10) >> 20); else if (f >= 1024) fmt(o, 100, T("%s has %u MB free"), v, f >> 10); else fmt(o, 100, T("%s has %u KB free"), v, f);
}
int g_movable;                                            /* the window offers "Change drawer" while asking */
static char o_to[PATHN]; int o_inst;                       /* run a program's own installer without asking */
static char g_overver[48];                                /* the version of the copy being taken on */
static int g_more;                                        /* this run adds what the one before turned out to need */
static int run_jobs(Jobs *q);
static int needs_cb(void *u, Pkg *p, const char *by) { Jobs *q = u; int n0 = q->n, s0 = q->ns; (void)by; if (add_job(q, p, 1, 0)) return 1; while (q->n > n0) pkg_free(q->j[--q->n].p); while (q->ns > s0) q->seen[--q->ns][0] = 0; return 0; }
/* Whatever was just unpacked, or looked at, may use libraries that are not here: say so, and offer them. Those may need others. */
static int fetch_needs(int all, int file)
{
    int rc = 0, i, round, got = 0; char *keep; if (!needs_count() || broke()) { needs_drop(); return 0; }
    keep = xstrdup(o_to);
    for (round = 0; round < 5 && !rc && !broke(); round++) {
        Jobs *q = xalloc(sizeof *q); q->go = 1;
        if (!needs_list(needs_cb, q, all)) { xfree(q); break; }
        if (file) for (i = 0; i < q->n; i++) q->j[i].autoinst = 0;      /* for a program that is not ours: nobody would know that it is needed */
        if (!got++ && !g_ui && !o_yes) out("\nThis adds them:");
        { int y = o_yes, plain = 1; for (i = 0; i < q->n; i++) plain &= !q->j[i].p->aminet; if (round && plain) o_yes = 1;      /* agreed to already: this is what those need themselves */
          g_more++; o_to[0] = 0; rc = run_jobs(q); g_more--; o_yes = y; } needs_done(); xfree(q);
    }
    scpy(o_to, PATHN, keep); xfree(keep); needs_drop();
    if (rc == 5) { out(g_ui ? "Without them it may not start. To add them later, pick it under Installed and choose What it needs, in the Packages menu.\n" : "Without them it may not start. To add them later: " CMD " needs <package>\n"); return 0; }
    return rc;
}
static int run_jobs(Jobs *q)
{
    int i, rc = 0, said, move; u32 total; char b[16], ar[PATHN], sp[100], choice[PATHN]; const char *at;
    if (!q->n) { out("Nothing to do.\n"); return 0; }
    scpy(choice, PATHN, o_to);
again:
    said = move = 0; total = 0; at = 0;
    out("\n");
    for (i = 0; i < q->n; i++) {
        Pkg *p = q->j[i].p; Rcpt *r = rc_load(p->id); Plan s; int w = plan_where(p);
        if (!place(p, r, q->j[i].to ? q->j[i].to : choice)) { rc_free(r); rc = 10; goto end; }
        if (o_to[0] && r && !q->j[i].autoinst && cicmp(o_to, p->into)) { out(p->into[0] ? "%s is already installed in %s. To move it, remove it and install it again.\n" : "%s is already installed. To move it, remove it and install it again.\n", p->name, p->into); rc_free(r); rc = 5; goto end; }
        if (p->aminet) { scpy(b, sizeof b, p->asize); total += text_kb(p->asize); } else { kb(p->size, b); total += (p->size + 1023) >> 10; }
        out("  %-9s %s %s", T(!r && p->over[0] ? "Upgrade" : !r ? "Install" : p->aminet ? (am_newer(r) ? "Upgrade" : "Reinstall") : ver_cmp(sv(r->sortver, r->version), sv(p->sortver, p->version)) ? "Upgrade" : "Reinstall"), p->name, pv(p));
        if (r && strcmp(r->version, p->version)) out(" (from %s)", r->version);
        if (!r && p->over[0]) out(g_overver[0] ? " (yours is %s)" : " (yours does not say its version)", g_overver);
        out(q->j[i].autoinst ? "\n    %s to download, from %s. Something else here needs it\n" : "\n    %s to download, from %s\n", b, src_name(p));
        if (!r && p->over[0]) at = p->over;
        if (!r && p->over[0]) out("    Goes where yours is: %s\n    What it replaces is kept, and Undo puts it back.\n    Your icons and settings are left alone.\n", p->over);
        else if (w == W_FREE) { out("    Goes into %s\n", p->into); if (!r) { move++; } if (!at) at = p->into; }
        else if (w == W_FIXED) out("    Goes into SYS:Programs. It comes with commands that expect it there.\n");
        else if (w == W_SYSTEM) out("    Goes into the system's own drawers\n");
        if (p->aminet) {
            { char low[64]; Pkg *o; u32 c; for (c = 0; p->name[c] && c < 63; c++) low[c] = (char)lc(p->name[c]); low[c] = 0;
              if ((o = find_pkg(low))) { if (!cannot_run(o)) out("    %s has a package of this too (%s). That one knows how to set itself up.\n", src_name(o), o->id); pkg_free(o); } }
            if (p->requires[0]) out("    Its author says it needs: %s\n", p->requires);
            if (!said++) out("    Anyone can upload to Aminet, and nothing there is signed. Only install what you trust.\n");
        } else if (gh_is(g_repo[p->repo].url)) { char u[100]; const char *e; scpy(u, sizeof u, g_repo[p->repo].url + 8); if ((e = strchr(u, '#'))) u[e - u] = 0; out("    From %s, over https with the certificate checked.\n    What is in it is up to its author. Only install what you trust.\n", u); }
        else if (!g_repo[p->repo].key[0]) out(cincmp(g_repo[p->repo].url, "https://", 8) ? "    UNSIGNED source: nothing proves this is what its author published.\n" : "    Unsigned source: only its secure (https) address vouches for it.\n");
        plan_scripts(p, &s);
        if (s.note[0]) out("    It adds lines to S:User-Startup.\n");
        if (p->notes && p->notes[0] && ((r && ver_cmp(sv(r->sortver, r->version), sv(p->sortver, p->version))) || (!r && p->over[0]))) { out("    New in this version:\n"); show_notes(p, q->n == 1 ? 10 : 3, "      "); }
        show_script(T("Before installing"), s.pre); show_script(T("After installing"), s.post); show_script(T("When removed"), s.rem);
        plan_free(&s); rc_free(r);
    }
    if (o_to[0] && !move) { out("\nTO does not apply here: where this goes is not a choice.\n"); rc = 5; goto end; }
    if (total >= 1024) fmt(b, 16, "%u.%u MB", total >> 10, ((total & 1023) * 10) >> 10); else fmt(b, 16, "%u KB", total);
    room(at ? at : "SYS:", sp); out(q->n == 1 ? "\n%u package, %s to download.%s%s%s\n" : "\n%u packages, %s to download.%s%s%s\n", q->n, b, sp[0] ? " " : "", sp, sp[0] ? "." : "");
    if (o_dry) { out("Only showing; nothing was changed.\n"); goto end; }
    if (!o_yes) {
        int a; if (move && !g_ui) out("To choose another drawer: " CMD " install <package> TO <drawer>\n");
        g_movable = move > 0; a = ask("Go ahead?"); g_movable = 0;
        if (a == 2) { char d[PATHN]; int got = ui_drawer(T("Where should it go?"), at, d); if (got >= 0) ui_clear(); if (got > 0) scpy(choice, PATHN, d); goto again; }
        if (!a) { if (!g_more) out("Nothing was changed.\n"); rc = 5; goto end; }
    }
    if (g_more) past_more(); else past_start();
    for (i = 0; i < q->n; i++) {
        Pkg *p = q->j[i].p; Rcpt *was = rc_load(p->id);
        out("%s %s\n", p->name, pv(p)); look_clear();
        if (q->go) {                                      /* what it needs is not there: leave it too */
            int d, k, miss = 0; for (d = 0; d < p->ndep && !miss; d++) for (k = 0; k < q->ns; k++) if (!q->seen[k][0] && !strcmp(q->seen[k] + 1, p->dep[d].id)) miss = 1;
            if (broke() || (g_ui && ui_stop())) { rc_free(was); out("Stopped. What was installed so far stays installed.\n"); rc = 10; past_end(); goto end; }
            if (miss || !download(p, ar) || !do_install(p, ar, q->j[i].autoinst)) { if (miss) out("  Left out: something it needs could not be installed.\n"); rc_free(was); for (k = 0; k < q->ns; k++) if (!strcmp(q->seen[k], p->id)) { memmove(q->seen[k] + 1, q->seen[k], 62); q->seen[k][0] = 0; } rc = 10; continue; }
        } else
        if (!download(p, ar) || !do_install(p, ar, q->j[i].autoinst)) { rc_free(was); if (i + 1 < q->n) out("Stopping here. What was installed before this stays installed.\n"); rc = 10; past_end(); goto end; }
        past_did(p, was, ar, q->j[i].autoinst); rc_free(was); if (strcmp(p->id, SELF) && strcmp(p->id, "amissl")) needs_note(p->id, p->name, 0);
        if (!o_keep && fs_kind(ar) == 1) fs_delete(ar);
    }
    past_end();
    if (!g_more) { i = fetch_needs(0, 0); if (!rc) rc = i; }
end:
    for (i = 0; i < q->n; i++) { pkg_free(q->j[i].p); xfree(q->j[i].to); }
    return rc;
}
int c_install(char **w, int n)
{
    Jobs *q = xalloc(sizeof *q); int i; char v[40];
    for (i = 0; i < n; i++) {
        int am = !cincmp(w[i], "aminet:", 7); Pkg *p = am ? am_pkg(w[i] + 7) : find_pkg(w[i]); Rcpt *r; const char *at;
        if (!p && am) return 5;
        if (!p) { notfound(w[i]); return 5; }
        r = rc_load(p->id);
        if (r && am && !o_force && !am_newer(r)) { out("%s is already installed. (FORCE installs it again.)\n", p->name); rc_free(r); pkg_free(p); continue; }
        if (r && !am && !o_force && !ver_unknown(r->version) && !ver_cmp(sv(r->sortver, r->version), sv(p->sortver, p->version))) { out("%s %s is already installed. (FORCE installs it again.)\n", p->name, r->version); rc_free(r); pkg_free(p); continue; }
        if (!r && !o_force && (at = on_system(p->id, v, sizeof v))) {
            out(g_ui ? "You already have %s%s%s, installed by hand (%s).\nInstalling over it could mix two versions, so nothing was changed.\n" : "You already have %s%s%s, installed by hand (%s).\nInstalling over it could mix two versions. Add FORCE if you want that.\n", p->name, v[0] ? " " : "", v, at); pkg_free(p); return 5;
        }
        if (!r && !o_force) { Found *f = xalloc(sizeof *f); int there = found_get(am ? p->apath : p->id, f); if (there) out("You already have %s%s%s, installed by hand:\n  %s\n%s\n", p->name, f->have[0] ? " " : "", f->have, f->path, T(g_ui ? "Pick it under Installed to bring that one up to date." : "To bring that one up to date: " CMD " adopt <name>. For a second copy, add FORCE.")); xfree(f); if (there) { pkg_free(p); return 5; } }
        rc_free(r);
        if (!add_job(q, p, 0, 0)) { out("Nothing was changed.\n"); return 10; }
    }
    return run_jobs(q);
}
typedef struct { Jobs *q; char **w; int nw, bad, held; } Upg;
static int upg_cb(void *u, Rcpt *r)
{
    Upg *g = u; int i, x; Pkg *p;
    for (i = 0; i < g->nw; i++) if (!cicmp(g->w[i], r->id)) break;
    if (g->nw && i == g->nw) return 1;
    if (r->held) { g->held++; if (g->nw) { out("%s is held at the version you have. To upgrade it: " CMD " release %s\n", r->id, r->id); g->bad++; } return 1; }
    if (r->apath[0]) { if (am_newer(r) && (p = am_pkg(r->apath)) && !add_job(g->q, p, 0, 0)) g->bad++; return 1; }
    x = repo_index(r->repo);                               /* stay with the source it came from */
    p = x >= 0 ? cat_find(x, r->id) : 0;
    if (!p) return 1;
    if (ver_unknown(p->version) || ver_unknown(r->version) || ver_cmp(sv(p->sortver, p->version), sv(r->sortver, r->version)) <= 0 || cannot_run(p)) { pkg_free(p); return 1; }
    if (!add_job(g->q, p, r->autoinst, 0)) g->bad++;
    return 1;
}
static int hand_cb(void *u, const Found *f) { char v[48]; *(int *)u += found_state(f, v, sizeof v) == 1; return 1; }
static int c_upgrade(char **w, int n)
{
    Upg g; int i; g.q = xalloc(sizeof *g.q); g.w = w; g.nw = n; g.bad = g.held = 0;
    for (i = 0; i < n; i++) { Rcpt *r = rc_load(w[i]); if (!r) { out("%s is not installed.\n", w[i]); return 5; } rc_free(r); }
    rc_each(upg_cb, &g);
    if (!n) { i = 0; found_each(hand_cb, &i); if (i) out("Programs you installed yourself that have a newer version too: %u. Those are upgraded one at a time%s.\n", i, T(g_ui ? "" : ": " CMD " adopt <name>")); }
    if (!g.q->n) { out(g.bad ? "Nothing could be upgraded.\n" : g.held ? "Everything is up to date, apart from what you hold.\n" : "Everything is up to date.\n"); return g.bad ? 10 : 0; }
    return run_jobs(g.q);
}

/* ---- bringing back a setup that was saved (extra.c wrote it) ---- */
static int id_plain(const char *s) { if (!is_digit(*s) && !(*s >= 'a' && *s <= 'z')) return 0; for (; *s; s++) if (!is_digit(*s) && !(*s >= 'a' && *s <= 'z') && !strchr("._-", *s)) return 0; return 1; }
static char *fld(char **l) { char *s = *l, *e = strchr(s, '|'); if (e) { *e = 0; *l = e + 1; } else *l = s + strlen(s); return s; }
static int c_restore(const char *file)
{
    typedef struct { char was[32], now[32]; u8 gh, fresh; } Src; typedef struct { char *repo, *id, *to, *name; int held, am; char fin[64]; } Item1;      /* fin: what it is called here */
    char *t = fs_kind(file) == 1 ? fs_load(file, 0, 512u << 10) : 0, *l, *e, *D = 0; Src *s; Item1 *p; int ns = 0, np = 0, fresh = 0, i, k, rc = 0, had = 0, lost = 0, am = 0, late; Jobs *q; char v[40]; const char *at;
    if (!t) { out("%s cannot be read.\n", file); return 5; }
    if (strncmp(t, "CRATE SETUP 1\n", 14)) { out("%s is not a setup saved by " APP ".\n", file); xfree(t); return 5; }
    s = xalloc(MAXREPO * sizeof *s); p = xalloc(MAXJOB * sizeof *p);
    for (l = t + 14; *l; l = e) {
        char *r = l + 2; if ((e = strchr(l, '\n'))) *e++ = 0; else e = l + strlen(l);
        if (l[0] == 0 || l[1] != ' ') continue;
        if (*l == 'D' && strchr(r, ':')) D = r;
        else if (*l == 'S' && ns < MAXREPO) {
            char *id = fld(&r), *url = fld(&r), *key = fld(&r), gu[256]; u8 kb_[32]; Src *x = &s[ns]; int gh = gh_is(url); Repo *R;
            if (!id_plain(id) || strlen(id) > 27 || !strcmp(id, "aminet") || strlen(url) > 254 || (cincmp(url, "http://", 7) && cincmp(url, "https://", 8)) || (gh && (!gh_url(url, 0, gu, sizeof gu) || cicmp(gu, url))) || (key[0] && !b64_decode(key, kb_, 32))) { out("A source in this file is not valid (%s), so it is left out.\n", T(id_plain(id) ? id : "no proper name")); continue; }
            scpy(x->was, 32, id); x->gh = (u8)gh; ns++;
            for (k = 0; k < g_nrepo; k++) if (!cicmp(g_repo[k].url, url) && !strcmp(g_repo[k].key, key)) break;
            if (k < g_nrepo) { scpy(x->now, 32, g_repo[k].id); continue; }
            if (g_nrepo == MAXREPO) { out("There is no room for more sources, so %s is left out.\n", id); ns--; continue; }
            scpy(x->now, 32, id); for (k = 2; repo_index(x->now) >= 0 && k < 100; k++) fmt(x->now, 32, "%s-%d", id, k);
            R = &g_repo[g_nrepo++]; memset(R, 0, sizeof *R); scpy(R->id, 32, x->now); scpy(R->url, 256, url); scpy(R->key, 48, key); x->fresh = 1; fresh++;
        } else if ((*l == 'P' || *l == 'A') && np < MAXJOB) {
            Item1 *x = &p[np]; x->am = *l == 'A'; if (!x->am) x->repo = fld(&r);
            x->id = fld(&r); x->held = *fld(&r) == '1'; x->to = fld(&r); x->name = x->am ? x->id : fld(&r); if (!x->id[0] || strlen(x->id) > 63 || (!x->am && !id_plain(x->id))) continue;
            np++; am |= x->am;
        }
    }
    out(np == 1 ? "This setup has %d package.\n" : "This setup has %d packages.\n", np);
    if (fresh) {
        out("Sources you do not have yet: %d\n", fresh);
        for (i = 0; i < ns; i++) if (s[i].fresh) { const Repo *R = &g_repo[repo_index(s[i].now)]; out("  %s\n    %s, %s\n", R->id, R->url, T(R->key[0] ? "signed" : s[i].gh ? "a GitHub project" : cincmp(R->url, "https://", 8) ? "UNSIGNED: nothing proves its packages are genuine" : "unsigned, its certificate is checked")); }
        out("Only add sources you trust.\n");
    }
    if (o_dry) { for (i = 0; i < np; i++) out("  %s\n", p[i].name); out("Only showing; nothing was changed.\n"); repos_load(); goto end; }
    if (!o_yes && !ask("Go ahead?")) { out("Nothing was changed.\n"); repos_load(); rc = 5; goto end; }
    if (fresh && !repos_save()) { out("The list of sources could not be saved.\n"); repos_load(); rc = 10; goto end; }
    if (D && fs_assign_ok(D)) { char h[PATHN]; if (fs_kind(home(h, "drawer.txt")) != 1 && (fs_kind(D) == 2 || fs_mkdir(D))) c_drawer(D); }
    for (late = 0; late < 2; late++) for (i = 0; i < g_nrepo && !broke(); i++) {      /* the plain addresses first: AmiSSL, which the others take, comes from one */
        u32 c; int sec = !cincmp(g_repo[i].url, "https://", 8); if (sec != late) continue;
        for (k = 0; k < ns; k++) if (!strcmp(s[k].now, g_repo[i].id)) break;
        cat_serial(i, &c); if (k == ns || (c && !s[k].fresh)) continue;
        if (sec && !has_tls() && !gh_fake()) { int y = o_yes; o_yes = 1; k = gh_ready(); o_yes = y; if (k) { rc = 10; break; } }
        if (!repo_update(i)) rc = 10;
    }
    if (am && !am_open() && !am_update(1)) rc = 10;
    am_release();
    q = xalloc(sizeof *q); q->go = 1;
    for (i = 0; i < np && !broke(); i++) {
        Item1 *x = &p[i]; Pkg *k1 = 0; Rcpt *r; char *id = x->fin; int n0, s0, r1 = -1;
        if (x->am) am_id(x->id, id, 64);
        else { scpy(id, 64, x->id); for (k = 0; k < ns; k++) if (!cicmp(s[k].was, x->repo)) { r1 = repo_index(s[k].now); if (s[k].gh) scpy(id, 64, s[k].now); } }
        if ((r = rc_load(id))) { rc_free(r); had++; continue; }
        if (!x->am && (at = on_system(id, v, sizeof v))) { out("%s is here already, installed by hand (%s).\n", x->name, at); had++; continue; }
        k1 = x->am ? am_pkg(x->id) : r1 >= 0 ? cat_find(r1, id) : 0;
        if (!k1) { if (!x->am) out("%s is no longer in its source, or that could not be fetched.\n", x->name); lost++; continue; }
        n0 = q->n; s0 = q->ns;
        if (!add_job(q, k1, 0, 0)) { while (q->n > n0) pkg_free(q->j[--q->n].p); while (q->ns > s0) q->seen[--q->ns][0] = 0; lost++; continue; }
        if (x->to[0] && fs_assign_ok(x->to)) { for (k = n0; k < q->n; k++) if (!strcmp(q->j[k].p->id, id)) q->j[k].to = xstrdup(x->to); }
    }
    if (had) out("Here already: %d.\n", had);
    if (q->n) { k = run_jobs(q); if (k) rc = k; } else if (!lost) out("There is nothing left to install.\n");
    if (rc != 5) for (i = 0; i < np; i++) if (p[i].held) { char *w1[1]; Rcpt *r; if ((r = rc_load(p[i].fin))) { if (!r->held) { w1[0] = p[i].fin; c_hold(w1, 1, 1); } rc_free(r); } }
    if (lost) { out("%d could not be brought back.\n", lost); if (!rc) rc = 5; }
    else if (!rc) out("Your setup is back.\n");
    else if (rc != 5) out("Not everything could be done. Restoring the same file again picks up what is missing.\n");
end:
    xfree(s); xfree(p); xfree(t); return rc;
}

/* ---- taking on what the user installed by hand ---- */
static int c_adopt(const char *id)
{
    Found *f = xalloc(sizeof *f); Pkg *p; char v[48], ar[PATHN], key[64], was[PATHN]; int st, rc = 5, am, a; Jobs *q; Rcpt *r;
    if (!found_get(id, f)) { if ((r = rc_load(id))) { out("%s is installed by " APP " already.\n", id); rc_free(r); } else out(APP " has not found a copy of %s that you installed yourself.%s\n", id, T(g_ui ? "" : " To look for programs: " CMD " find")); xfree(f); return 5; }
    am = !strcmp(f->repo, "aminet"); scpy(key, 64, f->id); scpy(was, PATHN, f->path);
    p = am ? am_pkg(f->id) : repo_index(f->repo) >= 0 ? cat_find(repo_index(f->repo), f->id) : 0;
    if (!p) { if (!am) notfound(f->id); xfree(f); return 5; }
    if (am) scpy(f->ver, 48, ver_unknown(p->version) ? "" : p->version);
    scpy(p->over, PATHN, f->path); scpy(g_overver, 48, f->have); st = found_state(f, v, sizeof v); xfree(f);
    if (cannot_run(p)) { out("%s cannot be taken on: %s.\n", p->name, cannot_run(p)); goto end; }
    if (st == 2 && g_overver[0] && !o_force) { out("You have %s %s, and the package is %s. Those numbers cannot be compared, so " APP " cannot tell which is newer. Nothing was changed.\n%s", p->name, g_overver, T(v[0] && !ver_unknown(v) ? v : "without one"), T(g_ui ? "" : "To put the package's in its place all the same, add FORCE.\n")); goto end; }
    if (st < 0 && !o_force) { out("Your %s is newer than the package: you have %s, and the package is %s. Nothing was changed.\n", p->name, g_overver, v); goto end; }
    if (!st) {
        char b[16]; if (p->aminet) scpy(b, sizeof b, p->asize); else kb(p->size, b);
        out("\n  %s %s\n    Yours is %s\n    That is the version the package has. To look after it, " APP "\n    fetches the package (%s) and compares the files. From then on\n    it tells you about new versions. Your files are not changed.\n", p->name, pv(p), p->over, b);
        if (p->aminet) out("    Anyone can upload to Aminet, and nothing there is signed. Only trust what you know.\n");
        out("\n"); if (o_dry) { out("Only showing; nothing was changed.\n"); rc = 0; goto end; }
        if (!o_yes && !ask("Go ahead?")) { out("Nothing was changed.\n"); goto end; }
        if (!place(p, 0, "")) { rc = 10; goto end; }
        past_start(); g_other = 0; rc = 10; if (!download(p, ar)) goto end;
        a = do_adopt(p, ar);
        if (a == 1) { past_adopted(p, ar); past_end(); rc = 0; }
        if (fs_kind(ar) == 1 && (a != 2 || p->aminet)) fs_delete(ar);
        if (g_other) { found_mark(key, was, '!'); out("  It will not be listed again.\n"); }
        if (a != 2) goto end;
        out("  Yours says it is the same version, but it is not the same file. It may be made for another processor, or be changed.\n  " APP " can put the package's own in its place.\n"); if (o_yes && !o_force) { out("  To do that, add FORCE. Nothing was changed.\n"); rc = 5; goto end; }
    }
    q = xalloc(sizeof *q); g_other = 0;
    if (!add_job(q, p, 0, 0)) { out("Nothing was changed.\n"); return 10; }
    rc = run_jobs(q); if (g_other) { found_mark(key, was, '!'); out("  It will not be listed again.\n"); }
    return rc;
end:
    pkg_free(p); return rc;
}

/* ---- remove and the rest ---- */
/* Who needs what, read from the records once: with a big package among them that takes a while */
typedef struct { char id[64], *w; u8 autoinst, gone, fresh; } Gn;      /* w: "what it needs|...|" */
typedef struct { Gn *g; int n; char **prov; } Graph;            /* prov[i]: "|its name|other names it goes by|" */
static char *joined(char **a, u32 n, char **b, u32 m, const char *first)
{
    u32 i, l = strlen(first) + 3, k; char *o; for (i = 0; i < n; i++) l += strlen(a[i]) + 1;
    for (i = 0; i < m; i++) l += strlen(b[i]) + 1;
    o = xalloc(l); k = (u32)fmt(o, l, "|%s%s", first, first[0] ? "|" : "");
    for (i = 0; i < n + m; i++) k += (u32)fmt(o + k, l - k, "%s|", i < n ? a[i] : b[i - n]);
    return o;
}
static int graph_cb(void *u, Rcpt *r)
{
    Graph *g = u; Gn *x; if (!(g->n & 31)) { g->g = xrealloc(g->g, (u32)(g->n + 32) * sizeof *g->g); g->prov = xrealloc(g->prov, (u32)(g->n + 32) * sizeof *g->prov); }
    x = &g->g[g->n]; scpy(x->id, 64, r->id); x->autoinst = r->autoinst && !r->held; x->gone = x->fresh = 0; x->w = joined(r->dep, r->nd, r->use, r->nu, ""); g->prov[g->n++] = joined(r->prov, r->np, 0, 0, r->id); return 1;
}
static void keep(Graph *g, int i)                         /* what this one needs stays as well */
{
    int k; const char *p, *e; char t[70]; for (p = g->g[i].w + 1; *p; p = e + 1) {
        if (!(e = strchr(p, '|'))) break;
        if (e - p > 63) continue;
        t[0] = '|'; memcpy(t + 1, p, (u32)(e - p) + 1); t[e - p + 2] = 0; for (k = 0; k < g->n; k++) if (g->g[k].gone && has_ci(g->prov[k], t)) { g->g[k].gone = 0; g->g[k].fresh = 1; }
    }
}
typedef struct { char id[64][64]; int n; } Orph;
static void leftovers(Orph *o)
{
    Graph g = {0, 0, 0}; int i, more = 1; rc_each(graph_cb, &g);      /* from the programs down: libraries may well need each other, which is no reason to keep them */
    for (i = 0; i < g.n; i++) g.g[i].gone = g.g[i].autoinst;
    for (i = 0; i < g.n; i++) if (!g.g[i].autoinst) keep(&g, i);
    while (more) for (more = i = 0; i < g.n; i++) if (g.g[i].fresh) { g.g[i].fresh = 0; keep(&g, i); more = 1; }
    for (i = 0; i < g.n && o->n < 64; i++) if (g.g[i].gone) scpy(o->id[o->n++], 64, g.g[i].id);
    for (i = 0; i < g.n; i++) { xfree(g.g[i].w); xfree(g.prov[i]); }
    xfree(g.g); xfree(g.prov);
}
static int c_tidy(int after)                              /* what came along with something, and nothing needs any more. after: something was just removed */
{
    Orph *o = xalloc(sizeof *o); int i, rc = 0; leftovers(o);
    if (!o->n) { if (!after) out("There are no leftovers.\n"); goto end; }
    out(after ? "\nThese came along with something else, and nothing " APP " installed needs them now:\n" : "\nNothing " APP " installed needs these any more:\n");
    for (i = 0; i < o->n; i++) { Rcpt *r = rc_load(o->id[i]); out(r && r->nf == 1 ? "  %s %s (%u file)\n" : "  %s %s (%u files)\n", r && r->name[0] ? r->name : o->id[i], r && !ends_ci(r->name, r->version) ? vs(r->version) : "", r ? r->nf : 0); rc_free(r); }
    out("A program you installed yourself may still use them.\n");
    if (o_dry) { out("Only showing; nothing was changed.\n"); goto end; }
    if (after && o_yes) { out("They stay. To remove them: " CMD " tidy\n"); goto end; }
    if (!o_yes && !ask("Remove them too?")) { out(after ? "They stay.\n" : "Nothing was changed.\n"); goto end; }
    if (after) past_more(); else past_start();
    for (i = 0; i < o->n && !broke(); i++) { Rcpt *r = rc_load(o->id[i]); if (do_remove(o->id[i])) past_removed(r); else rc = 10; rc_free(r); }
    past_end();
end:
    xfree(o); return rc;
}
static int c_needs(char **w, int n)
{
    Rcpt *r; int file; if (!needs_look(w[0])) { out("%s is not installed, and there is no file of that name.\n", w[0]); return 5; }
    (void)n; r = rc_load(w[0]); file = !r; rc_free(r);
    if (!needs_count()) { out("Everything it mentions is here.\n"); return 0; }
    n = fetch_needs(1, file); return n;
}
static int c_remove(char **w, int n)
{
    int i, k, rc = 0;
    for (i = 0; i < n; i++) {
        Rcpt *r = rc_load(w[i]); Need nd; memset(&nd, 0, sizeof nd);
        if (r && !cicmp(w[i], SELF) && !strcmp(r->repo, SELFREPO)) { out(APP " cannot remove itself. Remove what it installed, then delete its drawer.\n"); rc_free(r); return 5; }
        if (!r) { out("%s is not installed.\n", w[i]); return 5; }
        nd.r = r; rc_each(need_cb, &nd);
        if (nd.n && !o_force) {
            int all = 1; char *s = xstrdup(nd.by), *p = s;     /* fine if they are being removed too */
            while (*p) { char *e = strstr(p, ", "); int f = 0; if (e) *e = 0; for (k = 0; k < n; k++) f |= !cicmp(w[k], p); all &= f; if (!e) break; p = e + 2; }
            xfree(s);
            if (!all) { out(g_ui ? "%s is needed by %s. Remove that first.\n" : "%s is needed by %s. Remove that first, or add FORCE.\n", w[i], nd.by); rc_free(r); return 5; }
        }
        out(r->nf == 1 ? "  Remove %s %s (%u file)\n" : "  Remove %s %s (%u files)\n", r->apath[0] && r->name[0] ? r->name : r->id, vs(r->version), r->nf);
        if (r->adopted) { u32 x, b = 0; for (x = 0; x < r->nb; x++) b += r->b[x].kind == 'O'; out(b ? "    The files you had before " APP " come back.\n" : "    You installed this one yourself. It goes all the same. To keep it, but without " APP ": " CMD " forget\n"); }
        if (r->nx) { u32 x; out("    First it runs:\n"); for (x = 0; x < r->nx; x++) out("      %s\n", r->x[x]); }
        rc_free(r);
    }
    if (o_dry) { out("Only showing; nothing was changed.\n"); return 0; }
    if (!o_yes && !ask("Go ahead?")) { out("Nothing was changed.\n"); return 5; }
    past_start();
    for (i = 0; i < n; i++) { Rcpt *r = rc_load(w[i]); if (do_remove(w[i])) past_removed(r); else rc = 10; rc_free(r); }
    past_end();
    k = c_tidy(1); return rc ? rc : k;
}
static int list_cb(void *u, Rcpt *r) { int x = repo_index(r->repo); Pkg *p = x >= 0 ? cat_find(x, r->id) : 0; int an = r->apath[0] && am_newer(r), nw = p && !ver_unknown(p->version) && !ver_unknown(r->version) && ver_cmp(sv(p->sortver, p->version), sv(r->sortver, r->version)) > 0; ++*(int *)u; out("  %-20s %-12s %-10s%s%s%s%s\n", r->id, vs(r->version), r->repo, T(nw ? " -> " : an ? " -> newer upload" : ""), nw ? p->version : "", T(r->autoinst ? " (needed by others)" : ""), T(r->held ? " (held)" : "")); pkg_free(p); return !broke(); }
static int c_list(void) { int n = 0; rc_each(list_cb, &n); if (!n) out("Nothing is installed yet.\n"); return 0; }
static int c_files(const char *id) { Rcpt *r = rc_load(id); u32 i; if (!r) { out("%s is not installed.\n", id); return 5; } for (i = 0; i < r->nf && !broke(); i++) out("%s\n", r->f[i].path); rc_free(r); return 0; }
typedef struct { char path[PATHN]; int n; } Own1;
static int own1_cb(void *u, Rcpt *r) { Own1 *o = u; if (rc_find(r, o->path)) { out("%s\n", r->id); o->n++; } return 1; }
static int c_owner(const char *f) { Own1 o; o.n = 0; if (!fs_canon(f, o.path, PATHN)) { out("%s does not exist.\n", f); return 5; } rc_each(own1_cb, &o); if (!o.n) out("No package here installed %s.\n", o.path); return o.n ? 0 : 5; }
typedef struct { const char *id; int n, bad; } Vfy;
static int vfy_cb(void *u, Rcpt *r)
{
    Vfy *v = u; u32 i; char h[65], t[90]; int shown = 0;
    if (v->id && cicmp(v->id, r->id)) return 1;
    v->n++;
    for (i = 0; i < r->nf && !broke(); i++) {
        if (r->nf > 40 && i % 20 == 0) { shown = 1; if (g_ui) { fmt(t, sizeof t, T("\1Checking %s"), r->name[0] ? r->name : r->id); ui_progress(t, i * 100 / r->nf); } else out("\r  %s: %u of %u files  ", r->id, i, r->nf); }
        if (fs_kind(r->f[i].path) != 1) { out("  %s: missing %s\n", r->id, r->f[i].path); v->bad++; }
        else if (!ends_ci(r->f[i].path, ".info") && (!sha256_file(r->f[i].path, h) || strcmp(h, r->f[i].sha))) { out("  %s: changed %s\n", r->id, r->f[i].path); v->bad++; }
    }
    if (shown) { if (g_ui) ui_progress(0, 0); else out("\r%60s\r", ""); }
    return !broke();
}
static int c_verify(const char *id) { Vfy v; v.id = id; v.n = v.bad = 0; rc_each(vfy_cb, &v); if (id && !v.n) { out("%s is not installed.\n", id); return 5; } if (broke()) out("Stopped.\n"); else out(v.bad ? v.bad == 1 ? "%u problem found.\n" : "%u problems found.\n" : "All files are as they were installed.\n", v.bad); return v.bad ? 5 : 0; }
typedef struct { char n[256][32]; int c; } Cl;
static int cl_cb(void *u, const char *n, int k) { Cl *c = u; if (k == 1 && c->c < 256) scpy(c->n[c->c++], 32, n); return 1; }
static int c_clean(void)
{
    static const char *const D[] = {"cache", "past"}; Cl *c = xalloc(sizeof *c); char p[PATHN]; int d, i, n = 0;
    for (d = 0; d < (o_all ? 2 : 1); d++) do { c->c = 0; fs_list(home(p, "%s", D[d]), cl_cb, c); for (i = 0; i < c->c; i++) n += fs_delete(home(p, "%s/%s", D[d], c->n[i])); } while (c->c == 256 && !broke());
    out("Files deleted: %u.\n", n); if (o_all) out("Undo and going back a version start afresh from here.\n"); xfree(c); return 0;
}
int c_drawer(const char *d)
{
    char p[PATHN], c[PATHN];
    if (d) {
        if (fs_kind(d) != 2 || !fs_canon(d, c, PATHN)) { out("%s is not a drawer on this Amiga.\n", d); return 5; }
        if (!fs_save(home(p, "drawer.txt"), c, strlen(c))) { out("The setting could not be saved.\n"); return 10; }
        scpy(g_programs, PATHN, c);
    }
    out("Programs are installed in %s\n(Unless you choose another drawer for one, or it comes with commands that expect it in SYS:Programs.)\n", g_programs);
    return 0;
}
static int c_downloads(const char *d)
{
    char p[PATHN], c[PATHN];
    if (d) {
        if (fs_kind(d) != 2 || !fs_canon(d, c, PATHN)) { out("%s is not a drawer on this Amiga.\n", d); return 5; }
        if (!fs_save(home(p, "downloads.txt"), c, strlen(c))) { out("The setting could not be saved.\n"); return 10; }
        scpy(g_downloads, PATHN, c);
    }
    out("Music, pictures and documents from Aminet go into %s\n", g_downloads);
    return 0;
}
void settings(void)
{
    char p[PATHN], *t; pics_setting();
    if ((t = fs_load(home(p, "drawer.txt"), 0, PATHN - 1))) { if (t[0]) scpy(g_programs, PATHN, t); xfree(t); }
    if ((t = fs_load(home(p, "downloads.txt"), 0, PATHN - 1))) { if (t[0]) scpy(g_downloads, PATHN, t); xfree(t); }
}
static int c_repo(char **w, int n)
{
    int i = 0; u8 k[32]; char *s; Repo t;
    if (!n) {
        for (i = 0; i < g_nrepo; i++) { u32 c, v = cat_serial(i, &c); out("  %u. %-14s %s\n      %s, ", i + 1, g_repo[i].id, g_repo[i].url, T(g_repo[i].key[0] ? "signed" : gh_is(g_repo[i].url) ? "GitHub project" : cincmp(g_repo[i].url, "https://", 8) ? "UNSIGNED" : "unsigned, certificate checked")); if (c || v) out("%u packages\n", c); else out("not fetched yet\n"); }
        if (!i) out("There are no repositories.\n");
        return 0;
    }
    if (!cicmp(w[0], "add") && n > 1 && gh_is(w[n - 1])) return c_github(w + n - 1, 1);
    if (!cicmp(w[0], "add") && (n == 3 || n == 4)) {
        if (gh_is(w[2])) return c_github(w + 2, 1);
        if (g_nrepo == MAXREPO) { out("There is no room for more than %u repositories.\n", MAXREPO); return 5; }
        memset(&t, 0, sizeof t);
        if (!w[1][0] || strlen(w[1]) > 20 || !scpy(t.id, 32, w[1])) { out("The name must be 1 to 20 characters.\n"); return 5; }
        for (s = t.id; *s; s++) { *s = (char)lc(*s); if (!is_digit(*s) && !(*s >= 'a' && *s <= 'z') && *s != '-') { out("Use only letters, digits and - in the name.\n"); return 5; } }
        if (!strcmp(t.id, "aminet")) { out("That name is taken: aminet: always means Aminet itself.\n"); return 5; }
        if (repo_index(t.id) >= 0) { out("You already have a repository called %s.\n", t.id); return 5; }
        if ((cincmp(w[2], "http://", 7) && cincmp(w[2], "https://", 8)) || strchr(w[2], '|') || strchr(w[2], '\n') || !scpy(t.url, 256, w[2])) { out("The address must start with http:// or https://\n"); return 5; }
        for (i = (int)strlen(t.url); i && t.url[i - 1] == '/';) t.url[--i] = 0;
        if (n == 4) { if (!b64_decode(w[3], k, 32) || !scpy(t.key, 48, w[3])) { out("That key is not valid. It should be 44 characters, ending in =\n"); return 5; } }
        else {
            if (cincmp(t.url, "https://", 8)) out("No key was given, so " APP " cannot tell whether this repository's packages have been\ntampered with on the way to you. That is fine on your own network, and risky elsewhere.\n");
            else out("No key was given, so " APP " will rely on the site's own certificate, over https only.\nThat needs AmiSSL with its certificates, and the Amiga's clock set right.\n");
            if (!o_yes && !ask("Add it anyway?")) return 5;
        }
        g_repo[g_nrepo++] = t;
        if (!repos_save()) { out("The list could not be saved.\n"); return 10; }
        if (!g_ui) { out("%s is added, last in line. Run " CMD " update to fetch its packages.\n", t.id); return 0; }
        out("%s is added.\n", t.id);
        if (!repo_update(g_nrepo - 1)) out("Its packages could not be fetched. If the address is wrong, remove it under Sources and add it again.\n");
        return 0;
    }
    if (n == 1 && !cicmp(w[0], "official")) {
        int was = g_nrepo;
        if (!repo_presets(0)) { out("You already have them.\n"); return 5; }
        repo_presets(1);
        if (g_nrepo == was) { out("There is no room for another repository.\n"); return 5; }
        if (!repos_save()) { out("The list could not be saved.\n"); return 10; }
        for (i = was; i < g_nrepo; i++) { out("%s is added.\n", g_repo[i].id); if (g_ui) repo_update(i); }
        return 0;
    }
    if (n == 2 && (i = repo_index(w[1])) < 0) { out("There is no repository called %s.\n", w[1]); return 5; }
    if (n == 2 && !cicmp(w[0], "remove")) {
        char p[PATHN];
        if (g_ui) { out("Remove %s and its list of packages.\nWhat you installed from it stays, but gets no more upgrades.\n", g_repo[i].id); if (!ask("Remove it?")) return 5; }
        home(p, "repos/%s.idx", g_repo[i].id); if (fs_kind(p)) fs_delete(p); home(p, "repos/%s.json", g_repo[i].id); if (fs_kind(p)) fs_delete(p);
        out("%s is removed. Packages installed from it stay installed.\n", g_repo[i].id);
        memmove(&g_repo[i], &g_repo[i + 1], (u32)(--g_nrepo - i) * sizeof(Repo));
    } else if (n == 2 && !cicmp(w[0], "up")) { if (i) { t = g_repo[i]; g_repo[i] = g_repo[i - 1]; g_repo[i - 1] = t; } }
    else if (n == 2 && !cicmp(w[0], "down")) { if (i + 1 < g_nrepo) { t = g_repo[i]; g_repo[i] = g_repo[i + 1]; g_repo[i + 1] = t; } }
    else { out("%s", HELP); return 5; }
    if (!repos_save()) { out("The list could not be saved.\n"); return 10; }
    return cicmp(w[0], "remove") && !g_ui ? c_repo(0, 0) : 0;
}
#ifdef FAULTS
extern int g_fault, g_ks;
#endif
/* Only one Crate may change things at a time: window or Shell. AmigaDOS lets one program hold a file open for
 * writing, and lets go by itself if that program or the Amiga dies, so no stale lock can be left behind. */
static File *g_lock;
static int lock(void) { char p[PATHN]; return (g_lock = f_open(home(p, "lock"), 'w')) != 0; }
static void unlock(void) { if (g_lock) { f_close(g_lock); g_lock = 0; } }
int recover(void)                                         /* 0 = needs attention. A journal under a held lock is just someone at work. */
{
    char p[PATHN]; int ok;
    if (!fs_kind(home(p, "journal")) && !fs_kind(home(p, "leftover.txt")) && !fs_kind(home(p, "ijournal"))) return 1;
    if (!lock()) return 1;
    ok = do_recover(); unlock();
    return ok;
}
static int dispatch(const char *c, char **w, int n);
int command(int ac, char **av)
{
    static const char *const change[] = {"update", "install", "upgrade", "remove", "clean", "undo", "back", "hold", "release", "repair", "setup", "find", "adopt", "ignore", "forget", "pictures", "github", "tidy", "needs", "restore", "check", "notify", 0};
    char *w[200]; const char *c; int n = 0, i, rc, wr = 0; g_lock = 0;
    o_yes = o_force = o_all = o_dry = o_keep = o_inst = 0; o_to[0] = 0;
    for (i = 0; i < ac && n < 200; i++) {
        if (n && (!cicmp(w[0], "report") || !cicmp(w[0], "suggest")) && (i + 1 < ac || (cicmp(av[i], "YES") && cicmp(av[i], "DRYRUN")))) { w[n++] = av[i]; continue; }      /* somebody's own words: "all" is just a word there */
        if (!cicmp(av[i], "YES")) o_yes = 1; else if (!cicmp(av[i], "FORCE")) o_force = 1; else if (!cicmp(av[i], "ALL")) o_all = 1;
        else if (n && (!cicmp(w[0], "install") || !cicmp(w[0], "setup")) && (!cincmp(av[i], "TO=", 3) || (!cicmp(av[i], "TO") && i + 1 < ac))) {
            const char *d = lc(av[i][2]) == '=' ? av[i] + 3 : av[++i];
            if (!*d || !fs_assign_ok(d) || !fs_canon(d, o_to, PATHN) || fs_kind(o_to) == 1) { out("%s is not a drawer on this Amiga.\n", d); return 5; }
        }
        else if (n && (!cicmp(w[0], "install") || !cicmp(w[0], "upgrade")) && !cicmp(av[i], "INSTALLER")) o_inst = 1;
        else if (!cicmp(av[i], "DRYRUN")) o_dry = 1; else if (!cicmp(av[i], "KEEP")) o_keep = 1;
#ifdef FAULTS
        else if (!cincmp(av[i], "FAULT=", 6) || !cincmp(av[i], "HOME=", 5)) ;
        else if (!cincmp(av[i], "KS=", 3)) g_ks = (int)to_u32(av[i] + 3);
#endif
        else w[n++] = av[i];
    }
    if (!n) return 0;
    c = w[0]; n--;
    for (i = 0; change[i]; i++) if (!cicmp(c, change[i])) wr = 1;
    if (!cicmp(c, "repo") && n) wr = 1;
    if (!cicmp(c, "aminet") && n == 1 && !cicmp(w[1], "get")) wr = 1;
    if (o_dry) wr = 0;
    if (wr) {
        if (!lock()) { out(APP " is already busy, in its window or in another Shell. Try again when that has finished.\n"); return 10; }
        if (!do_recover()) { unlock(); return 20; }
        if (!g_ui) repos_load();
    }
    said_start(); rc = dispatch(c, w, n); { char l[160]; u32 k = 0; int q; l[0] = 0; for (q = 0; q <= n; q++) { int z = fmt(l + k, sizeof l - k, "%s%s", k ? " " : "", w[q]); if (z < 0) break; k += (u32)z; } said_end(l, cicmp(c, "report") ? rc : 0); }
    unlock();
    return rc;
}
static int dispatch(const char *c, char **w, int n)
{
    int i;
    for (i = 1; i <= n && (!cicmp(c, "remove") || !cicmp(c, "upgrade") || !cicmp(c, "files") || !cicmp(c, "verify") || !cicmp(c, "back") || !cicmp(c, "hold") || !cicmp(c, "release") || !cicmp(c, "repair") || !cicmp(c, "open") || !cicmp(c, "forget") || !cicmp(c, "news") || (!cicmp(c, "needs") && !strchr(w[1], ':'))); i++) { char *s; for (s = w[i]; *s; s++) *s = (char)lc(*s); }
    if (!cicmp(c, "update")) return c_update();
    if (!cicmp(c, "search")) return c_search(w + 1, n);
    if (!cicmp(c, "info") && n == 1) return c_info(w[1]);
    if (!cicmp(c, "install") && n) return c_install(w + 1, n);
    if (!cicmp(c, "upgrade")) return c_upgrade(w + 1, n);
    if (!cicmp(c, "remove") && n) return c_remove(w + 1, n);
    if (!cicmp(c, "list")) return c_list();
    if (!cicmp(c, "files") && n == 1) return c_files(w[1]);
    if (!cicmp(c, "owner") && n == 1) return c_owner(w[1]);
    if (!cicmp(c, "verify") && n < 2) return c_verify(n ? w[1] : 0);
    if (!cicmp(c, "clean")) return c_clean();
    if (!cicmp(c, "setup") && !n) return c_setup(o_to);
    if (!cicmp(c, "undo") && !n) return c_undo();
    if (!cicmp(c, "back") && n == 1) return c_back(w[1]);
    if (!cicmp(c, "hold") && n) return c_hold(w + 1, n, 1);
    if (!cicmp(c, "release") && n) return c_hold(w + 1, n, 0);
    if (!cicmp(c, "repair")) return c_repair(w + 1, n);
    if (!cicmp(c, "open") && n == 1) return c_open(w[1]);
    if (!cicmp(c, "drawer") && n < 2) return c_drawer(n ? w[1] : 0);
    if (!cicmp(c, "downloads") && n < 2) return c_downloads(n ? w[1] : 0);
    if (!cicmp(c, "pictures") && n < 2) return c_pictures(n ? w[1] : 0);
    if (!cicmp(c, "github")) return c_github(w + 1, n);
    if (!cicmp(c, "save") && n == 1) return c_save(w[1]);
    if (!cicmp(c, "restore") && n == 1) return c_restore(w[1]);
    if (!cicmp(c, "tidy") && !n) return c_tidy(0);
    if (!cicmp(c, "needs") && n == 1) return c_needs(w + 1, n);
    if (!cicmp(c, "news") && n == 1) return c_news(w[1]);
    if (!cicmp(c, "check") && !n) return c_check(0);
    if (!cicmp(c, "notify") && n < 2) return c_notify(n ? w[1] : 0);
    if (!cicmp(c, "find")) return c_find(w + 1, n);
    if (!cicmp(c, "adopt") && n == 1) return c_adopt(w[1]);
    if (!cicmp(c, "ignore") && n) return c_ignore(w + 1, n);
    if (!cicmp(c, "forget") && n == 1) return c_forget(w[1]);
    if (!cicmp(c, "aminet")) return c_aminet(w + 1, n);
    if (!cicmp(c, "language") && n < 2) return c_language(n ? w[1] : 0);
    if (!cicmp(c, "report")) return c_report(w + 1, n);
    if (!cicmp(c, "suggest")) return c_suggest(w + 1, n);
    if (!cicmp(c, "repo")) return c_repo(w + 1, n);
    out("%s", HELP);
    return 5;
}
int home_dirs(void)
{
    static const char *const dirs[] = {"db", "repos", "cache", "backup", "past", 0}; char p[PATHN]; int i;
    for (i = 0; dirs[i]; i++) if (fs_kind(home(p, "%s", dirs[i])) != 2 && !fs_mkdir(p)) { out(APP " cannot create %s. Is the disk write-protected or full?\n", p); return 0; }
    return 1;
}
int app_main(int ac, char **av)
{
    int win = ac && !cicmp(av[0], "window"); g_hash_note = hash_note;
    (void)verstag;
    if (!ac || !cicmp(av[0], "help") || !strcmp(av[0], "?")) { lang_load(); out("%s", HELP); return 0; }
    if (win && ac == 1) { if (open_window_apart()) return 0; out("The window could not be started.\n"); return 20; }
#ifdef FAULTS
    int i; for (i = 0; i < ac; i++) if (!cincmp(av[i], "FAULT=", 6)) g_fault = (int)to_u32(av[i] + 6);
    char *play = 0, *demo = 0; for (i = 0; i < ac; i++) if (!cincmp(av[i], "DEMO=", 5)) { char h[PATHN]; fmt(h, PATHN, "PROGDIR:%s", av[i] + 5); demo = fs_load(h, 0, 65536); if (!demo) return 20; }
    for (i = 0; i < ac; i++) if (!cincmp(av[i], "PLAY=", 5)) { char h[PATHN]; fmt(h, PATHN, "PROGDIR:%s", av[i] + 5); play = fs_load(h, 0, 65536); if (!play) return 20; }      /* a file of commands, one a line */
    for (i = 0; i < ac; i++) if (!cincmp(av[i], "HOME=", 5)) { char h[PATHN], c[PATHN]; home(h, "%s", av[i] + 5); fs_mkdir(h); if (fs_canon(h, c, PATHN)) home_to(c); }      /* a try-out that leaves the real records alone */
#endif
    if (!home_dirs()) return 20;
    lang_load();
#ifdef FAULTS
    if (demo) { char h[PATHN]; fs_save(home(h, "demo"), demo, (u32)strlen(demo)); xfree(demo); }
    { extern int harvest(u32, u32), unharvest(void), depth(void), plant(const char *), broom(const char *); if (ac == 2 && !cicmp(av[0], "broom")) return broom(av[1]); if (ac == 2 && !cicmp(av[0], "plant")) return plant(av[1]); if (!cicmp(av[0], "depth")) return depth(); if (ac == 3 && !cicmp(av[0], "harvest")) return harvest(to_u32(av[1]), to_u32(av[2])); if (!cicmp(av[0], "unharvest")) return unharvest(); }
    { extern int wipe(const char *); if (ac == 2 && !cicmp(av[0], "wipe") && !cicmp(av[1], "HOME=ctry")) { char h[PATHN]; home(h, "%s", ""); if (h[strlen(h) - 1] == '/') h[strlen(h) - 1] = 0; if (!ends_ci(h, "/ctry")) return 20; return wipe(h) ? 0 : 5; } }
#endif
    if (win) return gui_run();
#ifdef FAULTS
    { extern int wbstart(const char *), look(void), nettest(void); if (!cicmp(av[0], "nettest")) return nettest(); if (!cicmp(av[0], "look")) return look(); { extern int scanall(const char *), fetch(const char *), unfetch(const char *); { extern int pens(void); if (!cicmp(av[0], "pens")) return pens(); } if (ac == 2 && !cicmp(av[0], "unfetch")) return unfetch(av[1]); if (ac == 2 && !cicmp(av[0], "fetch")) return fetch(av[1]); { extern int watchtest(const char *); if (ac == 2 && !cicmp(av[0], "watchtest")) return watchtest(av[1]); } { extern int grab(const char *); if (ac == 2 && !cicmp(av[0], "grab")) return grab(av[1]); } { extern int libcheck(void); if (!cicmp(av[0], "libcheck")) { repos_load(); return libcheck(); } } if (ac == 2 && !cicmp(av[0], "scanall")) { repos_load(); return scanall(av[1]); } } if (ac == 2 && !cicmp(av[0], "wbstart")) return wbstart(av[1]); { extern int hwtest(const char *); if (av[0][0] == 't' && av[0][1] == '-') return hwtest(av[0] + 2); } }
#endif
    if (!recover()) return 20;
    if (!first_run()) adopt_self();
    repos_load();
    settings();
#ifdef FAULTS
    if (play) { char *l = play, *e, *w[12]; int n; while (*l) { e = strchr(l, '\n'); if (e) *e = 0; out("> %s\n", l); n = 0; while (*l && n < 12) { w[n++] = l; while (*l && *l != ' ') l++; if (*l) *l++ = 0; } if (n) out("= %d\n", command(n, w)); if (!e) break; l = e + 1; } return 0; }
#endif
    if (ac == 2 && !cicmp(av[0], "check") && !cicmp(av[1], "STARTUP")) { if (!startup_check()) return 0; g_startupd = 1; return gui_run(); }
    return command(ac, av);
}
