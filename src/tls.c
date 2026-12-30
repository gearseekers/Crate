/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
/* tls.c - https through AmiSSL, when the user has it. AmiSSL 6 moved every function, so tlstab.h holds one table
 * for AmiSSL 6 and one for 4 and 5, and the library that really opened decides which is used. Nothing here is
 * linked in or shipped: without AmiSSL, plain http still works. */
#include "app.h"
#include "stubs.h"
#include "tlstab.h"
extern long SocketBase;
static long g_master, g_base, g_ctx, g_ssl; static const u16 *g_tab; static int g_paths;
long g_errno;                                             /* the network and AmiSSL both report here */

static long jump(long base, u32 off, long va0, long va1, long vd0, long vd1)
{
    register long a0 __asm__("a0") = va0, a1 __asm__("a1") = va1, d0 __asm__("d0") = vd0, d1 __asm__("d1") = vd1;
    register long a2 __asm__("a2") = base, a3 __asm__("a3") = base - (long)off;
    __asm__ __volatile__("move.l %%a6,-(%%sp)\n\tmove.l %%a2,%%a6\n\tjsr (%%a3)\n\tmove.l (%%sp)+,%%a6"
        : "+a"(a0), "+a"(a1), "+d"(d0), "+d"(d1) : "a"(a2), "a"(a3) : "cc", "memory");
    return d0;
}
#define S(fn, a0, a1, d0, d1) jump(g_base, g_tab[T_##fn], (long)(a0), (long)(a1), (long)(d0), (long)(d1))

void tls_stop(void) { if (g_ssl) { S(SSL_free, g_ssl, 0, 0, 0); g_ssl = 0; } }
void tls_close(void)
{
    tls_stop();
    if (g_ctx) { S(SSL_CTX_free, g_ctx, 0, 0, 0); g_ctx = 0; }
    if (g_base) { long t = 0; S(CleanupAmiSSLA, &t, 0, 0, 0); jump(g_master, 42, 0, 0, 0, 0); g_base = 0; }   /* CloseAmiSSL */
    if (g_master) { CloseLibrary(g_master); g_master = 0; }
}
static int tls_open(char *why, u32 wn)
{
    static const struct { u8 api, tab; } V[] = {{47, 1}, {21, 0}, {7, 0}};       /* OpenSSL 4.1, 3.0.3, 1.1.0d interfaces or later */
    long t[5]; int i;
    if (g_ctx) return 1;
    tls_close();
    if (!(g_master = OpenLibrary("amisslmaster.library", 4))) { scpy(why, wn, T("it needs a secure (https) connection, and AmiSSL is not installed. To get it: " CMD " install amissl")); return 0; }
    for (i = 0; i < 3 && !g_base; i++)
        if (jump(g_master, 30, 0, 0, V[i].api, 0)) { g_base = jump(g_master, 36, 0, 0, 0, 0); g_tab = TLSTAB[V[i].tab]; }     /* InitAmiSSLMaster, OpenAmiSSL */
    if (!g_base) { CloseLibrary(g_master); g_master = 0; scpy(why, wn, T("it needs a secure (https) connection, and your AmiSSL has no library this processor can use in LIBS:AmiSSL")); return 0; }
    if (!fs_assign_ok("AmiSSL:")) {                       /* that is where it looks for its certificates, and not everything that installs it says so */
        static const char *const D[] = {"SYS:Programs/AmiSSL", "SYS:AmiSSL", "SYS:Utilities/AmiSSL"}; char p[PATHN], c[PATHN + 40]; Rcpt *r = rc_load("amissl");
        p[0] = 0; if (r && r->into[0]) fmt(p, sizeof p, "%s%sAmiSSL", r->into, r->into[strlen(r->into) - 1] == ':' ? "" : "/");
        rc_free(r);
        for (i = -1; i < 3; i++) { const char *d = i < 0 ? p : D[i]; if (!d[0] || fmt(c, sizeof c, "%s/Certs", d) < 0 || fs_kind(c) != 2) continue; fmt(c, sizeof c, "Assign >NIL: AmiSSL: \"%s\"", d); run_command(c); break; }
    }
    t[0] = 0x8000000B; t[1] = (long)&g_errno; t[2] = 0x80000001; t[3] = SocketBase; t[4] = 0;
    if (S(InitAmiSSLA, t, 0, 0, 0)) { jump(g_master, 42, 0, 0, 0, 0); g_base = 0; CloseLibrary(g_master); g_master = 0; scpy(why, wn, T("AmiSSL would not start")); return 0; }
    g_ctx = S(SSL_CTX_new, S(TLS_client_method, 0, 0, 0, 0), 0, 0, 0); g_paths = 0;
    if (!g_ctx) { tls_close(); scpy(why, wn, T("AmiSSL would not start (not enough memory?)")); return 0; }
    return 1;
}
/* What a call that returned r <= 0 wants: 'r' or 'w' = wait for the network and repeat, 0 = other side finished, -1 = broken */
static int want(long r) { long e = S(SSL_get_error, g_ssl, 0, r, 0); return e == 2 ? 'r' : e == 3 ? 'w' : e == 6 ? 0 : -1; }
int tls_start(int sock, const char *host, int strict, int (*wait)(int wr), char *why, u32 wn)
{
    long r;
    if (!tls_open(why, wn)) return 0;
    if (strict && !g_paths) { S(SSL_CTX_set_default_verify_paths, g_ctx, 0, 0, 0); g_paths = 1; }
    if (!(g_ssl = S(SSL_new, g_ctx, 0, 0, 0))) { scpy(why, wn, T("a secure connection could not be prepared (not enough memory?)")); return 0; }
    S(SSL_set_fd, g_ssl, 0, sock, 0);
    S(SSL_ctrl, g_ssl, host, 55, 0);                      /* tell the server which site we want */
    S(SSL_set_verify, g_ssl, 0, strict ? 1 : 0, 0);
    if (strict && !S(SSL_set1_host, g_ssl, host, 0, 0)) { fmt(why, wn, T("%s is not a name a certificate can vouch for"), host); return 0; }
    for (;;) {
        int w;
        S(ERR_clear_error, 0, 0, 0, 0);
        r = S(SSL_connect, g_ssl, 0, 0, 0);
        if (r == 1) break;
        w = want(r);
        if (w == 'r' || w == 'w') { if (wait(w == 'w')) continue; fmt(why, wn, T("%s stopped answering"), host); return 0; }
        if (strict && (r = S(SSL_get_verify_result, g_ssl, 0, 0, 0))) {
            const char *m = (const char *)S(X509_verify_cert_error_string, 0, 0, r, 0);
            fmt(why, wn, T("%s could not prove who it is: %s%s"), host, m ? m : T("bad certificate"), T(r == 9 || r == 10 ? " (is the Amiga's clock right?)" : r == 20 ? " (are AmiSSL's certificates installed?)" : ""));
        } else { long e = S(ERR_get_error, 0, 0, 0, 0); const char *m = e ? (const char *)S(ERR_reason_error_string, 0, 0, e, 0) : 0; fmt(why, wn, T("no secure connection to %s could be made%s%s"), host, m ? ": " : "", m ? m : ""); }
        return 0;
    }
    if (strict && S(SSL_get_verify_result, g_ssl, 0, 0, 0)) { fmt(why, wn, T("%s could not prove who it is"), host); return 0; }
    return 1;
}
i32 tls_io(int wr, void *b, u32 n, int (*wait)(int wr))    /* bytes, 0 = finished, -1 = broken, -2 = gave up waiting */
{
    for (;;) {
        long r; int w;
        S(ERR_clear_error, 0, 0, 0, 0);
        r = wr ? S(SSL_write, g_ssl, b, n, 0) : S(SSL_read, g_ssl, b, n, 0);
        if (r > 0) return (i32)r;
        w = want(r);
        if (w == 'r' || w == 'w') { if (!wait(w == 'w')) return -2; continue; }
        return w;
    }
}
int tls_on(void) { return g_ssl != 0; }
const char *tls_kind(void) { return !g_base ? "none" : g_tab == TLSTAB[1] ? "AmiSSL 6" : "AmiSSL 4 or 5"; }
