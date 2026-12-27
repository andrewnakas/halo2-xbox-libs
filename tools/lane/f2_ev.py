"""ev.py GEN.py SECONDS [JOBS]: like tools/lane/evolve.py for any function name; gen(R) gives the lines between the braces. env SEED INIT POP ONE=1 (one per compile)"""
import sys,os,random,time,importlib.util
R0=os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path[:0]=[R0+'/tools',R0+'/tools/qd']
import search,re,xl
_c=xl.canon
def _canon(x):
    x=_c(x)
    x=re.sub(r'^(f\w+ (?:qword )?)\[(?:data_[0-9a-f]+|__real\w*)\]',r'\1[K]',x)
    return re.sub(r'^call (?:function_372d48|__CIpow|function_3219f0|0x3219f0|_strchr)$','call CI',x)
xl.canon=_canon
from concurrent.futures import ProcessPoolExecutor,wait,FIRST_COMPLETED
spec=importlib.util.spec_from_file_location('g',sys.argv[1]); g=importlib.util.module_from_spec(spec); spec.loader.exec_module(g)
va=g.VA; path=g.FILE; T=float(sys.argv[2]); J=int(sys.argv[3]) if len(sys.argv)>3 else 3
text=open(path).read()
if hasattr(g,'EDIT'): text=g.EDIT(text)
head,sig,body0,tail=search.split(text,va)
if hasattr(g,'SIG'): sig=g.SIG.split('\n')
name=re.search(r'(\w+)\s*\($',re.sub(r'\(.*','(',' '.join(sig),count=1))[1]
rnd=random.Random(int(os.environ.get('SEED','1')))
def make(genome,mut):
    used=[]
    def R(opts):
        k=len(used)
        if k<len(genome) and k not in mut and genome[k]<len(opts): v=genome[k]
        else: v=rnd.randrange(len(opts))
        used.append(v); return opts[v]
    return g.gen(R),used
seen={}; pop=[]
def new():
    if len(pop)<int(os.environ.get("INIT","30")) or rnd.random()<0.05: return make([],set())
    e=min(rnd.sample(pop,min(4,len(pop))),key=lambda e:e[0])
    n=rnd.choice([1,1,1,2,2,3,5])
    if rnd.random()<0.25:
        o=rnd.choice(pop); c=rnd.randrange(len(e[2])); return make(e[2][:c]+o[2][c:],set())
    return make(e[2],set(rnd.sample(range(len(e[2])),min(n,len(e[2])))))
def ev(B,nm): return B,search.job(path,head,sig,[x.rstrip('\n').split('\n') for x,_ in B],tail,va,nm)
def main():
    nm=name
    with ProcessPoolExecutor(J) as ex:
        a=[ex.submit(ev,[(('\n'.join(body0)),None)],q).result()[1] for q in (name,None)]
        if a[0]!=a[1] or os.environ.get('ONE'): nm=None
        size=24 if nm else 2
        print('start',a,'batch',size,flush=True)
        def batch():
            B=[]; tries=0
            while len(B)<size and tries<4000:
                tries+=1; x,u=new()
                if x in seen: continue
                seen[x]=None; B.append((x,u))
            return B
        t0=time.time(); best=999; n=0
        run={ex.submit(ev,batch(),nm) for _ in range(J+1)}
        bad=0
        while run:
            done,run=wait(run,return_when=FIRST_COMPLETED)
            for d in done:
                B,res=d.result()
                for (x,u),r in zip(B,res):
                    n+=1
                    if not r: bad+=1; badx=x; continue
                    if any(p[3]==r[1] for p in pop): continue
                    pop.append([r[0],x,u,r[1]])
                    if r[0]<best:
                        best=r[0]; print(f'{time.time()-t0:.0f}s {n}: {best}',flush=True)
                        open(f'{R0}/build/lane_F2/best_{va:x}.txt','w').write(x)
                pop.sort(key=lambda p:p[0]); del pop[int(os.environ.get("POP","60")):]
            if best<=0: break
            while time.time()-t0<T and len(run)<J+1:
                q=batch()
                if not q: break
                run.add(ex.submit(ev,q,nm))
        print('end',n,'variants, bad',bad,'best',best,[p[0] for p in pop[:12]])
        if bad: open(f'{R0}/build/lane_F2/bad_{va:x}.txt','w').write(badx)
if __name__=='__main__': main()
