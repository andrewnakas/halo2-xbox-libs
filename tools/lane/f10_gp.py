"""genetic programming over structured statements: natural programs whose code is retail's"""
import bat,random,sys,time,copy,re,pickle,os
from concurrent.futures import ThreadPoolExecutor
P='encoder->superframes'; X='encoder->field_4740'; S=P+'[count]'
HEAD='''int function_34077e(s_wmav_encoder *encoder)
{
int part = encoder->field_e / encoder->field_14;
int samples = encoder->field_9244;
int first = encoder->field_38;
int end = encoder->field_3c;
int superframe = encoder->field_4620;
int count = 0;
int i, last, done, k;
'''
T='first + samples + part * 4 > encoder->input_size - encoder->history'
def st(*a): return list(a)
A=st(f'{P}[0].field_4 = 0;',f'{P}[0].field_8 = 0;',f'{P}[1].field_4 = 0;',f'{P}[1].field_8 = 0;',f'{P}[0].field_c = samples;',f'{P}[0].field_18 = 0;',f'{P}[0].type = 1;',f'{P}[0].field_14 = 0;',f'{P}[0].field_10 = -1;','encoder->field_4614 = 1;','return encoder->field_4618 = 1;')
F=st(f'{P}[0].field_4 = first;',f'{P}[0].field_8 = end;')
I=st(f'{S}.type = 1;',f'{S}.field_10 = -1;',f'{S}.field_14 = 0;')
I0=[x.replace('[count]','[0]') for x in I]
M=st('end += samples;','first += samples;',f'{S}.field_8 = first - samples;',f'{P}[count + 1].field_4 = first;',f'{P}[count + 1].field_8 = end;',f'{S}.field_c = samples;',f'{S}.field_18 = -1;',f'{P}[count + 1].field_18 = -2;',('if',f'{S}.field_4 + {S}.field_c > {X}',[f'{S}.field_18 = {X} - {S}.field_4;'],[]))
Q=('if',f'{S}.field_c != 0',['count++;'],[f'{S}.field_4 = {S}.field_8;'])
Z=st('encoder->field_4614 = 0;',('while',f'{P}[encoder->field_4614].field_4 < (encoder->field_18 + 1) * superframe && encoder->field_4614 < count',['encoder->field_4614++;']),'i = 0;',('while',f'{P}[i].field_4 < superframe && i < encoder->field_4614',['i++;']),'return encoder->field_4618 = i;')
def base(top):
    pre=('if','encoder->field_24 == 3',[f'{P}[-1].type = (byte)encoder->field_4670;',('if',f'{X} == 0',list(A),[]),f'{P}[0].field_14 = 0;',f'{P}[0].field_10 = -1;'],[])
    if top: L=[('for','','','',I+[('if',f'first >= {X}',['break;'],[]),('if',T,['break;'],[])]+M+[Q])]
    else: L=I0+[('while',f'first < {X}',[('if',T,['break;'],[])]+M+[Q]+I)]
    return [pre]+F+L+Z
CONDS=['encoder->field_24 == 3','encoder->field_24 == 2','encoder->field_24 == 1',f'{X} == 0',f'{X} > 0',f'first < {X}',f'first >= {X}','count == 0','count > 0','samples == 0','samples > 0','part == 0','i == 0','done','last == 0',f'{S}.field_c == 0',f'{S}.field_18 == -1',f'{S}.field_18 == -2',f'{S}.type == 1',T,'end > first','first == 0','count < 1',f'{S}.field_4 + {S}.field_c > {X}',f'end < {X}',f'end >= {X}','encoder->field_2c',f'first + samples > {X}','last < count','encoder->field_4614 == 0','encoder->field_4618 == 0','k == 0','encoder == 0','first == end',f'{P}[count + 1].field_4 < {X}',f'{P}[count].field_4 < {X}']
SIMPLE=['break;','continue;','return 0;','return encoder->field_4618;','count = 0;','i = 0;',f'first = {X};','done = 0;','done = 1;','last = count;','last = 0;','k = 0;','k = count;','end = first;','count--;','count++;',';','k++;','i = count;','last = first;','encoder->field_4614 = 0;','encoder->field_4614 = count;',f'{S}.type = 1;',f'{S}.field_c = samples;',f'{S}.field_4 = first;',f'{S}.field_8 = end;',f'{S}.field_c = {X} - first;',f'{S}.field_18 = {X} - first;']
def neg(c):
    for a,b in ((' == ',' != '),(' < ',' >= '),(' > ',' <= ')):
        if '&&' in c or '||' in c: break
        if a in c: return c.replace(a,b)
        if b in c: return c.replace(b,a)
    return f'!({c})'
def pr(b,d=1):
    o=[]; t='\t'*d
    for s in b:
        if isinstance(s,str): o.append(t+s)
        elif s[0]=='if':
            o.append(t+f'if ({s[1]})'); o.append(t+'{'); o+=pr(s[2],d+1); o.append(t+'}')
            if s[3]: o.append(t+'else'); o.append(t+'{'); o+=pr(s[3],d+1); o.append(t+'}')
        elif s[0]=='while': o.append(t+f'while ({s[1]})'); o.append(t+'{'); o+=pr(s[2],d+1); o.append(t+'}')
        elif s[0]=='do': o.append(t+'do'); o.append(t+'{'); o+=pr(s[2],d+1); o.append(t+f'}} while ({s[1]});')
        elif s[0]=='for': o.append(t+f'for ({s[1]}; {s[2]}; {s[3]})'); o.append(t+'{'); o+=pr(s[4],d+1); o.append(t+'}')
    return o
def text(b): return HEAD+'\n'.join(pr(b))+'\n}\n'
def bodies(b,loop=False):
    """all statement lists with whether they are inside a loop"""
    yield b,loop
    for s in b:
        if isinstance(s,tuple):
            lp=loop or s[0] in('while','do','for')
            for x in s:
                if isinstance(x,list): yield from bodies(x,lp)
def size(b): return sum(1 if isinstance(s,str) else 1+sum(size(x) for x in s if isinstance(x,list)) for s in b)
def okjumps(b,loop=False):
    for s in b:
        if isinstance(s,str):
            if s in('break;','continue;') and not loop: return False
        else:
            lp=loop or s[0] in('while','do','for')
            if not all(okjumps(x,lp) for x in s if isinstance(x,list)): return False
    return True
def mutate(b,rnd):
    b=copy.deepcopy(b)
    for _ in range(rnd.choice([1,1,1,2,2,3])):
        L=list(bodies(b)); w=[max(1,len(x)) for x,_ in L]; x,lp=rnd.choices(L,w)[0]
        p=rnd.randrange(len(x)+1); q=min(len(x),p+rnd.choice([0,1,1,2,3,5,9,99])); r=x[p:q]; op=rnd.random()
        c=rnd.choice(CONDS); 
        if rnd.random()<0.5: c=neg(c)
        def stmts():
            u=rnd.random()
            if u<0.6: return [rnd.choice(SIMPLE)]
            if u<0.8:
                y,_=rnd.choices(L,w)[0]
                if y: a=rnd.randrange(len(y)); return copy.deepcopy(y[a:a+rnd.choice([1,2,3,5])])
            return [rnd.choice(SIMPLE),rnd.choice(SIMPLE)]
        if op<0.27: x[p:p]=[('if',c,stmts(),stmts() if rnd.random()<0.2 else [])]
        elif op<0.33: x[p:p]=[rnd.choice(SIMPLE)]
        elif op<0.43 and r: x[p:q]=[('if',c,r,copy.deepcopy(r) if rnd.random()<0.5 else [])]
        elif op<0.48 and r: x[p:q]=[('if',c,r,stmts())]
        elif op<0.52 and r: x[p:q]=[rnd.choice([('do','0',r),('for','','','',r+['break;']),('while',c,r),('do',c,r)])]
        elif op<0.60 and x and p<len(x): del x[p]
        elif op<0.66 and p<len(x) and isinstance(x[p],tuple) and x[p][0]=='if':
            s=x[p]; x[p]=('if',neg(s[1]),s[3] or [';'],s[2]) if rnd.random()<0.5 else ('if',c,s[2],s[3])
        elif op<0.72 and p<len(x) and isinstance(x[p],tuple) and x[p][0]=='if':
            s=x[p]; k=q-p
            if rnd.random()<0.5: y=x[p+1:]; x[p]=('if',s[1],s[2],s[3]+y) ; del x[p+1:]
            else: x[p:p+1]=s[2] if rnd.random()<0.5 else s[3]
        elif op<0.80 and p<len(x) and isinstance(x[p],tuple) and x[p][0] in('while','do','for'):
            s=x[p]; body=s[-1] if s[0]!='do' else s[2]; cond=s[1] if s[0]!='for' else s[2]
            u=rnd.randrange(6)
            if u==0: x[p]=('for','',cond,'',body)
            elif u==1 and cond: x[p]=('if',cond,[('do',cond,body)],[])
            elif u==2: x[p]=('for','','','',([('if',neg(cond),['break;'],[])] if cond else [])+body)
            elif u==3: x[p]=('while',(cond+' && '+c) if cond else c,body)
            elif u==4 and body and isinstance(body[0],tuple) and body[0][0]=='if' and body[0][2]==['break;']: x[p]=('while',(cond+' && ' if cond else '')+neg(body[0][1]),body[1:])
            else: x[p]=('do','1',([('if',neg(cond),['break;'],[])] if cond else [])+body)
        elif op<0.88 and len(x)>1:
            a=rnd.randrange(len(x)); s=x.pop(a); x.insert(max(0,min(len(x),a+rnd.choice([-3,-2,-1,1,2,3]))),s)
        elif r:
            y,_=rnd.choices(L,w)[0]; y[rnd.randrange(len(y)+1):0]=copy.deepcopy(r)
    return b
def run(secs,seed,jobs=5,n=24,out=None,tr=False):
    rnd=random.Random(seed); t0=time.time(); seen=set(); pop=[]; N=0; best=1e9; hist=[]
    def fit(d,ab,b): return d+0.5*ab+0.15*max(0,size(b)-50)
    st0=[base(0),base(1)]
    def ev(B): return B,bat.batch([text(b) for b in B],trace=False)
    first=True
    with ThreadPoolExecutor(jobs) as ex:
        while time.time()-t0<secs:
            Bs=[]
            for _ in range(jobs):
                B=[]; g=0
                while len(B)<n and g<2000:
                    g+=1
                    if first and len(B)<2 and not Bs: b=st0[len(B)]
                    elif len(pop)<5 or rnd.random()<0.03: b=mutate(rnd.choice(st0),rnd)
                    else: b=mutate(min(rnd.sample(pop,min(3,len(pop))),key=lambda e:e[0])[1],rnd)
                    if size(b)>140 or not okjumps(b): continue
                    k=text(b)
                    if k in seen: continue
                    seen.add(k); B.append(b)
                Bs.append(B)
            first=False
            for B,res in ex.map(ev,Bs):
                for b,(e,L) in zip(B,res):
                    N+=1
                    if L is None: continue
                    d,ab=bat.sc(L); f=fit(d,ab,b)
                    same=[p for p in pop if p[2]==(d,ab)]
                    if len(same)>=3:
                        w=max(same,key=lambda p:p[0])
                        if f>=w[0]: continue
                        pop.remove(w)
                    pop.append((f,b,(d,ab)))
                    if f<best:
                        best=f; print(f'{time.time()-t0:.0f}s {N}: {d} {ab} size {size(b)}',flush=True)
                        if out: open(out,'w').write(bat.HDR+text(b))
            pop.sort(key=lambda p:p[0]); del pop[150:]
    print('end',N,[p[2] for p in pop[:10]]); return pop
if __name__=='__main__':
    s=int(sys.argv[2]); r=run(float(sys.argv[1]),s,jobs=int(sys.argv[3]),out=os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))+f'/build/lane_F10/gp_{s}.c')
    pickle.dump(r,open(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))+f'/build/lane_F10/gp_{s}.pkl','wb'))
