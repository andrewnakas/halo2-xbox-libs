"""b.py FILE VA SLOTS.py: like v.py, but many variants of the one function in each compile. Slots must lie inside the function (or HEAD slots: tried one by one outside).
env: N shown, MAX combos, J threads, B batch"""
import sys, os, itertools, tempfile, random, re
from concurrent.futures import ThreadPoolExecutor
R=os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, R+'/tools')
os.makedirs(R+'/build/evolve',exist_ok=True)
import xl, cc, coff, search
SC=eval(os.environ['SCORE']) if 'SCORE' in os.environ else None
def setup(path, va):
    text=open(path).read()
    m=[x for x in re.finditer(r'(?m)^[A-Za-z_][^\n;]*%06x\([^;{]*\)\n\{'%va, text)]
    assert len(m)==1,len(m)
    i=m[0].start(); j=text.index('\n}\n',i)+3
    return text[:i],text[i:j],text[j:]
def measure(head, tail, funcs, va, names):
    out=[None]*len(funcs)
    live=list(range(len(funcs)))
    for _ in range(14):
        if not live: break
        parts=[]; where=[]; at=head.count('\n')+1
        for k in live:
            f=re.sub(r'(\w*%06x)\('%va, lambda m: m[1].replace('%06x'%va,'%06x__q%d'%(va,live.index(k)))+'(', funcs[k], count=1)
            n=f.count('\n'); where.append((at,at+n)); at+=n; parts.append(f)
        t=head+''.join(parts)+tail
        fd,p=tempfile.mkstemp(suffix='.cpp',dir=R+'/build/evolve'); os.write(fd,t.encode()); os.close(fd)
        ob=p[:-4]+'.obj'
        msg=cc.compile_file(p,ob,(),t)
        ok=os.path.exists(ob) and os.path.getsize(ob)
        o=coff.Obj(open(ob,'rb').read()) if ok else None
        for f in (p,ob):
            if os.path.exists(f): os.remove(f)
        if not ok and re.search('C1083|C1001|did not answer',msg): continue
        if not ok:
            lines={int(x) for x in re.findall(r'\((\d+)\) : (?:fatal )?error', msg)}
            bad={k for k,(a,b) in zip(live,where) if any(a<=l<b for l in lines)}
            if not bad: print(msg[:300]); break
            for k in bad: out[k]=(999,msg[:150])
            live=[k for k in live if k not in bad]; continue
        Rf,F=xl.find(o,t)
        for y,s in o.functions():
            m=re.search(r'%06x__q(\d+)'%va, y['name'])
            if m: 
                k=live[int(m[1])]; out[k]=search.one(o,Rf,y,s,va,xl)
                if SC: out[k]=(SC('; '.join(search.code(o,Rf,y,s,xl)[0]))+(out[k][0] if 'SCW' in os.environ else out[k][0]/1000.0),out[k][1])
        break
    return out
def main():
    path, va = sys.argv[1], int(sys.argv[2],16)
    g={}; exec(open(sys.argv[3]).read(), g)
    S=g['SLOTS']
    head,func,tail=setup(path,va)
    sig=func[:func.index('\n{')]
    if '::' not in sig: head+=sig.replace('\n',' ')+';\n'
    search._w[va]=[xl.canon(x[1]) for x in xl.theirs(va)]
    for o,_ in S:
        if func.count(o)!=1: sys.exit('slot found %d times: %s'%(func.count(o),o[:80]))
    combos=list(itertools.product(*[range(len(a)+1) for _,a in S]))
    M=int(os.environ.get('MAX','3000'))
    if len(combos)>M: random.seed(1); combos=random.sample(combos,M)
    funcs=[]
    for c in combos:
        t=func
        for (o,a),k in zip(S,c):
            if k: t=t.replace(o,a[k-1])
        funcs.append(t)
    B=int(os.environ.get('B','40'))
    chunks=[list(range(i,min(i+B,len(funcs)))) for i in range(0,len(funcs),B)]
    res=[]
    with ThreadPoolExecutor(int(os.environ.get('J','3'))) as ex:
        for ch,r in zip(chunks, ex.map(lambda ch: measure(head,tail,[funcs[k] for k in ch],va,None),chunks)):
            for k,x in zip(ch,r): res.append(((x or (998,''))[0],combos[k],(x or (998,''))[1]))
    res.sort(key=lambda x:x[0])
    seen={}
    for d,c,h in res:
        if h in seen and d<900: seen[h][2]+=1; continue
        seen[h]=[d,c,1]
    for d,c,n in list(seen.values())[:int(os.environ.get('N','14'))]: print(d,c,'x%d'%n)
    bad=[r for r in res if r[0]>=900]
    if bad: print(len(bad),'bad, e.g.',bad[0])
    print(len(combos),'variants',len(seen),'codes')
if __name__=='__main__': main()
