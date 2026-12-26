"""Random small rewrites of one near function of a library with link-time code generation (as ./xl search does for ordinary sources):
  ltsearch.py MAIN FILE VA [MINUTES] [JOBS]      MAIN: the `@ltcg` source, FILE: one of its `@with` sources
Every link carries 20 copies of the function under other names (nothing calls them, so the function's own body decides their convention, as it
does for every function that is not part of a call cycle). The best version goes to build/ltsearch_VA.cpp."""
import difflib, hashlib, os, re, shutil, sys, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import search, xl, ltcg, cc
MAIN = os.environ.get('LTSEARCH_MAIN', '')
SIZE = 20
ROOT = xl.ROOT


def link(main, path, text, header, tmp):
    """image of the whole library with `text` in place of the file"""
    mt = open(main, encoding='utf-8').read()
    name = os.path.basename(path)
    p, ob = os.path.join(tmp, name), os.path.join(tmp, 'v.obj')
    open(p, 'w').write(text)
    if header:
        for h, t in header.items():
            open(os.path.join(tmp, h), 'w').write(t)
    msg = cc.compile_file(p, ob, ('/GL',), text)
    if not os.path.exists(ob):
        return None, msg
    keep = ltcg.compiled

    def compiled(f, t, flags):
        return (ob, '') if os.path.abspath(f) == os.path.abspath(p) else keep(f, t, flags)
    ltcg.compiled = compiled
    try:
        img, stubs, msg = ltcg.build(main, mt.replace(f'@with {name}\n', f'@with {p}\n'), tmp)
    finally:
        ltcg.compiled = keep
    return (ltcg.LtcgReferee(img, mt, stubs) if img else None), msg


def headers_with(name, count):
    """the library's headers with `count` more declarations of a member function, or None if no header declares it"""
    pat = re.compile(r'^(\s+[\w \*]*?)\b' + re.escape(name) + r'(\([^;]*\));', re.M)
    d = os.path.join(ROOT, 'include')
    for h in os.listdir(d):
        if h.endswith('_lib.h'):
            t = open(os.path.join(d, h)).read()
            m = pat.search(t)
            if m and '__stdcall' not in m[1] and '__fastcall' not in m[1]:
                more = ''.join(f'{m[1]}{name}__q{k}{m[2]};' for k in range(count))
                out = {h: t[:m.end()] + more + t[m.end():]}
                for g in os.listdir(d):
                    if g != h and g.endswith('.h') and f'#include "{h}"' in open(os.path.join(d, g)).read():
                        out[g] = open(os.path.join(d, g)).read()
                return out
    return None


def score(R, n, a, va):
    y = dict(name=n)
    r = R.function(y, a, va)
    L = R.lines(y, a, va)
    lines = [xl.clean(m, p) for k, m, p, l in L]
    x, z = search._w[va], [xl.canon(q) for q in lines]
    dist = sum(max(i2 - i1, j2 - j1) for t, i1, i2, j1, j2 in difflib.SequenceMatcher(None, x, z, autojunk=False).get_opcodes() if t != 'equal')
    h = hashlib.md5(('\n'.join(lines) + repr([(k, l) for k, m, p, l in L if l is not None])).encode()).hexdigest()
    return (0 if r is None else max(dist, 0.5)), h


def job(path, head, sig, bodies, tail, va, name):
    if va not in search._w:
        search._w[va] = [xl.canon(x[1]) for x in xl.theirs(va)]
    res = [None] * len(bodies)
    live = list(range(len(bodies)))
    main = os.environ['LTSEARCH_MAIN']
    if name is None:
        tmp = tempfile.mkdtemp(dir=os.path.join(ROOT, 'build'))
        try:
            for k in live:
                R, msg = link(main, path, '\n'.join(head + sig + ['{'] + bodies[k] + ['}'] + tail), None, tmp)
                if R:
                    F = R.functions()
                    if va in F:
                        res[k] = score(R, *F[va], va)
        finally:
            shutil.rmtree(tmp, ignore_errors=True)
        return res
    member = any('::' in l for l in sig)
    for _ in range(6):
        if not live:
            break
        tmp = tempfile.mkdtemp(dir=os.path.join(ROOT, 'build'))
        try:
            header = headers_with(name, len(live)) if member else None
            out, where = [], []
            for j, k in enumerate(live):
                at = len(head) + len(out)
                sg = re.sub(r'(?<![\w~])' + re.escape(name) + r'(\s*\()', lambda m: f'{name}__q{j}{m[1]}', '\n'.join(sig), count=1)
                out += sg.split('\n') + ['{'] + bodies[k] + ['}', '']
                where.append((at + 1, len(head) + len(out)))
            first = '\n'.join(sig + ['{'] + bodies[live[0]] + ['}'])
            text = '\n'.join(head + out + first.split('\n') + tail)
            R, msg = link(main, path, text, header, tmp)
            if R is None:
                lines = [int(x) for x in re.findall(r'\((\d+)\) : (?:fatal )?error', msg)]
                bad = {j for l in lines for j, (x, y) in enumerate(where) if x <= l <= y} or ({0} if lines else set())
                if not bad:
                    break
                live = [k for j, k in enumerate(live) if j not in bad]
                continue
            for n, a in R.i.sym.items():
                m = re.search(r'__q(\d+)(?=@|$)', n)
                if m:
                    res[live[int(m[1])]] = score(R, n, a, va)
            break
        except Exception:
            break
        finally:
            shutil.rmtree(tmp, ignore_errors=True)
    return res


def main(argv):
    os.environ['LTSEARCH_MAIN'] = os.path.abspath(argv[0])
    path = os.path.join(os.path.dirname(argv[0]), argv[1])
    va, minutes, jobs = int(argv[2], 16), float(argv[3]) if len(argv) > 3 else 5, int(argv[4]) if len(argv) > 4 else 2
    import ltsearch
    search.job = ltsearch.job
    code = open(search.__file__).read()
    code = code[code.index('def main('):code.index("if __name__ == '__main__'")]
    code = code.replace('size = 12 if name else 1', f'size = {SIZE} if name else 1').replace("f'search_{va:06x}", "f'ltsearch_{va:06x}")
    exec(compile(code, search.__file__, 'exec'), search.__dict__)
    search.main(path, va, minutes, jobs)


if __name__ == '__main__':
    main(sys.argv[1:])
