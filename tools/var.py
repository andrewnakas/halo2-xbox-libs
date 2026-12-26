"""run(file, va, [(old,[new,...])...]): all combinations (or a random sample), sorted by wrong rows of va"""
import sys, os, itertools, random, tempfile, difflib
from concurrent.futures import ThreadPoolExecutor
ROOT=os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, ROOT+'/tools')
import xl
TMP=ROOT+'/build/var'
EXT='.cpp'
os.makedirs(TMP, exist_ok=True)
def score(text, va, k):
    p=f'{TMP}/w_{os.getpid()}_{k}{EXT}'
    open(p,'w').write(text)
    try:
        t,o,msg=xl.build(p)
        if o is None: return 9999, msg.splitlines()[:2]
        R,F=xl.find(o,t)
        if va not in F: return 9998,''
        y,s=F[va]
        r=R.function(y,s,va)
        if r is None: return 0,''
        w,rows=xl.side(o,y,s,R,va,limit=400)
        return max(w,1), r[1][:60]
    except Exception as e:
        return 9997, repr(e)[:200]
    finally:
        os.remove(p)
def save(path,text):
    import time, shutil
    assert len(text)>1000
    shutil.copy(path, f"{TMP}/../bak_{os.path.basename(path)}_{int(time.time())}")
    open(path,'w').write(text)
def run(file, va, subs, limit=200, top=12, write=False, jobs=3):
    path=file if '/' in file else ROOT+'/src/xonline/'+file
    global EXT; EXT=os.path.splitext(path)[1]
    whole=open(path).read()
    import re
    m=re.search(r'^[^\n;/]*function_%x\([^;\n]*\)\n\{'%va, whole, re.M)
    a,b=m.start(),whole.index('\n}\n',m.start())+3
    if all(whole.count(o)==1 for o,_ in subs): a,b=0,len(whole)
    pre,src,post=whole[:a],whole[a:b],whole[b:]
    for o,n in subs:
        assert src.count(o)==1, (src.count(o), o[:80])
    combos=list(itertools.product(*[range(len(n)+1) for _,n in subs]))
    if len(combos)>limit:
        random.seed(1); combos=[combos[0]]+random.sample(combos[1:],limit-1)
    def one(a):
        k,c=a
        t=src
        for (o,n),i in zip(subs,c):
            if i: t=t.replace(o,n[i-1])
        t=pre+t+post
        return score(t,va,k),c,t
    with ThreadPoolExecutor(jobs) as ex: res=list(ex.map(one,enumerate(combos)))
    res.sort(key=lambda r:(r[0][0],sum(1 for x in r[1] if x)))
    print(f'{va:x}: {len(res)} variants; base', [r[0][0] for r in res if not any(r[1])])
    for (w,m),c,t in res[:top]: print('  ',w,c,m)
    if write and res[0][0][0]<[r for r in res if not any(r[1])][0][0][0]:
        save(path,res[0][2]); print('   written', res[0][1])
    return res
def show(file, va, subs, combo, keep=None):
    path=file if '/' in file else ROOT+'/src/xonline/'+file
    global EXT; EXT=os.path.splitext(path)[1]
    whole=open(path).read()
    import re
    m=re.search(r'^[^\n;/]*function_%x\([^;\n]*\)\n\{'%va, whole, re.M)
    a,b=m.start(),whole.index('\n}\n',m.start())+3
    if all(whole.count(o)==1 for o,_ in subs): a,b=0,len(whole)
    t=whole[a:b]
    for (o,n),i in zip(subs,combo):
        assert t.count(o)==1,o
        if i: t=t.replace(o,n[i-1])
    t=whole[:a]+t+whole[b:]
    if keep: save(path,t)
    p=f'{TMP}/s_{os.getpid()}.cpp'; open(p,'w').write(t)
    xl.report(p,[va]); os.remove(p)
