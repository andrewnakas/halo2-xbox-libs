"""qdmut.py - lane JR mutators: L/JP/perm.py's set + the lever kinds of accepted matches (a)..(k) of brief_JR.
Each mutator: f(body_lines, rng, ctx) -> (new_body, desc) or None. ctx: dict(unit=indent unit, rtypes=lookup, alts=[...])."""
import difflib, os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import perm                     # noqa: E402  (JP mutators: swap cmpflip stmt ifswap loop compound incr temprm tempadd cast declmove)
from perm import ATOM, KEYW, indent, simple_stmt, writes, idents, has_call, operand_after  # noqa: E402

FLAGNAMES = ['prepared', 'ready', 'valid', 'found', 'done', 'active', 'allowed', 'success']
REALVARS = ['value', 'amount', 'scale', 'factor', 'length', 'speed', 'fraction', 'weight']
NAMES = ['admitted', 'enabled', 'wanted', 'usable', 'blocked', 'matched', 'inside', 'visible']


def sc(l):
    return re.sub(r'//.*', '', l)


def block_end(b, n):
    d = 0
    for k in range(n, len(b)):
        t = sc(b[k])
        d += t.count('{') - t.count('}')
        if d == 0:
            return k
    return None


def fresh(b, pool, r):
    text = '\n'.join(b)
    c = [n for n in pool if not re.search(r'\b%s\b' % n, text)]
    if not c:
        k = 0
        while re.search(r'\bqd_v%d\b' % k, text):
            k += 1
        return 'qd_v%d' % k
    return r.choice(c)


def strip_not(cond):
    """`!X` -> X when X is one operand; None otherwise"""
    c = cond.strip()
    if not c.startswith('!') or c.startswith('!='):
        return None
    e = operand_after(c, 1)
    if e is None or c[e:].strip():
        return None
    x = c[1:].strip()
    if x.startswith('(') and x.endswith(')') and operand_after(x, 0) == len(x):
        x = x[1:-1]
    return x


def top_level_has(cond, ops):
    d = 0
    for i, ch in enumerate(cond):
        d += (ch == '(') - (ch == ')')
        if d == 0 and any(cond.startswith(o, i) for o in ops):
            return True
    return False


def cond_of(line):
    m = re.match(r'^(\s*)if\s*\((.*)\)\s*$', sc(line).rstrip())
    if not m:
        return None
    c = m.group(2)
    if operand_after('(' + c + ')', 0) != len(c) + 2:
        return None
    return m.group(1), c


# (a) two-definition bool flag: `if (!A) continue; S..; if (CALL)` -> `bool f = false; if (A) { S..; f = CALL; } if (f)`
def m_flag(b, r, ctx):
    u = ctx['unit']
    cands = []
    for n, l in enumerate(b):
        m = re.match(r'^(\s*)if\s*\((.*)\)\s*(continue|break);\s*$', sc(l).rstrip())
        if not m:
            continue
        a = strip_not(m.group(2))
        if a is None:
            continue
        ind = m.group(1)
        for k in range(n + 1, min(len(b), n + 10)):
            if indent(b[k]) != len(ind) or not b[k].strip():
                break
            co = cond_of(b[k])
            if co and has_call(co[1]) and k + 1 < len(b) and b[k + 1].strip() == '{':
                cands.append((n, k, a, co[1], ind))
                break
            if not simple_stmt(b[k]):
                break
    if not cands:
        return None
    n, k, a, call, ind = r.choice(cands)
    f = fresh(b, FLAGNAMES, r)
    mid = [u + x for x in b[n + 1:k]]
    out = [ind + 'bool %s = false;' % f, ind + 'if (%s)' % a, ind + '{'] + mid + \
          [ind + u + '%s = %s;' % (f, call), ind + '}', ind + 'if (%s)' % f]
    return b[:n] + out + b[k + 1:], 'flag L%d' % n


# (b) name a compound / call condition as a one-use bool
def m_namecond(b, r, ctx):
    cands = []
    for n, l in enumerate(b):
        co = cond_of(l)
        if not co or (n > 0 and b[n - 1].strip() == 'else') or re.match(r'^\s*else\s+if', l):
            continue
        ind, c = co
        if top_level_has(c, ('||', '&&')) or (has_call(c) and not top_level_has(c, ('?',))):
            if re.fullmatch(r'\s*!?\s*[A-Za-z_]\w*\s*', c):
                continue
            cands.append((n, ind, c))
    if not cands:
        return None
    n, ind, c = r.choice(cands)
    f = fresh(b, NAMES, r)
    return b[:n] + [ind + 'bool %s = %s;' % (f, c.strip()), ind + 'if (%s)' % f] + b[n + 1:], 'namecond L%d' % n


# (c) name a float call result / float expression
def calls_in(l):
    for m in re.finditer(r'\b([A-Za-z_]\w*)\s*\(', l):
        if m.group(1) in KEYW:
            continue
        e = operand_after(l, m.start(1))
        if e:
            yield m.group(1), m.start(1), e


def m_namefloat(b, r, ctx):
    rt = ctx['rtypes']
    reals = ctx['reals']
    cands = []
    for n, l in enumerate(b):
        if not simple_stmt(l) and not cond_of(l):
            continue
        if cond_of(l) and top_level_has(cond_of(l)[1], ('||', '&&', '?')):
            continue
        t = sc(l)
        for nm, a0, e in calls_in(t):
            ty = rt(nm)
            if ty in ('real', 'float'):
                pre = t[:a0].rstrip()
                if re.search(r'^\s*(?:const\s+)?(?:real|float)\s+\w+\s*=$', pre):
                    continue          # already named
                cands.append((n, a0, e, 'real'))
        # parenthesised arithmetic with a real variable
        for m in re.finditer(r'\(', t):
            e = operand_after(t, m.start())
            if not e:
                continue
            inner = t[m.start() + 1:e - 1]
            if re.search(r'[\w\])]\s*$', t[:m.start()]) or top_level_has(inner, (',',)):
                continue          # call / cast-target parentheses, argument lists
            if not re.search(r'[-+*/]', inner) or not any(re.search(r'\b%s\b' % v, inner) for v in reals):
                continue
            if re.match(r'^\s*\w+\s*\*?\s*$', inner) or re.search(r'\b(if|while|for)\s*$', t[:m.start()]):
                continue
            if re.match(r'\s*(?:const\s+|unsigned\s+)*\w+(?:\s+const)?\s*\**\s*(?:const\s*)?$', inner) and \
                    (re.search(r'\*\s*(?:const\s*)?$', inner) or re.match(r'\s*(?:const\s+)?(?:real|float|long|short|int|byte|word|dword|char)\b', inner)):
                continue          # a cast's type
            cands.append((n, m.start(), e, 'real'))
    if not cands:
        return None
    n, a0, e, ty = r.choice(cands)
    l = b[n]
    f = fresh(b, REALVARS, r)
    ind = l[:indent(l)]
    expr = l[a0:e].strip()
    if expr.startswith('(') and operand_after(expr, 0) == len(expr):
        expr = expr[1:-1].strip()
    return b[:n] + [ind + '%s %s = %s;' % (ty, f, expr), l[:a0] + f + l[e:]] + b[n + 1:], 'namefloat L%d' % n


# (d) drop a local read at 2+ uses and re-read at each use
PURE = re.compile(r'^[^;]*$')


def m_reread(b, r, ctx):
    cands = []
    for n, l in enumerate(b):
        m = re.match(r'^\s*(?:const\s+)?([A-Za-z_][\w\s]*?\**)\s*(?:const\s+)?\b([A-Za-z_]\w*)\s*=\s*(.+);\s*$', sc(l))
        if not m or m.group(1).strip() in KEYW or m.group(1).strip() in ('return', 'else', 'delete'):
            continue
        name, e = m.group(2), m.group(3)
        if has_call(e) or re.search(r'\+\+|--|(?<![=!<>])=(?!=)', e):
            continue
        ind = len(l) - len(l.lstrip())
        end = next((k for k in range(n + 1, len(b)) if b[k].strip() and len(b[k]) - len(b[k].lstrip()) < ind), len(b))
        rest = b[n + 1:end]                  # the declaration's scope only
        uses = [k for k, x in enumerate(rest) if re.search(r'(?<!\.)(?<!->)\b%s\b' % name, sc(x))]
        if len(uses) < 2:
            continue
        if any(name in writes(sc(rest[k])) or re.search(r'&\s*%s\b' % name, sc(rest[k])) for k in uses):
            continue
        ins = idents(e)
        if any(writes(sc(x)) & ins for x in rest[:uses[-1] + 1]):
            continue
        cands.append((n, name, e))
    if not cands:
        return None
    n, name, e = r.choice(cands)
    e2 = e.strip() if re.fullmatch(ATOM, e.strip()) else '(%s)' % e.strip()
    ind = len(b[n]) - len(b[n].lstrip())
    end = next((k for k in range(n + 1, len(b)) if b[k].strip() and len(b[k]) - len(b[k].lstrip()) < ind), len(b))
    nb = list(b[:n]) + [re.sub(r'(?<!\.)(?<!->)\b%s\b' % name, lambda _: e2, x) if not x.strip().startswith('//') else x
                        for x in b[n + 1:end]] + list(b[end:])
    return nb, 'reread L%d %s' % (n, name)


def m_reone(b, r, ctx):
    """one use of a named value reads it again: `biped->x` -> `BIPED_GET(index)->x`. Macros in capitals and accessors (..._get) may be called again."""
    cands = []
    for n, l in enumerate(b):
        m = re.match(r'^\s*(?:const\s+)?([A-Za-z_][\w\s]*?\**)\s*(?:const\s+)?\b([A-Za-z_]\w*)\s*=\s*(.+);\s*$', sc(l))
        if not m or m.group(1).strip() in KEYW or m.group(1).strip() in ('return', 'else', 'delete'):
            continue
        name, e = m.group(2), m.group(3)
        if [c for c in re.findall(r'\b(\w+)\s*\(', e) if not re.fullmatch(r'[A-Z][A-Z0-9_]+|\w+_get', c)] or re.search(r'\+\+|--|(?<![=!<>])=(?!=)', e):
            continue
        ind, ins = indent(l), idents(e)
        for k in range(n + 1, len(b)):
            t = sc(b[k])
            if t.strip() and indent(b[k]) < ind or name in writes(t) or re.search(r'&\s*%s\b(?!->|\.)' % name, t):
                break
            for u in re.finditer(r'(?<!\.)(?<!->)(?<!&)\b%s\b' % name, t):
                cands.append((k, u.start(), u.end(), e.strip(), n))
            if writes(t) & ins:
                break
    if not cands:
        return None
    k, a, z, e, n = r.choice(cands)
    e2 = e if re.fullmatch(ATOM, e) or operand_after(e, 0) == len(e) else '(%s)' % e
    return b[:k] + [b[k][:a] + e2 + b[k][z:]] + b[k + 1:], 'reone L%d' % k


def m_known(b, r, ctx):
    """the reverse of m_reone: what a named value was read from stands again further down: the name instead"""
    cands = []
    for n, l in enumerate(b):
        m = re.match(r'^\s*(?:const\s+)?([A-Za-z_][\w\s]*?\**)\s*(?:const\s+)?\b([A-Za-z_]\w*)\s*=\s*(.+);\s*$', sc(l))
        if not m or m.group(1).strip() in KEYW or m.group(1).strip() in ('return', 'else', 'delete') or len(m.group(3)) < 6 or re.search(r'\+\+|--', m.group(3)):
            continue
        name, e = m.group(2), m.group(3).strip()
        ind, ins = indent(l), idents(e)
        for k in range(n + 1, len(b)):
            t = sc(b[k])
            if t.strip() and indent(b[k]) < ind or name in writes(t):
                break
            for u in re.finditer(r'(?<![\w.>])' + re.escape(e) + r'(?!\w)', t):
                cands.append((k, u.start(), u.end(), name))
            if writes(t) & ins:
                break
    if not cands:
        return None
    k, a, z, name = r.choice(cands)
    return b[:k] + [b[k][:a] + name + b[k][z:]] + b[k + 1:], 'known L%d %s' % (k, name)


# (d') the reverse: a cast-typed read repeated 2+ times named once (`T x = *(T *)(E);`)
def m_readonce(b, r, ctx):
    text = [sc(x) for x in b]
    found = {}
    for n, l in enumerate(text):
        for m in re.finditer(r'\*\s*\((real|float|long|short|word|dword|byte|char|bool|unsigned \w+|[A-Za-z_]\w*)\s*\*\s*\)\s*', l):
            e = operand_after(l, m.end())
            if e is None:
                continue
            expr = l[m.start():e]
            found.setdefault(expr, []).append(n)
    cands = [(ex, ns) for ex, ns in found.items() if len(ns) >= 2]
    if not cands:
        return None
    ex, ns = r.choice(cands)
    ty = re.match(r'\*\s*\(([^)]*?)\s*\*\s*\)', ex).group(1)
    n0 = ns[0]
    # all uses must sit at the indent of the first use or deeper, inside its block
    ind = indent(b[n0])
    for k in range(n0, ns[-1] + 1):
        if b[k].strip() and indent(b[k]) < ind and b[k].strip() != '}':
            return None
        if b[k].strip() == '}' and indent(b[k]) < ind:
            return None
    ins = idents(ex)
    if any(writes(text[k]) & ins for k in range(n0, ns[-1] + 1)):
        return None
    if re.match(r'^\s*(else|case|default)\b', b[n0]):
        return None
    f = fresh(b, ['count', 'limit', 'range', 'minimum', 'maximum', 'offset', 'index', 'total'], r)
    nb = [x.replace(ex, f) if k >= n0 and not x.strip().startswith('//') else x for k, x in enumerate(b)]
    nb = nb[:n0] + [b[n0][:ind] + '%s %s = %s;' % (ty, f, ex.strip())] + nb[n0:]
    return nb, 'readonce L%d' % n0


# (e) per-target natural alternatives (helper substitutions etc.): ctx['alts'] = [(old, new)]
def m_alt(b, r, ctx):
    alts = ctx.get('alts') or []
    text = '\n'.join(b)
    cands = [(o, nw) for o, nw in alts if o in text] + [(nw, o) for o, nw in alts if len(nw.strip()) > 7 and nw in text]     # back again; an empty text stands everywhere
    if not cands:
        return None
    o, nw = r.choice(cands)
    idx = [m.start() for m in re.finditer(re.escape(o), text)]
    i = r.choice(idx)
    return (text[:i] + nw + text[i + len(o):]).split('\n'), 'alt %s' % o.strip()[:30].replace('\t', ' ')


# (f) declaration scope narrowing into the block that uses it, (f') widening one level
def m_narrow(b, r, ctx):
    u = ctx['unit']
    cands = []
    for n, l in enumerate(b):
        m = re.match(r'^(\s*)(?:const\s+)?[A-Za-z_][\w\s]*?\**\s*\b([A-Za-z_]\w*)\s*(?:=\s*(.+))?;\s*$', sc(l))
        if not m or sc(l).strip().split()[0] in KEYW | {'return', 'delete', 'else'}:
            continue
        name = m.group(2)
        if m.group(3) and has_call(m.group(3)):
            continue
        uses = [k for k in range(n + 1, len(b)) if re.search(r'\b%s\b' % name, sc(b[k]))]
        if not uses:
            continue
        # smallest '{' line after n (same indent as l, i.e. a child block of l's block) containing all uses
        for k in range(n + 1, uses[0]):
            if b[k].strip() == '{' and indent(b[k]) == indent(l):
                e = block_end(b, k)
                if e is not None and e > uses[-1] and all(k < x < e for x in uses):
                    ins = idents(m.group(3) or '')
                    if any(writes(sc(b[x])) & ins for x in range(n + 1, k)):
                        break
                    if any(re.search(r'\b%s\b' % re.escape(w), sc(b[x])) for x in range(n + 1, k) for w in [name]):
                        break
                    cands.append((n, k))
                break
            if b[k].strip() and indent(b[k]) < indent(l):
                break
    if not cands:
        return None
    n, k = r.choice(cands)
    moved = b[k + 1][:indent(b[k + 1])] + b[n].strip() if indent(b[k + 1]) > indent(b[k]) else b[k][:indent(b[k])] + u + b[n].strip()
    nb = b[:n] + b[n + 1:k + 1] + [moved] + b[k + 1:]
    return nb, 'narrow L%d' % n


# (g) live initialiser + compound update: `T x = C op E;` -> `T x = C;` (earlier, same block) ... `x op= E;`
def m_liveinit(b, r, ctx):
    cands = []
    for n, l in enumerate(b):
        m = re.match(r'^(\s*)((?:const\s+)?(?:real|float|long|short|int|dword|word))\s+([A-Za-z_]\w*)\s*=\s*'
                     r'(-?\d+(?:\.\d*)?f?|0x[0-9a-fA-F]+)\s*([-+*/])\s*(.+);\s*$', sc(l))
        if not m:
            continue
        cands.append((n, m))
    if not cands:
        return None
    n, m = r.choice(cands)
    ind = m.group(1)
    ups = [n]
    for k in range(n - 1, -1, -1):
        if not b[k].strip():
            continue
        if indent(b[k]) < len(ind):
            break
        if indent(b[k]) == len(ind):
            ups.append(k)
    pos = r.choice(ups)
    ty = m.group(2).replace('const', '').strip()
    decl = ind + '%s %s = %s;' % (ty, m.group(3), m.group(4))
    upd = ind + '%s %s= %s;' % (m.group(3), m.group(5), m.group(6).strip())
    nb = b[:n] + [upd] + b[n + 1:]
    nb = nb[:pos] + [decl] + nb[pos:]
    return nb, 'liveinit L%d @%d' % (n, pos)


# (h) early exit <-> nested if
def m_exit(b, r, ctx):
    u = ctx['unit']
    cands = []
    for n, l in enumerate(b):
        m = re.match(r'^(\s*)if\s*\((.*)\)\s*(return|continue);\s*$', sc(l).rstrip())
        if m and operand_after('(' + m.group(2) + ')', 0) == len(m.group(2)) + 2:
            ind = m.group(1)
            # rest of the enclosing block
            e = n + 1
            while e < len(b) and not (b[e].strip() == '}' and indent(b[e]) < len(ind)):
                e += 1
            if e - n > 1 and (m.group(3) == 'continue' or e == len(b)):
                cands.append(('nest', n, e, m))
        co = cond_of(l)
        if co and n + 1 < len(b) and b[n + 1].strip() == '{':
            e1 = block_end(b, n + 1)
            if e1 is None:
                continue
            nxt = e1 + 1
            if nxt < len(b) and b[nxt].strip() == 'else':
                continue
            if nxt == len(b):
                cands.append(('exit', n, e1, 'return'))
            elif b[nxt].strip() == '}' and indent(b[nxt]) < indent(l):
                # end of a loop body?
                op = next((k for k in range(nxt - 1, -1, -1) if b[k].strip() == '{' and indent(b[k]) == indent(b[nxt])), None)
                if op and op > 0 and re.match(r'^\s*(for|while)\b', b[op - 1]) and not any(
                        re.search(r'\bbreak\b|\bcontinue\b', x) for x in b[n + 1:e1]):
                    cands.append(('exit', n, e1, 'continue'))
    if not cands:
        return None
    c = r.choice(cands)
    if c[0] == 'nest':
        _, n, e, m = c
        ind = m.group(1)
        cond = m.group(2)
        nc = strip_not(cond)
        nc = nc if nc is not None else '!(%s)' % cond
        inner = [u + x if x.strip() else x for x in b[n + 1:e]]
        return b[:n] + [ind + 'if (%s)' % nc, ind + '{'] + inner + [ind + '}'] + b[e:], 'nest L%d' % n
    _, n, e1, kw = c
    ind, cond = cond_of(b[n])
    nc = strip_not(cond)
    nc = nc if nc is not None else '!(%s)' % cond
    inner = [x[len(u):] if x.startswith(u) else x.lstrip() for x in b[n + 2:e1]]
    if b[n - 1].strip() == 'else' if n > 0 else False:
        return None
    return b[:n] + [ind + 'if (%s) %s;' % (nc, kw)] + inner + b[e1 + 1:], 'exit L%d' % n


# (i) switch: swap two adjacent complete case groups (each ends in break; or return)
def m_case(b, r, ctx):
    cands = []
    groups = []
    for n, l in enumerate(b):
        if re.match(r'^\s*(case\b.*|default\s*):', l):
            groups.append(n)
    for g0, g1 in zip(groups, groups[1:]):
        if indent(b[g0]) != indent(b[g1]):
            continue
        # end of g1's group: next case/default at same indent or closing brace
        e = g1 + 1
        while e < len(b) and not (re.match(r'^\s*(case\b|default\b)', b[e]) and indent(b[e]) == indent(b[g1])) and \
                not (b[e].strip() == '}' and indent(b[e]) < indent(b[g1])):
            e += 1
        A, B = b[g0:g1], b[g1:e]
        lastA = [x for x in A if x.strip()][-1].strip()
        lastB = [x for x in B if x.strip()][-1].strip()
        if not re.match(r'^(break|return\b.*);$', lastA) or not re.match(r'^(break|return\b.*);$', lastB):
            continue
        cands.append((g0, g1, e))
    if not cands:
        return None
    g0, g1, e = r.choice(cands)
    return b[:g0] + b[g1:e] + b[g0:g1] + b[e:], 'case L%d' % g0


# (k) local width
WID = {'long': ['short', 'dword'], 'short': ['long', 'word'], 'word': ['short', 'dword', 'long'], 'dword': ['long'],
       'byte': ['char', 'long'], 'char': ['byte', 'long']}


def m_width(b, r, ctx):
    cands = []
    for n, l in enumerate(b):
        m = re.match(r'^(\s*)(long|short|word|dword|byte|char)(\s+)([A-Za-z_]\w*)\s*[=;]', l)
        if m:
            cands.append((n, m))
    if not cands:
        return None
    n, m = r.choice(cands)
    nt = r.choice(WID[m.group(2)])
    l = b[n]
    return b[:n] + [l[:m.start(2)] + nt + l[m.end(2):]] + b[n + 1:], 'width L%d %s->%s' % (n, m.group(2), nt)


# zero-compare spelling: !X <-> X == 0 (<-> X <= 0 / X != 0 <-> X > 0 for unsigned typed reads)
UNS = ('word', 'byte', 'dword', 'unsigned short', 'unsigned char', 'unsigned long', 'unsigned int', 'bool')
DEREF = re.compile(r'\*\s*\(\s*((?:unsigned\s+)?\w+(?:\s+const)?)\s*\*\s*\)\s*')


def operand_at(l, i):
    """(end, type) of an operand starting at l[i]: a typed deref *(T *)X or an ATOM (type None)"""
    m = DEREF.match(l, i)
    if m:
        e = operand_after(l, m.end())
        return (e, m.group(1).replace(' const', '')) if e else (None, None)
    m = re.compile(ATOM).match(l, i)
    if m and not (m.end() < len(l) and l[m.end()] in '(['):
        return m.end(), None
    return None, None


def boundary_ok(l, a, e):
    pre = l[:a].rstrip()
    post = l[e:].lstrip()
    return (pre.endswith('(') or pre.endswith('||') or pre.endswith('&&') or pre.endswith('return')) and \
        (post[:1] in (')', ';') or post.startswith('||') or post.startswith('&&'))


def m_zero(b, r, ctx):
    cands = []
    for n, l in enumerate(b):
        t = sc(l)
        if not re.search(r'\b(if|while|return)\b|\|\||&&', t):
            continue
        for m in re.finditer(r'!(?!=)\s*', t):
            e, ty = operand_at(t, m.end())
            if e is None or not boundary_ok(t, m.start(), e):
                continue
            x = t[m.end():e]
            forms = [x + ' == 0'] + ([x + ' <= 0'] if ty in UNS else [])
            cands += [(n, m.start(), e, f) for f in forms]
        for m in re.finditer(r'(?<![\w)\]])(?=[*A-Za-z_])', t):
            e, ty = operand_at(t, m.start())
            if e is None:
                continue
            mm = re.match(r'\s*(==|<=|!=|>)\s*0(?![\w.x])', t[e:])
            if not mm or not boundary_ok(t, m.start(), e + mm.end()):
                continue
            x = t[m.start():e]
            op = mm.group(1)
            if op in ('<=', '>') and ty not in UNS:
                continue                      # signed: x <= 0 / x > 0 are not zero tests
            if op in ('==', '<='):
                forms = ['!' + (x if not x.startswith('*') else '(%s)' % x) if False else '!' + x, x + ' == 0'] + \
                    ([x + ' <= 0'] if ty in UNS else [])
            else:
                forms = [x + ' != 0'] + ([x + ' > 0'] if ty in UNS else []) + [x]
            cur = t[m.start():e + mm.end()]
            cands += [(n, m.start(), e + mm.end(), f) for f in forms if f != cur]
    if not cands:
        return None
    n, a, e, f = r.choice(cands)
    l = b[n]
    return b[:n] + [l[:a] + f + l[e:]] + b[n + 1:], 'zero L%d' % n


# (e') expand a call of a small void inline helper into its statements (and the reverse via alts / helperfind)
MEMBERS = {'vector3f': 'ijk', 'point3f': 'xyz', 'vector2f': 'ij', 'point2f': 'xy'}
_HELPERS = {}


def helpers(root, text):
    key = (root, len(text))
    if key in _HELPERS:
        return _HELPERS[key]
    src = text
    inc = os.path.join(root, 'include')
    src += '\n'.join(open(os.path.join(inc, f), errors='replace').read() for f in sorted(os.listdir(inc)) if f.endswith('.h'))
    out = {}
    for m in re.finditer(r'^(?:static\s+)?(?:inline|__forceinline)\s+void\s+([A-Za-z_]\w*)\s*\(([^)]*)\)\s*\n\{\n((?:[ \t]+[^\n{}]*;\n){1,6})\}',
                         src, re.M):
        params = []
        ok = True
        for p in m.group(2).split(','):
            pm = re.match(r'^\s*(?:const\s+)?(\w+)\s*(?:const\s+)?(\*?)\s*(?:const\s+)?(\w+)\s*$', p)
            if not pm:
                ok = False; break
            params.append((pm.group(1), pm.group(2), pm.group(3)))
        stm = [x.strip() for x in m.group(3).strip('\n').split('\n')]
        if ok and all(re.match(r'^[\w>\-.\[\]]+\s*[-+*/]?=\s*[^;]+;$', x) for x in stm):
            out.setdefault(m.group(1), (params, stm))
    _HELPERS[key] = out
    return out


def local_type(b, sig, name):
    m = re.search(r'\b(\w+)\s+(?:const\s+)?\**\s*%s\s*[;=,)\[]' % re.escape(name), '\n'.join(sig + b))
    return m.group(1) if m else None


def m_inline(b, r, ctx):
    hs = ctx.get('helpers') or {}
    cands = []
    for n, l in enumerate(b):
        m = re.match(r'^(\s*)([A-Za-z_]\w*)\s*\((.*)\);\s*$', sc(l))
        if not m or m.group(2) not in hs:
            continue
        params, stm = hs[m.group(2)]
        args = []
        a = m.group(3)
        d, cur = 0, ''
        for ch in a:
            if ch == ',' and d == 0:
                args.append(cur.strip()); cur = ''; continue
            d += (ch == '(') - (ch == ')')
            cur += ch
        args.append(cur.strip())
        if len(args) != len(params):
            continue
        cands.append((n, m.group(1), params, stm, args))
    if not cands:
        return None
    n, ind, params, stm, args = r.choice(cands)
    out = []
    for x in stm:
        y = x
        held = []                       # substituted text is parked so a later parameter cannot rewrite it
        def park(t):
            held.append(t)
            return '\x00%d\x00' % (len(held) - 1)
        for (ty, star, pn), arg in zip(params, args):
            def rep(mm, ty=ty, star=star, arg=arg):
                member = mm.group(1)
                base = re.sub(r'^\(\s*\w+\s*(?:const\s*)?\*\s*\)\s*', '', arg)
                if base.startswith('&') and re.fullmatch(r'&\s*[\w.\[\]>-]+', base):
                    obj = base[1:].strip()
                    lt = local_type(b, ctx.get('sig', []), re.match(r'\w+', obj).group(0)) if re.match(r'\w+$', obj) else None
                    if ty in MEMBERS and lt in MEMBERS and len(MEMBERS[ty]) == len(MEMBERS[lt]) and member in MEMBERS[ty]:
                        member = MEMBERS[lt][MEMBERS[ty].index(member)]
                    return '%s.%s' % (obj, member)
                if re.fullmatch(r'[\w]+(?:->\w+|\.\w+)*', arg):
                    return '%s->%s' % (arg, member)
                return '(%s)->%s' % (arg, member)
            if star:
                y = re.sub(r'\b%s->(\w+)' % pn, lambda mm: park(rep(mm)), y)
            y = re.sub(r'(?<!\.)(?<!->)\b%s\b' % pn, lambda _: park(arg if re.fullmatch(r'[\w.]+', arg) else '(%s)' % arg), y)
        while '\x00' in y:
            y = re.sub(r'\x00(\d+)\x00', lambda mm: held[int(mm.group(1))], y)
        out.append(ind + y)
    return b[:n] + out + b[n + 1:], 'inline L%d' % n


def wrap(f):
    def g(b, r, ctx):
        return f(b, r)
    g.__name__ = f.__name__
    return g


def _adopt_patterns(name, params, stm):
    """regexes for a helper's statements with its parameters as named groups (pointer params: OBJ then . or ->, the
    member under any same-sized MEMBERS alias; value params: an atom or a parenthesised expression)"""
    OBJ = r'[A-Za-z_]\w*(?:\[[^\[\]]+\])?(?:(?:\.|->)[A-Za-z_]\w*(?:\[[^\[\]]+\])?)*?'
    VAL = r'(?:[\w.]+(?:->\w+)*(?:\[[^\[\]]+\])?|\([^()]*(?:\([^()]*\)[^()]*)*\)|-?\d[\w.]*)'
    seen, pats = set(), []
    allseen = set()
    for x in stm:
        allseen |= seen
        seen = set()                       # back-references only inside one statement; across statements the
        out, k = '', 0                     # bindings are compared by m_adopt
        toks = re.finditer(r'\b(%s)\b(?:->(\w+))?' % '|'.join(re.escape(p[2]) for p in params), x)
        for m in toks:
            out += re.sub(r'\\ ', r'\\s*', re.escape(x[k:m.start()])).replace(r'\ ', r'\s*')
            pn = m.group(1)
            ty, star = next((p[0], p[1]) for p in params if p[2] == pn)
            if star and m.group(2):
                mem = m.group(2)
                alias = {mem}
                if ty in MEMBERS and mem in MEMBERS[ty]:
                    ix = MEMBERS[ty].index(mem)
                    alias |= {v[ix] for v in MEMBERS.values() if len(v) == len(MEMBERS[ty])}
                if pn in seen:
                    out += r'(?P=o_%s)(?P=s_%s)(?:%s)\b' % (pn, pn, '|'.join(sorted(alias)))
                else:
                    out += r'(?P<o_%s>%s)(?P<s_%s>\.|->)(?:%s)\b' % (pn, OBJ, pn, '|'.join(sorted(alias)))
                    seen.add(pn)
            elif star:
                return None                       # a pointer param used bare: not handled
            else:
                if pn in seen:
                    out += r'(?P=v_%s)' % pn
                else:
                    out += r'(?P<v_%s>%s)' % (pn, VAL)
                    seen.add(pn)
            k = m.end()
        out += re.escape(x[k:]).replace(r'\ ', r'\s*')
        pats.append(out.replace(r'\ ', r'\s*'))
    if len(seen | allseen) != len(params):
        return None
    return pats


_ADOPT = {}


def m_adopt(b, r, ctx):
    """(content) the reverse of m_inline: consecutive statements that spell out a small inline helper become its call"""
    hs = ctx.get('helpers') or {}
    key = id(hs)
    if key not in _ADOPT:
        _ADOPT[key] = {}
        for nm, (params, stm) in hs.items():
            try:
                ps = _adopt_patterns(nm, params, stm)
                if ps:
                    _ADOPT[key][nm] = (params, [re.compile(r'^\s*' + p + r'\s*$') for p in ps])
            except re.error:
                pass
    cands = []
    for nm, (params, pats) in _ADOPT[key].items():
        k = len(pats)
        for n in range(len(b) - k + 1):
            if not pats[0].match(sc(b[n])):
                continue
            joined = None
            groups = {}
            ok = True
            for j in range(k):           # match statement by statement, carrying bindings forward through the text
                m = re.match(r'^\s*' + pats[j].pattern[4:-4] + r'\s*$', sc(b[n + j])) if False else pats[j].match(sc(b[n + j]))
                if not m:
                    ok = False; break
                for g, v in m.groupdict().items():
                    if v is None:
                        continue
                    if g in groups and groups[g] != v:
                        ok = False; break
                    groups[g] = v
                if not ok:
                    break
            if not ok:
                continue
            args = []
            for ty, star, pn in params:
                if star:
                    o, sep = groups.get('o_' + pn), groups.get('s_' + pn)
                    if o is None:
                        ok = False; break
                    args.append(('&' + o) if sep == '.' else o)
                else:
                    v = groups.get('v_' + pn)
                    if v is None:
                        ok = False; break
                    args.append(v)
            if ok:
                cands.append((n, k, nm, args))
    # a helper whose statements lie inside a longer helper's match is not offered (vector2d inside vector3d)
    cands = [c for c in cands if not any(o[1] > c[1] and o[0] <= c[0] and c[0] + c[1] <= o[0] + o[1] for o in cands)]
    if not cands:
        return None
    n, k, nm, args = r.choice(cands)
    args = [a[1:-1] if a.startswith('(') and a.endswith(')') and operand_after(a, 0) == len(a) else a for a in args]
    ind = b[n][:indent(b[n])]
    return b[:n] + [ind + '%s(%s);' % (nm, ', '.join(args))] + b[n + k:], 'adopt L%d %s' % (n, nm)


_RHELP = {}


def rhelpers(root, text):
    """inline helpers whose body is one `return EXPR;` (dot products, lengths, tests): name -> (params, EXPR)"""
    key = (root, len(text))
    if key in _RHELP:
        return _RHELP[key]
    inc = os.path.join(root, 'include')
    src = text + '\n'.join(open(os.path.join(inc, f), errors='replace').read() for f in sorted(os.listdir(inc)) if f.endswith('.h'))
    out = {}
    for m in re.finditer(r'^(?:static\s+|PRIVATE\s+)?(?:inline|__forceinline)\s+(?:const\s+)?\w+\s+\**([A-Za-z_]\w*)\s*\(([^)]*)\)\s*\n\{\n\s*return\s+([^;{}]+);\s*\n\}',
                         src, re.M):
        params, ok = [], True
        if m.group(2).strip() in ('', 'void'):                       # no arguments: g_510c54->rate becomes component_time_step()
            e = ' '.join(m.group(3).split())
            if re.fullmatch(r'\w+(?:(?:\.|->)\w+)+', e):
                out.setdefault(m.group(1), ([], e))
            continue
        for prm in m.group(2).split(','):
            pm = re.match(r'^\s*(?:const\s+)?(\w+)\s*(?:const\s+)?(\*?)\s*(?:const\s+)?(\w+)\s*$', prm)
            if not pm:
                ok = False; break
            params.append((pm.group(1), pm.group(2), pm.group(3)))
        e = ' '.join(m.group(3).split())
        if ok and params and len(e) > 8 and not re.search(r'\b(?:sqrt|sqrtf|_mm_\w+)\b', e):
            out.setdefault(m.group(1), (params, e))
    _RHELP[key] = out
    return out


_ADOPTX = {}
PRE = r'(?:(?<=^)|(?<=[(=,?:!<>])|(?<=return)|(?<=&&)|(?<=\|\|))\s*'
POST = r'(?=\s*(?:[);,?:<>=!]|&&|\|\||$))'


def m_adoptx(b, r, ctx):
    """(content) an expression that spells out a one-line inline helper (`return EXPR;`) becomes its call"""
    hs = ctx.get('rhelpers') or {}
    key = id(hs)
    if key not in _ADOPTX:
        _ADOPTX[key] = {}
        for nm, (params, e) in hs.items():
            try:
                if not params:
                    _ADOPTX[key][nm] = (params, re.compile(r'(?<![\w.>&])(' + re.escape(e) + r')\b(?!\s*(?:=[^=]|\+\+|--|[-+*/|&]=|\.|->|\[))'))
                    continue
                ps = _adopt_patterns(nm, params, [e])
                if ps:
                    _ADOPTX[key][nm] = (params, re.compile(PRE + '(' + ps[0] + ')' + POST))
            except re.error:
                pass
    cands = []
    for n, l in enumerate(b):
        t = sc(l)
        if not t.strip():
            continue
        for nm, (params, pat) in _ADOPTX[key].items():
            for m in pat.finditer(t):
                args, ok = [], True
                g = m.groupdict()
                for ty, star, pn in params:
                    if star:
                        o, sep = g.get('o_' + pn), g.get('s_' + pn)
                        if o is None:
                            ok = False; break
                        args.append(('&' + o) if sep == '.' else o)
                    else:
                        v = g.get('v_' + pn)
                        if v is None:
                            ok = False; break
                        args.append(v[1:-1] if v.startswith('(') and v.endswith(')') and operand_after(v, 0) == len(v) else v)
                if ok:
                    cands.append((n, m.start(1), m.end(1), nm, args))
    if not cands:
        return None
    n, a0, a1, nm, args = r.choice(cands)
    l = b[n]
    return b[:n] + [l[:a0] + '%s(%s)' % (nm, ', '.join(args)) + l[a1:]] + b[n + 1:], 'adoptx L%d %s' % (n, nm)


FIELDT = {}


def field_type(root, text, member):
    key = (root, len(text))
    if key not in FIELDT:
        inc = os.path.join(root, 'include')
        FIELDT[key] = text + '\n'.join(open(os.path.join(inc, f), errors='replace').read() for f in sorted(os.listdir(inc)) if f.endswith('.h'))
    mk = (key, member)
    if mk not in FIELDT:
        ts = set(re.findall(r'\b(dword|word|byte|long|short|char|unsigned long|unsigned short|unsigned char)\s+%s\s*;' % re.escape(member), FIELDT[key]))
        FIELDT[mk] = ts.pop() if len(ts) == 1 else None
    return FIELDT[mk]


def m_flagset(b, r, ctx):
    """(content) `X |= C;` / `X &= ~C;` on a dword/word/byte field with 1-2 bits in C -> bit_vector_set /
    word_flags_set / byte_flags_set per bit (the bit_vector.h helpers)"""
    root, text = ctx.get('root'), ctx.get('text')
    if not root:
        return None
    cands = []
    for n, l in enumerate(b):
        m = re.match(r'^(\s*)([A-Za-z_][\w.\[\]>-]*?(?:\.|->)(\w+))\s*(\|=|&=)\s*(~?)\s*\(?\s*(0x[0-9a-fA-F]+|\d+)\s*\)?\s*;\s*$', sc(l))
        if not m or m.group(4) == '|=' and m.group(5) == '~':
            continue
        c = int(m.group(6), 0)
        ft = field_type(root, text, m.group(3))
        if m.group(4) == '&=' and m.group(5) != '~':                # x &= 0x9fff: the mask itself
            c = ~c & {'word': 0xffff, 'unsigned short': 0xffff, 'byte': 0xff, 'unsigned char': 0xff}.get(ft, 0xffffffff)
        bits = [k for k in range(32) if c >> k & 1]
        if not 1 <= len(bits) <= 2:
            continue
        hn = {'dword': 'bit_vector_set', 'unsigned long': 'bit_vector_set', 'word': 'word_flags_set',
              'unsigned short': 'word_flags_set', 'byte': 'byte_flags_set', 'unsigned char': 'byte_flags_set'}.get(ft)
        if not hn:
            continue
        val = 'true' if m.group(4) == '|=' else 'false'
        cands.append((n, [m.group(1) + '%s(&%s, %d, %s);' % (hn, m.group(2), k, val) for k in bits], hn))
    if not cands:
        return None
    n, new, hn = r.choice(cands)
    if len(cands) > 1 and r.random() < 0.5:                         # every such place at once
        at, out = {c[0]: c[1] for c in cands if c[2] == hn}, []
        for k, l in enumerate(b):
            out += at.get(k, [l])
        return out, 'flagset all %s' % hn
    return b[:n] + new + b[n + 1:], 'flagset L%d %s' % (n, hn)


def m_shape(b, r, ctx):
    import qdshape
    return qdshape.m_shape(b, r, ctx)


def m_bits(b, r, ctx):
    import qdbits
    return qdbits.m_bits(b, r, ctx)


MUT = [(wrap(perm.m_swap), 3), (wrap(perm.m_cmpflip), 1), (wrap(perm.m_stmt), 3), (wrap(perm.m_ifswap), 1),
       (wrap(perm.m_loop), 0.5), (wrap(perm.m_compound), 1), (wrap(perm.m_incr), 0.5), (wrap(perm.m_temprm), 1.5),
       (wrap(perm.m_tempadd), 1), (wrap(perm.m_cast), 0.5), (wrap(perm.m_declmove), 1),
       (m_flag, 1.5), (m_namecond, 1.5), (m_namefloat, 1.5), (m_reread, 1.5), (m_readonce, 1), (m_alt, 2),
       (m_reone, 2), (m_known, 1), (m_shape, 2), (m_bits, 2), (m_narrow, 1.5), (m_liveinit, 1), (m_exit, 1), (m_case, 0.5), (m_width, 0.5), (m_zero, 1), (m_inline, 1), (m_adopt, 2), (m_adoptx, 2), (m_flagset, 1.5)]


def mutate(body, r, ctx, depth=1, weights=None):
    descs = []
    for _ in range(depth):
        for _try in range(40):
            fs = [m for m, _ in MUT]
            ws = [(weights or {}).get(m.__name__, w) for m, w in MUT]
            f = r.choices(fs, ws)[0]
            try:
                res = f(body, r, ctx)
            except Exception:
                res = None
            if res and res[0] != body:
                if 'htext' not in ctx:
                    ctx['htext'] = ctx.get('more', '') + '\n'.join(' '.join(st) for _p, st in (ctx.get('helpers') or {}).values()) + '\n' + \
                        ' '.join(list(ctx.get('helpers') or {}) + list(ctx.get('rhelpers') or {}) +
                                 ['bit_vector_set', 'word_flags_set', 'byte_flags_set']) + '\n' + \
                        '\n'.join(e for _p, e in (ctx.get('rhelpers') or {}).values()) + '\n' + \
                        '\n'.join(a + '\n' + n for a, n in (ctx.get('alts') or []))
                if sane(body, res[0], ctx.get('sig', ()), ctx['htext']):
                    continue          # a slip that would not compile: draw again
                body, d = res
                descs.append(d)
                ctx.setdefault('used', []).append(f.__name__)
                break
    return body, descs


# ---------------------------------------------------------------- return-type lookup for (c)
class RTypes:
    def __init__(self, root, text):
        self.root, self.text, self.cache = root, text, {}
        self._hdr = None

    def __call__(self, name):
        if name in self.cache:
            return self.cache[name]
        pat = re.compile(r'(?:^|[;}\s])(?:static\s+|inline\s+|__forceinline\s+|extern\s+|PRIVATE\s+|const\s+)*'
                         r'(real|float|double|long|short|bool|void|char|byte|word|dword|int|[A-Za-z_]\w*\s*\*)\s+'
                         r'(?:__\w+\s+)?%s\s*\(' % re.escape(name), re.M)
        ty = None
        m = pat.search(self.text)
        if not m:
            if self._hdr is None:
                inc = os.path.join(self.root, 'include')
                self._hdr = '\n'.join(open(os.path.join(inc, f), errors='replace').read()
                                      for f in sorted(os.listdir(inc)) if f.endswith('.h'))
            m = pat.search(self._hdr)
        if m:
            ty = m.group(1).replace(' ', '')
        self.cache[name] = ty
        return ty


def real_vars(fn_text):
    return sorted(set(re.findall(r'\b(?:real|float)\s+(?:const\s+)?\**\s*([A-Za-z_]\w*)', fn_text)))


# ---------------------------------------------------------------- compile sanity (cheap pre-filter, not a lint)
DECL = re.compile(r'^\s*(?:const\s+|static\s+|unsigned\s+|signed\s+)*([A-Za-z_]\w*)(?:\s+const)?(?:\s+|\s*(\*+)\s*)([A-Za-z_]\w*)\s*(?:=|;|\[)')
NOTTYPE = KEYW | {'return', 'delete', 'else', 'goto', 'case', 'new', 'throw', 'sizeof'}


def _decls(body):
    out = []
    for n, l in enumerate(body):
        m = DECL.match(sc(l))
        if m and m.group(1) not in NOTTYPE and not re.match(r'^\s*\w+\s*=', sc(l)):
            out.append((n, m.group(3), indent(l)))
    return out


def _members(text):
    return set(re.findall(r'(?:\.|->)\s*([A-Za-z_]\w*)', text))


_SANE0 = {}


def sane(start, body, sig=(), helper_text=''):
    """_sane, ignoring any reason START itself already has (so a start the checker misreads stays searchable)."""
    k = hash(('\n'.join(start), helper_text))
    if k not in _SANE0:
        _SANE0[k] = _sane(start, start, sig, helper_text)
    w = _sane(start, body, sig, helper_text)
    return None if w is not None and w == _SANE0[k] else w


def _sane(start, body, sig=(), helper_text=''):
    """None if the body looks compilable relative to start; else a reason. Catches the mutator slips seen in stage 1:
    new identifiers that nothing declares, new member names, a local used above its declaration, a name declared twice
    more often than in start, a type where an expression should be."""
    nocom = lambda t: re.sub(r'/\*.*?\*/', lambda m: '\n' * m.group(0).count('\n'), re.sub(r'//[^\n]*', '', t), flags=re.S)
    st, bt = nocom('\n'.join(start)), nocom('\n'.join(body))
    for o, c in (('{', '}'), ('(', ')')):
        if bt.count(o) - bt.count(c) != st.count(o) - st.count(c):
            return 'unbalanced ' + o + c
    known = set(re.findall(r'\b[A-Za-z_]\w*\b', st + '\n' + '\n'.join(sig) + '\n' + helper_text))
    known |= {'true', 'false', 'NULL', 'NONE', 'sizeof', 'this', 'const', 'unsigned', 'signed', 'static', 'struct',
              'real', 'float', 'long', 'short', 'int', 'char', 'bool', 'byte', 'word', 'dword', 'void', 'double'} | KEYW
    blines = bt.split('\n')
    decl = _decls(blines)
    declared = {d[1] for d in decl}
    strip = lambda t: re.sub(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|\b\d[\w.]*(?:[eE][-+]?\d+)?f?\b', ' ', t)
    new = set(re.findall(r'(?<![.\w>])\b[A-Za-z_]\w*\b', strip(bt))) - known - declared
    new = {x for x in new if not re.fullmatch(r'[A-Z_][A-Z0-9_]*', x)}      # macros
    if new:
        return 'new identifier ' + ','.join(sorted(new))
    sigt0 = '\n'.join(sig)
    gone = {d[1] for d in _decls(st.split('\n'))} - declared
    for nm in gone:
        if not re.search(r'\b%s\b' % nm, sigt0) and re.search(r'(?<![.\w>])\b%s\b' % nm, strip(bt)):
            return 'undeclared local ' + nm
    mem = _members(strip(bt)) - _members(strip(st)) - _members(helper_text)
    if mem:
        return 'new member ' + ','.join(sorted(mem))
    cnt0 = {}
    for _n, nm, _i in _decls(st.split('\n')):
        cnt0[nm] = cnt0.get(nm, 0) + 1
    cnt = {}
    for n, nm, ind in decl:
        cnt[nm] = cnt.get(nm, 0) + 1
    for nm, c in cnt.items():
        if c > cnt0.get(nm, 0) and c > 1:
            return 'declared twice ' + nm
    sigt = '\n'.join(sig)
    for n, nm, ind in decl:
        if re.search(r'\b%s\b' % nm, sigt) or cnt.get(nm, 0) > 1:
            continue
        for k in range(n):
            if re.search(r'(?<![.\w>])\b%s\b' % nm, blines[k]):
                return 'used above its declaration ' + nm
    if re.search(r'=\s*(?:const\s+)?\w+\s*(?:const\s*)?\*+\s*;', bt) and not re.search(r'=\s*(?:const\s+)?\w+\s*(?:const\s*)?\*+\s*;', st):
        return 'type as expression'
    SCAL = {'long', 'short', 'char', 'byte', 'word', 'dword', 'real', 'float', 'bool', 'int', 'double', 'unsigned', 'signed'}
    for n, nm, ind in decl:                    # a scalar local declared without a value must be assigned before it is read
        dm = DECL.match(blines[n])
        if not dm or (dm.group(1) not in SCAL and not dm.group(2)):
            continue
        if re.match(r'^\s*[^=]*\b%s\s*;' % nm, blines[n]) and not re.search(r'\b%s\b' % nm, sigt):
            for k in range(n + 1, len(blines)):
                x = blines[k]
                if not re.search(r'(?<![.\w>])\b%s\b' % nm, x):
                    continue
                if re.search(r'(?<![.\w>])\b%s\s*=[^=]' % nm, x) or re.search(r'&\s*%s\b' % nm, x):
                    break
                if re.match(r'^\s*(?:if|else|while|for)\b', x) and k + 1 < len(blines) and \
                        re.search(r'\b%s\s*=[^=]' % nm, x) is None and nm not in re.sub(r'\b%s\s*=' % nm, '', x):
                    break
                return 'read before any assignment ' + nm
    narrow = r'\((?:short|char|byte|word|signed char|unsigned char|unsigned short)\)'
    sm = difflib.SequenceMatcher(None, st.split('\n'), blines, autojunk=False)
    for op, i1, i2, j1, j2 in sm.get_opcodes():
        if op == 'replace' and i2 - i1 == j2 - j1:
            for x, y in zip(st.split('\n')[i1:i2], blines[j1:j2]):
                if re.search(r'\((?:long|dword|unsigned long)\)', x) and \
                        len(re.findall(narrow, y)) > len(re.findall(narrow, x)) and \
                        len(re.findall(r'\((?:long|dword|unsigned long)\)', y)) < len(re.findall(r'\((?:long|dword|unsigned long)\)', x)):
                    return 'a long cast narrowed'
    lit = r'\(\s*(?:const\s+)?\w+\s*(?:const\s*)?\*+\s*\)\s*(?:0x[0-9a-fA-F]+|\d+)\b'
    if len(re.findall(lit, bt)) > len(re.findall(lit, st)):
        return 'pointer cast moved onto a literal'
    return None
