#!/usr/bin/env python3
# Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE.
"""Turn a fully linked m68k ELF (ld -q, base 0) into an AmigaDOS hunk executable:
   hunk 0 = code+constants+data, hunk 1 = BSS."""
import struct, sys
src, dst = sys.argv[1:3]
d = open(src, 'rb').read()
assert d[:6] == b'\x7fELF\x01\x02' and struct.unpack('>H', d[18:20])[0] == 4, 'not a big-endian m68k ELF'
shoff, = struct.unpack('>I', d[32:36]); n, sx = struct.unpack('>HH', d[48:52])
S = [list(struct.unpack('>10I', d[shoff+40*i:shoff+40*i+40])) for i in range(n)]
st = d[S[sx][4]:S[sx][4]+S[sx][5]]
name = lambda s: st[s[0]:st.index(b'\0', s[0])].decode()
by = {name(s): s for s in S}
prog, bss = by['.prog'], by['.bss']
for s in S:
    if s[2] & 2 and s[5] and name(s) not in ('.prog', '.bss'): sys.exit('stray section ' + name(s))
assert prog[3] == 0
code = bytearray(d[prog[4]:prog[4]+prog[5]]); code += b'\0' * (-len(code) % 4)
b0, blen = bss[3], (bss[5] + 3) // 4
assert b0 >= len(code)
rel = {0: [], 1: []}
for s in S:
    if s[1] != 4 or name(s) != '.rela.prog': continue
    sy = S[s[6]]
    for i in range(0, s[5], 12):
        off, info, add = struct.unpack('>IIi', d[s[4]+i:s[4]+i+12])
        t, si = info & 255, info >> 8
        val = struct.unpack('>I', d[sy[4]+16*si+4:sy[4]+16*si+8])[0] + add
        inb = val >= b0
        if t == 1:                                  # R_68K_32
            assert struct.unpack('>I', code[off:off+4])[0] == val & 0xffffffff
            if inb: code[off:off+4] = struct.pack('>I', val - b0)
            rel[int(inb)].append(off)
        elif t in (4, 5, 6):                        # PC-relative: fine inside hunk 0 only
            if inb: sys.exit('PC-relative reference into BSS')
        elif t: sys.exit(f'unsupported relocation {t}')
w = lambda *a: struct.pack('>%dI' % len(a), *a)
o = w(0x3F3, 0, 2, 0, 1, len(code)//4, blen) + w(0x3E9, len(code)//4) + code
if rel[0] or rel[1]:
    o += w(0x3EC)
    for h in (0, 1):
        if rel[h]: o += w(len(rel[h]), h, *rel[h])
    o += w(0)
o += w(0x3F2) + w(0x3EB, blen) + w(0x3F2)
open(dst, 'wb').write(o)
print(f'{dst}: {len(o)} bytes, {len(rel[0])+len(rel[1])} relocs, {blen*4} bss')
