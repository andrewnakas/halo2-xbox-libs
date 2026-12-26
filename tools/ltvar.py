"""Variants of a source of a library with link-time code generation (each one is a link of its own, 2-3 seconds):
  ltvar.py MAIN FILE VA[,VA...] SPEC [N] [JOBS]     SPEC: Python with SLOTS=[(old,[new,..]),..]; all combinations; or TEXTS=[(name,text),..]
MAIN is the `@ltcg` source, FILE one of its `@with` sources (or MAIN itself). Prints wrong rows of each VA and the number of matches of the
whole link; `-w` writes the best one if it is better than the source and loses nothing."""
import difflib, itertools, os, random, re, shutil, sys, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from concurrent.futures import ProcessPoolExecutor
import xl, ltcg
ROOT = xl.ROOT


def score(main, name, text, vas):
    mt = open(main, encoding='utf-8').read()
    os.makedirs(os.path.join(ROOT, 'build'), exist_ok=True)
    tmp = tempfile.mkdtemp(dir=os.path.join(ROOT, 'build'))
    try:
        if name == os.path.basename(main):
            mt = text
        else:
            p = os.path.join(tmp, name)
            open(p, 'w').write(text)
            assert f'@with {name}\n' in mt, name
            mt = mt.replace(f'@with {name}\n', f'@with {p}\n')
        img, stubs, msg = ltcg.build(main, mt, tmp)
        if img is None:
            return None, msg[:300]
        R = ltcg.LtcgReferee(img, mt, stubs)
        F = R.functions()
        good, rows, shapes = 0, {}, {}
        ok = set()
        for v, (n, a) in F.items():
            r = R.function(dict(name=n), a, v)
            if r is None:
                ok.add(v)
        for v in vas:
            if v in ok:
                rows[v] = 0
            elif v in F:
                n, a = F[v]
                rows[v] = xl.side(R, dict(name=n), a, R, v, limit=1)[0] or 1
                if SHAPE:
                    shapes[v] = shape(R, dict(name=n), a, v)
            else:
                rows[v] = 999
        if SHAPE:
            return (sum(shapes.values()), sum(rows.values())), {v: f'{shapes.get(v, 0)}/{w}' for v, w in rows.items()}, ok, hashlines(R, F, vas)
        return (sum(rows.values()), -len(ok)), rows, ok, hashlines(R, F, vas)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


SHAPE = False      # True: sort by the rows that differ when registers and frame offsets are left out (good for large differences)
REGS = re.compile(r'\b(?:e[abcd]x|e[sd]i|ebp|[abcd][lhx]|[sd]i)\b')


def shape(R, y, a, v):
    def lines(L):
        out = []
        for k, m, p, l in L:
            s = xl.clean(m, p)
            s = re.sub(r'\[(?:esp|ebp)(?: [+-] \w+)?\]', '[slot]', s)
            s = re.sub(r'^(sub|add) esp, .*', r'\1 esp', s)
            out.append(re.sub(r'\b(table|bytes)_[0-9a-f]+|@[0-9a-f]+', 'T', REGS.sub('R', s)))
        return out
    A = lines([(k, *(s.split(' ', 1) + [''])[:2], l) for k, s, l in (x[:3] for x in xl.theirs(v))])
    B = lines(xl.norm_ours(R, y, a, R)[0])
    sm = difflib.SequenceMatcher(None, A, B, autojunk=False)
    return sum(max(i2 - i1, j2 - j1) for tag, i1, i2, j1, j2 in sm.get_opcodes() if tag != 'equal')


def hashlines(R, F, vas):
    return hash(tuple(R.i.rd(F[v][1], R.size(F[v][1])) for v in vas if v in F))


def one(j):
    try:
        return j[0], score(*j[1])
    except Exception as e:
        return j[0], (None, repr(e)[:300])


def run(main, name, vas, slots=None, texts=None, limit=300, top=12, jobs=3, write=False, out=print):
    src = open(os.path.join(os.path.dirname(main), name), encoding='utf-8').read()
    todo = [('base', src)]
    if texts:
        todo += list(texts)
    else:
        for o, n in slots:
            assert src.count(o) == 1, (src.count(o), o[:80])
        combos = list(itertools.product(*[range(len(n) + 1) for _, n in slots]))[1:]
        if len(combos) > limit:
            random.seed(1)
            combos = random.sample(combos, limit)
        for c in combos:
            t = src
            for (o, n), i in zip(slots, c):
                if i:
                    t = t.replace(o, n[i - 1])
            todo.append((c, t))
    with ProcessPoolExecutor(jobs) as ex:
        res = list(ex.map(one, [(k, (main, name, t, vas)) for k, (c, t) in enumerate(todo)]))
    good = [(r, k) for k, r in res if r[0] is not None]
    for k, r in res:
        if r[0] is None:
            out(f'{todo[k][0]} failed: {r[1][:200]}')
            break
    b = dict(res)[0]
    if b[0] is None:
        return
    out(f'{len(good)} variants; base {[f"{v:x}:{w}" for v, w in b[1].items()]} matches {len(b[2])}')
    seen = set()
    good.sort(key=lambda x: x[0][0])
    for r, k in good:
        if (r[3], len(r[2])) in seen:
            continue
        seen.add((r[3], len(r[2])))
        lost, won = b[2] - r[2], r[2] - b[2]
        out(f'  {" ".join(f"{v:x}:{w}" for v, w in r[1].items())} matches {len(r[2])} {todo[k][0]}' +
            (' lost ' + ' '.join(f'{v:x}' for v in sorted(lost)) if lost else '') + (' won ' + ' '.join(f'{v:x}' for v in sorted(won)) if won else ''))
        if len(seen) >= top:
            break
    r, k = good[0]
    if write and k and r[0] < b[0] and not b[2] - r[2]:
        open(os.path.join(os.path.dirname(main), name), 'w').write(todo[k][1])
        out(f'  written: {todo[k][0]}')
    return good, todo


if __name__ == '__main__':
    a = [x for x in sys.argv[1:] if x != '-w']
    ns = {'F': os.path.join(os.path.dirname(a[0]), a[1])}
    exec(open(a[3]).read(), ns)
    run(a[0], a[1], [int(x, 16) for x in a[2].split(',')], ns.get('SLOTS'), ns.get('TEXTS'), top=int(a[4]) if len(a) > 4 else 12,
        jobs=int(a[5]) if len(a) > 5 else 3, write='-w' in sys.argv)
