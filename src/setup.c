/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
/* setup.c - Crate is its own installer: put itself in place, make the Shell command work, fetch the lists, offer AmiSSL. */
#include "app.h"
static const char *leaf(const char *p) { const char *a = strrchr(p, '/'), *b = strrchr(p, ':'); return a && a > b ? a + 1 : b ? b + 1 : p; }
static int in_drawer(const char *d, char *o)               /* the drawer the user picked, plus "Crate" unless it is that already */
{
    u32 l = strlen(d); char c[PATHN];
    if (!l || l > 200 || !fs_assign_ok(d) || !fs_canon(d, c, PATHN)) return 0;
    if (!cicmp(leaf(c), APP)) return scpy(o, PATHN, c);
    l = strlen(c); return fmt(o, PATHN, "%s%s" APP, c, l && (c[l - 1] == ':' || c[l - 1] == '/') ? "" : "/") > 0;
}
static int count_cb(void *u, Rcpt *r) { if (strcmp(r->id, SELF)) ++*(int *)u; return 1; }
static int looks_after(void) { int n = 0; rc_each(count_cb, &n); return n; }
static int any_cb(void *u, const char *n, int k) { if (k == 1 && ends_ci(n, ".idx")) *(int *)u = 1; return 1; }
static void bare(char *d, const char *s) { u32 l; if (!fs_canon(s, d, PATHN)) scpy(d, PATHN, s); l = strlen(d); if (l && d[l - 1] == '/') d[l - 1] = 0; }
/* A Crate that was only unpacked, while another one is installed: that one's drawer in at, and where this one is in from */
static int visiting(char *from, char *at)
{
    char p[PATHN]; if (!program_home(p, PATHN, 1)) return 0;
    { u32 l = strlen(p); if (l && p[l - 1] == '/') p[l - 1] = 0; } bare(from, p); home(p, "%s", ""); { u32 l = strlen(p); if (l && p[l - 1] == '/') p[l - 1] = 0; } bare(at, p);
    return cicmp(from, at) && fs_kind(home(p, "crate")) == 1;
}
int first_run(void)                                       /* never used, and never asked; or a newer one that is not in place yet */
{
    char p[PATHN], q[PATHN], v[40]; int n = 0;
    v[0] = 0; if (visiting(p, q)) file_ver(home(p, "crate"), "crate", v, sizeof v);
    if (v[0] && ver_cmp(VERSION, v) > 0) return 1;
    if (fs_kind(home(p, "setup")) || looks_after()) return 0;
    fs_list(home(p, "repos"), any_cb, &n);
    return !n;
}
static int mkdirs(const char *d)
{
    char c[PATHN], *s; scpy(c, PATHN, d); s = strchr(c, ':'); s = s ? s + 1 : c;
    for (;; s++) { char k; while (*s && *s != '/') s++; k = *s; *s = 0; if (c[strlen(c) - 1] != ':' && fs_kind(c) != 2 && !fs_mkdir(c)) return 0; if (!k) return 1; *s = k; }
}
static int same(const char *a, const char *b)              /* byte for byte: far quicker than two checksums */
{
    File *f = f_open(a, 'r'), *g = f_open(b, 'r'); char *x = xalloc(8192), *y = xalloc(8192); i32 n = -1, m = -2;
    if (f && g) do { n = f_read(f, x, 8192); m = f_read(g, y, 8192); } while (n > 0 && n == m && !memcmp(x, y, (u32)n));
    if (f) f_close(f);
    if (g) f_close(g);
    xfree(x); xfree(y); return n == 0 && m == 0;
}
static const char *sep(const char *d) { u32 l = strlen(d); return l && d[l - 1] == ':' ? "" : "/"; }
static int copy_here(const char *from, const char *to)     /* the new program is whole and in place before the old one goes */
{
    static const char *const F[] = {"ReadMe", "LICENSE", "Crate.languages", "crate.info", "repos.txt", "dark", "language", 0}; char a[PATHN], b[PATHN], c[PATHN], d[PATHN]; int i;
    if (!mkdirs(to)) return err("The drawer %s could not be made.\n", to);
    fmt(a, PATHN, "%s/crate", from); if (from[strlen(from) - 1] == ':') fmt(a, PATHN, "%scrate", from);
    fmt(b, PATHN, "%s%scrate-new", to, sep(to)); fmt(c, PATHN, "%s%scrate", to, sep(to)); fmt(d, PATHN, "%s%scrate-previous", to, sep(to));
    if (!copy_file(a, b) || !same(a, b)) { if (fs_kind(b)) fs_delete(b); return err(APP " could not be copied to %s. Is the disk full or write-protected?\n", to); }
    if (fs_kind(c) == 1) { if (fs_kind(d)) fs_delete(d); if (!fs_rename(c, d)) { fs_delete(b); return err("The " APP " that is there could not be replaced. Is it running?\n"); } }
    if (!fs_rename(b, c)) { fs_rename(d, c); return err(APP " could not be put in place.\n"); }
    for (i = 0; F[i]; i++) {
        fmt(a, PATHN, from[strlen(from) - 1] == ':' ? "%s%s" : "%s/%s", from, F[i]); fmt(b, PATHN, "%s%s%s", to, sep(to), F[i]);
        if (fs_kind(a) != 1 || (i > 2 && fs_kind(b))) continue;      /* what is the user's there stays: the icon's place, their sources */
        fmt(c, PATHN, "%s%scopying", to, sep(to)); if (fs_kind(c)) fs_delete(c);
        if (copy_file(a, c)) { if (fs_kind(b)) fs_delete(b); fs_rename(c, b); }      /* never half of one under its real name */
    }
    drawer_icon(to);
    return 1;
}
int c_setup(const char *to)
{
    char from[PATHN], dest[PATHN], p[PATHN], v[40], *t; int net = net_there(), ssl, fixed = looks_after() > 0, stay, had, a, line, big, other = visiting(from, dest); u32 l, fr;
    if (!other) { home(p, "%s", ""); l = strlen(p); if (l && p[l - 1] == '/') p[l - 1] = 0; bare(from, p); }
    if (other) { fixed = 1; if (to[0] && (!in_drawer(to, p) || cicmp(p, dest))) { out("This " APP " already looks after packages, so it stays in %s.\n", dest); return 5; } }
    else if (fixed) { if (to[0]) { out("This " APP " already looks after packages, so it stays in %s.\n", from); return 5; } scpy(dest, PATHN, from); }
    else if (to[0]) { if (!in_drawer(to, dest)) { out("%s is not a drawer that can be used.\n", to); return 5; } }
    else if (fs_assign_ok("CRATE:") && fs_kind("CRATE:crate") == 1 && fs_canon("CRATE:", p, PATHN)) { l = strlen(p); if (l && p[l - 1] == '/') p[l - 1] = 0; scpy(dest, PATHN, p); }
    else in_drawer("SYS:", dest);
again:
    fmt(p, PATHN, "%s%scrate", dest, sep(dest)); stay = !cicmp(dest, from); had = !stay && fs_kind(p) == 1; v[0] = 0; if (had) file_ver(p, "crate", v, sizeof v);
    if (had && v[0] && ver_cmp(v, VERSION) > 0) { out("%s already has " APP " %s, which is newer than this one. Start that instead.\n", dest, v); return 5; }
    t = fs_kind("S:User-Startup") == 1 ? fs_load("S:User-Startup", 0, 1u << 20) : 0;
    line = t && has_ci(t, "assign crate:") && !strstr(t, ";BEGIN " APP " setup\n"); xfree(t);      /* put there by hand: theirs */
    ssl = on_system("amissl", v + 0, sizeof v) != 0; fmt(p, PATHN, "%s", dest); { char *c = strchr(p, ':'); if (c) c[1] = 0; } fr = fs_free_kb(p);
    big = sys_cpu() >= 2 && fr > 20000;
    out("This sets up everything " APP " needs:\n \n");
    out(stay ? "  " APP " stays in %s\n" : had ? "  " APP " goes into %s, replacing the one there\n" : "  " APP " goes into %s\n", dest);
    out(line ? "  The Shell command is already set up in S:User-Startup\n" : "  The " CMD " command will work in every Shell (two lines in S:User-Startup)\n");
    if (net) out(big ? "  The package lists and Aminet's are fetched (about 3 MB)\n" : "  The package lists are fetched (about 1 MB)\n"); else out("  No network is running, so the package lists have to wait\n");
    out(ssl ? "  AmiSSL is here already, so secure sites will work\n" : net && sys_cpu() >= 2 ? "  AmiSSL, for packages on secure sites, is offered at the end\n" : "  Packages on secure sites need AmiSSL, which you can add later\n");
    if (!strcmp(lang_name(), "english") && fs_kind(home(p, "Crate.languages")) == 1) out(g_ui ? "  Deutsch, Français, Italiano, Español and others: in the Language menu, when this is done\n" : "  Deutsch, Français, Italiano, Español and others: " CMD " language <name>\n");
    if (!stay && fr < 1000) { out(" \nThere is not enough room there (%u KB free).\n", fr); return 5; }
    if (o_dry) { out(" \nOnly showing; nothing was changed.\n"); return 0; }
    if (!o_yes) {
        g_movable = !fixed; a = ask("Go ahead?"); g_movable = 0;
        if (a == 2) { char d[PATHN]; int got = ui_drawer(T("Where should " APP " go?"), "SYS:", d); if (got >= 0) ui_clear(); if (got > 0) in_drawer(d, dest); goto again; }
        if (!a) { fs_save(home(p, "setup"), "no\n", 3); out("Nothing was changed. You can do this any time: Set up, in the " APP " menu.\n"); return 5; }
    }
    if (!stay) {
        if (!copy_here(from, dest)) { out("Nothing else was changed.\n"); return 10; }
        am_close(); home_to(dest); if (!home_dirs()) return 10;
        if (!do_recover()) return 20;
        repos_load(); settings();
    }
    adopt_self(); out(APP " is in %s.\n", dest);
    if (!line) {
        char s[PATHN + 60]; fmt(s, sizeof s, "Assign CRATE: \"%s\"\nPath CRATE: ADD\n", dest);
        if (startup_set("setup", s)) out("The " CMD " command will be there in every Shell after a restart.\n"); else out("S:User-Startup could not be changed, so the " CMD " command is not set up.\n");
    }
    fmt(p, PATHN, "Assign >NIL: CRATE: \"%s\"", dest); run_command(p);
    fs_save(home(p, "setup"), "yes\n", 4);
    a = 0;
    if (net) { if (c_update()) a = 10; if (!broke() && big && !am_open() && !am_update(1)) a = 10; am_release(); }
    if (!stay) out(" \nThe drawer you unpacked (%s) is no longer needed. You can delete it.\n", from);
    out(a ? "\n" APP " is set up, but not every list could be fetched. Refresh list tries again.\n" : net ? "\n" APP " is set up.\n" : "\n" APP " is set up. When your network runs, click Refresh list.\n");
    if (net && !ssl && sys_cpu() >= 2 && !broke()) {
        Pkg *k = find_pkg("amissl"); int can = k && !cannot_run(k); pkg_free(k);
        if (can) { char w0[8], *w[2]; scpy(w0, 8, "amissl"); w[0] = w0; w[1] = 0; out("\nOne more thing: AmiSSL lets " APP " reach packages on secure sites.\n"); c_install(w, 1); }
    }
    return a;
}
