/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
/* disk.c - floppy images as archives: .adf, .adz (one that was gzipped) and .dms.
 *
 * An image with AmigaDOS files on it is a list of files like any other. One without them, as most demos are, starts by
 * itself from a floppy; there is nothing to copy, so it is kept as it came. Nothing on the image is trusted: every block
 * number is checked, no block counts twice, and names go through path_safe(). */
#include "app.h"
#define BS 512
typedef struct { File *f; Lha *a; u8 *seen; u32 nb; int bad; } Vol;
static u32 b4(const u8 *p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static int sum_ok(const u8 *b) { u32 s = 0, i; for (i = 0; i < BS; i += 4) s += b4(b + i); return !s; }
static int block(File *f, u32 nb, u32 n, u8 *b) { return n > 1 && n < nb && f_seek(f, n * BS) && f_read(f, b, BS) == BS; }
static void bstr(const u8 *b, u32 max, char *o) { u32 n = b[0] > max ? max : b[0]; memcpy(o, b + 1, n); o[n] = 0; }
static int walk(Vol *v, const u8 *dir, const char *path, int deep)
{
    u32 i, n; u8 *b = xalloc(BS); int ok = 0; if (deep > 16) goto out;
    for (i = 0; i < 72; i++) for (n = b4(dir + 24 + 4 * i); n;) {
        char nm[32], full[400]; LhaEnt e; i32 t; u32 k;
        if (n >= v->nb || v->seen[n >> 3] & 1 << (n & 7) || !block(v->f, v->nb, n, b) || !sum_ok(b) || b4(b) != 2) goto out;
        v->seen[n >> 3] |= (u8)(1 << (n & 7)); bstr(b + 432, 30, nm); t = (i32)b4(b + 508);
        for (k = 0; nm[k]; k++) if (nm[k] == '/' || nm[k] == ':') goto out;
        if (!nm[0] || fmt(full, sizeof full, "%s%s%s", path, path[0] ? "/" : "", nm) < 0 || !path_safe(full)) goto out;
        if (t == 2 || t == -3) {                           /* a drawer or a file; links are passed over */
            Lha *a = v->a; char c[80]; memset(&e, 0, sizeof e); e.zip = 2; e.name = xstrdup(full); e.off = n; e.dir = t == 2; e.size = e.dir ? 0 : b4(b + 324); e.attr = (u8)b4(b + 320); e.has_attr = 1;
            bstr(b + 328, 79, c); if (c[0]) e.comment = xstrdup(c);
            if (a->n == a->cap) { a->cap = a->cap ? a->cap * 2 : 64; a->e = xrealloc(a->e, a->cap * sizeof *a->e); }
            a->e[a->n++] = e;
            if (e.size > v->nb * BS) goto out;
            if (e.dir && !walk(v, b, full, deep + 1)) goto out;
        }
        n = b4(b + 496);
    }
    ok = 1;
out:
    xfree(b); return ok;
}
static int adf_kind(const u8 *b, u32 size) { return !memcmp(b, "DOS", 3) && b[3] < 6 && (size == 901120 || size == 1802240); }
int adf_open(Lha *a, File *f)                              /* 0 = no AmigaDOS files on it */
{
    u8 *b = xalloc(BS); Vol v; int ok = 0; u32 i, n = 0, sz = f_size(f);
    memset(a, 0, sizeof *a); v.f = f; v.a = a; v.nb = sz / BS; v.seen = xalloc(v.nb / 8 + 1); v.bad = 0;
    if (f_seek(f, 0) && f_read(f, b, BS) == BS && adf_kind(b, sz) && block(f, v.nb, v.nb / 2, b) && sum_ok(b) && b4(b) == 2 && b4(b + 508) == 1) ok = walk(&v, b, "", 0);
    for (i = 0; i < a->n; i++) n += !a->e[i].dir;
    if (!ok || !n) { lha_free(a); ok = 0; }
    xfree(b); xfree(v.seen); return ok;
}
int adf_unpack(File *f, const LhaEnt *e, LhaSink sink, void *u)
{
    u8 *h = xalloc(BS), *d = xalloc(BS); u32 nb = f_size(f) / BS, left = e->size, key = e->off, seq = 1, steps = 0; int ffs, ok = 0;
    if (!f_seek(f, 0) || f_read(f, d, BS) != BS) goto out;
    ffs = d[3] & 1;
    if (!block(f, nb, key, h) || !sum_ok(h)) goto out;
    while (left) {
        int i;
        for (i = 71; i >= 0 && left; i--) {
            u32 n = b4(h + 24 + 4 * (u32)i), k = ffs ? BS : BS - 24; if (k > left) k = left;
            if (!block(f, nb, n, d)) goto out;
            if (!ffs && (!sum_ok(d) || b4(d) != 8 || b4(d + 4) != e->off || b4(d + 8) != seq || b4(d + 12) < k)) goto out;
            if (!sink(u, ffs ? d : d + 24, k)) goto out;
            left -= k; seq++;
        }
        if (left && (!(key = b4(h + 504)) || ++steps > nb || !block(f, nb, key, h) || !sum_ok(h) || b4(h) != 16)) goto out;
    }
    ok = 1;
out:
    xfree(h); xfree(d); return ok;
}
static int file_wr(void *u, const u8 *b, u32 n) { return !broke() && f_write(u, b, n); }
int is_image(const char *n) { return ends_ci(n, ".dms") || ends_ci(n, ".adf") || ends_ci(n, ".adz"); }
/* Opens whatever was downloaded. *f may be swapped for the image that was in it. raw: a single file from Aminet, called name */
int arc_open(Lha *a, File **f, const char *name, int raw)
{
    u8 h[8]; u32 sz = f_size(*f); int dms, gz, adf; char p[PATHN], why[80]; why[0] = 0; memset(h, 0, 8); memset(a, 0, sizeof *a);
    if (f_seek(*f, 0)) f_read(*f, h, 8);
    dms = !memcmp(h, "DMS!", 4); adf = adf_kind(h, sz); gz = h[0] == 0x1f && h[1] == 0x8b && (!raw || ends_ci(name, ".adz"));
    if (dms || gz) {
        File *t = f_open(home(p, "cache/disk"), 'w'); int ok; if (!t) { scpy(a->why, sizeof a->why, T("the disk is full")); return 0; }
        ok = dms ? dms_open(*f, t, why, sizeof why) : f_seek(*f, 0) && gunzip(*f, file_wr, t);
        if (!f_close(t) && ok) { ok = 0; scpy(why, sizeof why, "the disk is full"); }
        if (ok && (t = f_open(p, 'r'))) { if (adf_open(a, t)) { f_close(*f); *f = t; return 1; } f_close(t); }
        else if (!strcmp(why, "the disk is full") || !strcmp(why, "stopped") || !strcmp(why, "the file is damaged") || !strcmp(why, "the file is cut short")) { fs_delete(p); scpy(a->why, sizeof a->why, tr(why)); return 0; }
        fs_delete(p);
    } else if (adf && adf_open(a, *f)) return 1;
    if (raw) {
        if (dms || gz || adf || is_image(name)) out(why[0] ? "  This disk image cannot be opened up (%s), so it is kept as it is.\n" : "  This floppy starts by itself and has no files to copy. Its image is kept as it is.\n", tr(why));
        return lha_raw(a, *f, name);
    }
    if (dms || adf) { scpy(a->why, sizeof a->why, T(why[0] ? why : "it is a floppy that starts by itself, with no files to copy")); return 0; }
    return lha_open(a, *f);
}
void arc_done(void) { char p[PATHN]; if (fs_kind(home(p, "cache/disk")) == 1) fs_delete(p); }
