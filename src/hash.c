/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
#include "core.h"
#ifdef __m68k__
void sha256_blk(u32 *h, const u8 *p);                    /* sha256.S */
#define blk(s, p) sha256_blk((s)->h, p)
#else
static const u32 K[64] = {
0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
#define R(x,n) (((x)>>(n))|((x)<<(32-(n))))
/* A 68000 shifts one bit at a time, so every turn counts. Three turns of one number are done as one inside the other:
 * R(e,6) ^ R(e,11) ^ R(e,25) = R(R(R(e,14) ^ e, 5) ^ e, 6), and nothing is moved from variable to variable. */
#define S1(e) (R(R(R(e,14) ^ e, 5) ^ e, 6))
#define S0(a) (R(R(R(a,9) ^ a, 11) ^ a, 2))
#define RND(a,b,c,d,e,f,g,h) h += S1(e) + (((f ^ g) & e) ^ g) + *k++ + *q++; d += h; h += S0(a) + (((a | b) & c) | (a & b));
static void blk(Sha256 *s, const u8 *p)
{
    u32 w[64], *q = w, i, a, b, c, d, e, f, g, h; const u32 *k = K;
    for (i = 0; i < 16; i++, p += 4) *q++ = (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3];
    for (; i < 64; i++, q++) { u32 x = q[-15], y = q[-2]; *q = q[-16] + q[-7] + (R(R(x,11) ^ x, 7) ^ x >> 3) + (R(R(y,2) ^ y, 17) ^ y >> 10); }
    a = s->h[0]; b = s->h[1]; c = s->h[2]; d = s->h[3]; e = s->h[4]; f = s->h[5]; g = s->h[6]; h = s->h[7];
    for (i = 0, q = w; i < 8; i++) {
        RND(a,b,c,d,e,f,g,h) RND(h,a,b,c,d,e,f,g) RND(g,h,a,b,c,d,e,f) RND(f,g,h,a,b,c,d,e)
        RND(e,f,g,h,a,b,c,d) RND(d,e,f,g,h,a,b,c) RND(c,d,e,f,g,h,a,b) RND(b,c,d,e,f,g,h,a)
    }
    s->h[0] += a; s->h[1] += b; s->h[2] += c; s->h[3] += d; s->h[4] += e; s->h[5] += f; s->h[6] += g; s->h[7] += h;
}
#endif
void sha256_init(Sha256 *s)
{
    static const u32 h[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    memcpy(s->h, h, 32); s->len = s->n = 0;
}
void sha256_add(Sha256 *s, const void *d, u32 n)
{
    const u8 *p = d;
    s->len += n;
    while (n) {
        u32 k = 64 - s->n;
        if (!s->n && n >= 64) { blk(s, p); p += 64; n -= 64; continue; }
        if (k > n) k = n;
        memcpy(s->b + s->n, p, k); s->n += k; p += k; n -= k;
        if (s->n == 64) { blk(s, s->b); s->n = 0; }
    }
}
void sha256_hex(Sha256 *s, char o[65])
{
    u32 bits = s->len << 3, hi = s->len >> 29, i; u8 z = 0x80, l[8];
    sha256_add(s, &z, 1); z = 0;
    while (s->n != 56) sha256_add(s, &z, 1);
    for (i = 0; i < 4; i++) { l[i] = (u8)(hi >> (24 - 8 * i)); l[4 + i] = (u8)(bits >> (24 - 8 * i)); }
    sha256_add(s, l, 8);
    for (i = 0; i < 8; i++) fmt(o + i * 8, 9, "%08x", s->h[i]);
}
void (*g_hash_note)(const char *path, u32 at, u32 of);     /* called now and then: a 7 MHz Amiga needs a minute for half a megabyte */
int sha256_file(const char *path, char o[65])
{
    Sha256 s; File *f = f_open(path, 'r'); u8 *b; i32 n; u32 of, at = 0;
    if (!f) return 0;
    of = f_size(f);
    b = xalloc(16384); sha256_init(&s);
    while ((n = f_read(f, b, 16384)) > 0) { sha256_add(&s, b, (u32)n); at += (u32)n; if (g_hash_note && of > 65536) g_hash_note(path, at, of); }
    f_close(f); xfree(b); if (g_hash_note && of > 65536) g_hash_note(path, 0, 0); sha256_hex(&s, o);
    return n == 0;
}
#ifdef __m68k__
void sha512_blk(u64 *h, const u8 *p);                    /* sha512.S */
#define blk5(s, p) sha512_blk((s)->h, p)
#else
static const u64 L[80] = {
0x428a2f98d728ae22,0x7137449123ef65cd,0xb5c0fbcfec4d3b2f,0xe9b5dba58189dbbc,0x3956c25bf348b538,0x59f111f1b605d019,0x923f82a4af194f9b,0xab1c5ed5da6d8118,0xd807aa98a3030242,0x12835b0145706fbe,
0x243185be4ee4b28c,0x550c7dc3d5ffb4e2,0x72be5d74f27b896f,0x80deb1fe3b1696b1,0x9bdc06a725c71235,0xc19bf174cf692694,0xe49b69c19ef14ad2,0xefbe4786384f25e3,0x0fc19dc68b8cd5b5,0x240ca1cc77ac9c65,
0x2de92c6f592b0275,0x4a7484aa6ea6e483,0x5cb0a9dcbd41fbd4,0x76f988da831153b5,0x983e5152ee66dfab,0xa831c66d2db43210,0xb00327c898fb213f,0xbf597fc7beef0ee4,0xc6e00bf33da88fc2,0xd5a79147930aa725,
0x06ca6351e003826f,0x142929670a0e6e70,0x27b70a8546d22ffc,0x2e1b21385c26c926,0x4d2c6dfc5ac42aed,0x53380d139d95b3df,0x650a73548baf63de,0x766a0abb3c77b2a8,0x81c2c92e47edaee6,0x92722c851482353b,
0xa2bfe8a14cf10364,0xa81a664bbc423001,0xc24b8b70d0f89791,0xc76c51a30654be30,0xd192e819d6ef5218,0xd69906245565a910,0xf40e35855771202a,0x106aa07032bbd1b8,0x19a4c116b8d2d0c8,0x1e376c085141ab53,
0x2748774cdf8eeb99,0x34b0bcb5e19b48a8,0x391c0cb3c5c95a63,0x4ed8aa4ae3418acb,0x5b9cca4f7763e373,0x682e6ff3d6b2b8a3,0x748f82ee5defb2fc,0x78a5636f43172f60,0x84c87814a1f0ab72,0x8cc702081a6439ec,
0x90befffa23631e28,0xa4506cebde82bde9,0xbef9a3f7b2c67915,0xc67178f2e372532b,0xca273eceea26619c,0xd186b8c721c0c207,0xeada7dd6cde0eb1e,0xf57d4f7fee6ed178,0x06f067aa72176fba,0x0a637dc5a2c898a6,
0x113f9804bef90dae,0x1b710b35131c471b,0x28db77f523047d84,0x32caab7b40c72493,0x3c9ebe0a15c9bebc,0x431d67c49c100d4c,0x4cc5d4becb3e42b6,0x597f299cfc657e2a,0x5fcb6fab3ad6faec,0x6c44198c4a475817};
/* 64-bit rotate built from 32-bit halves: the 68000 has no 64-bit shifts and the generic helpers are slow */
static __inline__ u64 rr(u64 x, int n)
{
    u32 h = (u32)(x >> 32), l = (u32)x, t;
    if (n >= 32) { t = h; h = l; l = t; n -= 32; }
    if (!n) return (u64)h << 32 | l;
    return (u64)(h >> n | l << (32 - n)) << 32 | (l >> n | h << (32 - n));
}
static __inline__ u64 sr(u64 x, int n) { u32 h = (u32)(x >> 32), l = (u32)x; return (u64)(h >> n) << 32 | (l >> n | h << (32 - n)); }
static void blk5(Sha512 *s, const u8 *p)
{
    u64 w[16], v[8]; u32 i;
    for (i = 0; i < 16; i++, p += 8)
        w[i] = (u64)((u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]) << 32 | ((u32)p[4] << 24 | (u32)p[5] << 16 | (u32)p[6] << 8 | p[7]);
    memcpy(v, s->h, 64);
    for (i = 0; i < 80; i++) {
        u64 a = v[0], e = v[4], t, u;
        if (i > 15) { u64 x = w[(i+1)&15], y = w[(i+14)&15]; w[i&15] += w[(i+9)&15] + (rr(x,1) ^ rr(x,8) ^ sr(x,7)) + (rr(y,19) ^ rr(y,61) ^ sr(y,6)); }
        t = v[7] + (rr(e,14) ^ rr(e,18) ^ rr(e,41)) + ((e & v[5]) ^ (~e & v[6])) + L[i] + w[i&15];
        u = (rr(a,28) ^ rr(a,34) ^ rr(a,39)) + ((a & v[1]) ^ (a & v[2]) ^ (v[1] & v[2]));
        v[7] = v[6]; v[6] = v[5]; v[5] = e; v[4] = v[3] + t; v[3] = v[2]; v[2] = v[1]; v[1] = a; v[0] = t + u;
    }
    for (i = 0; i < 8; i++) s->h[i] += v[i];
}
#endif
void sha512_init(Sha512 *s)
{
    static const u64 h[8] = {0x6a09e667f3bcc908,0xbb67ae8584caa73b,0x3c6ef372fe94f82b,0xa54ff53a5f1d36f1,0x510e527fade682d1,0x9b05688c2b3e6c1f,0x1f83d9abfb41bd6b,0x5be0cd19137e2179};
    memcpy(s->h, h, 64); s->len = s->n = 0;
}
void sha512_add(Sha512 *s, const void *d, u32 n)
{
    const u8 *p = d;
    s->len += n;
    while (n) {
        u32 k = 128 - s->n;
        if (!s->n && n >= 128) { blk5(s, p); p += 128; n -= 128; continue; }
        if (k > n) k = n;
        memcpy(s->b + s->n, p, k); s->n += k; p += k; n -= k;
        if (s->n == 128) { blk5(s, s->b); s->n = 0; }
    }
}
void sha512_end(Sha512 *s, u8 o[64])
{
    u32 bits = s->len << 3, hi = s->len >> 29, i; u8 z = 0x80, l[16];
    sha512_add(s, &z, 1); z = 0;
    while (s->n != 112) sha512_add(s, &z, 1);
    memset(l, 0, 16);
    for (i = 0; i < 4; i++) { l[8 + i] = (u8)(hi >> (24 - 8 * i)); l[12 + i] = (u8)(bits >> (24 - 8 * i)); }
    sha512_add(s, l, 16);
    for (i = 0; i < 8; i++) {
        u32 h = (u32)(s->h[i] >> 32), w = (u32)s->h[i]; int k;
        for (k = 0; k < 4; k++) { o[i*8+k] = (u8)(h >> (24 - 8*k)); o[i*8+4+k] = (u8)(w >> (24 - 8*k)); }
    }
}
