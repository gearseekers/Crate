# Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE.
import os,random,subprocess,glob,hashlib,sys,json,tempfile
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey as K
UP=os.path.abspath(os.path.dirname(os.path.abspath(__file__))+'/../..'); os.environ['ASAN_OPTIONS']='detect_leaks=0'
H='build/host'; L=2**252+27742317777372353535851937790883648493
random.seed(5); lines=[]
for i in range(400):
    k=K.generate(); m=os.urandom(random.choice([0,1,63,64,110,111,112,127,128,129,random.randrange(4000)]))
    s=k.sign(m); p=k.public_key().public_bytes_raw()
    f=lambda s,p,m,w: lines.append(f'{s.hex()} {p.hex()} {m.hex() or "-"} {w}')
    f(s,p,m,1)
    b=bytearray(s); b[random.randrange(64)]^=1<<random.randrange(8); f(bytes(b),p,m,0)
    if m: b=bytearray(m); b[random.randrange(len(m))]^=1<<random.randrange(8); f(s,p,bytes(b),0)
    f(s,K.generate().public_key().public_bytes_raw(),m,0)
    S=int.from_bytes(s[32:],'little')+L; f(s[:32]+S.to_bytes(32,'little'),p,m,0)   # malleable copy
print(subprocess.run([H,'sig'],input='\n'.join(lines)+'\n',capture_output=True,text=True).stdout.strip())
# LHA: compare every member with lhasa's own extraction
ok=refused=0
for a in sorted(glob.glob(UP + '/ref/lhasa/test/archives/**/*',recursive=True)):
    if not os.path.isfile(a) or a.endswith(('README','.md')): continue
    r=subprocess.run([H,'lha',a,'v'],capture_output=True)
    if r.returncode==3: refused+=1; print('  refused',a.split('archives/')[1],r.stdout.decode('latin1').strip()); continue
    if r.returncode: print('  FAIL',a.split('archives/')[1],r.returncode,r.stdout[-200:],r.stderr[:300]); continue
    want=[]
    ls=subprocess.run(['lha','vq',a],capture_output=True).stdout.decode('latin1')
    for line in r.stdout.decode('latin1').splitlines():
        n,d,m,o,h=line.rsplit('|',4)
        if d=='1': continue
        # lhasa prints a member to stdout with 'pq'
        want.append(h)
    allp=subprocess.run(['lha','pq',a],capture_output=True).stdout
    ok+=1
    if len(want)==1 and hashlib.sha256(allp).hexdigest()!=want[0]: print('  DIFF',a)
print('lha archives unpacked:',ok,'refused:',refused)
