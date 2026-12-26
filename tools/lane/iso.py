# iso.py SRC VA OUT : headers written in, all other functions with a retail address taken out (free ones become prototypes)
import re,sys,exp
def iso(s,keep):
    s=exp.expand(s)
    parts=re.split(r'(?m)^(?=[^\s#/{}].*\b\w*_[0-9a-f]{6}\([^;]*\)(?: const)?\s*\n\{)',s); out=[]
    for p in parts:
        m=re.match(r'([^\n]*?\b\w*_([0-9a-f]{6})\([^\n]*)\n\{',p)
        if m and m[2]!=keep:
            e=p.find('\n}\n'); out.append(('' if '::' in m[1] else m[1]+';\n')+(p[e+3:] if e>=0 else ''))
        else: out.append(p)
    return ''.join(out)
if __name__=='__main__': open(sys.argv[3],'w').write(iso(open(sys.argv[1]).read(),'%06x'%int(sys.argv[2],16)))
