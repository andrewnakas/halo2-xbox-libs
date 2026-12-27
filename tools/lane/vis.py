"""vis.py SRC VA [k=2]: rows of VA when callees' bodies are taken out of the file (each alone, all, all but one, pairs) or __declspec(noinline) helpers of headers lose theirs"""
import sys,re,os,itertools
sys.path[:0]=[os.path.dirname(os.path.abspath(__file__)),os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))+'/tools',os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))+'/tools/qd']
import exp,search,xl,cc
from concurrent.futures import ThreadPoolExecutor
src,va=sys.argv[1],int(sys.argv[2],16)
s=exp.expand(open(src).read()); keep='%06x'%va
parts=re.split(r'(?m)^(?=[^\s#/{}].*\b\w*_[0-9a-f]{6}\([^;]*\)(?: const)?\s*\n\{)',s)
import listing
callees=set(re.findall(r'call function_([0-9a-f]{6})',listing.show(va)))
P=[]
for p in parts:
    m=re.match(r'([^\n]*?\b\w*_([0-9a-f]{6})\([^\n]*)\n\{',p)
    if m and m[2]!=keep:
        e=p.find('\n}\n'); P.append((m[2],p[:e+3],('' if '::' in m[1] else re.sub(r'^(static|inline) ','',m[1])+';\n'),p[e+3:]))
    else: P.append((None,p,p,''))
names=[p[0] for p in P if p[0]]; mine=[n for n in names if n in callees]
print('callees in the file:',mine,'of',sorted(callees),'| functions in the file',len(names))
def text(out): return ''.join((b if (n in out) else a)+c for n,a,b,c in P)
sets=[()]+[(n,) for n in mine]+[tuple(names)]+[tuple(x for x in names if x!=n) for n in mine]+[tuple(mine)]+(list(itertools.combinations(mine,2)) if len(sys.argv)>3 else [])
def run(o):
    t=text(set(o)); h,sg,b,tl=search.split(t,va)
    d='build/vis_%d_%d'%(os.getpid(),abs(hash(o))%10**9); os.makedirs(d,exist_ok=True)
    f=d+'/s'+os.path.splitext(src)[1]
    r=search.measure(src,f,d+'/s.obj',t,va,None)
    import shutil; shutil.rmtree(d,ignore_errors=True)
    return o,r
search._w[va]=[xl.canon(x[1]) for x in xl.theirs(va)]
with ThreadPoolExecutor(4) as ex:
    for o,r in ex.map(run,sets):
        l='nothing out' if not o else 'all out' if len(o)==len(names) else 'all but '+[x for x in mine if x not in o][0] if len(o)==len(names)-1 and len(names)>2 else 'out '+' '.join(o)
        print(f'{r[0] if r else "fail"!s:>6}  {l}')
