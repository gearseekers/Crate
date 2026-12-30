/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
/* install.c - changing the disk, one package at a time, all or nothing.
 *
 *  1. Every new file is unpacked next to its destination under a temporary name.
 *  2. The full list of swaps is written to the journal, then a "C" line: from here the old
 *     files are renamed aside and the new ones renamed in.
 *  3. An "E" line marks success; the records are updated and leftovers cleared.
 *
 * If anything stops half way, do_recover() reads the journal: before E everything is put back,
 * after E the clearing up is finished. Every step can safely be repeated. */
#include "app.h"
u32 now_stamp(void);
typedef struct { char op, back; u8 existed; char bname[32], *path; char sha[65]; u32 n; } Act;   /* op P = put, D = delete */
typedef struct { Act *a; u32 n, tmp; char **mk; u32 nmk, bak; char id[64]; } Tx;

static int jline(const char *f, ...)
{
    char p[PATHN], *b = xalloc(900); va_list a; File *j; int n, ok;
    va_start(a, f); n = vfmt(b, 900, f, a); va_end(a);
    j = f_open(home(p, "journal"), 'a');
    ok = n > 0 && j && f_write(j, b, (u32)n);
    if (j) ok &= f_close(j);
    xfree(b);
    return ok;
}
static void side(const char *path, u32 n, const char *ext, char *o)      /* <drawer>/cr-<n>.<ext> */
{
    const char *s = strrchr(path, '/'), *c = strrchr(path, ':'); u32 l = s ? (u32)(s - path) + 1 : c ? (u32)(c - path) + 1 : 0;
    memcpy(o, path, l); fmt(o + l, PATHN - l, "cr-%u.%s", n, ext);
}
static Act *act(Tx *t, char op, const char *path, u32 n)
{
    Act *a;
    if (!(t->n & 63)) t->a = xrealloc(t->a, (t->n + 64) * sizeof *t->a);
    a = &t->a[t->n++]; memset(a, 0, sizeof *a); a->op = op; a->path = xstrdup(path); a->n = n; a->existed = fs_kind(path) != 0;
    return a;
}
static int parents(Tx *t, const char *path)                /* create missing drawers, journalled first */
{
    char d[PATHN], *s;
    if (!scpy(d, sizeof d, path)) return 0;
    s = strchr(d, ':'); s = s ? s + 1 : d;
    for (; (s = strchr(s, '/')); *s++ = '/') {
        int k; *s = 0; k = fs_kind(d);
        if (k == 1) return err("  %s is a file, but a drawer is needed there.\n", d);
        if (!k) { if (!jline("M %s\n", d) || !fs_mkdir(d)) return err("  The drawer %s could not be created.\n", d); rc_str(&t->mk, &t->nmk, d); }
    }
    return 1;
}
/* A number whose cr-<n> names are free next to this file. One may be taken: AmigaDOS will not delete a file some program
 * has open, so an earlier run can have left its .old behind. Using that name again would make undo() put back the wrong file. */
static u32 fresh(Tx *t, const char *path)
{
    char o[PATHN], n[PATHN];
    do { t->tmp++; side(path, t->tmp, "old", o); side(path, t->tmp, "new", n); } while (fs_kind(o) || fs_kind(n));
    return t->tmp;
}
static const char *tmpfor(Tx *t, const char *path, char *o) { side(path, fresh(t, path), "new", o); return jline("T %s\n", o) ? o : 0; }

int copy_file(const char *a, const char *b)
{
    File *f = f_open(a, 'r'), *g; u8 *m; i32 n; int ok = 1;
    if (!f) return 0;
    if (!(g = f_open(b, 'w'))) { f_close(f); return 0; }
    m = xalloc(16384);
    while ((n = f_read(f, m, 16384)) > 0) if (!f_write(g, m, (u32)n)) { ok = 0; break; }
    xfree(m); f_close(f);
    return f_close(g) && ok && n == 0;
}

/* ---- the journal, read back ---- */
typedef struct { char *t; char **l; u32 n; int c, e; } Jn;
static int jread(Jn *j)
{
    char p[PATHN], *s, *e; memset(j, 0, sizeof *j);
    j->t = fs_load(home(p, "journal"), 0, 8u << 20);
    if (!j->t) return 0;
    for (s = j->t; (e = strchr(s, '\n')); s = e + 1) {     /* a last line without its newline never happened */
        *e = 0;
        if (!(j->n & 63)) j->l = xrealloc(j->l, (j->n + 64) * sizeof *j->l);
        j->l[j->n++] = s;
        if (!strcmp(s, "C")) j->c = 1;
        if (!strcmp(s, "E")) j->e = 1;
    }
    return 1;
}
/* "P n existed kind bname path" / "D n existed kind bname path" */
static int jact(char *l, Act *a)
{
    char *q = l + 2; memset(a, 0, sizeof *a);
    if ((*l != 'P' && *l != 'D') || l[1] != ' ') return 0;
    a->op = *l; a->n = to_u32(q); if (!(q = strchr(q, ' '))) return 0;
    a->existed = q[1] == '1'; a->back = q[3]; q += 5;
    { char *e = strchr(q, ' '); u32 k; if (!e) return 0; k = (u32)(e - q); if (k > 31) return 0; memcpy(a->bname, q, k); a->path = e + 1; }
    return 1;
}
/* Our own cr-<n> files that are still in use are written down and tried again by every later run */
static int ours(const char *p) { const char *s = strrchr(p, '/'), *c = strrchr(p, ':'); s = s ? s + 1 : c ? c + 1 : p; if (strncmp(s, "cr-", 3) || !is_digit(s[3])) return 0; for (s += 3; is_digit(*s); s++) ; return !strcmp(s, ".old") || !strcmp(s, ".new"); }
static void later(const char *p)
{
    char q[PATHN]; char *t = fs_load(home(q, "leftover.txt"), 0, 65536), *l; File *f; u32 k = strlen(p);
    for (l = t; l && (l = strstr(l, p)); l++) if ((l == t || l[-1] == '\n') && l[k] == '\n') { xfree(t); return; }
    xfree(t);
    if ((f = f_open(q, 'a'))) { f_write(f, p, k); f_write(f, "\n", 1); f_close(f); }
}
static void sweep(void)
{
    char q[PATHN]; char *t = fs_load(home(q, "leftover.txt"), 0, 65536), *l, *e, *w; int left = 0;
    if (!t) return;
    for (l = w = t; (e = strchr(l, '\n')); l = e + 1) {
        *e = 0;
        if (ours(l) && fs_kind(l) == 1 && !fs_delete(l)) { u32 k = strlen(l); memmove(w, l, k); w[k] = '\n'; w += k + 1; left = 1; }
    }
    if (left) fs_save(q, t, (u32)(w - t)); else fs_delete(q);
    xfree(t);
}
static void kill(const char *p)
{
    if (!fs_kind(p) || fs_delete(p)) return;
    if (ours(p)) { later(p); out("  A file that was replaced is still in use. " APP " will delete it later (%s).\n", p); }
    else out("  (Could not delete %s; it can be removed by hand.)\n", p);
}
static int undo(Jn *j)
{
    u32 i; Act a; char o[PATHN], n[PATHN]; int ok = 1;
    if (j->c) for (i = j->n; i--;) {
        if (!jact(j->l[i], &a)) continue;
        side(a.path, a.n, "old", o); side(a.path, a.n, "new", n);
        if (fs_kind(o)) { if (a.op == 'P' && fs_kind(a.path) && !fs_delete(a.path)) fs_rename(a.path, n);   /* in use: aside, it goes with the T lines */
            if (!fs_rename(o, a.path)) { ok = err("  %s could not be put back; the original is %s\n", a.path, o); } }
        else if (a.op == 'P' && !a.existed && !fs_kind(n) && fs_kind(a.path)) fs_delete(a.path);
    }
    for (i = 0; i < j->n; i++) if (j->l[i][0] == 'T' && j->l[i][1] == ' ') kill(j->l[i] + 2);
    for (i = j->n; i--;) if (j->l[i][0] == 'M' && j->l[i][1] == ' ' && fs_kind(j->l[i] + 2) == 2) fs_delete(j->l[i] + 2);   /* only goes if empty */
    { char p[PATHN]; if (fs_kind(home(p, "db/new"))) fs_delete(p); }
    return ok;
}
static int finish(Jn *j)
{
    u32 i; Act a; char o[PATHN], b[PATHN], p[PATHN]; int ok = 1;
    for (i = 0; i < j->n; i++) {
        char *l = j->l[i];
        if (jact(l, &a)) {
            side(a.path, a.n, "old", o);
            if (!fs_kind(o)) continue;
            if (a.back != '-') {
                home(b, "backup/%s", a.bname); home(p, "backup/part");
                if (fs_kind(b) != 1 || !fs_rename(o, b)) {      /* another disk: copy, then rename so a half copy never counts */
                    if (fs_kind(b)) { kill(o); continue; }
                    if (!copy_file(o, p) || !fs_rename(p, b)) { ok = err("  The saved copy of %s could not be stored; it is still at %s\n", a.path, o); continue; }
                }
            }
            kill(o);
        } else if (l[0] == 'W') { char n[PATHN]; home(p, "db/%s.pkg", l + 2); if (fs_kind(home(n, "db/new"))) { if (fs_kind(p)) fs_delete(p); if (!fs_rename(n, p)) ok = err("  The record of what was installed could not be saved.\n"); } }
        else if (l[0] == 'Z') { home(p, "db/%s.pkg", l + 2); kill(p); }
        else if (l[0] == 'G') { home(p, "backup/%s", l + 2); kill(p); }
        else if (l[0] == 'K' && fs_kind(l + 2) == 2) fs_delete(l + 2);
        else if (l[0] == 'T') kill(l + 2);
    }
    return ok;
}
static void jdone(Jn *j) { char p[PATHN]; xfree(j->l); xfree(j->t); fs_delete(home(p, "journal")); }
int do_recover(void)
{
    Jn j; int ok; char p[PATHN];
    if (!inst_recover()) return 0;
    if (!fs_kind(home(p, "journal"))) { sweep(); return 1; }
    if (!jread(&j)) return err("The file %s cannot be read, so an interrupted install cannot be repaired.\n", p);
    out("The last run was interrupted. %s\n", T(j.e ? "Finishing it..." : "Putting everything back as it was..."));
    ok = j.e ? finish(&j) : undo(&j);
    if (!ok) { out("Not everything could be repaired, so nothing else will be done for now.\nFix the problem above and run " CMD " again.\n"); return 0; }
    jdone(&j); out("Done.\n");
    return 1;
}
void step(const char *what, u32 i, u32 n)                 /* a lot of files: say how far. what = 0: done */
{
    if (n <= 30 || (what && i % 10)) return;
    if (g_ui) ui_progress(what, i * 100 / n); else if (what) out("\r  %u of %u files  ", i, n); else out("\r%60s\r", "");
}
static const char *leaf(const char *p) { const char *a = strrchr(p, '/'), *b = strrchr(p, ':'); return a && a > b ? a + 1 : b ? b + 1 : p; }
void hash_note(const char *path, u32 at, u32 of)           /* a checksum that takes more than two seconds says how far it is */
{
    static u32 since, last; static u8 shown; u32 pc; char t[100];
    if (!of) { if (shown) { if (g_ui) ui_progress(0, 0); else out("\r%60s\r", ""); } shown = 0; since = 0; return; }
    if (!since) { since = now_secs(); last = 0; return; }
    if (now_secs() - since < 2 || (shown && now_secs() == last)) return;
    last = now_secs(); shown = 1; pc = at / (of / 100);
    if (g_ui) { fmt(t, sizeof t, T("\1Checking %s"), leaf(path)); ui_progress(t, pc); } else out("\r  %s %u%%  ", leaf(path), pc);
}
static int tx_begin(Tx *t, const char *id) { char p[PATHN]; memset(t, 0, sizeof *t); scpy(t->id, 64, id); return fs_save(home(p, "journal"), "CRATEJ1\n", 8); }
static void tx_free(Tx *t) { u32 i; for (i = 0; i < t->n; i++) xfree(t->a[i].path); xfree(t->a); for (i = 0; i < t->nmk; i++) xfree(t->mk[i]); xfree(t->mk); }
static int tx_fail(Tx *t) { Jn j; if (jread(&j) && undo(&j)) jdone(&j); tx_free(t); return 0; }
static int tx_commit(Tx *t, const char *rec, char **rmdirs, u32 nrm, char **gone, u32 ngone)   /* rec: 'W name' or 'Z name' */
{
    char p[PATHN], q[PATHN], *b = xalloc(900); File *f; u32 i; int ok = 1, n; Jn j;
    f = f_open(home(p, "journal"), 'a');
    if (!f) { xfree(b); return tx_fail(t); }
#define L(...) do { n = fmt(b, 900, __VA_ARGS__); ok &= n > 0 && f_write(f, b, (u32)n); } while (0)
    for (i = 0; i < t->n; i++) { Act *a = &t->a[i]; L("%c %u %d %c %s %s\n", a->op, a->n, a->existed, a->back ? a->back : '-', a->back ? a->bname : "-", a->path); }
    L("%s\n", rec);
    for (i = 0; i < ngone; i++) L("G %s\n", gone[i]);
    for (i = nrm; i--;) L("K %s\n", rmdirs[i]);
#undef L
    ok &= f_close(f); xfree(b);
    if (!ok || !jline("C\n")) { err("  The disk is full.\n"); return tx_fail(t); }
    for (i = 0; i < t->n && ok; i++) {
        Act *a = &t->a[i]; step(T(a->op == 'P' ? "\1Putting the files in place" : "\1Removing"), i, t->n); side(a->path, a->n, "old", p); side(a->path, a->n, "new", q);
        if (a->existed && !fs_rename(a->path, p)) ok = err("  %s could not be replaced (is it in use or write-protected?).\n", a->path);
        else if (a->op == 'P' && !fs_rename(q, a->path)) ok = err("  %s could not be put in place.\n", a->path);
    }
    step(0, 0, t->n);
    if (!ok || !jline("E\n")) return tx_fail(t);
    ok = jread(&j) && finish(&j);
    if (ok) jdone(&j);
    tx_free(t);
    return ok;
}
int rc_replace(const Rcpt *r)
{
    Tx t; char p[PATHN], dn[32], rec[40]; if (!tx_begin(&t, r->id)) return 0;
    db_name(r->id, dn); fmt(rec, sizeof rec, "W %s", dn);
    return rc_save(r, home(p, "db/new")) ? tx_commit(&t, rec, 0, 0, 0, 0) : tx_fail(&t);
}
static void backup(Tx *t, Act *a, char kind)
{
    char p[PATHN]; u32 s = now_stamp();
    do fmt(a->bname, sizeof a->bname, "%u-%u.%c", s, ++t->bak, kind); while (fs_kind(home(p, "backup/%s", a->bname)));
    a->back = kind;
}

/* ---- S:User-Startup ---- */
#define STARTUP "S:User-Startup"
static char *startup_with(const char *id, const char *add, u32 *len)       /* current text minus our block, plus a new one */
{
    char a[100], z[100], *t = fs_kind(STARTUP) ? fs_load(STARTUP, 0, 1u << 20) : xstrdup(""), *s, *e, *o; u32 n;
    if (!t) return 0;
    fmt(a, sizeof a, ";BEGIN " APP " %s\n", id); fmt(z, sizeof z, ";END " APP " %s\n", id);
    if ((s = strstr(t, a)) && (s == t || s[-1] == '\n') && (e = strstr(s, z))) { e += strlen(z); memmove(s, e, strlen(e) + 1); }
    n = strlen(t); o = xalloc(n + (add ? strlen(add) : 0) + 220);
    n = (u32)fmt(o, n + 2, "%s%s", t, n && t[n - 1] != '\n' && add ? "\n" : "");
    if (add) n += (u32)fmt(o + n, strlen(add) + 210, "%s%s%s%s", a, add, add[0] && add[strlen(add) - 1] == '\n' ? "" : "\n", z);
    xfree(t); *len = n;
    return o;
}

/* ---- who owns what ---- */
typedef struct { u32 h; u32 own; } Own;
typedef struct { Own *o; u32 n; char (*id)[64]; u32 nid; const char *skip; } Owners;
static u32 hash(const char *s) { u32 h = 5381; for (; *s; s++) h = (h << 5) + h + (u32)lc(*s); return h; }
static void own(Owners *w, const char *path) { if (!(w->n & 255)) w->o = xrealloc(w->o, (w->n + 256) * sizeof *w->o); w->o[w->n].h = hash(path); w->o[w->n++].own = w->nid - 1; }
static void own_id(Owners *w, const char *id) { if (!(w->nid & 31)) w->id = xrealloc(w->id, (w->nid + 32) * 64); scpy(w->id[w->nid++], 64, id); }
static int own_cb(void *u, Rcpt *r) { Owners *w = u; u32 i; if (strcmp(r->id, w->skip)) { own_id(w, r->id); for (i = 0; i < r->nf; i++) own(w, r->f[i].path); } return 1; }
static int ami_cb(void *u, const char *n, int k)           /* amipkg publishes its records for others to respect */
{
    Owners *w = u; char p[PATHN], *t, *l, *e;
    if (k != 1 || !ends_ci(n, ".files") || fmt(p, sizeof p, "AMIPKG:db/files/%s", n) < 0 || !(t = fs_load(p, 0, 4u << 20))) return 1;
    fmt(p, 64, "%s (installed by amipkg)", n); own_id(w, p);
    for (l = t; *l; l = e + 1) { char *b; if (!(e = strchr(l, '\n'))) break; *e = 0; if ((b = strrchr(l, '|'))) *b = 0; if (*l && *l != '#') own(w, l); }
    xfree(t);
    return 1;
}
static void owners(Owners *w, const char *skip) { memset(w, 0, sizeof *w); w->skip = skip; rc_each(own_cb, w); if (fs_assign_ok("AMIPKG:")) fs_list("AMIPKG:db/files", ami_cb, w); }
static const char *owner(Owners *w, const char *path) { u32 i, h = hash(path); for (i = 0; i < w->n; i++) if (w->o[i].h == h) return w->id[w->o[i].own]; return 0; }

/* ---- writing files ---- */
typedef struct { File *f; Sha256 s; u8 head[64]; u32 n; Look look; } Wr;
static int wr(void *u, const u8 *p, u32 n) { Wr *w = u; if (w->n < 64) { u32 k = 64 - w->n; memcpy(w->head + w->n, p, k < n ? k : n); } w->n += n; if (!w->look.no) look_feed(&w->look, p, n); sha256_add(&w->s, p, n); return !broke() && f_write(w->f, p, n); }
int unpack_to(File *f, const LhaEnt *e, const char *path)     /* one file, with its protection bits and comment */
{
    Wr *o = xalloc(sizeof *o); int ok = 0; sha256_init(&o->s);
    if ((o->f = f_open(path, 'w'))) { ok = lha_unpack(f, e, wr, o); ok &= f_close(o->f); }
    xfree(o); if (!ok) return 0;
    if (e->has_attr && ((u32)e->attr & 0xfau & ~0x10u)) fs_protect(path, (u32)e->attr & 0xfau & ~0x10u);
    if (e->comment) fs_comment(path, e->comment);
    return 1;
}
static int is_lib(const char *p) { static const char *const e[] = {".library",".device",".mcc",".mcp",".mui",".class",".gadget",".datatype",".resource",0}; int i; for (i = 0; e[i]; i++) if (ends_ci(p, e[i])) return 1; return 0; }
void file_ver(const char *path, const char *name, char *o, u32 n) { u32 l; u8 *b = (u8 *)fs_load(path, &l, 4u << 20); o[0] = 0; if (b) { ver_scan(b, l, name, o, n); xfree(b); } }
static u8 *icon(const char *path, u32 *n)
{
    u8 *b = (u8 *)fs_load(path, n, 1u << 20);
    if (b && (*n < 0x42 || b[0] != 0xE3 || b[1] != 0x10)) { xfree(b); b = 0; }
    if (b) { memset(b + 0x3A, 0, 8); b[0x30] = 2; b[0x3A] = b[0x3E] = 0x80; }     /* a drawer, with no fixed position */
    return b;
}
void drawer_icon(const char *d)                           /* so it shows up in Workbench */
{
    char p[PATHN]; u32 n = 0; u8 *b; if (fmt(p, sizeof p, "%s.info", d) < 0 || fs_kind(p)) return;
    if ((b = icon("ENVARC:Sys/def_drawer.info", &n))) { fs_save(p, b, n); xfree(b); }
}
int startup_set(const char *id, const char *text)          /* our lines in S:User-Startup, the same safe way as everything else */
{
    Tx t; char fin[PATHN], tmp[PATHN], *all; u32 n; int ok;
    if (!fs_canon(STARTUP, fin, PATHN) || !(all = startup_with(id, text, &n))) return 0;
    if (!tx_begin(&t, id)) { xfree(all); return 0; }
    ok = tmpfor(&t, fin, tmp) && fs_save(tmp, all, n); xfree(all);
    if (!ok) return tx_fail(&t);
    act(&t, 'P', fin, t.tmp);
    return tx_commit(&t, "N", 0, 0, 0, 0);
}
static int run_script(const char *text, const char *what)
{
    char p[PATHN], c[PATHN + 20]; int rc, n; char *b = xalloc(strlen(text) + 20);
    n = fmt(b, strlen(text) + 20, "FailAt 21\n%s", text);
    if (!fs_save(home(p, "cache/script"), b, (u32)n)) { xfree(b); return err("  The %s commands could not be prepared.\n", what); }
    xfree(b); fmt(c, sizeof c, "Execute \"%s\"", p);
    rc = run_command(c); fs_delete(p);
    return rc >= 0 && rc < 10;
}

const char *owned_by(void *u, const char *p) { return owner(u, p); }
int g_other;                                              /* the last archive was of another program than the one found */
/* What the user made their own when they had it without us: icons (their tooltypes) and settings. The package's copy never replaces it. */
static int personal(const char *p)
{
    static const char *const E[] = {".info", ".prefs", ".cfg", ".config", ".conf", ".ini", ".prf", ".settings", ".rc", "rc", ".key", ".keyfile", ".pref", ".options", 0}; int i;
    for (i = 0; E[i]; i++) if (ends_ci(p, E[i]) && (E[i][0] == '.' || leaf(p)[0] == '.')) return 1;
    return !cincmp(p, "ENV", 3) || has_ci(p, "/Env-Archive/");
}
int do_install(const Pkg *k, const char *archive, int autoinst)
{
    File *f = f_open(archive, 'r'); Lha a; Plan pl; Tx t; Owners w; Rcpt *old = 0, *nw = 0; u32 i, q; int rc = 0, kept = 0, saved = 0; char fin[PATHN], tmp[PATHN], *gone[1]; char **g = 0; u32 ng = 0;
    (void)gone;
    memset(&pl, 0, sizeof pl); memset(&w, 0, sizeof w);
    if (!f) return err("  The downloaded file cannot be opened.\n");
    if (!arc_open(&a, &f, k->raw ? strrchr(k->apath, '/') + 1 : "", k->raw)) { f_close(f); return err("  %s cannot be unpacked: %s.\n", k->name, a.why); }
    if (!k->over[0] && !k->adopted && !k->root[0] && (k->aminet ? !k->data : !k->hasrec) && k->inst != 2 && strcmp(k->id, SELF)) {      /* an installer of its own? */
        Inst in; old = rc_load(k->id);
        if (!(old && old->adopted) && inst_find(f, &a, &in)) {
            Pkg *kk = (Pkg *)k; int go = k->inst == 1;
            if (!go && (o_yes || o_inst)) go = o_inst || (old && old->inst);
            else if (!go) {
                out("\n  %s has its own installer (%s). It puts things where they belong, such as\n  fonts, devices and startup lines, and may ask you questions. " APP " writes down\n  everything it changes, so Undo and Remove can put it all back.\n  Without it, the files only go into a drawer.\n", k->name, leaf(in.file));
                g_go = T("Run its installer"); g_nogo = T("Only unpack"); go = ask("Run its installer?") == 1; g_go = g_nogo = 0;
            }
            kk->inst = go ? 1 : 2;
            if (go) { owners(&w, k->id); rc = do_installer(k, f, &a, &in, autoinst, owned_by, &w); if (!rc) out("  %s was not installed; everything is as it was.\n", k->name); goto out0; }
        }
        rc_free(old); old = 0;
    }
    if (!plan_make(k, &a, &pl)) { out(pl.other ? "  Not touched: %s%s.\n" : "  %s cannot be installed: %s.\n", pl.other ? "" : k->name, pl.why); g_other = pl.other; goto out0; }
    old = rc_load(k->id); owners(&w, k->id);
    { struct { char v[64]; u32 kb; } vol[8]; int nv = 0, x;     /* room on every disk involved? */
      for (i = 0; i < pl.n; i++) {
        char *c;
        if (pl.it[i].kind != IT_COPY || !fs_canon(pl.it[i].dest, fin, PATHN) || !(c = strchr(fin, ':')) || c - fin > 60) continue;
        c[1] = 0; for (x = 0; x < nv; x++) if (!cicmp(vol[x].v, fin)) break;
        if (x == nv) { if (nv == 8) continue; scpy(vol[x].v, 64, fin); vol[nv++].kb = 64; }
        vol[x].kb += a.e[pl.it[i].ent].size / 1024 + 1;
      }
      for (x = 0; x < nv; x++) { u32 fr = fs_free_kb(vol[x].v); if (fr < vol[x].kb) { out("  Not enough room on %s (%u KB needed, %u KB free).\n", vol[x].v, vol[x].kb, fr); goto out0; } } }
    if (pl.pre && !run_script(pl.pre, "before-install")) { out("  %s's own check said no, so nothing was installed.\n", k->name); goto out0; }
    if (!k->aminet && !strcmp(k->id, SELF) && !strcmp(src_name(k), SELFREPO) && fs_kind(home(fin, "crate")) == 1 && !copy_file(fin, home(tmp, "crate-previous"))) { out("  No copy of this version could be kept, so nothing was changed.\n"); goto out0; }      /* if the power goes between the old one leaving and the new one arriving, this can still repair it */
    if (!tx_begin(&t, k->id)) { out("  " APP " cannot write to its own drawer.\n"); goto out0; }
    nw = rc_new(); scpy(nw->id, 64, k->id); scpy(nw->version, 48, k->version); scpy(nw->sortver, 48, k->sortver); scpy(nw->repo, 32, src_name(k));
    scpy(nw->name, 80, k->name); scpy(nw->desc, 120, k->desc);
    if (plan_where(k) == W_FREE) scpy(nw->into, PATHN, k->into);
    nw->adopted = k->over[0] || k->adopted || (old && old->adopted);
    if (pl.root[0]) { const char *l = leaf(pl.root); u32 n = (u32)(l - pl.root); scpy(nw->root, PATHN, pl.root); scpy(nw->loose, PATHN, pl.loose); scpy(nw->as, 128, pl.as); memcpy(nw->into, pl.root, n); nw->into[n && pl.root[n - 1] == '/' ? n - 1 : n] = 0; }
    if (k->aminet) { scpy(nw->apath, 64, k->apath); scpy(nw->asize, 10, k->asize); nw->aday = k->aday; }
    nw->autoinst = old ? old->autoinst && autoinst : autoinst; nw->held = old ? old->held : 0;
    for (i = 0; i < (u32)k->ndep; i++) rc_str(&nw->dep, &nw->nd, k->dep[i].id);
    for (i = 0; old && i < old->nu; i++) rc_str(&nw->use, &nw->nu, old->use[i]);
    for (i = 0; i < (u32)k->nprov; i++) rc_str(&nw->prov, &nw->np, k->prov[i]);
    for (i = 0; old && i < old->ny; i++) rc_str(&nw->y, &nw->ny, old->y[i]);      /* its installer's doing, once */
    for (i = 0; old && i < old->nb; i++) if (old->b[i].kind == 'G') rc_back(nw, 'G', old->b[i].name, old->b[i].path);
    if (pl.rem) { char *s = pl.rem, *e; for (; (e = strchr(s, '\n')); s = e + 1) { *e = 0; rc_str(&nw->x, &nw->nx, s); } }

    for (i = 0; i < pl.n; i++) {
        Item *it = &pl.it[i]; const LhaEnt *e = it->ent != 0xffffffffu ? &a.e[it->ent] : 0; Act *ac; char sha[65], had[65]; const char *who; RFile *mine; Wr *o; int kind;
        step(T("\1Unpacking"), i, pl.n);
        if (broke()) { out("  Stopped.\n"); goto fail; }
        if (!fs_canon(it->dest, fin, sizeof fin) || strlen(fin) > 235) { out("  The path %s is not usable on this Amiga.\n", it->dest); goto fail; }
        if (it->kind == IT_STARTUP) {
            char *txt = 0, *all; u32 n; int ok;
            if (it->text) txt = xstrdup(it->text);
            else { o = xalloc(sizeof *o); if ((o->f = f_open(home(tmp, "cache/startup"), 'w'))) { sha256_init(&o->s); ok = lha_unpack(f, e, wr, o); if (f_close(o->f) && ok) txt = fs_load(tmp, 0, 65536); fs_delete(tmp); } xfree(o); }
            all = txt ? startup_with(k->id, txt, &n) : 0; xfree(txt);
            if (!all || !parents(&t, fin) || !tmpfor(&t, fin, tmp) || !fs_save(tmp, all, n)) { xfree(all); out("  S:User-Startup could not be prepared.\n"); goto fail; }
            xfree(all); act(&t, 'P', fin, t.tmp); rc_str(&nw->s, &nw->ns, fin);
            continue;
        }
        if (!parents(&t, fin)) goto fail;
        if (!tmpfor(&t, fin, tmp)) { out("  The disk is full.\n"); goto fail; }
        o = xalloc(sizeof *o); sha256_init(&o->s);
        if (it->kind == IT_ICON) {
            u32 n = 0; u8 *b = icon("ENVARC:Sys/def_drawer.info", &n); int ok;
            if (!b && e) { char x[PATHN]; o->f = f_open(home(x, "cache/icon"), 'w'); if (o->f) { ok = lha_unpack(f, e, wr, o); if (f_close(o->f) && ok) b = icon(x, &n); fs_delete(x); } sha256_init(&o->s); }
            if (!b) { xfree(o); continue; }                    /* cosmetic: no icon beats no program */
            sha256_add(&o->s, b, n); ok = fs_save(tmp, b, n); xfree(b);
            if (!ok) { xfree(o); out("  The disk is full.\n"); goto fail; }
        } else {
            int ok = 0; u32 prot;
            if ((o->f = f_open(tmp, 'w'))) { ok = lha_unpack(f, e, wr, o); ok &= f_close(o->f); }
            if (!ok) { xfree(o); out(broke() ? "  Stopped.\n" : "  %s could not be unpacked (damaged archive or full disk).\n", e->name); goto fail; }
            prot = e->has_attr ? (u32)e->attr & 0xffu & ~0x10u : 0;
            prot &= ~5u;                                       /* always readable and deletable */
            if (it->script && o->n > 1 && o->head[0] >= 9 && o->head[0] < 127 && o->head[1] >= 9 && !strchr(leaf(fin), '.')) prot |= 0x40;
            if (prot) fs_protect(tmp, prot);
            if (e->comment) fs_comment(tmp, e->comment);
        }
        sha256_hex(&o->s, sha); xfree(o);
        kind = fs_kind(fin); mine = old ? rc_find(old, fin) : 0; who = owner(&w, fin);
        if (kind == 2) { out("  %s is a drawer, but the package has a file with that name.\n", fin); goto fail; }
        if (kind == 1) {
            if (!sha256_file(fin, had)) { out("  %s cannot be read.\n", fin); goto fail; }
            if (who && !mine) {
                if (strcmp(had, sha) && !is_lib(fin)) { out("  %s belongs to %s, so it will not be overwritten.\n", fin, who); goto fail; }
                if (strcmp(had, sha)) out("  Leaving %s alone: it belongs to %s.\n", leaf(fin), who);
                kept++; continue;
            }
            if (!mine && nw->adopted && personal(fin)) { kept++; continue; }
            if (!mine && !strcmp(had, sha)) { kept++; continue; }     /* the very same file was already here: stays the user's */
            if ((!mine || strcmp(had, mine->sha)) && is_lib(fin)) {          /* the user's own, or updated by hand since */
                char v0[40], v1[40]; file_ver(fin, leaf(fin), v0, 40); file_ver(tmp, leaf(fin), v1, 40);
                if (v0[0] && v1[0] && ver_cmp(v0, v1) > 0) { out("  Keeping your newer %s (%s; the package has %s).\n", leaf(fin), v0, v1); kept++; continue; }
            }
            if (mine && strcmp(had, mine->sha) && strcmp(had, sha)) {
                if (ends_ci(fin, ".info")) { rc_file(nw, fin, mine->sha); kept++; continue; }   /* Workbench rewrites icons when they are moved */
                ac = act(&t, 'P', fin, t.tmp); backup(&t, ac, 'U'); saved++;
                out("  You changed %s; your copy is saved as backup/%s in " APP "'s drawer.\n", fin, ac->bname);
            } else {
                ac = act(&t, 'P', fin, t.tmp);
                if (!mine) { backup(&t, ac, 'O'); rc_back(nw, 'O', ac->bname, fin); saved++; }
            }
        } else act(&t, 'P', fin, t.tmp);
        rc_file(nw, fin, sha);
    }
    if (!nw->nf && !kept) { out("  There is nothing in this package to install.\n"); goto fail; }
    if (old) {                                               /* what the old version had and the new one does not */
        for (i = 0; i < old->nf; i++) {
            char had[65]; RBack *b = 0;
            if (rc_find(nw, old->f[i].path) || fs_kind(old->f[i].path) != 1) continue;
            if (!sha256_file(old->f[i].path, had) || strcmp(had, old->f[i].sha)) { if (!is_lib(old->f[i].path)) out("  Leaving %s: you changed it.\n", old->f[i].path); continue; }
            for (q = 0; q < old->nb; q++) if (old->b[q].kind == 'O' && !cicmp(old->b[q].path, old->f[i].path)) b = &old->b[q];
            if (b) { char s[PATHN]; if (!tmpfor(&t, old->f[i].path, tmp) || !copy_file(home(s, "backup/%s", b->name), tmp)) { out("  %s could not be restored.\n", old->f[i].path); goto fail; } act(&t, 'P', old->f[i].path, t.tmp); rc_str(&g, &ng, b->name); }
            else { u32 z = fresh(&t, old->f[i].path); act(&t, 'D', old->f[i].path, z); }
        }
        for (i = 0; i < old->nb; i++) if (old->b[i].kind == 'O' && rc_find(nw, old->b[i].path)) rc_back(nw, 'O', old->b[i].name, old->b[i].path);
        for (i = 0; i < old->nm; i++) rc_str(&nw->m, &nw->nm, old->m[i]);
        if (old->ns && !nw->ns) { u32 n; char *all = startup_with(k->id, 0, &n); if (all && tmpfor(&t, old->s[0], tmp) && fs_save(tmp, all, n)) act(&t, 'P', old->s[0], t.tmp); xfree(all); }
    }
    for (i = 0; i < t.nmk; i++) rc_str(&nw->m, &nw->nm, t.mk[i]);
    { char dn[32], rec[40], p[PATHN]; db_name(k->id, dn); fmt(rec, sizeof rec, "W %s", dn);
      if (!rc_save(nw, home(p, "db/new"))) { out("  The disk is full.\n"); goto fail; }
      if (!tx_commit(&t, rec, 0, 0, g, ng)) { out("  %s was not installed; everything is as it was.\n", k->name); goto out0; } }
    rc = 1; inst_drop(k->id);
    if (pl.post && !run_script(pl.post, "after-install")) out("  Its after-install commands reported a problem; the files are in place.\n");
    i = ver_unknown(k->version) || ends_ci(k->name, k->version);
    out(nw->nf == 1 ? "  %s%s%s is installed (%u file%s).\n" : "  %s%s%s is installed (%u files%s).\n", k->name, i ? "" : " ", i ? "" : k->version, nw->nf, T(saved ? ", replaced files saved" : ""));
    if (k->aminet) { out("  You will find it in %s%s.\n", pl.where, k->raw ? "" : ""); if (pl.nlib) out(pl.nlib > 1 ? "  %s and %d more went into the system too, unless you had newer ones.\n" : "  %s went into the system too, unless you had a newer one.\n", pl.lib, pl.nlib - 1); }
    if (nw->ns) out("  It added lines to S:User-Startup. Restart the Amiga to use them.\n");
    if (!k->aminet && !strcmp(k->id, SELF) && !strcmp(nw->repo, SELFREPO)) out("  Close " APP " and start it again to use the new version.\n");
    if (pl.note[0]) out("  Note: %s\n", pl.note);
    goto out0;
fail:
    tx_fail(&t); out("  %s was not installed; everything is as it was.\n", k->name);
out0:
    for (i = 0; i < ng; i++) xfree(g[i]);
    xfree(g); plan_free(&pl); lha_free(&a); f_close(f); arc_done(); rc_free(old); rc_free(nw); xfree(w.o); xfree(w.id);
    return rc;
}

/* The user's copy is the very version the package has: nothing is changed on their disk, it is only written down. */
static int nowhere(void *u, const u8 *p, u32 n) { sha256_add(u, p, n); return !broke(); }
int do_adopt(const Pkg *k, const char *archive)
{
    File *f = f_open(archive, 'r'); Lha a; Plan pl; Owners w; Rcpt *nw; u32 i, n = 0, miss = 0, diff = 0; int rc = 0; char fin[PATHN], q[PATHN], had[65], sha[65]; Sha256 s;
    if (!f) return err("  The downloaded file cannot be opened.\n");
    memset(&pl, 0, sizeof pl); memset(&w, 0, sizeof w);
    if (!arc_open(&a, &f, "", 0)) { f_close(f); return err("  %s cannot be unpacked: %s.\n", k->name, a.why); }
    nw = rc_new();
    if (!plan_make(k, &a, &pl)) { out(pl.other ? "  Not touched: %s%s.\n" : "  %s cannot be taken on: %s.\n", pl.other ? "" : k->name, pl.why); g_other = pl.other; goto end; }
    owners(&w, k->id); out("  Comparing it with the package...\n");
    scpy(nw->id, 64, k->id); scpy(nw->version, 48, k->version); scpy(nw->sortver, 48, k->sortver); scpy(nw->repo, 32, src_name(k)); scpy(nw->name, 80, k->name); scpy(nw->desc, 120, k->desc);
    if (k->aminet) { scpy(nw->apath, 64, k->apath); scpy(nw->asize, 10, k->asize); nw->aday = k->aday; }
    if (pl.root[0]) { const char *l = leaf(pl.root); u32 z = (u32)(l - pl.root); scpy(nw->root, PATHN, pl.root); scpy(nw->loose, PATHN, pl.loose); scpy(nw->as, 128, pl.as); memcpy(nw->into, pl.root, z); nw->into[z && pl.root[z - 1] == '/' ? z - 1 : z] = 0; if (!pl.loose[0]) rc_str(&nw->m, &nw->nm, pl.root); }
    nw->adopted = 1;
    for (i = 0; i < (u32)k->ndep; i++) rc_str(&nw->dep, &nw->nd, k->dep[i].id);
    for (i = 0; i < (u32)k->nprov; i++) rc_str(&nw->prov, &nw->np, k->prov[i]);
    for (i = 0; i < pl.n; i++) {
        Item *it = &pl.it[i]; int same; char *c; step(T("\1Checking its files"), i, pl.n); if (broke()) { out("  Stopped.\n"); goto end; }
        if (it->kind != IT_COPY || !fs_canon(it->dest, fin, PATHN)) continue;
        if (fs_kind(fin) != 1) { miss++; continue; }
        sha256_init(&s); if (!lha_unpack(f, &a.e[it->ent], nowhere, &s)) { out(broke() ? "  Stopped.\n" : "  The archive is damaged.\n"); goto end; }
        sha256_hex(&s, sha); if (!sha256_file(fin, had)) { out("  %s cannot be read.\n", fin); goto end; }
        same = !strcmp(sha, had);
        if (!same && !cicmp(fin, k->over)) { rc = 2; goto end; }
        if (!same || owner(&w, fin)) { diff += !same; continue; }
        rc_file(nw, fin, sha); n++;
        if (pl.root[0] && !pl.loose[0] && strlen(fin) > strlen(pl.root) && !cincmp(fin, pl.root, strlen(pl.root))) for (c = fin + strlen(pl.root) + 1; (c = strchr(c, '/')); *c++ = '/') { u32 z; *c = 0; for (z = 0; z < nw->nm && cicmp(nw->m[z], fin); z++) ; if (z == nw->nm) rc_str(&nw->m, &nw->nm, fin); }
    }
    if (!n) { out("  None of its files are the package's, so there is nothing to look after.\n"); goto end; }
    if (!rc_replace(nw)) { out("  That could not be saved.\n"); goto end; }
    out("  " APP " looks after %s now. Files that are the package's own: %u.\n", k->name, n);
    if (diff) out("  Files that are different, such as icons or settings: %u. They stay as you have them.\n", diff);
    if (miss) out("  Files the package also has that are not there: %u. They are left out.\n", miss);
    out("  Nothing on your disk was changed.\n"); rc = 1;
end:
    (void)q; plan_free(&pl); lha_free(&a); f_close(f); arc_done(); rc_free(nw); xfree(w.o); xfree(w.id);
    return rc;
}
int rc_forget(const char *id)                              /* stop looking after it. Its files stay */
{
    Tx t; char dn[32], rec[40]; if (!tx_begin(&t, id)) return 0;
    db_name(id, dn); fmt(rec, sizeof rec, "Z %s", dn);
    return tx_commit(&t, rec, 0, 0, 0, 0);
}
int do_remove(const char *id)
{
    Rcpt *r = rc_load(id); Tx t; u32 i, q; char tmp[PATHN], had[65], had_p[PATHN], dn[32], rec[40]; char **g = 0; u32 ng = 0; int ok = 0, left = 0;
    if (!r) return err("%s is not installed.\n", id);
    if (r->nx) { u32 n = 1; char *s; for (i = 0; i < r->nx; i++) n += strlen(r->x[i]) + 1; s = xalloc(n); for (i = n = 0; i < r->nx; i++) n += (u32)fmt(s + n, strlen(r->x[i]) + 2, "%s\n", r->x[i]); if (!run_script(s, "removal")) out("  Its removal commands reported a problem; carrying on.\n"); xfree(s); }
    if (!tx_begin(&t, id)) { rc_free(r); return err("  " APP " cannot write to its own drawer.\n"); }
    for (i = 0; i < r->nf; i++) {
        const char *p = r->f[i].path; RBack *b = 0; int k = fs_kind(p);
        step(T("\1Checking its files"), i, r->nf); if (broke()) { out("  Stopped.\n"); goto fail; }
        for (q = 0; q < r->nb; q++) if (r->b[q].kind == 'O' && !cicmp(r->b[q].path, p)) b = &r->b[q];
        if (k == 2) continue;
        if (k == 1 && !ends_ci(p, ".info") && (!sha256_file(p, had) || strcmp(had, r->f[i].sha))) { out("  Leaving %s: it has changed since it was installed.\n", p); left++; if (b) out("    The file it replaced is backup/%s in " APP "'s drawer.\n", b->name); continue; }
        if (b) { char s[PATHN]; if (!parents(&t, p) || !tmpfor(&t, p, tmp) || !copy_keep(home(s, "backup/%s", b->name), tmp)) { out("  The original %s could not be put back.\n", p); goto fail; } act(&t, 'P', p, t.tmp); rc_str(&g, &ng, b->name); }
        else if (k == 1) { u32 z = fresh(&t, p); act(&t, 'D', p, z); }
    }
    for (q = 0; q < r->nb; q++) if (r->b[q].kind == 'G') {   /* what its installer deleted */
        char s[PATHN]; const char *p = r->b[q].path; if (fs_kind(p) || fs_kind(home(s, "backup/%s", r->b[q].name)) != 1) continue;
        if (!parents(&t, p) || !tmpfor(&t, p, tmp) || !copy_keep(s, tmp)) { out("  The original %s could not be put back.\n", p); goto fail; }
        act(&t, 'P', p, t.tmp); rc_str(&g, &ng, r->b[q].name);
    }
    if (!r->ns && r->ny && fs_canon(STARTUP, had_p, PATHN) && fs_kind(had_p) == 1) { r->s = 0; rc_str(&r->s, &r->ns, had_p); }
    if (r->ns && fs_kind(r->s[0]) == 1) { u32 n; char *all = startup_with(id, 0, &n); int fine; if (all) n = strlen(inst_unblock(r, all)); fine = all && tmpfor(&t, r->s[0], tmp) && fs_save(tmp, all, n); xfree(all); if (!fine) { out("  S:User-Startup could not be prepared.\n"); goto fail; } act(&t, 'P', r->s[0], t.tmp); }
    db_name(id, dn); fmt(rec, sizeof rec, "Z %s", dn);
    ok = tx_commit(&t, rec, r->m, r->nm, g, ng);
    if (ok) inst_drop(id);
    if (ok) out("%s is removed%s.\n", id, T(left ? ", apart from the files listed above" : ""));
    else out("%s was not removed; everything is as it was.\n", id);
    goto end;
fail:
    tx_fail(&t); out("%s was not removed; everything is as it was.\n", id);
end:
    for (i = 0; i < ng; i++) xfree(g[i]);
    xfree(g); rc_free(r);
    return ok;
}

/* Things people usually installed by hand long before they had a package manager. */
const char *on_system(const char *id, char *o, u32 n)
{
    static const struct { const char *id, *file; } S[] = {
        {"mui38","LIBS:muimaster.library"},{"amissl","LIBS:amisslmaster.library"},{"xadmaster","LIBS:xadmaster.library"},{"ahi","DEVS:ahi.device"},
        {"mpega","LIBS:mpega.library"},{"reqtools","LIBS:reqtools.library"},{"codesetslib","LIBS:codesets.library"},{"asyncio","LIBS:asyncio.library"},
        {"guigfxlib","LIBS:guigfx.library"},{"renderlib","LIBS:render.library"},{"xfdmaster","LIBS:xfdmaster.library"},{"xvslibrary","LIBS:xvs.library"},
        {"guifrontlib","LIBS:guifront.library"},{"nlist.mcc","MUI:Libs/MUI/NList.mcc"},{"nlistmcc","MUI:Libs/MUI/NList.mcc"},{"betterstring.mcc","MUI:Libs/MUI/BetterString.mcc"},{"betterstringmcc","MUI:Libs/MUI/BetterString.mcc"},
        {"texteditor.mcc","MUI:Libs/MUI/TextEditor.mcc"},{"texteditormcc","MUI:Libs/MUI/TextEditor.mcc"},{"thebarmcc","MUI:Libs/MUI/TheBar.mcc"},{"gzip","C:gzip"},{"xdms","C:xdms"},{"whdload","C:WHDLoad"},{0,0}};
    int i;
    for (i = 0; S[i].id; i++) if (!strcmp(S[i].id, id)) {
        if (!fs_assign_ok(S[i].file) || fs_kind(S[i].file) != 1) return 0;
        file_ver(S[i].file, leaf(S[i].file), o, n);
        return S[i].file;
    }
    return 0;
}

/* Crate got here without itself, so it writes its own record: then it is listed, checked and updated like any package.
 * Done again whenever the program has been replaced by hand with another version. */
void adopt_self(void)
{
    static const char *const F[] = {"crate", "ReadMe", "Crate.languages", 0}; char p[PATHN], q[PATHN], fin[PATHN], sha[65], v[40]; Rcpt *r = rc_load(SELF); int i, ok;
    if (r && (strcmp(r->repo, SELFREPO) || !strcmp(r->version, VERSION))) { rc_free(r); return; }
    if (fs_kind(home(p, "crate")) != 1) { rc_free(r); return; }
    file_ver(p, "crate", v, sizeof v); if (!v[0]) scpy(v, sizeof v, VERSION);      /* this may be crate-previous running: the file is what counts */
    if (r && !strcmp(r->version, v)) { rc_free(r); return; }
    rc_free(r);
    r = rc_new(); scpy(r->id, 64, SELF); scpy(r->version, 48, v); scpy(r->repo, 32, SELFREPO); scpy(r->name, 80, APP); scpy(r->desc, 120, "This package manager");
    for (i = 0; F[i]; i++) if (fs_kind(home(p, "%s", F[i])) == 1 && fs_canon(p, fin, PATHN) && sha256_file(p, sha)) rc_file(r, fin, sha);
    ok = r->nf && rc_save(r, home(p, "db/self")); rc_free(r); home(q, "db/" SELF ".pkg");
    if (ok) { if (fs_kind(q)) fs_delete(q); fs_rename(p, q); } else if (fs_kind(p)) fs_delete(p);
}
