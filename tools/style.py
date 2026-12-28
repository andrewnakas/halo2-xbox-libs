"""Constants in the form of halo2-decompiled: `k_name` for a constant, `_name` for a value of an enum. Names of public documents keep their
capitals (docs/words/public_names.txt), and so do macros that stand for code and families that a macro puts together with ##.
An enum without a name whose values begin alike gets one: `enum e_pause { _pause_over, _pause_now }`.
  style.py list [LIBRARY...]    what would be renamed, and what stays
  style.py apply                renames in src, include and docs (whole words, comments too)"""
import collections, glob, os, re, sys
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(ROOT)
CODE = [f for f in sorted(glob.glob('src/**/*', recursive=True) + glob.glob('include/*'))
        if re.search(r'\.(c|cpp|h|inc|asm)$', f) and '/orig/' not in f]
COUNT = re.compile(r'(^|_)(SIZE|SIZES|COUNT|MAX|MAXIMUM|MOST|LIMIT|LONGEST|LARGEST|CAPACITY|LENGTH|SLOTS)(_|$)')


def read(f):
    return open(f, encoding='latin1', newline='').read()


def is_code(value):
    """a macro that stands for a piece of a program (an expression that reads something, a type, several statements), not for a value"""
    v = re.sub(r'L?"[^"]*"|sizeof\s*\(.*\)', '0', re.sub(r'//.*|/\*.*?\*/', '', value)).strip()
    return (not v or v.endswith('\\') or bool(re.search(r'\bg_|->|\*\s*\(|[{};]|__|\boperator\b|\*\)(?!-?[\d(])', v))
            or bool(re.search(r'\w\s*(?:[-+*/|&^]|<<|>>)?=(?!=)', v))            # an assignment
            or bool(re.fullmatch(r'[a-z]\w*(\s*\*)?', v)) or bool(re.search(r'[A-Z]\(', v)))


def public():
    exact, form = set(), []
    for l in open('docs/words/public_names.txt'):
        l = l.split('#')[0].strip()
        for w in l.split():
            form.append(w[:-1]) if w.endswith('*') else exact.add(w)
    for f in glob.glob('include/xboxkrnl/*.h'):
        exact |= set(re.findall(r'#[ \t]*define[ \t]+([A-Z]\w+)|^[ \t]*([A-Z][A-Z0-9_]+)[ \t]*(?==|,)', read(f), re.M) and
                     [a or b for a, b in re.findall(r'#[ \t]*define[ \t]+([A-Z]\w+)|^[ \t]*([A-Z][A-Z0-9_]+)[ \t]*(?==|,)', read(f), re.M)])
    return exact, tuple(form)


def find():
    """name -> (kind, file): 'define' or 'enum'"""
    out, pasted, code = {}, set(), set()
    dims = set(re.findall(r'^[ \t]*(?:static |extern |const )*(?:struct )?\w+[ \t]+\**\w+\[\s*([A-Z][A-Z0-9_]+)\s*\](?:\[\w+\])?\s*[;=]', '\n'.join(read(f) for f in CODE), re.M))
    for f in CODE:
        t = re.sub(r'/\*.*?\*/', '', read(f), flags=re.S)
        pasted |= set(re.findall(r'\b([A-Z][A-Z0-9_]*_)##', t))
        for n in re.findall(r'^[ \t]*#[ \t]*define ([A-Z][A-Z0-9_]+)[ \t]+(\S[^\n\r]*)', t, re.M):
            n, value = n
            if is_code(value):
                code.add(n)
            else:
                out.setdefault(n, ('define', f))
        t = re.sub(r'//[^\n]*', '', t)
        for b in re.findall(r'\benum\b\s*\w*\s*\{([^{}]*)\}', t):
            members = [m.strip() for m in b.split(',') if m.strip()]
            counts = [m for m in members if COUNT.search(m.split('=')[0].strip()) or m.split('=')[0].strip() in dims]
            values = [m.split('=')[1].strip() if '=' in m else '' for m in members]
            if all(re.fullmatch(r'-?(0x[0-9a-fA-F]+|\d+)', v) for v in values):
                values = [int(v, 0) for v in values]      # neither numbers in a row nor bits: constants that only stand together
                if max(values) - min(values) > 2 * len(values) + 4 and any(v & (v - 1) for v in values):
                    counts = members
            for m in members:
                n = re.match(r'([A-Z][A-Z0-9_]+)\s*(=|$)', m)
                if n:
                    out[n[1]] = ('count' if len(members) == 1 or '_' not in n[1] or m in counts or 2 * len(counts) >= len(members) else 'enum', f)
    return {n: x for n, x in out.items() if n not in code}, tuple(pasted)


def names():
    found, pasted = find()
    exact, form = public()
    words = collections.Counter(w for f in CODE for w in re.findall(r'[A-Za-z_]\w*', read(f)))
    new, stay = {}, {}
    for n, (kind, f) in found.items():
        if n in exact or n.startswith(form):
            stay[n] = 'public'
        elif pasted and (n.startswith(pasted) or any(p + n in found for p in pasted)):
            stay[n] = '##'
        else:
            to = ('_' if kind == 'enum' else 'k_') + n.lower()
            if to in words:
                stay[n] = 'taken: ' + to
            else:
                new[n] = to
    return found, new, stay


def name_enums(t, used):
    def sub(m):
        members = [re.match(r'\w+', x.strip())[0] for x in re.sub(r'//[^\n]*|/\*.*?\*/', '', m[2], flags=re.S).split(',') if re.match(r'\w', x.strip())]
        words = [x[1:].split('_') for x in members if x.startswith('_')]
        if len(words) < 3 or len(words) < len(members) - 1:
            return m[0]
        same = []
        for w in zip(*words):
            if len(set(w)) > 1:
                break
            same.append(w[0])
        name = 'e_' + '_'.join(same)
        if not same or same == words[0] or name in used:
            return m[0]
        used.add(name)
        return f'enum {name}{m[1]}{{{m[2]}}}'
    return re.sub(r'(?<![\w])enum(\s*)\{([^{}]*)\}', sub, t)


if __name__ == '__main__':
    found, new, stay = names()
    if sys.argv[1:2] == ['apply']:
        rx = re.compile(r'(?<![\w])(' + '|'.join(sorted(new, key=len, reverse=True)) + r')(?!\w)')
        n, used = 0, set(re.findall(r'\be_\w+', ' '.join(read(f) for f in CODE)))
        for f in CODE + glob.glob('docs/**/*.md', recursive=True) + glob.glob('docs/**/*.txt', recursive=True) + ['config/globals.csv']:
            if f.endswith('public_names.txt'):
                continue
            t = read(f)
            # `BLOCK_` in a comment stands for a family of names
            plain = lambda s: rx.subn(lambda m: new[m[1]] if '_' in m[1] else m[1], s)
            if f in CODE and not f.endswith('.asm'):
                k, u = 0, []
                for i, s in enumerate(re.split(r'(//[^\n]*|/\*.*?\*/|"(?:[^"\\\n]|\\.)*")', t, flags=re.S)):
                    s, c = plain(s) if i % 2 and s[0] == '/' else (s, 0) if i % 2 else rx.subn(lambda m: new[m[1]], s)
                    u.append(s); k += c
                u = name_enums(''.join(u), used)
            else:
                u, k = plain(t)
            if k:
                open(f, 'w', encoding='latin1', newline='').write(u)
                n += k
        print(len(new), 'names,', n, 'places')
    else:
        by = collections.Counter(); st = collections.Counter(stay.values())
        for n, to in sorted(new.items()):
            if not sys.argv[2:] or any(x in found[n][1] for x in sys.argv[2:]):
                print(n, to, found[n][1])
        print(len(new), 'to rename; stay:', {k: v for k, v in st.items() if v > 1 or k in ('public', '##')}, [k for k in st if k.startswith('taken')][:20])
