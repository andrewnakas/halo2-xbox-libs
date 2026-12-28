#!/usr/bin/env python3
"""xl: the workbench of the library decompilation. Commands:
  xl.py dis VA...              listing of retail functions
  xl.py check FILE [VA...]     compile, compare every function of the file (or only VA...); differences side by side
  xl.py q FILE                 the same, one line for each function that is not a match
  xl.py asm FILE VA            our code of one function
  xl.py range A B              listing of every function between two addresses
  xl.py plan LIB [BYTES]       a library cut into source files of about BYTES (default 5000) of code: start, end, functions, open ones
  xl.py like VA [N]            matched functions with similar code, and the source of the best one
  xl.py grep 'REGEX'           matched functions whose listing has the text (instructions joined with '; ')
  xl.py search FILE VA [MIN] [JOBS]   random small rewrites of a near function until it matches (no tokens; run it in the background)
  xl.py trace FILE VA [..]     what the compiler decided (register priorities, scheduler lists, frame slots)
  xl.py whatif FILE VA [--kind K] [--depth 2] [--force CFG] [--legal CFG]   which single decision inside the compiler gives retail's bytes
  xl.py lib DIR                every source of a folder: what is matched, near and missing in its address span
  xl.py all                    every source; writes config/status.csv (coordinator only)
  xl.py stat                   progress by library
"""
import csv, difflib, os, re, sys, tempfile, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import image as xbe, cc, coff, listing
from referee import Referee, MARKED
ROOT = xbe.ROOT
STATUS = os.path.join(ROOT, 'config', 'status.csv')


def build(path, extra=(), tag=''):
    text = open(path, encoding='utf-8', errors='replace').read()
    if re.search(r'^\s*//\s*@ltcg\b', text, re.M):
        import ltcg, shutil
        os.makedirs(os.path.join(ROOT, 'build'), exist_ok=True)
        tmp = tempfile.mkdtemp(dir=os.path.join(ROOT, 'build'))
        try:
            img, stubs, msg = ltcg.build(path, text, tmp)
        finally:
            shutil.rmtree(tmp, ignore_errors=True)
        return text, (ltcg.LtcgReferee(img, text, stubs) if img else None), msg
    os.makedirs(os.path.join(ROOT, 'build'), exist_ok=True)
    fd, obj = tempfile.mkstemp(suffix='.obj', dir=os.path.join(ROOT, 'build'))
    os.close(fd)
    msg = cc.compile_file(path, obj, extra, text)
    o = None
    if os.path.exists(obj) and os.path.getsize(obj):
        o = coff.Obj(open(obj, 'rb').read())
    if os.path.exists(obj):
        os.remove(obj)
    return text, o, msg


def find(o, text):
    """retail address -> (symbol, section) for each function of the object that has an address"""
    if hasattr(o, 'functions') and hasattr(o, 'stubs'):
        F = {}
        for v, (n, a) in o.functions().items():
            F[v] = (dict(name=n), a)
        return o, F
    R = Referee(o, text)
    out = {}
    for y, s in o.functions():
        a = R.address(y['name'])
        if a in xbe.ROWS and a not in out:
            out[a] = (y, s)
    return R, out


def norm_ours(o, y, s, R):
    """our code as listing lines"""
    if isinstance(s, int):
        return o.lines(y, s, next(v for v, (n, a) in o.functions().items() if a == s)), None
    hi = min([z['value'] for z in s['syms'] if (z['typ'] >> 4) == 2 and z['value'] > y['value']] + [s['size']])
    lo = y['value']
    code = s['data'][lo:hi]
    rel = {r[0] - lo: r for r in s['rel'] if lo <= r[0] < hi}
    tab = [z['value'] - lo for z in s['syms'] if z['value'] > lo and (z['typ'] >> 4) != 2 and any(k >= z['value'] - lo and (k - z['value'] + lo) % 4 == 0 for k in rel) and re.match(r'\$L\d+|\$T\d+', z['name'])]
    lines, tg = [], set()
    L = []
    k = 0
    end = len(code)
    # jump tables start at the first label that a DIR32 of an indexed jump refers to
    for r in rel.values():
        z = o.syms[r[1]]
        if r[2] == 6 and z['sec'] == s['i']:
            a = struct_u32(code, r[0] - lo)
            t = z['value'] + a - lo
            b = code[r[0] - lo - 3:r[0] - lo]
            if b[:2] == b'\xff\x24' and t > r[0] - lo:
                end = min(end, t)
    while k < end:
        i = next(listing.MD.disasm(code[k:k + 16], k, 1), None)
        if i is None:
            L.append((k, 'db', code[k:k + 1].hex(), None))
            k += 1
            continue
        op = i.op_str
        r = next((rel[j] for j in range(k, k + i.size) if j in rel), None)
        lab = None
        if r:
            z = o.syms[r[1]]
            a = struct_u32(code, r[0] - lo)
            nm = z['name']
            if z['sec'] == s['i'] and r[2] == 6:
                nm = f'@{z["value"] + a - lo:x}'
            else:
                ad = R.address(nm)
                if ad is not None:
                    q = ad + (a if r[2] == 6 else 0)
                    nm = listing.name_of(q) or f'data_{q:06x}'
                elif a and r[2] == 6:
                    nm += f'+{a:x}'
            if r[2] == 0x14:
                op = nm
            else:
                h = f'0x{a:x}' if a > 9 else str(a)
                if a == 0 and '[0]' in op:
                    op = op.replace('[0]', f'[{nm}]', 1)
                elif a == 0 and '[' in op and not re.search(r'(?<![0-9a-fx])0x0(?![0-9a-f])|, 0$', op):
                    op = op.replace(']', f' + {nm}]', 1)
                else:
                    m = list(re.finditer(r'(?<![0-9a-fx])' + re.escape(h) + r'(?![0-9a-f])', op))
                    if m:
                        op = op[:m[-1].start()] + nm + op[m[-1].end():]
                    else:
                        op += ' ' + nm
        elif i.mnemonic[0] == 'j' or i.mnemonic.startswith('loop'):
            t = i.operands[0].imm if i.operands and i.operands[0].type == 2 else None
            if t is not None:
                lab = t
                tg.add(t)
                op = 'L'
        L.append((k, i.mnemonic, op, lab))
        k += i.size
    return L, tg


def struct_u32(b, k):
    return int.from_bytes(b[k:k + 4], 'little')


def clean(m, op):
    s = op.replace('dword ptr ', '').replace(' ptr ', ' ').replace('xmmword [', 'xmm[')
    s = re.sub(r'0x([0-9a-f]+)', lambda q: q[1] if q[1].isdigit() and int(q[1], 16) < 10 else '0x' + q[1], s)
    return f'{m} {s}'.rstrip()


def theirs(va):
    out = []
    n = xbe.ROWS[va]['n']
    k = -1
    for l in listing.show(va, offsets=True).splitlines()[1:]:
        if l.startswith(('L', 'table_', 'bytes_', '##')):
            continue
        m = re.match(r'\s*([0-9a-f]+)\s+(.*?)(?:\s+; .*)?$', l)
        if m:
            t = m[2]
            tgt = None
            q = re.match(r'(j\w+|loop\w*) L([0-9a-f]+)$', t)
            if q:
                tgt = int(q[2], 16)
                t = f'{q[1]} L'
            out.append((int(m[1], 16), t, tgt))
    return out


def canon(t):
    return re.sub(r'\b(table|bytes)_[0-9a-f]+|@[0-9a-f]+', 'T', re.sub(r'\[(\w+)\*4 \+ ', r'[\1*4 + ', t))


def side(o, y, s, R, va, width=46, limit=60):
    A = theirs(va)
    B, _ = norm_ours(o, y, s, R)
    B = [(k, clean(m, p), l) for k, m, p, l in B]
    a = [x[1] for x in A]
    b = [x[1] for x in B]
    norm = lambda t: re.sub(r'\b(table|bytes)_[0-9a-f]+|@[0-9a-f]+', 'T', re.sub(r'\[(\w+)\*4 \+ ', r'[\1*4 + ', t))
    na, nb = [norm(x) for x in a], [norm(x) for x in b]
    sm = difflib.SequenceMatcher(None, na, nb, autojunk=False)
    pair = {}
    rows = []
    wrong = 0
    for tag, i1, i2, j1, j2 in sm.get_opcodes():
        if tag == 'equal':
            for k in range(i2 - i1):
                pair[A[i1 + k][0]] = B[j1 + k][0]
                rows.append((' ', i1 + k, j1 + k))
        else:
            for k in range(max(i2 - i1, j2 - j1)):
                rows.append(('!', i1 + k if i1 + k < i2 else None, j1 + k if j1 + k < j2 else None))
                wrong += 1
    out = []
    marks = []
    for m, i, j in rows:
        if m == ' ' and A[i][2] is not None and pair.get(A[i][2]) != B[j][2]:
            m = 'j'
            wrong += 1
        marks.append(m)
    shown = 0
    last = -9
    for k, (m, i, j) in enumerate(rows):
        near = any(marks[x] != ' ' for x in range(max(0, k - 2), min(len(rows), k + 3)))
        if not near:
            continue
        if shown >= limit:
            out.append(f'   ... ({sum(1 for x in marks[k:] if x != " ")} more wrong rows)')
            break
        if k != last + 1:
            out.append('   --')
        last = k
        f = lambda X, q, t: '' if q is None else f'{X[q][0]:4x} {X[q][1]}' + (f'{X[q][2]:x}' if X[q][2] is not None else '')
        out.append(f' {marks[k]} {f(A, i, 0):<{width}} | {f(B, j, 0)}')
        shown += 1
    return wrong, out


def emitted_copy(y, r):
    """array helpers (??_H, ??_I, ??_L, ??_M) that the compiler puts into every object that needs them: retail's copy comes from
    one file, the others do not count"""
    return r is not None and y['name'].startswith(('??_H', '??_I', '??_L', '??_M'))


def report(path, only=(), quiet=False, limit=60, extra=()):
    text, o, msg = build(path, extra)
    if o is None:
        print(f'{path}: DOES NOT COMPILE\n' + '\n'.join(msg.splitlines()[:25]))
        return None
    w = [l for l in msg.splitlines() if 'error' in l]
    R, F = find(o, text)
    good, res = [], {}
    for va in sorted(F):
        y, s = F[va]
        r = R.function(y, s, va)
        if emitted_copy(y, r):
            continue
        res[va] = r
        if r is None:
            good.append(va)
    F = {v: x for v, x in F.items() if v in res}
    print(f'{os.path.basename(path)}: {len(good)} of {len(F)} match')
    for va in sorted(F):
        if res[va] is None or (only and va not in only):
            continue
        y, s = F[va]
        k, t = res[va]
        wrong, rows = side(o, y, s, R, va, limit=limit)
        print(f'-- {va:06x} {listing.name_of(va)[:60]}: {wrong} wrong rows; {k}: {t[:400]}')
        if not quiet:
            print('\n'.join(rows))
    none = [] if hasattr(o, 'stubs') else [y['name'] for y, s in o.functions() if R.address(y['name']) not in xbe.ROWS and not y['name'].startswith(('$', '__eh', '__un', '__catch')) and s['name'] == '.text']
    if none:
        print('without an address (emitted, not checked): ' + ', '.join(none[:12]))
    return res, R


def sources():
    out = []
    for d, _, fs in os.walk(os.path.join(ROOT, 'src')):
        if os.path.basename(d) == 'orig':  # public sources taken as they are; another file links them
            continue
        out += [os.path.join(d, f) for f in fs if f.endswith(('.cpp', '.c', '.asm')) and not f.startswith('w_')]
    return sorted(out)


def source_key(path, seen=None):
    """hash of a source with everything of ours that it includes or links"""
    import hashlib
    top = seen is None
    seen = {} if top else seen
    path = os.path.abspath(path)
    if path in seen or not os.path.exists(path):
        return ''
    t = open(path, encoding='utf-8', errors='replace').read()
    seen[path] = hashlib.sha1(t.encode()).hexdigest()
    for m in re.findall(r'^\s*#\s*include\s+["<]([^">]+)[">]|^\s*//\s*@with\s+(\S+)|^\s*include\s+(\S+)', t, re.M):
        n = next(x for x in m if x).replace('\\', '/')
        for d in (os.path.dirname(path), os.path.join(ROOT, 'include')):
            source_key(os.path.join(d, n), seen)
    if top:
        fn = [os.path.getmtime(os.path.join(ROOT, 'config', x)) for x in ('functions.csv', 'functions_upstream.csv')]
        tools = [os.path.getmtime(os.path.join(ROOT, 'tools', x)) for x in ('referee.py', 'ltcg.py', 'coff.py', 'cc.py')]
        # a target is checked by its name, so a name or address changed in any file counts too
        return hashlib.sha1(repr((sorted(seen.items()), fn, tools, sorted(MARKED.items()))).encode()).hexdigest()
    return ''


def one(path):
    """the result of a source, kept in build/cache until it, its headers or the referee change"""
    import pickle
    key = source_key(path)
    f = os.path.join(ROOT, 'build', 'cache', key[:2], key)
    if os.path.exists(f):
        try:
            return (path, *pickle.load(open(f, 'rb')))
        except Exception:
            pass
    r = _one(path)
    if r[1] is not None:
        os.makedirs(os.path.dirname(f), exist_ok=True)
        t = f'{f}.{os.getpid()}'
        pickle.dump(r[1:], open(t, 'wb'))
        os.replace(t, f)
    return r


def _one(path):
    try:
        text, o, msg = build(path)
        if BAD.search(text):
            return path, None, set(), 'emitted bytes are not source'
        if o is None:
            return path, None, set(), msg
        R, F = find(o, text)
        res = {}
        for va in sorted(F):
            y, s = F[va]
            r = R.function(y, s, va)
            if emitted_copy(y, r):
                continue
            res[va] = 0 if r is None else side(o, y, s, R, va)[0] or 1
        return path, res, R.credit, msg
    except Exception as e:
        return path, None, set(), repr(e)


def status():
    d = {}
    if os.path.exists(STATUS):
        for r in csv.reader(open(STATUS)):
            d[int(r[0], 16)] = (r[1], int(r[2]), r[3])
    return d


ASM = re.compile(r'@asm\s+0x([0-9a-fA-F]+)')
BAD = re.compile(r'\b_emit\b|__asm\s*\{?\s*db\b')


def intel_set():
    """functions of another compiler, given as assembly"""
    out = set()
    for p in sources():
        out |= {int(x, 16) for x in re.findall(r'@asm\s+0x([0-9a-fA-F]+)\s+intel', open(p, encoding='utf-8', errors='replace').read())}
    return out


def asm_set():
    out = set()
    for p in sources():
        out |= {int(x, 16) for x in ASM.findall(open(p, encoding='utf-8', errors='replace').read())}
    return out


def plan(lib, size=5000):
    st = status()
    R = [v for v in xbe.ORDER if xbe.ROWS[v]['status'] != 'matched' and lib in xbe.ROWS[v]['owner']]
    cut, n = [], 0
    for v in R:
        if not cut or n >= size or v - (cut[-1][-1] + xbe.ROWS[cut[-1][-1]]['n']) > 0x400:
            cut.append([])
            n = 0
        cut[-1].append(v)
        n += xbe.ROWS[v]['n']
    for c in cut:
        e = c[-1] + xbe.ROWS[c[-1]]['n']
        print(f'{c[0]:06x} {e:06x}  {len(c):3} functions {sum(xbe.ROWS[v]["n"] for v in c):6} bytes  matched {sum(1 for v in c if st.get(v, ("",))[0] == "matched")}')


_tok = {}


def tokens(va):
    if va not in _tok:
        L, _ = listing.ins(va)
        _tok[va] = [i.mnemonic + ' ' + re.sub(r'0x[0-9a-f]{5,}', 'A', i.op_str) for i in L if i is not None]
    return _tok[va]


def like(va, k=5):
    st = status()
    a = tokens(va)
    grams = lambda t: collections.Counter(tuple(t[j:j + 3]) for j in range(len(t) - 2))
    A = grams(a)
    out = []
    for v, x in st.items():
        if x[0] == 'matched' and v != va and v in xbe.ROWS and xbe.ROWS[v]['owner'] != 'eh':
            B = grams(tokens(v))
            c = sum((A & B).values())
            if c:
                out.append((2 * c / (sum(A.values()) + sum(B.values())), v, x[2]))
    out.sort(reverse=True)
    for q, v, f in out[:k]:
        print(f'{q:.2f} {listing.name_of(v)} {v:06x} {f}')
    if out:
        q, v, f = out[0]
        t = open(os.path.join(ROOT, f), encoding='utf-8', errors='replace').read().split('\n')
        n = listing.name_of(v)
        b = n.split('@')[0].lstrip('?_')
        for j, l in enumerate(t):
            if re.search(r'\b' + re.escape(b) + r'\s*\(', l) and not l.rstrip().endswith(';') and not l.startswith(('\t', ' ')):
                e = j
                while e < len(t) and not t[e].startswith('}') and '}' not in t[e][-2:]:
                    e += 1
                print('\n'.join(t[max(0, j - 1):min(e + 1, j + 70)]))
                break


def grep(rx):
    st = status()
    n = 0
    for v, x in sorted(st.items()):
        if x[0] == 'matched' and v in xbe.ROWS:
            j = '; '.join(l.strip() for l in listing.show(v).splitlines()[1:] if not l.startswith('L'))
            m = re.search(rx, j)
            if m:
                print(f'{v:06x} {x[2]}: {j[max(0, m.start() - 60):m.end() + 60]}')
                n += 1
                if n >= 12:
                    break


def lib(d):
    fs = [p for p in sources() if os.path.abspath(p).startswith(os.path.abspath(d))]
    tot, got = [0, 0, 0], set()
    for p in fs:
        _, res, cr, msg = one(p)
        if res is None:
            print(f'{os.path.basename(p)}: does not compile: {msg[:150]}')
            continue
        ok = [v for v, w in res.items() if w == 0]
        near = sorted(((w, v) for v, w in res.items() if w), key=lambda x: x[1])
        got |= set(res) | {v for v in xbe.ORDER for lo, hi in cr if lo <= v < hi}
        miss = []
        tot = [tot[0] + len(ok), tot[1] + len(near), tot[2] + len(miss)]
        print(f'{os.path.basename(p)}: {len(ok)} matched' + (', near ' + ' '.join(f'{v:x}:{w}' for w, v in near) if near else '') + '')
    st = status()
    own = collections.Counter(xbe.ROWS[v]['owner'] for v in got if xbe.ROWS[v]['status'] != 'matched').most_common(1)[0][0]
    R = [v for v in xbe.ORDER if xbe.ROWS[v]['owner'] == own]
    # gaps inside what this folder covers: open functions with written ones on both sides within 40 functions
    idx = {v: k for k, v in enumerate(R)}
    have = sorted(idx[v] for v in got if v in idx)
    miss = [v for v in R if v not in got and st.get(v, ('',))[0] != 'matched' and any(idx[v] - 40 <= k < idx[v] for k in have) and any(idx[v] < k <= idx[v] + 40 for k in have)]
    print(f'matched {tot[0]}, near {tot[1]}' + (f', not written between them ({len(miss)}): ' + ' '.join(f'{v:x}' for v in miss[:60]) if miss else ''))


def everything():
    from concurrent.futures import ThreadPoolExecutor
    old = status()
    best = {}
    credit = {}
    with ThreadPoolExecutor(4) as ex:
        for path, res, cr, msg in ex.map(one, sources()):
            rp = os.path.relpath(path, ROOT)
            if res is None:
                print(f'{rp}: does not compile: {msg[:200]}')
                continue
            for va, w in res.items():
                if va not in best or w < best[va][1]:
                    best[va] = ('matched' if w == 0 else 'near', w, rp)
            for lo, hi in cr:
                for v in xbe.ORDER:
                    if lo <= v and v + xbe.ROWS[v]['n'] <= hi:
                        credit[v] = ('matched', 0, rp)
    for v, x in credit.items():
        if best.get(v, ('', 1))[1]:
            best[v] = x
    gl = os.path.join(ROOT, 'config', 'gamelink_matched.csv')  # verified in the whole-game link (tools/gamelink.py)
    if os.path.exists(gl):
        for l in open(gl):
            m = re.match(r'(?:0x)?([0-9a-f]{5,8}),', l)
            if m and int(m[1], 16) in xbe.ROWS and best.get(int(m[1], 16), ('', 1))[1]:
                best[int(m[1], 16)] = ('matched', 0, 'gamelink')
    lost = [v for v, x in old.items() if x[0] == 'matched' and best.get(v, ('',))[0] != 'matched' and x[2].startswith('src/')]
    for v, x in old.items():
        if not x[2].startswith('src/') and best.get(v, ('', 1))[1]:
            best[v] = x
    with open(STATUS + '.tmp', 'w') as f:
        for v in sorted(best):
            f.write(f'{v:08x},{best[v][0]},{best[v][1]},{best[v][2]}\n')
    os.replace(STATUS + '.tmp', STATUS)
    new = [v for v, x in best.items() if x[0] == 'matched' and old.get(v, ('',))[0] != 'matched']
    print(f'new matches {len(new)}, lost {len(lost)}' + (': ' + ' '.join(f'{v:x}' for v in lost[:20]) if lost else ''))
    stat()


def stat():
    st = status()
    A = asm_set()
    T = collections.defaultdict(lambda: [0, 0, 0, 0, 0, 0])
    for v, r in xbe.ROWS.items():
        if r['status'] == 'matched':
            continue
        t = T[r['owner']]
        t[0] += 1
        t[1] += r['n']
        s = st.get(v)
        if s and s[0] == 'matched':
            t[2] += 1
            t[3] += r['n']
            t[5] += v in A
        elif s:
            t[4] += 1
    tot = [sum(t[k] for t in T.values()) for k in range(6)]
    IN = intel_set()
    print(f'{"library":15}{"functions":>10}{"matched":>9}{"near":>6}{"bytes":>9}{"matched":>9}{"asm":>13}')
    for k, t in sorted(T.items(), key=lambda x: -x[1][1]) + [('all', tot)]:
        print(f'{k:15}{t[0]:10}{t[2]:9}{t[4]:6}{t[1]:9}{t[3]:9}  {100 * t[3] / t[1]:5.1f}%{t[5]:4}')
    print(f'asm: hand-written in retail {tot[5] - len(IN & A)}, output of another compiler {len(IN & A)}')


if __name__ == '__main__':
    a = sys.argv[1:]
    if not a:
        sys.exit(__doc__)
    if a[0] == 'dis':
        for x in a[1:]:
            print(listing.show(int(x, 16)))
    elif a[0] in ('check', 'q'):
        report(a[1], {int(x, 16) for x in a[2:]}, quiet=a[0] == 'q')
    elif a[0] == 'asm':
        text, o, msg = build(a[1])
        if o is None:
            sys.exit(msg)
        R, F = find(o, text)
        y, s = F[int(a[2], 16)]
        for k, m, p, l in norm_ours(o, y, s, R)[0]:
            print(f'{k:4x}  {clean(m, p)}' + (f'{l:x}' if l is not None else ''))
    elif a[0] == 'range':
        for v in xbe.ORDER:
            if int(a[1], 16) <= v < int(a[2], 16):
                print(listing.show(v))
    elif a[0] == 'plan':
        plan(a[1], int(a[2]) if len(a) > 2 else 5000)
    elif a[0] == 'like':
        like(int(a[1], 16), int(a[2]) if len(a) > 2 else 5)
    elif a[0] == 'search':
        os.execv(sys.executable, [sys.executable, os.path.join(ROOT, 'tools', 'search.py'), *a[1:]])
    elif a[0] == 'asmdraft':
        os.execv(sys.executable, [sys.executable, os.path.join(ROOT, 'tools', 'mkasm.py'), *a[1:]])
    elif a[0] == 'var':
        os.execv(sys.executable, [sys.executable, os.path.join(ROOT, 'tools', 'variants.py'), *a[1:]])
    elif a[0] == 'trace':
        os.execv(sys.executable, [sys.executable, os.path.join(ROOT, 'tools', 'trace.py'), *a[1:]])
    elif a[0] == 'whatif':
        os.execv(sys.executable, [sys.executable, os.path.join(ROOT, 'tools', 'whatif.py'), *a[1:]])
    elif a[0] == 'grep':
        grep(a[1])
    elif a[0] == 'lib':
        lib(a[1])
    elif a[0] == 'all':
        everything()
    elif a[0] == 'stat':
        stat()
