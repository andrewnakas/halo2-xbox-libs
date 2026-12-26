"""One bit of a flags field, in the ways that the program writes it: a bit field (x->bits.flag = 1), the helpers of bit_vector.h (word_flags_set(&x->flags, 13, true)),
or a mask (x->flags |= 0x2000). The three give different code. m_bits turns one place, or every place of a kind at once, into another form."""
import os, re

HELPER = {'dword': 'bit_vector_set', 'word': 'word_flags_set', 'byte': 'byte_flags_set'}
SIZE = {'dword': 32, 'word': 16, 'byte': 8}
SAME = {'unsigned long': 'dword', 'unsigned short': 'word', 'unsigned char': 'byte'}
FIELD = re.compile(r'^\s*((?:unsigned )?\w+)\s*(\w*)\s*:\s*(\d+)\s*;')
OBJ = r'[A-Za-z_]\w*(?:\([^()]*\))?(?:\[[^\[\]]+\])?(?:(?:\.|->)[A-Za-z_]\w*(?:\[[^\[\]]+\])?)*?'
_MAPS = {}


def _close(t, i):
    d = 0
    for k in range(i, len(t)):
        d += (t[k] == '{') - (t[k] == '}')
        if not d:
            return k
    return -1


def _bits(block):
    """[(name, bit)] of the one-bit fields of a struct's text, or [] if it is not made of bit fields only"""
    at, out = 0, []
    for l in re.sub(r'/\*.*?\*/|//[^\n]*', '', block, flags=re.S).split('\n'):
        if not l.strip():
            continue
        m = FIELD.match(l)
        if not m:
            return []
        if m[2] and m[3] == '1':
            out.append((m[2], at))
        at += int(m[3])
    return out


def maps(root, text):
    """(struct, path of the bit) -> (field beside it, its type, bit), and the reverse"""
    key = (root, len(text))
    if key in _MAPS:
        return _MAPS[key]
    inc = os.path.join(root, 'include')
    src = text + '\n'.join(open(os.path.join(inc, f), encoding='latin1').read() for f in sorted(os.listdir(inc)) if f.endswith('.h'))
    named, there, back = {}, {}, {}
    for m in re.finditer(r'^struct (\w+)\s*\{', src, re.M):
        e = _close(src, m.end() - 1)
        b = _bits(src[m.end():e]) if 0 < e - m.end() < 4000 else []
        if b:
            named.setdefault(m[1], b)
    for m in re.finditer(r'^(?:struct|class) (\w+)[^;{]*\{', src, re.M):
        e = _close(src, m.end() - 1)
        body = src[m.end():e]
        for u in re.finditer(r'\bunion\s*\{', body):
            x = body[u.end():_close(body, u.end() - 1)]
            w = re.search(r'^\s*(dword|word|byte|unsigned long|unsigned short|unsigned char)\s+(\w+)\s*;', x, re.M)
            if not w:
                continue
            kind = SAME.get(w[1], w[1])
            for s in re.finditer(r'\bstruct\s*\{', x):
                z = _close(x, s.end() - 1)
                tail = re.match(r'\s*(\w*)\s*;', x[z + 1:])
                for n, at in _bits(x[s.end():z]):
                    p = (tail[1] + '.' if tail and tail[1] else '') + n
                    there.setdefault((m[1], p), (w[2], kind, at))
                    back.setdefault((m[1], w[2], at), p)
            for s in re.finditer(r'^\s*(\w+)\s+(\w+)\s*;', x, re.M):
                for n, at in named.get(s[1], ()):
                    there.setdefault((m[1], s[2] + '.' + n), (w[2], kind, at))
                    back.setdefault((m[1], w[2], at), s[2] + '.' + n)
    by, rby = {}, {}
    for (t, p), v in there.items():
        by.setdefault(p, {})[t] = v
    for (t, f, at), p in back.items():
        rby.setdefault((f, at), {})[t] = p
    _MAPS[key] = by, rby
    return _MAPS[key]


def _pick(d, kind):
    """the entry for the object's type, or the one that all types agree on"""
    if not d:
        return None
    if kind in d:
        return d[kind]
    return next(iter(d.values())) if len(set(d.values())) == 1 else None


def places(b, sig, root, text):
    """[(line, kind of place, form now, {form: new text of the line or lines})]"""
    by, rby = maps(root, text)
    whole = '\n'.join(sig + b)

    def kind_of(obj):
        m = re.search(r'\b(\w+)\s*(?:const\s*)?\*?\s*(?:const\s+)?\b%s\b\s*[;=,)\[]' % re.escape(re.match(r'\w+', obj)[0]), whole) if re.fullmatch(r'\w+', obj) else None
        return m[1] if m else None

    def set_forms(ind, obj, sep, f, k, at, on, path):
        out = {'helper': [ind + '%s(&%s%s%s, %d, %s);' % (HELPER[k], obj, sep, f, at, 'true' if on else 'false')],
               'mask': [ind + '%s%s%s %s %#x;' % (obj, sep, f, '|=' if on else '&= ~', 1 << at) if on else ind + '%s%s%s &= ~%#x;' % (obj, sep, f, 1 << at)]}
        if path:
            out['field'] = [ind + '%s%s%s = %s;' % (obj, sep, path, 'true' if on else 'false')]
        return out
    out = []
    for n, l in enumerate(b):
        t = re.sub(r'//.*', '', l).rstrip()
        m = re.match(r'^(\s*)(%s)(\.|->)((?:\w+\.)?\w+) = (true|false|0|1|TRUE|FALSE);$' % OBJ, t)
        if m and m[4] in by:
            v = _pick(by[m[4]], kind_of(m[2]))
            if v:
                out.append((n, 'set', 'field', set_forms(m[1], m[2], m[3], v[0], v[1], v[2], m[5] in ('true', '1', 'TRUE'), m[4])))
            continue
        m = re.match(r'^(\s*)(bit_vector_set|word_flags_set|byte_flags_set)\(&(%s)(\.|->)(\w+), (\d+), (true|false)\);$' % OBJ, t)
        if m:
            k = next(x for x, h in HELPER.items() if h == m[2])
            out.append((n, 'set', 'helper', set_forms(m[1], m[3], m[4], m[5], k, int(m[6]), m[7] == 'true', _pick(rby.get((m[5], int(m[6])), {}), kind_of(m[3])))))
            continue
        # a test of one bit, inside a condition
        for m in re.finditer(r'(?<![\w.>&])(%s)(\.|->)((?:\w+\.)?\w+)\b(?!\s*(?:=[^=]|\.|->|\(|\[|[|&+-]=))' % OBJ, t):
            v = _pick(by.get(m[3], {}), kind_of(m[1]))
            if v and re.search(r'\bif\b|\bwhile\b|&&|\|\||\?|!', t):
                f = lambda x: [l[:m.start()] + x + l[m.end():]]
                out.append((n, 'test', 'field', dict(mask=f('(%s%s%s & %#x)' % (m[1], m[2], v[0], 1 << v[2])), shift=f('((%s%s%s >> %d) & 1)' % (m[1], m[2], v[0], v[2])))))
        for m in re.finditer(r'\(?(?<![\w.>&])(%s)(\.|->)(\w+) & (0x[0-9a-fA-F]+|\d+)\)?' % OBJ, t):
            c = int(m[4], 0)
            if c and not c & (c - 1):
                p = _pick(rby.get((m[3], c.bit_length() - 1), {}), kind_of(m[1]))
                closed = m[0].startswith('(') and m[0].endswith(')')
                a, z = (m.start(), m.end()) if closed else (m.start() + m[0].startswith('('), m.end() - m[0].endswith(')'))
                f = lambda x: [l[:a] + x + l[z:]]
                forms = dict(shift=f('%s(%s%s%s >> %d) & 1%s' % ('(' if closed else '', m[1], m[2], m[3], c.bit_length() - 1, ')' if closed else '')))
                if p:
                    forms['field'] = f('%s%s%s' % (m[1], m[2], p))
                out.append((n, 'test', 'mask', forms))
    return out


def m_bits(b, r, ctx):
    root, text = ctx.get('root'), ctx.get('text')
    if not root:
        return None
    ps = places(b, ctx.get('sig') or [], root, text)
    if not ps:
        return None
    n, what, now, forms = r.choice(ps)
    if not forms:
        return None
    to = r.choice(sorted(forms))
    if to == now:
        return None
    lines = {}
    for p in ps if r.random() < 0.6 else [(n, what, now, forms)]:            # every place of the kind at once, or this one
        if p[1] == what and p[2] == now and to in p[3] and p[0] not in lines:
            lines[p[0]] = p[3][to]
    out = []
    for k, l in enumerate(b):
        out += lines.get(k, [l])
    return out, 'bits L%d %s -> %s x%d' % (n, now, to, len(lines))
