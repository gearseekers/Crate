/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
/* lang.c - Crate in other languages.
 *
 * The program holds the English texts, and everything it says goes through tr(). Crate.languages, next to the program, has
 * the other languages: for each English text its hash and the translation. A text that is not in there simply stays
 * English, so an older or newer file does no harm. tools/lang.py writes it, and checks that every %s is still in place.
 *
 *   "CRLANG1\n", number of languages (u16), then for each: AmigaOS's name for it (20), its own name (20), offset, texts, length (u32)
 *   a language: hash and offset (u32, u32) for each text, in order of hash, then the texts themselves */
#include "app.h"
#include "stubs.h"
#define FILE_ "Crate.languages"
typedef struct { u32 h, at; } Tx1;
static Tx1 *g_tx; static u32 g_ntx; static const char *g_txt; static u8 *g_all; static char g_lang[21] = "english";
static u32 g4(const u8 *p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
const char *tr(const char *s)
{
    u32 h = 2166136261u, a = 0, b = g_ntx; const u8 *c; if (!g_ntx || !s || !*s) return s;
    for (c = (const u8 *)s; *c; c++) { h ^= *c; h = (h << 24) + (h << 8) + h * 0x93; }      /* FNV-1a: times 16777619, in pieces a 68000 likes */
    while (a < b) { u32 m = (a + b) / 2; if (g_tx[m].h < h) a = m + 1; else b = m; }
    return a < g_ntx && g_tx[a].h == h ? g_txt + g_tx[a].at : s;
}
const char *lang_name(void) { return g_lang; }
static int same(const char *a, const char *b) { while (*a && *b && (lc(*a) == lc(*b) || (u8)*a > 127 || (u8)*b > 127)) a++, b++; return !*a && !*b; }      /* accents may be written in another way: "français" */
static int take(File *f, const u8 *e)                       /* one language into memory */
{
    u32 n = g4(e + 44), l = g4(e + 48); if (n > 4000 || l > 400000 || n * 8 >= l) return 0;
    g_all = xalloc(l + 1); if (!f_seek(f, g4(e + 40)) || f_read(f, g_all, l) != (i32)l) { xfree(g_all); g_all = 0; return 0; }
    g_tx = (Tx1 *)g_all; g_txt = (const char *)g_all + n * 8; { u32 i; for (i = 0; i < n; i++) if (g_tx[i].at >= l - n * 8) { xfree(g_all); g_all = 0; return 0; } }
    g_ntx = n; return 1;
}
static File *open_all(u8 *h, u32 *n) { char p[PATHN]; File *f = f_open(home(p, FILE_), 'r'); if (!f) return 0; if (f_read(f, h, 10) != 10 || memcmp(h, "CRLANG1\n", 8)) { f_close(f); return 0; } *n = (u32)h[8] << 8 | h[9]; if (*n > 40) *n = 40; return f; }
static int want(File *f, u32 n, const char *name)
{
    u8 e[52]; u32 i; if (!cicmp(name, "english") || !cincmp(name, "english", 7)) { scpy(g_lang, 21, "english"); return 1; }
    for (i = 0; i < n; i++) { if (!f_seek(f, 10 + i * 52) || f_read(f, e, 52) != 52) return 0; e[19] = e[39] = 0; if ((same((char *)e, name) || same((char *)e + 20, name)) && take(f, e)) { scpy(g_lang, 21, (char *)e); return 1; } }
    return 0;
}
void lang_load(void)                                        /* the one chosen in Crate, or the first of the Amiga's that there is */
{
    char p[PATHN], *t; u8 h[10]; u32 n = 0; File *f; int i, done = 0; long lb, lo; if (g_ntx) return;
    if (!(f = open_all(h, &n))) return;
    if ((t = fs_load(home(p, "language"), 0, 40))) { char *e = strchr(t, '\n'); if (e) *e = 0; done = want(f, n, t); xfree(t); }
    if (!done && (lb = OpenLibrary("locale.library", 38))) {
        LocaleBase = lb; if ((lo = OpenLocale(0))) { const char **pl = (const char **)(lo + 12); for (i = 0; i < 10 && pl[i] && !done; i++) done = want(f, n, pl[i]); CloseLocale(lo); } CloseLibrary(lb); LocaleBase = 0;
    }
    f_close(f);
}
long LocaleBase;
void lang_again(void) { xfree(g_all); g_all = 0; g_tx = 0; g_ntx = 0; scpy(g_lang, 21, "english"); lang_load(); }
int lang_each(int (*cb)(void *, const char *, const char *), void *u)
{
    u8 h[10], e[52]; u32 n, i; File *f; if (!cb(u, "english", "English") || !(f = open_all(h, &n))) return 0;
    for (i = 0; i < n; i++) { if (!f_seek(f, 10 + i * 52) || f_read(f, e, 52) != 52) break; e[19] = e[39] = 0; if (!cb(u, (char *)e, (char *)e + 20)) break; }
    f_close(f); return 1;
}
static int one(void *u, const char *n, const char *own) { (void)u; out("  %-14s %s\n", n, own); return 1; }
static int has(void *u, const char *n, const char *own) { const char **w = u; if (same(n, *w) || same(own, *w)) { static char k[21]; scpy(k, 21, n); *w = k; w[1] = k; return 0; } return 1; }
int c_language(const char *w)
{
    char p[PATHN], b[24]; const char *x[2]; if (!w) { out(APP " speaks %s now. It knows:\n", g_lang); lang_each(one, 0); out("\nTo choose one: " CMD " language <name>. AUTO goes by the Amiga's own setting.\n"); return 0; }
    home(p, "language"); if (!cicmp(w, "auto")) { if (fs_kind(p)) fs_delete(p); out("From the next start on, " APP " goes by the language in Locale preferences.\n"); return 0; }
    x[0] = w; x[1] = 0; lang_each(has, x); if (!x[1]) { out(APP " does not know a language called %s.\n", w); return 5; }
    fmt(b, sizeof b, "%s\n", x[1]); if (!fs_save(p, b, strlen(b))) { out("The setting could not be saved.\n"); return 10; }
    out("From the next start on, " APP " speaks %s.\n", x[1]); return 0;
}
