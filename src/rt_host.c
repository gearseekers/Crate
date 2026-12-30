/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
/* rt_host.c - runtime on Linux, for tests only */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/stat.h>
#include "rt.h"
struct File { FILE *f; };
void *xalloc(u32 n) { return calloc(1, n ? n : 1); }
void *xrealloc(void *p, u32 n) { return realloc(p, n); }
void xfree(void *p) { free(p); }
void out(const char *f, ...) { char b[4096]; va_list a; va_start(a, f); vfmt(b, sizeof b, f, a); va_end(a); fputs(b, stdout); }
int err(const char *f, ...) { char b[4096]; va_list a; va_start(a, f); vfmt(b, sizeof b, f, a); va_end(a); fputs(b, stdout); return 0; }
void quit(int rc) { exit(rc); }
File *f_open(const char *p, int m) { FILE *h = fopen(p, m == 'r' ? "rb" : m == 'w' ? "wb" : "ab"); File *f; if (!h) return 0; f = malloc(sizeof *f); f->f = h; return f; }
i32 f_read(File *f, void *p, u32 n) { return (i32)fread(p, 1, n, f->f); }
int f_write(File *f, const void *p, u32 n) { return fwrite(p, 1, n, f->f) == n; }
int f_seek(File *f, u32 o) { return !fseek(f->f, o, SEEK_SET); }
u32 f_size(File *f) { long n; fseek(f->f, 0, SEEK_END); n = ftell(f->f); fseek(f->f, 0, SEEK_SET); return (u32)n; }
int f_close(File *f) { int r = !fclose(f->f); free(f); return r; }
void xkeep(void *p) { (void)p; }
