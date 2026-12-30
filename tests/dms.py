# Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE.
"""Makes .dms files in every packing method, for tests: pack(image, mode) -> bytes. Checked against xDMS."""
import struct, random
def crc(d):
    c = 0
    for b in d:
        c ^= b
        for _ in range(8): c = c >> 1 ^ 0xA001 if c & 1 else c >> 1
    return c
class Bits:
    def __init__(s): s.v = 0; s.n = 0
    def put(s, v, n): s.v = s.v << n | v & (1 << n) - 1; s.n += n
    def done(s): p = -s.n % 8; return (s.v << p).to_bytes((s.n + p) // 8, 'big') + b'\0\0\0\0'
LEN = [3] + [4] * 3 + [5] * 8 + [6] * 12 + [7] * 24 + [8] * 16
CODE = []; _c = 0; _l = 3
for l in LEN: _c <<= l - _l; _l = l; CODE.append(_c); _c += 1
def rle(d):
    o = bytearray(); i = 0
    while i < len(d):
        j = i
        while j < len(d) and d[j] == d[i] and j - i < 60000: j += 1
        n = j - i
        if n > 254: o += bytes([0x90, 255, d[i], n >> 8, n & 255])
        elif n > 3: o += bytes([0x90, n, d[i]])
        else: o += b''.join(b'\x90\0' if b == 0x90 else bytes([b]) for b in d[i:j])
        i = j
    return bytes(o)
N, T = 314, 627
class Tree:
    def __init__(s):
        s.f = [1] * N + [0] * (T - N) + [0xffff]; s.s = [i + T for i in range(N)] + [0] * (T - N); s.p = [0] * (T + N)
        for i in range(N): s.p[i + T] = i
        i = 0
        for j in range(N, T): s.f[j] = s.f[i] + s.f[i + 1]; s.s[j] = i; s.p[i] = s.p[i + 1] = j; i += 2
        s.p[T - 1] = 0
    def code(s, c, b):
        k = s.p[c + T]; o = []
        while k != T - 1: o.append(k & 1); k = s.p[k]      # son[] and son[]+1: the pair starts on an even number
        for x in reversed(o): b.put(x, 1)
        s.up(c)
    def up(s, c):
        if s.f[T - 1] == 0x8000: s.again()
        c = s.p[c + T]
        while True:
            s.f[c] += 1; k = s.f[c]; l = c + 1
            if k > s.f[l]:
                while k > s.f[l + 1]: l += 1
                s.f[c] = s.f[l]; s.f[l] = k; i = s.s[c]; s.p[i] = l
                if i < T: s.p[i + 1] = l
                j = s.s[l]; s.s[l] = i; s.p[j] = c
                if j < T: s.p[j + 1] = c
                s.s[c] = j; c = l
            c = s.p[c]
            if not c: return
    def again(s):
        j = 0
        for i in range(T):
            if s.s[i] >= T: s.f[j] = (s.f[i] + 1) // 2; s.s[j] = s.s[i]; j += 1
        i = 0
        for j in range(N, T):
            f = s.f[i] + s.f[i + 1]; k = j - 1
            while f < s.f[k]: k -= 1
            k += 1; s.f[k + 1:j + 1] = s.f[k:j]; s.f[k] = f; s.s[k + 1:j + 1] = s.s[k:j]; s.s[k] = i; i += 2
        for i in range(T):
            k = s.s[i]; s.p[k] = i
            if k < T: s.p[k + 1] = i
class Win:
    def __init__(s): s.t = bytearray(16384); s.at = {2: 251, 3: 0x3fbe, 4: 0x3fc4}; s.tree = None
def lz(d, mode, w):
    b = Bits(); m = 255 if mode == 2 else 16383; at = w.at[mode]; i = 0; far = 255 if mode == 2 else 8000; big = 5 if mode == 2 else 60; R = random.Random(len(d))
    if mode == 4 and not w.tree: w.tree = Tree()
    def pos(p): b.put(CODE[p >> 8], LEN[p >> 8]); b.put(p, 8)
    while i < len(d):
        best = 0; bd = 0
        for p in {0, 1, 2, 3, R.randrange(far), R.randrange(far), R.randrange(200)}:
            n = 0
            while n < big and i + n < len(d) and (d[i + n - p - 1] if n > p else w.t[at + n - p - 1 & m]) == d[i + n]: n += 1
            if n > best: best, bd = n, p
        if best >= 3:
            if mode == 2: b.put(0, 1); b.put(best - 2, 2); b.put(bd, 8)
            elif mode == 3: b.put(0, 1); b.put(CODE[best - 3], LEN[best - 3]); pos(bd)
            else: w.tree.code(best + 253, b); pos(bd)
        else:
            best = 1
            if mode == 4: w.tree.code(d[i], b)
            else: b.put(1, 1); b.put(d[i], 8)
        for k in range(best): w.t[at & m] = d[i + k]; at += 1
        i += best
    w.at[mode] = at + {2: 5, 3: 66, 4: 60}[mode] & m
    return b.done()
def pack(img, mode, flag=1, info=0, banner=True):
    n = 11264 * (len(img) // 901120); w = Win(); o = b''
    def track(no, d, md, fl):
        mid = d if md == 0 else rle(d); p = mid if md < 2 else lz(mid, md, w)
        h = b'TR' + struct.pack('>HHHHHBBHH', no, 0, len(p), len(mid), len(d), fl, md, sum(d) & 65535, crc(p)); return h + struct.pack('>H', crc(h)) + p
    if banner: o += track(0xffff, b'Greetings from the test\n' * 20, 0, 1)
    for t in range(80):
        d = img[t * n:t * n + n]; md = mode if isinstance(mode, int) else mode[t % len(mode)]; o += track(t, d, md, flag)
        if not flag & 1: w = Win()
    h = struct.pack('>IHHIHHII', 0, 0, info, 0, 0, 79, len(o), len(img)) + b'\0' * 18 + struct.pack('>HHHH', 203, 0, 1, 1 if not isinstance(mode, int) else mode)
    h = h[:50].ljust(50, b'\0'); return b'DMS!' + h + struct.pack('>H', crc(h)) + o
