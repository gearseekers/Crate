#!/usr/bin/env python3
# Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE.
"""End-to-end tests: the real 68k program in vamos, against a real HTTP server."""
import io, zipfile, random, re, os, sys, json, struct, shutil, subprocess, threading, hashlib, base64, http.server, time
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey as K
HERE = os.path.dirname(os.path.abspath(__file__)); UP = os.path.abspath(HERE + '/../..'); BLD = HERE + '/../build'
REF = UP + '/ref/amiga-pkg/docs'
T = os.environ.get('E2E', '/tmp/e2e')      # another drawer = another run at the same time
shutil.copytree(BLD, T + '-build', dirs_exist_ok=True); BLD = T + '-build'      # so building meanwhile does not change what is tested
WEB, SYS, HOME, RAM = (f'{T}/{x}' for x in ('web', 'sys', 'home', 'ram'))
fails = []; count = 0; MEM = 'MEM' in os.environ      # MEM=1: every command runs in the build that checks its memory
def check(ok, what, extra=''):
    global count; count += 1; ok = ok and 'memory overrun' not in str(extra)
    if not ok: fails.append(what); print('FAIL', what, '\n   ', str(extra).replace('\n', '\n    ')[-1500:])
def crc16(d):
    c = 0
    for b in d:
        c ^= b
        for _ in range(8): c = c >> 1 ^ 0xA001 if c & 1 else c >> 1
    return c
def lha(files):
    o = b''
    for n, d in files:
        nb = n.encode('latin1').replace(b'/', b'/'); isd = n.endswith('/')
        h = (b'-lhd-' if isd else b'-lh0-') + struct.pack('<II', len(d), len(d)) + b'\0\0\0\0' + b'\0\0' + bytes([len(nb)]) + nb + struct.pack('<H', crc16(d))
        o += bytes([len(h), sum(h) & 255]) + h + d
    return o + b'\0'
GH, GHLOG = {}, []
class H(http.server.SimpleHTTPRequestHandler):
    def __init__(s, *a): super().__init__(*a, directory=WEB)
    def log_message(s, *a): pass
    def do_GET(s):
        if s.path.startswith('/repos/'):                        # a make-believe GitHub: GH[path] is what it answers, or a number for an error
            GHLOG.append(s.path); r = GH.get(s.path[7:], 404)
            if isinstance(r, int): s.send_response(r); s.send_header('Content-Length', '2'); s.end_headers(); s.wfile.write(b'{}'); return
            d = r if isinstance(r, bytes) else json.dumps(r).encode(); s.send_response(200); s.send_header('Content-Length', str(len(d))); s.end_headers(); s.wfile.write(d); return
        if 'crawl' in s.path:                                   # a server that never gets to the end
            s.send_response(200); s.send_header('Content-Length', '500000'); s.end_headers()
            try:
                for _ in range(200): s.wfile.write(b'x' * 100); s.wfile.flush(); time.sleep(.1)
            except OSError: pass
            return
        if s.path.startswith('/search/'):
            GHLOG.append(s.path); r = GH['search2'] if 'readme' in s.path and 'search2' in GH else GH.get('search', []); d = json.dumps({'total_count': len(r), 'incomplete_results': False, 'items': r}).encode() if isinstance(r, list) else r
            if isinstance(r, int): s.send_response(r); s.send_header('Content-Length', '2'); s.end_headers(); s.wfile.write(b'{}'); return
            s.send_response(200); s.send_header('Content-Length', str(len(d))); s.end_headers(); s.wfile.write(d); return
        if s.path.startswith('/far/') and '?' not in s.path: s.send_response(302); s.send_header('Location', f'{URL}{s.path[4:]}?sig=' + 'x' * 2500); s.send_header('X-Policy', 'y' * 6000); s.end_headers(); return
        if s.path.startswith('/near/'): s.send_response(302); s.send_header('Location', 'next/near-1.0.lha' if 'next' not in s.path else '/mine/near-1.0.lha'); s.end_headers(); return
        if s.path.startswith('/hop/'): s.send_response(302); s.send_header('Location', s.path[4:]); s.end_headers(); return
        if s.path.startswith('/tls/'): s.send_response(301); s.send_header('Location', f'https://127.0.0.1:{PORT}{s.path}'); s.end_headers(); return
        if s.path.startswith('/loop'): s.send_response(302); s.send_header('Location', '/loop'); s.end_headers(); return
        if s.path.startswith('/chunk'):                         # in pieces of awkward sizes; /chunkcut/ stops half way, /chunkbad/ is nonsense
            m, rest = s.path[1:].split('/', 1); d = open(f'{WEB}/{rest}', 'rb').read(); s.protocol_version = 'HTTP/1.1'; s.send_response(200); s.send_header('Transfer-Encoding', 'chunked'); s.send_header('Connection', 'close'); s.end_headers(); i = 0; z = [1, 7, 4096, 3, 16384, 15, 9000]; k = 0
            while i < (len(d) // 2 if m == 'chunkcut' else len(d)):
                p = d[i:i + z[k % 7]]; i += len(p); k += 1; s.wfile.write((b'zz' if m == 'chunkbad' else b'%x' % len(p) if k % 2 else b'%04X;note=1' % len(p)) + b'\r\n' + p + b'\r\n')
                if k % 3 == 0: s.wfile.flush()
            if m == 'chunk': s.wfile.write(b'0\r\nTrailer: x\r\n\r\n')
            s.close_connection = True; return
        if s.path.startswith('/cut/'):
            d = open(WEB + s.path[4:], 'rb').read(); s.send_response(200); s.send_header('Content-Length', str(len(d))); s.end_headers(); s.wfile.write(d[:len(d)//2]); return
        super().do_GET()
srv = http.server.ThreadingHTTPServer(('127.0.0.1', 0), H); PORT = srv.server_port
threading.Thread(target=srv.serve_forever, daemon=True).start(); URL = f'http://127.0.0.1:{PORT}'
def reset():
    shutil.rmtree(T, ignore_errors=True)
    for d in ('web', 'sys/C', 'sys/Libs', 'sys/S', 'sys/Devs', 'sys/Prefs/Env-Archive/Sys', 'home', 'ram'): os.makedirs(f'{T}/{d}')
    for b in ('crate', 'crate-faults'): shutil.copy(f'{BLD}/{"crate-faults" if MEM else b}.bin', f'{HOME}/{b}')
    open(f'{HOME}/repos.txt', 'w').write('amipkg|http://amiga-imager.org/packages|tqZXIleRDYeU69ZsLNdvN790MUYdEKqvHctivyIhLEY=\n'); open(f'{HOME}/setup', 'w').write('no')      # tests stay off the real net
def run(*a, bin='crate', cpu='68000', mui=None, crate=None):
    if a[0] == 'find' and all(x.startswith('FAULT') for x in a[1:]): a = ('find', 'SYS:', *a[1:])      # the emulator also offers the whole host as a disk
    r = subprocess.run(['vamos', '-S', '-q', '-C', cpu, '-m', '8192', '-V', f'sys:{SYS}', '-V', f'work:{HOME}', '-V', f'ram:{RAM}', '-a', 's:sys:S', '-a', 'libs:sys:Libs',
        '-a', 'c:sys:C', '-a', 'devs:sys:Devs', '-a', 'envarc:sys:Prefs/Env-Archive', *(['-a', 'mui:' + mui] if mui else []), *(['-a', 'crate:' + crate] if crate else []), f'work:{bin}', *a], capture_output=True, stdin=subprocess.DEVNULL, timeout=300)
    o = r.stdout.decode('latin1') + r.stderr.decode('latin1')
    if 'memory overrun' in o: check(False, f'memory: {a}', o)
    return r.returncode, o
key = K.generate(); PUB = base64.b64encode(key.public_key().public_bytes_raw()).decode()
serial = 100
def publish(pk, repo='mine', k=key, schema=1, ser=None, pictures=None, libs=None):
    global serial; serial += 1; os.makedirs(f'{WEB}/{repo}', exist_ok=True); L = []
    for p in pk:
        p = dict(p); files = p.pop('files', None); raw = p.pop('raw', None); url = p.pop('url', None)
        p.setdefault('version', '1.0'); p.setdefault('name', p['id'].title()); p.setdefault('category', 'Utilities'); p.setdefault('description', 'Test ' + p['id'])
        for x in ('deps', 'conflicts', 'provides', 'requiredCapabilities'): p.setdefault(x, [])
        d = raw if raw is not None else lha(files); fn = f"{p['id']}-{p['version']}.lha"; open(f'{WEB}/{repo}/{fn}', 'wb').write(d)
        p.setdefault('archive', {'url': url or f'{URL}/{repo}/{fn}', 'mirrors': [], 'sha256': hashlib.sha256(d).hexdigest(), 'sizeBytes': len(d)}); L.append(p)
    j = json.dumps({'schema': schema, 'indexVersion': ser or serial, 'packages': L, **({'pictures': pictures} if pictures else {}), **({'libraries': libs} if libs else {})}, ensure_ascii=False).encode()
    open(f'{WEB}/{repo}/packages.json', 'wb').write(j); open(f'{WEB}/{repo}/packages.json.sig', 'wb').write(base64.b64encode(k.sign(j)))
def tree(root=None):
    o = {}
    for r in ([root] if root else [SYS]):
        for dp, dn, fn in os.walk(r):
            for f in fn:
                if f.endswith('.uaem') : continue
                o[os.path.relpath(f'{dp}/{f}', r)] = open(f'{dp}/{f}', 'rb').read()
            for d in dn: o[os.path.relpath(f'{dp}/{d}', r) + '/'] = None
    return o
def rcp(*ops, s=1): return {'recipeSchema': s, 'ops': list(ops)}
HUNK = b'\0\0\3\xf3' + b'code' * 50
def libv(name, v, pad=0): return HUNK + f'$VER: {name} {v} (1.1.94)\r\n'.encode() + b'x' * pad
def add(url='mine', key_=PUB):
    run('repo', 'remove', 'amipkg'); return run('repo', 'add', url.replace('/', ''), f'{URL}/{url}', key_)

def t_real_catalogue():
    reset(); os.makedirs(f'{WEB}/ami'); [shutil.copy(f'{REF}/{f}', f'{WEB}/ami/') for f in ('packages.json', 'packages.json.sig')]
    rc, o = add('ami', 'tqZXIleRDYeU69ZsLNdvN790MUYdEKqvHctivyIhLEY='); check(rc == 0, 'add repo', o)
    t = time.time(); rc, o = run('update'); check(rc == 0 and '231 packages, signature good' in o, 'real catalogue verifies', o); print(f'  real catalogue update: {time.time()-t:.1f}s host time in emulator')
    rc, o = run('search', 'mui', cpu='68020'); check(rc == 0 and 'mui38' in o, 'search', o); print('\n'.join('  | ' + l for l in o.splitlines()[:12]))
    rc, o = run('info', 'mui38'); check('MUI 3.8' in o, 'info', o); print('\n'.join('  | ' + l for l in o.splitlines()))
    rc, o = run('info', 'ibrowse', cpu='68020'); check('Amiga Imager program' in o, 'build-only explained', o)
    # every entry of the live catalogue: can we parse it, find it, and plan its dependencies?
    open(f'{SYS}/Libs/amisslmaster.library', 'wb').write(libv('amisslmaster.library', '5.27'))
    ids = [p['id'] for p in json.load(open(f'{REF}/packages.json'))['packages']]; bad = []
    for i in ids[::4]:
        rc, o = run('install', i, 'DRYRUN', cpu='68040')
        if not ('nothing was changed' in o or 'cannot be installed' in o): bad.append((i, o))
        elif 'cannot be installed' in o: print('  |', i, '->', o.split('cannot be installed: ')[1].splitlines()[0])
    check(not bad, 'dry run over live catalogue', bad[:4])
    d = open(f'{WEB}/ami/packages.json', 'rb').read(); open(f'{WEB}/ami/packages.json', 'wb').write(d.replace(b'mui38usr.lha', b'evil8usr.lha', 1))
    rc, o = run('update'); check(rc and 'REFUSED' in o, 'tampered catalogue refused', o); rc, o = run('info', 'mui38'); check('mui38usr' in o, 'old catalogue kept', o)

def t_presets():
    reset(); os.remove(f'{HOME}/repos.txt'); rc, o = run('repo'); check('amipkg' in o and 'http://repo.crateapp.xyz' in o, 'both sources preset', o)
    run('repo', 'remove', 'gearseekers', 'YES'); rc, o = run('repo'); check('gearseekers' not in o, 'may be removed', o); rc, o = run('repo', 'official'); check('gearseekers is added' in o, 'and brought back', o)
    K = 'ud9SnpsElz1nUA9wDZJbbxqoO9iu5Pl/w/P7b+Bq5/k='; W = 'http://packages.gearseekers.co'; N = 'http://repo.crateapp.xyz'; f = f'{HOME}/repos.txt'
    open(f, 'w').write(f'gearseekers|{W}|{K}\nother|{W}|\n'); rc, o = run('repo'); check(N in o and o.count(W) == 1, 'the source 0.9 saved follows our move, one without our key does not', o)
    rc, o = run('repo', 'remove', 'other', 'YES'); check(open(f).read() == f'gearseekers|{N}|{K}\n', 'and is saved with the new address', open(f).read())

def t_basic():
    reset(); before = tree()
    app = [('MyApp/', b''), ('MyApp/MyApp', HUNK), ('MyApp/Docs/Guide.txt', b'hello'), ('MyApp/Libs/my.library', libv('my.library', '3.1')), ('MyApp.info', b'\xe3\x10' + b'\0' * 90)]
    publish([{'id': 'myapp', 'files': app, 'deps': [{'id': 'dep'}]}, {'id': 'dep', 'files': [('loose', b'1'), ('b/c', b'2')]}])
    add(); rc, o = run('update'); check(rc == 0, 'update', o)
    rc, o = run('install', 'myapp'); check(rc == 5 and 'YES' in o and not os.path.exists(f'{SYS}/Programs'), 'never installs without a yes', o)
    rc, o = run('install', 'myapp', 'YES'); t = tree(); check(rc == 0, 'install', o)
    check(t.get('Programs/MyApp/MyApp') == HUNK and 'Programs/MyApp.info' in t and t.get('Programs/dep/b/c') == b'2' and 'Libs/my.library' in t, 'files placed', list(t))
    check(not [x for x in t if 'cr-' in x], 'no leftovers', t.keys()); print('\n'.join('  | ' + l for l in o.splitlines()))
    rc, o = run('list'); check('myapp' in o and 'needed by others' in o, 'list', o)
    rc, o = run('owner', 'SYS:Programs/MyApp/MyApp'); check(o.strip() == 'myapp', 'owner', o)
    rc, o = run('verify'); check(rc == 0, 'verify', o)
    rc, o = run('remove', 'dep', 'YES'); check(rc == 5 and 'needed by myapp' in o, 'needed package protected', o)
    open(f'{SYS}/Programs/MyApp/Docs/Guide.txt', 'w').write('mine now')
    rc, o = run('verify', 'myapp'); check(rc == 5 and 'changed' in o, 'verify notices', o)
    rc, o = run('remove', 'myapp', 'YES'); t = tree(); check(rc == 0 and t.get('Programs/MyApp/Docs/Guide.txt') == b'mine now' and 'Programs/MyApp/MyApp' not in t and '  Dep 1.0' in o, 'remove keeps edited file', (o, list(t)))
    os.remove(f'{SYS}/Programs/MyApp/Docs/Guide.txt'); os.rmdir(f'{SYS}/Programs/MyApp/Docs'); os.rmdir(f'{SYS}/Programs/MyApp')
    rc, o = run('remove', 'dep', 'YES'); t = tree(); t.pop('Programs/', 0); check(t == before, 'back to the start', (o, list(t)))

def t_recipes():
    reset(); open(f'{SYS}/S/User-Startup', 'w').write('; my own\nAssign WORK: SYS:\n'); shutil.copy(f'{SYS}/S/User-Startup', f'{T}/us')
    open(f'{SYS}/Prefs/Env-Archive/Sys/def_drawer.info', 'wb').write(b'\xe3\x10' + b'\x11' * 100)
    f = [('Big/readme', b'r'), ('Big/Install', b'x'), ('Big/Sub/deep/file', b'd'), ('Big/Libs/a.library', b'A'), ('Big/Libs/b.library', b'B'), ('Big/bin/tool.000', HUNK), ('Big/bin/tool.020', HUNK + b'2'), ('Big/bin/tool.040', HUNK + b'4'), ('Big/script', b'.key x\necho hi\n'), ('Big/start', b'Assign BIG: SYS:Programs/Big\n'), ('x.info.txt', b'')]
    publish([{'id': 'big', 'files': f, 'requiredCapabilities': ['copy-glob-v1'], 'recipe': rcp({'op': 'copyGlob', 'src': 'Big/*', 'dest': 'Programs/Big', 'recursive': True}, {'op': 'copyGlob', 'src': 'big\\libs\\*.LIBRARY', 'dest': 'Libs'},
              {'op': 'cpuPlaceFile', 'cpu020': 'Big/bin/tool.020', 'cpu040': 'Big/bin/tool.040', 'dest': 'C', 'rename': 'tool'}, {'op': 'placeFile', 'src': 'Big/script', 'dest': 'C'}, {'op': 'setExec', 'scope': 'C', 'depth': 0},
              {'op': 'drawerIcon', 'dest': 'Programs/Big.info', 'src': 'nope.info'}, {'op': 'scriptInject', 'target': 'S:User-Startup', 'overlay': 'Big/start', 'marker': 'Big', 'mode': 'append'}, {'op': 'stripJunk'}, {'op': 'mergeNested'})},
             {'id': 'flat', 'files': f, 'recipe': rcp({'op': 'copyGlob', 'src': 'Big/*', 'dest': 'Programs/Flat'})},
             {'id': 'tre', 'files': f, 'recipe': rcp({'op': 'copyTree', 'src': 'Big', 'dest': 'Programs/Tree'})}])
    add(); run('update'); rc, o = run('install', 'big', 'flat', 'tre', 'YES', cpu='68040'); t = tree(); check(rc == 0, 'recipes install', o)
    check(t.get('Programs/Big/Sub/deep/file') == b'd' and t.get('Libs/a.library') == b'A' and t.get('C/tool') == HUNK + b'4' and 'Programs/Big/Install' not in t, 'recipe results', list(t))
    check(set(x for x in t if x.startswith('Programs/Flat/') and x != 'Programs/Flat/') == {'Programs/Flat/readme', 'Programs/Flat/script', 'Programs/Flat/start'}, 'non-recursive glob stays shallow', [x for x in t if 'Flat' in x])
    check(t.get('Programs/Tree/Install') == b'x' and 'Programs/Tree/Sub/deep/file' in t, 'tree keeps Install', '')
    i = t.get('Programs/Big.info') or b''; check(i[0x30:0x31] == b'\2' and i[0x3a:0x42] == b'\x80\0\0\0\x80\0\0\0', 'drawer icon', i)
    us = t['S/User-Startup'].decode(); check(us == '; my own\nAssign WORK: SYS:\n;BEGIN Crate big\nAssign BIG: SYS:Programs/Big\n;END Crate big\n', 'startup block', us)
    run('install', 'big', 'YES', 'FORCE', cpu='68040'); check(tree()['S/User-Startup'].decode() == us, 'startup block not doubled', tree()['S/User-Startup'])
    rc, o = run('remove', 'big', 'YES'); t = tree(); check(t['S/User-Startup'] == open(f'{T}/us', 'rb').read() and 'C/tool' not in t and 'Programs/Big/' not in t, 'startup restored', (o, list(t)))

def t_replace_and_upgrade():
    reset(); open(f'{SYS}/Libs/z.library', 'wb').write(libv('z.library', '40.2')); open(f'{SYS}/Libs/y.library', 'wb').write(libv('y.library', '2.0')); open(f'{SYS}/C/cmd', 'wb').write(b'the original'); open(f'{SYS}/C/same', 'wb').write(b'same')
    before = tree(); R = rcp({'op': 'copyGlob', 'src': 'p/Libs/*', 'dest': 'Libs'}, {'op': 'copyGlob', 'src': 'p/C/*', 'dest': 'C'})
    v = lambda n, c, ex=(): {'id': 'p', 'version': n, 'recipe': R, 'files': [('p/Libs/z.library', libv('z.library', '39.9')), ('p/Libs/y.library', libv('y.library', '2.10')), ('p/C/cmd', c), ('p/C/same', b'same')] + list(ex)}
    publish([v('1.9', b'one', [('p/C/gone', b'g'), ('p/C/conf', b'c1')])]); add(); run('update'); rc, o = run('install', 'p', 'YES'); t = tree()
    check(rc == 0 and 'Keeping your newer z.library' in o and t['Libs/z.library'] == before['Libs/z.library'] and t['C/cmd'] == b'one' and b'2.10' in t['Libs/y.library'], 'never downgrades a library', o)
    open(f'{SYS}/C/conf', 'wb').write(b'edited'); publish([v('1.10', b'two', [('p/C/conf', b'c2')])]); rc, o = run('update'); rc, o = run('list'); check('-> 1.10' in o, 'list shows upgrade', o)
    rc, o = run('upgrade', 'YES'); t = tree(); check(rc == 0 and t['C/cmd'] == b'two' and 'C/gone' not in t and t['C/conf'] == b'c2' and 'your copy is saved' in o, 'upgrade', (o, list(t)))
    check(b'edited' in tree(HOME + '/backup').values(), 'edited copy kept', tree(HOME + '/backup').keys()); rc, o = run('upgrade', 'YES'); check('up to date' in o, 'nothing more', o)
    open(f'{SYS}/Libs/y.library', 'wb').write(libv('y.library', '3.0')); publish([v('1.11', b'three', [('p/C/conf', b'c2')])]); run('update'); rc, o = run('upgrade', 'YES'); check(rc == 0 and 'Keeping your newer y.library' in o and b'3.0' in tree()['Libs/y.library'], 'a library updated by hand is not downgraded', o)
    rc, o = run('remove', 'p', 'YES'); check(b'3.0' in tree()['Libs/y.library'] and tree()['C/cmd'] == b'the original', 'nor removed', o); open(f'{SYS}/Libs/y.library', 'wb').write(libv('y.library', '2.0')); run('install', 'p', 'YES')
    rc, o = run('remove', 'p', 'YES'); check(tree() == before, 'originals put back after upgrade+remove', (o, {k: v for k, v in tree().items() if before.get(k) != v}))

def t_refusals():
    reset(); G = lambda **k: k
    pk = [G(id='evil1', files=[('../x', b'1'), ('/S/evil', b'1')]), G(id='evil2', files=[('a//b', b'1')]), G(id='evil3', files=[('S:Startup', b'1')]),
          G(id='evil4', files=[('a/b', b'1')], recipe=rcp({'op': 'copyGlob', 'src': 'a/*', 'dest': 'Programs//S'})), G(id='evil5', files=[('a/b', b'1')], recipe=rcp({'op': 'copyGlob', 'src': 'a/*', 'dest': 'S:'})),
          G(id='evil6', files=[('a/b', b'1')], recipe=rcp({'op': 'copyGlob', 'src': 'a/b', 'dest': 'C', 'rename': 'x:y'})), G(id='noassign', files=[('a/b', b'1')], recipe=rcp({'op': 'placeFile', 'src': 'a/b', 'dest': 'NOPE:'}, s=2)),
          G(id='odd', files=[('a/b', b'1')], recipe=rcp({'op': 'formatDisk'})), G(id='cap', files=[('a', b'1')], requiredCapabilities=['teleport-v9']), G(id='notlha', raw=b'<html>no</html>' * 9),
          G(id='cpu', files=[('a', b'1')], requirements={'minCPU': '68040'}), G(id='ks', files=[('a', b'1')], requirements={'minKS': '3.2'}), G(id='mos', files=[('a', b'1')], requirements={'architecture': 'ppc-morphos'}),
          G(id='need', files=[('a', b'1')], deps=[{'id': 'nowhere'}]), G(id='needold', files=[('a', b'1')], deps=[{'id': 'okay', 'min': '9'}]), G(id='okay', files=[('okay/a', b'1')]), G(id='clash', files=[('a', b'1')], conflicts=['okay']),
          G(id='same', files=[('okay/a', b'2'), ('okay/b', b'2')]), G(id='loopa', files=[('loopa/a', b'2')], deps=[{'id': 'loopb'}]), G(id='loopb', files=[('loopb/a', b'2')], deps=[{'id': 'loopa'}]),
          G(id='cut', files=[('a', b'1' * 999)], url=URL + '/cut/mine/cut-1.0.lha'), G(id='hop', files=[('hop/a', b'1')], url=URL + '/hop/mine/hop-1.0.lha'), G(id='far', files=[('far/a', b'1')], url=URL + '/far/mine/far-1.0.lha'), G(id='near', files=[('near/a', b'1')], url=URL + '/near/x.lha'), G(id='tls', files=[('a', b'1')], url=URL + '/tls/x.lha'), G(id='loop', files=[('a', b'1')], url=URL + '/loop'), G(id='swap', files=[('a', b'good')])]
    trunc = lha([('t/a', b'A' * 5000), ('t/b', b'B' * 5000)]); dam = bytearray(trunc); dam[-20] ^= 1; pk += [G(id='trunc', raw=trunc[:-900]), G(id='damaged', raw=bytes(dam))]
    publish(pk); s = lha([('a', b'evil')]); open(f'{WEB}/mine/swap-1.0.lha', 'wb').write(s); add(); rc, o = run('update'); check(rc == 0, 'update', o); before = tree()
    want = dict(evil1='unsafe', evil2='unsafe', evil3='unsafe', evil4='unsafe', evil5='does not allow', evil6='unsafe', noassign='does not exist', odd='does not know', cap='does not have', notlha='not an LHA', cpu='needs a 68040', ks='AmigaOS 3.2', mos='another system',
                need='none of your repositories', needold='only 1.0', cut='broke|cut short|not the size', tls='https', loop='redirected', swap='wrong checksum|not the size', trunc='cut short', damaged='could not be unpacked')
    for i, w in want.items():
        rc, o = run('install', i, 'YES', 'KS=40', bin='crate-faults') if i == 'ks' else run('install', i, 'YES'); check(rc and any(x in o for x in w.split('|')) and tree() == before, f'refuses {i}', (o, [k for k in tree() if k not in before]))
    rc, o = run('install', 'okay', 'YES'); rc, o = run('install', 'clash', 'YES'); check(rc and 'next to okay' in o, 'conflict', o)
    rc, o = run('install', 'same', 'YES'); check(rc and 'belongs to okay' in o and tree()['Programs/okay/a'] == b'1', "another package's file is safe", o)
    rc, o = run('install', 'loopa', 'hop', 'far', 'near', 'YES'); check(rc == 0 and 'Programs/far/a' in tree() and 'Programs/near/a' in tree() and tree().get('Programs/loopb/a') == b'2' and 'Programs/hop/a' in tree(), 'dependency loop and redirect', o)
    publish(pk, ser=5); rc, o = run('update'); check(rc and 'older' in o, 'rollback refused', o)
    publish(pk, k=K.generate()); rc, o = run('update'); check(rc and 'signature' in o, 'wrong key refused', o)
    publish(pk, schema=2); rc, o = run('update'); check(rc and 'newer format' in o, 'newer schema refused', o); rc, o = run('info', 'okay'); check(rc == 0, 'catalogue kept', o)

def t_system():
    reset(); open(f'{SYS}/Libs/muimaster.library', 'wb').write(libv('muimaster.library', '20.6817'))
    publish([{'id': 'mui38', 'version': '3.8', 'files': [('MUI/Libs/muimaster.library', libv('muimaster.library', '19.35'))]}, {'id': 'muiapp', 'files': [('muiapp/x', b'1')], 'deps': [{'id': 'mui38'}]}, {'id': 'v020', 'files': [('v/x', b'2')], 'provides': ['vv'], 'requirements': {'minCPU': '68020'}}, {'id': 'v000', 'files': [('v/x', b'0')], 'provides': ['vv']}, {'id': 'vuser', 'files': [('vuser/x', b'1')], 'deps': [{'id': 'vv'}]}])
    publish([{'id': 'muiapp', 'version': '5', 'files': [('muiapp/x', b'other')]}], repo='two')
    add(); add('two', ''[:0] or PUB); run('update'); rc, o = run('install', 'muiapp', 'YES'); check(rc == 0 and 'already have' in o and b'20.6817' in tree()['Libs/muimaster.library'] and 'Programs/MUI/' not in tree(), 'MUI installed by hand is respected', o)
    rc, o = run('install', 'mui38', 'YES'); check(rc == 5 and 'by hand' in o, 'asks before mixing', o)
    rc, o = run('upgrade', 'YES'); check('up to date' in o, 'upgrades stay with their source', o)
    rc, o = run('install', 'two:muiapp', 'YES'); check(rc == 0 and tree()['Programs/muiapp/x'] == b'other', 'repo:package', o)
    rc, o = run('install', 'vuser', 'YES'); check(tree().get('Programs/v/x') == b'0', '68000 gets the 68000 build', o); reset()
    run('repo', 'remove', 'amipkg'); publish([{'id': 'a', 'files': [('a/x', b'1')]}]); rc, o = run('repo', 'add', 'uns', f'{URL}/mine'); check(rc == 5, 'unsigned needs a yes', o); rc, o = run('repo', 'add', 'uns', f'{URL}/mine', 'YES'); check(rc == 0, 'unsigned with yes', o); run('repo', 'up', 'uns'); rc, o = run('update'); check('UNSIGNED' in o, 'labelled', o)
    os.makedirs(f'{SYS}/Tools'); run('drawer', 'SYS:Tools'); run('install', 'a', 'YES'); check(tree().get('Tools/a/x') == b'1', 'chosen programs drawer', list(tree()))

def t_aminet():
    """Aminet: the real index, made-up archives at real paths."""
    import gzip, random; A = UP + '/ref/aminet'; X = lambda *a, **k: run(*a, bin='crate-faults', **k)
    reset(); run('repo', 'remove', 'amipkg'); open(f'{HOME}/amhost', 'w').write(f'127.0.0.1:{PORT}')
    [shutil.copy(f'{A}/{f}', WEB) for f in ('INDEX.gz', 'TREE')]
    rc, o = X('aminet', 'mail'); check(rc == 5 and 'aminet get' in o, 'says how to start', o)
    rc, o = X('aminet', 'get'); check(rc == 0 and '86255 files in 363 drawers' in o, 'index built', o); print('  index on disk:', os.path.getsize(f'{HOME}/aminet.idx') // 1024, 'KB')
    d = open(f'{HOME}/aminet.idx', 'rb').read(); body = struct.unpack('>I', d[16:20])[0]; i = 32; mine = []
    while i < body:
        age = d[i] << 8 | d[i + 1]; a = d.index(b'\0', i + 2); b = d.index(b'\0', a + 1); c = d.index(b'\0', b + 1); mine.append((d[i + 2:a], age, d[a + 1:b], d[b + 1:c])); i = c + 1
    want = [];
    for l in open(f'{A}/INDEX', 'rb').read().split(b'\n'):
        if l and l[:1] != b'|': m = re.match(rb'^(\S+) +(\S+) +(\S+) +(\d+) (.*)$', l); want.append((m[1], int(m[4]), m[3], bytes(32 if 127 <= x < 160 or x < 32 else x for x in m[5])))
    check(mine == want, 'every entry survives', [x for x in zip(mine, want) if x[0] != x[1]][:3])
    idx = open(f'{A}/INDEX', encoding='latin1').read().split('\n'); lc = lambda s: s.lower()
    for q in ('mail', 'directory opus', 'mod player', 'util/libs mui', 'zzzz', 'x'):
        n = 0
        for l in idx:
            if l and l[0] != '|':
                m = re.match(r'^(\S+) +(\S+) +(\S+) +(\d+) (.*)$', l); n += all(w in lc(m[1]) or w in lc(m[5]) or w in m[2] for w in q.split())
        rc, o = X('aminet', *q.split()); check(f'{n} found' in o, f'search {q}', (n, o[-300:]))
    rc, o = X('aminet', 'new'); check('603 found' in o or rc == 0, 'new', o[-200:])
    def put(path, files, readme=None, raw=None):
        p = f'{WEB}/{path}'; os.makedirs(os.path.dirname(p), exist_ok=True); open(p, 'wb').write(raw if raw is not None else lha(files))
        if readme is not None: open(p.rsplit('.', 1)[0] + '.readme', 'w', encoding='latin1').write(readme)
    H_ = 'Short: S\nAuthor: x\nVersion: {}\nArchitecture: {}\n\nbody'.format; ex = {l.split()[1] + '/' + l.split()[0] for l in idx if l and l[0] != '|'}; P = lambda pre, n=0: sorted(x for x in ex if x.startswith(pre) and x.endswith('.lha'))[n]
    put('util/app/IconAction.lha', [('IconAction/IA', HUNK), ('IconAction/Install', b'(copy)'), ('IconAction.info', b'i')], H_('0.2', 'm68k-amigaos'))
    rc, o = X('info', 'aminet:util/app/IconAction'); check('body' in o, 'readme shown', o)
    rc, o = X('install', 'aminet:util/app/IconAction', 'YES'); t = tree(); check(rc == 0 and 'Programs/IconAction/IA' in t and 'its own installer' in o and 'nothing there is signed' in o, 'own drawer', (o, list(t))); print('\n'.join('  | ' + l for l in o.splitlines()))
    rc, o = X('install', 'aminet:util/app/IconAction.lha', 'YES'); check('already installed' in o, 'not twice', o)
    rc, o = X('list'); check('util.app.iconaction' in o and 'newer' not in o, 'listed', o); rc, o = X('upgrade', 'YES'); check('up to date' in o, 'nothing newer', o)
    a = P('util/libs/', 40); L = [('Libs/020/foo.library', libv('foo.library', '2.0') + b'20'), ('Libs/foo.library', libv('foo.library', '2.0')), ('Libs/morphos/foo.library', b'ppc'), ('ppc-os4/bar.library', b'x'), ('dup/a/baz.library', b'1'), ('dup/b/baz.library', b'2'), ('readme', b'r')]
    put(a, L, H_('2', '')); open(f'{SYS}/Libs/foo.library', 'wb').write(libv('foo.library', '1.0'))
    rc, o = X('install', 'aminet:' + a, 'YES'); t = tree(); check(rc == 0 and t['Libs/foo.library'] == L[1][1] and 'Libs/bar.library' not in t and 'Libs/baz.library' not in t, 'library: 68000 build, only when certain', (o, [x for x in t if 'Libs' in x]))
    rc, o = X('install', 'aminet:' + a, 'YES', 'FORCE', cpu='68020'); check(tree()['Libs/foo.library'] == L[0][1], 'library: 68020 build', o)
    i = a.replace('/', '.').lower()[:-4]; i = re.sub('[^a-z0-9._-]', '-', i); rc, o = X('remove', i, 'YES'); check(rc == 0 and b'1.0' in tree()['Libs/foo.library'], 'old library put back', o)
    b = P('util/misc/', 7); put(b, [('Foo/x', b'1'), ('Foo/Libs/foo.library', libv('foo.library', '9.0'))], H_('-', 'm68k-amigaos >= 2.0.4;ppc-morphos')); rc, o = X('install', 'aminet:' + b, 'YES'); check(rc == 0 and b'1.0' in tree()['Libs/foo.library'], 'a program never replaces a library', o)
    for n, (arch, w) in enumerate((('ppc-morphos', 'another system'), ('ppc-amigaos >= 4.0', 'another system'), ('m68k-amigaos >= 3.2.0', 'AmigaOS 3.2'), ('m68k-amigaos >= 3.1.4', 'AmigaOS 3.1.4'))):
        c = P('util/wb/', 20 + n); put(c, [('W/x', b'1')], H_('1', arch)); rc, o = X('install', 'aminet:' + c, 'YES', 'KS=40'); check(rc and w in o, f'refuses {arch}', o)
    c = P('util/wb/', 30); put(c, [('W3/x', b'1')], H_('1', 'm68k-amigaos >= 3.0.0')); rc, o = X('install', 'aminet:' + c, 'YES', 'KS=40'); check(rc == 0, 'accepts 3.0 on 3.1', o)
    m = P('mods/techn/', 3); put(m, [('song.mod', b'M.K.')]); rc, o = X('install', 'aminet:' + m, 'YES'); check(rc == 0 and tree().get('Downloads/song.mod') == b'M.K.', 'one module, no drawer', (o, [x for x in tree() if 'Down' in x]))
    j = sorted(x for x in ex if x.endswith('.jpg'))[5]; put(j, None, H_('1', 'generic'), raw=b'\xff\xd8jpeg' * 3000); rc, o = X('install', 'aminet:' + j, 'YES'); check(rc == 0 and tree().get('Downloads/' + j.split('/')[-1]) == b'\xff\xd8jpeg' * 3000, 'a picture as it is', o)
    s = P('util/cli/', 5); put(s, [('C/tool', HUNK), ('C/tool.info', b'i')], ''); rc, o = X('install', 'aminet:' + s, 'YES'); check(rc == 0 and 'Programs/C/tool' not in tree(), 'a drawer called C is not a program', o)
    v = P('util/cli/', 9); put(v, [('../x', b'1')], ''); rc, o = X('install', 'aminet:' + v, 'YES'); check(rc and 'unsafe' in o, 'unsafe names refused', o)
    rc, o = X('install', 'aminet:util/app/NotThere'); check(rc and 'no file called' in o, 'unknown', o); rc, o = X('repo', 'add', 'aminet', URL); check(rc == 5, 'name reserved', o)
    # a newer upload appears
    new = '\n'.join(re.sub(r'(util/app +)\S+( +)\d+', r'\1 99K\2  0', l) if l.startswith('IconAction.lha') else l for l in idx).replace('28-Dec-2026', '28-Dec-2030'); open(f'{WEB}/INDEX.gz', 'wb').write(gzip.compress(new.encode('latin1')))
    put('util/app/IconAction.lha', [('IconAction/IA', HUNK + b'new')], H_('0.3', 'm68k-amigaos')); rc, o = X('aminet', 'get'); rc, o = X('list'); check('newer upload' in o, 'update noticed', o)
    rc, o = X('upgrade', 'YES'); t = tree(); check(rc == 0 and t['Programs/IconAction/IA'] == HUNK + b'new' and 'Programs/IconAction/Install' not in t, 'upgraded', o); rc, o = X('list'); check('0.3' in o, 'new version', o)
    good = open(f'{HOME}/aminet.idx', 'rb').read(); z = bytearray(open(f'{WEB}/INDEX.gz', 'rb').read()); z[900000] ^= 4; open(f'{WEB}/INDEX.gz', 'wb').write(z); rc, o = X('aminet', 'get'); check(rc and 'damaged' in o and open(f'{HOME}/aminet.idx', 'rb').read() == good and not os.path.exists(f'{HOME}/aminet.new'), 'damaged list refused, old one kept', o)
    for i in ('util.app.iconaction',): rc, o = X('remove', i, 'YES'); check(rc == 0 and 'Programs/IconAction/IA' not in tree(), 'removed', o)

def t_chunked():
    reset(); big = bytes(range(256)) * 300
    publish([{'id': i, 'files': [(i + '/a', big)], 'url': f'{URL}/{m}/mine/{i}-1.0.lha'} for i, m in (('good', 'chunk'), ('half', 'chunkcut'), ('bad', 'chunkbad'))]); add('mine'); run('update')
    rc, o = run('install', 'good', 'YES'); check(rc == 0 and tree().get('Programs/good/a') == big, 'chunked reply', o)
    for i, w in (('half', 'cut short'), ('bad', 'no sense')): rc, o = run('install', i, 'YES'); check(rc and w in o and f'Programs/{i}/a' not in tree(), f'chunked: {i}', o)
    run('repo', 'add', 'inparts', f'{URL}/chunk/mine', PUB); rc, o = run('update'); check(rc == 0 and 'inparts' in o, 'chunked catalogue', o)

def gzip_(files, **k):
    b = io.BytesIO(); z = zipfile.ZipFile(b, 'w', k.get('m', zipfile.ZIP_DEFLATED))
    for n, d in files: z.writestr(zipfile.ZipInfo(n) if n.endswith('/') else n, d)
    z.close(); return b.getvalue()
def ghrel(tag, files, digest=True, **k):
    """A release as GitHub's own API describes it, with the uploaded files on our server."""
    os.makedirs(f'{WEB}/gh', exist_ok=True); A = []
    for n, d in files.items():
        open(f'{WEB}/gh/{tag}-{n}', 'wb').write(d)
        A.append({'url': 'https://api.github.com/x', 'id': 7, 'name': n, 'label': None, 'uploader': {'login': 'o', 'name': 'nested'}, 'content_type': 'application/x-lha', 'state': 'uploaded', 'size': len(d), 'digest': 'sha256:' + hashlib.sha256(d).hexdigest() if digest else None, 'download_count': 3, 'browser_download_url': f'{URL}/hop/gh/{tag}-{n}'})
    return {'url': 'x', 'author': {'login': 'o', 'name': 'x'}, 'tag_name': tag, 'name': k.get('name', 'Release ' + tag), 'draft': False, 'prerelease': False, 'published_at': '2026-03-09T10:11:12Z', 'assets': A, 'body': 'Notes "quoted" \\ \u00e9 ' * 40}
def t_github():
    F = 'crate-faults'; go = lambda *a, **k: run(*a, bin=F, **k)
    def fresh(): reset(); GH.clear(); GHLOG.clear(); open(f'{HOME}/ghhost', 'w').write(URL + '\n'); run('repo', 'remove', 'amipkg')
    prog = lambda v: lha([('Tool/Tool', HUNK + v.encode()), ('Tool/Tool.guide', b'guide'), ('Tool.info', b'\xe3\x10' + b'\0' * 90)])
    fresh(); GH['an-owner/Tool/releases/latest'] = ghrel('v1.2', {'Tool-1.2-src.lha': b'no', 'tool_os4.lha': b'no', 'Tool-1.2.lha': prog('1.2'), 'Tool-win32.zip': b'no', 'Tool.adf': b'no'}); GH['an-owner/Tool'] = {'name': 'Tool', 'description': 'Does a "thing" caf\u00e9', 'owner': {'description': 'no'}}
    rc, o = go('github', 'https://github.com/an-owner/Tool/releases'); check(rc == 0 and 'Tool 1.2, as Tool-1.2.lha' in o and 'install tool' in o, 'follow a project', o); print('\n'.join('  | ' + l for l in o.splitlines()))
    rc, o = go('github', 'an-owner/tool'); check(rc == 5 and 'already have' in o, 'not twice', o)
    rc, o = go('info', 'tool'); check('1.2' in o and 'Does a "thing" caf' in o and 'GitHub' in o, 'described', o)
    rc, o = go('install', 'tool', 'YES'); check(rc == 0 and tree().get('Programs/Tool/Tool') == HUNK + b'1.2' and 'github.com/an-owner/Tool, over https' in o and 'UNSIGNED' not in o, 'install from GitHub', o); print('\n'.join('  | ' + l for l in o.splitlines()))
    rc, o = go('repo'); check('GitHub project' in o, 'listed as a source', o)
    n = len(GHLOG); rc, o = go('update'); check(rc == 0 and len(GHLOG) == n + 1, 'one question per update', (o, GHLOG))
    rc, o = go('upgrade', 'YES'); check('up to date' in o, 'nothing newer', o)
    GH['an-owner/Tool/releases/latest'] = ghrel('v1.10', {'Tool-1.10.lha': prog('1.10')}, digest=False); go('update'); rc, o = go('upgrade', 'YES')
    check(rc == 0 and tree().get('Programs/Tool/Tool') == HUNK + b'1.10', 'upgrade, to a file without a checksum', o)
    rc, o = go('verify'); check(rc == 0, 'verify', o)
    rc, o = go('undo', 'YES'); check(rc == 0 and tree().get('Programs/Tool/Tool') == HUNK + b'1.2', 'undo', o); rc, o = go('upgrade', 'YES'); check(rc == 0, 'and up again', o)
    GH['an-owner/Tool/releases/latest'] = ghrel('v1.11', {'Tool-1.11.lha': prog('1.11')}); go('update'); go('upgrade', 'YES'); rc, o = go('undo', 'YES'); check(rc == 0 and tree().get('Programs/Tool/Tool') == HUNK + b'1.10', 'undo to one without a checksum', o)
    for c, w in ((403, '60 questions'), (429, '60 questions'), (500, 'could not be asked'), (b'{"tag_name": "v9", "assets": [{"name"', 'makes no sense'), (b'<html>', 'makes no sense')):      # what goes wrong leaves the old entry be
        GH['an-owner/Tool/releases/latest'] = c; rc, o = go('update'); check(rc and w in o, f'GitHub says {str(c)[:20]}', o); rc, o = go('info', 'tool'); check('1.11' in o, 'the last known release stays', o)
    r = ghrel('v2', {'Tool-2.lha': prog('2')}); open(f'{WEB}/gh/v2-Tool-2.lha', 'ab').write(b'x'); GH['an-owner/Tool/releases/latest'] = r; go('update'); rc, o = go('upgrade', 'YES'); check(rc and tree().get('Programs/Tool/Tool') == HUNK + b'1.10', 'a swapped file is refused', o)
    r = ghrel('v3', {'Tool-3.lha': prog('3')}, digest=False); open(f'{WEB}/gh/v3-Tool-3.lha', 'ab').write(b'x'); GH['an-owner/Tool/releases/latest'] = r; go('update'); rc, o = go('upgrade', 'YES'); check(rc and tree().get('Programs/Tool/Tool') == HUNK + b'1.10', 'so is one of another size', o)
    rc, o = run('info', 'tool'); check(MEM or 'checksum' in o or 'trusted' in o, 'the real program wants https for one without a checksum', o)
    rc, o = go('repo', 'remove', 'tool'); rc, o = go('list'); check('tool' in o.lower(), 'stays installed without its source', o)
    # which file, which version, which name
    fresh(); pick = lambda files, cpu='68000', word=(), tag='1.0': (GH.__setitem__('o/p/releases/latest', ghrel(tag, {f: prog('1') for f in files})), go('github', 'o/p', *word, cpu=cpu), go('repo', 'remove', 'p'))[1][1]
    for files, cpu, word, want in ((['a-68020.lha', 'a-68000.lha'], '68000', (), 'a-68000.lha'), (['a-68020.lha', 'a-68000.lha'], '68020', (), 'a-68020.lha'), (['a_ppc.lha', 'a_MorphOS.lha', 'a-aros.zip', 'a.zip'], '68000', (), 'a.zip'), (['a.zip', 'a.lha'], '68000', (), 'a.lha'),
        (['one.lha', 'two.lha'], '68000', ('two',), 'two.lha'), (['a_os3.lha', 'a_os4.lha'], '68000', (), 'a_os3.lha'), (['Mosaic.lha'], '68000', (), 'Mosaic.lha'), (['a-linux.zip', 'a-amiga.zip'], '68000', (), 'a-amiga.zip')):
        o = pick(files, cpu, word); check(f'as {want}.' in o, f'picks {want} of {files} on {cpu}', o)
    o = pick(['one.lha', 'two.lha']); check('as one.lha' in o and 'It also has two.lha.' in o, 'says when there is more to choose from', o); rc, o = go('github', 'github.com/o/p#two'); check('as two.lha' in o, 'a word behind #', o); go('repo', 'remove', 'p')
    for files, cpu, word in ((['a.tar.gz', 'a.exe'], '68000', ()), (['a-68060.lha'], '68000', ()), (['one.lha'], '68000', ('two',))): o = pick(files, cpu, word); check('looks right for this Amiga' in o and files[0] in o and 'not added' in o, f'none of {files}', o)
    for tag, v in (('v2.4.6', '2.4.6'), ('igame-3.0', '3.0'), ('Release_1_2', '1.2'), ('1.0-beta2', '1.0-beta2'), ('os3-v5', '5'), ('68k-1.4', '1.4'), ('nightly', '1.0'), ('r12', '12')): o = pick(['a.lha'], tag=tag) if tag != 'nightly' else (GH.__setitem__('o/p/releases/latest', ghrel(tag, {'a.lha': prog('1')}, name='Nightly')), go('github', 'o/p'), go('repo', 'remove', 'p'))[1][1]; check(f'p {v if tag != "nightly" else "2026.03.09"},' in o, f'version of {tag}', o)
    for bad in ('github.com/o', 'http://example.org/o/p', 'https://github.com/o/p|x', 'github.com/../p', '', 'https://gitlab.com/o/p'): rc, o = go('github', bad); check(rc == 5 and "Give a project's address" in o, f'refuses {bad!r}', o)
    GH.clear(); rc, o = go('github', 'o/none'); check(rc == 5 and 'no public project' in o, 'no such project', o); GH['o/none/releases?per_page=8'] = []; rc, o = go('github', 'o/none'); check(rc == 5 and 'not released any files' in o, 'no releases', o)
    GH['o/pre/releases?per_page=8'] = [ghrel('0.3', {'pre.exe': b'1'}), ghrel('0.2', {'pre.lha': prog('0.2')})]; rc, o = go('github', 'o/pre'); check(rc == 0 and 'pre 0.2' in o, 'only test releases', o)
    GH['x/pre/releases/latest'] = ghrel('7', {'pre.lha': lha([('Other/Other', HUNK)])}); rc, o = go('github', 'x/pre.git'); check(rc == 0 and 'goes by pre-github' in o, 'a name that is taken', o)
    rc, o = go('install', 'pre', 'pre-github', 'YES'); check(rc == 0, 'both install', o)
    for i in range(3, 40): GH[f'o/n{i}/releases/latest'] = ghrel(f'{i}', {f'n{i}.lha': prog('1')})
    for i in range(3, 6): rc, o = go('github', f'github.com/o/n{i}'); check(rc == 0, 'several', o)
    # .zip files
    fresh(); big = bytes(range(256)) * 400; files = [('App/', b''), ('App/App', HUNK), ('App/data/big', big), ('App/leeg', b''), ('App/caf\u00e9', b'accent'), ('__MACOSX/App/._App', b'junk'), ('App/.DS_Store', b'junk')]
    for m, n in ((zipfile.ZIP_DEFLATED, 'packed'), (zipfile.ZIP_STORED, 'stored')):
        fresh(); GH['o/app/releases/latest'] = ghrel('1.0', {'app.zip': gzip_(files, m=m)}); go('github', 'o/app'); rc, o = go('install', 'app', 'YES'); t = tree(); got = {k.split('/')[-1]: v for k, v in t.items() if 'Programs/' in k and v is not None}
        check(rc == 0 and got.get('big') == big and got.get('App') == HUNK and got.get('leeg') == b'' and b'accent' in got.values() and b'junk' not in got.values(), f'.zip, {n}', (o, list(got))); rc, o = go('verify'); check(rc == 0, 'verify a .zip', o)
        rc, o = go('remove', 'app', 'YES'); check(rc == 0 and not [k for k in tree() if 'App' in k], 'and gone', (o, list(tree())))
    z = gzip_(files); evil = lambda n: gzip_([(n, b'x'), ('ok', b'y')]); lock = bytearray(z); c = lock.find(b'PK\1\2', lock.find(b'PK\1\2') + 1); lock[c + 8] |= 1
    bads = [('cut', z[:len(z) // 2]), ('no end', z[:-30]), ('up', evil('../x')), ('disk', evil('SYS:C/x')), ('locked', bytes(lock)), ('lzma', gzip_(files, m=zipfile.ZIP_LZMA)), ('empty', gzip_([])), ('only PK', b'PK\3\4' + b'\0' * 40)]
    rnd = random.Random(5)
    for i in range(60): d = bytearray(z); [d.__setitem__(rnd.randrange(4, len(d)), rnd.randrange(256)) for _ in range(rnd.choice((1, 3, 12)))]; bads.append((f'damaged {i}', bytes(d)))
    good = None
    for n, d in bads:
        shutil.rmtree(f'{SYS}/Programs', ignore_errors=True); shutil.rmtree(f'{HOME}/db', ignore_errors=True); GH['o/app/releases/latest'] = ghrel('1.0', {'app.zip': d}); go('update'); rc, o = go('install', 'app', 'YES'); t = tree(); big_ = [v for k, v in t.items() if k.endswith('/big')]
        ok = rc != 0 and not [k for k, v in t.items() if k.startswith('Programs/') and v is not None]
        if n.startswith('damaged'): ok = ok or (rc == 0 and all(v in (HUNK, big, b'', b'accent', b'junk') for k, v in t.items() if k.startswith('Programs/') and v is not None))      # a flipped name or date is no harm
        check(ok and 'power cut' not in o and rc in (0, 5, 10), f'.zip: {n}', (rc, o, list(t)))
    fresh(); publish([{'id': 'z', 'raw': gzip_([('Z/z', HUNK)])}]); add(); run('update'); rc, o = run('install', 'z', 'YES'); check(rc == 0 and tree().get('Programs/z/Z/z', tree().get('Programs/Z/z')) == HUNK, 'a .zip in an ordinary source', (o, list(tree())))
    publish([{'id': 'n', 'archive': {'url': 'https://x.org/a.lha', 'httpsOnly': True, 'sizeBytes': 50}, 'files': [('a', b'b')]}]); run('update'); rc, o = run('install', 'n', 'YES'); check(rc and 'checksum' in o, 'no other source may leave out the checksum', o)

def t_amissl():
    """Without AmiSSL nothing on a secure site can be had, AmiSSL itself included."""
    A = open(UP + '/packages/archives/amissl-5.27.lha', 'rb').read(); R = json.load(open(UP + '/packages/packages/amissl.json')); app = {'id': 'far', 'files': [('Far/Far', HUNK)], 'url': 'https://127.0.0.1:1/far.lha'}
    def fresh(two=True):
        reset(); open(f'{SYS}/S/User-Startup', 'w').write('; mine\n'); publish([{'id': 'amissl', 'name': 'Theirs', 'version': '5.27', 'raw': A, 'url': 'https://127.0.0.1:1/a.lha'}, app], repo='first'); add('first')
        if two: publish([dict(R, raw=A)], repo='second'); run('repo', 'add', 'second', f'{URL}/second', PUB)
        run('update')
    fresh(); rc, o = run('install', 'amissl', 'YES', cpu='68020'); t = tree(); su = t['S/User-Startup'].decode()
    check(rc == 0 and 'from second' in o and 'Libs/amisslmaster.library' in t and len(t.get('Libs/AmiSSL/amissl_v362.library', b'')) > 3000000 and [k for k in t if k.startswith('Programs/AmiSSL/Certs/')] and 'AmiSSL: SYS:Programs/AmiSSL' in su, 'AmiSSL from a plain address', (o, [k for k in t if 'Certs' not in k and 'Doc' not in k], su))
    rc, o = run('verify'); check(rc == 0, 'verify', o); rc, o = run('remove', 'amissl', 'YES'); check(rc == 0 and tree()['S/User-Startup'] == b'; mine\n' and 'Libs/amisslmaster.library' not in tree(), 'and gone', (o, tree()['S/User-Startup']))
    fresh(); rc, o = run('install', 'far', 'DRYRUN', cpu='68020'); check('AmiSSL, so it comes first' in o and o.index('AmiSSL 5.27') < o.index('Far 1.0'), 'AmiSSL goes first', o)
    rc, o = run('install', 'far', 'YES'); check(rc and '68020 or better' in o, 'not on a 68000', o)
    fresh(False); rc, o = run('install', 'far', 'YES', cpu='68020'); check(rc and 'takes AmiSSL' in o, 'nobody has it on a plain address', o)
    rc, o = run('github', 'o/p', cpu='68020'); check(rc == 5 and 'takes AmiSSL' in o and 'o/p' not in open(f'{HOME}/repos.txt').read(), 'GitHub without it', o)
    fresh(); rc, o = run('github', 'o/p', cpu='68020'); check(rc and 'comes first' in o and 'YES' in o and 'Libs/amisslmaster.library' not in tree(), 'GitHub offers it, and asks', o)

def t_self():
    """Crate lists, checks and updates itself, in its own drawer."""
    reset(); exe = lambda b='crate': open(f'{BLD}/{b}.bin', 'rb').read(); ver = re.search(rb'VERSION "([\d.]+)"', open(HERE + '/../src/app.h', 'rb').read())[1].decode()
    rc, o = run('list'); check(re.search(rf'crate +{re.escape(ver)} ', o), 'lists itself', o); rc, o = run('verify'); check(rc == 0, 'verifies itself', o); rc, o = run('remove', 'crate', 'YES'); check(rc and 'cannot remove itself' in o, 'does not remove itself', o)
    new = exe().replace(f'$VER: Crate {ver} '.encode(), f'$VER: Crate {"99".ljust(len(ver))} '.encode()); check(new != exe(), 'made a newer one'); pk = lambda v, b, repo: publish([{'id': 'crate', 'version': v, 'name': 'Crate', 'files': [('Crate/crate', b), ('Crate/crate.info', b'new icon'), ('Crate/ReadMe', b'read me')]}], repo=repo)
    pk('99', exe(), 'other'); run('repo', 'add', 'other', f'{URL}/other', PUB); run('update'); rc, o = run('upgrade', 'YES'); check('up to date' in o, 'only its own source may update it', o)
    pk('99', new, 'gs'); run('repo', 'add', 'gearseekers', f'{URL}/gs', PUB); run('update'); open(f'{HOME}/crate.info', 'wb').write(b'my icon'); rc, o = run('list'); check('-> 99' in o, 'sees its update', o)
    rc, o = run('upgrade', 'YES'); check(rc == 0 and open(f'{HOME}/crate', 'rb').read() == new and open(f'{HOME}/crate.info', 'rb').read() == b'my icon' and open(f'{HOME}/ReadMe', 'rb').read() == b'read me' and 'start it again' in o and 'Programs/' not in tree(), 'updates itself, keeps the icon', (o, list(tree())))
    rc, o = run('list'); check(re.search(r'crate +99 ', o) and '->' not in o, 'knows it is new', o); rc, o = run('list', bin='crate-previous'); check(re.search(r'crate +99 ', o), 'running the spare changes nothing', o)
    open(f'{HOME}/crate', 'wb').write(exe()); rc, o = run('list'); check(re.search(rf'crate +{re.escape(ver)} ', o) and '-> 99' in o, 'a copy put there by hand is noticed', o)
    n = 0
    while True:                                            # power cuts in the middle of updating itself
        shutil.copy(f'{BLD}/crate.bin', f'{HOME}/crate'); shutil.rmtree(f'{HOME}/db'); os.path.exists(f'{HOME}/ReadMe') and os.remove(f'{HOME}/ReadMe'); run('list')
        rc, o = run('upgrade', 'YES', f'FAULT={n}', bin='crate-faults')
        if 'power cut' not in o: break
        sp = f'{HOME}/crate-previous'; gone = not os.path.exists(f'{HOME}/crate'); rc, o2 = run('list', bin='crate-previous' if gone else 'crate'); check(rc == 0, 'repairs', o2); b = open(f'{HOME}/crate', 'rb').read() if os.path.exists(f'{HOME}/crate') else None; check(b in (exe(), new), f'self-update: cut {n} leaves a whole program', (o, o2)); n += 1
    print(f'  {n} power cuts while updating itself')

def t_where():
    """Sizes, and choosing the drawer something goes into."""
    reset(); os.makedirs(f'{SYS}/Tools'); G = lambda d, *o: rcp({'op': 'copyGlob', 'src': 'x/*', 'dest': d, 'recursive': True}, *o)
    f = [('x/a', HUNK * 40), ('x/s/b', b'2')]; mk = lambda v: [{'id': 'plain', 'version': v, 'files': [('plain/a', v.encode() + b'x' * 3000), ('plain.info', b'i')]}, {'id': 'rec', 'version': v, 'files': f + [('x/v', v.encode())], 'recipe': G('Programs/Rec', {'op': 'copyGlob', 'src': 'x/a', 'dest': 'Libs'}, {'op': 'drawerIcon', 'dest': 'Programs/Rec.info', 'src': 'no'})},
        {'id': 'addon', 'version': v, 'files': [('x/plug', b'p')], 'recipe': G('Programs/Rec/Plugins'), 'deps': [{'id': 'rec'}]}, {'id': 'fix', 'version': v, 'files': f + [('st', b'Assign F: SYS:Programs/Fix\n')], 'recipe': G('Programs/Fix', {'op': 'scriptInject', 'target': 'S:User-Startup', 'overlay': 'st', 'marker': 'F'})}, {'id': 'libs', 'version': v, 'files': f, 'recipe': G('Libs')}]
    publish(mk('1')); add(); run('update'); rc, o = run('search', 'plain'); check('KB' in o, 'search shows sizes', o)
    rc, o = run('install', 'plain', 'rec', 'DRYRUN'); check('Goes into SYS:Programs' in o or 'Goes into sys:Programs' in o.replace('SYS', 'sys'), 'says where', o); check(re.search(r'\d+ KB to download, from mine', o) and re.search(r'2 packages, \d+ KB to download\.', o), 'says how big', o); print('\n'.join('  | ' + l for l in o.splitlines()))
    rc, o = run('install', 'plain', 'rec', 'TO', 'SYS:Tools', 'YES'); t = tree(); check(rc == 0 and 'Tools/plain/a' in t and 'Tools/plain.info' in t and 'Tools/Rec/s/b' in t and 'Libs/a' in t and 'Programs/' not in t, 'chosen drawer', (o, list(t)))
    rc, o = run('info', 'rec'); check('in ' in o and 'Tools' in o, 'info says where', o)
    rc, o = run('install', 'addon', 'YES'); check('Tools/Rec/Plugins/plug' in tree(), 'an add-on follows what it adds to', (o, list(tree())))
    rc, o = run('install', 'fix', 'TO=SYS:Tools', 'YES'); check(rc and 'not a choice' in o and 'Programs/Fix/a' not in tree(), 'startup lines pin it', o); rc, o = run('install', 'fix', 'YES'); check(rc == 0 and 'Programs/Fix/a' in tree() and 'expect it there' in o, 'pinned', o)
    rc, o = run('install', 'libs', 'YES'); check('system' in o, 'system only', o); before = {k for k in tree()}
    for bad in ('NOPE:x', 'SYS:Tools/plain/a', ''): rc, o = run('install', 'plain', 'FORCE', 'YES', 'TO', bad); check(rc and 'not a drawer' in o, f'refuses {bad!r}', o)
    rc, o = run('install', 'plain', 'TO', 'SYS:Else', 'YES', 'FORCE'); check(rc and 'To move it' in o, 'no silent second copy', o)
    os.makedirs(f'{SYS}/Other'); run('drawer', 'SYS:Other'); publish(mk('2')); run('update'); rc, o = run('upgrade', 'YES'); t = tree(); check(rc == 0 and t['Tools/plain/a'][:1] == b'2' and t['Tools/Rec/v'] == b'2' and not [k for k in t if k.startswith('Other/') and k != 'Other/'] and set(t) == before | {'Other/'}, 'upgrades stay where it is', (o, set(t) ^ before))
    rc, o = run('remove', 'addon', 'YES'); rc, o = run('remove', 'rec', 'plain', 'fix', 'libs', 'YES'); t = tree(); check(rc == 0 and not [k for k in t if 'lain' in k or 'Rec' in k or 'Fix' in k] and 'Tools/' in t, 'removed from there', (o, list(t)))
    rc, o = run('install', 'plain', 'TO', 'SYS:New/Deep', 'YES'); check('New/Deep/plain/a' in tree(), 'makes the drawer', o); rc, o = run('remove', 'plain', 'YES'); check('New/' not in tree(), 'and takes it away again', list(tree()))
    run('repo', 'remove', 'mine'); open(f'{HOME}/amhost', 'w').write(f'127.0.0.1:{PORT}'); [shutil.copy(f'{UP}/ref/aminet/{x}', WEB) for x in ('INDEX.gz', 'TREE')]; X = lambda *a: run(*a, bin='crate-faults'); X('aminet', 'get')
    os.makedirs(f'{WEB}/util/app'); open(f'{WEB}/util/app/IconAction.lha', 'wb').write(lha([('IconAction/IA', HUNK)])); rc, o = X('install', 'aminet:util/app/IconAction', 'TO', 'SYS:Tools', 'YES'); check(rc == 0 and 'Tools/IconAction/IA' in tree() and re.search(r'1 package, \d+ KB', o), 'Aminet too', o)

def t_past():
    """Undo, going back, holding, repairing, opening."""
    reset(); ico = lambda t: b'\xe3\x10' + b'\0' * 46 + bytes([t]) + b'\0' * 60
    mk = lambda v, **k: {'id': 'app', 'version': v, 'files': [('App/App', HUNK + v.encode()), ('App/App.info', ico(3)), ('App/conf', b'c' + v.encode())] + ([('App/new', b'n')] if v == '2.0' else []), **k}
    oth = lambda v='1.0': {'id': 'oth', 'version': v, 'files': [('Oth/Oth', HUNK + v.encode()), ('Oth/dep', b'd')], 'deps': [{'id': 'low'}]}; low = {'id': 'low', 'files': [('C/low', HUNK)], 'recipe': rcp({'op': 'copyGlob', 'src': 'C/*', 'dest': 'C'})}
    app = lambda t: t.get('Programs/App/App'); hist = lambda: sorted(os.listdir(HOME + '/past'))
    rc, o = run('undo'); check(rc == 5 and 'nothing to undo' in o, 'nothing to undo', o)
    publish([mk('1.0'), oth(), low]); add(); run('update'); start = tree()
    rc, o = run('install', 'app', 'YES'); one = tree(); check(rc == 0 and len(hist()) == 3, 'keeps the archive', (o, hist())); rc, o = run('back', 'app'); check(rc == 5 and 'no earlier' in o, 'nothing earlier yet', o)
    rc, o = run('undo'); check(rc == 5 and tree() == one and 'Remove App' in o, 'undo asks first', o); rc, o = run('undo', 'DRYRUN'); check(rc == 0 and tree() == one, 'undo can be shown', o)
    rc, o = run('undo', 'YES'); t = tree(); t.pop('Programs/', 0); check(rc == 0 and t == start, 'undo an install', (o, list(t))); rc, o = run('undo', 'YES'); check(rc == 0 and tree() == one, 'and undo that', (o, list(tree())))
    publish([mk('2.0'), oth(), low]); run('update'); os.remove(f'{WEB}/mine/app-1.0.lha')      # the source no longer has the old one
    rc, o = run('upgrade', 'YES'); two = tree(); check(rc == 0 and app(two) == HUNK + b'2.0' and 'Programs/App/new' in two, 'upgraded', o); run('repo'); rc, o = run('undo', 'YES'); check(rc == 0 and tree() == one, 'undo an upgrade, offline', (o, list(tree())))
    rc, o = run('list'); check('(held)' in o and '-> 2.0' in o, 'held afterwards', o); rc, o = run('upgrade', 'YES'); check(rc == 0 and tree() == one and 'apart from what you hold' in o, 'not upgraded straight back', o); rc, o = run('upgrade', 'app', 'YES'); check(rc and 'release app' in o and tree() == one, 'by name neither', o)
    rc, o = run('undo', 'YES'); check(rc == 0 and tree() == two and '(held)' not in run('list')[1], 'redo, and let go', o)
    rc, o = run('back', 'app', 'YES'); check(rc == 0 and tree() == one and '(held)' in run('list')[1], 'back', o); rc, o = run('back', 'app', 'YES'); check(rc == 0 and tree() == two and '(held)' not in run('list')[1], 'and forth', o)
    rc, o = run('hold', 'app'); check(rc == 0 and '(held)' in run('list')[1], 'hold', o); rc, o = run('release', 'APP'); check(rc == 0 and '(held)' not in run('list')[1], 'release', o); rc, o = run('hold', 'nope'); check(rc == 5, 'hold what is not there', o)
    rc, o = run('remove', 'app', 'YES'); t = tree(); t.pop('Programs/', 0); check(rc == 0 and t == start, 'removed', o); rc, o = run('undo', 'YES'); check(rc == 0 and tree() == two and 'app' in run('list')[1], 'undo a removal', o)
    rc, o = run('install', 'oth', 'YES'); check(rc == 0, 'two at once', o); rc, o = run('undo', 'YES'); check(rc == 0 and tree() == two, 'undone together', (o, list(tree()))); rc, o = run('undo', 'YES'); check(rc == 0 and 'needed by others' in run('list')[1] and 'C/low' in tree(), 'and back, still knowing why it is here', (o, run('list')[1]))
    open(f'{SYS}/Programs/App/App', 'wb').write(b'broken'); os.remove(f'{SYS}/Programs/App/new'); os.remove(f'{SYS}/C/low'); rc, o = run('repair'); check(rc == 5 and 'Files to put back: 3' in o and app(tree()) == b'broken', 'repair asks', o)
    rc, o = run('repair', 'app', 'YES'); t = tree(); check(rc == 0 and app(t) == HUNK + b'2.0' and 'Programs/App/new' in t and 'C/low' not in t and b'broken' in tree(HOME + '/backup').values(), 'repairs one, saves what was there', o); rc, o = run('repair', 'YES'); check(rc == 0 and 'C/low' in tree() and run('verify')[0] == 0, 'repairs the rest', o); rc, o = run('repair'); check(rc == 0 and 'nothing to repair' in o, 'nothing left', o)
    check('needed by others' in run('list')[1], 'repair keeps why it is here'); rc, o = run('undo', 'DRYRUN'); check('Remove Oth' in o, 'a repair does not change what undo means', o)
    rc, o = run('open', 'app', 'DRYRUN'); check(rc == 0 and 'Programs/App/App' in o, 'opens the program', o); rc, o = run('open', 'oth', 'DRYRUN'); check(rc == 0 and o.strip().endswith('Programs/Oth'), 'or the drawer', o); rc, o = run('open', 'low'); check(rc == 5 and 'Shell' in o, 'or says how', o); rc, o = run('open', 'zip'); check(rc == 5, 'open nothing', o)
    # damage and gaps
    a = [x for x in hist() if x.endswith('.arc')]; [open(f'{HOME}/past/{x}', 'ab').write(b'!') for x in a]; run('repo'); publish([mk('3.0'), oth('2.0'), low]); run('update'); rc, o = run('upgrade', 'YES'); check(rc == 0, 'on to the next', o); three = tree(); os.remove(f'{WEB}/mine/app-2.0.lha')
    rc, o = run('undo', 'YES'); check(rc and 'Not everything' in o or rc and tree() == three, 'a damaged copy is never used', o); check(run('verify')[0] == 0, 'and nothing is broken by it', o)
    # a dependency that is held
    reset(); publish([{'id': 'base', 'files': [('Base/b', b'1')]}, {'id': 'top', 'files': [('Top/t', b't')], 'deps': [{'id': 'base'}]}]); add(); run('update'); run('install', 'top', 'YES'); run('hold', 'base'); publish([{'id': 'base', 'version': '2.0', 'files': [('Base/b', b'2')]}, {'id': 'top', 'version': '2.0', 'files': [('Top/t', b'2')], 'deps': [{'id': 'base', 'min': '2.0'}]}]); run('update'); rc, o = run('upgrade', 'YES'); check('you hold it' in o and tree()['Programs/Base/b'] == b'1', 'never upgraded behind the user', o)
    rc, o = run('clean', 'ALL'); check(rc == 0 and not hist(), 'clean ALL', (o, hist())); rc, o = run('repair'); check(rc == 0, 'and still fine', o); rc, o = run('undo'); check(rc == 5, 'nothing to undo again', o)

def t_pastcut():
    """Power cuts while undoing, going back, holding and repairing."""
    reset(); mk = lambda v: {'id': 'app', 'version': v, 'files': [('App/App', HUNK + v.encode()), ('App/x' + v[0], b'x')]}; total = 0
    def snap(n): shutil.rmtree(f'{T}/{n}', ignore_errors=True); os.makedirs(f'{T}/{n}'); [shutil.copytree(x, f'{T}/{n}/{os.path.basename(x)}') for x in (SYS, HOME)]
    def back(n): [(shutil.rmtree(x), shutil.copytree(f'{T}/{n}/{os.path.basename(x)}', x)) for x in (SYS, HOME)]
    publish([mk('1.0')]); add(); run('update'); run('install', 'app', 'YES'); publish([mk('2.0')]); run('update'); run('upgrade', 'YES'); snap('up'); os.remove(f'{SYS}/Programs/App/App'); snap('hurt'); back('up'); run('remove', 'app', 'YES'); snap('gone')
    [os.remove(f'{WEB}/mine/app-{v}.lha') for v in ('1.0', '2.0')]
    for name, start, cmd in (('undo upgrade', 'up', ('undo', 'YES')), ('undo removal', 'gone', ('undo', 'YES')), ('back', 'up', ('back', 'app', 'YES')), ('hold', 'up', ('hold', 'app')), ('repair', 'hurt', ('repair', 'YES'))):
        back(start); a = tree(); rc, o = run(*cmd); z = tree(); check(rc == 0, name, o); n = done = 0
        while True:
            back(start); rc, o = run(*cmd, f'FAULT={n}', bin='crate-faults')
            if 'power cut' not in o: break
            rc, o2 = run('list'); t = tree(); check(rc == 0 and t in (a, z) and not os.path.exists(HOME + '/journal'), f'{name}: cut {n}', (o[-300:], o2, [k for k in set(t) ^ set(a)])); done += t == z and a != z
            if 'app' in o2: check(re.search(r'app +[12]\.0 ', o2), 'its record is whole', o2)
            else: check(start == 'gone', 'never lost', o2)
            rc, o3 = run('undo', 'YES'); rc4, o4 = run('verify'); check(t == a and start == 'hurt' or rc4 == 0, f'{name}: cut {n}, then undo again leaves things whole', (o3, o4)); n += 1; total += 1
        print(f'  {name}: {n} cut points, {done} completed')
    print(f'  {total} power cuts in all')

def t_found():
    """Programs the user installed by hand: finding them, taking them on, and leaving everything as it was."""
    reset(); ico = lambda t, x=b'': b'\xe3\x10' + b'\0' * 46 + bytes([t]) + b'\0' * 60 + x; W = lambda p, d: (os.makedirs(os.path.dirname(f'{SYS}/{p}'), exist_ok=True), open(f'{SYS}/{p}', 'wb').write(d))
    exe = lambda n, v: HUNK + f'$VER: {n} {v} (1.1.96)\0'.encode()
    pk = lambda n, v, extra=(): [(f'{n}/{n}', exe(n, v)), (f'{n}/{n}.info', ico(3)), (f'{n}/{n}.guide', b'guide ' + v.encode()), (f'{n}/Data/d1', b'data'), (f'{n}/{n}.prefs', b'default'), (f'{n}.info', ico(2))] + list(extra)
    P = [{'id': 'oldie', 'name': 'Oldie Deluxe', 'version': '2.0', 'files': pk('Oldie', '2.0', [('Oldie/new', b'n')])}, {'id': 'same', 'version': '1.5', 'files': pk('Same', '1.5')}, {'id': 'newer', 'version': '1.0', 'files': pk('Newer', '1.0')},
         {'id': 'loose', 'version': '3.1', 'files': pk('Loose', '3.1')}, {'id': 'namesake', 'version': '9.0', 'files': [('Other/Different', HUNK)]}, {'id': 'cmd', 'version': '1.2', 'files': [('cmd', exe('cmd', '1.2'))], 'recipe': rcp({'op': 'copyGlob', 'src': 'cmd', 'dest': 'C'})},
         {'id': 'recd', 'version': '4.0', 'files': pk('Recd', '4.0'), 'recipe': rcp({'op': 'copyGlob', 'src': 'Recd/*', 'dest': 'Programs/Recd', 'recursive': True}, {'op': 'copyGlob', 'src': 'Recd.info', 'dest': 'Programs'})},
         {'id': 'patched', 'version': '1.0', 'files': pk('Patched', '1.0')}, {'id': 'game', 'files': pk('Game', '1.0')}, {'id': 'nover', 'version': '2.0', 'files': [('NoVer/NoVer', HUNK + b'new'), ('NoVer/x', b'x')]}]
    def lay(n, v, at, f=pk): [W(at + '/' + k.split('/', 1)[1], d) for k, d in f(n, v) if '/' in k]
    lay('Oldie', '1.1', 'My Stuff/Oldie!'); W('My Stuff/Oldie!/Oldie.info', ico(3, b'TOOLTYPES')); W('My Stuff/Oldie!/Oldie.prefs', b'my settings'); W('My Stuff/Oldie!/mine.txt', b'my notes'); W('My Stuff/Oldie!.info', ico(2, b'here'))
    lay('Oldie', '1.0', 'Backup/Oldie'); lay('Same', '1.5', 'Tools/Same'); W('Tools/Same/Same.info', ico(3, b'TT')); W('Tools/Same/own', b'own'); os.remove(f'{SYS}/Tools/Same/Data/d1'); lay('Newer', '1.7', 'Newer')
    W('Utilities/Loose', exe('Loose', '3.0')); W('Utilities/Loose.guide', b'old guide'); W('Utilities/Other', HUNK); W('Utilities/Loose.prefs', b'lp'); W('Namesake/Namesake', exe('Namesake', '1.0')); W('C/cmd', exe('cmd', '1.0')); lay('Recd', '3.0', 'Tools/Recd3'); lay('Patched', '1.0', 'Patched'); W('Patched/Patched', exe('Patched', '1.0') + b'crack')
    W('Games/Game/Game', exe('Game', '0.5')); W('Games/Game/Game.slave', b's'); W('NoVer/NoVer', HUNK + b'old'); W('NoVer/x', b'x'); W('Text/oldie', b'not a program'); W('Trashcan/Same', exe('Same', '9.0'))
    rc, o = run('find'); check(rc == 5 and 'no package list' in o, 'needs a list first', o); publish(P); add(); run('update'); a = tree()
    rc, o = run('find'); check(rc == 0 and tree() == a, 'looking changes nothing', o); print('\n'.join('  | ' + l for l in o.splitlines()))
    sec = lambda o, h: o.split(h, 1)[1].split('\n\n')[0] if h in o else ''; up = sec(o, 'A newer version is available:'); low = o.lower()
    check('my stuff/oldie!/oldie' in up.lower() and '1.1 -> 2.0' in up and 'backup' not in low, 'the newest copy, wherever it is called what', up); check('3.0 -> 3.1' in up and '1.0 -> 1.2' in up and '3.0 -> 4.0' in up, 'the others', up)
    check('same' in sec(o, 'Up to date:') and 'patched' in sec(o, 'Up to date:') and 'newer' in sec(o, 'Newer than the package:') and 'nover' in sec(o, 'Cannot tell'), 'sorted', o); check('game' not in low.replace('games', '') and 'trashcan' not in low and 'text/' not in low, 'not games, rubbish or text', o)
    rc, o = run('upgrade', 'YES'); check(tree() == a and 'you installed yourself' in o, 'upgrade leaves them alone', o); rc, o = run('install', 'oldie', 'YES'); check(rc == 5 and tree() == a and 'by hand' in o, 'no second copy by accident', o)
    # an older one: brought up to date where it is
    rc, o = run('adopt', 'oldie'); check(rc == 5 and tree() == a, 'asks', o); rc, o = run('adopt', 'oldie', 'YES'); t = tree(); D = 'My Stuff/Oldie!/'; print('\n'.join('  | ' + l for l in o.splitlines()))
    check(rc == 0 and t[D + 'Oldie'] == exe('Oldie', '2.0') and t[D + 'new'] == b'n' and t[D + 'Oldie.guide'] == b'guide 2.0' and 'Programs/' not in t, 'upgraded in place', (o, list(t)))
    check(t[D + 'Oldie.info'] == a[D + 'Oldie.info'] and t[D + 'Oldie.prefs'] == b'my settings' and t[D + 'mine.txt'] == b'my notes' and t['My Stuff/Oldie!.info'] == a['My Stuff/Oldie!.info'], 'icons, settings and notes are the user\'s', o); check(run('verify')[0] == 0 and 'Oldie Deluxe' not in run('find')[1], 'verified, no longer a find')
    rc, o = run('undo', 'YES'); check(rc == 0 and tree() == a and 'you had before' in o, 'undo gives the old one back exactly', (o, [k for k in set(tree()) ^ set(a)], [k for k in a if tree().get(k) != a[k]])); rc, o = run('undo', 'YES'); check(rc == 0 and tree() == t, 'and again', (o, [k for k in set(tree()) ^ set(t)], [k for k in t if tree().get(k) != t[k]]))
    P[0].update(version='3.0', files=pk('Oldie', '3.0', [('Oldie/newest', b'n')])); publish(P); run('update'); rc, o = run('upgrade', 'YES'); t = tree(); check(rc == 0 and t[D + 'Oldie'] == exe('Oldie', '3.0') and t[D + 'newest'] == b'n' and D + 'new' not in t and t[D + 'Oldie.prefs'] == b'my settings' and t[D + 'Oldie.info'] == a[D + 'Oldie.info'] and 'Programs/' not in t, 'later upgrades go there too', (o, list(t)))
    rc, o = run('undo', 'YES'); check(rc == 0 and tree()[D + 'Oldie'] == exe('Oldie', '2.0'), 'a version back', o); run('undo', 'YES'); rc, o = run('remove', 'oldie', 'YES'); check(rc == 0 and 'come back' in o and tree() == a, 'removing gives back what was there', (o, [k for k in set(tree()) ^ set(a)], [k for k in a if tree().get(k) != a[k]]))
    # the same version: only written down
    rc, o = run('adopt', 'same', 'YES'); check(rc == 0 and tree() == a and 'Nothing on your disk was changed' in o, 'written down, nothing touched', o); print('\n'.join('  | ' + l for l in o.splitlines())); check(run('verify')[0] == 0 and 'same' in run('list')[1], 'known now'); rc, o = run('files', 'same'); check('Same.info' not in o and 'own' not in o.replace('own.', '') and 'Same.guide' in o, 'only what is the package\'s', o)
    rc, o = run('undo', 'YES'); check(rc == 0 and tree() == a and 'same' not in run('list')[1], 'undone without a file touched', o); rc, o = run('undo', 'YES'); check(rc == 5 and tree() == a, 'and that is that', o)
    run('adopt', 'same', 'YES'); P[1].update(version='1.6', files=pk('Same', '1.6')); publish(P); run('update'); rc, o = run('upgrade', 'YES'); t = tree(); check(rc == 0 and t['Tools/Same/Same'] == exe('Same', '1.6') and t['Tools/Same/Same.info'] == a['Tools/Same/Same.info'] and t['Tools/Same/own'] == b'own', 'and upgraded later', (o, list(t)))
    rc, o = run('forget', 'same', 'YES'); check(rc == 0 and tree() == t and 'same' not in run('list')[1], 'forgotten, files stay', o); run('find'); run('adopt', 'same', 'YES'); rc, o = run('remove', 'same', 'YES'); t = tree(); check(rc == 0 and 'Tools/Same/Same' not in t and t['Tools/Same/own'] == b'own' and 'Tools/Same/Same.info' in t, 'removed, but not what is the user\'s', (o, list(t))); rc, o = run('undo', 'YES'); check(rc == 0 and tree()['Tools/Same/Same'] == exe('Same', '1.6') and 'Programs/' not in tree(), 'and brought back to the same place', (o, list(tree())))
    # the rest
    b = tree(); rc, o = run('adopt', 'newer', 'YES'); check(rc == 5 and tree() == b and 'newer than the package' in o, 'never goes back', o)
    rc, o = run('adopt', 'loose', 'YES'); t = tree(); check(rc == 0 and t['Utilities/Loose'] == exe('Loose', '3.1') and t['Utilities/Loose.guide'] == b'guide 3.1' and t['Utilities/Loose.prefs'] == b'lp' and set(t) == set(b), 'one lying among others: only its own files', (o, set(t) ^ set(b)))
    P[3].update(version='3.2', files=pk('Loose', '3.2', [('Loose/Other', b'NO')])); publish(P); run('update'); rc, o = run('upgrade', 'YES'); t = tree(); check(rc == 0 and t['Utilities/Loose'] == exe('Loose', '3.2') and t['Utilities/Other'] == HUNK and set(t) == set(b), 'the next time too', (o, set(t) ^ set(b))); run('remove', 'loose', 'YES'); check(tree() == b, 'and back', '')
    rc, o = run('adopt', 'namesake', 'YES'); check(rc and tree() == b and 'may be another program' in o, 'a namesake is recognised', o); rc, o = run('find'); check('namesake' not in o.lower(), 'and not suggested again', o)
    rc, o = run('adopt', 'cmd', 'YES'); check(rc == 0 and tree()['C/cmd'] == exe('cmd', '1.2'), 'a command', o); run('undo', 'YES'); check(tree() == b, 'back', ''); rc, o = run('adopt', 'recd', 'YES'); t = tree(); check(rc == 0 and t['Tools/Recd3/Recd'] == exe('Recd', '4.0') and 'Programs/' not in t, 'one with a recipe', (o, list(t))); run('undo', 'YES'); check(tree() == b, 'back too', set(tree()) ^ set(b))
    rc, o = run('adopt', 'patched', 'YES'); check(rc == 5 and tree() == b and 'not the same file' in o, 'same version, other file', o); rc, o = run('adopt', 'patched', 'YES', 'FORCE'); check(rc == 0 and tree()['Patched/Patched'] == exe('Patched', '1.0'), 'replaced if told to', o); run('undo', 'YES'); check(tree() == b, 'and back', '')
    rc, o = run('adopt', 'nover', 'YES'); check(rc == 0 and tree()['NoVer/NoVer'] == HUNK + b'new' and 'does not say' in o, 'no version', o); run('undo', 'YES'); check(tree() == b, 'back once more', '')
    rc, o = run('ignore', 'nover'); check(rc == 0, 'ignore', o); rc, o = run('find'); check('nover' not in o.lower(), 'ignored', o); rc, o = run('find', 'SYS:', 'ALL'); check('nover' in o and 'namesake' in o, 'unless all are wanted', o); rc, o = run('find', 'SYS:Tools'); check('recd' in o and 'cmd' not in o.replace('recd', ''), 'only one drawer', o); check(run('adopt', 'zip')[0] == 5 and run('forget', 'zip')[0] == 5 and run('ignore', 'zip')[0] == 5 and run('find', 'SYS:Nope')[0] == 5, 'nonsense')
    # renamed: the version for this processor, copied to C under a plain name
    R = lambda v, **k: {'id': 'packer', 'version': v, 'files': [(f'pack{v}/Packer_{c}', exe('Packer', v) + c.encode()) for c in ('68000', '68020', '68040')] + [(f'pack{v}/readme', b'r')], **k}
    reset(); publish([R('1.0')]); add(); run('update'); W('C/Packer', exe('Packer', '1.0') + b'68020'); W('C/readme', b'something else'); a = tree(); rc, o = run('find'); check('packer' in o, 'renamed one found', o)
    rc, o = run('adopt', 'packer', 'YES'); check(rc == 0 and tree() == a and run('files', 'packer')[1].strip().lower() == 'sys:c/packer', 'known by its contents', (o, run('files', 'packer')[1])); publish([R('2.0')]); run('update'); rc, o = run('upgrade', 'YES'); t = tree(); check(rc == 0 and t['C/Packer'] == exe('Packer', '2.0') + b'68020' and set(t) == set(a) and t['C/readme'] == b'something else', 'upgraded with the same one, under its own name', (o, list(t)))
    rc, o = run('undo', 'YES'); check(rc == 0 and tree() == a, 'and back', o); run('undo', 'YES'); publish([{**R('3.0'), 'files': [('p/Packer', b'x')]}]); run('update'); t = tree(); rc, o = run('upgrade', 'YES'); check(rc and tree() == t and 'no longer has Packer_68020' in o, 'and never guesses', o)
    run('forget', 'packer', 'YES'); W('C/Packer', exe('Packer', '0.9') + b'68020'); publish([R('2.0')]); run('update'); run('find'); a = tree(); rc, o = run('adopt', 'packer', 'YES'); check(rc and tree() == a and 'none that is the same' in o, 'an old one it cannot place is left alone', o)
    # what the sources do not have, Aminet may
    reset(); run('repo', 'remove', 'amipkg'); publish([{'id': 'other', 'files': pk('Other', '1.0')}]); open(f'{HOME}/amhost', 'w').write(f'127.0.0.1:{PORT}'); [shutil.copy(f'{UP}/ref/aminet/{f}', WEB) for f in ('INDEX.gz', 'TREE')]; X = lambda *a: run(*a, bin='crate-faults')
    def am(path, files, ver, arch='m68k-amigaos'): d, n = path.rsplit('/', 1); os.makedirs(f'{WEB}/{d}', exist_ok=True); open(f'{WEB}/{path}', 'wb').write(lha(files)); open(f'{WEB}/{path[:-4]}.readme', 'w').write(f'Short: x\n' + (f'Version: {ver}\n' if ver else '') + f'Architecture: {arch}\n\nhello\n')
    am('util/app/IconAction.lha', pk('IconAction', '0.2'), '0.2'); am('gfx/show/MysticView.lha', pk('MysticView', '9.1'), '9.1'); lay('IconAction', '0.1', 'Tools/IconAction'); lay('MysticView', '9.1', 'Tools/MV'); lay('Clock', '1.0', 'Tools/Clock'); W('Tools/NoIcon/SnoopDos', exe('SnoopDos', '1.0')); a = tree(); add(); run('update')
    rc, o = run('find'); check('Aminet' in o and 'could recognise more' in o, 'says Aminet\'s list would help', o); X('aminet', 'get'); rc, o = X('find', 'SYS:'); print('\n'.join('  | ' + l for l in o.splitlines()))
    check('util.app.iconaction' in o and '0.1 -> 0.2' in o and 'mysticview' in o and 'clock' not in o.lower().replace('tools/clock', '') and 'snoopdos' not in o.lower(), 'Aminet programs recognised', o)
    rc, o = X('adopt', 'util.app.iconaction', 'YES'); t = tree(); check(rc == 0 and t['Tools/IconAction/IconAction'] == exe('IconAction', '0.2') and t['Tools/IconAction/IconAction.prefs'] == b'default' and 'Programs/' not in t, 'brought up to date from Aminet', (o, list(t))); rc, o = X('undo', 'YES'); check(rc == 0 and tree() == a, 'and back', o)
    rc, o = X('adopt', 'gfx.show.mysticview', 'YES'); check(rc == 0 and tree() == a and 'gfx.show.mysticview' in X('list')[1], 'written down', o); rc, o = X('undo', 'YES'); check(rc == 0 and tree() == a and 'gfx.show.mysticview' not in X('list')[1], 'and forgotten', o)

def t_pictures():
    """Thumbnails come with the list, full pictures on request, and neither can do harm."""
    sys.path.insert(0, UP + '/packages'); import pictures as P; from PIL import Image; src = f'{T}-pics'; shutil.rmtree(src, ignore_errors=True)
    for i, n in (('app', 3), ('oth', 1)): os.makedirs(f'{src}/{i}'); [Image.effect_noise((300 + 50 * k, 200), 60).convert('RGB').save(f'{src}/{i}/{k} Picture {k}.png') for k in range(n)]
    reset(); os.makedirs(f'{WEB}/mine'); ref = P.build(src, f'{WEB}/mine'); pk = [{'id': i, 'files': [(f'{i}/{i}', HUNK)]} for i in ('app', 'oth', 'none')]; pic = f'{HOME}/repos/mine.pic'
    publish(pk, pictures=ref); add(); rc, o = run('update'); check(rc == 0 and 'KB of thumbnails' in o and hashlib.sha256(open(pic, 'rb').read()).hexdigest() == ref['sha256'], 'fetched with the list', o)
    rc, o = run('update'); check(rc == 0 and 'thumbnails' not in o, 'not again if nothing changed', o); rc, o = run('pictures'); check('some of 2 packages' in o, 'counted', o); rc, o = run('pictures', 'app'); check(rc == 0 and '300 x 200' in o and 'Picture 2' in o, 'listed', o); rc, o = run('pictures', 'none'); check(rc == 5, 'none', o)
    rc, o = run('pictures', 'OFF'); check(rc == 0 and not os.path.exists(pic), 'switched off', o); rc, o = run('update'); check(rc == 0 and not os.path.exists(pic), 'and nothing is fetched', o); rc, o = run('pictures', 'ON'); check(rc == 0 and os.path.exists(pic), 'and on', o)
    good = open(pic, 'rb').read(); X = f"{WEB}/mine/{ref['file']}"; publish(pk, pictures={**ref, 'sha256': '0' * 64}); rc, o = run('update'); check(rc == 0 and 'left out' in o and open(pic, 'rb').read() == good, 'not what the list promises: the old ones stay', o)
    for bad in ({**ref, 'file': '../../x'}, {**ref, 'file': 'pictures/gone.pak', 'sha256': '1' * 64}, {**ref, 'sizeBytes': 99 << 20, 'sha256': '2' * 64}, 'x', [1, {'file': 3}], {'file': {}}): publish(pk, pictures=bad); rc, o = run('update'); check(rc == 0 and '3 packages' in o, f'bad entry {bad}', o)
    publish(pk, pictures=ref); run('update'); import random; random.seed(5); n = 0
    for k in range(60):                                     # whatever is in the file, Crate must survive it
        d = bytearray(good); m = k % 3
        if m == 0: d = d[:random.randrange(len(d))]
        else: [d.__setitem__(random.randrange(12 if m == 1 else 0, 400), random.randrange(256)) for _ in range(6)]
        open(pic, 'wb').write(d); rc, o = run('pictures', random.choice(['app', 'oth', 'zzz']), bin='crate-faults'); check(rc in (0, 5), f'damaged file {k}', (rc, o)); n += 1
    print(f'  {n} damaged thumbnail files survived'); publish(pk); run('update'); check(not os.path.exists(pic), 'gone from the source, gone here')

def t_foundcut():
    """Power cuts while taking on, forgetting and undoing that."""
    reset(); exe = lambda v: HUNK + f'$VER: App {v} (1.1.96)\0'.encode(); mk = lambda v: {'id': 'app', 'version': v, 'files': [('App/App', exe(v)), ('App/App.guide', v.encode()), ('App/x', b'x')]}; total = 0
    def snap(n): shutil.rmtree(f'{T}/{n}', ignore_errors=True); os.makedirs(f'{T}/{n}'); [shutil.copytree(x, f'{T}/{n}/{os.path.basename(x)}') for x in (SYS, HOME)]
    def back(n): [(shutil.rmtree(x), shutil.copytree(f'{T}/{n}/{os.path.basename(x)}', x)) for x in (SYS, HOME)]
    os.makedirs(f'{SYS}/My/App5'); [open(f'{SYS}/My/App5/{n}', 'wb').write(d) for n, d in (('App', exe('1.0')), ('App.guide', b'1.0'), ('x', b'x'), ('mine', b'm'))]
    publish([mk('1.0')]); add(); run('update'); run('find'); snap('eq'); run('adopt', 'app', 'YES'); snap('eqdone'); back('eq'); publish([mk('2.0')]); run('update'); snap('old'); run('adopt', 'app', 'YES'); snap('olddone')
    for name, start, cmd, web in (('find', 'old', ('find',), '2.0'), ('write down', 'eq', ('adopt', 'app', 'YES'), '1.0'), ('undo that', 'eqdone', ('undo', 'YES'), '1.0'), ('forget', 'eqdone', ('forget', 'app', 'YES'), '1.0'), ('take on and upgrade', 'old', ('adopt', 'app', 'YES'), '2.0'), ('undo the upgrade', 'olddone', ('undo', 'YES'), '2.0')):
        back(start); a = tree(); rc, o = run(*cmd); z = tree(); check(rc == 0, name, o); n = done = 0
        while True:
            back(start); rc, o = run(*cmd, f'FAULT={n}', bin='crate-faults')
            if 'power cut' not in o: break
            rc, o2 = run('list'); t = tree(); rec = 'app' in o2; done += t == z and a != z; mine = t.get('My/App5/App')
            check(rc == 0 and t in (a, z) and not os.path.exists(HOME + '/journal'), f'{name}: cut {n}', (o[-300:], o2, set(t) ^ set(a))); check(run('verify')[0] == 0, f'{name}: cut {n}, whole', o2)
            if a != z: check(rec == (mine == exe('2.0')), f'{name}: cut {n}, record and disk agree', o2)
            if name != 'find' and not rec: rc, o3 = run('adopt', 'app', 'YES'); check(rc == 0 and tree()['My/App5/App'] == exe(web), f'{name}: cut {n}, and go on', o3)
            n += 1; total += 1
        print(f'  {name}: {n} cut points, {done} completed')
    print(f'  {total} power cuts in all')

def t_setup():
    """Crate installs itself."""
    global HOME
    def fresh():
        reset(); os.remove(f'{HOME}/setup'); open(f'{HOME}/ReadMe', 'w').write('read'); open(f'{HOME}/crate.info', 'wb').write(b'icon'); open(f'{SYS}/S/User-Startup', 'w').write('; mine\n')
        publish([{'id': 'app', 'files': [('App/App', HUNK)]}]); add(); exe = open(f'{HOME}/crate', 'rb').read(); shutil.rmtree(f'{HOME}/db', ignore_errors=True); return exe
    exe = fresh(); before = tree(); old = HOME
    rc, o = run('setup', 'DRYRUN'); check(rc == 0 and tree() == before and 'goes into' in o, 'shows the plan', o); print('\n'.join('  | ' + l for l in o.splitlines()))
    rc, o = run('setup'); check(rc == 5 and tree() == before, 'asks first', o)
    os.remove(f'{HOME}/setup'); rc, o = run('setup', 'YES'); t = tree(); su = t.get('S/User-Startup', b'').decode(); print('\n'.join('  | ' + l for l in o.splitlines()))
    check(rc == 0 and t.get('Crate/crate') == exe and t.get('Crate/ReadMe') == b'read' and t.get('Crate/crate.info') == b'icon' and '1 packages, signature good' in o, 'in place, lists fetched', (o, list(t)))
    check(su.startswith('; mine\n') and re.search(r'Assign CRATE: "sys:Crate"\nPath CRATE: ADD\n', su, re.I) and 'no longer needed' in o, 'startup lines', su)
    HOME = f'{SYS}/Crate'; shutil.copy(f'{BLD}/crate-faults.bin', f'{HOME}/crate-faults')
    rc, o = run('list'); check(rc == 0 and 'crate' in o, 'runs from there', o); rc, o = run('install', 'app', 'YES'); check(rc == 0 and 'Programs/App/App' in tree(), 'and works', o)
    rc, o = run('setup', 'TO', 'SYS:', 'YES'); check(rc == 5 and 'stays in' in o, 'does not leave its packages behind', o); rc, o = run('setup', 'YES'); check(rc == 0 and tree()['S/User-Startup'].decode() == su.replace('SYS:Crate', 'work:') and 'stays in' in o, 'twice replaces its own lines', (o, tree()['S/User-Startup'])); open(f'{SYS}/S/User-Startup', 'w').write(su)
    HOME = old; rc, o = run('setup', 'YES'); t = tree(); check(rc == 0 and 'replacing' in o and 'Crate/crate-previous' in t and t['S/User-Startup'].decode() == su and len([k for k in t if k.startswith('Crate/db/') and k.endswith('.pkg')]) == 2, 'over an existing one, its packages stay', (o, list(t)))
    open(f'{SYS}/Crate/crate', 'wb').write(exe.replace(b'$VER: Crate 0.', b'$VER: Crate 9.')); rc, o = run('setup', 'YES'); check(rc == 5 and 'newer' in o, 'never over a newer one', o)
    fresh(); open(f'{SYS}/S/User-Startup', 'w').write('assign Crate: Work:Crate\nPath CRATE: ADD\n'); os.makedirs(f'{SYS}/My Tools'); su = tree()['S/User-Startup']; rc, o = run('setup', 'TO', 'SYS:My Tools', 'YES'); check(rc == 0 and tree()['S/User-Startup'] == su and 'My Tools/Crate/crate' in tree(), 'lines put there by hand are left alone', o)
    fresh(); rc, o = run('setup', 'TO', 'NOPE:', 'YES'); check(rc == 5, 'a disk that is not there', o); os.remove(f'{SYS}/S/User-Startup'); rc, o = run('setup', 'YES'); check(rc == 0 and 'Assign' in tree()['S/User-Startup'].decode(), 'no User-Startup yet', o)
    # a newer one, only unpacked, while CRATE: is the one that is installed
    exe = fresh(); run('setup', 'YES'); C = f'{SYS}/Crate'; HOME = C; run('install', 'app', 'YES'); HOME = old; [open(f'{C}/crate', 'wb').write(exe.replace(b'$VER: Crate 0.', b'$VER: Crate 0.0')), open(f'{old}/Crate.languages', 'wb').write(b'CRLANG1\n\0\0')]
    n = sorted(os.listdir(f'{C}/db')); rc, o = run('setup', 'TO', 'RAM:', 'YES', crate='sys:Crate'); check(rc == 5 and 'stays in' in o, 'installed: stays there', o)
    rc, o = run('setup', 'YES', crate='sys:Crate'); t = tree(); check(rc == 0 and 'replacing' in o and t['Crate/crate'] == exe and 'Crate/Crate.languages' in t and sorted(os.listdir(f'{C}/db')) == n and 'no longer needed' in o and t['S/User-Startup'].count(b'Assign CRATE:') == 1, 'newer over the installed one', (o, list(t)))
    # the power goes at every step
    n = 0
    while True:
        fresh(); rc, o = run('setup', 'YES', f'FAULT={n}', bin='crate-faults')
        if 'power cut' not in o: break
        t = tree(); su = t.get('S/User-Startup'); keep = [v for k, v in t.items() if k.startswith('S/cr-') and v == b'; mine\n']; check(su and su.startswith(b'; mine\n') or keep, f'cut {n}: User-Startup is safe', (o, list(t)))
        check(t.get('Crate/crate') in (None, exe), f'cut {n}: whole or not there', list(t)); rc, o = run('setup', 'YES'); t = tree(); check(rc == 0 and t['Crate/crate'] == exe and t['S/User-Startup'].startswith(b'; mine\n') and t['S/User-Startup'].count(b'Assign CRATE:') == 1 and not [k for k in t if '/cr-' in k], f'cut {n}: doing it again finishes it', (o, t.get('S/User-Startup'), list(t))); n += 1
    print(f'  {n} power cuts while setting up')

def t_powercut():
    """Cut the power at every single disk change of an install, an upgrade and a removal; then run again."""
    R = rcp({'op': 'copyGlob', 'src': 'p/C/*', 'dest': 'C'}, {'op': 'copyGlob', 'src': 'p/D/*', 'dest': 'Programs/P/Sub'}, {'op': 'scriptInject', 'target': 'S:User-Startup', 'overlay': 'p/st', 'marker': 'p'})
    v1 = {'id': 'p', 'version': '1', 'recipe': R, 'files': [('p/C/cmd', b'one'), ('p/C/old', b'old'), ('p/D/x', b'x1'), ('p/st', b'echo 1\n')]}
    v2 = {'id': 'p', 'version': '2', 'recipe': R, 'files': [('p/C/cmd', b'two'), ('p/D/x', b'x2'), ('p/D/y', b'y2'), ('p/st', b'echo 2\n')]}
    total = 0
    def snap(n): shutil.rmtree(f'{T}/{n}', ignore_errors=True); os.makedirs(f'{T}/{n}'); [shutil.copytree(x, f'{T}/{n}/{os.path.basename(x)}') for x in (SYS, HOME)]
    def back(n): [(shutil.rmtree(x), shutil.copytree(f'{T}/{n}/{os.path.basename(x)}', x)) for x in (SYS, HOME)]
    db = lambda: {k: re.sub(rb'\d+-\d+\.O', b'N.O', v) for k, v in tree(HOME + '/db').items() if v}
    reset(); open(f'{SYS}/C/cmd', 'wb').write(b'orig'); open(f'{SYS}/S/User-Startup', 'wb').write(b'; mine\n'); [(os.makedirs(f'{SYS}/{d}', exist_ok=True), open(f'{SYS}/{d}/cr-{i}.{x}', 'wb').write(b'stale')) for d in ('C', 'S') for i in range(1, 7) for x in ('old', 'new') if (i + len(x)) % 2 or i < 3]      # names an earlier run could not clear up: never touched, never mistaken for ours
    publish([v1]); add(); run('update'); snap('s0')
    run('install', 'p', 'YES'); publish([v2]); run('update'); open(f'{SYS}/Programs/P/Sub/x', 'wb').write(b'user'); snap('s1'); run('upgrade', 'YES'); snap('s2')
    for name, start, cmd in (('install', 's0', ('install', 'p', 'YES')), ('upgrade', 's1', ('upgrade', 'YES')), ('remove', 's2', ('remove', 'p', 'YES'))):
        if start == 's0': publish([v1]); back('s0'); run('update'); snap('s0')
        back(start); a_sys, a_db = tree(), db(); run(*cmd); z_sys, z_db = tree(), db(); n = 0; outcomes = [0, 0]
        while True:
            back(start); rc, o = run(*cmd, f'FAULT={n}', bin='crate-faults')
            if 'power cut' not in o: break
            m = 0
            while m < 60:                                      # and cut it again during the repair, further along each time
                rc, o2 = run('list', f'FAULT={m}', bin='crate-faults')
                if 'power cut' not in o2: break
                m += 3
            rc, o3 = run('list'); s, d = tree(), db()
            isa, isz = (s, d) == (a_sys, a_db), (s, d) == (z_sys, z_db); outcomes[1 if isz else 0] += 1
            check(isa or isz, f'{name}: power cut {n}', (o[-300:], o2, o3, {k: (v, s.get(k)) for k, v in a_sys.items() if s.get(k) != v}, [k for k in s if k not in a_sys], d.keys())); check(not os.path.exists(HOME + '/journal'), 'journal gone')
            if name == 'upgrade' and isz: check(b'user' in tree(HOME + '/backup').values(), f'user copy survives cut {n}')
            if name != 'remove' and isz: check(b'orig' in tree(HOME + '/backup').values(), f'original survives cut {n}')
            n += 1; total += 1 + m // 3
        print(f'  {name}: {n} cut points, {outcomes[0]} rolled back, {outcomes[1]} completed')
    print(f'  {total} power cuts in all')

def ghhit(full, stars, desc): return {'id': 1, 'node_id': 'x', 'name': full.split('/')[1], 'full_name': full, 'private': False, 'owner': {'login': 'o', 'full_name': 'wrong', 'description': 'wrong'}, 'description': desc, 'fork': False, 'topics': ['amiga', 'x'], 'license': None, 'stargazers_count': stars}
def t_ghsearch():
    F = 'crate-faults'; go = lambda *a, **k: run(*a, bin=F, **k); reset(); GH.clear(); GHLOG.clear(); open(f'{HOME}/ghhost', 'w').write(URL + '\n'); run('repo', 'remove', 'amipkg')
    GH['search'] = [ghhit('MrZ/iGame', 42, 'A "frontend"\nfor caf\u00e9 games'), ghhit('o/None', 0, None), ghhit('o/Emo', 1, ':lock: Safe :rocket: at 10:30:20'), ghhit('o/Long', 7, 'x' * 400)]
    rc, o = go('github', 'search', 'whdload', 'c++ &x'); check(rc == 0 and 'MrZ/iGame' in o and '42' in o and 'A "frontend" for' in o and 'o/None' in o and '4 found' in o and 'Safe at 10:30:20' in o and 'wrong' not in o, 'search', o); print('\n'.join('  | ' + l for l in o.splitlines()))
    check(GHLOG[0].startswith('/search/repositories?q=whdload+c%2B%2B+%26x+amiga+in:name,description,topics&') and len(GHLOG) == 2, 'the question', GHLOG); GH['search2'] = [ghhit('a/b', 900, 'x'), ghhit('o/Long', 7, 'x'), ghhit('q/iGameLite', 90, 'y')]; rc, o = go('github', 'search', 'igame'); w = [o.index(x) for x in ('q/iGameLite', 'MrZ/iGame', 'o/None', 'a/b')]; check(w == sorted(w) and o.count('o/Long') == 1, 'named so first, none twice', o); del GH['search2']
    GH['MrZ/iGame/releases/latest'] = ghrel('v1', {'iGame.lha': lha([('iGame/iGame', HUNK)])}); rc, o = go('github', 'MrZ/iGame'); check(rc == 0, 'follow it', o); rc, o = go('github', 'search', 'x'); check('* MrZ/iGame' in o, 'says you have it', o)
    rc, o = go('github', 'search'); check(rc == 0 and 'sort=stars' in GHLOG[-1], 'no words: the best known', (o, GHLOG[-1]))
    GH['search'] = [ghhit(f'o/p{i}', i, 'd') for i in range(60)]; rc, o = go('github', 'search', 'x'); check(rc == 0 and 'o/p39' in o and 'o/p40' not in o and '60 found' in o, 'more than fit', o)
    for a, w in (([], 'no Amiga project'), (403, 'ten searches'), (422, 'other words'), (500, 'could not be asked'), (b'<html>', 'makes no sense'), (b'{"total_count": 1, "items": [{"full_name"', 'makes no sense')): GH['search'] = a; rc, o = go('github', 'search', 'x'); check(rc and w in o, f'GitHub says {str(a)[:20]}', o)
def t_news():
    F = 'crate-faults'; go = lambda *a, **k: run(*a, bin=F, **k); reset(); mk = lambda v, n=None: {'id': 'app', 'version': v, 'files': [('App/App', HUNK + v.encode())], **({'notes': n} if n else {})}
    publish([mk('1.0')]); add(); run('update'); rc, o = run('news', 'app'); check(rc == 0 and 'does not say' in o, 'no notes', o); rc, o = run('install', 'app', 'YES'); check('New in' not in o, 'quiet without notes', o)
    long = 'First line\n\n- ' + 'word ' * 60 + '\n' + '\n'.join(f'- thing {i}' for i in range(30)); publish([mk('1.1', long)]); run('update'); rc, o = run('upgrade', 'YES')
    check(rc == 0 and 'New in this version' in o and 'First line' in o and 'thing 29' not in o and 'news app shows the rest' in o, 'shown when upgrading, not all of it', o); print('\n'.join('  | ' + l for l in o.splitlines()))
    rc, o = run('news', 'APP'); check(rc == 0 and 'thing 29' in o and max(map(len, o.splitlines())) < 78, 'all of it', o); rc, o = run('news', 'nope'); check(rc == 5, 'unknown', o)
    publish([mk('1.2', 'x' * 9000)]); rc, o = run('update'); check(rc == 0, 'far too much', o); rc, o = run('news', 'app'); check(rc == 0 and '1.2' in o, 'cut off', o[-300:])
    reset(); GH.clear(); open(f'{HOME}/ghhost', 'w').write(URL + '\n'); run('repo', 'remove', 'amipkg'); r = ghrel('v1', {'t.lha': lha([('T/T', HUNK)])}); r['body'] = '## Changes\r\n\r\n* **Faster** [drawing](https://x.y/z)\r\n* `code` \u2013 ok\r\n- Added a thing in one\r\nplace and another\r\n![pic](https://p)\r\n'; GH['o/t/releases/latest'] = r; go('github', 'o/t'); rc, o = go('news', 't')
    check(rc == 0 and 'Changes' in o and 'Faster drawing' in o and 'in one place and another' in o and '**' not in o and '](' not in o and '##' not in o, 'GitHub release notes, plain', o); print('\n'.join('  | ' + l for l in o.splitlines()))
def t_notify():
    F = 'crate-faults'; reset(); mk = lambda v: {'id': 'app', 'version': v, 'files': [('App/App', HUNK + v.encode())]}; su = f'{SYS}/S/User-Startup'; open(su, 'w').write('; mine\n'); publish([mk('1.0')]); add(); run('update'); run('install', 'app', 'YES')
    rc, o = run('notify'); check(rc == 0 and 'does not look' in o, 'off by default', o); rc, o = run('notify', 'maybe'); check(rc == 5, 'ON or OFF', o)
    rc, o = run('notify', 'ON'); t = open(su).read(); check(rc == 0 and t.startswith('; mine\n') and re.search(r'Run >NIL: <NIL: "work:crate" check STARTUP\n', t, re.I), 'the startup line', (o, t)); rc, o = run('notify', 'ON'); check(open(su).read() == t, 'only once', open(su).read()); rc, o = run('notify'); check('once a day' in o, 'says it is on', o)
    rc, o = run('check'); check(rc == 0 and 'up to date' in o, 'nothing new', o); rc, o = run('check', 'STARTUP'); check(rc == 0 and os.path.exists(f'{HOME}/checked'), 'at startup: quiet', o)
    n = os.path.getmtime(f'{HOME}/checked'); rc, o = run('check', 'STARTUP'); check(rc == 0 and os.path.getmtime(f'{HOME}/checked') == n, 'once a day', o)
    publish([mk('1.1')]); rc, o = run('check'); check(rc == 0 and 'Newer versions: 1' in o and 'App 1.1' in o, 'something new', o); run('hold', 'app'); rc, o = run('check'); check('up to date' in o, 'not for a held one', o)
    rc, o = run('notify', 'OFF'); check(rc == 0 and open(su).read() == '; mine\n', 'and off', open(su).read())
def t_restore():
    F = 'crate-faults'; go = lambda *a, **k: run(*a, bin=F, **k); prog = lambda n: lha([(f'{n}/{n}', HUNK + n.encode())])
    pk = [{'id': 'app', 'files': [('App/App', HUNK)], 'deps': [{'id': 'low'}]}, {'id': 'low', 'files': [('C/low', HUNK)], 'recipe': rcp({'op': 'copyGlob', 'src': 'C/*', 'dest': 'C'})}, {'id': 'two', 'files': [('Two/Two', HUNK)]}, {'id': 'gone', 'files': [('Gone/Gone', HUNK)]}]
    def fresh(): reset(); GH.clear(); open(f'{HOME}/ghhost', 'w').write(URL + '\n'); run('repo', 'remove', 'amipkg'); publish(pk); GH['o/tool/releases/latest'] = ghrel('v1', {'tool.lha': prog('Tool')})
    fresh(); add(); run('update'); go('github', 'o/tool'); os.makedirs(f'{SYS}/Mine'); [run('install', x, 'YES') for x in ('app', 'gone')]; run('install', 'two', 'TO', 'SYS:Mine', 'YES'); go('install', 'tool', 'YES'); run('hold', 'two')
    rc, o = run('save', 'RAM:my.setup', 'YES'); want = tree(); d = open(f'{RAM}/my.setup', encoding='latin1').read(); print('  | ' + d.replace('\n', '\n  | ')); check(rc == 0 and 'Packages: 4, sources: 2' in o, 'saved', o)
    check('|low|' not in d and '|two|1|SYS:Mine|' in d and '|app|0||' in d, 'what is in it', d)
    rc, o = run('save', 'RAM:my.setup'); check(rc == 5 and open(f'{RAM}/my.setup', encoding='latin1').read() == d, 'asks before replacing', o); rc, o = run('save', 'NODISK:x'); check(rc, 'no such disk', o)
    def again(): fresh(); open(f'{RAM}/my.setup', 'w', encoding='latin1').write(d)
    again(); rc, o = go('restore', 'RAM:my.setup', 'DRYRUN'); check(rc == 0 and 'signed' in o and 'a GitHub project' in o and 'nothing was changed' in o and 'Programs/' not in tree() and 'tool' not in open(f'{HOME}/repos.txt').read(), 'shows it first', o); print('\n'.join('  | ' + l for l in o.splitlines()))
    rc, o = go('restore', 'RAM:my.setup'); check(rc == 5 and 'Programs/' not in tree(), 'asks', o)
    rc, o = go('restore', 'RAM:my.setup', 'YES'); t = tree(); check(rc == 0 and 'Your setup is back' in o and 'SYS' not in d.split('S ')[0] and {k: v for k, v in t.items()} == {**want, **{k: v for k, v in t.items() if k == 'Mine/'}}, 'everything is back', (o, sorted(set(want) ^ set(t)))); print('\n'.join('  | ' + l for l in o.splitlines()))
    rc, o = run('list'); check('(held)' in o and '(needed by others)' in o, 'held and automatic ones too', o); rc, o = go('verify'); check(rc == 0, 'verify', o)
    rc, o = go('restore', 'RAM:my.setup', 'YES'); check(rc == 0 and 'Here already: 4' in o and tree() == t, 'twice does nothing', o)
    again(); publish([p for p in pk if p['id'] != 'gone']); rc, o = go('restore', 'RAM:my.setup', 'YES'); check(rc == 5 and 'no longer in its source' in o and '1 could not be brought back' in o and 'Programs/App/App' in tree() and 'Mine/Two/Two' in tree(), 'one has gone: the rest comes', (o, list(tree())))
    again(); os.remove(f'{WEB}/mine/low-1.0.lha'); rc, o = go('restore', 'RAM:my.setup', 'YES'); check(rc and 'something it needs' in o and 'Programs/App/App' not in tree() and 'Mine/Two/Two' in tree() and 'picks up what is missing' in o, 'a failed download skips what needs it', o)
    publish(pk); rc, o = go('restore', 'RAM:my.setup', 'YES'); check(rc == 0 and 'Programs/App/App' in tree() and 'C/low' in tree(), 'the second time fills the gap', o)
    again(); run('repo', 'add', 'mine', f'{URL}/first', PUB); publish(pk[:1], repo='first'); rc, o = go('restore', 'RAM:my.setup', 'YES'); check(rc == 0 and 'mine-2' in open(f'{HOME}/repos.txt').read() and 'Programs/Gone/Gone' in tree(), 'a source of that name is another one here', (o, open(f'{HOME}/repos.txt').read()))
    for bad in ('', 'hello', 'CRATE SETUP 2\n'): open(f'{RAM}/b', 'w').write(bad); rc, o = go('restore', 'RAM:b', 'YES'); check(rc == 5, f'refuses {bad!r}', o)
    fresh(); a = open(f'{HOME}/repos.txt').read(); open(f'{RAM}/b', 'w').write('CRATE SETUP 1\nS ../x|http://a/|\nS ok|ftp://a/|\nS ok|http://a|short\nS\nP\nP x\nP x|../../y|0||\nA |\nQ z\nS aminet|http://a/|\nS gh|https://github.com/../x|\nP |' + 'z' * 300 + '|\n' + 'P mine|app|0|' + 'q' * 3000 + '|App'); rc, o = go('restore', 'RAM:b', 'YES'); check(open(f'{HOME}/repos.txt').read() == a and 'memory' not in o, 'nonsense adds nothing', (o, open(f'{HOME}/repos.txt').read()))
    open(f'{RAM}/b', 'w').write('CRATE SETUP 1\n' + ''.join(f'S s{i}|{URL}/n{i}|\n' for i in range(80)) + ''.join(f'P s1|p{i}|0||P{i}\n' for i in range(400))); rc, o = go('restore', 'RAM:b', 'DRYRUN'); check(rc == 0 and '300 packages' in o, 'far too many', o[-500:])
    again(); a_ = 0; n = 0                                 # the power goes at every point; restoring again always ends in the same place
    while True:
        again(); rc, o = go('restore', 'RAM:my.setup', 'YES', f'FAULT={n}')
        if 'power cut' not in o: break
        rc, o2 = go('restore', 'RAM:my.setup', 'YES'); check(rc == 0 and {k: v for k, v in tree().items() if k != 'Mine/'} == {k: v for k, v in want.items() if k != 'Mine/'}, f'power cut {n}', (o[-300:], o2, sorted(set(want) ^ set(tree())))); n += 9
    print(f'  {n // 9} power cuts while restoring')

def uses(*n, pad=0): return HUNK + b'x' * pad + b'\x4e\x75' + b'\0'.join(x.encode() for x in n) + b'\0' + b'y' * 40
def project(tool, types=()):
    """An icon of a project, as Installer scripts have"""
    st = lambda t: struct.pack('>I', len(t) + 1) + t.encode('latin1') + b'\0'; img = struct.pack('>hhHHHIBBI', 0, 0, 20, 10, 2, 1, 3, 0, 0) + b'\1' * (2 * 2 * 10 * 2)
    h = bytearray(78); h[0:4] = b'\xe3\x10\0\1'; h[22:26] = b'\0\0\0\1'; h[48] = 4; h[50:54] = b'\0\0\0\1'; h[54:58] = b'\0\0\0\1'
    return bytes(h) + img + st(tool) + struct.pack('>I', 4 * (len(types) + 1)) + b''.join(st(t) for t in types)
def adf(files, ffs=True, name='Test', opts=()):
    p = f'{T}/x.adf'; os.path.exists(p) and os.remove(p); d = f'{T}/adfsrc'; X = ['xdftool', p, 'format', name, 'ffs' if ffs else 'ofs']
    subprocess.run(['xdftool', p, 'create', '+', 'format', name, 'ffs' if ffs else 'ofs'], check=True, capture_output=True)
    made = set()
    for n, b in files:
        parts = n.split('/')
        for i in range(1, len(parts)):
            q = '/'.join(parts[:i])
            if q not in made: made.add(q); subprocess.run(['xdftool', p, 'makedir', q], check=True, capture_output=True)
        open(d, 'wb').write(b); subprocess.run(['xdftool', p, 'write', d, n], check=True, capture_output=True)
    for o in opts: subprocess.run(['xdftool', p, *o], check=True, capture_output=True)
    return open(p, 'rb').read()
def ami():
    """Aminet with nothing on it yet; put(path, bytes) uploads"""
    A = UP + '/ref/aminet'; reset(); run('repo', 'remove', 'amipkg'); open(f'{HOME}/amhost', 'w').write(f'127.0.0.1:{PORT}'); [shutil.copy(f'{A}/{f}', WEB) for f in ('INDEX.gz', 'TREE')]
    X = lambda *a, **k: run(*a, bin='crate-faults', **k); 
    if os.path.exists('/tmp/amidx.' + str(os.getpid())): shutil.copy('/tmp/amidx.' + str(os.getpid()), f'{HOME}/aminet.idx')
    else: X('aminet', 'get'); shutil.copy(f'{HOME}/aminet.idx', '/tmp/amidx.' + str(os.getpid()))
    def put(path, raw, readme='Short: S\nArchitecture: m68k-amigaos\n\nbody'):
        p = f'{WEB}/{path}'; os.makedirs(os.path.dirname(p), exist_ok=True); open(p, 'wb').write(raw); open(p.rsplit('.', 1)[0] + '.readme', 'w', encoding='latin1').write(readme)
    return X, put
def t_images():
    """Floppy images: .adf, .adz, .dms, with AmigaDOS files and without"""
    import gzip; sys.path.insert(0, HERE); import dms; X, put = ami(); R = random.Random(8); big = bytes(R.randrange(256) for _ in range(100001))
    F = [('Liisa/Liisa', HUNK + b'prog'), ('Liisa/Docs/Deep/a.txt', b'hello\n'), ('Liisa/big', big), ('Liisa/empty', b''), ('Liisa.info', b'i' * 90), ('Liisa/b488', bytes(488 * 72)), ('Liisa/b489', b'x' * (488 * 72 + 1)), ('Liisa/b512', b'z' * (512 * 72))]
    for ffs in (False, True):
        img = adf(F, ffs); X, put = ami(); put('misc/math/Liisa1.adf', img); rc, o = X('install', 'aminet:misc/math/Liisa1.adf', 'YES'); t = tree(); check(rc == 0 and all(t.get('Programs/Liisa1/' + n, t.get('Programs/' + n)) == b for n, b in F), f'adf ffs={ffs}', (o, [x for x in t if 'rog' in x]))
        rc, o = X('verify'); check(rc == 0, 'verify', o); rc, o = X('undo', 'YES'); check(rc == 0 and not any('Liisa' in x for x in tree()), 'undo', o); check(not os.path.exists(f'{HOME}/cache/disk'), 'no scratch file left')
    print('\n'.join('  | ' + l for l in o.splitlines()))
    put('dev/asm/CorsoASM_ADF_ITA1.adz', gzip.compress(img)); rc, o = X('install', 'aminet:dev/asm/CorsoASM_ADF_ITA1.adz', 'YES'); check(rc == 0 and any(v == big for v in tree().values()) and not os.path.exists(f'{HOME}/cache/disk'), 'adz', o)
    for i, (md, fl, p) in enumerate(((2, 1, 'comm/misc/AVT.adf'), (4, 1, 'demo/aga/3ad_mus1.dms'), ([1, 3, 0, 4], 0, 'demo/aga/3ad_mus2.dms'))):
        X('undo', 'YES'); put(p, dms.pack(img, md, fl)); rc, o = X('install', 'aminet:' + p, 'YES', cpu='68020'); check(rc == 0 and sum(v == big for v in tree().values()) == 1, f'dms method {md}', o)
    boot = b'DOS\0' + bytes(R.randrange(256) for _ in range(20000)); boot += bytes(901120 - len(boot))
    put('demo/aga/badzoom.dms', dms.pack(boot, 1)); rc, o = X('install', 'aminet:demo/aga/badzoom.dms', 'YES'); check(rc == 0 and 'starts by itself' in o and any(k.endswith('badzoom.dms') for k in tree()), 'a floppy without files is kept', o); print('\n'.join('  | ' + l for l in o.splitlines()))
    put('demo/aga/Dirt.dms', dms.pack(img, 1, 1, 2)); rc, o = X('install', 'aminet:demo/aga/Dirt.dms', 'YES'); check(rc == 0 and 'locked with a password' in o and any(k.endswith('Dirt.dms') for k in tree()), 'locked: kept as it is', o)
    d = bytearray(dms.pack(img, 1)); d[5000] ^= 1; put('demo/aga/OmenAGA.dms', bytes(d)); rc, o = X('install', 'aminet:demo/aga/OmenAGA.dms', 'YES'); check(rc and 'damaged' in o and not any('OmenAGA' in k for k in tree()), 'damaged: refused', o)
    # a hostile image: chains that go round, blocks outside the disk, a drawer inside itself
    for n in range(40):
        z = bytearray(img)
        for _ in range(3):
            b = R.randrange(880, 1200) * 512; k = b + 4 * R.choice([*range(6, 78), 81, 124, 125, 126, 127]); z[k:k + 4] = struct.pack('>I', R.choice([880, 881, 0xffffffff, 1759, 1760, R.randrange(1760)])); s = sum(struct.unpack('>128I', z[b:b + 20] + b'\0' * 4 + z[b + 24:b + 512])) & 0xffffffff; z[b + 20:b + 24] = struct.pack('>I', -s & 0xffffffff)
        put('demo/aga/IFT-WOC-Disk1.dms', bytes(z)); rc, o = X('install', 'aminet:demo/aga/IFT-WOC-Disk1.dms', 'YES', 'FORCE', cpu='68020'); check(rc in (0, 10) and 'overrun' not in o, f'hostile {n}', (rc, o[-600:]))
def t_inst():
    """Programs with an installer of their own. A file of instructions plays Installer (inst.c, sim)"""
    ic = project('SYS:Utilities/Installer', ['APPNAME=My App', 'MINUSER=AVERAGE']); W = lambda p, d: (os.makedirs(os.path.dirname(f'{SYS}/{p}'), exist_ok=True), open(f'{SYS}/{p}', 'wb').write(d))
    A = [('App/App', HUNK + b'1'), ('App/Install', b'(copyfiles)'), ('App/Install.info', ic), ('App/fonts/x.font', b'f')]; P = 'util/app/IconAction.lha'
    def sim(s): open(f'{HOME}/instsim', 'w', encoding='latin1').write(s)
    def base():
        X, put = ami(); put(P, lha(A)); W('S/User-Startup', b'Echo hi\n;BEGIN Other\nx\n;END Other\n'); W('S/Startup-Sequence', b'SetPatch\nExecute S:User-Startup\n'); W('Libs/old.library', libv('old.library', '1.0')); W('Fonts/keep.font', b'k'); W('C/gone', b'was here'); os.chmod(f'{SYS}/C/gone', 0o755); return X, put
    S1 = 'M SYS:Programs\nM SYS:Programs/App\nW SYS:Programs/App/App|prog 1\nW SYS:Fonts/new.font|nf\nW SYS:Fonts/keep.font|k\nA SYS:S/User-Startup|;BEGIN App~Assign App: SYS:Programs/App~;END App~\nW SYS:Libs/old.library|newer library\nD SYS:C/gone\nW ENV:App|x\nW NIL:|x\nW RAM:T/log|x\n'
    X, put = base(); t0 = tree(); sim(S1); rc, o = X('install', 'aminet:' + P, 'YES'); check(rc == 0 and 'was not run' in o and 'Programs/App/Install' in tree(), 'YES alone only unpacks', o); print('\n'.join('  | ' + l for l in o.splitlines())); X('undo', 'YES'); check(tree() == t0, 'as before', set(tree()) ^ set(t0))
    rc, o = X('install', 'aminet:' + P, 'YES', 'INSTALLER'); t = tree(); print('\n'.join('  | ' + l for l in o.splitlines()))
    check(rc == 0 and t['Programs/App/App'] == b'prog 1' and t['Fonts/new.font'] == b'nf' and b'BEGIN App' in t['S/User-Startup'] and t['Libs/old.library'] == b'newer library' and 'C/gone' not in t and '3 new' not in o, 'installer ran', (o, sorted(t)))
    check(not os.path.exists(f'{HOME}/work') and not os.path.exists(f'{HOME}/ijournal'), 'nothing left over', os.listdir(HOME))
    rc, o = X('files', 'util.app.iconaction'); check('App/App' in o and 'new.font' in o and 'keep.font' not in o and 'User-Startup' not in o and 'log' not in o and 'instsim' not in o, 'record', o)
    rc, o = X('verify'); check(rc == 0, 'verify', o)
    u = f'{SYS}/S/User-Startup'; open(u, 'ab').write(b';BEGIN Later\ny\n;END Later\n'); rc, o = X('verify'); check(rc == 0, 'others may add lines', o)
    rc, o = X('remove', 'util.app.iconaction', 'YES'); t = tree(); want = dict(t0); want['S/User-Startup'] = t0['S/User-Startup'] + b';BEGIN Later\ny\n;END Later\n'; check(rc == 0 and t == want, 'removed, everything back', (o, {k: (t.get(k), want.get(k)) for k in set(t) | set(want) if t.get(k) != want.get(k)})); print('\n'.join('  | ' + l for l in o.splitlines()))
    check(not os.listdir(f'{HOME}/backup'), 'no copies left', os.listdir(f'{HOME}/backup'))
    # undo, and undo of the undo
    X, put = base(); t0 = tree(); sim(S1); X('install', 'aminet:' + P, 'YES', 'INSTALLER'); t1 = tree(); rc, o = X('undo', 'YES'); check(rc == 0 and tree() == t0, 'undo', o); rc, o = X('undo', 'YES'); check(rc == 0 and tree() == t1, 'and again runs it once more', (o, set(tree()) ^ set(t1)))
    # an upgrade by the installer, and the way back
    sim('W SYS:Programs/App/App|prog 2\nW SYS:Programs/App/New|n\nW SYS:Fonts/keep.font|changed\nD SYS:Fonts/new.font\n'); rc, o = X('install', 'aminet:' + P, 'YES', 'FORCE'); t2 = tree(); check(rc == 0 and t2['Programs/App/App'] == b'prog 2' and t2['Fonts/keep.font'] == b'changed' and 'Fonts/new.font' not in t2, 'upgrade runs it again', o); rc, o = X('verify'); check(rc == 0, 'verify', o)
    rc, o = X('undo', 'YES'); check(rc == 0 and tree() == t1, 'back to before the upgrade', (o, {k for k in set(tree()) | set(t1) if tree().get(k) != t1.get(k)})); rc, o = X('verify'); check(rc == 0, 'verify', o); rc, o = X('remove', 'util.app.iconaction', 'YES'); check(rc == 0 and tree() == t0, 'and removed', o); check(not os.listdir(f'{HOME}/backup'), 'no copies left', os.listdir(f'{HOME}/backup'))
    # upgrade, then remove
    X, put = base(); t0 = tree(); sim(S1); X('install', 'aminet:' + P, 'YES', 'INSTALLER'); sim('W SYS:Programs/App/App|prog 2\nW SYS:Libs/old.library|newest\nW SYS:Fonts/keep.font|changed\n'); X('install', 'aminet:' + P, 'YES', 'FORCE'); rc, o = X('remove', 'util.app.iconaction', 'YES'); check(rc == 0 and tree() == t0, 'upgraded, then removed: the originals come back', (o, {k: (tree().get(k), t0.get(k)) for k in set(tree()) | set(t0) if tree().get(k) != t0.get(k)})); check(not os.listdir(f'{HOME}/backup'), 'no copies left', os.listdir(f'{HOME}/backup'))
    # stopped by the user, or nothing done
    X, put = base(); t0 = tree(); sim(S1 + 'R SYS:Libs/old.library|SYS:Libs/x.library\nM SYS:Emptied\nX 10\n'); rc, o = X('install', 'aminet:' + P, 'YES', 'INSTALLER'); check(rc and tree() == t0 and 'back as it was' in o and not os.listdir(f'{HOME}/backup'), 'stopped: all put back', (o, set(tree()) ^ set(t0))); print('\n'.join('  | ' + l for l in o.splitlines()))
    sim('W SYS:Fonts/keep.font|k\n'); rc, o = X('install', 'aminet:' + P, 'YES', 'INSTALLER'); check(tree() == t0 and 'changed nothing' in o and not os.listdir(f'{HOME}/backup'), 'nothing done', o); rc, o = X('list'); check('iconaction' not in o, 'not listed', o)
    # drawers: made, removed, renamed
    X, put = base(); os.makedirs(f'{SYS}/Old/Sub'); W('Old/Sub/f', b'1'); t0 = tree(); sim('R SYS:Old|SYS:New\nW SYS:New/Sub/f|2\nM SYS:Made\nW SYS:Made/a|a\nR SYS:Made/a|SYS:Made/b\nX 20\n'); rc, o = X('install', 'aminet:' + P, 'YES', 'INSTALLER'); check(tree() == t0 and not os.path.exists(f'{SYS}/Made') and os.path.isdir(f'{SYS}/Old/Sub'), 'drawers', (o, tree()))
    # drawers made past the door
    X, put = base(); os.makedirs(f'{SYS}/Locale/Help'); os.makedirs(f'{SYS}/Empty'); [os.utime(f'{SYS}/{d}', (1e9, 1e9)) for d in ('Locale/Help', 'Empty')]; dirs = lambda: sorted(d for d, _, _ in os.walk(SYS)); d0 = dirs(); sim('m SYS:Locale/Help/W\nm SYS:Locale/Help/W/pl\nW SYS:Locale/Help/W/pl/a|1\nm SYS:Locale/Help/W/de\nW SYS:Locale/Help/W/de/a|1\nW SYS:Empty/x|1\n'); rc, o = X('install', 'aminet:' + P, 'YES', 'INSTALLER'); rc, o = X('remove', 'util.app.iconaction', 'YES'); check(rc == 0 and dirs() == d0, 'its own drawers go, others stay', (o, set(dirs()) ^ set(d0)))
    # its lines are not in blocks: the file as a whole is kept
    X, put = base(); t0 = tree(); sim('W SYS:S/User-Startup|all mine now\n'); rc, o = X('install', 'aminet:' + P, 'YES', 'INSTALLER'); rc, o = X('remove', 'util.app.iconaction', 'YES'); check(rc == 0 and tree() == t0, 'whole startup file back', o)
    # power cuts: at every line, and while putting back
    n = S1.count('\n'); L = S1.splitlines()
    for i in range(n):
        X, put = base(); t0 = tree(); sim('\n'.join(L[:i] + ['P'] + L[i:]) + '\n'); rc, o = X('install', 'aminet:' + P, 'YES', 'INSTALLER')
        for f in (0, 2, 5):
            r2, o2 = X('update', f'FAULT={f}')
        rc, o3 = X('update'); check(tree() == t0 and not os.path.exists(f'{HOME}/ijournal') and not os.path.exists(f'{HOME}/work'), f'power cut before line {i}', (o, o3, {k for k in set(tree()) | set(t0) if tree().get(k) != t0.get(k)}))
    # finding it
    for nm, files, yes in (('no icon', [('a/Install', b'; x\n(welcome)\n(copyfiles (source "x"))'), ('a/x', b'')], 1), ('some other project', [('a/Install', b'hello'), ('a/Install.info', project('MultiView'))], 0), ('another name', [('a/HD-Setup', b'(x)'), ('a/HD-Setup.info', project('Installer'))], 1), ('a script for IconX', [('a/Install', b'copy'), ('a/Install.info', project('C:IconX'))], 1), ('only an uninstaller', [('a/Uninstall', b'(x)'), ('a/Uninstall.info', project('Installer'))], 0)):
        X, put = base(); put(P, lha(files)); sim('W SYS:mark|1\n'); rc, o = X('install', 'aminet:' + P, 'YES', 'INSTALLER'); check(rc == 0 and ('mark' in tree()) == bool(yes), 'find: ' + nm, o)
    # a damaged icon must not hurt
    R = random.Random(2)
    for n in range(30):
        z = bytearray(ic); [z.__setitem__(R.randrange(4, len(z)), R.randrange(256)) for _ in range(6)]; put(P, lha([('a/Install', b'x'), ('a/Install.info', bytes(z))])); rc, o = X('install', 'aminet:' + P, 'YES', 'FORCE', 'INSTALLER'); check('overrun' not in o and rc in (0, 10), f'damaged icon {n}', o)
def t_lang():
    """Other languages: every text there is, and files that are not what they should be"""
    sys.path.insert(0, HERE + '/../tools'); import lang; reset(); shutil.copy(f'{HERE}/../build/Crate.languages', HOME); publish([{'id': 'tool', 'files': [('Tool/Tool', HUNK)]}]); add(); run('update')
    en = run('install', 'tool', 'DRYRUN')[1]; check('to download' in en, 'English first', en); rc, o = run('language'); check(rc == 0 and 'Deutsch' in o, 'lists them', o)
    rc, o = run('language', 'klingon'); check(rc == 5, 'unknown language', o)
    for n in lang.langs():
        rc, o = run('language', n if n.isascii() else n.split('ç')[0].split('ñ')[0].split('ê')[0] and n); check(rc == 0 and open(f'{HOME}/language', encoding='latin1').read().strip() == n, 'choose ' + n, o)
        E = dict(zip(lang.read('english'), lang.read(n))); cs = lang.SET.get(n, 'latin1'); f = lambda t: E[t].encode(cs).decode('latin1')
        for a, w in ((('install', 'tool', 'DRYRUN'), 'Only showing; nothing was changed.'), (('undo',), 'There is nothing to undo.'), (('remove', 'x'), '%s is not installed.'), (('update',), 'checking signature...'), (('repo', 'remove', 'nix'), 'There is no repository called %s.')):
            rc, o = run(*a); o = o.encode('latin1').decode('utf-8', 'replace').encode('latin1', 'replace').decode('latin1'); w = f(w).replace('%s', 'x' if 'x' in a else 'nix'); check(w in o, f'{n}: {a}', (w, o))
        rc, o = run('info', 'tool'); check(rc == 0, n + ' info', o)
    rc, o = run('install', 'tool', 'YES'); check(rc == 0, 'installs', o); rc, o = run('language', 'auto'); check(rc == 0 and not os.path.exists(f'{HOME}/language'), 'auto', o); check('to download' in run('install', 'tool', 'DRYRUN', 'FORCE')[1], 'English again')
    good = open(f'{HOME}/Crate.languages', 'rb').read(); R = random.Random(6); open(f'{HOME}/language', 'w').write('deutsch\n')
    for i in range(60):
        z = bytearray(good)
        if i % 3 == 0: z = z[:R.randrange(len(z))]
        else: [z.__setitem__(R.randrange(8, 700 if i % 3 == 1 else 9000), R.randrange(256)) for _ in range(5)]
        open(f'{HOME}/Crate.languages', 'wb').write(z); rc, o = run('list', bin='crate-faults'); check(rc == 0 and 'overrun' not in o, f'damaged file {i}', (rc, o[-300:]))
def t_report():
    """The problem report, and suggesting a package (to a small stand-in for the website)"""
    got = []; say = ['ok\n', 200]
    class P(http.server.BaseHTTPRequestHandler):
        def do_POST(s): got.append((s.path, s.headers.get('Content-Type'), s.rfile.read(int(s.headers['Content-Length'])))); s.send_response(say[1]); s.send_header('Content-Length', str(len(say[0]))); s.end_headers(); s.wfile.write(say[0].encode())
        def log_message(*a): pass
    w = http.server.HTTPServer(('127.0.0.1', 0), P); threading.Thread(target=w.serve_forever, daemon=True).start(); at = f'http://127.0.0.1:{w.server_port}\n'
    reset(); publish([{'id': 'tool', 'files': [('Tool/Tool', HUNK)]}]); add(); run('update'); run('install', 'tool', 'YES'); shutil.rmtree(f'{WEB}/mine'); check(run('update')[0] == 10, 'something goes wrong'); f = 'crate-faults'
    rc, o = run('report'); R = f'{RAM}/Crate-report.txt'; t = open(R, encoding='latin1').read(); check(rc == 0 and 'tool' in t and 'crate update (result 10' in t and 'AmigaOS' in t and 'Nothing has been sent' in o, 'report', (rc, o, t)); check(not got, 'a report alone sends nothing')
    import urllib.parse as U; F = lambda i=-1: {k: v[0] for k, v in U.parse_qs(got[i][2].decode(), encoding='latin1').items()}
    open(f'{HOME}/sendhost', 'w').write(at); L = lambda t: t.encode().decode('latin1')
    rc, o = run('report', 'it', 'lost', 'all', 'my', 'YES', 'files', '100%', '&', 'FROM', 'me@example.org', 'YES', bin=f); q = F(); check(rc == 0 and 'It has arrived' in o and 'crate update (result 10' in o, 'report sent', (rc, o)); check(q.get('kind') == 'report' and q['note'] == 'it lost all my YES files 100% &' and q['email'] == 'me@example.org' and q['report'].startswith('This Amiga') and 'crate update (result 10' in q['report'], 'what it holds', q); check(not os.path.exists(R), 'and the file is gone')
    n = len(got); rc, o = run('report', 'x', 'DRYRUN', bin=f); check(rc == 0 and len(got) == n and 'Only showing' in o and 'Nobody can answer' in o, 'report: only showing', o); rc, o = run('report', 'x', 'FROM', 'nobody', 'YES', bin=f); check(rc == 5 and len(got) == n, 'report: no such address', o)
    say[:] = 'busy\n', 429; rc, o = run('report', 'x', 'YES', bin=f); check(rc == 10 and os.path.exists(R) and 'crateapp.xyz/contact' in o, 'report: refused, and kept', o); say[:] = 'ok\n', 200
    for i in range(300): shutil.copy(f'{HOME}/db/tool.pkg', f'{HOME}/db/tool{i:03d}.pkg')
    rc, o = run('report', 'many', 'YES', bin=f); q = F(); check(rc == 0 and len(q['report']) < 8000 and '(and more)' in q['report'] and 'went wrong' in q['report'], 'report: a long list is cut', (rc, len(q['report']))); [os.remove(f'{HOME}/db/tool{i:03d}.pkg') for i in range(300)]; got.clear()
    g = 'https://github.com/someone/ZipTool'; rc, o = run('suggest', g, 'it', 'is', 'good', '&', '100%', 'YES', bin=f)
    check(rc == 0 and 'It has been sent' in o and len(got) == 1, 'sent', (rc, o, got)); q = F(0); check(got[0][0] == '/send' and q.get('note') == 'it is good & 100%' and q['kind'] == 'suggestion' and 'someone/ZipTool' in q['what'] and q['via'].startswith('crate-'), 'what is sent', got)
    say[0] = 'again\n'; rc, o = run('suggest', g, 'YES', bin=f); check(rc == 0 and 'counts for more' in o, 'again', o)
    for a, c in (('bad\n', 400), ('busy\n', 429), ('sorry\n', 500), ('<html>', 200), ('', 200)): say[:] = a, c; rc, o = run('suggest', g, 'YES', bin=f); check(rc == 10, f'refused {c} {a!r}', (rc, o))
    n = len(got); rc, o = run('suggest', g, 'DRYRUN', bin=f); check(rc == 0 and len(got) == n, 'only showing', o); rc, o = run('suggest', 'nonsense', 'YES', bin=f); check(rc == 5 and len(got) == n, 'nonsense', o); w.shutdown(); w.server_close(); rc, o = run('suggest', g, 'YES', bin=f); check(rc == 10 and 'could not be sent' in o, 'no website', o)
def t_needs():
    """Libraries a program uses and nobody wrote down; and what is left over when it goes."""
    F = 'crate-faults'; go = lambda *a, **k: run(*a, bin=F, **k); lib = lambda n, v='1.0', more=(): HUNK + f'$VER: {n} {v} (1.1.94)\r\n\0'.encode() + b'\0'.join(x.encode() for x in more) + b'\0'
    cp = lambda *f: rcp(*[{'op': 'copyGlob', 'src': x, 'dest': d} for x, d in f])
    pk = [{'id': 'pic', 'name': 'Pic', 'files': [('Pic/Pic', uses('dos.library', 'guigfx.library', 'mui/Text.mcc', 'maybe.library', 'odd.library', 'never.library', pad=20000)), ('Pic/Pic.readme', b'mentions other.library in a text')]},
          {'id': 'gfx', 'name': 'Gfx', 'files': [('Libs/guigfx.library', lib('guigfx.library', more=('render.library', 'guigfx.library')))], 'recipe': cp(('Libs/*', 'Libs'))}, {'id': 'rend', 'name': 'Rend', 'files': [('Libs/render.library', lib('render.library'))], 'recipe': cp(('Libs/*', 'Libs'))},
          {'id': 'textmcc', 'name': 'Text.mcc', 'provides': ['text.mcc'], 'files': [('Libs/Text.mcc', lib('Text.mcc'))], 'recipe': cp(('Libs/*', 'Libs/mui'))}, {'id': 'may', 'name': 'May', 'files': [('Libs/maybe.library', lib('maybe.library'))], 'recipe': cp(('Libs/*', 'Libs'))}, {'id': 'plain', 'files': [('Plain/Plain', uses('dos.library'))]}]
    L = {'guigfx.library': 'nosuch|gfx', 'render.library': 'rend', 'maybe.library': '?may', 'never.library': '-', 'dos.library': '-'}
    prg = lambda x: x['id'].startswith(('pic', 'plain'))
    def pub(p, l): publish([x for x in p if prg(x)], repo='wild'); publish([x for x in p if not prg(x)], libs=l)      # the program comes from a source that knows nothing, the libraries from one that does
    def fresh(p=pk, l=L): reset(); pub(p, l); add(); run('repo', 'add', 'wild', f'{URL}/wild', 'YES'); run('update')
    fresh(); rc, o = run('install', 'pic', 'YES'); t = tree(); print('\n'.join('  | ' + l for l in o.splitlines())); check(rc == 0 and {'Libs/guigfx.library', 'Libs/render.library', 'Libs/mui/Text.mcc', 'Programs/Pic/Pic'} <= set(t) and 'Libs/maybe.library' not in t, 'brings what it uses, and what that uses', (o, list(t)))
    check('never.library' not in o and 'maybe' not in o and 'other.library' not in o and 'dos.library' not in o and 'Pic uses these' in o, 'says the right things', o)
    rc, o = run('list'); check(o.count('(needed by others)') == 3, 'they are known to be needed', o); rc, o = run('needs', 'pic'); check(rc == 0 and 'maybe.library' in o and 'do without' in o and 'odd.library' in o, 'asked by name: all of it', o); rc, o = run('tidy'); check('no leftovers' in o, 'nothing left over', o)
    rc, o = run('undo', 'YES'); check(rc == 0 and not [k for k in tree() if 'Pic' in k or k.startswith('Libs/') and k != 'Libs/' and not k.endswith('/')], 'one undo takes back all of it', (o, list(tree())))
    fresh(); run('install', 'pic', 'YES'); rc, o = run('remove', 'pic', 'YES'); check(rc == 0 and 'tidy' in o and 'Gfx' in o and 'Rend' in o and 'Libs/render.library' in tree(), 'remove says what is left over', o); print('\n'.join('  | ' + l for l in o.splitlines()))
    rc, o = run('tidy', 'DRYRUN'); check(rc == 0 and 'Libs/render.library' in tree(), 'tidy only shows', o); rc, o = run('tidy'); check(rc == 0 and 'Nothing was changed' in o, 'asks', o); rc, o = run('tidy', 'YES'); check(rc == 0 and not [k for k in tree() if k.startswith('Libs/') and not k.endswith('/')], 'and tidies', (o, list(tree())))
    rc, o = run('undo', 'YES'); check(rc == 0 and 'Libs/guigfx.library' in tree(), 'which can be undone', o)
    fresh(); run('install', 'pic', 'YES'); run('install', 'gfx', 'FORCE', 'YES'); run('remove', 'pic', 'YES'); rc, o = run('tidy', 'YES'); check('Libs/guigfx.library' in tree() and 'Libs/render.library' in tree() and 'Libs/mui/Text.mcc' not in tree(), 'one you asked for yourself stays, and what it needs', o)
    fresh(); open(f'{SYS}/Libs/guigfx.library', 'wb').write(lib('guigfx.library')); os.makedirs(f'{SYS}/Libs/mui'); open(f'{SYS}/Libs/mui/TEXT.mcc', 'wb').write(b'x'); rc, o = run('install', 'pic', 'YES'); check(rc == 0 and 'uses these' not in o, 'what is here is not fetched', o)
    fresh([p for p in pk if p['id'] != 'gfx']); rc, o = run('install', 'pic', 'YES'); check(rc == 0 and 'none of your sources' in o and 'Libs/mui/Text.mcc' in tree(), 'one that nobody has', o)
    b = dict(pk[1], files=[('Libs/guigfx.library', lib('guigfx.library'))]); fresh([pk[0], b, pk[3]]); os.remove(f'{WEB}/mine/gfx-1.0.lha'); rc, o = run('install', 'pic', 'YES'); check(rc and 'Programs/Pic/Pic' in tree() and 'Libs/mui/Text.mcc' in tree(), 'one that cannot be fetched', o); pub([pk[0], b, pk[3]], L); rc, o = run('needs', 'pic', 'YES'); check(rc == 0 and 'Libs/guigfx.library' in tree(), 'and later on', o)
    fresh(l=None); rc, o = run('install', 'pic', 'YES'); check(rc == 0 and 'Libs/mui/Text.mcc' in tree() and 'Libs/guigfx.library' not in tree(), 'without a list: only what a package says it provides', o)
    v2 = [dict(pk[0], version='2.0', files=[('Pic/Pic', uses('guigfx.library'))])] + pk[1:]; fresh(); run('install', 'pic', 'YES'); pub(v2, L); run('update'); rc, o = run('upgrade', 'YES'); check(rc == 0, 'upgrade', o); rc, o = run('tidy'); check('no leftovers' in o, 'an upgrade keeps them', o)
    fresh(); open(f'{SYS}/Mine', 'wb').write(uses('render.library')); rc, o = run('needs', 'SYS:Mine', 'YES'); check(rc == 0 and 'Libs/render.library' in tree(), 'for a program of your own', o); rc, o = run('tidy'); check('no leftovers' in o, 'that is no leftover', o); rc, o = run('needs', 'nope'); check(rc == 5, 'nothing of that name', o)
    fresh(); run('install', 'pic', 'YES'); d = [f for f in os.listdir(f'{HOME}/db')]; run('save', 'RAM:s', 'YES'); s_ = open(f'{RAM}/s').read(); check('gfx' not in s_ and 'pic' in s_, 'a saved setup leaves them out', s_)
    ext = {'id': 'pic2', 'version': '1.0', 'files': [('P/P', HUNK)], 'requiredCapabilities': ['host-builtin-v1']}; reset(); publish([ext], repo='first'); publish([dict(ext, requiredCapabilities=[])], repo='second'); add('first'); run('repo', 'add', 'second', f'{URL}/second', PUB); run('update'); rc, o = run('install', 'pic2', 'YES'); check(rc == 0 and 'from second' in o, 'the source that has it for this Amiga', o)
    two = {'id': 'pic3', 'name': 'Pic3', 'files': [('Pic3/Pic3', uses('guigfx.library'))]}; fresh(pk + [two]); run('install', 'pic', 'YES'); rc, o = run('install', 'pic3', 'YES'); check('uses these' not in o, 'the second user of a library', o); run('remove', 'pic', 'YES'); rc, o = run('tidy', 'YES'); check('Libs/guigfx.library' in tree() and 'Libs/render.library' in tree() and 'Libs/mui/Text.mcc' not in tree(), 'keeps it, and what it needs', o); run('remove', 'pic3', 'YES'); rc, o = run('tidy', 'YES'); check('Libs/guigfx.library' not in tree(), 'until that goes too', o)
    reset(); publish([dict(pk[0], files=[('Pic/Pic', uses('guigfx.library', 'Text.mcc', pad=90))])] + pk[1:], libs=L); add(); run('update'); rc, o = run('install', 'pic', 'YES'); check(rc == 0 and 'uses these' not in o and 'Libs/guigfx.library' not in tree(), 'a source that lists what is needed is believed', o); rc, o = run('needs', 'pic'); check('guigfx.library' in o and 'do without' in o, 'but it can be asked', o); open(f'{SYS}/Libs/muimaster.library', 'wb').write(b'x'); rc, o = run('install', 'pic', 'FORCE', 'YES'); check(rc == 0 and 'Libs/mui/Text.mcc' in tree(), 'apart from MUI classes for one who has MUI', o)
    fresh(l=dict(L, **{'brender.library': '-'})); open(f'{SYS}/B', 'wb').write(uses('hrender.library')); rc, o = run('needs', 'SYS:B', 'YES'); check('Libs/render.library' in tree(), 'a letter stuck to the name', o)
    m = rcp({'op': 'copyGlob', 'src': 'Libs/*', 'dest': 'Programs/MUI/Libs/mui'}); fresh([dict(pk[3], recipe=m)]); rc, o = run('install', 'textmcc', 'YES'); check(rc == 0 and 'Programs/MUI/Libs/mui/Text.mcc' in tree(), 'a class without MUI', (o, list(tree()))); fresh([dict(pk[3], recipe=m)]); os.makedirs(f'{SYS}/System/MUI/Libs/mui'); rc, o = run('install', 'textmcc', 'YES', mui='sys:System/MUI'); check(rc == 0 and 'System/MUI/Libs/mui/Text.mcc' in tree() and 'Programs/MUI/' not in tree(), 'goes to the MUI there is', (o, list(tree()))); rc, o = run('verify', mui='sys:System/MUI'); check(rc == 0, 'verify', o); rc, o = run('remove', 'textmcc', 'YES', mui='sys:System/MUI'); check(rc == 0 and 'System/MUI/Libs/mui/Text.mcc' not in tree(), 'and gone', o)
    ring = [{'id': 'pic', 'name': 'Pic', 'files': [('Pic/Pic', uses('a1.library'))]}, {'id': 'a1', 'files': [('Libs/a1.library', lib('a1.library', more=('b2.library',)))], 'recipe': cp(('Libs/*', 'Libs'))}, {'id': 'b2', 'files': [('Libs/b2.library', lib('b2.library', more=('a1.library',)))], 'recipe': cp(('Libs/*', 'Libs'))}]; fresh(ring, {'a1.library': 'a1', 'b2.library': 'b2'}); run('install', 'pic', 'YES'); rc, o = run('tidy'); check('no leftovers' in o and 'Libs/b2.library' in tree(), 'libraries that need each other', o); rc, o = run('needs', 'a1'); run('remove', 'pic', 'YES'); rc, o = run('tidy', 'YES'); check('Libs/a1.library' not in tree() and 'Libs/b2.library' not in tree(), 'go together', o); run('undo', 'YES'); check('Libs/a1.library' in tree() and 'Libs/b2.library' in tree(), 'and come back together', o)
    fresh(); n = 0; tot = [0, 0]
    while True:
        fresh(); rc, o = go('install', 'pic', 'YES', f'FAULT={n}')
        if 'power cut' not in o: break
        run('list'); t = tree(); bad = [k for k, v in {'Libs/guigfx.library': 'gfx', 'Libs/render.library': 'rend', 'Libs/mui/Text.mcc': 'textmcc', 'Programs/Pic/Pic': 'pic'}.items() if (k in t) != (f'{v}.pkg' in os.listdir(f'{HOME}/db'))]; check(not bad, f'power cut {n}', (bad, o[-400:]))
        if 'pic.pkg' in os.listdir(f'{HOME}/db'): rc, o2 = run('needs', 'pic', 'YES'); check(rc == 0 and {'Libs/guigfx.library', 'Libs/render.library', 'Libs/mui/Text.mcc'} <= set(tree()), f'made good {n}', o2); tot[1] += 1
        tot[0] += 1; n += 7
    print(f'  {tot[0]} power cuts, {tot[1]} with the program in place')

names = sys.argv[1:] or [n for n in globals() if n.startswith('t_')]
for n in names: print('==', n); globals()[n]()
print(f'{count} checks, {len(fails)} failed'); sys.exit(bool(fails))
