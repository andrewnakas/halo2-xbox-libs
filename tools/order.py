"""maximal common pieces of retail and ours wherever they stand: retail range, our range"""
from var import *
def pieces(path_or_text,va,minlen=2):
    text=open(path_or_text).read() if '\n' not in path_or_text else path_or_text
    p=TMP+'/o%d.cpp'%random.randrange(10**9); open(p,'w').write(text)
    try: t,o,msg=xl.build(p)
    finally: os.remove(p)
    if o is None: return msg
    R,F=xl.find(o,t); y,s=F[va]
    A=xl.theirs(va); B,_=xl.norm_ours(o,y,s,R); B=[(k,xl.clean(m,q),l) for k,m,q,l in B]
    import re
    n=lambda t: re.sub(r'(push|call) (data_)?(0x)?([0-9a-f]+)$',r'\1 X',re.sub(r'\?\?_C@\S+|data_56aed8','STR',t))
    a=[n(x[1]) for x in A]; b=[n(x[1]) for x in B]
    ua=[True]*len(a); ub=[True]*len(b); out=[]
    from collections import defaultdict
    while True:
        # longest common run among unused
        best=(0,0,0); prev={}
        pos=defaultdict(list)
        for j,x in enumerate(b):
            if ub[j]: pos[x].append(j)
        prev={}
        for i,x in enumerate(a):
            cur={}
            if ua[i]:
                for j in pos.get(x,()):
                    l=prev.get(j-1,0)+1; cur[j]=l
                    if l>best[0]: best=(l,i-l+1,j-l+1)
            prev=cur
        if best[0]<minlen: break
        l,i,j=best; out.append((i,j,l))
        for k in range(l): ua[i+k]=False; ub[j+k]=False
    out.sort()
    r=[]
    for i,j,l in out: r.append(f'{A[i][0]:5x}..{A[i+l-1][0]:<5x} -> {B[j][0]:5x}..{B[j+l-1][0]:<5x} {l:4d}  {A[i][1]}')
    r.append('retail unmatched: '+'; '.join(f'{A[i][0]:x} {A[i][1]}{A[i][2]:x}' if A[i][2] is not None else f'{A[i][0]:x} {A[i][1]}' for i in range(len(a)) if ua[i]))
    r.append('ours unmatched: '+'; '.join(f'{B[i][0]:x} {B[i][1]}{B[i][2]:x}' if B[i][2] is not None else f'{B[i][0]:x} {B[i][1]}' for i in range(len(b)) if ub[i]))
    return '\n'.join(r)
if __name__=='__main__':
    print(pieces((sys.argv[1] if '/' in sys.argv[1] else ROOT+'/src/xonline/'+sys.argv[1]),int(sys.argv[2],16)))
