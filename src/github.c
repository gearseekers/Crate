/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
/* github.c - a project on GitHub as a package source.
 *
 * Such a source has the address https://github.com/owner/name and holds one package: the newest release. Its list of releases is
 * asked of GitHub itself, always over https with the certificate checked, and written down as an ordinary package list,
 * so everything else in Crate works with it as with any other. GitHub gives a checksum for files uploaded since the middle
 * of 2025; an older file has none, and is then fetched over checked https or not at all.
 * After a # in the address comes a word the file's name must have, for projects that offer several programs. */
#include "app.h"
#define GH "https://github.com/"
int gh_is(const char *url) { return !cincmp(url, GH, 19); }
static int part(const char **s, char *o, u32 n)            /* an owner or a project: letters, digits, - _ . */
{
    u32 k = 0; while (is_digit(**s) || is_alpha((u8)**s) || (**s && strchr("-_.", **s))) { if (k + 1 >= n) return 0; o[k++] = *(*s)++; }
    o[k] = 0; return k && strcmp(o, ".") && strcmp(o, "..");
}
int gh_url(const char *s, const char *word, char *o, u32 n)      /* whatever the user pasted, as our kind of address. 0 = not GitHub */
{
    char a[64], b[104]; int plain = 1;
    if (!cincmp(s, "https://", 8)) s += 8, plain = 0; else if (!cincmp(s, "http://", 7)) s += 7, plain = 0;
    if (!cincmp(s, "www.", 4)) s += 4;
    if (!cincmp(s, "github.com/", 11)) s += 11; else if (!cincmp(s, "github:", 7)) s += 7; else if (plain && !strchr(s, ':')) ; else return 0;
    if (!part(&s, a, sizeof a) || *s++ != '/' || !part(&s, b, sizeof b) || (*s && *s != '/' && *s != '#' && *s != '?')) return 0;
    if (ends_ci(b, ".git")) b[strlen(b) - 4] = 0;
    if (*s == '#' && !word) word = s + 1;
    if (word) { const char *w; for (w = word; *w; w++) if ((u8)*w < 33 || (u8)*w > 126 || *w == '|') return 0; }
    return b[0] && fmt(o, n, GH "%s/%s%s%s", a, b, word && *word ? "#" : "", word ? word : "") > 0;
}

/* ---- which of the files is for this Amiga? ---- */
static int word_in(const char *s, const char *w, int whole)
{
    u32 l = strlen(w); const char *p;
#define AN(c) (is_digit(c) || is_alpha((u8)(c)))
    for (p = s; *p; p++) if (!cincmp(p, w, l) && (!whole || ((p == s || !AN(p[-1])) && !AN(p[l])))) return 1;
    return 0;
}
static int any(const char *s, const char *const *l, int whole) { for (; *l; l++) if (word_in(s, *l, whole)) return 1; return 0; }
static int cpu_of(const char *s)                           /* the processor in a file's name, -1 = none */
{
    static const char *const L[] = {"68060", "68040", "68030", "68020", "68010", "68000"}, *const S[] = {"060", "040", "030", "020", "010", "000"}; static const u8 C[] = {60, 40, 30, 20, 10, 0}; int i, low = -1;
    for (i = 0; i < 6; i++) if (word_in(s, L[i], 0) || word_in(s, S[i], 1)) low = C[i];      /* "020-060": the lowest is what it needs */
    return low;
}
static int score(const char *n, const char *word)          /* 0 = not for us */
{
    static const char *const OTHER[] = {"morphos", "aros", "ppc", "powerpc", "warpos", "warpup", "x86", "x64", "i386", "i686", "amd64", "windows", "win32", "win64", "linux", "macos", "darwin", "osx", "ubuntu", "debian", "android", "freebsd", "source", "aarch64", "arm64", "armhf", "riscv", "mingw", "msvc", "atari", 0},
        *const OTHERW[] = {"mos", "win", "mac", "src", "arm", "pc", "debug", "dbg", "symbols", "adf", "hdf", "iso", 0}, *const OURS[] = {"amiga", "os3", "68k", "classic", "aga", "ocs", "68000", "68020", "68030", "68040", "68060", 0}, *const OS4[] = {"os4", 0};
    int p = ends_ci(n, ".lha") || ends_ci(n, ".lzh") ? 100 : ends_ci(n, ".zip") ? 10 : 0, c = cpu_of(n), ours = any(n, OURS, 0);
    if (!p) return 0;
    if (word[0]) { if (!has_ci(n, word)) return 0; }
    else if (any(n, OTHER, 0) || any(n, OTHERW, 1) || (any(n, OS4, 0) && !word_in(n, "os3", 0) && !word_in(n, "68k", 0))) return 0;
    if (c > sys_cpu()) return 0;
    if (ours) p += 30;
    if (c > 0) p += c / 10;
    if (word_in(n, "fpu", 1) && !word_in(n, "nofpu", 0)) p--;
    return p;
}

/* ---- a version out of "v2.4.6", "igame-3.0", "Release_1_2" ---- */
static int version(const char *s, char *o, u32 n)
{
    const char *p; u32 k;
    for (p = s; *p; p++) {
        if (!is_digit(*p) || (p > s && (is_digit(p[-1]) || p[-1] == '.'))) continue;
        if (p > s && is_alpha((u8)p[-1]) && !((lc(p[-1]) == 'v' || lc(p[-1]) == 'r') && (p == s + 1 || !is_alpha((u8)p[-2])))) continue;      /* os3, m68k: not versions */
        for (k = 0; is_digit(p[k]); k++) ;
        if (lc(p[k]) == 'k' || (k == 5 && !strncmp(p, "680", 3))) { p += k; if (!*p) break; continue; }
        for (k = 0; p[k] && (AN(p[k]) || strchr("._+", p[k]) || (p[k] == '-' && AN(p[k + 1]))) && k + 1 < n; k++) o[k] = (char)(p[k] == '_' ? '.' : p[k]);
        while (k && o[k - 1] == '.') k--;
        o[k] = 0; return 1;
    }
    return 0;
}

/* ---- release notes: from what GitHub calls Markdown to plain text ---- */
static void no_codes(char *t)                             /* :rocket: and the like are pictures on GitHub's own pages */
{
    char *s = t, *o = t, *e;
    while (*s) {
        if (*s == ':' && is_alpha((u8)s[1])) { for (e = s + 1; is_digit(*e) || (*e >= 'a' && *e <= 'z') || *e == '_' || *e == '-'; e++) ; if (*e == ':' && e > s + 2 && (e[1] == ' ' || !e[1] || e[1] == '\n')) { s = e + 1; if (*s == ' ' && (o == t || o[-1] == ' ' || o[-1] == '\n')) s++; continue; } }
        *o++ = *s++;
    }
    while (o > t && o[-1] == ' ') o--;
    *o = 0; for (s = t; *s == ' '; s++) ; if (s > t) memmove(t, s, strlen(s) + 1);
}
static void plain(char *t)
{
    char *s = t, *o = t, *l; int blank = 1, had;             /* no empty lines at the start, never two together */
    while (*s) {
        char *e = strchr(s, '\n'), *st = o, end; if (!e) e = s + strlen(s);
        end = *e; *e = 0; had = !blank && *s; while (*s == ' ' || *s == '#' || *s == '>') s++;
        if (had && ((*s >= 'a' && *s <= 'z') || *s == '"' || *s == '(') && strncmp(s, "in https://", 11)) o[-1] = ' ';       /* the same sentence, broken off at the edge of its author's screen */
        if (*s == '?' && s[1] == ' ') s += 2;             /* a little picture that is not in the Amiga's alphabet */
        if (has_ci(s, "full changelog") || !strncmp(s, "---", 3) || !strncmp(s, "***", 3)) *s = 0;
        if ((*s == '*' || *s == '+' || *s == '-') && s[1] == ' ') { *o++ = '-'; *o++ = ' '; for (s += 2; *s == ' '; s++) ; }
        if ((l = strstr(s, " in https://github.com/"))) *l = 0;      /* "by somebody in <address>" */
        while (*s) {
            char *a, *b;
            if ((*s == '*' && s[1] == '*') || (*s == '_' && s[1] == '_')) { s += 2; continue; }
            if (*s == '`') { s++; continue; }
            if (*s == '!' && s[1] == '[' && (a = strstr(s, "](")) && (b = strchr(a, ')'))) { s = b + 1; continue; }
            if (*s == '[' && (a = strstr(s, "](")) && (b = strchr(a, ')'))) { for (s++; s < a; s++) if (*s != '`' && *s != '*') *o++ = *s; s = b + 1; continue; }
            if (*s == '<' && (is_alpha((u8)s[1]) || s[1] == '/' || s[1] == '!') && (a = strchr(s, '>'))) { s = a + 1; continue; }
            *o++ = *s++;
        }
        while (o > st && o[-1] == ' ') o--;
        if (o > st || !blank) *o++ = '\n';
        blank = o == st || (o == st + 1 && st[0] == '\n'); s = end ? e + 1 : e;
    }
    while (o > t && o[-1] == '\n') o--;
    *o = 0;
}

/* ---- asking ---- */
int gh_full;                                              /* it has had enough questions for now: do not go on asking */
static int g_new;                                          /* adding one just now: say more about the choice */
typedef struct { char *body, fit[5][64]; int nfit; char name[128], url[400], sha[72], tag[80], title[80], date[16], seen[300]; u32 size; int best, zipq; } Rel;
static void asset(J *j, const char *word, Rel *r)
{
    char k[28], n[128], u[400], d[80], st[16]; u32 z = 0; int s; n[0] = u[0] = d[0] = st[0] = 0;
    if (!j_obj(j)) return;
    while (j_key(j, k, sizeof k)) {
        if (!strcmp(k, "name")) { if (!j_str(j, n, sizeof n)) n[0] = 0; } else if (!strcmp(k, "browser_download_url")) { if (!j_str(j, u, sizeof u)) u[0] = 0; }
        else if (!strcmp(k, "digest") && j_type(j) == '"') { if (!j_str(j, d, sizeof d)) d[0] = 0; } else if (!strcmp(k, "state")) j_str(j, st, sizeof st);
        else if (!strcmp(k, "size")) j_num(j, &z); else j_skip(j);
    }
    if (n[0]) { u32 l = strlen(r->seen); if (l + strlen(n) + 6 < sizeof r->seen) fmt(r->seen + l, sizeof r->seen - l, "%s%s", l ? ", " : "", n); }
    if (!n[0] || !u[0] || !z || (st[0] && strcmp(st, "uploaded")) || !(s = score(n, word))) return;
    if (r->nfit < 5 && strlen(n) < 64) scpy(r->fit[r->nfit++], 64, n);
    if (s <= r->best) return;
    r->best = s; scpy(r->name, sizeof r->name, n); scpy(r->url, sizeof r->url, u); r->size = z; r->sha[0] = 0; r->zipq = s < 30;
    if (!strncmp(d, "sha256:", 7) && strlen(d) == 71) scpy(r->sha, sizeof r->sha, d + 7);
}
static void release(J *j, const char *word, Rel *r)
{
    char k[28]; if (!j_obj(j)) { j->bad = 1; return; }
    while (j_key(j, k, sizeof k)) {
        if (!strcmp(k, "tag_name")) j_str(j, r->tag, sizeof r->tag); else if (!strcmp(k, "name") && j_type(j) == '"') j_str(j, r->title, sizeof r->title);
        else if (!strcmp(k, "published_at") && j_type(j) == '"') j_str(j, r->date, 11);      /* cut to the day */
        else if (!strcmp(k, "body") && j_type(j) == '"') { xfree(r->body); r->body = xalloc(4000); j_str(j, r->body, 4000); }
        else if (!strcmp(k, "assets") && j_arr(j)) { while (j_next(j)) { asset(j, word, r); if (j->bad) break; } }
        else if (strcmp(k, "assets")) j_skip(j);
        if (j->bad) break;
    }
}
int gh_fake(void)
{
#ifdef FAULTS
    char p[PATHN]; return fs_kind(home(p, "ghhost")) == 1;
#else
    return 0;
#endif
}
static char *ask_gh(const char *what, u32 *len, char *why, u32 wn)
{
    char u[500], p[PATHN], *t; int ok; const char *base = "https://api.github.com"; home(p, "cache/part");
#ifdef FAULTS
    char alt[100], *a = fs_load(home(u, "ghhost"), 0, 99); if (a) { scpy(alt, 100, a); xfree(a); if ((a = strchr(alt, '\n'))) *a = 0; base = alt; }      /* a make-believe GitHub, for the tests */
#endif
    if (fmt(u, sizeof u, *what == '/' ? "%s%s" : "%s/repos/%s", base, what) < 0) { scpy(why, wn, T("the address is too long")); return 0; }
    ok = http_get(u, p, 0, 8u << 20, !cincmp(base, "https", 5), why, wn);
    if (!ok) return 0;
    t = fs_load(p, len, 8u << 20); fs_delete(p); if (!t) scpy(why, wn, T("the reply could not be read back from disk"));
    return t;
}
static int lit(File *f, const char *s) { return f_write(f, s, strlen(s)); }
static void quote(File *f, const char *k, const char *s, int *ok)     /* ,"key":"text" */
{
    char b[8]; *ok &= lit(f, ",\"") && f_write(f, k, strlen(k)) && lit(f, "\":\"");
    for (; *s; s++) { u8 c = (u8)*s; int n; if (c == '"' || c == '\\' || c < 32 || c > 126) { n = fmt(b, 8, "\\u%04x", c); *ok &= f_write(f, b, (u32)n); } else *ok &= f_write(f, s, 1); }
    *ok &= lit(f, "\"");
}
int gh_fetch(int q, const char *to)                        /* writes the package list of source q; says what is wrong */
{
    Repo *R = &g_repo[q]; char pr[200], w[170], desc[300], ver[48], why[200], k[28], z[16], *word, *t; const char *s = R->url + 19, *nm; Rel *r = xalloc(sizeof *r); u32 len; J j; File *f; int ok = 0, tries = 0; Pkg *old = cat_find(q, R->id);
    if (gh_full) { out("not asked, for the same reason.\n"); goto end; }
    if (!scpy(pr, sizeof pr, s) || !strchr(pr, '/')) goto end;
    word = strchr(pr, '#'); if (word) *word++ = 0; else word = pr + strlen(pr);
    desc[0] = 0; if (old) scpy(desc, sizeof desc, old->desc);
    fmt(w, sizeof w, "%s/releases/latest", pr);
again:
    t = ask_gh(w, &len, why, sizeof why);
    if (t) { j_init(&j, t, len); release(&j, word, r); if (j.bad && !tries++) {
#ifdef FAULTS
        out("(1st: %u bytes, stuck at %u)", len, (u32)(j.p - t));
#endif
        xfree(t); (xfree(r->body), memset(r, 0, sizeof *r)); goto again; }
        if (j.bad) { out("GitHub sent a reply that makes no sense.\n");
#ifdef FAULTS
        { u32 at = (u32)(j.p - t), a = at > 200 ? at - 200 : 0; if (at + 80 < len) t[at + 80] = 0; out("(%u bytes, stuck at %u)\n%s\n", len, at, t + a); }
#endif
        xfree(t); goto end; } xfree(t); }
    else if (!strstr(why, "(404)")) goto bad;
    if (!r->best) {                                       /* none, or nothing for us in it: test releases and earlier ones */
        fmt(w, sizeof w, "%s/releases?per_page=8", pr); if (!(t = ask_gh(w, &len, why, sizeof why))) { if (r->seen[0]) goto none; if (strstr(why, "(404)")) { out("there is no public project %s on GitHub.\n", pr); goto end; } goto bad; }
        j_init(&j, t, len);
        if (!j_arr(&j)) j.bad = 1; else while (!r->best && j_next(&j)) { char sn[300]; scpy(sn, sizeof sn, r->seen); if (!sn[0]) (xfree(r->body), memset(r, 0, sizeof *r)); release(&j, word, r); if (sn[0]) scpy(r->seen, sizeof r->seen, sn); if (j.bad) break; }
        xfree(t); if (j.bad && !r->best) { out("GitHub sent a reply that makes no sense.\n"); goto end; }
    }
none:
    if (!r->best) {
        if (!r->seen[0]) out("%s has not released any files.\n", pr);
        else out("no file in its releases looks right for this Amiga%s%s%s.\n  The newest has: %s\n", T(word[0] ? " and has \"" : ""), word, T(word[0] ? "\" in its name" : ""), r->seen);
        goto end;
    }
    if (!desc[0] && (t = ask_gh(pr, &len, why, sizeof why))) {      /* once is enough: this hardly ever changes */
        j_init(&j, t, len); if (j_obj(&j)) while (j_key(&j, k, sizeof k)) { if (!strcmp(k, "description") && j_type(&j) == '"') { j_str(&j, desc, sizeof desc); no_codes(desc); } else j_skip(&j); }
        xfree(t);
    }
    if (!desc[0]) fmt(desc, sizeof desc, T("%s on GitHub."), pr);
    if (!version(r->tag, ver, sizeof ver) && !version(r->title, ver, sizeof ver) && !version(r->name, ver, sizeof ver)) { char *c; scpy(ver, sizeof ver, r->date[0] ? r->date : "-"); for (c = ver; c[0] && c[1]; c++) if (*c == '-') *c = '.'; }
    nm = strchr(pr, '/') + 1;
    if (!(f = f_open(to, 'w'))) { out("the disk cannot be written to.\n"); goto end; }
    ok = lit(f, "{\"schema\":1,\"indexVersion\":1,\"packages\":[{\"github\":true");
    quote(f, "id", R->id, &ok); quote(f, "name", nm, &ok); quote(f, "version", ver, &ok); quote(f, "category", "GitHub", &ok); quote(f, "description", desc, &ok);
    ok &= lit(f, ",\"archive\":{\"sizeBytes\":"); { int n = fmt(z, sizeof z, "%u", r->size); ok &= f_write(f, z, (u32)n); }
    if (r->sha[0]) quote(f, "sha256", r->sha, &ok); else ok &= lit(f, ",\"httpsOnly\":true");
    quote(f, "url", r->url, &ok); ok &= lit(f, "}");
    if (r->body) { no_codes(r->body); plain(r->body); if (strlen(r->body) > 2300) { r->body[2300] = 0; { char *e = strrchr(r->body, '\n'); if (e) *e = 0; } } if (r->body[0]) quote(f, "notes", r->body, &ok); }
    ok &= lit(f, "}]}\n"); ok &= f_close(f);
    if (!ok) { out("the disk is full.\n"); fs_delete(to); goto end; }
    out("%s %s, as %s.", nm, ver, r->name); if (r->zipq) out(" Its name does not say that it is for the Amiga."); out("\n");
    if (g_new) {                                          /* not the ones for other processors: the choice between those is clear */
        int i, m = 0; for (i = 0; i < r->nfit; i++) if (strcmp(r->fit[i], r->name) && cpu_of(r->fit[i]) == cpu_of(r->name) && !cicmp(r->fit[i] + strlen(r->fit[i]) - 3, r->name + strlen(r->name) - 3)) out(m++ ? ", %s" : "It also has %s", r->fit[i]);
        if (m) out(".\nTo follow another one, put # and a word from its name behind the address:\n  github.com/%s#word\n", pr);
    }
end:
    pkg_free(old); xfree(r->body); xfree(r); return ok;
bad:
    if (strstr(why, "error 403") || strstr(why, "error 429")) { gh_full = 1; out("GitHub answers no more than 60 questions an hour. Try again later.\n"); }
    else out("GitHub could not be asked: %s.\n", why);
    goto end;
}

/* ---- adding one ---- */
static int taken(const char *id)                          /* by a source, a package of another source, or something installed */
{
    int i; Pkg *p; Rcpt *r; if (repo_index(id) >= 0 || !strcmp(id, "aminet")) return 1;
    for (i = 0; i < g_nrepo; i++) if ((p = cat_find(i, id))) { pkg_free(p); return 1; }
    r = rc_load(id); i = r && strcmp(r->repo, id); rc_free(r); return i;
}
int gh_ready(void)                                         /* 0 = AmiSSL is there, if need be only now */
{
    Pkg *p; int ok; char w0[8], *a[2]; if (has_tls() || gh_fake()) return 0;
    p = find_pkg("amissl"); ok = p && !need_tls(p) && !cannot_run(p); pkg_free(p);
    if (!ok) { out("GitHub is a secure (https) site, and that takes AmiSSL%s.\n", T(sys_cpu() < 20 ? ", which needs a 68020 or better" : ". Run: " CMD " setup")); return 5; }
    out("GitHub is a secure (https) site. That takes AmiSSL, so it comes first.\n"); scpy(w0, 8, "amissl"); a[0] = w0; a[1] = 0;
    return c_install(a, 1);
}

/* ---- looking for projects ---- */
GhHit *g_gh; int g_ngh; u32 g_ghall;
void gh_have(void) { int i, k; for (i = 0; i < g_ngh; i++) for (g_gh[i].have = k = 0; k < g_nrepo; k++) { u32 l = strlen(g_gh[i].full); const char *u = g_repo[k].url; if (gh_is(u) && !cincmp(u + 19, g_gh[i].full, l) && (!u[19 + l] || u[19 + l] == '#')) g_gh[i].have = 1; } }
static int gh_ask(const char *what, u32 *all)             /* one question; its answers go behind the ones there are. 0 = fine */
{
    char why[200], k[28], *t; u32 len; J j; int i, n0 = g_ngh;
    if (!(t = ask_gh(what, &len, why, sizeof why))) { if (strstr(why, "error 403") || strstr(why, "error 429")) out("GitHub allows ten searches a minute. Wait a little, then try again.\n"); else if (strstr(why, "error 422")) out("GitHub cannot search for that. Try other words.\n"); else out("GitHub could not be asked: %s.\n", why); return 10; }
    j_init(&j, t, len);
    if (!j_obj(&j)) j.bad = 1; else while (j_key(&j, k, sizeof k)) {
        if (!strcmp(k, "total_count")) j_num(&j, all);
        else if (!strcmp(k, "items") && j_arr(&j)) while (j_next(&j)) {
            GhHit h; memset(&h, 0, sizeof h); if (!j_obj(&j)) { j.bad = 1; break; }
            while (j_key(&j, k, sizeof k)) { if (!strcmp(k, "full_name")) { if (!j_str(&j, h.full, sizeof h.full)) h.full[0] = 0; } else if (!strcmp(k, "description") && j_type(&j) == '"') { char *c; j_str(&j, h.desc, sizeof h.desc); for (c = h.desc; *c; c++) if (*c == '\n') *c = ' '; no_codes(h.desc); } else if (!strcmp(k, "stargazers_count")) j_num(&j, &h.stars); else j_skip(&j); }
            if (j.bad) break;
            for (i = 0; i < g_ngh && strcmp(g_gh[i].full, h.full); i++) ;
            if (h.full[0] && i == g_ngh && g_ngh < MAXGH) g_gh[g_ngh++] = h;
        } else if (strcmp(k, "items")) j_skip(&j);
        if (j.bad) break;
    }
    xfree(t); if (j.bad && g_ngh == n0) { out("GitHub sent a reply that makes no sense.\n"); return 10; }
    return 0;
}
int gh_search(const char *words)                          /* no words: the best known */
{
    char q[400], w[480], first[40]; const char *s; u32 l = 0, more = 0; int rc, i, k, m;
    if ((rc = gh_ready())) return rc;
    for (s = words; *s && l < 300; s++) { u8 c = (u8)*s; if (is_digit(c) || (c < 128 && is_alpha(c))) q[l++] = (char)c; else if (c == ' ') q[l++] = '+'; else { static const char hx[] = "0123456789ABCDEF"; u8 b[2]; u32 n = c < 128 ? 1 : 2, x; b[0] = n == 1 ? c : (u8)(0xc0 | c >> 6); b[1] = (u8)(0x80 | (c & 63)); for (x = 0; x < n; x++) { q[l++] = '%'; q[l++] = hx[b[x] >> 4]; q[l++] = hx[b[x] & 15]; } } }
    q[l] = 0; if (!g_gh) xkeep(g_gh = xalloc(MAXGH * sizeof *g_gh));
    g_ngh = 0; g_ghall = 0;
    if (!l) { fmt(w, sizeof w, "/search/repositories?q=topic:amigaos&sort=stars&per_page=%d", MAXGH); if ((rc = gh_ask(w, &g_ghall))) return rc; }
    else {
        fmt(w, sizeof w, "/search/repositories?q=%s+amiga+in:name,description,topics&per_page=%d", q, MAXGH); if ((rc = gh_ask(w, &g_ghall))) return rc;
        if (g_ngh < 15 && !broke()) {                     /* some only say in their own text that they are for the Amiga */
            fmt(w, sizeof w, "/search/repositories?q=%s+amiga+in:name,description,topics,readme&per_page=%d", q, MAXGH / 2); m = g_ngh; if ((rc = gh_ask(w, &more)) && !m) return rc;
            if (more > g_ghall) g_ghall = more;
        }
        for (i = 0, s = words; *s == ' '; s++) ;
        for (; *s && *s != ' ' && i < 39; s++) first[i++] = *s;
        first[i] = 0;                                     /* called that comes before mentioning it, and the best known of those first */
        if (i) for (i = 0, m = 0; i < g_ngh; i++) if (has_ci(strchr(g_gh[i].full, '/') ? strchr(g_gh[i].full, '/') : "", first)) { GhHit h = g_gh[i]; for (k = i; k > 0 && (k > m || g_gh[k - 1].stars < h.stars); k--) g_gh[k] = g_gh[k - 1]; g_gh[k] = h; m++; }
    }
    if (g_ghall < (u32)g_ngh) g_ghall = (u32)g_ngh;
    gh_have(); return 0;
}
static int c_ghsearch(char **w, int n)
{
    char q[80]; int i; u32 l = 0; q[0] = 0;
    for (i = 0; i < n; i++) { int k = fmt(q + l, sizeof q - l, "%s%s", l ? " " : "", w[i]); if (k < 0) break; l += (u32)k; }
    if ((i = gh_search(q))) return i;
    if (g_ui) return 0;
    for (i = 0; i < g_ngh && !broke(); i++) { char d[44]; if (!scpy(d, sizeof d, g_gh[i].desc)) memcpy(d + 40, "...", 4); out("%c %-32s %5u  %s\n", g_gh[i].have ? '*' : ' ', g_gh[i].full, g_gh[i].stars, d); }
    if (!g_ngh) { out("GitHub has no Amiga project like that.\n"); return 5; }
    out("\n%u found%s. The number is how many people starred it; * is one you follow.\nTo follow one: " CMD " github <owner/name>\n", g_ghall, T(g_ghall > (u32)g_ngh ? ", the best matches first" : "")); return 0;
}
int c_github(char **w, int n)
{
    char u[256], id[32], base[32]; const char *s; u32 k = 0; int i; Repo *R;
    if (n && !cicmp(w[0], "search")) return c_ghsearch(w + 1, n - 1);
    if (!n || n > 2 || !gh_url(w[0], n == 2 ? w[1] : 0, u, sizeof u)) { out("Give a project's address, such as github.com/owner/name.\n" "If it offers several programs, add a word the right file has in its name:\n  " CMD " github github.com/owner/name word\nTo look for one: " CMD " github search <words>\n"); return 5; }
    for (i = 0; i < g_nrepo; i++) if (!cicmp(g_repo[i].url, u)) { out("You already have that one. It is called %s.\n", g_repo[i].id); return 5; }
    if (g_nrepo == MAXREPO) { out("There is no room for more than %u sources.\n", MAXREPO); return 5; }
    for (s = strchr(u + 19, '/') + 1; *s && *s != '#' && k < 20; s++) { int c = lc((u8)*s); if (is_digit(c) || (c >= 'a' && c <= 'z')) base[k++] = (char)c; else if (k && base[k - 1] != '-') base[k++] = '-'; }
    while (k && base[k - 1] == '-') k--;
    base[k] = 0; if (!k) scpy(base, sizeof base, "project");
    scpy(id, sizeof id, base);
    if (taken(id)) { base[12] = 0; if ((k = strlen(base)) && base[k - 1] == '-') base[k - 1] = 0; fmt(id, sizeof id, "%s-github", base); }
    for (i = 2; taken(id) && i < 100; i++) fmt(id, sizeof id, "%s-gh%d", base, i);
    if ((i = gh_ready())) return i;
    R = &g_repo[g_nrepo++]; memset(R, 0, sizeof *R); scpy(R->id, 32, id); scpy(R->url, 256, u);
    g_new = 1; gh_full = 0; i = repo_update(g_nrepo - 1); g_new = 0;
    if (!i) { g_nrepo--; out("It was not added.\n"); return 5; }
    if (!repos_save()) { g_nrepo--; out("The list could not be saved.\n"); return 10; }
    if (strcmp(id, base)) out("Something else is called %s already, so this one goes by %s.\n", base, id);
    if (g_ui) out("It is added. You will find it under All, in the category GitHub.\n"); else out("It is added. To install it: " CMD " install %s\n", id);
    return 0;
}
