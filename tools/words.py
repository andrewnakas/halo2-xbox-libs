#!/usr/bin/env python3
"""words: gives names and comments to functions, data and record fields everywhere at once.
  words.py apply FILE [LIBRARY]   apply a word list (docs/words/<library>.txt); fields are looked for in src/<LIBRARY>
  words.py take [--check] [FILE..]   the way back: brings names and sentences of functions and globals from the source into the word lists (all
                                  of docs/words without FILE, and then what the head of each file says into docs/files, too); --check only
                                  tells how many entries differ and ends with 1 if any does
  words.py stat [LIBRARY..]       how much of each library has names and comments (a line `// @retail` alone is no comment)

A word list has one entry a line; a line that begins with '#' is a remark:
  408940 start_memory_units | One sentence that says what the function does.
  3808e1 c_voice::set_volume | A method may have its class in front: then methods of several classes can have the same name.
  s_need.field_2 interfaces | what the field is
A function gets its plain name and a line `// @retail 0x408940` above its definition; a global becomes g_<name> with a row in
config/globals.csv. Both are the form of halo2-decompiled, and the referee takes the addresses from there.
A field is renamed in its record; then the compiler says in which lines the old name is unknown now: for this record or one derived from
it (C2039), or for a bare name (C2065, a method that uses its own field). Each use there is changed alone and kept only if the compiler then
has one complaint less. What it cannot settle that way is printed and left to you.
Check afterwards with `xl.py lib src/<library>` and, for names other libraries use, `xl.py all`.
"""
import collections, concurrent.futures as cf, glob, os, re, sys, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cc, image as xbe
ROOT = cc.ROOT
rd = lambda p: open(p, encoding='utf-8', errors='surrogateescape', newline='').read()


def wr(p, t):
    open(p, 'w', encoding='utf-8', errors='surrogateescape', newline='').write(t)


def tree():
    return [p for d in ('src', 'include') for p in glob.glob(f'{ROOT}/{d}/**/*', recursive=True)
            if p.endswith(('.c', '.cpp', '.h', '.asm', '.inc')) and '/orig/' not in p and 'xboxkrnl' not in p]


def parse(path):
    entries, fields = {}, []        # entries: functions and globals by address
    for n, l in enumerate(rd(path).splitlines(), 1):
        l = l.strip()
        if not l or l.startswith('#'):
            continue
        head, _, note = l.partition('|')
        w = head.split()
        if len(w) != 2:
            sys.exit(f'{path}:{n}: {l}')
        if re.fullmatch(r'[0-9a-f]{6}', w[0]):
            entries[w[0]] = (w[1], note.strip())
        else:
            fields.append((*w[0].split('.'), w[1], note.strip()))
    return entries, fields


DEF = r'^(?=[A-Za-z_])(?!return|else|extern (?!"C")|typedef)[^;\n#=]*\b(?:\w+::)?%s\([^;]*?\)[^;{]*?\{'


def apply(path, lib):
    funcs, fields = parse(path)
    full = {a: name if name == '-' or int(a, 16) in xbe.ROWS else 'g_' + name for a, (name, _) in funcs.items()}
    twice = {n for n, k in collections.Counter(full.values()).items() if n != '-' and k > 1}
    if twice:
        sys.exit(f'two addresses with one name: {sorted(twice)}')
    new = {a: n.split('::')[-1] for a, n in full.items()}   # in the source the class stands in front already
    globals_file = ROOT + '/config/globals.csv'
    rows = dict(l.split(',', 1) for l in rd(globals_file).splitlines()[1:]) if os.path.exists(globals_file) else {}
    rows.update({a: f'{n},{funcs[a][1].replace(",", ";")}' for a, n in new.items() if n.startswith('g_')})
    wr(globals_file, 'address,name,what it holds\n' + ''.join(f'{a},{r}\n' for a, r in sorted(rows.items())))
    pat = re.compile(r'\b([A-Za-z]\w*?)_([0-9a-f]{6})\b')   # also names of an earlier version of the list
    used, commented = set(), set()
    for p in tree():
        t = old = rd(p)

        def sub(m):
            if new.get(m[2], '-') == '-':
                return m[0]
            used.add(m[2])
            return new[m[2]]
        # first the lines above the definitions, while the address still stands in the name: a plain name such as `release` may occur elsewhere
        if '/src/' in p and not p.endswith('.asm'):
            for a in [a for a in funcs if f'_{a}(' in t]:
                m = re.search(DEF % (r'[A-Za-z]\w*?_' + a), t, re.M)
                if m:
                    commented.add(a)
                    before = t[:m.start()].rstrip('\r\n ').splitlines()[-1:] or ['']
                    has = t[:m.start()].endswith('\n') and not t[:m.start()].endswith('\n\n') and before[0].startswith('//')
                    nl = '\r\n' if '\r\n' in t[:500] else '\n'
                    add = '' if has or not funcs[a][1] else ''.join(f'// {x}{nl}' for x in wrap(funcs[a][1]))   # an own comment stays
                    if new[a] != '-' and not before[0].startswith('// @retail'):
                        add += f'// @retail 0x{a}{nl}'
                    t = t[:m.start()] + add + t[m.start():]
        t = pat.sub(sub, t)
        if t != old:
            wr(p, t)
    for a in funcs:
        if a not in used and new[a] != '-':
            print(f'not found by number (named already?): {a} {funcs[a][0]}')
        elif funcs[a][1] and a not in commented:
            print(f'no definition for the comment: {a} {funcs[a][0]}')
    for f in fields:
        field(lib, *f)


def wrap(s, width=125):
    out, line = [], ''
    for w in s.split():
        if len(line) + len(w) + 1 > width:
            out.append(line)
            line = w
        else:
            line = (line + ' ' + w).strip()
    return out + [line]


def record(text, name):
    m = re.search(r'^(?:struct|class|union)\s+%s\b[^;{]*\{' % name, text, re.M)
    if not m:
        return None
    d = 0
    for k in range(m.end() - 1, len(text)):
        d += (text[k] == '{') - (text[k] == '}')
        if d == 0:
            return m.start(), k


def compile_all(files):
    def one(p):
        fd, obj = tempfile.mkstemp(suffix='.obj', dir=ROOT + '/build')
        os.close(fd)
        msg = cc.compile_file(p, obj)
        if os.path.exists(obj):
            os.remove(obj)
        return p, msg
    with cf.ThreadPoolExecutor(6) as ex:
        return list(ex.map(one, files))


def derived(rec, files):
    """the record and those that are derived from it"""
    pairs = [m for p in files for m in re.findall(r'^(?:struct|class)\s+(\w+)\s*:\s*(?:public\s+)?(\w+)', rd(p), re.M)]
    out = {rec}
    while more := {a for a, b in pairs if b in out} - out:
        out |= more
    return out


def field(lib, rec, old, name, note):
    srcs = sorted(p for p in glob.glob(f'{ROOT}/src/{lib}/*') if p.endswith(('.c', '.cpp')))
    heads = [p for p in glob.glob(f'{ROOT}/include/*.h')]
    records = derived(rec, heads + srcs)
    done = False
    for p in heads + srcs:
        t = rd(p)
        r = record(t, rec)
        if not r:
            continue
        body = t[r[0]:r[1]]
        b2, k = re.subn(r'(?<![\w.>])%s\b(?=\s*[;\[:,])' % old, name, body, count=1)
        if not k:
            continue
        if note and not re.search(r'\b%s\b[^\n]*\}' % name, b2 + '}'):   # a record on one line has no room for it
            b2 = re.sub(r'^(.*?\b%s\b[^;\n]*;)[ \t]*(//[ \t]*(0x[0-9a-f]+)?[^\n]*)?$' % name,
                        lambda m: (m[1].ljust(33) if '\t' not in m[1] else m[1].ljust(31)) + '// ' + (m[3] + ': ' if m[3] else '') + note, b2, count=1, flags=re.M)
        wr(p, t[:r[0]] + b2 + t[r[1]:])
        done = True
    if not done:
        print(f'no such field: {rec}.{old}')
        return
    path = lambda p, name: p if os.path.basename(p) == os.path.basename(name) else f'{ROOT}/include/' + os.path.basename(name)

    def errors(p, msg):
        """uses of the old name that no longer fit: (file, line); and all other errors"""
        hits, other = [], []
        for l in msg.splitlines():
            m = re.match(r"(.*?)\((\d+)\) : error C(\d+): '(\w+)' : (?:is not a member of '(?:\w+::)?(\w+)|undeclared)", l)
            if m and m[4] == old and (m[3] == '2065' or m[5] in records):
                hits.append((path(p, m[1].replace('\\', '/')), int(m[2])))
            elif ' error C' in l:
                other.append(l)
        return hits, other

    todo, word = srcs, re.compile(r'\b%s\b' % old)
    for _ in range(200):
        found = {}   # file: (source that shows it, first line)
        rest = set()
        messages = dict(compile_all(todo))
        for p, msg in messages.items():
            hits, other = errors(p, msg)
            rest.update(other)
            for f, n in hits:
                found.setdefault(f, (p, n, len(hits), len(other)))
        if not found:
            for l in sorted(rest):
                print('  ', l)
            return
        for f, (p, n, before, others) in found.items():
            text = rd(f)
            starts = [0] + [m.end() for m in re.finditer('\n', text)]
            # the compiler names the line where a statement ends or begins; which use it means only a trial can tell
            bare = f"'{old}' : undeclared" in messages[p]
            near = [m.span() for m in word.finditer(text, starts[max(n - 6, 0)], starts[n] if n < len(starts) else len(text))][::-1]
            for i, j in near:
                wr(f, text[:i] + name + text[j:])
                hits, other = errors(p, compile_all([p])[0][1])
                if len(hits) < before and len(other) <= others or not hits and not other:
                    break
                if len(hits) == before and bare and not any(f"'{name}'" in l for l in other):   # one message for all bare uses of a function
                    break
            else:
                wr(f, text)
                print(f'{rec}.{old}: {os.path.basename(f)}:{n} is left to you')
                return
        todo = srcs if any('/include/' in f for f in found) else sorted(found)
    print(f'{rec}.{old}: not finished')


def said():
    """what the source says: address -> (library, name, sentence), from the lines above each `// @retail`"""
    out = {}
    for p in sorted(tree(), reverse=True):      # a function that stands in two files: the first file by name counts
        if '/src/' not in p or p.endswith('.asm'):
            continue
        lines = rd(p).replace('\r', '').split('\n')
        for i, l in enumerate(lines):
            m = re.match(r'// @retail 0x([0-9a-f]{6})\b', l)
            if not m:
                continue
            j = i + 1
            while j < len(lines) and lines[j].startswith('//'):
                j += 1
            head = re.sub(r'/\*.*?\*/|//.*', '', ' '.join(lines[j:j + 8]))
            head = re.sub(r'__declspec\([^()]*(?:\([^()]*\))?[^()]*\)|__attribute__\(\(.*?\)\)', '', head)
            n = re.match(r'[^(;={]*?(?<![\w$])((?:\w+::)*(?:operator\s*[^\s(]+(?:\s\w+)?|~?[\w$]+))\s*\(', head)
            if not n:
                continue
            k, note = i - 1, []
            while k >= 0 and lines[k].startswith('// @'):
                k -= 1
            while k >= 0 and lines[k].startswith('//') and not re.match(r'// (@|----)', lines[k]):
                note.insert(0, lines[k][2:].strip())
                k -= 1
            out[m[1]] = (p.split('/src/')[1].split('/')[0], n[1], ' '.join(note).strip())
    return out


def take_files(check):
    """the same for docs/files: what is said about a file is the first paragraph of its head. What only the list says about functions that
    must or must not see each other stays, behind it"""
    differ = 0
    for path in sorted(glob.glob(ROOT + '/docs/files/*.txt')):
        lib = os.path.basename(path)[:-4].split('_')[0]
        text, out = rd(path), []
        for l in text.split('\n'):
            source = f'{ROOT}/src/{lib}/{l.split(":")[0].strip()}'
            if '|' in l and not l.startswith('#') and os.path.isfile(source):
                left, note = (x.strip() for x in l.split('|', 1))
                head = []
                for c in rd(source).replace('\r', '').split('\n'):
                    m = re.match(r'(?://|;) ?(.*)', c)
                    if not m or not m[1].strip() or m[1].startswith('@') or re.search(r'\S {3,}\S|^ {2,}', m[1]):   # the end, or a table
                        break
                    head.append(m[1].strip())
                head = ' '.join(head)
                own = [s for s in re.split(r'(?<=[^.]\.) ', note) if re.search(r'\bmust\b', s, re.I) and s not in head]
                now = ' '.join([head] + own)
                if head and now != note:
                    differ += 1
                    l = f'{left} | {now}'
            out.append(l)
        if not check and '\n'.join(out) != text:
            wr(path, '\n'.join(out))
    return differ


def take(paths, check, all_lists=False):
    source = said()
    rows = {}
    for l in rd(ROOT + '/config/globals.csv').splitlines()[1:]:
        a, name, note = (l.split(',', 2) + ['', ''])[:3]
        rows[a] = name, note
    differ = 0
    for path in paths:
        out = []
        text = rd(path)
        for l in text.split('\n'):
            m = re.match(r'([0-9a-f]{6})\s+(\S+)\s*(?:\|\s*(.*))?$', l.rstrip('\r'))
            if m:
                a, name, note = m[1], m[2], (m[3] or '').strip()
                if a in source:
                    _, now, says = source[a]
                    if '::' not in name:                   # the class stands in a list only where somebody has put it
                        now = now.split('::')[-1]
                    elif '::' not in now:
                        now = name.rsplit('::', 1)[0] + '::' + now
                    if ' ' in now or name == '-':          # an operator: a name in a list is one word; '-' asks for no name
                        now = name
                    says = says or note
                elif a in rows:
                    now = rows[a][0] if name.startswith('g_') else rows[a][0].removeprefix('g_')
                    same = note.removesuffix(' (ours)').replace(',', ';') == rows[a][1]     # the table has no commas, and no such mark
                    says = note if same else rows[a][1]
                    says = says or note
                else:
                    now, says = name, note
                if (now, says) != (name, note):
                    differ += 1
                    l = f'{a} {now}' + (f' | {says}' if says else '')
            out.append(l)
        if not check and '\n'.join(out) != text:
            wr(path, '\n'.join(out))
    if all_lists:
        differ += take_files(check)
    listed = {a for p in glob.glob(ROOT + '/docs/words/*.txt') for a in re.findall(r'^([0-9a-f]{6}) ', rd(p), re.M)}
    game = {r.split(',')[0][2:] for r in rd(ROOT + '/config/functions_upstream.csv').splitlines() if r.split(',')[2:3] == ['game']}
    missing = sorted(set(source) - listed - game)          # the game's own functions stand here only as stand-ins for the compiler
    for a in missing:
        print(f'in no list: {a} {source[a][1]} (src/{source[a][0]})')
    print(f'{differ} entries {"differ" if check else "brought up to date"}; {len(missing)} functions of the source stand in no list')
    return missing, differ


def stat(libs):
    print(f'{"library":14}{"files":>6}{"lines":>8}{"functions":>10}{"numbered":>10}{"commented":>10}{"field_X":>9}')
    for d in sorted(glob.glob(ROOT + '/src/*')):
        lib = os.path.basename(d)
        if libs and lib not in libs:
            continue
        files = lines = functions = numbered = commented = field_uses = 0
        for p in tree():
            if f'/src/{lib}/' not in p:
                continue
            t = rd(p).replace('\r', '')
            files += 1
            lines += t.count('\n')
            field_uses += len(re.findall(r'\b(?:field|unknown)_[0-9a-f]+\b', t))
            for m in re.finditer(r'^(?=[A-Za-z_])(?!return|else|typedef|struct|union|class|enum)[^;\n#=]*?\b(~?\w+)\([^;{}]*\)[^;{}]*\n\{', t, re.M):
                functions += 1
                numbered += bool(re.match(r'(function|sub)_[0-9a-f]+$', m[1]))
                before = t[:m.start()].split('\n')[:-1]
                while before and re.match(r'// @\w+ ', before[-1]):
                    before.pop()
                commented += bool(before) and before[-1].startswith('//')
        print(f'{lib:14}{files:6}{lines:8}{functions:10}{numbered:10}{commented:10}{field_uses:9}')


if __name__ == '__main__':
    if sys.argv[1] == 'apply':
        apply(sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else os.path.basename(sys.argv[2])[:-4])
    elif sys.argv[1] == 'take':
        files = [a for a in sys.argv[2:] if a != '--check']
        files = files or sorted(p for p in glob.glob(ROOT + '/docs/words/*.txt') if not p.endswith('public_names.txt'))
        everything = not [a for a in sys.argv[2:] if a != '--check']
        sys.exit(1 if take(files, '--check' in sys.argv, everything)[1] and '--check' in sys.argv else 0)
    else:
        stat(sys.argv[2:])
