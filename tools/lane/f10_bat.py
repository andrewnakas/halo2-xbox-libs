"""many functions per compile: loop flags and code of each"""
import sys,os,re,struct,subprocess,tempfile,hashlib
import h,lp,bl,ranks,xl,cc,coff,listing
from ranks import P,u
from concurrent.futures import ThreadPoolExecutor
HDR='// @flags /O1 /Oi\n#include "wmav_lib.h"\n\n'
PRB=[P(0x5ea4f,42,[]),P(0x9a479,40,[('esi',[0x4c],4),('esi',[0x14,0xa4],2),('esi',[0x18,0xa4],2)]),P(0x9a5bf,41,[('esi',[0x14,0xa4],2)]),P(0x45910,43,[('ebx',[0xa4],2),('edi',[0xa4],2)]),P(0x66afb,46,[]),P(0x821a7,7,[('esp',[4,0,4,0],96)])]
def disas(o,y,s):
    hi=min([z['value'] for z in s['syms'] if (z['typ']>>4)==2 and z['value']>y['value']]+[s['size']]); lo=y['value']
    code=s['data'][lo:hi]; L=[]
    for i in listing.MD.disasm(code,0):
        op=i.op_str
        if i.mnemonic[0]=='j': op='L'
        L.append(xl.clean(i.mnemonic,op))
    return L
RET=None
def batch(bodies,hdr=HDR,ext='.c',trace=True):
    """bodies: function text with name function_34077e; returns [(events, lines)]"""
    global RET
    if RET is None: RET=[x[1] for x in xl.theirs(0x34077e)]
    d=tempfile.mkdtemp(dir=ranks.TMP); src=d+'/t'+ext
    t=hdr
    for k,b in enumerate(bodies): t+=b.replace('function_34077e','fvar_%04d'%k)+'\n'
    open(src,'w').write(t); obj=d+'/t.obj'; out=d+'/o'; env=cc.env()
    if trace:
        open(d+'/c','w').write('\n'.join(p.line() for p in PRB)+'\n'); env.update(H2M_TRACE_CFG=cc.win(d+'/c'),H2M_TRACE_OUT=cc.win(out))
    a=['wine',(ranks.BINT if trace else cc.BIN)+'/cl.exe','/nologo','/c','/Gy',*cc.flags_of(t),'/I'+cc.win(ranks.ROOT+'/include'),'/Fo'+cc.win(obj),cc.win(src)]
    try:
        with open(d+'/log','w+b') as log:
            subprocess.run(a,env=env,stdout=log,stderr=subprocess.STDOUT,stdin=subprocess.DEVNULL,cwd=d,timeout=120); log.seek(0); msg=log.read().decode('latin1')
        if not os.path.exists(obj): 
            if len(bodies)==1: return [(msg[:300],None)]
            r=[]
            for b in bodies: r+=batch([b],hdr,ext,trace)
            return r
        o=coff.Obj(open(obj,'rb').read()); code={}
        for y,s in o.functions():
            m=re.search(r'fvar_(\d+)',y['name'])
            if m: code[int(m[1])]=disas(o,y,s)
        ev={}
        if trace:
            cur=[]
            for i,D in ranks.parse(out,PRB):
                if i==7:
                    m=re.search(r'fvar_(\d+)',ranks.nm(D[0]))
                    if m: ev.setdefault(int(m[1]),cur); cur=[]
                else: cur.append((i,D))
        res=[]
        for k in range(len(bodies)): res.append((ev.get(k),code.get(k)))
        return res
    finally: subprocess.run(['rm','-rf',d])
def summary(ev):
    if not isinstance(ev,list): return str(ev)
    out=[]; g=0; f=0
    for i,D in ev:
        if i==40: out.append('L%s-%s:%x'%(lp.s16(D[1]),lp.s16(D[2]),u(D[0]) or 0))
        elif i==41: out.append('o%s'%lp.s16(D[0]))
        elif i==43: out.append('IRR%s-%s'%(lp.s16(D[0]),lp.s16(D[1])))
        elif i==46: out.append('||')
        elif i==42: out.append('|')
    return ' '.join(out)
def sc(L):
    if L is None: return 9999,9999
    return h.dist(RET_(),L),h.dist([h.ab(x) for x in RET_()],[h.ab(x) for x in L])
def RET_():
    global RET
    if RET is None: RET=[re.sub(r'\[\w+\*4','[T',x[1]) if 0 else x[1] for x in xl.theirs(0x34077e)]
    return RET
def many(named,jobs=4,n=24,**k):
    ch=[named[i:i+n] for i in range(0,len(named),n)]
    with ThreadPoolExecutor(jobs) as ex:
        R=list(ex.map(lambda c:batch([b for _,b in c],**k),ch))
    out=[]
    for c,r in zip(ch,R):
        for (name,b),(ev,L) in zip(c,r): out.append((name,b,ev,L,sc(L)))
    return out
if __name__=='__main__':
    import time
    from g3 import V
    f=lambda t:t[t.index('void function_34077e'):]
    t0=time.time()
    for n,b,ev,L,s in many([(a,f(t)) for a,t in V]): print(n,s,summary(ev))
    print(time.time()-t0)
