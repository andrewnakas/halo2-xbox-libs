"""evolve.py GEN.py SECONDS [threads]: gen(R) writes the body of the function from choices R(options); choices are mutated"""
import sys,os,random,time,importlib.util,re
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
os.makedirs(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..','build','evolve'),exist_ok=True)
sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__)),'..'))
import b,xl,search
from concurrent.futures import ThreadPoolExecutor,wait,FIRST_COMPLETED
spec=importlib.util.spec_from_file_location('g',sys.argv[1]); g=importlib.util.module_from_spec(spec); spec.loader.exec_module(g)
va=g.VA; path=g.FILE; T=float(sys.argv[2]); J=int(sys.argv[3]) if len(sys.argv)>3 else 3
h,f,t=b.setup(path,va)
sig=f[:f.index('{\n')+2]
if '::' not in sig: h+=sig[:-2].replace('\n',' ').strip()+';\n'
search._w[va]=[xl.canon(x[1]) for x in xl.theirs(va)]
rnd=random.Random(int(os.environ.get('SEED','1')))
def make(genome,mut):
    """genome: list of indices; returns text and the genome really used"""
    used=[]
    def R(opts):
        k=len(used)
        if k<len(genome) and k not in mut and genome[k]<len(opts): v=genome[k]
        else: v=rnd.randrange(len(opts))
        used.append(v); return opts[v]
    x=g.gen(R)
    return x,used
seen={}; pop=[]
def new():
    if len(pop)<int(os.environ.get("INIT","30")) or rnd.random()<0.05: return make([],set())
    e=min(rnd.sample(pop,min(4,len(pop))),key=lambda e:e[0])
    n=rnd.choice([1,1,1,2,2,3,5])
    if rnd.random()<0.25:
        o=rnd.choice(pop); c=rnd.randrange(len(e[2])); return make(e[2][:c]+o[2][c:],set())
    return make(e[2],set(rnd.sample(range(len(e[2])),min(n,len(e[2])))))
def batch():
    B=[]; tries=0
    while len(B)<40 and tries<4000:
        tries+=1
        x,u=new()
        if x in seen: continue
        seen[x]=None; B.append((x,u))
    return B
def ev(B): return B,b.measure(h,t,[sig+x for x,_ in B],va,None)
t0=time.time(); best=999; n=0
with ThreadPoolExecutor(J) as ex:
    run={ex.submit(ev,batch()) for _ in range(J+1)}
    while run:
        done,run=wait(run,return_when=FIRST_COMPLETED)
        for d in done:
            B,res=d.result()
            for (x,u),r in zip(B,res):
                n+=1
                if not r or r[0]>=900: continue
                if any(p[3]==r[1] for p in pop): continue
                pop.append([r[0],x,u,r[1]])
                if r[0]<best:
                    best=r[0]; print(f'{time.time()-t0:.0f}s {n}: {best}',flush=True)
                    open(f'build/evolve/best_{va:x}.txt','w').write(sig+x)
            pop.sort(key=lambda p:p[0]); del pop[int(os.environ.get("POP","60")):]
        if best<=0: break
        while time.time()-t0<T and len(run)<J+1:
            q=batch()
            if not q: break
            run.add(ex.submit(ev,q))
print('end',n,'variants, best',best,[p[0] for p in pop[:10]])
