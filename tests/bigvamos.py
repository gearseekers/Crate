#!/usr/bin/env python3
# Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE.
"""vamos with a bigger screen, for the tests of the window: VAMOSX=WxHxD, where D is 8 (256 colours) or 24 (a make-believe graphics
card). VAMOSFONT=16 makes the font twice as high; VAMOSLOG=file counts what is drawn. Needs numpy and Pillow."""
import os, sys, functools, atexit, shutil, tempfile
import numpy as np
X = os.environ.get('VAMOSX')
if X:
    W, H, D = map(int, X.split('x')); N = {'calls': 0, 'dots': 0, 'moved': 0}
    from amitools.vamos.lib import GraphicsLibrary as G, graphics_support as S, IntuitionLibrary as I, LibList
    from amitools.vamos.lib.graphics import RastPortStruct
    from amitools.vamos.libcore.impl import LibImpl
    from amitools.vamos.display import png
    from amitools.vamos.display.base import Color, Rect
    from amitools.vamos.lib.graphics_font import bitmap_font_mask
    import amitools.fd.FDFormat as F, amitools.fd as FD
    from amitools.vamos.machine.regs import *
    PAL = np.zeros((256, 3), np.uint8); WB = [0xAAAAAA, 0, 0xFFFFFF, 0x6688BB, 0xEE4444, 0x55DD55, 0x0044DD, 0xEE9E00]; NP = 1 << min(D, 8)
    USED = {}
    s16 = lambda v: ((v + 32768) & 65535) - 32768
    mask = functools.lru_cache(20000)(lambda font, text: bitmap_font_mask(font, text))
    class Surf:                                             # the window's dots; not in the Amiga's memory, nobody reads them there
        def __init__(s, w, h): s.width, s.height = w, h; s.p = np.zeros((h, w, 3) if D > 8 else (h, w), np.uint8); s.p[:] = PAL[0] if D > 8 else 0; s.dirty = True
        def load(s, st): pass
        def col(s, pen): return PAL[pen] if D > 8 else pen
        def put(s, st, x, y, w, h, bits, clip):
            N['calls'] += 1; x0, y0, x1, y1 = max(0, x), max(0, y), min(s.width, x + w), min(s.height, y + h)
            if clip is not None: x0, y0, x1, y1 = max(x0, clip.x), max(y0, clip.y), min(x1, clip.x + clip.w), min(y1, clip.y + clip.h)
            if x0 >= x1 or y0 >= y1: return
            s.dirty = True; N['dots'] += (x1 - x0) * (y1 - y0); a = s.p[y0:y1, x0:x1]; mode = st.mode & 3
            if bits is None and mode < 2 and not st.mode & 4: a[...] = s.col(st.foreground); return
            b = np.ones((y1 - y0, x1 - x0), bool) if bits is None else bits[y0 - y:y1 - y, x0 - x:x1 - x]
            if st.mode & 4: b = ~b
            if mode & 2: a[b] ^= 255 if D > 8 else st.mask; return
            if mode == 1: a[~b] = s.col(st.background)
            a[b] = s.col(st.foreground)
        def fill(s, st, l, t, w, h, clip=None):
            b = None
            if st.area_pattern: yy, xx = np.mgrid[t:t + h, l:l + w]; b = (np.array(st.area_pattern)[yy % len(st.area_pattern)] >> (15 - (xx & 15)) & 1).astype(bool)
            s.put(st, l, t, w, h, b, clip)
        def template(s, st, l, t, w, h, px, clip=None): s.put(st, l, t, w, h, np.frombuffer(bytes(px), np.uint8).reshape(h, w) != 0, clip) if w and h else None
        def bitmap_blit(s, st, l, t, w, h, px, m, clip=None): raise NotImplementedError
        def line(s, st, x, y, ex, ey, clip=None):
            assert x == ex or y == ey, 'only straight lines'; s.put(st, min(x, ex), min(y, ey), abs(ex - x) + 1, abs(ey - y) + 1, None, clip)
        def scroll(s, st, l, t, r, b, dx, dy):
            a = s.p[t:b + 1, l:r + 1]; o = a.copy(); h, w = o.shape[:2]; a[...] = s.col(st.background); s.dirty = True; N['calls'] += 1; N['moved'] += w * h
            if abs(dy) < h and abs(dx) < w: a[max(0, -dy):h - max(0, dy), max(0, -dx):w - max(0, dx)] = o[max(0, dy):h - max(0, -dy), max(0, dx):w - max(0, -dx)]
    G.RasterSurface = Surf
    if os.environ.get('VAMOSFONT') == '16':                 # topaz, twice as high
        from amitools.vamos.lib.graphics_font import load_topaz_font, BitmapFont, FontStrike
        def tall(o=load_topaz_font()): k = o.strike; return BitmapFont(o.width, 16, 13, FontStrike(k.locations, k.spaces, k.kerns, k.modulo, b''.join(k.data[i * k.modulo:(i + 1) * k.modulo] * 2 for i in range(8))))
        G.load_topaz_font = tall
    def execute(self, g, c, clip, old=I.IntuitionLibrary._execute_indexed):
        if isinstance(c, G.BFText): w, h, px = mask(c.font, c.string); g.surface.template(c.state, c.x, c.y, w, h, px, clip)
        else: old(self, g, c, clip)
    I.IntuitionLibrary._execute_indexed = execute
    def upload(self, g): g.frame.surf = g.surface; g.surface.dirty = False; g.present_pending = True
    I.IntuitionLibrary._upload_surface = upload
    def present(self, scale=(1, 1)):
        if self.overlay is None and getattr(self, 'surf', None) is not None:
            a = self.surf.p; a = a if D > 8 else PAL[a]; self.rgba = np.dstack([a, np.full(a.shape[:2], 255, np.uint8)]).tobytes()
        self.last = getattr(self, 'last', None)
        if self.last == self.rgba and self.overlay is None: return
        self.last = self.rgba; old_present(self, scale)
    old_present = png.PNGFrame.present; png.PNGFrame.present = present
    png.encode_png = lambda w, h, rgba, e=png.encode_png: enc(w, h, rgba)
    def enc(w, h, rgba):
        import io; from PIL import Image; o = io.BytesIO(); Image.frombytes('RGBA', (w, h), bytes(rgba)).convert('RGB').save(o, 'PNG', compress_level=1); return o.getvalue()
    palette0 = G.create_amiga_palette
    def palette():
        p = palette0()
        for i in range(256): c = WB[i] if i < min(8, NP) else 0xFF00FF; p[i] = Color(c >> 16, c >> 8 & 255, c & 255, 255); PAL[i] = c >> 16, c >> 8 & 255, c & 255
        return p
    G.create_amiga_palette = palette
    create = I.IntuitionLibrary.create_screen
    def screen(self, ctx, w, h, d, *a, **k): return create(self, ctx, W, H, min(D, 8), *a, **k) if not self.default_screen else create(self, ctx, w, h, d, *a, **k)
    I.IntuitionLibrary.create_screen = screen
    rgb = lambda *v: tuple(x >> 24 for x in v)
    LIVE = {}
    class Gfx(G.GraphicsLibrary):
        def setup_lib(self, ctx, base): LIVE.update(ctx=ctx, g=self); return super().setup_lib(ctx, base)
        def free_pen(self): return next((i for i in range(NP - 1, 7, -1) if not USED.get(i)), -1)
        def _set(self, ctx, cm, n, c): PAL[n] = c; self.SetRGB32CM(ctx, cm, n, *(v << 24 for v in c))
        def ObtainBestPenA(self, ctx, cm, r, g, b, tags):
            c = rgb(r, g, b); have = [i for i in range(NP) if i < 8 or USED.get(i)]; best = min(have, key=lambda i: sum((int(x) - y) ** 2 for x, y in zip(PAL[i], c)))
            if tuple(PAL[best]) != c and (n := self.free_pen()) > 0: self._set(ctx, cm, n, c); best = n
            USED[best] = USED.get(best, 0) + 1; return best
        def ObtainPen(self, ctx, cm, n, r, g, b, f):
            if s32(n) != -1 or (n := self.free_pen()) < 0: return 0xFFFFFFFF
            self._set(ctx, cm, n, rgb(r, g, b)); USED[n] = 1; return n
        def ReleasePen(self, ctx, cm, n):
            if n < 256 and not USED.get(n): print('PEN NOT OURS', n, file=sys.stderr)
            USED[n] = USED.get(n, 0) - 1
        def GetRGB32(self, ctx, cm, first, n, t):
            for i in range(n):
                for j in range(3): ctx.mem.w32(t + i * 12 + j * 4, int(PAL[first + i][j]) * 0x01010101)
        def _now(self, ctx, rp): g = self.get_rp_graphics(rp); ctx.exec_lib.intuition_lib._flush_batch(g); return g
        def ScrollRaster(self, ctx, rp, dx, dy, x0, y0, x1, y1):
            g = self._now(ctx, rp); g.surface.scroll(self._raster_state(ctx, RastPortStruct(ctx.mem, rp)), s16(x0), s16(y0), s16(x1), s16(y1), s16(dx), s16(dy)); g.present_pending = True
        def WriteChunkyPixels(self, ctx, rp, x0, y0, x1, y1, a, mod):
            g = self._now(ctx, rp); x0, y0, x1, y1 = map(s16, (x0, y0, x1, y1)); w, h = x1 - x0 + 1, y1 - y0 + 1; b = np.frombuffer(bytes(ctx.mem.r_block(a, mod * (h - 1) + w)), np.uint8)
            put(g.surface, x0, y0, np.stack([b[j * mod:j * mod + w] for j in range(h)]) if D <= 8 else PAL[np.stack([b[j * mod:j * mod + w] for j in range(h)])]); g.present_pending = True
    s32 = lambda v: (v + (1 << 31) & 0xFFFFFFFF) - (1 << 31)
    def put(s, x, y, px):
        h, w = px.shape[:2]; assert 0 <= x and 0 <= y and x + w <= s.width and y + h <= s.height, ('outside the window', x, y, w, h); s.p[y:y + h, x:x + w] = px; s.dirty = True; N['calls'] += 1; N['dots'] += w * h
    for n in dir(LibList):
        t = getattr(LibList, n)
        if isinstance(t, dict) and 'graphics.library' in t: t['graphics.library'] = Gfx; TAB = t
    class Cgx(LibImpl):
        def GetCyberMapAttr(self, ctx): a = ctx.cpu.r_reg(REG_D0); ctx.cpu.w_reg(REG_D0, {0x80000008: 1, 0x80000007: D, 0x80000004: 0}.get(a, 0))
        def IsCyberModeID(self, ctx, m): return 1
        def WritePixelArray(self, ctx, src, sx, sy, mod, rp, dx, dy, w, h, fmt):
            g = LIVE['g']._now(LIVE['ctx'], rp); sx, sy, mod, dx, dy, w, h, fmt = (v & 65535 for v in (sx, sy, mod, dx, dy, w, h, fmt & 255)); assert fmt == 0, fmt
            b = np.frombuffer(bytes(ctx.mem.r_block(src + sy * mod, mod * (h - 1) + (sx + w) * 3)), np.uint8); px = np.stack([b[j * mod + sx * 3:j * mod + (sx + w) * 3].reshape(w, 3) for j in range(h)])
            put(g.surface, dx, dy, px); g.present_pending = True; return w * h
    if D > 8:
        TAB['cybergraphics.library'] = Cgx
        d = os.path.join(tempfile.mkdtemp(), 'cybergraphics_lib.fd'); atexit.register(shutil.rmtree, os.path.dirname(d))
        open(d, 'w').write('##base _CyberGfxBase\n##public\n##bias 54\nIsCyberModeID(m)(d0)\n##bias 96\nGetCyberMapAttr(bm,a)(a0,d0)\n##bias 126\nWritePixelArray(src,sx,sy,mod,rp,dx,dy,w,h,fmt)(a0,d0/d1/d2/a1,d3/d4/d5/d6/d7)\n##end\n')
        rd = F.read_lib_fd
        def read(name, fd_dir=None, add_std_calls=True): return rd(name, os.path.dirname(d) if name.startswith('cybergraphics') else fd_dir, add_std_calls)
        F.read_lib_fd = read
        for m in list(sys.modules.values()):
            if getattr(m, 'read_lib_fd', None) is rd: m.read_lib_fd = read
    if os.environ.get('VAMOSLOG'): atexit.register(lambda: open(os.environ['VAMOSLOG'], 'a').write(repr(N) + '\n'))
from amitools.tools.vamos import main
sys.argv[0] = 'vamos'; sys.exit(main())
