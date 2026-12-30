/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
/* ed25519.c - signature checking (RFC 8032), written around the 68000's 16x16 multiply.
 * Numbers are sixteen 16-bit limbs, lowest first, kept below 2^256 and folded with 2^256 = 38 (mod p).
 * Only public data passes through here, so nothing needs to run in constant time. */
#include "core.h"
typedef u16 F[16];
typedef struct { F x, y, z, t; } P;
static const F D  = {0x78a3,0x1359,0x4dca,0x75eb,0xd8ab,0x4141,0x0a4d,0x0070,0xe898,0x7779,0x4079,0x8cc7,0xfe73,0x2b6f,0x6cee,0x5203};
static const F D2 = {0xf159,0x26b2,0x9b94,0xebd6,0xb156,0x8283,0x149a,0x00e0,0xd130,0xeef3,0x80f2,0x198e,0xfce7,0x56df,0xd9dc,0x2406};
static const F I  = {0xa0b0,0x4a0e,0x1b27,0xc4ee,0xe478,0xad2f,0x1806,0x2f43,0xd7a7,0x3dfb,0x0099,0x2b4d,0xdf0b,0x4fc1,0x2480,0x2b83};
static const F BX = {0xd51a,0x8f25,0x2d60,0xc956,0xa7b2,0x9525,0xc760,0x692c,0xdc5c,0xfdd6,0xe231,0xc0a4,0x53fe,0xcd6e,0x36d3,0x2169};
static const F BY = {0x6658,0x6666,0x6666,0x6666,0x6666,0x6666,0x6666,0x6666,0x6666,0x6666,0x6666,0x6666,0x6666,0x6666,0x6666,0x6666};
static const F ONE = {1};

static void fold(u16 *o, u32 c)                     /* o += 38 * c */
{
    int i;
    while (c) {
        c = (u32)(u16)c * 38u;
        for (i = 0; i < 16 && c; i++) { c += o[i]; o[i] = (u16)c; c >>= 16; }
    }
}
static void add(F o, const F a, const F b) { u32 c = 0; int i; for (i = 0; i < 16; i++) { c += (u32)a[i] + b[i]; o[i] = (u16)c; c >>= 16; } fold(o, c); }
static void sub(F o, const F a, const F b)          /* a - b + 4p, 4p = 2^257 - 76 */
{
    i32 c = 0; int i;
    for (i = 0; i < 16; i++) { c += (i32)a[i] - (i32)b[i] + (i ? 0xffff : 0xffb4); o[i] = (u16)c; c >>= 16; }
    fold(o, (u32)(c + 1));
}
#if defined __m68k__ && !defined FIELDTEST
void fe_mul(u16 *o, const u16 *a, const u16 *b), fe_sqr(u16 *o, const u16 *a);      /* field.S */
#define mul(o, a, b) fe_mul(o, a, b)
#define sqr(o, a) fe_sqr(o, a)
#else
static void mul(F o, const F a, const F b)
{
    u32 lo[33], hi[33], c = 0; u16 r[32]; int i, j;
    memset(lo, 0, sizeof lo); memset(hi, 0, sizeof hi);
    for (i = 0; i < 16; i++) {
        u16 m = a[i]; u32 *l = lo + i, *h = hi + i + 1;
        if (!m) continue;
        for (j = 0; j < 16; j++) { u32 v = (u32)m * b[j]; *l++ += (u16)v; *h++ += v >> 16; }
    }
    for (i = 0; i < 32; i++) { c += lo[i] + hi[i]; r[i] = (u16)c; c >>= 16; }
    for (c = 0, i = 0; i < 16; i++) { c += r[i] + (u32)r[i + 16] * 38u; o[i] = (u16)c; c >>= 16; }
    fold(o, c);
}
#define sqr(o, a) mul(o, a, a)
#endif
static void norm(F o)                               /* the one representative below p = 2^255 - 19 */
{
    int k, i; u32 c; F t;
    for (k = 0; k < 2; k++) {
        c = (u32)(o[15] >> 15) * 19u; o[15] &= 0x7fff;
        for (i = 0; i < 16 && c; i++) { c += o[i]; o[i] = (u16)c; c >>= 16; }
    }
    for (c = 19, i = 0; i < 16; i++) { c += o[i]; t[i] = (u16)c; c >>= 16; }
    if (t[15] & 0x8000) { t[15] &= 0x7fff; memcpy(o, t, 32); }              /* o >= p: o + 19 - 2^255 */
}
static int same(const F a, const F b) { F x, y; memcpy(x, a, 32); memcpy(y, b, 32); norm(x); norm(y); return !memcmp(x, y, 32); }
static void powx(F o, const F a, int inv)           /* a^(p-2) or a^((p-5)/8) */
{
    F c; int i;
    memcpy(c, a, 32);
    for (i = inv ? 253 : 250; i >= 0; i--) { sqr(c, c); if (inv ? (i != 2 && i != 4) : i != 1) mul(c, c, a); }
    memcpy(o, c, 32);
}
static void padd(P *o, const P *p, const P *q)
{
    F a, b, c, d, e, f, g, h, t;
    sub(a, p->y, p->x); sub(t, q->y, q->x); mul(a, a, t);
    add(b, p->x, p->y); add(t, q->x, q->y); mul(b, b, t);
    mul(c, p->t, q->t); mul(c, c, D2);
    mul(d, p->z, q->z); add(d, d, d);
    sub(e, b, a); sub(f, d, c); add(g, d, c); add(h, b, a);
    mul(o->x, e, f); mul(o->y, h, g); mul(o->z, g, f); mul(o->t, e, h);
}
static void pdbl(P *o, const P *p)
{
    F a, b, c, e, f, g, h;
    sqr(a, p->x); sqr(b, p->y); sqr(c, p->z); add(c, c, c);
    add(h, a, b); add(e, p->x, p->y); sqr(e, e); sub(e, h, e);
    sub(g, a, b); add(f, c, g);
    mul(o->x, e, f); mul(o->y, g, h); mul(o->z, f, g); mul(o->t, e, h);
}
static void limbs(F o, const u8 *s) { int i; for (i = 0; i < 16; i++) o[i] = (u16)(s[2*i] | s[2*i+1] << 8); }
static int unpackneg(P *r, const u8 pk[32])
{
    F n, d, d4, t, c; int sign = pk[31] >> 7;
    limbs(r->y, pk); r->y[15] &= 0x7fff;
    memcpy(t, r->y, 32); norm(t);
    if (memcmp(t, r->y, 32)) return 0;              /* not written in its canonical form */
    memcpy(r->z, ONE, 32);
    sqr(n, r->y); mul(d, n, D); sub(n, n, ONE); add(d, d, ONE);
    sqr(d4, d); sqr(t, d4); mul(t, t, d4); mul(t, t, n); mul(t, t, d);
    powx(t, t, 0);
    mul(t, t, n); mul(t, t, d); mul(t, t, d); mul(r->x, t, d);
    sqr(c, r->x); mul(c, c, d);
    if (!same(c, n)) mul(r->x, r->x, I);
    sqr(c, r->x); mul(c, c, d);
    if (!same(c, n)) return 0;
    memcpy(t, r->x, 32); norm(t);
    { static const F zero; if (!memcmp(t, zero, 32)) return 0; }            /* only low-order keys land here */
    if ((t[0] & 1) == sign) { static const F z0; sub(r->x, z0, r->x); }
    mul(r->t, r->x, r->y);
    return 1;
}
static const u16 Lq[16] = {0xd3ed,0x5cf5,0x631a,0x5812,0x9cd6,0xa2f7,0xf9de,0x14de,0,0,0,0,0,0,0,0x1000};
static int below(const u16 *a, const u16 *b) { int i; for (i = 15; i >= 0; i--) if (a[i] != b[i]) return a[i] < b[i]; return 0; }
static void modq(u16 o[16], const u8 h[64])         /* 512-bit value mod the group order, one bit at a time */
{
    int i, j; u16 r[16];
    memset(r, 0, 32);
    for (i = 511; i >= 0; i--) {
        u32 c = (h[i >> 3] >> (i & 7)) & 1;
        for (j = 0; j < 16; j++) { c |= (u32)r[j] << 1; r[j] = (u16)c; c >>= 16; }
        if (!below(r, Lq)) { i32 b = 0; for (j = 0; j < 16; j++) { b += (i32)r[j] - Lq[j]; r[j] = (u16)b; b >>= 16; } }
    }
    memcpy(o, r, 32);
}
const char *g_checking;
#define CURVE 100000u                                /* the curve takes about as long as hashing this much */
int ed25519_verify(const u8 sig[64], const u8 pub[32], const void *msg, u32 len)
{
    P tab[4], r; Sha512 h; u8 dg[64], enc[32]; u16 s[16], k[16]; F zi, x, y; int i, on = 0;
    limbs(s, sig + 32);
    if (!below(s, Lq)) return 0;
    if (!unpackneg(&tab[2], pub)) return 0;
    memcpy(tab[1].x, BX, 32); memcpy(tab[1].y, BY, 32); memcpy(tab[1].z, ONE, 32); mul(tab[1].t, BX, BY);
    padd(&tab[3], &tab[1], &tab[2]);
    sha512_init(&h); sha512_add(&h, sig, 32); sha512_add(&h, pub, 32); { const u8 *m = msg; u32 at = 0, n; for (; at < len; at += n) { if (g_hash_note && g_checking) g_hash_note(g_checking, at, len + CURVE); n = len - at > 4096 ? 4096 : len - at; sha512_add(&h, m + at, n); } } sha512_end(&h, dg);
    modq(k, dg);
    memset(&r, 0, sizeof r); r.y[0] = r.z[0] = 1;
    for (i = 252; i >= 0; i--) {                    /* both multiplications in one pass */
        int b = ((s[i >> 4] >> (i & 15)) & 1) | ((k[i >> 4] >> (i & 15)) & 1) << 1;
        if (!(i & 7) && g_hash_note && g_checking) g_hash_note(g_checking, len + (u32)(252 - i) * (CURVE / 253), len + CURVE);
        if (on) pdbl(&r, &r);
        if (b) { if (on) padd(&r, &r, &tab[b]); else { r = tab[b]; on = 1; } }
    }
    if (g_hash_note && g_checking) g_hash_note(g_checking, 0, 0);
    powx(zi, r.z, 1); mul(x, r.x, zi); mul(y, r.y, zi); norm(x); norm(y);
    for (i = 0; i < 16; i++) { enc[2*i] = (u8)y[i]; enc[2*i+1] = (u8)(y[i] >> 8); }
    enc[31] |= (u8)((x[0] & 1) << 7);
    return !memcmp(enc, sig, 32);
}
int b64_decode(const char *s, u8 *o, u32 want)
{
    u32 v = 0, n = 0; int bits = 0, pad = 0;
    for (; *s; s++) {
        int c = *s, d;
        if (c == '\n' || c == '\r' || c == ' ' || c == '\t') continue;
        if (c == '=') { pad++; continue; }
        if (pad) return 0;
        d = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : is_digit(c) ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
        if (d < 0) return 0;
        v = v << 6 | (u32)d; bits += 6;
        if (bits >= 8) { bits -= 8; if (n >= want) return 0; o[n++] = (u8)(v >> bits); }
    }
    return n == want && pad <= 2 && !(v & ((1u << bits) - 1));
}
