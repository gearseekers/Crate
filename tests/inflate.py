#!/usr/bin/env python3
# Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE.
"""inflate.c against zlib: every level and strategy, stored and packed blocks mixed, damaged files. usage: inflate.py"""
import zlib, gzip, random, subprocess, os, struct
H = os.path.dirname(os.path.abspath(__file__)); random.seed(5); B = '/tmp/inflate-test'
open(B + '.c', 'w').write('''#include "core.h"
#include <stdio.h>
static int out_(void *u, const u8 *p, u32 n) { return fwrite(p, 1, n, u) == n; }
int main(int c, char **v) { int i, bad = 0; char o[300]; for (i = 1; i < c; i++) { File *f = f_open(v[i], 'r'); FILE *w; int ok; sprintf(o, "%s.out", v[i]); w = fopen(o, "wb"); ok = gunzip(f, out_, w); fclose(w); f_close(f); if (!ok) remove(o); bad += !ok; } return bad > 0; }
''')
subprocess.run(['gcc', '-g', '-fsanitize=address,undefined', '-fno-sanitize=shift,alignment', '-w', '-I', H + '/../src', '-o', B, B + '.c'] + [f'{H}/../src/{x}.c' for x in ('inflate', 'rt_host', 'rt_common')], check=True)
text = open(H + '/../ReadMe.txt', 'rb').read() * 6; D = [b'', b'a', b'a' * 100000, text, random.randbytes(70000), text + random.randbytes(40000) + text, bytes(random.choice(b'ab') for _ in range(50000)), bytes(range(256)) * 300, random.randbytes(32768) * 3]
T = '/tmp/inflate-files'; os.makedirs(T, exist_ok=True); W = []
def put(raw, d): n = f'{T}/{len(W)}.gz'; open(n, 'wb').write(b'\x1f\x8b\x08\0\0\0\0\0\0\3' + raw + struct.pack('<II', zlib.crc32(d), len(d) & 0xffffffff)); W.append((n, d))
for d in D:
    for lv in (0, 1, 6, 9):
        for st in (0, zlib.Z_FILTERED, zlib.Z_HUFFMAN_ONLY, zlib.Z_RLE, zlib.Z_FIXED):
            c = zlib.compressobj(lv, 8, -15, 9, st); put(c.compress(d) + c.flush(), d)
for i in range(300):
    c = zlib.compressobj(random.randrange(1, 10), 8, -15, 9, random.choice((0, 2, 4))); d = r = b''      # flushes make empty stored blocks, at any bit
    for _ in range(random.randrange(1, 12)):
        x = random.choice((text, D[4], D[6])); a = random.randrange(len(x)); x = x[a:a + random.choice((1, 3, 200, 20000))]; d += x; r += c.compress(x) + c.flush(random.choice((zlib.Z_SYNC_FLUSH, zlib.Z_FULL_FLUSH, zlib.Z_NO_FLUSH, zlib.Z_BLOCK)))
    put(r + c.flush(), d)
r = subprocess.run([B] + [n for n, _ in W], capture_output=True, text=True); assert not r.stderr, r.stderr[:2000]
bad = [n for n, d in W if not os.path.exists(n + '.out') or open(n + '.out', 'rb').read() != d]; print(f'{len(W)} files, {len(bad)} wrong', bad[:5]); assert not bad
X = []
for i in range(1500):
    z = bytearray(open(random.choice(W)[0], 'rb').read()); 
    for _ in range(random.randrange(1, 4)): z[random.randrange(10, len(z))] ^= 1 << random.randrange(8)
    if i % 4 == 0: z = z[:random.randrange(5, len(z))]
    n = f'{T}/bad{i}.gz'; open(n, 'wb').write(z); X.append(n)
r = subprocess.run([B] + X, capture_output=True, text=True); assert not r.stderr, r.stderr[:2000]
ok = 0
for n in X:
    try: want = gzip.decompress(open(n, 'rb').read())
    except Exception: want = None
    got = open(n + '.out', 'rb').read() if os.path.exists(n + '.out') else None; assert got is None or want is None or got == want, n; ok += got is None
print(f'1500 damaged files: {ok} refused, no memory touched that was not ours')
