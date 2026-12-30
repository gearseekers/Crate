/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
/* inflate.c - unpacks .gz files (RFC 1951/1952), a piece at a time. Checks the length and CRC at the end. */
#include "core.h"
#define FB 9
typedef struct { u16 cnt[16], sym[288], fast[1 << FB]; } Tree;      /* fast: by the next 9 bits, symbol << 4 | length; 0 = a longer code */
typedef struct { File *f; u8 in[4096]; u32 ip, n; u32 bb; int bn, bad; u8 *win; u32 wp, len, crc; LhaSink sink; void *u; Tree l, d; } G;
static u32 g_tab[256];
static int byte(G *g) { if (g->ip == g->n) { i32 r = f_read(g->f, g->in, sizeof g->in); if (r <= 0) { g->bad = 1; return 0; } g->n = (u32)r; g->ip = 0; } return g->in[g->ip++]; }
static u32 bits(G *g, int n) { u32 v; while (g->bn < n) { g->bb |= (u32)byte(g) << g->bn; g->bn += 8; } v = g->bb & ((1u << n) - 1); g->bb >>= n; g->bn -= n; return v; }
u32 crc32_add(u32 c, const u8 *b, u32 n)
{
    u32 i, j; if (!g_tab[1]) for (i = 0; i < 256; i++) { u32 v = i; for (j = 0; j < 8; j++) v = v & 1 ? v >> 1 ^ 0xEDB88320u : v >> 1; g_tab[i] = v; }
    while (n--) c = c >> 8 ^ g_tab[(c ^ *b++) & 255];
    return c;
}
static void align(G *g) { g->ip -= (u32)g->bn >> 3; g->bb = 0; g->bn = 0; }      /* to the next whole byte: those read ahead go back. They are always from this buffer */
static int flush(G *g)
{
    g->crc = crc32_add(g->crc, g->win, g->wp);
    if (g->wp && !g->sink(g->u, g->win, g->wp)) { g->bad = 2; return 0; }
    g->wp = 0;
    return 1;
}
static __inline__ void put(G *g, u8 c) { g->win[g->wp++] = c; g->len++; if (g->wp == 32768) flush(g); }
static int tree(Tree *t, const u8 *len, int n)
{
    u16 at[16]; int i, left = 1;
    memset(t->cnt, 0, sizeof t->cnt);
    for (i = 0; i < n; i++) t->cnt[len[i]]++;
    t->cnt[0] = 0;
    for (i = 1; i < 16; i++) { left = left * 2 - t->cnt[i]; if (left < 0) return 0; }
    for (at[1] = 0, i = 1; i < 15; i++) at[i + 1] = (u16)(at[i] + t->cnt[i]);
    for (i = 0; i < n; i++) if (len[i]) t->sym[at[len[i]]++] = (u16)i;
    memset(t->fast, 0, sizeof t->fast);
    { u32 code = 0, r, k; int l, j = 0, c; for (l = 1; l <= FB; l++, code <<= 1) for (c = t->cnt[l]; c--; code++, j++) { for (r = 0, k = 0; k < (u32)l; k++) if (code & (1u << k)) r |= 1u << (l - 1 - (int)k); for (; r < 1u << FB; r += 1u << l) t->fast[r] = (u16)(t->sym[j] << 4 | l); } }
    return 1;
}
static int sym(G *g, const Tree *t)
{
    int code = 0, first = 0, idx = 0, l; u32 bb = g->bb;
    if (g->bn < FB && g->ip < g->n) { bb |= (u32)g->in[g->ip++] << g->bn; g->bn += 8; if (g->bn < FB && g->ip < g->n) { bb |= (u32)g->in[g->ip++] << g->bn; g->bn += 8; } g->bb = bb; }
    if ((l = t->fast[bb & ((1u << FB) - 1)]) && (l & 15) <= g->bn) { g->bb = bb >> (l & 15); g->bn -= l & 15; return l >> 4; }
    for (l = 1; l < 16; l++) {
        int c = t->cnt[l];
        if (!g->bn) { g->bb = (u32)byte(g); g->bn = 8; }               /* long codes, and the last few of a file */
        code |= (int)(g->bb & 1); g->bb >>= 1; g->bn--;
        if (code - c < first) return t->sym[idx + code - first];
        idx += c; first = (first + c) << 1; code <<= 1;
    }
    g->bad = 1;
    return 0;
}
static void block(G *g)
{
    static const u16 LB[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258}, DB[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
    static const u8 LX[29] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0}, DX[30] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
    while (!g->bad) {
        int s = sym(g, &g->l); u32 n, d;
        if (s < 256) { put(g, (u8)s); continue; }
        if (s == 256) return;
        if ((s -= 257) > 28) { g->bad = 1; return; }
        n = LB[s] + bits(g, LX[s]);
        s = sym(g, &g->d); if (s > 29) { g->bad = 1; return; }
        d = DB[s] + bits(g, DX[s]);
        if (d > g->len) { g->bad = 1; return; }
        if (g->wp >= d && g->wp + n < 32768) { u8 *o = g->win + g->wp; const u8 *q = o - d; g->wp += n; g->len += n; do *o++ = *q++; while (--n); }
        else while (n-- && !g->bad) put(g, g->win[(g->wp - d) & 32767]);
    }
}
static void dyn(G *g)
{
    static const u8 O[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15}; u8 len[320]; int nl = (int)bits(g, 5) + 257, nd = (int)bits(g, 5) + 1, nc = (int)bits(g, 4) + 4, i;
    if (nl > 286 || nd > 30) { g->bad = 1; return; }
    memset(len, 0, sizeof len);
    for (i = 0; i < nc; i++) len[O[i]] = (u8)bits(g, 3);
    if (!tree(&g->l, len, 19)) { g->bad = 1; return; }
    for (i = 0; i < nl + nd && !g->bad;) {
        int s = sym(g, &g->l), v = 0, n;
        if (s < 16) { len[i++] = (u8)s; continue; }
        if (s == 16) { if (!i) { g->bad = 1; return; } v = len[i - 1]; n = 3 + (int)bits(g, 2); } else n = s == 17 ? 3 + (int)bits(g, 3) : 11 + (int)bits(g, 7);
        if (i + n > nl + nd) { g->bad = 1; return; }
        while (n--) len[i++] = (u8)v;
    }
    if (g->bad || !len[256] || !tree(&g->d, len + nl, nd) || !tree(&g->l, len, nl)) { g->bad = 1; return; }
    block(g);
}
static int blocks(G *g)
{
    int last = 0; u32 i;
    while (!last && !g->bad) {
        last = (int)bits(g, 1);
        switch (bits(g, 2)) {
        case 0: { u32 n; align(g); n = (u32)byte(g); n |= (u32)byte(g) << 8; i = (u32)byte(g); i |= (u32)byte(g) << 8; if ((n ^ i) != 0xffff) { g->bad = 1; break; } while (n-- && !g->bad) put(g, (u8)byte(g)); break; }
        case 1: { u8 len[288]; for (i = 0; i < 288; i++) len[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8; tree(&g->l, len, 288); for (i = 0; i < 30; i++) len[i] = 5; tree(&g->d, len, 30); block(g); break; }
        case 2: dyn(g); break;
        default: g->bad = 1;
        }
    }
    return !g->bad && flush(g);
}
static G *start(File *f, LhaSink sink, void *u) { G *g = xalloc(sizeof *g); g->f = f; g->sink = sink; g->u = u; g->crc = 0xffffffffu; g->win = xalloc(32768); return g; }
int inflate(File *f, LhaSink sink, void *u, u32 *len, u32 *crc) { G *g = start(f, sink, u); int ok = blocks(g); *len = g->len; *crc = ~g->crc; xfree(g->win); xfree(g); return ok; }
int gunzip(File *f, LhaSink sink, void *u)
{
    G *g = start(f, sink, u); int fl, ok = 0; u32 i;
    if (byte(g) != 0x1f || byte(g) != 0x8b || byte(g) != 8) goto end;
    fl = byte(g); for (i = 0; i < 6; i++) byte(g);
    if (fl & 4) { i = (u32)byte(g); i |= (u32)byte(g) << 8; while (i-- && !g->bad) byte(g); }
    if (fl & 8) while (byte(g) && !g->bad) ;
    if (fl & 16) while (byte(g) && !g->bad) ;
    if (fl & 2) { byte(g); byte(g); }
    if (blocks(g)) {
        u32 c = 0, n = 0; align(g);
        for (i = 0; i < 4; i++) c |= (u32)byte(g) << (8 * i);
        for (i = 0; i < 4; i++) n |= (u32)byte(g) << (8 * i);
        ok = !g->bad && c == ~g->crc && n == g->len;
    }
end:
    xfree(g->win); xfree(g);
    return ok;
}
