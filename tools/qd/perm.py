#!/usr/bin/env python3
"""perm.py VA SRCFILE [--extra LIST] [--units LIST] [--evals N] [--minutes M] [--workers K] [--seed S] [--out DIR]

Lane JP: decomp-permuter-style random search on ONE game function, scored in the reduced image (JP tree, gvh2m).
SRCFILE = whole .cpp holding `// @retail 0xVA` (the start state). Mutations touch only that function's body:
  swap      operand swap of a commutative binary op between two simple operands (+ * & | ^ == !=)
  cmpflip   a < b  ->  b > a  (and <=, >=, >)
  stmt      swap two adjacent independent simple statements / declarations (same indent)
  ifswap    if (C) {A} else {B}  ->  if (!(C)) {B} else {A}   (both arms braced, not else-if)
  loop      for (I; C; S) {B}  ->  I; while (C) {B S;}   (no continue in B)
  compound  x op= y;  <->  x = x op (y);
  incr      ++x; <-> x++; <-> x += 1;
  temprm    remove a one-use local: T n = E; ... n ...  ->  ... (E) ...
  tempadd   name a cast-typed subexpression: (T)E inside a statement -> T jp_tN = (T)E; before it
  cast      (long)/(short)/(int)/(dword) cast spelling swap on a casted operand (width change)
Search: simulated annealing over batches of K candidates (one per worker scratch, run in parallel through memgate),
energy = lock + dist/100; accept better always, worse with exp(-delta/T). Every evaluated text is cached by hash.
Output: OUT/log.tsv (eval, op, lock, dist, sem, accepted), OUT/best.cpp, OUT/match_N.cpp for every MATCH."""
import argparse, hashlib, math, os, random, re, subprocess, sys, time, concurrent.futures as cf

L = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))+'/h2m_out/lab/s11/lanes'
S = '/tmp/claude-1000/s/752863258055/scratchpad'
ATOM = r'(?:[A-Za-z_]\w*(?:(?:->|\.)[A-Za-z_]\w*|\[[^\[\]\n]{1,40}\])*|0x[0-9a-fA-F]+|\d+(?:\.\d*)?f?)'
CTRL = re.compile(r'^\s*(return|break|continue|case|default|if|for|while|do|else|switch|goto|\{|\}|#|//)')
KEYW = {'if', 'for', 'while', 'return', 'sizeof', 'switch', 'else', 'do', 'case', 'break', 'continue', 'goto'}


def find_fn(lines, va):
    i = next(n for n, l in enumerate(lines) if re.match(r'\s*//\s*@retail\s+0x0*%s\b' % va, l, re.I))
    j = i + 1
    while lines[j].strip() != '{':
        j += 1
    k = j + 1
    while lines[k] != '}':
        k += 1
    return j + 1, k          # body lines [j+1, k)


def idents(s):
    return set(w for w in re.findall(r'[A-Za-z_]\w*', s) if w not in KEYW)


def writes(s):
    t = s.strip()
    w = set()
    m = re.search(r'(?:<<|>>|[-+*/&|^])?=(?!=)', t)
    if m and (m.start() == 0 or t[m.start() - 1] not in '=!<>'):
        lhs = t[:m.start()].strip()
        r0 = re.match(r'^\(*\**\s*([A-Za-z_]\w*)\s*(?:->|\.|\[)', lhs)
        ids = re.findall(r'[A-Za-z_]\w*', lhs)
        if r0:
            w.add(r0.group(1))
        elif ids:
            w.add(ids[-1])
    for m in re.finditer(r'(?:\+\+|--)\s*([A-Za-z_]\w*)|([A-Za-z_]\w*)\s*(?:\+\+|--)', t):
        w.add(m.group(1) or m.group(2))
    return w


def has_call(s):
    return any(m.group(1) not in KEYW for m in re.finditer(r'([A-Za-z_]\w*)\s*\(', s))


def simple_stmt(l):
    t = l.strip()
    return t.endswith(';') and not CTRL.match(l) and t.count('(') == t.count(')') and '{' not in t and '}' not in t


def mem_store(s):
    t = s.strip()
    return bool(re.match(r'^\*|^[A-Za-z_]\w*\s*(->|\[|\.)', t)) and bool(re.search(r'(?<![=!<>])=(?!=)', t))


# ---------------- mutators: each takes body (list of lines) and rng, returns (new body, desc) or None
def m_swap(b, r):
    cands = []
    pat = re.compile(r'(%s)(\s*)(\+|\*|&|\||\^|==|!=)(\s*)(%s)' % (ATOM, ATOM))
    for n, l in enumerate(b):
        if l.strip().startswith('//'):
            continue
        for m in pat.finditer(l):
            a0, a1 = m.start(1), m.end(5)
            pre = l[:a0].rstrip()
            post = l[a1:].lstrip()
            op = m.group(3)
            if op in ('*', '&') and (m.group(2) == '') != (m.group(4) == ''):
                continue   # `T *x` / `T &x` declaration or unary operator spacing, not a binary op
            if pre[-1:] and pre[-1] in '*/%.!~-' or pre.endswith('->') or pre[-1:] == '&' and op not in ('==', '!='):
                continue
            if op in ('+', '|', '^', '&') and (pre.endswith('*') or pre.endswith('/')):
                continue
            if post[:1] in ('(', '[', '*', '/', '%', '.') or post.startswith('->'):
                continue
            if op in ('+', '&', '|', '^') and post[:1] in ('*', '/'):
                continue
            if op == '*' and re.search(r'[A-Za-z_]\w*\s*$', pre) and re.search(r'\b(long|short|real|byte|word|dword|char|int|float|bool|void|const)\s*$', pre):
                continue
            if op == '&' and (pre == '' or pre[-1] in '(,=' or re.search(r'\breturn$', pre)):
                # '&' after '(' could be binary only if left atom is an operand: here left atom exists so binary
                pass
            if op in ('&', '*') and re.search(r'[(,=]\s*$', l[:a0]) and False:
                continue
            cands.append((n, m))
    if not cands:
        return None
    n, m = r.choice(cands)
    l = b[n]
    nl = l[:m.start(1)] + m.group(5) + m.group(2) + m.group(3) + m.group(4) + m.group(1) + l[m.end(5):]
    return b[:n] + [nl] + b[n + 1:], 'swap L%d %s' % (n, m.group(3))


def m_cmpflip(b, r):
    pat = re.compile(r'(%s)(\s*)(<=|>=|<(?![<=])|>(?![>=]))(\s*)(%s)' % (ATOM, ATOM))
    fl = {'<': '>', '>': '<', '<=': '>=', '>=': '<='}
    cands = []
    for n, l in enumerate(b):
        if l.strip().startswith('//') or '#' in l:
            continue
        for m in pat.finditer(l):
            pre = l[:m.start(1)].rstrip(); post = l[m.end(5):].lstrip()
            if pre[-1:] in ('*', '/', '-', '+', '!', '~', '.', '&') or pre.endswith('->') or post[:1] in ('(', '[', '*', '/', '+', '-', '.') or post.startswith('->'):
                continue
            if m.group(3) in '<>' and ('<' in pre[-12:] and 'template' in pre):
                continue
            cands.append((n, m))
    if not cands:
        return None
    n, m = r.choice(cands)
    l = b[n]
    nl = l[:m.start(1)] + m.group(5) + m.group(2) + fl[m.group(3)] + m.group(4) + m.group(1) + l[m.end(5):]
    return b[:n] + [nl] + b[n + 1:], 'cmpflip L%d' % n


def indent(l):
    return len(l) - len(l.lstrip())


def m_stmt(b, r):
    cands = []
    for n in range(len(b) - 1):
        x, y = b[n], b[n + 1]
        if not (simple_stmt(x) and simple_stmt(y)) or indent(x) != indent(y):
            continue
        wx, wy = writes(x), writes(y)
        ix, iy = idents(x), idents(y)
        if wx & iy or wy & ix:
            continue
        if (has_call(x) or mem_store(x)) and (has_call(y) or mem_store(y)):
            continue
        # declarations must stay before uses: y declares something x uses? covered by wy & ix
        cands.append(n)
    if not cands:
        return None
    n = r.choice(cands)
    return b[:n] + [b[n + 1], b[n]] + b[n + 2:], 'stmt L%d' % n


def block_end(b, n):
    """b[n] is '{' line (stripped); return index of matching '}' line."""
    d = 0
    for k in range(n, len(b)):
        t = b[k]
        t = re.sub(r'//.*', '', t)
        d += t.count('{') - t.count('}')
        if d == 0:
            return k
    return None


def m_ifswap(b, r):
    cands = []
    for n, l in enumerate(b):
        t = l.strip()
        if not re.match(r'^if\s*\(.*\)$', t) or n + 1 >= len(b) or b[n + 1].strip() != '{':
            continue
        if n > 0 and b[n - 1].strip() == 'else':
            continue
        e1 = block_end(b, n + 1)
        if e1 is None or e1 + 2 >= len(b) or b[e1 + 1].strip() != 'else' or b[e1 + 2].strip() != '{':
            continue
        e2 = block_end(b, e1 + 2)
        if e2 is None:
            continue
        cands.append((n, e1, e2))
    if not cands:
        return None
    n, e1, e2 = r.choice(cands)
    t = b[n].strip()
    cond = t[t.index('(') + 1:t.rindex(')')]
    m = re.match(r'^!\s*\((.*)\)$', cond)
    if m and m.group(1).count('(') == m.group(1).count(')'):
        nc = m.group(1)
    else:
        nc = '!(%s)' % cond
    ind = b[n][:indent(b[n])]
    A = b[n + 1:e1 + 1]
    B = b[e1 + 2:e2 + 1]
    return b[:n] + [ind + 'if (%s)' % nc] + B + [b[e1 + 1]] + A + b[e2 + 1:], 'ifswap L%d' % n


def m_loop(b, r):
    cands = []
    for n, l in enumerate(b):
        t = l.strip()
        m = re.match(r'^for\s*\((.*);(.*);(.*)\)$', t)
        if not m or n + 1 >= len(b) or b[n + 1].strip() != '{':
            continue
        e = block_end(b, n + 1)
        if e is None or any(re.search(r'\bcontinue\b', x) for x in b[n + 1:e]):
            continue
        cands.append((n, e, m))
    if not cands:
        return None
    n, e, m = r.choice(cands)
    ind = b[n][:indent(b[n])]
    init, cond, step = (x.strip() for x in m.groups())
    out = []
    if init:
        out.append(ind + init + ';')
    out.append(ind + 'while (%s)' % (cond or 'true'))
    out += b[n + 1:e]
    if step:
        out.append(ind + '\t' + step + ';')
    out.append(b[e])
    return b[:n] + out + b[e + 1:], 'loop L%d' % n


def m_compound(b, r):
    cands = []
    for n, l in enumerate(b):
        if not simple_stmt(l):
            continue
        t = l.strip()
        m = re.match(r'^(%s)\s*([-+*/&|^]|<<|>>)=\s*(.+);$' % ATOM, t)
        if m:
            cands.append((n, 'split', m))
            continue
        m = re.match(r'^(%s)\s*=\s*(%s)\s*([-+*/&|^]|<<|>>)\s*(.+);$' % (ATOM, ATOM), t)
        if m and m.group(1) == m.group(2) and not re.search(r'[-+*/&|^<>?]', m.group(4).replace('->', '')):
            cands.append((n, 'merge', m))
    if not cands:
        return None
    n, kind, m = r.choice(cands)
    ind = b[n][:indent(b[n])]
    if kind == 'split':
        y = m.group(3)
        ys = y if re.fullmatch(ATOM, y.strip()) else '(%s)' % y
        nl = ind + '%s = %s %s %s;' % (m.group(1), m.group(1), m.group(2), ys)
    else:
        nl = ind + '%s %s= %s;' % (m.group(1), m.group(3), m.group(4))
    return b[:n] + [nl] + b[n + 1:], 'compound L%d %s' % (n, kind)


def m_incr(b, r):
    cands = []
    for n, l in enumerate(b):
        t = l.strip()
        for pat in (r'^\+\+(%s);$', r'^(%s)\+\+;$', r'^(%s)\s*\+=\s*1;$', r'^--(%s);$', r'^(%s)--;$', r'^(%s)\s*-=\s*1;$'):
            m = re.match(pat % ATOM, t)
            if m:
                cands.append((n, m.group(1), '-' in pat))
    # also in for-steps
    if not cands:
        return None
    n, x, dec = r.choice(cands)
    ind = b[n][:indent(b[n])]
    forms = ['--%s;', '%s--;', '%s -= 1;'] if dec else ['++%s;', '%s++;', '%s += 1;']
    cur = b[n].strip()
    choices = [f % x for f in forms if f % x != cur]
    return b[:n] + [ind + r.choice(choices)] + b[n + 1:], 'incr L%d' % n


def m_temprm(b, r):
    cands = []
    for n, l in enumerate(b):
        t = l.strip()
        m = re.match(r'^(?:const\s+)?[A-Za-z_]\w*(?:\s+const)?\s*\**\s*(?:const\s+)?([A-Za-z_]\w*)\s*=\s*(.+);$', t)
        if not m or not simple_stmt(l) or m.group(1) in KEYW:
            continue
        name = m.group(1)
        rest = b[n + 1:]
        uses = [k for k, x in enumerate(rest) if re.search(r'\b%s\b' % name, re.sub(r'//.*', '', x))]
        if len(uses) != 1:
            continue
        k = uses[0]
        if len(re.findall(r'\b%s\b' % name, rest[k])) != 1:
            continue
        # don't move past a write of its inputs
        ins = idents(m.group(2))
        if any(writes(x) & ins for x in rest[:k + 1]) or any(has_call(x) for x in rest[:k]) and has_call(m.group(2)):
            continue
        cands.append((n, n + 1 + k, name, m.group(2)))
    if not cands:
        return None
    n, k, name, e = r.choice(cands)
    e2 = e if re.fullmatch(ATOM, e.strip()) else '(%s)' % e
    nb = list(b)
    nb[k] = re.sub(r'\b%s\b' % name, lambda _: e2, nb[k], count=1)
    del nb[n]
    return nb, 'temprm L%d %s' % (n, name)


TYPES = r'(?:long|short|real|float|byte|word|dword|char|bool|int|unsigned long|unsigned short|signed char|[A-Za-z_]\w*\s*\*+(?:\s*const)?)'


def operand_after(l, i):
    """balanced operand starting at l[i] (after spaces): (group) | ATOM[(args)]. Returns end index or None."""
    while i < len(l) and l[i] == ' ':
        i += 1
    def bal(j):
        d = 0
        for k in range(j, len(l)):
            d += (l[k] == '(') - (l[k] == ')')
            if d == 0:
                return k + 1
        return None
    if i < len(l) and l[i] == '(':
        return bal(i)
    m = re.compile(ATOM).match(l, i)
    if not m:
        return None
    e = m.end()
    if e < len(l) and l[e] == '(':
        e = bal(e)
    return e


def m_tempadd(b, r):
    cands = []
    pat = re.compile(r'\((%s)\)' % TYPES)
    for n, l in enumerate(b):
        if not simple_stmt(l):
            continue
        for m in pat.finditer(l):
            e = operand_after(l, m.end())
            if e is None or l[e:].lstrip()[:2] in ('->', '[') or l[e:].lstrip()[:1] in ('.', '['):
                continue
            if re.fullmatch(r'[\w\s\*]+=', l[:m.start()].strip()) and l[e:].strip() == ';':
                continue   # already a named temp
            cands.append((n, m.start(), e, m.group(1)))
    if not cands:
        return None
    n, a0, e, ty = r.choice(cands)
    k = 0
    body = '\n'.join(b)
    while 'jp_t%d' % k in body:
        k += 1
    name = 'jp_t%d' % k
    ind = b[n][:indent(b[n])]
    decl = ind + '%s %s = %s;' % (ty, name, b[n][a0:e].strip())
    nl = b[n][:a0] + name + b[n][e:]
    return b[:n] + [decl, nl] + b[n + 1:], 'tempadd L%d' % n


def m_cast(b, r):
    ints = ['long', 'short', 'int', 'dword', 'word']
    cands = []
    for n, l in enumerate(b):
        if l.strip().startswith('//'):
            continue
        for m in re.finditer(r'\((long|short|int|dword|word)\)', l):
            cands.append((n, m))
    if not cands:
        return None
    n, m = r.choice(cands)
    nt = r.choice([t for t in ints if t != m.group(1)])
    l = b[n]
    return b[:n] + [l[:m.start(1)] + nt + l[m.end(1):]] + b[n + 1:], 'cast L%d %s->%s' % (n, m.group(1), nt)


DECL = re.compile(r'^(\s*)((?:unsigned\s+|signed\s+)?[A-Za-z_]\w*(?:\s*\*+\s*|\s+))([A-Za-z_]\w*)\s*(=\s*(.+))?;$')


def m_declmove(b, r):
    """move an uninitialised local declaration `T n;` to the function top (or split `T n = e;` into a top
    declaration plus the assignment) - symbol ids follow declaration order."""
    base = min((indent(l) for l in b if l.strip()), default=4)
    bi = next((l[:indent(l)] for l in b if l.strip() and indent(l) == base), '    ')
    cands = []
    for n, l in enumerate(b):
        m = DECL.match(l)
        if not m or n == 0 or m.group(2).strip() in KEYW or m.group(2).strip() in ('return', 'else', 'goto', 'delete', 'case'):
            continue
        ty = m.group(2).strip()
        if 'const' in ty or ty in ('return',):
            continue
        name = m.group(3)
        if sum(1 for x in b if re.search(r'\b(?:[A-Za-z_]\w*\s*\**\s+|\*)%s\s*[;=\[]' % name, x)) > 1:
            continue   # declared more than once (shadowing / sibling scopes)
        if m.group(4) is None and indent(l) == base and n < 3:
            continue
        cands.append((n, m))
    if not cands:
        return None
    n, m = r.choice(cands)
    decl = bi + '%s%s;' % (m.group(2), m.group(3))
    if m.group(4) is None:
        nb = b[:n] + b[n + 1:]
        return [decl] + nb, 'declmove L%d top' % n
    nb = b[:n] + [m.group(1) + '%s = %s;' % (m.group(3), m.group(5))] + b[n + 1:]
    return [decl] + nb, 'declsplit L%d' % n


MUT = [(m_swap, 4), (m_cmpflip, 1), (m_stmt, 4), (m_ifswap, 1), (m_loop, 0.5), (m_compound, 1), (m_incr, 0.5),
       (m_temprm, 1.5), (m_tempadd, 1), (m_cast, 0.5), (m_declmove, 1.5)]


def mutate(body, r, depth=1):
    for _ in range(depth):
        for _try in range(30):
            f = r.choices([m for m, _ in MUT], [w for _, w in MUT])[0]
            res = f(body, r)
            if res and res[0] != body:
                body, d = res
                yield_desc.append(d)
                break
    return body


yield_desc = []


def score(va, path, out, scr, extra, units, tmo):
    env = dict(os.environ, SCR=scr, H2M_EXTRA=extra or 'none', TMO=str(tmo))
    if units:
        env['H2M_IMG_UNITS'] = units
    else:
        env.pop('H2M_IMG_UNITS', None)
    subprocess.run(['bash', L + '/JP/sc2.sh', va, out, path], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    txt = open(out).read() if os.path.exists(out) else ''
    for l in txt.splitlines():
        if 'MATCH' in l and 'lock' not in l and os.path.basename(path) in l:
            return (0, 0, 0)
        m = re.search(r'lock\s+(\d+)\s+dist\s+(\d+)\s+sem\s+(\d+)', l)
        if m and os.path.basename(path) in l:
            return tuple(int(x) for x in m.groups())
    return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('va'); ap.add_argument('src')
    ap.add_argument('--extra', default='none'); ap.add_argument('--units', default='')
    ap.add_argument('--evals', type=int, default=300); ap.add_argument('--minutes', type=float, default=45)
    ap.add_argument('--workers', type=int, default=3); ap.add_argument('--seed', type=int, default=1)
    ap.add_argument('--temp', type=float, default=6.0); ap.add_argument('--tmo', type=int, default=300)
    ap.add_argument('--out', default=None); ap.add_argument('--scr', default='JP_p')
    a = ap.parse_args()
    va = a.va.lower().replace('0x', '').lstrip('0')
    out = a.out or '%s/JP_perm/%s' % (S, va)
    os.makedirs(out, exist_ok=True)
    r = random.Random(a.seed)
    lines = open(a.src).read().split('\n')
    s0, s1 = find_fn(lines, va)
    head, body0, tail = lines[:s0], lines[s0:s1], lines[s1:]
    mk = lambda body: '\n'.join(head + body + tail)
    seen = {}
    log = open(out + '/log.tsv', 'a')
    t0 = time.time()

    def ev(idx, text, w):
        h = hashlib.sha1(text.encode()).hexdigest()[:12]
        if h in seen:
            return seen[h]
        p = '%s/c%04d.cpp' % (out, idx)
        open(p, 'w').write(text)
        res = score(va, p, p[:-4] + '.out', '%s%d' % (a.scr, w), a.extra, a.units, a.tmo)
        seen[h] = res
        return res

    base = ev(0, mk(body0), 0)
    print('control', base, flush=True)
    log.write('0\tcontrol\t%s\n' % (base,)); log.flush()
    if base is None:
        print('control did not score; stop'); return
    E = lambda s: s[0] + s[1] / 100.0
    cur, curs = body0, base
    best, bests = body0, base
    n = 1; T = a.temp; nm = 0
    while n < a.evals and (time.time() - t0) / 60 < a.minutes:
        batch = []
        for w in range(a.workers):
            yield_desc.clear()
            d = 1 + (r.random() < 0.35) + (r.random() < 0.15)
            nb = mutate(cur, r, d)
            batch.append((nb, ' + '.join(yield_desc) or 'none'))
        with cf.ThreadPoolExecutor(a.workers) as ex:
            futs = [ex.submit(ev, n + i, mk(nb), i) for i, (nb, _) in enumerate(batch)]
            res = [f.result() for f in futs]
        cands = []
        for i, ((nb, d), s) in enumerate(zip(batch, res)):
            log.write('%d\t%s\t%s\n' % (n + i, d, s));
            if s is not None:
                cands.append((E(s), i, nb, s, d))
                if s[0] == 0:
                    nm += 1
                    open('%s/match_%d.cpp' % (out, n + i), 'w').write(mk(nb))
                    print('MATCH at eval', n + i, d, flush=True)
        log.flush()
        n += len(batch)
        if cands:
            e, i, nb, s, d = min(cands, key=lambda x: x[0])
            if e < E(bests):
                best, bests = nb, s
                open(out + '/best.cpp', 'w').write(mk(best))
                print('best', n, s, d, flush=True)
            if e <= E(curs) or r.random() < math.exp(-(e - E(curs)) / max(T, 1e-3)):
                cur, curs = nb, s
        T *= 0.985
        if nm and bests[0] == 0:
            break
    print('done evals', n, 'best', bests, 'matches', nm, 'minutes %.1f' % ((time.time() - t0) / 60), flush=True)
    log.write('#done evals %d best %s matches %d\n' % (n, bests, nm))


if __name__ == '__main__':
    main()
