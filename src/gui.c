/* Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE. */
/* gui.c - Crate's window. Drawn straight onto Intuition with the user's own Workbench font and pens, so it
 * looks at home on any 3.x screen and needs neither MUI nor GadTools. The commands in main.c do the work:
 * while one runs, what it prints appears in the window and its question becomes two buttons. */
#include "app.h"
#include "stubs.h"
#include "pics.h"
long AslBase;
int g_startupd;                                          /* opened by the message about newer versions: start there */
#define W16(o) (*(short *)(g_w + (o)))
#define W8(o) (*(signed char *)(g_w + (o)))
enum { P_TEXT = 2, P_SHINE, P_SHADOW, P_FILL, P_FILLTEXT, P_BACK, P_DIM, P_A1, P_A2, P_A3, P_A4, P_A5, P_A6, P_S1, P_S2, P_S3, P_S4, P_S5, P_S6, NPEN };      /* 2 to 7 as in Intuition's DrawInfo; A: shades of a bar in copper, S: of the sky at the top */
enum { B_NONE, B_ALL, B_INST, B_UPD, B_MAIN, B_REMOVE, B_REFRESH, B_UPALL, B_GO, B_CANCEL, B_STOP, B_DONE, B_AM, B_GET, B_README, B_SRC, B_ADD, B_UP, B_OFFICIAL, B_SAVE, B_BACK, B_PASTE, B_DARK, B_WHERE, B_OPEN, B_UNDO, B_FIND, B_NOT, B_PICS, B_NEXT, B_CLOSE, B_GH, B_NEWS, B_SEARCH, B_SRCS };
enum { S_LIST, S_ASK, S_BUSY, S_DONE, S_FORM, S_PIC };                   /* what the middle of the window is doing */
typedef struct { char *into; char *id, *name, *ver, *have, *desc, *cat; u32 size; int repo; u8 inst, upd, autoinst, ci, am, held, prev, hand; } Row;      /* hand: the user installed it, into is the program itself. 1 = can be written down, 2 = can be brought up to date, 3 = is newer than the package, 4 = no telling */
typedef struct { short x, y, w, h; u8 id, sunk; const char *label; const u8 *pic; } Btn;
static long g_w, g_rp, g_scr, g_dri, g_font, g_cgx, g_dots; static u16 *g_pen; static int fh, fb;
static Row *g_row; static u32 g_nrow, g_ninst, g_nupd, g_nupall, g_hidden; static u16 *g_vis; static u32 g_nvis;
static int g_state, g_tab = B_ALL, g_answer, g_stopped, g_closing, g_havecat;
static char g_find[40]; static char g_sel[64];
static char **g_log; static u32 g_nlog; static char g_line[400]; static u32 g_ll;
typedef struct { char name[24]; u32 n; } Cat;
#define MAXCAT 64
static Cat g_cat[MAXCAT]; static int g_ncat, g_ctop, g_cpage; static char g_csel[24]; static u32 g_ctotal;   /* g_csel "" = everything */
static u32 g_top, g_page; static int g_drag = -1, g_dragcat, g_down, g_downin;
static Btn g_btn[16]; static int g_nbtn;
static short TX, CX, CW, CSW;                                 /* the category list; CW 0 = no room for it */
static short X0, Y0, X1, Y1, LX, LY, LW, LH, SX, SW, DY, DH, BY, BH, FX, FW, FY; static int g_rowh, g_crowh;      /* g_crowh: in the side list, which has pictures */
static char g_cnt[2][48];

/* ---- colours ----
 * The window has Workbench's own colours, whatever the user chose, or in the dark the slate and amber of our other programs.
 * With 256 colours or more there are shades in between, and coloured pictures; with fewer everything is flat. */
static u8 g_dark, g_rich, g_rgb, g_lent[NPEN], g_alent[ARTS]; static u16 g_pn[NPEN], g_an[ARTS]; static u32 g_cu[NPEN]; static long g_cm;
static short BNH, HH, TH;                                 /* height of the band on top, of the column headings, of the title in the details */
static const u8 PLAIN[NPEN] = {0, 0, P_TEXT, P_SHINE, P_SHADOW, P_FILL, P_FILLTEXT, P_BACK, P_TEXT, P_FILL, P_FILL, P_FILL, P_FILL, P_FILL, P_FILL, P_BACK, P_BACK, P_BACK, P_BACK, P_BACK, P_BACK};
static u32 mix(u32 a, u32 b, u32 pc) { u32 o = 0; int k; for (k = 0; k < 24; k += 8) o |= (((a >> k & 255) * (100 - pc) + (b >> k & 255) * pc) / 100) << k; return o; }
static u32 rgb_of(int pen) { u32 t[3]; GetRGB32(g_cm, pen, 1, t); return (t[0] >> 24) << 16 | (t[1] >> 24) << 8 | t[2] >> 24; }
static int lend(u32 c, u16 *pen) { static const u32 T[] = {0x84000000u, 0xffffffffu, 0};   /* OBP_Precision, PRECISION_EXACT: "nearly" turns greys green */ long v = ObtainBestPenA(g_cm, (c >> 16 & 255) * 0x01010101u, (c >> 8 & 255) * 0x01010101u, (c & 255) * 0x01010101u, T); if (v < 0) return 0; *pen = (u16)v; return 1; }
/* For the big areas a near miss shows (greys turn purple), so those get a pen of their own while there are any */
static int own(u32 c, u16 *pen) { long v = ObtainPen(g_cm, -1, (c >> 16 & 255) * 0x01010101u, (c >> 8 & 255) * 0x01010101u, (c & 255) * 0x01010101u, 0); if (v < 0) return lend(c, pen);
    { u32 g = rgb_of((int)v); int k; for (k = 0; k < 24; k += 8) { int d = (int)(g >> k & 255) - (int)(c >> k & 255); if (d > 17 || d < -17) { ReleasePen(g_cm, v); return lend(c, pen); } } }      /* not what was asked for */
    *pen = (u16)v; return 1; }
static long cgx_attr(long lib, long bm, u32 what)          /* GetCyberMapAttr(). The attribute goes in d0; some documentation says d1, so both have it */
{
    static long base; register long a0 __asm__("a0") = bm, d0 __asm__("d0") = (long)what, d1 __asm__("d1") = (long)what; base = lib;
    __asm__ __volatile__("move.l %%a6,-(%%sp)\n\tmove.l %3,%%a6\n\tjsr -96(%%a6)\n\tmove.l (%%sp)+,%%a6" : "+d"(d0), "+a"(a0), "+d"(d1) : "m"(base) : "a1", "cc", "memory");
    return d0;
}
static int g_depth, g_cyb;                                 /* bits per dot; a graphics card */
static int depth_of(long bm)                              /* how many bits a pixel has: a graphics card is asked itself, as graphics.library may not know its bitmaps */
{
    int d = (int)GetBitMapAttr(bm, 4); long lib = OpenLibrary("cybergraphics.library", 40);      /* BMA_DEPTH. (8, once used here, is the width) */
    if (lib) { if (cgx_attr(lib, bm, 0x80000008u)) { int c = (int)cgx_attr(lib, bm, 0x80000007u); if (c > 0) d = c; g_cyb = 1; } CloseLibrary(lib); }      /* is it one of its own; its depth */
    return g_depth = d;
}
int screen_says(char *o, u32 n)                           /* for a problem report */
{
    long ib = 0, gb = 0, s; int ok = 0; if (!IntuitionBase) ib = IntuitionBase = OpenLibrary("intuition.library", 37); if (!GfxBase) gb = GfxBase = OpenLibrary("graphics.library", 37);
    if (IntuitionBase && GfxBase && (s = LockPubScreen(0))) { const long *ta = *(const long **)(s + 40); ok = fmt(o, n, "%d x %d, %d bits%s, font %s %u", *(short *)(s + 12), *(short *)(s + 14), *(u16 *)(GfxBase + 20) >= 39 ? depth_of(*(long *)(s + 88)) : *(u8 *)(s + 189), g_cyb ? " (graphics card)" : "", ta ? (const char *)ta[0] : "?", ta ? *(const u16 *)(ta + 1) : 0) > 0; UnlockPubScreen(0, s); }
    if (ib) { CloseLibrary(ib); IntuitionBase = 0; }
    if (gb) { CloseLibrary(gb); GfxBase = 0; }
    return ok;
}
static u32 way(u32 c, int by) { return by < 0 ? mix(c, 0, (u32)-by) : mix(c, 0xffffff, (u32)by); }      /* so many per cent of the way to white, or to black */
/* How well two colours can be told apart, in tenths, much as the web's guidelines measure it: 10 not at all, 45 fine for text, 210 black on white */
static u32 bright(u32 c) { u32 k, v, o = 0; for (k = 0; k < 24; k += 8) { v = c >> k & 255; o += v * v * (v + 512) * (k == 16 ? 2 : k ? 7 : 1); } return o / 498742 + 50; }      /* 50 to 1050 */
static u32 apart(u32 a, u32 b) { u32 x = bright(a), y = bright(b); return x > y ? x * 10 / y : y * 10 / x; }
static void shades(void)
{
    static const u32 NIGHT[NPEN] = {0, 0, 0xF0F4F8, 0x586C78, 0x081010, 0xF8B028, 0x201400, 0x202830, 0x98A8B8};
    static const signed char BY[6] = {45, 24, 11, -9, -19, -34}; static const u8 SKY[6] = {52, 41, 31, 22, 13, 6}; int i; u32 blue, bar_, back;
    for (i = 2; i < NPEN; i++) g_pn[i] = g_pen[PLAIN[i]];
    if (*(u16 *)(GfxBase + 20) >= 39) depth_of(*(long *)(*(long *)(g_w + 50) + 4));
#ifdef FAULTS
    { char p[PATHN]; if (fs_kind(home(p, "plain")) == 1) return; if (fs_kind(home(p, "rich")) == 1) goto rich; }
#endif
    if (g_depth < 8) return;
#ifdef FAULTS
rich:
#endif
    g_cm = *(long *)(g_scr + 44 + 4); if (!g_cm) return;
    g_rich = 1; g_rgb = g_cyb && g_depth > 8 && g_cgx;
    blue = rgb_of(g_pen[P_FILL]); if (g_dark) { g_lent[P_BACK] = (u8)own(NIGHT[P_BACK], &g_pn[P_BACK]); for (i = 2; i <= P_DIM; i++) if (i != P_BACK) g_lent[i] = (u8)lend(NIGHT[i], &g_pn[i]); }
    if (!g_dark && apart(rgb_of(g_pen[P_FILLTEXT]), blue) < 45) for (i = P_TEXT; i <= P_SHADOW; i++) if (apart(rgb_of(g_pen[PLAIN[i]]), blue) > apart(rgb_of(g_pn[P_FILLTEXT]), blue)) g_pn[P_FILLTEXT] = g_pen[PLAIN[i]];      /* on a dark blue of their own, Workbench's black is hard to read */
    bar_ = g_dark ? NIGHT[P_FILL] : blue; back = g_dark ? NIGHT[P_BACK] : rgb_of(g_pen[P_BACK]);
    for (i = 0; i < 6; i++) { g_lent[P_A1 + i] = (u8)lend(way(bar_, BY[i]), &g_pn[P_A1 + i]); g_lent[P_S1 + i] = (u8)lend(mix(back, blue, SKY[i]), &g_pn[P_S1 + i]); }
    for (i = 2; i < NPEN; i++) g_cu[i] = rgb_of(g_pn[i]);
    if (!g_rgb) for (i = 0; i < ARTS; i++) { g_an[i] = g_pn[P_TEXT]; g_alent[i] = (u8)lend(ART[i], &g_an[i]); }
}
static void shades_back(void)
{
    int i;
    for (i = 0; i < NPEN; i++) if (g_lent[i]) ReleasePen(g_cm, g_pn[i]);
    for (i = 0; i < ARTS; i++) if (g_alent[i]) ReleasePen(g_cm, g_an[i]);
    memset(g_lent, 0, sizeof g_lent); memset(g_alent, 0, sizeof g_alent);
}

/* ---- drawing ---- */
static void ap(int p) { SetAPen(g_rp, g_pn[p]); }
static void box(int p, int x, int y, int w, int h) { if (w > 0 && h > 0) { ap(p); RectFill(g_rp, x, y, x + w - 1, y + h - 1); } }
/* A chosen line or a pressed button: lighter above, darker below, like a bar of copper */
static int shade_at(int j, int h) { int a = h / 7; return h < 9 ? P_FILL : !j ? P_A1 : j <= a ? P_A2 : j <= 2 * a ? P_A3 : j >= h - 1 ? P_A6 : j >= h - 1 - a ? P_A5 : j >= h - 1 - 2 * a ? P_A4 : P_FILL; }
static void copper(int x, int y, int w, int h) { int i, k; if (!g_rich) { box(P_FILL, x, y, w, h); return; } for (i = 0; i < h; i = k) { int c = shade_at(i, h); for (k = i + 1; k < h && shade_at(k, h) == c; k++) ; box(c, x, y + i, w, k - i); } }
static void dots(int p, int x, int y, int w, int h)        /* every other pixel, like the troughs of AmigaOS */
{
    if (w <= 0 || h <= 0) return;
    if (!g_dots) { if (!(g_dots = AllocMem(4, 2))) return; ((u16 *)g_dots)[0] = 0x5555; ((u16 *)g_dots)[1] = 0xAAAA; }      /* where the blitter can read it */
    *(long *)(g_rp + 8) = g_dots; *(u8 *)(g_rp + 29) = 1; SetDrMd(g_rp, 0); box(p, x, y, w, h); SetDrMd(g_rp, 1); *(long *)(g_rp + 8) = 0; *(u8 *)(g_rp + 29) = 0;
}
#define SKYB (BNH / 6)
static int sky_at(int y) { int k = (y - W8(55)) / SKYB; return k < 6 ? P_S1 + k : P_BACK; }
static void sky(int x, int y, int w, int h)                /* the band at the top: Workbench's blue fades into the window */
{
    int i, k; for (i = y; i < y + h; i = k) { int c = sky_at(i); for (k = i + 1; k < y + h && sky_at(k) == c; k++) ; box(c, x, i, w, k - i); if (c < P_BACK || c >= P_S1) if (k < W8(55) + BNH && sky_at(k) != c) dots(sky_at(k), x, k - 1, w, 1); }
}
/* A coloured picture. What is under each line of it is known, so its soft edges and its shadow mix with that */
enum { ON_BACK, ON_ROW, ON_SKY };
static void rgb_rows(long lib, u8 *b, int mod, int x, int y, int w, int h);
static void art(const u8 *p, int x, int y, int on, int ry, int rh)
{
    static u8 b[32 * 3 + 16]; int i, j, k, w = p[0], h = p[1], least = g_rgb ? 1 : 2, fast = *(u16 *)(GfxBase + 20) >= 40; const u8 *q = p + 2;
    if (!g_rich) return;
#ifdef FAULTS
    if (g_depth < 8) fast = 0;                             /* the emulator does not have WriteChunkyPixels */
#endif
    for (j = 0; j < h; j++, q += w) {
        u32 u = g_cu[on == ON_SKY ? sky_at(y + j) : on == ON_ROW && y + j >= ry && y + j < ry + rh ? shade_at(y + j - ry, rh) : P_BACK];
        for (i = 0; i < w; i = k) {
            u8 *o = b; k = i + 1; if (q[i] >> 6 < least) continue;
            for (k = i; k < w && q[k] >> 6 >= least && (g_rgb || fast || q[k] << 2 == q[i] << 2); k++)
                if (g_rgb) { u32 c = ART[q[k] & 63]; int a = q[k] >> 6; if (a < 3) c = mix(u, c, (u32)a * 33); *o++ = (u8)(c >> 16); *o++ = (u8)(c >> 8); *o++ = (u8)c; } else *o++ = (u8)g_an[q[k] & 63];
            if (g_rgb) rgb_rows(g_cgx, b, (k - i) * 3, x + i, y + j, k - i, 1); else if (fast) WriteChunkyPixels(g_rp, x + i, y + j, x + k - 1, y + j, b, k - i); else { SetAPen(g_rp, b[0]); RectFill(g_rp, x + i, y + j, x + k - 1, y + j); }
        }
    }
}
static int tw(const char *s, u32 n) { return n ? (int)(short)TextLength(g_rp, s, n) : 0; }
static u32 fits(const char *s, u32 n, int w) { while (n && tw(s, n) > w) n = n > 40 ? n - n / 8 : n - 1; return n; }
/* Text in a cell: shortened with dots if need be, and the rest of the cell cleared, so nothing flickers. bg 0: onto what is there */
static void cell(const char *s, int x, int y, int w, int fg, int bg)
{
    u32 n = strlen(s), k = fits(s, n, w); int used;
    if (w <= 0) return;
    ap(fg); if (bg) SetBPen(g_rp, g_pn[bg]); else SetDrMd(g_rp, 0); Move(g_rp, x, y + fb);
    if (k < n) { char t[100]; k = fits(s, k, w - tw("...", 3)); if (k > 96) k = 96; while (k && s[k - 1] == ' ') k--; memcpy(t, s, k); memcpy(t + k, "...", 3); k += 3; if (tw(t, k) > w) k = 0; if (k) Text(g_rp, t, k); used = k ? tw(t, k) : 0; }
    else { if (k) Text(g_rp, s, k); used = tw(s, k); }
    if (bg) box(bg, x + used, y, w - used, fh); else SetDrMd(g_rp, 1);
}
static void title_on(const char *s, int x, int y, int w, int fg, int bg)      /* with few colours bold: the same text again, one pixel along */
{
    u32 k;
    if (g_rich) { cell(s, x, y, w, fg, bg); return; }
    cell(s, x, y, w - 8, fg, bg); if (bg) box(bg, x + w - 8, y, 8, fh);
    k = strlen(s); if (fits(s, k, w - 8) < k) return;
    ap(fg); SetDrMd(g_rp, 0); Move(g_rp, x + 1, y + fb); Text(g_rp, s, k); SetDrMd(g_rp, 1);
}
static int title_w(const char *s) { return tw(s, strlen(s)) + 2; }
#define title(s, x, y, w) title_on(s, x, y, w, P_TEXT, P_BACK)
static void bevel(int x, int y, int w, int h, int sunk)
{
    { int a = sunk ? P_SHADOW : P_SHINE, b = sunk ? P_SHINE : P_SHADOW;
    if (g_rich) { box(a, x, y, w - 1, 1); box(a, x, y + 1, 1, h - 1); box(b, x + 1, y + h - 1, w - 1, 1); box(b, x + w - 1, y, 1, h - 1); return; }
    box(a, x, y, w - 1, 1); box(a, x, y, 1, h); box(a, x + 1, y, 1, h - 1);
    box(b, x + 1, y + h - 1, w - 1, 1); box(b, x + w - 1, y, 1, h); box(b, x + w - 2, y + 1, 1, h - 1); }
}
static int is_tab(int id) { return id == B_ALL || id == B_AM || id == B_INST || id == B_UPD || id == B_SRC; }
static void shape(const u16 *m, int c, int x, int y)       /* a small one in one colour */
{ int i, j, k, w = m[0] >> 8, h = m[0] & 255; for (j = 0; j < h; j++) for (i = 0; i < w; i = k) { k = i + 1; if (!(m[1 + j] >> (15 - i) & 1)) continue; while (k < w && m[1 + j] >> (15 - k) & 1) k++; box(c, x + i, y + j, k - i, 1); } }
static const u16 SUN[] = {0x0B0B, 0x0400, 0x4440, 0x2080, 0x0E00, 0x1F00, 0xDF60, 0x1F00, 0x0E00, 0x2080, 0x4440, 0x0400}, MOON[] = {0x0B0B, 0x1E00, 0x3800, 0x7000, 0x7000, 0xE000, 0xE000, 0xE020, 0x7060, 0x7FC0, 0x3F80, 0x1E00};
static const u16 UPW[] = {0x0704, 0x1000, 0x3800, 0x6C00, 0xC600}, DOWNW[] = {0x0704, 0xC600, 0x6C00, 0x3800, 0x1000};
static void face(int x, int y, int w, int h, int in) { if (in) copper(x + 1, y + 1, w - 2, h - 2); else box(P_BACK, x + 1, y + 1, w - 2, h - 2); bevel(x, y, w, h, in); }
#define TABB (W8(55) + BNH)                                /* tabs stand on the line under the band */
static void btn_draw(Btn *b, int down)
{
    int in = down || b->sunk, bg = in ? P_FILL : P_BACK, fg = in ? P_FILLTEXT : P_TEXT, l = tw(b->label, strlen(b->label)), x = b->x, y = b->y, w = b->w, h = b->h, ty = y + (h - fh) / 2;
    if (b->id == B_DARK) { sky(x, y, w, h); shape(g_dark ? SUN : MOON, down ? P_FILL : P_DIM, x + (w - 11) / 2, y + (h - 11) / 2); return; }      /* the light switch: a moon by day, a sun by night */
    if (BNH && is_tab(b->id)) {                           /* the open one is higher, and part of the page */
        int on = b->sunk; h = fh + (on ? 11 : 8); y = TABB - h; sky(x, W8(55), w, BNH - 1);
        box(P_BACK, x, y, w, h - !on); box(on ? P_BACK : P_SHINE, x, TABB - 1, w, 1);
        box(P_SHINE, x + 2, y, w - 4, 1); box(P_SHINE, x + 1, y + 1, 1, 1); box(P_SHINE, x, y + 2, 1, h - 2); box(P_SHADOW, x + w - 2, y + 1, 1, 1); box(P_SHADOW, x + w - 1, y + 2, 1, h - 3);
        if (on) { box(P_A2, x + 2, y + 1, w - 4, 1); box(P_FILL, x + 2, y + 2, w - 4, 1); box(P_A5, x + 1, y + 3, w - 2, 1); }
        cell(b->label, x + 10, TABB - fh - (on ? 4 : 3), w - 12, on || down ? P_TEXT : P_DIM, 0); return;
    }
    if (g_rich) {
        int a = b->pic ? b->pic[0] + 5 : 0; face(x, y, w, h, in); x += (w - l - a) / 2;
        if (a) art(b->pic, x, y + (h - b->pic[1]) / 2, in ? ON_ROW : ON_BACK, y + 1, h - 2);
        cell(b->label, x + a, ty, l, fg, 0); return;
    }
    box(bg, x + 2, y + 1, w - 4, h - 2); bevel(x, y, w, h, in);
    ap(fg); SetBPen(g_rp, g_pn[bg]); Move(g_rp, x + (w - l) / 2, ty + fb); Text(g_rp, b->label, strlen(b->label));
}
#define TICKS (g_rich && g_rowh >= 13)                     /* room for the coloured marks */
/* The crate: empty outline = available, packed = installed, packed with an arrow = newer one waiting */
static void crate(int x, int y, int s, const Row *r, int fg, int bg, int fill)
{
    int m = s / 2, i;
    if (TICKS) {                                          /* a tick = installed, an arrow = newer one waiting, a dot = here, but not ours */
        if (r->upd || r->inst || r->hand) { const u8 *p = r->upd ? I_M_NEWER : r->hand ? I_M_HAND : I_M_HAVE; art(p, x + (s - p[0]) / 2, y + (s - p[1]) / 2, fill == P_FILLTEXT ? ON_ROW : ON_BACK, y - (g_rowh - s) / 2, g_rowh); }
        return;
    }
    box(bg, x, y, s, s); box(fg, x, y, s, 1); box(fg, x, y + s - 1, s, 1); box(fg, x, y, 1, s); box(fg, x + s - 1, y, 1, s);
    if (r->hand && !r->upd) { box(fg, x + m - 1, y + m - 1, 3, 3); return; }      /* a dot, as in the other look */
    if (r->hand) { for (i = 0; i <= m - 2; i++) box(fg, x + m - i, y + 2 + i, 2 * i + 1, 1); box(fg, x + m, y + 2, 1, s - 4); return; }
    if (!r->inst) return;
    box(fill, x + 1, y + 1, s - 2, s - 2);
    if (r->upd) { int c = fill == P_FILL ? P_FILLTEXT : bg; for (i = 0; i <= m - 2; i++) box(c, x + m - i, y + 2 + i, 2 * i + 1, 1); box(c, x + m, y + 2, 1, s - 4); }
    else { box(bg, x + 1, y + s / 3, s - 2, 1); box(bg, x + 1, y + s - 1 - s / 3, s - 2, 1); }
}

/* ---- the Aminet tab ----
 * Its list is far too long for rows in memory. What is on show is a run of offsets into the index: a drawer, the
 * newest uploads, or whatever matches the words typed. Looking happens a slice at a time between events. */
typedef struct { char key[16], label[44]; u32 lo, hi, n; } ADr;   /* key: "" = new arrivals or everything, "util", "util/app" */
static ADr *g_al; static int g_nal; static char g_akey[16];
static u32 *g_hit, g_nhit, g_caphit, *g_view, g_capview, g_nav, g_amsel;   /* a hit is an offset, with how good a match it is on top */  static int g_looking, g_amok; static char g_word[40];
static char g_ampath[64]; static Row g_amrow, g_amcur; static ARec g_amr[2];
#define AM (g_tab == B_AM)
#define OFF 0x0fffffffu
static u32 hit_at(u32 off) { u32 lo = 0, hi = g_nhit; while (lo < hi) { u32 m = (lo + hi) / 2; if ((g_hit[m] & OFF) < off) lo = m + 1; else hi = m; } return lo; }
static int hit_cb(void *u, u32 off, int d, const u8 *e)
{
    (void)u; (void)d;
    if (g_nhit == g_caphit) { g_caphit += 4096 + g_caphit / 2; g_hit = xrealloc(g_hit, g_caphit * 4); }
    if (e && g_find[0]) {                                 /* 0 = the name begins with it, 1 = the name has it, 2 = only the description */
        const char *n = (const char *)e + 2; u32 l = 0; while (g_find[l] && g_find[l] != ' ') l++;
        if (cincmp(n, g_find, l)) off |= has_ci(n, g_word) ? 1u << 28 : 2u << 28;
    }
    g_hit[g_nhit++] = off;
    return 1;
}
static Row *am_row(u32 off, int sel)                      /* dressed as an ordinary row; good until the next call */
{
    Row *r = sel ? &g_amcur : &g_amrow; ARec *a = &g_amr[sel]; static char id[2][64], nm[2][40]; char iid[64]; u32 i; char *d;
    memset(r, 0, sizeof *r); if (!am_rec(off, a)) a->name[0] = a->size[0] = a->desc[0] = 0;
    fmt(id[sel], 64, "%s/%s", a->dir < g_nad ? g_ad[a->dir].dir : "", a->name); scpy(nm[sel], 40, a->name);
    if ((d = strrchr(nm[sel], '.')) && d > nm[sel] && (!cicmp(d, ".lha") || !cicmp(d, ".lzh"))) *d = 0;
    r->id = id[sel]; r->name = nm[sel]; r->ver = a->size; r->desc = a->desc; r->cat = r->have = r->into = "";
    am_id(id[sel], iid, sizeof iid);
    for (i = 0; i < g_nrow; i++) if (g_row[i].inst && !strcmp(g_row[i].id, iid)) { r->inst = 1; r->upd = g_row[i].upd; r->have = g_row[i].have; r->held = g_row[i].held; r->prev = g_row[i].prev; }
    return r;
}
static int twz(const char *s) { return tw(s, strlen(s)); }
static const char *const TOPS[] = {"biz", "Business", "comm", "Internet, comms", "demo", "Demos", "dev", "Development", "disk", "Disk tools", "docs", "Documents", "driver", "Drivers", "game", "Games", "gfx", "Graphics", "mags", "Magazines", "misc", "Miscellaneous", "mods", "Music modules", "mus", "Music software", "pix", "Pictures", "text", "Text", "util", "Utilities", 0};
static const char *topname(const char *t)
{
    int i; for (i = 0; TOPS[i]; i += 2) if (!strcmp(TOPS[i], t)) return TOPS[i + 1];
    return t;
}
static void am_drawers(void)                              /* the side list: every top drawer, and what is in the open one */
{
    int i, open; char top[16]; ADr *a;
    xfree(g_al); g_al = xalloc((u32)(g_nad * 2 + 2) * sizeof *g_al); g_nal = 1;
    a = g_al; scpy(a->label, 44, T(g_find[0] ? T("Everything") : T("New arrivals"))); a->lo = 0; a->hi = 0xffffffffu; a->n = g_nrecent;
    for (i = 0; i < g_nad; i++) {
        ADir *d = &g_ad[i]; char *sl; int j;
        scpy(top, 16, d->dir); if ((sl = strchr(top, '/'))) *sl = 0;
        for (j = 1; j < g_nal && strcmp(g_al[j].key, top); j++) ;
        if (j == g_nal) { a = &g_al[g_nal++]; memset(a, 0, sizeof *a); scpy(a->key, 16, top); scpy(a->label, 44, topname(top)); a->lo = d->start; }
        g_al[j].hi = d->end; g_al[j].n += d->n; open = !strncmp(g_akey, top, strlen(top)) && (!g_akey[strlen(top)] || g_akey[strlen(top)] == '/');
        if (open) { a = &g_al[g_nal++]; memset(a, 0, sizeof *a); scpy(a->key, 16, d->dir); fmt(a->label, 44, "  %s", d->desc[0] ? d->desc : strchr(d->dir, '/') + 1); a->lo = d->start; a->hi = d->end; a->n = d->n; }
    }
}
static int am_pos(void) { int i; for (i = 0; i < g_nal; i++) if (!strcmp(g_al[i].key, g_akey)) return i; return 0; }
static void am_view(void)                                 /* what is on show: the hits in this drawer, the best first */
{
    ADr *a; u32 lo = 0, hi = g_nhit, i, k;
    g_nav = 0; if (!g_amok) return;
    a = &g_al[am_pos()];
    if (g_find[0] && a->key[0]) { lo = hit_at(a->lo); hi = hit_at(a->hi); }
    if (hi - lo > g_capview) { g_capview = hi - lo + 1024; xfree(g_view); g_view = xalloc(g_capview * 4); }
    if (!g_find[0]) { if (hi > lo) memcpy(g_view, g_hit + lo, (hi - lo) * 4); g_nav = hi - lo; return; }
    for (k = 0; k < 3; k++) for (i = lo; i < hi; i++) if (g_hit[i] >> 28 == k) g_view[g_nav++] = g_hit[i] & OFF;
}
static i32 am_selpos(void) { u32 i; for (i = 0; i < g_nav; i++) if (g_view[i] == g_amsel) return (i32)i; return -1; }
static void am_step1(void)                                /* a slice more; at the end, forget a choice that is no longer on show */
{
    u32 had = g_nhit;
    if (g_looking) { g_looking = am_step(65536, hit_cb, 0) ? 2 : 0; if (g_nhit != had) am_view(); }
    if (!g_looking && g_amsel && am_selpos() < 0) g_amsel = 0;
}
static void am_look(int again)                            /* again = 0: only another drawer of the same search */
{
    ADr *a; u32 i;
    if (!g_amok) return;
    for (i = 0; g_find[i] && g_find[i] != ' '; i++) g_word[i] = g_find[i];
    g_word[i] = 0;
    am_drawers(); a = &g_al[am_pos()]; g_top = 0;
    if (again || !g_find[0]) {
        g_nhit = 0; g_looking = 0;
        if (g_find[0]) { am_scan(32, g_ad[g_nad - 1].end, g_find); g_looking = 1; }
        else if (a->key[0]) { am_scan(a->lo, a->hi, ""); g_looking = 1; }
        else for (i = 0; i < g_nrecent; i++) hit_cb(0, am_recent(i), 0, 0);
    }
    am_view(); am_step1(); am_release();                  /* the first slice at once: often that fills the list */
}

/* ---- the Sources tab ---- */
#define SRC (g_tab == B_SRC)
#define GHS (g_tab == B_GH)                                /* looking for projects on GitHub: a page of the Sources tab */
static char g_ghsel[100]; static int g_ghdone, g_ghtyped;
static Row *gh_row(int i)
{
    static Row r; static char n[12]; GhHit *h = &g_gh[i];
    memset(&r, 0, sizeof r); fmt(n, sizeof n, "%u", h->stars); r.id = r.name = h->full; r.ver = n; r.desc = h->desc; r.cat = r.have = r.into = ""; r.inst = (u8)h->have;
    return &r;
}
static int gh_sel(void) { int i; for (i = 0; i < g_ngh; i++) if (!strcmp(g_gh[i].full, g_ghsel)) return i; return -1; }
static char g_ssel[32]; static u32 g_scount;
static Row *src_row(int i)
{
    static Row r; static char n[12];
    memset(&r, 0, sizeof r); cat_serial(i, &g_scount); if (g_scount) fmt(n, sizeof n, "%u", g_scount); else n[0] = 0;
    r.id = r.name = g_repo[i].id; r.ver = n; r.desc = g_repo[i].url; r.cat = r.have = r.into = "";
    return &r;
}

/* ---- the list ---- */
static u32 nrows(void) { return SRC ? (u32)g_nrepo : GHS ? (u32)g_ngh : AM ? g_nav : g_nvis; }
static Row *rowat(u32 k) { return SRC ? src_row((int)k) : GHS ? gh_row((int)k) : AM ? am_row(g_view[k], 0) : &g_row[g_vis[k]]; }
static Row *cur(void) { u32 i; if (SRC) { int k = g_ssel[0] ? repo_index(g_ssel) : -1; return k < 0 ? 0 : src_row(k); } if (GHS) { int k = gh_sel(); return k < 0 ? 0 : gh_row(k); } if (AM) return g_amsel && g_amok ? &g_amcur : 0; for (i = 0; i < g_nvis; i++) if (!strcmp(g_row[g_vis[i]].id, g_sel)) return &g_row[g_vis[i]]; return 0; }
static u32 total(void) { return g_state == S_LIST ? nrows() : g_nlog; }
static u32 maxtop(void) { u32 t = total(); return t > g_page ? t - g_page : 0; }
static int ncl(void) { return AM ? g_nal : g_ncat + 1; }    /* lines in the side list */
typedef struct { int x, w, y, h, kh, ky, ar; u32 total, page, top, max; } Bar;      /* y, h: the way of the handle; ar: height of the two arrows under it */
static int bar(Bar *b, int cats)                          /* where a scroll bar's handle is; 0 = everything fits */
{
    b->total = cats ? (u32)ncl() : total(); b->page = cats ? (u32)g_cpage : g_page; b->top = cats ? (u32)g_ctop : g_top;
    b->x = cats ? CX + CW - CSW : SX; b->w = cats ? CSW : SW; b->max = b->total > b->page ? b->total - b->page : 0;
    b->ar = g_rich && LH >= 90 ? 34 : 0; b->y = LY + (g_rich ? 4 : 1); b->h = LH - b->ar - (g_rich ? 8 : 2);
    if (!b->max) return 0;
    b->kh = (int)((u32)b->h * b->page / b->total); if (b->kh < (g_rich ? 14 : 8)) b->kh = g_rich ? 14 : 8;
    b->ky = b->y + (int)((u32)(b->h - b->kh) * b->top / b->max);
    return 1;
}
static void arrow(const Bar *b, int down, int in) { int y = LY + LH - b->ar + down * 17; face(b->x, y, b->w, 17, in); shape(down ? DOWNW : UPW, in ? P_FILLTEXT : P_TEXT, b->x + (b->w - 7) / 2, y + 7); }
static void scroller(int cats)
{
    Bar b; int some;
    if (cats && !CSW) return;
    some = bar(&b, cats);
    if (g_rich) {
        int x = b.x + 4, w = b.w - 8; if (!some) b.ky = b.y, b.kh = b.h;      /* a trough of dots, and a raised handle */
        box(P_BACK, x, b.y, w, b.ky - b.y); dots(P_DIM, x, b.y, w, b.ky - b.y); box(P_BACK, x, b.ky + b.kh, w, b.y + b.h - b.ky - b.kh); dots(P_DIM, x, b.ky + b.kh, w, b.y + b.h - b.ky - b.kh);
        face(x, b.ky, w, b.kh, 0); return;
    }
    if (!some) { box(P_BACK, b.x + 2, b.y, b.w - 4, b.h); return; }
    box(P_BACK, b.x + 2, b.y, b.w - 4, b.ky - b.y); box(P_BACK, b.x + 2, b.ky + b.kh, b.w - 4, b.y + b.h - b.ky - b.kh); box(P_FILL, b.x + 2, b.ky, b.w - 4, b.kh);
}
static void trough(int cats)                              /* what stays the same around it */
{
    Bar b; bar(&b, cats); if (!g_rich) { bevel(b.x, LY, b.w, LH, 1); return; }
    face(b.x, LY, b.w, LH - b.ar, 0); if (b.ar) { arrow(&b, 0, 0); arrow(&b, 1, 0); }
}
/* ---- the categories: 0 is everything, then g_cat[k - 1]. Counts follow the tab and the search. ---- */
static int catpos(void) { int i; if (AM) return am_pos(); for (i = 0; i < g_ncat; i++) if (!cicmp(g_cat[i].name, g_csel)) return i + 1; return 0; }
static const u8 *pic_for(const char *n)                    /* a picture for a category or one of Aminet's drawers */
{
    static const struct { const char *n; const u8 *p; } K[] = {{"Aminet", I_DISK}, {"Audio", I_AUDIO}, {"Datatypes", I_DATA}, {"Development", I_DEV}, {"Emulation", I_EMU}, {"Games", I_GAME}, {"GitHub", I_GITHUB}, {"Graphics", I_GFX}, {"Input", I_INPUT}, {"Internet", I_NET}, {"Libraries", I_LIB}, {"Multimedia", I_MEDIA}, {"Network", I_NETW}, {"System", I_SYS}, {"Text", I_TEXT}, {"Utilities", I_UTIL},
        {"biz", I_BIZ}, {"comm", I_NET}, {"demo", I_DEMO}, {"dev", I_DEV}, {"disk", I_DISK}, {"docs", I_TEXT}, {"driver", I_CHIP}, {"game", I_GAME}, {"gfx", I_GFX}, {"mags", I_MAG}, {"mods", I_NOTE}, {"mus", I_AUDIO}, {"pix", I_PHOTO}, {"util", I_UTIL}}; u32 i;
    for (i = 0; i < sizeof K / sizeof *K; i++) if (!cicmp(K[i].n, n)) return K[i].p;
    return I_OTHER;
}
static void catline(int i)
{
    int k = g_ctop + i, y = LY + 2 + HH + i * g_crowh, y0 = y, w = CW - CSW - 4, s, bg, fg, l, in = 4; char t[12]; u32 n; const u8 *p = 0;
    if (k >= ncl()) { box(P_BACK, CX + 2, y, w, g_crowh); return; }
    s = k == catpos(); bg = s ? P_FILL : P_BACK; fg = s ? P_FILLTEXT : P_TEXT; n = AM ? g_find[0] ? hit_at(g_al[k].hi) - hit_at(g_al[k].lo) : g_al[k].n : k ? g_cat[k - 1].n : g_ctotal;
    if (s) copper(CX + 2, y, w, g_crowh); else box(bg, CX + 2, y, w, g_crowh);
    if (s && g_rich) bg = 0;
    if (n || !k) fmt(t, sizeof t, "%u", n); else t[0] = 0;
    if (g_crowh >= 18) { in = 26; p = !k ? AM && !g_find[0] ? I_NEW : I_ALL : !AM ? pic_for(g_cat[k - 1].name) : strchr(g_al[k].key, '/') ? 0 : pic_for(g_al[k].key); }
    if (p) art(p, CX + 6, y + (g_crowh - p[1]) / 2, s ? ON_ROW : ON_BACK, y0, g_crowh);
    l = tw(t, strlen(t)); y += (g_crowh - fh) / 2;
    cell(T(AM ? tr(g_al[k].label) : k ? tr(g_cat[k - 1].name) : T("Everything")), CX + 2 + in, y, w - l - in - 8, fg, bg); if (l) cell(t, CX + 2 + w - 4 - l, y, l, s ? fg : P_DIM, bg);
}
static void cats(void)
{
    int i;
    if (!CW || g_state != S_LIST) return;
    if (g_ctop > ncl() - g_cpage) g_ctop = ncl() - g_cpage;
    if (g_ctop < 0) g_ctop = 0;
    for (i = 0; i < g_cpage; i++) catline(i);
    i = 2 + HH + g_cpage * g_crowh; box(P_BACK, CX + 2, LY + i, CW - CSW - 4, LH - 1 - i);
    scroller(1);
}
static void size_text(u32 n, char *z) { z[0] = 0; if (n >= 1u << 20) fmt(z, 16, "%u.%u MB", n >> 20, ((n & 0xfffff) * 10) >> 20); else if (n) fmt(z, 16, "%u KB", (n + 1023) >> 10); }
static void columns(int w, int *nw, int *vw, int *zw)      /* name, version, size; the rest is for what it is */
{
    int cw = tw("n", 1); *nw = cw * (GHS ? 34 : 24); *vw = cw * (AM || GHS ? 7 : 11); *zw = !AM && !SRC && !GHS && w > cw * 62 ? cw * 9 : 0; if (*nw > w * (GHS ? 4 : 3) / 9) *nw = w * (GHS ? 4 : 3) / 9; if (*vw > w / 5) *vw = w / 5; }
static void headings(void)
{
    int y = LY + (HH - fh) / 2, cs = fh > 10 ? (fh - 3) | 1 : (fh - 1) | 1, x = LX + 9 + cs + 6, nw, vw, zw;
    if (!HH) return;
    columns(LW - 13, &nw, &vw, &zw);
    box(P_BACK, LX + 1, LY + 1, LW - 2, HH); box(P_SHADOW, LX + 6, LY + HH - 2, LW - 12, 1); box(P_SHINE, LX + 6, LY + HH - 1, LW - 12, 1);
    cell(T("Name"), x, y, nw - 6, P_DIM, P_BACK); cell(T(SRC ? "Packages" : GHS ? "Stars" : AM ? "Size" : "Version"), x + nw, y, vw - 6, P_DIM, P_BACK); if (zw) cell(T("Download"), x + nw + vw, y, zw - 6, P_DIM, P_BACK);
    vw += zw; cell(T(SRC ? "Address" : "What it is"), x + nw + vw, y, LX + LW - 4 - x - nw - vw, P_DIM, P_BACK);
    if (CW) { cell(T(AM ? "Drawer" : "Category"), CX + 6, y, CW - CSW - 12, P_DIM, P_BACK); box(P_SHADOW, CX + 6, LY + HH - 2, CW - CSW - 12, 1); box(P_SHINE, CX + 6, LY + HH - 1, CW - CSW - 12, 1); }
}
static void line(u32 i)                                   /* i = line on screen */
{
    int y = LY + 2 + HH + (int)i * g_rowh, x = LX + (g_rich && g_state == S_LIST ? 9 : 4), w = LW - (x - LX) - 4; u32 k = g_top + i;
    if (g_state != S_LIST) { box(P_BACK, x, y, w, (g_rowh - fh) / 2); cell(k < g_nlog ? g_log[k] : "", x, y + (g_rowh - fh) / 2, w, P_TEXT, P_BACK); return; }
    if (k >= nrows()) { box(P_BACK, LX + 2, y, LW - 4, g_rowh); return; }
    { Row *r = rowat(k); int s = AM ? g_view[k] == g_amsel : !strcmp(r->id, SRC ? g_ssel : GHS ? g_ghsel : g_sel), bg = s ? P_FILL : P_BACK, fg = s ? P_FILLTEXT : P_TEXT, cs = fh > 10 ? (fh - 3) | 1 : (fh - 1) | 1, g = cs + 6, cw, nw, vw, zw; char z[16];
      columns(w, &nw, &vw, &zw); cw = (g_rowh - fh) / 2;
      if (s) copper(LX + 2, y, LW - 4, g_rowh); else box(bg, LX + 2, y, LW - 4, g_rowh);
      crate(x, y + (g_rowh - cs) / 2, cs, r, fg, bg, s ? P_FILLTEXT : P_FILL);
      y += cw; if (s && g_rich) bg = 0;
      cell(r->name, x + g, y, nw - 6, fg, bg); cell(!AM && ver_unknown(r->ver) ? "" : r->ver, x + g + nw, y, vw - 6, s ? P_FILLTEXT : P_DIM, bg);
      if (zw) { size_text(r->size, z); cell(z, x + g + nw + vw, y, zw - 6, s ? P_FILLTEXT : P_DIM, bg); vw += zw; }
      cell(r->desc, x + g + nw + vw, y, w - g - nw - vw, s ? P_FILLTEXT : P_DIM, bg); }
}
static void center(const char *s, int y) { cell(s, LX + (LW - tw(s, strlen(s))) / 2, y, tw(s, strlen(s)), P_TEXT, P_BACK); }
static void lines(void)
{
    u32 i;
    if (g_top > maxtop()) g_top = maxtop();
    for (i = 0; i < g_page; i++) line(i);
    i = 2 + (u32)HH + g_page * (u32)g_rowh; box(P_BACK, LX + 2, LY + (int)i, LW - 4, LH - 1 - (int)i);
    if (AM) am_release();
    if (g_state == S_LIST && !nrows()) {
        int y = LY + LH / 3; char t[200];
        if (GHS) { center(T(g_ghdone ? "GitHub has no Amiga project like that." : "Type what you are looking for, then press Return."), y); center(T(g_ghdone ? "Try fewer or other words." : "With nothing typed, it lists the best known AmigaOS projects."), y + fh + 2); }
        else if (SRC) { center(T("There are no package sources."), y); center(T("Restore presets brings back the ones " APP " came with."), y + fh + 2); }
        else if (AM) {
            if (!g_amok) { center(T("Aminet is the great archive of Amiga files: more than 86,000 of them."), y - fh - 2); center(T("To browse and search it, " APP " keeps a copy of its list."), y); center(T("That is 2 MB to fetch, and takes 5 MB on disk."), y + fh + 2); }
            else if (g_looking) center(T("Looking..."), y);
            else { ADr *a = &g_al[am_pos()]; if (a->key[0] && g_nhit) { char *l = a->label; while (*l == ' ') l++; fmt(t, sizeof t, T("Nothing in %s matches what you typed."), l); center(t, y); fmt(t, sizeof t, T(g_nhit == 1 ? "There is %u match elsewhere on Aminet." : "There are %u matches elsewhere on Aminet."), g_nhit); center(t, y + fh + 2); } else { center(T("Nothing on Aminet matches what you typed."), y); center(T("Press Esc to clear it."), y + fh + 2); } }
        } else
        if (!g_havecat) { center(T("There is no package list yet."), y); center(T("Click Refresh list to fetch it."), y + fh + 2); }
        else if (g_find[0]) {
            const char *c = CW ? tr(g_csel) : "";
            if (*c) fmt(t, sizeof t, T("Nothing in %s matches what you typed."), c); else scpy(t, sizeof t, T("Nothing matches what you typed."));
            center(t, y);
            if (*c && g_ctotal) { fmt(t, sizeof t, T(g_ctotal == 1 ? "There is %u match in another category." : "There are %u matches in other categories."), g_ctotal); center(t, y + fh + 2); }
            else center(T("Press Esc to clear it."), y + fh + 2);
        } else if (CW && g_csel[0] && g_ninst) { fmt(t, sizeof t, T(g_tab == B_UPD ? "There are no updates in %s." : "Nothing in %s is installed."), tr(g_csel)); center(t, y); }
        else center(T(g_tab == B_UPD ? "Everything you installed is up to date." : "Nothing is installed yet."), y);
        if (g_tab == B_INST && g_havecat && !g_find[0] && !(CW && g_csel[0])) center(T("Find programs looks for what you installed yourself."), y + fh + 2);
    }
    scroller(0);
}

/* Moved by so many lines: what stays on show is moved on the screen itself, and only the new lines are drawn */
static void shift(int cats_, i32 by)
{
    int rh = cats_ ? g_crowh : g_rowh, x = (cats_ ? CX : LX) + 2, y = LY + 2 + HH, w = (cats_ ? CW - CSW : LW) - 4; u32 n = cats_ ? (u32)g_cpage : g_page, a = by < 0 ? (u32)-by : (u32)by, i;
    if (!a) return;
#ifdef FAULTS
    if (g_depth < 8) a = n;                                /* the emulator does not have ScrollRaster */
#endif
    if (a * 4 > n * 3) { if (cats_) cats(); else lines(); return; }
    SetBPen(g_rp, g_pn[P_BACK]); ScrollRaster(g_rp, 0, by * rh, x, y, x + w - 1, y + (int)n * rh - 1);
    for (i = 0; i < a; i++) { u32 k = by < 0 ? i : n - a + i; if (cats_) catline((int)k); else line(k); }
    if (!cats_ && AM) am_release();
    scroller(cats_);
}

/* ---- pictures ---- */
#define TW 160
static PicSet g_ps; static Pic *g_th, *g_full; static char g_thid[64]; static int g_pi, g_thon;
typedef struct { u8 t[16][256]; short pen[256]; int np; } Lut;      /* which pen for which colour of the picture, for each of the 4 x 4 places of the dither pattern */
static Lut *g_lt, *g_lf;
static void lut_free(Lut **l) { int i; if (!*l) return; for (i = 0; i < (*l)->np; i++) ReleasePen(*(long *)(g_scr + 48), (*l)->pen[i]); xfree(*l); *l = 0; }
static Lut *lut(const Pic *p)
{
    static const u8 B[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5}; Lut *l; long cm = *(long *)(g_scr + 48); u32 rgb[3]; u8 have[128][3], plain[256]; int i, k, q, n, amp;
    if (*(u16 *)(GfxBase + 20) < 39 || (g_cyb && g_depth > 8)) return 0;
    l = xalloc(sizeof *l);
    if (g_depth >= 8) {                                   /* 256 colours: the nearest there is, borrowed until the picture goes */
        static const u32 T[] = {0x84000000u, 16, 0};      /* OBP_Precision, PRECISION_ICON: near enough, and easy on the pens */
        for (i = 0; i < 256; i++) { const u8 *c = p->pal + 3 * i; long v = ObtainBestPenA(cm, c[0] * 0x01010101u, c[1] * 0x01010101u, c[2] * 0x01010101u, T); if (v < 0) v = 1; else l->pen[l->np++] = (short)v; for (k = 0; k < 16; k++) l->t[k][i] = (u8)v; }
        return l;
    }
    memset(plain, 0, sizeof plain); n = 1 << (g_depth < 1 ? 1 : g_depth); amp = n <= 4 ? 110 : n <= 8 ? 80 : n <= 16 ? 56 : 28;
    for (i = 0; i < n; i++) { GetRGB32(cm, i, 1, rgb); for (k = 0; k < 3; k++) have[i][k] = (u8)(rgb[k] >> 24); }
    for (k = -1; k < 16; k++) for (i = 0; i < 256; i++) {  /* first without the pattern: what is all but there already stays plain */
        const u8 *c = p->pal + 3 * i; int add = k < 0 ? 0 : ((int)B[k] * 2 - 15) * amp / 32, best = 0; u32 bd = 0xffffffffu; if (k >= 0 && plain[i]) continue;
        for (q = 0; q < n; q++) { int r = c[0] + add - have[q][0], g = c[1] + add - have[q][1], b = c[2] + add - have[q][2]; u32 d = (u32)(r * r) * 3 + (u32)(g * g) * 6 + (u32)(b * b); if (d < bd) { bd = d; best = q; } }
        if (k >= 0) l->t[k][i] = (u8)best; else if (bd < 7000) { plain[i] = 1; for (q = 0; q < 16; q++) l->t[q][i] = (u8)best; }
    }
    return l;
}
static void rgb_rows(long lib, u8 *b, int mod, int x, int y, int w, int h)      /* WritePixelArray(), RECTFMT_RGB */
{
    static long base; register long a0 __asm__("a0") = (long)b, a1 __asm__("a1") = g_rp, d0 __asm__("d0") = 0, d1 __asm__("d1") = 0, d2 __asm__("d2") = mod, d3 __asm__("d3") = x, d4 __asm__("d4") = y, d5 __asm__("d5") = w, d6 __asm__("d6") = h, d7 __asm__("d7") = 0;
    base = lib; __asm__ __volatile__("move.l %%a6,-(%%sp)\n\tmove.l %10,%%a6\n\tjsr -126(%%a6)\n\tmove.l (%%sp)+,%%a6" : "+a"(a0), "+a"(a1), "+d"(d0), "+d"(d1), "+d"(d2), "+d"(d3), "+d"(d4), "+d"(d5), "+d"(d6), "+d"(d7) : "m"(base) : "cc", "memory");
}
static void blit(const Pic *p, const Lut *l, int x, int y, int w, int h)      /* made to fit w x h */
{
    long lib = l ? 0 : OpenLibrary("cybergraphics.library", 40); int rows = 16, by = l ? 1 : 3, mod = (w * by + 15) & ~15, i, k, n = 0, v40 = *(u16 *)(GfxBase + 20) >= 40; u8 *b; u16 *map;
    if (!l && !lib) return;
#ifdef FAULTS
    if (fs_assign_ok("SNAP:")) v40 = 0;                   /* the emulator does not have WriteChunkyPixels */
#endif
    b = xalloc((u32)mod * (u32)rows); map = xalloc((u32)w * 2 + 2); for (i = 0; i < w; i++) map[i] = (u16)((u32)i * p->w / (u32)w);
    for (i = 0; i < h; i++) {
        const u8 *s = p->px + (u32)i * p->h / (u32)h * p->w; u8 *d = b + n * mod;
        if (l) { const u8 (*t)[256] = l->t + (i & 3) * 4; for (k = 0; k < w; k++) *d++ = t[k & 3][s[map[k]]]; }
        else for (k = 0; k < w; k++) { const u8 *c = p->pal + 3 * s[map[k]]; *d++ = c[0]; *d++ = c[1]; *d++ = c[2]; }
        if (++n < rows && i + 1 < h) continue;
        if (!l) rgb_rows(lib, b, mod, x, y + i + 1 - n, w, n);
        else if (v40) WriteChunkyPixels(g_rp, x, y + i + 1 - n, x + w - 1, y + i, b, mod);
        else { int j; for (j = 0; j < n; j++) for (k = 0; k < w;) { int e = k; const u8 *q = b + j * mod; while (e < w && q[e] == q[k]) e++; SetAPen(g_rp, q[k]); RectFill(g_rp, x + k, y + i + 1 - n + j, x + e - 1, y + i + 1 - n + j); k = e; } }
        n = 0;
    }
    xfree(map); xfree(b); if (lib) CloseLibrary(lib);
}
static void fit(const Pic *p, int mw, int mh, int *w, int *h)      /* never made bigger */
{
    *w = p->w; *h = p->h;
    if (*w > mw) { *h = (int)((u32)*h * (u32)mw / (u32)*w); *w = mw; }
    if (*h > mh) { *w = (int)((u32)*w * (u32)mh / (u32)*h); *h = mh; }
    if (*w < 1) *w = 1;
    if (*h < 1) *h = 1;
}
static void th_drop(void) { lut_free(&g_lt); pic_free(g_th); g_th = 0; g_thid[0] = 0; g_ps.n = 0; }
static void full_drop(void) { lut_free(&g_lf); pic_free(g_full); g_full = 0; }
static int pics_of(const Row *r)                          /* the pictures of the selected one; loads its thumbnail once */
{
    char id[64]; if (!r || SRC || GHS || !g_pics) { th_drop(); return 0; }
    if (AM) am_id(r->id, id, 64); else scpy(id, 64, r->id);
    if (!strcmp(id, g_thid)) return g_ps.n;
    th_drop(); scpy(g_thid, 64, id); return pic_find(id, &g_ps);
}
static void thumb(void)                                   /* at the right of the details */
{
    int w, h, x = X1 - TW; if (!g_thon) return;
    box(P_BACK, x - 12, DY, TW + 12, DH);
    if (!g_th && (g_th = pic_thumb(&g_ps))) g_lt = lut(g_th);
    if (!g_th) return;
    fit(g_th, TW - 2, DH - 2, &w, &h); bevel(X1 - w - 2, DY, w + 2, h + 2, 1); blit(g_th, g_lt, X1 - w - 1, DY + 1, w, h);
}
static void show_full(void)
{
    int top = BNH ? W8(55) + BNH + 8 : FY + BH + 4, bot = BY - (BNH ? 16 : 6), w, h; if (!g_full) return;
    fit(g_full, X1 - X0, bot - top, &w, &h); blit(g_full, g_lf, X0 + (X1 - X0 - w) / 2, top + (bot - top - h) / 2, w, h);
}

/* ---- the details under the list ---- */
static int wrap(const char *s, int x, int y, int w, int max)    /* returns lines used; clears the rest */
{
    int n = 0;
    while (n < max) {
        u32 k = fits(s, strlen(s), w), e; char t[240];
        if (n == max - 1) { cell(s, x, y + n * (fh + 1), w, P_TEXT, P_BACK); n++; break; }
        if (s[k]) { e = k; while (e && s[e] != ' ') e--; if (e) k = e; }
        if (k > 239) k = 239;
        memcpy(t, s, k); t[k] = 0; cell(t, x, y + n * (fh + 1), w, P_TEXT, P_BACK); n++;
        s += k; while (*s == ' ') s++;
        if (!*s) break;
    }
    if (n < max) box(P_BACK, x, y + n * (fh + 1), w, (max - n) * (fh + 1));
    return n;
}
#define HY (DY + (TH - fh) / 2)
static void head(const u8 *p, const char *s, int w)        /* its name, and beside it the picture of its category where there is room */
{
    if (!BNH) { title(s, X0, DY, w); return; }
    box(P_BACK, X0, DY, w, TH); art(p, X0, DY + (TH - p[1]) / 2, ON_BACK, 0, 0); cell(s, X0 + 22, HY, w - 22, P_TEXT, P_BACK);
}
#define DL(n) (DY + TH + 4 + (n) * (fh + 1))
#define DS (DL(3) + 3)
static void details(void)
{
    Row *r = cur(); char t[300], z[16]; int was = g_thon, x1, w;
    g_thon = g_state == S_LIST && pics_of(r) > 0 && DH >= 96;
    x1 = X1 - (g_thon ? TW + 14 : 0); w = x1 - X0; if (was && !g_thon) box(P_BACK, X1 - TW - 12, DY, TW + 12, DH);
    if (g_thon) thumb();
    if (g_state != S_LIST) { box(P_BACK, X0, DY, w, DH); return; }
    if (!r && SRC) {
        fmt(t, sizeof t, T(!g_nrepo ? "" : g_nrepo == 1 ? "%u source of packages." : "%u sources. Where two have the same package, the one higher in the list is used."), g_nrepo);
        box(P_BACK, X0, DY, w, 4); cell(t, X0, DY + 4, w, P_TEXT, P_BACK); box(P_BACK, X0, DY + 4 + fh, w, DH - fh - 4); return;
    }
    if (!r && GHS) {
        if (g_ngh) fmt(t, sizeof t, T(g_ghall > (u32)g_ngh ? "%u projects, the first %u shown. A star is somebody on GitHub who likes it." : "%u projects. A star is somebody on GitHub who likes it."), g_ghall > (u32)g_ngh ? g_ghall : (u32)g_ngh, (u32)g_ngh); else t[0] = 0;
        box(P_BACK, X0, DY, w, 4); cell(t, X0, DY + 4, w, P_TEXT, P_BACK); box(P_BACK, X0, DY + 4 + fh, w, DH - fh - 4); return;
    }
    if (!r && AM) {
        u32 old = now_day() > g_amday ? now_day() - g_amday : 0; ADr *a = g_amok ? &g_al[am_pos()] : 0;
        if (!a) t[0] = 0;
        else if (g_find[0]) fmt(t, sizeof t, T(g_looking ? "%u found so far..." : !g_nav ? "" : g_nav == 1 ? "%u file matches." : "%u files match."), g_nav);
        else if (!a->key[0]) fmt(t, sizeof t, T("%u files arrived in the last month. Type to search all %u."), g_nrecent, g_amcount);
        else fmt(t, sizeof t, T("%u files in this drawer. Type to search all of Aminet."), a->n);
        box(P_BACK, X0, DY, w, 4); cell(t, X0, DY + 4, w, P_TEXT, P_BACK); box(P_BACK, X0, DY + 4 + fh, w, DH - fh - 4);
        if (a && old > 6) { fmt(t, sizeof t, T("This list is %u days old. Refresh list fetches today's."), old); cell(t, X0, DY + fh + 8, w, P_TEXT, P_BACK); }
        return;
    }
    if (DS + fh < DY + DH) box(P_BACK, X0, DS + fh, w, DY + DH - DS - fh);
    box(P_BACK, X0, DY + TH, w, 4); box(P_BACK, X0, DL(3) - 1, w, DS - DL(3) + 1);      /* the gaps between the lines */
    if (SRC) {
        const Repo *q = &g_repo[repo_index(r->id)]; int l;
        if (g_scount) fmt(t, sizeof t, T(g_scount == 1 ? "%u package" : "%u packages"), g_scount); else scpy(t, sizeof t, T("Not fetched yet"));
        l = tw(t, strlen(t)); box(P_BACK, x1 - l - 8, DY, l + 8, DL(0) - DY); cell(t, x1 - l, HY, l, P_DIM, P_BACK); head(gh_is(q->url) ? I_GITHUB : I_NET, r->name, w - l - 8); wrap(r->desc, X0, DL(0), w, 2);
        cell(T(gh_is(q->url) ? "A GitHub project. " APP " follows its newest release, over https only." : q->key[0] ? "Signed: its list is checked against its owner's key every time." : !cincmp(q->url, "https://", 8) ? "Not signed. It is fetched over https only, and the site's certificate is checked." : "Not signed, so nothing proves that its packages are genuine."), X0, DL(2), w, P_TEXT, P_BACK);
        box(P_BACK, X0, DS, w, fh); return;
    }
    if (GHS) {
        int l; fmt(t, sizeof t, T(r->ver[0] == '1' && !r->ver[1] ? "%s star" : "%s stars"), r->ver); l = tw(t, strlen(t));
        box(P_BACK, x1 - l - 8, DY, l + 8, DL(0) - DY); cell(t, x1 - l, HY, l, P_DIM, P_BACK); head(I_GITHUB, r->name, w - l - 8); wrap(T(r->desc[0] ? r->desc : "Its owner does not say what it is."), X0, DL(0), w, 3);
        cell(T(r->inst ? "You follow this one. It is under All, in the category GitHub." : "Following it checks whether it has something for this Amiga."), X0, DS, w, P_TEXT, P_BACK); return;
    }
    if (AM) {
        ARec *a = &g_amr[1]; u32 wk = a->age, old = now_day() > g_amday ? (now_day() - g_amday) / 7 : 0; const char *ds = g_ad[a->dir].desc; int l;
        fmt(t, sizeof t, "%s%s%s, %s", g_ad[a->dir].dir, ds[0] ? ", " : "", ds, a->size); l = tw(t, strlen(t)); if (l > w / 2) l = w / 2;
        box(P_BACK, x1 - l - 8, DY, l + 8, DL(0) - DY); cell(t, x1 - l, HY, l, P_DIM, P_BACK); { char top[16], *e; scpy(top, 16, g_ad[a->dir].dir); if ((e = strchr(top, '/'))) *e = 0; head(pic_for(top), a->name, w - l - 8); } wrap(r->desc, X0, DL(0), w, 2);
        if (wk < 999) wk += old;
        if (wk >= 999) scpy(t, sizeof t, T("Uploaded more than 19 years ago.")); else if (wk < 2) scpy(t, sizeof t, T(wk ? "Uploaded last week." : "Uploaded this week.")); else if (wk < 9) fmt(t, sizeof t, T("Uploaded %u weeks ago."), wk); else if (wk < 104) fmt(t, sizeof t, T("Uploaded %u months ago."), wk * 12 / 52); else fmt(t, sizeof t, T("Uploaded %u years ago."), wk / 52);
        cell(t, X0, DL(2), w, P_DIM, P_BACK);
        cell(T(r->upd ? "You have an earlier upload of this." : r->inst ? "Installed." : ""), X0, DS, w, P_TEXT, P_BACK);
        return;
    }
    if (!r) {
        if (g_find[0] && g_havecat) fmt(t, sizeof t, T(!g_nvis ? "" : g_nvis == 1 ? "%u package matches." : "%u packages match."), g_nvis);
        else if (g_tab == B_INST && g_havecat && g_ninst) scpy(t, sizeof t, T(TICKS ? "A tick is looked after by " APP ". A dot is something you installed yourself." : "A box is looked after by " APP ". A dot is something you installed yourself."));
        else if (g_tab == B_UPD && g_havecat) fmt(t, sizeof t, T(g_nupall ? "Pick one to see what it is, or upgrade them all at once." : ""));
        else { int in = CW && g_csel[0]; fmt(t, sizeof t, T(!g_havecat ? "" : in ? "%u of %u packages. Type to search, or pick one from the list." : "%u packages for this Amiga. Type to search, or pick one from the list."), in ? g_nvis : g_nrow, g_nrow); }
        box(P_BACK, X0, DY, w, 4); cell(t, X0, DY + 4, w, P_TEXT, P_BACK); box(P_BACK, X0, DY + 4 + fh, w, DH - fh - 4); return;
    }
    size_text(r->size, z);
    fmt(t, sizeof t, "%s%s%s", tr(r->cat), z[0] && r->cat[0] ? ", " : "", z);
    { int l = tw(t, strlen(t)) + 8; box(P_BACK, x1 - l, DY, l, DL(0) - DY); cell(t, x1 - l + 8, HY, l - 8, P_DIM, P_BACK);
      fmt(t, sizeof t, "%s%s%s", r->name, ver_unknown(r->ver) || ends_ci(r->name, r->ver) ? "" : " ", ver_unknown(r->ver) || ends_ci(r->name, r->ver) ? "" : r->ver); head(pic_for(r->cat), t, w - l); }
    wrap(r->desc, X0, DL(0), w, 3);
    if (r->hand) {
        char d[PATHN], *e; scpy(d, PATHN, r->into); if ((e = strrchr(d, '/')) || (e = strchr(d, ':') + 1)) *e = 0;      /* the drawer it is in */
        fmt(t, sizeof t, T(!r->have[0] ? "You have a copy in %s%s. It does not say its version." : r->hand == 1 ? "You have this already: %s, in %s" : r->hand == 4 ? "You have %s, in %s. Its number is of another kind than the package's." : r->hand == 3 ? "Yours is newer: %s, in %s" : "You have %s, in %s"), r->have, d);
    }
    else if (r->upd && r->am) scpy(t, sizeof t, T("Aminet has a newer upload of this."));
    else if (r->upd) fmt(t, sizeof t, T("You have %s. Version %s is available."), r->have, r->ver);
    else if (r->held == 2) fmt(t, sizeof t, T(r->am ? "Held as it is. Aminet has a newer upload." : "Held at %s. A newer version is available."), r->have);
    else if (r->held) fmt(t, sizeof t, T("Held at %s, so it is left out of upgrades."), r->have);
    else if (r->inst) fmt(t, sizeof t, T(r->autoinst ? "Installed because another package needs it." : r->into[0] ? "Installed in %s." : "Installed."), r->into);
    else { char v[40]; const char *a = on_system(r->id, v, sizeof v); if (a) fmt(t, sizeof t, T(v[0] ? "You already have this, installed by hand: version %s." : "You already have this, installed by hand."), v); else t[0] = 0; }
    cell(t, X0, DS, w, P_TEXT, P_BACK);
}

/* ---- layout ---- */
static Btn *add(int id, const char *l, int x, int y, int w, int sunk) { Btn *b = &g_btn[g_nbtn++]; b->id = (u8)id; b->label = l; b->x = (short)x; b->y = (short)y; b->w = (short)w; b->h = BH; b->sunk = (u8)sunk; b->pic = 0; return b; }
static int g_ntab = 5; static u8 g_undo, g_fresh;         /* g_fresh: the window has just been cleared */
#define DKW 26
static int bw(const char *l) { int w = tw(l, strlen(l)) + 20, m = tw("Upgrade", 7) + 20; return w > m ? w : m; }
static int has_news(const Row *r)                          /* does its source say what is new? Looked up once */
{
    static char id[64], ver[48]; static int yes; Pkg *p; if (r->am || r->hand || !(r->upd || r->inst) || AM || SRC || GHS) return 0;
    if (strcmp(id, r->id) || strcmp(ver, r->ver)) { scpy(id, 64, r->id); scpy(ver, 48, r->ver); p = r->repo < g_nrepo ? cat_find(r->repo, id) : 0; yes = p && p->notes && p->notes[0]; pkg_free(p); }
    return yes;
}
static const char *g_title; static int g_held;             /* held: something runs that cannot be stopped from here */
static int g_fk;                                           /* the page with three fields: 0 = a package source, 1 = a problem */
const char *g_go, *g_nogo;                                /* other words for Go ahead and Cancel */
static void buttons(void)                                 /* only what makes sense right now is there to click */
{
    static u32 tabs_, rest; Row *r = cur(); int i, x, e, pics = g_rich && BH >= 20, left; Btn *b; u32 h[2];
again:
    g_nbtn = 0; x = X0; e = X1; left = 0;                 /* left: how many had no room */
#define WIDE(l_) (bw(l_) + (pics ? 21 : 0))
#define LEFT(id, l, p) do { const char *l_ = tr(l); if (x + WIDE(l_) <= X1) { b = add(id, l_, x, BY, WIDE(l_), 0); if (pics) b->pic = I_##p; x += b->w + 6; } else left++; } while (0)
#define RIGHT(id, l, p) do { const char *l_ = tr(l); if (e - WIDE(l_) >= x) { e -= WIDE(l_); b = add(id, l_, e, BY, WIDE(l_), 0); if (pics) b->pic = I_##p; e -= 6; } else left++; } while (0)     /* the menu has these too */
    if (g_state == S_LIST) {
        static const int id[5] = {B_ALL, B_AM, B_INST, B_UPD, B_SRC}; const char *l[5]; int t = BNH ? TX : X1;
        l[4] = T("Sources"); l[0] = T("All"); l[1] = "Aminet"; l[2] = g_cnt[0]; l[3] = g_cnt[1];
        if (BNH) for (i = 0; i < g_ntab; i++) { int w = tw(l[i], strlen(l[i])) + 20; Btn *q = add(id[i], l[i], t, 0, w, g_tab == id[i] || (GHS && id[i] == B_SRC)); q->h = BNH; q->y = W8(55); t += w + 1; }
        else for (i = g_ntab - 1; i >= 0; i--) { int w = tw(l[i], strlen(l[i])) + 16; t -= w; add(id[i], l[i], t, FY, w, g_tab == id[i] || (GHS && id[i] == B_SRC)); t -= 2; }
        if (BNH) { add(B_DARK, "Dark", X1 - DKW, FY, DKW, 0); }
        if (SRC) {
            LEFT(B_ADD, "Add source", ADD); LEFT(B_GH, "Search GitHub", GITHUB); if (repo_presets(0)) LEFT(B_OFFICIAL, "Restore presets", UNDO);
            if (r) { if (repo_index(r->id) > 0) LEFT(B_UP, "Move up", UP); LEFT(B_REMOVE, "Remove", REMOVE); }
        } else if (GHS) { if (r && !r->inst) LEFT(B_MAIN, "Follow", ADD); LEFT(B_SRCS, "Back to sources", BACK); }
        else if (AM && !g_amok) { LEFT(B_GET, "Get the list", INSTALL); }
        else if (r && r->hand) { if (r->hand < 3) { if (r->hand == 2) LEFT(B_MAIN, "Upgrade", UPGRADE); else LEFT(B_MAIN, "Look after", KEEP); }; LEFT(B_NOT, "Not this one", CANCEL); }
        else if (r) { if (r->upd) LEFT(B_MAIN, "Upgrade", UPGRADE); else if (!r->inst) LEFT(B_MAIN, "Install", INSTALL); if (r->inst && strcmp(r->id, SELF)) { LEFT(B_OPEN, "Open", OPEN); LEFT(B_REMOVE, "Remove", REMOVE); } if (AM) LEFT(B_README, "Readme", TEXT); }
        if (r && has_news(r)) LEFT(B_NEWS, "What's new", NEW);
        if (r && pics_of(r)) LEFT(B_PICS, "Pictures", PHOTO);
        if (g_tab == B_INST) { if (g_undo) RIGHT(B_UNDO, "Undo", UNDO); }
        else if (GHS) RIGHT(B_SEARCH, "Search", FIND);
        else if (SRC ? g_nrepo > 0 : !AM || g_amok) RIGHT(B_REFRESH, "Refresh list", REFRESH);
        if (g_nupall && !AM && !SRC && !GHS && g_tab != B_INST) RIGHT(B_UPALL, "Upgrade all", UPGRADE);
        if (g_tab == B_INST) RIGHT(B_FIND, "Find programs", FIND);
    } else if (g_state == S_ASK) { LEFT(B_GO, g_go ? g_go : "Go ahead", GO); if (g_movable) LEFT(B_WHERE, "Change drawer...", WHERE); if (g_nogo) LEFT(B_CANCEL, g_nogo, WHERE); else LEFT(B_CANCEL, "Cancel", CANCEL); }
    else if (g_state == S_BUSY) { if (!g_stopped && !g_held) LEFT(B_STOP, "Stop", STOP); }
    else if (g_state == S_PIC) { LEFT(B_CLOSE, "Close", CANCEL); if (g_ps.n > 1) LEFT(B_NEXT, "Next picture", NEXT); }
    else if (g_state == S_FORM) { if (g_fk) LEFT(B_SAVE, "Next", NEXT); else LEFT(B_SAVE, "Add source", ADD); LEFT(B_BACK, "Cancel", CANCEL); RIGHT(B_PASTE, "Paste", PASTE); }
    else LEFT(B_DONE, "Done", GO);
    if (left && pics) { pics = 0; goto again; }           /* words matter more */
    h[0] = h[1] = 5381; for (i = 0; i < g_nbtn; i++) { const char *c; u32 *v; b = &g_btn[i]; v = &h[!(b->id == B_DARK || is_tab(b->id))]; for (c = b->label; *c; c++) *v = *v * 33 + (u8)*c; *v = (*v * 33 + b->id) * 65537 + (u32)(b->x * 4 + b->w * 1031 + b->sunk); }
    if (g_fresh || h[1] != rest) box(P_BACK, X0, BY, X1 - X0, BH);
    for (i = 0; i < g_nbtn; i++) { int t = g_btn[i].id == B_DARK || is_tab(g_btn[i].id); if (g_fresh || (t ? h[0] != tabs_ : h[1] != rest)) btn_draw(&g_btn[i], 0); }      /* the ones that are there already stay */
    tabs_ = h[0]; rest = h[1]; g_fresh = 0;
}
static void find(void)
{
    char t[44]; int n, y = FY + (BH - fh) / 2;
    if (g_state != S_LIST || FW <= 30 || SRC) return;
    if (BNH) { int x = FX + 24, w = FW - 28; box(P_BACK, FX + 1, FY + 1, FW - 2, BH - 2); bevel(FX, FY, FW, BH, 1); art(I_FIND, FX + 4, FY + (BH - 16) / 2, ON_BACK, 0, 0);
        if (!g_find[0]) { cell(T(GHS ? "Search GitHub" : "Type to search"), x + 4, y, w - 6, P_DIM, P_BACK); n = 0; }
        else { scpy(t, sizeof t, g_find); n = tw(t, strlen(t)); while (n > w - 8) { memmove(t, t + 1, strlen(t)); n = tw(t, strlen(t)); } cell(t, x, y, w - 4, P_TEXT, P_BACK); }
        box(P_FILL, x + n, y, 2, fh); return; }
    scpy(t, sizeof t, g_find); n = tw(t, strlen(t)); while (n > FW - 14) { memmove(t, t + 1, strlen(t)); n = tw(t, strlen(t)); } cell(t, FX + 6, y, FW - 10, P_TEXT, P_BACK);
    box(P_FILL, FX + 6 + n, y, 2, fh);                    /* the cursor is always here: just type */
}
static void band(void) { int x = W8(54), w = W16(8) - W8(54) - W8(56); sky(x, W8(55), w, BNH - 1); box(P_SHINE, x, TABB - 1, w, 1); art(I_CRATE, X0 + 2, W8(55) + (BNH - I_CRATE[1]) / 2, ON_SKY, 0, 0); }
static void on_band(const char *s, int x, int w) { title_on(s, x, W8(55) + (BNH - fh) / 2, w + 8, P_TEXT, 0); }
static void filter(void);
/* ---- the page for adding a source, and the one for reporting a problem ---- */
static char g_fld[3][256]; static int g_fcur, g_formback; static short g_fy[3];
static void field(int i)
{
    static const char *const LB[6] = {"Address", "Name", "Key", "What happened?", "What did you do just before?", "Your e-mail address"};
    static const char *const HT[6] = {"http://example.org/packages, or a GitHub project: github.com/owner/name", "What to call it: letters, digits and - only. A GitHub project needs no name.", "Paste the one its owner gives out. If there is none, leave this empty.", "In any language. The line moves along as you type.", "The more exactly you say it, the better we can try it ourselves.", "Only if you would like an answer. You can leave this empty."};
    int y = g_fy[i], h = fh + 6, w = i != 1 || g_fk ? X1 - X0 : (X1 - X0) / 3, x = X0, n; const char *s = g_fld[i], *e = s + strlen(s);
    cell(tr(LB[i + g_fk * 3]), x, y, w, P_TEXT, P_BACK); y += fh + 2;
    box(P_BACK, x + 1, y + 1, w - 2, h - 2); bevel(x, y, w, h, 1);
    while (tw(s, (u32)(e - s)) > w - 14) s++;                /* the end is what is being typed */
    n = tw(s, (u32)(e - s)); cell(s, x + 6, y + 3, w - 10, P_TEXT, P_BACK); if (i == g_fcur) box(P_FILL, x + 6 + n, y + 3, 2, fh);
    cell(tr(HT[i + g_fk * 3]), x, y + h + 2, X1 - X0, P_DIM, P_BACK);
}
static int typed(int c) { c &= 255; return g_fk && g_fcur < 2 ? c >= 32 && (c < 127 || c > 159) : c > 32 && c < 127; }      /* addresses have no spaces or accents */
static void form(void) { int i, st = 3 * fh + 6 + 4 + (BNH ? 16 : 3); for (i = 0; i < 3; i++) { g_fy[i] = (short)(LY + i * st); field(i); } }
static void focus(int i) { int o = g_fcur; if (i < 0) i = 2; if (i > 2) i = 0; g_fcur = i; field(o); field(i); }
static void draw(void)
{
    int w, tabs, i, ih, nm = 0;
    g_fresh = 1;
    w = tw(T("Find"), (int)strlen(T("Find")));
    X0 = (short)(W8(54) + 6); Y0 = (short)(W8(55) + 4); X1 = (short)(W16(8) - W8(56) - 6); Y1 = (short)(W16(10) - W8(57) - 4);
    ih = Y1 - Y0; BNH = HH = 0; TH = (short)fh; BH = (short)(fh + 6); g_rowh = fh + 1;
    if (g_rich && ih > 24 * fh && ih > 280) { BNH = (short)(fh + 25 < 42 ? 42 : fh + 25); HH = (short)(g_state == S_LIST ? fh + 7 : 0); BH = (short)(fh + 10 < 20 ? 20 : fh + 10); g_rowh = g_state != S_LIST ? fh + 2 : fh + 5 < 14 ? 14 : fh + 5; if (TH < 16) TH = 16; Y1 -= 2; }
    g_crowh = BNH && g_rowh < 18 ? 18 : g_rowh;
    FY = (short)(BNH ? W8(55) + (BNH - 1 - BH) / 2 : Y0); BY = (short)(Y1 - BH); DH = 0; DY = 0; DH = (short)(g_state == S_LIST ? DS + fh : g_state == S_BUSY ? 2 * fh + 10 : 0); if (DH && g_state == S_LIST && g_pics && BNH && ih > 420 && DH < 106) DH = 106; DY = (short)(BY - DH - 4 - (BNH ? DH ? 8 : 6 : 0));
    SW = g_rich ? 18 : 16; LY = (short)(BNH ? W8(55) + BNH + 8 : FY + BH + 4); LH = (short)(DY - (BNH ? 10 : 4) - LY); SX = (short)(X1 - SW); g_page = LH - HH > g_rowh + 3 ? (u32)((LH - 3 - HH) / g_rowh) : 1;
    CX = X0; CW = CSW = 0; g_cpage = LH - HH > g_crowh + 3 ? (LH - 3 - HH) / g_crowh : 1;
    if (g_state == S_LIST && !SRC && !GHS && (AM ? g_amok : g_ncat > 1) && X1 - X0 >= 58 * tw("n", 1)) {
        int m = twz(T("Everything"));
        if (AM) { m = tw("Miscellaneous games", 19); for (i = 0; i < 32; i += 2) { int l = twz(T(topname(TOPS[i]))) + 8; if (l > m) m = l; } }    /* fixed, so it does not jump about as drawers open */
        else for (i = 0; i < g_ncat; i++) { int l = twz(tr(g_cat[i].name)); if (l > m) m = l; }
        m += tw("00000", AM ? 5 : 4) + (g_crowh >= 18 ? 40 : 18); if (m > (X1 - X0) * (AM ? 3 : 2) / (AM ? 10 : 8)) m = (X1 - X0) * (AM ? 3 : 2) / (AM ? 10 : 8);
        if (AM || g_ncat + 1 > g_cpage) { CSW = g_rich ? 18 : 12; m += CSW + 4; }
        CW = (short)m;
    }
    LX = (short)(CW ? X0 + CW + 6 : X0); LW = (short)(SX - 2 - LX); i = 0;
    if (AM) { if (g_state == S_LIST && !CW && g_akey[0]) { g_akey[0] = 0; am_look(1); } }
    else if (g_state == S_LIST && !SRC && !GHS && !CW && g_csel[0]) { g_csel[0] = 0; filter(); }      /* a list that is not on show must not hide anything */
    box(P_BACK, W8(54), W8(55) + BNH, W16(8) - W8(54) - W8(56), W16(10) - W8(55) - W8(57) - BNH);
    if (BNH) { band(); nm = title_w(APP) + 18; }
    fmt(g_cnt[0], 40, "%s (%u)", T("Installed"), g_ninst); fmt(g_cnt[1], 40, "%s (%u)", T("Updates"), g_nupd);
    for (g_ntab = 5;;) {                                  /* typing needs its room. When it gets tight, first the name goes, then the counts, then the Sources tab (the menu has it too) */
        tabs = tw(g_cnt[0], strlen(g_cnt[0])) + tw(g_cnt[1], strlen(g_cnt[1])) + twz(T("All")) + twz("Aminet") + (g_ntab == 5 ? twz(T("Sources")) : 0) + g_ntab * (BNH ? 20 : 18); TX = (short)(X0 + I_CRATE[0] + 16 + nm);
        if (X1 - (BNH ? DKW + 4 : 0) - tabs - 10 - (BNH ? TX : X0 + w + 8) >= 14 * tw("n", 1)) break;
        if (BNH && nm) nm = 0; else if (strcmp(g_cnt[0], T("Installed"))) { scpy(g_cnt[0], 40, T("Installed")); scpy(g_cnt[1], 40, T("Updates")); } else if (g_ntab == 5) g_ntab = 4; else break;
    }
    if (g_state == S_LIST && BNH) { if (nm) on_band(APP, X0 + I_CRATE[0] + 16, nm); FX = (short)(TX + tabs + 20); FW = (short)(X1 - DKW - 6 - FX); if (FW > 250) { FX = (short)(FX + FW - 250); FW = 250; } if (FW > 30) find(); }
    else if (BNH) on_band(g_title ? g_title : APP, X0 + I_CRATE[0] + 16, X1 - X0 - I_CRATE[0] - 16);
    else if (g_state == S_LIST) { FX = (short)(X0 + w + 8); FW = (short)(X1 - tabs - 10 - FX); if (!SRC) cell(T("Find"), X0, FY + (BH - fh) / 2, w, P_TEXT, P_BACK); if (FW > 30 && !SRC) { box(P_BACK, FX, FY, FW, BH); bevel(FX, FY, FW, BH, 1); find(); } }
    else if (g_title) title(g_title, X0, FY + (BH - fh) / 2, X1 - X0);
    if (g_state == S_FORM) { form(); buttons(); return; }
    if (g_state == S_PIC) { show_full(); buttons(); return; }
    bevel(LX, LY, LW, LH, 1); trough(0);
    if (CW) { bevel(CX, LY, CW - CSW, LH, 1); if (CSW) trough(1); }
    headings(); cats(); lines(); details(); buttons();
}
static int g_arrow;                                        /* one of a scroll bar is held: 1 up, 2 down, 3 and 4 in the side list */
static void state(int s) { g_state = s; g_drag = -1; g_arrow = 0; g_down = 0; draw(); }

/* ---- data ---- */
static void rows_free(void) { u32 i; for (i = 0; i < g_nrow; i++) xfree(g_row[i].id); xfree(g_row); xfree(g_vis); g_row = 0; g_vis = 0; g_nrow = g_nvis = 0; }
static char *put(char **p, const char *s) { char *o = *p; u32 n = strlen(s) + 1; memcpy(o, s, n); *p += n; return o; }
static Row *newrow(const char *id, const char *name, const char *ver, const char *have, const char *cat, const char *desc, const char *into)
{
    char *b; Row *r;
    if (!(g_nrow & 127)) g_row = xrealloc(g_row, (g_nrow + 128) * sizeof *g_row);
    r = &g_row[g_nrow++]; memset(r, 0, sizeof *r);
    b = xalloc(strlen(id) + strlen(name) + strlen(ver) + strlen(have) + strlen(cat) + strlen(desc) + strlen(into) + 7);
    r->id = put(&b, id); r->name = put(&b, name); r->ver = put(&b, ver); r->have = put(&b, have); r->cat = put(&b, cat); r->desc = put(&b, desc); r->into = put(&b, into);
    return r;
}
typedef struct { char id[64], ver[48], sort[48], repo[32], name[80], desc[120], into[PATHN]; u8 autoinst, seen, am, upd, held, prev; } Have;
static Have *g_have; static u32 g_nhave; static int g_r;
static int have_cb(void *u, Rcpt *r) { Have *h; (void)u; if (!(g_nhave & 31)) g_have = xrealloc(g_have, (g_nhave + 32) * sizeof *g_have); h = &g_have[g_nhave++]; memset(h, 0, sizeof *h); scpy(h->id, 64, r->id); scpy(h->ver, 48, r->version); scpy(h->sort, 48, r->sortver); scpy(h->repo, 32, r->repo); h->autoinst = (u8)r->autoinst; h->held = (u8)r->held; h->prev = (u8)past_has(r); scpy(h->name, 80, r->name); scpy(h->desc, 120, r->desc); scpy(h->into, PATHN, r->into); if (r->apath[0]) { h->am = 1; h->upd = (u8)am_newer(r); } return 1; }
static int row_cb(void *u, const Rec *c)
{
    u32 i; Have *h = 0; Row *r; (void)u;
    for (i = 0; i < g_nhave; i++) if (!strcmp(g_have[i].id, c->id)) h = &g_have[i];
    if (h ? cicmp(h->repo, g_repo[g_r].id) != 0 && repo_index(h->repo) >= 0 : 0) return 1;      /* shown from the source it came from */
    for (i = 0; g_r && i < g_nrow; i++) if (!strcmp(g_row[i].id, c->id)) return 1;                 /* an earlier source wins */
    if (!c->ok && !h) { g_hidden++; return 1; }
    r = newrow(c->id, c->name, h && h->held ? h->ver : c->version, h ? h->ver : "", c->category, c->desc, h ? h->into : ""); r->size = c->size; r->repo = g_r;
    if (h) { const char *n = c->sortver[0] ? c->sortver : c->version, *o = h->sort[0] ? h->sort : h->ver; h->seen = 1; r->inst = 1; r->autoinst = h->autoinst; r->upd = c->ok && !ver_unknown(n) && !ver_unknown(o) && ver_cmp(n, o) > 0; r->held = h->held; r->prev = h->prev; if (r->held && r->upd) { r->upd = 0; r->held = 2; } }
    return 1;
}
static void filter(void)
{
    u32 i; int found = 0, c;
    if (SRC || GHS) { g_top = 0; return; }
    if (AM) { am_look(1); return; }
    if (!catpos()) g_csel[0] = 0;
    c = catpos();
    for (i = 0; i < (u32)g_ncat; i++) g_cat[i].n = 0;
    for (g_ctotal = g_nvis = 0, i = 0; i < g_nrow; i++) {
        Row *r = &g_row[i];
        if ((g_tab == B_INST && !r->inst && !r->hand) || (g_tab == B_UPD && !r->upd)) continue;
        if (g_find[0] && !has_ci(r->name, g_find) && !has_ci(r->id, g_find) && !has_ci(r->desc, g_find) && !has_ci(r->cat, g_find)) continue;
        g_ctotal++; g_cat[r->ci].n++;
        if (c && r->ci != c - 1) continue;
        if (!strcmp(r->id, g_sel)) found = 1;
        g_vis[g_nvis++] = (u16)i;
    }
    if (!found) g_sel[0] = 0;
    g_top = 0;
}
static void categories(void)                              /* every category in use, in order, with "Other" last */
{
    u32 i; int k, m;
    for (g_ncat = 0, i = 0; i < g_nrow; i++) {
        char t[24]; scpy(t, sizeof t, g_row[i].cat[0] ? g_row[i].cat : "Other");
        for (k = 0; k < g_ncat && cicmp(g_cat[k].name, t); k++) ;
        if (k < g_ncat || g_ncat == MAXCAT) continue;
        for (k = 0; k < g_ncat && cicmp(g_cat[k].name, "Other") && (!cicmp(t, "Other") || cicmp(g_cat[k].name, t) < 0); k++) ;
        for (m = g_ncat++; m > k; m--) g_cat[m] = g_cat[m - 1];
        scpy(g_cat[k].name, 24, t);
    }
    for (i = 0; i < g_nrow; i++) {
        char t[24]; scpy(t, sizeof t, g_row[i].cat[0] ? g_row[i].cat : "Other");
        for (k = 0; k < g_ncat && cicmp(g_cat[k].name, t); k++) ;
        g_row[i].ci = (u8)(k < g_ncat ? k : g_ncat - 1);
    }
}
static int hand_cb(void *u, const Found *f)                /* what the user installed without us sits in the same list */
{
    char v[48]; int st = found_state(f, v, sizeof v); u32 i; Row *r = 0; (void)u;
    if (strcmp(f->repo, "aminet")) { for (i = 0; i < g_nrow && !r; i++) if (!strcmp(g_row[i].id, f->id) && !g_row[i].inst) r = &g_row[i]; if (!r) return 1;
        { char *o = r->id, *b; r->id = b = xalloc(strlen(o) + strlen(r->name) + 2 * strlen(f->have) + strlen(r->ver) + strlen(r->cat) + strlen(r->desc) + strlen(f->path) + 7);      /* a row is one piece of memory: write it again with what was found */
          b += strlen(o) + 1; memcpy(r->id, o, (u32)(b - r->id)); r->name = put(&b, r->name); r->ver = put(&b, st < 0 || (st == 2 && f->have[0]) ? f->have : r->ver); r->have = put(&b, f->have); r->desc = put(&b, r->desc); r->cat = put(&b, r->cat); r->into = put(&b, f->path); xfree(o); } }
    else { char id[72]; am_id(f->id, id, 64); r = newrow(id, f->name, v[0] ? v : f->have, f->have, "Aminet", f->desc, f->path); r->size = f->kb << 10; }
    r->hand = st == 1 || (st == 2 && !f->have[0]) ? 2 : st == 2 ? 4 : st < 0 ? 3 : 1; r->upd = st == 1;
    return 1;
}
static void load(void)
{
    u32 i, gap, a, b, n;
    pics_load(); th_drop(); rows_free(); g_nhave = 0; g_have = 0; g_hidden = g_ninst = g_nupd = 0; g_havecat = 0;
    { char q[PATHN]; g_undo = fs_kind(home(q, "past/last")) == 1; }
    rc_each(have_cb, 0);
    for (g_r = 0; g_r < g_nrepo; g_r++) { cat_serial(g_r, &n); if (n) g_havecat = 1; cat_each(g_r, row_cb, 0); }
    for (i = 0; i < g_nhave; i++) if (!g_have[i].seen) { Have *h = &g_have[i]; Row *r = newrow(h->id, h->name[0] ? h->name : h->id, h->ver, h->ver, h->am ? "Aminet" : "", h->am ? h->desc : T("This package is no longer in your sources."), h->into); r->inst = 1; r->autoinst = h->autoinst; r->upd = h->upd; r->am = h->am; r->held = h->held; r->prev = h->prev; if (r->held && r->upd) { r->upd = 0; r->held = 2; } }
    found_each(hand_cb, 0);
    for (g_nupall = 0, i = 0; i < g_nrow; i++) { Row *r = &g_row[i]; g_ninst += r->inst || r->hand; g_nupd += r->upd; g_nupall += r->upd && !r->hand; }
    for (gap = g_nrow / 2; gap; gap /= 2) for (a = gap; a < g_nrow; a++) { Row v = g_row[a]; for (b = a; b >= gap && cicmp(g_row[b - gap].name, v.name) > 0; b -= gap) g_row[b] = g_row[b - gap]; g_row[b] = v; }
    xfree(g_have); g_have = 0; g_vis = xalloc((g_nrow + 1) * 2);
    categories(); g_amok = am_open(); if (AM) { am_ram(); if (g_amok && g_amsel) { u32 o = am_find(g_ampath); if (!(g_amsel = o)) g_ampath[0] = 0; else am_row(o, 1); } } am_release(); filter();
    if (AM && g_amok) while (g_looking) am_step1();
}

/* ---- what commands print ---- */
static void log_free(void) { u32 i; for (i = 0; i < g_nlog; i++) xfree(g_log[i]); xfree(g_log); g_log = 0; g_nlog = g_ll = g_top = 0; }
static void log_add(const char *s, u32 n)
{
    char *t = xalloc(n + 1); u32 old = g_top;
    memcpy(t, s, n); xkeep(t);                              /* what was said is still there when a command breaks off */
    if (!(g_nlog & 63)) xkeep(g_log = xrealloc(g_log, (g_nlog + 64) * sizeof *g_log));
    g_log[g_nlog++] = t;
    if (g_drag >= 0) return;
    g_top = maxtop();
    if (g_top != old) shift(0, (i32)g_top - (i32)old); else { line(g_nlog - 1 - g_top); scroller(0); }
}
void ui_text(const char *s)
{
    for (; *s; s++) {
        if (*s == '\r') continue;
        if (*s != '\n' && g_ll < sizeof g_line - 1) { g_line[g_ll++] = *s; continue; }
        g_line[g_ll] = 0;
        if (g_ll || g_nlog) {                              /* no blank first line; long ones are folded at a space */
            char *p = g_line; u32 l = g_ll;
            do { u32 k = fits(p, l, LW - 8), e = k; if (k < l) { while (e && p[e] != ' ') e--; if (e > 4) k = e; } if (!k && l) k = 1; log_add(p, k); p += k; l -= k; while (l && *p == ' ') p++, l--; } while (l);
        }
        g_ll = 0;
    }
}
void ui_progress(const char *what, u32 pc)
{
    int w = X1 - X0, h = fh + 4, y = DY + fh + 4, f; char t[60];
    if (!what) { box(P_BACK, X0, DY, w, DH); return; }
    if (pc > 100) pc = 100;
    fmt(t, sizeof t, T(*what == 1 ? "%s, %u%%" : "Fetching %s, %u%%"), *what == 1 ? what + 1 : what, pc); cell(t, X0, DY, w, P_TEXT, P_BACK);
    bevel(X0, y, w, h, 1); f = (int)((u32)(w - 4) * pc / 100); if (g_rich && f > 0) copper(X0 + 2, y + 1, f, h - 2); else box(P_FILL, X0 + 2, y + 1, f, h - 2); box(P_BACK, X0 + 2 + f, y + 1, w - 4 - f, h - 2);
}

/* ---- menus, built by hand like in the old days ---- */
typedef struct { long next; short x, y, w, h; u16 fl; long ex, fill, sel; char key, pad; long sub; u16 nsel; } __attribute__((packed)) MItem;
typedef struct { u8 fp, bp, dm, pad; short l, t; long font, text, next; } IText;
typedef struct { long next; short x, y, w, h; u16 fl; long name, item; short r[4]; } Menu;
enum { M_ABOUT = 1, M_QUIT, M_REFRESH, M_UPALL, M_VERIFY, M_SOURCES, M_DARK, M_PASTE, M_PROG, M_DOWN, M_OPEN, M_HOLD, M_BACK, M_REPAIR, M_UNDO, M_SETUP, M_FIND, M_PICS, M_SAVE, M_REST, M_NOTIFY, M_GH, M_NEEDS, M_TIDY, M_REPORT, M_SUGGEST };
#define NMI 26
static u8 g_mi[NMI][36] __attribute__((aligned(4))); static IText g_mt[NMI]; static Menu g_mn[4];
#define NLG 24
static u8 g_li[NLG][36] __attribute__((aligned(4))); static IText g_lgt[NLG]; static char g_ln[NLG][2][21]; static int g_nlg;      /* the languages there are, and "as the Amiga is set" first */
static const struct { u8 menu, id; char key; const char *t; } MI[NMI] = {
    {0, M_ABOUT, '?', "About " APP}, {0, M_DARK, 'D', "Dark mode"}, {0, M_PICS, 'G', "Show pictures"}, {0, M_NOTIFY, 'T', "Tell me about updates"}, {0, M_SAVE, 'W', "Save my setup..."}, {0, M_REST, 'E', "Restore a setup..."}, {0, M_REPORT, 'M', "Report a problem..."}, {0, M_SETUP, 'I', "Set up " APP "..."}, {0, M_QUIT, 'Q', "Quit"}, {1, M_PASTE, 'V', "Paste"},
    {2, M_OPEN, 'O', "Open"}, {2, M_HOLD, 'H', "Hold or release"}, {2, M_BACK, 'B', "Go back a version"}, {2, M_REPAIR, 'F', "Repair"}, {2, M_NEEDS, 'Y', "What it needs"}, {2, M_UNDO, 'Z', "Undo last change"}, {2, M_TIDY, 'X', "Remove leftovers..."},
    {2, M_REFRESH, 'R', "Refresh list"}, {2, M_UPALL, 'U', "Upgrade all"}, {2, M_FIND, 'N', "Find my programs"}, {2, M_VERIFY, 'K', "Check installed files"}, {2, M_SOURCES, 'S', "Package sources"}, {2, M_GH, 'J', "Search GitHub"}, {2, M_SUGGEST, 'A', "Suggest this package..."},
    {2, M_PROG, 'P', "Drawer for programs..."}, {2, M_DOWN, 'L', "Drawer for downloads..."}};
static int lg_cb(void *u, const char *n, const char *own) { (void)u; if (g_nlg < NLG) { scpy(g_ln[g_nlg][0], 21, n); scpy(g_ln[g_nlg++][1], 21, own); } return 1; }
static void lang_menu(int x)
{
    int i, w = 0; char p[PATHN], *t = fs_load(home(p, "language"), 0, 40), *e; Menu *q = &g_mn[3]; if (t && (e = strchr(t, '\n'))) *e = 0;
    g_nlg = 1; scpy(g_ln[0][0], 21, "auto"); lang_each(lg_cb, 0); memset(q, 0, sizeof *q); if (g_nlg < 3) { xfree(t); return; }
    for (i = 0; i < g_nlg; i++) { int l = twz(i ? g_ln[i][1] : T("As the Amiga is set")) + 40; if (l > w) w = l; }
    q->x = (short)x; q->w = (short)(twz(T("Language")) + 16); q->h = (short)fh; q->fl = 1; q->name = (long)T("Language"); q->item = (long)g_li[0]; g_mn[2].next = (long)q;
    for (i = 0; i < g_nlg; i++) {
        MItem *it = (MItem *)g_li[i]; IText *x1 = &g_lgt[i]; memset(it, 0, sizeof *it); memset(x1, 0, sizeof *x1);
        x1->fp = (u8)g_pen[9]; x1->bp = (u8)g_pen[10]; x1->l = 26; x1->t = 1; x1->text = (long)(i ? g_ln[i][1] : T("As the Amiga is set"));
        it->y = (short)(i * (fh + 2)); it->w = (short)w; it->h = (short)(fh + 2); it->fl = (u16)(0x2 | 0x10 | 0x40 | 1 | ((t ? !cicmp(t, g_ln[i][0]) : !i) ? 0x100 : 0)); it->fill = (long)x1; if (i + 1 < g_nlg) it->next = (long)g_li[i + 1];
    }
    xfree(t);
}
static void menus(void)
{
    static const char *const MT[3] = {APP, "Edit", "Packages"}; int i, m, x = 4, n[3] = {0, 0, 0}, w[3] = {0, 0, 0};
    for (i = 0; i < NMI; i++) { int l = twz(tr(MI[i].t)) + (MI[i].menu ? 60 : 84); if (l > w[MI[i].menu]) w[MI[i].menu] = l; }
    for (m = 0; m < 3; m++) { Menu *q = &g_mn[m]; memset(q, 0, sizeof *q); q->x = (short)x; q->w = (short)(twz(tr(MT[m])) + 16); q->h = (short)fh; q->fl = 1; q->name = (long)tr(MT[m]); x += q->w; }
    g_mn[0].next = (long)&g_mn[1]; g_mn[1].next = (long)&g_mn[2]; lang_menu(x);
    for (i = 0; i < NMI; i++) {
        MItem *it = (MItem *)g_mi[i]; IText *t = &g_mt[i]; m = MI[i].menu;
        memset(it, 0, sizeof *it); memset(t, 0, sizeof *t);
        t->fp = (u8)g_pen[9]; t->bp = (u8)g_pen[10]; t->l = MI[i].menu ? 4 : 26; t->t = 1; t->text = (long)tr(MI[i].t);
        it->y = (short)(n[m]++ * (fh + 2)); it->w = (short)w[m]; it->h = (short)(fh + 2); it->fl = 0x2 | 0x10 | 0x40 | 0x4; it->fill = (long)t; it->key = MI[i].key;
        if (MI[i].id == M_DARK) it->fl = (u16)(g_rich ? it->fl | 1 | (g_dark ? 0x100 : 0) : it->fl & ~0x10);      /* a tick when it is on; greyed out where there are too few colours */
        if (MI[i].id == M_PICS) it->fl = (u16)(it->fl | 1 | (g_pics ? 0x100 : 0));
        if (MI[i].id == M_NOTIFY) it->fl = (u16)(it->fl | 1 | (notify_on() ? 0x100 : 0));
        if (i + 1 < NMI && MI[i + 1].menu == m) it->next = (long)g_mi[i + 1];
        if (n[m] == 1) g_mn[m].item = (long)it;
    }
    SetMenuStrip(g_w, &g_mn[0]);
}

/* ---- events ---- */
static void act(int id); static void load(void); static void pic_open(int i);
static Btn *under(int x, int y) { int i; for (i = 0; i < g_nbtn; i++) { Btn *b = &g_btn[i]; if (x >= b->x && y >= b->y && x < b->x + b->w && y < b->y + b->h) return b; } return 0; }
static Btn *byid(int id) { int i; for (i = 0; i < g_nbtn; i++) if (g_btn[i].id == id) return &g_btn[i]; return 0; }
static void scroll_to(i32 t) { u32 m = maxtop(); if (t < 0) t = 0; if ((u32)t > m) t = (i32)m; if ((u32)t != g_top) { i32 by = t - (i32)g_top; g_top = (u32)t; shift(0, by); } }
static i32 selpos(void) { u32 i; if (SRC) return g_ssel[0] ? repo_index(g_ssel) : -1; if (GHS) return gh_sel(); if (AM) return am_selpos(); for (i = 0; i < g_nvis; i++) if (!strcmp(g_row[g_vis[i]].id, g_sel)) return (i32)i; return -1; }
static void select(i32 k)
{
    u32 i, was = 0xffffffffu;
    if (!nrows()) return;
    if (k < 0) k = 0;
    if ((u32)k >= nrows()) k = (i32)nrows() - 1;
    if (SRC) { i32 o = selpos(); if (o >= 0) was = (u32)o; scpy(g_ssel, 32, g_repo[k].id); }
    else if (GHS) { i32 o = selpos(); if (o >= 0) was = (u32)o; scpy(g_ghsel, 100, g_gh[k].full); }
    else if (AM) { i32 o = selpos(); if (o >= 0) was = (u32)o; g_amsel = g_view[k]; am_row(g_amsel, 1); scpy(g_ampath, 64, g_amcur.id); }
    else { for (i = 0; i < g_nvis; i++) if (!strcmp(g_row[g_vis[i]].id, g_sel)) was = i;
    scpy(g_sel, 64, g_row[g_vis[k]].id); }
    if ((u32)k < g_top) scroll_to(k); else if ((u32)k >= g_top + g_page) scroll_to(k - (i32)g_page + 1);
    if (was >= g_top && was < g_top + g_page) line(was - g_top);
    if ((u32)k >= g_top && (u32)k < g_top + g_page) line((u32)k - g_top);
    details(); buttons(); if (AM) am_release();
}
static void refilter(void) { filter(); find(); cats(); lines(); details(); buttons(); }
static void cat_scroll(int t) { int m = ncl() - g_cpage; if (t > m) t = m; if (t < 0) t = 0; if (t != g_ctop) { int by = t - g_ctop; g_ctop = t; shift(1, by); } }
static void cat_pick(int k)
{
    if (!CW || g_state != S_LIST) return;
    if (k < 0) k = 0;
    if (k >= ncl()) k = ncl() - 1;
    if (AM) {
        if (k == am_pos()) return;
        { char to[16]; int row = k - g_ctop; scpy(to, 16, g_al[k].key); scpy(g_akey, 16, to); g_amsel = 0; am_look(0); k = am_pos();
          g_ctop = k - row; if (g_ctop + g_cpage > g_nal) g_ctop = g_nal - g_cpage; if (g_ctop < 0) g_ctop = 0; if (k < g_ctop) g_ctop = k; if (k >= g_ctop + g_cpage) g_ctop = k - g_cpage + 1; }
        cats(); lines(); details(); buttons(); return;
    }
    if (k == catpos()) return;
    scpy(g_csel, sizeof g_csel, k ? g_cat[k - 1].name : "");
    if (k < g_ctop) g_ctop = k; else if (k >= g_ctop + g_cpage) g_ctop = k - g_cpage + 1;
    refilter();
}
static void arrow_go(void) { int by = g_arrow & 1 ? -1 : 1; if (g_arrow > 2) cat_scroll(g_ctop + by); else scroll_to((i32)g_top + by); }
static void mouse(int code, int x, int y)
{
    static u32 last_s; static char last_id[64]; Btn *b;
    if (code == 0x68) {
        if ((b = under(x, y))) { g_down = b->id; g_downin = 1; btn_draw(b, 1); return; }
        if (g_state == S_LIST && g_thon && x >= X1 - TW && y >= DY && y < DY + DH) { act(B_PICS); return; }
        if (g_state == S_PIC) return;
        if (g_state == S_FORM) { int i; for (i = 0; i < 3; i++) if (y >= g_fy[i] && y < g_fy[i] + 3 * fh + 10 && i != g_fcur) { focus(i); break; } return; }
        { Bar q; int c;
          for (c = 0; c < 2; c++) if ((!c || CSW) && bar(&q, c) && x >= q.x && x < q.x + q.w && y >= LY && y < LY + LH) {
            int by = y < q.ky ? -(int)q.page : y >= q.ky + q.kh ? (int)q.page : 0;
            if (q.ar && y >= LY + LH - q.ar) { g_arrow = 1 + c * 2 + (y >= LY + LH - 17); arrow(&q, (g_arrow - 1) & 1, 1); arrow_go(); return; }
            if (!by) { g_drag = y - q.ky; g_dragcat = c; } else if (c) cat_scroll(g_ctop + by); else scroll_to((i32)g_top + by);
            return;
          } }
        if (CW && x >= CX && x < CX + CW - CSW && y >= LY + 2 + HH && y < LY + 2 + HH + g_cpage * g_crowh) { int k = g_ctop + (y - LY - 2 - HH) / g_crowh; if (k < ncl()) cat_pick(k); return; }
        if (g_state == S_LIST && x >= LX && x < LX + LW && y >= LY + 2 + HH && y < LY + 2 + HH + (int)g_page * g_rowh) {
            u32 k = g_top + (u32)((y - LY - 2 - HH) / g_rowh); i32 t[3]; u32 now; Row *r;
            if (k >= nrows()) return;
            select((i32)k); DateStamp(t); now = (u32)t[1] * 3000u + (u32)t[2]; r = cur();
            if (r && !strcmp(last_id, r->id) && now - last_s < 30 && (byid(B_MAIN) || byid(B_OPEN))) { last_id[0] = 0; act(byid(B_MAIN) ? B_MAIN : B_OPEN); return; }   /* double-click */
            last_s = now; scpy(last_id, 64, r ? r->id : "");
        }
    } else if (code == 0xE8) {
        g_drag = -1;
        if (g_arrow) { Bar q; bar(&q, g_arrow > 2); arrow(&q, (g_arrow - 1) & 1, 0); g_arrow = 0; return; }
        if (g_down) { int id = g_down; b = byid(id); g_down = 0; if (b) { btn_draw(b, 0); if (under(x, y) == b) act(id); } }
    }
}
static void moved(int x, int y)
{
    if (g_drag >= 0) {
        Bar q; int d; i32 t;
        if (!bar(&q, g_dragcat) || q.h <= q.kh) return;
        d = y - g_drag - q.y; if (d < 0) d = 0;
        t = (i32)(((u32)d * q.max + (u32)(q.h - q.kh) / 2) / (u32)(q.h - q.kh));
        if (g_dragcat) cat_scroll(t); else scroll_to(t);
    }
    else if (g_down) { Btn *b = byid(g_down); int in = b && under(x, y) == b; if (b && in != g_downin) { g_downin = in; btn_draw(b, in); } }
}
static void key(int c)
{
    u32 n = strlen(g_find);
    if (g_state == S_ASK) { if (c == 27) act(B_CANCEL); return; }     /* agreeing always takes a click */
    if (g_state == S_BUSY) { if (c == 27 || c == 3) act(B_STOP); return; }
    if (g_state == S_DONE) { if (c == 27 || c == 13) act(B_DONE); return; }
    if (g_state == S_PIC) { if (c == 27 || c == 13) act(B_CLOSE); else if (c == 32 && g_ps.n > 1) act(B_NEXT); return; }
    if (g_state == S_FORM) {
        char *f = g_fld[g_fcur]; n = strlen(f);
        if (c == 27) act(B_BACK); else if (c == 9) focus(g_fcur + 1); else if (c == 13) { if (g_fcur < 2) focus(g_fcur + 1); else act(B_SAVE); }
        else { if (c == 8) { if (n) f[n - 1] = 0; } else if (c == 24) f[0] = 0; else if (typed(c) && n < 254) { f[n] = (char)c; f[n + 1] = 0; } else return; field(g_fcur); }
        return;
    }
    if (SRC) return;
    if (c == 27) { if (!n) return; g_find[0] = 0; }
    else if (c == 8) { if (!n) return; g_find[n - 1] = 0; }
    else if (c == 13) { if (GHS) act(g_ghtyped || !g_ngh ? B_SEARCH : B_MAIN); else if (byid(B_MAIN)) act(B_MAIN); return; }
    else if ((c >= 32 && c < 127) || c >= 160) { if (n + 1 >= sizeof g_find || (c == 32 && !n)) return; g_find[n] = (char)c; g_find[n + 1] = 0; }
    else return;
    if (GHS) { g_ghtyped = 1; find(); return; }            /* only Return asks GitHub */
    refilter();
}
static void wheel(int by) { if (g_state == S_PIC || g_state == S_FORM) return; if (CW && W16(14) < CX + CW) cat_scroll(g_ctop + by); else scroll_to((i32)g_top + by); }
static void raw(int c, int q)
{
    i32 p = g_state == S_LIST ? selpos() : (i32)g_top; int d = q & 3 ? (int)g_page - 1 : 1;
    if (g_state == S_PIC) { if ((c == 0x4E || c == 0x4F) && g_ps.n > 1) pic_open(g_pi + (c == 0x4E ? 1 : g_ps.n - 1)); return; }
    if (g_state == S_FORM) { if (c == 0x4C || c == 0x4D) focus(g_fcur + (c == 0x4C ? -1 : 1)); return; }
    if (c == 0x4E || c == 0x4F) { cat_pick(catpos() + (c == 0x4E ? 1 : -1)); return; }       /* right, left */
    if (c != 0x4C && c != 0x4D) return;
    if (c == 0x4C) d = -d;
    if (g_state == S_LIST) select(p < 0 ? 0 : p + d); else scroll_to(p + d);
}
static void paste(void); static void dark(int on); static int g_unit; static char g_pick[PATHN];
#ifdef FAULTS
#include "demo.h"
#else
#define demo_step() 0
#endif
static void tick(int id, int on) { int i; ClearMenuStrip(g_w); for (i = 0; i < NMI; i++) if (MI[i].id == id) { MItem *it = (MItem *)g_mi[i]; it->fl = (u16)(on ? it->fl | 0x100 : it->fl & ~0x100); } SetMenuStrip(g_w, &g_mn[0]); }
/* ---- the light switch ---- */
static void dark(int on)
{
    char p[PATHN];
    if (!g_rich) return;
    g_dark = (u8)on; home(p, "dark"); if (on) fs_save(p, "on\n", 3); else if (fs_kind(p)) fs_delete(p);       /* remembered for next time */
    tick(M_DARK, on);
    shades_back(); shades(); draw();
}
/* ---- pasting ---- */
static int g_unit;
static u32 clip(char *o, u32 max)                         /* the text on the clipboard: every CHRS in a FORM FTXT */
{
    long port = CreateMsgPort(), rq = 0; u8 *b = 0; u32 n = 0, at, l = 0;
    if (port && (rq = CreateIORequest(port, 52)) && !(char)OpenDevice("clipboard.device", g_unit, rq, 0)) {
        b = xalloc(16384); *(u32 *)(rq + 44) = 0; *(u32 *)(rq + 48) = 0;
        for (;;) {                                        /* it has to be read to the end, or nobody else can use it */
            char tail[256]; u32 room = 16384 - n; *(u16 *)(rq + 28) = 2; *(u32 *)(rq + 36) = room ? room : sizeof tail; *(char **)(rq + 40) = room ? (char *)b + n : tail;
            if ((char)DoIO(rq) || !*(u32 *)(rq + 32)) break;
            if (room) n += *(u32 *)(rq + 32);
        }
        CloseDevice(rq);
    }
    if (rq) DeleteIORequest(rq);
    if (port) DeleteMsgPort(port);
    if (b && n >= 12 && !memcmp(b, "FORM", 4) && !memcmp(b + 8, "FTXT", 4)) for (at = 12; at + 8 <= n;) {
        u32 z = *(u32 *)(b + at + 4), k; int txt = !memcmp(b + at, "CHRS", 4); at += 8; if (z > n - at) z = n - at;
        for (k = 0; txt && k < z && l < max - 1; k++) o[l++] = (char)b[at + k];
        at += z + (z & 1);
    }
    xfree(b); o[l] = 0;
    return l;
}
static void key(int c);
static void paste(void)                                   /* the first line, as if it had been typed */
{
    char t[300]; u32 i = 0, k = 0, n;
    if (g_state != S_FORM && (g_state != S_LIST || SRC)) return;
    clip(t, sizeof t); while (t[i] && (u8)t[i] <= 32) i++;
    while (t[i] && (u8)t[i] >= 32) t[k++] = t[i++];
    while (k && t[k - 1] == ' ') k--;
    t[k] = 0;
    if (g_state == S_FORM) { char *f = g_fld[g_fcur]; n = strlen(f); for (i = 0; t[i] && n < 254; i++) if (typed((u8)t[i])) f[n++] = t[i]; f[n] = 0; field(g_fcur); }
    else if (k) { n = strlen(g_find); for (i = 0; t[i] && n + 1 < sizeof g_find; i++) g_find[n++] = t[i]; g_find[n] = 0; if (GHS) { g_ghtyped = 1; find(); } else refilter(); }
}
static void tick_lang(void) { ClearMenuStrip(g_w); menus(); }      /* Intuition has moved the tick already: put it where it belongs */
static void speak(const char *n)
{
    char p[PATHN], b[24]; home(p, "language"); fmt(b, sizeof b, "%s\n", n); if (cicmp(n, "auto")) fs_save(p, b, strlen(b)); else if (fs_kind(p)) fs_delete(p);
    ClearMenuStrip(g_w); lang_again(); menus(); load(); if (AM && g_amok) am_drawers(); draw();
}
static void menu(int code)
{
    while (code != 0xffff) {
        long it = ItemAddress(&g_mn[0], code); int m = code & 31, i = (code >> 5) & 63, id = 0, k;
        if (m == 3) { if (i < g_nlg && g_state == S_LIST) speak(g_ln[i][0]); else tick_lang(); return; }
        for (k = 0; k < NMI; k++) if (MI[k].menu == m && !i--) id = MI[k].id;
        code = it ? *(u16 *)(it + 32) : 0xffff;
        if (id == M_QUIT) { g_closing = 1; if (g_state == S_BUSY) g_stopped = 1; }
        else if (id == M_DARK) dark(!g_dark);
        else if (id == M_PASTE) paste();
        else if (g_state == S_LIST) act(100 + id);
    }
}
static void pump(int wait)                                /* deal with whatever the user did */
{
    static int held; int mx = 0, my = 0, mv = 0, turned = 0; long m, port = *(long *)(g_w + 86);
    if (wait && g_state == S_LIST && AM && g_looking && !g_closing) {      /* more to look through: a slice, then the user again */
        u32 had = g_nav, sel = g_amsel, was[64], n = g_page < 64 ? g_page : 64, k; static int turn;
        for (k = 0; k < n; k++) was[k] = g_top + k < g_nav ? g_view[g_top + k] : 0;
        am_step1();
        for (k = 0; k < n && was[k] == (g_top + k < g_nav ? g_view[g_top + k] : 0); k++) ;
        if (k < n || g_page > n || !g_nav || !g_looking) lines(); else if (g_nav != had) scroller(0);      /* mostly more of it, further down */
        if (!g_looking || !(++turn & 7)) { cats(); if (!g_amsel) { details(); if (sel) buttons(); } }
        if (!g_looking) am_release();
    }
    else if (wait && !g_closing && !demo_step()) { long s = Wait((1L << *(u8 *)(port + 15)) | 0x1000); if (s & 0x1000) g_closing = 1; }
    while (g_w && (m = GetMsg(port))) {
        u32 cl = *(u32 *)(m + 20); int code = *(u16 *)(m + 24), q = *(u16 *)(m + 26), x = *(short *)(m + 32), y = *(short *)(m + 34);
        ReplyMsg(m);
        if (cl == 0x10) { mx = x; my = y; mv = 1; continue; }      /* only the newest place matters, */
        if (cl == 0x400 && (code == 0x7A || code == 0x7B)) { turned += code == 0x7A ? -3 : 3; continue; }      /* and turns of the wheel add up to one move */
        if (mv) { mv = 0; moved(mx, my); }
        if (turned) { wheel(turned); turned = 0; }
        if (cl == 0x200) { g_closing = 1; if (g_state == S_BUSY) g_stopped = 1; }
        else if (cl == 2) { draw(); if (AM) am_release(); }
        else if (cl == 8) mouse(code, x, y);
        else if (cl == 0x200000) key(code);
        else if (cl == 0x400) raw(code, q);
        else if (cl == 0x100) menu(code);
        else if (cl == 0x400000 && g_arrow) { if (++held > 3) arrow_go(); }      /* ten times a second while it is held */
        if (!g_arrow && cl == 8) held = 0;
    }
    if (mv && g_w) moved(mx, my);
    if (turned && g_w) wheel(turned);
}
int ui_stop(void) { static int n;
#ifdef FAULTS
    if (g_demostop && !--g_demostop) g_stopped = 1;
#endif
    if (!g_stopped && !(++n & 3)) pump(0);
    return g_stopped; }
u32 ui_sig(void) { return g_ui && g_w ? 1u << *(u8 *)(*(long *)(g_w + 86) + 15) : 0; }
void ui_pump(void) { if (g_ui) pump(0); }
void ui_hold(int on) { g_held = on; if (g_ui) draw(); }
static void pointer(int busy)                             /* WA_BusyPointer, or the usual one */
{
    long t[3]; t[0] = busy ? 0x80000098 : 0; t[1] = 1; t[2] = 0;
    if (*(u16 *)(IntuitionBase + 20) >= 39) SetWindowPointerA(g_w, t);
}
int ui_ask(void)
{
    pointer(0);
    g_answer = 0; state(S_ASK); g_top = maxtop(); lines();
    while (!g_answer && !g_closing) pump(1);
    pointer(1); if (g_answer != B_WHERE) state(S_BUSY);
    if (g_nogo && g_answer == B_CANCEL) { g_answer = 0; return 0; }
    return g_answer == B_GO ? 1 : g_answer == B_WHERE ? 2 : 0;
}
void ui_clear(void) { log_free(); lines(); }
static char g_pick[PATHN];                                /* tests: what the requester would have said */
int ui_file(const char *title, const char *name, int save, char *o)      /* the same for a file. 1 = chosen */
{
    long t[20], rq; int n = 0, ok = 0; char d[PATHN];
    if (g_pick[0]) { scpy(o, PATHN, g_pick); g_pick[0] = 0; return 1; }
    if ((AslBase = OpenLibrary("asl.library", 37))) {
#define TG(i, v) (t[n++] = (long)(0x80080000u + (i)), t[n++] = (long)(v))
        TG(1, title); TG(2, g_w); TG(8, name); TG(9, "SYS:"); TG(18, save ? T("Save") : T("Restore")); if (save) TG(20, 0x20); TG(43, 1); t[n++] = 0; t[n] = 0;      /* 20: FILF_SAVE */
#undef TG
        if ((rq = AllocAslRequest(0, t))) {
            if (AslRequest(rq, 0)) { const char *f = *(const char **)(rq + 4), *a = *(const char **)(rq + 8); u32 l = a ? strlen(a) : 0; ok = f && *f && fmt(d, PATHN, "%s%s%s", l ? a : "", l && a[l - 1] != ':' && a[l - 1] != '/' ? "/" : "", f) > 0 && scpy(o, PATHN, d); }
            FreeAslRequest(rq);
        }
        CloseLibrary(AslBase); AslBase = 0;
    }
    return ok;
}
int ui_drawer(const char *title, const char *now, char *o)      /* the system's own requester, showing drawers only. 0 = cancelled, -1 = unusable, and said so */
{
    long t[16], rq; int n = 0, ok = 0; char d[PATHN];
    if (g_pick[0]) { scpy(d, PATHN, g_pick); g_pick[0] = 0; ok = 1; }
    else if ((AslBase = OpenLibrary("asl.library", 37))) {
#define TG(i, v) (t[n++] = (long)(0x80080000u + (i)), t[n++] = (long)(v))
        TG(1, title); TG(2, g_w); TG(9, now ? now : g_programs); TG(18, T("Use this drawer")); TG(22, 1); TG(43, 1); t[n++] = 0; t[n] = 0;      /* title, window, drawer, button, drawers only, our window sleeps */
#undef TG
        if ((rq = AllocAslRequest(0, t))) { if (AslRequest(rq, 0)) { const char *a = *(const char **)(rq + 8); ok = a && *a && scpy(d, PATHN, a); } FreeAslRequest(rq); }
        CloseLibrary(AslBase); AslBase = 0;
    }
    if (!ok) return 0;
    if (!strchr(d, ':') || !fs_assign_ok(d) || !fs_canon(d, o, PATHN) || fs_kind(o) == 1) { out("%s cannot be used. Pick a drawer on one of your disks.\n", d); return -1; }
    return 1;
}
static int runv(const char *title, int n, char **av, int extra)      /* extra: 1 = just showing something, 2 = and from the top */
{
    int rc;
    g_looking = 0; log_free(); g_title = title; g_stopped = 0; state(S_BUSY);
    pointer(1);
    rc = guarded(command, n, av);
    pointer(0);
    if (g_ll) ui_text("\n");
    g_stopped = 0; load(); if (extra == 2) g_top = 0;
    g_title = extra ? title : T(rc ? "Finished, but not everything was done" : "Finished");
    if (!g_closing) { if (g_answer == B_CANCEL) { log_free(); state(S_LIST); g_answer = 0; rc = -1; } else state(S_DONE); }
    g_answer = 0;
    return rc;
}
static void run(const char *title, const char *a, const char *b, int extra)
{
    char c0[16], id[100], *av[3];
    scpy(c0, 16, a); id[0] = 0;
    if (b) { Row *r = cur(); if (!AM && !SRC && !GHS && r && !r->inst && !r->hand && r->repo) fmt(id, sizeof id, "%s:%s", g_repo[r->repo].id, b); else scpy(id, sizeof id, b); }
    av[0] = c0; av[1] = id; av[2] = 0;
    runv(title, b ? 2 : 1, av, extra);
}
static int repo_cmd(const char *title, const char *verb, char *a, char *b, char *c)
{
    char w0[8], w1[12], *av[6]; int n = 2;
    scpy(w0, 8, "repo"); scpy(w1, 12, verb); av[0] = w0; av[1] = w1; if (a) av[n++] = a; if (b) av[n++] = b; if (c && *c) av[n++] = c; av[n] = 0;
    return runv(title, n, av, 0);
}
static int one(const char *a, const char *b) { char w0[12], w1[70], *av[3]; scpy(w0, 12, a); scpy(w1, 70, b); av[0] = w0; av[1] = w1; av[2] = 0; return guarded(command, 2, av); }
static int pic_cmd(int ac, char **av) { (void)ac; (void)av; return (g_full = pic_full(&g_ps, g_pi)) ? 0 : 10; }
static void pic_open(int i)                               /* fetches it if need be, then shows it */
{
    static char t[160]; int rc; Row *r = cur(); if (!g_ps.n || !r) return;
    g_pi = i % g_ps.n; full_drop(); log_free(); g_title = T("Fetching the picture"); g_stopped = 0; state(S_BUSY); rc = guarded(pic_cmd, 0, 0);
    if (g_ll) ui_text("\n");
    if (g_closing) return;
    if (rc) { g_title = T("No picture"); if (g_answer == B_CANCEL || g_stopped) { log_free(); state(S_LIST); } else state(S_DONE); g_answer = 0; return; }
    g_lf = lut(g_full); if (g_ps.n > 1) fmt(t, sizeof t, T("%s (%d of %d)%s%s"), r->name, g_pi + 1, g_ps.n, g_ps.p[g_pi].cap[0] ? ": " : "", g_ps.p[g_pi].cap); else fmt(t, sizeof t, "%s%s%s", r->name, g_ps.p[g_pi].cap[0] ? ": " : "", g_ps.p[g_pi].cap);
    g_title = t; log_free(); state(S_PIC);
}
static void act(int id)
{
    Row *r = cur(); char s[80], t[120], ap[80];
    if (g_state == S_PIC) { if (id == B_NEXT) pic_open(g_pi + 1); else if (id == B_CLOSE) { full_drop(); state(S_LIST); { i32 p = selpos(); if (p >= (i32)g_page) scroll_to(p - (i32)g_page / 2); } } return; }
    if (g_state == S_ASK) { if (id == B_GO || id == B_CANCEL || (id == B_WHERE && g_movable)) g_answer = id; return; }
    if (g_state == S_BUSY) { if (id == B_STOP && !g_held) { g_stopped = 1; buttons(); } return; }
    if (g_state == S_DONE) { if (id == B_DONE) { log_free(); if (g_formback) { g_formback = 0; g_title = T(g_fk ? "Report a problem" : "Add a package source"); state(S_FORM); return; } state(S_LIST); { i32 p = selpos(); if (p >= (i32)g_page) scroll_to(p - (i32)g_page / 2); } } return; }
    if (g_state == S_FORM) {
        if (id == B_PASTE) paste();
        else if (id == B_BACK) state(S_LIST);
        else if (id == B_SAVE && g_fk) {
            char say[600], w0[12], w2[8], *av[5]; int k = 2; if (!g_fld[0][0]) { focus(0); return; }
            if (g_fld[2][0] && !strchr(g_fld[2], '@')) { focus(2); return; }
            if (g_fld[1][0]) fmt(say, sizeof say, "%s / Just before: %s", g_fld[0], g_fld[1]); else scpy(say, sizeof say, g_fld[0]);
            scpy(w0, 12, "report"); av[0] = w0; av[1] = say; if (g_fld[2][0]) { scpy(w2, 8, "FROM"); av[2] = w2; av[3] = g_fld[2]; k = 4; } av[k] = 0;
            k = runv(T("Report a problem"), k, av, 0); if (k < 0) { g_title = T("Report a problem"); state(S_FORM); } else if (k) g_formback = 1; else memset(g_fld, 0, sizeof g_fld);      /* what was typed is kept until it has gone */
        }
        else if (id == B_SAVE) {
            int i, was = g_nrepo; char u[256];
            for (i = 0; i < 2; i++) if (has_ci(g_fld[i], "github.com/") && gh_url(g_fld[i], 0, u, sizeof u)) {      /* in either field: people paste where the cursor is */
                char w0[12], *av[3]; scpy(w0, 12, "github"); av[0] = w0; av[1] = u; av[2] = 0;
                if (runv(T("Add a GitHub project"), 2, av, 0) || g_nrepo == was) g_formback = 1; else scpy(g_ssel, 32, g_repo[g_nrepo - 1].id);
                return;
            }
            for (i = 0; i < 2; i++) if (!g_fld[i][0]) { focus(i); return; }        /* still something to fill in: go there */
            i = repo_cmd(T("Add a package source"), "add", g_fld[1], g_fld[0], g_fld[2]);
            if (i < 0) { g_title = T("Add a package source"); state(S_FORM); } else if (i) g_formback = 1; else scpy(g_ssel, 32, g_repo[g_nrepo - 1].id);      /* what was typed is kept until it works */
        }
        return;
    }
    if (r && AM) { fmt(ap, sizeof ap, "aminet:%s", r->id); if (r->inst) am_id(r->id, s, 64); else scpy(s, sizeof s, ap); }      /* what is installed goes by its own name */
    else if (r) scpy(s, 64, r->id);
    if (id == 100 + M_OPEN || id == 100 + M_HOLD || id == 100 + M_BACK || id == 100 + M_REPAIR || id == 100 + M_NEEDS) {
        if (r && r->hand && !SRC && !GHS && id == 100 + M_NEEDS) { char w[PATHN]; scpy(w, PATHN, r->into); fmt(t, sizeof t, T("What %s needs"), r->name); run(t, "needs", w, 0); return; }
        if (r && r->hand && !SRC && !GHS) { log_free(); g_title = T("Not looked after yet"); state(S_DONE); out("You installed %s yourself. Let " APP " look after it first, then this works too.\n", r->name); return; }
        if (SRC || GHS || !r || !r->inst) { log_free(); g_title = T("Nothing is selected"); state(S_DONE); out("Pick something you have installed, then try again.\n"); return; }
        if (id == 100 + M_OPEN) id = B_OPEN;
    }
    switch (id) {
    case B_OPEN: if (r && one("open", s)) { fmt(t, sizeof t, T("Open %s"), r->name); run(t, "open", s, 1); } else log_free(); break;
    case 100 + M_HOLD: fmt(t, sizeof t, T(r->held ? "Release %s" : "Hold %s"), r->name); run(t, r->held ? "release" : "hold", s, 1); break;
    case 100 + M_BACK: fmt(t, sizeof t, T("Go back a version of %s"), r->name); run(t, "back", s, 0); break;
    case 100 + M_NEEDS: fmt(t, sizeof t, T("What %s needs"), r->name); run(t, "needs", s, 0); break;
    case 100 + M_TIDY: run(T("Remove leftovers"), "tidy", 0, 0); break;
    case 100 + M_REPAIR: fmt(t, sizeof t, T("Repair %s"), r->name); run(t, "repair", s, 0); break;
    case 100 + M_SETUP: run(T("Set up " APP), "setup", 0, 0); break;
    case B_UNDO: case 100 + M_UNDO: run(T("Undo last change"), "undo", 0, 0); break;
    case B_ALL: case B_INST: case B_UPD: case B_AM: case B_SRC: if (g_tab != id) { int was = g_tab; if (GHS) g_find[0] = 0; g_looking = 0; g_tab = id; g_ctop = 0; if (AM) am_ram(); filter(); if (AM || was == B_AM || SRC || was == B_SRC || was == B_GH) draw(); else refilter(); if (g_amok) am_release(); } break;
    case B_GET: run(T("Fetching Aminet's list"), "aminet", "get", 0); break;
    case B_README: if (r) { fmt(t, sizeof t, T("Readme of %s"), r->name); run(t, "info", ap, 2); } break;
    case B_FIND: case 100 + M_FIND: if (AM || SRC || GHS || g_tab == B_UPD || g_tab == B_ALL) { if (GHS) g_find[0] = 0; g_tab = B_INST; } run(T("Find programs you installed yourself"), "find", 0, 1); break;
    case B_PICS: pic_open(0); break;
    case 100 + M_PICS: { char w0[12], w1[4], *av[3]; scpy(w0, 12, "pictures"); scpy(w1, 4, g_pics ? "OFF" : "ON"); av[0] = w0; av[1] = w1; av[2] = 0; th_drop(); runv(T("Pictures"), 2, av, 1); tick(M_PICS, g_pics); } break;
    case B_NOT: if (r) { if (one("ignore", s)) { g_title = T("That could not be saved"); state(S_DONE); break; } log_free(); g_sel[0] = 0; load(); draw(); } break;
    case B_GH: g_find[0] = 0; g_ghsel[0] = 0; g_ghtyped = 0; g_looking = 0; g_tab = B_GH; g_top = 0; gh_have(); draw(); break;
    case B_SRCS: act(B_SRC); break;
    case B_SEARCH: { char w0[12], w1[12], *av[4]; int k; scpy(w0, 12, "github"); scpy(w1, 12, "search"); av[0] = w0; av[1] = w1; av[2] = g_find; av[3] = 0; g_ghsel[0] = 0; g_top = 0;
        k = runv(T("Searching GitHub"), 3, av, 1); if (!k) { g_ghdone = 1; g_ghtyped = 0; log_free(); g_top = 0; state(S_LIST); } } break;
    case B_NEWS: if (r) { fmt(t, sizeof t, T("What's new in %s"), r->name); run(t, "news", s, 2); } break;
    case 100 + M_NOTIFY: { char w0[12], w1[4], *av[3]; scpy(w0, 12, "notify"); scpy(w1, 4, notify_on() ? "OFF" : "ON"); av[0] = w0; av[1] = w1; av[2] = 0; runv(T("Newer versions"), 2, av, 1); tick(M_NOTIFY, notify_on()); } break;
    case 100 + M_REPORT: if (!g_fk) memset(g_fld, 0, sizeof g_fld); g_fk = 1; g_fcur = 0; g_title = T("Report a problem"); state(S_FORM); break;
    case 100 + M_SUGGEST: {
        char d[200], w0[12], *av[3]; d[0] = 0; if (AM && g_amsel) { ARec a; if (am_rec(g_amsel, &a)) fmt(d, sizeof d, "aminet:%s/%s", g_ad[a.dir].dir, a.name); am_release(); } else if (GHS && g_ghsel[0]) fmt(d, sizeof d, "https://github.com/%s", g_ghsel);
        g_title = T("Suggest a package"); if (!d[0]) { log_free(); out("Pick a file on the Aminet tab, or a project under Search GitHub, and choose this again.\nWe look at it, and if we can, we make it a package that knows how to set itself up.\n"); state(S_DONE); break; }
        scpy(w0, 12, "suggest"); av[0] = w0; av[1] = d; av[2] = 0; runv(g_title, 2, av, 0);
    } break;
    case 100 + M_SAVE: case 100 + M_REST: { char d[PATHN], w0[12], *av[4], y[4]; int sv = id == 100 + M_SAVE; if (ui_file(T(sv ? "Save your setup as" : "Which setup?"), "My-Amiga.setup", sv, d) <= 0) { log_free(); break; }
        scpy(w0, 12, sv ? "save" : "restore"); scpy(y, 4, "YES"); av[0] = w0; av[1] = d; av[2] = 0; if (sv && fs_kind(d) != 1) { av[2] = y; av[3] = 0; } if (GHS) { g_find[0] = 0; g_tab = B_SRC; } runv(T(sv ? "Save my setup" : "Restore a setup"), av[2] ? 3 : 2, av, sv); } break;
    case B_MAIN: if (r && GHS) { char w0[12], *av[3], f[100]; if (r->inst) break; scpy(f, 100, r->id); scpy(w0, 12, "github"); av[0] = w0; av[1] = f; av[2] = 0; fmt(t, sizeof t, T("Follow %s"), f); runv(t, 2, av, 0); gh_have(); break; }
        if (r && r->hand) { fmt(t, sizeof t, T(r->hand == 2 ? "Upgrade %s" : "Look after %s"), r->name); run(t, "adopt", s, 0); } else if (r) { fmt(t, sizeof t, T(r->inst ? "Upgrade %s" : "Install %s"), r->name); run(t, r->inst ? "upgrade" : "install", s, 0); } break;
    case 100 + M_PROG: case 100 + M_DOWN: { char d[PATHN], w0[12], *av[3]; int pr = id == 100 + M_PROG; if (ui_drawer(T(pr ? "Where should programs go?" : "Where should music, pictures and documents go?"), pr ? g_programs : g_downloads, d) <= 0) { log_free(); break; }
        scpy(w0, 12, pr ? "drawer" : "downloads"); av[0] = w0; av[1] = d; av[2] = 0; runv(T(pr ? "Drawer for programs" : "Drawer for downloads"), 2, av, 1); } break;
    case B_DARK: case 100 + M_DARK: dark(!g_dark); break;
    case B_ADD: g_fk = 0; memset(g_fld, 0, sizeof g_fld); g_fcur = 0; g_title = T("Add a package source"); state(S_FORM); break;
    case B_OFFICIAL: repo_cmd(T("Restore preset sources"), "official", 0, 0, 0); break;
    case B_UP: if (r) { char w0[8], w1[4], *av[4]; scpy(w0, 8, "repo"); scpy(w1, 4, "up"); av[0] = w0; av[1] = w1; av[2] = s; av[3] = 0; if (guarded(command, 3, av)) { repo_cmd(T("Move up"), "up", s, 0, 0); break; } log_free(); load(); lines(); details(); buttons(); } break;
    case B_REMOVE: if (r && SRC) { fmt(t, sizeof t, T("Remove %s"), r->name); repo_cmd(t, "remove", s, 0, 0); } else if (r) { fmt(t, sizeof t, T("Remove %s"), r->name); run(t, "remove", s, 0); } break;
    case B_REFRESH: case 100 + M_REFRESH: if (GHS) { act(B_SEARCH); break; } if (AM) { run(T("Fetching Aminet's list"), "aminet", "get", 0); break; } run(T("Fetching the latest package lists"), "update", 0, 0); break;
    case B_UPALL: case 100 + M_UPALL: run(T("Upgrade all"), "upgrade", 0, 0); break;
    case 100 + M_VERIFY: run(T("Check installed files"), "verify", 0, 1); break;
    case 100 + M_SOURCES: act(B_SRC); break;
    case 100 + M_GH: act(B_GH); break;
    case 100 + M_ABOUT: log_free(); g_title = T("About " APP); state(S_DONE);
        out("%s", APP " " VERSION " (" VERDATE ")\n"); out("A package manager for AmigaOS 3.x.\nBy " AUTHOR "\n \nPrograms are installed in %s.\n%u packages listed, %u more cannot run on this Amiga.\n%u files listed from Aminet.\nEverything " APP " does here can also be done in a Shell.\n", g_programs, g_nrow, g_hidden, g_amcount); break;
    }
}
void gui_close(void)
{
    if (g_scr && GfxBase) { th_drop(); full_drop(); }
    if (g_w) { ClearMenuStrip(g_w); CloseWindow(g_w); g_w = 0; }
    if (GfxBase) shades_back();
    if (g_cgx) { CloseLibrary(g_cgx); g_cgx = 0; }
    if (g_dots) { FreeMem(g_dots, 4); g_dots = 0; }
    if (g_dri) { FreeScreenDrawInfo(g_scr, g_dri); g_dri = 0; }
    if (g_scr) { UnlockPubScreen(0, g_scr); g_scr = 0; }
    g_ui = 0;
    if (GfxBase) { CloseLibrary(GfxBase); GfxBase = 0; }
    if (IntuitionBase) { CloseLibrary(IntuitionBase); IntuitionBase = 0; }
}
int gui_run(void)
{
    long t[40]; int n = 0, cw, w, h, sw, sh, top;
#define TAG(a, b) do { t[n++] = (long)(0x80000000u + (a)); t[n++] = (long)(b); } while (0)
    if (!(IntuitionBase = OpenLibrary("intuition.library", 37)) || !(GfxBase = OpenLibrary("graphics.library", 37)) || !(g_scr = LockPubScreen(0)) || !(g_dri = GetScreenDrawInfo(g_scr))) { out("The window could not be opened.\n"); return 20; }
    g_pen = *(u16 **)(g_dri + 4); g_font = *(long *)(g_dri + 8); fh = *(u16 *)(g_font + 20); fb = *(u16 *)(g_font + 26); cw = *(u16 *)(g_font + 24);
    sw = *(short *)(g_scr + 12); sh = *(short *)(g_scr + 14); top = *(signed char *)(g_scr + 30) + 1;
    w = 78 * cw + 40; h = 26 * fh + 64;                   /* roomier where there is room */
    if (sw > 900) { w = 112 * cw + 40; if (w > sw * 4 / 5) w = sw * 4 / 5; }
    if (sh > 650) { h = 40 * fh + 64; if (h < sh * 7 / 10) h = sh * 7 / 10; }
#ifdef FAULTS
    char p[PATHN]; if (fs_kind(home(p, "small")) == 1) { w = 50 * cw; h = 20 * fh; }
#endif
    if (w > sw) w = sw;
    if (h > sh - top) h = sh - top;
    TAG(100, (sw - w) / 2); TAG(101, top + (sh - top - h) / 3); TAG(102, w); TAG(103, h);
    TAG(106, 0x200 | 2 | 8 | 0x10 | 0x100 | 0x400 | 0x200000 | 0x400000);
    TAG(107, 2 | 4 | 8 | 1 | 0x20 | 0x1000 | 0x20000 | 0x200);   /* drag, depth, close, size (bottom), activate, no refresh events, mouse moves */
    TAG(110, APP); TAG(121, g_scr); TAG(114, 46 * cw); TAG(115, 14 * fh + 50); TAG(116, -1); TAG(117, -1); TAG(147, 1);
    t[n] = 0;
    if (!(g_w = OpenWindowTagList(0, t))) { out("The window could not be opened.\n"); return 20; }
    g_rp = *(long *)(g_w + 50); SetFont(g_rp, g_font); SetDrMd(g_rp, 1); g_cgx = OpenLibrary("cybergraphics.library", 40); { char q[PATHN]; g_dark = fs_kind(home(q, "dark")) == 1; } shades(); menus();
    g_title = T("Starting"); g_state = S_BUSY; draw(); g_ui = 1;
    if (!recover()) { g_title = T("Something needs your attention"); state(S_DONE); while (!g_closing && g_state == S_DONE) pump(1); return 20; }
    if (!first_run()) adopt_self();                       /* one that was only unpacked shows its question at once */
    repos_load();
    settings();
    log_free(); if (g_startupd) g_tab = B_UPD; load(); state(S_LIST); if (first_run()) act(100 + M_SETUP);
    while (!g_closing) pump(1);
    return 0;
}
