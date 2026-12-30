#!/usr/bin/env python3
# Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE.
"""The other languages of Crate. lang/<name>.txt has one translation per line, in the order of lang/english.txt.
    lang.py english        writes lang/english.txt anew from the sources (keep the translations in step: lang.py merge does)
    lang.py merge          after the English texts changed: moves every translation along, new texts become empty lines
    lang.py check          says what is wrong or missing
    lang.py <file>         writes Crate.languages
Leading and trailing spaces and line breaks are not in these files; they are put back here. An empty line stays English."""
import re, struct, sys, os, glob
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import strings
D = os.path.dirname(os.path.abspath(__file__)) + '/../lang'
NAMES = {'deutsch': 'Deutsch', 'français': 'Français', 'italiano': 'Italiano', 'español': 'Español', 'polski': 'Polski', 'svenska': 'Svenska', 'nederlands': 'Nederlands', 'dansk': 'Dansk', 'norsk': 'Norsk', 'suomi': 'Suomi', 'português': 'Português'}
SET = {'polski': 'iso8859-2'}
SKIP = {'%40saminet:', '\r%40s\raminet: ', 'https://', 'aminet', 'aminet: ', '%s%u found%s.', '%u x %u, %u KB  %s'}
def core(t): m = re.match(r'([\x01\s]*)(.*?)(\s*)$', t, re.S); return m[1], m[2], m[3]
def english():
    o = {}
    for t in strings.find():
        c = core(t)[1]
        if c not in SKIP and t not in SKIP and not c.startswith('Deutsch, Fran') and 'aminet:' != c[-7:]: o.setdefault(c, []).append(t)
    return o
esc = lambda s: s.replace('\\', '\\\\').replace('\n', '\\n'); une = lambda s: re.sub(r'\\(.)', lambda m: '\n' if m[1] == 'n' else m[1], s)
def read(n):
    o = []
    for l in open(f'{D}/{n}.txt', encoding='utf-8').read().rstrip('\n').split('\n'):
        if re.fullmatch(r'#\d+', l):
            if int(l[1:]) != len(o): print(f'{n}: {l} comes after {len(o)} lines')
        else: o.append(une(l))
    return o
def write(n, L):
    with open(f'{D}/{n}.txt', 'w', encoding='utf-8') as f:
        for i, l in enumerate(L): f.write((f'#{i}\n' if i % 50 == 0 else '') + esc(l) + '\n')
spec = lambda s: re.findall(r'%[-0-9]*[sducx%]', s)
def fnv(b):
    h = 2166136261
    for c in b: h = (h ^ c) * 16777619 & 0xffffffff
    return h
def langs(): return [n for n in NAMES if os.path.exists(f'{D}/{n}.txt')]
def check(quiet=0):
    E = read('english'); bad = 0; now = list(english())
    if E != now: print('lang/english.txt is not what the sources say: run lang.py merge'); bad += 1
    for n in langs():
        L = read(n); miss = 0
        if len(L) != len(E): print(f'{n}: {len(L)} lines, not {len(E)}'); bad += 1; continue
        for i, (e, t) in enumerate(zip(E, L)):
            if not t: miss += 1; continue
            if spec(e) != spec(t): print(f'{n} {i}: {spec(e)} {spec(t)}\n   {e!r}\n   {t!r}'); bad += 1
            if t != t.strip() and not (n == 'français' and re.match(r' : \S', t) and t == t.rstrip()): print(f'{n} {i}: spaces at the end: {t!r}'); bad += 1
            for w in ('FORCE', 'INSTALLER', 'S:User-Startup', 'crate install', 'crate update', 'crate adopt', 'crate forget', '(404)', 'aminet:', 'crateapp.xyz', 'crate report', '<package>', '<drawer>', '<name>', 'github.com'):
                if (w in e) != (w in t) and not (w[0] == '<' and '<' in t): print(f'{n} {i}: {w} is gone: {t!r}'); bad += 1
            if e.count('|') != t.count('|'): print(f'{n} {i}: | is not the same: {t!r}'); bad += 1
            try: t.encode(SET.get(n, 'latin1'))
            except UnicodeEncodeError as x: print(f'{n} {i}: {x.object[x.start]!r} cannot be written: {t!r}'); bad += 1
        if not quiet: print(f'{n}: {len(E) - miss} of {len(E)}')
    return bad
def build(out):
    E = english(); names = langs(); head = b'CRLANG1\n' + struct.pack('>H', len(names)); at = len(head) + 52 * len(names); body = b''
    for n in names:
        L = read(n); K = read('english'); ent = {}; cs = SET.get(n, 'latin1')
        for e, t in zip(K, L):
            for full in E.get(e, []) if t else []:
                a, _, z = core(full); h = fnv(full.encode('latin1')); assert ent.get(h, full) == full or ent[h][0] == full, 'two texts with one hash'; ent[h] = (full, (a + t + z).encode(cs) + b'\0')
        tab = b''; txt = b''
        for h in sorted(ent): tab += struct.pack('>II', h, len(txt)); txt += ent[h][1]
        blk = tab + txt; blk += b'\0' * (-len(blk) % 4)
        head += n.encode('latin1').ljust(20, b'\0') + NAMES[n].encode('latin1').ljust(20, b'\0') + struct.pack('>III', at + len(body), len(ent), len(blk)); body += blk
    open(out, 'wb').write(head + body); print(f'{len(names)} languages, {len(head + body)} bytes')
if __name__ == '__main__':
    a = sys.argv[1]
    if a == 'english': write('english', list(english()))
    elif a == 'merge':
        K = read('english'); N = list(english())
        for n in langs(): d = dict(zip(K, read(n))); write(n, [d.get(k, '') for k in N])
        write('english', N); print(len(N), 'texts')
    elif a == 'check': sys.exit(bool(check()))
    else:
        if check(1): sys.exit(1)
        build(a)
