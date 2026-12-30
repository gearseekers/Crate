/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
/* host.c - test driver for the portable core: host <cmd> args */
#include <stdio.h>
#include <stdlib.h>
#include "../src/core.h"
static int hexv(const char *s, u8 *o) { int n = 0; unsigned v; while (sscanf(s, "%2x", &v) == 1) { o[n++] = (u8)v; s += 2; } return n; }
static int wr(void *u, const u8 *p, u32 n) { if (u) fwrite(p, 1, n, u); return 1; }
int main(int c, char **v)
{
    if (!strcmp(v[1], "sig")) {                      /* lines: sig pub msg expected */
        char *l = NULL; size_t cap = 0; int bad = 0, n = 0;
        while (getline(&l, &cap, stdin) > 0) {
            static char s[200], p[100], m[9000]; int want; u8 sb[64], pb[32], mb[4500]; int ml;
            if (sscanf(l, "%199s %99s %8999s %d", s, p, m, &want) != 4) return 2;
            hexv(s, sb); hexv(p, pb); ml = m[0] == '-' ? 0 : hexv(m, mb);
            if (ed25519_verify(sb, pb, mb, (u32)ml) != want) bad++, printf("MISMATCH %d want %d\n", n, want);
            n++;
        }
        printf("%d signatures, %d wrong\n", n, bad); return bad != 0;
    }
    if (!strcmp(v[1], "lha")) {                      /* print name size sha256 for each file */
        File *f = f_open(v[2], 'r'); Lha a; u32 i; int bad = 0;
        if (!f || !lha_open(&a, f)) { printf("REFUSED %s\n", f ? a.why : "open"); return 3; }
        for (i = 0; i < a.n; i++) {
            char tmp[] = "/tmp/hostXXXXXX", hx[65]; FILE *o; int fd = mkstemp(tmp), ok;
            o = fdopen(fd, "wb"); ok = lha_unpack(f, &a.e[i], wr, o); fclose(o);
            sha256_file(tmp, hx); remove(tmp); if (!ok) bad = 1;
            if (c > 3) printf("%s|%d|m%d|%s|%s\n", a.e[i].name, a.e[i].dir, a.e[i].method, ok ? "ok" : "BAD", hx);
        }
        lha_free(&a); f_close(f); return bad ? 4 : 0;
    }
    if (!strcmp(v[1], "dms")) { char why[80] = ""; File *f = f_open(v[2], 'r'), *o = f_open(v[3], 'w'); int ok = dms_open(f, o, why, 80); f_close(f); f_close(o); if (!ok) printf("%s\n", why); return !ok; }
    if (!strcmp(v[1], "gunzip")) { File *f = f_open(v[2], 'r'); int ok = gunzip(f, wr, stdout); f_close(f); return !ok; }
    if (!strcmp(v[1], "ver")) { int d = ver_cmp(v[2], v[3]); printf("%d\n", d < 0 ? -1 : d > 0); return 0; }
    if (!strcmp(v[1], "json")) { u32 n; char *p = fs_load(v[2], &n, 1 << 28), k[64]; J j; int cnt = 0; j_init(&j, p, n); if (j_obj(&j)) while (j_key(&j, k, sizeof k)) { if (!strcmp(k, "packages") && j_arr(&j)) while (j_next(&j)) { cnt++; j_skip(&j); if (j.bad) break; } else if (strcmp(k, "packages")) j_skip(&j); } printf("%d %d\n", cnt, j.bad); xfree(p); return 0; }
    if (!strcmp(v[1], "file")) {                     /* verify: file sigfile key64 */
        u32 n; char *p = fs_load(v[2], &n, 1 << 28), *s = fs_load(v[3], 0, 999); u8 a[64], b[32];
        int ok = b64_decode(s, a, 64) && b64_decode(v[4], b, 32) && ed25519_verify(a, b, p, n);
        printf("%s\n", ok ? "valid" : "INVALID"); return !ok;
    }
    return 2;
}
