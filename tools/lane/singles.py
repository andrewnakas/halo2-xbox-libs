"""singles.py GEN FILE VA GREP [JOBS]: every single choice of gen (all others 0): rows, and the lines of `trace --split` that match GREP (first few, joined)"""
import sys,os,re,subprocess,importlib.util,shutil
sys.path[:0]=['build/lane_tmp','tools','tools/qd']
import search,exp
from concurrent.futures import ThreadPoolExecutor
g_,f,va,pat=sys.argv[1],sys.argv[2],int(sys.argv[3],16),sys.argv[4]; J=int(sys.argv[5]) if len(sys.argv)>5 else 4
spec=importlib.util.spec_from_file_location('g',g_); g=importlib.util.module_from_spec(spec); spec.loader.exec_module(g)
h,s,b,e=search.split(open(f).read(),va)
if hasattr(g,'HEAD'): h=g.HEAD('\n'.join(h)).split('\n')
def make(k,v):
    n=[0]; seen=[]
    def R(o):
        i=n[0]; n[0]+=1; x=v if i==k and v<len(o) else 0; seen.append(len(o)); return o[x]
    return g.gen(R),seen
base,L=make(-1,0)
V=[('base',base)]; S={base}
for k in range(len(L)):
    for v in range(1,L[k]):
        x,_=make(k,v)
        if x not in S: S.add(x); V.append((f'{k}:{v}',x))
def run(a):
    n,x=a; p=f'{os.path.dirname(f)}/w_f1s_{os.getpid()}_{n.replace(":","_")}{os.path.splitext(f)[1]}'
    open(p,'w').write('\n'.join(h+s+['{']+x.rstrip('\n').split('\n')+['}']+e))
    r=subprocess.run(['./xl','trace',p,'%x'%va,'--split'],capture_output=True,text=True,timeout=300).stdout
    os.remove(p)
    return n,[l.strip() for l in r.split('\n') if re.search(pat,l)][:4]
with ThreadPoolExecutor(J) as ex:
    for n,l in ex.map(run,V): print(n,' | '.join(l)[:200],flush=True)
