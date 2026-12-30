/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
/* net.c - HTTP and HTTPS over bsdsocket.library.
 *
 * Nearly everything Crate fetches is covered by a signature or a checksum, so how it travels does not matter: an
 * https address is tried over plain http first (much quicker on a slow Amiga), then over https. The exception is
 * the list of an unsigned repository with an https address. There the site's certificate is all there is, so
 * "strict" means https only, certificate checked, and no way back to http. */
#include "app.h"
#include "stubs.h"
extern long SocketBase, g_errno;
static const char *g_post;                                 /* what to send along; the answer comes back like any file */
static long g_s = -1; static int g_brk, g_patience = 45;
static void hangup(void) { tls_stop(); if (SocketBase && g_s >= 0) CloseSocket(g_s); g_s = -1; }
void net_cleanup(void) { g_post = 0; hangup(); }              /* after a Stop: nothing is left to send either */
static int ready(int wr)                                  /* wait for the socket, watching Ctrl-C and the Stop button */
{
    u32 set[8], tv[2], sig; long n; int waited = 0;
    do {                                                  /* with a window open, come up for air four times a second */
        memset(set, 0, sizeof set); set[g_s >> 5] |= 1u << (g_s & 31); tv[0] = g_ui ? 0 : (u32)g_patience; tv[1] = g_ui ? 250000 : 0; sig = 0x1000;
        n = WaitSelect(g_s + 1, wr ? 0 : set, wr ? set : 0, 0, tv, &sig);
        if ((sig & 0x1000) || (g_ui && broke())) g_brk = 1;
    } while (g_ui && !n && !g_brk && ++waited < g_patience * 4);
    return n > 0 && !g_brk;
}
static i32 io(int wr, void *b, u32 n)                     /* as tls_io, for either kind of connection */
{
    if (tls_on()) return tls_io(wr, b, n, ready);
    for (;;) {
        long k;
        if (!ready(wr)) return -2;
        k = wr ? send(g_s, b, n, 0) : recv(g_s, b, n, 0);
        if (k >= 0) return (i32)k;
        if (Errno() != 35) return -1;                     /* EWOULDBLOCK: false alarm */
    }
}
static int hdr(const char *h, const char *name, char *o, u32 n)
{
    u32 l = strlen(name);
    while ((h = strstr(h, "\r\n"))) {
        h += 2;
        if (!cincmp(h, name, l) && h[l] == ':') { const char *e; u32 k; h += l + 1; while (*h == ' ') h++; e = strstr(h, "\r\n"); k = e ? (u32)(e - h) : strlen(h); if (k >= n) return 0; memcpy(o, h, k); o[k] = 0; return 1; }
    }
    return 0;
}
#define FAILW(f, ...) do { fmt(why, wn, tr(f), ##__VA_ARGS__); goto end; } while (0)
#define URLN 4096                                         /* GitHub's download servers use addresses of 1000 characters and more */
#define REPLY 16384
#define LOST(r) FAILW(g_brk ? "stopped" : (r) == -2 ? "%s stopped answering" : "the connection to %s broke", host)
/* "chunked": the body comes in pieces, each with its length in hex on a line before it. Works in place on whatever arrived. */
typedef struct { int st, dig; u32 left; } Chunk;           /* st: 0 length, 1 rest of that line, 2 data, 3 line end after data, 4 all there */
static i32 dechunk(Chunk *c, u8 *b, u32 n)                 /* bytes of real data now at b, -1 = nonsense */
{
    u32 i = 0, o = 0;
    while (i < n && c->st != 4) {
        u8 ch = b[i];
        if (c->st == 0) {
            int d = lc(ch); d = is_digit(d) ? d - '0' : d >= 'a' && d <= 'f' ? d - 'a' + 10 : -1;
            if (d >= 0) { if (++c->dig > 7) return -1; c->left = c->left << 4 | (u32)d; i++; }
            else { if (!c->dig) return -1; c->st = 1; }
        } else if (c->st == 1) { i++; if (ch == 10) { c->st = c->left ? 2 : 4; c->dig = 0; } }
        else if (c->st == 2) { u32 k = n - i; if (k > c->left) k = c->left; memmove(b + o, b + i, k); o += k; i += k; if (!(c->left -= k)) c->st = 3; }
        else { i++; if (ch == 10) c->st = 0; else if (ch != 13) return -1; }
    }
    return (i32)o;
}
static int fetch(const char *url0, const char *to, u32 expect, u32 max, int strict, int *final, char *why, u32 wn)
{
    Chunk ck; int chunked = 0;
    char *url = xalloc(URLN * 3), *hv = url + URLN, *t = hv + URLN, host[128], *path, *b = xalloc(REPLY + 1); int hop, ok = 0, shown = 0, sec; File *f = 0; const char *leaf;
    scpy(why, wn, T("it failed"));
    if (!scpy(url, URLN, url0)) { xfree(b); xfree(url); scpy(why, wn, T("the address is too long")); return 0; }
    leaf = strrchr(url0, '/'); leaf = leaf ? leaf + 1 : url0;
    for (hop = 0; hop < 8; hop++) {
        u32 port, have = 0, total, got = 0, code; char *p, *e, *body; long *he, one = 1; u8 sa[16]; u32 ip; const char *h = url;
        if (!cincmp(h, "https://", 8)) { sec = 1; h += 8; port = 443; }
        else if (!cincmp(h, "http://", 7)) { sec = 0; h += 7; port = 80; if (strict) FAILW("the site switched to an unprotected (http) address"); }
        else FAILW("the address is not a web address");
        for (p = url; *p; p++) if ((u8)*p < 33 || (u8)*p > 126) FAILW("the address has characters that are not allowed");
        if ((p = strchr(url, '#'))) *p = 0;
        path = strchr(h, '/');
        { u32 n = path ? (u32)(path - h) : strlen(h); if (!n || n >= sizeof host) FAILW("the address is not valid"); memcpy(host, h, n); host[n] = 0; }
        if (strchr(host, '@')) FAILW("the address is not valid");
        if ((p = strchr(host, ':'))) { *p = 0; port = to_u32(p + 1); if (!port || port > 65535) FAILW("the address is not valid"); }
        ip = (u32)inet_addr(host);
        if (ip == 0xffffffffu) {
            he = (long *)gethostbyname(host);
            if (!he || !he[4] || !*(long *)he[4]) FAILW("%s could not be found (is the network up?)", host);
            memcpy(&ip, *(void **)he[4], 4);
        }
        hangup();
        g_s = socket(2, 1, 0);
        if (g_s < 0 || g_s > 255) { g_s = -1; FAILW("no network connection could be opened"); }
        IoctlSocket(g_s, 0x8004667E, &one);               /* never block: Stop must always work */
        memset(sa, 0, 16); sa[0] = 16; sa[1] = 2; sa[2] = (u8)(port >> 8); sa[3] = (u8)port; memcpy(sa + 4, &ip, 4);
        if (connect(g_s, sa, 16) < 0) {
            long er = Errno(), el = 4;
            if (er == 36) { er = 0; if (!ready(1)) er = 60; else getsockopt(g_s, 0xffff, 0x1007, &er, &el); }      /* under way: wait, then ask how it went */
            if (er) FAILW(g_brk ? "stopped" : "%s did not answer", host);
        }
        if (sec) { *final = 1; if (!tls_start((int)g_s, host, strict, ready, why, wn)) { if (g_brk) scpy(why, wn, "stopped"); goto end; } }
        { char pt[10]; int n, o; pt[0] = 0; if (port != (sec ? 443u : 80u)) fmt(pt, 10, ":%u", port);
          n = fmt(b, REPLY, "%s %s HTTP/1.1\r\nHost: %s%s\r\nUser-Agent: " APP "/" VERSION " (AmigaOS)\r\nAccept: */*\r\nAccept-Encoding: identity\r\nConnection: close\r\n", g_post ? "POST" : "GET", path ? path : "/", host, pt);
          n += g_post ? fmt(b + n, REPLY - (u32)n, "Content-Type: application/x-www-form-urlencoded\r\nContent-Length: %u\r\n\r\n", (u32)strlen(g_post)) : fmt(b + n, REPLY - (u32)n, "\r\n");
          for (o = 0; o < n;) { i32 k = io(1, b + o, (u32)(n - o)); if (k <= 0) LOST(k); o += k; }
          if (g_post) for (n = (int)strlen(g_post), o = 0; o < n;) { i32 k = io(1, (char *)g_post + o, (u32)(n - o)); if (k <= 0) LOST(k); o += k; } }
        for (body = 0; !body;) {
            i32 k;
            if (have == REPLY) FAILW("%s sent a reply that makes no sense", host);
            k = io(0, b + have, REPLY - have);
            if (k <= 0) LOST(k);
            have += (u32)k; b[have] = 0;
            body = strstr(b, "\r\n\r\n");
        }
        *body = 0; body += 4; have -= (u32)(body - b);
        if (strncmp(b, "HTTP/", 5) || !(e = strchr(b, ' '))) FAILW("%s sent a reply that makes no sense", host);
        code = to_u32(e + 1);
        if (code == 301 || code == 302 || code == 303 || code == 307 || code == 308) {
            if (!hdr(b, "Location", hv, URLN) || !hv[0]) FAILW("%s sent a broken redirect", host);
            if (hv[0] == '/' && hv[1] == '/') { if (fmt(t, URLN, "%s:%s", sec ? "https" : "http", hv) < 0) FAILW("the address is too long"); }
            else if (strncmp(hv, "http://", 7) && strncmp(hv, "https://", 8)) {      /* same site: a full path, or one beside this page */
                char *dir = b, *q; dir[0] = 0;
                if (hv[0] != '/') { scpy(dir, URLN, path ? path : "/"); if ((q = strchr(dir, '?'))) *q = 0; if ((q = strrchr(dir, '/'))) q[1] = 0; }
                if (fmt(t, URLN, "%s://%s:%u%s%s", sec ? "https" : "http", host, port, dir, hv) < 0) FAILW("the address is too long");
            } else scpy(t, URLN, hv);
            scpy(url, URLN, t);
            continue;
        }
        if (code != 200) FAILW(code == 404 ? "%s does not have the file (404)" : "%s answered with error %u", host, code);
        chunked = 0;
        if (hdr(b, "Transfer-Encoding", hv, URLN) && cicmp(hv, "identity")) { if (cicmp(hv, "chunked")) FAILW("%s sent the file in a form " APP " cannot read", host); chunked = 1; memset(&ck, 0, sizeof ck); }
        total = !chunked && hdr(b, "Content-Length", hv, URLN) ? to_u32(hv) : 0;
        if (total > max || (expect && total && total != expect)) FAILW("the file on %s is not the size it should be", host);
        if (!(f = f_open(to, 'w'))) FAILW("the file could not be created on disk");
        if (chunked) { i32 m = dechunk(&ck, (u8 *)body, have); if (m < 0) FAILW("%s sent a reply that makes no sense", host); have = (u32)m; }
        if (have > max || (expect && have > expect)) FAILW("the file on %s is not the size it should be", host);
        if (have && !f_write(f, body, have)) FAILW("the disk is full");
        got = have;
        for (;;) {
            i32 k; u32 of = total ? total : expect;
            if (of >= 65536) { u32 q = of < 40000000u ? got * 100 / of : got / (of / 100); if ((int)(q / 5) >= shown) { if (g_ui) ui_progress(leaf, q); else out("\r  %s %u%%  ", leaf, q); shown = (int)(q / 5) + 1; } }
            if ((total && got >= total) || (chunked && ck.st == 4)) break;
            k = io(0, b, REPLY);
            if (k < 0) LOST(k);
            if (!k) break;
            if (chunked && (k = dechunk(&ck, (u8 *)b, (u32)k)) < 0) FAILW("%s sent a reply that makes no sense", host);
            got += (u32)k;
            if (got > max || (expect && got > expect)) FAILW("the file on %s is not the size it should be", host);
            if (!f_write(f, b, (u32)k)) FAILW("the disk is full");
        }
#ifdef FAULTS
        if (strstr(host, "api.git")) out("[%u of %u, chunked %d/%d] ", got, total, chunked, ck.st);
#endif
        if ((total && got != total) || (chunked && ck.st != 4) || (expect && got != expect)) FAILW("the download was cut short");
        ok = f_close(f); f = 0;
        if (!ok) scpy(why, wn, T("the disk is full"));
        goto end;
    }
    scpy(why, wn, T("it is redirected too many times"));
end:
    if (shown) { if (g_ui) ui_progress(0, 0); else out("\r%60s\r", ""); }
    hangup();
    if (f) f_close(f);
    if (!ok && fs_kind(to)) fs_delete(to);
    xfree(url);
    if (g_brk) { xfree(b); out("Stopped.\n"); quit(10); }
    xfree(b);
    return ok;
}
int http_get(const char *url, const char *to, u32 expect, u32 max, int strict, char *why, u32 wn)
{
    int final = 0;
    g_brk = 0;
#ifdef FAULTS
    if (!cincmp(url, "http://local/", 13)) {              /* tests on a real Amiga: "the net" is files in Crate's own drawer */
        char p[PATHN]; u32 n; char *t = fs_load(home(p, "%s", strrchr(url, '/') + 1), &n, max); int ok = t && fs_save(to, t, n);
        xfree(t); if (!ok) scpy(why, wn, "no such file (404)"); (void)expect; return ok;
    }
#endif
    if (!SocketBase) {
        if (!(SocketBase = OpenLibrary("bsdsocket.library", 3))) { scpy(why, wn, T("no network: start your TCP/IP software first")); return 0; }
        SetErrnoPtr(&g_errno, 4);
    }
    if (!strict && !cincmp(url, "https://", 8) && strlen(url) < 590) {
        char plain[600]; const char *h = url + 8, *c = strchr(h, ':'), *s = strchr(h, '/'); int ok;
        if (!c || (s && c > s)) {                         /* not when a port was given: that one speaks https */
            fmt(plain, sizeof plain, "http://%s", h);
            g_patience = 10; ok = fetch(plain, to, expect, max, 0, &final, why, wn); g_patience = 45;
            if (ok || final) return ok;
        }
    }
    g_patience = 45;
    return fetch(url, to, expect, max, strict, &final, why, wn);
}
int http_post(const char *url, const char *body, const char *to, char *why, u32 wn) { int ok; g_post = body; ok = http_get(url, to, 0, 2000, 0, why, wn); g_post = 0; return ok; }
int net_there(void) { long b; if (SocketBase) return 1; if (!(b = OpenLibrary("bsdsocket.library", 3))) return 0; CloseLibrary(b); return 1; }
