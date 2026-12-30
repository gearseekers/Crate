/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
#include <stdlib.h>
#include <unistd.h>
#include <stdio.h>
#include "../src/core.h"
static int sink(void *u, const u8 *p, u32 n) { *(u32 *)u += n + p[0]; return *(u32 *)u < 60000000; }
int LLVMFuzzerTestOneInput(const u8 *d, size_t n)
{
    char t[64]; File *f; Lha a; u32 i, tot = 0;
    if (n && (d[0] == '{' || d[0] == '[')) { J j; char k[8], s[20]; int g = 0; char *c = malloc(n); memcpy(c, d, n); j_init(&j, c, (u32)n);
        if (j_obj(&j)) while (j_key(&j, k, 8) && !j.bad) { if (++g > 100000) abort(); if (k[0] == 'a') { if (j_arr(&j)) while (j_next(&j) && !j.bad) j_str(&j, s, 20); } else if (k[0] == 'n') { u32 v; j_num(&j, &v); } else if (k[0] == 's') j_str(&j, s, 20); else j_skip(&j); }
        free(c); return 0; }
    fmt(t, 64, "/dev/shm/fz%d", (int)getpid()); if (!fs_save(t, d, (u32)n)) return 0;
    if (n > 2 && d[0] == 0x1f) { f = f_open(t, 'r'); gunzip(f, sink, &tot); f_close(f); return 0; }
    f = f_open(t, 'r'); if (lha_open(&a, f)) { for (i = 0; i < a.n && i < 6; i++) if (a.e[i].size < 3000000) lha_unpack(f, &a.e[i], sink, &tot); lha_free(&a); }
    f_close(f); return 0;
}
