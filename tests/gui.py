#!/usr/bin/env python3
# Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE.
"""Drives the window in vamos: gui.py <outdir>. Leaves PNGs of every stage."""
import sys, os, subprocess, shutil, json; ONLY = len(sys.argv) > 2; ONLYHAND = sys.argv[2:] == ['hand']; sys.argv, OUT = [sys.argv[0], 't_none'], sys.argv[1]
src = open(os.path.dirname(os.path.abspath(__file__)) + '/e2e.py').read(); exec(src[:src.index('names = sys.argv')])
os.makedirs(OUT, exist_ok=True)
RICH = os.environ.get('GUI') == 'rich'
def gui(script, cpu='68020'):
    open(f'{HOME}/demo', 'w', encoding='latin1').write(script); os.makedirs(f'{T}/snap', exist_ok=True); RICH and open(f'{HOME}/rich', 'w').write('x')      # GUI=rich: the look for 256 colours, on the emulator's 8
    r = subprocess.run([*([sys.executable, HERE + '/bigvamos.py'] if os.environ.get('VAMOSX') else ['vamos']), '-S', '-q', '-C', cpu, '-m', '8192', '-g', 'png', '--display-output', f'{T}/snap', '-V', f'snap:{T}/snap', '-V', f'sys:{SYS}', '-V', f'work:{HOME}', '-V', f'ram:{RAM}', '-a', 's:sys:S', '-a', 'libs:sys:Libs', '-a', 'c:sys:C', '-a', 'devs:sys:Devs', '-a', 'envarc:sys:Prefs/Env-Archive', 'work:crate-faults', 'window', 'HERE'], capture_output=True, stdin=subprocess.DEVNULL, timeout=120)
    for f in os.listdir(HOME):
        if f.endswith('.png'): shutil.move(f'{HOME}/{f}', f'{OUT}/{f}')
    o = (r.stdout + r.stderr).decode('latin1'); check(r.returncode == 0 and not os.path.exists(f'{HOME}/demo.err'), 'window run', (r.returncode, o, open(f'{HOME}/demo.err').read() if os.path.exists(f'{HOME}/demo.err') else '')); os.path.exists(f'{HOME}/demo.err') and os.remove(f'{HOME}/demo.err'); return o
reset(); real = json.load(open(f'{REF}/packages.json')); pk = []
small = lha([('App/App', HUNK), ('App/Readme', b'hi')])
for p in real['packages']:                                  # the real list, with tiny stand-in archives
    q = {k: v for k, v in p.items() if k not in ('archive', 'recipe', 'install')}; i = p['id']
    q['files'] = [(f'{i}/{i}', HUNK), (f'{i}/{i}.guide', b'x' * (90000 if i == 'yam' else 50))]; pk.append(q)
def ver(i, v): [p.update(version=v) for p in pk if p['id'] == i]
# programs installed by hand
def hand():
    ico = b'\xe3\x10' + b'\0' * 46 + b'\3' + b'\0' * 60; e = lambda n, v: HUNK + f'$VER: {n} {v} (1.1.96)\0'.encode()
    reset(); open(f'{HOME}/onlysys', 'w').write('x'); full = [dict(p) for p in pk]
    for p in full:
        if p['id'] in H_: p['files'] = [(f"{H_[p['id']][0]}/{H_[p['id']][0]}", e(H_[p['id']][0], p['version'])), (f"{H_[p['id']][0]}/{H_[p['id']][0]}.guide", b'g'), (f"{H_[p['id']][0]}.info", b'i')]
    for i, (n, v, at) in H_.items(): os.makedirs(f'{SYS}/{at}', exist_ok=True); [open(f'{SYS}/{at}/{f}', 'wb').write(d) for f, d in ((n, e(n, v)), (n + '.guide', b'old'), (n + '.info', ico))]
    publish(full); add(); run('update')
    gui('bInstalled\nsc0-nothing\nbFind\nsc1-found\nbDone\nsc2-list\nkhippo\nl0\nsc3-older\nbUpgrade\nsc4-ask\nbGo\nsc5-done\nbDone\nk^\nl0\nsc6-after\nq\n')
    check('hippoplayer' in run('list')[1] and HUNK in tree()['Tools/HippoPlayer/HippoPlayer'] and b'2.45' in tree()['Tools/HippoPlayer/HippoPlayer'], 'brought up to date from the window', run('list')[1])
    gui('bInstalled\nksysinfo\nl0\nsc7-same\nw1\nsc7b-same\nbLook\nsc8-ask\nbGo\nsc9-taken\nbDone\nk^\nkmagic\nl0\nbNot\nk^\nscA-ignored\nw1\nscAb-ignored\nbUpdates\nl0\nscB-updates\nm4\nscC-upall\nbDone\nq\n'); L = run('list')[1]; check('sysinfo' in L, 'looked after', L)
    open(f'{HOME}/dark', 'w').write('on\n'); gui('bInstalled\nl1\nscD-dark\nq\n'); open(f'{HOME}/small', 'w').write('x'); gui('bInstalled\nl1\nscE-small\nm17\nbDone\nq\n'); os.remove(f'{HOME}/small'); open(f'{HOME}/plain', 'w').write('x'); gui('bInstalled\nl1\nscF-plain\nq\n')
def shots():
    sys.path.insert(0, UP + '/packages'); import pictures as P; reset(); os.makedirs(f'{WEB}/mine'); ref = P.build(UP + '/packages/pictures', f'{WEB}/mine'); run('repo', 'remove', 'amipkg'); publish(pk, pictures=ref); add(); run('update')
    s = open(f'{HOME}/found.txt', 'w'); s.close(); gui('kfilex\nl0\nsd0-thumb\nbPictures\nw1\nsd1-full\nbClose\nk^\nkrcf\nl0\nsd2-thumb\nbPictures\nbNext\nsd3-second\nr4F\nr4F\nsd4-round\nbClose\nk^\nkyam\nl0\nsd5-none\nk^\nkvisualp\nl0\nbPictures\nw1\nsd6-colour\nk~\nbClose\nq\n')
    check(len([x for x in os.listdir(f'{HOME}/cache') if x.startswith('p-')]) == 5, 'the ones looked at are kept', os.listdir(f'{HOME}/cache')); shutil.rmtree(f'{WEB}/mine/pictures'); gui('kedgar\nl0\nbPictures\nw1\nsd7-offline\nbDone\nm18\nw1\nsd8-off\nbDone\nl0\nsd9-nothumb\nq\n'); check(os.path.exists(f'{HOME}/nopics') and not os.path.exists(f'{HOME}/repos/mine.pic'), 'switched off from the menu')
def stop():
    """Stop in the middle of a download, more than once, and go on working: nothing may point at memory that has gone"""
    reset(); publish([{'id': 'crawl', 'raw': b'x' * 500000}, {'id': 'tool', 'files': [('Tool/Tool', HUNK + b'libs/\0some.library\0')]}]); add(); run('update'); b = open(f'{HOME}/crate', 'rb').read()
    for lang_ in ('', 'deutsch'):
        one = 'kcrawl\nl0\nbInstall\nX4\nbGo\nw1\nst%s\nbDone\nk^\n'
        gui(one % 'a' + one % 'b' + 'ktool\nl0\nbInstall\nbGo\nw1\nbDone\nk^\n' + one % 'c' + 'bInstalled\nl0\nstd\nq\n'); L = open(f'{HOME}/demo.log', encoding='latin1').read(); check('\xdd\xdd' not in L and L.count('Stopped.') >= 3, 'what was said stays', L[-1500:]); check('tool' in run('list')[1], 'and the other one went in'); run('remove', 'tool', 'YES'); os.rename(f'{HOME}/demo.log', f'/tmp/demo{lang_}.log')
def langs():
    """Every language in the window: tabs, buttons and the longest pages; look at the pictures"""
    sys.path.insert(0, HERE + '/../tools'); import lang; reset(); publish(pk); add(); run('update'); run('install', 'amichess', 'YES', cpu='68020'); ver('amichess', '9.9'); publish(pk); run('update'); shutil.copy(f'{HERE}/../build/Crate.languages', HOME)
    for i, n in enumerate(lang.langs()):
        E = dict(zip(lang.read('english'), lang.read(n))); cs = lang.SET.get(n, 'latin1'); f = lambda t: E.get(t, t).encode(cs).decode('latin1')
        open(f'{HOME}/language', 'w', encoding='latin1').write(n + '\n')
        g = f"l1\nsx{i:02d}a-main\nb{f('Installed')}\nl0\nsx{i:02d}b-inst\nb{f('Sources')}\nl0\nsx{i:02d}c-src\nb{f('Add source')}\nsx{i:02d}d-form\nb{f('Cancel')}\nb{f('All')}\nl2\nb{f('Install')}\nsx{i:02d}e-ask\nb{f('Cancel')}\nm25\nkf\xfcr mich\nr42\nsx{i:02d}f-report\nq\n"
        open(f'{HOME}/demo', 'w', encoding='latin1').write(g); gui(g)
def github():
    reset(); GH.clear(); publish(pk); add(); run('update'); open(f'{HOME}/ghhost', 'w').write(URL + '\n')
    r = lambda n, v: lha([(f'{n}/{n}', HUNK + v.encode()), (f'{n}/{n}.guide', b'g'), (f'{n}.info', b'\xe3\x10' + b'\0' * 90)])
    GH['MrZammler/iGame/releases/latest'] = ghrel('v2.6.1', {'iGame-2.6.1.lha': r('iGame', '1')}); GH['MrZammler/iGame'] = {'description': 'A frontend for WHDLoad games, with search, genres and screenshots'}
    GH['someone/ZipTool/releases/latest'] = ghrel('1.4', {'ZipTool-amiga.zip': gzip_([('ZipTool/ZipTool', HUNK), ('ZipTool/ReadMe', b'x')]), 'ZipTool-linux.zip': b'x'}); GH['someone/ZipTool'] = {'description': 'Made for more than one kind of computer'}; GH['someone/pconly/releases/latest'] = ghrel('1', {'pconly-win64.exe': b'x', 'pconly-linux.zip': b'y'})
    gui('bSources\nbAdd source\nse0-form\nkhttps://github.com/MrZammler/iGame\nse1-typed\nbAdd source\nw1\nse2-added\nbDone\nse3-list\nbAdd source\nk\x18\nk\t\nk\x18\nkgithub.com/someone/pconly\nbAdd source\nw1\nse4-none\nbDone\nse5-back\nk\x18\nkgithub.com/someone/ZipTool\nbAdd source\nw1\nbDone\nse6-two\nbAll\nkgithub\nl2\nse7-all\nbInstall\nse8-ask\nbGo\nse9-done\nbDone\nseA-after\nq\n')
    L = open(f'{HOME}/repos.txt').read(); check(L.count('github.com') == 2 and 'ziptool' in run('list')[1], 'followed and installed from the window', (L, run('list')[1]))
def more():
    """0.15: searching GitHub, what is new, saving and restoring, the message at startup."""
    reset(); GH.clear(); ver('evenmore', '0.90'); publish(pk); run('repo', 'remove', 'amipkg'); add(); run('update'); run('install', 'evenmore', 'iconaction', 'YES', cpu='68020'); ver('evenmore', '0.95'); [p.update(notes='Opens files over 100 KB twice as fast.\n- Bookmarks are kept between sessions\n- Search finds words split over two lines\n- New: print a page from the menu\n- Fixed a crash when a picture is missing\n' + '\n'.join(f'- Smaller fix {i}' for i in range(1, 12))) for p in pk if p['id'] == 'evenmore']
    publish(pk); run('update'); open(f'{HOME}/ghhost', 'w').write(URL + '\n')
    GH['MrZammler/iGame/releases/latest'] = ghrel('v2.6.1', {'iGame-2.6.1.lha': lha([('iGame/iGame', HUNK)])}); GH['MrZammler/iGame'] = {'description': 'A frontend for WHDLoad games'}
    GH['search'] = [ghhit('MrZammler/iGame', 61, 'A frontend for launching WHDLoad games on the Amiga, with screenshots, genres and favourites, that works from Kickstart 2.0'), ghhit('someone-with-a-long-name/a-project-with-a-long-name-too', 12345, 'Short'), ghhit('o/pconly', 1, None)] + [ghhit(f'coder{i}/demo-{i}', 40 - i, f'An Amiga demo, number {i}') for i in range(30)]
    gui('bSources\nsf0-sources\nbSearch GitHub\nsf1-empty\nkwhdload\nsf2-typed\nk|\nsf3-found\nl0\nsf4-picked\nl1\nsf5-long\nl0\nbFollow\nw1\nsf6-follow\nbDone\nsf7-followed\nbBack to sources\nsf8-back\nbSearch GitHub\nbAll\nsf9-all\nq\n')
    check('github.com/MrZammler/iGame' in open(f'{HOME}/repos.txt').read(), 'followed from the search')
    GH['search'] = []; gui('bSources\nbSearch GitHub\nknothing\nbSearch\nsfA-none\nq\n'); GH['search'] = 403; gui('bSources\nbSearch GitHub\nkx\nbSearch\nsfB-toomany\nbDone\nsfC-after\nq\n')
    gui('bUpdates\nl0\nsg0-updates\nbWhat\nsg1-news\nbDone\nbUpgrade\nsg2-ask\nbCancel\nDRAM:mine.setup\nm19\nsg3-saved\nbDone\nm21\nsg4-notify\nbDone\nq\n'); check(os.path.exists(f'{RAM}/mine.setup') and 'check STARTUP' in open(f'{SYS}/S/User-Startup').read(), 'saved, and switched on')
    d = open(f'{RAM}/mine.setup').read(); reset(); publish(pk); GH['MrZammler/iGame/releases/latest'] = ghrel('v2.6.1', {'iGame-2.6.1.lha': lha([('iGame/iGame', HUNK)])}); open(f'{HOME}/ghhost', 'w').write(URL + '\n'); run('repo', 'remove', 'amipkg'); open(f'{RAM}/mine.setup', 'w').write(d)
    gui('DRAM:mine.setup\nm20\nsg5-restore\nbGo\nsg6-ask\nbGo\nsg7-done\nbDone\nbInstalled\nsg8-back\nq\n'); check('evenmore' in run('list')[1], 'restored from the window', run('list')[1])
    open(f'{HOME}/small', 'w').write('x'); GH['search'] = [ghhit(f'coder{i}/demo-{i}', 40 - i, f'An Amiga demo, number {i}') for i in range(30)]; gui('m22\nsh0-small\nk|\nl2\nsh1-small\nbInstalled\nl0\nsh2-small\nq\n'); os.remove(f'{HOME}/small')
    open(f'{HOME}/dark', 'w').write('on\n'); gui('bSources\nbSearch GitHub\nk|\nl2\nsh3-dark\nq\n')
def look():
    """The whole look, on a big screen: whatever was scrolled or changed must be dot for dot what drawing it all again gives. Look at the pictures too"""
    from PIL import Image, ImageChops; reset(); publish(pk); add(); run('update'); run('install', 'amichess', 'evenmore', 'yam', 'YES', cpu='68020'); ver('amichess', '9.9'); publish(pk); run('update')
    S = ['r4D\n' * 24, 'r4C\n' * 3, 'W3\n' * 5 + 'W-3\n' * 2, 'W3\n' * 20, 'W-1\n' * 7, 'V2\nV1\nV-1\n', 'r4C\n' * 9, 'c5\nr4D\nr4D\n', 'c0\nW3\nl2\nW3\nW-3\n', 'bInstalled\nl1\nr4D\n', 'bSources\nl0\n', 'bAll\nW3\nkami\nr4D\nW3\n', 'k^\nW3\nr4D\n']
    for m in ('1024x768x24', '1024x768x8', '640x300x8'):
        os.environ['VAMOSX'] = m; gui(''.join(f'{x}sk{i:02d}-{m}\nm7\nm7\nskB{i:02d}-{m}\n' for i, x in enumerate(S)) + 'q\n')
        for i in range(len(S)): a, b = (f'{OUT}/k{x}{i:02d}-{m}.png' for x in ('', 'B')); d = ImageChops.difference(Image.open(a), Image.open(b)).getbbox(); check(d is None, f'{m}, step {i}: the same when drawn again', d); os.remove(b)
    del os.environ['VAMOSX']
def lib016():
    """0.16: libraries that were not mentioned, and leftovers."""
    reset(); lib = lambda n, *m: HUNK + f'$VER: {n} 1.0 (1.1.94)\r\n\0'.encode() + b'\0'.join(x.encode() for x in m) + b'\0'; cp = lambda d: rcp({'op': 'copyGlob', 'src': 'x/*', 'dest': d})
    P = [{'id': 'nlistmcc', 'name': 'NList MUI Classes', 'version': '0.128', 'provides': ['nlist.mcc'], 'files': [('x/NList.mcc', lib('NList.mcc'))], 'recipe': cp('Libs/mui')}, {'id': 'guigfxlib', 'name': 'guigfx.library', 'version': '20.1', 'files': [('x/guigfx.library', lib('guigfx.library', 'render.library'))], 'recipe': cp('Libs')}, {'id': 'renderlib', 'name': 'render.library', 'version': '40.8', 'files': [('x/render.library', lib('render.library'))], 'recipe': cp('Libs')}]
    publish(P, libs={'guigfx.library': 'guigfxlib', 'render.library': 'renderlib', 'openurl.library': '?renderlib'}); add(); open(f'{HOME}/ghhost', 'w').write(URL + '\n'); GH.clear()
    GH['MrZammler/iGame/releases/latest'] = ghrel('v3.0.0', {'iGame-3.0.0.lha': lha([('iGame/iGame', uses('guigfx.library', 'openurl.library', 'mui/NList.mcc', 'strange.mcc', pad=300))])}); GH['MrZammler/iGame'] = {'description': 'A frontend for WHDLoad games'}; run('update'); run('github', 'MrZammler/iGame', bin='crate-faults')
    gui('kigame\nl0\nbInstall\nsi0-ask\nbGo\nsi1-uses\nbGo\nsi3-done\nbDone\nk^\nbInstalled\nkigame\nl0\nm23\nsi4-needs\nbDone\nbRemove\nbGo\nsi5-left\nbCancel\nsi6-stay\nm24\nsi7-tidy\nbGo\nsi8-tidied\nbDone\nq\n')
    check(not [k for k in tree() if k.startswith('Libs/') and not k.endswith('/')], 'tidied from the window', list(tree()))
H_ = {'hippoplayer': ('HippoPlayer', '2.30', 'Tools/HippoPlayer'), 'sysinfo': ('SysInfo', '4.4', 'Utilities/SysInfo'), 'magicmenu': ('MagicMenu', '2.15', 'WB/MagicMenu'), 'snoopdos': ('SnoopDos', '3.0', 'Tools/SnoopDos'), 'yam': ('YAM', '2.8', 'Net/YAM'), 'virusz': ('VirusZ', '1.05.1234567', 'Tools/VirusZ')}
if len(sys.argv) and ONLYHAND: stop() if 'STOP' in os.environ else look() if 'LOOK' in os.environ else langs() if 'LANGS' in os.environ else lib016() if 'LIBS' in os.environ else more() if 'NEW' in os.environ else github() if 'GHUB' in os.environ else shots() if 'PICS' in os.environ else hand(); print(f'{count} checks, {len(fails)} failed'); sys.exit(bool(fails))
publish(pk); run('repo', 'remove', 'amipkg'); gui('s00-empty\nq\n'); add()
def older():
    global key
    gui('s01-nolist\nbRefresh\ns02-refreshed\nbDone\ns03-list\nq\n')
    run('install', 'iconaction', 'evenmore', 'robbo', 'YES', cpu='68020'); ver('evenmore', '0.95'); publish(pk); run('update')
    gui('s04-installed\nkmail\ns05-search\nl0\nr4D\ns06-selected\nbInstall\ns07-ask\nbGo\ns08-done\nbDone\ns09-after\nk^\nbUpdates\nl0\ns10-updates\nbUpgrade all\nbCancel\nbInstalled\nl1\ns11-installed\nkzzz\ns12-none\nm1\ns13-about\nq\n')
    check('yam' in run('list')[1], 'installed from the window', run('list')[1])
    gui('s20-cats\nc5\ns21-games\nkcard\ns22-search\nr4E\ns23-next\nk^\nr4F\nbInstalled\ns24-none\nc0\ns25-all\nq\n')
    gui('kevenmore\nl0\nbUpgrade\nbGo\ns14-upgraded\nbDone\nbRemove\ns15-remove\nbCancel\nq\n'); check('0.95' in run('list')[1], 'cancelled removal kept it', run('list')[1])
    open(f'{HOME}/small', 'w').write('x'); gui('s30-small\nkmail\nq\n'); os.remove(f'{HOME}/small')
    for n, p in enumerate(pk): p['category'] = f'Category {n % 37:02d}' if n % 9 else ''
    publish(pk); run('update'); gui('s31-many\n' + 'r4F\n' + 'r4E\n' * 30 + 's32-far\n' + 'r4E\n' * 30 + 's33-other\nq\n')
    # Aminet: the real index, a few made-up files at real places in it
    [shutil.copy(f'{UP}/ref/aminet/{f}', WEB) for f in ('INDEX.gz', 'TREE')]; open(f'{HOME}/amhost', 'w').write(f'127.0.0.1:{PORT}'); os.makedirs(f'{WEB}/util/app', exist_ok=True)
    open(f'{WEB}/util/app/IconAction.lha', 'wb').write(lha([('IconAction/IconAction', HUNK), ('IconAction/Install', b'x'), ('IconAction.info', b'i')])); shutil.copy(UP + '/ref/aminet/IconAction.readme', f'{WEB}/util/app/')
    gui('bAminet\ns40-first\nbGet\ns41-fetched\nbDone\ns42-new\nl2\ns43-picked\nc16\ns44-util\nq\n')
    gui('bAminet\nkiconaction\nw1\nw1\ns45-search\nl0\ns46-found\nbReadme\ns47-readme\nbDone\nbInstall\ns48-ask\nbGo\ns49-done\nbDone\ns50-after\nbInstalled\ns51-installed\nq\n')
    check('util.app.iconaction' in run('list')[1], 'Aminet file installed from the window', run('list')[1])
    gui('bAminet\nkmod player\nw1\nw1\ns52-words\nc8\ns53-scope\nkzz\nw1\ns54-none\nbAll\ns55-back\nq\n')
    gui('bInstalled\nkiconaction\nl0\nbRemove\nbGo\ns56-removed\nbDone\nq\n'); open(f'{HOME}/small', 'w').write('x'); gui('bAminet\nw1\nkopus\nw1\ns57-small\nq\n'); os.remove(f'{HOME}/small')
    open(f'{HOME}/plain', 'w').write('x'); gui('s60-plain\nl2\nbAminet\nw1\nl1\ns61-plain\nkopus\nw1\ns62-plain\nk^\nbInstalled\nl0\nbRemove\ns63-plain\nbDone\nq\n'); os.remove(f'{HOME}/plain')   # four colours
    # sources: typed, wrong first, then put right; moved, removed; and the dark
    key = open(f'{HOME}/repos.txt').read().split('|')[-1].strip() if '|' in open(f'{HOME}/repos.txt').read() else ''
    gui(f'bSources\ns70-src\nbAdd source\ns71-form\nkftp:x\nk\t\nkmy stuff\nk\t\nk|\nw1\ns72-error\nbDone\ns73-back\nk\t\nk\x18\nk{URL}/mine\nk\t\nk\t\nk{key}\nbAdd source\nw1\ns74-added\nbDone\ns75-list\nbMove up\ns76-up\nbRemove\ns77-ask\nbCancel\nm7\ns78-dark\nq\n')
    L = open(f'{HOME}/repos.txt').read(); check(L.startswith('mystuff|') and 'mine|' in L, 'added and moved up', L)
    gui('s79-again\nbSources\nl0\nbRemove\nbGo\nbDone\nl0\nbRemove\nbGo\nbDone\ns80-none\nbRestore presets\nw1\nbDone\ns81-official\nq\n'); L = open(f'{HOME}/repos.txt').read(); check(L.startswith('amipkg|') and L.count('|') == 4, 'all removed, presets back', L)
    # choosing a drawer while it asks
    os.makedirs(f'{SYS}/Tools', exist_ok=True); run('repo', 'add', 'mine', f'{URL}/mine', PUB); run('repo', 'remove', 'amipkg'); run('update')
    gui('bRefresh\nbDone\ns90-sizes\nkamichess\nl0\ns91-one\nbInstall\ns92-ask\nDSYS:Tools\nbChange\ns93-changed\nbGo\ns94-done\nbDone\ns95-where\nq\n')
    check('SYS:Tools' in run('info', 'amichess')[1] or 'Tools' in run('info', 'amichess')[1], 'went where the window said', run('info', 'amichess')[1])
if ONLY: run('update'); run('install', 'amichess', 'YES', cpu='68020')
else: older()
# undo, hold, go back, repair, open (menu entries by their number in gui.c)
ver('amichess', '9.9'); publish(pk); run('update')
gui('bInstalled\nkamichess\nl0\nsa0-upd\nbUpgrade\nbGo\nbDone\nsa1-after\nbUndo\nsa2-undo\nbGo\nsa3-undone\nbDone\nl0\nsa4-held\nq\n'); L = run('list')[1]; check('(held)' in L and '9.9' in L, 'undone and held from the window', L)
gui('bInstalled\nkamichess\nl0\nm12\nsa5-released\nbDone\nl0\nbUpgrade\nbGo\nbDone\nl0\nm13\nsa6-back\nbCancel\nm14\nsa7-repair\nbDone\nbOpen\nsa8-open\nbDone\nk^\nq\n'); L = run('list')[1]; check('(held)' not in L and '9.9' in L and '->' not in L.split('amichess')[1].split('\n')[0], 'released and upgraded', L)
open(f'{HOME}/small', 'w').write('x'); gui('bInstalled\nl0\nsa9-small\nm15\nsaa-smallundo\nbCancel\nq\n'); os.remove(f'{HOME}/small')
# the first start: it offers to set itself up
reset(); os.remove(f'{HOME}/setup'); publish(pk); add(); os.remove(f'{HOME}/setup') if os.path.exists(f'{HOME}/setup') else 0; shutil.rmtree(f'{HOME}/repos', ignore_errors=True); gui('sb0-first\nbCancel\nsb1-later\nq\n'); gui('sb2-notagain\nq\n')
os.remove(f'{HOME}/setup'); os.makedirs(f'{SYS}/Work', exist_ok=True); gui('DSYS:Work\nbChange\nsb3-other\nbGo\nsb4-done\nbDone\nsb5-ready\nq\n', cpu='68000'); check(os.path.exists(f'{SYS}/Work/Crate/crate') and os.path.exists(f'{SYS}/Work/Crate/repos/mine.idx'), 'set up from the window', list(tree()))
hand(); shots(); srv.shutdown()
print(f'{count} checks, {len(fails)} failed')
