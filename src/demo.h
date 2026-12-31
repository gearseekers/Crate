/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
/* demo.h - test builds only: plays the file "demo" as if someone sat at the window, one line per step.
 * k<text> type | r<hex> raw key | b<label> click a button | l<n> click list line n | s<name> take a picture | z<w>x<h> - | W<n> V<n> scroll the list, the categories | q quit */
static char *g_demo; static int g_demo_off, g_demostop;     /* X<n>: Stop is clicked at the n-th look during what comes next */
static void shot(const char *name)
{
    char p[PATHN], q[PATHN]; File *f; u8 *b; u32 n; long cgx;
    { int z, m = fs_assign_ok("SNAP:") ? 40 : 12; for (z = 0; z < m; z++) Delay(4); } fmt(p, sizeof p, "%s.png", name); home(q, "%s", p);
    if (fs_assign_ok("SNAP:") && (b = (u8 *)fs_load("SNAP:window-0001.png", &n, 4u << 20))) { fs_save(q, b, n); xfree(b); return; }
    if (!(cgx = OpenLibrary("Picasso96API.library", 2))) return;
    { register long a0 __asm__("a0"), d0 __asm__("d0"), d1 __asm__("d1"), a1 __asm__("a1"), d2 __asm__("d2"), d3 __asm__("d3"), d4 __asm__("d4"), d5 __asm__("d5");
      static long base; static struct { u8 *mem; short bpr, pad; long fmt; } ri; int w = W16(8), h = W16(10); u8 hd[4];
      base = cgx; b = xalloc((u32)w * (u32)h * 3); ri.mem = b; ri.bpr = (short)(w * 3); ri.fmt = 2;     /* RGBFB_R8G8B8 */
      a0 = (long)&ri; d0 = 0; d1 = 0; a1 = g_rp; d2 = 0; d3 = 0; d4 = w; d5 = h;
      __asm__ __volatile__("move.l %%a6,-(%%sp)\n\tmove.l %8,%%a6\n\tjsr -108(%%a6)\n\tmove.l (%%sp)+,%%a6" : "+a"(a0), "+d"(d0), "+d"(d1), "+a"(a1) : "d"(d2), "d"(d3), "d"(d4), "d"(d5), "m"(base) : "cc", "memory");
      hd[0] = (u8)(w >> 8); hd[1] = (u8)w; hd[2] = (u8)(h >> 8); hd[3] = (u8)h;
      if ((f = (fmt(q, sizeof q, "PROGDIR:%s.rgb", name), f_open(q, 'w')))) { f_write(f, hd, 4); f_write(f, b, (u32)w * (u32)h * 3); f_close(f); }
      xfree(b); }
    CloseLibrary(cgx);
}
static int demo_step(void)
{
    char p[PATHN], *e, *l; int i;
    if (g_demo_off) return 0;
    if (!g_demo && !(g_demo = fs_load(home(p, "demo"), 0, 65536))) { g_demo_off = 1; return 0; }
    l = g_demo; if (!*l) { g_demo_off = 1; return 0; }
    e = strchr(l, '\n'); if (e) { *e = 0; g_demo = e + 1; } else g_demo = l + strlen(l);
    { char z[200]; File *f = f_open(home(p, "demo.log"), 'a'); int n = fmt(z, 200, "%s state %d top %u nlog %u sel %s\n", l, g_state, g_top, g_nlog, g_sel); f_write(f, z, (u32)n); if (g_nlog) { f_write(f, g_log[g_nlog - 1], strlen(g_log[g_nlog - 1])); f_write(f, "\n", 1); } f_close(f); }
    if (*l == 'k') for (l++; *l; l++) key(*l == '^' ? 27 : *l == '~' ? 8 : *l == '|' ? 13 : *l);
    else if (*l == 'r') { int c = 0; for (l++; *l; l++) c = c * 16 + (is_digit(*l) ? *l - '0' : lc(*l) - 'a' + 10); raw(c, 0); }
    else if (*l == 'b') { int w; for (w = 0; w < 2; w++) for (i = 0; i < g_nbtn; i++) if (w ? !strncmp(g_btn[i].label, l + 1, strlen(l + 1)) : !strcmp(g_btn[i].label, l + 1)) { int x = g_btn[i].x + 3, y = g_btn[i].y + 3; mouse(0x68, x, y); mouse(0xE8, x, y); return 1; } fs_save(home(p, "demo.err"), l, strlen(l)); }
    else if (*l == 'l') { i = (int)to_u32(l + 1); mouse(0x68, LX + 30, LY + 3 + HH + i * g_rowh); mouse(0xE8, LX + 30, LY + 3 + HH + i * g_rowh); }
    else if (*l == 'c') { i = (int)to_u32(l + 1); mouse(0x68, CX + 10, LY + 3 + HH + i * g_crowh); mouse(0xE8, CX + 10, LY + 3 + HH + i * g_crowh); }
    else if (*l == 'p') {                                 /* put text on a clipboard nobody uses, then paste it */
        long port = CreateMsgPort(), rq = CreateIORequest(port, 52); u32 n = strlen(l + 1), z = 20 + n + (n & 1); u8 b[300];
        g_unit = 9; if ((char)OpenDevice("clipboard.device", 9, rq, 0)) { fs_save(home(p, "demo.err"), "clip", 4); return 1; }
        memset(b, 0, sizeof b); memcpy(b, "FORM", 4); *(u32 *)(b + 4) = z - 8; memcpy(b + 8, "FTXTCHRS", 8); *(u32 *)(b + 16) = n; memcpy(b + 20, l + 1, n);
        *(u16 *)(rq + 28) = 3; *(u32 *)(rq + 36) = z; *(u8 **)(rq + 40) = b; *(u32 *)(rq + 44) = 0; *(u32 *)(rq + 48) = 0; DoIO(rq); *(u16 *)(rq + 28) = 4; DoIO(rq);
        CloseDevice(rq); DeleteIORequest(rq); DeleteMsgPort(port); paste();
    }
    else if (*l == 'W') scroll_to((i32)g_top + (l[1] == '-' ? -(i32)to_u32(l + 2) : (i32)to_u32(l + 1)));      /* the wheel */
    else if (*l == 'V') cat_scroll(g_ctop + (l[1] == '-' ? -(int)to_u32(l + 2) : (int)to_u32(l + 1)));
    else if (*l == 'D') scpy(g_pick, PATHN, l + 1);      /* what the drawer requester will answer */
    else if (*l == 's') shot(l + 1);
    else if (*l == 'X') g_demostop = (int)to_u32(l + 1);
    else if (*l == 'm') act(100 + (int)to_u32(l + 1));
    else if (*l == 'w') Delay((long)to_u32(l + 1) * 50);
    else if (*l == 'q') g_closing = 1;
    return 1;
}
/* "wbstart <name>": have Workbench itself open an icon from our drawer, exactly as a double-click does */

int wbstart(const char *name) { char p[PATHN]; int ok; if (!(WorkbenchBase = OpenLibrary("workbench.library", 44))) return 5; ok = (int)OpenWorkbenchObjectA(!cicmp(name, "ram") ? "RAM:" : !cicmp(name, "ramdrawer") ? "RAM:Crate" : !cicmp(name, "ramcrate") ? "RAM:Crate/crate" : home(p, "%s", name), 0); CloseLibrary(WorkbenchBase); return ok ? 0 : 10; }
/* "look": is a Crate window open on Workbench? */
int look(void)
{
    long s, w; int n = 0;
    if (!(IntuitionBase = OpenLibrary("intuition.library", 37))) return 20;
    if ((s = LockPubScreen(0))) { for (w = *(long *)(s + 4); w; w = *(long *)w) if (*(char **)(w + 32) && !strcmp(*(char **)(w + 32), APP)) { n++; out("open: %d x %d at %d, %d\n", *(short *)(w + 8), *(short *)(w + 10), *(short *)(w + 4), *(short *)(w + 6)); } UnlockPubScreen(0, s); }
    CloseLibrary(IntuitionBase); IntuitionBase = 0; out("%d window(s)\n", n);
    return n ? 0 : 5;
}
/* "depth": what Workbench's screen says of itself, and what we make of it */
int depth(void)
{
    long s, bm, l; if (!(IntuitionBase = OpenLibrary("intuition.library", 37)) || !(GfxBase = OpenLibrary("graphics.library", 39)) || !(s = LockPubScreen(0))) return 20;
    bm = *(long *)(s + 84 + 4); out("screen %d x %d: BMA_WIDTH %d, BMA_DEPTH %d", *(short *)(s + 12), *(short *)(s + 14), (int)GetBitMapAttr(bm, 8), (int)GetBitMapAttr(bm, 4));
    if ((l = OpenLibrary("cybergraphics.library", 40))) { out(", card's own %d, depth %d", (int)cgx_attr(l, bm, 0x80000008u), (int)cgx_attr(l, bm, 0x80000007u)); CloseLibrary(l); }
    out(", so %d\n", depth_of(bm)); UnlockPubScreen(0, s); CloseLibrary(GfxBase); CloseLibrary(IntuitionBase); GfxBase = IntuitionBase = 0; return 0;
}
/* "nettest": fetch every address in the file "urls" (S = strict, N = normal, K = normal and keep it) and say how it went */
int nettest(void)
{
    char p[PATHN], q[PATHN], why[300], hx[65], *t = fs_load(home(p, "urls"), 0, 65536), *l = t, *e; int rc = 0;
    if (!t) return 5;
    for (; *l && (e = strchr(l, '\n')); l = e + 1) {
        i32 a[3], b[3]; int ok; *e = 0; if (l[1] != ' ') continue;
        DateStamp(a); ok = http_get(l + 2, home(q, "cache/nettest"), 0, 8u << 20, *l == 'S', why, sizeof why); DateStamp(b);
        out("%c %s\n   ", *l, l + 2);
        if (ok) { File *f = f_open(q, 'r'); u32 n = f_size(f); f_close(f); sha256_file(q, hx); hx[16] = 0; out("ok, %u bytes, %s", n, hx); if (*l == 'K') { char k[PATHN]; const char *lf = strrchr(l, '/'); home(k, "%s", lf ? lf + 1 : "kept"); fs_delete(k); fs_rename(q, k); } else fs_delete(q); } else { out("NO: %s", why); rc = 5; }
        out(" [%u ms, %s]\n", (u32)((b[1] - a[1]) * 60000 + (b[2] - a[2]) * 20), tls_kind());
    }
    xfree(t); return rc;
}

/* ---- for tests/hw.py: made-up files in the real C:, LIBS: and programs drawer ---- */
static int hw_cb(void *u, const char *n, int k) { (void)k; if (!cincmp(n, "cr-", 3) || has_ci(n, ".cr-")) { out("LEFTOVER %s%s\n", (const char *)u, n); } return 1; }
static int tidy_cb(void *u, const char *n, int k) { char p[PATHN]; (void)u; if (k == 1) { fs_delete(home(p, "backup/%s", n)); return 0; } return 1; }
int hwtest(const char *w)
{
    static const char *const F[] = {"C:CrateTstCmd", "C:CrateTstOld", "LIBS:cratetst.library", "SYS:Programs/CrateTst/x", "SYS:Programs/CrateTst/y", "S:User-Startup", 0}; static const char OLD[] = "\0\0\3\xf3 $VER: cratetst.library 1.0 (1.1.94)\r\n";
    int i; char p[PATHN];
    if (!cicmp(w, "setup")) return fs_save(F[0], "the original", 12) && fs_save(F[2], OLD, sizeof OLD - 1) ? 0 : 20;
    if (!cicmp(w, "clean")) { for (i = 0; i < 5; i++) if (fs_kind(F[i])) fs_delete(F[i]); if (fs_kind("SYS:Programs/CrateTst")) fs_delete("SYS:Programs/CrateTst"); return 0; }
    if (!cicmp(w, "edit")) return fs_save(F[3], "edited by the user", 18) ? 0 : 20;
    if (!cicmp(w, "close")) {                             /* click the close gadget of the drawer requester */
        long b = OpenLibrary("intuition.library", 37), sc, wi = 0, port = CreateMsgPort(); static u8 m[52] __attribute__((aligned(4))); if (!b || !port) return 20;
        Forbid();
        for (sc = *(long *)(b + 60); sc && !wi; sc = *(long *)sc) for (wi = *(long *)(sc + 4); wi; wi = *(long *)wi) { const char *t = *(const char **)(wi + 32); if (t && strstr(t, "should ") && strstr(t, " go?")) break; }
        if (wi && *(long *)(wi + 86)) { *(long *)(m + 14) = port; *(u16 *)(m + 18) = 52; *(u32 *)(m + 20) = 0x200; *(long *)(m + 44) = wi; PutMsg(*(long *)(wi + 86), m); }
        Permit();
        if (wi) WaitPort(port);
        out(wi ? "closed\n" : "no requester\n"); DeleteMsgPort(port); CloseLibrary(b); return 0;
    }
    if (!cicmp(w, "tidy")) {                              /* what these tests put in Crate's own drawer, and the backups they made */
        static const char *const T[] = {"packages.json", "packages.json.sig", "tsta-1.lha", "tsta-2.lha", "tsta-3.lha", "tsts-1.lha", "tsts-2.lha", "tsts-3.lha", "crate-0.8.lha", "crate-previous", "demo", "demo.log", "demo.err", "urls", "INDEX.gz", "TREE", "RECENT", "repos.keep", 0};
        for (i = 0; T[i]; i++) if (fs_kind(home(p, "%s", T[i])) == 1) fs_delete(p);
        for (i = 0; i < 40; i++) fs_list(home(p, "backup"), tidy_cb, 0);
        return 0;
    }
    if (!cicmp(w, "newer")) return fs_save(F[2], "\0\0\3\xf3 $VER: cratetst.library 9.0 (1.1.94)\r\n", 42) ? 0 : 20;
    if (!cicmp(w, "hold")) { File *f = f_open(F[2], 'r'); if (!f) return 20; Delay(500); f_close(f); return 0; }
    for (i = 0; F[i]; i++) { u32 n, j, h = 2166136261u; char *t = fs_load(F[i], &n, 1u << 20); if (!t) { out("%s -\n", F[i]); continue; } for (j = 0; j < n; j++) h = (h ^ (u8)t[j]) * 16777619u; out("%s %u %08x\n", F[i], n, h); xfree(t); }
    out("journal %d\n", fs_kind(home(p, "journal")));
    fs_list("C:", hw_cb, "C:"); fs_list("LIBS:", hw_cb, "LIBS:"); fs_list("S:", hw_cb, "S:"); fs_list("SYS:Programs/CrateTst", hw_cb, "CrateTst/");
    return 0;
}
/* "wipe HOME=ctry": the try-out drawer goes again, and only that one */
static char g_wn[64][108]; static int g_wk;
static int wipe_cb(void *u, const char *n, int k) { (void)u; (void)k; if (g_wk < 64) scpy(g_wn[g_wk++], 108, n); return 1; }
int wipe(const char *d)
{
    char p[PATHN]; int i, n; for (;;) { g_wk = 0; fs_list(d, wipe_cb, 0); if (!g_wk) break; n = g_wk; { char (*c)[108] = xalloc(64 * 108); memcpy(c, g_wn, 64 * 108); for (i = 0; i < n; i++) { fmt(p, sizeof p, "%s/%s", d, c[i]); if (fs_kind(p) == 2 ? !wipe(p) : !fs_delete(p)) { xfree(c); return 0; } } xfree(c); } }
    return fs_delete(d);
}
/* "harvest <from> <to>": which packages bring pictures of themselves? Unpacks those into our drawer as h-<n>-<k>.<ext> */
typedef struct { u32 from, to, at; } Hv; static char (*g_hid)[64]; static u32 g_hn;
static int hv_cb(void *u, const Rec *r) { (void)u; if (!(g_hn & 63)) g_hid = xrealloc(g_hid, (g_hn + 64) * 64); scpy(g_hid[g_hn++], 64, r->id); return 1; }
static int hv_wr(void *u, const u8 *b, u32 n) { return f_write(u, b, n); }
int harvest(u32 from, u32 to)
{
    static const char *const X[] = {".png", ".jpg", ".jpeg", ".gif", ".iff", ".ilbm", ".lbm", ".pic", ".ham", ".ham8", 0}, *const H[] = {"screen", "shot", "grab", "snap", "preview", "demo", "scr", "pic", 0}; u32 i;
    repos_load(); cat_each(0, hv_cb, 0);
    for (i = from; i < to && i < g_hn && !broke(); i++) {
        Pkg *p = cat_find(0, g_hid[i]); char ar[PATHN], q[PATHN]; File *f; Lha a; u32 e; int k = 0, x, h; if (!p) continue;
        out("= %u %s %u\n", i, p->id, p->size);
        if (!p->nurl || p->size > 5u << 20 || !download(p, ar)) { out("  skipped\n"); pkg_free(p); continue; }
        if ((f = f_open(ar, 'r'))) {
            if (lha_open(&a, f)) for (e = 0; e < a.n; e++) {
                const char *n = a.e[e].name, *l = strrchr(n, '/'); int named = 0; File *w; if (a.e[e].dir || a.e[e].size < 2000) continue;
                for (x = 0; X[x] && !ends_ci(n, X[x]); x++) ;
                if (!X[x]) continue;
                for (h = 0; H[h]; h++) named |= has_ci(n, H[h]);
                (void)l; out("  %s%s %u", named ? "* " : "", n, a.e[e].size);
                if (k < 8 && a.e[e].size < 1500000u && (w = f_open(home(q, "h-%u-%d%s", i, k, X[x]), 'w'))) { lha_unpack(f, &a.e[e], hv_wr, w); f_close(w); out(" -> h-%u-%d%s", i, k++, X[x]); }
                out("\n");
            }
            lha_free(&a); f_close(f);
        }
        fs_delete(ar); pkg_free(p);
    }
    return 0;
}
static int unh_cb(void *u, const char *n, int k) { (void)u; if (k == 1 && n[0] == 'h' && n[1] == '-' && g_wk < 64) scpy(g_wn[g_wk++], 108, n); return 1; }
int unharvest(void) { char p[PATHN], h[PATHN]; int i; home(h, "%s", ""); for (;;) { g_wk = 0; fs_list(h, unh_cb, 0); if (!g_wk) return 0; for (i = 0; i < g_wk; i++) if (!fs_delete(home(p, "%s", g_wn[i]))) return 5; } }
/* "plant <file>": thumbnails as if they had come with the Gear Seekers list; "plant -": gone again, with the pictures looked at */
int plant(const char *f) { char p[PATHN], q[PATHN]; home(p, "repos/gearseekers.pic"); if (*f != '-') return copy_file(home(q, "%s", f), p) ? 0 : 5; if (fs_kind(p) == 1) fs_delete(p); return 0; }
/* "broom <list>": deletes the files named in it, one to a line, from Crate's own drawer only; the list goes last */
int broom(const char *list)
{
    char p[PATHN], *t = fs_load(home(p, "%s", list), 0, 65536), *l, *e; int n = 0, miss = 0; if (!t) return 20;
    for (l = t; (e = strchr(l, '\n')); l = e + 1) { *e = 0; if (!*l || strchr(l, '/') || strchr(l, ':') || !cicmp(l, "crate")) continue; if (fs_kind(home(p, "%s", l)) != 1) miss++; else if (fs_delete(p)) n++; else out("%s stays\n", l); }
    out("%d deleted, %d not there\n", n, miss); xfree(t); return fs_delete(home(p, "%s", list)) ? 0 : 5;
}

/* "scanall <KB>": which libraries every package in the lists mentions, into scan.txt. Goes on where it stopped */
static int sa_wr(void *u, const u8 *p, u32 n) { Look *w = u; if (!w->no) look_feed(w, p, n); return !broke(); }
static u32 sa_max;
static int sa_cb(void *u, const Rec *c)
{
    char h[PATHN], ar[PATHN], *t, m[90]; Pkg *p; File *f, *o; Lha a; u32 i; (void)u; if (broke()) return 0;
    fmt(m, sizeof m, "\n%s:", c->id); t = fs_load(home(h, "scan.txt"), 0, 1u << 20); if (t && strstr(t, m)) { xfree(t); return 1; } xfree(t);
    p = cat_find(*(int *)u, c->id); if (!p) return 1;
    out("%s\n", c->id); look_clear();
    if ((p->size >> 10) <= sa_max && !need_tls(p) && download(p, ar) && (f = f_open(ar, 'r'))) {
        if (lha_open(&a, f)) { for (i = 0; i < a.n && !broke(); i++) if (!a.e[i].dir && !ends_ci(a.e[i].name, ".info")) { Look w; memset(&w, 0, sizeof w); lha_unpack(f, &a.e[i], sa_wr, &w); } }
        f_close(f); fs_delete(ar);
    }
    if (broke()) { pkg_free(p); return 0; }
    o = f_open(home(h, "scan.txt"), 'a'); f_write(o, m, strlen(m)); { extern int needs_dump(File *); needs_dump(o); } f_close(o); pkg_free(p); return 1;
}
int scanall(const char *kb_) { int r = repo_index("amipkg"); sa_max = to_u32(kb_); if (r < 0) return 5; cat_each(r, sa_cb, &r); return 0; }
/* "fetch <list>": reads things for a look-alike set-up. L dir = list it, T file = show it, G path = put it in fetch.pak (a drawer: all in it), P = what runs, A = assigns */
static File *fe_o; static char fe_d[PATHN];
static void fe_put(const char *path) { u32 n; char *b = fs_load(path, &n, 8u << 20); u8 h[6]; u32 l = strlen(path); if (!b) { out("no %s\n", path); return; } h[0] = (u8)(l >> 8); h[1] = (u8)l; h[2] = (u8)(n >> 24); h[3] = (u8)(n >> 16); h[4] = (u8)(n >> 8); h[5] = (u8)n; f_write(fe_o, h, 6); f_write(fe_o, path, l); f_write(fe_o, b, n); xfree(b); out("got %s %u\n", path, n); }
static int fe_ls(void *u, const char *n, int k) { (void)u; out("%s%s  ", n, k == 2 ? "/" : ""); return 1; }
static int fe_all(void *u, const char *n, int k) { char d[PATHN], p[PATHN]; scpy(d, PATHN, u); if (fmt(p, PATHN, "%s%s%s", d, d[strlen(d) - 1] == ':' ? "" : "/", n) < 0) return 1; if (k == 2) fs_list(p, fe_all, p); else fe_put(p); return 1; }
int fetch(const char *list)
{
    char p[PATHN], *t = fs_load(home(p, "%s", list), 0, 65536), *l, *e; if (!t) return 20; fe_o = f_open(home(p, "fetch.pak"), 'w'); (void)fe_d;
    for (l = t; (e = strchr(l, '\n')); l = e + 1) {
        *e = 0; if (*l == 'L') { out("\n[%s]\n", l + 2); fs_list(l + 2, fe_ls, 0); out("\n"); }
        else if (*l == 'T') { char *b = fs_load(l + 2, 0, 65536), *c; out("\n[%s]\n", l + 2); for (c = b; c && *c; c++) if ((u8)*c < 10) *c = '?'; if (b) { char *a = b, *z; for (; a && *a; a = z ? z + 1 : 0) { if ((z = strchr(a, '\n'))) *z = 0; out("%s\n", a); } } xfree(b); }
        else if (*l == 'G') { if (fs_kind(l + 2) == 2) { char d[PATHN]; scpy(d, PATHN, l + 2); fs_list(d, fe_all, d); } else fe_put(l + 2); }
        else if (*l == 'P') { int k; long s; Forbid(); { static char m[6000]; u32 n = 0; m[0] = 0; for (k = 0; k < 2; k++) for (s = *(long *)(SysBase + (k ? 420 : 406)); s && *(long *)s; s = *(long *)s) if (*(char **)(s + 10) && n < 5900) n += (u32)fmt(m + n, 90, "%s | ", *(char **)(s + 10)); Permit(); out("%s\n", m); } }
    }
    f_close(fe_o); xfree(t); return 0;
}
/* "unfetch <pak>": the other way round, on an emulated Amiga. What was there goes to SYS:BeforeLook, once */
static int mk_all(char *p) { char *s = strchr(p, ':'); for (s = s ? s + 1 : p; (s = strchr(s, '/')); s++) { *s = 0; if (fs_kind(p) != 2) fs_mkdir(p); *s = '/'; } return 1; }
int unfetch(const char *pak)
{
    char p[PATHN], q[PATHN], *c; u32 n, i = 0; u8 *d = (u8 *)fs_load(home(p, "%s", pak), &n, 16u << 20); int k = 0, bad = 0; if (!d) return 20;
    if (fs_kind("SYS:BeforeLook") != 2) fs_mkdir("SYS:BeforeLook");
    while (i + 6 < n) {
        u32 l = (u32)d[i] << 8 | d[i + 1], z = (u32)d[i + 2] << 24 | (u32)d[i + 3] << 16 | (u32)d[i + 4] << 8 | d[i + 5]; i += 6; memcpy(p, d + i, l); p[l] = 0; i += l;
        if (fs_kind(p) == 1) { fmt(q, PATHN, "SYS:BeforeLook/%s", p); if ((c = strchr(q + 5, ':'))) *c = '/'; if (!fs_kind(q)) { mk_all(q); copy_file(p, q); } }
        mk_all(p); if (fs_save(p, d + i, z)) k++; else { bad++; out("not %s\n", p); } i += z;
    }
    out("%d put, %d not\n", k, bad); xfree(d); return bad ? 5 : 0;
}
/* "pens": the first 32 colours of Workbench's screen, and which pens it draws with */
int pens(void)
{
    long s, dri, i; u32 *t = xalloc(97 * 4); u16 *pp;
    IntuitionBase = OpenLibrary("intuition.library", 37); GfxBase = OpenLibrary("graphics.library", 39); s = LockPubScreen(0); if (!s) return 20;
    GetRGB32(*(long *)(s + 48), 0, 32, t); for (i = 0; i < 32; i++) out("%d:%02x%02x%02x ", (int)i, t[i * 3] >> 24, t[i * 3 + 1] >> 24, t[i * 3 + 2] >> 24); out("\n");
    dri = GetScreenDrawInfo(s); pp = *(u16 **)(dri + 4); for (i = 0; i < 20 && pp[i] != 0xffff; i++) out("%d=%u ", (int)i, pp[i]); out("\n");
    FreeScreenDrawInfo(s, dri); UnlockPubScreen(0, s); return 0;
}

/* "libcheck": every name in the lists: what brings it, and is it here? */
int libcheck(void)
{
    int r, x; char p[PATHN], *t, *l, *e, *c; extern int needs_here(const char *);
    for (r = 0; r < g_nrepo; r++) if ((t = fs_load(home(p, "repos/%s.lib", g_repo[r].id), 0, 1u << 18))) {
        for (l = t; (e = strchr(l, '\n')); l = e + 1) { Pkg *k; *e = 0; if (!(c = strchr(l, ' ')) || c[1] == '-') continue; *c = 0; k = needs_pkg(l, &x); out("%-24s %-28s %s\n", l, k ? k->id : "NOBODY", needs_here(l) ? "here" : "-"); pkg_free(k); }
        xfree(t); }
    return 0;
}

/* "grab <list>": files from Aminet, in one piece (fetch.pak), to test with */
int grab(const char *list)
{
    char p[PATHN], q[PATHN], why[200], *t = fs_load(home(p, "%s", list), 0, 65536), *l, *e; u8 h[6]; if (!t) return 20; fe_o = f_open(home(p, "fetch.pak"), 'w');
    for (l = t; (e = strchr(l, '\n')); l = e + 1) {
        u32 n, k; u8 *d; *e = 0; if (!am_fetch(l, home(q, "cache/grab"), 8u << 20, why, sizeof why)) { out("%s: %s\n", l, why); continue; }
        d = (u8 *)fs_load(q, &n, 8u << 20); if (!d) continue;
        k = strlen(l); h[0] = (u8)(k >> 8); h[1] = (u8)k; h[2] = (u8)(n >> 24); h[3] = (u8)(n >> 16); h[4] = (u8)(n >> 8); h[5] = (u8)n;
        f_write(fe_o, h, 6); f_write(fe_o, l, k); f_write(fe_o, d, n); xfree(d); fs_delete(q); out("%s %u\n", l, n);
    }
    f_close(fe_o); xfree(t); return 0;
}
