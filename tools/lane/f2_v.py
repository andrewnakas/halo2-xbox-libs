"""v.py FILE VA SPEC [N] [JOBS]: whole-file variants, one compile each. SLOTS=[(old,[new..])], or TEXTS list of full texts"""
import sys,os,itertools,random,re
from concurrent.futures import ThreadPoolExecutor
R=os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0,R+'/tools')
import xl
TMP=R+'/build/lane_F2/t'; os.makedirs(TMP,exist_ok=True)
def score(text,va,k,ext):
    p=f'{TMP}/w_{os.getpid()}_{k}{ext}'
    open(p,'w').write(text)
    try:
        t,o,msg=xl.build(p)
        if o is None: return 9999,str(msg.splitlines()[:2]),''
        Rf,F=xl.find(o,t)
        if va not in F: return 9998,'',''
        y,s=F[va]
        r=Rf.function(y,s,va)
        if r is None: return 0,'',''
        w,rows=xl.side(o,y,s,Rf,va,limit=400)
        return max(w,1),'','\n'.join(map(str,rows))
    except Exception as e: return 9997,repr(e)[:200],''
    finally: os.remove(p)
def main():
    f,va,spec=sys.argv[1],int(sys.argv[2],16),sys.argv[3]
    N=int(sys.argv[4]) if len(sys.argv)>4 else 12; J=int(sys.argv[5]) if len(sys.argv)>5 else 4
    src=open(f).read(); ns={'SRC':src}; exec(open(spec).read(),ns)
    ext=os.path.splitext(f)[1]
    V=[]
    if 'TEXTS' in ns: V=list(ns['TEXTS'])
    else:
        S=ns['SLOTS']
        for o,_ in S: assert src.count(o)==1,(src.count(o),o)
        C=list(itertools.product(*[range(len(n)+1) for _,n in S]))
        M=int(os.environ.get('MAX','1500'))
        if len(C)>M: random.seed(1); C=[C[0]]+random.sample(C[1:],M-1)
        for c in C:
            t=src
            for (o,n),i in zip(S,c):
                if i: t=t.replace(o,n[i-1])
            V.append((c,t))
    with ThreadPoolExecutor(J) as ex: res=list(ex.map(lambda a:(score(a[1][1],va,a[0],ext),a[1][0],a[1][1]),enumerate(V)))
    res.sort(key=lambda r:r[0][0])
    seen={}
    for (w,m,rows),c,t in res:
        if w<9000 and rows in seen: seen[rows][2]+=1; continue
        seen[rows if w<9000 else (m,c)]=[w,c,1,m]
    print(len(V),'variants')
    for w,c,n,m in list(seen.values())[:N]: print(w,c,'x%d'%n,m)
    if res[0][0][0]==0: open(f'{R}/build/lane_F2/match_{va:x}{ext}','w').write(res[0][2]); print('MATCH written')
if __name__=='__main__': main()
