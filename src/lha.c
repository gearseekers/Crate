/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
/* lha.c - reads .lha/.lzh archives: header levels 0-2, methods lh0 lh1 lh4 lh5 lh6 lh7 lhd.
 * Everything in the archive is untrusted; all reads and table indexes are bounded. */
#include "core.h"
static u16 g_crc[256];
static void crc_init(void) { u32 i, j; for (i = 0; i < 256; i++) { u32 c = i; for (j = 0; j < 8; j++) c = c & 1 ? c >> 1 ^ 0xA001 : c >> 1; g_crc[i] = (u16)c; } }
static u16 crc_add(u16 c, const u8 *p, u32 n) { while (n--) c = (u16)(c >> 8 ^ g_crc[(c ^ *p++) & 255]); return c; }
int crc_file(const char *path, u32 *size, u16 *crc)        /* what an archive would say of this file */
{
    File *f = f_open(path, 'r'); u8 *b; i32 n; if (!f) return 0;
    if (!g_crc[1]) crc_init();
    b = xalloc(16384); *size = 0; *crc = 0; while ((n = f_read(f, b, 16384)) > 0) { *crc = crc_add(*crc, b, (u32)n); *size += (u32)n; }
    xfree(b); f_close(f); return n == 0;
}
static u32 g2(const u8 *p) { return p[0] | (u32)p[1] << 8; }
static u32 g4(const u8 *p) { return g2(p) | g2(p + 2) << 16; }

void lha_free(Lha *a)
{
    u32 i;
    for (i = 0; i < a->n; i++) { xfree(a->e[i].name); xfree(a->e[i].comment); }
    xfree(a->e); a->e = 0; a->n = a->cap = 0;
}
static int zip_open(Lha *a, File *f);
static int no(Lha *a, const char *w) { scpy(a->why, sizeof a->why, tr(w)); return 0; }
int lha_open(Lha *a, File *f)
{
    u32 pos = 0, end = f_size(f); u8 *h = xalloc(65536 + 4); int rc = 0;
    memset(a, 0, sizeof *a);
    if (!g_crc[1]) crc_init();
    if (end >= 22 && f_read(f, h, 4) == 4 && h[0] == 'P' && h[1] == 'K' && (h[2] == 3 || h[2] == 5)) { xfree(h); return zip_open(a, f); }
    if (!f_seek(f, 0)) { xfree(h); no(a, "the archive cannot be read"); return 0; }
    for (;;) {
        char name[512], dir[512], comm[80]; u32 hs, lvl, ext, i, sum, nl; LhaEnt e; int unixdir = 0;
        memset(&e, 0, sizeof e); name[0] = dir[0] = comm[0] = 0;
        if (pos >= end) { if (!a->n) { no(a, "the file is empty"); goto done; } break; }   /* no end marker: common, fine */
        if (!f_seek(f, pos) || f_read(f, h, 2) != 2 ) { if (a->n) break; no(a, "the file is too short"); goto done; }
        if (!h[0] && !(h[1] && a->n == 0)) { if (!a->n) { no(a, "not an LHA archive"); goto done; } break; }
        if (f_read(f, h + 2, 20) != 20) { if (a->n && !h[0]) break; no(a, "a file header is cut short"); goto done; }
        if (h[2] != '-' || h[6] != '-' || h[3] != 'l') { no(a, a->n ? "the archive is damaged between files" : "not an LHA archive"); goto done; }
        lvl = h[20];
        if (lvl > 2) { no(a, "it uses an archive header type that is not supported"); goto done; }
        hs = lvl == 2 ? g2(h) : (u32)h[0] + 2;
        if (hs < (lvl == 2 ? 26u : 24u) || pos + hs > end) { no(a, "a file header is cut short"); goto done; }
        if (f_read(f, h + 22, hs - 22) != (i32)(hs - 22)) { no(a, "a file header is cut short"); goto done; }
        if (h[4] == 'h' && h[5] == 'd') { e.method = 255; e.dir = 1; }
        else if (h[4] == 'h' && ((h[5] >= '4' && h[5] <= '7') || h[5] == '0' || h[5] == '1')) e.method = (u8)(h[5] - '0');
        else if (h[4] == 'z' && h[5] == '4') e.method = 0;
        else { fmt(a->why, sizeof a->why, T("it uses compression method %c%c%c, which is not supported"), h[3], h[4], h[5]); goto done; }
        e.csize = g4(h + 7); e.size = g4(h + 11);
        if (lvl < 2) {
            for (sum = 0, i = 2; i < hs; i++) sum += h[i];
            if ((u8)sum != h[1]) { no(a, "a file header fails its checksum"); goto done; }
            nl = h[21];
            if (22 + nl + 2 > hs) { no(a, "a file header is damaged"); goto done; }
            for (i = 0; i < nl && h[22 + i]; i++) name[i] = (char)(h[22 + i] == '\\' || h[22 + i] == 0xff ? '/' : h[22 + i]);
            name[i] = 0;
            if (i + 1 < nl) { u32 k = nl - i - 1; if (k > 79) k = 79; memcpy(comm, h + 23 + i, k); comm[k] = 0; }   /* Amiga LhA keeps comments here */
            e.crc = (u16)g2(h + 22 + nl);
            i = 24 + nl;
            if (i >= hs || h[i] == 'A') { e.attr = h[19]; e.has_attr = lvl == 0 || h[19] != 0x20; }
        } else { e.crc = (u16)g2(h + 21); if (h[23] == 'A') { e.attr = 0; } i = 24; }
        pos += hs;
        if (lvl == 1 || lvl == 2) {                 /* extended headers */
            u32 at = lvl == 2 ? 24 : 0, used = 0; u8 *x = lvl == 2 ? h : 0;
            ext = lvl == 2 ? g2(h + 24) : g2(h + hs - 2);
            for (i = 0; ext && i < 64; i++) {
                const u8 *b; u32 n;
                if (ext < 3) { no(a, "a file header is damaged"); goto done; }
                if (x) { at += 2; if (at + ext > hs) { no(a, "a file header is damaged"); goto done; } b = h + at; at += ext - 2; }
                else {
                    if (pos + ext > end || !f_seek(f, pos) || f_read(f, h + 1024, ext) != (i32)ext) { no(a, "a file header is cut short"); goto done; }
                    b = h + 1024; pos += ext; used += ext;
                }
                n = ext - 3;
                if (b[0] == 1 && n < sizeof name) { u32 k; for (k = 0; k < n && b[1 + k]; k++) name[k] = (char)b[1 + k]; name[k] = 0; }
                else if (b[0] == 2 && n < sizeof dir) { u32 k; for (k = 0; k < n; k++) dir[k] = (char)(b[1 + k] == 0xff ? '/' : b[1 + k]); dir[k] = 0; }
                else if ((b[0] == 0x3f || b[0] == 0x71) && n < sizeof comm) { memcpy(comm, b + 1, n); comm[n] = 0; }
                else if (b[0] == 0x50 && n >= 2 && (g2(b + 1) & 0170000) == 0120000) { no(a, "it contains links, which are not supported"); goto done; }
                else if (b[0] == 0x42) { no(a, "it holds files over 4 GB"); goto done; }
                if (b[0] == 2) unixdir = 1;
                ext = g2(b + 1 + n);
            }
            if (lvl == 1) { if (used > e.csize) { no(a, "a file header is damaged"); goto done; } e.csize -= used; }
        }
        (void)unixdir;
        { char full[800]; u32 k, l;
          k = strlen(dir);
          if (fmt(full, sizeof full, "%s%s%s", dir, k && dir[k - 1] != '/' && name[0] ? "/" : "", name) < 0) { no(a, "a file name is too long"); goto done; }
          l = strlen(full);
          while (l && full[l - 1] == '/') { full[--l] = 0; e.dir = 1; }
          if (!strncmp(full, "./", 2)) { memmove(full, full + 2, l - 1); }
          if (e.csize > end - pos) { no(a, "the archive is cut short"); goto done; }
          e.off = pos; pos += e.csize;
          if (!full[0] && e.dir) continue;
          if (!path_safe(full)) { for (k = 0; full[k]; k++) if ((u8)full[k] < 32 || ((u8)full[k] > 126 && (u8)full[k] < 160)) full[k] = '?'; full[60] = 0; fmt(a->why, sizeof a->why, T("it contains an unsafe file name (%s)"), full); goto done; }
          e.name = xstrdup(full); if (comm[0]) e.comment = xstrdup(comm);
        }
        if (a->n == a->cap) { a->cap = a->cap ? a->cap * 2 : 64; a->e = xrealloc(a->e, a->cap * sizeof *a->e); }
        a->e[a->n++] = e;
        if (a->n > 20000) { no(a, "it holds more than 20000 files"); goto done; }
    }
    rc = 1;
done:
    xfree(h);
    if (!rc) lha_free(a);
    return rc;
}

/* ---- .zip: the list of files is at the end, and each points at its data ---- */
static u32 z2(const u8 *b) { return b[0] | (u32)b[1] << 8; }
static u32 z4(const u8 *b) { return z2(b) | z2(b + 2) << 16; }
static int zip_open(Lha *a, File *f)
{
    u32 end = f_size(f), n = end < 65557 ? end : 65557, i, at, num, sz, k; u8 *b = xalloc(n + 1), *c = 0; int rc = 0;
    if (n < 22 || !f_seek(f, end - n) || f_read(f, b, n) != (i32)n) { no(a, "the archive is cut short"); goto done; }
    for (i = n - 22 + 1; i-- > 0;) if (z4(b + i) == 0x06054b50) break;
    if (i > n) { no(a, "the archive is cut short"); goto done; }
    num = z2(b + i + 10); sz = z4(b + i + 12); at = z4(b + i + 16);
    if (at == 0xffffffffu || num == 0xffff) { no(a, "it is a kind of .zip that is not supported"); goto done; }
    if (at > end || sz > end - at || sz > 4u << 20) { no(a, "the archive is damaged"); goto done; }
    c = xalloc(sz + 1); if (!f_seek(f, at) || f_read(f, c, sz) != (i32)sz) { no(a, "the archive cannot be read"); goto done; }
    for (i = 0, k = 0; k < num; k++) {
        const u8 *h = c + i; u32 nl, xl, cl, fl, m, q, o; LhaEnt e; char full[800]; u8 loc[30]; memset(&e, 0, sizeof e);
        if (i + 46 > sz || z4(h) != 0x02014b50) { no(a, "the archive is damaged"); goto done; }
        fl = z2(h + 8); m = z2(h + 10); nl = z2(h + 28); xl = z2(h + 30); cl = z2(h + 32); if (i + 46 + nl + xl + cl > sz) { no(a, "the archive is damaged"); goto done; }
        i += 46 + nl + xl + cl;
        if (nl >= sizeof full - 1) { no(a, "a file name is too long"); goto done; }
        for (q = o = 0; q < nl; q++) {                    /* accents: the Amiga's own where it has them */
            u8 ch = h[46 + q]; if (ch == '\\') ch = '/';
            if ((fl & 0x800) && ch >= 0xc0 && q + 1 < nl) { if (ch <= 0xc3) { ch = (u8)((ch & 3) << 6 | (h[47 + q] & 63)); q++; } else { q += ch >= 0xf0 ? 3 : ch >= 0xe0 ? 2 : 1; ch = '_'; } }
            full[o++] = (char)ch;
        }
        full[o] = 0; while (o && full[o - 1] == '/') { full[--o] = 0; e.dir = 1; }
        if (!strncmp(full, "./", 2)) memmove(full, full + 2, o - 1);
        if (!full[0] || !cincmp(full, "__MACOSX", 8)) continue;      /* what a Mac adds */
        { const char *l = strrchr(full, '/'); l = l ? l + 1 : full; if (!strncmp(l, "._", 2) || !strcmp(l, ".DS_Store")) continue; }
        if (!path_safe(full)) { for (q = 0; full[q]; q++) if ((u8)full[q] < 32 || ((u8)full[q] > 126 && (u8)full[q] < 160)) full[q] = '?'; full[60] = 0; fmt(a->why, sizeof a->why, T("it contains an unsafe file name (%s)"), full); goto done; }
        if (h[5] == 3 && (z2(h + 40) & 0170000) == 0120000) { no(a, "it contains links, which are not supported"); goto done; }
        if (fl & 1) { no(a, "it is locked with a password"); goto done; }
        if (!e.dir && m && m != 8) { fmt(a->why, sizeof a->why, T("it uses compression method %u, which is not supported"), m); goto done; }
        e.zip = 1; e.method = (u8)m; e.crc32 = z4(h + 16); e.csize = z4(h + 20); e.size = z4(h + 24); o = z4(h + 42);
        if (!e.dir) {
            if (o > end - 30 || !f_seek(f, o) || f_read(f, loc, 30) != 30 || z4(loc) != 0x04034b50) { no(a, "the archive is damaged"); goto done; }
            e.off = o + 30 + z2(loc + 26) + z2(loc + 28); if (e.off > end || e.csize > end - e.off) { no(a, "the archive is cut short"); goto done; }
        }
        e.name = xstrdup(full);
        if (a->n == a->cap) { a->cap = a->cap ? a->cap * 2 : 64; a->e = xrealloc(a->e, a->cap * sizeof *a->e); }
        a->e[a->n++] = e; if (a->n > 20000) { no(a, "it holds more than 20000 files"); goto done; }
    }
    if (!a->n) { no(a, "the archive is empty"); goto done; }
    rc = 1;
done:
    xfree(b); xfree(c); if (!rc) lha_free(a);
    return rc;
}
typedef struct { LhaSink sink; void *u; u32 left; } Cap;      /* never more than was promised */
static int cap_wr(void *u, const u8 *b, u32 n) { Cap *c = u; if (n > c->left) return 0; c->left -= n; return c->sink(c->u, b, n); }
static int zip_unpack(File *f, const LhaEnt *e, LhaSink sink, void *u)
{
    Cap c; u32 len = 0, crc = 0, left = e->csize; int ok; c.sink = sink; c.u = u; c.left = e->size;
    if (e->method) return inflate(f, cap_wr, &c, &len, &crc) && len == e->size && crc == e->crc32;
    { u8 *b = xalloc(16384); crc = 0xffffffffu; ok = e->csize == e->size;
      while (ok && left) { i32 n = f_read(f, b, left < 16384 ? left : 16384); if (n <= 0 || !cap_wr(&c, b, (u32)n)) { ok = 0; break; } crc = crc32_add(crc, b, (u32)n); left -= (u32)n; }
      xfree(b); return ok && ~crc == e->crc32; }
}

int lha_raw(Lha *a, File *f, const char *name)
{
    LhaEnt *e; u8 *b = xalloc(16384); i32 n; u16 c = 0; u32 s = f_size(f);
    memset(a, 0, sizeof *a); if (!g_crc[1]) crc_init();
    while ((n = f_read(f, b, 16384)) > 0) c = crc_add(c, b, (u32)n);
    xfree(b);
    if (n < 0 || !path_safe(name)) return no(a, "it cannot be read");
    a->e = xalloc(sizeof *a->e); a->n = a->cap = 1; e = a->e; memset(e, 0, sizeof *e);
    e->name = xstrdup(name); e->csize = e->size = s; e->crc = c;
    return 1;
}

/* ---- unpacking ---- */
#define MAXL 20                                           /* LHA stops at 16; DMS now and then goes further */
typedef struct { u32 first[MAXL + 1]; u16 cnt[MAXL + 1], idx[MAXL + 1]; u16 *sym; u16 fast[512]; u16 one; } Huff;   /* canonical code, 9-bit shortcut */
typedef struct {
    File *f; u32 left; u8 in[4096]; u32 ip, in_n;
    u32 bb; int bn; u32 over; int bad;
    u8 *win; u32 mask, wp, flushed, todo; u16 crc; LhaSink sink; void *u;
    Huff c, p; u16 csym[510], psym[32];
    u16 *freq, *son, *prnt;
} D;
static int byte(D *d)
{
    if (d->ip == d->in_n) {
        u32 n = d->left < sizeof d->in ? d->left : sizeof d->in; i32 r;
        if (!n) { if (++d->over > 8) d->bad = 1; return 0; }
        r = f_read(d->f, d->in, n);
        if (r <= 0) { d->bad = 1; return 0; }
        d->left -= (u32)r; d->in_n = (u32)r; d->ip = 0;
    }
    return d->in[d->ip++];
}
static void need(D *d, int n) { while (d->bn < n) { d->bb |= (u32)byte(d) << (24 - d->bn); d->bn += 8; } }
static u32 bits(D *d, int n) { u32 v; if (!n) return 0; need(d, n); v = d->bb >> (32 - n); d->bb <<= n; d->bn -= n; return v; }
static int emit_win(D *d, u32 upto)
{
    u32 n = upto - d->flushed;
    if (!n) return 1;
    d->crc = crc_add(d->crc, d->win + d->flushed, n);
    if (!d->sink(d->u, d->win + d->flushed, n)) { d->bad = 2; return 0; }
    d->flushed = upto;
    return 1;
}
static __inline__ void put(D *d, u8 c)
{
    d->win[d->wp++] = c; d->todo--;
    if (d->wp > d->mask) { emit_win(d, d->wp); d->wp = d->flushed = 0; }
}
static void copy(D *d, u32 dist, u32 len)
{
    u32 s = (d->wp - dist) & d->mask;
    if (len > d->todo) { d->bad = 1; return; }
    while (len--) { put(d, d->win[s]); s = (s + 1) & d->mask; }
}
static int huff(Huff *h, u16 *sym, const u8 *len, int n)
{
    u32 code = 0, k = 0, i, l;
    h->sym = sym; h->one = 0xffff;
    memset(h->cnt, 0, sizeof h->cnt);
    for (i = 0; i < (u32)n; i++) { if (len[i] > MAXL) return 0; h->cnt[len[i]]++; }
    h->cnt[0] = 0;
    for (l = 1; l <= MAXL; l++) { h->first[l] = code; h->idx[l] = (u16)k; code += h->cnt[l]; k += h->cnt[l]; if (code > (1u << l)) return 0; if (l < MAXL) code <<= 1; }
    if (code != 1u << MAXL) return 0;                  /* must be a complete code */
    { u16 at[MAXL + 1]; memcpy(at, h->idx, sizeof at); for (i = 0; i < (u32)n; i++) if (len[i]) sym[at[len[i]]++] = (u16)i; }
    memset(h->fast, 0, sizeof h->fast);
    for (l = 1; l <= 9; l++) for (i = 0; i < h->cnt[l]; i++) {
        u32 a = (u32)(h->first[l] + i) << (9 - l), m = 1u << (9 - l); u16 v = (u16)(sym[h->idx[l] + i] << 4 | l);
        while (m--) h->fast[a++] = v;
    }
    return 1;
}
static void huff_one(Huff *h, u32 s) { h->one = (u16)s; }
static u32 sym(D *d, Huff *h)
{
    u32 v, l;
    if (h->one != 0xffff) return h->one;
    need(d, 16);
    v = h->fast[d->bb >> 23];
    if (v) { l = v & 15; d->bb <<= l; d->bn -= (int)l; return v >> 4; }
    if (d->bn < MAXL) need(d, MAXL);
    for (l = 10; l <= MAXL; l++) {
        u32 c = d->bb >> (32 - l);
        if (c >= h->first[l] && c - h->first[l] < h->cnt[l]) { d->bb <<= l; d->bn -= (int)l; return h->sym[h->idx[l] + c - h->first[l]]; }
    }
    d->bad = 1;
    return 0;
}
static int plens(D *d, int nn, int nb, int special)
{
    u8 len[32]; int n = (int)bits(d, nb), i = 0;
    memset(len, 0, sizeof len);
    if (!n) { u32 s = bits(d, nb); if (s >= (u32)nn) return 0; huff_one(&d->p, s); return 1; }
    if (n > nn) return 0;
    while (i < n && !d->bad) {
        u32 c = bits(d, 3);
        if (c == 7) while (bits(d, 1)) if (++c > 16) return 0;
        len[i++] = (u8)c;
        if (i == special) { c = bits(d, 2); while (c--) { if (i >= nn) return 0; len[i++] = 0; } }
    }
    return !d->bad && huff(&d->p, d->psym, len, nn);
}
static int clens(D *d)
{
    u8 len[510]; int n = (int)bits(d, 9), i = 0;
    memset(len, 0, sizeof len);
    if (!n) { u32 s = bits(d, 9); if (s >= 510) return 0; huff_one(&d->c, s); return 1; }
    if (n > 510) return 0;
    while (i < n && !d->bad) {
        u32 c = sym(d, &d->p);
        if (c <= 2) { c = !c ? 1 : c == 1 ? bits(d, 4) + 3 : bits(d, 9) + 20; if (i + (int)c > 510) return 0; i += (int)c; }
        else len[i++] = (u8)(c - 2);
    }
    return !d->bad && huff(&d->c, d->csym, len, 510);
}
static void lh5(D *d, int m)
{
    int np = m == 7 ? 17 : m == 6 ? 16 : 14, pb = m >= 6 ? 5 : 4; u32 blk = 0;
    while (d->todo && !d->bad) {
        u32 c;
        if (!blk) {
            blk = bits(d, 16); if (!blk) blk = 65536;
            if (!plens(d, 19, 5, 3) || !clens(d) || !plens(d, np, pb, -1)) { d->bad = 1; return; }
        }
        blk--;
        c = sym(d, &d->c);
        if (c < 256) put(d, (u8)c);
        else { u32 p = sym(d, &d->p); if (p > 1) p = (1u << (p - 1)) + bits(d, (int)p - 1); copy(d, p + 1, c - 253); }
    }
}
/* lh1: LZHUF with an adaptive tree for characters and a fixed one for positions */
#define NC1 314
#define T1 (NC1 * 2 - 1)
#define R1 (T1 - 1)
static void rebuild(D *d)
{
    int i, j, k;
    for (i = j = 0; i < T1; i++) if (d->son[i] >= T1) { d->freq[j] = (u16)((d->freq[i] + 1) / 2); d->son[j++] = d->son[i]; }
    for (i = 0, j = NC1; j < T1; i += 2, j++) {
        u32 f = (u32)d->freq[i] + d->freq[i + 1];
        for (k = j - 1; f < d->freq[k]; k--) ;
        k++;
        memmove(d->freq + k + 1, d->freq + k, (size_t)(j - k) * 2); d->freq[k] = (u16)f;
        memmove(d->son + k + 1, d->son + k, (size_t)(j - k) * 2); d->son[k] = (u16)i;
    }
    for (i = 0; i < T1; i++) { k = d->son[i]; d->prnt[k] = (u16)i; if (k < T1) d->prnt[k + 1] = (u16)i; }
}
static void bump(D *d, int c)
{
    if (d->freq[R1] == 0x8000) rebuild(d);
    c = d->prnt[c + T1];
    do {
        int k = ++d->freq[c], l = c + 1;
        if (k > d->freq[l]) {
            int i, j;
            while (k > d->freq[l + 1]) l++;
            d->freq[c] = d->freq[l]; d->freq[l] = (u16)k;
            i = d->son[c]; d->prnt[i] = (u16)l; if (i < T1) d->prnt[i + 1] = (u16)l;
            j = d->son[l]; d->son[l] = (u16)i;
            d->prnt[j] = (u16)c; if (j < T1) d->prnt[j + 1] = (u16)c;
            d->son[c] = (u16)j; c = l;
        }
        c = d->prnt[c];
    } while (c);
}
static void lh1(D *d)
{
    u8 len[64]; int i, j;
    for (i = 0; i < 64; i++) len[i] = i < 1 ? 3 : i < 4 ? 4 : i < 12 ? 5 : i < 24 ? 6 : i < 48 ? 7 : 8;
    huff(&d->p, d->csym, len, 64);
    d->freq = xalloc((T1 + 1) * 2); d->son = xalloc(T1 * 2); d->prnt = xalloc((T1 + NC1) * 2);
    for (i = 0; i < NC1; i++) { d->freq[i] = 1; d->son[i] = (u16)(i + T1); d->prnt[i + T1] = (u16)i; }
    for (i = 0, j = NC1; j <= R1; i += 2, j++) { d->freq[j] = (u16)(d->freq[i] + d->freq[i + 1]); d->son[j] = (u16)i; d->prnt[i] = d->prnt[i + 1] = (u16)j; }
    d->freq[T1] = 0xffff; d->prnt[R1] = 0;
    while (d->todo && !d->bad) {
        int c = d->son[R1];
        while (c < T1) c = d->son[c + (int)bits(d, 1)];
        c -= T1; bump(d, c);
        if (c < 256) put(d, (u8)c);
        else { u32 p = sym(d, &d->p) << 6; p |= bits(d, 6); copy(d, p + 1, (u32)c - 253); }
    }
    xfree(d->freq); xfree(d->son); xfree(d->prnt);
}
int lha_unpack(File *f, const LhaEnt *e, LhaSink sink, void *u)
{
    D *d; int ok; u32 w = 4096;
    if (e->dir) return 1;
    if (!f_seek(f, e->off)) return 0;
    if (e->zip == 2) return adf_unpack(f, e, sink, u);
    if (e->zip) return zip_unpack(f, e, sink, u);
    d = xalloc(sizeof *d); d->f = f; d->left = e->csize; d->todo = e->size; d->sink = sink; d->u = u;
    if (!e->method) {
        if (e->csize != e->size) d->bad = 1;
        while (d->todo && !d->bad) {
            i32 n = f_read(f, d->in, d->todo < sizeof d->in ? d->todo : sizeof d->in);
            if (n <= 0) { d->bad = 1; break; }
            d->crc = crc_add(d->crc, d->in, (u32)n); d->todo -= (u32)n;
            if (!sink(u, d->in, (u32)n)) d->bad = 2;
        }
    } else {
        if (e->method >= 5) w = e->method == 5 ? 8192 : e->method == 6 ? 32768 : 65536;
        d->win = xalloc(w); memset(d->win, ' ', w); d->mask = w - 1;
        if (e->method == 1) lh1(d); else lh5(d, e->method);
        if (!d->bad) emit_win(d, d->wp);
        xfree(d->win);
    }
    ok = !d->bad && !d->todo && d->crc == e->crc;
    xfree(d);
    return ok;
}

/* ---- .dms: a floppy, packed track by track ----
 * After xDMS by Andre Rodrigues de la Rocha, which is in the public domain. "Deep" is lh1's adaptive tree with wider
 * positions, "heavy" is lh4 and lh5 whose tables may be left out when they are the ones of the track before. */
#define TRK 32000
typedef struct { D d; u8 win[16384], a[TRK], b[TRK + 400]; u16 at[4], fsym[64], freq[T1 + 1], son[T1], prnt[T1 + NC1]; Huff fix; int deep, np; u32 last; } Dms;
static void dms_fresh(Dms *m) { m->at[0] = 251; m->at[1] = 0x3fbe; m->at[2] = 0x3fc4; m->at[3] = 0; m->deep = 0; memset(m->win, 0, sizeof m->win); }
static int dms_rle(const u8 *i, u32 in, u8 *o, u32 n)
{
    const u8 *ie = i + in; u8 *oe = o + n;
    while (o < oe) {
        u32 k; u8 c; if (i >= ie) return 0;
        if ((c = *i++) != 0x90) { *o++ = c; continue; }
        if (i >= ie) return 0;
        if (!(k = *i++)) { *o++ = c; continue; }
        if (i >= ie) return 0;
        c = *i++; if (k == 255) { if (ie - i < 2) return 0; k = (u32)i[0] << 8 | i[1]; i += 2; }
        if (k > (u32)(oe - o)) return 0;
        memset(o, c, k); o += k;
    }
    return 1;
}
static u32 dms_pos(Dms *m) { u32 p = sym(&m->d, &m->fix) << 8; return p | bits(&m->d, 8); }
static int dms_track(Dms *m, int mode, int flags, u32 mid, u32 n)      /* the packed track is read from d.f; the result ends up in m->a */
{
    D *d = &m->d; u8 *o = m->b, *e = m->b + mid; u16 at; u32 mask; int w = mode < 5 ? mode - 2 : 3, i;
    if (mode < 2) {                                        /* as it is, or only runs */
        u32 k = d->left; if (k > TRK || f_read(d->f, m->b, k) != (i32)k) return 0;
        if (mode) return dms_rle(m->b, k, m->a, n);
        if (k < n) return 0;
        memcpy(m->a, m->b, n); return 1;
    }
    at = m->at[w]; mask = mode == 2 ? 255 : mode < 5 ? 16383 : mode == 5 ? 4095 : 8191;
    if (mode == 4 && !m->deep) {
        int j; for (i = 0; i < NC1; i++) { d->freq[i] = 1; d->son[i] = (u16)(i + T1); d->prnt[i + T1] = (u16)i; }
        for (i = 0, j = NC1; j <= R1; i += 2, j++) { d->freq[j] = (u16)(d->freq[i] + d->freq[i + 1]); d->son[j] = (u16)i; d->prnt[i] = d->prnt[i + 1] = (u16)j; }
        d->freq[T1] = 0xffff; d->prnt[R1] = 0; m->deep = 1;
    }
    if (mode >= 5 && (flags & 2)) {
        u8 len[510]; int k; memset(len, 0, sizeof len); m->np = mode == 6 ? 15 : 14;
        if ((k = (int)bits(d, 9))) { if (k > 510) return 0; for (i = 0; i < k; i++) len[i] = (u8)bits(d, 5); if (!huff(&d->c, d->csym, len, 510)) return 0; } else { u32 s = bits(d, 9); if (s >= 510) return 0; huff_one(&d->c, s); }
        memset(len, 0, 32); if ((k = (int)bits(d, 5))) { if (k > m->np) return 0; for (i = 0; i < k; i++) len[i] = (u8)bits(d, 4); if (!huff(&d->p, d->psym, len, m->np)) return 0; } else { u32 s = bits(d, 5); if (s >= (u32)m->np) return 0; huff_one(&d->p, s); }
    }
    if (mode >= 5 && !m->np) return 0;
    while (o < e && !d->bad) {
        u32 c, len, p;
        if (mode == 4) { c = d->son[R1]; while (c < T1) c = d->son[c + bits(d, 1)]; c -= T1; bump(d, (int)c); len = c - 253; }
        else if (mode >= 5) { c = sym(d, &d->c); len = c - 253; }
        else { c = bits(d, 1) ? bits(d, 8) : 256; len = 0; }
        if (c < 256) { *o++ = m->win[at++ & mask] = (u8)c; continue; }
        if (mode == 2) { len = bits(d, 2) + 2; p = bits(d, 8); }
        else if (mode == 3) { len = sym(d, &m->fix) + 3; p = dms_pos(m); }
        else if (mode == 4) p = dms_pos(m);
        else { p = sym(d, &d->p); if (p != (u32)m->np - 1) { if (p > 1) p = (1u << (p - 1)) | bits(d, (int)p - 1); m->last = p; } p = m->last; }
        p = at - p - 1;
        while (len--) { *o++ = m->win[at++ & mask] = m->win[p++ & mask]; }      /* the last one of a track may run past its end, by less than b has to spare */
    }
    if (d->bad) return 0;
    m->at[w] = mode == 2 ? (u16)((at + 5) & 255) : mode == 3 ? (u16)((at + 66) & 16383) : mode == 4 ? (u16)((at + 60) & 16383) : at;
    if (mode < 5 || (flags & 4)) return dms_rle(m->b, mid, m->a, n);
    if (mid < n) return 0;
    memcpy(m->a, m->b, n); return 1;
}
int dms_open(File *f, File *to, char *why, u32 wn)         /* the floppy it holds goes to `to` */
{
    Dms *m; D *d; u8 h[56]; u32 pos = 56, end = f_size(f), track = 0, nt = 0, tl = 0; int i, rc = 0;
#define BAD(w) do { scpy(why, wn, w); goto done; } while (0)
    m = xalloc(sizeof *m); d = &m->d; d->f = f; d->freq = m->freq; d->son = m->son; d->prnt = m->prnt; if (!g_crc[1]) crc_init();
    if (!f_seek(f, 0) || f_read(f, h, 56) != 56 || memcmp(h, "DMS!", 4)) BAD("it is not a DMS file");
    if (crc_add(0, h + 4, 50) != ((u32)h[54] << 8 | h[55])) BAD("the file is damaged");
    if (h[11] & 2) BAD("it is locked with a password");
    if (h[11] & 32 || ((u32)h[50] << 8 | h[51]) == 7) BAD("it is not an Amiga floppy");
    { u8 len[64]; for (i = 0; i < 64; i++) len[i] = i < 1 ? 3 : i < 4 ? 4 : i < 12 ? 5 : i < 24 ? 6 : i < 48 ? 7 : 8; huff(&m->fix, m->fsym, len, 64); }
    dms_fresh(m);
    while (pos + 20 <= end && !broke()) {
        u32 no_, pk, mid, n, k, sum; int fl, mode;
        if (!f_seek(f, pos) || f_read(f, h, 20) != 20 || h[0] != 'T' || h[1] != 'R') break;      /* some have a text after the last track */
        if (crc_add(0, h, 18) != ((u32)h[18] << 8 | h[19])) BAD("the file is damaged");
        no_ = (u32)h[2] << 8 | h[3]; pk = (u32)h[6] << 8 | h[7]; mid = (u32)h[8] << 8 | h[9]; n = (u32)h[10] << 8 | h[11]; fl = h[12]; mode = h[13]; pos += 20;
        if (pk > TRK || mid > TRK || n > TRK || mode > 6) BAD("the file is damaged");
        if (pk > end - pos) BAD("the file is cut short");
        if (f_read(f, m->b, pk) != (i32)pk || crc_add(0, m->b, pk) != ((u32)h[16] << 8 | h[17])) BAD("the file is damaged");
        if (no_ < 80 && n > 2048) {                        /* anything else is a greeting */
            if (!tl) tl = n;
            if (no_ < track || n != tl) BAD("its tracks are not in order");
            memset(m->a, 0, tl); for (; track < no_; track++) if (!f_write(to, m->a, tl)) BAD("the disk is full");
            f_seek(f, pos); d->left = pk; d->ip = d->in_n = 0; d->bb = 0; d->bn = 0; d->over = 0; d->bad = 0;
            if (!dms_track(m, mode, fl, mid, n)) BAD("the file is damaged");
            for (sum = k = 0; k < n; k++) sum += m->a[k];
            if ((sum & 0xffff) != ((u32)h[14] << 8 | h[15])) BAD("the file is damaged");
            if (!f_write(to, m->a, n)) BAD("the disk is full");
            track++; nt++; if (!(fl & 1)) dms_fresh(m);
        }
        pos += pk;
    }
    if (broke()) BAD("stopped");
    if (!nt) BAD("there is no floppy in it");
    memset(m->a, 0, tl); for (; track < 80; track++) if (!f_write(to, m->a, tl)) BAD("the disk is full");
    rc = 1;
done:
#undef BAD
    xfree(m); return rc;
}
