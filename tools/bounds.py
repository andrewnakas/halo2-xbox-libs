import sys,collections; sys.path.insert(0,'tools')
import image as xbe,listing
from capstone.x86 import X86_OP_IMM
T=[v for v in xbe.ORDER if xbe.ROWS[v]['status']!='matched' and xbe.ROWS[v]['owner'] not in ('eh',)]
S=xbe.ORDER
import bisect
def row(a):
    k=bisect.bisect_right(S,a)-1
    v=S[k]
    return v if v<=a<v+xbe.ROWS[v]['n'] else None
into=collections.defaultdict(list); fall=[]; gap=[]
called=set()
for v,r in xbe.ROWS.items():
    for c in r['calls'].split(): called.add(int(c,16))
for v in T:
    L,tab=listing.ins(v); n=xbe.ROWS[v]['n']
    if any(i is None for i in L): gap.append(v)
    for i in L:
        if i is None: continue
        if (i.mnemonic[0]=='j') and i.operands[0].type==X86_OP_IMM:
            t=i.operands[0].imm
            if not v<=t<v+n:
                w=row(t)
                into[(w,'start' if w==t else 'inside' if w else 'none',i.mnemonic if i.mnemonic=='jmp' else 'jcc')].append((v,t))
    last=[i for i in L if i is not None][-1]
    if last.mnemonic not in ('ret','jmp','int3','retf') and not tab: fall.append((v,last.mnemonic))
c=collections.Counter((k[1],k[2],xbe.ROWS[x[0][0]]['owner']) for k,x in into.items())
print(c); print('falls',len(fall),collections.Counter(xbe.ROWS[v]['owner'] for v,_ in fall)); print('undecodable',len(gap),collections.Counter(xbe.ROWS[v]['owner'] for v in gap))
print([(hex(a),b) for a,b in fall[:60]])
for k,x in list(into.items()):
    if k[1]=='none': print([(hex(a),hex(b)) for a,b in x][:3],end=' ')
