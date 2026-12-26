"""mini.py START MATCHED VA OUT: takes back every difference that the match does not need"""
import sys,os,difflib
sys.path[:0]=['build/lane_F2','tools']; import v
a=open(sys.argv[1]).read().split('\n'); b=open(sys.argv[2]).read().split('\n'); va=int(sys.argv[3],16); out=sys.argv[4]; ext=os.path.splitext(out)[1]
ops=[o for o in difflib.SequenceMatcher(None,a,b,autojunk=False).get_opcodes() if o[0]!='equal']
def text(keep):
    r=[]; p=0
    for k,(t,i1,i2,j1,j2) in enumerate(ops):
        r+=a[p:i1]; r+=b[j1:j2] if k in keep else a[i1:i2]; p=i2
    return '\n'.join(r+a[p:])
keep=set(range(len(ops))); assert v.score(text(keep),va,'m',ext)[0]==0
again=True
while again:
    again=False
    for k in sorted(keep):
        if v.score(text(keep-{k}),va,'m',ext)[0]==0: keep-={k}; again=True
open(out,'w').write(text(keep)); print(len(ops),'->',len(keep)); os.system(f'diff {sys.argv[1]} {out}')
