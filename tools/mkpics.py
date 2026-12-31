#!/usr/bin/env python3
# Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE.
"""Draws the window's colour pictures into src/pics.h, in the style of Keystone, our settings program. Each is drawn large with
cairo, made small, and all of them share one palette. An array is: width, height, then a byte a pixel: the lower 6 bits say which
colour of ART, the upper 2 how much of it (0 nothing, 3 all).
usage: mkpics.py src/pics.h [picture.png, to look at them]; needs numpy, Pillow and cairocffi"""
import math, os, sys
import cairocffi as cairo, numpy as np
from PIL import Image
S = 8; P = {}
def rgb(h): return (h >> 16 & 255) / 255, (h >> 8 & 255) / 255, (h & 255) / 255
class Pic:
    def __init__(s, w, h): s.w, s.h = w, h; s.f = cairo.ImageSurface(cairo.FORMAT_ARGB32, w * S, h * S); s.c = cairo.Context(s.f); s.c.scale(S, S)
    def paint(s, fill, box=None, line=None, lw=1, a=1):       # fill: a colour, or some from top to bottom (or, with a box of 4, along it)
        c = s.c
        if fill is not None:
            if isinstance(fill, int): c.set_source_rgba(*rgb(fill), a)
            else:
                g = cairo.LinearGradient(*box)
                for i, k in enumerate(fill): g.add_color_stop_rgba(i / (len(fill) - 1), *rgb(k), a)
                c.set_source(g)
            c.fill_preserve() if line is not None else c.fill()
        if line is not None: c.set_source_rgba(*rgb(line), 1); c.set_line_width(lw); c.stroke()
    def round(s, x, y, w, h, r):
        c = s.c; r = min(r, w / 2, h / 2); c.new_path(); c.arc(x + w - r, y + r, r, -math.pi / 2, 0); c.arc(x + w - r, y + h - r, r, 0, math.pi / 2); c.arc(x + r, y + h - r, r, math.pi / 2, math.pi); c.arc(x + r, y + r, r, math.pi, 1.5 * math.pi); c.close_path()
    def body(s, x, y, w, h, r, fill, line=0x303038, shine=0xFFFFFF, sa=.75):      # a thing with an outline of one dot, lit from above
        s.round(x + .5, y + .5, w - 1, h - 1, r); s.paint(fill, (0, y, 0, y + h), line)
        if shine is not None: s.box(shine, x + max(1, r * .7), y + 1, w - 2 * max(1, r * .7), 1, sa)
    def box(s, k, x, y, w, h, a=1): s.c.rectangle(x, y, w, h); s.paint(k, (0, y, 0, y + h), a=a)
    def poly(s, pts, fill, line=None, lw=1, a=1):
        s.c.new_path(); [s.c.line_to(*q) for q in pts]; s.c.close_path(); y = [q[1] for q in pts]; s.paint(fill, (0, min(y), 0, max(y)), line, lw, a)
    def disc(s, x, y, r, fill, line=None, lw=1, ry=None, a=1):
        c = s.c; c.new_path(); c.save(); c.translate(x, y); c.scale(1, (ry or r) / r); c.arc(0, 0, r, 0, 2 * math.pi); c.restore(); s.paint(fill, (x - r * .6, y - r * .8, x + r * .6, y + r * .8), line, lw, a)
    def way(s, k, lw, *pts, curve=False):
        c = s.c; c.new_path(); c.move_to(*pts[0]); c.set_line_cap(cairo.LINE_CAP_ROUND); c.set_line_join(cairo.LINE_JOIN_ROUND)
        if curve: c.curve_to(*pts[1], *pts[2], *pts[3])
        else: [c.line_to(*q) for q in pts[1:]]
        s.paint(None, line=k, lw=lw)
    def shade(s, x, y, w, h): s.disc(x + w / 2, y + h / 2, w / 2, 0x000000, ry=h / 2, a=.34)
    def small(s):
        a = np.frombuffer(bytes(s.f.get_data()), np.uint8).reshape(s.h * S, s.w * S, 4).astype(float).reshape(s.h, S, s.w, S, 4).mean((1, 3)); al = a[..., 3:] / 255; return np.concatenate([np.where(al > 0, a[..., 2::-1] / np.maximum(al, 1e-6), 0).clip(0, 255), al * 255], 2)
BEIGE = (0xFBF7EA, 0xE2DAC6, 0xB9AF99); SKY = (0x9FD4FF, 0x3F8FE8, 0x1B4FB0); INK = 0x2C2A33; STEEL = (0xFFFFFF, 0xC9D0DA, 0x8590A0); BLUE = (0x8CC4FF, 0x3A7FDC, 0x1C4796); COAL = (0x6A7080, 0x3C414E, 0x20232C); GOLD = (0xFFE9A0, 0xF6B530, 0xB86F10); LEAF = (0xA8F0A0, 0x38B060, 0x186838); RED = (0xFFA898, 0xE84838, 0x982018)
def pic(n, w, h): p = P[n] = Pic(w, h); return p
N = 16; COLOURS = 47
def sheet(p, x=2.5, y=0, w=11, h=16, lines=True, k=0x5A78B8):
    p.poly([(x + .5, y + .5), (x + w - 3.5, y + .5), (x + w - .5, y + 3.5), (x + w - .5, y + h - .5), (x + .5, y + h - .5)], (0xFFFFFF, 0xE4E8F0, 0xC4CCD8), 0x343A46); p.poly([(x + w - 3.6, y + .8), (x + w - 3.6, y + 3.7), (x + w - .8, y + 3.7)], 0x98A2B2)
    if lines: [p.box(k, x + 2, y + 4 + 2 * i, w - 4 - (i % 3) * 1.4, 1) for i in range(int(h - 6) // 2)]
def arrow(p, k, x, y, dx, dy, r=6, line=0x20242C):              # a fat one, pointing along dx, dy
    t = lambda a, b: (x + a * dx - b * dy, y + a * dy + b * dx); p.poly([t(r, 0), t(0, r * .95), t(0, r * .4), t(-r * .9, r * .4), t(-r * .9, -r * .4), t(0, -r * .4), t(0, -r * .95)], k, line, .9)
def tick(p, k, line, x, y, s, lw=2.6): [p.way(c, w, (x, y + s * .5), (x + s * .36, y + s * .86), (x + s, y)) for c, w in ((line, lw + 1.7), (k, lw))]
def cross(p, k, line, x, y, s, lw=2.6): [p.way(c, w, *q) for c, w in ((line, lw + 1.7), (k, lw)) for q in (((x, y), (x + s, y + s)), ((x + s, y), (x, y + s)))]
def carton(p, x, y, s):                                         # Crate's own mark: a taped box
    q = lambda *a: [(x + u * s, y + v * s) for u, v in a]; A, B, C, D, E, F, G = (14, 1), (26.5, 7.6), (14, 14.4), (1.5, 7.6), (1.5, 21.8), (14, 28.8), (26.5, 21.8); m = lambda a, b, t: (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t)
    p.poly(q(A, B, G, F, E, D), 0xC07820, 0x3A2408, 1); p.poly(q(D, C, F, E), (0xE8A648, 0xC47C22)); p.poly(q(C, B, G, F), (0xB87420, 0x8A5010)); p.poly(q(A, B, C, D), (0xFFDC98, 0xF2B85C)); p.poly(q(m(A, B, .4), m(A, B, .6), m(D, C, .6), m(D, C, .4)), 0xFFF4DC); p.way(0xFFE8B8, .8, *q(D, C, B)); p.way(0x7A4410, .6, *q(C, F))
def note(p, x, y, s, k=0x283858): p.disc(x, y, 2.1 * s, k, ry=1.7 * s); p.disc(x + 6 * s, y - 1.2 * s, 2.1 * s, k, ry=1.7 * s); p.way(k, 1.3 * s, (x + 1.5 * s, y), (x + 1.5 * s, y - 8.6 * s), (x + 7.5 * s, y - 10 * s), (x + 7.5 * s, y - 1.4 * s)); p.way(k, 2 * s, (x + 1.5 * s, y - 8 * s), (x + 7.5 * s, y - 9.4 * s))
def lens(p, x, y, r): p.way(0x5A3410, 3, (x + r * .8, y + r * .8), (x + r * 1.9, y + r * 1.9)); p.way(0xD08838, 1.4, (x + r * .9, y + r * .9), (x + r * 1.9, y + r * 1.9)); p.disc(x, y, r, (0xE8F6FF, 0x88C0F0), 0x343A46, 1.5); p.disc(x - r * .3, y - r * .35, r * .25, 0xFFFFFF)
def star(p, x, y, r, k=(0xFFF0A0, 0xF8B820, 0xC07810), line=0x5A3808): p.poly([(x + (r if i % 2 == 0 else r * .46) * math.sin(i * math.pi / 5), y - (r if i % 2 == 0 else r * .46) * math.cos(i * math.pi / 5)) for i in range(10)], k, line, .9)
def globe(p):
    c = p.c; p.disc(8, 8, 7.4, SKY, 0x10306C); c.save(); c.new_path(); c.arc(8, 8, 6.9, 0, 7); c.clip(); p.poly([(2, 3), (7, 1.6), (8.6, 4.4), (6, 6.2), (6.6, 8), (4, 9.6), (1, 7)], LEAF); p.poly([(9, 8), (13, 7), (15, 9), (12, 14), (10, 13)], LEAF); p.poly([(11, 1.6), (14.6, 5), (11.4, 4.8)], LEAF); c.restore(); p.disc(5.6, 4.4, 2, 0xFFFFFF, a=.45)
def gear(p, x, y, r, k=(0xF0F4F8, 0xA8B2C2, 0x68738A)):
    for i in range(8): a = i * math.pi / 4; p.way(0x2C323E, 3.6, (x + math.cos(a) * r * .5, y + math.sin(a) * r * .5), (x + math.cos(a) * r * .84, y + math.sin(a) * r * .84))
    for i in range(8): a = i * math.pi / 4; p.way(0xB4BECC, 2, (x + math.cos(a) * r * .5, y + math.sin(a) * r * .5), (x + math.cos(a) * r * .86, y + math.sin(a) * r * .86))
    p.disc(x, y, r * .7, k, 0x2C323E, .7); p.disc(x, y, r * .27, 0x343A46)
def photo(p, x=0, y=2, w=16, h=12):
    p.body(x, y, w, h, 1, (0xFFFFFF, 0xD8DEE8), 0x343A46, None); p.box((0x70B8FF, 0xD8F0FF), x + 2, y + 2, w - 4, h - 4); p.disc(x + w - 5, y + 4.4, 1.3, 0xF8C830); c = p.c; c.save(); c.rectangle(x + 2, y + 2, w - 4, h - 4); c.clip(); p.poly([(x + 1, y + h - 2), (x + 5.6, y + 4), (x + 10, y + h - 2)], (0x50B860, 0x207838)); p.poly([(x + 7, y + h - 2), (x + 10.6, y + 6), (x + 15, y + h - 2)], (0x3C9850, 0x185C2C)); c.restore()
def kinds():                                                    # one for each category, and for Aminet's drawers
    p = pic('CRATE', 28, 30); carton(p, 0, 0, 1)
    p = pic('ALL', N, N); carton(p, .3, -.2, .55)
    p = pic('NEW', N, N); star(p, 8, 8.4, 8)
    p = pic('AUDIO', N, N); p.poly([(.8, 5.4), (4, 5.4), (8.4, 1.4), (8.4, 14.6), (4, 10.6), (.8, 10.6)], (0xE0E6F0, 0x98A2B2, 0x5C6676), 0x20242C, .9); [p.way(k, w, (10.6, 8 - a), (10.6 + a * .62, 8 - a * .4), (10.6 + a * .62, 8 + a * .4), (10.6, 8 + a), curve=True) for a in (2.6, 5.4) for k, w in ((0x143C80, 2.2), (0x58A8F8, 1.2))]
    p = pic('DATA', N, N); sheet(p, lines=False); p.box((0x60B0F8, 0x2868C0), 4.6, 5, 6.6, 4); p.poly([(4.6, 9), (6.8, 6.4), (9, 9)], 0x40B058); [p.box(0x98A2B2, 4.6, y, 6.6, 1) for y in (10.6, 12.6)]
    p = pic('DEV', N, N); p.body(0, 1, 16, 14, 1.4, (0x384868, 0x182038), 0x10141C, None); p.box((0xA8C8F8, 0x6890D0), 1, 2, 14, 2.4); [p.way(k, 1.3, *q) for k, q in ((0x60E088, ((3.4, 6.6), (5.8, 8.8), (3.4, 11))), (0xF8C858, ((7.6, 11.4), (12, 11.4))))]
    p = pic('EMU', N, N); [p.box(0xD0A860, x, y, 1.4, 3) for x in (3.4, 6, 8.6, 11.2) for y in (0, 13)]; p.body(1, 2.4, 14, 11.2, 1.2, COAL, 0x14161C, 0xB0B8C8, .6); p.box((0xF04838, 0xA02018), 4, 6, 8, 4); p.box(0xFFFFFF, 5, 7.6, 6, 1, .8)
    p = pic('GAME', N, N); c = p.c; c.new_path(); c.move_to(4, 4); c.curve_to(6, 3, 10, 3, 12, 4); c.curve_to(15, 4.4, 16.4, 13, 14, 13.4); c.curve_to(12, 13.6, 11.4, 10.4, 10, 10.4); c.line_to(6, 10.4); c.curve_to(4.6, 10.4, 4, 13.6, 2, 13.4); c.curve_to(-.4, 13, 1, 4.4, 4, 4); c.close_path(); p.paint((0xB0B8C8, 0x687084, 0x3C4250), (0, 3, 0, 14), 0x181A20, .9); p.box(0x20242C, 3.2, 6.4, 4, 1.4); p.box(0x20242C, 4.5, 5.1, 1.4, 4); p.disc(11.6, 5.8, 1.1, 0xF04838); p.disc(13, 7.8, 1.1, 0x48C868); p.disc(10.2, 7.8, 1.1, 0xF8C030)
    p = pic('GITHUB', N, N); [p.way(k, w, *q) for k, w in ((0x2C323E, 3), (0xA8B2C2, 1.5)) for q in (((4, 3), (4, 13)), ((12, 4), (12, 7), (4, 10)))]; [p.disc(x, y, 2.4, k, 0x20242C, .9) for x, y, k in ((4, 2.9, 0x58A8F8), (4, 13.1, 0x48C868), (12, 3.9, 0xF8B030))]
    p = pic('GFX', N, N); c = p.c; c.new_path(); c.move_to(8, 1); c.curve_to(17, 1, 17.4, 10.4, 11.6, 10.2); c.curve_to(8.4, 10, 11.4, 14.8, 7.6, 14.9); c.curve_to(-2, 14.6, -2, 1.4, 8, 1); c.close_path(); p.paint((0xF6DCA8, 0xC89048), (0, 0, 0, 15), 0x3A2408, .9); [p.disc(x, y, 1.5, k) for x, y, k in ((4, 7.4, 0xE84838), (5.8, 4, 0xF8D030), (9.6, 3.6, 0x40B858), (12.8, 6, 0x3880E8), (4.6, 11.2, 0x9048C0))]
    p = pic('INPUT', N, N); c = p.c; p.way(0x5A6476, 1.3, (8, 4.6), (8, 1), (11, 3), (13, .4), curve=True); p.body(3, 3.6, 10, 12, 4.6, BEIGE, 0x3A3630); p.box(0x8A8272, 7.6, 4.6, .9, 4.6); p.box(0x8A8272, 3.8, 8.8, 8.4, .9)
    globe(pic('NET', N, N))
    p = pic('LIB', N, N); [p.body(x, y, w, 15 - y, .6, k, 0x20242C, None) for x, y, w, k in ((.6, 2, 5, (0xF08070, 0xB03020)), (5, 1, 4.6, (0x70B0F8, 0x2058B0)), (9, 3, 4.4, (0x70D080, 0x207838)))]; [p.box(0xF8E0A0, x, y, w, 1.2) for x, y, w in ((1.6, 4.4, 3), (6, 3.4, 2.6), (10, 5.4, 2.4), (1.6, 11.4, 3), (6, 11.4, 2.6), (10, 11.4, 2.4))]; p.poly([(13.6, 4), (15.6, 14.6), (13.6, 15)], (0xF8C858, 0xB87818), 0x20242C, .6)
    p = pic('MEDIA', N, N); p.body(0, 2, 16, 12, 1, COAL, 0x14161C, None); [p.box(0xE8ECF2, 1.6 + 2.8 * i, y, 1.5, 1.3) for i in range(5) for y in (3.2, 11.5)]; p.box((0x80C0F8, 0x3070C8), 2, 5.4, 12, 5.2); p.poly([(6.4, 5.9), (10.6, 8), (6.4, 10.1)], 0xFFFFFF)
    p = pic('NETW', N, N); p.way(0x2C323E, 2.6, (4, 10), (4, 13), (12, 13), (12, 8)); p.way(0xF0B030, 1.2, (4, 10), (4, 13), (12, 13), (12, 8)); [(p.body(x, y, 8, 7, 1, BEIGE, 0x343A46), p.box(SKY, x + 1.6, y + 1.6, 4.8, 3.6)) for x, y in ((0, 3.4), (8, .6))]
    gear(pic('SYS', N, N), 8, 8, 8.4)
    sheet(pic('TEXT', N, N))
    p = pic('UTIL', N, N); [p.way(k, w, (2.6, 13.4), (9.6, 6.4)) for k, w in ((0x2C323E, 4.2), (0xB4BECC, 2.4), (0xF0F4F8, .8))]; p.disc(11, 5, 4.3, (0xF0F4F8, 0x8C98AA), 0x2C323E, .9); c = p.c; c.save(); c.set_operator(cairo.OPERATOR_CLEAR); c.translate(11, 5); c.rotate(-math.pi / 4); c.rectangle(.2, -1.5, 6, 3); c.fill(); c.restore()
    p = pic('OTHER', N, N); p.body(1, 5.4, 14, 9.6, 1, (0xF0C070, 0xC08030, 0x8A5418), 0x3A2408, 0xFFE8B8); p.poly([(2.6, 1.6), (13.4, 1.6), (15.4, 6), (.6, 6)], (0xFFE0A0, 0xD89848), 0x3A2408, .9); p.box(0xFFF4DC, 6.6, 2.2, 2.8, 7)
    p = pic('BIZ', N, N); p.body(0, 0, 16, 16, 1, (0xFFFFFF, 0xD8DEE8), 0x343A46, None); [p.box(k, x, 14 - h, 3, h) for x, h, k in ((2, 5, (0x80B8F8, 0x2860B8)), (6.4, 8, (0x80D890, 0x207838)), (10.8, 11, (0xF8A090, 0xB03020)))]
    p = pic('DEMO', N, N); p.body(0, 1, 16, 14, 1.4, (0x101828, 0x283860), 0x080C14, None); [p.box(k, 1, 3 + 2 * i, 14, 2) for i, k in enumerate((0xF04838, 0xF89030, 0xF8E048, 0x48C868, 0x4890F0))]; p.disc(11, 5.4, 2.8, (0xFFFFFF, 0x98A2B2), 0x20242C, .7)
    p = pic('DISK', N, N); p.body(.5, .5, 15, 15, 1.2, (0x6898E0, 0x2C58A8, 0x1C3C78), 0x101C38, 0xC0D8FF, .7); p.box((0xF0F4F8, 0xA0AABA), 4, 1, 8, 5); p.box(0x1C3C78, 8.8, 1.8, 2, 3.4); p.box((0xFFFFFF, 0xD8DEE8), 3, 8, 10, 7); [p.box(0x98A2B2, 4.4, y, 7.2, .9) for y in (10, 12.4)]
    p = pic('MAG', N, N); p.poly([(8, 3), (15.4, 1.4), (15.4, 13.4), (8, 15)], (0xFFFFFF, 0xD0D6E0), 0x343A46, .9); p.poly([(8, 3), (.6, 1.4), (.6, 13.4), (8, 15)], (0xF0F2F8, 0xBCC4D2), 0x343A46, .9); p.poly([(2, 3.6), (6.6, 4.6), (6.6, 8.4), (2, 7.4)], 0xE84838); [p.way(0x98A2B2, .9, (2.2, 9.4 + 2 * i), (6.4, 10.3 + 2 * i)) for i in range(2)]; [p.way(0x98A2B2, .9, (9.6, 5.4 + 2 * i), (13.8, 4.5 + 2 * i)) for i in range(5)]
    photo(pic('PHOTO', N, N))
    p = pic('NOTE', N, N); note(p, 3.4, 13, 1.14, 0x10203C); note(p, 3.2, 12.8, 1.1, 0x4888E0)
    p = pic('CHIP', N, N); [p.box(0xB8C2D0, *(q)) for i in range(4) for q in ((3 + 2.8 * i, 0, 1.4, 16), (0, 3 + 2.8 * i, 16, 1.4))]; p.body(2, 2, 12, 12, 1, (0x508860, 0x205838), 0x0C2414, 0xB0F0C0, .5); p.body(5, 5, 6, 6, .6, COAL, 0x14161C, None)
def deeds():                                                    # and what the buttons do
    p = pic('INSTALL', N, N); p.poly([(.6, 9), (3, 9), (4, 11.4), (12, 11.4), (13, 9), (15.4, 9), (15.4, 15.4), (.6, 15.4)], (0xE8ECF2, 0x98A2B2, 0x68738A), 0x20242C, .9); arrow(p, LEAF, 8, 5.4, 0, 1, 5.6)
    arrow(pic('UPGRADE', N, N), GOLD, 8, 7.6, 0, -1, 7.2, 0x5A3808)
    arrow(pic('UP', N, N), BLUE, 8, 7.6, 0, -1, 7.2, 0x10284C); arrow(pic('NEXT', N, N), BLUE, 8.2, 8, 1, 0, 7.2, 0x10284C); arrow(pic('BACK', N, N), BLUE, 7.8, 8, -1, 0, 7.2, 0x10284C)
    p = pic('REMOVE', N, N); p.poly([(2.4, 4.4), (13.6, 4.4), (12.4, 15.4), (3.6, 15.4)], (0xD8DEE8, 0x8C98AA), 0x20242C, .9); [p.way(0x4A5262, 1, (x, 6.6), (8 + (x - 8) * .84, 13.4)) for x in (5.2, 8, 10.8)]; p.body(1, 2, 14, 3, .9, (0xF0F4F8, 0xA0AABA), 0x20242C, None); p.way(0x20242C, 1.1, (6, 1.8), (6, .8), (10, .8), (10, 1.8))
    p = pic('OPEN', N, N); p.body(0, 1, 16, 14, 1, (0xF4F6FA, 0xC8D0DC), 0x20242C, None); p.box((0x98B8E8, 0x4878C0), 1, 2, 14, 2.6); p.poly([(6, 6.2), (11.4, 9.6), (6, 13)], LEAF, 0x184820, .8)
    p = pic('REFRESH', N, N); c = p.c
    for k, w in ((0x10284C, 3.8), (0x4C98F0, 2.2)): [(c.new_path(), c.arc(8, 8, 5.4, a, a + 2.1), p.paint(None, line=k, lw=w)) for a in (-2.9, .24)]
    for a in (-.8, 2.34): x, y = 8 + 5.4 * math.cos(a), 8 + 5.4 * math.sin(a); dx, dy = -math.sin(a), math.cos(a); p.poly([(x + dx * 4.2, y + dy * 4.2), (x + dy * 3.7, y - dx * 3.7), (x - dy * 3.7, y + dx * 3.7)], 0x4C98F0, 0x10284C, .8)
    lens(pic('FIND', N, N), 6.4, 6.4, 4.7)
    tick(pic('GO', N, N), 0x48C868, 0x104820, 2.4, 3, 11); cross(pic('CANCEL', N, N), 0xF05848, 0x501010, 3.4, 3.4, 9.2)
    p = pic('STOP', N, N); a = 7.4; p.poly([(8 + a * math.cos(t), 8 + a * math.sin(t)) for t in [math.pi / 8 + i * math.pi / 4 for i in range(8)]], RED, 0x501010); p.box(0xFFFFFF, 4, 6.8, 8, 2.4)
    p = pic('ADD', N, N); [p.way(k, w, *q) for k, w in ((0x104820, 5), (0x48C868, 3)) for q in (((8, 2.8), (8, 13.2)), ((2.8, 8), (13.2, 8)))]; p.box(0xC0F4C8, 7, 2.2, 1, 4.4)
    p = pic('UNDO', N, N); [p.way(k, w, (5, 5), (17, 2.4), (16.6, 14.6), (6, 13.6), curve=True) for k, w in ((0x5A3808, 4.2), (0xF6B530, 2.4))]; p.poly([(.6, 5.8), (7.2, 1), (7, 10)], (0xFFE088, 0xE09820), 0x5A3808, .9)
    p = pic('WHERE', N, N); p.body(0, 1.4, 16, 13.2, 1, (0xE8ECF2, 0xA8B2C2, 0x7A8698), 0x20242C); p.body(2, 4, 12, 8.4, .6, (0xD0D6E0, 0x98A2B2), 0x4A5262, None); p.box(0x343A46, 5.6, 7.2, 4.8, 1.8)
    p = pic('PASTE', N, N); p.body(1, 1.6, 12, 14, 1, (0xD8A058, 0x986020), 0x3A2408, None); p.body(4, .2, 6, 3.4, .8, (0xF0F4F8, 0x98A2B2), 0x20242C, None); sheet(p, 4.6, 5, 10, 11)
    p = pic('KEEP', N, N); p.poly([(8, .7), (14.8, 3), (14, 10), (8, 15.4), (2, 10), (1.2, 3)], (0x90D0A0, 0x309050, 0x186838), 0x0C3018, .9); tick(p, 0xFFFFFF, 0x186838, 5, 5, 6, 1.6)
def marks():                                                    # in front of a line of the list
    p = pic('M_HAVE', 12, 12); tick(p, 0x38B860, 0x104820, 2, 2.4, 8, 1.9); arrow(pic('M_NEWER', 12, 12), GOLD, 6, 5.7, 0, -1, 5.3, 0x5A3808); p = pic('M_HAND', 12, 12); p.disc(6, 6, 3.6, (0x90E0A0, 0x309050), 0x104820, .9)
def palette(px, n):                                            # the middle of each group of colours that belong together, on steps that 65,536 colours have too
    rng = np.random.RandomState(4); lab = px * [.9, 1.1, .8]; c = [lab[0]]
    d = ((lab - c[0]) ** 2).sum(1)
    for _ in range(n - 1): c.append(lab[d.argmax() if _ % 2 else rng.choice(len(lab), p=d / d.sum())]); d = np.minimum(d, ((lab - c[-1]) ** 2).sum(1))
    c = np.array(c)
    for _ in range(40):
        k = ((lab[:, None] - c) ** 2).sum(2).argmin(1); c = np.array([lab[k == i].mean(0) if (k == i).any() else c[i] for i in range(n)])
    return (np.round(c / [.9, 1.1, .8] / 8) * 8).clip(0, 248).astype(int)
def main():
    kinds(); deeds(); marks(); im = {n: p.small() for n, p in P.items()}; px = np.concatenate([a[a[..., 3] > 90][:, :3] for a in im.values()]); pal = palette(px, COLOURS); pal = pal[np.lexsort(pal.T)]
    o = ['/* made by tools/mkpics.py - change the pictures there */', '#define ARTS %d' % COLOURS, 'static const u32 ART[ARTS] = {%s};' % ', '.join('0x%06X' % (r << 16 | g << 8 | b) for r, g, b in pal)]; out = {}
    for n, a in im.items():
        k = (((a[..., None, :3] - pal) * [.9, 1.1, .8]) ** 2).sum(-1).argmin(-1); al = np.round(a[..., 3] / 85).astype(int); b = out[n] = (al << 6 | np.where(al, k, 0))
        o.append('static const u8 I_%s[] = {%d, %d, %s};' % (n, a.shape[1], a.shape[0], ','.join(map(str, b.ravel()))))
    open(sys.argv[1], 'w').write('\n'.join(o) + '\n')
    if len(sys.argv) > 2:
        W = 260; im = Image.new('RGB', (W, 240)); y = 0
        for bg in ((0xAA,) * 3, (0x20, 0x28, 0x30)):
            im.paste(bg, (0, y, W, y + 120)); x, yy = 4, y + 4
            for n, b in out.items():
                f = ((b >> 6) / 3)[..., None]; c = pal[b & 63] * f + np.array(bg) * (1 - f)
                if x + b.shape[1] > W: x = 4; yy += 22 if yy > y + 8 else 34
                im.paste(Image.fromarray(c.astype(np.uint8)), (x, yy)); x += b.shape[1] + 6
            y += 120
        im.resize((W * 4, 960), 0).save(sys.argv[2])
if __name__ == '__main__': main()
