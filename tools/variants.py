#!/usr/bin/env python3
"""./xl var FILE VA SPEC [N] [JOBS]: many variants per compile. SPEC: SLOTS=[(old,[new..])..]; optional NAMES for a single slot"""
import sys, os, itertools, re, collections
T = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [T, os.path.join(T, 'qd')]
import search
from concurrent.futures import ProcessPoolExecutor
f, va, spec = sys.argv[1], int(sys.argv[2], 16), sys.argv[3]
N = int(sys.argv[4]) if len(sys.argv) > 4 else 10
J = int(sys.argv[5]) if len(sys.argv) > 5 else 3
src = open(f).read()
ns = {'F': f}
exec(open(spec).read(), ns)
def texts():
    if 'TEXTS' in ns:
        for n, t in ns['TEXTS']: yield n, t
        return
    S = ns['SLOTS']
    for o, _ in S: assert o in src, o
    for c in itertools.product(*[range(len(n) + 1) for _, n in S]):
        s = src
        ok = True
        for (o, n), i in zip(S, c):
            if i:
                if o not in s: ok = False; break
                s = s.replace(o, n[i - 1], 1)
        if ok: yield c, s
g = collections.OrderedDict()
name = None
for c, s in texts():
    h, sig, b, t = search.split(s, va)
    g.setdefault(('\n'.join(h), '\n'.join(sig), '\n'.join(t)), []).append((c, b))
    if name is None:
        name = re.search(r'(\w+)\s*\($', re.sub(r'\(.*', '(', ' '.join(sig), count=1))[1]
jobs = []
for (h, sig, t), L in g.items():
    for i in range(0, len(L), 16):
        jobs.append((h, sig, t, L[i:i + 16]))
def run(j):
    h, sig, t, L = j
    r = search.job(f, h.split('\n'), sig.split('\n'), [b for _, b in L], t.split('\n'), va, name)
    return [(c, x) for (c, _), x in zip(L, r)]
if __name__ == '__main__':
    res = []
    with ProcessPoolExecutor(J) as ex:
        for r in ex.map(run, jobs): res += r
    bad = sum(1 for c, x in res if not x)
    res = [(x[0], c, x[1][:6]) for c, x in res if x]
    print(len(res), 'variants,', bad, 'did not compile')
    seen = set()
    for d, c, h in sorted(res, key=lambda x: x[0]):
        if h in seen: continue
        seen.add(h)
        print(d if d else 'MATCH', c, ns['NAMES'][c[0] - 1] if 'NAMES' in ns and len(c) == 1 and c[0] else '')
        if len(seen) >= N: break
