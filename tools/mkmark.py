#!/usr/bin/env python3
# Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE.
"""The mark in Crate's header: a plain box in three flat tones, smoothed. usage: mkmark.py src/crateimg.h
Each pixel is 0 (header shows through) or 1 + face * 4 + coverage (0-3 = a quarter to full); the window mixes the colours."""
import sys
from PIL import Image, ImageDraw
W, H, S = 28, 30, 16; g = .75
A, B, C, D, E, F, G = (14, 1), (26.5, 7.6), (14, 14.4), (1.5, 7.6), (1.5, 21.8), (14, 28.8), (26.5, 21.8)
sh = lambda p, dx, dy: [((x + dx) * S, (y + dy) * S) for x, y in p]
mid = lambda p, q, t: (p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t)
t1, t2 = .40, .60                                        # the strip of tape across the lid, a gap in the top face
top = [[A, mid(A, B, t1), mid(D, C, t1), D], [mid(A, B, t2), B, C, mid(D, C, t2)]]
faces = [[sh(p, 0, -g) for p in top], [sh([D, C, F, E], -g, g / 2)], [sh([C, B, G, F], g, g / 2)]]
cov = []
for f in faces:
    im = Image.new('L', (W * S, H * S), 0); d = ImageDraw.Draw(im); [d.polygon(p, fill=255) for p in f]; cov.append(list(im.resize((W, H), Image.BOX).tobytes()))
r = []
for y in range(H):
    row = []
    for x in range(W):
        c = [v[y * W + x] for v in cov]; k = c.index(max(c)); q = min(4, (sum(c) * 4 + 127) // 255); row.append(1 + k * 4 + q - 1 if q else 0)
    x = 0
    while x < W:
        n = 1
        while x + n < W and row[x + n] == row[x]: n += 1
        r += [n, row[x]]; x += n
open(sys.argv[1], 'w').write(f'/* made by tools/mkmark.py */\n#define IMG_W {W}\n#define IMG_H {H}\nstatic const u8 IMG[] = {{{",".join(map(str, r))}}};\n')
