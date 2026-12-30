/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
/* report.c - telling the people behind Crate: a problem report to e-mail, and a package they should have. */
#include "app.h"
#include "stubs.h"
u32 now_stamp(void); int lib_version(const char *);

/* ---- the last thing that went wrong ----
 * What a command said is kept while it runs; when it fails, that is written to last.txt for the report. */
#define KEEP 3000
static char *g_said; static u32 g_sn;
void said(const char *s) { u32 n = strlen(s); if (!g_said) return; if (n > KEEP) { s += n - KEEP; n = KEEP; } if (g_sn + n > KEEP) { u32 k = g_sn + n - KEEP; memmove(g_said, g_said + k, g_sn - k); g_sn -= k; } memcpy(g_said + g_sn, s, n); g_sn += n; }
void said_start(void) { g_said = xalloc(KEEP + 1); g_sn = 0; }
void said_end(const char *what, int rc)
{
    char p[PATHN], b[200], *s, *w, *l; File *f; if (!g_said) return;
    g_said[g_sn] = 0; s = g_said; g_said = 0;               /* only what is left on a line after its last \r */
    for (l = w = s; *l;) { char *e = strchr(l, '\n'), *r, *q; u32 n; if (!e) e = l + strlen(l); for (r = q = l; q < e; q++) if (*q == '\r' && q + 1 < e) r = q + 1; n = (u32)(e - r); memmove(w, r, n); w += n; if (!*e) break; *w++ = '\n'; l = e + 1; }
    *w = 0;
    if (rc >= 10 && home_dirs() && (f = f_open(home(p, "last.txt"), 'w'))) { u32 t = now_stamp(); int n = fmt(b, sizeof b, "crate %s (result %d, %u hours and %u minutes since midnight)\n", what, rc, t % 1440 / 60, t % 60); if (n > 0) f_write(f, b, (u32)n); f_write(f, s, strlen(s)); f_close(f); }
    xfree(s);
}
void said_lost(void) { g_said = 0; }                        /* its memory went with the command that broke off */

/* ---- the report ---- */
static File *g_f; static int g_ok;
static void put(const char *f, ...) { char *b = xalloc(1200); va_list a; int n; va_start(a, f); n = vfmt(b, 1200, f, a); va_end(a); g_ok &= f_write(g_f, b, n < 0 ? strlen(b) : (u32)n); xfree(b); }
static void lib(const char *n, const char *what) { int v = lib_version(n); if (v) put("  %-12s %d.%d\n", what, v / 1000, v % 1000); else put("  %-12s not there\n", what); }
static int one_cb(void *u, Rcpt *r) { ++*(int *)u; put("  %-22s %-14s %s%s%s%s\n", r->id, r->version, r->repo, r->inst ? " (own installer)" : "", r->adopted ? " (was here before)" : "", r->held ? " (held)" : ""); return 1; }
static void space(const char *what, const char *path) { u32 k = fs_free_kb(path); if (k == 0xffffffffu) put("  %-12s %s\n", what, path); else put("  %-12s %s, %u MB free\n", what, path, k >> 10); }
#define REPORT "RAM:" APP "-report.txt"
static void write_it(const char *say, const char *mail)
{
    char p[PATHN], *t; int i, n = 0; u16 fl = *(u16 *)(SysBase + 296);
    put(APP " " VERSION " problem report\n\nWhat happened\n  %s\n\n", say && *say ? say : "(please write it here)"); if (mail && *mail) put("Answer to\n  %s\n\n", mail);
    put("This Amiga\n  AmigaOS      kickstart %d.%d", sys_ks(), *(u16 *)(SysBase + 34)); { int v = lib_version("version.library"); if (v) put(", workbench %d.%d", v / 1000, v % 1000); } put("\n  Processor    680%s%d%s\n", sys_cpu() ? "" : "0", sys_cpu(), fl & 0x70 ? " with FPU" : "");
    put("  Memory       chip %u KB free of %u, fast %u KB free of %u\n", (u32)AvailMem(2) >> 10, (u32)AvailMem(0x80002) >> 10, (u32)AvailMem(4) >> 10, (u32)AvailMem(0x80004) >> 10);
    { char s[80]; if (screen_says(s, sizeof s)) put("  Workbench    %s\n", s); }
    lib("bsdsocket.library", "Network"); lib("amisslmaster.library", "AmiSSL"); lib("muimaster.library", "MUI"); lib("cybergraphics.library", "CyberGraphX"); lib("locale.library", "Locale");
    put("\n" APP "\n"); home(p, "%s", ""); space("Its drawer", p); space("Programs in", g_programs); space("Downloads in", g_downloads); put("  Language     %s\n", lang_name()); put("  Started from %s\n", g_ui ? "its window" : "the Shell");
    put("\nSources\n"); for (i = 0; i < g_nrepo; i++) { u32 c, v = cat_serial(i, &c); put("  %-14s %s, %s, list %u with %u package%s\n", g_repo[i].id, g_repo[i].url, g_repo[i].key[0] ? "signed" : "unsigned", v, c, c == 1 ? "" : "s"); }
    if (!g_nrepo) put("  none\n");
    put("\nThe last thing that went wrong\n"); t = fs_load(home(p, "last.txt"), 0, 65536);
    if (t) { char *l = t, *e; for (; *l; l = e + 1) { if (!(e = strchr(l, '\n'))) e = l + strlen(l); { char c = *e; *e = 0; put("  %s\n", l); if (!c) break; } } xfree(t); } else put("  nothing that " APP " knows of\n");
    put("\nInstalled\n"); rc_each(one_cb, &n); if (!n) put("  nothing\n");
}
/* everything that is typed after the command: the words, and an address behind FROM at the end */
static int mail_ok(const char *m) { const char *a = strchr(m, '@'), *d; if (!a || a == m || strchr(m, ' ') || strchr(a + 1, '@')) return 0; for (d = a + 1; *d; d++) if (*d == '.' && d > a + 1 && d[1]) return 1; return 0; }
static int words(char **w, int n, int from, char *to, u32 max, const char **mail)
{
    u32 at = 0; int i; *mail = 0; *to = 0;
    if (n - from >= 2 && !cicmp(w[n - 2], "FROM")) { *mail = w[n - 1]; n -= 2; if (!mail_ok(*mail) || strlen(*mail) > 250) { out("That is not an e-mail address: %s\n", *mail); return 0; } }
    for (i = from; i < n; i++) { int k = fmt(to + at, max - at, "%s%s", at ? " " : "", w[i]); if (k < 0) break; at += (u32)k; }
    return 1;
}

/* ---- a package our own source should have ---- */
static u32 enc(char *o, u32 at, u32 max, const char *s) { static const char H[] = "0123456789ABCDEF"; for (; *s && at + 4 < max; s++) { u8 c = (u8)*s; if (is_digit(c) || is_alpha(c) || strchr("-._/@", c)) o[at++] = (char)c; else if (c == ' ') o[at++] = '+'; else { o[at++] = '%'; o[at++] = H[c >> 4]; o[at++] = H[c & 15]; } } o[at] = 0; return at; }
/* off it goes: 0 = no, 1 = taken, 2 = taken, and somebody had said so before */
static int send_it(const char *kind, const char *const *kv, u32 max)
{
    char *b = xalloc(max), why[200], p[PATHN], url[80], *t; u32 at; int ok, r = 0;
    at = (u32)fmt(b, max, "via=crate-" VERSION "&kind=%s", kind); for (; kv[0]; kv += 2) if (kv[1] && kv[1][0]) { at += (u32)fmt(b + at, max - at, "&%s=", kv[0]); at = enc(b, at, max, kv[1]); }
    scpy(url, sizeof url, has_tls() ? SITE_TLS "/send" : SITE_URL "/send");
#ifdef FAULTS
    { char *h = fs_load(home(p, "sendhost"), 0, 60), *e; if (h) { if ((e = strchr(h, '\n'))) *e = 0; fmt(url, sizeof url, "%s/send", h); xfree(h); } }
#endif
    ok = http_post(url, b, home(p, "cache/reply"), why, sizeof why); xfree(b);
    if (!ok) { out("It could not be sent: %s.\n", why); return 0; }
    t = fs_load(p, 0, 2000); fs_delete(p);
    if (t && !strncmp(t, "again", 5)) r = 2; else if (t && !strncmp(t, "ok", 2)) r = 1; else out("The site did not take it. Please try again later.\n");
    xfree(t); return r;
}
static void who(const char *mail)                           /* what everybody should know before they say yes */
{
    out("Only what you see here is sent, to crateapp.xyz.\n");
    if (!mail) out("Nobody can answer you, as it does not say who you are.\n");
    else if (!has_tls()) out("It goes there without encryption, because this Amiga has no AmiSSL.\n");
}
static int may_send(void) { int r; g_go = T("Send"); r = ask("Send it?"); g_go = 0; return r == 1; }
int c_report(char **w, int n)
{
    static const char *const no = REPORT; char *say = xalloc(1200), *t; const char *mail; int r; u32 l;
    if (!words(w, n, 0, say, 1200, &mail)) { xfree(say); return 5; }
    if (!(g_f = f_open(no, 'w'))) { out("%s cannot be written.\n", no); xfree(say); return 10; }
    g_ok = 1; write_it(say, mail); if (!f_close(g_f) || !g_ok || !(t = fs_load(no, &l, 200000))) { out("It could not be saved. Is the disk full?\n"); fs_delete(no); xfree(say); return 10; }
    if (!say[0]) {
        out("The report is in %s. It is plain text, so you can see everything that is in it.\n", no);
        out("\nNothing has been sent. To send it, say what happened: " CMD " report <what happened>\n"); xfree(t); xfree(say); return 0;
    }
    if (l > 7900) { char *e = t + 7880; while (e > t && *e != '\n') e--; scpy(e, 20, "\n  (and more)\n"); }
    { char *q = t, *e; for (; *q; q = e + 1) { char c; if (!(e = strchr(q, '\n'))) e = q + strlen(q); c = *e; *e = 0; out("%s\n", q); *e = c; if (!c) break; } }      /* as it is, nothing translated */
    out("\n"); who(mail);
    if (o_dry) { out("Only showing; nothing was sent.\n"); xfree(t); xfree(say); return 0; }
    if (!o_yes && !may_send()) { out("Nothing was sent.\n"); xfree(t); xfree(say); return 5; }
    { char *body = strstr(t, "This Amiga\n"); const char *kv[7]; kv[0] = "note"; kv[1] = say; kv[2] = "email"; kv[3] = mail; kv[4] = "report"; kv[5] = body ? body : t; kv[6] = 0; r = send_it("report", kv, 30000); }
    xfree(t); xfree(say);
    if (r) { fs_delete(no); out(mail ? "It has arrived. Thank you! If there is something to say, we will write to you.\n" : "It has arrived. Thank you!\n"); return 0; }
    out("The report is still in %s. You can paste it into the form at crateapp.xyz/contact on any computer.\n", no); return 10;
}

int c_suggest(char **w, int n)
{
    char what[200], *note = xalloc(600); const char *mail; int ok;
    if (!n) { out("Say which one: aminet:<path>, the address of a GitHub project, or any other address.\n"); return 5; }
    if (!cincmp(w[0], "aminet:", 7)) { ARec r; u32 off; if (!am_open()) { out("Aminet's list has not been fetched yet%s\n", T(g_ui ? "." : ". Run: " CMD " aminet get")); return 5; } off = am_find(w[0] + 7); ok = off && am_rec(off, &r); if (ok) fmt(what, sizeof what, "aminet:%s/%s", g_ad[r.dir].dir, r.name); am_release(); if (!ok) { out("Aminet has no file called %s.\n", w[0] + 7); return 5; } }
    else if (gh_is(w[0])) { if (!gh_url(w[0], 0, what, sizeof what)) { out("That is not the address of a GitHub project.\n"); return 5; } }
    else if ((!cincmp(w[0], "http://", 7) || !cincmp(w[0], "https://", 8)) && strlen(w[0]) < sizeof what) scpy(what, sizeof what, w[0]);
    else { out("Say which one: aminet:<path>, the address of a GitHub project, or any other address.\n"); return 5; }
    if (!words(w, n, 1, note, 600, &mail)) return 5;
    out("Suggest this for the Gear Seekers source, where packages know how to set themselves up:\n  %s\n", what); if (note[0]) out("  %s\n", note); if (mail) out("  %s\n", mail);
    who(mail);
    if (o_dry) { out("Only showing; nothing was sent.\n"); return 0; }
    if (!o_yes && !may_send()) { out("Nothing was sent.\n"); return 5; }
    { const char *kv[7]; kv[0] = "what"; kv[1] = what; kv[2] = "note"; kv[3] = note; kv[4] = "email"; kv[5] = mail; kv[6] = 0; ok = send_it("suggestion", kv, 4000); }
    if (!ok) return 10;
    out(ok == 2 ? "Somebody suggested that one already, and now it counts for more. Thank you!\n" : "It has been sent. Thank you! Someone looks at every suggestion before it goes in.\n");
    return 0;
}
