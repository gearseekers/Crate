#!/usr/bin/env python3
# Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE.
"""Draw the crate and write an Amiga .info: 4-colour planar image for any 2.x/3.x Workbench, plus a colour
icon (IFF ICON) that 3.5 and newer show instead. usage: mkicon.py out.info [preview.png | DRAWER]"""
import struct, sys
from PIL import Image, ImageDraw
W, H, S = 46, 44, 8
OUT, LT, MID, DK, GAP, TOPC, TOPD, NAIL = (52,30,14), (222,170,102), (196,140,76), (150,100,50), (92,56,26), (240,200,138), (214,166,104), (70,44,24)
im = Image.new('RGBA', (W*S, H*S), (0,0,0,0)); d = ImageDraw.Draw(im)
p = lambda *a: [(x*S, y*S) for x, y in a]
A, B, C, D, E, F, G = (22.5,2), (43,11), (22.5,20), (2,11), (2,32), (22.5,41.5), (43,32)      # corners of an isometric box
lerp = lambda a, b, t: (a[0]+(b[0]-a[0])*t, a[1]+(b[1]-a[1])*t)
def quad(a, b, c, e, u0, v0, u1, v1, col): d.polygon(p(*[lerp(lerp(a, b, u), lerp(e, c, u), v) for u, v in ((u0,v0),(u1,v0),(u1,v1),(u0,v1))]), fill=col)
def face(a, b, c, e, base, frame):
    quad(a, b, c, e, 0, 0, 1, 1, GAP)
    for i in range(4): quad(a, b, c, e, 0, i/4+.012, 1, (i+1)/4-.03, base)
    t = .17
    d.line(p(lerp(lerp(a,b,t),lerp(e,c,t),1-t), lerp(lerp(a,b,1-t),lerp(e,c,1-t),t)), fill=GAP, width=int(5.6*S)); d.line(p(lerp(lerp(a,b,t),lerp(e,c,t),1-t), lerp(lerp(a,b,1-t),lerp(e,c,1-t),t)), fill=frame, width=int(3.8*S))
    for q in ((0,0,1,t),(0,1-t,1,1),(0,0,t,1),(1-t,0,1,1)): quad(a, b, c, e, *q, GAP)
    g = .025
    for q in ((0,0,1,t-g),(0,1-t+g,1,1),(0,t,t-g,1-t),(1-t+g,t,1,1-t)): quad(a, b, c, e, *q, frame)
face(D, C, F, E, MID, LT); face(C, B, G, F, DK, MID)
quad(D, A, B, C, 0, 0, 1, 1, GAP)
for i in range(4): quad(D, A, B, C, 0, i/4+.02, 1, (i+1)/4-.03, TOPC if i % 2 else TOPD)
d.line(p(A,B,G,F,E,D,A), fill=OUT, width=int(1.5*S), joint='curve'); d.line(p(D,C,B), fill=OUT, width=S); d.line(p(C,F), fill=OUT, width=S)
sm = im.resize((W, H), Image.BOX); a = sm.getchannel('A').point(lambda v: 255 if v > 110 else 0)
q = sm.convert('RGB').quantize(31, dither=0); pal = q.getpalette()[:93]; idx = [0 if not m else i+1 for i, m in zip(q.getdata(), a.getdata())]
pal = [255, 0, 255] + pal; pal += [0] * (96 - len(pal))
# classic four colours: 0 background grey, 1 black, 2 white, 3 blue
lum = list(sm.convert('L').getdata()); four = [0 if not m else 1 if v < 98 else 3 if v < 152 else 2 for v, m in zip(lum, a.getdata())]
ww = (W + 15) // 16
def planes(px, depth):
    o = b''
    for b in range(depth):
        for y in range(H):
            row = [px[y*W+x] >> b & 1 for x in range(W)] + [0] * (ww*16 - W)
            o += b''.join(struct.pack('>H', int(''.join(map(str, row[i*16:i*16+16])), 2)) for i in range(ww))
    return o
NO = 0x80000000
gad = struct.pack('>I4h3HIIIIIHI', 0, 0, 0, W, H, 4, 3, 1, 1, 0, 0, 0, 0, 0, 1)
drawer = sys.argv[2:] == ['DRAWER']                       # the icon of the drawer it comes in, instead of the program's
do = struct.pack('>HH', 0xE310, 1) + gad + struct.pack('>BBIIIIIII', 2 if drawer else 3, 0, 0, 0, NO, NO, int(drawer), 0, 16384)
assert len(do) == 78
img = struct.pack('>5hIBBI', 0, 0, W, H, 2, 1, 3, 0, 0) + planes(four, 2)
ch = lambda n, b: n + struct.pack('>I', len(b)) + b + b'\0' * (len(b) & 1)
face_ = struct.pack('>BBBBH', W-1, H-1, 0, 0x11, 95)
imag = struct.pack('>BBBBBBHH', 0, 31, 3, 0, 0, 8, W*H-1, 95) + bytes(idx) + bytes(pal)
body = b'ICON' + ch(b'FACE', face_) + ch(b'IMAG', imag)
window = struct.pack('>4h2B7I4hH2i', 60, 40, 340, 140, 255, 255, 0, 0x0240027f, 0, 0, 0, 0, 0, 94, 65, 32767, 32767, 1, 0, 0) if drawer else b''
assert len(window) in (0, 56)
more = struct.pack('>IH', 1, 1) if drawer else b''        # show as Workbench likes
open(sys.argv[1], 'wb').write(do + window + img + more + b'FORM' + struct.pack('>I', len(body)) + body)
if len(sys.argv) > 2 and not drawer:
    c4 = [(168,168,168),(0,0,0),(255,255,255),(102,136,187)]; pv = Image.new('RGB', (W*2+30, H+20), c4[0])
    for i in range(W*H):
        if idx[i]: pv.putpixel((10+i%W, 10+i//W), tuple(pal[idx[i]*3:idx[i]*3+3]))
        pv.putpixel((20+W+i%W, 10+i//W), c4[four[i]])
    pv.resize((pv.width*5, pv.height*5), 0).save(sys.argv[2])
