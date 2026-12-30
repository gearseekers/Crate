/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
/* cat.c - repositories and their catalogues.
 * The catalogue stays on disk as signed JSON; beside it sits a compact index (records plus an
 * id-sorted offset table), so looking something up never loads the whole thing. */
#include "app.h"
Repo g_repo[MAXREPO]; int g_nrepo;
#define OFFICIAL_URL "http://amiga-imager.org/packages"
#define OFFICIAL_KEY "tqZXIleRDYeU69ZsLNdvN790MUYdEKqvHctivyIhLEY="

int repo_index(const char *id) { int i; for (i = 0; i < g_nrepo; i++) if (!cicmp(g_repo[i].id, id)) return i; return -1; }
int repo_presets(int add)
{
    static const char *const R[][3] = {{"amipkg", OFFICIAL_URL, OFFICIAL_KEY},
#ifdef GS_KEY
        {SELFREPO, GS_URL, GS_KEY},
#endif
    }; u32 i; int n = 0;
    for (i = 0; i < sizeof R / sizeof *R; i++) if (repo_index(R[i][0]) < 0) {
        n++;
        if (add && g_nrepo < MAXREPO) { Repo *r = &g_repo[g_nrepo++]; memset(r, 0, sizeof *r); scpy(r->id, 32, R[i][0]); scpy(r->url, 256, R[i][1]); scpy(r->key, 48, R[i][2]); }
    }
    return n;
}
void repos_load(void)
{
    char p[PATHN], *t, *l; g_nrepo = 0;
    t = fs_load(home(p, "repos.txt"), 0, 65536);
    if (!t) { repo_presets(1); return; }
    for (l = t; *l && g_nrepo < MAXREPO;) {
        char *e = strchr(l, '\n'), *a, *b; if (e) *e = 0;
        a = strchr(l, '|'); b = a ? strchr(a + 1, '|') : 0;
        if (*l != '#' && b) { Repo *r = &g_repo[g_nrepo]; *a = *b = 0; if (scpy(r->id, 32, l) && scpy(r->url, 256, a + 1) && scpy(r->key, 48, b + 1)) { if (!strcmp(r->url, GS_WAS) && !strcmp(r->key, GS_KEY)) scpy(r->url, 256, GS_URL); g_nrepo++; } }   /* our own source has moved */
        if (!e) break;
        l = e + 1;
    }
    xfree(t);
}
int repos_save(void)
{
    char p[PATHN], q[PATHN], b[400]; File *f = f_open(home(p, "repos.new"), 'w'); int i, ok = 1;
    if (!f) return 0;
    for (i = 0; i < g_nrepo; i++) { int n = fmt(b, sizeof b, "%s|%s|%s\n", g_repo[i].id, g_repo[i].url, g_repo[i].key); ok &= f_write(f, b, (u32)n); }
    ok &= f_close(f);
    if (!ok) return 0;
    home(q, "repos.txt"); fs_delete(q);
    return fs_rename(p, q);
}

/* ---- package entries ---- */
static const char *const CAPS[] = {"copy-glob-v1","copy-tree-v1","strip-junk-v1","merge-nested-v1","set-exec-v1","script-inject-v1","place-file-v1","place-file-cpu-v1","drawer-icon-v1","adf-unwrap-v1","pre-post-script-v1",0};
static const char *const BUILD[] = {"host-builtin-v1","icon-patch-v1","installer-script-v1",0};
static int in(const char *const *l, const char *s) { for (; *l; l++) if (!strcmp(*l, s)) return 1; return 0; }
static int id_ok(const char *s)
{
    u32 n = 0;
    if (!is_digit(*s) && !(*s >= 'a' && *s <= 'z')) return 0;
    for (; *s; s++, n++) if (!is_digit(*s) && !(*s >= 'a' && *s <= 'z') && !strchr("._-", *s)) return 0;
    return n < 64;
}
static void bad(Pkg *p, const char *w) { if (!p->bad[0]) scpy(p->bad, sizeof p->bad, tr(w)); }
static void addurl(Pkg *p, J *j) { char u[300]; if (p->nurl == 6) { j_skip(j); return; } if (j_str(j, u, sizeof u) && u[0]) p->url[p->nurl++] = xstrdup(u); }
static int strs(J *j, char (*a)[64], int max) { int n = 0; if (j_arr(j)) while (j_next(j)) { if (n < max) { if (j_str(j, a[n], 64)) n++; } else j_skip(j); if (j->bad) break; } return n; }
static Pkg *parse(J *from, int keep)
{
    Pkg *p = xalloc(sizeof *p); J j = *from; char k[32]; int i; const char *js = j.p;
    if (j_obj(&j)) while (j_key(&j, k, sizeof k)) {
        if (!strcmp(k, "id")) { if (!j_str(&j, p->id, 64) || !id_ok(p->id)) { p->id[0] = 0; bad(p, "its id is not valid"); } }
        else if (!strcmp(k, "name")) j_str(&j, p->name, sizeof p->name);
        else if (!strcmp(k, "version")) j_str(&j, p->version, sizeof p->version);
        else if (!strcmp(k, "sortVersion")) j_str(&j, p->sortver, sizeof p->sortver);
        else if (!strcmp(k, "category")) j_str(&j, p->category, sizeof p->category);
        else if (!strcmp(k, "description")) j_str(&j, p->desc, sizeof p->desc);
        else if (!strcmp(k, "notes") && j_type(&j) == '"') { xfree(p->notes); p->notes = xalloc(2400); j_str(&j, p->notes, 2400); }
        else if (!strcmp(k, "provides")) p->nprov = strs(&j, p->prov, 8);
        else if (!strcmp(k, "conflicts")) p->nconf = strs(&j, p->conf, 8);
        else if (!strcmp(k, "deps") && j_arr(&j)) {
            while (j_next(&j)) {
                Dep d; memset(&d, 0, sizeof d);
                if (j_obj(&j)) while (j_key(&j, k, sizeof k)) { if (!strcmp(k, "id")) j_str(&j, d.id, 64); else if (!strcmp(k, "min")) j_str(&j, d.min, 32); else j_skip(&j); }
                if (p->ndep < 24) p->dep[p->ndep++] = d; else bad(p, "it needs too many other packages");
                if (!d.id[0]) bad(p, "one of its dependencies is unreadable");
                if (j.bad) break;
            }
            k[0] = 0;
        } else if (!strcmp(k, "requirements") && j_obj(&j)) {
            while (j_key(&j, k, sizeof k)) {
                if (!strcmp(k, "minKS")) j_str(&j, p->minks, 12); else if (!strcmp(k, "minCPU")) j_str(&j, p->mincpu, 12);
                else if (!strcmp(k, "architecture")) j_str(&j, p->arch, sizeof p->arch); else j_skip(&j);
            }
            k[0] = 0;
        } else if (!strcmp(k, "archive") && j_obj(&j)) {
            while (j_key(&j, k, sizeof k)) {
                if (!strcmp(k, "url")) { int had = p->nurl; addurl(p, &j); if (had && p->nurl > had) { char *t = p->url[had]; memmove(p->url + 1, p->url, (u32)had * sizeof *p->url); p->url[0] = t; } }
                else if (!strcmp(k, "sha256")) { if (!j_str(&j, p->sha, 65)) p->sha[0] = 0; }
                else if (!strcmp(k, "sizeBytes")) j_num(&j, &p->size); else if (!strcmp(k, "httpsOnly")) p->tls = j_bool(&j) == 1;
                else if (!strcmp(k, "mirrors") && j_arr(&j)) { while (j_next(&j)) { addurl(p, &j); if (j.bad) break; } }
                else if (strcmp(k, "mirrors")) j_skip(&j);
            }
            k[0] = 0;
        } else if (!strcmp(k, "requiredCapabilities")) {
            char c[16][64]; int n = strs(&j, c, 16);
            for (i = 0; i < n; i++) { if (in(BUILD, c[i])) p->buildonly = 1; if (!in(CAPS, c[i]) && !p->cap[0]) scpy(p->cap, sizeof p->cap, c[i]); }
        } else if (!strcmp(k, "recipe") && j_type(&j) == '{') { p->rec = (u32)(j.p - js); j_skip(&j); p->reclen = (u32)(j.p - js) - p->rec; p->hasrec = 1; }
        else if (strcmp(k, "deps") && strcmp(k, "requirements") && strcmp(k, "archive")) j_skip(&j);
    }
    if (j.bad) bad(p, "its entry is damaged");
    if (!p->name[0]) scpy(p->name, sizeof p->name, p->id);
    if (!p->version[0]) scpy(p->version, sizeof p->version, "-");
    if (!p->nurl) bad(p, "it has no download address");
    if (p->sha[0]) p->tls = 0;
    if (p->tls) { if (!p->size || (p->nurl && !GH_SAFE(p->url[0]))) bad(p, "it has no checksum, so the download could not be trusted"); }
    else if (strlen(p->sha) != 64) bad(p, "it has no checksum, so the download could not be trusted");
    for (i = 0; p->sha[i]; i++) p->sha[i] = (char)lc(p->sha[i]);
    { char *s; for (s = p->desc; *s; s++) if (*s == '\n') *s = ' '; for (s = p->name; *s; s++) if (*s == '\n') *s = ' '; for (s = p->version; *s; s++) if (*s == '\n') *s = ' '; }
    if (keep) { u32 n = (u32)(j.p - js); p->json = xalloc(n + 1); memcpy(p->json, js, n); }
    from->p = j.p; from->bad = j.bad;
    return p;
}
static void only_gh(Pkg *p, int r) { if (p->tls && !gh_is(g_repo[r].url)) bad(p, "it has no checksum, so the download could not be trusted"); }      /* nobody else may do without */
Pkg *pkg_parse(const char *js, u32 len) { J j; j_init(&j, js, len); return parse(&j, 1); }
void pkg_free(Pkg *p) { int i; if (!p) return; for (i = 0; i < p->nurl; i++) xfree(p->url[i]); xfree(p->json); xfree(p->notes); xfree(p); }

const char *cannot_run(const Pkg *p)
{
    static char w[160]; static const struct { const char *v; int ks; } K[] = {{"1.3",34},{"2.0",36},{"2.04",37},{"2.1",38},{"3.0",39},{"3.1",40},{"3.5",44},{"3.9",45},{"3.1.4",46},{"3.2",47},{0,0}};
    const char *a = p->arch; int ok = !*a, i;
    while (*a) {
        u32 n = 0; while (*a == ' ' || *a == ',') a++;
        while (a[n] && a[n] != ',' && a[n] != ' ') n++;
        if ((n == 12 && !cincmp(a, "m68k-amigaos", 12)) || (n == 7 && !cincmp(a, "generic", 7))) ok = 1;
        a += n;
    }
    if (p->block[0]) return p->block;
    if (p->aminet) return 0;
    if (p->bad[0]) { fmt(w, sizeof w, "%s", p->bad); return w; }
    if (!ok) { fmt(w, sizeof w, T("it is for another system (%s)"), p->arch); return w; }
    if (p->mincpu[0]) {
        int need = (int)to_u32(p->mincpu), have = sys_cpu();
        if (need >= 68000 && need <= 68060 && need - 68000 > have) { fmt(w, sizeof w, T("it needs a %s or better, and this Amiga has a %d"), p->mincpu, 68000 + have); return w; }
        if (need > 68060) { fmt(w, sizeof w, T("it needs a %s"), p->mincpu); return w; }
    }
    for (i = 0; p->minks[0] && K[i].v; i++) if (!strcmp(K[i].v, p->minks) && sys_ks() < K[i].ks) { fmt(w, sizeof w, T("it needs AmigaOS %s or newer"), p->minks); return w; }
    if (p->buildonly) return T("it can only be set up by the Amiga Imager program on a PC or Mac");
    if (p->cap[0]) { fmt(w, sizeof w, T("it needs a feature this version of " APP " does not have (%s)"), p->cap); return w; }
    return 0;
}

/* ---- index ---- */
static void p4(u8 *b, u32 v) { b[0] = (u8)(v >> 24); b[1] = (u8)(v >> 16); b[2] = (u8)(v >> 8); b[3] = (u8)v; }
static u32 r4(const u8 *b) { return (u32)b[0] << 24 | (u32)b[1] << 16 | (u32)b[2] << 8 | b[3]; }
typedef struct { char id[64]; u32 off; } Key;
int cat_build(int r, const char *js, u32 len, char *why, u32 wn)
{
    char p[PATHN]; J j; char k[32]; u32 schema = 0, serial = 0, n = 0, cap = 0, pos = 16, i; u8 h[16], c[16]; int ok = 1, sawp = 0; Key *key = 0; u32 *ord;
    File *f = f_open(home(p, "repos/%s.idn", g_repo[r].id), 'w');
    if (!f) { scpy(why, wn, T("the index file could not be created")); return 0; }
    memset(h, 0, 16); ok &= f_write(f, h, 16);
    j_init(&j, js, len);
    if (j_obj(&j)) while (j_key(&j, k, sizeof k)) {
        if (!strcmp(k, "schema")) j_num(&j, &schema);
        else if (!strcmp(k, "indexVersion")) j_num(&j, &serial);
        else if (!strcmp(k, "packages") && j_arr(&j)) {
            sawp = 1;
            while (j_next(&j)) {
                const char *s; Pkg *q; char pv[256]; const char *str[7]; u32 o; int t;
                while (j.p < j.e && strchr(" \n\r\t", *j.p)) j.p++;
                s = j.p; q = parse(&j, 0); only_gh(q, r);
                if (j.bad) { pkg_free(q); break; }
                if (q->id[0]) {
                    for (pv[0] = 0, o = 0, t = 0; t < q->nprov; t++) { int m = fmt(pv + o, sizeof pv - o, "%s,", q->prov[t]); if (m < 0) break; o += (u32)m; }
                    if (n == cap) { cap = cap ? cap * 2 : 256; key = xrealloc(key, cap * sizeof *key); }
                    scpy(key[n].id, 64, q->id); key[n++].off = pos;
                    p4(c, (u32)(s - js)); p4(c + 4, (u32)(j.p - s)); p4(c + 8, q->size); c[12] = cannot_run(q) == 0;
                    ok &= f_write(f, c, 13); pos += 13;
                    str[0] = q->id; str[1] = q->name; str[2] = q->version; str[3] = q->sortver; str[4] = q->category; str[5] = q->desc; str[6] = pv;
                    for (t = 0; t < 7; t++) { o = strlen(str[t]) + 1; ok &= f_write(f, str[t], o); pos += o; }
                }
                pkg_free(q);
                if (broke()) { scpy(why, wn, "stopped"); f_close(f); fs_delete(p); xfree(key); return 0; }
            }
        } else if (strcmp(k, "packages")) j_skip(&j);
    }
    if (j.bad || !sawp || schema != 1) {
        f_close(f); fs_delete(p); xfree(key);
        scpy(why, wn, T(j.bad || !sawp ? "the catalogue is damaged" : "the catalogue is in a newer format than " APP " knows"));
        return 0;
    }
    ord = xalloc((n + 1) * 4);
    for (i = 0; i < n; i++) ord[i] = i;
    { u32 gap, a, b;                                 /* shell sort by id; equal ids keep the first */
      for (gap = n / 2; gap; gap /= 2) for (a = gap; a < n; a++) { u32 v = ord[a]; for (b = a; b >= gap; b -= gap) { int d = strcmp(key[ord[b - gap]].id, key[v].id); if (d < 0 || (!d && ord[b - gap] < v)) break; ord[b] = ord[b - gap]; } ord[b] = v; } }
    for (i = 0; i < n; i++) { p4(c, key[ord[i]].off); ok &= f_write(f, c, 4); }
    memcpy(h, "CRX2", 4); p4(h + 4, n); p4(h + 8, serial); p4(h + 12, pos);
    ok &= f_seek(f, 0) && f_write(f, h, 16);
    ok &= f_close(f);
    xfree(ord); xfree(key);
    if (!ok) { fs_delete(p); scpy(why, wn, T("the disk is full or cannot be written")); }
    return ok;
}
static int rstr(File *f, char *o, u32 n) { char c; u32 i = 0; for (;;) { if (f_read(f, &c, 1) != 1) return 0; if (i < n) o[i++] = c; else o[n - 1] = 0; if (!c) return 1; } }
static int rrec(File *f, Rec *r)
{
    u8 c[13];
    if (f_read(f, c, 13) != 13) return 0;
    r->off = r4(c); r->len = r4(c + 4); r->size = r4(c + 8); r->ok = c[12];
    return rstr(f, r->id, 64) && rstr(f, r->name, 80) && rstr(f, r->version, 48) && rstr(f, r->sortver, 48) && rstr(f, r->category, 32) && rstr(f, r->desc, 600) && rstr(f, r->prov, 256);
}
static File *iopen(int r, u32 h[3])
{
    char p[PATHN]; u8 b[16]; File *f = f_open(home(p, "repos/%s.idx", g_repo[r].id), 'r');
    if (!f) return 0;
    if (f_read(f, b, 16) != 16 || memcmp(b, "CRX2", 4)) { f_close(f); return 0; }
    h[0] = r4(b + 4); h[1] = r4(b + 8); h[2] = r4(b + 12);
    return f;
}
u32 cat_serial(int r, u32 *n) { u32 h[3]; File *f = iopen(r, h); if (n) *n = 0; if (!f) return 0; f_close(f); if (n) *n = h[0]; return h[1]; }
int cat_each(int r, int (*cb)(void *, const Rec *), void *u)
{
    u32 h[3], i; File *f = iopen(r, h); Rec *c; int go = 1;
    if (!f) return 0;
    c = xalloc(sizeof *c);
    for (i = 0; i < h[0] && go && rrec(f, c) && !broke(); i++) go = cb(u, c);
    xfree(c); f_close(f);
    return 1;
}
static Pkg *fetch_entry(int r, const Rec *c)
{
    char p[PATHN], *b; File *f; Pkg *q = 0;
    if (!c->len || c->len > 1u << 20 || !(f = f_open(home(p, "repos/%s.json", g_repo[r].id), 'r'))) return 0;
    b = xalloc(c->len);
    if (f_seek(f, c->off) && f_read(f, b, c->len) == (i32)c->len) { q = pkg_parse(b, c->len); q->repo = r; only_gh(q, r); if (strcmp(q->id, c->id)) { pkg_free(q); q = 0; } }
    xfree(b); f_close(f);
    return q;
}
Pkg *cat_find(int r, const char *id)
{
    u32 h[3], lo = 0, hi; File *f = iopen(r, h); Rec *c; Pkg *q = 0; u8 b[4];
    if (!f) return 0;
    c = xalloc(sizeof *c); hi = h[0];
    while (lo < hi) {
        u32 m = (lo + hi) / 2;
        if (!f_seek(f, h[2] + m * 4) || f_read(f, b, 4) != 4 || !f_seek(f, r4(b)) || !rrec(f, c)) { lo = h[0]; break; }
        if (strcmp(c->id, id) < 0) lo = m + 1; else hi = m;
    }
    if (lo < h[0] && f_seek(f, h[2] + lo * 4) && f_read(f, b, 4) == 4 && f_seek(f, r4(b)) && rrec(f, c) && !strcmp(c->id, id)) q = fetch_entry(r, c);
    xfree(c); f_close(f);
    return q;
}
const char *src_name(const Pkg *p) { return p->aminet ? "aminet" : g_repo[p->repo].id; }
Pkg *find_pkg(const char *spec)
{
    char id[100]; const char *c = strchr(spec, ':'); u32 i; int r = 0;
    if (c) { char rn[32]; if (c - spec > 31) return 0; memcpy(rn, spec, (u32)(c - spec)); rn[c - spec] = 0; if ((r = repo_index(rn)) < 0) return 0; spec = c + 1; }
    if (!scpy(id, sizeof id, spec)) return 0;
    for (i = 0; id[i]; i++) id[i] = (char)lc(id[i]);
    if (c) return cat_find(r, id);
    if (!strcmp(id, "amissl") && !has_tls()) for (r = 0; r < g_nrepo; r++) {      /* the one thing that cannot come from a secure site: a source that has it on a plain one */
        Pkg *p = cat_find(r, id); if (p && !need_tls(p) && !cannot_run(p)) return p;
        pkg_free(p);
    }
    { Pkg *no = 0; for (r = 0; r < g_nrepo; r++) { Pkg *p = cat_find(r, id); if (!p) continue; if (!cannot_run(p)) { pkg_free(no); return p; } if (no) pkg_free(p); else no = p; }      /* the first source that has it, unless only another one has it for this Amiga */
      return no; }
}
int need_tls(const Pkg *p)                                 /* only to be had over https? */
{
    int i; if (p->aminet || !p->nurl) return 0;
    for (i = 0; i < p->nurl; i++) if (cincmp(p->url[i], "https://", 8)) return 0;
    return 1;
}
typedef struct { const char *w; char id[24][64]; int n; } Prov;
static int prov_cb(void *u, const Rec *c)
{
    Prov *p = u; const char *s = c->prov; u32 l = strlen(p->w);
    while (*s && p->n < 24) { const char *e = strchr(s, ','); if (!e) break; if ((u32)(e - s) == l && !cincmp(s, p->w, l)) scpy(p->id[p->n++], 64, c->id); s = e + 1; }
    return p->n < 24;
}
Pkg *find_provider(const char *w)
{
    Prov *v = xalloc(sizeof *v); Pkg *best = 0; int r, i, rank = -1; v->w = w;
    for (r = 0; r < g_nrepo && !best; r++) {
        v->n = 0; cat_each(r, prov_cb, v);
        for (i = 0; i < v->n; i++) {                 /* the build made for the best processor this machine has */
            Pkg *p = cat_find(r, v->id[i]); int k;
            if (!p) continue;
            k = p->mincpu[0] ? (int)to_u32(p->mincpu) : 0;
            if (cannot_run(p) || k <= rank) { pkg_free(p); continue; }
            pkg_free(best); best = p; rank = k;
        }
    }
    xfree(v);
    return best;
}

/* ---- update ---- */
/* repos/<id>.ok: what was checked when the index was made. The same signature by the same key over the very same list needs
 * no checking again, which saves a slow Amiga a minute. The version is in it because another one may make another index. */
static void ok_text(char *o, u32 n, int r, const char *sig) { char s[100]; u32 i = 0; for (; *sig && i < 99; sig++) if (*sig > ' ') s[i++] = *sig; s[i] = 0; fmt(o, n, VERSION " %s %s\n", g_repo[r].key, s); }
static int known(int r, const char *sig, const char *t, u32 len)
{
    char p[PATHN], w[300], *o; File *f; u32 at = 0; i32 n = -1; int ok;
    ok_text(w, sizeof w, r, sig); o = fs_load(home(p, "repos/%s.ok", g_repo[r].id), 0, 1000); ok = o && !strcmp(o, w); xfree(o);
    if (!ok || !cat_serial(r, 0) || !(f = f_open(home(p, "repos/%s.json", g_repo[r].id), 'r'))) return 0;
    o = xalloc(8192); if (f_size(f) == len) while ((n = f_read(f, o, 8192)) > 0 && at + (u32)n <= len && !memcmp(o, t + at, (u32)n)) at += (u32)n;
    f_close(f); xfree(o); return !n && at == len;
}
int repo_update(int r)
{
    int same = 0;
    char js[PATHN], sg[PATHN], u[300], why[200], a[PATHN], b[PATHN], *t = 0, *s = 0; u8 sig[64], key[32]; u32 len, had, n; Repo *R = &g_repo[r]; int ok = 0; J j; char k[24], pf[80], ps[70]; const char *lb = 0; u32 ll = 0; u32 serial = 0, pz = 0; int gh = gh_is(R->url), strict = !R->key[0] && !cincmp(R->url, "https://", 8);     /* no signature: the site itself must prove who it is */
    pf[0] = ps[0] = 0; out("%s: ", R->id);
    home(js, "repos/%s.jsn", R->id); home(sg, "repos/%s.sgn", R->id);
    if (gh) { if (!gh_fetch(r, js)) goto end; }
    else fmt(u, sizeof u, "%s/packages.json", R->url);
    if (!gh && !http_get(u, js, 0, 16u << 20, strict, why, sizeof why)) { out("could not get the catalogue: %s.\n", why); goto end; }
    if (R->key[0]) {
        fmt(u, sizeof u, "%s/packages.json.sig", R->url);
        if (!http_get(u, sg, 0, 4096, 0, why, sizeof why)) { out("could not get the signature: %s.\n", why); goto end; }
    }
    t = fs_load(js, &len, 16u << 20);
    if (!t) { out("the catalogue could not be read back from disk.\n"); goto end; }
    if (R->key[0]) {
        s = fs_load(sg, 0, 4096);
        out("checking signature... ");
        same = s && known(r, s, t, len);
        if (!same) g_checking = R->id;
        if (!same && (!s || !b64_decode(s, sig, 64) || !b64_decode(R->key, key, 32) || !ed25519_verify(sig, key, t, len))) {
            out("\n  REFUSED: the signature does not match this repository's key. The catalogue was\n  damaged, tampered with, or signed with another key. Keeping the old one.\n"); goto end;
        }
    }
    j_init(&j, t, len);
    if (j_obj(&j)) while (j_key(&j, k, sizeof k)) { if (!strcmp(k, "indexVersion")) j_num(&j, &serial); else if (!strcmp(k, "pictures")) { char x[24]; J t2 = j; j_skip(&j); if (j_obj(&t2)) while (j_key(&t2, x, sizeof x)) { if (!strcmp(x, "file")) j_str(&t2, pf, sizeof pf); else if (!strcmp(x, "sha256")) j_str(&t2, ps, sizeof ps); else if (!strcmp(x, "sizeBytes")) j_num(&t2, &pz); else j_skip(&t2); } } else if (!strcmp(k, "libraries") && R->key[0]) { lb = j.p; j_skip(&j); ll = (u32)(j.p - lb); } else j_skip(&j); }
    had = cat_serial(r, 0);
    if (serial < had) { out("\n  REFUSED: this catalogue (%u) is older than the one you have (%u).\n", serial, had); goto end; }
    if (same) { cat_serial(r, &n); out("%u packages%s.\n", n, T(", signature good")); ok = 1; pics_update(r, pf, ps, pz); goto end; }
    if (!cat_build(r, t, len, why, sizeof why)) { out("%s. Keeping the old one.\n", why); goto end; }
    /* The index goes first and comes back last: without it the repository just looks not yet updated. */
    home(a, "repos/%s.idx", R->id); fs_delete(a);
    home(b, "repos/%s.json", R->id); fs_delete(b);
    if (!fs_rename(js, b)) { out("the catalogue could not be saved.\n"); goto end; }
    home(b, "repos/%s.idn", R->id);
    if (!fs_rename(b, a)) { out("the index could not be saved.\n"); goto end; }
    cat_serial(r, &n);
    if (!gh) out("%u packages%s.\n", n, T(R->key[0] ? ", signature good" : strict ? ", unsigned but fetched securely from the right site" : " (UNSIGNED: nobody vouches for this list)"));
    if (s) { char w[300]; ok_text(w, sizeof w, r, s); fs_save(home(b, "repos/%s.ok", R->id), w, strlen(w)); }
    ok = 1; needs_save(r, lb, ll); pics_update(r, pf, ps, pz);
end:
    xfree(t); xfree(s);
    if (fs_kind(js)) fs_delete(js);
    if (fs_kind(sg)) fs_delete(sg);
    return ok;
}
