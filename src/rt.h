/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
/* rt.h - the small runtime everything sits on. rt_amiga.c implements it on AmigaOS,
 * rt_host.c on Linux so the portable parts can be fuzzed and unit-tested. */
#ifndef RT_H
#define RT_H
#include <stdarg.h>
#include <stddef.h>
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32;
typedef int i32; typedef unsigned long long u64;

void *memcpy(void *, const void *, size_t); void *memmove(void *, const void *, size_t);
void *memset(void *, int, size_t); int memcmp(const void *, const void *, size_t);
size_t strlen(const char *); int strcmp(const char *, const char *);
int strncmp(const char *, const char *, size_t);
char *strchr(const char *, int); char *strrchr(const char *, int); char *strstr(const char *, const char *);

int lc(int c);                                         /* Latin-1 lower case, as AmigaDOS folds names */
int cicmp(const char *a, const char *b);
int cincmp(const char *a, const char *b, u32 n);
int ends_ci(const char *s, const char *suffix);
int has_ci(const char *hay, const char *needle);
int is_digit(int c); int is_alpha(int c);
u32 to_u32(const char *s);
const char *tr(const char *s);                          /* the same in the user's language, or s itself (lang.c) */
#define T(s) tr(s)                                       /* for texts written here: tools/strings.py collects those */
int scpy(char *d, u32 n, const char *s);               /* 1 = fitted, 0 = cut short */
int vfmt(char *d, u32 n, const char *f, va_list ap);   /* %s %d %u %x %c %%, width, -, 0. -1 = did not fit */
int fmt(char *d, u32 n, const char *f, ...) __attribute__((format(printf, 3, 4)));

void *xalloc(u32 n);                                   /* zeroed; exits cleanly when out of memory */
void *xrealloc(void *p, u32 n); void xfree(void *p); void xkeep(void *p); char *xstrdup(const char *s);
void out(const char *f, ...) __attribute__((format(printf, 1, 2)));
int err(const char *f, ...) __attribute__((format(printf, 1, 2)));   /* prints, returns 0 */
void quit(int rc) __attribute__((noreturn));
int broke(void);                                       /* Ctrl-C pressed? */

/* files. Paths are AmigaDOS paths. All return 1 = fine unless noted. */
typedef struct File File;
File *f_open(const char *path, int mode);              /* 'r' read, 'w' create/replace, 'a' append */
i32 f_read(File *, void *, u32); int f_write(File *, const void *, u32);
int f_seek(File *, u32); u32 f_size(File *); int f_close(File *);      /* f_close: 0 = data was not all written */
int fs_kind(const char *path);                         /* 0 nothing, 1 file, 2 drawer */
int fs_delete(const char *); int fs_rename(const char *, const char *);
u32 fs_prot(const char *path);                          /* its protection bits; 0 when it is not there */
u32 fs_when(const char *path); u32 now_secs(void);      /* when it was last changed, and now: seconds since 1978 */
int fs_mkdir(const char *); int fs_protect(const char *, u32); int fs_comment(const char *, const char *);
u32 fs_free_kb(const char *path);                      /* 0xffffffff = unknown */
int fs_canon(const char *path, char *o, u32 n);        /* absolute Volume:path; parents may not exist yet */
int fs_assign_ok(const char *path);                    /* does the "Name:" at the front exist? */
int fs_volumes(int (*cb)(void *, const char *vol), void *u);      /* every mounted disk, "Work:" */
int fs_list(const char *dir, int (*cb)(void *, const char *name, int kind), void *u);
char *fs_load(const char *path, u32 *len, u32 max);    /* NUL-terminated, or 0 */
int fs_save(const char *path, const void *p, u32 n);
#endif
