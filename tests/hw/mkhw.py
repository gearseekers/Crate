# Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE.
import json,hashlib,base64,struct
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey as K
s=open('../e2e.py').read(); ns={'struct':struct}; exec(s[s.index('def crc16'):s.index('class H(')],ns); lha=ns['lha']
O='/tmp/hw/'; k=K.generate(); pub=base64.b64encode(k.public_key().public_bytes_raw()).decode()
H=b'\0\0\3\xf3'+b'code'*50; lib=lambda v,p:H+f'$VER: cratetst.library {v} (1.1.94)\r\n'.encode()+b'x'*p
op=[{'op':'copyGlob','src':'p/C/*','dest':'C'},{'op':'copyGlob','src':'p/Libs/*','dest':'Libs'},{'op':'copyGlob','src':'p/D/*','dest':'Programs/CrateTst'}]
inj=[{'op':'scriptInject','target':'S:User-Startup','overlay':'p/st','marker':'cratetst'}]
f1=[('p/C/CrateTstCmd',b'one'*20000),('p/C/CrateTstOld',b'old'),('p/Libs/cratetst.library',lib('2.0',30000)),('p/D/x',b'x1'*9000),('p/st',b'; one\n')]
f2=[('p/C/CrateTstCmd',b'two'*21000),('p/Libs/cratetst.library',lib('2.10',31000)),('p/D/x',b'x2'*9000),('p/D/y',b'y2'),('p/st',b'; two\n')]
f0=[('p/C/CrateTstCmd',b'three'),('p/Libs/cratetst.library',lib('1.5',10)),('p/D/x',b'x3'),('p/st',b'; 3\n')]
for tag,ops in (('a',op),('s',op+inj)):
  for v,f,ser in (('1',f1,1),('2',f2,2),('3',f0,3)):
    d=lha(f); n=f'tst{tag}-{v}.lha'; open(O+n,'wb').write(d)
    j=json.dumps({'schema':1,'indexVersion':ser,'packages':[{'id':'cratetst','name':'CrateTst','version':v,'category':'Test','description':'t','deps':[],'conflicts':[],'provides':[],'requiredCapabilities':['copy-glob-v1'],'recipe':{'recipeSchema':1,'ops':ops},'archive':{'url':f'http://local/{n}','mirrors':[],'sha256':hashlib.sha256(d).hexdigest(),'sizeBytes':len(d)}}]}).encode()
    open(O+f'{tag}{v}.json','wb').write(j); open(O+f'{tag}{v}.sig','wb').write(base64.b64encode(k.sign(j)))
open(O+'repos.txt','w').write(f'tst|http://local/x|{pub}\n')
