"""order-free distance: consecutive instruction pairs with the text at jump targets"""
from var import *
import collections,re
_n=lambda t: re.sub(r'\b(push|call|mov ecx,|mov edi,|mov esi,) (data_)?(0x)?([0-9a-f]{5,6})$',r'\1 X',re.sub(r'\?\?_C@\S+|data_[0-9a-f]+','D',t))
def grams(L):
    at={k:i for i,(k,t,l) in enumerate(L)}
    T=[_n(t) for k,t,l in L]
    out=collections.Counter()
    for i,(k,t,l) in enumerate(L):
        nx=T[i+1] if i+1<len(L) else ''
        if t.startswith('jmp') or t.startswith('ret'): nx=''
        tg=''
        if l is not None and l in at: j=at[l]; tg=T[j]+'|'+(T[j+1] if j+1<len(L) else '')
        elif l is not None: tg='?'
        out[(T[i],nx,tg)]+=1
        if t.startswith(('jmp','ret')) and i+1<len(L): out[('after',T[i-1],T[i+1])]+=1
    return out
_c={}
def dist(text,va):
    p=TMP+'/g%d.cpp'%random.randrange(10**9); open(p,'w').write(text)
    try: t,o,msg=xl.build(p)
    finally: os.remove(p)
    if o is None: return 99999
    R,F=xl.find(o,t); y,s=F[va]
    if va not in _c: _c[va]=grams(xl.theirs(va))
    B,_=xl.norm_ours(o,y,s,R); B=[(k,xl.clean(m,q),l) for k,m,q,l in B]
    b=grams(B); a=_c[va]
    return sum((a-b).values())+sum((b-a).values())
def climb(name,va,subs,rounds=6,jobs=6,start=None,quiet=False):
    """subs: (old,[new...]) inside the function; coordinate descent on dist"""
    path=ROOT+'/src/xonline/'+name
    whole=open(path).read()
    m=re.search(r'^[^\n;/]*function_%x\([^;\n]*\)\n\{'%va, whole, re.M)
    a=m.start(); b=whole.index('\n}\n',a)+3
    fn=whole[a:b]
    pos=[]
    for o,n in subs:
        assert fn.count(o)==1,(fn.count(o),o[:90])
        pos.append((fn.index(o),o,n))
    def text(c):
        t=fn
        for (p,o,n),k in sorted(zip(pos,c),key=lambda z:-z[0][0]):
            if k: t=t[:p]+n[k-1]+t[p+len(o):]
        return whole[:a]+t+whole[b:]
    cur=list(start or [0]*len(subs)); seen={}
    def ev(cs):
        todo=[tuple(c) for c in cs if tuple(c) not in seen]
        with ThreadPoolExecutor(jobs) as ex:
            for c,d in zip(todo,ex.map(lambda c:dist(text(c),va),todo)): seen[c]=d
        return [seen[tuple(c)] for c in cs]
    best=ev([cur])[0]
    if not quiet: print('start',best)
    for r in range(rounds):
        cs=[]
        for k,(o,n) in enumerate(subs):
            for v in range(len(n)+1):
                if v!=cur[k]: c=list(cur); c[k]=v; cs.append((c,k,v))
        ds=ev([c for c,_,_ in cs])
        imp=sorted((d,k,v) for d,(c,k,v) in zip(ds,cs) if d<best)
        if not imp: break
        c=list(cur); done=set()
        for d,k,v in imp:
            if k not in done: c[k]=v; done.add(k)
        d2=ev([c])[0]
        if d2<=imp[0][0]: cur,best=c,d2
        else: cur=list(cur); cur[imp[0][1]]=imp[0][2]; best=imp[0][0]
        if not quiet: print('round',r,best,cur)
    return best,cur,text(cur)
if __name__=='__main__':
    print(dist(open((sys.argv[1] if '/' in sys.argv[1] else ROOT+'/src/xonline/'+sys.argv[1])).read(),int(sys.argv[2],16)))
