#!/usr/bin/env python3
# Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE.
"""Every text of Crate that a person gets to see, for the translations. strings.py [list] prints them; lang.py uses find()."""
import re, sys, os, glob
SRC = os.path.dirname(os.path.abspath(__file__)) + '/../src'
SKIP = {'demo.h', 'stubs.h', 'rt_host.c', 'tlstab.h', 'crateimg.h'}
# functions and macros whose texts are translated: which argument holds it (0 = first), -1 = any argument
CALLS = {'out': 0, 'say_put': 0, 'err': 0, 'ask': 0, 'T': 0, 'FAILW': 0, 'BAD': 0, 'center': 0, 'no': 1, 'fail': 1, 'LEFT': 1, 'RIGHT': 1, 'bad': 1}
D = {}
def defs():
    t = open(f'{SRC}/app.h').read()
    for m in re.finditer(r'#define (\w+) ("(?:[^"\\]|\\.)*")\s*$|#define (\w+) ("(?:[^"\\]|\\.)*")\s', t, re.M): D[m[1] or m[3]] = m[2] or m[4]
    D['GS_URL'] = '"http://repo.crateapp.xyz"'
def toks(s):
    """literals joined with the macros between them -> [(start, end, text)]"""
    out = []; i = 0; pat = re.compile(r'"(?:[^"\\]|\\.)*"|\b(?:' + '|'.join(D) + r')\b|\'(?:[^\'\\]|\\.)*\'|/\*.*?\*/|//[^\n]*', re.S); cur = None
    for m in pat.finditer(s):
        t = m[0]
        if t[0] in "'/": continue
        lit = t if t[0] == '"' else D[t]; gap = s[cur[1]:m.start()] if cur else None
        if cur and re.fullmatch(r'\s*', gap): cur[1] = m.end(); cur[2] += lit[1:-1]
        else:
            if cur: out.append(cur)
            cur = [m.start(), m.end(), lit[1:-1], t[0] == '"']
        if t[0] == '"': cur[3] = True
    if cur: out.append(cur)
    return [x for x in out if x[3]]
def args(s, i):
    """s[i] is just after '(': the arguments as (start, end)"""
    d = 1; a = [i]; o = []; q = None
    while i < len(s):
        c = s[i]
        if q: 
            if c == '\\': i += 1
            elif c == q: q = None
        elif s.startswith('/*', i): i = s.index('*/', i) + 1
        elif c in '"\'': q = c
        elif c in '([{': d += 1
        elif c in ')]}':
            d -= 1
            if not d: o.append((a[-1], i)); return o
        elif c == ',' and d == 1: o.append((a[-1], i)); a.append(i + 1)
        i += 1
    return o
def un(s): return s.encode('latin1').decode('unicode_escape').encode('latin1').decode('latin1')
# lists of texts that are translated where they are shown: file, how the statement begins, which ones to leave
TABLES = [('gui.c', 'TOPS[] = {', 1), ('gui.c', 'MI[NMI] = {', 0), ('gui.c', 'MT[3] = {', 0), ('gui.c', 'LB[6] = {', 0), ('gui.c', 'HT[6] = {', 0), ('found.c', 'H[4] = {', 0)]
EXTRA = {**{c: 'the package lists' for c in ('Audio', 'Datatypes', 'Emulation', 'Input', 'Libraries', 'Network', 'System')}, '(y/N)': 'rt_amiga.c', 'Other': 'gui.c', 'damaged': 'plan.c', 'in a newer format than Crate knows': 'plan.c', 'recipe': 'plan.c'}
def find():
    if not D: defs()
    r = {}
    for f, start, odd in TABLES:
        s = open(f'{SRC}/{f}', encoding='latin1').read(); i = s.index(start); j = s.index(';', i)
        for x in toks(s[i:j]):
            t = un(x[2])
            if t != 'Crate' and re.search('[A-Z][a-z]|[a-z] ', t): r.setdefault(t, []).append(f)
    for t, f in EXTRA.items(): r.setdefault(t, []).append(f)
    for f in sorted(glob.glob(f'{SRC}/*.c')):
        b = os.path.basename(f)
        if b in SKIP: continue
        s = open(f, encoding='latin1').read(); s = re.sub(r'#ifdef FAULTS.*?#(else|endif)', lambda m: '\n' * m[0].count('\n'), s, flags=re.S)
        for m in re.finditer(r'(?<![\w.>])(' + '|'.join(CALLS) + r')\(', s):
            line = s.count('\n', 0, m.start()) + 1
            if re.search(r'#define\s*$', s[max(0, m.start() - 9):m.start()]): continue
            A = args(s, m.end()); k = CALLS[m[1]]
            if len(A) <= k: continue
            for x in toks(s[A[k][0]:A[k][1]]):
                t = un(x[2])
                if re.search('[A-Za-z]{2}', re.sub(r'%[-0-9]*[sducx]', '', t)): r.setdefault(t, []).append(f'{b}:{line}')
    return r
if __name__ == '__main__':
    r = find()
    for t, w in r.items(): print(repr(t), w[0])
    print(len(r), 'texts', sum(map(len, r)), 'characters', file=sys.stderr)
