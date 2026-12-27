# exp.py SRC OUT : the source with the tree's own headers written into it (so that member declarations stand in the file: 16 variants per compile)
import re,sys,os
ROOT=os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
def expand(t,seen=None):
    seen=set() if seen is None else seen
    def f(m):
        p=os.path.join(ROOT,'include',m[1])
        if not os.path.exists(p): return m[0]
        if p in seen: return ''
        seen.add(p); return re.sub(r'(?m)^\s*#pragma once.*$','',expand(open(p,encoding='latin1').read(),seen))
    return re.sub(r'(?m)^\s*#\s*include\s+"([^"]+)"[^\n]*',f,t)
if __name__=='__main__': open(sys.argv[2],'w').write(expand(open(sys.argv[1]).read()))
