"""evo.py GEN.py SECONDS [JOBS]: hill climbing over the choices of gen(R), which returns the body of the function (lines between the braces); 16 bodies per compile"""
import sys,os,random,time,importlib.util,re
sys.path[:0]=[os.path.dirname(os.path.abspath(__file__)),os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))+'/tools',os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))+'/tools/qd']
import search,exp
from concurrent.futures import ProcessPoolExecutor,wait,FIRST_COMPLETED
spec=importlib.util.spec_from_file_location('g',sys.argv[1]); g=importlib.util.module_from_spec(spec); spec.loader.exec_module(g)
va,path=g.VA,g.FILE; T=float(sys.argv[2]); J=int(sys.argv[3]) if len(sys.argv)>3 else 4
head,sig,_,tail=search.split(exp.expand(open(path).read()),va)
if hasattr(g,'HEAD'): head=g.HEAD('\n'.join(head)).split('\n')
name=re.search(r'(\w+)\s*\($',re.sub(r'\(.*','(',' '.join(sig),count=1))[1]
rnd=random.Random(int(os.environ.get('SEED','1')))
def make(genome,mut):
    used=[]
    def R(opts):
        k=len(used)
        v=genome[k] if k<len(genome) and k not in mut and genome[k]<len(opts) else rnd.randrange(len(opts))
        used.append(v); return opts[v]
    return g.gen(R),used
seen=set(); pop=[]
def new():
    if len(pop)<int(os.environ.get('INIT','30')) or rnd.random()<0.05: return make([],set())
    e=min(rnd.sample(pop,min(4,len(pop))),key=lambda e:e[0])
    if rnd.random()<0.25:
        o=rnd.choice(pop); c=rnd.randrange(len(e[2])+1); return make(e[2][:c]+o[2][c:],set())
    return make(e[2],set(rnd.sample(range(len(e[2])),min(rnd.choice([1,1,1,2,2,3,5]),len(e[2])))))
def batch():
    B=[]; tries=0
    while len(B)<16 and tries<2000:
        tries+=1; x,u=new()
        if x not in seen: seen.add(x); B.append((x,u))
    return B
def ev(B): return B,search.job(path,head,sig,[x.rstrip('\n').split('\n') for x,_ in B],tail,va,name)
if __name__=='__main__':
    t0=time.time(); best=999; n=bad=0
    out=os.path.join(os.path.dirname(os.path.abspath(__file__)),f'best_{va:x}.txt')
    with ProcessPoolExecutor(J) as ex:
        run={ex.submit(ev,batch()) for _ in range(J+1)}
        while run:
            done,run=wait(run,return_when=FIRST_COMPLETED)
            for d in done:
                B,res=d.result()
                for (x,u),r in zip(B,res):
                    n+=1
                    if not r: bad+=1; continue
                    if any(p[3]==r[1] for p in pop): continue
                    pop.append([r[0],x,u,r[1]])
                    if r[0]<best:
                        best=r[0]; print(f'{time.time()-t0:.0f}s {n}: {best}',flush=True); open(out,'w').write('\n'.join(sig)+'\n{\n'+x+'}\n')
                pop.sort(key=lambda p:p[0]); del pop[60:]
            if best<=0: break
            while time.time()-t0<T and len(run)<J+1:
                q=batch()
                if not q: break
                run.add(ex.submit(ev,q))
    print('MATCH' if best<=0 else 'end',n,'variants',bad,'bad, best',best,[p[0] for p in pop[:10]])
