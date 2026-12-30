/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
/* plan.c - turn a package's recipe and its archive listing into a list of files to put on disk.
 * Nothing is written here. */
#include "app.h"
char g_programs[PATHN] = "SYS:Programs";
static void drop(Item *i) { xfree(i->dest); i->dest = 0; }
void plan_free(Plan *p) { u32 i; for (i = 0; i < p->n; i++) xfree(p->it[i].dest); xfree(p->it); xfree(p->pre); xfree(p->post); xfree(p->rem); memset(p, 0, sizeof *p); }
static int fail(Plan *p, const char *f, const char *a) { fmt(p->why, sizeof p->why, tr(f), tr(a)); return 0; }
static Item *push(Plan *p, int kind, u32 ent, const char *dir, const char *leaf)
{
    Item *i; u32 a = strlen(dir), b = strlen(leaf); char *d = xalloc(a + b + 2);
    fmt(d, a + b + 2, "%s%s%s", dir, a && dir[a - 1] != ':' && dir[a - 1] != '/' ? "/" : "", leaf);
    if (p->n == p->cap) { p->cap = p->cap ? p->cap * 2 : 64; p->it = xrealloc(p->it, p->cap * sizeof *p->it); }
    i = &p->it[p->n++]; memset(i, 0, sizeof *i); i->kind = kind; i->ent = ent; i->dest = d;
    return i;
}
static const char *base(const char *s) { const char *b = strrchr(s, '/'); return b ? b + 1 : s; }
static u32 depth(const char *s) { u32 n = 1; for (; *s; s++) if (*s == '/') n++; return n; }
static int host_junk(const char *b) { return !strcmp(b, ".DS_Store") || !cincmp(b, "_UAEFSDB.___", 12) || !cincmp(b, "__uae___", 8) || !strncmp(b, "._", 2) || !cincmp(b, ".keep", 5); }
static int installer(const char *b) { return !cicmp(b, "Install") || glob("Install.info", b) || glob("Install *", b) || glob("*.installer", b) || glob("*.installer.info", b); }

/* A recipe destination: relative to the boot disk, or "ASSIGN:something" with schema 2 */
static int dest_ok(Plan *p, char *d, u32 n, u32 schema)
{
    char *c, t[256]; u32 l;
    for (c = d; *c; c++) if (*c == '\\') *c = '/';
    l = strlen(d);
    if (l && d[l - 1] == '/') d[--l] = 0;
    if ((c = strchr(d, ':'))) {
        if (schema < 2) return fail(p, "its recipe wants to write to %s, which that recipe version does not allow", d);
        if (c == d || strchr(c + 1, ':') || (c[1] && !path_safe(c + 1))) return fail(p, "its recipe has an unsafe destination (%s)", d);
        if (!fs_assign_ok(d)) return fail(p, "it installs into %s, which does not exist on this Amiga", d);
        return 1;
    }
    if (l && !path_safe(d)) return fail(p, "its recipe has an unsafe destination (%s)", d);
    scpy(t, sizeof t, d);
    if (fmt(d, n, "SYS:%s", t) < 0) return fail(p, "its recipe has a path that is too long (%s)", t);
    return 1;
}
typedef struct { char op[24], src[256], dest[256], ren[108], scope[64], ov[256], ov20[256], ov40[256], target[64], marker[64], *lines; int rec; } Op;
static void op_read(J *j, Op *o)
{
    char k[24];
    memset(o, 0, sizeof *o);
    if (j_obj(j)) while (j_key(j, k, sizeof k)) {
        if (!strcmp(k, "op")) j_str(j, o->op, sizeof o->op); else if (!strcmp(k, "src")) j_str(j, o->src, sizeof o->src);
        else if (!strcmp(k, "dest")) j_str(j, o->dest, 250); else if (!strcmp(k, "rename")) j_str(j, o->ren, sizeof o->ren);
        else if (!strcmp(k, "scope")) j_str(j, o->scope, sizeof o->scope); else if (!strcmp(k, "overlay")) j_str(j, o->ov, sizeof o->ov);
        else if (!strcmp(k, "cpu020")) j_str(j, o->ov20, sizeof o->ov20); else if (!strcmp(k, "cpu040")) j_str(j, o->ov40, sizeof o->ov40);
        else if (!strcmp(k, "target")) j_str(j, o->target, sizeof o->target); else if (!strcmp(k, "marker")) j_str(j, o->marker, sizeof o->marker);
        else if (!strcmp(k, "recursive")) o->rec = j_bool(j);
        else if (!strcmp(k, "lines") && j_arr(j)) {
            char b[700]; u32 n = 0; o->lines = xalloc(8192);
            while (j_next(j)) { int m; j_str(j, b, sizeof b); m = fmt(o->lines + n, 8192 - n, "%s\n", b); if (m < 0 || j->bad) { j->bad = 1; break; } n += (u32)m; }
        } else if (strcmp(k, "lines")) j_skip(j);
    }
}
static void script_op(Plan *p, Op *o)
{
    char **t = !strcmp(o->op, "preScript") ? &p->pre : !strcmp(o->op, "postScript") ? &p->post : !strcmp(o->op, "removeScript") ? &p->rem : 0;
    if (!o->lines) return;
    if (t && !*t) *t = o->lines;
    else if (t) { char *n = xalloc(strlen(*t) + strlen(o->lines) + 1); fmt(n, strlen(*t) + strlen(o->lines) + 1, "%s%s", *t, o->lines); xfree(*t); xfree(o->lines); *t = n; }
    else xfree(o->lines);
    o->lines = 0;
}
static int ops(const Pkg *k, J *j, u32 *schema)       /* leaves j inside the ops array */
{
    char key[24]; J t; int found = 0;
    *schema = 1; j_init(j, k->json + k->rec, k->reclen); t = *j;
    if (j_obj(j)) while (j_key(j, key, sizeof key)) { if (!strcmp(key, "recipeSchema")) j_num(j, schema); else { if (!strcmp(key, "ops")) { t = *j; found = 1; } j_skip(j); } }
    *j = t;
    return found && j_arr(j);
}
void plan_scripts(const Pkg *k, Plan *p)
{
    J j; u32 s; Op *o;
    memset(p, 0, sizeof *p);
    if (!k->hasrec || !ops(k, &j, &s)) return;
    o = xalloc(sizeof *o);
    while (j_next(&j)) { op_read(&j, o); script_op(p, o); if (!strcmp(o->op, "scriptInject")) scpy(p->note, sizeof p->note, "S:User-Startup"); if (j.bad) break; }
    xfree(o);
}
int plan_where(const Pkg *k)
{
    J j; u32 s; Op *o; int w = W_SYSTEM, fixed = 0;
    if (k->aminet) return W_FREE;
    if (!strcmp(k->id, SELF) && !strcmp(src_name(k), SELFREPO)) return W_SELF;
    if (!k->hasrec) return W_FREE;
    if (!ops(k, &j, &s)) return W_SYSTEM;
    o = xalloc(sizeof *o);
    while (j_next(&j)) {
        op_read(&j, o); if (j.bad) break;
        if (!cincmp(o->dest, "Programs", 8) && (o->dest[8] == '/' || o->dest[8] == '\\' || !o->dest[8]) && cincmp(o->dest + 9, "MUI/Libs", 8)) w = W_FREE;      /* a class for MUI is no use anywhere else */
        if (!strcmp(o->op, "scriptInject") || !strcmp(o->op, "preScript") || !strcmp(o->op, "postScript") || !strcmp(o->op, "removeScript")) fixed = 1;      /* commands that may well say SYS:Programs */
    }
    xfree(o);
    return w == W_FREE && fixed ? W_FIXED : w;
}
/* MUI 3.8's recipe names a startup block that lives in Amiga Imager, not in the archive. These are the standard lines. */
static const char AMISSL[] = "If Exists SYS:Programs/AmiSSL\n  Assign >NIL: AmiSSL: SYS:Programs/AmiSSL\nEndIf\n";      /* where it keeps its certificates */
static const char MUI38[] = "Assign >NIL: MUI: SYS:Programs/MUI\nAssign >NIL: LIBS: MUI:Libs ADD\nIf Exists MUI:Locale\n  Assign >NIL: LOCALE: MUI:Locale ADD\nEndIf\n";

int mui_elsewhere(const char *id)                         /* MUI is here, and not in the drawer packages expect it in */
{
    char a[PATHN], b[PATHN]; if (!strcmp(id, "mui38") || !fs_assign_ok("MUI:") || !fs_canon("MUI:", a, PATHN) || fs_kind(a) != 2) return 0;
    return !fs_canon("SYS:Programs/MUI", b, PATHN) || cicmp(a, b);
}
static int recipe(const Pkg *k, const Lha *a, Plan *p)
{
    J j; u32 schema, i, l; Op *o = xalloc(sizeof *o); int ok = 0, merge = 0; char setx[8][64]; int nx = 0;
    if (!ops(k, &j, &schema)) { fail(p, "its recipe is %s", "damaged"); goto end; }
    if (schema > 2) { fail(p, "its recipe is %s", "in a newer format than " APP " knows"); goto end; }
    while (j_next(&j)) {
        char *c; u32 before = p->n;
        op_read(&j, o);
        if (j.bad) break;
        for (c = o->src; *c; c++) if (*c == '\\') *c = '/';
        if (!strcmp(o->op, "copyGlob") || !strcmp(o->op, "placeFile")) {
            int wild = strchr(o->src, '*') || strchr(o->src, '?'); u32 dp = depth(o->src);
            if (!dest_ok(p, o->dest, 256, schema)) goto end;
            if (o->ren[0] && !path_safe(base(o->ren))) { fail(p, "its recipe has an unsafe name (%s)", o->ren); goto end; }
            for (i = 0; i < a->n; i++) {
                const LhaEnt *e = &a->e[i];
                if (e->dir || host_junk(base(e->name))) continue;
                if (!wild) { if (!cicmp(e->name, o->src)) push(p, IT_COPY, i, o->dest, o->ren[0] ? base(o->ren) : base(e->name)); continue; }
                if (depth(e->name) == dp) { if (glob(o->src, e->name) && !installer(base(e->name))) push(p, IT_COPY, i, o->dest, base(e->name)); }
                else if (o->rec && depth(e->name) > dp) {      /* a drawer matched: bring everything in it, keeping its layout */
                    char top[512]; const char *q = e->name; u32 m = dp, w = 0;
                    while (*q) { if (*q == '/' && !--m) break; if (w < 511) top[w++] = *q; q++; }
                    top[w] = 0;
                    if (glob(o->src, top)) push(p, IT_COPY, i, o->dest, e->name + (base(top) - top));
                }
            }
            if (p->n == before && !wild && !strcmp(o->op, "placeFile")) { fail(p, "the archive does not contain %s", o->src); goto end; }
        } else if (!strcmp(o->op, "copyTree")) {
            int under = 0;
            if (!dest_ok(p, o->dest, 256, schema)) goto end;
            l = strlen(o->src);
            for (i = 0; l && i < a->n; i++) if (!cincmp(a->e[i].name, o->src, l) && a->e[i].name[l] == '/') under = 1;
            for (i = 0; i < a->n; i++) {
                const LhaEnt *e = &a->e[i];
                if (e->dir || host_junk(base(e->name)) || glob("*.info.txt", e->name)) continue;
                if (under && (cincmp(e->name, o->src, l) || e->name[l] != '/')) continue;
                push(p, IT_COPY, i, o->dest, e->name + (under ? l + 1 : 0));
            }
        } else if (!strcmp(o->op, "cpuPlaceFile")) {
            const char *w = sys_cpu() >= 40 ? o->ov40 : sys_cpu() >= 20 ? o->ov20 : "";
            if (!dest_ok(p, o->dest, 256, schema)) goto end;
            if (o->ren[0] && !path_safe(base(o->ren))) { fail(p, "its recipe has an unsafe name (%s)", o->ren); goto end; }
            for (i = 0; *w && i < a->n; i++) if (!cicmp(a->e[i].name, w)) push(p, IT_COPY, i, o->dest, o->ren[0] ? base(o->ren) : base(w));
            if (*w && p->n == before) { fail(p, "the archive does not contain %s", w); goto end; }
        } else if (!strcmp(o->op, "drawerIcon")) {
            u32 e = 0xffffffffu;
            for (i = 0; i < a->n; i++) if (o->src[0] && !cicmp(a->e[i].name, o->src)) e = i;
            if (!dest_ok(p, o->dest, 256, schema)) goto end;
            push(p, IT_ICON, e, o->dest, ""); p->it[p->n - 1].dest[strlen(o->dest)] = 0;
        } else if (!strcmp(o->op, "scriptInject")) {
            Item *it; u32 e = 0xffffffffu;
            if (cicmp(o->target, "S:User-Startup")) { fail(p, "it wants to change %s, and only S:User-Startup may be changed", o->target); goto end; }
            for (i = 0; i < a->n; i++) if (!cicmp(a->e[i].name, o->ov)) e = i;
            if (e == 0xffffffffu && !strcmp(o->marker, "MUI38") && !strcmp(k->id, "mui38")) { it = push(p, IT_STARTUP, e, "S:User-Startup", ""); it->dest[14] = 0; it->text = MUI38; }
            else if (e == 0xffffffffu && !strcmp(o->marker, "AmiSSL") && !strcmp(k->id, "amissl")) { it = push(p, IT_STARTUP, e, "S:User-Startup", ""); it->dest[14] = 0; it->text = AMISSL; }
            else if (e == 0xffffffffu) scpy(p->note, sizeof p->note, T("Its catalogue entry mentions startup commands that are not in the archive.\n  It may need a line added to S:User-Startup by hand; check its documentation."));
            else { it = push(p, IT_STARTUP, e, "S:User-Startup", ""); it->dest[14] = 0; }
        } else if (!strcmp(o->op, "mergeNested")) merge = 1;
        else if (!strcmp(o->op, "setExec")) { if (nx < 8 && !cicmp(o->scope, "C")) scpy(setx[nx++], 64, o->scope); }
        else if (!strcmp(o->op, "stripJunk")) ;
        else if (!strcmp(o->op, "preScript") || !strcmp(o->op, "postScript") || !strcmp(o->op, "removeScript")) script_op(p, o);
        else { fail(p, "its recipe uses a step " APP " does not know (%s)", o->op); goto end; }
    }
    if (j.bad) { fail(p, "its recipe is %s", "damaged"); goto end; }
    for (i = 0; i < p->n; i++) {
        char *d = p->it[i].dest;
        if (nx && !cincmp(d, "SYS:C/", 6) && !strchr(d + 6, '/')) p->it[i].script = 1;
        if (merge && !cincmp(d, "SYS:Programs/", 13)) {  /* Programs/Foo/Foo/x -> Programs/Foo/x */
            char *s = strchr(d + 13, '/'); l = s ? (u32)(s - d) - 13 : 0;
            if (l && !cincmp(s + 1, d + 13, l) && s[1 + l] == '/') memmove(s, s + 1 + l, strlen(s + 1 + l) + 1);
        }
    }
    if (mui_elsewhere(k->id)) for (i = 0; i < p->n; i++) {      /* classes for MUI go to the MUI there is, wherever that lives */
        char *d = p->it[i].dest, *n; if (cincmp(d, "SYS:Programs/MUI/", 17)) continue;
        l = strlen(d); n = xalloc(l); fmt(n, l, "MUI:%s", d + 17); xfree(d); p->it[i].dest = n;
    }
    if (k->into[0] && plan_where(k) == W_FREE) for (i = 0; i < p->n; i++) {      /* SYS:Programs/Foo -> <the drawer chosen>/Foo */
        char *d = p->it[i].dest, *n;
        if (cincmp(d, "SYS:Programs/", 13)) continue;
        l = strlen(k->into) + strlen(d) + 2; n = xalloc(l); fmt(n, l, "%s%s%s", k->into, k->into[strlen(k->into) - 1] == ':' ? "" : "/", d + 13);
        xfree(d); p->it[i].dest = n;
    }
    ok = 1;
end:
    xfree(o->lines); xfree(o);
    return ok;
}
/* ---- archives from Aminet come with no instructions ---- */
static int foreign(const char *p)                         /* a path meant for some other system */
{
    static const char *const W[] = {"morphos", "os4", "aros", "warpos", "wos/", "ppc", "powerup", "amigaos4", "win32", "linux", 0}; int i;
    for (i = 0; W[i]; i++) if (has_ci(p, W[i])) return 1;
    return 0;
}
static int cpu_in(const char *p)                          /* "libs/060/x", "x_68040/..." -> 60, 40; -1 = does not say */
{
    int best = -1; const char *q;
    for (q = p; *q; q++) if (q[0] == '0' && q[1] >= '0' && q[1] <= '6' && q[2] == '0' && !is_digit(q[3]) && (q == p || !is_digit(q[-1]) || (q - p > 1 && q[-1] == '8' && q[-2] == '6'))) best = (q[1] - '0') * 10;
    return best;
}
/* The one file in the archive that is this library for this Amiga, or -1 when that is not beyond doubt */
static i32 the_one(const Lha *a, const char *leaf)
{
    u32 i; i32 pick = -1; int bc = -2, tie = 0;
    for (i = 0; i < a->n; i++) {
        int c;
        if (a->e[i].dir || cicmp(base(a->e[i].name), leaf) || foreign(a->e[i].name)) continue;
        c = cpu_in(a->e[i].name);
        if (c > sys_cpu()) continue;
        if (c > bc) { bc = c; pick = (i32)i; tie = 0; } else if (c == bc) tie = 1;
    }
    return tie ? -1 : pick;
}
static const char *libhome(const char *b) { return !cincmp(b, "amissl_v", 8) ? "LIBS:AmiSSL" : "LIBS:"; }      /* AmiSSL looks for its big library there, nowhere else */
static int aminet(const Pkg *k, const Lha *a, Plan *p)
{
    static const char *const SYS[] = {"C", "Libs", "Devs", "L", "S", "Fonts", "Prefs", "Tools", "Classes", "Locale", "Catalogs", "Utilities", "System", "WBStartup", "src", "source", "sources", "doc", "docs", "help", "bin", 0};
    char root[PATHN], t[PATHN]; const char *to = k->into[0] ? k->into : k->data ? g_downloads : g_programs, *top = 0; u32 tl = 0, i, files = 0; int single = 1, inst = -1;
    for (i = 0; i < a->n; i++) { const char *n = a->e[i].name, *s = strchr(n, '/'); if (!a->e[i].dir && !host_junk(base(n))) files++; if (!top && (s || a->e[i].dir)) { top = n; tl = s ? (u32)(s - n) : strlen(n); } }
    if (!top) single = 0;
    for (i = 0; top && SYS[i]; i++) if (strlen(SYS[i]) == tl && !cincmp(SYS[i], top, tl)) single = 0;
    for (i = 0; i < a->n && single; i++) { const char *e = a->e[i].name; if (cincmp(e, top, tl) || !(e[tl] == '/' || !e[tl] || (e[tl] == '.' && !strchr(e, '/') && !a->e[i].dir))) if (!host_junk(base(e))) single = 0; }
    if (single || (k->data && files == 1)) { if (!scpy(root, sizeof root, to)) return fail(p, "%s has too long a name", to); }
    else if (fmt(root, sizeof root, "%s%s%s", to, to[strlen(to) - 1] == ':' ? "" : "/", k->name) < 0) return fail(p, "%s has too long a name", to);
    for (i = 0; i < a->n; i++) if (!a->e[i].dir && !host_junk(base(a->e[i].name))) push(p, IT_COPY, i, root, a->e[i].name);
    if (single) fmt(t, sizeof t, "%s%s", to, to[strlen(to) - 1] == ':' ? "" : "/"); else scpy(t, sizeof t, root);
    if (single && strlen(t) + tl < sizeof t) { u32 l = strlen(t); memcpy(t + l, top, tl); t[l + tl] = 0; }
    fmt(p->where, sizeof p->where, "%s", k->data && files == 1 ? to : t);
    if (k->data) return 1;
    for (i = 0; i < a->n; i++) {
        const char *n = a->e[i].name, *b = base(n); int lib = ends_ci(b, ".library"), mcc = ends_ci(b, ".mcc") || ends_ci(b, ".mcp"); char d[PATHN];
        if (a->e[i].dir) continue;
        if (inst < 0 && installer(b) && !ends_ci(b, ".info") && strlen(b) < 60) inst = (int)i;
        if ((!lib && !mcc) || the_one(a, b) != (i32)i) continue;
        if (mcc && (cincmp(k->apath, "dev/mui/", 8) || !fs_assign_ok("MUI:"))) continue;
        if (mcc ? fmt(d, sizeof d, "MUI:Libs/MUI/%s", b) < 0 : fmt(d, sizeof d, "%s%s%s", libhome(b), libhome(b)[5] ? "/" : "", b) < 0) continue;
        /* A library package may bring a newer version; anything else only fills in what is missing. Older never replaces newer. */
        if (cincmp(k->apath, "util/libs/", 10) && !mcc && fs_kind(d)) continue;
        push(p, IT_COPY, i, mcc ? "MUI:Libs/MUI" : libhome(b), b); if (p->nlib++ < 1) scpy(p->lib, sizeof p->lib, b);
    }
    if (inst >= 0) fmt(p->note, sizeof p->note, T("It has its own installer, \"%s\", which was not run. If something is missing,\n  install it again and let " APP " run that: " CMD " install <package> FORCE INSTALLER"), base(a->e[inst].name));
    return 1;
}
static int generic(const Pkg *k, const Lha *a, Plan *p)   /* no recipe: one drawer in the programs drawer */
{
    char root[PATHN]; const char *top = 0, *to = k->into[0] ? k->into : g_programs; u32 tl = 0, i, n; int single = 1;
    for (i = 0; i < a->n && !top; i++) { const char *s = strchr(a->e[i].name, '/'); if (s || a->e[i].dir) { top = a->e[i].name; tl = s ? (u32)(s - top) : strlen(top); } }
    for (i = 0; i < a->n && top; i++) {
        const char *e = a->e[i].name;
        if (!cincmp(e, top, tl) && (e[tl] == '/' || !e[tl] || (e[tl] == '.' && !strchr(e, '/') && !a->e[i].dir))) continue;
        if (!host_junk(base(e))) single = 0;
    }
    if (fmt(root, sizeof root, top && single ? "%s" : "%s%s%s", to, to[strlen(to) - 1] == ':' ? "" : "/", k->id) < 0) return fail(p, "%s has too long a name", to);
    for (i = 0; i < a->n; i++) if (!a->e[i].dir && !host_junk(base(a->e[i].name))) push(p, IT_COPY, i, root, a->e[i].name);
    for (i = 0, n = p->n; i < n; i++) {                   /* a bundled Libs/foo.library the system lacks also goes to LIBS: */
        const char *e = a->e[p->it[i].ent].name, *b = base(e); char t[PATHN];
        if (!ends_ci(b, ".library") || b - e < 5 || cincmp(b - 5, "Libs/", 5) || (b - e > 5 && b[-6] != '/')) continue;
        if (fmt(t, sizeof t, "LIBS:%s", b) > 0 && !fs_kind(t)) push(p, IT_COPY, p->it[i].ent, "LIBS:", b);
    }
    return 1;
}
static int self(const Lha *a, Plan *p)                     /* Crate's own update: into the drawer it runs from, whatever that is called */
{
    char h[PATHN]; u32 i, l; home(h, "%s", ""); l = strlen(h); if (l && h[l - 1] == '/') h[l - 1] = 0;
    for (i = 0; i < a->n; i++) {
        const char *n = strchr(a->e[i].name, '/'); char q[PATHN];
        if (a->e[i].dir || !n || strchr(++n, '/')) continue;
        if (ends_ci(n, ".info") && fs_kind(home(q, "%s", n))) continue;      /* the icon stays where, and how, the user has it */
        push(p, IT_COPY, i, h, n);
    }
    return 1;
}
/* ---- a program that is somewhere of the user's own choosing ----
 * The plan so far says <programs>/<Drawer>/<rest>. For a program that was found by hand, one of those has to be the very
 * file that was found, or this is another program with the same name. What is above it on the user's disk is then its
 * drawer, and everything goes there instead. A program lying loose among others (in C:, in Utilities) gets no more than
 * its own file and the companions it already has. */
static const char *leafof(const char *p) { const char *a = strrchr(p, '/'), *b = strrchr(p, ':'); return a && a > b ? a + 1 : b ? b + 1 : p; }
static void join(char *o, u32 n, const char *d, const char *r) { u32 l = strlen(d); if (fmt(o, n, "%s%s%s", d, l && d[l - 1] != ':' ? "/" : "", r) < 0) o[0] = 0; }
static int companion(const char *p, const char *of)        /* Foo.info, Foo.guide next to Foo */
{
    const char *a = leafof(p), *b = leafof(of); u32 n = strlen(b);
    return (u32)(a - p) == (u32)(b - of) && !cincmp(p, of, (u32)(a - p)) && !cincmp(a, b, n) && (!a[n] || a[n] == '.');
}
static int shared(const char *d)                           /* a drawer of the system's, or a whole disk */
{
    static const char *const S[] = {"C", "Libs", "Devs", "L", "S", "Fonts", "Prefs", "Tools", "Classes", "Locale", "Utilities", "System", "WBStartup", "Commodities", "Storage", "Programs", "Expansion", "Rexxc", 0}; int i; const char *l = leafof(d);
    if (!*l) return 1;
    for (i = 0; S[i]; i++) if (!cicmp(S[i], l)) return 1;
    return 0;
}
static const char *under(const Pkg *k, const char *d) { u32 l = strlen(k->into); if (!l || cincmp(d, k->into, l)) return 0; return k->into[l - 1] == ':' ? d + l : d[l] == '/' ? d + l + 1 : 0; }
/* People rename things: LZX_68020 becomes C:LZX. The very same contents are as good as the name. */
static const char *inside(const char *n) { const char *s = strchr(n, '/'); return s ? s + 1 : n; }
static int only(Plan *p, i32 it, const char *to, const char *as)     /* just this one file, under the name it has here */
{
    u32 i; char d[PATHN], *c; if (!scpy(p->as, sizeof p->as, as)) return fail(p, "%s has too long a path", as);
    for (i = 0; i < p->n; i++) if ((i32)i != it) drop(&p->it[i]);
    p->it[0] = p->it[it]; if (it) p->it[it].dest = 0;
    p->n = 1; xfree(p->it[0].dest); p->it[0].dest = xstrdup(to); p->nlib = 0;
    scpy(d, PATHN, to); c = (char *)leafof(d); if (c > d && c[-1] == '/') c--; *c = 0;
    scpy(p->root, PATHN, d); scpy(p->loose, PATHN, to); scpy(p->where, sizeof p->where, d); return 1;
}
static int settle(const Pkg *k, const Lha *a, Plan *p)
{
    char comp[PATHN], q[PATHN]; const char *root = k->root, *loose = k->loose, *as = k->as; i32 same = -1, at = -1; Rcpt *old = 0; u32 i, l, best = 0; int w = plan_where(k), ok = 1;
    if (!k->over[0] && !root[0] && (old = rc_load(k->id))) { root = old->root; loose = old->loose; as = old->as; }
    if (!k->over[0] && !root[0]) { rc_free(old); return 1; }
    if (as[0]) {
        for (i = 0; i < p->n; i++) if (p->it[i].kind == IT_COPY && !cicmp(inside(a->e[p->it[i].ent].name), as)) { scpy(q, PATHN, loose); scpy(comp, PATHN, as); rc_free(old); return only(p, (i32)i, q, comp); }
        fail(p, "its archive no longer has %s, which is what yours was made from", as); rc_free(old); return 0;
    }
    comp[0] = 0;
    if (k->over[0] && w != W_FREE) {                       /* it can only be in one place */
        for (i = 0; i < p->n; i++) if (p->it[i].kind == IT_COPY && fs_canon(p->it[i].dest, q, PATHN) && !cicmp(q, k->over)) return 1;
        p->other = 1; return fail(p, "the package does not put a program at %s, so this is not the same thing", k->over);
    }
    if (k->over[0]) {
        u32 z = 0; u16 crc = 0; int c = crc_file(k->over, &z, &crc);
        for (i = 0; c && i < p->n; i++) if (p->it[i].kind == IT_COPY && !a->e[p->it[i].ent].zip && a->e[p->it[i].ent].size == z && a->e[p->it[i].ent].crc == crc) {
            const char *n = p->it[i].dest; u32 ol = strlen(k->over), nl = strlen(leafof(n)); if (same < 0) same = (i32)i;
            if (nl < ol && !cicmp(leafof(k->over), leafof(n))) { same = (i32)i; break; }      /* the one that has the name as well */
        }
        for (i = 0; i < p->n; i++) {
            const char *r = p->it[i].kind == IT_COPY ? under(k, p->it[i].dest) : 0, *s, *rest; u32 rl, ol = strlen(k->over); if (!r) continue;
            s = strchr(r, '/'); rest = s ? s + 1 : r; rl = strlen(rest);
            if (rl <= best || rl >= ol || cicmp(k->over + ol - rl, rest) || (k->over[ol - rl - 1] != '/' && k->over[ol - rl - 1] != ':')) continue;
            best = rl; at = (i32)i; memcpy(p->root, k->over, ol - rl); p->root[ol - rl - (k->over[ol - rl - 1] == '/')] = 0;
            l = s ? (u32)(s - r) : 0; memcpy(comp, r, l); comp[l] = 0;
        }
        if (same >= 0 && (at < 0 || a->e[p->it[at].ent].size != z || a->e[p->it[at].ent].crc != crc)) return only(p, same, k->over, inside(a->e[p->it[same].ent].name));
        if (!best) { p->other = 1; return fail(p, "its archive has no file called %s there, and none that is the same as yours. It may be another program", leafof(k->over)); }
        l = strlen(comp);
        if (!shared(p->root)) for (i = 0; i < p->n && !p->loose[0]; i++) {      /* anything else of it here? Then the drawer is its own */
            const char *r = p->it[i].kind == IT_COPY ? under(k, p->it[i].dest) : 0; if (!r || cincmp(r, comp, l) || (l && r[l] != '/')) continue;
            join(q, PATHN, p->root, r + (l ? l + 1 : 0)); if (!companion(q, k->over) && fs_kind(q) == 1) { best = 0; break; }
        }
        if (best) scpy(p->loose, PATHN, k->over);
    } else {
        scpy(p->root, PATHN, root); scpy(p->loose, PATHN, loose);
        for (i = 0; i < p->n && !comp[0]; i++) { const char *r = p->it[i].kind == IT_COPY ? under(k, p->it[i].dest) : 0, *s = r ? strchr(r, '/') : 0; if (s) { memcpy(comp, r, (u32)(s - r)); comp[s - r] = 0; } }
    }
    l = strlen(comp);
    for (i = 0; i < p->n; i++) {
        Item *it = &p->it[i]; const char *r = it->kind == IT_STARTUP ? 0 : under(k, it->dest); int mine = 1;
        if (!r) mine = 0;
        else if (l && !cincmp(r, comp, l) && r[l] == '/') join(q, PATHN, p->root, r + l + 1);
        else if (l && !cincmp(r, comp, l) && !cicmp(r + l, ".info")) { if (ends_ci(p->root, ":")) mine = -1; else if (fmt(q, PATHN, "%s.info", p->root) < 0) q[0] = 0; }
        else if (!l) join(q, PATHN, p->root, r);
        else mine = 0;
        if (p->loose[0]) { if (mine != 1 || it->kind != IT_COPY || !companion(q, p->loose) || (cicmp(q, p->loose) && fs_kind(q) != 1)) mine = -1; }
        if (mine < 0) { drop(it); continue; }
        if (!mine) continue;
        if (!q[0]) { ok = fail(p, "%s has too long a path", it->dest); break; }
        xfree(it->dest); it->dest = xstrdup(q);
    }
    for (i = l = 0; i < p->n; i++) if (p->it[i].dest) p->it[l++] = p->it[i];
    p->n = l; scpy(p->where, sizeof p->where, p->root); if (p->loose[0]) p->nlib = 0;
    rc_free(old);
    return ok;
}
int plan_make(const Pkg *k, const Lha *a, Plan *p)
{
    u32 i, j, w, *h;
    memset(p, 0, sizeof *p);
    if (!(!k->aminet && !strcmp(k->id, SELF) && !strcmp(src_name(k), SELFREPO) ? self(a, p) : k->aminet ? aminet(k, a, p) : k->hasrec ? recipe(k, a, p) : generic(k, a, p))) return 0;
    if (!settle(k, a, p)) return 0;
    h = xalloc((p->n + 1) * 4);                           /* same destination twice: the later one counts */
    for (i = 0; i < p->n; i++) { const char *c; for (h[i] = 5381, c = p->it[i].dest; *c; c++) h[i] = (h[i] << 5) + h[i] + (u32)lc(*c); }
    for (i = 0; i < p->n; i++)
        for (j = i + 1; j < p->n; j++) if (h[i] == h[j] && p->it[i].kind != IT_STARTUP && !cicmp(p->it[i].dest, p->it[j].dest)) { drop(&p->it[i]); break; }
    xfree(h);
    for (i = w = 0; i < p->n; i++) if (p->it[i].dest) p->it[w++] = p->it[i];
    p->n = w;
    if (!w) return fail(p, "nothing in the archive matches its %s", "recipe");
    return 1;
}
