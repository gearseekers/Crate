# Copyright (C) 2026 Nicholas Cole / Gear Seekers. GNU General Public License, version 3: see LICENSE.
# hardware tests of install / upgrade / remove / power cuts, through the relay. Run in the shared folder.
import json,subprocess,sys,hashlib,time,os,re
D='files/'; J='hw%d'%(time.time()%1e6); n=0; bad=0
def put(dst,src=None):
    b=open('files/'+(src or dst),'rb').read()
    if src: open('files/'+dst,'wb').write(b)
    return {"do":"put","name":dst,"sha256":hashlib.sha256(b).hexdigest()}
def job(*st):
    global n; n+=1; subprocess.run(['python3','ask.py',f'{J}-{n}',json.dumps(list(st)),'90'],capture_output=True)
    r=json.load(open(f'results/{J}-{n}.json')); return r
def run(*l): return [s.get('text','') for s in job(*[{"do":"run","line":x} for x in l])['steps']]
def idx(t): return job(put('packages.json',t+'.json'),put('packages.json.sig',t+'.sig'))
C=lambda ok,w,x='': (print(('ok   ' if ok else 'FAIL ')+w, '' if ok else x, flush=True), globals().__setitem__('bad',bad+(not ok)))
def state(): return run('cratetest t-state')[0]
def v1(t='a'):                                             # version 1 installed, version 2 on offer
    job(put('repos.txt')); idx(t+'1'); r=run('cratetest update','cratetest install cratetst YES'); idx(t+'2'); r+=run('cratetest update'); return r
def gone(): return run('cratetest remove cratetst YES','cratetest repo remove tst YES')
run('cratetest remove cratetst YES FORCE'); job(put('cratetest'),*[put(f'tst{t}-{v}.lha') for t in 'as' for v in '123'])
r=run('cratetest list'); 
if [l for l in r[0].splitlines() if l.strip() and l.split()[0]!='crate']: print('something is installed, stopping',r); sys.exit(1)
run('cratetest t-clean','cratetest t-setup'); s0=state(); print(s0)
C('journal 0' in s0 and 'LEFTOVER' not in s0,'clean start',s0)
if 'plain' in sys.argv:
    r=v1('s'); s1=state(); print(r[1],s1); C('SYS:Programs/CrateTst/x 18000' in s1 and s1.split('User-Startup')[1]!=s0.split('User-Startup')[1],'installed 1',(r,s1))
    run('cratetest t-edit'); r=run('cratetest list','cratetest upgrade YES','cratetest verify','cratetest list'); s2=state(); print(*r,s2)
    C('C:CrateTstCmd 63000' in s2 and 'CrateTstOld -' in s2 and 'CrateTst/y 2 ' in s2 and 'your copy is saved' in r[1],'upgraded 1 to 2',(r,s2)); C('LEFTOVER' not in s2,'nothing left over',s2)
    r=run('cratetest upgrade YES'); C('up to date' in r[0],'nothing more to do',r)
    run('cratetest t-newer'); idx('s3'); r=run('cratetest update','cratetest upgrade YES'); s3=state(); print(*r); C('Keeping your newer cratetst.library' in r[1] and 'library 42 ' in s3,'a library updated by hand is not downgraded',(r,s3))
    r=run('cratetest remove cratetst YES'); s4=state(); print(*r); C('library 42 ' in s4 and s4.replace(s4.split('LIBS:')[1].split(chr(10))[0],'')==s0.replace(s0.split('LIBS:')[1].split(chr(10))[0],''),'removed: every other file back as it was, byte for byte',(r,s4))
    gone(); run('cratetest t-setup'); C(state()==s0,'clean again',state())
    for what,cmd in (('upgrade','upgrade YES'),('remove','remove cratetst YES')):
        v1(); a=state(); run('Bg cratetest t-hold'); time.sleep(.5); r=run('cratetest '+cmd); b=state(); print(*r); C('LEFTOVER' in b and 'delete it later' in r[0],what+' with the library held open: done, leftover noted',(r,b))
        if what=='upgrade': r=run('cratetest remove cratetst YES'); b=state(); C(b.split('LEFT')[0]==s0,'removing straight after, still held: originals back',(r,b)); print(*r,b)
        else: C(b.split('LEFT')[0]==s0,'originals back',b)
        time.sleep(11); r=run('cratetest list'); b=state(); C(b==s0,'once let go, the leftovers are gone',(r,b)); run('cratetest repo remove tst YES')
if 'cut' in sys.argv:                                      # cut NAME SECONDS : carries on where it stopped
    name=sys.argv[2]; end=time.time()+int(sys.argv[3]); cmd={'install':'install cratetst YES','upgrade':'upgrade cratetst YES','remove':'remove cratetst YES'}[name]; F='hwcut-'+name+'.json'
    def start():
        run('cratetest remove cratetst YES','cratetest repo remove tst YES','cratetest t-clean','cratetest t-setup')
        if name=='install': job(put('repos.txt')); idx('a1'); run('cratetest update')
        else:
            v1()
            if name=='remove': run('cratetest upgrade cratetst YES')
    start()
    if os.path.exists(F): D_=json.load(open(F))
    else: A=state(); run('cratetest '+cmd); Z=state(); start(); D_=dict(A=A,Z=Z,k=0,o=[0,0],bad=[],done=0); C(state()==A,name+': same start twice')
    A,Z=D_['A'],D_['Z']
    while time.time()<end and not D_['done']:
        k=D_['k']; r=run(f'cratetest {cmd} FAULT={k}','cratetest list FAULT=%d'%(k%5),'cratetest list','cratetest t-state'); s=r[3]
        if 'power cut' not in r[0]: D_['done']=1; C(k>10 and s==Z,name+' completes',r); break
        if s not in (A,Z): D_['bad'].append([k,r]); C(0,f'{name}: cut {k}',r)
        D_['o'][s==Z]+=1; D_['k']+=1
        if s!=A: start(); C(state()==A,'could not get back to the start',state()) if state()!=A else None
        json.dump(D_,open(F,'w'))
    json.dump(D_,open(F,'w')); print(name,D_['k'],'cuts so far,',D_['o'][0],'undone,',D_['o'][1],'finished, wrong:',len(D_['bad']),'done' if D_['done'] else 'more to do')
    run('cratetest remove cratetst YES','cratetest repo remove tst YES','cratetest t-clean'); sys.exit()
run('cratetest t-clean','crate clean'); print('done, failed:',bad)
