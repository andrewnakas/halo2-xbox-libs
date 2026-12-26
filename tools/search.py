"""./xl search FILE VA [MINUTES] [JOBS]: random small rewrites of one near function until it matches.
Keeps every distinct code it sees with its distance to retail and goes on from the best and from rare ones. The result (if better
than the start) goes to build/search_<va>.cpp, a whole copy of the file; on a match it says so. Costs no tokens: start it in the
background on a stubborn function and write the next one."""
import difflib, hashlib, os, random, re, sys, time
from concurrent.futures import ProcessPoolExecutor, FIRST_COMPLETED, wait
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, 'qd')]


def split(text, va):
    """(head lines, signature lines, body lines, tail lines) of the function whose name ends in _va"""
    L = text.split('\n')
    names = [r'\w*_0*%x' % va]
    import listing
    n = listing.NAMES.get(va)
    if n:
        names.append(re.escape(re.sub(r'@.*', '', n.lstrip('?_@'))))
        names.append(re.escape(re.sub(r'@.*', '', n[1:] if n[0] == '_' else n.lstrip('?@'))))
    for l in re.findall(r'@symbol\s+(\S+)\s+0x0*%x\b' % va, text):
        m = re.match(r'\?\?([01])(\w+)@', l)
        names.append(r'%s%s' % ('~' if m and m[1] == '1' else '', m[2]) if m else re.escape(re.sub(r'@.*', '', l.lstrip('?_@'))))
    for k, l in enumerate(L):
        if re.match(r'[A-Za-z_]', l) and any(re.search(r'(?<![\w~])' + n + r'\s*\(', l) for n in names):
            j = k
            while j < len(L) and L[j].strip() != '{' and not L[j].rstrip().endswith((';', '}')):
                j += 1
            if j < len(L) and L[j] == '{':
                e = j
                while L[e] != '}':
                    e += 1
                return L[:k], L[k:j], L[j + 1:e], L[e + 1:]
    sys.exit(f'no definition of {va:x} with its braces on lines of their own')


_w = {}


def code(o, R, y, s, xl):
    L, _ = xl.norm_ours(o, y, s, R)
    return [xl.clean(m, p) + ('' if t is None else '') for k, m, p, t in L], [(k, t) for k, m, p, t in L if t is not None]


def copies(head, sig, bodies, name):
    """head with K more declarations of a member, and K renamed definitions; None if the name cannot be copied"""
    out = []
    member = any('::' in l for l in sig)
    if member:
        pat = re.compile(r'(?<![\w~])' + re.escape(name) + r'\s*\(')
        hit = [k for k, l in enumerate(head) if re.match(r'\s', l) and pat.search(l) and l.rstrip().endswith(';') and '=' not in l]
        if len(hit) != 1:
            return None
        l = re.sub(r'\bvirtual\s+', '', head[hit[0]])
        head = head[:hit[0] + 1] + [' '.join(pat.sub(f'{name}__q{k}(', l, count=1) for k in range(len(bodies)))] + head[hit[0] + 1:]
    where = []
    for k, b in enumerate(bodies):
        at = len(head) + len(out)
        sg = '\n'.join(sig)
        sg = re.sub(r'(?<![\w~])' + re.escape(name) + r'(\s*\()', lambda m: f'{name}__q{k}{m[1]}', sg, count=1)
        sg = re.sub(r'(?m)^(static|inline|__forceinline)\s+', '', sg)
        out += sg.split('\n') + ['{'] + b + ['}', '']
        where.append((at + 1, len(head) + len(out)))
    return head, out, where


def job(path, head, sig, bodies, tail, va, name):
    """[(distance, code hash) or None] for each body"""
    import xl, cc, coff
    if va not in _w:
        _w[va] = [xl.canon(x[1]) for x in xl.theirs(va)]
    d = os.path.join(xl.ROOT, 'build', f'se_{os.getpid()}')
    os.makedirs(d, exist_ok=True)
    p, ob = os.path.join(d, 's' + os.path.splitext(path)[1]), os.path.join(d, 's.obj')
    res = [None] * len(bodies)
    live = list(range(len(bodies)))
    c = copies(head, sig, bodies, name) if name else None
    if c is None:  # one at a time under its own name
        for k in live:
            text = '\n'.join(head + sig + ['{'] + bodies[k] + ['}'] + tail)
            res[k] = measure(path, p, ob, text, va, None)
        return res
    for _ in range(6):
        if not live:
            break
        h, o, where = copies(head, sig, [bodies[k] for k in live], name)
        text = '\n'.join(h + o + tail)
        r = measure(path, p, ob, text, va, len(live))
        if isinstance(r, list):
            for k, x in zip(live, r):
                res[k] = x
            break
        bad = {j for l in r for j, (x, y) in enumerate(where) if x <= l <= y}
        if not bad:
            break
        live = [k for j, k in enumerate(live) if j not in bad]
    return res


def measure(path, p, ob, text, va, copies_):
    import xl, cc, coff
    open(p, 'w').write(text)
    msg = cc.compile_file(p, ob, ['/I' + cc.win(os.path.dirname(os.path.abspath(path)))], text)
    if not os.path.exists(ob):
        return tuple(int(x) for x in re.findall(r'\((\d+)\) : (?:fatal )?error', msg)) if copies_ else None
    try:
        o = coff.Obj(open(ob, 'rb').read())
        R, F = xl.find(o, text)
        if not copies_:
            return one(o, R, *F[va], va, xl) if va in F else None
        out = [None] * copies_
        for y, s in o.functions():
            m = re.search(r'__q(\d+)(?=@|$)', y['name'])
            if m:
                out[int(m[1])] = one(o, R, y, s, va, xl)
        return out
    except Exception:
        return [None] * copies_ if copies_ else None


def one(o, R, y, s, va, xl):
    r = R.function(y, s, va)
    lines, jumps = code(o, R, y, s, xl)
    a, b = _w[va], [xl.canon(x) for x in lines]
    dist = sum(max(i2 - i1, j2 - j1) for t, i1, i2, j1, j2 in difflib.SequenceMatcher(None, a, b, autojunk=False).get_opcodes() if t != 'equal')
    h = hashlib.md5(('\n'.join(lines) + repr(jumps)).encode()).hexdigest()
    return (0 if r is None else max(dist, 0.5)), h


def main(path, va, minutes=5.0, jobs=4, seed=None):
    import xl, qdmut, qdsrc, image
    text = open(path, encoding='utf-8', errors='replace').read()
    if re.search(r'^\s*//\s*@ltcg\b', text, re.M):
        sys.exit('not for link-time sources')
    head, sig, body0, tail = split(text, va)
    whole = lambda b: '\n'.join(head + sig + ['{'] + b + ['}'] + tail)
    r = random.Random(seed)
    ctx = dict(unit='\t' if any(l.startswith('\t') for l in body0) else '    ', rtypes=qdmut.RTypes(image.ROOT, text), alts=[],
               reals=qdmut.real_vars('\n'.join(sig + body0)), sig=sig, helpers={}, rhelpers={}, root=image.ROOT, text=text, more='')
    t0 = time.time()
    elites, seen = {}, set()
    n = bad = 0
    with ProcessPoolExecutor(jobs) as ex:
        name = None
        m = re.search(r'([A-Za-z_]\w*)\s*\(', '\n'.join(sig))
        if m and not re.search(r'::~?' + re.escape(m[1]) + r'$', '') and not re.search(r'(\w+)::~?\1\s*\(', '\n'.join(sig)):
            name = m[1]
        if name and ex.submit(job, path, head, sig, [body0], tail, va, name).result()[0] != ex.submit(job, path, head, sig, [body0], tail, va, None).result()[0]:
            name = None  # the copy does not give the same code
        size = 12 if name else 1
        print('batches of', size, flush=True)
        res = ex.submit(job, path, head, sig, [body0], tail, va, None).result()[0]
        if not res:
            sys.exit('the start does not compile or does not hold the function')
        best = start = res[0]
        elites[res[1]] = [res[0], body0, 0, 'start']
        print(f'start {start} wrong rows', flush=True)
        if start == 0:
            return
        run = {}
        while time.time() - t0 < minutes * 60:
            while len(run) < jobs * 2:
              batch = []
              while len(batch) < size:
                E = list(elites.values())
                q = r.random()
                if q < 0.15 or len(E) < 3:
                    e = E[0]
                else:
                    e = min(r.sample(E, min(len(E), 4 if q < 0.7 else 2)), key=lambda x: x[0] + 0.02 * x[2])
                e[2] += 1
                b, desc = e[1], ''
                if len(E) > 4 and r.random() < 0.2:
                    f = min(r.sample(E, 3), key=lambda x: x[0])
                    c = qdsrc.crossover(body0, e[1], f[1], r)
                    if c:
                        b = c
                try:
                    b, ds = qdmut.mutate(list(b), r, ctx, r.choice((1, 1, 1, 2, 2, 3)))
                except Exception:
                    continue
                k = hash('\n'.join(b))
                if k in seen:
                    seen.add(r.random())
                    if len(seen) > 200000:
                        break
                    continue
                seen.add(k)
                if qdsrc.lint(body0, b):
                    continue
                batch.append((b, ds, e[3]))
              run[ex.submit(job, path, head, sig, [x[0] for x in batch], tail, va, name)] = batch
            for f in wait(run, return_when=FIRST_COMPLETED)[0]:
              for (b, ds, frm), res in zip(run.pop(f), f.result()):
                n += 1
                if not res:
                    bad += 1
                    continue
                if res[1] not in elites or len('\n'.join(b)) < len('\n'.join(elites[res[1]][1])) and elites[res[1]][3] != 'start':
                    if res[1] not in elites:
                        elites[res[1]] = [res[0], b, 0, frm + ' > ' + ' + '.join(ds)]
                    else:
                        elites[res[1]][1] = b
                if res[0] < best:
                    best = res[0]
                    out = os.path.join(image.ROOT, 'build', f'search_{va:06x}{os.path.splitext(path)[1]}')
                    open(out, 'w').write(whole(b))
                    print(f'{time.time() - t0:5.0f} s, {n} variants: {best}  {elites[res[1]][3][-160:]}  -> {out}', flush=True)
                if len(elites) > 600:
                    for h in sorted(elites, key=lambda h: elites[h][0] + 0.02 * elites[h][2])[450:]:
                        if elites[h][3] != 'start':
                            del elites[h]
            if best == 0:
                break
        for f in run:
            f.cancel()
    print(('MATCH' if best == 0 else f'best {best} (start {start})') + f'; {n} variants, {bad} did not compile, {len(elites)} distinct codes, {time.time() - t0:.0f} s')
    if best < start:
        d = difflib.unified_diff(body0, min(elites.values(), key=lambda x: x[0])[1], lineterm='', n=0)
        print('\n'.join(l for l in d if not l.startswith(('---', '+++'))))


if __name__ == '__main__':
    a = sys.argv
    main(a[1], int(a[2], 16), float(a[3]) if len(a) > 3 else 5, int(a[4]) if len(a) > 4 else 2)
