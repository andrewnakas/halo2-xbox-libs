"""flip.py FILE VA seconds seed: which exits after an assignment to result/status are `break` and which `goto done`"""
import sys,time,re
from gram import *
f,VA=sys.argv[1],int(sys.argv[2],16)
path=f if '/' in f else ROOT+'/src/xonline/'+f
src=open(path).read()
m=re.search(r'^[^\n;/]*function_%x\([^;\n]*\)\n\{'%VA, src, re.M); a=m.start(); b=src.index('\n}\n',a)+3
fn=src[a:b]
ST=r'task->(?:result|status) = ([^;]+);\n'
end=fn.index('while (again);') if 'while (again);' in fn else fn.index('	if (task->result != 0)')
if '\ndone:\n' not in fn:
    e2=fn.index('\n',end)+1; fn=fn[:e2]+'done:\n'+fn[e2:]
pts=[]
for m in re.finditer(ST,fn[:end]):
    # an exit already there, or the end of a block
    q=m.end(); x=re.match(r'(?:(?!\t+(?:break|goto|case|else|\}))[^\n]*\n)*(\t+)(break|goto done);\n',fn[q:])
    y=re.match(r'(?:(?!\t+(?:break|goto|case|else|\}))[^\n]*\n)*(\t+)\}\n',fn[q:])
    if x: pts.append((q+x.start(2),q+x.end(),x[2],m[1]))
    elif y: pts.append((q+y.start(1),q+y.start(1),'',m[1],y[1]+'\t'))
def text(c):
    t=fn
    for p,k in sorted(zip(pts,c),reverse=True):
        if p[2]: w=('break','goto done')[k]+';\n' if k<2 else p[2]+';\n'
        else: w=['',p[-1]+'break;\n',p[-1]+'goto done;\n'][k]
        t=t[:p[0]]+w+t[p[1]:]
    return src[:a]+t+src[b:]
opts=[2 if p[2] else 3 for p in pts]
start=[0 if p[2]=='break' else 1 if p[2] else 0 for p in pts]
seen={}
def ev(cs):
    todo=[c for c in dict.fromkeys(map(tuple,cs)) if c not in seen]
    with ThreadPoolExecutor(5) as ex:
        for c,d in zip(todo,ex.map(lambda c:dist(text(c),VA),todo)): seen[c]=d
    return [seen[tuple(c)] for c in cs]
if __name__=='__main__':
    print(len(pts),[(k,p[2],p[3]) for k,p in enumerate(pts)])
    T=float(sys.argv[3]); random.seed(int(sys.argv[4])); t0=time.time(); best=(9999,None); n=len(pts)
    starts=[start,[o-1 for o in opts],[1]*n]
    while time.time()-t0<T:
        if starts: cur=starts.pop(0)
        else:
            q=random.random(); cur=[(o-1 if random.random()<q else random.randrange(o)) for o in opts]
        d=ev([cur])[0]; d0=d
        while time.time()-t0<T:
            cs=[]
            for k in range(n):
                for v in range(opts[k]):
                    if v!=cur[k]: c=list(cur); c[k]=v; cs.append(c)
            for _ in range(15):
                c=list(cur)
                for k in random.sample(range(n),min(n,3)): c[k]=random.randrange(opts[k])
                cs.append(c)
            e=ev(cs); mm=min(e)
            if mm>=d: break
            d=mm; cur=cs[e.index(mm)]
        print(d0,'->',d,cur,flush=True)
        if d<best[0]: best=(d,cur); open(TMP+'/best_flip_%x.txt'%VA,'w').write(text(cur))
        if d==0: break
    print('BEST',best)
