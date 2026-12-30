/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
/* rt_amiga.c - the runtime on AmigaOS: exec and dos.library only, no C library. */
#include "rt.h"
#include "stubs.h"
#include "app.h"
long DOSBase, SocketBase, IntuitionBase, GfxBase;
int g_ui;                                               /* the window is open: talk to it instead of the Shell */
static long g_wbdir;
static long g_out;
static void *g_jmp[5];

/* ---- compiler support ---- */
void *memcpy(void *d, const void *s, size_t n)
{
    u8 *a = d; const u8 *b = s;
    if (n > 15 && !(((u32)a ^ (u32)b) & 1)) {
        if ((u32)a & 1) { *a++ = *b++; n--; }
        for (; n >= 4; n -= 4) { *(u32 *)a = *(const u32 *)b; a += 4; b += 4; }
    }
    while (n--) *a++ = *b++;
    return d;
}
void *memmove(void *d, const void *s, size_t n)
{
    u8 *a = d; const u8 *b = s;
    if (a <= b || a >= b + n) return memcpy(d, s, n);
    while (n--) a[n] = b[n];
    return d;
}
void *memset(void *d, int c, size_t n) { u8 *a = d; while (n--) *a++ = (u8)c; return d; }
int memcmp(const void *x, const void *y, size_t n)
{ const u8 *a = x, *b = y; for (; n; n--, a++, b++) if (*a != *b) return *a - *b; return 0; }
size_t strlen(const char *s) { const char *p = s; while (*p) p++; return (size_t)(p - s); }
int strcmp(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return (u8)*a - (u8)*b; }
int strncmp(const char *a, const char *b, size_t n)
{ for (; n; n--, a++, b++) { if (*a != *b) return (u8)*a - (u8)*b; if (!*a) break; } return 0; }
char *strchr(const char *s, int c) { for (;; s++) { if (*s == (char)c) return (char *)s; if (!*s) return 0; } }
char *strrchr(const char *s, int c) { const char *r = 0; for (;; s++) { if (*s == (char)c) r = s; if (!*s) return (char *)r; } }
char *strstr(const char *h, const char *n)
{ size_t l = strlen(n); for (; *h; h++) if (!strncmp(h, n, l)) return (char *)h; return l ? 0 : (char *)h; }

static u32 divmod(u32 n, u32 d, u32 *r)
{
    u32 q = 0, m = 0; int i;
    if (d < 0x10000) {                      /* two hardware divides */
        u32 hi = n >> 16, a, b;
        __asm__("divu.w %1,%0" : "+d"(hi) : "d"((u16)d) : "cc");
        a = hi & 0xffff; b = (hi & 0xffff0000u) | (n & 0xffff);
        __asm__("divu.w %1,%0" : "+d"(b) : "d"((u16)d) : "cc");
        *r = b >> 16; return (a << 16) | (b & 0xffff);
    }
    for (i = 0; i < 32; i++) { m = (m << 1) | (n >> 31); n <<= 1; q <<= 1; if (m >= d) { m -= d; q |= 1; } }
    *r = m; return q;
}
u32 __udivsi3(u32 a, u32 b) { u32 r; return divmod(a, b, &r); }
u32 __umodsi3(u32 a, u32 b) { u32 r; divmod(a, b, &r); return r; }
i32 __divsi3(i32 a, i32 b) { u32 r, q = divmod(a < 0 ? 0u - (u32)a : (u32)a, b < 0 ? 0u - (u32)b : (u32)b, &r); return (a ^ b) < 0 ? (i32)(0u - q) : (i32)q; }
i32 __modsi3(i32 a, i32 b) { u32 r; divmod(a < 0 ? 0u - (u32)a : (u32)a, b < 0 ? 0u - (u32)b : (u32)b, &r); return a < 0 ? (i32)(0u - r) : (i32)r; }

/* ---- memory: everything is tracked, so any exit gives it all back ---- */
typedef struct Mem { struct Mem *next, *prev; u32 size, want; } Mem;
static Mem g_mem; static int g_catch;
#ifdef FAULTS
/* test builds: a marked strip behind every piece of memory. Writing past the end shows at the next free, or at the end. */
#define GUARD 16
static void intact(Mem *m)
{
    u8 *e = (u8 *)m + m->size, *g = (u8 *)(m + 1) + m->want;
    for (; g < e; g++) if (*g != 0xA5) { static int once; if (!once++) { g_ui = g_catch = 0; out("*** memory overrun: %u bytes asked, byte %d written ***\n", m->want, (int)(g - (u8 *)(m + 1))); quit(88); } return; }
}
static void all_intact(void) { Mem *m; for (m = g_mem.next; m; m = m->next) intact(m); }
#else
#define GUARD 0
#define intact(m) do {} while (0)
#define all_intact() do {} while (0)
#endif
void *xalloc(u32 n)
{
    Mem *m; u32 want = n;
    n = ((n + 7) & ~7u) + sizeof(Mem) + GUARD;
    m = (Mem *)AllocMem(n, 0x10000);
    if (!m) { err("Not enough memory (%u bytes wanted).\n", n); quit(20); }
    m->size = n; m->next = g_mem.next; m->prev = &g_mem;
#ifdef FAULTS
    m->want = want; memset((u8 *)(m + 1) + want, 0xA5, n - sizeof(Mem) - want);
#else
    (void)want;
#endif
    if (m->next) m->next->prev = m;
    g_mem.next = m;
    return m + 1;
}
void xfree(void *p)
{
    Mem *m = p;
    if (!m) return;
    m--; intact(m); m->prev->next = m->next; if (m->next) m->next->prev = m->prev;
#ifdef FAULTS
    { u32 z = m->size; memset(m + 1, 0xDD, z - sizeof(Mem)); }      /* so that reading it afterwards shows */
#endif
    FreeMem(m, m->size);
}
void *xrealloc(void *p, u32 n)
{
    void *q; u32 old;
    if (!p) return xalloc(n);
#ifdef FAULTS
    old = ((Mem *)p - 1)->want;
#else
    old = ((Mem *)p - 1)->size - sizeof(Mem);
#endif
    if (n <= old) return p;
    q = xalloc(n); memcpy(q, p, old); xfree(p);
    return q;
}

/* ---- console ---- */
static void vout(const char *f, va_list a)
{
    static char b[2400]; static u8 half; int n = vfmt(b, sizeof b, tr(f), a);      /* half: a counting line stands there, to be wiped first */
    if (!g_ui && g_out) { if (half && b[0] != '\r') Write(g_out, "\r                                        \r", 42); half = b[0] == '\r' && b[strlen(b) - 1] == ' '; }
    said(b); if (g_ui) ui_text(b);
    else if (g_out) Write(g_out, b, n < 0 ? (int)strlen(b) : n);
}
void out(const char *f, ...) { va_list a; va_start(a, f); vout(f, a); va_end(a); }
int err(const char *f, ...) { va_list a; va_start(a, f); vout(f, a); va_end(a); return 0; }
int broke(void) { return g_ui ? ui_stop() : (SetSignal(0, 0) & 0x1000) != 0; }
int ask(const char *q)
{
    char b[80]; long in;
    if (g_ui) return ui_ask();
    in = Input();
    { const char *yn = T("(y/N)"); out("%s %s ", tr(q), yn);
    if (!in || !IsInteractive(in)) { out("\nNot running in a Shell window, so nobody can answer. Add YES to go ahead.\n"); return 0; }
    if (!FGets(in, b, sizeof b - 1)) return 0;
    return lc(b[0]) == 'y' || (yn[0] == '(' && lc(b[0]) == lc(yn[1])); }
}

/* ---- files ---- */
struct File { long fh; int mode, bad; struct File *next; u32 pos, len; u8 buf[4096]; };
static File *g_files;
#ifdef FAULTS
/* test builds: die without any clean-up at the Nth change to the disk, like a power cut */
int g_fault = -1;
static void fault(void) { if (g_fault >= 0 && g_fault-- == 0) { out("*** simulated power cut ***\n"); quit(77); } }
static void torn(File *f) { if (!g_fault) { Write(f->fh, f->buf, f->pos / 2); f->pos = 0; } fault(); }
#else
#define fault() do {} while (0)
#define torn(f) do {} while (0)
#endif
File *f_open(const char *p, int mode)
{
    File *f; long h;
    if (mode != 'r') fault();
    h = Open(p, mode == 'w' ? 1006 : mode == 'a' ? 1004 : 1005);
    if (!h) return 0;
    if (mode == 'a') Seek(h, 0, 1);
    f = xalloc(sizeof *f); f->fh = h; f->mode = mode; f->next = g_files; g_files = f;
    return f;
}
static void f_flush(File *f)
{
    if (f->mode != 'r' && f->pos) { torn(f); if (Write(f->fh, f->buf, f->pos) != (long)f->pos) f->bad = 1; f->pos = 0; }
}
i32 f_read(File *f, void *p, u32 n)
{
    u8 *d = p; u32 got = 0;
    while (n) {
        u32 k = f->len - f->pos;
        if (!k) {
            i32 r;
            if (n >= sizeof f->buf) {
                r = (i32)Read(f->fh, d, n); if (r < 0) return -1; if (!r) break;
                d += r; got += (u32)r; n -= (u32)r; continue;
            }
            r = (i32)Read(f->fh, f->buf, sizeof f->buf); if (r < 0) return -1; if (!r) break;
            f->pos = 0; f->len = (u32)r; continue;
        }
        if (k > n) k = n;
        memcpy(d, f->buf + f->pos, k); f->pos += k; d += k; got += k; n -= k;
    }
    return (i32)got;
}
int f_write(File *f, const void *p, u32 n)
{
    if (f->pos + n > sizeof f->buf) f_flush(f);
    if (n > sizeof f->buf) { if (Write(f->fh, p, n) != (long)n) f->bad = 1; }
    else { memcpy(f->buf + f->pos, p, n); f->pos += n; }
    return !f->bad;
}
int f_seek(File *f, u32 o) { f_flush(f); f->pos = f->len = 0; return Seek(f->fh, o, -1) != -1; }
u32 f_size(File *f) { long e; Seek(f->fh, 0, 1); e = Seek(f->fh, 0, -1); f->pos = f->len = 0; return (u32)e; }
int f_close(File *f)
{
    File **q = &g_files; int ok;
    f_flush(f);
    while (*q && *q != f) q = &(*q)->next;
    if (*q) *q = f->next;
    ok = Close(f->fh) && !f->bad;
    xfree(f);
    return ok;
}
typedef struct { i32 key, dtype; char name[108]; i32 prot, etype, size, blocks, date[3]; char comment[80]; u16 u, g; char res[32]; } Fib;
int fs_kind(const char *p)
{
    long l = Lock(p, -2); int k = 0; Fib *f;
    if (!l) return 0;
    f = (Fib *)AllocDosObject(2, 0);
    if (f) { if (Examine(l, f)) k = f->dtype > 0 ? 2 : 1; FreeDosObject(2, f); }
    UnLock(l);
    return k;
}
u32 fs_prot(const char *p) { long l = Lock(p, -2); u32 r = 0; Fib *f; if (!l) return 0; if ((f = (Fib *)AllocDosObject(2, 0))) { if (Examine(l, f)) r = (u32)f->prot; FreeDosObject(2, f); } UnLock(l); return r; }
u32 fs_when(const char *p) { long l = Lock(p, -2); u32 r = 0; Fib *f; if (!l) return 0; if ((f = (Fib *)AllocDosObject(2, 0))) { if (Examine(l, f)) r = ((u32)f->date[0] * 1440u + (u32)f->date[1]) * 60u + (u32)f->date[2] / 50u; FreeDosObject(2, f); } UnLock(l); return r; }
u32 now_secs(void) { i32 d[3]; DateStamp(d); return ((u32)d[0] * 1440u + (u32)d[1]) * 60u + (u32)d[2] / 50u; }
int fs_delete(const char *p) { fault(); SetProtection(p, 0); return DeleteFile(p) != 0; }
int fs_rename(const char *a, const char *b) { fault(); return Rename(a, b) != 0; }
int fs_mkdir(const char *p) { long l; fault(); l = CreateDir(p); if (!l) return 0; UnLock(l); return 1; }
int fs_protect(const char *p, u32 b) { return SetProtection(p, b) != 0; }
int fs_comment(const char *p, const char *c) { return SetComment(p, c) != 0; }
u32 fs_free_kb(const char *p)
{
    long l = Lock(p, -2); u32 r = 0xffffffffu; u32 *i;
    if (!l) return r;
    i = (u32 *)AllocMem(40, 0x10001);
    if (i && Info(l, i) && i[5] && i[3] > i[4]) {
        u32 fr = i[3] - i[4], bs = i[5];
        r = bs >= 1024 ? fr * (bs / 1024) : fr / (1024 / bs);
    } else if (i && i[5] && i[3] == i[4]) r = 0;
    if (i) FreeMem(i, 40);
    if (!cincmp(p, "RAM:", 4)) r = 0xffffffffu;       /* RAM: grows; its Info() always says full */
    UnLock(l);
    return r;
}
static int canon_ci(const char *path, char *o, u32 n)
{
    char t[400]; u32 e = strlen(path); long l;
    if (!scpy(t, sizeof t, path)) return 0;
    for (;;) {
        char *sl, *co;
        if ((l = Lock(t, -2))) break;
        sl = strrchr(t, '/'); co = strrchr(t, ':');
        if (sl && sl > co) *sl = 0;
        else if (co && co[1]) co[1] = 0;
        else return 0;
    }
    if (!NameFromLock(l, o, n)) { UnLock(l); return 0; }
    UnLock(l);
    e = strlen(t);
    if (path[e]) {
        const char *r = path + e; u32 k = strlen(o);
        if (*r == '/') r++;
        if (k && o[k - 1] != ':' && o[k - 1] != '/') { if (k + 1 >= n) return 0; o[k++] = '/'; }
        return scpy(o + k, n - k, r);
    }
    return 1;
}
int fs_canon(const char *path, char *o, u32 n) { return canon_ci(path, o, n); }
int fs_assign_ok(const char *p)
{
    const char *c = strchr(p, ':'); char nm[64]; long dl, r; u32 n;
    if (!c) return 1;
    n = (u32)(c - p);
    if (!n || n >= sizeof nm) return 0;
    memcpy(nm, p, n); nm[n] = 0;
    if (!cicmp(nm, "PROGDIR") || !cicmp(nm, "RAM") || !cicmp(nm, "SYS")) return 1;
    dl = LockDosList(29);                           /* devices, volumes, assigns, reading */
    r = FindDosEntry(dl, nm, 28);
    UnLockDosList(29);
    return r != 0;                                     /* never puts up an "insert volume" requester */
}
int fs_list(const char *d, int (*cb)(void *, const char *, int), void *u)
{
    long l = Lock(d, -2); Fib *f; int ok = 0;
    if (!l) return 0;
    f = (Fib *)AllocDosObject(2, 0);
    if (f && Examine(l, f) && f->dtype > 0) { ok = 1; while (ExNext(l, f)) if (!cb(u, f->name, f->dtype == 3 || f->dtype == 4 ? 3 : f->dtype > 0 ? 2 : 1)) break; }      /* 3 = a link to a drawer: following those can go round for ever */
    if (f) FreeDosObject(2, f);
    UnLock(l);
    return ok;
}
int fs_volumes(int (*cb)(void *, const char *), void *u)
{
    char v[24][34]; int n = 0, i; long dl = LockDosList(9), e = dl;      /* volumes, reading. Copied first: nothing may touch a disk while the list is locked */
    while (dl && n < 24 && (e = NextDosEntry(e, 8))) {
        const u8 *b = (const u8 *)(*(long *)(e + 40) << 2); u32 l;
        if (!*(long *)(e + 8) || !b || !(l = b[0]) || l > 31) continue;      /* no handler: the disk is not in */
        memcpy(v[n], b + 1, l); v[n][l] = ':'; v[n++][l + 1] = 0;
    }
    if (dl) UnLockDosList(9);
    for (i = 0; i < n; i++) if (!cb(u, v[i])) return 0;
    return 1;
}
int run_command(const char *cmd)
{
    long t[5]; char p[PATHN], *o; int rc;
    if (!g_ui) return (int)SystemTagList(cmd, 0);
    home(p, "cache/said");                               /* no Shell to print in: collect it and show it in the window */
    t[0] = 0x80000021; t[1] = Open("NIL:", 1005); t[2] = 0x80000022; t[3] = Open(p, 1006); t[4] = 0;
    rc = (int)SystemTagList(cmd, t);
    if (t[1]) Close(t[1]);
    if (t[3]) Close(t[3]);
    if ((o = fs_load(p, 0, 65536))) { char *l = o, *e; for (; (e = strchr(l, '\n')); l = e + 1) { *e = 0; out("  %s\n", l); } xfree(o); }
    fs_delete(p);
    return rc;
}
long WorkbenchBase;
int wb_open(const char *path)                            /* as a double-click would. Needs OS 3.5 or newer */
{
    int ok; if (!(WorkbenchBase = OpenLibrary("workbench.library", 44))) return 0;
    ok = (int)OpenWorkbenchObjectA(path, 0); CloseLibrary(WorkbenchBase); return ok != 0;
}
int open_window_apart(void)                              /* so the Shell is free again straight away */
{
    long t[7], l = GetProgramDir(); char d[PATHN], leaf[108], c[PATHN + 140]; const char *n;
    if (!l || !NameFromLock(l, d, PATHN) || !GetProgramName(leaf, sizeof leaf)) return 0;
    n = strrchr(leaf, '/'); if (!n) n = strchr(leaf, ':'); n = n ? n + 1 : leaf;
    fmt(c, sizeof c, "\"%s%s%s\" window HERE", d, d[strlen(d) - 1] == ':' ? "" : "/", n);
    t[0] = 0x80000021; t[1] = Open("NIL:", 1005); t[2] = 0x80000022; t[3] = Open("NIL:", 1006); t[4] = 0x80000023; t[5] = 1; t[6] = 0;
    if (SystemTagList(c, t) != -1) return 1;
    if (t[1]) Close(t[1]);
    if (t[3]) Close(t[3]);
    return 0;
}
u32 now_day(void) { i32 d[3]; DateStamp(d); return (u32)d[0]; }
u32 mem_largest(void) { return (u32)AvailMem(0x20004); }        /* biggest piece of fast memory */
u32 now_stamp(void) { i32 d[3]; DateStamp(d); return (u32)d[0] * 1440u + (u32)d[1]; }   /* minutes since 1978 */

/* ---- the machine ---- */
#ifdef FAULTS
int g_ks;
int sys_ks(void) { return g_ks ? g_ks : *(u16 *)(SysBase + 20); }
#else
int sys_ks(void) { return *(u16 *)(SysBase + 20); }
#endif
int sys_cpu(void)
{
    u16 f = *(u16 *)(SysBase + 296);
    return f & 0x80 ? 60 : f & 8 ? 40 : f & 4 ? 30 : f & 2 ? 20 : f & 1 ? 10 : 0;
}
int lib_version(const char *name)                       /* 0 = not there. Major * 1000 + minor */
{
    long b = OpenLibrary(name, 0); int v;
    if (!b) return 0;
    v = *(u16 *)(b + 20) * 1000 + *(u16 *)(b + 22);
    CloseLibrary(b);
    return v ? v : 1;
}
int program_home(char *o, u32 n, int file)                 /* file: the drawer of the program that runs, wherever CRATE: is */
{
    long l = file ? 0 : Lock("CRATE:", -2), own = 1;
    if (!l) { l = GetProgramDir(); own = 0; }
    if (!l) l = g_wbdir;
    if (!l) return 0;
    if (!NameFromLock(l, o, n - 1)) o[0] = 0;
    if (own) UnLock(l);
    if (o[0] && o[strlen(o) - 1] != ':') { char *e = o + strlen(o); e[0] = '/'; e[1] = 0; }
    return o[0] != 0;
}

/* ---- start and finish ---- */
static int g_rc, g_catch; static void *g_jmp2[5]; static Mem *g_mark; static struct File *g_fmark;
void quit(int rc) { g_rc = rc; if (g_catch) __builtin_longjmp(g_jmp2, 1); __builtin_longjmp(g_jmp, 1); }
static void close_files(File *upto) { while (g_files && g_files != upto) { File *f = g_files; g_files = f->next; Close(f->fh); } }
/* Run one command from the window. If it bails out with quit(), everything it had open or allocated is given back. */
void xkeep(void *p)                                         /* this stays when the command bails out: it moves behind the mark */
{
    Mem *m = p; if (!g_catch || !p) return;
    m--; m->prev->next = m->next; if (m->next) m->next->prev = m->prev;
    m->prev = g_mark; m->next = g_mark->next; if (m->next) m->next->prev = m; g_mark->next = m;
}
int guarded(int (*fn)(int, char **), int ac, char **av)
{
    volatile int rc;
    if (g_catch) return 20;
    g_mark = (Mem *)xalloc(4) - 1; g_fmark = g_files; g_catch = 1;      /* a block of its own, so that nobody frees the mark */
    if (!__builtin_setjmp(g_jmp2)) rc = fn(ac, av);
    else { rc = g_rc; said_lost(); watch_off(); net_cleanup(); am_close(); close_files(g_fmark); while (g_mem.next && g_mem.next != g_mark) xfree(g_mem.next + 1); }
    g_catch = 0; xfree(g_mark + 1); g_mark = 0; all_intact();
    return rc;
}
static int body(char *cmd, long len)
{
    char *line, *p; char *av[64]; int ac = 0;
    line = xalloc((u32)len + 1); memcpy(line, cmd, (u32)len);
    for (p = line; *p;) {
        while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
        if (!*p || ac == 63) break;
        if (*p == '"') {
            char *w = ++p; av[ac++] = p;
            while (*p && *p != '"' && *p != '\n') { if (*p == '*' && p[1]) { p++; *w++ = *p == 'n' ? '\n' : *p; p++; } else *w++ = *p++; }
            if (*p) p++;
            *w = 0;
        } else {
            av[ac++] = p;
            while (*p && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') p++;
            if (*p) *p++ = 0;
        }
    }
    av[ac] = 0;
    { int rc = app_main(ac, av); all_intact(); return rc; }
}
int amiga_main(char *cmd, long len)
{
    volatile int rc = 20;
    volatile long oldwin, wbmsg = 0; long me = FindTask(0);
    if (!*(long *)(me + 172)) {                        /* double-clicked: answer Workbench politely and leave */
        WaitPort(me + 92); wbmsg = GetMsg(me + 92);      /* double-clicked on Workbench: open the window */
        if (*(long *)(wbmsg + 28) > 0) g_wbdir = **(long **)(wbmsg + 36);
        cmd = "window HERE\n"; len = 12;
    }
    DOSBase = OpenLibrary("dos.library", 37);
    if (!DOSBase) goto bye;
    oldwin = *(long *)(me + 184); *(long *)(me + 184) = -1;   /* no "please insert volume" boxes */
    g_out = Output();
    if (!__builtin_setjmp(g_jmp)) rc = body(cmd, len);
    else rc = g_rc;
    watch_off(); net_cleanup();
    gui_close();
    close_files(0);
    tls_close();
    if (SocketBase) { CloseLibrary(SocketBase); SocketBase = 0; }
    while (g_mem.next) xfree(g_mem.next + 1);
    *(long *)(FindTask(0) + 184) = oldwin;
    CloseLibrary(DOSBase);
bye:
    if (wbmsg) { Forbid(); ReplyMsg(wbmsg); }           /* Workbench unloads us once we have really stopped */
    return rc;
}
