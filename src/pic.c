/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
/* pic.c - pictures of packages.
 *
 * They live next to a source's package list, never in Crate itself. The signed list names one small file with a thumbnail of
 * everything that has pictures; it is fetched when it has changed and kept as repos/<source>.pic. It also says what the full
 * pictures are called and what their checksums are. One of those is fetched only when the user asks to see it.
 *
 * The thumbnail file:  "CRP1", packages, length of this part; for each package: name, number of pictures, where its thumbnail
 * is, its length; for each picture: checksum, length, width, height, caption.  A picture: "CRI1", width, height, 256 colours,
 * then a byte for every dot, packed as .gz. */
#include "app.h"
int g_pics = 1; static struct { u8 *b; u32 n; } g_pk[MAXREPO];
static u32 r4(const u8 *b) { return (u32)b[0] << 24 | (u32)b[1] << 16 | (u32)b[2] << 8 | b[3]; }
static u16 r2(const u8 *b) { return (u16)(b[0] << 8 | b[1]); }
static const char *pak(char *p, int r) { return home(p, "repos/%s.pic", g_repo[r].id); }

/* ---- what there is ---- */
void pics_free(void) { int i; for (i = 0; i < MAXREPO; i++) { xfree(g_pk[i].b); g_pk[i].b = 0; g_pk[i].n = 0; } }
void pics_load(void)
{
    int r; char p[PATHN]; u8 h[12]; File *f; u32 n;
    pics_free(); if (!g_pics) return;
    for (r = 0; r < g_nrepo; r++) {
        if (!(f = f_open(pak(p, r), 'r'))) continue;
        if (f_read(f, h, 12) == 12 && !memcmp(h, "CRP1", 4) && (n = r4(h + 8)) >= 12 && n < 1u << 20) {
            g_pk[r].b = xalloc(n + 1); g_pk[r].n = n;      /* ends in a 0 of our own, so no name in it can run off the end */
            if (!f_seek(f, 0) || f_read(f, g_pk[r].b, n) != (i32)n) { xfree(g_pk[r].b); g_pk[r].b = 0; }
        }
        f_close(f);
    }
}
static int look(int r, const char *id, PicSet *s)
{
    const u8 *b = g_pk[r].b, *e = b + g_pk[r].n; u32 k, n; int i;
    if (!b) return 0;
    for (n = r4(b + 4), b += 12; n-- && b < e;) {
        const char *name = (const char *)b; k = strlen(name) + 1; if (b + k + 9 > e) return 0;
        b += k; s->repo = r; s->n = b[0]; s->off = r4(b + 1) + g_pk[r].n; s->len = r4(b + 5); b += 9;
        for (i = 0; i < s->n; i++) {
            if (b + 41 > e) return 0;
            if (i < MAXPIC) { memcpy(s->p[i].sha, b, 32); s->p[i].size = r4(b + 32); s->p[i].w = r2(b + 36); s->p[i].h = r2(b + 38); scpy(s->p[i].cap, sizeof s->p[i].cap, (const char *)b + 40); }
            b += 40 + strlen((const char *)b + 40) + 1; if (b > e) return 0;
        }
        if (s->n > MAXPIC) s->n = MAXPIC;
        if (!strcmp(name, id)) return s->n;
    }
    return 0;
}
int pic_find(const char *id, PicSet *s) { int r; if (g_pics) for (r = 0; r < g_nrepo; r++) if (look(r, id, s)) return s->n; s->n = 0; return 0; }

/* ---- one picture ---- */
typedef struct { Pic *p; u32 at, all; } Fill;
static int fill(void *u, const u8 *b, u32 n) { Fill *f = u; if (n > f->all - f->at) return 0; memcpy(f->p->px + f->at, b, n); f->at += n; return !broke(); }
void pic_free(Pic *p) { if (p) { xfree(p->px); xfree(p); } }
static Pic *load(File *f)
{
    u8 h[8]; Pic *p; Fill w;
    if (f_read(f, h, 8) != 8 || memcmp(h, "CRI1", 4)) return 0;
    p = xalloc(sizeof *p); p->w = r2(h + 4); p->h = r2(h + 6); w.p = p; w.at = 0; w.all = (u32)p->w * p->h;
    if (!p->w || !p->h || p->w > 1024 || p->h > 768 || f_read(f, p->pal, 768) != 768) { xfree(p); return 0; }
    p->px = xalloc(w.all);
    if (!gunzip(f, fill, &w) || w.at != w.all) { pic_free(p); return 0; }
    return p;
}
Pic *pic_thumb(const PicSet *s)
{
    char p[PATHN]; File *f = s->len ? f_open(pak(p, s->repo), 'r') : 0; Pic *q = 0;
    if (f) { if (f_seek(f, s->off)) q = load(f); f_close(f); }
    return q;
}
static void hex(const u8 *b, char *o) { int i; for (i = 0; i < 32; i++) fmt(o + 2 * i, 3, "%02x", b[i]); }
static char (*g_old)[32]; static int g_nold;
static int old_cb(void *u, const char *n, int k) { (void)u; if (k == 1 && n[0] == 'p' && n[1] == '-' && strlen(n) < 32) { if (!(g_nold & 31)) g_old = xrealloc(g_old, (u32)(g_nold + 32) * 32); scpy(g_old[g_nold++], 32, n); } return 1; }
static void prune(void)                                   /* looked at are kept, but not without end */
{
    char p[PATHN]; int i; g_old = 0; g_nold = 0; fs_list(home(p, "cache"), old_cb, 0);
    if (g_nold > 40) for (i = 0; i < g_nold; i++) fs_delete(home(p, "cache/%s", g_old[i]));
    xfree(g_old); g_old = 0;
}
Pic *pic_full(const PicSet *s, int i)                     /* says what is wrong and returns 0 if it cannot */
{
    char want[65], had[65], key[17], p[PATHN], q[PATHN], u[320], why[200]; File *f; Pic *r = 0;
    hex(s->p[i].sha, want); memcpy(key, want, 16); key[16] = 0; home(p, "cache/p-%s", key);
#ifdef FAULTS
    if (fs_kind(p) != 1 && fs_kind(home(q, "h-%s.cri", key)) == 1) copy_file(q, p);
#endif
    if (fs_kind(p) != 1) {
        prune(); home(q, "cache/part"); fmt(u, sizeof u, "%s/pictures/%s.cri", g_repo[s->repo].url, key);
        if (!http_get(u, q, s->p[i].size, s->p[i].size, 0, why, sizeof why)) { out("The picture could not be fetched: %s.\n", why); return 0; }
        if (!sha256_file(q, had) || strcmp(had, want)) { out("The picture is not the one it should be, so it is not shown.\n"); fs_delete(q); return 0; }
        if (!fs_rename(q, p)) { out("The picture could not be saved.\n"); return 0; }
    }
    if ((f = f_open(p, 'r'))) { r = load(f); f_close(f); }
    if (!r) { out(broke() ? "Stopped.\n" : "The picture is damaged.\n"); fs_delete(p); }
    return r;
}

/* ---- with the package list ---- */
void pics_update(int r, const char *file, const char *sha, u32 size)      /* no pictures is never worth failing over */
{
    char p[PATHN], q[PATHN], had[65], u[340], why[200]; pak(p, r);
    if (!g_pics || !file[0]) { if (fs_kind(p) == 1 && !file[0]) fs_delete(p); return; }
    if (!path_safe(file) || strlen(sha) != 64 || !size || size > 4u << 20) return;
    if (fs_kind(p) == 1 && sha256_file(p, had) && !strcmp(had, sha)) return;
    home(q, "cache/part"); fmt(u, sizeof u, "%s/%s", g_repo[r].url, file); out("%s: pictures, ", g_repo[r].id);
    if (!http_get(u, q, size, size, 0, why, sizeof why)) { out("not fetched: %s.\n", why); return; }
    if (!sha256_file(q, had) || strcmp(had, sha)) { out("not the ones its list promises, so they are left out.\n"); fs_delete(q); return; }
    if (fs_kind(p)) fs_delete(p);
    if (fs_rename(q, p)) out("%u KB of thumbnails.\n", (size + 1023) >> 10); else out("could not be saved.\n");
}
static void set(int on) { char p[PATHN]; home(p, "nopics"); g_pics = on; if (!on) fs_save(p, "no\n", 3); else if (fs_kind(p)) fs_delete(p); }
void pics_setting(void) { char p[PATHN]; g_pics = fs_kind(home(p, "nopics")) != 1; }
int c_pictures(const char *w)
{
    int r; char p[PATHN]; PicSet s;
    if (w && !cicmp(w, "OFF")) { pics_free(); set(0); for (r = 0; r < g_nrepo; r++) if (fs_kind(pak(p, r)) == 1) fs_delete(p); out("Pictures are off. None are fetched, and the thumbnails are deleted.\n"); return 0; }
    if (w && !cicmp(w, "ON")) { set(1); out("Pictures are on. Fetching the thumbnails with the package lists.\n"); return c_update(); }
    pics_load();
    if (w) { if (!pic_find(w, &s)) out("There are no pictures of %s.\n", w); for (r = 0; r < s.n; r++) out("  %u x %u, %u KB  %s\n", s.p[r].w, s.p[r].h, (s.p[r].size + 1023) >> 10, s.p[r].cap); if (s.n) out("You can see them in the window.\n"); pics_free(); return s.n ? 0 : 5; }
    { u32 n = 0; for (r = 0; r < g_nrepo; r++) if (g_pk[r].b) n += r4(g_pk[r].b + 4); out(g_pics ? "Pictures are on. There are some of %u packages.\n" : "Pictures are off.\n", n); }
    pics_free(); return 0;
}
