# allm.py SRC VA SPEC : every matching variant of a TEXTS spec, fewest changes first
import sys,os
sys.path[:0]=['build/lane_tmp','tools','tools/qd']
import search,re
from concurrent.futures import ProcessPoolExecutor
src,va=sys.argv[1],int(sys.argv[2],16)
ns={'F':src}; exec(open(sys.argv[3]).read(),ns)
J=[];g={}
for n,t in ns['TEXTS']:
    h,s,b,e=search.split(t,va); g.setdefault(('\n'.join(h),'\n'.join(s),'\n'.join(e)),[]).append((n,b))
for (h,s,e),L in g.items():
    for i in range(0,len(L),16): J.append((h,s,e,L[i:i+16]))
def run(j):
    h,s,e,L=j; name=re.search(r'(\w+)\s*\($',re.sub(r'\(.*','(',s.replace('\n',' '),count=1))[1]
    return [(n,r) for (n,_),r in zip(L,search.job(src,h.split('\n'),s.split('\n'),[b for _,b in L],e.split('\n'),va,name))]
if __name__=='__main__':
    with ProcessPoolExecutor(5) as ex: R=[x for r in ex.map(run,J) for x in r]
    M=sorted((str(n).count("l")*3+str(n).count("1"),str(n)) for n,r in R if r and r[0]==0)
    print(len(R),'variants',len(M),'match:',[n for _,n in M[:12]])
