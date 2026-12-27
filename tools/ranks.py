"""ranks.py: why two commutative operands (base and index of an address, terms of a sum, factors) stand in this order.
  ranks.py FILE VA [--all]          the operand sorts of the last pass, highest rank first (first operand = base = loaded first). N hH: sort number and
                                    hit; name#id = a variable, t#id = a temporary, (27a) = an unnamed expression of that opcode; r = rank
  ranks.py FILE VA --flip H[,H]     the code with the first two operands of sort H the other way round: "0" = that sort is the cause
  ranks.py FILE VA --numbers [LO HI]  every temporary the optimiser made, in order: number, opcode, operands (hex)
  ranks.py FILE VA --vary SPEC [N] [JOBS]   SPEC.py: SLOTS=[(old,[new,..]),..], IDS=lambda sorts: text; combinations with wrong rows and IDS
Rule and use: docs/IDIOMS.md, "Order of two commutative operands". Uses localtools/h2m/c2trace (int3 probes in a copy of the back end)."""
import os,re,struct,subprocess,sys,tempfile
H=os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); ROOT=H+'/xlib'; TMP=ROOT+'/build/ranks'; os.makedirs(TMP,exist_ok=True)
sys.path.insert(0,ROOT+'/tools'); import cc,coff,xl
BINT=H+'/localtools/h2m/c2trace/bin'
R=('eax','ecx','edx','ebx','esp','ebp','esi','edi','base')
class P:
    def __init__(s,rva,i,d): s.rva,s.id,s.d=rva,i,d
    def line(s): return f'L {s.rva:x} {s.id} {len(s.d)}'+''.join(f' {R.index(a)} {len(c)} '+' '.join(map(str,c))+f' {n}' for a,c,n in s.d)
K=6
PR=[P(0x821a7,7,[('esp',[4,0,4,0],96)]),P(0x5fc1c,8,[]),
    P(0x5eeaa,6,[x for k in range(K) for x in (('eax',[0]*k+[0],0x20),('eax',[0]*k+[0x18,0],0x20),('eax',[0]*k+[0x18,4,0],24),('eax',[0]*k+[0x18,0,4,0],24))]+[('edi',[0],0x40)])]
u=lambda b,o=0: struct.unpack_from('<I',b,o)[0] if b and len(b)>=o+4 else None
def nm(b):
    if not b: return ''
    t=b.split(b'\0')[0]; return t.decode('latin1') if t and all(32<=c<127 for c in t) else ''
def parse(path,PR):
    by={p.id:p for p in PR}; d=open(path,'rb').read(); o=4; out=[]
    while o<len(d):
        k=d[o:o+1]; o+=1
        if k==b'C': o+=4; continue
        i=u(d,o); o+=36; D=[]
        for _ in (by[i].d if i in by else ()):
            n=struct.unpack_from('<H',d,o)[0]; o+=2
            if n==0xffff: D.append(None)
            else: D.append(d[o:o+n]); o+=n
        out.append((i,D))
    return out
def run(path,va,text=None,flips=(),PR=PR,keep=None):
    """-> (wrong rows, message, [(n, ADD/MUL, [(name, kind, id, rank, single-def)], global hit number)], text rows)"""
    if text is None: text=open(path,encoding='utf-8',errors='replace').read()
    ext=os.path.splitext(path)[1]
    d=tempfile.mkdtemp(dir=TMP)
    src=d+'/t'+ext; open(src,'w').write(text); obj=d+'/t.obj'; cfg=d+'/c'; out=d+'/o'
    lines=[p.line() for p in PR]
    for hit in flips:   # swap rank of the first two operands: give the second one the top rank
        lines.append(f'S 5ee9d 90 1 {hit} 0 8 0 0x7fffffff 7 3 40 0 16')
    open(cfg,'w').write('\n'.join(lines)+'\n')
    env=cc.env(); env.update(H2M_TRACE_CFG=cc.win(cfg),H2M_TRACE_OUT=cc.win(out))
    fl=[f for f in cc.flags_of(text) if not f.startswith('/GL')]
    a=['wine',BINT+'/cl.exe','/nologo','/c',*fl,'/I'+cc.win(ROOT+'/include'),'/I'+cc.win(os.path.dirname(os.path.abspath(path))),'/Fo'+cc.win(obj),cc.win(src)]
    with open(d+'/log','w+b') as log:
        subprocess.run(a,env=env,stdout=log,stderr=subprocess.STDOUT,stdin=subprocess.DEVNULL,cwd=d,timeout=60); log.seek(0); msg=log.read().decode('latin1')
    try:
        if not os.path.exists(obj): return 9999,msg[:300],[],[]
        o=coff.Obj(open(obj,'rb').read()); RR,F=xl.find(o,text)
        if va not in F: return 9998,'no function',[],[]
        y,s=F[va]; r=RR.function(y,s,va); w,rows=(0,[]) if r is None else xl.side(o,y,s,RR,va,limit=400)
        if r is not None: w=max(w,1)
        sym=re.sub(r'@\d+$','',y['name'][1:]) if y['name'].startswith('_') else y['name']
        res=[]; buf=[]; hit=0
        R_=parse(out,PR)
        if keep is not None: keep.extend(R_)
        for i,D in R_:
            if i==8: buf=[]          # only the last pass is kept
            elif i==7:
                if nm(D[0]).lstrip('_')==sym.lstrip('_') or sym in nm(D[0]): res=buf
                buf=[]
            elif i==6:
                ops=[]
                for k in range(K):
                    a,b,c,c2=D[4*k:4*k+4]; c=c2 if nm(c2) else c
                    if not a: break
                    kind=u(a,4)&0xffff; isv=kind in (0x250,0x24f)
                    ops.append((nm(c) if isv and nm(c) else ('t' if isv else '#%x'%(u(a,0x18) or 0) if kind==0x24b else '('+'%x'%kind+')'),kind,u(b,0x1c) if isv and b else None,u(a,0x10),bool(u(b,0x14)) if isv and b else None))
                    if not u(a,0): break
                buf.append((len(buf),{0x278:'ADD',0x27a:'MUL'}.get(u(D[-1],4)&0xffff,'%x'%(u(D[-1],4)&0xffff)),ops,hit)); hit+=1
        return w,'' if r is None else r[1][:80],res,rows
    finally:
        subprocess.run(['rm','-rf',d])
def fmt(s,al=False):
    n,t,ops,hit=s; v=[o for o in ops if o[1]!=0x24b]
    if len(v)<2 and not al: return None
    return f'{n:3} h{hit:<4}{t} '+'  >  '.join(f'{o[0]}'+(f'#{o[2]:x}' if o[2] is not None else '')+('=' if o[4] else '')+f' r{o[3]:x}' for o in ops)
OPN={0x278:'ADD',0x279:'SUB',0x27a:'MUL',0x252:'DEREF',0x250:'VAR',0x260:'ADDR',0x264:'LOAD',0x263:'ASG',0x27d:'AND',0x24b:'CONST'}
sub=lambda c:[('esi',c+[0],0x30),('esi',c+[0x18,0],0x30),('esi',c+[0x18,0,4,0],24),('esi',c+[0x18,4,0],24)]
VP=PR+[P(0x615b3,30,[('edi',[0],0x30),('esi',[0],0x20)]+sub([0xc])+sub([0xc,0])+sub([0xc,0,0])),P(0x66afb,25,[]),P(0x5fb60,24,[])]
def opnd(a,b,c,c2):
    if not a: return None
    k=u(a,4)&0xffff
    if k==0x24b: return '%x'%(u(a,0x18) or 0)
    n=nm(c) or nm(c2)
    i='%x'%u(b,0x1c) if b and len(b)>=0x20 else '?'
    if k in (0x250,0x24f): return (n if n else 't')+'#'+i if u(b,0x1c)<0x4000 else '?'
    if k==0x252: return '*(%s#%s)'%(n,i) if b and u(b,0x1c)<0x4000 else '*'
    return 'k%x'%k
def numbers(path,va):
    text=open(path,encoding='utf-8',errors='replace').read(); K_=[]; w=run(path,va,text,PR=VP,keep=K_)
    import listing
    n=re.sub(r'@.*','',(listing.NAMES.get(va) or '').lstrip('?_@')); ev=[]
    for i,D in K_:
        if i==7:
            if '%06x'%va in nm(D[0]) or (n and n in nm(D[0])): return w,ev
            ev=[]
        elif i==30: ev.append('%5x %-6s %s'%(u(D[0],0x1c),OPN.get(u(D[1],4)&0xffff,'op%x'%(u(D[1],4)&0xffff)),' , '.join(o for o in (opnd(*D[2+4*k:6+4*k]) for k in range(3)) if o)))
        elif i==25 and ev and ev[-1]!='-- optimiser': ev.append('-- optimiser')
    return w,ev
def vary(path,va,spec,N=60,J=4):
    import itertools,random
    from concurrent.futures import ThreadPoolExecutor
    g={}; exec(open(spec).read(),g); S=g['SLOTS']; W=open(path).read()
    for o,n in S: assert W.count(o)==1,(W.count(o),o)
    C=list(itertools.product(*[range(len(n)+1) for _,n in S]))
    if len(C)>N: random.seed(1); C=[C[0]]+random.sample(C[1:],N-1)
    def one(c):
        t=W
        for (o,n),i in zip(S,c):
            if i: t=t.replace(o,n[i-1])
        w,m,R,_=run(path,va,t)
        try: x=g['IDS'](R) if 'IDS' in g else ''
        except Exception as e: x=repr(e)
        return w,c,x,m[:50]
    with ThreadPoolExecutor(J) as ex:
        for r in sorted(ex.map(one,C)): print(*r)
if __name__=='__main__':
    a=sys.argv[1:]; path,va=a[0],int(a[1],16); o=a[2:]
    if '--numbers' in o:
        w,ev=numbers(path,va); print(w[0],w[1]); q=[int(x,16) for x in o[1:]] or [0,1<<30]
        for e in ev:
            if e[0]=='-' or q[0]<=int(e[:5],16)<=q[1]: print(e)
    elif '--vary' in o: vary(path,va,o[1],*[int(x) for x in o[2:]])
    else:
        fl=[int(x) for x in o[o.index('--flip')+1].split(',')] if '--flip' in o else []
        w,m,S,rows=run(path,va,flips=fl); print(w,m)
        for s in S:
            t=fmt(s,'--all' in o or s[3] in fl)
            if t and (not fl or s[3] in fl): print(t)
        if fl: print('\n'.join(str(x) for x in rows))
