import os
import xb,gp,re,sys,random,time,pickle,copy,h
from concurrent.futures import ThreadPoolExecutor
def nz(t):
    if t.startswith('call '): return 'call'
    t=re.sub(r'\bdata_[0-9a-f]+','0',t); t=re.sub(r'^push 0$','push 0',t); return t
xb.RET=[nz(x) for x in xb.RET]
_sc=xb.sc
def sc(L): return (9999,9999) if L is None else (h.dist(xb.RET,[nz(x) for x in L]),h.dist([h.ab(x) for x in xb.RET],[h.ab(nz(x)) for x in L]))
xb.sc=sc
PRE=xb.hide(xb.PRE,[])
gp.HEAD='''long c_client::function_3c3d33(long second, const s_console *console, byte *out, dword *out_size, s_console_task *task)
{
	s_arena arena;
	s_request request;
	s_key console_key;
	s_key session_key;
	int64 time;
	dword options;
	char name[64];
	s_data coded;
	long result;
	char *blank;
	const char *realm;
	dword count;
	dword i, room;
	byte *memory;
'''
K='NOT_BUILT'
def chk(call): return [f'result = {call};',('if','result < 0',['return result;'],[])]
OPEN=['arena.start = (byte *)_alloca(2000);','arena.end = arena.start + 2000;','arena.spare_size = 0;','arena.next = arena.start;','arena.depth = 0;','memset(arena.start, 0, 2000);','arena.spare = out;',('if','out != 0',['arena.spare_size = *out_size;'],[])]
def base(o):
    b=['open_arena(&arena, _alloca(2000), 2000, out, *out_size);'] if o==0 else copy.deepcopy(OPEN) if o==1 else ['memory = (byte *)_alloca(2000);','room = *out_size;','arena.start = memory;']+copy.deepcopy(OPEN)[1:-1]+[('if','out != 0',['arena.spare_size = room;'],[])]
    b+=['memset(&request, 0, sizeof(request));','request.items = 0;','arena.client = this;','console_key.kind = 23;','console_key.size = 16;','console_key.data = (byte *)console->key;',
     ('if','task->saved != 0',['function_3c2d74(&console_key, task->saved, task->session_key);',('if','function_3c3558(&arena, task->saved, &request.items) < 0',[f'return {K};'],[])],['memcpy(task->session_key, console->key, 16);']),
     'session_key.kind = 23;','session_key.size = 16;','session_key.data = task->session_key;']
    b+=chk('function_3c34b5(&arena, 1, &request.items)')+['function_3c2722(&time);']+chk('function_3c3929(&arena, &session_key, &time, &request.items)')+chk('function_3c2c49(&arena, &console_key, request.body.nonce, &request.items)')+chk('function_3c2a94(&arena, console->name, &console_key, &request.items)')
    b+=[('if','task->extra_size != 0',chk('function_3c2bba(&arena, task->extra_size, task->extra, &request.items)'),[]),('if','request.items != 0',['request.flags |= 0x80;'],[]),
     'options = function_3c2702(0x10000);','request.body.option_bits = 32;','request.body.options = &options;','function_3cd0c0(&request.body.nonce, 4);','function_3c262e(&request.body.till, 0, &data_466ca8);',
     ('if','console->domain[0] != 0',[('if','function_3c1133(name, sizeof(name), "%s@%s", console->name, console->domain) < 0',[f'return {K};'],[])],['lstrcpynA(name, console->name, sizeof(name));']),
     ('while',"(blank = strchr(name, ' ')) != 0",["*blank = '_';"]),
     ('if','function_3c3057(&arena, &request.body.name, 10, name, 0) != 0',[f'return {K};'],[]),'request.body.flags |= 0x80;','realm = "XBOX.COM";',('if','second == 0',['realm = console->realm;'],[]),
     'lstrcpynA(task->realm, realm, sizeof(task->realm));',('if','function_3c3057(&arena, &request.body.service, 2, "krbtgt", realm) != 0',[f'return {K};'],[]),'request.body.flags |= 0x40;','request.body.realm = console->realm;',
     'coded.size = *out_size;','coded.data = out;','request.version = 5;','request.type = 10;','request.body.encryptions = data_466ca0;',('if','function_3c2e3f(&arena, &request, 48, &coded.size, &coded.data) != 0',[f'return {K};'],[]),
     '*out_size = coded.size;','count = 0;',('if','task->saved != 0',['task->id = task->saved->id;',('for','i = 0','i < 4','i++',[('if','task->saved->users[i] != 0',['task->users[count++] = task->saved->users[i];'],[])])],[]),
     ('if','second == 0',['task->users[count] = console->id;'],[]),'task->types[task->type_count++] = request.body.nonce;','memcpy(task->key, console->key, 16);','return 0;']
    return b
gp.CONDS=['memory == 0','room == 0','*out_size == 0','out != 0','out == 0','task->saved != 0','task->extra_size != 0','second == 0','second != 0','out == 0','result == 0','result >= 0','request.items == 0','console == 0','task == 0','out_size == 0','count == 0','console->domain[0] != 0','task->type_count == 0','options == 0','realm == 0','blank == 0','i == 0','arena.depth == 0','arena.spare_size == 0','arena.start == 0','console->name[0] == 0','name[0] == 0','coded.size == 0']
gp.SIMPLE=['arena.next = memory;','arena.start = memory;','arena.end = memory + 2000;','room = *out_size;','arena.spare_size = room;','arena.spare = out;','memory = arena.start;','memory = arena.next;','room = 0;','memory = 0;','room = coded.size;','coded.size = room;','return 0;','return result;','return NOT_BUILT;','result = 0;','result = NOT_BUILT;','count = 0;','i = 0;','blank = 0;','realm = 0;','request.items = 0;','options = 0;','request.flags = 0;','request.body.options = 0;','coded.size = 0;','coded.data = 0;',';','arena.client = this;','arena.depth = 0;','arena.spare_size = 0;','time = 0;','count++;','name[0] = 0;','blank = name;','realm = name;','realm = console->realm;','count = result;','i = count;','result = count;','request.body.option_bits = 32;','arena.spare = out;','coded.data = out;','coded.size = *out_size;','session_key = console_key;','count = 4;','i = 32;','memset(&request, 0, sizeof(request));','memset(name, 0, sizeof(name));','memset(&coded, 0, sizeof(coded));','task->type_count = 0;','request.body.nonce = 0;','break;','continue;']
def text(b): return gp.HEAD+'\n'.join(gp.pr(b))+'\n}\n'
def run(secs,seed,jobs=4,n=24):
    rnd=random.Random(seed); t0=time.time(); seen=set(); pop=[]; N=0; best=1e9; st=[base(0),base(2)]
    fit=lambda d,ab,b: d+0.3*ab+0.3*max(0,gp.size(b)-88)
    out=os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))+f'/build/lane_F10/xg_{seed}'
    first=True
    with ThreadPoolExecutor(jobs) as ex:
        while time.time()-t0<secs and best>0.01:
            Bs=[]
            for _ in range(jobs):
                B=[]; g=0
                while len(B)<n and g<2000:
                    g+=1
                    if first and len(B)<2 and not Bs: b=st[len(B)]
                    elif len(pop)<5 or rnd.random()<0.05: b=gp.mutate(rnd.choice(st),rnd)
                    else: b=gp.mutate(min(rnd.sample(pop,min(3,len(pop))),key=lambda e:e[0])[1],rnd)
                    if gp.size(b)>170 or not gp.okjumps(b): continue
                    k=text(b)
                    if k in seen: continue
                    seen.add(k); B.append(b)
                Bs.append(B)
            first=False
            for B,r in ex.map(lambda B:(B,xb.batch([text(b) for b in B],PRE)),Bs):
                for b,(_,L) in zip(B,r):
                    N+=1
                    if L is None: continue
                    d,ab=sc(L); f=fit(d,ab,b); same=[p for p in pop if p[2]==(d,ab)]
                    if len(same)>=3:
                        w=max(same,key=lambda p:p[0])
                        if f>=w[0]: continue
                        pop.remove(w)
                    pop.append((f,b,(d,ab)))
                    if f<best:
                        best=f; print(f'{time.time()-t0:.0f}s {N}: {d} {ab} size {gp.size(b)}',flush=True); open(out+'.cpp','w').write(text(b))
            pop.sort(key=lambda p:p[0]); del pop[150:]
    print('end',N,[p[2] for p in pop[:10]]); pickle.dump(pop,open(out+'.pkl','wb')); return pop
if __name__=='__main__': run(float(sys.argv[1]),int(sys.argv[2]),int(sys.argv[3]))
