#!/usr/bin/env python3
# Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE.
"""Make what goes to Aminet: Crate.lha (with icons for the drawer and the ReadMe) and Crate.readme.
usage: aminet.py outdir      (after make, with the address that Aminet wants in CRATE_UPLOADER; needs jlha, and lha to check)"""
import os, re, shutil, subprocess, sys, tempfile
here = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); out = os.path.abspath(sys.argv[1]); os.makedirs(out, exist_ok=True)
r = open(f'{here}/aminet/Crate.readme', encoding='latin1', newline='').read().replace('@UPLOADER@', os.environ['CRATE_UPLOADER']); v = re.search(r'VERSION "([^"]+)"', open(f'{here}/src/app.h').read())[1]
H = dict(re.findall(r'^([A-Z][a-z]+): +(.+)$', r.split('\n\n')[0], re.M))
assert r.startswith('Short:') and len(H['Short']) <= 40 and '\r' not in r and all(len(l) <= 78 for l in r.split('\n')) and r.isascii(), 'the readme breaks a rule of Aminet'
assert H['Version'] == v and f'NEW IN {v}' in r, f'the readme is not about {v}'
with tempfile.TemporaryDirectory() as t:
    os.mkdir(f'{t}/Crate')
    for a, b in (('build/crate.bin', 'Crate/crate'), ('aminet/crate.info', 'Crate/crate.info'), ('ReadMe.txt', 'Crate/ReadMe'), ('aminet/ReadMe.info', 'Crate/ReadMe.info'), ('LICENSE', 'Crate/LICENSE'), ('build/Crate.languages', 'Crate/Crate.languages')): shutil.copyfile(f'{here}/{a}', f'{t}/{b}')
    subprocess.run([sys.executable, '-W', 'ignore', f'{here}/tools/mkicon.py', f'{t}/Crate.info', 'DRAWER'], check=True)
    names = ['Crate.info'] + ['Crate/' + n for n in ('crate', 'crate.info', 'ReadMe', 'ReadMe.info', 'LICENSE', 'Crate.languages')]
    if os.path.exists(f'{out}/Crate.lha'): os.unlink(f'{out}/Crate.lha')
    subprocess.run(['jlha', 'a0', f'{out}/Crate.lha', *names], cwd=t, check=True)
    subprocess.run(['lha', f'xqw={t}/back', f'{out}/Crate.lha'], check=True)
    for n in names: assert open(f'{t}/{n}', 'rb').read() == open(f'{t}/back/{n}', 'rb').read(), n
open(f'{out}/Crate.readme', 'w', encoding='latin1', newline='').write(r); print('ready:', v, os.path.getsize(f'{out}/Crate.lha'), 'bytes')
