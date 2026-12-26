"""Edits of the shape of a function: one exit or many, nested tests or one condition, a common end written once or twice, a value that is kept and tested later.
The body is read into a small tree (blocks and statements); every edit gives code that does the same. m_shape picks one of all that are possible."""
import copy, re

import qdmut                # it knows where perm.py is
from perm import operand_after

END = ('return', 'goto', 'break', 'continue')


class No(Exception):
    pass


def _strip(l):
    return re.sub(r'//.*', '', l)


def _depth(t):
    t = re.sub(r'"(\\.|[^"\\])*"|\'(\\.|[^\'\\])*\'', '""', t)
    return t.count('(') - t.count(')')


class P:
    """lines -> tree. ('s', [lines]) | ('if', condition, then, otherwise or None, [braces, braces]) | ('o', [header lines], block, [tail lines])"""
    def __init__(self, lines):
        self.l, self.k = lines, 0

    def skip(self):
        while self.k < len(self.l) and not self.l[self.k].strip():
            self.k += 1

    def block(self):
        out = []
        while True:
            self.skip()
            if self.k >= len(self.l) or self.l[self.k].strip().startswith('}'):
                return out
            out.append(self.stmt())

    def body(self):
        """a block in braces of their own lines, or one statement"""
        self.skip()
        if self.k < len(self.l) and _strip(self.l[self.k]).strip() == '{':
            self.k += 1
            b = self.block()
            if self.k >= len(self.l) or _strip(self.l[self.k]).strip() not in ('}', '};'):
                raise No('brace')
            self.k += 1
            return b, True
        return [self.stmt()], False

    def head(self):
        """the lines up to the closing ')' of if/for/while/switch; the statement may stand on the same line"""
        a, d = self.k, 0
        while self.k < len(self.l):
            d += _depth(_strip(self.l[self.k]))
            self.k += 1
            if d <= 0:
                break
        text = ' '.join(_strip(x).strip() for x in self.l[a:self.k])
        i = text.index('(')
        e = operand_after(text, i)
        if e is None:
            raise No('head')
        rest = text[e:].strip()
        if rest:
            if rest == '{' or rest.endswith('{'):
                raise No('style')
            self.k -= 1
            self.l = self.l[:self.k] + [rest] + self.l[self.k + 1:]
        return text[:e]

    def stmt(self):
        self.skip()
        l = _strip(self.l[self.k]).strip()
        if l.startswith('#') or not l:
            self.k += 1
            return ['s', [self.l[self.k - 1].strip()]]
        if re.match(r'if\b', l):
            h = self.head()
            then, b1 = self.body()
            save = self.k
            self.skip()
            if self.k < len(self.l) and re.match(r'else\b', _strip(self.l[self.k]).strip()):
                rest = _strip(self.l[self.k]).strip()[4:].strip()
                if rest:
                    self.l = self.l[:self.k] + [rest] + self.l[self.k + 1:]
                else:
                    self.k += 1
                other, b2 = self.body()
                return ['if', h[h.index('(') + 1:-1].strip(), then, other, [b1, b2]]
            self.k = save
            return ['if', h[h.index('(') + 1:-1].strip(), then, None, [b1, True]]
        if re.match(r'(for|while|switch)\b', l):
            h = self.head()
            b, br = self.body()
            return ['o', [h], b, [], br]
        if l == 'do':
            self.k += 1
            b, br = self.body()
            self.skip()
            t = self.l[self.k].strip()
            self.k += 1
            return ['o', ['do'], b, [t], br]
        if l == '{':
            b, _ = self.body()
            return ['o', [], b, [], True]
        if re.match(r'(case\b.*|default\s*|\w+\s*):$', l):
            self.k += 1
            return ['s', [l]]
        if l.startswith(('__asm', 'else')) or '{' in l and not l.endswith(';'):
            raise No('asm or style')
        a = self.k
        while self.k < len(self.l):
            t = _strip(self.l[self.k]).rstrip()
            self.k += 1
            if t.endswith(';'):
                return ['s', [x.strip() for x in self.l[a:self.k]]]
        raise No('statement')


def write(block, unit, level):
    out = []
    pad = unit * level

    def inner(b, braces):
        if not braces and len(b) == 1 and (b[0][0] != 's' or len(b[0][1]) == 1):
            out.extend(write(b, unit, level + 1))
        else:
            out.append(pad + '{')
            out.extend(write(b, unit, level + 1))
            out.append(pad + '}')
    for s in block:
        if s[0] == 's':
            out += [pad + s[1][0]] + [pad + unit + x for x in s[1][1:]]
        elif s[0] == 'if':
            out.append('%sif (%s)' % (pad, s[1]))
            inner(s[2], s[4][0] or bool(s[3]) and s[2] and s[2][-1][0] == 'if')
            if s[3]:
                out.append(pad + 'else')
                inner(s[3], s[4][1])
        else:
            out += [pad + h for h in s[1]]
            inner(s[2], s[4])
            out += [pad + t for t in s[3]]
    return out


def text(s):
    return ' '.join(s[1]) if s[0] == 's' else None


def is_return(s):
    return s[0] == 's' and re.match(r'return\b', s[1][0])


def has_return(x):
    if x[0] == 's':
        return bool(is_return(x))
    return any(has_return(y) for b in ((x[2], x[3] or []) if x[0] == 'if' else (x[2],)) for y in b)


def always(b):
    if not b:
        return False
    s = b[-1]
    return bool(is_return(s)) or s[0] == 'if' and s[3] is not None and always(s[2]) and always(s[3])


def par(c, ops=('||', '?', '=')):
    d = 0
    for i, ch in enumerate(c):
        d += (ch == '(') - (ch == ')')
        if not d and (c.startswith('||', i) or ch == '?' or ch == '=' and c[i - 1:i] not in ('=', '!', '<', '>') and c[i + 1:i + 2] != '='):
            return '(%s)' % c
    return c


def ands(c):
    """The parts of a condition joined by && at the top level, or [c]."""
    out, d, a, i = [], 0, 0, 0
    while i < len(c):
        d += (c[i] == '(') - (c[i] == ')')
        if not d and c.startswith('||', i) or not d and c[i] == '?':
            return [c]
        if not d and c.startswith('&&', i):
            out.append(c[a:i].strip())
            a = i = i + 2
            continue
        i += 1
    return out + [c[a:].strip()]


def not_(c):
    c = c.strip()
    if c.startswith('!') and operand_after(c, 1) == len(c):
        x = c[1:]
        return x[1:-1] if x.startswith('(') and operand_after(x, 0) == len(x) else x
    m = re.fullmatch(r'(.*?[^=!<>]) ?(==|!=) ?([^=].*)', c)
    if m and len(parts(c, '||')) == len(parts(c, '&&')) == 1 and _depth(m[1]) == 0 and not re.search(r'[=!]=', m[3]):
        return '%s %s %s' % (m[1].strip(), '!=' if m[2] == '==' else '==', m[3])
    return '!' + (c if operand_after(c, 0) == len(c) else '(%s)' % c)


def parts(c, op):
    """The parts of a condition joined by op at the top level, or [c] if there is another operator that binds less."""
    out, d, a, i, other = [], 0, 0, 0, '||' if op == '&&' else None
    while i < len(c):
        d += (c[i] == '(') - (c[i] == ')')
        if not d and (c[i] == '?' or other and c.startswith(other, i)):
            return [c]
        if not d and c.startswith(op, i):
            out.append(c[a:i].strip())
            a = i = i + 2
            continue
        i += 1
    return out + [c[a:].strip()]


def neg(c):
    """not c, with the ! at the single tests"""
    o = parts(c, '||')
    if len(o) > 1:
        return ' && '.join(par(neg(x)) for x in o)
    a = parts(c, '&&')
    if len(a) > 1:
        return ' || '.join(neg(x) for x in a)
    if operand_after(c, 0) == len(c) and c.startswith('('):
        return neg(c[1:-1])
    return not_(c)


# ---------------------------------------------------------------- one exit
def one_exit(tree, kind, name, flag, pull):
    """Every return becomes a value, and what followed is guarded. kind: the function's type, 'void' or another. None if a loop is left by return."""
    tree = copy.deepcopy(tree)
    void, used = kind == 'void', [False]
    last = None
    if not void:
        if not tree or not is_return(tree[-1]):
            raise No('no return at the end')
        last = re.fullmatch(r'return\s*(.*);', text(tree[-1]))[1]
    elif tree and is_return(tree[-1]):
        tree = tree[:-1]
    sites = []

    def find(b):
        for s in b:
            if s[0] == 'o' and has_return(s):
                raise No('loop')
            if s[0] == 'if':
                for x in (s[2], s[3] or []):
                    if x and is_return(x[-1]):
                        sites.append(x)
                    find(x)
    find(tree)
    if not sites:
        raise No('one exit already')
    simple = not void and re.fullmatch(r'-?\d\w*|-?[\d.]+f?|true|false|NONE|NULL|"[^"]*"', last)         # a constant: it can be there from the start
    own = not void and not simple and re.fullmatch(r'[a-z]\w*', last)                             # the function has a result variable: use that
    if own:
        name = last
    tail = []
    if void and pull:                                   # what stands before each return and at the end is the common end
        first = next(i for i, s in enumerate(tree) if has_return(s))
        while all(len(x) > 1 + len(tail) for x in sites) and len(tree) - first - 1 > len(tail) and all(x[-2 - len(tail)] == tree[-1 - len(tail)] for x in sites) and \
                tree[-1 - len(tail)][0] == 's':
            tail.insert(0, tree[-1 - len(tail)])
        if not tail:
            raise No('no common end')
        tree = tree[:-len(tail)]
        for x in sites:
            del x[-1 - len(tail):-1]

    def assign(s):
        e = re.fullmatch(r'return\s*(.*?);', text(s))[1]
        return [] if void or e == name else [['s', ['%s = %s;' % (name, e)]]]

    def conv(b, mark):
        out = []
        for i, s in enumerate(b):
            if is_return(s):
                if own and b is top[0]:
                    return out
                return out + assign(s) + ([['s', [flag + ' = true;']]] if mark else [])
            if not has_return(s):
                out.append(s)
                continue
            rest = b[i + 1:]
            only_last = not void and simple and len(rest) == 1 and is_return(rest[0]) and b is top[0]
            if always(s[2]) and s[3] is None:
                r, t = [] if only_last else conv(rest, mark), conv(s[2], mark)
                if not t:                                # nothing is left but to go: the test the other way round
                    return out + ([['if', neg(s[1]), r, None, [True, True]]] if r else [])
                return out + [['if', s[1], t, r or None, [True, True]]]
            if s[3] is not None and always(s[2]) and not any(has_return(x) for x in s[3]):
                return out + [['if', s[1], conv(s[2], mark), s[3] + conv(rest, mark) or None, [True, True]]]
            if s[3] is not None and always(s[3]) and not any(has_return(x) for x in s[2]):
                return out + [['if', s[1], s[2] + conv(rest, mark), conv(s[3], mark) or None, [True, True]]]
            if not rest or only_last or own and b is top[0] and len(rest) == 1:
                return out + [['if', s[1], conv(s[2], mark), conv(s[3], mark) if s[3] else None, [True, True]]]
            used[0] = True
            out.append(['if', s[1], conv(s[2], True), conv(s[3], True) if s[3] else None, [True, True]])
            r = conv(rest, mark)
            return out + [['if', '!' + flag, r, None, [True, True]]]
        return out
    top = [tree]
    new = conv(tree, False)
    pre = []
    if not void and not own:
        whole = '\n'.join(write(new, '\t', 0))
        pre.append(['s', ['%s %s = %s;' % (kind, name, last) if simple and '%s = %s;' % (name, last) not in whole else '%s %s;' % (kind, name)]])
    if used[0]:
        pre.append(['s', ['bool %s = false;' % flag]])
    at = 0
    while at < len(new) and new[at][0] == 's' and re.match(r'(const |unsigned )*[A-Za-z_]\w*( const)? ?\**[ *]\w+( =|;|\[)', new[at][1][0]) and not is_return(new[at]):
        at += 1
    return new[:at] + pre + new[at:] + tail + ([] if void else [['s', ['return %s;' % name]]])


# ---------------------------------------------------------------- the other edits: each yields (path of the list, index, new statements for it, how many it replaces, name)
def edits(b, void, top=True):
    """(new block, what) for every edit of this block and the blocks in it."""
    for i, s in enumerate(b):
        put = lambda new, n=1: b[:i] + new + b[i + n:]
        if s[0] == 'if':
            c, then, other = s[1], s[2], s[3]
            if other is None and len(then) == 1 and then[0][0] == 'if' and then[0][3] is None:
                yield put([['if', '%s && %s' % (par(c), par(then[0][1])), then[0][2], None, [True, True]]]), 'join'
            a = ands(c)
            if other is None and len(a) > 1:
                for k in range(1, len(a)):
                    yield put([['if', ' && '.join(a[:k]), [['if', ' && '.join(a[k:]), then, None, [True, True]]], None, [True, True]]]), 'split'
            if other and then and len(then) > 1 and len(other) > 1 and then[-1] == other[-1]:
                n = 1
                while n < min(len(then), len(other)) - 1 and then[-1 - n] == other[-1 - n]:
                    n += 1
                yield put([['if', c, then[:-n], other[:-n], [True, True]], *then[-n:]]), 'pull'
            if other and not always(then) and not always(other):
                for n in range(1, min(4, len(b) - i)):
                    if all(x[0] == 's' and not re.match(r'(return|break|continue|goto)\b', x[1][0]) for x in b[i + 1:i + 1 + n]):
                        yield put([['if', c, then + copy.deepcopy(b[i + 1:i + 1 + n]), other + b[i + 1:i + 1 + n], [True, True]]], 1 + n), 'push'
            if void and top and i == len(b) - 1 and other:
                yield put([['if', c, then + [['s', ['return;']]], None, [True, True]], *other]), 'leave'
            if other is None and not always(then) and i + 1 < len(b) and False:
                pass
            if other is None and always(then) and i + 1 < len(b) and not void and always(b[i + 1:]):
                yield b[:i] + [['if', c, then, b[i + 1:], [True, True]]], 'else'
            # a value that is kept and tested later
            if other is None and len(then) > 1 and then[-1][0] == 'if' and then[-1][3] is None and all(x[0] == 's' for x in then[:-1]):
                ds = [re.fullmatch(r'((?:const )?[A-Za-z_]\w*)( const)? ?(\**) ?(\w+) = (.*);', text(x)) for x in then[:-1]]
                t = ands(then[-1][1])
                m = re.fullmatch(r'(\w+)(?: != (NONE|-1|0|NULL))?', t[0])
                if all(ds) and m and any(d[4] == m[1] for d in ds):
                    k = m[2] or ('NULL' if next(d for d in ds if d[4] == m[1])[3] else '0')
                    before = [['s', ['%s %s%s%s;' % (d[1].replace('const ', ''), d[3], d[4], ' = ' + k if d[4] == m[1] else '')]] for d in ds]
                    yield put([*before, ['if', c, [['s', ['%s = %s;' % (d[4], d[5])]] for d in ds], None, [True, True]], then[-1]]), 'keep'
            # if / else that sets one variable, and ? :
            if other and len(then) == len(other) == 1 and then[0][0] == other[0][0] == 's':
                x, y = (re.fullmatch(r'([\w.\[\]>-]+) = ([^;?]*);', text(q[0])) for q in (then, other))
                if x and y and x[1] == y[1]:
                    yield put([['s', ['%s = %s ? %s : %s;' % (x[1], par(c), x[2], y[2])]]]), 'choose'
            for k, sub in ((2, then), (3, other)):
                for new, what in edits(sub, void, top and i == len(b) - 1) if sub else ():
                    q = list(s)
                    q[k] = new
                    yield put([q]), what
        elif s[0] == 'o':
            for new, what in edits(s[2], void, False):
                yield put([['o', s[1], new, s[3], True]]), what
        else:
            m = re.fullmatch(r'((?:[A-Za-z_]\w* ?\**[ *])?)([\w.\[\]>-]+) = ([^;?]*) \? ([^;?:]*) : ([^;?:]*);', text(s))
            if m and not re.match(r'(return|const)\b', m[1]):
                yield put(([['s', ['%s%s;' % (m[1], m[2])]]] if m[1] else []) + [['if', m[3], [['s', ['%s = %s;' % (m[2], m[4])]], ], [['s', ['%s = %s;' % (m[2], m[5])]]], [False, False]]]), 'ifelse'


_CACHE = {}


def variants(lines, sig, unit):
    """[(body lines, name of the edit)]"""
    key = '\n'.join(lines)
    if key in _CACHE:
        return _CACHE[key]
    out, seen = [], {key}
    try:
        p = P(list(lines))
        tree = p.block()
        if p.k < len(p.l):
            raise No('rest')
        level = 0
        first = next(l for l in lines if l.strip())
        while first.startswith(unit * (level + 1)):
            level += 1
        head = re.sub(r'\b(static|inline|PRIVATE|__stdcall|__cdecl|__fastcall|__forceinline)\b', ' ', ' '.join(_strip(x) for x in sig))
        m = re.search(r'((?:const |unsigned |signed )*[A-Za-z_]\w*(?: const)?)\s*(\**)\s*[\w:~]+\s*\(', ' '.join(head.split()))
        kind = (m[1] + (' ' + m[2] if m[2] else '')) if m else '?'
        names = set(re.findall(r'\w+', key))
        name = next(n for n in ('result', 'value', 'outcome', 'answer') if n not in names)
        flag = next(n for n in ('done', 'handled', 'finished', 'settled_now') if n not in names)
        base = '\n'.join(write(tree, unit, level))
        seen.add(base)
        found = []
        for pull in (True, False):
            try:
                if kind != '?':
                    found.append((one_exit(tree, kind, name, flag, pull), 'one exit'))
            except No:
                pass
        found += list(edits(tree, kind == 'void'))
        for t, what in found:
            new = write(t, unit, level)
            j = '\n'.join(new)
            if j not in seen:
                seen.add(j)
                out.append((new, 'shape ' + what))
    except (No, ValueError, IndexError, StopIteration, TypeError):
        pass
    if len(_CACHE) > 4000:
        _CACHE.clear()
    _CACHE[key] = out
    return out


def m_shape(b, r, ctx):
    v = variants(b, ctx.get('sig') or [], ctx.get('unit') or '\t')
    return r.choice(v) if v else None
