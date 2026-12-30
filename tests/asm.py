#!/usr/bin/env python3
# Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE.
"""The assembly parts (field.S, sha256.S, sha512.S) against Python, on an emulated 68000. usage: asm.py (after make)"""
import machine68k as M, subprocess, random, os, sys, hashlib
HERE = os.path.dirname(os.path.abspath(__file__)); B = HERE + '/../build/crate/'
P = 2**255 - 19; R = M.Register; random.seed(int(sys.argv[1]) if len(sys.argv) > 1 else 1)
def code(o):
    subprocess.run(['m68k-linux-gnu-ld', '-q', '-Ttext=0x1000', '-e', '0x1000', '-o', '/tmp/asm.elf', B + o], check=True); subprocess.run(['m68k-linux-gnu-objcopy', '-O', 'binary', '/tmp/asm.elf', '/tmp/asm.bin'], check=True)
    s = {l.split()[2]: int(l.split()[0], 16) for l in subprocess.run(['m68k-linux-gnu-nm', '/tmp/asm.elf'], capture_output=True, text=True).stdout.splitlines()}
    return open('/tmp/asm.bin', 'rb').read(), s
m = M.Machine(M.CPUType.M68000, 1024)
KEEP = [R.D2, R.D3, R.D4, R.D5, R.D6, R.D7, R.A2, R.A3, R.A4, R.A5, R.A6]
def call(a, *v):                    # returns the cycles it took
    m.mem.w16(0xf000, 0x60fe); m.mem.w32(0x20000, 0xf000)
    for i, x in enumerate(v): m.mem.w32(0x20004 + 4 * i, x)
    for i, r in enumerate(KEEP): m.cpu.w_reg(r, 0x11110000 + i)
    m.cpu.w_sr(0x2700); m.cpu.w_reg(R.A7, 0x20000); m.cpu.w_pc(a); n = 0
    while m.cpu.r_pc() != 0xf000: n += m.execute(200).cycles; assert n < 5000000, 'it does not end'
    assert [m.cpu.r_reg(r) for r in KEEP] == [0x11110000 + i for i in range(11)] and m.cpu.r_reg(R.A7) == 0x20004, 'a register was not put back'
    return n
limbs = lambda n: b''.join((n >> 16 * i & 0xffff).to_bytes(2, 'big') for i in range(16)); num = lambda b: sum(int.from_bytes(b[2 * i:2 * i + 2], 'big') << 16 * i for i in range(16))
def field():
    b, s = code('field.o'); m.mem.w_block(0x1000, b); C = {'mul': [], 'sqr': []}
    E = [0, 1, 2, 18, 19, 37, 38, 39, P - 1, P, P + 1, 2 * P - 1, 2 * P, 2 * P + 1, 2**256 - 1, 2**256 - 38, 2**256 - 39, 2**255, 2**128 - 1, 2**256 - 2**128]
    for i in range(1200):
        x, y = (E[i // 20], E[i % 20]) if i < 400 else [random.choice((random.getrandbits(256), random.getrandbits(256) | (2**200 - 1) << 40, 2**256 - 1 - random.getrandbits(random.randrange(1, 200)))) for _ in 'xy']
        m.mem.w_block(0x30000, limbs(x)); m.mem.w_block(0x30040, limbs(y)); o = random.choice((0x30080, 0x30000, 0x30040))
        C['mul'].append(call(s['fe_mul'], o, 0x30000, 0x30040)); r = num(m.mem.r_block(o, 32)); assert r % P == x * y % P, (hex(x), hex(y), hex(r))
        m.mem.w_block(0x30000, limbs(x)); C['sqr'].append(call(s['fe_sqr'], o, 0x30000)); r = num(m.mem.r_block(o, 32)); assert r % P == x * x % P, ('sqr', hex(x), hex(r))
    print('field.S: 2400 fine;', ', '.join(f'{k} {sum(v) // len(v)} cycles' for k, v in C.items()))
def sha(o, f, init, block, w):
    b, s = code(o); m.mem.w_block(0x1000, b); C = []
    for i in range(60):
        d = random.randbytes(random.choice((0, 3, block - 17, block - 8, block - 1, block, 3 * block + 5, 700))); at = 0x30100 + (i & 1); l = 8 if block == 64 else 16
        p = d + b'\x80'; p += b'\0' * (-(len(p) + l) % block) + (8 * len(d)).to_bytes(l, 'big'); m.mem.w_block(0x30000, b''.join(x.to_bytes(w, 'big') for x in init)); m.mem.w_block(at, p)
        for j in range(0, len(p), block): C.append(call(s[f], 0x30000, at + j))
        assert m.mem.r_block(0x30000, 8 * w) == (hashlib.sha256 if w == 4 else hashlib.sha512)(d).digest(), (o, len(d), i & 1)
    c = sum(C) / len(C); print(f'{o[:-2]}.S: {len(C)} blocks fine; {c:.0f} cycles each, {7090 / c * block:.1f} KB a second on a 7 MHz 68000')
field()
sha('sha256.o', 'sha256_blk', [0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19], 64, 4)
if os.path.exists(B + 'sha512.o'): sha('sha512.o', 'sha512_blk', [0x6a09e667f3bcc908,0xbb67ae8584caa73b,0x3c6ef372fe94f82b,0xa54ff53a5f1d36f1,0x510e527fade682d1,0x9b05688c2b3e6c1f,0x1f83d9abfb41bd6b,0x5be0cd19137e2179], 128, 8)
