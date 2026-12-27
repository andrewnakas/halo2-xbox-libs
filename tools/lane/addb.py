# addb.py SRC VA OTHER:va,va [OTHER:va ..] : rows when the bodies of these callees (from other sources) stand in front, in all subsets
import sys,re,os,itertools,shutil
sys.path[:0]=[os.path.dirname(os.path.abspath(__file__)),os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))+'/tools',os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))+'/tools/qd']
import iso,exp,search,xl
src,va=sys.argv[1],int(sys.argv[2],16)
base=open(src).read() if '--raw' in sys.argv else iso.iso(open(src).read(),'%06x'%va)
B=[]
for a in sys.argv[3:]:
    if ':' not in a: continue
    f,vs=a.split(':'); t=open(f).read()
    for v in vs.split(','):
        h,s,b,e=search.split(t,int(v,16)); B.append((v,'\n'.join(s+['{']+b+['}'])+'\n\n'))
h,sg,bd,tl=search.split(base,va)
search._w[va]=[xl.canon(x[1]) for x in xl.theirs(va)]
d='build/addb_%d'%os.getpid(); os.makedirs(d)
for n in range(len(B)+1):
    for c in itertools.combinations(B,n):
        t='\n'.join(h)+'\n'+''.join(x[1] for x in c)+'\n'.join(sg+['{']+bd+['}']+tl)
        f=d+'/s'+os.path.splitext(src)[1]; open(f,'w').write(t)
        text,o,msg=xl.build(f)
        if o is None: print('fail',[x[0] for x in c],msg[:300]); continue
        R,F=xl.find(o,text); r=search.one(o,R,*F[va],va,xl); print(r[0] or 'MATCH',[x[0] for x in c],flush=True)
        if n: open('build/lane_tmp/addb_last'+os.path.splitext(src)[1],'w').write(t)
shutil.rmtree(d)
