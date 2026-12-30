/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
/* core.h - portable building blocks: hashes, signatures, JSON, versions, LHA */
#ifndef CORE_H
#define CORE_H
#include "rt.h"
typedef struct { u32 h[8], len; u32 n; u8 b[64]; } Sha256;
void sha256_init(Sha256 *); void sha256_add(Sha256 *, const void *, u32); void sha256_hex(Sha256 *, char out[65]);
extern void (*g_hash_note)(const char *path, u32 at, u32 of); extern const char *g_checking;      /* for ed25519_verify(): whose list it is */
int sha256_file(const char *path, char out[65]);
typedef struct { u64 h[8]; u32 len, n; u8 b[128]; } Sha512;
void sha512_init(Sha512 *); void sha512_add(Sha512 *, const void *, u32); void sha512_end(Sha512 *, u8 out[64]);
int ed25519_verify(const u8 sig[64], const u8 pub[32], const void *msg, u32 len);
int b64_decode(const char *s, u8 *o, u32 want);           /* 1 = exactly `want` bytes, nothing left over */

/* JSON, walked in place. No tree is built, so memory use stays flat. */
typedef struct { const char *p, *e; int bad; } J;
void j_init(J *, const char *, u32 len);
int j_obj(J *), j_key(J *, char *key, u32 n);             /* if (j_obj) while (j_key) consume one value */
int j_arr(J *), j_next(J *);
int j_str(J *, char *o, u32 n);                           /* 1 fitted, 0 cut short or wrong type; Latin-1 out */
int j_num(J *, u32 *v), j_bool(J *); void j_skip(J *); int j_type(J *);

int ver_cmp(const char *a, const char *b); int ver_unknown(const char *);
int ver_scan(const u8 *buf, u32 len, const char *fname, char *o, u32 n);  /* find "$VER:" or "name 47.1" */
int glob(const char *pat, const char *s);

typedef struct { char *name, *comment; u32 off, csize, size; u16 crc; u8 method, dir, attr, has_attr, zip; u32 crc32; } LhaEnt;      /* zip: 1 from a .zip, where only crc32 counts; 2 from a floppy image, where off is its first block */
typedef struct { LhaEnt *e; u32 n, cap; char why[160]; } Lha;
int lha_open(Lha *, File *);                              /* 0 = refused, see why */
void lha_free(Lha *);
typedef int (*LhaSink)(void *, const u8 *, u32);
int lha_unpack(File *, const LhaEnt *, LhaSink, void *);  /* checks size and CRC */
int path_safe(const char *p);
int inflate(File *, LhaSink, void *, u32 *len, u32 *crc); /* bare deflate from here on, as in a .zip */
u32 crc32_add(u32 c, const u8 *b, u32 n);                 /* starts as 0xffffffff, turned over at the end */
int gunzip(File *, LhaSink, void *);                     /* 0 = damaged, or the sink said stop */
int crc_file(const char *path, u32 *size, u16 *crc);
int dms_open(File *, File *to, char *why, u32 n); int adf_unpack(File *, const LhaEnt *, LhaSink, void *);
int lha_raw(Lha *, File *, const char *name);             /* treat any file as an archive holding just itself */
#endif
